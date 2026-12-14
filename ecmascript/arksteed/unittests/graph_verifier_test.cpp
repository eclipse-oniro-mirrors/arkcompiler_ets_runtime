/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "ecmascript/arksteed/arksteed_graph.h"
#include "ecmascript/arksteed/arksteed_graph_processor.h"
#include "ecmascript/arksteed/arksteed_graph_verifier.h"
#include "ecmascript/arksteed/unittests/graph_builder_test_access.h"
#include "ecmascript/arksteed/arksteed_opcode.h"
#include "ecmascript/frames.h"
#include "ecmascript/js_tagged_value.h"
#include "ecmascript/mem/native_area_allocator.h"
#include "ecmascript/tests/test_helper.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace panda::ecmascript::arksteed {

// Unit domain of the shared normal Debug integrity contract of
// `ArkSteedGraphVerifier`. The cases
// use fixture A: a real NativeAreaAllocator/Chunk/Graph with real IR vertices and
// no EcmaVM, no JSThread, no EcmaHandleScope, no assembler and no bytecode asset,
// following the VM-free precedent of `write_barrier_value_kind_test.cpp`.
//
//   * `RunVerifier` drives the production `ArkSteedGraphVerifier` through
//     `GraphProcessor<ArkSteedGraphVerifier>`, exactly as a real compilation does.
//   * `BuildFixture()` builds fixture A through the public `Graph`/`BB`/`Vertex::New`
//     surfaces. The graph is a finalized pre-allocation graph and satisfies the
//     whole strengthened contract: every block has an owner-consistent control
//     vertex, the entry block branches to two edge-split targets that carry no
//     Phis and jump to a merge block, the merge Phi has one input per ordinary
//     predecessor, an indexed `InitialValue` parameter is installed in the entry
//     block, a registered throwable reaches a graph-local exception handler whose
//     installed catch Phi has the exceptional domain arity, all five constant
//     pools hold their own constant category, every referenced value resolves to
//     an installed executable member or to a pool constant, and a zero-input
//     runtime call, a zero-input Deopt and a common-stub call with its glue input
//     are present.
//   * `SnapshotGraph` captures the structural facts that a verifier must not
//     change: block order/identity and ids, the ordered predecessor lists, the
//     full ordered membership and per-vertex structure of every constant pool, the
//     indexed parameter list, the control vertex of every block, the ordered Phi
//     and non-control compositions, and, per captured vertex, opcode, value
//     representation, input count and each in-range input identity. It never calls
//     `Vertex::GetId()`, whose register-allocation metadata is absent from fixture
//     A. Snapshot records are taken for constants, control, Phi and non-control
//     vertices alike, so a changed opcode, representation, arity or input slot is
//     visible even when the vertex pointer itself is unchanged.
//
// Independent oracle: the expectations below are the documented contracts of
// the verifier and of the exercised vertex types (`arksteed_graph_verifier.h`,
// `arksteed_opcode.h`), not a boolean recomputed from a production predicate. The
// call layout is the owner-corrected contract
// `GetInputCount() == CallVertex::FIRST_ARG_INDEX + GetActualArgc()` with
// `FIRST_ARG_INDEX = 3`; a runtime call with zero inputs and a Deopt with zero
// inputs are valid forms.

namespace {

// One vertex of the snapshot: identity, opcode, value representation, arity and the
// identity of every allocated in-range input slot. A null input is recorded as a null
// pointer and is never dereferenced.
struct VertexSnapshot {
    const Vertex *vertex {nullptr};
    VertexOpcode opcode {VertexOpcode::INVALID};
    ValueRepresentation representation {ValueRepresentation::NONE};
    uint32_t inputCount {0};
    std::vector<const ValueVertex *> inputs;

    bool operator==(const VertexSnapshot &other) const
    {
        return vertex == other.vertex && opcode == other.opcode &&
               representation == other.representation && inputCount == other.inputCount &&
               inputs == other.inputs;
    }
};

// One block of the snapshot: identity and id, the ordered ordinary predecessor
// list, the control vertex record, the ordered Phi composition and the ordered
// non-control composition. The control record carries its own opcode,
// representation, arity and input identities; a null control vertex is recorded as
// an empty record and is never dereferenced.
struct BlockSnapshot {
    const BB *block {nullptr};
    uint32_t id {INVALID_BLOCK_ID};
    std::vector<const BB *> predecessors;
    VertexSnapshot control;
    std::vector<VertexSnapshot> phis;
    std::vector<VertexSnapshot> vertices;

    bool operator==(const BlockSnapshot &other) const
    {
        return block == other.block && id == other.id && predecessors == other.predecessors &&
               control == other.control && phis == other.phis && vertices == other.vertices;
    }
};

// Whole-graph snapshot. Constant pools are captured by ordered membership of full
// vertex records, so a pool that gains, loses or reorders a vertex is a snapshot
// difference, and so is any change to a member vertex's opcode, representation,
// arity or input slots. The indexed parameter list and `MaxBlockId` are captured
// for the same reason.
struct GraphSnapshot {
    uint32_t maxBlockId {0};
    std::vector<const ValueVertex *> parameters;
    std::vector<BlockSnapshot> blocks;
    std::vector<VertexSnapshot> int32Constants;
    std::vector<VertexSnapshot> int64Constants;
    std::vector<VertexSnapshot> float64Constants;
    std::vector<VertexSnapshot> taggedConstants;
    std::vector<VertexSnapshot> heapConstants;

    bool operator==(const GraphSnapshot &other) const
    {
        return maxBlockId == other.maxBlockId && parameters == other.parameters && blocks == other.blocks &&
               int32Constants == other.int32Constants && int64Constants == other.int64Constants &&
               float64Constants == other.float64Constants && taggedConstants == other.taggedConstants &&
               heapConstants == other.heapConstants;
    }
};

VertexSnapshot SnapshotVertex(const Vertex *vertex)
{
    VertexSnapshot snapshot;
    snapshot.vertex = vertex;
    snapshot.opcode = vertex->GetOpcode();
    snapshot.representation = vertex->GetValueRepresentation();
    snapshot.inputCount = static_cast<const Vertex *>(vertex)->GetInputCount();
    snapshot.inputs.reserve(snapshot.inputCount);
    for (uint32_t i = 0; i < snapshot.inputCount; ++i) {
        // In-range read only; a null slot stays a null pointer and is not dereferenced.
        snapshot.inputs.push_back(vertex->GetInput(i));
    }
    return snapshot;
}

// A null control vertex is recorded as an empty record instead of being dereferenced.
VertexSnapshot SnapshotNullableVertex(const Vertex *vertex)
{
    if (vertex == nullptr) {
        return VertexSnapshot {};
    }
    return SnapshotVertex(vertex);
}

GraphSnapshot SnapshotGraph(const Graph *graph)
{
    GraphSnapshot snapshot;
    snapshot.maxBlockId = graph->MaxBlockId();
    for (size_t index = 0, count = graph->GetParameterCount(); index < count; ++index) {
        snapshot.parameters.push_back(graph->GetParameter(static_cast<uint32_t>(index)));
    }
    for (const auto &entry : graph->GetInt32Constants()) {
        snapshot.int32Constants.push_back(SnapshotVertex(entry.second));
    }
    for (const auto &entry : graph->GetInt64Constants()) {
        snapshot.int64Constants.push_back(SnapshotVertex(entry.second));
    }
    for (const auto &entry : graph->GetFloat64Constants()) {
        snapshot.float64Constants.push_back(SnapshotVertex(entry.second));
    }
    for (const auto &entry : graph->GetTaggedConstants()) {
        snapshot.taggedConstants.push_back(SnapshotVertex(entry.second));
    }
    for (const auto &entry : graph->GetHeapConstants()) {
        snapshot.heapConstants.push_back(SnapshotVertex(entry.second));
    }

    for (BB *block : *graph) {
        BlockSnapshot blockSnapshot;
        blockSnapshot.block = block;
        blockSnapshot.id = block->GetId();
        for (const BB *predecessor : block->GetPredecessors()) {
            blockSnapshot.predecessors.push_back(predecessor);
        }
        blockSnapshot.control = SnapshotNullableVertex(block->GetControlVertex());
        for (PhiVertex *phi : block->GetPhis()) {
            blockSnapshot.phis.push_back(SnapshotVertex(phi));
        }
        for (NonControlVertex *vertex : block->GetVertices()) {
            blockSnapshot.vertices.push_back(SnapshotVertex(vertex));
        }
        snapshot.blocks.push_back(std::move(blockSnapshot));
    }
    return snapshot;
}

std::string Describe(const VertexSnapshot &vertex)
{
    std::ostringstream out;
    out << "@" << static_cast<const void *>(vertex.vertex) <<
        " opcode=" << static_cast<uint32_t>(vertex.opcode) <<
        " repr=" << ValueRepresentationName(vertex.representation) << " inputs=" << vertex.inputCount << " [";
    for (const ValueVertex *input : vertex.inputs) {
        out << static_cast<const void *>(input) << " ";
    }
    out << "]";
    return out.str();
}

std::string Describe(const GraphSnapshot &snapshot)
{
    std::ostringstream out;
    out << "GraphSnapshot{maxBlockId=" << snapshot.maxBlockId << " parameters=" << snapshot.parameters.size() <<
        " blocks=" << snapshot.blocks.size() << " int32=" << snapshot.int32Constants.size() <<
        " int64=" << snapshot.int64Constants.size() << " float64=" << snapshot.float64Constants.size() <<
        " tagged=" << snapshot.taggedConstants.size() << " heap=" << snapshot.heapConstants.size();
    for (const ValueVertex *parameter : snapshot.parameters) {
        out << "\n  parameter @" << static_cast<const void *>(parameter);
    }
    auto printList = [&out](const char *kind, const std::vector<VertexSnapshot> &vertices) {
        for (const VertexSnapshot &vertex : vertices) {
            out << "\n  " << kind << " " << Describe(vertex);
        }
    };
    printList("int32-const", snapshot.int32Constants);
    printList("int64-const", snapshot.int64Constants);
    printList("float64-const", snapshot.float64Constants);
    printList("tagged-const", snapshot.taggedConstants);
    printList("heap-const", snapshot.heapConstants);
    for (const BlockSnapshot &block : snapshot.blocks) {
        out << "\n  block id=" << block.id << " @" << static_cast<const void *>(block.block) <<
            " predecessors=" << block.predecessors.size() << " control=[" << Describe(block.control) <<
            "] phis=" << block.phis.size() << " vertices=" << block.vertices.size();
        for (const VertexSnapshot &phi : block.phis) {
            out << "\n    phi " << Describe(phi);
        }
        for (const VertexSnapshot &vertex : block.vertices) {
            out << "\n    vertex " << Describe(vertex);
        }
    }
    out << "}";
    return out.str();
}

// Fixture facts derived from the snapshot: the inventory the positive case prints
// and checks, plus the count of uninitialized in-range input slots (which must stay
// zero for a valid fixture).
struct Inventory {
    size_t blocks {0};
    size_t blocksWithControl {0};
    size_t phis {0};
    size_t nonControlVertices {0};
    size_t parameters {0};
    size_t int32Constants {0};
    size_t int64Constants {0};
    size_t float64Constants {0};
    size_t taggedConstants {0};
    size_t heapConstants {0};
    size_t nullInputSlots {0};
};

void CountVertexInputs(const VertexSnapshot &vertex, Inventory &inventory)
{
    for (const ValueVertex *input : vertex.inputs) {
        if (input == nullptr) {
            ++inventory.nullInputSlots;
        }
    }
}

Inventory Summarize(const GraphSnapshot &snapshot)
{
    Inventory inventory;
    inventory.blocks = snapshot.blocks.size();
    inventory.parameters = snapshot.parameters.size();
    inventory.int32Constants = snapshot.int32Constants.size();
    inventory.int64Constants = snapshot.int64Constants.size();
    inventory.float64Constants = snapshot.float64Constants.size();
    inventory.taggedConstants = snapshot.taggedConstants.size();
    inventory.heapConstants = snapshot.heapConstants.size();
    // The slot inventory covers every captured vertex: constant pools, control,
    // Phi and non-control positions all contribute their in-range input slots.
    for (const std::vector<VertexSnapshot> *pool :
         {&snapshot.int32Constants, &snapshot.int64Constants, &snapshot.float64Constants,
          &snapshot.taggedConstants, &snapshot.heapConstants}) {
        for (const VertexSnapshot &vertex : *pool) {
            CountVertexInputs(vertex, inventory);
        }
    }
    for (const BlockSnapshot &block : snapshot.blocks) {
        if (block.control.vertex != nullptr) {
            ++inventory.blocksWithControl;
        }
        CountVertexInputs(block.control, inventory);
        inventory.phis += block.phis.size();
        inventory.nonControlVertices += block.vertices.size();
        for (const VertexSnapshot &phi : block.phis) {
            CountVertexInputs(phi, inventory);
        }
        for (const VertexSnapshot &vertex : block.vertices) {
            CountVertexInputs(vertex, inventory);
        }
    }
    return inventory;
}

}  // namespace

class ArkSteedGraphVerifierTest : public testing::Test {
protected:
    static constexpr int32_t sampleInt32Value = 7;
    static constexpr double sampleFloat64Value = 1.5;

    // Fixture A handle: the graph is owned by the chunk, and every pointer below stays
    // valid for the lifetime of the fixture (and therefore of one case).
    struct Fixture {
        Graph *graph {nullptr};
        BB *entry {nullptr};
        BB *ifTrue {nullptr};
        BB *ifFalse {nullptr};
        BB *merge {nullptr};
        BB *deoptBlock {nullptr};
        BB *catchBlock {nullptr};
        BB *handler {nullptr};
        ValueVertex *int32Value {nullptr};
        ValueVertex *int64Value {nullptr};
        ValueVertex *float64Value {nullptr};
        ValueVertex *taggedA {nullptr};
        ValueVertex *taggedB {nullptr};
        ValueVertex *heapValue {nullptr};
        InitialValueVertex *parameter {nullptr};
        PhiVertex *phi {nullptr};
        PhiVertex *catchPhi {nullptr};
        U32ToTaggedNumberVertex *u32ToTagged {nullptr};
        CallVertex *call {nullptr};
        CallRuntimeVertex *runtimeCall {nullptr};
        CallCommonStubVertex *commonStub {nullptr};
        BranchIfInt32CompareVertex *branch {nullptr};
        JumpVertex *trueJump {nullptr};
        JumpVertex *falseJump {nullptr};
        JumpVertex *mergeJump {nullptr};
        JumpVertex *catchJump {nullptr};
        ReturnVertex *handlerReturn {nullptr};
        DeoptVertex *deopt {nullptr};
    };

    NativeAreaAllocator nativeArea_;
    Chunk chunk_ {&nativeArea_};

    // Allocates a vertex with the requested input arity and fills every allocated input
    // slot. The returned pointer is checked here, before the slots are written, so a
    // failed allocation never becomes a partially initialized vertex. Ownership is
    // recorded by the caller, as `GraphBuilder::NewVertexImpl` records the same
    // relation: the owner of a listed entry is the block that lists it.
    template <typename Derived, typename... Args>
    Derived *NewVertex(const std::vector<ValueVertex *> &inputs, Args &&...args)
    {
        Derived *vertex = Vertex::New<Derived>(&chunk_, inputs.size(), std::forward<Args>(args)...);
        if (vertex == nullptr) {
            return nullptr;
        }
        uint32_t index = 0;
        for (ValueVertex *input : inputs) {
            vertex->SetInput(index++, input);
        }
        return vertex;
    }

    void SetControl(BB *block, ControlVertex *vertex)
    {
        if (vertex != nullptr) {
            vertex->SetOwner(block);
        }
        block->SetControlVertex(vertex);
    }

    // Fresh fixture A: every prerequisite of the strengthened contract holds and
    // the verifier must complete.
    Fixture BuildFixture()
    {
        Fixture fixture;
        fixture.graph = Graph::New(&chunk_);
        fixture.entry = BB::New(&chunk_);
        fixture.ifTrue = BB::New(&chunk_);
        fixture.ifFalse = BB::New(&chunk_);
        fixture.merge = BB::New(&chunk_);
        fixture.deoptBlock = BB::New(&chunk_);
        fixture.catchBlock = BB::New(&chunk_);
        fixture.handler = BB::New(&chunk_);
        if (fixture.graph == nullptr || fixture.entry == nullptr || fixture.ifTrue == nullptr ||
            fixture.ifFalse == nullptr || fixture.merge == nullptr || fixture.deoptBlock == nullptr ||
            fixture.catchBlock == nullptr || fixture.handler == nullptr) {
            ADD_FAILURE() << "fixture A construction failed: Graph::New or BB::New returned null";
            return Fixture {};
        }

        fixture.graph->Add(fixture.entry);
        fixture.graph->Add(fixture.ifTrue);
        fixture.graph->Add(fixture.ifFalse);
        fixture.graph->Add(fixture.merge);
        fixture.graph->Add(fixture.deoptBlock);
        fixture.graph->Add(fixture.catchBlock);
        fixture.graph->Add(fixture.handler);

        // Non-empty pools of every constant kind the processor walks: Int32Constants,
        // IntPtr/Int64Constants, Float64Constants, TaggedConstants and HeapConstants.
        fixture.int32Value = fixture.graph->GetInt32Constant(sampleInt32Value);
        fixture.int64Value = fixture.graph->GetInt64Constant(0);
        fixture.float64Value = fixture.graph->GetFloat64Constant(sampleFloat64Value);
        fixture.taggedA = fixture.graph->GetTaggedConstant(JSTaggedValue::Undefined().GetRawData());
        fixture.taggedB = fixture.graph->GetTaggedConstant(JSTaggedValue::Null().GetRawData());
        fixture.heapValue = fixture.graph->GetHeapConstant(0, 0);
        // Every constant accessor forwards to `Vertex::New`, whose result is nullable.
        // Check all six before any consumer is built or the pool is traversed, so a
        // failed allocation is reported as a fixture failure instead of reaching a
        // snapshot or verifier dereference.
        if (fixture.int32Value == nullptr || fixture.int64Value == nullptr || fixture.float64Value == nullptr ||
            fixture.taggedA == nullptr || fixture.taggedB == nullptr || fixture.heapValue == nullptr) {
            ADD_FAILURE() << "fixture A construction failed: a constant accessor returned a null vertex";
            return Fixture {};
        }
        // The float64 pool is exercised by ProcessConstants even though no vertex takes
        // a float64 input in this shape.
        static_cast<void>(fixture.float64Value);

        // Input plan of the valid shape, declared independently of the production
        // predicates that the verifier applies: a merge Phi with two non-null TAGGED
        // predecessors, a call with the three leading slots and one actual argument, a
        // selected conversion with its INT32 input, a common-stub call with its glue
        // input and a selected branch with two INT32 inputs.
        std::vector<ValueVertex *> phiInputs {fixture.taggedA, fixture.taggedB};
        std::vector<ValueVertex *> callInputs {fixture.taggedA, fixture.taggedB, fixture.heapValue,
                                               fixture.int32Value};
        uint32_t callActualArgc = 1;
        std::vector<ValueVertex *> conversionInputs {fixture.int32Value};
        std::vector<ValueVertex *> commonStubInputs {fixture.int64Value};
        std::vector<ValueVertex *> branchInputs {fixture.int32Value, fixture.int32Value};

        // A well-formed merge Phi: two non-null TAGGED inputs with equal representation.
        fixture.phi = NewVertex<PhiVertex>(phiInputs, VirtualRegister(0));
        // The catch Phi of the synthetic exception handler: one incoming value, which is
        // the exceptional domain arity of the single registered throwable below.
        fixture.catchPhi = NewVertex<PhiVertex>({fixture.taggedB}, VirtualRegister(1));
        // A selected fixed-input non-control conversion: one INT32 input.
        fixture.u32ToTagged = NewVertex<U32ToTaggedNumberVertex>(conversionInputs);
        // A valid call: target, new.target, this, then one actual argument.
        fixture.call = NewVertex<CallVertex>(callInputs, callActualArgc);
        // A production-shaped runtime call with no input at all.
        fixture.runtimeCall = NewVertex<CallRuntimeVertex>({}, RTSTUB_ID(NewTaggedArray), SideEffectKind::SAFE_CALL);
        // A common-stub call with the implemented minimum of one input (the
        // first stub argument; glue is no longer an IR input).
        fixture.commonStub =
            NewVertex<CallCommonStubVertex>(commonStubInputs, CommonStubID::ToBooleanTrue, SideEffectKind::SAFE_CALL);
        // A selected fixed-input control branch: two INT32 inputs.
        fixture.branch = NewVertex<BranchIfInt32CompareVertex>(branchInputs, fixture.ifTrue, fixture.ifFalse,
                                                               Condition::EQUAL);
        // A control Deopt with the fixed zero-input shape.
        fixture.deopt =
            NewVertex<DeoptVertex>({}, &chunk_, kungfu::DeoptType::INSUFFICIENTPROFILE, static_cast<uint32_t>(0));
        fixture.trueJump = NewVertex<JumpVertex>({}, fixture.merge);
        fixture.falseJump = NewVertex<JumpVertex>({}, fixture.merge);
        fixture.mergeJump = NewVertex<JumpVertex>({}, fixture.deoptBlock);
        fixture.catchJump = NewVertex<JumpVertex>({}, fixture.handler);
        fixture.handlerReturn = NewVertex<ReturnVertex>({fixture.taggedA});
        // An indexed parameter descriptor installed in the entry block, exactly as
        // `GraphBuilder::InitializeStartBlock` installs every parameter.
        fixture.parameter =
            NewVertex<InitialValueVertex>(std::vector<ValueVertex *> {}, CALL_TARGET_FP_SLOT_INDEX);

        if (fixture.phi == nullptr || fixture.catchPhi == nullptr || fixture.u32ToTagged == nullptr ||
            fixture.call == nullptr || fixture.runtimeCall == nullptr || fixture.commonStub == nullptr ||
            fixture.branch == nullptr || fixture.deopt == nullptr || fixture.trueJump == nullptr ||
            fixture.falseJump == nullptr || fixture.mergeJump == nullptr || fixture.catchJump == nullptr ||
            fixture.handlerReturn == nullptr || fixture.parameter == nullptr) {
            ADD_FAILURE() << "fixture A construction failed: Vertex::New returned a null vertex";
            return Fixture {};
        }

        // Executable membership follows the production construction order, and every
        // entry is owned by the block that lists it.
        for (NonControlVertex *vertex : {static_cast<NonControlVertex *>(fixture.u32ToTagged),
                                        static_cast<NonControlVertex *>(fixture.call),
                                        static_cast<NonControlVertex *>(fixture.runtimeCall),
                                        static_cast<NonControlVertex *>(fixture.commonStub),
                                        static_cast<NonControlVertex *>(fixture.parameter)}) {
            vertex->SetOwner(fixture.entry);
            fixture.entry->AddVertex(vertex);
        }
        fixture.graph->AddParameter(fixture.parameter);
        SetControl(fixture.entry, fixture.branch);
        SetControl(fixture.ifTrue, fixture.trueJump);
        SetControl(fixture.ifFalse, fixture.falseJump);
        fixture.mergeJump->SetOwner(fixture.merge);
        SetControl(fixture.merge, fixture.mergeJump);
        SetControl(fixture.deoptBlock, fixture.deopt);
        fixture.catchPhi->SetOwner(fixture.catchBlock);
        fixture.catchBlock->AddPhiVertex(fixture.catchPhi);
        fixture.catchBlock->SetIsExceptionHandler(true);
        SetControl(fixture.catchBlock, fixture.catchJump);
        SetControl(fixture.handler, fixture.handlerReturn);
        fixture.merge->AddPhiVertex(fixture.phi);
        fixture.phi->SetOwner(fixture.merge);

        // One registered throwable reaches the graph-local synthetic exception handler:
        // the call occupies exceptional slot 0, which is also the domain of the handler
        // and the arity of its catch Phi. A catch block is reached only through the
        // exceptional edge, so it has no ordinary predecessor, while its jump to the
        // handler body is an ordinary control edge.
        fixture.call->LoadCatchBlock(fixture.catchBlock, 0);

        // Predecessor order follows the production construction order: the branch is the
        // single predecessor of both edge-split targets, each edge-split target is an
        // ordinary predecessor of the merge block at the index its unconditional control
        // vertex stores, the merge block is the predecessor of the deopt block, and the
        // exception handler is the predecessor of the handler body.
        fixture.ifTrue->AddPredecessor(fixture.entry);
        fixture.ifFalse->AddPredecessor(fixture.entry);
        fixture.trueJump->SetPredecessorId(fixture.merge->PredecessorCount());
        fixture.merge->AddPredecessor(fixture.ifTrue);
        fixture.falseJump->SetPredecessorId(fixture.merge->PredecessorCount());
        fixture.merge->AddPredecessor(fixture.ifFalse);
        fixture.mergeJump->SetPredecessorId(fixture.deoptBlock->PredecessorCount());
        fixture.deoptBlock->AddPredecessor(fixture.merge);
        fixture.catchJump->SetPredecessorId(fixture.handler->PredecessorCount());
        fixture.handler->AddPredecessor(fixture.catchBlock);
        return fixture;
    }

    // Runs the production verifier through the production processor on a fresh
    // instance, so the verifier's invocation-local state is never reused between runs.
    void RunVerifier(Graph *graph)
    {
        GraphProcessor<ArkSteedGraphVerifier> verifier(graph->GetChunk());
        verifier.Run(graph);
    }
};

/**
 * @tc.name: ArkSteedGraphVerifierTest.ConstantInterningKeepsCanonicalIdentityAndKeyOrder
 * @tc.desc: constant pools reuse canonical vertices and retain key ordering,
 *           including integer boundaries, signed zero and a repeated NaN bit pattern.
 * @tc.type: FUNC
 */
HWTEST_F_L0(ArkSteedGraphVerifierTest, ConstantInterningKeepsCanonicalIdentityAndKeyOrder)
{
    Graph graph {&chunk_};
    std::array<int32_t, 8> keys {
        128, -1, 127, 0, 15, 1, std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()};
    std::array<ValueVertex *, 8> first {};
    for (size_t index = 0; index < keys.size(); ++index) {
        first[index] = graph.GetInt32Constant(keys[index]);
    }
    for (size_t index = keys.size(); index != 0; --index) {
        EXPECT_EQ(graph.GetInt32Constant(keys[index - 1U]), first[index - 1U]);
    }
    EXPECT_EQ(graph.GetInt32Constants().size(), keys.size());

    std::sort(keys.begin(), keys.end());
    size_t index = 0;
    for (const auto &[key, vertex] : graph.GetInt32Constants()) {
        ASSERT_LT(index, keys.size());
        EXPECT_EQ(key, keys[index++]);
        EXPECT_EQ(graph.GetInt32Constant(key), vertex);
    }
    EXPECT_EQ(index, keys.size());

    auto *positiveZero = graph.GetFloat64Constant(0.0);
    auto *negativeZero = graph.GetFloat64Constant(-0.0);
    EXPECT_NE(positiveZero, negativeZero);
    EXPECT_EQ(graph.GetFloat64Constant(0.0), positiveZero);
    EXPECT_EQ(graph.GetFloat64Constant(-0.0), negativeZero);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(graph.GetFloat64Constant(nan), graph.GetFloat64Constant(nan));
    EXPECT_EQ(graph.GetFloat64Constants().size(), 3U);

    auto *minimum = graph.GetInt64Constant(std::numeric_limits<int64_t>::min());
    auto *maximum = graph.GetInt64Constant(std::numeric_limits<int64_t>::max());
    EXPECT_EQ(graph.GetInt64Constant(std::numeric_limits<int64_t>::min()), minimum);
    EXPECT_EQ(graph.GetInt64Constant(std::numeric_limits<int64_t>::max()), maximum);
    EXPECT_EQ(graph.GetInt64Constants().size(), 2U);
}

/**
 * @tc.name: ArkSteedGraphVerifierTest.ValidGraphPassesEveryProcessorStageWithoutMutation
 * @tc.desc: fixture A is a finalized pre-allocation graph with real ownership, CFG
 *           predecessor multiplicity, edge splitting, merge-Phi arity, an indexed
 *           parameter and an exceptional relation. It reaches every GraphProcessor
 *           position (all constant pools, Phi, non-control and control vertices,
 *           pre/post hooks) and the production ArkSteedGraphVerifier accepts it
 *           without abort and without mutating the graph, in x64 Debug and x64
 *           Release. The positive control pins the owner-corrected contract:
 *           zero-input Deopt, zero-input runtime call, four-slot one-argument Call,
 *           common stub with at least one input, one-INT32 conversion and two-INT32
 *           branch.
 * @tc.type: FUNC
 */
HWTEST_F_L0(ArkSteedGraphVerifierTest, ValidGraphPassesEveryProcessorStageWithoutMutation)
{
    Fixture fixture = BuildFixture();
    ASSERT_NE(fixture.graph, nullptr) << "fixture A construction failed";

    const GraphSnapshot before = SnapshotGraph(fixture.graph);
    const Inventory inventory = Summarize(before);

    std::cout << "[ArkSteedGraphVerifierTest inventory] blocks=" << inventory.blocks <<
        " blocksWithControl=" << inventory.blocksWithControl << " phis=" << inventory.phis <<
        " nonControlVertices=" << inventory.nonControlVertices <<
        " parameters=" << inventory.parameters <<
        " int32Constants=" << inventory.int32Constants << " int64Constants=" << inventory.int64Constants <<
        " float64Constants=" << inventory.float64Constants <<
        " taggedConstants=" << inventory.taggedConstants << " heapConstants=" << inventory.heapConstants <<
        " nullInputSlots=" << inventory.nullInputSlots << "\n";

    // Inventory: every processor position is populated, and every allocated input slot
    // is initialized.
    EXPECT_EQ(inventory.blocks, 7U) << "fixture A must cover the entry, two edge-split targets, the merge block "
                                       "and the exceptional structure";
    EXPECT_EQ(inventory.blocksWithControl, inventory.blocks) << "every block must carry a control vertex";
    EXPECT_EQ(inventory.phis, 2U) << "the valid graph must contain the merge Phi and the catch Phi";
    EXPECT_EQ(inventory.nonControlVertices, 5U) << "the valid graph must contain a non-control composition";
    EXPECT_EQ(inventory.parameters, 1U) << "the indexed parameter descriptor must be installed";
    EXPECT_EQ(inventory.int32Constants, 1U);
    EXPECT_EQ(inventory.int64Constants, 1U);
    EXPECT_EQ(inventory.float64Constants, 1U);
    EXPECT_EQ(inventory.taggedConstants, 2U);
    EXPECT_EQ(inventory.heapConstants, 1U);
    EXPECT_EQ(inventory.nullInputSlots, 0U) << "a valid fixture must initialize every allocated input slot";
    EXPECT_EQ(fixture.graph->NumBlocks(), 7U);
    EXPECT_EQ(fixture.graph->MaxBlockId(), 7U) << "every block id must stay below MaxBlockId";
    ASSERT_EQ(fixture.graph->GetParameterCount(), 1U);
    EXPECT_EQ(fixture.graph->GetParameter(0), static_cast<ValueVertex *>(fixture.parameter));
    EXPECT_EQ(fixture.parameter->GetFrameSlotIndex(), CALL_TARGET_FP_SLOT_INDEX);

    // Entry: no predecessor and a conditional control vertex.
    EXPECT_EQ(fixture.entry->PredecessorCount(), 0U);
    EXPECT_FALSE(fixture.entry->HasPhi());
    EXPECT_EQ(fixture.entry->GetControlVertex(), static_cast<ControlVertex *>(fixture.branch));

    // Edge splitting: both branch targets carry no Phi and each has exactly the single
    // branch predecessor.
    ASSERT_NE(fixture.ifTrue, nullptr);
    ASSERT_NE(fixture.ifFalse, nullptr);
    EXPECT_FALSE(fixture.ifTrue->HasPhi());
    EXPECT_FALSE(fixture.ifFalse->HasPhi());
    ASSERT_EQ(fixture.ifTrue->PredecessorCount(), 1U);
    EXPECT_EQ(fixture.ifTrue->GetPredecessor(0), fixture.entry);
    ASSERT_EQ(fixture.ifFalse->PredecessorCount(), 1U);
    EXPECT_EQ(fixture.ifFalse->GetPredecessor(0), fixture.entry);

    // Merge: two ordinary predecessors at the indexes the unconditional control
    // vertices store, and one Phi input per predecessor.
    ASSERT_EQ(fixture.merge->PredecessorCount(), 2U);
    EXPECT_EQ(fixture.merge->GetPredecessor(0), fixture.ifTrue);
    EXPECT_EQ(fixture.merge->GetPredecessor(1), fixture.ifFalse);
    EXPECT_EQ(fixture.trueJump->GetPredecessorId(), 0U);
    EXPECT_EQ(fixture.falseJump->GetPredecessorId(), 1U);
    ASSERT_NE(fixture.phi, nullptr);
    EXPECT_EQ(fixture.phi->GetPredecessorCount(), fixture.merge->PredecessorCount());
    EXPECT_EQ(fixture.phi->GetInputCount(), 2U);
    ASSERT_NE(fixture.phi->GetInput(0), nullptr);
    ASSERT_NE(fixture.phi->GetInput(1), nullptr);
    EXPECT_EQ(fixture.phi->GetInput(0)->GetValueRepresentation(), ValueRepresentation::TAGGED);
    EXPECT_EQ(fixture.phi->GetInput(1)->GetValueRepresentation(), ValueRepresentation::TAGGED);

    // Deopt block: one ordinary predecessor and a zero-input Deopt control vertex, which
    // is a valid control form.
    ASSERT_NE(fixture.deopt, nullptr);
    EXPECT_EQ(fixture.deopt->GetInputCount(), 0U);
    EXPECT_EQ(DeoptVertex::NUM_INPUTS, 0U);
    EXPECT_EQ(fixture.deoptBlock->GetControlVertex(), static_cast<ControlVertex *>(fixture.deopt));
    ASSERT_EQ(fixture.deoptBlock->PredecessorCount(), 1U);
    EXPECT_EQ(fixture.deoptBlock->GetPredecessor(0), fixture.merge);

    // Exceptional relation: the handler block is flagged as an exception handler, has no
    // ordinary predecessor, and its installed catch Phi has the domain arity of the one
    // registered throwable at the stored exceptional slot.
    ASSERT_TRUE(fixture.catchBlock->IsExceptionHandler());
    EXPECT_EQ(fixture.catchBlock->PredecessorCount(), 0U);
    ASSERT_EQ(fixture.catchBlock->GetPhis().size(), 1U);
    ASSERT_NE(fixture.catchPhi, nullptr);
    EXPECT_EQ(fixture.catchBlock->GetPhis()[0], fixture.catchPhi);
    EXPECT_EQ(fixture.catchPhi->GetInputCount(), 1U);
    ASSERT_NE(fixture.catchPhi->GetInput(0), nullptr);
    EXPECT_EQ(fixture.catchPhi->GetInput(0)->GetValueRepresentation(), ValueRepresentation::TAGGED);
    EXPECT_EQ(fixture.call->GetCatchBlock(), fixture.catchBlock);
    EXPECT_EQ(fixture.call->GetStoredCatchPredecessorIndex(), 0U);
    EXPECT_EQ(fixture.call->GetCatchPredecessorIndex(), 0U);
    ASSERT_EQ(fixture.handler->PredecessorCount(), 1U);
    EXPECT_EQ(fixture.handler->GetPredecessor(0), fixture.catchBlock);

    // Zero-input runtime call is a valid production form.
    ASSERT_NE(fixture.runtimeCall, nullptr);
    EXPECT_EQ(fixture.runtimeCall->GetInputCount(), 0U);

    // Call layout: FIRST_ARG_INDEX + actualArgc slots (target, new.target, this, args).
    ASSERT_NE(fixture.call, nullptr);
    EXPECT_EQ(CallVertex::FIRST_ARG_INDEX, 3U);
    EXPECT_EQ(fixture.call->GetActualArgc(), 1U);
    EXPECT_EQ(fixture.call->GetInputCount(), CallVertex::FIRST_ARG_INDEX + fixture.call->GetActualArgc());
    EXPECT_EQ(fixture.call->GetInputCount(), 4U);

    // Common-stub minimum and the selected fixed-input non-control conversion.
    ASSERT_NE(fixture.commonStub, nullptr);
    EXPECT_GE(fixture.commonStub->GetInputCount(), 1U);
    ASSERT_NE(fixture.u32ToTagged, nullptr);
    EXPECT_EQ(fixture.u32ToTagged->GetInputCount(), 1U);
    ASSERT_NE(fixture.u32ToTagged->GetInput(0), nullptr);
    EXPECT_EQ(fixture.u32ToTagged->GetInput(0)->GetValueRepresentation(), ValueRepresentation::INT32);

    // Selected fixed-input control branch: two INT32 inputs.
    ASSERT_NE(fixture.branch, nullptr);
    EXPECT_EQ(fixture.branch->GetInputCount(), 2U);
    ASSERT_NE(fixture.branch->GetInput(0), nullptr);
    ASSERT_NE(fixture.branch->GetInput(1), nullptr);
    EXPECT_EQ(fixture.branch->GetInput(0)->GetValueRepresentation(), ValueRepresentation::INT32);
    EXPECT_EQ(fixture.branch->GetInput(1)->GetValueRepresentation(), ValueRepresentation::INT32);


    // Run the production verifier through the production processor.
    RunVerifier(fixture.graph);
    const GraphSnapshot after = SnapshotGraph(fixture.graph);
    EXPECT_TRUE(before == after) << "the verifier mutated the graph\nbefore:\n" <<
        Describe(before) << "\nafter:\n" <<
        Describe(after);

    // A second run on a fresh processor proves that no invocation-local state is reused
    // and that the graph stays accepted.
    RunVerifier(fixture.graph);
    const GraphSnapshot afterSecond = SnapshotGraph(fixture.graph);
    EXPECT_TRUE(before == afterSecond) << "the second verifier run changed the graph\nbefore:\n" <<
        Describe(before) << "\nafter:\n" <<
        Describe(afterSecond);
}

HWTEST_F_L0(ArkSteedGraphVerifierTest, CallKnownBuiltinEntryKindContract)
{
    using ID = kungfu::BuiltinsStubCSigns::ID;
    constexpr uint32_t maxArgs = CallKnownBuiltinVertex::MAX_FAST_STUB_WITH_ARGV_ARGS;
    NativeAreaAllocator allocator;
    Chunk chunk(&allocator);
    Graph graph(&chunk);
    ValueVertex *undef = graph.GetTaggedConstant(JSTaggedValue::VALUE_UNDEFINED);

    auto checkInputs = [&chunk, undef](uint32_t actualArgc, ID id, BuiltinCallEntryKind kind) {
        size_t inputCount = static_cast<size_t>(CallKnownBuiltinVertex::FIRST_ARG_INDEX) + actualArgc;
        auto *call = Vertex::New<CallKnownBuiltinVertex>(&chunk, inputCount, actualArgc, id, kind);
        for (size_t i = 0; i < inputCount; ++i) {
            call->SetInput(i, undef);
        }
        return call->CheckInputs();
    };

    // Valid constructor fast-stub-with-argv calls at 0, 1, and max (8) args.
    EXPECT_TRUE(checkInputs(0U, ID::Uint8ArrayConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_TRUE(checkInputs(1U, ID::Uint8ArrayConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_TRUE(checkInputs(maxArgs, ID::ArrayConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));

    // Reject arg count exceeding MAX_FAST_STUB_WITH_ARGV_ARGS.
    EXPECT_FALSE(checkInputs(maxArgs + 1U, ID::ArrayConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));

    // Reject method stub IDs (9-arg BuiltinsCallSignature) paired with FAST_STUB_WITH_ARGV.
    EXPECT_FALSE(checkInputs(1U, ID::StringCharAt, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));

    // Reject non-stub constructors, Shared* constructors, and boundary IDs paired with FAST_STUB_WITH_ARGV.
    EXPECT_FALSE(checkInputs(0U, ID::ObjectConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(1U, ID::ErrorConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(1U, ID::BigIntConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(0U, ID::SharedArrayConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(0U, ID::SharedMapConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(1U, ID::SharedUint8ArrayConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(1U, ID::SharedBigUint64ArrayConstructor, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(0U, ID::ArkToolsHashCode, BuiltinCallEntryKind::FAST_STUB_WITH_ARGV));
    EXPECT_FALSE(checkInputs(0U, ID::NUM_OF_BUILTINS_STUBS, BuiltinCallEntryKind::NATIVE_CPP));

    // Reject constructor stub IDs paired with 9-arg FAST_STUB, while accepting method stubs and NATIVE_CPP.
    EXPECT_FALSE(checkInputs(1U, ID::Uint8ArrayConstructor, BuiltinCallEntryKind::FAST_STUB));
    EXPECT_TRUE(checkInputs(1U, ID::StringCharAt, BuiltinCallEntryKind::FAST_STUB));
    EXPECT_TRUE(checkInputs(maxArgs + 1U, ID::ArrayConstructor, BuiltinCallEntryKind::NATIVE_CPP));
    EXPECT_TRUE(checkInputs(1U, ID::ErrorConstructor, BuiltinCallEntryKind::NATIVE_CPP));
    EXPECT_TRUE(checkInputs(1U, ID::SharedUint8ArrayConstructor, BuiltinCallEntryKind::NATIVE_CPP));
}

HWTEST_F_L0(ArkSteedGraphVerifierTest, BuiltinConstructPlanRouting)
{
    using ID = kungfu::BuiltinsStubCSigns::ID;
    constexpr uint32_t maxArgs = CallKnownBuiltinVertex::MAX_FAST_STUB_WITH_ARGV_ARGS;

    // Non-Shared constructor stubs within MAX_FAST_STUB_WITH_ARGV_ARGS must route to FAST_STUB_WITH_ARGV.
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::Uint8ArrayConstructor, 0U),
              BuiltinCallEntryKind::FAST_STUB_WITH_ARGV);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::Uint8ArrayConstructor, 1U),
              BuiltinCallEntryKind::FAST_STUB_WITH_ARGV);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::BooleanConstructor, 1U),
              BuiltinCallEntryKind::FAST_STUB_WITH_ARGV);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::BigUint64ArrayConstructor, 1U),
              BuiltinCallEntryKind::FAST_STUB_WITH_ARGV);

    // 8 vs 9 arguments boundary split on ArrayConstructor.
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::ArrayConstructor, maxArgs),
              BuiltinCallEntryKind::FAST_STUB_WITH_ARGV);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::ArrayConstructor, maxArgs + 1U),
              BuiltinCallEntryKind::NATIVE_CPP);

    // Shared* (Sendable) constructors must remain optimizable but conservatively stay on NATIVE_CPP.
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::SharedArrayConstructor, 0U),
              BuiltinCallEntryKind::NATIVE_CPP);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::SharedSetConstructor, 0U),
              BuiltinCallEntryKind::NATIVE_CPP);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::SharedMapConstructor, 0U),
              BuiltinCallEntryKind::NATIVE_CPP);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::SharedUint8ArrayConstructor, 1U),
              BuiltinCallEntryKind::NATIVE_CPP);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(
                  ID::SharedBigUint64ArrayConstructor, 1U),
              BuiltinCallEntryKind::NATIVE_CPP);

    // Non-stub optimizable constructors must stay on NATIVE_CPP.
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::BigIntConstructor, 1U),
              BuiltinCallEntryKind::NATIVE_CPP);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::ObjectConstructor, 1U),
              BuiltinCallEntryKind::NATIVE_CPP);
    EXPECT_EQ(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::ErrorConstructor, 1U),
              BuiltinCallEntryKind::NATIVE_CPP);

    // Non-constructor boundary IDs (including ArkToolsHashCode right after the constructor range) must be rejected.
    EXPECT_FALSE(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::ArkToolsHashCode, 0U)
                     .has_value());
    EXPECT_FALSE(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::StringCharAt, 1U)
                     .has_value());
    EXPECT_FALSE(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::NUM_OF_BUILTINS_STUBS, 0U)
                     .has_value());
    EXPECT_FALSE(ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(ID::NONE, 0U).has_value());
}

}  // namespace panda::ecmascript::arksteed
