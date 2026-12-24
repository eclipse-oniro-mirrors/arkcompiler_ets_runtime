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

#include "ecmascript/arksteed/arksteed_graph_builder.h"
#include "ecmascript/arksteed/unittests/graph_builder_test_access.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <optional>
#include <sstream>
#include <type_traits>
#include <vector>

#include "ecmascript/accessor_data.h"
#include "ecmascript/arksteed/arksteed_cse.h"
#include "ecmascript/arksteed/arksteed_compile_info_facts.h"
#include "ecmascript/arksteed/arksteed_constant_folding.h"
#include "ecmascript/arksteed/arksteed_deopt_helper.h"
#include "ecmascript/arksteed/arksteed_graph.h"
#include "ecmascript/arksteed/arksteed_heap_broker.h"
#include "ecmascript/arksteed/arksteed_loop_effects.h"
#include "ecmascript/arksteed/arksteed_opcode.h"
#include "ecmascript/arksteed/arksteed_register_merge_state.h"
#include "ecmascript/arksteed/arksteed_safepoint_table.h"
#include "ecmascript/arksteed/arksteed_side_effect_classifier.h"
#include "ecmascript/arksteed/arksteed_write_barrier_value_kind_pass.h"
#include "ecmascript/base/bit_helper.h"
#include "ecmascript/base/number_helper.h"
#include "ecmascript/compiler/lazy_deopt_dependency.h"
#include "ecmascript/deoptimizer/deoptimizer.h"
#include "ecmascript/ecma_string-inl.h" // IWYU pragma: keep
#include "ecmascript/elements.h"
#include "ecmascript/frames.h"
#include "ecmascript/global_env_constants.h"
#include "ecmascript/ic/ic_handler.h"
#include "ecmascript/ic/ic_info.h"
#include "ecmascript/ic/profile_type_info.h"
#include "ecmascript/ic/profile_type_info_cell.h"
#include "ecmascript/ic/property_box.h"
#include "ecmascript/js_array.h"
#include "ecmascript/js_arraybuffer.h"
#include "ecmascript/js_arguments.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_function_kind.h"
#include "ecmascript/js_thread.h"
#include "ecmascript/js_typed_array.h"
#include "ecmascript/jspandafile/program_object.h"
#include "ecmascript/lexical_env.h"
#include "ecmascript/mem/mem.h"
#include "ecmascript/mem/barriers.h"
#include "ecmascript/method.h"
#include "ecmascript/module/js_module_manager.h"
#include "ecmascript/string/base_string.h"

namespace panda::ecmascript::arksteed {

namespace {
constexpr uint32_t CALL_ARG0 = 0;
constexpr uint32_t CALL_ARG1 = 1;
constexpr uint32_t CALL_ARG2 = CALL_ARG1 + 1;
constexpr uint32_t CALL_ARG3 = CALL_ARG2 + 1;

using BuiltinId = kungfu::BuiltinsStubCSigns::ID;

#define COUNT_BUILTIN_CONSTRUCTOR(name) + 1U
constexpr uint32_t BUILTIN_CONSTRUCTOR_STUB_COUNT = 0U BUILTINS_CONSTRUCTOR_STUB_LIST(COUNT_BUILTIN_CONSTRUCTOR);
#undef COUNT_BUILTIN_CONSTRUCTOR

constexpr uint32_t BUILTIN_CONSTRUCTOR_STUB_FIRST_ID =
    static_cast<uint32_t>(BuiltinId::BUILTINS_CONSTRUCTOR_STUB_FIRST);
constexpr uint32_t BUILTIN_CONSTRUCTOR_STUB_LAST_ID =
    BUILTIN_CONSTRUCTOR_STUB_FIRST_ID + BUILTIN_CONSTRUCTOR_STUB_COUNT - 1U;

bool CanOptimizeBuiltinConstructor(BuiltinId id)
{
    uint32_t builtinId = static_cast<uint32_t>(id);
    if (builtinId >= BUILTIN_CONSTRUCTOR_STUB_FIRST_ID && builtinId <= BUILTIN_CONSTRUCTOR_STUB_LAST_ID) {
        return true;
    }
    return id == BuiltinId::BigIntConstructor || id == BuiltinId::ObjectConstructor ||
           id == BuiltinId::ErrorConstructor;
}

BuiltinCallEntryKind GetBuiltinConstructEntryKind(BuiltinId id, uint32_t actualArgc)
{
    bool usesFastStubWithArgv = CallKnownBuiltinVertex::SupportsFastStubWithArgv(id) &&
                                actualArgc <= CallKnownBuiltinVertex::MAX_FAST_STUB_WITH_ARGV_ARGS;
    return usesFastStubWithArgv ? BuiltinCallEntryKind::FAST_STUB_WITH_ARGV
                                : BuiltinCallEntryKind::NATIVE_CPP;
}

kungfu::DeoptType GetBuiltinConstructorDeoptType(uint32_t globalEnvFieldIndex)
{
    switch (globalEnvFieldIndex) {
        case GlobalEnv::ARRAY_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTORARRAY;
        case GlobalEnv::OBJECT_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTOROBJECT;
        case GlobalEnv::FLOAT32_ARRAY_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTORFLOAT32ARRAY;
        case GlobalEnv::BOOLEAN_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTORBOOLEAN;
        case GlobalEnv::BUILTINS_MAP_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTORMAP;
        case GlobalEnv::BUILTINS_SET_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTORSET;
        case GlobalEnv::DATE_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTORDATE;
        case GlobalEnv::ERROR_FUNCTION_INDEX:
            return kungfu::DeoptType::NEWBUILTINCTORERROR;
        default:
            return kungfu::DeoptType::NEWBUILTINCTORFAIL1;
    }
}

template <class VertexT, class InputRange> void RecordInputUseReprHints(const InputRange &inputs)
{
    // Conversion builders record the requested representation, including when
    // they reuse an alternative. Return does not constrain Phi representation.
    if constexpr (std::is_same_v<VertexT, TaggedIntToI32Vertex> ||
                  std::is_same_v<VertexT, CheckedTaggedIntToI32Vertex> ||
                  std::is_same_v<VertexT, CheckedNumberToF64Vertex> ||
                  std::is_same_v<VertexT, TaggedNumberToF64Vertex> || std::is_same_v<VertexT, TaggedDoubleToF64Vertex> ||
                  std::is_same_v<VertexT, ReturnVertex>) {
        return;
    }
    for (ValueVertex *input : inputs) {
        auto *phi = input->TryCast<PhiVertex>();
        if (phi == nullptr) {
            continue;
        }
        UseRepresentation repr = UseRepresentation::TAGGED;
        if constexpr (std::is_same_v<VertexT, NumberToStringVertex>) {
            repr = UseRepresentation::TAGGED_FOR_NUMBER_TO_STRING;
        } else if constexpr (std::is_same_v<VertexT, U32ToTaggedNumberVertex>) {
            repr = UseRepresentation::UINT32;
        } else if (phi->IsInt32()) {
            repr = UseRepresentation::INT32;
        } else if (phi->IsFloat64()) {
            repr = UseRepresentation::FLOAT64;
        }
        phi->RecordUseReprHint(UseRepresentationSet(repr));
    }
}

class KnownBuiltinCallPlan {
public:
    KnownBuiltinCallPlan(uint32_t actualArgc, kungfu::BuiltinsStubCSigns::ID builtinId,
                         uint32_t globalEnvFieldIndex, BuiltinCallEntryKind entryKind,
                         ValueVertex *expectedMethodConstant)
        : actualArgc_(actualArgc), builtinId_(builtinId), globalEnvFieldIndex_(globalEnvFieldIndex),
          entryKind_(entryKind), expectedMethodConstant_(expectedMethodConstant)
    {
        ASSERT(expectedMethodConstant_ != nullptr);
    }

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    kungfu::BuiltinsStubCSigns::ID GetBuiltinId() const
    {
        return builtinId_;
    }

    uint32_t GetGlobalEnvFieldIndex() const
    {
        return globalEnvFieldIndex_;
    }

    BuiltinCallEntryKind GetEntryKind() const
    {
        return entryKind_;
    }

    ValueVertex *GetExpectedMethodConstant() const
    {
        ASSERT(expectedMethodConstant_ != nullptr);
        return expectedMethodConstant_;
    }

private:
    uint32_t actualArgc_;
    kungfu::BuiltinsStubCSigns::ID builtinId_;
    uint32_t globalEnvFieldIndex_;
    BuiltinCallEntryKind entryKind_;
    ValueVertex *expectedMethodConstant_;
};

class BuiltinConstructPlan {
public:
    BuiltinConstructPlan(uint32_t actualArgc, BuiltinId builtinId, uint32_t globalEnvFieldIndex)
        : actualArgc_(actualArgc), builtinId_(builtinId), globalEnvFieldIndex_(globalEnvFieldIndex)
    {}

    uint32_t GetActualArgc() const
    {
        return actualArgc_;
    }

    BuiltinId GetBuiltinId() const
    {
        return builtinId_;
    }

    uint32_t GetGlobalEnvFieldIndex() const
    {
        return globalEnvFieldIndex_;
    }

    BuiltinCallEntryKind GetEntryKind() const
    {
        return GetBuiltinConstructEntryKind(builtinId_, actualArgc_);
    }

private:
    uint32_t actualArgc_;
    BuiltinId builtinId_;
    uint32_t globalEnvFieldIndex_;
};

class KnownConstructPlan {
public:
    KnownConstructPlan(uint32_t expectedArgc, ValueVertex *target, ValueVertex *hclass, uint32_t size,
                       bool canAllocateDirectly, std::optional<bool> knownIsBase)
        : expectedArgc_(expectedArgc),
          target_(target),
          hclass_(hclass),
          size_(size),
          canAllocateDirectly_(canAllocateDirectly),
          knownIsBase_(knownIsBase)
    {}
    uint32_t GetExpectedParameterCount() const
    {
        return expectedArgc_;
    }
    ValueVertex *GetExpectedTargetConstant() const
    {
        return target_;
    }
    ValueVertex *GetHClass() const
    {
        return hclass_;
    }
    uint32_t GetObjectSize() const
    {
        return size_;
    }
    bool CanAllocateDirectly() const
    {
        return canAllocateDirectly_;
    }
    const std::optional<bool> &GetKnownIsBase() const
    {
        return knownIsBase_;
    }

private:
    uint32_t expectedArgc_;
    ValueVertex *target_;
    ValueVertex *hclass_;
    uint32_t size_;
    bool canAllocateDirectly_;
    std::optional<bool> knownIsBase_;
};

bool IsTaggedCallType(kungfu::VariableType type)
{
    kungfu::GateType gateType = type.GetGateType();
    return gateType == kungfu::GateType::TaggedValue() || gateType == kungfu::GateType::TaggedPointer() ||
           gateType == kungfu::GateType::TaggedNPointer();
}

bool MatchesCallSignatureType(const ValueVertex *value, kungfu::VariableType type)
{
    if (IsTaggedCallType(type)) {
        return value->IsTagged();
    }

    switch (type.GetMachineType()) {
        case kungfu::MachineType::NOVALUE:
        case kungfu::MachineType::ANYVALUE:
        case kungfu::MachineType::FLEX:
            return true;
        case kungfu::MachineType::ARCH:
        case kungfu::MachineType::I64:
            return value->IsInt64();
        case kungfu::MachineType::I1:
        case kungfu::MachineType::I8:
        case kungfu::MachineType::I16:
        case kungfu::MachineType::I32:
            return value->IsInt32() || value->IsUInt32() || value->IsInt64();
        case kungfu::MachineType::F32:
        case kungfu::MachineType::F64:
            return value->IsAnyFloat64();
    }
    return true;
}

void ValidateCommonStubCallArgs(Span<ValueVertex *const> inputs, CommonStubID id)
{
#ifndef NDEBUG
    const kungfu::CallSignature *signature = kungfu::CommonStubCSigns::Get(id);
    size_t actualCount = inputs.size();
    // Signature parameter 0 is glue, installed by the assembler from the glue
    // root register; the IR inputs map to signature parameters 1..N.
    size_t expectedCount = signature->GetParametersCount() - 1;
    if (actualCount != expectedCount) {
        LOG_ECMA(FATAL) << "ArkSteed CommonStub argument count mismatch, stub: " << signature->GetName()
                        << ", expected: " << expectedCount << " (signature " << signature->GetParametersCount()
                        << " minus glue), actual: " << actualCount;
        UNREACHABLE();
    }
    kungfu::VariableType *params = signature->GetParametersType();
    if (params == nullptr) {
        return;
    }
    const auto *inputArr = inputs.begin();
    for (size_t i = 0; i < expectedCount; ++i) {
        if (MatchesCallSignatureType(inputArr[i], params[i + 1])) {
            continue;
        }
        const char *reprName = ValueRepresentationName(inputArr[i]->GetValueRepresentation());
        LOG_ECMA(FATAL) << "ArkSteed CommonStub argument type mismatch, stub: " << signature->GetName()
                        << ", index: " << i
                        << ", expected machine type: " << MachineTypeToStr(params[i + 1].GetMachineType())
                        << ", actual representation: " << reprName;
        UNREACHABLE();
    }
#else
    (void)inputs;  // // No-op in Release build
    (void)id;
#endif
}

void ValidateCommonStubCallArgs(std::initializer_list<ValueVertex *> inputs, CommonStubID id)
{
    auto span = Span<ValueVertex *const> {inputs.begin(), inputs.size()};
    ValidateCommonStubCallArgs(span, id);
}

bool SupportsI32CheckedBinOp(BinaryOpKind kind)
{
    switch (kind) {
        case BinaryOpKind::ADD:
        case BinaryOpKind::SUB:
        case BinaryOpKind::MUL:
        case BinaryOpKind::DIV:
        case BinaryOpKind::MOD:
            return true;
        default:
            return false;
    }
}

bool SupportsF64BinOp(BinaryOpKind kind)
{
    switch (kind) {
        case BinaryOpKind::ADD:
        case BinaryOpKind::SUB:
        case BinaryOpKind::MUL:
        case BinaryOpKind::DIV:
            return true;
        default:
            return false;
    }
}

bool IsReferenceComparableRootValue(ValueVertex *node)
{
    if (node == nullptr) {
        return false;
    }
    auto *constant = node->TryCast<TaggedConstantVertex>();
    if (constant == nullptr) {
        return false;
    }
    JSTaggedValue tagged(constant->GetValue());
    return tagged.IsBoolean() || tagged.IsNull() || tagged.IsUndefined() || tagged.IsHole();
}

bool IsNullishRootValue(ValueVertex *node)
{
    ASSERT(node != nullptr);
    auto *constant = node->TryCast<TaggedConstantVertex>();
    if (constant == nullptr) {
        return false;
    }
    JSTaggedValue tagged(constant->GetValue());
    return tagged.IsNull() || tagged.IsUndefined();
}

bool IsReferenceComparableType(NodeInfo::NodeType type)
{
    using NodeType = NodeInfo::NodeType;
    constexpr NodeType referenceComparable =
        NodeInfo::UnionNodeType(NodeInfo::UnionNodeType(NodeType::NULL_OR_UNDEFINED, NodeType::BOOLEAN),
                                NodeInfo::UnionNodeType(NodeType::SYMBOL, NodeType::JS_RECEIVER));
    return NodeInfo::NodeTypeIs(type, referenceComparable);
}

bool StrictTypesCanBeEqual(NodeInfo::NodeType leftType, NodeInfo::NodeType rightType)
{
    if (NodeInfo::NodeTypeCanBe(NodeInfo::IntersectNodeType(leftType, rightType), NodeInfo::NodeType::UNKNOWN)) {
        return true;
    }
    return NodeInfo::NodeTypeCanBe(leftType, NodeInfo::NodeType::NUMBER) &&
           NodeInfo::NodeTypeCanBe(rightType, NodeInfo::NodeType::NUMBER);
}

template <typename InputFacts>
void RecordPhiType(CompileInfoFacts *facts, PhiVertex *phi, InputFacts inputFacts)
{
    NodeInfo::NodeType type = NodeInfo::NodeType::NONE;
    for (uint32_t i = 0, count = phi->GetInputCount(); i < count; ++i) {
        ASSERT(phi->GetInput(i) != nullptr);
        type = NodeInfo::UnionNodeType(type, inputFacts(i)->GetKnownType(phi->GetInput(i)));
    }
    if (type != NodeInfo::NodeType::UNKNOWN) {
        facts->EnsureType(phi, type);
    }
}
}  // namespace

// Condensed storage: [vA, vA, vA, vB, vB, vB, vB, vB, vB, vC, vC, vC, vC]
//                 => [(vA, 3),    (vB, 6),                (vC, 4)]
struct GraphBuilder::CatchBlockInputData {
    struct InputEntry {
        ValueVertex *vertex;
        uint32_t count;
    };

    uint32_t totalCount;
    const kungfu::BitSet *liveIn;
    // inputs[i] = List of inputs for the i-th live-in virtual register
    ChunkVector<ChunkVector<InputEntry>> inputs;
    // Merge from all the vertices whose exceptions may be caught here
    CompileInfoFacts *facts;

    explicit CatchBlockInputData(const kungfu::BitSet &liveIn, Chunk *chunk)
        : totalCount(0), liveIn(&liveIn), inputs(chunk), facts(nullptr)
    {
        size_t numLive = liveIn.Count();
        inputs.reserve(numLive);
        for (size_t i = 0; i < numLive; i++) {
            inputs.emplace_back(chunk);
        }
    }

    // Returns the index of this catch predecessor
    uint32_t AddCatchPredecessor(const SharedBCFrameState frameState, ValueVertex *alt)
    {
        VRegIDType liveIndex = 0;
        // -1: Skips acc, which will be overwritten by the exception object
        for (VRegIDType i = 0, n = frameState.NumVRegs(); i < n - 1; i++) {
            if (!liveIn->TestBit(i)) {
                continue;
            }
            ValueVertex *value = frameState.Get(i);
            if (value == nullptr) {
                value = alt;
            }
            auto &curInputList = inputs[liveIndex++];
            if (curInputList.empty() || curInputList.back().vertex != value) {
                curInputList.push_back({.vertex = value, .count = 1});
            } else {
                curInputList.back().count += 1;
            }
        }
        uint32_t curInputIndex = totalCount;
        totalCount += 1;
        return curInputIndex;
    }

    void AddCompileInfoFacts(const CompileInfoFacts &incoming)
    {
        if (facts == nullptr) {
            facts = incoming.Clone();
            return;
        }
        facts->Merge(incoming);
    }
};

struct GraphBuilder::InheritedCatchContext {
    BB *block {nullptr};
    CatchBlockInputData *inputs {nullptr};
    SharedBCFrameState callerFrame;
    bool exceptionLazyDeopt {false};

    InheritedCatchContext(BB *block, CatchBlockInputData *inputs,
                          SharedBCFrameState callerFrame, bool exceptionLazyDeopt, Chunk *chunk)
        : block(block),
          inputs(inputs),
          callerFrame(callerFrame.Snapshot(chunk)),
          exceptionLazyDeopt(exceptionLazyDeopt)
    {
        ASSERT(exceptionLazyDeopt ? block == nullptr && inputs == nullptr
                                  : block != nullptr && inputs != nullptr);
    }
};

struct GraphBuilder::LocalClosureInfo {
    uint16_t methodConstPoolIndex {0};

    explicit LocalClosureInfo(uint16_t methodConstPoolIndex)
        : methodConstPoolIndex(methodConstPoolIndex)
    {}
};

GraphBuilder::GraphBuilder(JSThread *compilerThread,
                           Graph *destGraph,
                           BytecodePreprocessor *preproc,
                           BytecodeAnalysis *analysis,
                           bool isOsr,
                           const ArkSteedInlinedCallerFrame *parentDeoptFrame)
    : graph_(destGraph),
      compilerThread_(compilerThread),
      preproc_(preproc),
      analysis_(analysis),
      parentDeoptFrame_(parentDeoptFrame),
      pgoContext_(compilerThread,
                  preproc->GetEnv(),
                  preproc->GetCompilationUnit()->GetConstantPoolMethodOffset(),
                  preproc->GetCompilationUnit()->GetProfileTypeInfo()),
      numLocal_(preproc->GetNumLocalVRegs()),
      numParams_(preproc->GetNumParamVRegs()),
      isOsr_(isOsr),
      enableCse_(preproc->GetEnv()->GetJSOptions().GetCompilerArkSteedEnableCse()),
      chunk_(preproc->GetChunk()),
      blocks_(preproc->GetNumLiveBasicBlocks(), preproc->GetChunk()),
      exitBlocks_(preproc->GetNumLiveBasicBlocks(), preproc->GetChunk()),
      compileInfoFacts_(preproc->GetNumLiveBasicBlocks(), preproc->GetChunk()),
      catchBlockInputs_(preproc->GetNumLiveBasicBlocks(), preproc->GetChunk()),
      localClosureInfos_(preproc->GetChunk()),
      inlineActualArguments_(preproc->GetChunk()),
      inlineReturnValues_(preproc->GetChunk()),
      outgoingBlockStates_(preproc->GetChunk()),
      loopHeadersToPeel_(preproc->GetNumLiveBasicBlocks(), preproc->GetChunk()),
      handledSourceBlocks_(preproc->GetNumLiveBasicBlocks(), preproc->GetChunk()),
      loopEffectsStack_(preproc->GetChunk()),
      loopExitEdges_(preproc->GetChunk())
{
    ArkSteedCompilationUnit *unit = preproc_->GetCompilationUnit();
    ASSERT(unit->IsTopLevel() ? parentDeoptFrame_ == nullptr : parentDeoptFrame_ != nullptr);
    ASSERT(parentDeoptFrame_ == nullptr || parentDeoptFrame_->GetCompilationUnit() == unit->GetCaller());
}

ArkSteedCompileStatusCode GraphBuilder::Run()
{
    ASSERT(preproc_->GetNumLiveBasicBlocks() > 0);
    ASSERT(preproc_->GetCompilationUnit()->IsTopLevel());
    DebugLog();
    InitializeLoopPeeling();

    SharedBCFrameState frameState(preproc_->GetNumVRegs(), nullptr, chunk_);
    InitializeStartBlock(frameState);
    return BuildBody(frameState);
}

bool GraphBuilder::RunInline(BB *callerBlock,
                             CompileInfoFacts *callerFacts,
                             const ChunkVector<ValueVertex *> &arguments,
                             uint32_t actualArgc,
                             InlineBuildResult *result)
{
    ASSERT(preproc_->GetNumLiveBasicBlocks() > 0);
    ASSERT(!preproc_->GetCompilationUnit()->IsTopLevel());
    ASSERT(callerBlock != nullptr && callerBlock->GetControlVertex() == nullptr);
    ASSERT(callerFacts != nullptr);
    ASSERT(arguments.size() == actualArgc + FIXED_PARAM_VREG_COUNT);
    ASSERT(result != nullptr);
    DebugLog();

    SharedBCFrameState frameState(preproc_->GetNumVRegs(), nullptr, chunk_);
    InitializeInlineStartBlock(frameState, callerBlock, callerFacts, arguments, actualArgc);
    // An inlinee hole is normalized to undefined: the caller graph is already
    // modified, so keep building and do not propagate the failure.
    static_cast<void>(BuildBody(frameState));

    if (inlineReturnValues_.empty()) {
        ASSERT(inlineTerminalBlock_ != nullptr);
        result->exitBlock = inlineTerminalBlock_;
        return true;
    }
    ValueVertex *returnValue = inlineReturnValues_.front();
    if (inlineReturnValues_.size() > 1) {
        returnValue = NewPhiVertexWith(inlineExitBlock_, inlineReturnValues_, AccIndex());
    }
    ASSERT(inlineExitFacts_ != nullptr);
    result->exitBlock = inlineExitBlock_;
    result->returnValue = returnValue;
    result->facts = inlineExitFacts_;
    result->hasNormalReturn = true;
    return true;
}

ArkSteedCompileStatusCode GraphBuilder::BuildBody(SharedBCFrameState frameState)
{
    ArkSteedCompileStatusCode status = ArkSteedCompileStatusCode::OK;
    RecordOutgoingBlockState(0, frameState);

    // 1 : Skips the start block (which is initialized before)
    for (uint32_t i = 1, n = preproc_->GetNumLiveBasicBlocks(); i < n; i++) {
        if (handledSourceBlocks_[i] != 0) {
            continue;
        }
        if (loopHeadersToPeel_[i] && blocks_[i] != nullptr) {
            const BytecodeLoopInfo *loop = preproc_->TryGetLoopInfo(preproc_->GetBasicBlockByRPO(i));
            auto nextStatus = BuildPeeledLoop(loop);
            if (status == ArkSteedCompileStatusCode::OK) {
                status = nextStatus;
            }
            continue;
        }
        if (blocks_[i] == nullptr) {
            ProcessDeadBasicBlock(i);
            continue;
        }
        frameState.Reset(nullptr);
        auto nextStatus = ProcessBasicBlock(frameState, i);
        if (status == ArkSteedCompileStatusCode::OK) {
            status = nextStatus;
        }
        RecordOutgoingBlockState(i, frameState);
    }
    SynchronizeLoopEffects(nullptr);
    return status;
}

BB *&GraphBuilder::BlockAt(uint32_t rpoIndex)
{
    return blocks_[rpoIndex];
}

BB *&GraphBuilder::ExitBlockAt(uint32_t rpoIndex)
{
    return exitBlocks_[rpoIndex];
}

CompileInfoFacts *&GraphBuilder::CompileInfoFactsAt(uint32_t rpoIndex)
{
    return compileInfoFacts_[rpoIndex];
}

const GraphBuilder::OutgoingBlockState &GraphBuilder::GetOutgoingBlockState(BB *block) const
{
    auto it = outgoingBlockStates_.find(block);
    ASSERT(it != outgoingBlockStates_.end());
    return it->second;
}

GraphBuilder::CatchBlockInputData *&GraphBuilder::CatchBlockInputsAt(uint32_t rpoIndex)
{
    return catchBlockInputs_[rpoIndex];
}

void GraphBuilder::BeginLoopEffects(const BytecodeLoopInfo *loop)
{
    BB *header = BlockAt(loop->header->rpoIndex);
    LoopEffects *effects = header == nullptr ? nullptr : header->GetLoopEffects();
    if (effects == nullptr) {
        effects = chunk_->New<LoopEffects>(chunk_);
    }
    loopEffectsStack_.push_back(LoopEffectScope {loop, effects});
    if (header != nullptr) {
        for (PhiVertex *phi : header->GetPhis()) {
            phi->SetInLoopScope(true);
        }
    }
}

LoopEffects *GraphBuilder::EndLoopEffects()
{
    ASSERT(!loopEffectsStack_.empty());
    LoopEffectScope scope = loopEffectsStack_.back();
    loopEffectsStack_.pop_back();
    BB *header = BlockAt(scope.source->header->rpoIndex);
    if (header != nullptr && header->IsLoopHeader()) {
        header->SetLoopEffects(scope.effects);
        for (PhiVertex *phi : header->GetPhis()) {
            phi->SetInLoopScope(false);
        }
    }
    if (LoopEffects *outer = CurrentLoopEffects()) {
        outer->Merge(*scope.effects);
    }
    return scope.effects;
}

void GraphBuilder::SynchronizeLoopEffects(const BytecodeLoopInfo *loop)
{
    while (!loopEffectsStack_.empty()) {
        const BytecodeLoopInfo *parent = loop;
        while (parent != nullptr && parent != loopEffectsStack_.back().source) {
            parent = parent->parent;
        }
        if (parent != nullptr) {
            break;
        }
        EndLoopEffects();
    }
    if (loop != nullptr && (loopEffectsStack_.empty() || loopEffectsStack_.back().source != loop)) {
        SynchronizeLoopEffects(loop->parent);
        BeginLoopEffects(loop);
    }
}

void GraphBuilder::InitializeLoopPeeling()
{
    constexpr uint32_t MAX_LOOP_SIZE = 400;
    constexpr uint32_t MAX_CUMULATIVE_SIZE = 900;
    uint64_t cumulativeSize = 0;
    for (const BytecodeLoopInfo *loop : preproc_->GetLoopInfos()) {
        uint32_t loopSize = loop->BytecodeSize();
        if (!IsEligibleForLoopPeeling(loop) || loopSize >= MAX_LOOP_SIZE ||
            cumulativeSize + loopSize >= MAX_CUMULATIVE_SIZE) {
            continue;
        }

        loopHeadersToPeel_[loop->header->rpoIndex] = 1;
        cumulativeSize += loopSize;
    }
}

bool GraphBuilder::IsEligibleForLoopPeeling(const BytecodeLoopInfo *loop) const
{
    if (!loop->innermost || loop->resumable || isOsr_) {
        return false;
    }
    // CanonicalizeLoopsDFS has already merged multiple entries and backedges.
    ASSERT(loop->header != nullptr && loop->preheader != nullptr && loop->latch != nullptr);
    ASSERT(!loop->members.empty());
    ASSERT(loop->header->jumpPredecessors.size() == 2);  // 2: loop entry and latch backedge
    ASSERT(loop->latch->jumpBlock == loop->header);
    ASSERT(loop->preheader->rpoIndex < loop->header->rpoIndex);
    uint32_t firstBytecodeSize = static_cast<uint32_t>(preproc_->GetBytecode(loop->header->startBcIndex)->GetSize());
    return loop->loopStartOffset + firstBytecodeSize < loop->loopEndOffset;
}

void GraphBuilder::RecordOutgoingBlockState(uint32_t rpoIndex, SharedBCFrameState frameState)
{
    BB *exit = ExitBlockAt(rpoIndex);
    if (exit == nullptr || CompileInfoFactsAt(rpoIndex) == nullptr) {
        return;
    }
    CondensedBCFrameState condensed(frameState, analysis_->GetLiveOutOfBlock(rpoIndex), chunk_);
    outgoingBlockStates_[exit] = OutgoingBlockState {
        .frameState = condensed,
        .facts = CompileInfoFactsAt(rpoIndex),
    };
}

void GraphBuilder::FinalizeLoopExitEdges(uint32_t sourceRpoIndex)
{
    BB *sourceExit = ExitBlockAt(sourceRpoIndex);
    if (sourceExit == nullptr) {
        return;
    }
    const OutgoingBlockState &outgoing = GetOutgoingBlockState(sourceExit);
    for (const LoopExitEdge &edge : loopExitEdges_) {
        if (edge.sourceRpoIndex != sourceRpoIndex) {
            continue;
        }
        ASSERT(edge.landing->GetControlVertex() == nullptr);
        FinishBlockWithJump(edge.landing, edge.target);
        outgoingBlockStates_[edge.landing] = outgoing;
    }
}

BB *GraphBuilder::GetOrCreateLoopExitLanding(uint32_t sourceRpoIndex, uint32_t targetRpoIndex, BB *target)
{
    ASSERT(activePeeledLoop_ != nullptr && target != nullptr);
    const BasicBlockInfo *source = preproc_->GetBasicBlockByRPO(sourceRpoIndex);
    if (!source->IsConditionalJump()) {
        return target;
    }
    auto existing = std::find_if(loopExitEdges_.begin(), loopExitEdges_.end(),
                                 [sourceRpoIndex, targetRpoIndex](const LoopExitEdge &edge) {
                                     return edge.sourceRpoIndex == sourceRpoIndex &&
                                            edge.targetRpoIndex == targetRpoIndex;
                                 });
    if (existing != loopExitEdges_.end()) {
        ASSERT(existing->target == target);
        return existing->landing;
    }

    BB *landing = NewBlock();
    loopExitEdges_.push_back(LoopExitEdge {sourceRpoIndex, targetRpoIndex, landing, target});
    return landing;
}

void GraphBuilder::ResetLoopBuildState(const BytecodeLoopInfo *loop)
{
    // Already emitted blocks and outgoing states remain alive. Only the source-to-build
    // lookup is reset, including internal catch merges; exits outside the loop are shared.
    for (const BasicBlockInfo *block : loop->members) {
        uint32_t index = block->rpoIndex;
        blocks_[index] = nullptr;
        exitBlocks_[index] = nullptr;
        compileInfoFacts_[index] = nullptr;
        catchBlockInputs_[index] = nullptr;
    }
    loopExitEdges_.clear();
}

ArkSteedCompileStatusCode GraphBuilder::BuildPeeledLoop(const BytecodeLoopInfo *loop)
{
    ASSERT(loop != nullptr && activePeeledLoop_ == nullptr);
    ArkSteedCompileStatusCode status = ArkSteedCompileStatusCode::OK;
    SynchronizeLoopEffects(loop->parent);
    activePeeledLoop_ = loop;
    loopPeelingStage_ = LoopPeelingStage::PEELED_ITERATION;
    SharedBCFrameState frameState(preproc_->GetNumVRegs(), nullptr, chunk_);
    do {
        nextLoopHeader_ = nullptr;
        optimisticHeaderFacts_ = nullptr;
        BeginLoopEffects(loop);
        for (const BasicBlockInfo *block : loop->members) {
            uint32_t index = block->rpoIndex;
            if (BlockAt(index) == nullptr) {
                if (loopPeelingStage_ == LoopPeelingStage::CONSERVATIVE_LOOP) {
                    ProcessDeadBasicBlock(index);
                }
                continue;
            }
            frameState.Reset(nullptr);
            auto nextStatus = ProcessBasicBlock(frameState, index);
            if (status == ArkSteedCompileStatusCode::OK) {
                status = nextStatus;
            }
            RecordOutgoingBlockState(index, frameState);
            FinalizeLoopExitEdges(index);
        }
        LoopEffects *effects = EndLoopEffects();
        if (nextLoopHeader_ == nullptr) {
            // A compatible backedge closed the loop, or all paths exited.
            if (loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP &&
                BlockAt(loop->header->rpoIndex)->IsLoopHeader() &&
                BlockAt(loop->header->rpoIndex)->PredecessorCount() == 1) {
                TurnOptimisticLoopIntoPeeledIteration();
            }
            break;
        }
        ASSERT(loopPeelingStage_ == LoopPeelingStage::PEELED_ITERATION ||
               loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP);
        if (loopPeelingStage_ == LoopPeelingStage::PEELED_ITERATION) {
            peeledLoopEffects_ = effects;
        }
        ResetLoopBuildState(loop);
        BlockAt(loop->header->rpoIndex) = nextLoopHeader_;
        loopPeelingStage_ = loopPeelingStage_ == LoopPeelingStage::PEELED_ITERATION
            ? LoopPeelingStage::OPTIMISTIC_LOOP : LoopPeelingStage::CONSERVATIVE_LOOP;
    } while (true);

    for (const BasicBlockInfo *block : loop->members) {
        handledSourceBlocks_[block->rpoIndex] = 1;
    }
    loopExitEdges_.clear();
    activePeeledLoop_ = nullptr;
    loopPeelingStage_ = LoopPeelingStage::NONE;
    peeledLoopEffects_ = nullptr;
    optimisticHeaderFacts_ = nullptr;
    nextLoopHeader_ = nullptr;
    currentSourceRpoIndex_ = BytecodePreprocessor::NULL_INDEX;
    return status;
}

bool GraphBuilder::IsOptimisticBackedgeCompatible(SharedBCFrameState frameState, CompileInfoFacts *facts) const
{
    ASSERT(activePeeledLoop_ != nullptr && optimisticHeaderFacts_ != nullptr && facts != nullptr);
    BB *header = blocks_[activePeeledLoop_->header->rpoIndex];
    if (!facts->IsCompatibleWithLoopHeader(*optimisticHeaderFacts_, header)) {
        return false;
    }
    for (PhiVertex *phi : header->GetPhis()) {
        NodeInfo::NodeType expected = optimisticHeaderFacts_->GetKnownType(phi);
        ValueVertex *backedgeValue = frameState.Get(phi->GetOwner().GetId());
        NodeInfo::NodeType actual = facts->GetKnownType(backedgeValue);
        if (!NodeInfo::NodeTypeIs(actual, expected)) {
            return false;
        }
    }
    return true;
}

void GraphBuilder::TurnOptimisticLoopIntoPeeledIteration()
{
    ASSERT(activePeeledLoop_ != nullptr && loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP);
    BB *header = BlockAt(activePeeledLoop_->header->rpoIndex);
    header->SetIsLoopHeader(false);
    header->SetLoopEffects(nullptr);
    for (PhiVertex *phi : header->GetPhis()) {
        phi->ReduceToSinglePredecessor();
    }
}

JumpLoopVertex *GraphBuilder::FinishLoopBackedge(
    BB *owner, SharedBCFrameState frameState, CompileInfoFacts *facts, uint32_t targetRpoIndex,
    const EagerDeoptimizableMixin::EagerDeoptFrameState *phiUntaggingFrameState, uint32_t bytecodeOffset)
{
    if (activePeeledLoop_ == nullptr) {
        NewVertex<LoopSafepointPollVertex>(owner, {});
        return FinishBlockWithJumpLoop(owner, ActivateNonCatchBlock(targetRpoIndex));
    }
    ASSERT(activePeeledLoop_->header->rpoIndex == targetRpoIndex);
    if (loopPeelingStage_ == LoopPeelingStage::PEELED_ITERATION ||
        (loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP &&
         !IsOptimisticBackedgeCompatible(frameState, facts))) {
        if (loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP) {
            TurnOptimisticLoopIntoPeeledIteration();
        }
        nextLoopHeader_ = NewBlock();
        FinishBlockWithJump(owner, nextLoopHeader_);
        return nullptr;
    }
    NewVertex<LoopSafepointPollVertex>(owner, {});
    JumpLoopVertex *jump = FinishBlockWithJumpLoop(owner, BlockAt(targetRpoIndex));
    if (jump->Target()->HasPeeledIteration() && phiUntaggingFrameState != nullptr) {
        jump->SetPhiUntaggingFrameState(chunk_, *phiUntaggingFrameState, bytecodeOffset);
    }
    return jump;
}

void GraphBuilder::DebugLog()
{
#ifndef NDEBUG
    if (!common::Log::LogIsLoggable(Level::DEBUG, Component::COMPILER)) {
        return;
    }
    LOG_COMPILER(DEBUG) << "arksteed::GraphBuilder: Starts graph building with "
                           "NumLocalVRegs = " << numLocal_ << ", NumParamVRegs = " << numParams_;
    std::string dumpStr = preproc_->Dump();
    std::istringstream preprocStream(dumpStr);
    std::string line;
    while (std::getline(preprocStream, line)) {
        LOG_COMPILER(DEBUG) << line;
    }
    dumpStr = analysis_->Dump();
    std::istringstream analysisStream(dumpStr);
    while (std::getline(analysisStream, line)) {
        LOG_COMPILER(DEBUG) << line;
    }
#endif
}

void GraphBuilder::InitializeStartBlock(SharedBCFrameState frameState)
{
    undefinedValue_ = graph_->GetTaggedConstant(JSTaggedValue::VALUE_UNDEFINED);

    compileInfoFacts_[0] = chunk_->New<CompileInfoFacts>(chunk_);
    compileInfoFacts_[0]->EnsureType(undefinedValue_, NodeInfo::NodeType::UNDEFINED);

    blocks_[0] = BB::New(chunk_);
    methodSafepointPoll_ = NewBootstrapVertex<MethodSafepointPollVertex>(blocks_[0], {});

    JitCompilationEnv *env = preproc_->GetEnv();
    uint32_t codeSize = MethodLiteral::GetCodeSize(env->GetJSPandaFile(), env->GetMethodLiteral()->GetMethodId());
    constexpr uint32_t POLLS_GC_BYTECODE_LIMIT = 256;
    if (codeSize > POLLS_GC_BYTECODE_LIMIT) {
        methodSafepointPoll_->SetPollsGC(true);
    }

    // Caller argument descriptors use the shared FP-slot layout in frames.h.
    initialActualArgc_ = NewBootstrapVertex<InitialValueVertex>(blocks_[0], {}, ACTUAL_ARGC_FP_SLOT_INDEX);
    for (uint32_t i = 0, n = numParams_; i < n; i++) {
        int32_t slotIndex = static_cast<int32_t>(i + CALL_TARGET_FP_SLOT_INDEX);
        auto *v = NewBootstrapVertex<InitialValueVertex>(blocks_[0], {}, slotIndex);
        graph_->AddParameter(v);
        frameState.Set(VRegOfParam(numLocal_, i), v);
        if (i == CALL_TARGET_PARAM_INDEX) {
            ASSERT(slotIndex == CALL_TARGET_FP_SLOT_INDEX);
            initialCallTarget_ = v;
        }
    }
    ASSERT(initialCallTarget_ != nullptr);
    actualArgc_ = NewBootstrapVertex<ActualArgcVertex>(blocks_[0], {});
    taggedActualArgc_ = NewBootstrapVertex<I32ToTaggedIntVertex>(blocks_[0], {actualArgc_});

    // -3 : Fixed header lexicalEnv is at slot -3 in word units.
    initialLexicalEnv_ = NewBootstrapVertex<InitialValueVertex>(blocks_[0], {}, -3);
    frameState.SetLexicalEnv(initialLexicalEnv_);
    if (!isOsr_ && GetOptions()->GetCompilerArkSteedPrintMethodName()) {
        // E1 execution marker: emit a single CallRuntime PrintMethodName vertex in the
        // method entry block for ordinary (non-OSR) compilations. The argument is the
        // existing function-object value (initialCallTarget_) with no extra countable
        // operations; the stub logs `>>> Running method: <record>.<method>` on each
        // activation of the generated code.
        NewBootstrapVertex<CallRuntimeVertex>(blocks_[0], {initialCallTarget_}, RTSTUB_ID(PrintMethodName),
                                     SideEffectKind::SAFE_CALL);
    }
    FinishBlockWithJump(blocks_[0], ActivateNonCatchBlock(1));
    exitBlocks_[0] = blocks_[0];
}

void GraphBuilder::InitializeInlineStartBlock(SharedBCFrameState frameState,
                                              BB *callerBlock,
                                              CompileInfoFacts *callerFacts,
                                              const ChunkVector<ValueVertex *> &arguments,
                                              uint32_t actualArgc)
{
    undefinedValue_ = graph_->GetTaggedConstant(JSTaggedValue::VALUE_UNDEFINED);

    blocks_[0] = callerBlock;
    // No MethodSafepointPollVertex here: inlined bodies share the caller's frame
    // and rely on the enclosing method's entry poll for the stack check.
    compileInfoFacts_[0] = callerFacts->Clone();
    compileInfoFacts_[0]->EnsureType(undefinedValue_, NodeInfo::NodeType::UNDEFINED);

    frameState.Reset(undefinedValue_);
    inlineActualArguments_.assign(arguments.begin() + FIXED_PARAM_VREG_COUNT, arguments.end());
    for (VRegIDType i = 0; i < numParams_; ++i) {
        ValueVertex *value = i < arguments.size() ? arguments[i] : undefinedValue_;
        frameState.Set(VRegOfParam(numLocal_, i), value);
    }

    uint32_t totalArgc = actualArgc + NUM_MANDATORY_JSFUNC_ARGS;
    actualArgc_ = graph_->GetInt32Constant(static_cast<int32_t>(totalArgc));
    initialActualArgc_ = actualArgc_;
    taggedActualArgc_ = graph_->GetTaggedConstant(JSTaggedValue(static_cast<int32_t>(totalArgc)).GetRawData());

    ValueVertex *target = arguments[CALL_TARGET_PARAM_INDEX];
    initialLexicalEnv_ = NewVertex<LoadTaggedFieldVertex>(
        compileInfoFacts_[0], callerBlock, {target}, static_cast<int32_t>(JSFunction::LEXICAL_ENV_OFFSET));
    frameState.SetLexicalEnv(initialLexicalEnv_);
    frameState.SetAcc(undefinedValue_);

    BB *inlineEntry = NewBlock();
    blocks_[0] = inlineEntry;
    FinishBlockWithJump(callerBlock, inlineEntry);
    FinishBlockWithJump(inlineEntry, ActivateNonCatchBlock(1));
    exitBlocks_[0] = inlineEntry;
}

void GraphBuilder::FinishInlineReturn(BB *returnBlock, ValueVertex *returnValue, CompileInfoFacts *returnFacts)
{
    if (inlineExitBlock_ == nullptr) {
        inlineExitBlock_ = NewBlock();
    }
    ASSERT(returnBlock != nullptr && returnBlock->GetControlVertex() == nullptr);
    ASSERT(returnValue != nullptr && returnFacts != nullptr);
    FinishBlockWithJump(returnBlock, inlineExitBlock_);
    inlineReturnValues_.push_back(returnValue);
    if (inlineExitFacts_ == nullptr) {
        inlineExitFacts_ = returnFacts->Clone();
    } else {
        inlineExitFacts_->Merge(*returnFacts);
    }
}

void GraphBuilder::ProcessDeadBasicBlock(uint32_t rpoIndex)
{
    const BasicBlockInfo *bcBlock = preproc_->GetBasicBlockByRPO(rpoIndex);
    if (!bcBlock->IsEndOfLoop()) {
        return;
    }
    BB *latch = FinishDeadLoopBackEdge(BlockAt(bcBlock->jumpBlock->rpoIndex));
    BlockAt(rpoIndex) = latch;
    ExitBlockAt(rpoIndex) = latch;
}

BB *GraphBuilder::FinishDeadLoopBackEdge(BB *header)
{
    // A peeled copy still has a bytecode loop header, but its IR entry is an ordinary block.
    if (header == nullptr || !header->IsLoopHeader()) {
        return nullptr;
    }
    // A real loop needs a structural backedge to complete its phis and close the loop in liveness.
    BB *latch = BB::New(chunk_);
    FinishBlockWithJumpLoop(latch, header);
    for (PhiVertex *phi : header->GetPhis()) {
        ASSERT(phi->GetInputCount() == 2);  // 2 : Two jumpPredecessors: one is entry, the other is loop-back
        phi->SetInput(1, undefinedValue_);
        // The synthetic backedge is unreachable, but its input must still
        // satisfy the completed Phi's type until dead CFG edges are removed.
        phi->SetType(UnionNodeType(phi->GetPostLoopType(), NodeType::UNDEFINED));
        phi->SetIsUnmergedLoopPhi(false);
    }
    return latch;
}

ArkSteedCompileStatusCode GraphBuilder::ProcessBasicBlock(SharedBCFrameState frameState, uint32_t rpoIndex)
{
    const BasicBlockInfo *bcBlock = preproc_->GetBasicBlockByRPO(rpoIndex);
    currentSourceRpoIndex_ = rpoIndex;
    bool isAcyclicLoopCopy = activePeeledLoop_ != nullptr && loopPeelingStage_ == LoopPeelingStage::PEELED_ITERATION;
    if (activePeeledLoop_ == nullptr) {
        const BasicBlockInfo *header = bcBlock->IsLoopHeader() ? bcBlock : bcBlock->loopHeaderBlock;
        SynchronizeLoopEffects(preproc_->TryGetLoopInfo(header));
    }
    if (bcBlock->IsCatchBlockHeader()) {
        // The catch block may have been activated (e.g. by BuildInlineCatchContext for an
        // inlined call) while every throwable vertex of the try region was later replaced by a
        // deopt on its cold path, so no exception predecessor ever landed on it. Nothing can
        // jump into it in compiled code: treat it as dead. The block is dropped before any
        // vertex is emitted into it, so it never enters the graph.
        if (catchBlockInputs_[rpoIndex]->totalCount == 0) {
            blocks_[rpoIndex] = nullptr;
            ProcessDeadBasicBlock(rpoIndex);
            return ArkSteedCompileStatusCode::OK;
        }
        ProcessCatchBlockHead(frameState, rpoIndex);
        return ArkSteedCompileStatusCode::OK;
    }
    InitCompileInfoFacts(rpoIndex);
    if (bcBlock->IsLoopHeader() && !isAcyclicLoopCopy) {
        BlockAt(rpoIndex)->SetIsLoopHeader(true);
        BlockAt(rpoIndex)->SetHasPeeledIteration(activePeeledLoop_ != nullptr);
    }
    ArkSteedCompileStatusCode status = (bcBlock->IsLoopHeader() && !isAcyclicLoopCopy)
        ? InitFrameStateForLoopHeader(frameState, rpoIndex)
        : InitFrameState(frameState, rpoIndex);
    if (graph_->IsPhiUntaggingEnabled() && graph_->IsSpeculativePhiHoistingEnabled() &&
        BlockAt(rpoIndex)->IsLoopHeader()) {
        AttachLoopEntryCheckpoint(frameState, rpoIndex);
    }

    if (bcBlock->IsLoopHeader() && loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP) {
        optimisticHeaderFacts_ = CompileInfoFactsAt(rpoIndex)->Clone();
    }

    if (bcBlock->IsSynthetic()) {
        // Edge-split block, etc. No bytecode inside.
        if (bcBlock->IsEndOfLoop()) {
            FinishLoopBackedge(BlockAt(rpoIndex), frameState, CompileInfoFactsAt(rpoIndex),
                               bcBlock->jumpBlock->rpoIndex);
        } else {
            BB *target = ActivateNonCatchBlock(bcBlock->jumpBlock->rpoIndex);
            FinishBlockWithJump(BlockAt(rpoIndex), target);
        }
        ExitBlockAt(rpoIndex) = BlockAt(rpoIndex);
    } else {
        ExitBlockAt(rpoIndex) = VisitBytecodesOfBasicBlock(frameState, rpoIndex, &CompileInfoFactsAt(rpoIndex));
    }
    ControlVertex *control = exitBlocks_[rpoIndex]->GetControlVertex();
    if (!preproc_->GetCompilationUnit()->IsTopLevel() && control != nullptr &&
        (control->Is<ThrowVertex>() || control->Is<DeoptVertex>())) {
        inlineTerminalBlock_ = exitBlocks_[rpoIndex];
    }
    if (bcBlock->IsEndOfLoop()) {
        if (control->IsTerminalControlVertex()) {
            // An optimistic loop ending in deopt is converted to a peeled iteration.
            if (!(control->Is<DeoptVertex>() && loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP)) {
                FinishDeadLoopBackEdge(BlockAt(bcBlock->jumpBlock->rpoIndex));
            }
        } else if (control->Is<JumpLoopVertex>()) {
            WriteBackFrameStateToLoopHeader(frameState, rpoIndex);
        } else {
            ASSERT(isAcyclicLoopCopy || (activePeeledLoop_ != nullptr &&
                   loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP && nextLoopHeader_ != nullptr));
        }
    }
    return status;
}

void GraphBuilder::ProcessCatchBlockHead(SharedBCFrameState frameState, uint32_t rpoIndex)
{
    BlockAt(rpoIndex)->SetIsExceptionHandler(true);
    InitCompileInfoFactsForCatchBlock(rpoIndex);
    InitFrameStateForCatchBlockHeader(frameState, rpoIndex);

    const BasicBlockInfo *bcBlock = preproc_->GetBasicBlockByRPO(rpoIndex);
    ASSERT(bcBlock->jumpBlock != nullptr && !bcBlock->jumpBlock->IsSynthetic());

    // Catch block header is always synthetic. Only an unconditional jump.
    ASSERT(bcBlock->IsJump());
    FinishBlockWithJump(BlockAt(rpoIndex), ActivateNonCatchBlock(bcBlock->jumpBlock->rpoIndex));
    ExitBlockAt(rpoIndex) = BlockAt(rpoIndex);
}

ArkSteedCompileStatusCode GraphBuilder::InitFrameState(SharedBCFrameState frameState, uint32_t rpoIndex)
{
    ArkSteedCompileStatusCode status = ArkSteedCompileStatusCode::OK;
    BB *target = BlockAt(rpoIndex);
    uint32_t actualNumPreds = target->PredecessorCount();
    for (uint32_t actualPredIndex = 0; actualPredIndex < actualNumPreds; ++actualPredIndex) {
        BB *predecessor = target->GetPredecessor(actualPredIndex);
        auto nextStatus = MergeFrameState(frameState, rpoIndex, GetOutgoingBlockState(predecessor),
                                          actualPredIndex, actualNumPreds);
        if (status == ArkSteedCompileStatusCode::OK) {
            status = nextStatus;
        }
    }
    const kungfu::BitSet &liveIn = analysis_->GetLiveInOfBlock(rpoIndex);
    for (VRegIDType vregIndex = 0, n = frameState.NumVRegs(); vregIndex < n; vregIndex++) {
        if (liveIn.TestBit(vregIndex) && frameState.Get(vregIndex) == nullptr) {
            // Live-in slot no predecessor wrote: interpreter semantics is undefined.
            // Fill it so the pipeline stays safe; the caller aborts top-level
            // compiles from the returned status (inlinee only normalizes).
            status = ArkSteedCompileStatusCode::FRAME_STATE_HOLE;
            frameState.Set(vregIndex, undefinedValue_);
        }
    }
    for (PhiVertex *phi : target->GetPhis()) {
        ASSERT(phi->GetInputCount() == actualNumPreds);
        RecordPhiType(CompileInfoFactsAt(rpoIndex), phi,
                      [this, target](uint32_t i) { return GetOutgoingBlockState(target->GetPredecessor(i)).facts; });
    }
    return status;
}

ArkSteedCompileStatusCode GraphBuilder::InitFrameStateForLoopHeader(SharedBCFrameState frameState, uint32_t rpoIndex)
{
    const BasicBlockInfo *blockInfo = preproc_->GetBasicBlockByRPO(rpoIndex);
    ASSERT(blockInfo->jumpPredecessors.size() == 2);  // 2 : One is entry, the other is loop-back

    kungfu::BitSet phiCandidates(chunk_, frameState.NumVRegs());
    phiCandidates.CopyFrom(analysis_->GetLiveInOfBlock(rpoIndex));
    phiCandidates.Intersect(analysis_->GetKillSetOfBlock(rpoIndex));

    for (uint32_t vregIndex = 0, n = frameState.NumVRegs(); vregIndex < n; vregIndex++) {
        if (phiCandidates.TestBit(vregIndex)) {
            // 2 : One is entry, the other is loop-back
            frameState.Set(vregIndex, NewPhiVertex(BlockAt(rpoIndex), 2, vregIndex));
        }
    }
    BB *header = BlockAt(rpoIndex);
    ASSERT(header->PredecessorCount() == 1);
    // 0 : The first predecessor which is loop entry; 2 : Two jumpPredecessors, one is entry, the other is loop-back
    ArkSteedCompileStatusCode status =
        MergeFrameState(frameState, rpoIndex, GetOutgoingBlockState(header->GetPredecessor(0)), 0, 2);

    CompileInfoFacts *facts = CompileInfoFactsAt(rpoIndex);
    if (activePeeledLoop_ != nullptr && loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP) {
        for (PhiVertex *phi : header->GetPhis()) {
            phi->SetType(phi->GetPostLoopType());
            facts->EnsureType(phi, phi->GetType());
        }
    }
    return status;
}

void GraphBuilder::InitFrameStateForCatchBlockHeader(SharedBCFrameState frameState, uint32_t rpoIndex)
{
    const BasicBlockInfo *bcBlock = preproc_->GetBasicBlockByRPO(rpoIndex);
    // For catch blocks, acc is always initialized as the exception object
    frameState.SetAcc(NewVertex<LoadExceptionVertex>(BlockAt(rpoIndex), std::initializer_list<ValueVertex*>{}));

    CatchBlockInputData *data = CatchBlockInputsAt(rpoIndex);
    ASSERT(data != nullptr);
    ASSERT(data->totalCount >= 1);

    const kungfu::BitSet &liveIn = analysis_->GetLiveInOfBlock(rpoIndex);
    VRegIDType liveIndex = 0;
    // -1: Skips acc, which is numbered as the last
    for (VRegIDType vregIndex = 0, n = frameState.NumVRegs(); vregIndex < n - 1; vregIndex++) {
        if (!liveIn.TestBit(vregIndex)) {
            continue;
        }
        const auto &curInputList = data->inputs[liveIndex++];
        ASSERT(!curInputList.empty());

        if (curInputList.size() == 1) {
            // Same inputs
            frameState.Set(vregIndex, curInputList[0].vertex);
            continue;
        }
        PhiVertex *phi = NewPhiVertex(BlockAt(rpoIndex), data->totalCount, vregIndex);
        uint32_t inputIndex = 0;
        for (const auto &[input, count] : curInputList) {
            // Decompress input list
            for (uint32_t j = 0; j < count; j++) {
                phi->SetInput(inputIndex++, input);
            }
        }
        frameState.Set(vregIndex, phi);
    }
}

void GraphBuilder::InitCompileInfoFacts(uint32_t rpoIndex)
{
    const BasicBlockInfo *blockInfo = preproc_->GetBasicBlockByRPO(rpoIndex);
    ASSERT(!blockInfo->IsCatchBlockHeader() && "Use InitCompileInfoFactsForCatchBlock() instead.");

    bool isAcyclicLoopCopy = activePeeledLoop_ != nullptr && loopPeelingStage_ == LoopPeelingStage::PEELED_ITERATION;
    if (blockInfo->IsLoopHeader() && !isAcyclicLoopCopy) {
        BB *header = BlockAt(rpoIndex);
        ASSERT(header->PredecessorCount() == 1);
        CompileInfoFacts *incoming = GetOutgoingBlockState(header->GetPredecessor(0)).facts;
        ASSERT(incoming != nullptr);
        if (activePeeledLoop_ != nullptr && loopPeelingStage_ == LoopPeelingStage::OPTIMISTIC_LOOP) {
            ASSERT(peeledLoopEffects_ != nullptr);
            CompileInfoFactsAt(rpoIndex) = incoming->CloneForOptimisticLoopHeader(*peeledLoopEffects_);
        } else {
            CompileInfoFactsAt(rpoIndex) = incoming->CloneForLoopHeader();
        }
        return;
    }

    CompileInfoFacts *facts = nullptr;
    for (BB *predecessor : BlockAt(rpoIndex)->GetPredecessors()) {
        CompileInfoFacts *incoming = GetOutgoingBlockState(predecessor).facts;
        ASSERT(incoming != nullptr);
        if (facts == nullptr) {
            facts = incoming->Clone();
        } else {
            facts->Merge(*incoming);
        }
    }
    ASSERT(facts != nullptr);
    CompileInfoFactsAt(rpoIndex) = facts;
}

void GraphBuilder::InitCompileInfoFactsForCatchBlock(uint32_t rpoIndex)
{
    CatchBlockInputData *data = CatchBlockInputsAt(rpoIndex);
    ASSERT(data != nullptr);
    ASSERT(data->facts != nullptr);
    CompileInfoFactsAt(rpoIndex) = data->facts;
}

void GraphBuilder::WriteBackFrameStateToLoopHeader(SharedBCFrameState current, uint32_t rpoIndex)
{
    const BasicBlockInfo *blockInfo = preproc_->GetBasicBlockByRPO(rpoIndex);
    ASSERT(blockInfo->IsJump());
    ASSERT(blockInfo->jumpBlock->jumpPredecessors.size() == 2);  // 2 : One is entry, the other is loop-back

    uint32_t headerIndex = blockInfo->jumpBlock->rpoIndex;
    CompileInfoFacts *facts = CompileInfoFactsAt(rpoIndex);
    for (PhiVertex *phi : BlockAt(headerIndex)->GetPhis()) {
        ASSERT(phi->GetInputCount() == 2);  // 2 : One is entry, the other is loop-back
        ValueVertex *fromCurrent = current.Get(phi->GetOwner().GetId());
        ValueVertex *backedgeValue = fromCurrent != nullptr ? fromCurrent : undefinedValue_;
        phi->SetInput(1, backedgeValue);
        phi->MergePostLoopType(facts->GetKnownType(backedgeValue));
        phi->PropagateUseReprHintsToInput(1);
    }
    // Keep all loop Phis unmerged while propagating backedge hints between them.
    for (PhiVertex *phi : BlockAt(headerIndex)->GetPhis()) {
        phi->PromotePostLoopType();
        phi->SetIsUnmergedLoopPhi(false);
    }
}

ArkSteedCompileStatusCode GraphBuilder::MergeFrameState(SharedBCFrameState dest, uint32_t rpoIndex,
                                                        const OutgoingBlockState &incoming,
                                                        uint32_t actualPredIndex, uint32_t actualNumPreds)
{
    ArkSteedCompileStatusCode status = ArkSteedCompileStatusCode::OK;
    const kungfu::BitSet &liveIn = analysis_->GetLiveInOfBlock(rpoIndex);
    incoming.frameState.ForEach([&, this](ValueVertex *fromPred, VRegIDType vregIndex) {
        if (!liveIn.TestBit(vregIndex)) {
            return;
        }
        if (UNLIKELY(fromPred == nullptr)) {
            // Live-in slot the predecessor never wrote: interpreter semantics is
            // undefined. Fill it so the pipeline stays safe; the caller aborts
            // top-level compiles from the returned status (inlinee only normalizes).
            status = ArkSteedCompileStatusCode::FRAME_STATE_HOLE;
            fromPred = undefinedValue_;
        }
        ValueVertex *cur = dest.Get(vregIndex);
        if (cur == fromPred) {
            return;
        }
        if (cur == nullptr) {
            dest.Set(vregIndex, fromPred);
            return;
        }
        PhiVertex *phi = cur->TryCast<PhiVertex>();
        if (phi != nullptr && cur->GetOwner() == BlockAt(rpoIndex)) {
            phi->SetInput(actualPredIndex, fromPred);
            NodeType inputType = incoming.facts->GetKnownType(fromPred);
            if (BlockAt(rpoIndex)->IsLoopHeader()) {
                ASSERT(actualPredIndex == 0);
                phi->SetPostLoopType(inputType);
            } else if (actualPredIndex == 0) {
                phi->SetType(inputType);
            } else {
                phi->MergeType(inputType);
            }
            return;
        }
        phi = NewPhiVertex(BlockAt(rpoIndex), actualNumPreds, vregIndex);
        NodeType type = NodeType::NONE;
        for (uint32_t k = 0; k < actualPredIndex; k++) {
            phi->SetInput(k, cur);
            BB *predecessor = BlockAt(rpoIndex)->GetPredecessor(k);
            type = UnionNodeType(type, GetOutgoingBlockState(predecessor).facts->GetKnownType(cur));
        }
        phi->SetInput(actualPredIndex, fromPred);
        phi->SetType(UnionNodeType(type, incoming.facts->GetKnownType(fromPred)));
        dest.Set(vregIndex, phi);
    });
    return status;
}

PhiVertex *GraphBuilder::NewPhiVertex(BB *owner, uint32_t numPredecessors, VRegIDType vreg)
{
    PhiVertex *phi = PhiVertex::New(chunk_, numPredecessors, VirtualRegister(vreg));
    phi->SetOwner(owner);
    phi->SetIsUnmergedLoopPhi(owner->IsLoopHeader());
    for (uint32_t index = 0; index < numPredecessors; ++index) {
        phi->SetInput(index, nullptr);
    }
    owner->AddPhiVertex(phi);
    return phi;
}

template <class InputRange>
PhiVertex *GraphBuilder::NewPhiVertexWith(BB *owner, const InputRange &inputs, VRegIDType vreg)
{
    uint32_t numInputs = static_cast<uint32_t>(std::size(inputs));
    PhiVertex *phi = NewPhiVertex(owner, numInputs, vreg);

    auto iter = std::begin(inputs);
    NodeType type = NodeType::NONE;
    for (uint32_t i = 0; i < numInputs; i++) {
        phi->SetInput(i, *iter);
        type = UnionNodeType(type, (*iter)->GetStaticType());
        ++iter;
    }
    phi->SetType(type);
    return phi;
}

// Populate Vertex bytecode offset: mixin-provided value takes priority; vertices without a mixin
// offset (no eager/lazy deopt mixin, or lazy mixin without frame state) fall back to the offset
// of the bytecode currently being processed. This keeps the SourcePositionTable anchor density
// at vertex level instead of deopt-point level.
template <class VertexT>
void GraphBuilder::PopulateVertexBytecodeOffset(VertexT *vertex)
{
    if constexpr (std::is_base_of_v<EagerDeoptimizableMixin, VertexT>) {
        vertex->SetBytecodeOffset(
            static_cast<const EagerDeoptimizableMixin *>(vertex)->GetBytecodeOffset());
        return;
    }
    if constexpr (std::is_base_of_v<LazyDeoptimizableMixin, VertexT>) {
        const auto *lazyMixin = static_cast<const LazyDeoptimizableMixin *>(vertex);
        if (lazyMixin->HasLazyDeoptFrameState()) {
            vertex->SetBytecodeOffset(lazyMixin->GetBytecodeOffset());
            return;
        }
    }
    vertex->SetBytecodeOffset(currentBytecodeOffset_);
}

template <class VertexT, class InputRange, class... Args>
VertexT *GraphBuilder::NewVertexImpl(BB *owner, const InputRange &inputs, Args &&...args)
{
    RecordInputUseReprHints<VertexT>(inputs);
    VertexT *vertex = Vertex::New<VertexT>(chunk_, inputs, std::forward<Args>(args)...);
    vertex->SetOwner(owner);
    owner->AddVertex(vertex);
    // At most one of: eager_deopt, lazy_deopt
    static_assert(CanEagerDeopt(VertexT::PROPERTIES) + CanLazyDeopt(VertexT::PROPERTIES) <= 1);

    PopulateVertexBytecodeOffset(vertex);

    return vertex;
}

struct GraphBuilder::MissingVertexFactory {
    void operator()() const = delete;
};

struct GraphBuilder::NoVertexAction {
    template <class VertexT>
    void operator()(VertexT *) const
    {}
};

struct GraphBuilder::DefaultVertexEffect {};

struct GraphBuilder::VertexAccStore {
    SharedBCFrameState *frameState;
    bool enabled;

    void operator()(ValueVertex *vertex) const
    {
        if (enabled) {
            frameState->SetAcc(vertex);
        }
    }
};

// A synchronous configuration object: callbacks run only in Build(), in the documented
// stage order. The query and callback captures must outlive that call.
template <class VertexT, class Factory, class Eager, class Effect, class Catch, class Lazy, class Facts, class Acc>
class GraphBuilder::VertexBuilder {
    template <class, class, class, class, class, class, class, class>
    friend class VertexBuilder;

public:
    explicit VertexBuilder(GraphBuilder &builder, VertexBuildContext context, const CseQuery<VertexT> *query = nullptr,
                           Factory factory = {}, Eager eager = {}, Effect effect = {}, Catch catchState = {},
                           Lazy lazy = {}, Facts facts = {}, Acc acc = {})
        : builder_(builder),
          context_(context),
          query_(query),
          factory_(std::move(factory)),
          eager_(std::move(eager)),
          effect_(std::move(effect)),
          catch_(std::move(catchState)),
          lazy_(std::move(lazy)),
          facts_(std::move(facts)),
          acc_(std::move(acc))
    {}

    VertexBuilder(const VertexBuilder &) = delete;
    VertexBuilder &operator=(const VertexBuilder &) = delete;
    VertexBuilder(VertexBuilder &&) = default;
    VertexBuilder &operator=(VertexBuilder &&) = delete;

    // Configure lookup and publication; the query is borrowed until Build() returns.
    VertexBuilder &&TryCse(const CseQuery<VertexT> &query) &&
    {
        static_assert(CseTraits<VertexT>::POLICY != CsePolicy::NONE, "Vertex does not support CSE");
        ASSERT(context_.facts != nullptr);
        query_ = &query;
        return std::move(*this);
    }

    // Required factory: allocate, insert into context.owner, and set the bytecode offset.
    // Runs only when a new vertex is needed, before any state or effect processing.
    template <class Callback>
    auto CreateWith(Callback callback) &&
    {
        static_assert(std::is_same_v<Factory, MissingVertexFactory>, "Factory already configured");
        return VertexBuilder<VertexT, Callback, Eager, Effect, Catch, Lazy, Facts, Acc>(
            builder_, context_, query_, std::move(callback), std::move(eager_), std::move(effect_), std::move(catch_),
            std::move(lazy_), std::move(facts_), std::move(acc_));
    }

    // Creation-only callback: install the pre-operation eager snapshot before effects.
    template <class Callback>
    auto WithEagerDeoptState(Callback callback) &&
    {
        static_assert(std::is_same_v<Eager, NoVertexAction>, "Eager state already configured");
        return VertexBuilder<VertexT, Factory, Callback, Effect, Catch, Lazy, Facts, Acc>(
            builder_, context_, query_, std::move(factory_), std::move(callback), std::move(effect_), std::move(catch_),
            std::move(lazy_), std::move(facts_), std::move(acc_));
    }

    // Creation-only classifier for CAN_WRITE vertices. Return a descriptor; Build() owns
    // facts invalidation and loop-effect recording. Omission selects the existing classifier.
    template <class Callback>
    auto WithEffectClassifier(Callback callback) &&
    {
        static_assert(CanWrite(VertexT::PROPERTIES), "Only writing vertices need an effect classifier");
        static_assert(std::is_same_v<Effect, DefaultVertexEffect>, "Effect classifier already configured");
        return VertexBuilder<VertexT, Factory, Eager, Callback, Catch, Lazy, Facts, Acc>(
            builder_, context_, query_, std::move(factory_), std::move(eager_), std::move(callback), std::move(catch_),
            std::move(lazy_), std::move(facts_), std::move(acc_));
    }

    // Creation-only callback: connect the catch edge and merge its state after effects,
    // before the normal result is stored in ACC or added to result facts.
    template <class Callback>
    auto WithCatchState(Callback callback) &&
    {
        static_assert(std::is_same_v<Catch, NoVertexAction>, "Catch state already configured");
        return VertexBuilder<VertexT, Factory, Eager, Effect, Callback, Lazy, Facts, Acc>(
            builder_, context_, query_, std::move(factory_), std::move(eager_), std::move(effect_), std::move(callback),
            std::move(lazy_), std::move(facts_), std::move(acc_));
    }

    // Store the final result on both paths, before creation-only lazy state is captured.
    auto StoreToAcc(SharedBCFrameState &frameState, bool enabled = true) &&
    {
        static_assert(std::is_base_of_v<ValueVertex, VertexT>, "ACC requires a value vertex");
        static_assert(std::is_same_v<Acc, NoVertexAction>, "ACC store already configured");
        return VertexBuilder<VertexT, Factory, Eager, Effect, Catch, Lazy, Facts, VertexAccStore>(
            builder_, context_, query_, std::move(factory_), std::move(eager_), std::move(effect_), std::move(catch_),
            std::move(lazy_), std::move(facts_), VertexAccStore {&frameState, enabled});
    }

    // Creation-only callback: install the post-operation lazy state, after the ACC store.
    // The callback retains the caller's lazy and dependency-deopt conditions.
    template <class Callback>
    auto WithLazyDeoptState(Callback callback) &&
    {
        static_assert(std::is_same_v<Lazy, NoVertexAction>, "Lazy state already configured");
        return VertexBuilder<VertexT, Factory, Eager, Effect, Catch, Callback, Facts, Acc>(
            builder_, context_, query_, std::move(factory_), std::move(eager_), std::move(effect_), std::move(catch_),
            std::move(callback), std::move(facts_), std::move(acc_));
    }

    // Runs once for the final vertex on both paths. Update result facts such as types
    // and alternative representations, without invalidating effects or publishing CSE.
    template <class Callback>
    auto UpdateFacts(Callback callback) &&
    {
        static_assert(std::is_same_v<Facts, NoVertexAction>, "Result facts already configured");
        return VertexBuilder<VertexT, Factory, Eager, Effect, Catch, Lazy, Callback, Acc>(
            builder_, context_, query_, std::move(factory_), std::move(eager_), std::move(effect_), std::move(catch_),
            std::move(lazy_), std::move(callback), std::move(acc_));
    }

    VertexT *Build() &&
    {
        static_assert(!std::is_same_v<Factory, MissingVertexFactory>, "CreateWith is required");
        static_assert(!CanEagerDeopt(VertexT::PROPERTIES) || !std::is_same_v<Eager, NoVertexAction>,
                      "Eager vertices require WithEagerDeoptState");
        uint64_t queryHash = 0;
        if constexpr (CseTraits<VertexT>::POLICY != CsePolicy::NONE) {
            // The diagnostic switch disables cache lookup and publication.
            if (LIKELY(builder_.enableCse_) && query_ != nullptr) {
                // Reuse only the hash across callbacks; epochs and bucket heads stay current.
                queryHash = CseHashQuery(*query_);
                if (VertexT *cached =
                        context_.facts->GetCse().Find(*query_, queryHash, context_.facts->GetEffectEpoch())) {
                    RecordInputUseReprHints<VertexT>(query_->inputs);
                    acc_(cached);
                    facts_(cached);
                    return cached;
                }
            }
        }

        VertexT *vertex = factory_();
        ASSERT(vertex != nullptr && vertex->GetOwner() == context_.owner);
        eager_(vertex);
        if constexpr (CanWrite(VertexT::PROPERTIES)) {
            SideEffectDescriptor effect;
            if constexpr (std::is_same_v<Effect, DefaultVertexEffect>) {
                effect = context_.facts != nullptr ? ArkSteedSideEffectClassifier::Classify(vertex, *context_.facts)
                                                   : ArkSteedSideEffectClassifier::Classify(vertex);
            } else {
                effect = effect_(vertex);
            }
            if (context_.facts != nullptr) {
                context_.facts->MarkPossibleSideEffect(effect, builder_.CurrentLoopEffects());
            } else if (LoopEffects *effects = builder_.CurrentLoopEffects()) {
                effects->Record(effect.kind == SideEffectKind::ENV_SLOT_WRITE
                                    ? SideEffectDescriptor {SideEffectKind::UNKNOWN_CALL}
                                    : effect);
            }
        }
        catch_(vertex);
        acc_(vertex);
        lazy_(vertex);
        facts_(vertex);
        if constexpr (CseTraits<VertexT>::POLICY != CsePolicy::NONE) {
            if (LIKELY(builder_.enableCse_) && query_ != nullptr) {
                ASSERT(CseMatchNode(vertex, *query_) == vertex);
                if constexpr (CanEagerDeopt(VertexT::PROPERTIES)) {
                    ASSERT(!vertex->GetEagerDeoptFrameState().empty());
                }
                context_.facts->GetCse().AddExpression(*query_, vertex, queryHash, context_.facts->GetEffectEpoch());
            }
        }
        return vertex;
    }

private:
    GraphBuilder &builder_;
    VertexBuildContext context_;
    const CseQuery<VertexT> *query_;
    Factory factory_;
    Eager eager_;
    Effect effect_;
    Catch catch_;
    Lazy lazy_;
    Facts facts_;
    Acc acc_;
};

template <class VertexT, class InputRange, class... Args>
VertexT *GraphBuilder::NewVertex(BB *owner, const InputRange &inputs, Args &&...args)
{
    if constexpr (IsCall(VertexT::PROPERTIES)) {
        methodSafepointPoll_->SetPollsGC(true);
    }
    return VertexBuilder<VertexT>(*this, {nullptr, owner})
        // Create and insert only; Build() retains loop-effect recording without facts.
        .CreateWith([&]() { return NewVertexImpl<VertexT>(owner, inputs, std::forward<Args>(args)...); })
        .Build();
}

template <class VertexT, class InputRange, class... Args>
VertexT *GraphBuilder::NewBootstrapVertex(BB *owner, const InputRange &inputs, Args &&...args)
{
    ASSERT(owner == blocks_[0]);
    return NewVertex<VertexT>(owner, inputs, std::forward<Args>(args)...);
}

template <class VertexT, class InputRange, class... Args>
VertexT *GraphBuilder::NewVertex(
    CompileInfoFacts *compileInfoFacts, BB *owner, const InputRange &inputs, Args &&...args)
{
    if constexpr (CseDefaultPolicy<VertexT>() == CsePolicy::VALUE) {
        static_assert(!CanWrite(VertexT::PROPERTIES));
        auto query = MakeCseQuery<VertexT>(inputs, args...);
        return VertexBuilder<VertexT>(*this, {compileInfoFacts, owner})
            .TryCse(query)
            // The semantic key and constructor arguments keep their original order.
            .CreateWith([&]() { return NewVertexImpl<VertexT>(owner, inputs, std::forward<Args>(args)...); })
            .Build();
    }
    return NewUncachedVertex<VertexT>(compileInfoFacts, owner, inputs, std::forward<Args>(args)...);
}

template <class VertexT, class InputRange, class... Args>
VertexT *GraphBuilder::NewUncachedVertex(CompileInfoFacts *compileInfoFacts, BB *owner, const InputRange &inputs,
                                         Args &&...args)
{
    if constexpr (IsCall(VertexT::PROPERTIES)) {
        methodSafepointPoll_->SetPollsGC(true);
    }
    return VertexBuilder<VertexT>(*this, {compileInfoFacts, owner})
        // No TryCse: retain creation and effects without lookup or publication.
        .CreateWith([&]() { return NewVertexImpl<VertexT>(owner, inputs, std::forward<Args>(args)...); })
        .Build();
}

LoopEffects *GraphBuilder::CurrentLoopEffects()
{
    return loopEffectsStack_.empty() ? nullptr : loopEffectsStack_.back().effects;
}

JumpVertex *GraphBuilder::FinishBlockWithJump(BB *owner, BB *target)
{
    auto *jumpVertex = FinishBlockWith<JumpVertex>(owner, {}, target);
    jumpVertex->SetPredecessorId(target->PredecessorCount());
    target->AddPredecessor(owner);
    return jumpVertex;
}

JumpLoopVertex *GraphBuilder::FinishBlockWithJumpLoop(BB *owner, BB *target)
{
    auto *jumpLoopVertex = FinishBlockWith<JumpLoopVertex>(owner, {}, chunk_, target);
    jumpLoopVertex->SetPredecessorId(target->PredecessorCount());
    target->AddPredecessor(owner);
    return jumpLoopVertex;
}

ControlVertex *GraphBuilder::FinishBlockWithBranch(BB *owner, ValueVertex *input, BB *targetIfTrue, BB *targetIfFalse)
{
    auto finishWithTargets = [targetIfTrue, targetIfFalse, owner](ControlVertex *vertex) {
        targetIfTrue->AddPredecessor(owner);
        targetIfFalse->AddPredecessor(owner);
        return vertex;
    };

    if (auto *compare = input->TryCast<I32ConditionCheckVertex>()) {
        return finishWithTargets(
            FinishBlockWith<BranchIfInt32CompareVertex>(owner,
                                                        {compare->GetInput(I32ConditionCheckVertex::LEFT_INDEX),
                                                         compare->GetInput(I32ConditionCheckVertex::RIGHT_INDEX)},
                                                        targetIfTrue, targetIfFalse, compare->GetCondition()));
    }
    if (auto *compare = input->TryCast<F64ConditionCheckVertex>()) {
        return finishWithTargets(
            FinishBlockWith<BranchIfFloat64CompareVertex>(owner,
                                                          {compare->GetInput(F64ConditionCheckVertex::LEFT_INDEX),
                                                           compare->GetInput(F64ConditionCheckVertex::RIGHT_INDEX)},
                                                          targetIfTrue, targetIfFalse, compare->GetCondition()));
    }
    if (auto *equal = input->TryCast<TaggedEqualVertex>()) {
        return finishWithTargets(FinishBlockWith<BranchIfReferenceEqualVertex>(
            owner, {equal->GetInput(TaggedEqualVertex::LEFT_INDEX), equal->GetInput(TaggedEqualVertex::RIGHT_INDEX)},
            targetIfTrue, targetIfFalse));
    }
    if (auto *notEqual = input->TryCast<TaggedNotEqualVertex>()) {
        return finishWithTargets(
            FinishBlockWith<BranchIfReferenceEqualVertex>(owner,
                                                          {notEqual->GetInput(TaggedNotEqualVertex::LEFT_INDEX),
                                                           notEqual->GetInput(TaggedNotEqualVertex::RIGHT_INDEX)},
                                                          targetIfFalse, targetIfTrue));
    }

    auto *branchVertex = FinishBlockWith<BranchIfTrueVertex>(owner, {input}, targetIfTrue, targetIfFalse);
    return finishWithTargets(branchVertex);
}

template <class BranchVertexT, class InputRange, class... Args>
BranchVertexT *GraphBuilder::FinishBlockWithBranch(BB *owner, const InputRange &inputs, BB *targetIfTrue,
                                                   BB *targetIfFalse, Args &&...args)
{
    auto *vertex =
        FinishBlockWith<BranchVertexT>(owner, inputs, targetIfTrue, targetIfFalse, std::forward<Args>(args)...);
    targetIfTrue->AddPredecessor(owner);
    targetIfFalse->AddPredecessor(owner);
    return vertex;
}

template <class VertexT, class InputRange, class... Args>
VertexT *GraphBuilder::FinishBlockWith(BB *owner, const InputRange &inputs, Args &&...args)
{
    RecordInputUseReprHints<VertexT>(inputs);
    VertexT *vertex = Vertex::New<VertexT>(chunk_, inputs, std::forward<Args>(args)...);
    vertex->SetOwner(owner);
    owner->SetControlVertex(vertex);
    graph_->Add(owner);
    // Control vertices cannot have lazy deopt, throw, or write side effects
    // Note: ThrowVertex is a special case that can throw
    static_assert(!CanLazyDeopt(VertexT::PROPERTIES) && !CanWrite(VertexT::PROPERTIES));

    PopulateVertexBytecodeOffset(vertex);

    return vertex;
}

BB *GraphBuilder::NewBlock()
{
    BB *result = BB::New(chunk_);
    // TODO: For legacy code only. To be removed.
    result->SetRegisterMergeState(chunk_->New<RegisterMergeState>());
    ArkSteedCompilationUnit *unit = preproc_->GetCompilationUnit();
    if (!unit->IsTopLevel()) {
        result->SetInlineOwnerUnit(unit);
        result->SetInlineCallerFrame(parentDeoptFrame_);
    }
    return result;
}

BB *GraphBuilder::ActivateNonCatchBlock(uint32_t rpoIndex)
{
    BB *&block = BlockAt(rpoIndex);
    if (block == nullptr) {
        block = NewBlock();
    }
    if (activePeeledLoop_ != nullptr && !activePeeledLoop_->Contains(rpoIndex)) {
        ASSERT(currentSourceRpoIndex_ != BytecodePreprocessor::NULL_INDEX);
        return GetOrCreateLoopExitLanding(currentSourceRpoIndex_, rpoIndex, block);
    }
    return block;
}

BB *GraphBuilder::ActivateCatchBlock(GraphBuilder::CatchBlockInputData **inputData, uint32_t rpoIndex)
{
    BB *&block = BlockAt(rpoIndex);
    CatchBlockInputData *&data = CatchBlockInputsAt(rpoIndex);
    if (UNLIKELY(block == nullptr)) {
        block = NewBlock();
        data = chunk_->New<CatchBlockInputData>(analysis_->GetLiveInOfBlock(rpoIndex), chunk_);
    }
    ASSERT(data != nullptr);
    *inputData = data;
    return block;
}

LoadTaggedFieldVertex *GraphBuilder::ActivateGlobalEnv()
{
    if (UNLIKELY(lazyGlobalEnv_ == nullptr)) {
        int32_t globalEnvOffset = static_cast<int32_t>(GlobalEnv::HEADER_SIZE);
        lazyGlobalEnv_ = NewBootstrapVertex<LoadTaggedFieldVertex>(blocks_[0], {initialLexicalEnv_}, globalEnvOffset);
    }
    return lazyGlobalEnv_;
}

constexpr uintptr_t NO_CATCH_BLOCK_TAG = 1;

#define LOG_INLINE_DECISION(env, callee, calleeFile, decisionExpr)                      \
    do {                                                                                \
        if ((env)->GetJSOptions().GetCompilerArkSteedEnableTraceInline()) {             \
            std::ostringstream inlineDecision;                                          \
            inlineDecision << decisionExpr;                                             \
            TraceInlineDecision((env), inlineDecision.str(), (callee), (calleeFile));   \
        }                                                                               \
    } while (0)

struct GraphBuilder::BytecodeVisitor {
    struct NamedLoadAccessInfo {
        JSHClass *receiverHClass {nullptr};
        JSHClass *holderHClass {nullptr};
        ArkSteedObjectRef holderRef {};
        uint32_t holderHandleIndex {JitCompilationEnv::INVALID_HEAP_CONSTANT_INDEX};
        std::vector<JSHClass *> lookupStartObjectHClasses;
        std::vector<ArkSteedHClassRef> lookupStartObjectHClassRefs;
        std::vector<JSHClass *> expectedPrototypeHClasses;
        std::vector<ArkSteedHClassRef> expectedPrototypeHClassRefs;
        PropertyLookupResult plr;
        uint32_t holderDepth {0};
        bool isConst {false};
        bool isJSArrayLength {false};
        bool isStringLength {false};
        JSType typedArrayLengthType {JSType::INVALID};
        OnHeapMode typedArrayOnHeapMode {OnHeapMode::NONE};
        bool canAssumeStableHClasses {false};
        bool hasStableProtoChain {false};
    };

    using NamedLoadAccessInfoOpt = std::optional<NamedLoadAccessInfo>;
    using NamedLoadAccessInfosOpt = std::optional<std::vector<NamedLoadAccessInfo>>;

    bool CanSkipDeadBytecodeResult(const BytecodeInfo *bcInfo)
    {
        if (!bcInfo->AccOut() || bcInfo->EnvOut() || bcInfo->vregOut != BytecodeInfo::NO_VREG ||
            self->analysis_->GetLiveOutOfBytecode(currentBcIndex).TestBit(self->AccIndex())) {
            return false;
        }
        using Opcode = kungfu::EcmaOpcode;
        switch (bcInfo->GetOpcode()) {
            case Opcode::ISTRUE:
            case Opcode::ISFALSE:
            case Opcode::CALLRUNTIME_ISTRUE_PREF_IMM8:
            case Opcode::CALLRUNTIME_ISFALSE_PREF_IMM8:
                return true;
            case Opcode::INC_IMM8:
            case Opcode::DEC_IMM8:
            case Opcode::NEG_IMM8:
            case Opcode::NOT_IMM8:
                return compileInfoFacts_->CheckType(frameState.GetAcc(), NodeInfo::NodeType::NUMBER);
            case Opcode::ADD2_IMM8_V8:
            case Opcode::SUB2_IMM8_V8:
            case Opcode::MUL2_IMM8_V8:
            case Opcode::DIV2_IMM8_V8:
            case Opcode::MOD2_IMM8_V8:
            case Opcode::SHL2_IMM8_V8:
            case Opcode::SHR2_IMM8_V8:
            case Opcode::ASHR2_IMM8_V8:
            case Opcode::AND2_IMM8_V8:
            case Opcode::OR2_IMM8_V8:
            case Opcode::XOR2_IMM8_V8:
            case Opcode::EQ_IMM8_V8:
            case Opcode::NOTEQ_IMM8_V8:
            case Opcode::LESS_IMM8_V8:
            case Opcode::LESSEQ_IMM8_V8:
            case Opcode::GREATER_IMM8_V8:
            case Opcode::GREATEREQ_IMM8_V8:
            case Opcode::STRICTNOTEQ_IMM8_V8:
            case Opcode::STRICTEQ_IMM8_V8:
                return compileInfoFacts_->CheckType(frameState.GetAcc(), NodeInfo::NodeType::NUMBER) &&
                       compileInfoFacts_->CheckType(LoadRegister(bcInfo, 0), NodeInfo::NodeType::NUMBER);
            default:
                return false;
        }
    }

    bool Visit(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        if (currentBlock->GetControlVertex() != nullptr) {
            return false;
        }
        currentBcInfo = bcInfo;
        currentBcIndex = bcIndex;
        self->currentBytecodeOffset_ = self->preproc_->GetBytecodeOffset(bcIndex);
        if (self->GetOptions()->GetCompilerArkSteedDeoptOnInsufficientProfile() && bcInfo->IsInsufficientProfile()) {
            EmitUnconditionalDeopt();
            return false;
        }

        if (CanSkipDeadBytecodeResult(bcInfo)) {
            frameState.SetAcc(self->undefinedValue_);
            return true;
        }

        switch (bcInfo->GetOpcode()) {
            case kungfu::EcmaOpcode::NOP:  // Nop: Nothing to do
                break;
            // -------- Category #1: Register Moves --------
            case kungfu::EcmaOpcode::MOV_V4_V4:
            case kungfu::EcmaOpcode::MOV_V8_V8:
            case kungfu::EcmaOpcode::MOV_V16_V16:
                frameState.Set(bcInfo->vregOut, LoadRegister(bcInfo, 0));
                break;
            case kungfu::EcmaOpcode::STA_V8:
                frameState.Set(bcInfo->vregOut, frameState.GetAcc());
                break;
            case kungfu::EcmaOpcode::LDA_V8:
                frameState.SetAcc(LoadRegister(bcInfo, 0));
                break;
            case kungfu::EcmaOpcode::LDFUNCTION:
                frameState.SetAcc(LoadParam(CALL_TARGET_PARAM_INDEX));
                break;
            case kungfu::EcmaOpcode::LDNEWTARGET:
                frameState.SetAcc(LoadParam(NEW_TARGET_PARAM_INDEX));
                break;
            case kungfu::EcmaOpcode::LDTHIS:
                frameState.SetAcc(LoadParam(THIS_OBJECT_PARAM_INDEX));
                break;
            // -------- Category #2: Constant Loads --------
            case kungfu::EcmaOpcode::LDNAN:
                LowerLdTaggedConstant(base::NumberHelper::GetNaN());
                break;
            case kungfu::EcmaOpcode::LDINFINITY:
                LowerLdTaggedConstant(base::NumberHelper::GetPositiveInfinity());
                break;
            case kungfu::EcmaOpcode::LDUNDEFINED:
                LowerLdTaggedConstant(JSTaggedValue::VALUE_UNDEFINED);
                break;
            case kungfu::EcmaOpcode::LDNULL:
                LowerLdTaggedConstant(JSTaggedValue::VALUE_NULL);
                break;
            case kungfu::EcmaOpcode::LDTRUE:
                LowerLdTaggedConstant(JSTaggedValue::VALUE_TRUE);
                break;
            case kungfu::EcmaOpcode::LDFALSE:
                LowerLdTaggedConstant(JSTaggedValue::VALUE_FALSE);
                break;
            case kungfu::EcmaOpcode::LDHOLE:
                LowerLdTaggedConstant(JSTaggedValue::VALUE_HOLE);
                break;
            case kungfu::EcmaOpcode::LDAI_IMM32:
                LowerLdaiImm32(bcInfo);
                break;
            case kungfu::EcmaOpcode::FLDAI_IMM64:
                LowerFldaiImm64(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDBIGINT_ID16:
                LowerLdBigInt(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDA_STR_ID16:
                LowerLdString(bcInfo);
                break;
            // -------- Category #3: Unary Arithmetic --------
            case kungfu::EcmaOpcode::INC_IMM8:
                LowerInc();
                break;
            case kungfu::EcmaOpcode::DEC_IMM8:
                LowerDec();
                break;
            case kungfu::EcmaOpcode::NEG_IMM8:
                LowerNeg();
                break;
            case kungfu::EcmaOpcode::NOT_IMM8:
                LowerNot();
                break;
            // -------- Category #4: Binary Arithmetic --------
            case kungfu::EcmaOpcode::ADD2_IMM8_V8:
                LowerAdd2(bcInfo);
                break;
            case kungfu::EcmaOpcode::SUB2_IMM8_V8:
                LowerSub2(bcInfo);
                break;
            case kungfu::EcmaOpcode::MUL2_IMM8_V8:
                LowerMul2(bcInfo);
                break;
            case kungfu::EcmaOpcode::DIV2_IMM8_V8:
                LowerDiv2(bcInfo);
                break;
            case kungfu::EcmaOpcode::MOD2_IMM8_V8:
                LowerMod2(bcInfo);
                break;
            case kungfu::EcmaOpcode::EXP_IMM8_V8:
                LowerExp(bcInfo);
                break;
            case kungfu::EcmaOpcode::SHL2_IMM8_V8:
                LowerShl2(bcInfo);
                break;
            case kungfu::EcmaOpcode::SHR2_IMM8_V8:
                LowerShr2(bcInfo);
                break;
            case kungfu::EcmaOpcode::ASHR2_IMM8_V8:
                LowerAshr2(bcInfo);
                break;
            case kungfu::EcmaOpcode::AND2_IMM8_V8:
                LowerAnd2(bcInfo);
                break;
            case kungfu::EcmaOpcode::OR2_IMM8_V8:
                LowerOr2(bcInfo);
                break;
            case kungfu::EcmaOpcode::XOR2_IMM8_V8:
                LowerXor2(bcInfo);
                break;
            // -------- Category #5: Comparisons --------
            case kungfu::EcmaOpcode::EQ_IMM8_V8:
                LowerEq(bcInfo);
                break;
            case kungfu::EcmaOpcode::NOTEQ_IMM8_V8:
                LowerNotEq(bcInfo);
                break;
            case kungfu::EcmaOpcode::LESS_IMM8_V8:
                LowerLess(bcInfo);
                break;
            case kungfu::EcmaOpcode::LESSEQ_IMM8_V8:
                LowerLessEq(bcInfo);
                break;
            case kungfu::EcmaOpcode::GREATER_IMM8_V8:
                LowerGreater(bcInfo);
                break;
            case kungfu::EcmaOpcode::GREATEREQ_IMM8_V8:
                LowerGreaterEq(bcInfo);
                break;
            case kungfu::EcmaOpcode::STRICTNOTEQ_IMM8_V8:
                LowerStrictNotEq(bcInfo);
                break;
            case kungfu::EcmaOpcode::STRICTEQ_IMM8_V8:
                LowerStrictEq(bcInfo);
                break;
            case kungfu::EcmaOpcode::ISTRUE:
            case kungfu::EcmaOpcode::CALLRUNTIME_ISTRUE_PREF_IMM8:
                LowerIsTrue();
                break;
            case kungfu::EcmaOpcode::ISFALSE:
            case kungfu::EcmaOpcode::CALLRUNTIME_ISFALSE_PREF_IMM8:
                LowerIsFalse();
                break;
            // -------- Category #6: Type Conversions --------
            case kungfu::EcmaOpcode::TONUMBER_IMM8:
                LowerToNumber();
                break;
            case kungfu::EcmaOpcode::TONUMERIC_IMM8:
                LowerToNumeric();
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_TOPROPERTYKEY_PREF_NONE:
                LowerToPropertyKey();
                break;
            // -------- Category #7: Property Access --------
            case kungfu::EcmaOpcode::TRYLDGLOBALBYNAME_IMM8_ID16:
            case kungfu::EcmaOpcode::TRYLDGLOBALBYNAME_IMM16_ID16:
                LowerTryLdGlobalByName(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::LDGLOBALVAR_IMM16_ID16:
                LowerLdGlobalVar(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::STGLOBALVAR_IMM16_ID16:
                LowerStGlobalVar(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::LDSYMBOL:
                LowerLdSymbol();
                break;
            case kungfu::EcmaOpcode::LDGLOBAL:
                LowerLdGlobal();
                break;
            case kungfu::EcmaOpcode::LDOBJBYNAME_IMM8_ID16:
            case kungfu::EcmaOpcode::LDOBJBYNAME_IMM16_ID16:
                LowerLdObjByName(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::STOBJBYNAME_IMM8_ID16_V8:
            case kungfu::EcmaOpcode::STOBJBYNAME_IMM16_ID16_V8:
                LowerStObjByName(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::LDOBJBYINDEX_IMM8_IMM16:
            case kungfu::EcmaOpcode::LDOBJBYINDEX_IMM16_IMM16:
            case kungfu::EcmaOpcode::WIDE_LDOBJBYINDEX_PREF_IMM32:
                LowerLdObjByIndex(bcInfo);
                break;
            case kungfu::EcmaOpcode::STOBJBYINDEX_IMM8_V8_IMM16:
            case kungfu::EcmaOpcode::STOBJBYINDEX_IMM16_V8_IMM16:
            case kungfu::EcmaOpcode::WIDE_STOBJBYINDEX_PREF_V8_IMM32:
                LowerStObjByIndex(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDOBJBYVALUE_IMM8_V8:
            case kungfu::EcmaOpcode::LDOBJBYVALUE_IMM16_V8:
                LowerLdObjByValue(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::STOBJBYVALUE_IMM8_V8_V8:
            case kungfu::EcmaOpcode::STOBJBYVALUE_IMM16_V8_V8:
                LowerStObjByValue(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::STOWNBYVALUE_IMM8_V8_V8:
            case kungfu::EcmaOpcode::STOWNBYVALUE_IMM16_V8_V8:
                LowerStOwnByValue(bcInfo);
                break;
            case kungfu::EcmaOpcode::STOWNBYINDEX_IMM8_V8_IMM16:
            case kungfu::EcmaOpcode::STOWNBYINDEX_IMM16_V8_IMM16:
                LowerStOwnByIndex(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::WIDE_STOWNBYINDEX_PREF_V8_IMM32:
                LowerWideStOwnByIndex(bcInfo);
                break;
            case kungfu::EcmaOpcode::STOWNBYNAME_IMM8_ID16_V8:
            case kungfu::EcmaOpcode::STOWNBYNAME_IMM16_ID16_V8:
                LowerStOwnByName(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDTHISBYVALUE_IMM8:
            case kungfu::EcmaOpcode::LDTHISBYVALUE_IMM16:
                LowerLdThisByValue(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::STTHISBYVALUE_IMM8_V8:
            case kungfu::EcmaOpcode::STTHISBYVALUE_IMM16_V8:
                LowerStThisByValue(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::LDTHISBYNAME_IMM8_ID16:
            case kungfu::EcmaOpcode::LDTHISBYNAME_IMM16_ID16:
                LowerLdThisByName(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::STTHISBYNAME_IMM8_ID16:
            case kungfu::EcmaOpcode::STTHISBYNAME_IMM16_ID16:
                LowerStThisByName(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDSUPERBYVALUE_IMM8_V8:
            case kungfu::EcmaOpcode::LDSUPERBYVALUE_IMM16_V8:
                LowerLdSuperByValue(bcInfo);
                break;
            case kungfu::EcmaOpcode::STSUPERBYVALUE_IMM8_V8_V8:
            case kungfu::EcmaOpcode::STSUPERBYVALUE_IMM16_V8_V8:
                LowerStSuperByValue(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDSUPERBYNAME_IMM8_ID16:
            case kungfu::EcmaOpcode::LDSUPERBYNAME_IMM16_ID16:
                LowerLdSuperByName(bcInfo);
                break;
            case kungfu::EcmaOpcode::STSUPERBYNAME_IMM8_ID16_V8:
            case kungfu::EcmaOpcode::STSUPERBYNAME_IMM16_ID16_V8:
                LowerStSuperByName(bcInfo);
                break;
            case kungfu::EcmaOpcode::TRYSTGLOBALBYNAME_IMM8_ID16:
            case kungfu::EcmaOpcode::TRYSTGLOBALBYNAME_IMM16_ID16:
                LowerTryStGlobalByName(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::STCONSTTOGLOBALRECORD_IMM16_ID16:
                LowerStConstToGlobalRecord(bcInfo, true);
                break;
            case kungfu::EcmaOpcode::STTOGLOBALRECORD_IMM16_ID16:
                LowerStConstToGlobalRecord(bcInfo, false);
                break;
            case kungfu::EcmaOpcode::STOWNBYVALUEWITHNAMESET_IMM8_V8_V8:
            case kungfu::EcmaOpcode::STOWNBYVALUEWITHNAMESET_IMM16_V8_V8:
                LowerStOwnByValueWithNameSet(bcInfo);
                break;
            case kungfu::EcmaOpcode::STOWNBYNAMEWITHNAMESET_IMM8_ID16_V8:
            case kungfu::EcmaOpcode::STOWNBYNAMEWITHNAMESET_IMM16_ID16_V8:
                LowerStOwnByNameWithNameSet(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDPRIVATEPROPERTY_IMM8_IMM16_IMM16:
                LowerLdPrivateProperty(bcInfo);
                break;
            case kungfu::EcmaOpcode::STPRIVATEPROPERTY_IMM8_IMM16_IMM16_V8:
                LowerStPrivateProperty(bcInfo);
                break;
            // -------- Category #8: Function Calls --------
            case kungfu::EcmaOpcode::CALLARG0_IMM8:
                LowerCallArg0(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLARG1_IMM8_V8:
                LowerCallArg1(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLARGS2_IMM8_V8_V8:
                LowerCallArgs2(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLARGS3_IMM8_V8_V8_V8:
                LowerCallArgs3(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_CALLINIT_PREF_IMM8_V8:
                LowerCallInit(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLTHIS0_IMM8_V8:
                LowerCallThis0(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLTHIS1_IMM8_V8_V8:
                LowerCallThis1(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLTHIS2_IMM8_V8_V8_V8:
                LowerCallThis2(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLTHIS3_IMM8_V8_V8_V8_V8:
                LowerCallThis3(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRANGE_IMM8_IMM8_V8:
            case kungfu::EcmaOpcode::WIDE_CALLRANGE_PREF_IMM16_V8:
                LowerCallRange(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLTHISRANGE_IMM8_IMM8_V8:
            case kungfu::EcmaOpcode::WIDE_CALLTHISRANGE_PREF_IMM16_V8:
                LowerCallThisRange(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLTHIS0WITHNAME_IMM8_ID16_V8:
            case kungfu::EcmaOpcode::CALLTHIS1WITHNAME_IMM8_ID16_V8_V8:
            case kungfu::EcmaOpcode::CALLTHIS2WITHNAME_IMM8_ID16_V8_V8_V8:
            case kungfu::EcmaOpcode::CALLTHIS3WITHNAME_IMM8_ID16_V8_V8_V8_V8:
            case kungfu::EcmaOpcode::CALLTHISRANGEWITHNAME_IMM8_IMM8_ID16_V8:
            case kungfu::EcmaOpcode::WIDE_CALLTHISRANGEWITHNAME_PREF_IMM16_ID16_V8:
                LowerCallThisWithName(bcInfo);
                break;
            case kungfu::EcmaOpcode::APPLY_IMM8_V8_V8:
                LowerCallSpread(bcInfo);
                break;
            case kungfu::EcmaOpcode::SUPERCALLTHISRANGE_IMM8_IMM8_V8:
            case kungfu::EcmaOpcode::WIDE_SUPERCALLTHISRANGE_PREF_IMM16_V8:
                LowerSuperCallThisRange(bcInfo);
                break;
            case kungfu::EcmaOpcode::SUPERCALLARROWRANGE_IMM8_IMM8_V8:
            case kungfu::EcmaOpcode::WIDE_SUPERCALLARROWRANGE_PREF_IMM16_V8:
                LowerSuperCallArrowRange(bcInfo);
                break;
            case kungfu::EcmaOpcode::SUPERCALLSPREAD_IMM8_V8:
                LowerSuperCallSpread(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_SUPERCALLFORWARDALLARGS_PREF_V8:
                LowerSuperCallForwardAllArgs(bcInfo);
                break;
            case kungfu::EcmaOpcode::NEWOBJAPPLY_IMM8_V8:
            case kungfu::EcmaOpcode::NEWOBJAPPLY_IMM16_V8:
                LowerNewObjApply(bcInfo);
                break;
            case kungfu::EcmaOpcode::NEWOBJRANGE_IMM8_IMM8_V8:
            case kungfu::EcmaOpcode::NEWOBJRANGE_IMM16_IMM8_V8:
            case kungfu::EcmaOpcode::WIDE_NEWOBJRANGE_PREF_IMM16_V8:
                LowerNewObjRange(bcInfo);
                break;
            // -------- Category #9: Object/Array Creation --------
            case kungfu::EcmaOpcode::CREATEITERRESULTOBJ_V8_V8:
                LowerCreateIterResultObj(bcInfo);
                break;
            case kungfu::EcmaOpcode::CREATEEMPTYARRAY_IMM8:
            case kungfu::EcmaOpcode::CREATEEMPTYARRAY_IMM16:
                LowerCreateEmptyArray(bcInfo);
                break;
            case kungfu::EcmaOpcode::CREATEEMPTYOBJECT:
                LowerCreateEmptyObject();
                break;
            case kungfu::EcmaOpcode::CREATEOBJECTWITHBUFFER_IMM8_ID16:
            case kungfu::EcmaOpcode::CREATEOBJECTWITHBUFFER_IMM16_ID16:
                LowerCreateObjectWithBuffer(bcInfo);
                break;
            case kungfu::EcmaOpcode::CREATEOBJECTWITHEXCLUDEDKEYS_IMM8_V8_V8:
            case kungfu::EcmaOpcode::WIDE_CREATEOBJECTWITHEXCLUDEDKEYS_PREF_IMM16_V8_V8:
                LowerCreateObjectWithExcludedKeys(bcInfo);
                break;
            case kungfu::EcmaOpcode::CREATEARRAYWITHBUFFER_IMM8_ID16:
            case kungfu::EcmaOpcode::CREATEARRAYWITHBUFFER_IMM16_ID16:
                LowerCreateArrayWithBuffer(bcInfo);
                break;
            case kungfu::EcmaOpcode::CREATEREGEXPWITHLITERAL_IMM8_ID16_IMM8:
            case kungfu::EcmaOpcode::CREATEREGEXPWITHLITERAL_IMM16_ID16_IMM8:
                LowerCreateRegExpWithLiteral(bcInfo);
                break;
            // -------- Category #10: Class/Function/Field Definition --------
            case kungfu::EcmaOpcode::DEFINEMETHOD_IMM8_ID16_IMM8:
            case kungfu::EcmaOpcode::DEFINEMETHOD_IMM16_ID16_IMM8:
                LowerDefineMethod(bcInfo);
                break;
            case kungfu::EcmaOpcode::DEFINEGETTERSETTERBYVALUE_V8_V8_V8_V8:
                LowerDefineGetterSetterByValue(bcInfo);
                break;
            case kungfu::EcmaOpcode::DEFINECLASSWITHBUFFER_IMM8_ID16_ID16_IMM16_V8:
            case kungfu::EcmaOpcode::DEFINECLASSWITHBUFFER_IMM16_ID16_ID16_IMM16_V8:
                LowerDefineClassWithBuffer(bcInfo);
                break;
            case kungfu::EcmaOpcode::DEFINEFUNC_IMM8_ID16_IMM8:
            case kungfu::EcmaOpcode::DEFINEFUNC_IMM16_ID16_IMM8:
                LowerDefineFunc(bcInfo);
                break;
            case kungfu::EcmaOpcode::DEFINEPROPERTYBYNAME_IMM8_ID16_V8:
                LowerDefinePropertyByName(bcInfo, bcIndex);
                break;
            case kungfu::EcmaOpcode::DEFINEFIELDBYNAME_IMM8_ID16_V8:
                LowerDefineFieldByName(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_DEFINEFIELDBYVALUE_PREF_IMM8_V8_V8:
                LowerDefineFieldByValue(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_DEFINEFIELDBYINDEX_PREF_IMM8_IMM32_V8:
                LowerDefineFieldByIndex(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_CREATEPRIVATEPROPERTY_PREF_IMM16_ID16:
                LowerCreatePrivateProperty(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_DEFINEPRIVATEPROPERTY_PREF_IMM8_IMM16_IMM16_V8:
                LowerDefinePrivateProperty(bcInfo);
                break;
            // -------- Category #11: Iterators --------
            case kungfu::EcmaOpcode::GETPROPITERATOR:
                LowerGetPropIterator();
                break;
            case kungfu::EcmaOpcode::CLOSEITERATOR_IMM8_V8:
            case kungfu::EcmaOpcode::CLOSEITERATOR_IMM16_V8:
                LowerCloseIterator(bcInfo);
                break;
            case kungfu::EcmaOpcode::GETITERATOR_IMM8:
            case kungfu::EcmaOpcode::GETITERATOR_IMM16:
                LowerGetIterator();
                break;
            case kungfu::EcmaOpcode::GETNEXTPROPNAME_V8:
                LowerGetNextPropName(bcInfo);
                break;
            // -------- Category #12: Lexical Environment --------
            case kungfu::EcmaOpcode::NEWLEXENV_IMM8:
            case kungfu::EcmaOpcode::WIDE_NEWLEXENV_PREF_IMM16:
                LowerNewLexicalEnv(bcInfo);
                break;
            case kungfu::EcmaOpcode::NEWLEXENVWITHNAME_IMM8_ID16:
            case kungfu::EcmaOpcode::WIDE_NEWLEXENVWITHNAME_PREF_IMM16_ID16:
                LowerNewLexicalEnvWithName(bcInfo);
                break;
            case kungfu::EcmaOpcode::POPLEXENV:
                LowerPopLexicalEnv(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDLEXVAR_IMM4_IMM4:
            case kungfu::EcmaOpcode::LDLEXVAR_IMM8_IMM8:
            case kungfu::EcmaOpcode::WIDE_LDLEXVAR_PREF_IMM16_IMM16:
                LowerLdLexVar(bcInfo);
                break;
            case kungfu::EcmaOpcode::STLEXVAR_IMM4_IMM4:
            case kungfu::EcmaOpcode::STLEXVAR_IMM8_IMM8:
            case kungfu::EcmaOpcode::WIDE_STLEXVAR_PREF_IMM16_IMM16:
                LowerStLexVar(bcInfo);
                break;
            // -------- Category #13: Modules --------
            case kungfu::EcmaOpcode::STMODULEVAR_IMM8:
            case kungfu::EcmaOpcode::WIDE_STMODULEVAR_PREF_IMM16:
                LowerStModuleVar(bcInfo);
                break;
            case kungfu::EcmaOpcode::DYNAMICIMPORT:
                LowerDynamicImport();
                break;
            case kungfu::EcmaOpcode::LDEXTERNALMODULEVAR_IMM8:
            case kungfu::EcmaOpcode::WIDE_LDEXTERNALMODULEVAR_PREF_IMM16:
                LowerLdExternalModuleVar(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_LDLAZYMODULEVAR_PREF_IMM8:
            case kungfu::EcmaOpcode::CALLRUNTIME_WIDELDLAZYMODULEVAR_PREF_IMM16:
                LowerLdLazyExternalModuleVar(bcInfo);
                break;
            case kungfu::EcmaOpcode::GETMODULENAMESPACE_IMM8:
            case kungfu::EcmaOpcode::WIDE_GETMODULENAMESPACE_PREF_IMM16:
                LowerGetModuleNamespace(bcInfo);
                break;
            case kungfu::EcmaOpcode::WIDE_LDPATCHVAR_PREF_IMM16:
                LowerLdPatchVar(bcInfo);
                break;
            case kungfu::EcmaOpcode::WIDE_STPATCHVAR_PREF_IMM16:
                LowerStPatchVar(bcInfo);
                break;
            case kungfu::EcmaOpcode::LDLOCALMODULEVAR_IMM8:
            case kungfu::EcmaOpcode::WIDE_LDLOCALMODULEVAR_PREF_IMM16:
                LowerLdLocalModuleVar(bcInfo);
                break;
            // -------- Category #14: Miscellaneous --------
            case kungfu::EcmaOpcode::GETUNMAPPEDARGS:
                LowerGetUnmappedArgs();
                break;
            case kungfu::EcmaOpcode::TYPEOF_IMM8:
            case kungfu::EcmaOpcode::TYPEOF_IMM16:
                LowerTypeOf();
                break;
            case kungfu::EcmaOpcode::DELOBJPROP_V8:
                LowerDelObjProp(bcInfo);
                break;
            case kungfu::EcmaOpcode::ISIN_IMM8_V8:
                LowerIsIn(bcInfo);
                break;
            case kungfu::EcmaOpcode::INSTANCEOF_IMM8_V8:
                LowerInstanceOf(bcInfo);
                break;
            case kungfu::EcmaOpcode::GETTEMPLATEOBJECT_IMM8:
            case kungfu::EcmaOpcode::GETTEMPLATEOBJECT_IMM16:
                LowerGetTemplateObject();
                break;
            case kungfu::EcmaOpcode::SETOBJECTWITHPROTO_IMM8_V8:
            case kungfu::EcmaOpcode::SETOBJECTWITHPROTO_IMM16_V8:
                LowerSetObjectWithProto(bcInfo);
                break;
            case kungfu::EcmaOpcode::COPYDATAPROPERTIES_V8:
                LowerCopyDataProperties(bcInfo);
                break;
            case kungfu::EcmaOpcode::STARRAYSPREAD_V8_V8:
                LowerStoreArraySpread(bcInfo);
                break;
            case kungfu::EcmaOpcode::COPYRESTARGS_IMM8:
            case kungfu::EcmaOpcode::WIDE_COPYRESTARGS_PREF_IMM16:
                LowerCopyRestArgs(bcInfo);
                break;
            case kungfu::EcmaOpcode::TESTIN_IMM8_IMM16_IMM16:
                LowerTestIn(bcInfo);
                break;
            case kungfu::EcmaOpcode::CALLRUNTIME_NOTIFYCONCURRENTRESULT_PREF_NONE:
                LowerNotifyConcurrentResult();
                break;
            // -------- Category #15: Exceptions --------
            case kungfu::EcmaOpcode::THROW_PREF_NONE:
                LowerThrow();
                break;
            case kungfu::EcmaOpcode::THROW_CONSTASSIGNMENT_PREF_V8:
                LowerThrowConstAssignment(bcInfo);
                break;
            case kungfu::EcmaOpcode::THROW_NOTEXISTS_PREF_NONE:
                LowerThrowNotExists();
                break;
            case kungfu::EcmaOpcode::THROW_PATTERNNONCOERCIBLE_PREF_NONE:
                LowerThrowPatternNonCoercible();
                break;
            case kungfu::EcmaOpcode::THROW_DELETESUPERPROPERTY_PREF_NONE:
                LowerThrowDeleteSuperProperty();
                break;
            case kungfu::EcmaOpcode::THROW_IFNOTOBJECT_PREF_V8:
                if (LowerThrowIfNotObject(bcInfo) == LoweringResult::BLOCK_TERMINATED) {
                    return false;
                }
                break;
            case kungfu::EcmaOpcode::THROW_UNDEFINEDIFHOLE_PREF_V8_V8:
                if (LowerThrowUndefinedIfHole(bcInfo) == LoweringResult::BLOCK_TERMINATED) {
                    return false;
                }
                break;
            case kungfu::EcmaOpcode::THROW_UNDEFINEDIFHOLEWITHNAME_PREF_ID16:
                if (LowerThrowUndefinedIfHoleWithName(bcInfo) == LoweringResult::BLOCK_TERMINATED) {
                    return false;
                }
                break;
            case kungfu::EcmaOpcode::THROW_IFSUPERNOTCORRECTCALL_PREF_IMM8:
            case kungfu::EcmaOpcode::THROW_IFSUPERNOTCORRECTCALL_PREF_IMM16:
                LowerThrowIfSuperNotCorrectCall(bcInfo);
                break;
            // -------- Category #16: Control Flow --------
            case kungfu::EcmaOpcode::JEQZ_IMM8:
            case kungfu::EcmaOpcode::JEQZ_IMM16:
            case kungfu::EcmaOpcode::JEQZ_IMM32:
                LowerJumpIfZero();
                break;
            case kungfu::EcmaOpcode::JNEZ_IMM8:
            case kungfu::EcmaOpcode::JNEZ_IMM16:
            case kungfu::EcmaOpcode::JNEZ_IMM32:
                LowerJumpIfNonZero();
                break;
            case kungfu::EcmaOpcode::JMP_IMM8:
            case kungfu::EcmaOpcode::JMP_IMM16:
            case kungfu::EcmaOpcode::JMP_IMM32:
                LowerJumpConstant();
                break;
            case kungfu::EcmaOpcode::RETURNUNDEFINED:
                if (!self->preproc_->GetCompilationUnit()->IsTopLevel()) {
                    self->FinishInlineReturn(currentBlock, self->undefinedValue_, compileInfoFacts_);
                } else {
                    self->FinishBlockWith<ReturnVertex>(currentBlock, {self->undefinedValue_});
                }
                return false;
            case kungfu::EcmaOpcode::RETURN:
                if (!self->preproc_->GetCompilationUnit()->IsTopLevel()) {
                    self->FinishInlineReturn(currentBlock, frameState.GetAcc(), compileInfoFacts_);
                } else {
                    self->FinishBlockWith<ReturnVertex>(currentBlock, {frameState.GetAcc()});
                }
                return false;
            default:
                UNREACHABLE();
        }
        return currentBlock->GetControlVertex() == nullptr;
    }

    void EmitUnconditionalDeopt()
    {
        currentBlock->SetDeferred(true);
        constexpr auto DEOPT_TYPE = kungfu::DeoptType::INSUFFICIENTPROFILE;
        uint32_t bytecodeOffset = self->preproc_->GetBytecodeOffset(currentBcIndex);
        auto *deopt = self->FinishBlockWith<DeoptVertex>(currentBlock, {}, self->chunk_, DEOPT_TYPE, bytecodeOffset);
        deopt->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(currentBcIndex));
    }

    // -------- Category #2: Constant Loads --------

    void LowerLdTaggedConstant(JSTaggedType taggedValue)
    {
        frameState.SetAcc(self->graph_->GetTaggedConstant(taggedValue));
    }

    void LowerLdaiImm32(const BytecodeInfo *bcInfo)
    {
        frameState.SetAcc(TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0)));
    }

    void LowerFldaiImm64(const BytecodeInfo *bcInfo)
    {
        JSTaggedType taggedValue = JSTaggedValue(base::bit_cast<double>(GetImmediate(bcInfo, 0))).GetRawData();
        frameState.SetAcc(self->graph_->GetTaggedConstant(taggedValue));
    }

    void LowerLdString(const BytecodeInfo *bcInfo)
    {
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *res = StringFromConstPool(stringId);
        compileInfoFacts_->EnsureType(res, NodeInfo::NodeType::STRING);
        frameState.SetAcc(res);
    }

    void LowerLdBigInt(const BytecodeInfo *bcInfo)
    {
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *numberBigInt = StringFromConstPool(stringId);
        RuntimeCallToAccWithLazyDeopt({numberBigInt}, RTSTUB_ID(LdBigInt));
    }

    // -------- Category #3: Unary Arithmetic --------

    void LowerInc()
    {
        ValueVertex *value = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldUnaryConstant(value, UnaryFoldOp::INC, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildUnaryOperation(CommonStubID::Inc);
        frameState.SetAcc(result);
    }

    void LowerDec()
    {
        ValueVertex *value = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldUnaryConstant(value, UnaryFoldOp::DEC, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildUnaryOperation(CommonStubID::Dec);
        frameState.SetAcc(result);
    }

    void LowerNeg()
    {
        ValueVertex *value = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldUnaryConstant(value, UnaryFoldOp::NEG, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildUnaryOperation(CommonStubID::Neg);
        frameState.SetAcc(result);
    }

    void LowerNot()
    {
        ValueVertex *value = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldUnaryConstant(value, UnaryFoldOp::NOT, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildUnaryOperation(CommonStubID::Not);
        frameState.SetAcc(result);
    }

    // -------- Category #4: Binary Arithmetic --------

    ValueVertex *TaggedConstantFromFoldedValue(JSTaggedValue value)
    {
        ValueVertex *constant = self->graph_->GetTaggedConstant(value.GetRawData());
        compileInfoFacts_->EnsureType(constant, NodeTypeFromJSTaggedValue(value));
        return constant;
    }

    void LowerAdd2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::ADD, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBinaryOperation(BinaryOpKind::ADD);
        frameState.SetAcc(result);
    }

    void LowerSub2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::SUB, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBinaryOperation(BinaryOpKind::SUB);
        frameState.SetAcc(result);
    }

    void LowerMul2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::MUL, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBinaryOperation(BinaryOpKind::MUL);
        frameState.SetAcc(result);
    }

    void LowerDiv2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::DIV, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBinaryOperation(BinaryOpKind::DIV);
        frameState.SetAcc(result);
    }

    void LowerMod2(const BytecodeInfo * /*bcInfo*/)
    {
        ValueVertex *result = BuildBinaryOperation(BinaryOpKind::MOD);
        frameState.SetAcc(result);
    }

    void LowerExp(const BytecodeInfo *bcInfo)
    {
        ValueVertex *left = LoadRegister(bcInfo, 0);
        ValueVertex *right = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({left, right}, RTSTUB_ID(Exp));
    }

    void LowerShl2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::SHL, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBitwiseOperation(IntBitwiseKind::SHIFT_LEFT);
        frameState.SetAcc(result);
    }

    void LowerShr2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::SHR, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBitwiseOperation(IntBitwiseKind::SHIFT_RIGHT_LOGICAL);
        frameState.SetAcc(result);
    }

    void LowerAshr2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::ASHR, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBitwiseOperation(IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC);
        frameState.SetAcc(result);
    }

    void LowerAnd2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::AND, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBitwiseOperation(IntBitwiseKind::BITWISE_AND);
        frameState.SetAcc(result);
    }

    void LowerOr2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::OR, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBitwiseOperation(IntBitwiseKind::BITWISE_OR);
        frameState.SetAcc(result);
    }

    void LowerXor2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldBinaryConstant(x, y, BinaryFoldOp::XOR, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        ValueVertex *result = BuildBitwiseOperation(IntBitwiseKind::BITWISE_XOR);
        frameState.SetAcc(result);
    }

    // -------- Category #5: Comparisons --------

    bool TryFoldCompareAtBytecode(const BytecodeInfo *bcInfo, BinaryFoldOp foldOp)
    {
        ValueVertex *x = LoadRegister(bcInfo, 0);
        ValueVertex *y = frameState.GetAcc();
        JSTaggedValue folded;
        if (!TryFoldBinaryConstant(x, y, foldOp, &folded)) {
            return false;
        }
        frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
        return true;
    }

    void LowerCompare(const BytecodeInfo *bcInfo, BinaryFoldOp foldOp, JSCondition condition)
    {
        if (TryFoldCompareAtBytecode(bcInfo, foldOp)) {
            return;
        }
        ValueVertex *result = BuildCompareOperation(condition);
        if (result == nullptr) {
            ASSERT(currentBlock->GetControlVertex() != nullptr);
            return;
        }
        frameState.SetAcc(result);
    }

    void LowerEq(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::EQ, JSCondition::EQUAL);
    }

    void LowerNotEq(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::NOT_EQ, JSCondition::NOT_EQUAL);
    }

    void LowerLess(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::LESS, JSCondition::LESS_THAN);
    }

    void LowerLessEq(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::LESS_EQ, JSCondition::LESS_THAN_OR_EQUAL);
    }

    void LowerGreater(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::GREATER, JSCondition::GREATER_THAN);
    }

    void LowerGreaterEq(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::GREATER_EQ, JSCondition::GREATER_THAN_OR_EQUAL);
    }

    void LowerStrictNotEq(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::STRICT_NOT_EQ, JSCondition::STRICT_NOT_EQUAL);
    }

    void LowerStrictEq(const BytecodeInfo *bcInfo)
    {
        LowerCompare(bcInfo, BinaryFoldOp::STRICT_EQ, JSCondition::STRICT_EQUAL);
    }

    void LowerIsTrue()
    {
        LowerToBoolean(true);
    }

    void LowerIsFalse()
    {
        LowerToBoolean(false);
    }

    void LowerToBoolean(bool trueIfTruthy)
    {
        frameState.SetAcc(BuildToBoolean(frameState.GetAcc(), trueIfTruthy));
    }

    ValueVertex *TryBuildBooleanWithoutCall(ValueVertex *value, bool trueIfTruthy)
    {
        if (ValueVertex *cached = compileInfoFacts_->LookupTruthinessResult(value, trueIfTruthy)) {
            return cached;
        }
        auto finish = [this, value, trueIfTruthy](ValueVertex *result) {
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            compileInfoFacts_->RecordTruthinessResult(value, trueIfTruthy, result);
            return result;
        };
        bool toBoolean = false;
        if (TryFoldToBooleanConstant(value, &toBoolean)) {
            return finish(GetBooleanConstant(trueIfTruthy ? toBoolean : !toBoolean));
        }
        // Static type facts are guaranteed by checked producers: no guard is needed.
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::BOOLEAN)) {
            return finish(trueIfTruthy ? value : BuildTaggedNotEqual(value, GetBooleanConstant(true)));
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NULL_OR_UNDEFINED)) {
            return finish(GetBooleanConstant(!trueIfTruthy));
        }
        if (IsAlwaysTruthyHeapObject(value)) {
            return finish(GetBooleanConstant(trueIfTruthy));
        }
        ValueVertex *result = TryBuildKnownIntToBoolean(value, trueIfTruthy);
        if (result == nullptr && compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NUMBER)) {
            result = BuildNumberToBoolean(value, trueIfTruthy);
        }
        if (result == nullptr && compileInfoFacts_->CheckType(value, NodeInfo::NodeType::STRING)) {
            result = self->NewVertex<StringToBooleanVertex>(compileInfoFacts_, currentBlock, {value}, trueIfTruthy);
        }
        return result == nullptr ? nullptr : finish(result);
    }

    ValueVertex *BuildToBoolean(ValueVertex *value, bool trueIfTruthy)
    {
        ValueVertex *result = TryBuildBooleanWithoutCall(value, trueIfTruthy);
        if (result == nullptr) {
            OperationFeedback feedback = self->pgoContext_.ReadOperationFeedback(currentBcInfo);
            switch (feedback.hint) {
                case ArkSteedOperationHint::BOOLEAN:
                    BuildDeoptIfNotBoolean(value);
                    compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::BOOLEAN);
                    result = trueIfTruthy ? value : BuildTaggedNotEqual(value, GetBooleanConstant(true));
                    break;
                case ArkSteedOperationHint::UNDEFINED_OR_NULL:
                    BuildDeoptIfNotUndefinedOrNull(value);
                    compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::NULL_OR_UNDEFINED);
                    result = GetBooleanConstant(!trueIfTruthy);
                    break;
                case ArkSteedOperationHint::INT:
                    result = BuildI32ToBoolean(BuildCheckedTaggedIntToI32(value), trueIfTruthy);
                    break;
                case ArkSteedOperationHint::NUMBER:
                    // Double-only sites skip the int arm of the fused vertex;
                    // mixed int/double sites keep it to avoid deopt loops.
                    if (feedback.IsDoubleOnly()) {
                        result = BuildTaggedDoubleToBoolean(value, trueIfTruthy);
                    } else {
                        result = BuildNumberToBoolean(value, trueIfTruthy);
                    }
                    break;
                default:
                    result = CommonStubCallToAccWithLazyDeopt(
                        {value}, trueIfTruthy ? CommonStubID::ToBooleanTrue : CommonStubID::ToBooleanFalse,
                        SideEffectKind::SAFE_CALL);
                    break;
            }
        }
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
        compileInfoFacts_->RecordTruthinessResult(value, trueIfTruthy, result);
        return result;
    }

    bool IsAlwaysTruthyHeapObject(ValueVertex *value) const
    {
        // SYMBOL and JS_RECEIVER exclude string ("" is falsy) and bigint (0n is falsy),
        // and ArkTS has no undetectable objects: ToBoolean of such values is constant true.
        constexpr NodeInfo::NodeType alwaysTruthy =
            NodeInfo::UnionNodeType(NodeInfo::NodeType::SYMBOL, NodeInfo::NodeType::JS_RECEIVER);
        return compileInfoFacts_->CheckType(value, alwaysTruthy);
    }

    // -------- Category #6: Type Conversions --------

    ValueVertex *BuildNumberToBoolean(ValueVertex *value, bool trueIfNonZero)
    {
        // Values already materialized as f64 use it directly; the tagged
        // form would require re-boxing.
        if (ValueVertex *f64 = compileInfoFacts_->TryGetAlternative(value, AlternativeNodes::Kind::HOLEY_FLOAT64)) {
            ValueVertex *result = self->NewVertex<Float64ToBooleanVertex>(
                compileInfoFacts_, currentBlock, {f64}, trueIfNonZero);
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            return result;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            return BuildI32ToBoolean(BuildTaggedIntToI32(value), trueIfNonZero);
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::DOUBLE)) {
            return BuildTaggedDoubleToBoolean(value, trueIfNonZero);
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NUMBER)) {
            ValueVertex *result =
                self->NewVertex<NumberToBooleanVertex>(compileInfoFacts_, currentBlock, {value}, trueIfNonZero);
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            return result;
        }
        // Otherwise the fused vertex: the tag dispatch is the NOTNUMBER1
        // guard, ints test the raw low-32 bits, tagged doubles decode in
        // place for the branchless magnitude trick.
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<TaggedNumberToBooleanVertex>(inputs, trueIfNonZero);
        return VertexBuilder<TaggedNumberToBooleanVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<TaggedNumberToBooleanVertex>(
                    currentBlock, inputs, self->chunk_, self->preproc_->GetBytecodeOffset(bcIndex), trueIfNonZero);
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](TaggedNumberToBooleanVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](TaggedNumberToBooleanVertex *result) {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::NUMBER);
                compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            })
            .Build();
    }

    ValueVertex *BuildTaggedDoubleToBoolean(ValueVertex *value, bool trueIfNonZero)
    {
        // Values already materialized as f64 use it directly; the tagged
        // form would require re-boxing.
        if (ValueVertex *f64 = compileInfoFacts_->TryGetAlternative(value, AlternativeNodes::Kind::HOLEY_FLOAT64)) {
            ValueVertex *result = self->NewVertex<Float64ToBooleanVertex>(
                compileInfoFacts_, currentBlock, {f64}, trueIfNonZero);
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            return result;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::DOUBLE)) {
            ValueVertex *result =
                self->NewVertex<DoubleToBooleanVertex>(compileInfoFacts_, currentBlock, {value}, trueIfNonZero);
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            return result;
        }
        // Double-only site: the tag check is the NOTDOUBLE1 guard, the decoded
        // payload feeds the branchless magnitude trick.
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<TaggedDoubleToBooleanVertex>(inputs, trueIfNonZero);
        return VertexBuilder<TaggedDoubleToBooleanVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<TaggedDoubleToBooleanVertex>(
                    currentBlock, inputs, self->chunk_, self->preproc_->GetBytecodeOffset(bcIndex), trueIfNonZero);
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](TaggedDoubleToBooleanVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](TaggedDoubleToBooleanVertex *result) {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::DOUBLE);
                compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            })
            .Build();
    }

    ValueVertex *BuildBooleanToNumber(ValueVertex *value)
    {
        // A contradictory PGO guard can leave NONE on its unreachable continuation.
        ASSERT(NodeInfo::NodeTypeIs(compileInfoFacts_->GetKnownType(value), NodeInfo::NodeType::BOOLEAN));
        ValueVertex *raw = self->NewVertex<TaggedToRawI64Vertex>(compileInfoFacts_, currentBlock, {value});
        ValueVertex *maskOne = self->graph_->GetInt64Constant(1);
        ValueVertex *masked = self->NewVertex<I64BitwiseBinaryVertex>(
            compileInfoFacts_, currentBlock, {raw, maskOne}, IntBitwiseKind::BITWISE_AND);
        ValueVertex *result = self->NewVertex<I64ToTaggedIntVertex>(compileInfoFacts_, currentBlock, {masked});
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::INT);
        return result;
    }

    ValueVertex *BuildUndefinedOrNullToNumber(ValueVertex *value)
    {
        ASSERT(NodeInfo::NodeTypeIs(compileInfoFacts_->GetKnownType(value), NodeInfo::NodeType::NULL_OR_UNDEFINED));
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NULL_TYPE)) {
            return self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_ZERO);
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::UNDEFINED)) {
            return self->graph_->GetTaggedConstant(base::NumberHelper::GetNaN());
        }
        ValueVertex *raw = self->NewVertex<TaggedToRawI64Vertex>(compileInfoFacts_, currentBlock, {value});
        ValueVertex *undefinedValue =
            self->graph_->GetInt64Constant(static_cast<int64_t>(JSTaggedValue::VALUE_UNDEFINED));
        ValueVertex *nanValue = self->graph_->GetTaggedConstant(base::NumberHelper::GetNaN());
        ValueVertex *zeroValue = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_ZERO);
        ValueVertex *result = BuildSelect<BranchIfInt64CompareVertex>(
            {raw, undefinedValue}, self->AccIndex(),
            [&]() -> ValueVertex * { return nanValue; },
            [&]() -> ValueVertex * { return zeroValue; },
            Condition::EQUAL);
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::NUMBER);
        return result;
    }

    ValueVertex *TryBuildKnownNumericConversion(ValueVertex *value, bool allowBigInt)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NUMBER)) {
            return value;
        }
        if (allowBigInt && compileInfoFacts_->CheckType(value, NodeInfo::NodeType::BIGINT)) {
            return value;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::BOOLEAN)) {
            return BuildBooleanToNumber(value);
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NULL_OR_UNDEFINED)) {
            return BuildUndefinedOrNullToNumber(value);
        }
        return nullptr;
    }

    // Shared PGO specialization for ToNumber/ToNumeric: boolean and
    // null/undefined sites convert inline, number sites pass through behind an
    // eager-deopt guard, and ToNumeric additionally passes bigint through.
    // Polymorphic bits never match a single hint, so such sites conservatively
    // fall back to the runtime call. Returns false when the feedback does not
    // justify a specialization.
    bool TrySpecializeNumericConversion(ValueVertex *value, bool allowBigInt)
    {
        OperationFeedback feedback = self->pgoContext_.ReadOperationFeedback(currentBcInfo);
        switch (feedback.hint) {
            case ArkSteedOperationHint::BOOLEAN:
                BuildDeoptIfNotBoolean(value);
                frameState.SetAcc(BuildBooleanToNumber(value));
                return true;
            case ArkSteedOperationHint::UNDEFINED_OR_NULL:
                BuildDeoptIfNotUndefinedOrNull(value);
                frameState.SetAcc(BuildUndefinedOrNullToNumber(value));
                return true;
            case ArkSteedOperationHint::INT:
            case ArkSteedOperationHint::NUMBER:
                BuildDeoptIfNotNumber(value);
                frameState.SetAcc(value);
                return true;
            case ArkSteedOperationHint::BIG_INT:
                if (allowBigInt) {
                    BuildDeoptIfNotBigInt(value);
                    frameState.SetAcc(value);
                    return true;
                }
                return false;
            default:
                return false;
        }
    }

    void LowerToNumber()
    {
        ValueVertex *value = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldUnaryConstant(value, UnaryFoldOp::TO_NUMBER, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        if (ValueVertex *converted = TryBuildKnownNumericConversion(value, /* allowBigInt */ false)) {
            frameState.SetAcc(converted);
            return;
        }
        if (TrySpecializeNumericConversion(value, false)) {
            return;
        }
        RuntimeCallToAccWithLazyDeopt({value}, RTSTUB_ID(ToNumber));
    }

    void LowerToNumeric()
    {
        ValueVertex *value = frameState.GetAcc();
        JSTaggedValue folded;
        if (TryFoldUnaryConstant(value, UnaryFoldOp::TO_NUMERIC, &folded)) {
            frameState.SetAcc(TaggedConstantFromFoldedValue(folded));
            return;
        }
        if (ValueVertex *converted = TryBuildKnownNumericConversion(value, /* allowBigInt */ true)) {
            frameState.SetAcc(converted);
            return;
        }
        if (TrySpecializeNumericConversion(value, true)) {
            return;
        }
        RuntimeCallToAccWithLazyDeopt({value}, RTSTUB_ID(ToNumeric));
    }

    void LowerToPropertyKey()
    {
        ValueVertex *value = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({value}, RTSTUB_ID(ToPropertyKey));
    }

    // -------- Category #7: Property Access --------

    void LowerLdObjByName(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = frameState.GetAcc();
        uint16_t constDataId = GetConstDataId(bcInfo, 1);
        if (TryBuildLoadNamedProperty(bcInfo, bcIndex, receiver, constDataId)) {
            return;
        }
        ValueVertex *id = self->graph_->GetIntPtrConstant(static_cast<intptr_t>(constDataId));
        CommonStubCallToAccWithICAndLazyDeopt(bcInfo, {receiver, id, GlobalEnv()}, CommonStubID::GetPropertyByName);
    }

    void LowerStObjByName(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 2);  // 2: receiver register index
        uint16_t constDataId = GetConstDataId(bcInfo, 1);
        ValueVertex *value = frameState.GetAcc();

        NamedStoreAccessSet access;
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        if (factory.TryBuildNamedStoreAccessInfo(0, &access) &&
            TryLowerNamedStoreAccessSet(bcIndex, access, receiver, value, PropertyKeyForConstDataId(constDataId))) {
            return;
        }
        if (TryBuildStoreNamedProperty(bcIndex, receiver, constDataId, value)) {
            return;
        }
        ValueVertex *id = self->graph_->GetIntPtrConstant(static_cast<intptr_t>(constDataId));
        CommonStubCallWithICAndLazyDeopt(bcInfo, {receiver, id, value, GlobalEnv()}, CommonStubID::SetPropertyByName);
    }

    void LowerLdObjByValue(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 1);
        ValueVertex *key = frameState.GetAcc();
        if (TryFoldConstantStringElement(receiver, key)) {
            return;
        }
        if (TryBuildLoadPropertyByValue(bcInfo, bcIndex, receiver, key)) {
            return;
        }
        CommonStubCallToAccWithICAndLazyDeopt(bcInfo, {receiver, key, GlobalEnv()}, CommonStubID::GetPropertyByValue);
    }

    void LowerStObjByValue(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 1);
        ValueVertex *key = LoadRegister(bcInfo, 2);  // 2: key register index
        ValueVertex *value = frameState.GetAcc();
        ElementStoreAccessInfo access;
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        if (factory.TryBuildElementStoreAccessInfo(0, &access) &&
            TryLowerElementStoreInBounds(bcIndex, access, receiver, key, value)) {
            return;
        }
        CommonStubCallWithICAndLazyDeopt(bcInfo, {receiver, key, value, GlobalEnv()}, CommonStubID::SetPropertyByValue);
    }

    void LowerLdObjByIndex(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 1);
        ValueVertex *index = self->graph_->GetInt32Constant(GetImmediate<int>(bcInfo, 0));
        CommonStubCallToAccWithLazyDeopt({receiver, index, GlobalEnv()}, CommonStubID::LdObjByIndex);
    }

    void LowerStObjByIndex(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 0);
        ValueVertex *index = self->graph_->GetInt32Constant(GetImmediate<int>(bcInfo, 1));
        ValueVertex *value = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, index, value, GlobalEnv()}, CommonStubID::StObjByIndex);
    }

    void LowerLdThisByValue(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadParam(THIS_OBJECT_PARAM_INDEX);
        ValueVertex *key = frameState.GetAcc();
        if (TryBuildLoadPropertyByValue(bcInfo, bcIndex, receiver, key)) {
            return;
        }
        CommonStubCallToAccWithICAndLazyDeopt(bcInfo, {receiver, key, GlobalEnv()}, CommonStubID::GetPropertyByValue);
    }

    void LowerStThisByValue(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadParam(THIS_OBJECT_PARAM_INDEX);
        ValueVertex *key = LoadRegister(bcInfo, 1);
        ValueVertex *value = frameState.GetAcc();
        ElementStoreAccessInfo access;
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        if (factory.TryBuildElementStoreAccessInfo(0, &access) &&
            TryLowerElementStoreInBounds(bcIndex, access, receiver, key, value)) {
            return;
        }
        CommonStubCallWithICAndLazyDeopt(bcInfo, {receiver, key, value, GlobalEnv()}, CommonStubID::SetPropertyByValue);
    }

    void LowerLdThisByName(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadParam(THIS_OBJECT_PARAM_INDEX);
        uint16_t constDataId = GetConstDataId(bcInfo, 1);
        if (TryBuildLoadNamedProperty(bcInfo, bcIndex, receiver, constDataId)) {
            return;
        }
        ValueVertex *id = self->graph_->GetIntPtrConstant(static_cast<intptr_t>(constDataId));
        CommonStubCallToAccWithICAndLazyDeopt(bcInfo, {receiver, id, GlobalEnv()}, CommonStubID::GetPropertyByName);
    }

    void LowerStThisByName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadParam(THIS_OBJECT_PARAM_INDEX);
        ValueVertex *id = self->graph_->GetIntPtrConstant(GetConstDataId<intptr_t>(bcInfo, 1));
        ValueVertex *value = frameState.GetAcc();
        CommonStubCallWithICAndLazyDeopt(bcInfo, {receiver, id, value, GlobalEnv()}, CommonStubID::SetPropertyByName);
    }

    void LowerLdSuperByValue(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *propKey = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({thisObj, propKey, jsFunc}, RTSTUB_ID(OptLdSuperByValue));
    }

    void LowerStSuperByValue(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *propKey = LoadRegister(bcInfo, 1);
        ValueVertex *value = frameState.GetAcc();
        RuntimeCallWithLazyDeopt({thisObj, propKey, value, jsFunc}, RTSTUB_ID(OptStSuperByValue));
    }

    void LowerLdSuperByName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *thisObj = frameState.GetAcc();
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *prop = StringFromConstPool(stringId);
        RuntimeCallToAccWithLazyDeopt({thisObj, prop, jsFunc}, RTSTUB_ID(OptLdSuperByValue));
    }

    void LowerStSuperByName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *thisObj = LoadRegister(bcInfo, 1);
        ValueVertex *value = frameState.GetAcc();
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *prop = StringFromConstPool(stringId);
        RuntimeCallWithLazyDeopt({thisObj, prop, value, jsFunc}, RTSTUB_ID(OptStSuperByValue));
    }

    void LowerStOwnByValue(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 0);
        ValueVertex *key = LoadRegister(bcInfo, 1);
        ValueVertex *value = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, key, value, GlobalEnv()}, CommonStubID::StOwnByValue);
    }

    void LowerStOwnByIndex(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 1);  // 1: receiver register index
        int indexValue = GetImmediate<int>(bcInfo, 2);  // 2: immediate index
        ValueVertex *value = frameState.GetAcc();
        ElementStoreAccessInfo access;
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        if (factory.TryBuildElementStoreAccessInfo(0, &access) &&
            TryLowerElementStoreAppend(bcIndex, access, receiver, TaggedConstantFromInt32(indexValue), value,
                                       CommonStubID::StOwnByIndex)) {
            return;
        }
        ValueVertex *index = self->graph_->GetInt32Constant(indexValue);
        CommonStubCallWithLazyDeopt({receiver, index, value, GlobalEnv()}, CommonStubID::StOwnByIndex);
    }

    void LowerWideStOwnByIndex(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 0);
        ValueVertex *index = self->graph_->GetInt32Constant(GetImmediate<int>(bcInfo, 1));
        ValueVertex *value = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, index, value, GlobalEnv()}, CommonStubID::StOwnByIndex);
    }

    void LowerStOwnByName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *propKey = StringFromConstPool(stringId);
        ValueVertex *receiver = LoadRegister(bcInfo, 1);
        ValueVertex *accValue = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, propKey, accValue, GlobalEnv()}, CommonStubID::StOwnByName);
    }

    void LowerStOwnByValueWithNameSet(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 0);
        ValueVertex *propKey = LoadRegister(bcInfo, 1);
        ValueVertex *accValue = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, propKey, accValue, GlobalEnv()},
                                    CommonStubID::StOwnByValueWithNameSet);
    }

    void LowerStOwnByNameWithNameSet(const BytecodeInfo *bcInfo)
    {
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *propKey = StringFromConstPool(stringId);
        ValueVertex *receiver = LoadRegister(bcInfo, 1);
        ValueVertex *accValue = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, propKey, accValue, GlobalEnv()},
                                    CommonStubID::StOwnByNameWithNameSet);
    }

    bool TryBuildLoadGlobalCell(uint32_t bcIndex, const BytecodeInfo *bcInfo)
    {
        std::optional<ArkSteedObjectRef> boxRef = TryGetGlobalCellBox(bcInfo);
        if (!boxRef.has_value()) {
            return false;
        }
        ValueVertex *box = GetHeapConstant(boxRef.value());
        if (box == nullptr) {
            return false;
        }
        ArkSteedHeapBroker::PermanentGlobalCell cell;
        if (!self->pgoContext_.GetBroker()->TryGetPermanentGlobalCell(GetConstDataId<uint16_t>(bcInfo, 1),
                                                                      boxRef.value(), &cell)) {
            frameState.SetAcc(BuildGlobalCellBoxValue(bcIndex, box));
            return true;
        }
        // As for Maglev's non-configurable cells: the box never holds Hole, and a
        // read-only one is a constant.
        ValueVertex *value = nullptr;
        if (cell.constant) {
            value = cell.object.IsSafeForCompile() ? GetHeapConstant(cell.object)
                                                   : self->graph_->GetTaggedConstant(cell.primitive);
        }
        if (value == nullptr) {
            value = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {box},
                                                           static_cast<int32_t>(PropertyBox::VALUE_OFFSET));
            compileInfoFacts_->RecordNonHole(value);
        }
        frameState.SetAcc(value);
        return true;
    }

    bool TryBuildStoreGlobalCell(uint32_t bcIndex, const BytecodeInfo *bcInfo)
    {
        std::optional<ArkSteedObjectRef> boxRef = TryGetGlobalCellBox(bcInfo);
        if (!boxRef.has_value()) {
            return false;
        }
        ValueVertex *box = GetHeapConstant(boxRef.value());
        if (box == nullptr) {
            return false;
        }
        ArkSteedHeapBroker::PermanentGlobalCell cell;
        // A permanent box needs no validity check before the store.
        if (!self->pgoContext_.GetBroker()->TryGetPermanentGlobalCell(GetConstDataId<uint16_t>(bcInfo, 1),
                                                                      boxRef.value(), &cell) || cell.constant) {
            BuildGlobalCellBoxValue(bcIndex, box);
        }
        BuildStoreTaggedField(box, static_cast<int32_t>(PropertyBox::VALUE_OFFSET), frameState.GetAcc());
        return true;
    }

    void LowerTryLdGlobalByName(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        if (!TryBuildLoadGlobalCell(bcIndex, bcInfo)) {
            ValueVertex *id = self->graph_->GetIntPtrConstant(GetConstDataId<intptr_t>(bcInfo, 1));
            CommonStubCallToAccWithICAndLazyDeopt(bcInfo, {id, GlobalEnv()}, CommonStubID::TryLdGlobalByName);
        }
    }

    void LowerTryStGlobalByName(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        if (!TryBuildStoreGlobalCell(bcIndex, bcInfo)) {
            ValueVertex *id = self->graph_->GetIntPtrConstant(GetConstDataId<intptr_t>(bcInfo, 1));
            ValueVertex *value = frameState.GetAcc();
            CommonStubCallWithICAndLazyDeopt(bcInfo, {id, value, GlobalEnv()}, CommonStubID::TryStGlobalByName);
        }
    }

    void LowerLdGlobalVar(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        if (!TryBuildLoadGlobalCell(bcIndex, bcInfo)) {
            ValueVertex *id = self->graph_->GetIntPtrConstant(GetConstDataId<intptr_t>(bcInfo, 1));
            CommonStubCallToAccWithICAndLazyDeopt(bcInfo, {id, GlobalEnv()}, CommonStubID::LdGlobalVar);
        }
    }

    void LowerStGlobalVar(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        if (!TryBuildStoreGlobalCell(bcIndex, bcInfo)) {
            ValueVertex *id = self->graph_->GetIntPtrConstant(GetConstDataId<intptr_t>(bcInfo, 1));
            ValueVertex *value = frameState.GetAcc();
            CommonStubCallWithICAndLazyDeopt(bcInfo, {id, value, GlobalEnv()}, CommonStubID::StGlobalVar);
        }
    }

    void LowerStConstToGlobalRecord(const BytecodeInfo *bcInfo, bool isConst)
    {
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *propKey = StringFromConstPool(stringId);
        ValueVertex *value = frameState.GetAcc();
        ValueVertex *isConstGate = isConst ? self->graph_->GetTaggedConstant(JSTaggedValue::True().GetRawData())
                                           : self->graph_->GetTaggedConstant(JSTaggedValue::False().GetRawData());
        RuntimeCallWithLazyDeopt({propKey, value, isConstGate}, RTSTUB_ID(StGlobalRecord));
    }

    void LowerLdGlobal()
    {
        constexpr int32_t offset = static_cast<int32_t>(GlobalEnv::HEADER_SIZE + GlobalEnv::JS_GLOBAL_OBJECT_INDEX *
                                                                                     JSTaggedValue::TaggedTypeSize());

        frameState.SetAcc(
            self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {GlobalEnv()}, offset));
    }

    void LowerLdSymbol()
    {
        constexpr int32_t offset = static_cast<int32_t>(GlobalEnv::HEADER_SIZE + GlobalEnv::SYMBOL_FUNCTION_INDEX *
                                                                                     JSTaggedValue::TaggedTypeSize());

        frameState.SetAcc(
            self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {GlobalEnv()}, offset));
    }

    void LowerLdPrivateProperty(const BytecodeInfo *bcInfo)
    {
        ValueVertex *levelIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));
        ValueVertex *slotIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 2));
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 3);  // 3: lexicalEnv register index
        ValueVertex *obj = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({lexicalEnv, levelIndex, slotIndex, obj}, RTSTUB_ID(LdPrivateProperty));
    }

    void LowerStPrivateProperty(const BytecodeInfo *bcInfo)
    {
        ValueVertex *levelIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));
        ValueVertex *slotIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 2));
        ValueVertex *obj = LoadRegister(bcInfo, 3);         // 3: obj register index
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 4);  // 4: lexicalEnv register index
        ValueVertex *value = frameState.GetAcc();
        RuntimeCallWithLazyDeopt({lexicalEnv, levelIndex, slotIndex, obj, value}, RTSTUB_ID(StPrivateProperty));
    }

    // -------- Category #8: Function Calls --------

    struct PreparedInlineCall {
        ArkSteedCompilationUnit *unit {nullptr};
        BytecodePreprocessor *preprocessor {nullptr};
        BytecodeAnalysis *analysis {nullptr};
        uint32_t bytecodeSize {0};
        FunctionKind functionKind {FunctionKind::NORMAL_FUNCTION};
        bool forConstruct {false};
        // Expected methodId to guard at the call site; 0 means no site guard is
        // needed (the known-call path emits its own guards separately).
        uint32_t methodId {0};
    };

    uint32_t CountCurrentGraphNodes() const
    {
        uint32_t count = 0;
        bool countedCurrentBlock = false;
        for (const BB *block : *self->graph_) {
            count += static_cast<uint32_t>(block->GetPhis().size() + block->GetVertexCount());
            count += block->GetControlVertex() == nullptr ? 0 : 1;
            countedCurrentBlock = countedCurrentBlock || block == currentBlock;
        }
        // A block is appended to Graph only when its control vertex is
        // installed. The active straight-line block can therefore contain a
        // large number of nodes that are invisible to the loop above.
        if (!countedCurrentBlock && currentBlock != nullptr) {
            count += static_cast<uint32_t>(currentBlock->GetPhis().size() + currentBlock->GetVertexCount());
            count += currentBlock->GetControlVertex() == nullptr ? 0 : 1;
        }
        return count;
    }

    bool CanUseCallSelf() const
    {
        if (self->initialCallTarget_ == nullptr) {
            return false;
        }
        switch (self->preproc_->GetEnv()->GetFunctionKind()) {
            case FunctionKind::NORMAL_FUNCTION:
            case FunctionKind::ARROW_FUNCTION:
            case FunctionKind::BASE_CONSTRUCTOR:
                return true;
            default:
                return false;
        }
    }

    std::optional<KnownConstructPlan> TryCreateProfiledKnownConstructPlan(const ConstructorFeedback &feedback)
    {
        if (!feedback.IsMonomorphicJSFunction()) {
            return std::nullopt;
        }
        auto *broker = self->pgoContext_.GetBroker();
        ArkSteedHeapBroker::KnownConstructInfo info;
        if (!broker->TryGetKnownConstructInfo(feedback.target, &info)) {
            return std::nullopt;
        }
        ValueVertex *targetConstant = GetHeapConstant(feedback.target);
        if (targetConstant == nullptr) {
            return std::nullopt;
        }
        ValueVertex *hclassConstant = nullptr;
        if (info.initialHClass.IsSafeForCompile()) {
            hclassConstant = GetHeapConstant(info.initialHClass);
            if (hclassConstant == nullptr) {
                return std::nullopt;
            }
        }
        return KnownConstructPlan(info.formalArgc, targetConstant, hclassConstant, info.objectSize,
                                  info.canAllocateDirectly, broker->TryGetIsBaseConstructor(feedback.target));
    }
    ValueVertex *TryGetCanonicalBuiltinMethodConstant(kungfu::BuiltinsStubCSigns::ID builtinId,
                                                      uint32_t globalEnvFieldIndex)
    {
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();

        auto method = broker->GetBuiltinMethod(static_cast<uint16_t>(builtinId), globalEnvFieldIndex);
        return method.IsSafeForCompile() ? GetHeapConstant(method) : nullptr;
    }

    std::optional<KnownBuiltinCallPlan> TryCreateProfiledKnownBuiltinCallPlan(
        const CallFeedback &feedback, uint32_t actualArgc)
    {
        if (!feedback.IsMonomorphicBuiltin()) {
            return std::nullopt;
        }

        auto builtinId = feedback.builtinId;
        GlobalEnvField globalEnvField = kungfu::BuiltinsStubCSigns::GetGlobalEnvFieldIndex(builtinId);
        if (globalEnvField == GlobalEnvField::INVALID) {
            return std::nullopt;
        }

        bool usesFastStub = kungfu::BuiltinsStubCSigns::IsFastBuiltin(builtinId) &&
                            builtinId < kungfu::BuiltinsStubCSigns::ID::BUILTINS_CONSTRUCTOR_STUB_FIRST &&
                            actualArgc <= CALL_ARG3;
        BuiltinCallEntryKind entryKind = usesFastStub
            ? BuiltinCallEntryKind::FAST_STUB : BuiltinCallEntryKind::NATIVE_CPP;
        uint32_t globalEnvFieldIndex = static_cast<uint32_t>(globalEnvField);
        ValueVertex *expectedMethodConstant =
            TryGetCanonicalBuiltinMethodConstant(builtinId, globalEnvFieldIndex);
        if (expectedMethodConstant == nullptr) {
            return std::nullopt;
        }
        return KnownBuiltinCallPlan(
            actualArgc, builtinId, globalEnvFieldIndex, entryKind, expectedMethodConstant);
    }

    std::optional<BuiltinConstructPlan> TryCreateProfiledKnownBuiltinConstructPlan(const ConstructorFeedback &feedback,
                                                                                   uint32_t actualArgc)
    {
        if (!feedback.IsMonomorphicBuiltin() || !CanOptimizeBuiltinConstructor(feedback.builtinId)) {
            return std::nullopt;
        }
        size_t globalEnvField = kungfu::BuiltinsStubCSigns::GetGlobalEnvIndex(feedback.builtinId);
        return BuiltinConstructPlan(actualArgc, feedback.builtinId, static_cast<uint32_t>(globalEnvField));
    }

    bool BuildKnownJSFunctionGuards(const CallFeedback &feedback, ValueVertex *target, bool forInline)
    {
        ValueVertex *expectedTarget = GetHeapConstant(feedback.target);
        if (expectedTarget == nullptr) {
            return false;
        }
        if (!feedback.isCompatibleClosure) {
            BuildEagerDeoptIfReferenceNotEqual(target, expectedTarget);
        } else {
            ValueVertex *expectedFamily = GetHeapConstant(feedback.closureFamily);
            if (expectedFamily == nullptr) {
                return false;
            }
            BuildDeoptIfNotHeapObject(target);
            ValueVertex *actualHClass = self->NewVertex<LoadTaggedFieldVertex>(
                compileInfoFacts_, currentBlock, {target}, static_cast<int32_t>(TaggedObject::HCLASS_OFFSET));
            ValueVertex *expectedHClass = self->NewVertex<LoadTaggedFieldVertex>(
                compileInfoFacts_, currentBlock, {expectedTarget}, static_cast<int32_t>(TaggedObject::HCLASS_OFFSET));
            BuildEagerDeoptIfReferenceNotEqual(actualHClass, expectedHClass);
            ValueVertex *actualFamily = self->NewVertex<LoadTaggedFieldVertex>(
                compileInfoFacts_, currentBlock, {target},
                static_cast<int32_t>(JSFunction::RAW_PROFILE_TYPE_INFO_OFFSET));
            BuildEagerDeoptIfReferenceNotEqual(actualFamily, expectedFamily);
        }
        // The strong methodId guard is only needed when the call bakes in
        // method-specific results that a call-time entry reload cannot refresh:
        // an inlined callee body, or a constant/argument reduction. A plain
        // specialized call reads the code entry from the function object at call
        // time, so an in-place method swap (quick fix / hot reload) is picked up
        // by the light target guard alone.
        if (forInline && feedback.methodId != 0) {
            BuildMethodIdGuard(target, feedback.methodId);
        }
        return true;
    }

    // Emit the method-identity guard for a known target: quick fix / hot reload rewrites
    // the Method object in place (PatchLoader::ReplaceMethod), so a pointer-identity check
    // cannot catch the swap. Compare the methodId range of literalInfo (bits 16-47)
    // instead, mirroring the AOT inline guard (CircuitBuilder::GetMethodId).
    void BuildMethodIdGuard(ValueVertex *target, uint32_t expectedMethodId)
    {
        ValueVertex *actualMethod = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {target}, static_cast<int32_t>(JSFunction::METHOD_OFFSET));
        ValueVertex *literalInfo = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {actualMethod}, static_cast<int32_t>(Method::LITERAL_INFO_OFFSET));
        ValueVertex *rawLiteralInfo = self->NewVertex<TaggedToRawI64Vertex>(
            compileInfoFacts_, currentBlock, {literalInfo});
        ValueVertex *shiftedLiteralInfo = self->NewVertex<I64ShiftRightLogicalVertex>(
            compileInfoFacts_, currentBlock, {rawLiteralInfo},
            static_cast<uint32_t>(MethodLiteral::MethodIdBits::START_BIT));
        ValueVertex *methodIdMask = self->graph_->GetInt64Constant(
            static_cast<int64_t>((1ULL << MethodLiteral::MethodIdBits::SIZE) - 1));
        ValueVertex *actualMethodId = self->NewVertex<I64BitwiseBinaryVertex>(
            compileInfoFacts_, currentBlock, {shiftedLiteralInfo, methodIdMask}, IntBitwiseKind::BITWISE_AND);
        ValueVertex *actualMethodIdTagged = self->NewVertex<I64ToTaggedIntVertex>(
            compileInfoFacts_, currentBlock, {actualMethodId});
        BuildCheckTaggedCondition(currentBcIndex, actualMethodIdTagged,
                                  TaggedConstantFromInt32(static_cast<int32_t>(expectedMethodId)),
                                  Condition::NOT_EQUAL, kungfu::DeoptType::NOTCALLTARGETHEAPOBJECT);
    }

    bool IsRecursiveInlineCandidate(const JSPandaFile *jsPandaFile, uint32_t methodOffset) const
    {
        for (ArkSteedCompilationUnit *unit = self->preproc_->GetCompilationUnit();
             unit != nullptr; unit = unit->GetCaller()) {
            if (unit->GetJSPandaFile() == jsPandaFile && unit->GetMethodOffset() == methodOffset) {
                return true;
            }
        }
        return false;
    }

    bool IsBaseInlineConstructor(FunctionKind kind) const
    {
        return kind == FunctionKind::BASE_CONSTRUCTOR || kind == FunctionKind::CLASS_CONSTRUCTOR;
    }

    bool IsSupportedInlineFunction(Method *method) const
    {
        FunctionKind kind = method->GetFunctionKind();
        return !method->IsNativeWithCallField() && !method->IsCallNapi() &&
               (kind == FunctionKind::NORMAL_FUNCTION || kind == FunctionKind::ARROW_FUNCTION ||
                IsBaseInlineConstructor(kind) || kind == FunctionKind::DERIVED_CONSTRUCTOR);
    }

    bool HasOnlySupportedArkSteedBytecodes(const uint8_t *pc, uint32_t bytecodeSize) const
    {
        const uint8_t *end = pc + bytecodeSize;
        while (pc < end) {
            kungfu::EcmaOpcode opcode = kungfu::Bytecodes::GetOpcode(pc);
            if (!kungfu::IsArkSteedSupportedOpcode(opcode)) {
                return false;
            }
            pc += BytecodeInstruction::Size(opcode);
        }
        return pc == end;
    }

    static uint64_t InlinedCallerFrameDeoptValueCount(const ArkSteedCompilationUnit *unit,
                                                       uint64_t actualArgc)
    {
        MethodLiteral *method = unit->GetMethod();
        uint64_t numParams = method->GetNumArgsForArkSteed();
        uint64_t nonFixedParams = numParams - FIXED_PARAM_VREG_COUNT;
        constexpr uint64_t SPECIAL_VALUE_COUNT = 7;  // func, newTarget, this, pc, env, acc, actual argc
        return SPECIAL_VALUE_COUNT + actualArgc + method->GetNumVregsWithCallField() + nonFixedParams;
    }

    bool FitsInlineDeoptValueBudget(MethodLiteral *callee, uint32_t actualArgc) const
    {
        uint64_t valueCount = 0;
        for (const ArkSteedInlinedCallerFrame *frame = self->parentDeoptFrame_;
             frame != nullptr; frame = frame->GetParent()) {
            valueCount += InlinedCallerFrameDeoptValueCount(
                frame->GetCompilationUnit(), frame->GetActualArguments().size());
        }
        valueCount += InlinedCallerFrameDeoptValueCount(
            self->preproc_->GetCompilationUnit(), self->inlineActualArguments_.size());

        // A child deopt point contains the full caller chain, its original argv,
        // common frame metadata, and at most every local and parameter.
        constexpr uint64_t CHILD_SPECIAL_VALUE_COUNT = 8;
        valueCount += CHILD_SPECIAL_VALUE_COUNT + actualArgc + callee->GetNumVregsWithCallField() +
                      callee->GetNumArgsForArkSteed();
        // Reserve the maximum continuation metadata emitted at a base-constructor
        // deopt site; the same bound also covers derived constructors.
        constexpr uint64_t MAX_CONSTRUCTOR_CONTINUATION_VALUE_COUNT = 2;
        return valueCount + MAX_CONSTRUCTOR_CONTINUATION_VALUE_COUNT <=
               ArkSteedSafepointTableBuilder::MAX_DEOPT_VALUE_COUNT;
    }

    // INFO-level companion of the DEBUG inline decision logs, gated by
    // --compiler-trace-inline (also checked by LOG_INLINE_DECISION
    // before the decision text is rendered). Adds caller/callee names so the
    // trace stays readable without lowering the log level to DEBUG.
    void TraceInlineDecision(JitCompilationEnv *env, const std::string &decision,
                             MethodLiteral *callee, JSPandaFile *calleeFile) const
    {
        if (!env->GetJSOptions().GetCompilerArkSteedEnableTraceInline()) {
            return;
        }
        ArkSteedCompilationUnit *callerUnit = self->preproc_->GetCompilationUnit();
        std::string calleeName = (callee != nullptr && calleeFile != nullptr)
            ? MethodLiteral::ParseFunctionName(calleeFile, callee->GetMethodId())
            : "<unresolved>";
        LOG_COMPILER(INFO) << decision << " (caller "
                           << MethodLiteral::ParseFunctionName(callerUnit->GetJSPandaFile(),
                                                               callerUnit->GetMethod()->GetMethodId())
                           << ", callee " << calleeName << ')';
    }

    // Small callees use a separate cumulative counter so that they do not
    // compete with large callees, since small helpers are often profitable.
    std::pair<uint32_t *, uint32_t> InlineBudgetPool(uint32_t bytecodeSize) const
    {
        const JSRuntimeOptions &options = self->preproc_->GetEnv()->GetJSOptions();
        // Both counters use the cumulative budget option as their cap.
        if (bytecodeSize <= options.GetCompilerArkSteedSmallInlineBytecodeSize()) {
            return {self->inlineBytecodeBudgetUsedSmall_,
                    options.GetCompilerArkSteedMaxCumulativeInlineBytecodeSize()};
        }
        return {self->inlineBytecodeBudgetUsed_,
                options.GetCompilerArkSteedMaxCumulativeInlineBytecodeSize()};
    }

    std::optional<PreparedInlineCall> TryPrepareInlineMethod(
        MethodLiteral *literal, JSPandaFile *jsPandaFile, const uint8_t *methodPcStart,
        const JSHandle<ProfileTypeInfo> &profileTypeInfo, uint32_t constantPoolMethodOffset,
        const JSHandle<JSFunction> &targetHandle, bool isLocalClosure, uint32_t actualArgc,
        uint64_t inlinePrepProfileKey, bool forConstruct = false)
    {
        JitCompilationEnv *env = self->preproc_->GetEnv();
        const JSRuntimeOptions &options = env->GetJSOptions();
        ArkSteedCompilationUnit *callerUnit = self->preproc_->GetCompilationUnit();
        if (literal == nullptr || jsPandaFile == nullptr || methodPcStart == nullptr ||
            IsRecursiveInlineCandidate(jsPandaFile, literal->GetMethodId().GetOffset())) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: unavailable or recursive method metadata");
            return std::nullopt;
        }
        if (literal->IsShared()) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: shared function is not supported for compilation");
            return std::nullopt;
        }
        // Depth policy: small callees may nest deeper (max-inline-depth-small),
        // non-small ones are capped by max-inline-depth.
        uint32_t bytecodeSize = MethodLiteral::GetCodeSize(jsPandaFile, literal->GetMethodId());
        bool isSmallInlinee = bytecodeSize <= options.GetCompilerArkSteedSmallInlineBytecodeSize();
        uint32_t inlineDepthLimit = isSmallInlinee ? options.GetCompilerArkSteedMaxInlineDepthSmall()
                                                   : options.GetCompilerArkSteedMaxInlineDepth();
        if (callerUnit->GetInlineDepth() >= inlineDepthLimit) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile, "ArkSteed inline rejected: maximum depth reached");
            return std::nullopt;
        }

        // JitCompilationEnv currently keys constant-pool and callee-function
        // state by method offset only. Method offsets are unique within one
        // JSPandaFile, but not across files. Until that environment state is
        // keyed by the complete (JSPandaFile, method offset) identity, keep
        // cross-file calls on the known-call fallback instead of risking that
        // an inlined child resolves strings, methods, or literals from the
        // root file's constant pool.
        if (jsPandaFile != env->GetJSPandaFile()) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: cross-JSPandaFile "
                                << "constant-pool identity unsupported");
            return std::nullopt;
        }
        if (!FitsInlineDeoptValueBudget(literal, actualArgc)) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: deopt metadata budget exceeded");
            return std::nullopt;
        }
        if (!HasOnlySupportedArkSteedBytecodes(methodPcStart, bytecodeSize)) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile, "ArkSteed inline rejected: unsupported bytecode");
            return std::nullopt;
        }
        // Repeated inlines of the same callee share the prepared preprocessor/analysis;
        // site-level budget and graph-node checks are unaffected.
        // Profile identity is prefetched by the caller inside its existing broker
        // serializing scope (avoiding a separate lock per inline site).
        const InlinePrepCacheKey inlinePrepKey{literal->GetMethodId().GetOffset(),
                                               inlinePrepProfileKey, callerUnit};
        if (auto it = self->inlinePrepCache_->find(inlinePrepKey); it != self->inlinePrepCache_->end()) {
            const InlinePrepCacheEntry &cached = it->second;
            if (!forConstruct) {
                auto [budgetUsed, budgetLimit] = InlineBudgetPool(cached.bytecodeSize);
                if (*budgetUsed + cached.bytecodeSize > budgetLimit) {
                    LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                        "ArkSteed inline rejected: cumulative bytecode budget "
                                        << (budgetUsed == self->inlineBytecodeBudgetUsedSmall_ ? "(small) " : "")
                                        << *budgetUsed << " + " << cached.bytecodeSize);
                    return std::nullopt;
                }
            }
            uint32_t currentGraphNodes = CountCurrentGraphNodes();
            if (currentGraphNodes >= options.GetCompilerArkSteedMaxGraphNodesBeforeInline()) {
                LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                    "ArkSteed inline rejected: graph node budget " << currentGraphNodes);
                return std::nullopt;
            }
            if (!targetHandle.IsEmpty()) {
                env->RecordInlinedFunctions(targetHandle);
                env->SetCalleeJSFunction(cached.unit->GetMethodOffset(), targetHandle);
            }
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline accepted (prep cache hit)"
                                << (isLocalClosure ? " from local Definefunc" : "")
                                << ": method offset " << cached.unit->GetMethodOffset()
                                << ", bytecode size " << cached.bytecodeSize);
            return PreparedInlineCall {
                .unit = cached.unit,
                .preprocessor = cached.preprocessor,
                .analysis = cached.analysis,
                .bytecodeSize = cached.bytecodeSize,
            };
        }
        uint32_t callerBcOffset = self->preproc_->GetBytecodeOffset(currentBcIndex);
        auto *unit = self->chunk_->New<ArkSteedCompilationUnit>(
            env, literal, jsPandaFile, methodPcStart, profileTypeInfo,
            constantPoolMethodOffset, callerUnit, callerBcOffset);
        if (unit->GetBytecodeSize() > options.GetCompilerArkSteedMaxInlineBytecodeSize()) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: bytecode size " << unit->GetBytecodeSize());
            return std::nullopt;
        }
        if (!forConstruct) {
            auto [budgetUsed, budgetLimit] = InlineBudgetPool(unit->GetBytecodeSize());
            if (*budgetUsed + unit->GetBytecodeSize() > budgetLimit) {
                LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                    "ArkSteed inline rejected: cumulative bytecode budget "
                                    << (budgetUsed == self->inlineBytecodeBudgetUsedSmall_ ? "(small) " : "")
                                    << *budgetUsed << " + " << unit->GetBytecodeSize());
                return std::nullopt;
            }
        }
        uint32_t currentGraphNodes = CountCurrentGraphNodes();
        if (currentGraphNodes >= options.GetCompilerArkSteedMaxGraphNodesBeforeInline()) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: graph node budget " << currentGraphNodes);
            return std::nullopt;
        }
        auto *preprocessor = self->chunk_->New<BytecodePreprocessor>(unit, self->chunk_);
        if (preprocessor->Run() != ArkSteedCompileStatusCode::OK) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile, "ArkSteed inline rejected: preprocessing failed");
            return std::nullopt;
        }
        // A loop normally dominates the cost of entering its callee. Until ArkSteed has
        // frequency-ranked inlining and a post-inline optimization pass,
        // embedding it in a larger caller can also degrade register allocation and code
        // layout. Keep the specialized known-call fallback, while still allowing small
        // leaf calls made from inside loops to inline. The loop rejection can be lifted
        // explicitly with --compiler-arksteed-inline-loop-callee.
        if (preprocessor->HasLoops() && !options.GetCompilerArkSteedInlineLoopCallee()) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile, "ArkSteed inline rejected: callee has a loop");
            return std::nullopt;
        }
        auto *analysis = self->chunk_->New<BytecodeAnalysis>(preprocessor);
        if (analysis->Run() != ArkSteedCompileStatusCode::OK) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: bytecode analysis failed");
            return std::nullopt;
        }
        self->inlinePrepCache_->emplace(inlinePrepKey,
                                        InlinePrepCacheEntry {
                                            .unit = unit,
                                            .preprocessor = preprocessor,
                                            .analysis = analysis,
                                            .bytecodeSize = unit->GetBytecodeSize(),
                                        });
        if (!targetHandle.IsEmpty()) {
            env->RecordInlinedFunctions(targetHandle);
            env->SetCalleeJSFunction(unit->GetMethodOffset(), targetHandle);
        }
        LOG_INLINE_DECISION(env, literal, jsPandaFile,
                            "ArkSteed inline accepted"
                            << (isLocalClosure ? " from local Definefunc" : "")
                            << ": method offset " << unit->GetMethodOffset()
                            << ", bytecode size " << unit->GetBytecodeSize());
        return PreparedInlineCall {
            .unit = unit,
            .preprocessor = preprocessor,
            .analysis = analysis,
            .bytecodeSize = unit->GetBytecodeSize(),
        };
    }

    std::optional<PreparedInlineCall> TryPrepareInlineTarget(const ArkSteedObjectRef &targetRef,
                                                             uint32_t actualArgc,
                                                             std::optional<uint32_t> callCount,
                                                             bool forConstruct)
    {
        JitCompilationEnv *env = self->preproc_->GetEnv();
        if (!env->GetJSOptions().GetCompilerArkSteedEnableInline()) {
            LOG_INLINE_DECISION(env, nullptr, nullptr, "ArkSteed inline rejected: disabled by option");
            return std::nullopt;
        }
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr) {
            LOG_INLINE_DECISION(env, nullptr, nullptr,
                                "ArkSteed inline rejected: target or method cannot be resolved");
            return std::nullopt;
        }

        MethodLiteral *literal = nullptr;
        JSPandaFile *jsPandaFile = nullptr;
        const uint8_t *methodPcStart = nullptr;
        JSHandle<ProfileTypeInfo> profileTypeInfo;
        JSHandle<JSFunction> targetHandle;
        uint64_t inlinePrepProfileKey = 0;
        uint32_t methodId = 0;
        FunctionKind functionKind = FunctionKind::NORMAL_FUNCTION;
        {
            ArkSteedHeapBroker::NoGCScope scope(broker);
            JSTaggedValue targetValue = JSTaggedValue::Undefined();
            if (!broker->TryResolveRef(targetRef, &targetValue) || !targetValue.IsJSFunction()) {
                LOG_INLINE_DECISION(env, nullptr, nullptr,
                                    "ArkSteed inline rejected: target or method cannot be resolved");
                return std::nullopt;
            }

            ALLOW_DEREF_HANDLE;
            JSFunction *target = JSFunction::Cast(targetValue.GetTaggedObject());
            JSTaggedValue methodValue = target->GetMethod(self->compilerThread_);
            if (!methodValue.IsMethod()) {
                return std::nullopt;
            }
            Method *method = Method::Cast(methodValue.GetTaggedObject());
            if (!IsSupportedInlineFunction(method)) {
                LOG_INLINE_DECISION(env, nullptr, nullptr,
                                    "ArkSteed inline rejected: unsupported function kind "
                                    << static_cast<uint32_t>(method->GetFunctionKind()));
                return std::nullopt;
            }
            jsPandaFile = const_cast<JSPandaFile *>(method->GetJSPandaFile(self->compilerThread_));
            literal = jsPandaFile == nullptr
                ? nullptr
                : jsPandaFile->FindMethodLiteral(method->GetMethodId().GetOffset());
            methodPcStart = method->GetBytecodeArray();
            methodId = method->GetMethodId().GetOffset();
            functionKind = method->GetFunctionKind();

            bool isSmallInlinee = literal != nullptr &&
                MethodLiteral::GetCodeSize(jsPandaFile, literal->GetMethodId()) <=
                    env->GetJSOptions().GetCompilerArkSteedSmallInlineBytecodeSize();
            // Frequency gate: skip inlining call sites that are cold relative to their
            // caller. Small callees and sites without a reliable count are exempt.
            if (callCount.has_value() && !isSmallInlinee) {
                // The env's profile clone only carries IC slots; header counters are
                // not cloned (JitTask::CloneProfileTypeInfo). Read the caller's live
                // ProfileTypeInfo for InvocationCount, like the legacy JitCanInline.
                JSTaggedValue callerProfileValue = JSTaggedValue::Undefined();
                auto *unit = self->preproc_->GetCompilationUnit();
                if (unit->IsTopLevel()) {
                    callerProfileValue = env->GetJsFunction()->GetProfileTypeInfo(self->compilerThread_);
                } else if (!unit->GetProfileTypeInfo().IsEmpty()) {
                    callerProfileValue = unit->GetProfileTypeInfo().GetTaggedValue();
                }
                uint32_t callerCallCount = 0;
                if (callerProfileValue.IsProfileTypeInfo()) {
                    callerCallCount = static_cast<uint32_t>(
                        ProfileTypeInfo::Cast(callerProfileValue.GetTaggedObject())->GetInvocationCount());
                }
                // A zero caller count means the counter is unavailable: treat the
                // frequency as unknown and allow.
                double callFrequency = callerCallCount == 0
                    ? 1.0
                    : static_cast<double>(callCount.value()) / callerCallCount;
                if (callFrequency < env->GetJSOptions().GetMinCallFreq()) {
                    LOG_INLINE_DECISION(env, nullptr, nullptr,
                                        "ArkSteed inline rejected: call frequency " << callFrequency
                                        << " (site " << callCount.value() << " / caller " << callerCallCount
                                        << ") below threshold " << env->GetJSOptions().GetMinCallFreq());
                    return std::nullopt;
                }
            }

            JSTaggedValue profileTypeInfoValue = target->GetProfileTypeInfo(self->compilerThread_);
            if (profileTypeInfoValue.IsProfileTypeInfo()) {
                profileTypeInfo = JSHandle<ProfileTypeInfo>::Cast(env->NewJSHandle(profileTypeInfoValue));
            }
            targetHandle = JSHandle<JSFunction>::Cast(env->NewJSHandle(targetValue));
            // Profile identity needs a handle deref; fetch it once inside this
            // serializing scope so the inline prep cache key needs no per-site lock.
            inlinePrepProfileKey = profileTypeInfo.IsEmpty() ? 0 : profileTypeInfo.GetTaggedType();
        }

        if (targetHandle->IsSharedFunction()) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: shared function is not supported for compilation");
            return std::nullopt;
        }
        JSTaggedValue funcEnv = targetHandle->GetLexicalEnv(env->GetHostThread());
        JSTaggedValue globalEnv = BaseEnv::Cast(funcEnv.GetTaggedObject())->GetGlobalEnv(env->GetHostThread());
        if (globalEnv.IsHole()) {
            LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                "ArkSteed inline rejected: global environment is a hole");
            return std::nullopt;
        }

        uint32_t constantPoolMethodOffset = literal == nullptr ? 0 : literal->GetMethodId().GetOffset();
        auto prepared = TryPrepareInlineMethod(literal, jsPandaFile, methodPcStart, profileTypeInfo,
                                               constantPoolMethodOffset, targetHandle, false, actualArgc,
                                               inlinePrepProfileKey, forConstruct);
        if (prepared.has_value()) {
            prepared->functionKind = functionKind;
            if (forConstruct) {
                uint32_t budgetLimit = env->GetJSOptions().GetCompilerArkSteedMaxConstructorInlineBytecodeSize();
                if (*self->inlineConstructorBytecodeBudgetUsed_ + prepared->bytecodeSize > budgetLimit) {
                    LOG_INLINE_DECISION(env, literal, jsPandaFile,
                                        "ArkSteed inline rejected: constructor bytecode budget "
                                        << *self->inlineConstructorBytecodeBudgetUsed_ << " + " << prepared->bytecodeSize);
                    return std::nullopt;
                }
                prepared->forConstruct = true;
                prepared->methodId = methodId;
            }
        }
        return prepared;
    }

    std::optional<PreparedInlineCall> TryPrepareInlineCall(const CallFeedback &feedback, uint32_t actualArgc)
    {
        std::optional<uint32_t> callCount = feedback.isCompatibleClosure
            ? std::nullopt : std::optional<uint32_t>(feedback.callCount);
        return TryPrepareInlineTarget(feedback.target, actualArgc, callCount, false);
    }

    std::optional<PreparedInlineCall> TryPrepareInlineConstruct(const ArkSteedObjectRef &target, uint32_t actualArgc)
    {
        return TryPrepareInlineTarget(target, actualArgc, std::nullopt, true);
    }

    std::optional<PreparedInlineCall> TryPrepareLocalClosureInlineCall(
        const LocalClosureInfo *closureInfo, uint32_t actualArgc)
    {
        ASSERT(closureInfo != nullptr);
        JitCompilationEnv *env = self->preproc_->GetEnv();
        if (!env->GetJSOptions().GetCompilerArkSteedEnableInline()) {
            LOG_INLINE_DECISION(env, nullptr, nullptr,
                                "ArkSteed local closure inline rejected: disabled by option");
            return std::nullopt;
        }
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr) {
            return std::nullopt;
        }

        MethodLiteral *literal = nullptr;
        JSPandaFile *jsPandaFile = nullptr;
        const uint8_t *methodPcStart = nullptr;
        uint32_t methodId = 0;
        {
            ArkSteedHeapBroker::NoGCScope scope(broker);
            ArkSteedObjectRef methodRef;
            JSTaggedValue methodValue = JSTaggedValue::Undefined();
            if (!broker->TryGetMethodFromConstantPool(closureInfo->methodConstPoolIndex, &methodRef) ||
                !broker->TryResolveRef(methodRef, &methodValue) || !methodValue.IsMethod()) {
                LOG_INLINE_DECISION(env, nullptr, nullptr,
                                    "ArkSteed inline rejected: local Definefunc method cannot be resolved");
                return std::nullopt;
            }

            ALLOW_DEREF_HANDLE;
            Method *method = Method::Cast(methodValue.GetTaggedObject());
            if (!IsSupportedInlineFunction(method)) {
                LOG_INLINE_DECISION(env, nullptr, nullptr,
                                    "ArkSteed inline rejected: unsupported local Definefunc kind "
                                    << static_cast<uint32_t>(method->GetFunctionKind()));
                return std::nullopt;
            }
            jsPandaFile = const_cast<JSPandaFile *>(method->GetJSPandaFile(self->compilerThread_));
            literal = jsPandaFile == nullptr
                ? nullptr
                : jsPandaFile->FindMethodLiteral(method->GetMethodId().GetOffset());
            methodPcStart = method->GetBytecodeArray();
            methodId = method->GetMethodId().GetOffset();
        }

        JSHandle<ProfileTypeInfo> noProfileTypeInfo;
        JSHandle<JSFunction> noConstantTarget;
        uint32_t constantPoolMethodOffset =
            self->preproc_->GetCompilationUnit()->GetConstantPoolMethodOffset();
        auto prepared = TryPrepareInlineMethod(literal, jsPandaFile, methodPcStart, noProfileTypeInfo,
                                               constantPoolMethodOffset, noConstantTarget, true, actualArgc,
                                               /*inlinePrepProfileKey=*/0);
        if (prepared.has_value()) {
            prepared->methodId = methodId;
        }
        return prepared;
    }

    // Mirrors the AOT/JIT inline trace (--compiler-trace-inline, TSInlineLowering::
    // TraceInlineFunction): with --compiler-trace-inline on, insert a runtime
    // call right before the inlined body that prints the inlinee/caller names when the
    // region executes. Nothing is emitted into the graph when the option is off.
    void EmitInlineTraceIfEnabled(ValueVertex *inlineTarget)
    {
        JitCompilationEnv *env = self->preproc_->GetEnv();
        if (!env->GetJSOptions().GetCompilerArkSteedEnableTraceInline()) {
            return;
        }
        ValueVertex *caller = self->inlineTraceCallerVertex_ != nullptr
            ? self->inlineTraceCallerVertex_ : self->initialCallTarget_;
        RuntimeCallWithLazyDeopt({caller, inlineTarget}, RTSTUB_ID(AotInlineTrace));
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    ValueVertex *BuildPreparedInlineCall(const PreparedInlineCall &prepared,
                                         const InputRange &inputs,
                                         uint32_t actualArgc)
    {
        ChunkVector<ValueVertex *> arguments(self->chunk_);
        arguments.insert(arguments.end(), inputs.begin(), inputs.end());
        ASSERT(arguments.size() == actualArgc + FIXED_PARAM_VREG_COUNT);

        uint32_t callerBcOffset = self->preproc_->GetBytecodeOffset(currentBcIndex);
        if (prepared.forConstruct) {
            *self->inlineConstructorBytecodeBudgetUsed_ += prepared.bytecodeSize;
        } else {
            *InlineBudgetPool(prepared.bytecodeSize).first += prepared.bytecodeSize;
        }
        auto *callerFrame = self->chunk_->New<ArkSteedInlinedCallerFrame>(
            self->preproc_->GetCompilationUnit(), frameState, TaggedActualArgc(),
            self->inlineActualArguments_, callerBcOffset,
            self->parentDeoptFrame_, self->chunk_);
        EmitInlineTraceIfEnabled(*inputs.begin());
        InheritedCatchContext *catchContext = BuildInlineCatchContext();
        GraphBuilder childBuilder(self->compilerThread_, self->graph_,
                                  prepared.preprocessor, prepared.analysis, false, callerFrame);

        childBuilder.methodSafepointPoll_ = self->methodSafepointPoll_;
        childBuilder.inheritedCatchContext_ = catchContext;
        childBuilder.inlineBytecodeBudgetUsed_ = self->inlineBytecodeBudgetUsed_;
        childBuilder.inlineBytecodeBudgetUsedSmall_ = self->inlineBytecodeBudgetUsedSmall_;
        childBuilder.inlineConstructorBytecodeBudgetUsed_ = self->inlineConstructorBytecodeBudgetUsed_;
        childBuilder.inlinePrepCache_ = self->inlinePrepCache_;
        // For inline sites nested inside this inlinee, the direct caller is the inlinee.
        childBuilder.inlineTraceCallerVertex_ = *inputs.begin();
        GraphBuilder::InlineBuildResult inlineResult;
        bool success = childBuilder.RunInline(currentBlock, compileInfoFacts_, arguments, actualArgc, &inlineResult);
        ASSERT(success);
        if (!success) {
            UNREACHABLE();
        }

        currentBlock = inlineResult.exitBlock;
        if (!inlineResult.hasNormalReturn) {
            return nullptr;
        }
        const ArkSteedCompilationUnit *callerUnit =
            self->preproc_->GetCompilationUnit();
        currentBlock->SetInlineOwnerUnit(callerUnit->IsTopLevel() ? nullptr
                                                                  : callerUnit);
        currentBlock->SetInlineCallerFrame(self->parentDeoptFrame_);
        compileInfoFacts_ = inlineResult.facts;
        self->compileInfoFacts_[blockInfo->rpoIndex] = compileInfoFacts_;
        return inlineResult.returnValue;
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    ValueVertex *BuildPreparedInlineConstruct(const PreparedInlineCall &prepared,
                                              const InputRange &inputs,
                                              uint32_t actualArgc)
    {
        ValueVertex *target = *std::begin(inputs);
        if (prepared.methodId != 0) {
            BuildMethodIdGuard(target, prepared.methodId);
        }
        ValueVertex *rawResult = BuildPreparedInlineCall(prepared, inputs, actualArgc);
        if (rawResult == nullptr) {
            return nullptr;
        }
        ValueVertex *receiver = *std::next(std::begin(inputs), CallBaseConstructorVertex::THIS_INDEX);
        auto *result = CommonStubCallWithLazyDeopt(
            {target, rawResult, receiver}, CommonStubID::ConstructorCheck);
        if (result->HasLazyDeoptFrameState()) {
            bool isBase = IsBaseInlineConstructor(prepared.functionKind);
            auto continuation = isBase ? DeoptContinuationKind::BASE_CTOR : DeoptContinuationKind::DERIVED_CTOR;
            auto *kindValue = self->graph_->GetTaggedConstant(EncodeDeoptContinuationKind(continuation));
            result->AppendLazyDeoptFrameValue(static_cast<int32_t>(SpecVregIndex::DEOPT_CONTINUATION_KIND_INDEX),
                                              kindValue, DeoptTranslationKind::TAGGED);
            if (isBase) {
                result->AppendLazyDeoptFrameValue(static_cast<int32_t>(SpecVregIndex::BASE_CONSTRUCTOR_THIS_INDEX),
                                                  receiver, DeoptTranslationKind::TAGGED);
            }
        }
        return result;
    }

    template <class ConstructorVertexT, class InputRange>
    ConstructorVertexT *BuildNewObjRangeCall(const InputRange &inputs, ValueVertex *newTarget, ValueVertex *receiver,
                                             std::optional<uint32_t> expectedArgc,
                                             NewObjRangeCallInfo::CallStrategy strategy)
    {
        uint32_t actualArgc = std::size(inputs) - 1U;
        ChunkVector<ValueVertex *> callInputs(self->chunk_);
        auto input = std::begin(inputs);
        callInputs.emplace_back(*input++);
        callInputs.emplace_back(newTarget);
        callInputs.emplace_back(receiver);
        callInputs.insert(callInputs.end(), input, std::end(inputs));
        auto *call = self->NewVertex<ConstructorVertexT>(compileInfoFacts_, currentBlock, callInputs, actualArgc,
                                                         expectedArgc.value_or(0), expectedArgc.has_value(), strategy);
        UpdateCatchBlockData(call);
        LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, call);
        ASSERT(call->HasLazyDeoptFrameState());
        constexpr auto kind = ConstructorVertexT::IS_BASE_CONSTRUCTOR ? DeoptContinuationKind::BASE_CTOR
                                                                      : DeoptContinuationKind::DERIVED_CTOR;
        auto *kindValue = self->graph_->GetTaggedConstant(EncodeDeoptContinuationKind(kind));
        call->AppendLazyDeoptFrameValue(static_cast<int32_t>(SpecVregIndex::DEOPT_CONTINUATION_KIND_INDEX), kindValue,
                                        DeoptTranslationKind::TAGGED);
        if constexpr (ConstructorVertexT::IS_BASE_CONSTRUCTOR) {
            call->AppendLazyDeoptFrameValue(static_cast<int32_t>(SpecVregIndex::BASE_CONSTRUCTOR_THIS_INDEX), receiver,
                                            DeoptTranslationKind::TAGGED);
        }
        return call;
    }

    template <class InputRange>
    ValueVertex *BuildPreparedInlineNewObj(const PreparedInlineCall &prepared, const InputRange &inputs,
                                           ValueVertex *newTarget, ValueVertex *receiver)
    {
        uint32_t actualArgc = std::size(inputs) - 1U;
        ChunkVector<ValueVertex *> callInputs(self->chunk_);
        auto input = std::begin(inputs);
        callInputs.emplace_back(*input++);
        callInputs.emplace_back(newTarget);
        callInputs.emplace_back(receiver);
        callInputs.insert(callInputs.end(), input, std::end(inputs));
        return BuildPreparedInlineConstruct(prepared, callInputs, actualArgc);
    }

    template <class InputRange>
    ValueVertex *BuildNewObjBaseCall(const InputRange &inputs, ValueVertex *newTarget, ValueVertex *target,
                                     const KnownConstructPlan &plan, const std::optional<PreparedInlineCall> &prepared)
    {
        ValueVertex *hclass = plan.GetHClass();
        ValueVertex *receiver;
        if (hclass != nullptr && plan.CanAllocateDirectly()) {
            const uint32_t objectSize = plan.GetObjectSize();
            auto *size = self->graph_->GetInt64Constant(static_cast<int64_t>(objectSize));
            auto *allocation = AllocateInYoung(size, hclass);
            receiver = self->NewVertex<InitializeEmptyObjectVertex>(compileInfoFacts_, currentBlock,
                                                                    {allocation, hclass, size}, objectSize);
        } else {
            receiver = CommonStubCallWithLazyDeopt({target}, CommonStubID::FastNewThisObject);
        }
        if (prepared.has_value() && IsBaseInlineConstructor(prepared->functionKind)) {
            return BuildPreparedInlineNewObj(prepared.value(), inputs, newTarget, receiver);
        }
        return BuildNewObjRangeCall<CallNewObjRangeBaseVertex>(
            inputs, newTarget, receiver, plan.GetExpectedParameterCount(),
            NewObjRangeCallInfo::CallStrategy::INLINE_DISPATCH);
    }

    template <class InputRange>
    ValueVertex *BuildNewObjDerivedCall(const InputRange &inputs, ValueVertex *newTarget, const KnownConstructPlan &plan,
                                        const std::optional<PreparedInlineCall> &prepared)
    {
        if (prepared.has_value() && prepared->functionKind == FunctionKind::DERIVED_CONSTRUCTOR) {
            return BuildPreparedInlineNewObj(prepared.value(), inputs, newTarget, self->undefinedValue_);
        }
        return BuildNewObjRangeCall<CallNewObjRangeDerivedVertex>(
            inputs, newTarget, self->undefinedValue_, plan.GetExpectedParameterCount(),
            NewObjRangeCallInfo::CallStrategy::INLINE_DISPATCH);
    }

    template <class InputRange>
    ValueVertex *BuildKnownNewObjRange(const InputRange &inputs, ValueVertex *newTarget, const KnownConstructPlan &plan,
                                       const ConstructorFeedback &feedback)
    {
        ValueVertex *target = *std::begin(inputs);
        BuildEagerDeoptIfReferenceNotEqual(target, plan.GetExpectedTargetConstant());
        ValueVertex *hclass = plan.GetHClass();
        if (hclass != nullptr) {
            auto *actualHClass = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {target},
                                                                        JSFunction::PROTO_OR_DYNCLASS_OFFSET);
            BuildEagerDeoptIfReferenceNotEqual(actualHClass, hclass);
        }

        uint32_t actualArgc = std::size(inputs) - 1U;
        std::optional<PreparedInlineCall> prepared;
        if (actualArgc <= self->preproc_->GetEnv()->GetJSOptions().GetCompilerArkSteedMaxInlineActualArgs()) {
            prepared = TryPrepareInlineConstruct(feedback.target, actualArgc);
        }

        if (plan.GetKnownIsBase().has_value()) {
            // The identity deopt above pins the kind with the target, so only the
            // profiled kind's arm is built — the call result is the bytecode
            // result and the block stays open.
            return *plan.GetKnownIsBase()
                ? BuildNewObjBaseCall(inputs, newTarget, target, plan, prepared)
                : BuildNewObjDerivedCall(inputs, newTarget, plan, prepared);
        }

        BB *baseBlock = self->NewBlock();
        BB *derivedBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        derivedBlock->SetDeferred(true);
        CompileInfoFacts *entryFacts = compileInfoFacts_;
        self->FinishBlockWithBranch<BranchIfBaseVertex>(currentBlock, {target}, baseBlock, derivedBlock);

        currentBlock = baseBlock;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *baseCall = BuildNewObjBaseCall(inputs, newTarget, target, plan, prepared);
        CompileInfoFacts *baseFacts = compileInfoFacts_;
        if (baseCall != nullptr) {
            self->FinishBlockWithJump(currentBlock, doneBlock);
        }

        currentBlock = derivedBlock;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *derivedCall = BuildNewObjDerivedCall(inputs, newTarget, plan, prepared);
        if (derivedCall != nullptr) {
            self->FinishBlockWithJump(currentBlock, doneBlock);
        }

        currentBlock = doneBlock;
        if (baseCall == nullptr) {
            return derivedCall;
        }
        if (derivedCall == nullptr) {
            compileInfoFacts_ = baseFacts;
            return baseCall;
        }
        baseFacts->Merge(*compileInfoFacts_);
        compileInfoFacts_ = baseFacts;
        return self->NewPhiVertexWith(currentBlock, {baseCall, derivedCall}, self->AccIndex());
    }

    template <class InputRange>
    ValueVertex *BuildDynamicNewObjRange(const InputRange &inputs, ValueVertex *newTarget)
    {
        ValueVertex *target = *std::begin(inputs);
        ValueVertex *receiver = CommonStubCallWithLazyDeopt({target}, CommonStubID::NewThisObjectChecked);
        BB *constructBlock = self->NewBlock();
        BB *fallbackBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        fallbackBlock->SetDeferred(true);
        CompileInfoFacts *entryFacts = compileInfoFacts_;
        self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(
            currentBlock, {receiver, self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_HOLE)}, fallbackBlock,
            constructBlock);

        currentBlock = constructBlock;
        compileInfoFacts_ = entryFacts->Clone();
        BB *baseBlock = self->NewBlock();
        BB *derivedBlock = self->NewBlock();
        BB *constructDone = self->NewBlock();
        self->FinishBlockWithBranch<BranchIfBaseVertex>(currentBlock, {target}, baseBlock, derivedBlock);
        currentBlock = baseBlock;
        compileInfoFacts_ = entryFacts->Clone();
        auto *baseCall = BuildNewObjRangeCall<CallNewObjRangeBaseVertex>(
            inputs, newTarget, receiver, std::nullopt, NewObjRangeCallInfo::CallStrategy::COMMON_STUB);
        CompileInfoFacts *constructFacts = compileInfoFacts_;
        self->FinishBlockWithJump(currentBlock, constructDone);

        currentBlock = derivedBlock;
        compileInfoFacts_ = entryFacts->Clone();
        auto *derivedCall = BuildNewObjRangeCall<CallNewObjRangeDerivedVertex>(
            inputs, newTarget, self->undefinedValue_, std::nullopt, NewObjRangeCallInfo::CallStrategy::COMMON_STUB);
        constructFacts->Merge(*compileInfoFacts_);
        self->FinishBlockWithJump(currentBlock, constructDone);

        currentBlock = constructDone;
        compileInfoFacts_ = constructFacts;
        ValueVertex *constructResult = self->NewPhiVertexWith(currentBlock, {baseCall, derivedCall}, self->AccIndex());
        CompileInfoFacts *mergedFacts = compileInfoFacts_;
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = fallbackBlock;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *fallbackResult = RuntimeCallWithLazyDeopt(inputs, RTSTUB_ID(OptNewObjRange));
        mergedFacts->Merge(*compileInfoFacts_);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = doneBlock;
        compileInfoFacts_ = mergedFacts;
        return self->NewPhiVertexWith(currentBlock, {constructResult, fallbackResult}, self->AccIndex());
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    CallVertex *BuildGenericCallVertex(const InputRange &inputs, uint32_t actualArgc, bool withLazyDeopt, bool toAcc)
    {
        return BuildThrowableNode<CallVertex>(inputs, withLazyDeopt, toAcc, true, actualArgc);
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    CallSelfVertex *BuildSelfCallVertex(const InputRange &inputs, uint32_t actualArgc, bool toAcc = true)
    {
        ASSERT(std::size(inputs) == CallVertex::FIRST_ARG_INDEX + actualArgc);
        auto input = std::begin(inputs);
        input++;
        ValueVertex *newTarget = *input++;
        ValueVertex *receiver = *input++;
        ChunkVector<ValueVertex *> selfInputs(self->chunk_);
        selfInputs.reserve(CallSelfVertex::FIRST_ARG_INDEX + actualArgc);
        selfInputs.emplace_back(self->initialCallTarget_);
        selfInputs.emplace_back(newTarget);
        selfInputs.emplace_back(receiver);
        selfInputs.emplace_back(self->initialLexicalEnv_);
        for (uint32_t index = 0; index < actualArgc; index++) {
            selfInputs.emplace_back(*input++);
        }

        uint32_t expectedParameterCount = self->preproc_->GetMethod()->GetNumArgsWithCallField();
        auto *call =
            BuildThrowableNode<CallSelfVertex>(selfInputs, true, toAcc, true, actualArgc, expectedParameterCount);
        self->graph_->SetHasRecursiveCalls(true);
        return call;
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    ValueVertex *TryBuildPGOSelfCall(const CallFeedback &feedback, const InputRange &inputs, uint32_t actualArgc,
                                     bool toAcc = true)
    {
        if (!self->pgoContext_.TargetsCurrentFunction(feedback)) {
            return nullptr;
        }
        ValueVertex *actualTarget = *std::begin(inputs);
        BuildEagerDeoptIfReferenceNotEqual(actualTarget, self->initialCallTarget_);
        return BuildSelfCallVertex(inputs, actualArgc, toAcc);
    }

    ValueVertex *LoadGlobalEnvValue(uint32_t fieldIndex)
    {
        int32_t fieldOffset =
            static_cast<int32_t>(GlobalEnv::HEADER_SIZE + fieldIndex * JSTaggedValue::TaggedTypeSize());
        return self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {GlobalEnv()}, fieldOffset);
    }

    template <class Plan>
    ValueVertex *LoadCanonicalBuiltinTarget(const Plan &plan)
    {
        return LoadGlobalEnvValue(plan.GetGlobalEnvFieldIndex());
    }

    void BuildEagerDeoptIfReferenceNotEqual(ValueVertex *actual, ValueVertex *expected,
                                            kungfu::DeoptType deoptType = kungfu::DeoptType::NOTCALLTGT1)
    {
        BuildEagerCseNode<DeoptIfReferenceNotEqualVertex>(
            currentBcIndex, std::initializer_list<ValueVertex *> {actual, expected}, deoptType);
    }

    ValueVertex *BuildGuardedCanonicalBuiltinTarget(ValueVertex *actualTarget, const KnownBuiltinCallPlan &plan)
    {
        ValueVertex *canonicalTarget = LoadCanonicalBuiltinTarget(plan);
        BuildEagerDeoptIfReferenceNotEqual(actualTarget, canonicalTarget);
        auto *currentMethod = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {canonicalTarget},
                                                                     JSFunctionBase::METHOD_OFFSET);
        BuildEagerDeoptIfReferenceNotEqual(currentMethod, plan.GetExpectedMethodConstant());
        return canonicalTarget;
    }

    ValueVertex *BuildGuardedCanonicalBuiltinTarget(ValueVertex *actualTarget, const BuiltinConstructPlan &plan)
    {
        ValueVertex *canonicalTarget = LoadCanonicalBuiltinTarget(plan);
        BuildEagerDeoptIfReferenceNotEqual(actualTarget, canonicalTarget,
                                           GetBuiltinConstructorDeoptType(plan.GetGlobalEnvFieldIndex()));
        return canonicalTarget;
    }

    ValueVertex *LoadBuiltinHClass(ValueVertex *constructor)
    {
        return self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {constructor},
                                                      JSFunction::PROTO_OR_DYNCLASS_OFFSET);
    }

    void BuildEagerDeoptIfNotJSHClass(ValueVertex *value, kungfu::DeoptType deoptType)
    {
        static_assert(CseDefaultPolicy<DeoptIfNotJSHClassVertex>() == CsePolicy::NONE);
        static_assert(!CanWrite(DeoptIfNotJSHClassVertex::PROPERTIES));
        uint32_t bytecodeOffset = self->preproc_->GetBytecodeOffset(currentBcIndex);
        VertexBuilder<DeoptIfNotJSHClassVertex>(*self, {compileInfoFacts_, currentBlock})
            // This guard was uncached; keep its original inputs and constructor order.
            .CreateWith([&]() {
                return self->NewVertexImpl<DeoptIfNotJSHClassVertex>(currentBlock, {value}, self->chunk_,
                                                                     bytecodeOffset, deoptType);
            })
            // Install the same snapshot immediately after creating this effect-free guard.
            .WithEagerDeoptState([this](DeoptIfNotJSHClassVertex *guard) {
                guard->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(currentBcIndex));
            })
            .Build();
    }

    ValueVertex *BuildObjectFromPrimitive(ValueVertex *value)
    {
        auto *result = CommonStubCallWithLazyDeopt(
            {value, GlobalEnv()}, CommonStubID::ArkSteedNewObjectFromPrimitive);
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::JS_RECEIVER);
        return result;
    }

    template <class InputRange, class Plan>
    CallKnownBuiltinVertex *BuildKnownBuiltinCallVertex(const InputRange &inputs, const Plan &plan,
                                                        ValueVertex *canonicalTarget, bool toAcc = true)
    {
        ASSERT(std::size(inputs) == CallKnownBuiltinVertex::FIRST_ARG_INDEX + plan.GetActualArgc());
        auto input = std::begin(inputs);
        input++;
        ValueVertex *newTarget = *input++;
        ValueVertex *receiver = *input++;

        ChunkVector<ValueVertex *> knownInputs(self->chunk_);
        knownInputs.reserve(CallKnownBuiltinVertex::FIRST_ARG_INDEX + plan.GetActualArgc());
        knownInputs.emplace_back(canonicalTarget);
        knownInputs.emplace_back(newTarget);
        knownInputs.emplace_back(receiver);
        for (uint32_t index = 0; index < plan.GetActualArgc(); index++) {
            knownInputs.emplace_back(*input++);
        }

        return BuildThrowableNode<CallKnownBuiltinVertex>(knownInputs, true, toAcc, true, plan.GetActualArgc(),
                                                          plan.GetBuiltinId(), plan.GetEntryKind());
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    ValueVertex *BuildKnownBuiltinCall(const InputRange &inputs, const KnownBuiltinCallPlan &plan, bool toAcc = true)
    {
        ASSERT(std::size(inputs) == CallKnownBuiltinVertex::FIRST_ARG_INDEX + plan.GetActualArgc());
        ValueVertex *actualTarget = *std::begin(inputs);
        ValueVertex *canonicalTarget = BuildGuardedCanonicalBuiltinTarget(actualTarget, plan);
        return BuildKnownBuiltinCallVertex(inputs, plan, canonicalTarget, toAcc);
    }

    template <class InputRange>
    ValueVertex *BuildKnownBuiltinNativeConstruct(const InputRange &callInputs, const BuiltinConstructPlan &plan,
                                                  ValueVertex *canonicalTarget)
    {
        auto *call = BuildKnownBuiltinCallVertex(callInputs, plan, canonicalTarget);
        LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, call);
        compileInfoFacts_->EnsureType(call, NodeInfo::NodeType::JS_RECEIVER);
        return call;
    }

    template <class InputRange>
    ValueVertex *BuildObjectBuiltinConstruct(const InputRange &callInputs, const BuiltinConstructPlan &plan,
                                             ValueVertex *canonicalTarget)
    {
        if (plan.GetActualArgc() == 0) {
            return BuildEmptyObject();
        }

        ValueVertex *argument = *std::next(std::begin(callInputs), CallKnownBuiltinVertex::FIRST_ARG_INDEX);
        if (compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::JS_RECEIVER)) {
            return argument;
        }
        if (compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::SYMBOL) ||
            compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::BIGINT) ||
            compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::NUMBER) ||
            compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::BOOLEAN)) {
            return BuildObjectFromPrimitive(argument);
        }
        if (compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::NULL_OR_UNDEFINED)) {
            return BuildEmptyObject();
        }
        if (compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::STRING)) {
            return BuildKnownBuiltinNativeConstruct(callInputs, plan, canonicalTarget);
        }

        BB *identityBlock = self->NewBlock();
        BB *primitiveBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();

        CompileInfoFacts *entryFacts = compileInfoFacts_;
        self->FinishBlockWithBranch<BranchIfECMAObjectVertex>(currentBlock, {argument}, identityBlock, primitiveBlock);

        currentBlock = identityBlock;
        compileInfoFacts_ = entryFacts->Clone();
        compileInfoFacts_->EnsureType(argument, NodeInfo::NodeType::JS_RECEIVER);
        CompileInfoFacts *mergedFacts = compileInfoFacts_;
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = primitiveBlock;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *wrapped = BuildObjectFromPrimitive(argument);
        mergedFacts->Merge(*compileInfoFacts_);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = doneBlock;
        compileInfoFacts_ = mergedFacts;
        ValueVertex *result = self->NewPhiVertexWith(currentBlock, {argument, wrapped}, self->AccIndex());
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::JS_RECEIVER);
        return result;
    }

    template <class InputRange>
    ValueVertex *BuildBooleanBuiltinConstruct(const InputRange &callInputs, const BuiltinConstructPlan &plan,
                                              ValueVertex *canonicalTarget)
    {
        ValueVertex *argument = plan.GetActualArgc() == 0
                                    ? self->undefinedValue_
                                    : *std::next(std::begin(callInputs), CallKnownBuiltinVertex::FIRST_ARG_INDEX);
        if (ValueVertex *boolean = TryBuildBooleanWithoutCall(argument, true); boolean != nullptr) {
            return BuildObjectFromPrimitive(boolean);
        }

        NodeInfo::NodeType knownType = compileInfoFacts_->GetKnownType(argument);
        if (!NodeInfo::NodeTypeCanBe(knownType, NodeInfo::NodeType::BOOLEAN)) {
            return BuildKnownBuiltinNativeConstruct(callInputs, plan, canonicalTarget);
        }

        ValueVertex *result = BuildSelectWithFacts<BranchIfTaggedBooleanVertex>(
            {argument}, self->AccIndex(),
            [&]() -> ValueVertex * {
                compileInfoFacts_->EnsureType(argument, NodeInfo::NodeType::BOOLEAN);
                return BuildObjectFromPrimitive(argument);
            },
            [&]() -> ValueVertex * { return BuildKnownBuiltinNativeConstruct(callInputs, plan, canonicalTarget); });
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::JS_RECEIVER);
        return result;
    }

    ValueVertex *BuildNumberStringValue(ValueVertex *argument)
    {
        compileInfoFacts_->EnsureType(argument, NodeInfo::NodeType::STRING);
        ValueVertex *number = CommonStubCallWithLazyDeopt({argument}, CommonStubID::ArkSteedStringToNumber,
                                                          SideEffectKind::SAFE_CALL);
        compileInfoFacts_->EnsureType(number, NodeInfo::NodeType::NUMBER);
        return number;
    }

    template <class InputRange>
    ValueVertex *BuildNumberBuiltinConstruct(const InputRange &callInputs, const BuiltinConstructPlan &plan,
                                             ValueVertex *canonicalTarget)
    {
        if (plan.GetActualArgc() == 0) {
            return BuildObjectFromPrimitive(TaggedConstantFromInt32(0));
        }

        ValueVertex *argument = *std::next(std::begin(callInputs), CallKnownBuiltinVertex::FIRST_ARG_INDEX);
        NodeInfo::NodeType knownType = compileInfoFacts_->GetKnownType(argument);
        if (compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::NUMBER)) {
            return BuildObjectFromPrimitive(argument);
        }
        if (compileInfoFacts_->CheckType(argument, NodeInfo::NodeType::STRING)) {
            ValueVertex *number = BuildNumberStringValue(argument);
            return BuildObjectFromPrimitive(number);
        }
        constexpr NodeInfo::NodeType NUMBER_OR_STRING =
            NodeInfo::UnionNodeType(NodeInfo::NodeType::NUMBER, NodeInfo::NodeType::STRING);
        if (!NodeInfo::NodeTypeCanBe(knownType, NUMBER_OR_STRING)) {
            return BuildKnownBuiltinNativeConstruct(callInputs, plan, canonicalTarget);
        }

        BB *numberBlock = self->NewBlock();
        BB *nonNumberBlock = self->NewBlock();
        BB *stringBlock = self->NewBlock();
        BB *nativeBlock = self->NewBlock();
        BB *allocateBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        nativeBlock->SetDeferred(true);

        CompileInfoFacts *entryFacts = compileInfoFacts_;
        auto activate = [&](BB *block) {
            currentBlock = block;
            compileInfoFacts_ = entryFacts->Clone();
        };

        self->FinishBlockWithBranch<BranchIfTaggedNumberVertex>(currentBlock, {argument}, numberBlock, nonNumberBlock);

        activate(numberBlock);
        compileInfoFacts_->EnsureType(argument, NodeInfo::NodeType::NUMBER);
        CompileInfoFacts *numberFacts = compileInfoFacts_;
        self->FinishBlockWithJump(currentBlock, allocateBlock);

        activate(nonNumberBlock);
        self->FinishBlockWithBranch<BranchIfTaggedStringVertex>(currentBlock, {argument}, stringBlock, nativeBlock);

        activate(stringBlock);
        ValueVertex *converted = BuildNumberStringValue(argument);
        numberFacts->Merge(*compileInfoFacts_);
        self->FinishBlockWithJump(currentBlock, allocateBlock);

        activate(nativeBlock);
        ValueVertex *nativeResult = BuildKnownBuiltinNativeConstruct(callInputs, plan, canonicalTarget);
        CompileInfoFacts *resultFacts = compileInfoFacts_;
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = allocateBlock;
        compileInfoFacts_ = numberFacts;
        ValueVertex *number = self->NewPhiVertexWith(currentBlock, {argument, converted}, self->AccIndex());
        ValueVertex *wrapped = BuildObjectFromPrimitive(number);
        resultFacts->Merge(*compileInfoFacts_);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = doneBlock;
        compileInfoFacts_ = resultFacts;
        ValueVertex *result = self->NewPhiVertexWith(currentBlock, {nativeResult, wrapped}, self->AccIndex());
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::JS_RECEIVER);
        return result;
    }

    template <class InputRange>
    ValueVertex *BuildFloat32ArrayBuiltinConstruct(const InputRange &callInputs, const BuiltinConstructPlan &plan,
                                                   ValueVertex *canonicalTarget)
    {
        ValueVertex *result;
        if (plan.GetActualArgc() == 0) {
            result = CommonStubCallWithLazyDeopt({GlobalEnv()}, CommonStubID::NewFloat32ArrayWithNoArgs);
        } else if (plan.GetActualArgc() == 1) {
            ValueVertex *argument = *std::next(std::begin(callInputs), CallKnownBuiltinVertex::FIRST_ARG_INDEX);
            result = CommonStubCallWithLazyDeopt({canonicalTarget, argument, GlobalEnv()},
                                                 CommonStubID::NewFloat32Array);
        } else {
            result = BuildKnownBuiltinNativeConstruct(callInputs, plan, canonicalTarget);
        }
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::JS_RECEIVER);
        return result;
    }

    template <class InputRange>
    ValueVertex *BuildKnownBuiltinConstruct(const InputRange &inputs, const BuiltinConstructPlan &plan)
    {
        ASSERT(std::size(inputs) == plan.GetActualArgc() + 1U);
        auto input = std::begin(inputs);
        ValueVertex *target = *input++;

        ChunkVector<ValueVertex *> callInputs(self->chunk_);
        callInputs.reserve(CallKnownBuiltinVertex::FIRST_ARG_INDEX + plan.GetActualArgc());
        callInputs.emplace_back(target);
        callInputs.emplace_back(target);
        callInputs.emplace_back(self->undefinedValue_);
        for (uint32_t index = 0; index < plan.GetActualArgc(); index++) {
            callInputs.emplace_back(*input++);
        }

        ValueVertex *canonicalTarget = BuildGuardedCanonicalBuiltinTarget(target, plan);
        if (plan.GetBuiltinId() == BuiltinId::BooleanConstructor) {
            ValueVertex *builtinHClass = LoadBuiltinHClass(canonicalTarget);
            BuildEagerDeoptIfNotJSHClass(builtinHClass, GetBuiltinConstructorDeoptType(plan.GetGlobalEnvFieldIndex()));
        }
        switch (plan.GetBuiltinId()) {
            case BuiltinId::ObjectConstructor:
                return BuildObjectBuiltinConstruct(callInputs, plan, canonicalTarget);
            case BuiltinId::BooleanConstructor:
                return BuildBooleanBuiltinConstruct(callInputs, plan, canonicalTarget);
            case BuiltinId::NumberConstructor:
                return BuildNumberBuiltinConstruct(callInputs, plan, canonicalTarget);
            case BuiltinId::Float32ArrayConstructor:
                return BuildFloat32ArrayBuiltinConstruct(callInputs, plan, canonicalTarget);
            default:
                return BuildKnownBuiltinNativeConstruct(callInputs, plan, canonicalTarget);
        }
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    ValueVertex *BuildInlineOrReducedCall(const CallFeedback &feedback, const InputRange &inputs, uint32_t actualArgc,
                                          bool toAcc)
    {
        std::optional<PreparedInlineCall> prepared;
        uint32_t maxInlineActualArgs =
            self->preproc_->GetEnv()->GetJSOptions().GetCompilerArkSteedMaxInlineActualArgs();
        if (feedback.reductionKind == CallReductionKind::NONE && actualArgc <= maxInlineActualArgs) {
            prepared = TryPrepareInlineCall(feedback, actualArgc);
        }

        ValueVertex *target = *std::begin(inputs);
        bool needsMethodIdGuard = prepared.has_value() || feedback.reductionKind != CallReductionKind::NONE;
        if (!BuildKnownJSFunctionGuards(feedback, target, needsMethodIdGuard)) {
            return BuildGenericCallVertex(inputs, actualArgc, true, toAcc);
        }
        switch (feedback.reductionKind) {
            case CallReductionKind::TAGGED_CONSTANT:
                return self->graph_->GetTaggedConstant(feedback.reducedConstant);
            case CallReductionKind::USER_ARGUMENT: {
                uint32_t argumentIndex = feedback.reducedArgumentIndex;
                if (argumentIndex >= actualArgc) {
                    return self->undefinedValue_;
                }
                return *std::next(inputs.begin(), CallKnownJSFunctionVertex::FIRST_ARG_INDEX + argumentIndex);
            }
            case CallReductionKind::NONE: {
                if (prepared.has_value()) {
                    return BuildPreparedInlineCall(*prepared, inputs, actualArgc);
                }
                return BuildThrowableNode<CallKnownJSFunctionVertex>(inputs, true, toAcc, true, actualArgc,
                                                                     feedback.expectedArgc, feedback.callCount);
            }
            default:
                UNREACHABLE();
        }
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    ValueVertex *BuildCallVertex(const InputRange &inputs, uint32_t actualArgc, const BytecodeInfo *bcInfo = nullptr,
                                 bool toAcc = true)
    {
        if (bcInfo == nullptr) {
            return BuildGenericCallVertex(inputs, actualArgc, true, toAcc);
        }
        ASSERT(std::size(inputs) == CallVertex::FIRST_ARG_INDEX + actualArgc);
        ValueVertex *target = *std::begin(inputs);
        bool canUseCallSelf = CanUseCallSelf();
        if (canUseCallSelf && target == self->initialCallTarget_) {
            return BuildSelfCallVertex(inputs, actualArgc, toAcc);
        }

        auto localClosure = self->localClosureInfos_.find(target);
        if (localClosure != self->localClosureInfos_.end()) {
            std::optional<PreparedInlineCall> prepared;
            uint32_t maxInlineActualArgs =
                self->preproc_->GetEnv()->GetJSOptions().GetCompilerArkSteedMaxInlineActualArgs();
            if (actualArgc <= maxInlineActualArgs) {
                prepared = TryPrepareLocalClosureInlineCall(localClosure->second, actualArgc);
            }
            if (prepared.has_value()) {
                if (prepared->methodId != 0) {
                    BuildMethodIdGuard(target, prepared->methodId);
                }
                ValueVertex *result = BuildPreparedInlineCall(*prepared, inputs, actualArgc);
                if (result != nullptr && toAcc) {
                    frameState.SetAcc(result);
                }
                return result;
            }
            return BuildGenericCallVertex(inputs, actualArgc, true, toAcc);
        }

        CallFeedback rawFeedback = self->pgoContext_.ReadCallFeedback(bcInfo);
        if (canUseCallSelf) {
            if (ValueVertex *call = TryBuildPGOSelfCall(rawFeedback, inputs, actualArgc, toAcc); call != nullptr) {
                return call;
            }
        }
        if (std::optional<KnownBuiltinCallPlan> builtinPlan =
                TryCreateProfiledKnownBuiltinCallPlan(rawFeedback, actualArgc);
            builtinPlan.has_value()) {
            return BuildKnownBuiltinCall(inputs, builtinPlan.value(), toAcc);
        }
        if (!g_isEnableCMCGC && !rawFeedback.isClassConstructor && !rawFeedback.IsInsufficient()) {
            ValueVertex *result = BuildInlineOrReducedCall(rawFeedback, inputs, actualArgc, toAcc);
            if (result != nullptr && toAcc) {
                frameState.SetAcc(result);
            }
            return result;
        }
        return BuildGenericCallVertex(inputs, actualArgc, true, toAcc);
    }

    void LowerCallArg0(const BytecodeInfo *bcInfo)
    {
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, undefined}, CALL_ARG0, bcInfo);
    }

    void LowerCallArg1(const BytecodeInfo *bcInfo)
    {
        ValueVertex *a0Value = LoadRegister(bcInfo, 0);
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, undefined, a0Value}, CALL_ARG1, bcInfo);
    }

    void LowerCallArgs2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *a0Value = LoadRegister(bcInfo, 0);
        ValueVertex *a1Value = LoadRegister(bcInfo, 1);
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, undefined, a0Value, a1Value}, CALL_ARG2, bcInfo);
    }

    void LowerCallArgs3(const BytecodeInfo *bcInfo)
    {
        ValueVertex *a0Value = LoadRegister(bcInfo, 0);
        ValueVertex *a1Value = LoadRegister(bcInfo, 1);
        ValueVertex *a2Value = LoadRegister(bcInfo, 2);  // 2: third argument register index
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, undefined, a0Value, a1Value, a2Value}, CALL_ARG3, bcInfo);
    }

    void LowerCallThis0(const BytecodeInfo *bcInfo)
    {
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, thisObj}, CALL_ARG0, bcInfo);
    }

    void LowerCallInit(const BytecodeInfo *bcInfo)
    {
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, thisObj}, CALL_ARG0, bcInfo, false);
    }

    void LowerCallThis1(const BytecodeInfo *bcInfo)
    {
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *a0Value = LoadRegister(bcInfo, 1);
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, thisObj, a0Value}, CALL_ARG1, bcInfo);
    }

    void LowerCallThis2(const BytecodeInfo *bcInfo)
    {
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *a0Value = LoadRegister(bcInfo, 1);
        ValueVertex *a1Value = LoadRegister(bcInfo, 2);  // 2: second argument register index
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, thisObj, a0Value, a1Value}, CALL_ARG2, bcInfo);
    }

    void LowerCallThis3(const BytecodeInfo *bcInfo)
    {
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *a0Value = LoadRegister(bcInfo, 1);
        ValueVertex *a1Value = LoadRegister(bcInfo, 2);  // 2: second argument register index
        ValueVertex *a2Value = LoadRegister(bcInfo, 3);  // 3: third argument register index
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;

        BuildCallVertex({func, undefined, thisObj, a0Value, a1Value, a2Value}, CALL_ARG3, bcInfo);
    }

    void LowerCallRange(const BytecodeInfo *bcInfo)
    {
        uint32_t inputSize = bcInfo->inputs.size();
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *undefined = self->undefinedValue_;
        ChunkVector<ValueVertex *> args(self->chunk_);
        args.push_back(func);
        args.push_back(undefined);
        args.push_back(undefined);
        for (uint32_t idx = 0; idx < inputSize; idx++) {
            args.push_back(LoadRegister(bcInfo, static_cast<int>(idx)));
        }
        BuildCallVertex(args, inputSize, bcInfo);
    }

    void LowerCallThisRange(const BytecodeInfo *bcInfo)
    {
        // -1 : Skips the receiver
        uint32_t argc = bcInfo->inputs.size() - 1;
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);
        ValueVertex *undefined = self->undefinedValue_;
        ChunkVector<ValueVertex *> args(self->chunk_);
        args.push_back(func);
        args.push_back(undefined);
        args.push_back(thisObj);
        for (uint32_t idx = 0; idx < argc; idx++) {
            args.push_back(LoadRegister(bcInfo, static_cast<int>(idx + 1)));
        }
        BuildCallVertex(args, argc, bcInfo);
    }

    void LowerCallThisWithName(const BytecodeInfo *bcInfo)
    {
        constexpr uint32_t FIXED_INPUTS = 2;
        ASSERT(bcInfo->inputs.size() >= FIXED_INPUTS);
        uint32_t argc = bcInfo->inputs.size() - FIXED_INPUTS;
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *thisObj = LoadRegister(bcInfo, 0);

        BB *callBlock = self->NewBlock();
        BB *throwBlock = self->NewBlock();
        self->FinishBlockWithBranch<BranchIfCallableVertex>(currentBlock, {func}, callBlock, throwBlock);

        EnterInternalBlock(throwBlock);
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt()) {
            ValueVertex *stringId = self->graph_->GetInt32Constant(
                GetConstDataId<int>(bcInfo, static_cast<int>(bcInfo->inputs.size() - 1)));
            ValueVertex *funcName = StringFromConstPool(stringId);
            auto *throws = self->FinishBlockWith<ThrowVertex>(
                currentBlock, {funcName, func}, RTSTUB_ID(ThrowNotCallableExceptionWithoutLazyDeopt));
            UpdateCatchBlockData(throws);
        }

        EnterInternalBlock(callBlock);
        ChunkVector<ValueVertex *> args(self->chunk_);
        args.push_back(func);
        args.push_back(self->undefinedValue_);
        args.push_back(thisObj);
        for (uint32_t idx = 0; idx < argc; idx++) {
            args.push_back(LoadRegister(bcInfo, static_cast<int>(idx + 1)));
        }
        BuildGenericCallVertex(args, argc, true, true);
    }

    void LowerCallSpread(const BytecodeInfo *bcInfo)
    {
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *thisArg = LoadRegister(bcInfo, 0);
        ValueVertex *argsArray = LoadRegister(bcInfo, 1);

        RuntimeCallToAccWithLazyDeopt({func, thisArg, argsArray}, RTSTUB_ID(CallSpread));
    }

    // Shared fast/slow path for SUPERCALLTHISRANGE and SUPERCALLARROWRANGE.
    // A monomorphic call slot folds the super-constructor checks into an identity
    // eager deopt and the constructor-kind split into the profiled arm. A supported
    // monomorphic target is inlined with the receiver semantics of that arm.
    // Other targets use CallBaseConstructor or CallDerivedConstructor, whose
    // codegen keeps uncompiled supers on the generic [[Construct]] fallback.
    // Missing newTarget on the arrow form and all guard-shape failures use the
    // slow block; only that block builds the tagged argument array.
    struct SuperCallPlan {
        SuperCallPlan(const BytecodeInfo *info, ValueVertex *function, ValueVertex *target, ValueVertex *ctor,
                      uint32_t actualArgc)
            : bcInfo(info), func(function), newTarget(target), superCtor(ctor), argc(actualArgc)
        {}

        const BytecodeInfo *bcInfo;
        ValueVertex *func;
        ValueVertex *newTarget;
        ValueVertex *superCtor;
        ValueVertex *expectedSuperCtor = nullptr;
        uint32_t argc;
        std::optional<uint32_t> knownExpectedArgc;
        std::optional<bool> knownIsBase;
        std::optional<PreparedInlineCall> prepared;
    };

    ValueVertex *BuildSuperCallWithFastPath(const BytecodeInfo *bcInfo, ValueVertex *func,
                                            ValueVertex *newTarget, uint32_t argc, bool requireNewTarget = false)
    {
        // `func` is the executing JSFunction: this form reads frame a0, while the arrow form's frontend emits
        // GetFunctionObject to load the mandatory func parameter. Only the two-load prototype tail is needed here.
        ValueVertex *superCtor = self->NewVertex<LoadPrototypeFromNonJSProxyObjectVertex>(currentBlock, {func});
        SuperCallPlan plan(bcInfo, func, newTarget, superCtor, argc);

        // A monomorphic slot subsumes the constructor guards with one identity deopt.
        CallFeedback feedback = self->pgoContext_.ReadCallFeedback(bcInfo);
        if (feedback.IsMonomorphicJSFunction()) {
            plan.expectedSuperCtor = GetHeapConstant(feedback.target);
        }
        if (plan.expectedSuperCtor != nullptr) {
            ArkSteedHeapBroker::KnownConstructInfo constructInfo;
            if (self->pgoContext_.GetBroker()->TryGetKnownConstructInfo(feedback.target, &constructInfo)) {
                plan.knownExpectedArgc = constructInfo.formalArgc;
            }
            plan.knownIsBase = self->pgoContext_.GetBroker()->TryGetIsBaseConstructor(feedback.target);
            if (argc <= self->preproc_->GetEnv()->GetJSOptions().GetCompilerArkSteedMaxInlineActualArgs()) {
                plan.prepared = TryPrepareInlineConstruct(feedback.target, argc);
            }
        }

        if (plan.knownIsBase.has_value()) {
            return BuildKnownSuperCall(plan);
        }
        return BuildSplitSuperCall(plan, requireNewTarget);
    }

    ValueVertex *BuildKnownSuperCall(const SuperCallPlan &plan)
    {
        // The identity deopt also pins the constructor kind, so only its live arm is needed.
        BuildEagerDeoptIfReferenceNotEqual(plan.superCtor, plan.expectedSuperCtor);
        if (!plan.knownIsBase.value()) {
            return BuildSuperDerivedArm(plan, std::nullopt);
        }

        BB *slowBlock = self->NewBlock();
        ValueVertex *fastResult = BuildSuperBaseArm(plan, slowBlock, std::nullopt);
        BB *mergeBlock = nullptr;
        if (fastResult != nullptr) {
            mergeBlock = self->NewBlock();
            self->FinishBlockWithJump(currentBlock, mergeBlock);
        }
        auto successor = mergeBlock == nullptr ? std::nullopt : std::optional<BB *>(mergeBlock);
        ValueVertex *slowResult = BuildSuperSlowArm(plan, slowBlock, successor);
        if (fastResult == nullptr) {
            return slowResult;
        }
        return MergeSuperCallResults(mergeBlock, fastResult, slowResult);
    }

    ValueVertex *BuildSplitSuperCall(const SuperCallPlan &plan, bool requireNewTarget)
    {
        BB *baseSplitBlock = self->NewBlock();
        BB *baseAdmissionBlock = self->NewBlock();
        BB *derivedBlock = self->NewBlock();
        BB *fastBlock = self->NewBlock();
        BB *slowBlock = self->NewBlock();
        BB *mergeBlock = self->NewBlock();
        // Guard failures enter the multi-predecessor slow block through separate trampolines.
        BuildSuperCallAdmission(plan, requireNewTarget, baseSplitBlock, slowBlock);

        EnterInternalBlock(baseSplitBlock);
        self->FinishBlockWithBranch<BranchIfBaseVertex>(
            currentBlock, {plan.superCtor}, baseAdmissionBlock, derivedBlock);

        EnterInternalBlock(baseAdmissionBlock);
        ValueVertex *baseCall = BuildSuperBaseArm(plan, slowBlock, fastBlock);
        EnterInternalBlock(derivedBlock);
        ValueVertex *derivedCall = BuildSuperDerivedArm(plan, fastBlock);
        return BuildSplitSuperCallResult(plan, baseCall, derivedCall, fastBlock, slowBlock, mergeBlock);
    }

    void BuildSuperCallAdmission(const SuperCallPlan &plan, bool requireNewTarget, BB *baseSplitBlock, BB *slowBlock)
    {
        if (requireNewTarget) {
            BB *hasNewTargetBlock = self->NewBlock();
            BB *missingNewTargetBlock = self->NewBlock();
            self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(
                currentBlock, {plan.newTarget, self->undefinedValue_}, missingNewTargetBlock, hasNewTargetBlock);
            EnterInternalBlock(missingNewTargetBlock);
            currentBlock->SetDeferred(true);
            self->FinishBlockWithJump(currentBlock, slowBlock);
            EnterInternalBlock(hasNewTargetBlock);
        }
        if (plan.expectedSuperCtor != nullptr) {
            BuildEagerDeoptIfReferenceNotEqual(plan.superCtor, plan.expectedSuperCtor);
            self->FinishBlockWithJump(currentBlock, baseSplitBlock);
            return;
        }

        BB *checkCtorBlock = self->NewBlock();
        BB *slowNotHeapObjectBlock = self->NewBlock();
        BB *slowNotJSConstructorBlock = self->NewBlock();
        self->FinishBlockWithBranch<BranchIfTaggedHeapObjectVertex>(
            currentBlock, {plan.superCtor}, checkCtorBlock, slowNotHeapObjectBlock);
        EnterInternalBlock(checkCtorBlock);
        self->FinishBlockWithBranch<BranchIfJSConstructorFunctionVertex>(
            currentBlock, {plan.superCtor}, baseSplitBlock, slowNotJSConstructorBlock);
        for (BB *slowEntry : {slowNotHeapObjectBlock, slowNotJSConstructorBlock}) {
            EnterInternalBlock(slowEntry);
            slowEntry->SetDeferred(true);
            self->FinishBlockWithJump(slowEntry, slowBlock);
        }
    }

    ValueVertex *BuildSuperBaseArm(const SuperCallPlan &plan, BB *slowBlock, std::optional<BB *> successor)
    {
        BB *baseBlock = self->NewBlock();
        BB *slowNotReadyBlock = self->NewBlock();
        // Only the base arm requires newTarget to admit inline allocation.
        self->FinishBlockWithBranch<BranchIfNewTargetHClassReadyVertex>(
            currentBlock, {plan.newTarget}, baseBlock, slowNotReadyBlock);
        EnterInternalBlock(slowNotReadyBlock);
        slowNotReadyBlock->SetDeferred(true);
        self->FinishBlockWithJump(slowNotReadyBlock, slowBlock);
        EnterInternalBlock(baseBlock);
        return BuildSuperBaseCall(plan, successor);
    }

    ValueVertex *BuildSuperBaseCall(const SuperCallPlan &plan, std::optional<BB *> successor)
    {
        auto *allocatedThis = AllocateSuperThis(plan.newTarget);
        // A base super's undefined result falls back to allocatedThis, also in the deopt continuation.
        ChunkVector<ValueVertex *> callInputs(self->chunk_);
        callInputs.push_back(plan.superCtor);
        callInputs.push_back(plan.newTarget);
        callInputs.push_back(allocatedThis);
        for (uint32_t idx = 0; idx < plan.argc; idx++) {
            callInputs.push_back(LoadRegister(plan.bcInfo, static_cast<int>(idx)));
        }
        ValueVertex *baseCall = nullptr;
        if (plan.prepared.has_value() && IsBaseInlineConstructor(plan.prepared->functionKind)) {
            baseCall = BuildPreparedInlineConstruct(plan.prepared.value(), callInputs, plan.argc);
        } else {
            auto *call = self->NewVertex<CallBaseConstructorVertex>(
                compileInfoFacts_, currentBlock, callInputs, plan.argc, plan.knownExpectedArgc);
            UpdateCatchBlockData(call);
            LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, call);
            baseCall = call;
        }
        if (baseCall != nullptr && successor.has_value()) {
            self->FinishBlockWithJump(currentBlock, *successor);
        }
        return baseCall;
    }

    ValueVertex *BuildSuperDerivedArm(const SuperCallPlan &plan, std::optional<BB *> successor)
    {
        // A derived constructor re-initializes this itself and never returns undefined across the call boundary.
        ChunkVector<ValueVertex *> callInputs(self->chunk_);
        callInputs.push_back(plan.superCtor);
        callInputs.push_back(plan.newTarget);
        callInputs.push_back(self->undefinedValue_);
        for (uint32_t idx = 0; idx < plan.argc; idx++) {
            callInputs.push_back(LoadRegister(plan.bcInfo, static_cast<int>(idx)));
        }
        ValueVertex *derivedCall = nullptr;
        if (plan.prepared.has_value() && plan.prepared->functionKind == FunctionKind::DERIVED_CONSTRUCTOR) {
            derivedCall = BuildPreparedInlineConstruct(plan.prepared.value(), callInputs, plan.argc);
        } else {
            auto *call = self->NewVertex<CallDerivedConstructorVertex>(
                compileInfoFacts_, currentBlock, callInputs, plan.argc, plan.knownExpectedArgc);
            UpdateCatchBlockData(call);
            LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, call);
            derivedCall = call;
        }
        if (derivedCall != nullptr && successor.has_value()) {
            self->FinishBlockWithJump(currentBlock, *successor);
        }
        return derivedCall;
    }

    ValueVertex *BuildSuperSlowArm(const SuperCallPlan &plan, BB *slowBlock, std::optional<BB *> successor)
    {
        EnterInternalBlock(slowBlock);
        slowBlock->SetDeferred(true);
        ValueVertex *taggedArgc = TaggedConstantFromInt32(static_cast<int>(plan.argc));
        ValueVertex *taggedArray = TaggedArrayFromValueIn(plan.bcInfo, taggedArgc, plan.argc);
        ValueVertex *slowResult = RuntimeCallWithLazyDeopt(
            {plan.func, plan.newTarget, taggedArray, taggedArgc}, RTSTUB_ID(OptSuperCall));
        if (successor.has_value()) {
            self->FinishBlockWithJump(slowBlock, *successor);
        }
        return slowResult;
    }

    ValueVertex *BuildSplitSuperCallResult(const SuperCallPlan &plan, ValueVertex *baseCall, ValueVertex *derivedCall,
                                           BB *fastBlock, BB *slowBlock, BB *mergeBlock)
    {
        ValueVertex *fastResult = baseCall != nullptr ? baseCall : derivedCall;
        if (fastResult != nullptr) {
            EnterInternalBlock(fastBlock);
            if (baseCall != nullptr && derivedCall != nullptr) {
                fastResult = BuildPhi({baseCall, derivedCall}, self->AccIndex());
            }
            self->FinishBlockWithJump(fastBlock, mergeBlock);
        }

        auto successor = fastResult == nullptr ? std::nullopt : std::optional<BB *>(mergeBlock);
        ValueVertex *slowResult = BuildSuperSlowArm(plan, slowBlock, successor);
        if (fastResult == nullptr) {
            return slowResult;
        }
        return MergeSuperCallResults(mergeBlock, fastResult, slowResult);
    }

    ValueVertex *MergeSuperCallResults(BB *mergeBlock, ValueVertex *fastResult, ValueVertex *slowResult)
    {
        EnterInternalBlock(mergeBlock);
        return BuildPhi({fastResult, slowResult}, self->AccIndex());
    }

    // The SUPERCALLSPREAD variant of the fast path: same super-ctor guard chain
    // and base/derived split, plus a BranchIfFastSpreadArray admission on the
    // spread operand so the codegen can turn the array into call arguments by a
    // pure slot copy (holes mapped to undefined) with a runtime argc. The array
    // admission sits before the base/derived split: it gates only the argument
    // delivery, not the this-establishment, so one guard serves both arms. Unlike
    // SUPERCALLTHISRANGE there is no call feedback slot on the bytecode, so no
    // monomorphic shape exists. The slow block is a single SuperCallSpread
    // runtime call that re-derives everything from `func` and runs the full
    // iterator protocol when the array admission fails — replacing the current
    // GetCallSpreadArgs + OptSuperCallSpread pair (which left a dependency-unsafe
    // stub call without a lazy-deopt bundle: a custom iterator could invalidate
    // the method mid-materialization).
    ValueVertex *BuildSuperCallSpreadWithFastPath(const BytecodeInfo *bcInfo, ValueVertex *func,
                                                  ValueVertex *newTarget)
    {
        ValueVertex *array = LoadRegister(bcInfo, 0);
        ValueVertex *undefined = self->undefinedValue_;
        ValueVertex *superCtor = self->NewVertex<LoadPrototypeFromNonJSProxyObjectVertex>(currentBlock, {func});

        BB *arrayAdmissionBlock = self->NewBlock();
        BB *baseSplitBlock = self->NewBlock();
        BB *baseAdmissionBlock = self->NewBlock();
        BB *baseBlock = self->NewBlock();
        BB *derivedBlock = self->NewBlock();
        BB *fastBlock = self->NewBlock();
        BB *slowBlock = self->NewBlock();
        BB *mergeBlock = self->NewBlock();
        // Critical-edge discipline: each guard failure edge gets its own
        // trampoline block (see BuildSuperCallWithFastPath).
        BB *slowNotHeapObjectBlock = self->NewBlock();
        BB *slowNotJSConstructorBlock = self->NewBlock();
        BB *slowNotFastArrayBlock = self->NewBlock();
        BB *slowNotReadyBlock = self->NewBlock();

        BB *checkCtorBlock = self->NewBlock();
        self->FinishBlockWithBranch<BranchIfTaggedHeapObjectVertex>(
            currentBlock, {superCtor}, checkCtorBlock, slowNotHeapObjectBlock);

        EnterInternalBlock(checkCtorBlock);
        self->FinishBlockWithBranch<BranchIfJSConstructorFunctionVertex>(
            currentBlock, {superCtor}, arrayAdmissionBlock, slowNotJSConstructorBlock);

        for (BB *slowEntry : {slowNotHeapObjectBlock, slowNotJSConstructorBlock}) {
            EnterInternalBlock(slowEntry);
            slowEntry->SetDeferred(true);
            self->FinishBlockWithJump(slowEntry, slowBlock);
        }

        EnterInternalBlock(arrayAdmissionBlock);
        self->FinishBlockWithBranch<BranchIfFastSpreadArrayVertex>(
            currentBlock, {array, GlobalEnv()}, baseSplitBlock, slowNotFastArrayBlock, false);

        EnterInternalBlock(slowNotFastArrayBlock);
        slowNotFastArrayBlock->SetDeferred(true);
        self->FinishBlockWithJump(slowNotFastArrayBlock, slowBlock);

        EnterInternalBlock(baseSplitBlock);
        self->FinishBlockWithBranch<BranchIfBaseVertex>(
            currentBlock, {superCtor}, baseAdmissionBlock, derivedBlock);

        EnterInternalBlock(baseAdmissionBlock);
        self->FinishBlockWithBranch<BranchIfNewTargetHClassReadyVertex>(
            currentBlock, {newTarget}, baseBlock, slowNotReadyBlock);

        EnterInternalBlock(slowNotReadyBlock);
        slowNotReadyBlock->SetDeferred(true);
        self->FinishBlockWithJump(slowNotReadyBlock, slowBlock);

        EnterInternalBlock(baseBlock);
        auto *allocatedThis = AllocateSuperThis(newTarget);
        // The base arm keeps its allocated this (the same result-tail
        // and BASE_CTOR_THIS pseudo-vreg contract as the non-spread variant); the
        // derived arm forwards an undefined placeholder.
        ChunkVector<ValueVertex *> baseCallInputs(self->chunk_);
        baseCallInputs.push_back(func);
        baseCallInputs.push_back(superCtor);
        baseCallInputs.push_back(newTarget);
        baseCallInputs.push_back(allocatedThis);
        baseCallInputs.push_back(array);
        auto *baseCall = self->NewVertex<CallBaseConstructorSpreadVertex>(
            compileInfoFacts_, currentBlock, baseCallInputs);
        UpdateCatchBlockData(baseCall);
        LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, baseCall);
        self->FinishBlockWithJump(currentBlock, fastBlock);

        EnterInternalBlock(derivedBlock);
        ChunkVector<ValueVertex *> derivedCallInputs(self->chunk_);
        derivedCallInputs.push_back(func);
        derivedCallInputs.push_back(superCtor);
        derivedCallInputs.push_back(newTarget);
        derivedCallInputs.push_back(undefined);
        derivedCallInputs.push_back(array);
        auto *derivedCall = self->NewVertex<CallDerivedConstructorSpreadVertex>(
            compileInfoFacts_, currentBlock, derivedCallInputs);
        UpdateCatchBlockData(derivedCall);
        LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, derivedCall);
        self->FinishBlockWithJump(derivedBlock, fastBlock);

        EnterInternalBlock(fastBlock);
        ValueVertex *fastResult = BuildPhi({baseCall, derivedCall}, self->AccIndex());
        self->FinishBlockWithJump(fastBlock, mergeBlock);

        EnterInternalBlock(slowBlock);
        slowBlock->SetDeferred(true);
        ValueVertex *slowResult = RuntimeCallWithLazyDeopt(
            {func, newTarget, array}, RTSTUB_ID(SuperCallSpreadWithNewTarget));
        self->FinishBlockWithJump(slowBlock, mergeBlock);

        EnterInternalBlock(mergeBlock);
        return BuildPhi({fastResult, slowResult}, self->AccIndex());
    }

    // The SUPERCALLFORWARDALLARGS variant of the fast path: the same super-ctor
    // guard chain and base/derived split as the spread variant, with no operand
    // admission — the argument source is the frame itself, so the codegen copies
    // the caller's incoming user arguments by a pure slot copy bounded by the
    // runtime frame argc (the ARGC input). Like SUPERCALLSPREAD there is no call
    // feedback slot on the CALLRUNTIME bytecode, so no monomorphic shape exists.
    // The slow block reuses the OptSuperCallForwardAllArgs runtime with the
    // inline-loaded super ctor — the exact stub result the pre-fast-path
    // lowering passed — so guard-shape failures keep the generic [[Construct]]
    // semantics (including the iterator-free re-derivation of everything).
    ValueVertex *BuildSuperCallForwardAllArgsWithFastPath(const BytecodeInfo *bcInfo, ValueVertex *func,
                                                          ValueVertex *newTarget)
    {
        ValueVertex *undefined = self->undefinedValue_;
        ValueVertex *superCtor = self->NewVertex<LoadPrototypeFromNonJSProxyObjectVertex>(currentBlock, {func});

        BB *baseSplitBlock = self->NewBlock();
        BB *baseAdmissionBlock = self->NewBlock();
        BB *baseBlock = self->NewBlock();
        BB *derivedBlock = self->NewBlock();
        BB *fastBlock = self->NewBlock();
        BB *slowBlock = self->NewBlock();
        BB *mergeBlock = self->NewBlock();
        // Critical-edge discipline: each guard failure edge gets its own
        // trampoline block (see BuildSuperCallWithFastPath).
        BB *slowNotHeapObjectBlock = self->NewBlock();
        BB *slowNotJSConstructorBlock = self->NewBlock();
        BB *slowNotReadyBlock = self->NewBlock();

        BB *checkCtorBlock = self->NewBlock();
        self->FinishBlockWithBranch<BranchIfTaggedHeapObjectVertex>(
            currentBlock, {superCtor}, checkCtorBlock, slowNotHeapObjectBlock);

        EnterInternalBlock(checkCtorBlock);
        self->FinishBlockWithBranch<BranchIfJSConstructorFunctionVertex>(
            currentBlock, {superCtor}, baseSplitBlock, slowNotJSConstructorBlock);

        for (BB *slowEntry : {slowNotHeapObjectBlock, slowNotJSConstructorBlock}) {
            EnterInternalBlock(slowEntry);
            slowEntry->SetDeferred(true);
            self->FinishBlockWithJump(slowEntry, slowBlock);
        }

        EnterInternalBlock(baseSplitBlock);
        self->FinishBlockWithBranch<BranchIfBaseVertex>(
            currentBlock, {superCtor}, baseAdmissionBlock, derivedBlock);

        EnterInternalBlock(baseAdmissionBlock);
        self->FinishBlockWithBranch<BranchIfNewTargetHClassReadyVertex>(
            currentBlock, {newTarget}, baseBlock, slowNotReadyBlock);

        EnterInternalBlock(slowNotReadyBlock);
        slowNotReadyBlock->SetDeferred(true);
        self->FinishBlockWithJump(slowNotReadyBlock, slowBlock);

        EnterInternalBlock(baseBlock);
        auto *allocatedThis = AllocateSuperThis(newTarget);
        // The base arm keeps its allocated this (the same result-tail
        // and BASE_CTOR_THIS pseudo-vreg contract as the other variants); the
        // derived arm forwards an undefined placeholder. The frame argc rides the
        // ARGC input; the user count it implies drives the codegen copy.
        ChunkVector<ValueVertex *> baseCallInputs(self->chunk_);
        baseCallInputs.push_back(superCtor);
        baseCallInputs.push_back(newTarget);
        baseCallInputs.push_back(allocatedThis);
        baseCallInputs.push_back(ActualArgc());
        auto *baseCall = self->NewVertex<CallBaseConstructorForwardAllArgsVertex>(
            compileInfoFacts_, currentBlock, baseCallInputs);
        UpdateCatchBlockData(baseCall);
        LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, baseCall);
        self->FinishBlockWithJump(currentBlock, fastBlock);

        EnterInternalBlock(derivedBlock);
        ChunkVector<ValueVertex *> derivedCallInputs(self->chunk_);
        derivedCallInputs.push_back(superCtor);
        derivedCallInputs.push_back(newTarget);
        derivedCallInputs.push_back(undefined);
        derivedCallInputs.push_back(ActualArgc());
        auto *derivedCall = self->NewVertex<CallDerivedConstructorForwardAllArgsVertex>(
            compileInfoFacts_, currentBlock, derivedCallInputs);
        UpdateCatchBlockData(derivedCall);
        LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, derivedCall);
        self->FinishBlockWithJump(derivedBlock, fastBlock);

        EnterInternalBlock(fastBlock);
        ValueVertex *fastResult = BuildPhi({baseCall, derivedCall}, self->AccIndex());
        self->FinishBlockWithJump(fastBlock, mergeBlock);

        EnterInternalBlock(slowBlock);
        slowBlock->SetDeferred(true);
        ValueVertex *slowResult = RuntimeCallWithLazyDeopt(
            {superCtor, newTarget, TaggedActualArgc()}, RTSTUB_ID(OptSuperCallForwardAllArgs));
        self->FinishBlockWithJump(slowBlock, mergeBlock);

        EnterInternalBlock(mergeBlock);
        return BuildPhi({fastResult, slowResult}, self->AccIndex());
    }

    void LowerSuperCallThisRange(const BytecodeInfo *bcInfo)
    {
        uint32_t inputSize = bcInfo->inputs.size();

        ValueVertex *thisFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *newTarget = LoadParam(NEW_TARGET_PARAM_INDEX);

        ValueVertex *result = BuildSuperCallWithFastPath(bcInfo, thisFunc, newTarget, inputSize);
        if (result != nullptr) {
            frameState.SetAcc(result);
        }
    }

    void LowerSuperCallArrowRange(const BytecodeInfo *bcInfo)
    {
        uint32_t argc = bcInfo->inputs.size();
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *newTarget = LoadParam(NEW_TARGET_PARAM_INDEX);
        ValueVertex *result = BuildSuperCallWithFastPath(bcInfo, func, newTarget, argc, true);
        if (result != nullptr) {
            frameState.SetAcc(result);
        }
    }

    void LowerSuperCallSpread(const BytecodeInfo *bcInfo)
    {
        ValueVertex *func = frameState.GetAcc();
        ValueVertex *newTarget = LoadParam(NEW_TARGET_PARAM_INDEX);

        frameState.SetAcc(BuildSuperCallSpreadWithFastPath(bcInfo, func, newTarget));
    }

    void LowerSuperCallForwardAllArgs(const BytecodeInfo *bcInfo)
    {
        ValueVertex *func = LoadRegister(bcInfo, 0);
        ValueVertex *newTarget = LoadParam(NEW_TARGET_PARAM_INDEX);
        if (!self->preproc_->GetCompilationUnit()->IsTopLevel()) {
            // OptSuperCallForwardAllArgs reads arguments from the physical frame, which belongs to the caller
            // rather than the inlinee. Pass the inlinee's actual arguments through an explicit array instead.
            uint32_t actualArgc = static_cast<uint32_t>(self->inlineActualArguments_.size());
            ValueVertex *taggedArgc = TaggedConstantFromInt32(static_cast<int>(actualArgc));
            ValueVertex *argsArray = RuntimeCallWithLazyDeopt({taggedArgc}, RTSTUB_ID(NewTaggedArray));
            for (uint32_t index = 0; index < actualArgc; ++index) {
                SetValueToTaggedArray(argsArray, index, self->inlineActualArguments_[index]);
            }
            RuntimeCallToAccWithLazyDeopt({func, newTarget, argsArray, taggedArgc}, RTSTUB_ID(OptSuperCall));
            return;
        }
        frameState.SetAcc(BuildSuperCallForwardAllArgsWithFastPath(bcInfo, func, newTarget));
    }

    void LowerNewObjApply(const BytecodeInfo *bcInfo)
    {
        ValueVertex *target = LoadRegister(bcInfo, 0);
        ValueVertex *args = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({target, args}, RTSTUB_ID(NewObjApply));
    }

    void LowerNewObjRange(const BytecodeInfo *bcInfo)
    {
        uint32_t inputSize = bcInfo->inputs.size();
        ASSERT(inputSize > 0);
        ChunkVector<ValueVertex *> args(self->chunk_);
        for (uint32_t idx = 0; idx < inputSize; idx++) {
            args.push_back(LoadRegister(bcInfo, idx));
        }
        uint32_t actualArgc = inputSize - 1U;
        ConstructorFeedback feedback = self->pgoContext_.ReadConstructorFeedback(bcInfo);
        std::optional<BuiltinConstructPlan> builtinPlan =
            TryCreateProfiledKnownBuiltinConstructPlan(feedback, actualArgc);
        if (builtinPlan.has_value()) {
            ValueVertex *result = BuildKnownBuiltinConstruct(args, builtinPlan.value());
            frameState.SetAcc(result);
            return;
        }
        if (self->IsLazyDeoptEnabled()) {
            auto plan = TryCreateProfiledKnownConstructPlan(feedback);
            if (plan.has_value()) {
                ValueVertex *result = BuildKnownNewObjRange(args, args.front(), plan.value(), feedback);
                if (result != nullptr) {
                    frameState.SetAcc(result);
                }
                return;
            }
            frameState.SetAcc(BuildDynamicNewObjRange(args, args.front()));
            return;
        }
        RuntimeCallToAccWithLazyDeopt(args, RTSTUB_ID(OptNewObjRange));
    }

    // -------- Category #9: Object/Array Creation --------

    // Builds the shared fast/slow allocation structure for constant and runtime
    // sizes: check configuration and bump capacity, bump-allocate on the
    // fast path or call the runtime allocator on the deferred slow path, then
    // merge both raw addresses in a Phi for the following initializer.
    ValueVertex* AllocateInYoung(ValueVertex* size, ValueVertex* hclass)
    {
        ASSERT(size->GetValueRepresentation() == ValueRepresentation::INT64);
        ValueVertex* taggedSize;
        if (auto* constant = size->TryCast<Int64ConstantVertex>()) {
            taggedSize = self->graph_->GetTaggedConstant(static_cast<uint64_t>(constant->GetValue())
                                                         | JSTaggedValue::TAG_INT);
        } else {
            taggedSize = self->NewVertex<I64ToTaggedIntVertex>(compileInfoFacts_, currentBlock, {size});
        }
        // Encode the full size before the capacity check, keeping both allocation
        // edges and the raw-storage initialization interval free of conversions.
        CompileInfoFacts* entryFacts = compileInfoFacts_;
        BB* fastBlock = self->NewBlock();
        BB* slowBlock = self->NewBlock();
        BB* doneBlock = self->NewBlock();
        slowBlock->SetDeferred(true);
        auto* canAllocate
            = self->NewVertex<CanAllocateInYoungVertex>(compileInfoFacts_, currentBlock, {size});
        self->FinishBlockWithBranch<BranchIfTrueVertex>(currentBlock, {canAllocate}, fastBlock, slowBlock);

        currentBlock = fastBlock;
        compileInfoFacts_ = entryFacts->Clone();
        auto* fastAllocation
            = self->NewVertex<AllocateInYoungVertex>(compileInfoFacts_, currentBlock, {size});
        self->FinishBlockWithJump(currentBlock, doneBlock);
        CompileInfoFacts* fastFacts = compileInfoFacts_;

        currentBlock = slowBlock;
        compileInfoFacts_ = entryFacts->Clone();
        // The HClass alone does not complete initialization: attach no catch or lazy-deopt state.
        auto* slowAllocation = self->NewVertex<CallRuntimeVertex>(
            compileInfoFacts_, currentBlock, {taggedSize, hclass}, RTSTUB_ID(AllocateInYoung));
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = doneBlock;
        compileInfoFacts_->Merge(*fastFacts);
        return self->NewPhiVertexWith(currentBlock, {fastAllocation, slowAllocation}, self->AccIndex());
    }

    // Allocates the bound this for a super call whose super constructor is a base
    // constructor, one branch past the BranchIfNewTargetHClassReady admission.
    ValueVertex *AllocateSuperThis(ValueVertex *newTarget)
    {
        // The admission just proved this slot holds a JSHClass describing JS_OBJECT
        // instances; the reload is one L1-hot tagged load.
        auto *hclass = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {newTarget}, static_cast<int32_t>(JSFunction::PROTO_OR_DYNCLASS_OFFSET));
        return AllocateJSObjectWithHClass(hclass);
    }

    // Allocates and initializes a JSObject from a runtime hclass: the shared
    // young-allocation pipeline with the interpreter's fill ladder inlined.
    // A live slack-tracking counter decodes the pre-finalization size, fills
    // the slack tail with the free-object hclass, and runs the counter
    // protocol — the ObjSizeTrackingStep decrement plus its deferred
    // FinishObjSizeTracking retirement; a settled hclass fills undefined.
    ValueVertex *AllocateJSObjectWithHClass(ValueVertex *hclass)
    {
        // Decode the size before any protocol step: FinishObjSizeTracking
        // shrinks the hclass size in place, and this allocation must reserve
        // the pre-finalization slack. The hclass pointer itself stays valid.
        auto *size = self->NewVertex<GetObjectSizeFromHClassVertex>(compileInfoFacts_, currentBlock, {hclass});
        // A live construction counter means slack tracking is still shaping this
        // hclass: the tracking arm fills the slack tail with the free-object
        // hclass and runs the counter protocol. The AOT speculative bit is not
        // filtered: AOT is disabled, so no live hclass carries it. Should AOT
        // ever return, the bit must rejoin this check — the ladder's AOT arm
        // fills hole, which neither fill below reproduces.
        auto *tracking = self->NewVertex<IsObjSizeTrackingInProgressVertex>(compileInfoFacts_, currentBlock,
                                                                            {hclass});

        BB *trackingBlock = self->NewBlock();
        BB *notTrackingBlock = self->NewBlock();
        BB *fillMergeBlock = self->NewBlock();
        CompileInfoFacts *entryFacts = compileInfoFacts_;
        self->FinishBlockWithBranch<BranchIfTrueVertex>(currentBlock, {tracking}, trackingBlock, notTrackingBlock);

        currentBlock = trackingBlock;
        compileInfoFacts_ = entryFacts->Clone();
        // The interpreter ladder's tracking fill: the free-object hclass keeps
        // the not-yet-stored slack walkable after the layout settles.
        const size_t globalConstantsOffset = JSThread::GlueData::GetGlobalConstOffset(false);
        constexpr size_t freeObjectClassOffset =
            static_cast<size_t>(ConstantIndex::FREE_OBJECT_WITH_NONE_FIELD_CLASS_INDEX) * JSTaggedValue::TaggedTypeSize();
        static_assert(freeObjectClassOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
        auto *globalConstants = self->NewVertex<LoadGlueTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {}, static_cast<int32_t>(globalConstantsOffset));
        auto *freeObjectFill = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {globalConstants}, static_cast<int32_t>(freeObjectClassOffset));
        // The counter protocol runs unconditionally here: CMC GC — the one
        // mode whose generated stubs skip it — is not enabled, and the
        // interpreter's runtime factory path steps the counter under every
        // collector anyway.
        self->NewVertex<ObjSizeTrackingStepVertex>(compileInfoFacts_, currentBlock, {hclass});
        self->FinishBlockWithJump(currentBlock, fillMergeBlock);
        CompileInfoFacts *trackingFacts = compileInfoFacts_;

        currentBlock = notTrackingBlock;
        compileInfoFacts_ = entryFacts->Clone();
        auto *undefinedFill = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_UNDEFINED);
        self->FinishBlockWithJump(currentBlock, fillMergeBlock);
        CompileInfoFacts *notTrackingFacts = compileInfoFacts_;

        currentBlock = fillMergeBlock;
        compileInfoFacts_ = trackingFacts->Clone();
        compileInfoFacts_->Merge(*notTrackingFacts);
        auto *fill = self->NewPhiVertexWith(currentBlock, {freeObjectFill, undefinedFill}, self->AccIndex());
        auto *allocation = AllocateInYoung(size, hclass);
        return self->NewVertex<InitializeEmptyObjectWithSizeVertex>(
            compileInfoFacts_, currentBlock, {allocation, hclass, size, fill});
    }

    ValueVertex *BuildEmptyObject()
    {
        uint32_t objectSize = 0;
        ValueVertex* hclass = nullptr;
        {
            auto *broker = self->pgoContext_.GetBroker();
            ArkSteedHClassRef hclassRef;
            if (broker->TryGetEmptyObjectLayout(&hclassRef, &objectSize)) {
                hclass = GetHeapConstant(hclassRef);
            }
        }
        if (hclass == nullptr) {
            auto* result = RuntimeCallWithLazyDeopt({}, RTSTUB_ID(CreateEmptyObject));
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::OTHER_JS_RECEIVER);
            return result;
        }
        ValueVertex* size = self->graph_->GetInt64Constant(static_cast<int64_t>(objectSize));
        auto* allocation = AllocateInYoung(size, hclass);
        auto* object = self->NewVertex<InitializeEmptyObjectVertex>(
            compileInfoFacts_, currentBlock, {allocation, hclass, size}, objectSize);
        compileInfoFacts_->EnsureType(object, NodeInfo::NodeType::OTHER_JS_RECEIVER);
        return object;
    }

    void LowerCreateEmptyObject()
    {
        frameState.SetAcc(BuildEmptyObject());
    }

    void ApplyArrayCreationHClass(ValueVertex *array, uint32_t slotId)
    {
        auto *broker = self->pgoContext_.GetBroker();
        ArkSteedHClassRef hclassRef;
        if (!broker->TryGetArrayCreationHClass(slotId, &hclassRef)) {
            return;
        }
        JSHClass *hclass = nullptr;
        ValueVertex *constant = GetHeapConstant(hclassRef);
        if (!TryResolveHClassRef(hclassRef, &hclass) || !hclass->IsJSArray() || constant == nullptr) {
            return;
        }
        self->NewVertex<TransitionHClassWithBarrierVertex>(compileInfoFacts_, currentBlock, {array, constant});
        compileInfoFacts_->RecordHClass(array, hclassRef, false);
    }

    void LowerCreateEmptyArray(const BytecodeInfo *bcInfo)
    {
        uint32_t objectSize = 0;
        ValueVertex* globalEnv = nullptr;
        {
            auto *broker = self->pgoContext_.GetBroker();
            ArkSteedObjectRef envRef;
            if (broker->TryGetEmptyArrayLayout(&envRef, &objectSize)) {
                globalEnv = GetHeapConstant(envRef);
            }
        }
        ValueVertex* array;
        if (globalEnv == nullptr) {
            array = CommonStubCallToAccWithLazyDeopt({GlobalEnv()}, CommonStubID::CreateEmptyArray);
        } else {
            constexpr int32_t arrayFunctionOffset
                = GlobalEnv::HEADER_SIZE + GlobalEnv::ARRAY_FUNCTION_INDEX * JSTaggedValue::TaggedTypeSize();
            auto* arrayFunction = self->NewVertex<LoadTaggedFieldVertex>(
                compileInfoFacts_, currentBlock, {globalEnv}, arrayFunctionOffset);
            auto* hclass = self->NewVertex<LoadTaggedFieldVertex>(
                compileInfoFacts_, currentBlock, {arrayFunction}, JSFunction::PROTO_OR_DYNCLASS_OFFSET);
            ValueVertex* size = self->graph_->GetInt64Constant(static_cast<int64_t>(objectSize));
            auto* allocation = AllocateInYoung(size, hclass);
            array = self->NewVertex<InitializeEmptyArrayVertex>(
                compileInfoFacts_, currentBlock, {allocation, globalEnv, hclass}, objectSize);
        }
        frameState.SetAcc(array);
        compileInfoFacts_->EnsureType(array, NodeInfo::NodeType::JS_ARRAY);
        ApplyArrayCreationHClass(array, static_cast<uint32_t>(bcInfo->slotId.GetId()));
        frameState.SetAcc(array);
    }

    void LowerCreateObjectWithBuffer(const BytecodeInfo *bcInfo)
    {
        uint16_t cpIdx = GetConstDataId<uint16_t>(bcInfo, 0);
        ValueVertex* literal = nullptr;
        CreateObjectWithBufferInfo info;
        ArkSteedHeapBroker* broker = self->pgoContext_.GetBroker();
        // These GC modes require the complete creation stub, including its initialization barriers.
        if (!g_isEnableCMCGC && !G_USE_CMS_GC && broker != nullptr) {
            ArkSteedObjectRef literalRef;
            if (broker->TryGetObjectLiteralFromConstantPool(cpIdx, self->chunk_, &literalRef, &info)) {
                literal = GetHeapConstant(literalRef);
            }
        }
        if (literal == nullptr) {
            ValueVertex* index = self->graph_->GetInt32Constant(cpIdx);
            ValueVertex* obj = ObjectFromConstPool(index);
            ValueVertex* lexEnv = LoadRegister(bcInfo, 1);
            ValueVertex* object = CommonStubCallToAccWithLazyDeopt(
                {obj, lexEnv}, CommonStubID::CreateObjectHavingMethod, SideEffectKind::SAFE_CALL);
            compileInfoFacts_->EnsureType(object, NodeInfo::NodeType::OTHER_JS_RECEIVER);
            return;
        }

        auto* hclass = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {literal}, TaggedObject::HCLASS_OFFSET);
        ValueVertex* size = self->graph_->GetInt64Constant(static_cast<int64_t>(info.objectSize));
        auto* allocation = AllocateInYoung(size, hclass);
        auto* object = self->NewVertex<InitializeObjectWithBufferVertex>(
            compileInfoFacts_, currentBlock, {allocation, literal, hclass}, info);
        frameState.SetAcc(object);
        compileInfoFacts_->EnsureType(object, NodeInfo::NodeType::OTHER_JS_RECEIVER);
    }

    void LowerCreateObjectWithExcludedKeys(const BytecodeInfo *bcInfo)
    {
        uint32_t inputSize = bcInfo->inputs.size();
        ChunkVector<ValueVertex *> args(self->chunk_);
        for (uint32_t idx = 0; idx < inputSize; idx++) {
            args.push_back(LoadRegister(bcInfo, idx));
        }
        RuntimeCallToAccWithLazyDeopt(args, RTSTUB_ID(OptCreateObjectWithExcludedKeys));
    }

    void LowerCreateArrayWithBuffer(const BytecodeInfo *bcInfo)
    {
        uint16_t cpIdx = GetConstDataId<uint16_t>(bcInfo, 0);
        uint32_t rawSlotId = GetICSlotId<uint32_t>(bcInfo, 1);
        uint32_t objectSize = 0;
        ValueVertex* literal = nullptr;
        ArkSteedHeapBroker* broker = self->pgoContext_.GetBroker();
        // These GC modes require the complete creation stub, including its initialization barriers.
        if (!g_isEnableCMCGC && !G_USE_CMS_GC && broker != nullptr) {
            ArkSteedObjectRef literalRef;
            if (broker->TryGetArrayLiteralFromConstantPool(cpIdx, &literalRef, &objectSize)) {
                literal = GetHeapConstant(literalRef);
            }
        }
        ValueVertex* array;
        if (literal == nullptr) {
            ValueVertex* index = self->graph_->GetInt32Constant(cpIdx);
            ValueVertex* jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
            ValueVertex* slotId = self->graph_->GetInt32Constant(static_cast<int32_t>(rawSlotId));
            array = CommonStubCallToAccWithLazyDeopt({index, jsFunc, slotId, GlobalEnv()},
                                                     CommonStubID::CreateArrayWithBuffer);
        } else {
            auto* hclass = self->NewVertex<LoadTaggedFieldVertex>(
                compileInfoFacts_, currentBlock, {literal}, TaggedObject::HCLASS_OFFSET);
            ValueVertex* size = self->graph_->GetInt64Constant(static_cast<int64_t>(objectSize));
            auto* allocation = AllocateInYoung(size, hclass);
            array = self->NewVertex<InitializeArrayWithBufferVertex>(
                compileInfoFacts_, currentBlock, {allocation, literal, hclass}, objectSize);
            frameState.SetAcc(array);
            compileInfoFacts_->EnsureType(array, NodeInfo::NodeType::JS_ARRAY);
        }

        // Creation feedback can widen without migrating the literal's numeric backing store.
        // Preserve the actual HClass on both paths until element migration is supported here.
        if (self->preproc_->GetEnv()->GetJSOptions().IsEnableMutantArray()) {
            return;
        }

        ArkSteedHClassRef creatorHClassRef;
        if (!broker->TryGetArrayCreationHClass(rawSlotId, &creatorHClassRef)) {
            return;
        }
        JSHClass *creatorHClass = nullptr;
        ValueVertex *creatorHClassConstant = GetHeapConstant(creatorHClassRef);
        if (!TryResolveHClassRef(creatorHClassRef, &creatorHClass) || creatorHClass == nullptr ||
            !creatorHClass->IsJSArray() || creatorHClassConstant == nullptr) {
            return;
        }
        self->NewVertex<TransitionHClassWithBarrierVertex>(
            compileInfoFacts_, currentBlock, {array, creatorHClassConstant});
        compileInfoFacts_->RecordHClass(array, creatorHClassRef, false);
    }

    void LowerCreateRegExpWithLiteral(const BytecodeInfo *bcInfo)
    {
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *pattern = StringFromConstPool(stringId);
        ValueVertex *flags = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));

        RuntimeCallToAccWithLazyDeopt({pattern, flags}, RTSTUB_ID(CreateRegExpWithLiteral));
    }

    void LowerCreateIterResultObj(const BytecodeInfo *bcInfo)
    {
        ValueVertex *value = LoadRegister(bcInfo, 0);
        ValueVertex *done = LoadRegister(bcInfo, 1);
        RuntimeCallToAccWithLazyDeopt({value, done}, RTSTUB_ID(CreateIterResultObj));
    }

    // -------- Category #10: Class/Function/Field Definition --------

    void LowerDefineMethod(const BytecodeInfo *bcInfo)
    {
        ValueVertex *taggedMethodId = TaggedConstantFromInt32(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *length = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));
        ValueVertex *env = LoadRegister(bcInfo, 2);  // 2: env register index
        ValueVertex *homeObject = frameState.GetAcc();
        ValueVertex *module = ModuleFromFunction();
        ValueVertex *method = MethodFromConstPool(taggedMethodId);

#if ECMASCRIPT_ENABLE_IC
        // 3 : slotId operand index
        ValueVertex *slotId = TaggedConstantFromInt32(GetICSlotId<int>(bcInfo, 3));
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);

        RuntimeCallToAccWithLazyDeopt({method, homeObject, length, env, module, slotId, jsFunc},
                                      RTSTUB_ID(DefineMethod));
#else
        RuntimeCallToAcc({method, homeObject, length, env, module}, RTSTUB_ID(DefineMethod));
#endif
    }

    void LowerDefineFunc(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        uint32_t rawSlotId = GetICSlotId<uint32_t>(bcInfo, 0);
        ValueVertex *slotId = self->graph_->GetInt32Constant(static_cast<int32_t>(rawSlotId));
        uint16_t methodConstPoolIndex = GetConstDataId<uint16_t>(bcInfo, 1);
        ValueVertex *methodId = self->graph_->GetInt32Constant(methodConstPoolIndex);
        // 2: length operand index
        ValueVertex *length = self->graph_->GetInt32Constant(GetImmediate<int>(bcInfo, 2));
        // 3: lexicalEnv register index
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 3);

        CallCommonStubVertex *closure = nullptr;
        auto *broker = self->pgoContext_.GetBroker();
        ArkSteedHeapBroker::DefineFuncInfo info;
        if (broker != nullptr && self->preproc_->GetCompilationUnit()->IsTopLevel() &&
            broker->TryGetDefineFuncInfo(methodConstPoolIndex, rawSlotId, &info)) {
            ValueVertex *method = GetHeapConstant(info.method);
            ValueVertex *hclass = GetHeapConstant(info.hclass);
            if (method != nullptr && hclass != nullptr) {
                CommonStubID target;
                switch (info.kind) {
                    case FunctionKind::NORMAL_FUNCTION:
                        target = CommonStubID::DefineNormalFuncForJit;
                        break;
                    case FunctionKind::ARROW_FUNCTION:
                        target = CommonStubID::DefineArrowFuncForJit;
                        break;
                    case FunctionKind::BASE_CONSTRUCTOR:
                        target = CommonStubID::DefineBaseConstructorForJit;
                        break;
                    default:
                        UNREACHABLE();
                }
                closure = CommonStubCallToAccWithLazyDeopt(
                    {jsFunc, hclass, method, length, lexicalEnv, slotId}, target);
            }
        }
        if (closure == nullptr) {
            closure = CommonStubCallToAccWithLazyDeopt(
                {jsFunc, methodId, length, lexicalEnv, slotId, GlobalEnv()}, CommonStubID::Definefunc);
        }
        compileInfoFacts_->EnsureType(closure, NodeInfo::NodeType::JS_FUNCTION);
        self->localClosureInfos_.emplace(
            closure, self->chunk_->New<LocalClosureInfo>(methodConstPoolIndex));
    }

    void LowerDefineClassWithBuffer(const BytecodeInfo *bcInfo)
    {
        ValueVertex *methodId = TaggedConstantFromInt32(GetConstDataId<int>(bcInfo, 0));
        ValueVertex *literalId = TaggedConstantFromInt32(GetConstDataId<int>(bcInfo, 1));
        ValueVertex *length = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 2));
        ValueVertex *proto = LoadRegister(bcInfo, 3);       // 3: proto register index
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 4);  // 4: lexicalEnv register index
        ValueVertex *sharedConstPool = SharedConstPool();
        ValueVertex *module = ModuleFromFunction();

#if ECMASCRIPT_ENABLE_IC
        ValueVertex *slotId = TaggedConstantFromInt32(GetICSlotId<int>(bcInfo, 5));  // 5 : Slot ID index
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);

        RuntimeCallToAccWithLazyDeopt(
            {proto, lexicalEnv, sharedConstPool, methodId, literalId, module, length, slotId, jsFunc},
            RTSTUB_ID(CreateClassWithBuffer));
#else
        RuntimeCallToAcc({proto, lexicalEnv, sharedConstPool, methodId, literalId, module, length},
                         RTSTUB_ID(CreateClassWithBuffer));
#endif
    }

    void LowerDefineGetterSetterByValue(const BytecodeInfo *bcInfo)
    {
        ValueVertex *obj = LoadRegister(bcInfo, 0);
        ValueVertex *prop = LoadRegister(bcInfo, 1);
        ValueVertex *getter = LoadRegister(bcInfo, 2);  // 2: getter register index
        ValueVertex *setter = LoadRegister(bcInfo, 3);  // 3: setter register index
        ValueVertex *acc = frameState.GetAcc();
        ValueVertex *undefinedValue = self->undefinedValue_;
        ValueVertex *taggedOne = TaggedConstantFromInt32(1);

        RuntimeCallToAccWithLazyDeopt({obj, prop, getter, setter, acc, undefinedValue, taggedOne},
                                      RTSTUB_ID(DefineGetterSetterByValue));
    }

    void LowerDefinePropertyByName(const BytecodeInfo *bcInfo, uint32_t bcIndex)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 2);  // 2: obj register index
        uint16_t constDataId = GetConstDataId(bcInfo, 1);
        ValueVertex *value = frameState.GetAcc();

        NamedStoreAccessSet access;
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        if (factory.TryBuildNamedStoreAccessInfo(0, &access) && access.caseCount > 0) {
            for (uint32_t i = 0; i < access.caseCount; ++i) {
                ASSERT(access.cases[i].kind == AccessKind::TRANSITION);
                ASSERT(!access.cases[i].isSharedStore);
            }
            if (TryLowerNamedStoreAccessSet(bcIndex, access, receiver, value, PropertyKeyForConstDataId(constDataId))) {
                return;
            }
        }
        ValueVertex *stringId = self->graph_->GetInt32Constant(static_cast<int>(constDataId));
        ValueVertex *prop = StringFromConstPool(stringId);
        CommonStubCallWithLazyDeopt({receiver, prop, value, GlobalEnv()}, CommonStubID::DefineField);
    }

    // Note: Legacy bytecode only. Zero production by current ArkTS frontend (es2abc).
    void LowerDefineFieldByName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *stringId = self->graph_->GetInt32Constant(GetConstDataId<int>(bcInfo, 1));
        ValueVertex *prop = StringFromConstPool(stringId);
        ValueVertex *obj = LoadRegister(bcInfo, 2);  // 2: obj register index
        ValueVertex *value = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({obj, prop, value, GlobalEnv()}, CommonStubID::DefineField);
    }

    void LowerDefineFieldByValue(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 1);
        ValueVertex *propKey = LoadRegister(bcInfo, 0);
        ValueVertex *acc = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, propKey, acc, GlobalEnv()}, CommonStubID::DefineField);
    }

    void LowerDefineFieldByIndex(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 1);
        ValueVertex *propKey = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        ValueVertex *acc = frameState.GetAcc();
        CommonStubCallWithLazyDeopt({receiver, propKey, acc, GlobalEnv()}, CommonStubID::DefineField);
    }

    void LowerCreatePrivateProperty(const BytecodeInfo *bcInfo)
    {
        ValueVertex *count = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        ValueVertex *literalId = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 2);  // 2: lexicalEnv register index
        ValueVertex *constpool = SharedConstPool();
        ValueVertex *module = ModuleFromFunction();

        RuntimeCallWithLazyDeopt({lexicalEnv, count, constpool, literalId, module}, RTSTUB_ID(CreatePrivateProperty));
    }

    void LowerDefinePrivateProperty(const BytecodeInfo *bcInfo)
    {
        ValueVertex *levelIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        ValueVertex *slotIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));
        ValueVertex *obj = LoadRegister(bcInfo, 2);         // 2: obj register index
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 3);  // 3: lexicalEnv register index
        ValueVertex *value = frameState.GetAcc();
        RuntimeCallWithLazyDeopt({lexicalEnv, levelIndex, slotIndex, obj, value}, RTSTUB_ID(DefinePrivateProperty));
    }

    // -------- Category #11: Iterators --------

    void LowerGetIterator()
    {
        ValueVertex *obj = frameState.GetAcc();
        CommonStubCallToAccWithLazyDeopt({obj, GlobalEnv()}, CommonStubID::GetIterator);
    }

    void LowerGetPropIterator()
    {
        ValueVertex *object = frameState.GetAcc();
        CommonStubCallToAccWithLazyDeopt({object, GlobalEnv()}, CommonStubID::Getpropiterator);
    }

    void LowerCloseIterator(const BytecodeInfo *bcInfo)
    {
        ValueVertex *iterator = LoadRegister(bcInfo, 0);
        RuntimeCallToAccWithLazyDeopt({iterator}, RTSTUB_ID(CloseIterator));
    }

    void LowerGetNextPropName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *iterator = LoadRegister(bcInfo, 0);
        RuntimeCallToAccWithLazyDeopt({iterator}, RTSTUB_ID(GetNextPropNameSlowpath));
    }

    // -------- Category #12: Lexical Environment --------

    int32_t GetLexicalEnvSlotOffset(uint16_t slot) const
    {
        return static_cast<int32_t>(TaggedArray::DATA_OFFSET +
                                    (LexicalEnv::RESERVED_ENV_LENGTH + slot) * JSTaggedValue::TaggedTypeSize());
    }

    int32_t GetLexicalEnvParentOffset() const
    {
        return static_cast<int32_t>(TaggedArray::DATA_OFFSET +
                                    LexicalEnv::PARENT_ENV_INDEX * JSTaggedValue::TaggedTypeSize());
    }

    ValueVertex *BuildEnvSlotLoad(ValueVertex *env, int32_t offset)
    {
        ASSERT(env != nullptr);
        bool isConstantField = IsEnvConstantFieldOffset(offset);
        ValueVertex *cached = nullptr;
        if (isConstantField) {
            cached = compileInfoFacts_->LookupEnvConstant(env, offset);
        } else {
            cached = compileInfoFacts_->LookupEnvSlot(env, offset);
        }
        if (cached != nullptr) {
            return cached;
        }

        ValueVertex *value = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {env}, offset);
        if (isConstantField) {
            compileInfoFacts_->RecordEnvConstant(env, offset, value);
        } else {
            compileInfoFacts_->RecordEnvSlot(env, offset, value);
        }
        return value;
    }

    ValueVertex *BuildLexicalEnvAtLevel(ValueVertex *baseEnv, uint16_t level)
    {
        ValueVertex *env = baseEnv;
        for (uint16_t i = 0; i < level; ++i) {
            env = BuildEnvSlotLoad(env, GetLexicalEnvParentOffset());
        }
        return env;
    }

    void LowerNewLexicalEnv(const BytecodeInfo *bcInfo)
    {
        ValueVertex *parent = LoadRegister(bcInfo, 1);
        ValueVertex *numVars = self->graph_->GetInt32Constant(GetImmediate<int>(bcInfo, 0));
        ValueVertex *newEnv = CommonStubCallToAccWithLazyDeopt(
            {parent, numVars}, CommonStubID::NewLexicalEnv, SideEffectKind::SAFE_CALL);
        frameState.SetLexicalEnv(newEnv);
        compileInfoFacts_->RecordEnvConstant(newEnv, GetLexicalEnvParentOffset(), parent);
    }

    void LowerNewLexicalEnvWithName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *level = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        ValueVertex *slotId = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));
        ValueVertex *parent = LoadRegister(bcInfo, 2);  // 2: env register index
        ValueVertex *newEnv = RuntimeCallToAccWithLazyDeopt(
            {level, slotId, parent, jsFunc}, RTSTUB_ID(OptNewLexicalEnvWithName), SideEffectKind::SAFE_CALL);
        frameState.SetLexicalEnv(newEnv);
        compileInfoFacts_->RecordEnvConstant(newEnv, GetLexicalEnvParentOffset(), parent);
    }

    void LowerPopLexicalEnv(const BytecodeInfo *bcInfo)
    {
        ValueVertex *currentEnv = LoadRegister(bcInfo, 0);
        ValueVertex *parentEnv = BuildEnvSlotLoad(currentEnv, GetLexicalEnvParentOffset());

        // POPLEXENV only updates the lexical env; it must not overwrite the accumulator.
        frameState.SetLexicalEnv(parentEnv);
        compileInfoFacts_->ClearEnvSlotsFor(currentEnv);
    }

    void LowerLdLexVar(const BytecodeInfo *bcInfo)
    {
        uint16_t level = GetImmediate<uint16_t>(bcInfo, 0);
        uint16_t slot = GetImmediate<uint16_t>(bcInfo, 1);
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 2);  // 2: lexicalEnv register index
        ValueVertex *targetEnv = BuildLexicalEnvAtLevel(lexicalEnv, level);
        frameState.SetAcc(BuildEnvSlotLoad(targetEnv, GetLexicalEnvSlotOffset(slot)));
    }

    void LowerStLexVar(const BytecodeInfo *bcInfo)
    {
        uint16_t level = GetImmediate<uint16_t>(bcInfo, 0);
        uint16_t slot = GetImmediate<uint16_t>(bcInfo, 1);
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 2);  // 2: lexicalEnv register index
        ValueVertex *value = frameState.GetAcc();
        ASSERT(value != nullptr);
        ValueVertex *targetEnv = BuildLexicalEnvAtLevel(lexicalEnv, level);
        int32_t offset = GetLexicalEnvSlotOffset(slot);
        self->NewVertex<StoreEnvSlotVertex>(compileInfoFacts_, currentBlock, {targetEnv, value}, offset);
        if (ClassifyDirectWriteBarrierValueKind(value) != ArkSteedWriteBarrierValueKind::NonHeap) {
            self->NewVertex<SetValueWithBarrierVertex>(compileInfoFacts_, currentBlock, {targetEnv, value},
                                                       offset);
        }
        compileInfoFacts_->RecordEnvSlot(targetEnv, offset, value);
    }

    // -------- Category #13: Modules --------

    void LowerLdExternalModuleVar(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        int32_t index = GetImmediate<int32_t>(bcInfo, 0);
        if (TryBuildLoadExternalModuleVar(jsFunc, index)) {
            return;
        }
        ValueVertex *taggedIndex = TaggedConstantFromInt32(index);
        RuntimeCallToAccWithLazyDeopt({taggedIndex, jsFunc}, RTSTUB_ID(LdExternalModuleVarByIndexOnJSFunc));
    }

    void LowerLdLazyExternalModuleVar(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        int32_t index = GetImmediate<int32_t>(bcInfo, 0);
        ValueVertex *taggedIndex = TaggedConstantFromInt32(index);
        RuntimeCallToAccWithLazyDeopt({taggedIndex, jsFunc}, RTSTUB_ID(LdLazyExternalModuleVarByIndex));
    }

    void LowerGetModuleNamespace(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *index = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        RuntimeCallToAccWithLazyDeopt({index, jsFunc}, RTSTUB_ID(GetModuleNamespaceByIndexOnJSFunc));
    }

    void LowerLdLocalModuleVar(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        int32_t index = GetImmediate<int32_t>(bcInfo, 0);
        if (TryBuildLoadLocalModuleVar(jsFunc, index)) {
            return;
        }
        ValueVertex *taggedIndex = TaggedConstantFromInt32(index);
        RuntimeCallToAccWithLazyDeopt({taggedIndex, jsFunc}, RTSTUB_ID(LdLocalModuleVarByIndexOnJSFunc));
    }

    void LowerStModuleVar(const BytecodeInfo *bcInfo)
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *index = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        ValueVertex *value = frameState.GetAcc();
        RuntimeCallWithLazyDeopt({index, value, jsFunc}, RTSTUB_ID(StModuleVarByIndexOnJSFunc));
    }

    void LowerDynamicImport()
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *specifier = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({specifier, jsFunc}, RTSTUB_ID(DynamicImport));
    }

    void LowerLdPatchVar(const BytecodeInfo *bcInfo)
    {
        ValueVertex *index = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        RuntimeCallToAccWithLazyDeopt({index}, RTSTUB_ID(LdPatchVar));
    }

    void LowerStPatchVar(const BytecodeInfo *bcInfo)
    {
        ValueVertex *index = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        ValueVertex *value = frameState.GetAcc();
        RuntimeCallWithLazyDeopt({index, value}, RTSTUB_ID(StPatchVar));
    }

    // -------- Category #14: Miscellaneous --------

    enum class TypeOfKind : uint8_t {
        UNDEFINED,
        OBJECT,
        NUMBER,
        BOOLEAN,
        STRING,
        SYMBOL,
        FUNCTION,
        BIGINT,
        NATIVE_MODULE_FAILURE_INFO,
        UNKNOWN,
    };

    static TypeOfKind TypeOfKindFromObjectType(JSType type, bool callable)
    {
        if (type >= JSType::STRING_FIRST && type <= JSType::STRING_LAST) {
            return TypeOfKind::STRING;
        }
        if (type == JSType::SYMBOL) {
            return TypeOfKind::SYMBOL;
        }
        if (callable) {
            return TypeOfKind::FUNCTION;
        }
        if (type == JSType::BIGINT) {
            return TypeOfKind::BIGINT;
        }
        if (type == JSType::NATIVE_MODULE_FAILURE_INFO) {
            return TypeOfKind::NATIVE_MODULE_FAILURE_INFO;
        }
        return TypeOfKind::OBJECT;
    }

    static TypeOfKind TypeOfKindFromHClass(const JSHClass *hclass)
    {
        return hclass == nullptr ? TypeOfKind::UNKNOWN
                                 : TypeOfKindFromObjectType(hclass->GetObjectType(), hclass->IsCallable());
    }

    static TypeOfKind TypeOfKindFromConstant(JSTaggedValue value)
    {
        if (value.IsUndefined()) {
            return TypeOfKind::UNDEFINED;
        }
        if (value.IsNull()) {
            return TypeOfKind::OBJECT;
        }
        if (value.IsInt() || value.IsDouble()) {
            return TypeOfKind::NUMBER;
        }
        if (value.IsTrue() || value.IsFalse()) {
            return TypeOfKind::BOOLEAN;
        }
        if (value.IsHole()) {
            return TypeOfKind::UNKNOWN;
        }
        // Managed constants use HeapConstantVertex, not embedded raw addresses.
        ASSERT(!value.IsHeapObject());
        return TypeOfKind::UNKNOWN;
    }

    static TypeOfKind TypeOfKindFromKnownType(NodeInfo::NodeType knownType)
    {
        if (NodeInfo::IsEmptyNodeType(knownType) || knownType == NodeInfo::NodeType::UNKNOWN) {
            return TypeOfKind::UNKNOWN;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::UNDEFINED)) {
            return TypeOfKind::UNDEFINED;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::NULL_TYPE)) {
            return TypeOfKind::OBJECT;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::NUMBER)) {
            return TypeOfKind::NUMBER;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::BOOLEAN)) {
            return TypeOfKind::BOOLEAN;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::STRING)) {
            return TypeOfKind::STRING;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::SYMBOL)) {
            return TypeOfKind::SYMBOL;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::JS_FUNCTION)) {
            return TypeOfKind::FUNCTION;
        }
        if (NodeInfo::NodeTypeIs(knownType, NodeInfo::NodeType::BIGINT)) {
            return TypeOfKind::BIGINT;
        }
        if (NodeInfo::NodeTypeIs(
                knownType, NodeInfo::UnionNodeType(NodeInfo::NodeType::JS_ARRAY, NodeInfo::NodeType::JS_TYPED_ARRAY))) {
            return TypeOfKind::OBJECT;
        }
        return TypeOfKind::UNKNOWN;
    }

    TypeOfKind TypeOfKindFromPossibleHClasses(ValueVertex *value) const
    {
        std::optional<NodeInfo::PossibleHClasses> hclasses = compileInfoFacts_->TryGetPossibleHClasses(value);
        if (!hclasses.has_value() || hclasses->empty()) {
            return TypeOfKind::UNKNOWN;
        }
        auto *broker = self->pgoContext_.GetBroker();
        auto classify = [broker](ArkSteedHClassRef ref) {
            TypeOfKind result = TypeOfKind::UNKNOWN;
            broker->TryReadRef(ref, [&result](JSTaggedValue value) {
                result = TypeOfKindFromHClass(JSHClass::Cast(value.GetTaggedObject()));
                return true;
            });
            return result;
        };
        TypeOfKind kind = classify(hclasses->front());
        bool allAgree = std::all_of(hclasses->begin(), hclasses->end(), [&](ArkSteedHClassRef ref) {
            return classify(ref) == kind;
        });
        return allAgree ? kind : TypeOfKind::UNKNOWN;
    }

    TypeOfKind ClassifyTypeOf(ValueVertex *value) const
    {
        if (auto *constant = value->TryCast<TaggedConstantVertex>()) {
            return TypeOfKindFromConstant(JSTaggedValue(constant->GetValue()));
        }
        if (std::optional<ArkSteedHeapRef> constantRef = TryGetConstantHeapRef(value)) {
            ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
            if (broker != nullptr) {
                JSType type;
                bool callable = false;
                if (broker->TryGetObjectType(*constantRef, &type, &callable)) {
                        return TypeOfKindFromObjectType(type, callable);
                }
            }
        }
        TypeOfKind kind = TypeOfKindFromKnownType(compileInfoFacts_->GetKnownType(value));
        if (kind != TypeOfKind::UNKNOWN) {
            return kind;
        }
        return TypeOfKindFromPossibleHClasses(value);
    }

    ValueVertex *StringFromGlobalConstant(ConstantIndex index)
    {
        ValueVertex *constant = nullptr;
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker != nullptr) {
            ArkSteedNameRef stringRef;
            if (broker->TryGetGlobalConstantRef(index, &stringRef)) {
                constant = GetHeapConstant(stringRef);
            }
        }
        ASSERT(constant != nullptr);
        return constant;
    }

    static ConstantIndex StringIndexOfTypeOfKind(TypeOfKind kind)
    {
        switch (kind) {
            case TypeOfKind::UNDEFINED:
                return ConstantIndex::UNDEFINED_STRING_INDEX;
            case TypeOfKind::OBJECT:
                return ConstantIndex::OBJECT_STRING_INDEX;
            case TypeOfKind::NUMBER:
                return ConstantIndex::NUMBER_STRING_INDEX;
            case TypeOfKind::BOOLEAN:
                return ConstantIndex::BOOLEAN_STRING_INDEX;
            case TypeOfKind::STRING:
                return ConstantIndex::STRING_STRING_INDEX;
            case TypeOfKind::SYMBOL:
                return ConstantIndex::SYMBOL_STRING_INDEX;
            case TypeOfKind::FUNCTION:
                return ConstantIndex::FUNCTION_STRING_INDEX;
            case TypeOfKind::BIGINT:
                return ConstantIndex::BIGINT_STRING_INDEX;
            case TypeOfKind::NATIVE_MODULE_FAILURE_INFO:
                return ConstantIndex::NATIVE_MODULE_FAILURE_INFO_STRING_INDEX;
            case TypeOfKind::UNKNOWN:
                break;
        }
        UNREACHABLE();
    }

    void LowerTypeOf()
    {
        ValueVertex *obj = frameState.GetAcc();
        TypeOfKind kind = ClassifyTypeOf(obj);
        if (kind == TypeOfKind::UNKNOWN) {
            CommonStubCallToAccWithLazyDeopt({obj}, CommonStubID::TypeOf, SideEffectKind::SAFE_CALL);
            return;
        }
        frameState.SetAcc(StringFromGlobalConstant(StringIndexOfTypeOfKind(kind)));
    }

    void LowerGetUnmappedArgs()
    {
        ValueVertex *numArgs = ActualArgc();
        if (!self->preproc_->GetCompilationUnit()->IsTopLevel()) {
            // Inlined frames keep their actual arguments in the caller-materialized argv
            // array; the IR-native allocation below reads this frame's own argument slots,
            // which does not apply there. Keep the stub path for them.
            ValueVertex *argv = self->graph_->GetIntPtrConstant(0);
            ValueVertex *argvTaggedArray = BuildInlineActualArgumentsArray();
            CommonStubCallToAccWithLazyDeopt({argv, numArgs, argvTaggedArray, GlobalEnv()},
                                             CommonStubID::GetUnmappedArgs);
            return;
        }
        ValueVertex *globalEnv = GlobalEnv();

        uint32_t argumentsObjectSize = self->pgoContext_.GetBroker()->GetArgumentsObjectSize();

        constexpr uint64_t slotSize = JSTaggedValue::TaggedTypeSize();
        constexpr uint64_t mandatoryArgc = NUM_MANDATORY_JSFUNC_ARGS;
        static_assert(slotSize == (1U << TAGGED_TYPE_SIZE_LOG));

        const size_t globalConstantsOffset = JSThread::GlueData::GetGlobalConstOffset(false);
        constexpr size_t elementsClassOffset =
            static_cast<size_t>(ConstantIndex::TAGGED_ARRAY_CLASS_INDEX) * slotSize;
        constexpr size_t argumentsClassOffset =
            GlobalEnv::HEADER_SIZE + static_cast<size_t>(GlobalEnv::ARGUMENTS_CLASS) * slotSize;
        ASSERT(globalConstantsOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
        static_assert(elementsClassOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
        static_assert(argumentsClassOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));

        ValueVertex *userArgCount = self->NewVertex<I64SubVertex>(
            compileInfoFacts_, currentBlock,
            {numArgs, self->graph_->GetInt64Constant(static_cast<int64_t>(mandatoryArgc))});

        BB *loopHeader = self->NewBlock();
        BB *loopBody = self->NewBlock();
        BB *loopExit = self->NewBlock();
        loopHeader->SetIsLoopHeader(true);

        // The frame ABI guarantees that argc includes the mandatory arguments
        // and that the user argument count fits the INT32 frame representation.
        ValueVertex *globalConstants = self->NewVertex<LoadGlueTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {}, static_cast<int32_t>(globalConstantsOffset));
        ValueVertex *elementsHClass = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {globalConstants}, static_cast<int32_t>(elementsClassOffset));
        ValueVertex *elementsDataSize = self->NewVertex<I64ShiftLeftVertex>(
            compileInfoFacts_, currentBlock, {userArgCount}, TAGGED_TYPE_SIZE_LOG);
        ValueVertex *elementsSize = self->NewVertex<I64AddVertex>(
            compileInfoFacts_, currentBlock,
            {elementsDataSize, self->graph_->GetInt64Constant(static_cast<int64_t>(TaggedArray::DATA_OFFSET))});
        ValueVertex* rawElements = AllocateInYoung(elementsSize, elementsHClass);
        ValueVertex *elements = self->NewVertex<InitializeUnmappedArgumentsElementsVertex>(
            compileInfoFacts_, currentBlock, {numArgs, rawElements, elementsHClass});

        // Element initialization and the following copy loop contain no
        // safepoint. Every tagged slot is written before another allocation
        // can trigger GC.
        ValueVertex *argumentCount = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {elements}, static_cast<int32_t>(TaggedArray::LENGTH_OFFSET));
        JumpVertex *entryJump = self->FinishBlockWithJump(currentBlock, loopHeader);
        // Preserve the runtime allocation's invalidation. Loop writes also
        // invalidate facts, including on the exit reached after any iteration.
        compileInfoFacts_->OnSideEffect();
        CompileInfoFacts* entryFacts = compileInfoFacts_;

        currentBlock = loopHeader;
        compileInfoFacts_ = entryFacts->Clone();
        PhiVertex *indexPhi = self->NewPhiVertex(currentBlock, 2, self->AccIndex());  // 2: entry and backedge inputs
        indexPhi->SetPredecessor(entryJump->GetPredecessorId(), TaggedConstantFromInt32(0));
        ValueVertex *index = self->NewVertex<TaggedIntToI32Vertex>(
            compileInfoFacts_, currentBlock, {indexPhi});
        self->FinishBlockWithBranch<BranchIfInt32CompareVertex>(
            currentBlock, {index, argumentCount}, loopBody, loopExit, Condition::BELOW);

        currentBlock = loopBody;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *argument = self->NewVertex<LoadActualArgumentVertex>(
            compileInfoFacts_, currentBlock, {index});
        self->NewVertex<StoreTaggedElementWithBarrierVertex>(
            compileInfoFacts_, currentBlock, {elements, index, argument},
            ArkSteedWriteBarrierValueKind::Unknown);
        compileInfoFacts_->OnSideEffect();
        ValueVertex *nextIndex = self->NewVertex<I32AddVertex>(
            compileInfoFacts_, currentBlock, {index, self->graph_->GetInt32Constant(1)});
        ValueVertex *nextTaggedIndex = self->NewVertex<I32ToTaggedIntVertex>(
            compileInfoFacts_, currentBlock, {nextIndex});
        JumpLoopVertex *backedge = self->FinishBlockWithJumpLoop(currentBlock, loopHeader);
        indexPhi->SetPredecessor(backedge->GetPredecessorId(), nextTaggedIndex);

        ASSERT(loopHeader->IsLoopHeader());
        ASSERT(loopHeader->PredecessorCount() == 2);  // 2: loop entry and latch
        ASSERT(indexPhi->GetInputCount() == loopHeader->PredecessorCount());
        ASSERT(indexPhi->GetPredecessor(entryJump->GetPredecessorId()) != nullptr);
        ASSERT(indexPhi->GetPredecessor(backedge->GetPredecessorId()) != nullptr);
        ASSERT(backedge->Target() == loopHeader);

        currentBlock = loopExit;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *argumentsHClass = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {globalEnv}, static_cast<int32_t>(argumentsClassOffset));
        ValueVertex *argumentsSize =
            self->graph_->GetInt64Constant(static_cast<int64_t>(argumentsObjectSize));
        ValueVertex* rawArguments = AllocateInYoung(argumentsSize, argumentsHClass);
        ValueVertex *arguments = self->NewVertex<InitializeUnmappedArgumentsVertex>(
            compileInfoFacts_, currentBlock,
            {numArgs, rawArguments, elements, globalEnv, argumentsHClass});
        compileInfoFacts_->OnSideEffect();
        compileInfoFacts_->EnsureType(arguments, NodeInfo::NodeType::OTHER_JS_RECEIVER);
        frameState.SetAcc(arguments);
    }

    void LowerCopyRestArgs(const BytecodeInfo *bcInfo)
    {
        if (!self->preproc_->GetCompilationUnit()->IsTopLevel()) {
            ValueVertex *argv = self->graph_->GetIntPtrConstant(0);
            ValueVertex *startIndex = self->graph_->GetInt32Constant(GetImmediate<int>(bcInfo, 0));
            ValueVertex *argvTaggedArray = BuildInlineActualArgumentsArray();
            CommonStubCallToAccWithLazyDeopt(
                {argv, startIndex, ActualArgc(), argvTaggedArray, GlobalEnv()}, CommonStubID::CopyRestArgs);
            return;
        }
        ValueVertex *taggedArgc = TaggedActualArgc();
        ValueVertex *taggedRestIdx = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 0));
        RuntimeCallToAccWithLazyDeopt({taggedArgc, taggedRestIdx}, RTSTUB_ID(OptCopyRestArgs));
    }

    void LowerDelObjProp(const BytecodeInfo *bcInfo)
    {
        ValueVertex *object = LoadRegister(bcInfo, 0);
        ValueVertex *prop = frameState.GetAcc();
        CommonStubCallToAccWithLazyDeopt({object, prop, GlobalEnv()}, CommonStubID::DeleteObjectProperty);
    }

    void LowerIsIn(const BytecodeInfo *bcInfo)
    {
        ValueVertex *prop = LoadRegister(bcInfo, 0);
        ValueVertex *obj = frameState.GetAcc();
        CommonStubCallToAccWithLazyDeopt({prop, obj, GlobalEnv()}, CommonStubID::IsIn);
    }

    void LowerInstanceOf(const BytecodeInfo *bcInfo)
    {
        ValueVertex *object = LoadRegister(bcInfo, 1);
        ValueVertex *target = frameState.GetAcc();
        if (!TryBuildInlineInstanceof(bcInfo, object, target)) {
            CommonStubCallToAccWithICAndLazyDeopt(bcInfo, {object, target, GlobalEnv()}, CommonStubID::InstanceofJit);
        }
    }

    struct InstanceofInlineBlocks {
        BB *trueBlock {nullptr};
        BB *falseBlock {nullptr};
        BB *targetMismatchBlock {nullptr};
        BB *doneBlock {nullptr};
    };

    void BuildInstanceofResult(CompileInfoFacts *entryFacts, const InstanceofInlineBlocks &blocks,
                               ValueVertex *inlineResult, ValueVertex *object, ValueVertex *target,
                               const BytecodeInfo *bcInfo)
    {
        auto enterBlock = [this, entryFacts](BB *block) {
            currentBlock = block;
            compileInfoFacts_ = entryFacts->Clone();
        };

        ChunkVector<ValueVertex *> resultInputs(self->chunk_);
        if (blocks.trueBlock != nullptr) {
            enterBlock(blocks.trueBlock);
            self->FinishBlockWithJump(blocks.trueBlock, blocks.doneBlock);
            resultInputs.emplace_back(self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_TRUE));
        }
        if (blocks.falseBlock != nullptr) {
            enterBlock(blocks.falseBlock);
            self->FinishBlockWithJump(blocks.falseBlock, blocks.doneBlock);
            resultInputs.emplace_back(self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_FALSE));
        }
        if (inlineResult != nullptr) {
            resultInputs.emplace_back(inlineResult);
        }

        if (blocks.targetMismatchBlock != nullptr) {
            enterBlock(blocks.targetMismatchBlock);
            CallCommonStubVertex *mismatchCall =
                CommonStubCallWithICAndLazyDeopt(bcInfo, {object, target, GlobalEnv()}, CommonStubID::InstanceofJit);
            self->FinishBlockWithJump(currentBlock, blocks.doneBlock);
            resultInputs.emplace_back(mismatchCall);
        }

        ASSERT(!resultInputs.empty());
        enterBlock(blocks.doneBlock);
        compileInfoFacts_->OnSideEffect();
        ValueVertex *result = resultInputs.size() >= 2
                                  ? self->NewPhiVertexWith(blocks.doneBlock, resultInputs, self->AccIndex())
                                  : resultInputs.front();
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
        frameState.SetAcc(result);
    }

    enum class HClassCheckResult : uint8_t {
        SUCCESS,
        UNREACHABLE,
        FAILURE,
    };

    struct InstanceofConstantTargetPlan {
        ArkSteedFunctionRef ctorFunc {};
        ArkSteedObjectRef ctorProto {};
        ValueVertex *ctorFuncConstant {nullptr};
        ValueVertex *ctorProtoConstant {nullptr};
        bool useConstantTarget {false};
    };

    bool TryPlanInstanceofConstantTarget(const InstanceofAccessInfo &access, InstanceofConstantTargetPlan *plan)
    {
        *plan = {};
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr) {
            return false;
        }
        plan->ctorFunc = access.ctorFunc;
        if (!broker->TryGetInstanceofCtorProto(access.ctorFunc, &plan->ctorProto)) {
            return false;
        }
        plan->ctorFuncConstant = GetHeapConstant(plan->ctorFunc);
        plan->ctorProtoConstant = GetHeapConstant(plan->ctorProto);
        plan->useConstantTarget = plan->ctorFuncConstant != nullptr && plan->ctorProtoConstant != nullptr;
        return plan->useConstantTarget;
    }

    struct InstanceofLhsChainPlan {
        InstanceofLhsChainInfo chain {};
        ArkSteedHClassRef hclassRef {};
        JSHClass *hclass {nullptr};
        bool useLhsChain {false};
    };

    bool TryPlanInstanceofLhsChain(const ArkSteedAccessInfoFactory &factory, uint32_t bcIndex, ValueVertex *object,
                                   InstanceofLhsChainPlan *plan)
    {
        HClassInference inference(this, object);
        std::optional<NodeInfo::PossibleHClasses> possibleHClasses = inference.TryGetPossibleHClasses();
        if (inference.AllHClassesAreFresh() && possibleHClasses.has_value() && possibleHClasses->size() == 1 &&
            TryResolveHClassRef(possibleHClasses->front(), &plan->hclass)) {
            if (plan->hclass->IsECMAObject() && !plan->hclass->IsJSProxy()) {
                plan->useLhsChain = factory.TryPrewalkInstanceofLhsChain(plan->hclass, &plan->hclassRef, &plan->chain);
            }
        }
        if (plan->useLhsChain) {
            HClassCheckResult checkResult =
                BuildCheckSingleHClass(bcIndex, object, plan->hclass, plan->hclassRef, true, false);
            plan->useLhsChain = checkResult != HClassCheckResult::FAILURE;
        }
        return plan->useLhsChain;
    }

    struct InstanceofInlinePlan {
        int32_t lhsChainHitIndex {-1};
        bool foldToConstantResult {false};
    };

    InstanceofInlinePlan ComputeInstanceofInlinePlan(const InstanceofConstantTargetPlan &constTarget,
                                                     const InstanceofLhsChainPlan &lhs) const
    {
        InstanceofInlinePlan plan;
        if (lhs.useLhsChain) {
            for (uint32_t i = 0; i < lhs.chain.count; ++i) {
                if (SameInstanceofHeapRef(constTarget.ctorProto, lhs.chain.members[i])) {
                    plan.lhsChainHitIndex = static_cast<int32_t>(i);
                    break;
                }
            }
        }

        // A hit folds to true. A complete prewalked chain with no hit folds to false. A truncated
        // chain cannot be folded because its unseen tail may still contain the constructor's prototype.
        plan.foldToConstantResult = lhs.useLhsChain && (plan.lhsChainHitIndex >= 0 || !lhs.chain.truncated);
        return plan;
    }

    void BuildInstanceofBlocksByPlan(const InstanceofInlinePlan &plan, InstanceofInlineBlocks *blocks)
    {
        if (plan.foldToConstantResult) {
            BB **resultBlock = plan.lhsChainHitIndex >= 0 ? &blocks->trueBlock : &blocks->falseBlock;
            *resultBlock = self->NewBlock();
        }
        blocks->doneBlock = self->NewBlock();
    }

    HClassCheckResult BuildInstanceofConstantTargetGuards(uint32_t bcIndex, const InstanceofAccessInfo &access,
                                                          JSHClass *expectedHClass, ValueVertex *target,
                                                          const InstanceofConstantTargetPlan &plan,
                                                          ValueVertex **ctorProto)
    {
        *ctorProto = plan.ctorProtoConstant;
        if (!access.canAssumeStableHClass) {
            HClassCheckResult checkResult =
                BuildCheckSingleHClass(bcIndex, target, expectedHClass, access.ctorHClass, true, false);
            if (checkResult != HClassCheckResult::SUCCESS) {
                return checkResult;
            }
        }

        BuildEagerDeoptIfReferenceNotEqual(target, plan.ctorFuncConstant, kungfu::DeoptType::KEYMISSMATCH);
        auto *prototype = self->NewVertex<LoadFunctionPrototypeVertex>(currentBlock, {target});
        BuildEagerDeoptIfReferenceNotEqual(prototype, plan.ctorProtoConstant, kungfu::DeoptType::KEYMISSMATCH);
        if (!access.canAssumeStableProtoChain) {
            BuildDeoptIfPrototypeChanged(bcIndex, target, true, false);
        }
        return HClassCheckResult::SUCCESS;
    }

    bool SameInstanceofHeapRef(const ArkSteedHeapRef &lhs, const ArkSteedHeapRef &rhs) const
    {
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr) {
            return false;
        }
        return broker->SameHeapObject(lhs, rhs);
    }

    ValueVertex *BuildInstanceofBody(const InstanceofInlinePlan &plan, const InstanceofLhsChainPlan &lhs,
                                     const InstanceofInlineBlocks &blocks, ValueVertex *object, ValueVertex *ctorProto,
                                     uint32_t bcIndex)
    {
        if (plan.foldToConstantResult) {
            BB *resultBlock = plan.lhsChainHitIndex >= 0 ? blocks.trueBlock : blocks.falseBlock;
            self->FinishBlockWithJump(currentBlock, resultBlock);
            return nullptr;
        }

        ValueVertex *walkObject = object;
        if (lhs.useLhsChain && lhs.chain.truncated) {
            ASSERT(lhs.chain.count > 0);
            ValueVertex *tail = GetHeapConstant(lhs.chain.members[lhs.chain.count - 1]);
            if (tail != nullptr) {
                walkObject = tail;
            }
        }
        auto *walk = VertexBuilder<HasInPrototypeChainVertex>(*self, {compileInfoFacts_, currentBlock})
                         .CreateWith([&]() {
                             return self->NewVertexImpl<HasInPrototypeChainVertex>(
                                 currentBlock, {walkObject, ctorProto, self->graph_->GetInt32Constant(0)}, self->chunk_,
                                 self->preproc_->GetBytecodeOffset(bcIndex));
                         })
                         .WithEagerDeoptState([this, bcIndex](HasInPrototypeChainVertex *vertex) {
                             vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
                         })
                         .Build();
        BB *fallbackBlock = self->NewBlock();
        BB *walkResultBlock = self->NewBlock();
        self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(
            currentBlock,
            {walk, self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_HOLE)},
            fallbackBlock, walkResultBlock);
        self->FinishBlockWithJump(fallbackBlock, blocks.targetMismatchBlock);
        currentBlock = walkResultBlock;
        self->FinishBlockWithJump(currentBlock, blocks.doneBlock);
        return walk;
    }

    bool TryBuildInlineInstanceof(const BytecodeInfo *bcInfo, ValueVertex *object, ValueVertex *target)
    {
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        InstanceofAccessInfo access;
        if (!factory.TryBuildInstanceofAccessInfo(&access)) {
            return false;
        }
        JSHClass *expectedHClass = nullptr;
        if (!TryResolveHClassRef(access.ctorHClass, &expectedHClass) || expectedHClass == nullptr) {
            return false;
        }
        uint32_t bcIndex = currentBcIndex;

        InstanceofConstantTargetPlan constTarget;
        TryPlanInstanceofConstantTarget(access, &constTarget);
        if (!constTarget.useConstantTarget) {
            return false;
        }
        InstanceofLhsChainPlan lhs;
        TryPlanInstanceofLhsChain(factory, bcIndex, object, &lhs);
        InstanceofInlinePlan plan = ComputeInstanceofInlinePlan(constTarget, lhs);
        if (currentBlock->GetControlVertex() != nullptr) {
            return true;
        }

        InstanceofInlineBlocks blocks;
        CompileInfoFacts *entryFacts = compileInfoFacts_;
        if (!plan.foldToConstantResult) {
            blocks.targetMismatchBlock = self->NewBlock();
            blocks.targetMismatchBlock->SetDeferred(true);
        }
        ValueVertex *ctorProto = nullptr;
        HClassCheckResult guardResult = BuildInstanceofConstantTargetGuards(bcIndex, access, expectedHClass,
                                                                            target, constTarget, &ctorProto);
        if (guardResult != HClassCheckResult::SUCCESS) {
            if (blocks.targetMismatchBlock == nullptr) {
                blocks.targetMismatchBlock = self->NewBlock();
                blocks.targetMismatchBlock->SetDeferred(true);
            }
            if (currentBlock->GetControlVertex() == nullptr) {
                self->FinishBlockWithJump(currentBlock, blocks.targetMismatchBlock);
            }
            blocks.doneBlock = self->NewBlock();
            BuildInstanceofResult(entryFacts, blocks, nullptr, object, target, bcInfo);
            return true;
        }

        BuildInstanceofBlocksByPlan(plan, &blocks);
        ValueVertex *inlineResult = BuildInstanceofBody(plan, lhs, blocks, object, ctorProto, bcIndex);
        BuildInstanceofResult(entryFacts, blocks, inlineResult, object, target, bcInfo);
        return true;
    }

    void LowerTestIn(const BytecodeInfo *bcInfo)
    {
        // 1: level operand index
        ValueVertex *levelIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 1));
        // 2: slot operand index
        ValueVertex *slotIndex = TaggedConstantFromInt32(GetImmediate<int>(bcInfo, 2));
        ValueVertex *lexicalEnv = LoadRegister(bcInfo, 3);  // 3: lexicalEnv register index
        ValueVertex *obj = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({lexicalEnv, levelIndex, slotIndex, obj}, RTSTUB_ID(TestIn));
    }

    void LowerCopyDataProperties(const BytecodeInfo *bcInfo)
    {
        ValueVertex *target = LoadRegister(bcInfo, 0);
        ValueVertex *source = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({target, source}, RTSTUB_ID(CopyDataProperties));
    }

    ValueVertex *BuildStoreArraySpreadWithFastPath(ValueVertex *array, ValueVertex *index, ValueVertex *value)
    {
        BB *fastBlock = self->NewBlock();
        BB *slowBlock = self->NewBlock();
        BB *mergeBlock = self->NewBlock();

        self->FinishBlockWithBranch<BranchIfStoreArraySpreadAdmittedVertex>(
            currentBlock, {array, value, GlobalEnv()}, fastBlock, slowBlock);

        currentBlock = fastBlock;
        // The elements backing, sized from the source length and allocated by
        // the shared pipeline: the spread counterpart of the literal arrays'
        // CreateEmptyArray allocation, one branch before the initializing
        // store. The length bounds every consumer — the admission's hole scan,
        // the copy loop and the published header.
        ValueVertex *length = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {value}, static_cast<int32_t>(JSArray::LENGTH_OFFSET));
        const size_t globalConstantsOffset = JSThread::GlueData::GetGlobalConstOffset(false);
        constexpr size_t elementsClassOffset =
            static_cast<size_t>(ConstantIndex::TAGGED_ARRAY_CLASS_INDEX) * JSTaggedValue::TaggedTypeSize();
        static_assert(elementsClassOffset <= static_cast<size_t>(std::numeric_limits<int32_t>::max()));
        ValueVertex *globalConstants = self->NewVertex<LoadGlueTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {}, static_cast<int32_t>(globalConstantsOffset));
        ValueVertex *elementsHClass = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {globalConstants}, static_cast<int32_t>(elementsClassOffset));
        ValueVertex *lengthBytes = self->NewVertex<I32ToI64Vertex>(compileInfoFacts_, currentBlock, {length});
        ValueVertex *elementsDataSize = self->NewVertex<I64ShiftLeftVertex>(
            compileInfoFacts_, currentBlock, {lengthBytes}, TAGGED_TYPE_SIZE_LOG);
        ValueVertex *elementsSize = self->NewVertex<I64AddVertex>(
            compileInfoFacts_, currentBlock,
            {elementsDataSize, self->graph_->GetInt64Constant(static_cast<int64_t>(TaggedArray::DATA_OFFSET))});
        ValueVertex *allocation = AllocateInYoung(elementsSize, elementsHClass);
        ValueVertex *fastResult = self->NewVertex<StoreArraySpreadFastVertex>(
            compileInfoFacts_, currentBlock, {array, value, allocation, length, elementsHClass});
        // The vertex's own FIELD_WRITE classification (Unknown key) already
        // clears every loaded property; a manual OnSideEffect here would also
        // drop hclass and env facts the store cannot touch.
        self->FinishBlockWithJump(currentBlock, mergeBlock);

        currentBlock = slowBlock;
        slowBlock->SetDeferred(true);
        ValueVertex *slowResult = RuntimeCallWithLazyDeopt(
            {array, index, value}, RTSTUB_ID(StArraySpread));
        self->FinishBlockWithJump(slowBlock, mergeBlock);

        currentBlock = mergeBlock;
        return self->NewPhiVertexWith(currentBlock, {fastResult, slowResult}, self->AccIndex());
    }

    void LowerStoreArraySpread(const BytecodeInfo *bcInfo)
    {
        ValueVertex *array = LoadRegister(bcInfo, 0);
        ValueVertex *index = LoadRegister(bcInfo, 1);
        ValueVertex *value = frameState.GetAcc();
        std::optional<int32_t> indexValue = TryGetInt32Value(index);
        if (!indexValue.has_value() || *indexValue != 0) {
            RuntimeCallToAccWithLazyDeopt({array, index, value}, RTSTUB_ID(StArraySpread));
            return;
        }
        frameState.SetAcc(BuildStoreArraySpreadWithFastPath(array, index, value));
    }

    void LowerGetTemplateObject()
    {
        ValueVertex *value = frameState.GetAcc();
        RuntimeCallToAccWithLazyDeopt({value}, RTSTUB_ID(GetTemplateObject));
    }

    void LowerSetObjectWithProto(const BytecodeInfo *bcInfo)
    {
        ValueVertex *proto = LoadRegister(bcInfo, 0);
        ValueVertex *obj = frameState.GetAcc();
        RuntimeCallWithLazyDeopt({proto, obj}, RTSTUB_ID(SetObjectWithProto));
    }

    void LowerNotifyConcurrentResult()
    {
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *result = frameState.GetAcc();
        RuntimeCallWithLazyDeopt({result, jsFunc}, RTSTUB_ID(NotifyConcurrentResult));
    }

    // -------- Category #15: Exceptions --------

    bool TryBuildColdCatchDeopt()
    {
        if (!self->IsLazyDeoptEnabled() || !HasNeverExecutedCatchBlock()) {
            return false;
        }
        constexpr auto DEOPT_TYPE = kungfu::DeoptType::INSUFFICIENTPROFILE;
        auto *deopt = self->FinishBlockWith<DeoptVertex>(currentBlock, {}, self->chunk_, DEOPT_TYPE, currentBcIndex);
        deopt->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(currentBcIndex));
        return true;
    }

    bool TryBuildUnfiredThrowDeopt(const BytecodeInfo *bcInfo)
    {
        ASSERT(self->preproc_->GetEnv()->GetMethodLiteral() != nullptr);
        uint16_t stringId = static_cast<uint16_t>(GetICSlotId<int>(bcInfo, 0));
        ArkSteedNameRef name;
        if (self->pgoContext_.GetBroker()->TryGetNameFromConstantPool(stringId, &name)) {
            return false;
        }
        constexpr auto DEOPT_TYPE = kungfu::DeoptType::INSUFFICIENTPROFILE;
        auto *deopt = self->FinishBlockWith<DeoptVertex>(currentBlock, {}, self->chunk_, DEOPT_TYPE, currentBcIndex);
        deopt->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(currentBcIndex));
        return true;
    }

    void LowerThrow()
    {
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt()) {
            ValueVertex *exception = frameState.GetAcc();
            auto *vertex = self->FinishBlockWith<ThrowVertex>(
                currentBlock, {exception}, RTSTUB_ID(ThrowWithoutLazyDeopt));
            UpdateCatchBlockData(vertex);
        }
    }

    void LowerThrowConstAssignment(const BytecodeInfo *bcInfo)
    {
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt()) {
            ValueVertex *value = LoadRegister(bcInfo, 0);
            auto *vertex = self->FinishBlockWith<ThrowVertex>(
                currentBlock, {value}, RTSTUB_ID(ThrowConstAssignmentWithoutLazyDeopt));
            UpdateCatchBlockData(vertex);
        }
    }

    void LowerThrowNotExists()
    {
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt()) {
            auto *vertex = self->FinishBlockWith<ThrowVertex>(
                currentBlock, {}, RTSTUB_ID(ThrowThrowNotExistsWithoutLazyDeopt));
            UpdateCatchBlockData(vertex);
        }
    }

    void LowerThrowPatternNonCoercible()
    {
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt()) {
            auto *vertex = self->FinishBlockWith<ThrowVertex>(
                currentBlock, {}, RTSTUB_ID(ThrowPatternNonCoercibleWithoutLazyDeopt));
            UpdateCatchBlockData(vertex);
        }
    }

    void LowerThrowDeleteSuperProperty()
    {
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt()) {
            auto *vertex = self->FinishBlockWith<ThrowVertex>(
                currentBlock, {}, RTSTUB_ID(ThrowDeleteSuperPropertyWithoutLazyDeopt));
            UpdateCatchBlockData(vertex);
        }
    }

    enum class LoweringResult : uint8_t { CONTINUE, BLOCK_TERMINATED };

    LoweringResult LowerThrowIfNotObject(const BytecodeInfo *bcInfo)
    {
        ValueVertex *value = LoadRegister(bcInfo, 0);

        constexpr auto JS_RECEIVER = NodeInfo::NodeType::JS_RECEIVER;
        NodeInfo::NodeType knownType = compileInfoFacts_->GetKnownType(value);
        if (!NodeInfo::IsEmptyNodeType(knownType)) {
            if (NodeInfo::NodeTypeIs(knownType, JS_RECEIVER)) {
                compileInfoFacts_->RecordNonHole(value);
                return LoweringResult::CONTINUE;
            }
            if (!NodeInfo::NodeTypeCanBe(knownType, JS_RECEIVER)) {
                currentBlock->SetDeferred(true);
                if (!TryBuildColdCatchDeopt()) {
                    auto *vertex = self->FinishBlockWith<ThrowVertex>(
                        currentBlock, {}, RTSTUB_ID(ThrowIfNotObjectWithoutLazyDeopt));
                    UpdateCatchBlockData(vertex);
                }
                return LoweringResult::BLOCK_TERMINATED;
            }
        }

        BB *isHeapObjectBlock = self->NewBlock();
        BB *checkLowerDoneBlock = self->NewBlock();
        BB *checkUpperDoneBlock = self->NewBlock();

        // Note: each failure branch requires an independent throwing block to prevent critical edges in the subgraph.
        BB *notHeapObjectBlock = self->NewBlock();
        BB *checkLowerFailedBlock = self->NewBlock();
        BB *checkUpperFailedBlock = self->NewBlock();

        self->FinishBlockWithBranch<BranchIfTaggedHeapObjectVertex>(currentBlock, {value}, isHeapObjectBlock,
                                                                    notHeapObjectBlock);

        // Hot path: value is a heap object → check HClass type range inline.
        EnterInternalBlock(isHeapObjectBlock);

        ValueVertex *hclass = self->NewVertex<LoadHClassAddressVertex>(compileInfoFacts_, currentBlock, {value});
        ValueVertex *bitField = self->NewVertex<LoadTaggedFromAddressVertex>(
            compileInfoFacts_, currentBlock, {hclass}, static_cast<int32_t>(JSHClass::BIT_FIELD_OFFSET));
        ValueVertex *bitFieldRaw = self->NewVertex<TaggedToRawI64Vertex>(compileInfoFacts_, currentBlock, {bitField});

        // Type is encoded to the first 8 bits of JSHClass::bitfield
        static_assert(JSHClass::ObjectTypeBits::START_BIT == 0);
        ValueVertex *typeMask = self->graph_->GetInt64Constant((1U << JSHClass::ObjectTypeBits::SIZE) - 1);
        ValueVertex *typeBits = self->NewVertex<I64BitwiseBinaryVertex>(
            compileInfoFacts_, currentBlock, {bitFieldRaw, typeMask}, IntBitwiseKind::BITWISE_AND);

        // Whether type is in [ECMA_OBJECT_FIRST, ECMA_OBJECT_LAST]
        ValueVertex *firstType = self->graph_->GetInt64Constant(static_cast<int64_t>(JSType::ECMA_OBJECT_FIRST));
        self->FinishBlockWithBranch<BranchIfInt64CompareVertex>(currentBlock, {typeBits, firstType},
                                                                checkLowerDoneBlock, checkLowerFailedBlock,
                                                                Condition::GREATER_THAN_OR_EQUAL);

        EnterInternalBlock(checkLowerDoneBlock);
        ValueVertex *lastType = self->graph_->GetInt64Constant(static_cast<int64_t>(JSType::ECMA_OBJECT_LAST));
        self->FinishBlockWithBranch<BranchIfInt64CompareVertex>(currentBlock, {typeBits, lastType}, checkUpperDoneBlock,
                                                                checkUpperFailedBlock, Condition::LESS_THAN_OR_EQUAL);

        for (BB *exceptionBlock : {notHeapObjectBlock, checkLowerFailedBlock, checkUpperFailedBlock}) {
            EnterInternalBlock(exceptionBlock);
            currentBlock->SetDeferred(true);
            if (!TryBuildColdCatchDeopt()) {
                auto *vertex = self->FinishBlockWith<ThrowVertex>(
                        currentBlock, {}, RTSTUB_ID(ThrowIfNotObjectWithoutLazyDeopt));
                UpdateCatchBlockData(vertex);
            }
        }

        // Success: value is an ECMA object.
        EnterInternalBlock(checkUpperDoneBlock);
        compileInfoFacts_->EnsureType(value, JS_RECEIVER);
        return LoweringResult::CONTINUE;
    }

    enum class HoleCheckKind : uint8_t { ELIDED, ALWAYS_THROWS, NEEDED };

    HoleCheckKind ClassifyHoleCheck(ValueVertex *receiver)
    {
        if (compileInfoFacts_->IsKnownNonHole(receiver)) {
            return HoleCheckKind::ELIDED;
        }
        if (auto *constant = receiver->TryCast<TaggedConstantVertex>(); constant != nullptr) {
            return constant->GetValue() == JSTaggedValue::VALUE_HOLE ? HoleCheckKind::ALWAYS_THROWS
                                                                     : HoleCheckKind::ELIDED;
        }
        NodeInfo::NodeType knownType = compileInfoFacts_->GetKnownType(receiver);
        if (!NodeInfo::IsEmptyNodeType(knownType) && knownType != NodeInfo::NodeType::UNKNOWN) {
            return HoleCheckKind::ELIDED;
        }
        return HoleCheckKind::NEEDED;
    }

    LoweringResult LowerThrowUndefinedIfHole(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = LoadRegister(bcInfo, 0);
        ValueVertex *obj = LoadRegister(bcInfo, 1);

        switch (ClassifyHoleCheck(receiver)) {
            case HoleCheckKind::ELIDED:
                compileInfoFacts_->RecordNonHole(receiver);
                return LoweringResult::CONTINUE;
            case HoleCheckKind::ALWAYS_THROWS:
                currentBlock->SetDeferred(true);
                if (!TryBuildColdCatchDeopt()) {
                    auto *throwVertex = self->FinishBlockWith<ThrowVertex>(
                        currentBlock, {obj}, RTSTUB_ID(ThrowUndefinedIfHoleWithoutLazyDeopt));
                    UpdateCatchBlockData(throwVertex);
                }
                return LoweringResult::BLOCK_TERMINATED;
            case HoleCheckKind::NEEDED:
                break;
        }

        BB *throwBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();

        ValueVertex *hole = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_HOLE);
        self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(currentBlock, {receiver, hole}, throwBlock,
                                                                  doneBlock);

        EnterInternalBlock(throwBlock);
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt()) {
            auto *throwVertex = self->FinishBlockWith<ThrowVertex>(
                        currentBlock, {obj}, RTSTUB_ID(ThrowUndefinedIfHoleWithoutLazyDeopt));
            UpdateCatchBlockData(throwVertex);
        }
        EnterInternalBlock(doneBlock);
        compileInfoFacts_->RecordNonHole(receiver);
        return LoweringResult::CONTINUE;
    }

    LoweringResult LowerThrowUndefinedIfHoleWithName(const BytecodeInfo *bcInfo)
    {
        ValueVertex *receiver = frameState.GetAcc();

        switch (ClassifyHoleCheck(receiver)) {
            case HoleCheckKind::ELIDED:
                compileInfoFacts_->RecordNonHole(receiver);
                return LoweringResult::CONTINUE;
            case HoleCheckKind::ALWAYS_THROWS:
                currentBlock->SetDeferred(true);
                if (!TryBuildColdCatchDeopt() && !TryBuildUnfiredThrowDeopt(bcInfo)) {
                    ValueVertex *strID = self->graph_->GetInt32Constant(GetICSlotId<int>(bcInfo, 0));
                    ValueVertex *str = StringFromConstPool(strID);
                    auto *throwVertex = self->FinishBlockWith<ThrowVertex>(
                        currentBlock, {str}, RTSTUB_ID(ThrowUndefinedIfHoleWithoutLazyDeopt));
                    UpdateCatchBlockData(throwVertex);
                }
                return LoweringResult::BLOCK_TERMINATED;
            case HoleCheckKind::NEEDED:
                break;
        }

        BB *throwBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();

        ValueVertex *hole = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_HOLE);
        self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(currentBlock, {receiver, hole}, throwBlock,
                                                                  doneBlock);

        EnterInternalBlock(throwBlock);
        currentBlock->SetDeferred(true);
        if (!TryBuildColdCatchDeopt() && !TryBuildUnfiredThrowDeopt(bcInfo)) {
            ValueVertex *strID = self->graph_->GetInt32Constant(GetICSlotId<int>(bcInfo, 0));
            ValueVertex *str = StringFromConstPool(strID);
            auto *throwVertex = self->FinishBlockWith<ThrowVertex>(
                        currentBlock, {str}, RTSTUB_ID(ThrowUndefinedIfHoleWithoutLazyDeopt));
            UpdateCatchBlockData(throwVertex);
        }

        EnterInternalBlock(doneBlock);
        compileInfoFacts_->RecordNonHole(receiver);
        return LoweringResult::CONTINUE;
    }

    void LowerThrowIfSuperNotCorrectCall(const BytecodeInfo *bcInfo)
    {
        int index = GetImmediate<int>(bcInfo, 0);
        ValueVertex *thisValue = frameState.GetAcc();

        if (index != 0 && index != 1) {
            ValueVertex *indexValue = TaggedConstantFromInt32(index);
            RuntimeCallWithLazyDeopt({indexValue, thisValue}, RTSTUB_ID(ThrowIfSuperNotCorrectCall));
            return;
        }

        bool throwOnMatch = (index == 0);
        ValueVertex *undefined = self->undefinedValue_;
        ValueVertex *hole = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_HOLE);
        ValueVertex *indexValue = TaggedConstantFromInt32(index);

        BB *undefinedMatchBlock = self->NewBlock();
        BB *notUndefinedBlock = self->NewBlock();
        BB *holeMatchBlock = self->NewBlock();
        BB *okBlock = self->NewBlock();

        self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(currentBlock, {thisValue, undefined},
                                                                  undefinedMatchBlock, notUndefinedBlock);

        auto emitThrow = [&]() {
            currentBlock->SetDeferred(true);
            if (!TryBuildColdCatchDeopt()) {
                auto *vertex = self->FinishBlockWith<ThrowVertex>(
                    currentBlock, {indexValue, thisValue}, RTSTUB_ID(ThrowIfSuperNotCorrectCallWithoutLazyDeopt));
                UpdateCatchBlockData(vertex);
            }
        };

        EnterInternalBlock(notUndefinedBlock);
        if (throwOnMatch) {
            self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(currentBlock, {thisValue, hole}, holeMatchBlock,
                                                                      okBlock);
        } else {
            BB *throwBlock = self->NewBlock();
            self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(currentBlock, {thisValue, hole}, holeMatchBlock,
                                                                      throwBlock);
            EnterInternalBlock(throwBlock);
            emitThrow();
        }

        EnterInternalBlock(undefinedMatchBlock);
        if (throwOnMatch) {
            emitThrow();
        } else {
            self->FinishBlockWithJump(currentBlock, okBlock);
        }

        EnterInternalBlock(holeMatchBlock);
        if (throwOnMatch) {
            emitThrow();
        } else {
            self->FinishBlockWithJump(currentBlock, okBlock);
        }

        EnterInternalBlock(okBlock);
    }

    // -------- Category #16: Control Flow --------

    void LowerJumpIfZero()
    {
        ValueVertex *acc = frameState.GetAcc();
        if (auto *asConstant = acc->TryCast<TaggedConstantVertex>(); asConstant != nullptr) {
            uint64_t rawValue = asConstant->GetValue();

            if (rawValue == JSTaggedValue::VALUE_TRUE) {
                self->FinishBlockWithJump(currentBlock, FallthroughTarget());
                return;
            }
            if (rawValue == JSTaggedValue::VALUE_FALSE) {
                self->FinishBlockWithJump(currentBlock, JumpTarget());
                return;
            }
        }
        self->FinishBlockWithBranch(currentBlock, acc, FallthroughTarget(), JumpTarget());
    }

    void LowerJumpIfNonZero()
    {
        ValueVertex *acc = frameState.GetAcc();
        if (auto *asConstant = acc->TryCast<TaggedConstantVertex>(); asConstant != nullptr) {
            uint64_t rawValue = asConstant->GetValue();

            if (rawValue == JSTaggedValue::VALUE_TRUE) {
                self->FinishBlockWithJump(currentBlock, JumpTarget());
                return;
            }
            if (rawValue == JSTaggedValue::VALUE_FALSE) {
                self->FinishBlockWithJump(currentBlock, FallthroughTarget());
                return;
            }
        }
        self->FinishBlockWithBranch(currentBlock, acc, JumpTarget(), FallthroughTarget());
    }

    void LowerJumpConstant()
    {
        ASSERT(blockInfo->IsJump());
        if (blockInfo->jumpBlock->loopBackBlock == blockInfo) {
            uint32_t loopHeaderRpo = blockInfo->jumpBlock->rpoIndex;
            if (!self->graph_->IsPhiUntaggingEnabled() || !self->BlockAt(loopHeaderRpo)->HasPeeledIteration()) {
                self->FinishLoopBackedge(currentBlock, frameState, compileInfoFacts_, loopHeaderRpo);
                return;
            }
            const auto *phiUntaggingFrameState = BuildCurrentEagerDeoptFrameState(currentBcIndex);
            self->FinishLoopBackedge(currentBlock, frameState, compileInfoFacts_, loopHeaderRpo,
                                     phiUntaggingFrameState,
                                     self->preproc_->GetBytecodeOffset(currentBcIndex));
            return;
        }
        self->FinishBlockWithJump(currentBlock, self->ActivateNonCatchBlock(blockInfo->jumpBlock->rpoIndex));
    }

    // -------- Deoptimization Helpers --------

    using LazyDeoptFrameState = LazyDeoptimizableMixin::LazyDeoptFrameState;
    using EagerDeoptFrameState = EagerDeoptimizableMixin::EagerDeoptFrameState;

    DeoptTranslationKind GetDeoptValueKind(ValueVertex *value) const
    {
        switch (value->GetValueRepresentation()) {
            case ValueRepresentation::TAGGED:
                return DeoptTranslationKind::TAGGED;
            case ValueRepresentation::INT32:
                return DeoptTranslationKind::INT32_TO_TAGGED;
            case ValueRepresentation::FLOAT64:
            case ValueRepresentation::HOLEY_FLOAT64:
                return DeoptTranslationKind::FLOAT64_TO_TAGGED_DOUBLE;
            case ValueRepresentation::UINT32:
            case ValueRepresentation::INT64:
            case ValueRepresentation::NONE:
                break;
        }
        UNREACHABLE();
    }

    DeoptVRegId EncodeDeoptVreg(DeoptVRegId id, uint32_t inlineDepth) const
    {
        uint32_t deepestInlineDepth = self->preproc_->GetCompilationUnit()->GetInlineDepth();
        ASSERT(inlineDepth <= deepestInlineDepth);
        size_t shift = Deoptimizier::ComputeShift(deepestInlineDepth);
        return Deoptimizier::EncodeDeoptVregIndex(id, inlineDepth, shift);
    }

    template <class DeoptFrameState>
    void AppendDeoptInputWithKindAtDepth(DeoptFrameState *deoptFrameState, int32_t id, ValueVertex *value,
                                         DeoptTranslationKind valueKind, uint32_t inlineDepth)
    {
        ValueVertex *frameValue = value == nullptr ? self->undefinedValue_ : value;
        deoptFrameState->emplace_back(EncodeDeoptVreg(id, inlineDepth), frameValue, valueKind);
    }

    template <class DeoptFrameState>
    void AppendDeoptInputAtDepth(DeoptFrameState *deoptFrameState, int32_t id, ValueVertex *value,
                                 uint32_t inlineDepth)
    {
        ValueVertex *frameValue = value == nullptr ? self->undefinedValue_ : value;
        DeoptTranslationKind valueKind = GetDeoptValueKind(frameValue);
        if (auto *taggedInt = frameValue->TryCast<I32ToTaggedIntVertex>()) {
            auto *input = taggedInt->GetInput(I32ToTaggedIntVertex::INPUT_INDEX);
            if (input->GetValueRepresentation() == ValueRepresentation::INT32) {
                frameValue = input;
                valueKind = DeoptTranslationKind::INT32_TO_TAGGED;
            }
        } else if (auto *taggedDouble = frameValue->TryCast<F64ToTaggedDoubleVertex>()) {
            frameValue = taggedDouble->GetInput(F64ToTaggedDoubleVertex::INPUT_INDEX);
            valueKind = DeoptTranslationKind::FLOAT64_TO_TAGGED_DOUBLE;
        }
        AppendDeoptInputWithKindAtDepth(deoptFrameState, id, frameValue, valueKind, inlineDepth);
    }

    template <class DeoptFrameState>
    void AppendDeoptInputWithKind(DeoptFrameState *deoptFrameState, int32_t id, ValueVertex *value,
                                  DeoptTranslationKind valueKind)
    {
        uint32_t inlineDepth = self->preproc_->GetCompilationUnit()->GetInlineDepth();
        AppendDeoptInputWithKindAtDepth(deoptFrameState, id, value, valueKind, inlineDepth);
    }

    template <class DeoptFrameState>
    void AppendDeoptInput(DeoptFrameState *deoptFrameState, int32_t id, ValueVertex *value)
    {
        uint32_t inlineDepth = self->preproc_->GetCompilationUnit()->GetInlineDepth();
        AppendDeoptInputAtDepth(deoptFrameState, id, value, inlineDepth);
    }

    template <class DeoptFrameState>
    void AppendInlinedActualArguments(const ChunkVector<ValueVertex *> &actualArguments,
                                      uint32_t declaredArgc,
                                      uint32_t inlineDepth,
                                      DeoptFrameState *deoptFrameState)
    {
        uint32_t actualArgc = static_cast<uint32_t>(actualArguments.size());
        // The interpreter can materialize `arguments` after an eager or lazy
        // deoptimization.  Formal-parameter liveness is not a substitute for
        // the original argv: a parameter that is dead at the deopt point is
        // still observable through a later GETUNMAPPEDARGS.  Keep an explicit
        // copy for every inlined frame, including exact-arity calls.
        static_cast<void>(declaredArgc);
        for (uint32_t index = 0; index < actualArgc; ++index) {
            AppendDeoptInputAtDepth(deoptFrameState, GetInlinedArgumentVregIndex(index),
                                    actualArguments[index], inlineDepth);
        }
    }

    template <class DeoptFrameState>
    void AppendInlinedCallerFrame(const ArkSteedInlinedCallerFrame *callerFrame,
                                  DeoptFrameState *deoptFrameState)
    {
        if (callerFrame == nullptr) {
            return;
        }
        AppendInlinedCallerFrame(callerFrame->GetParent(), deoptFrameState);

        ArkSteedCompilationUnit *unit = callerFrame->GetCompilationUnit();
        uint32_t inlineDepth = unit->GetInlineDepth();
        MethodLiteral *method = unit->GetMethod();
        VRegIDType numLocal = method->GetNumVregsWithCallField();
        VRegIDType numParams = method->GetNumArgsForArkSteed();
        SharedBCFrameState callerState = callerFrame->GetFrameState();
        auto loadParam = [callerState, numLocal](VRegIDType paramIndex) {
            return callerState.Get(VRegOfParam(numLocal, paramIndex));
        };

        AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(SpecVregIndex::FUNC_INDEX),
                                loadParam(CALL_TARGET_PARAM_INDEX), inlineDepth);
        AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(SpecVregIndex::NEWTARGET_INDEX),
                                loadParam(NEW_TARGET_PARAM_INDEX), inlineDepth);
        AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(SpecVregIndex::THIS_OBJECT_INDEX),
                                loadParam(THIS_OBJECT_PARAM_INDEX), inlineDepth);
        AppendDeoptInputWithKindAtDepth(deoptFrameState, static_cast<int32_t>(SpecVregIndex::PC_OFFSET_INDEX),
                                        self->graph_->GetInt32Constant(callerFrame->GetResumeBcOffset()),
                                        DeoptTranslationKind::RAW_INT32, inlineDepth);
        AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ENV_INDEX),
                                callerState.GetLexicalEnv(), inlineDepth);
        AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ACC_INDEX),
                                callerState.GetAcc(), inlineDepth);
        AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ACTUAL_ARGC_INDEX),
                                callerFrame->GetTaggedActualArgc(), inlineDepth);
        AppendInlinedActualArguments(callerFrame->GetActualArguments(), method->GetNumArgsWithCallField(),
                                     inlineDepth, deoptFrameState);

        // Parent frames are suspended at a call bytecode.  Keep their complete
        // local and argument state: unlike the innermost frame, liveness in the
        // child method says nothing about values needed when the caller resumes.
        for (VRegIDType i = 0; i < numLocal; ++i) {
            VRegIDType localIndex = VRegOfLocal(i);
            AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(localIndex),
                                    callerState.Get(localIndex), inlineDepth);
        }
        for (VRegIDType i = FIXED_PARAM_VREG_COUNT; i < numParams; ++i) {
            VRegIDType paramIndex = VRegOfParam(numLocal, i);
            AppendDeoptInputAtDepth(deoptFrameState, static_cast<int32_t>(paramIndex),
                                    callerState.Get(paramIndex), inlineDepth);
        }
    }

    template <class DeoptFrameState>
    void AppendCommonDeoptInputs(uint32_t bcIndex, DeoptFrameState *deoptFrameState)
    {
        uint32_t inlineDepth = self->preproc_->GetCompilationUnit()->GetInlineDepth();
        deoptFrameState->emplace_back(static_cast<int32_t>(SpecVregIndex::INLINE_DEPTH),
                                      self->graph_->GetInt32Constant(static_cast<int32_t>(inlineDepth)),
                                      DeoptTranslationKind::RAW_INT32);
        AppendInlinedCallerFrame(self->parentDeoptFrame_, deoptFrameState);
        if (!self->preproc_->GetCompilationUnit()->IsTopLevel()) {
            AppendInlinedActualArguments(self->inlineActualArguments_,
                                         self->preproc_->GetCompilationUnit()->GetMethod()->GetNumArgsWithCallField(),
                                         inlineDepth, deoptFrameState);
        }
        AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::FUNC_INDEX),
                         LoadParam(CALL_TARGET_PARAM_INDEX));
        AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::NEWTARGET_INDEX),
                         LoadParam(NEW_TARGET_PARAM_INDEX));
        AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::THIS_OBJECT_INDEX),
                         LoadParam(THIS_OBJECT_PARAM_INDEX));
        int32_t bcOffset = static_cast<int32_t>(self->preproc_->GetBytecodeOffset(bcIndex));
        AppendDeoptInputWithKind(deoptFrameState, static_cast<int32_t>(SpecVregIndex::PC_OFFSET_INDEX),
                                 self->graph_->GetInt32Constant(bcOffset), DeoptTranslationKind::RAW_INT32);
    }

    void AppendLazyCommonDeoptInputs(uint32_t bcIndex, LazyDeoptFrameState *deoptFrameState)
    {
        AppendCommonDeoptInputs(bcIndex, deoptFrameState);
        AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ACTUAL_ARGC_INDEX), TaggedActualArgc());
    }

    void AppendEagerCommonDeoptInputs(uint32_t bcIndex, EagerDeoptFrameState *deoptFrameState)
    {
        AppendCommonDeoptInputs(bcIndex, deoptFrameState);
        ValueVertex *lexicalEnv = frameState.GetLexicalEnv();
        AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ENV_INDEX),
                         lexicalEnv == self->initialLexicalEnv_ ? self->undefinedValue_ : lexicalEnv);
        AppendDeoptInputWithKind(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ACTUAL_ARGC_INDEX),
                                 self->initialActualArgc_, DeoptTranslationKind::INT32_TO_TAGGED);
    }

    template <class DeoptFrameState, class Predicate>
    void AppendLiveLocalsAndParams(DeoptFrameState *deoptFrameState, VRegIDType firstParamIndex, Predicate predicate)
    {
        for (VRegIDType i = 0; i < self->numLocal_; i++) {
            VRegIDType localIndex = VRegOfLocal(i);
            if (predicate(localIndex)) {
                AppendDeoptInput(deoptFrameState, static_cast<int32_t>(localIndex), frameState.Get(localIndex));
            }
        }
        for (VRegIDType i = firstParamIndex; i < self->numParams_; i++) {
            VRegIDType paramIndex = VRegOfParam(self->numLocal_, i);
            if (predicate(paramIndex)) {
                AppendDeoptInput(deoptFrameState, static_cast<int32_t>(paramIndex), LoadParam(i));
            }
        }
    }

    // D refers to dependency
    void BuildLazyDeoptInputsForDOnly(uint32_t bcIndex, LazyDeoptFrameState *deoptFrameState)
    {
        const BytecodeInfo *bcInfo = self->preproc_->GetBytecode(bcIndex);
        const auto &liveOut = self->analysis_->GetLiveOutOfBytecode(bcIndex);
        const auto &catchLiveIn = blockInfo->catchBlock == nullptr ? nullptr :
            &self->analysis_->GetLiveInOfBlock(blockInfo->catchBlock->rpoIndex);

        auto isInVRegOut = [bcInfo](VRegIDType index) {
            return (bcInfo->vregOut != BytecodeInfo::NO_VREG) && (bcInfo->vregOut == index);
        };

        AppendLazyCommonDeoptInputs(bcIndex, deoptFrameState);
        VRegIDType envIndex = self->LexicalEnvIndex();
        if (!bcInfo->EnvOut() && !isInVRegOut(envIndex)) {
            constexpr int32_t ENV_INDEX = static_cast<int32_t>(SpecVregIndex::ENV_INDEX);
            AppendDeoptInput(deoptFrameState, ENV_INDEX, frameState.GetLexicalEnv());
        }
        if (!bcInfo->AccOut()) {
            constexpr int32_t ACC_INDEX = static_cast<int32_t>(SpecVregIndex::ACC_INDEX);
            AppendDeoptInput(deoptFrameState, ACC_INDEX, frameState.GetAcc());
        }
        AppendLiveLocalsAndParams(deoptFrameState, 0, [&liveOut, &catchLiveIn, &isInVRegOut](VRegIDType index) {
            return (liveOut.TestBit(index) || (catchLiveIn != nullptr && catchLiveIn->TestBit(index))) &&
                   !isInVRegOut(index);
        });
    }

    // E refers to exception
    void BuildLazyDeoptInputsForEOnly(uint32_t bcIndex, LazyDeoptFrameState *deoptFrameState)
    {
        // Exception lazy-deopt resumes at the catch handler entry. ACC is restored as the exception object by
        // the lazy-deopt trampoline, not from this payload.
        if (!HasLocalCatchBlock()) {
            ASSERT(self->inheritedCatchContext_ != nullptr);
            ASSERT(self->inheritedCatchContext_->exceptionLazyDeopt);
            // The complete outer caller frames (including the catch live-ins) are already encoded by
            // AppendLazyCommonDeoptInputs(). The innermost frame only needs enough state to unwind the
            // pending exception to that caller.
            AppendLazyCommonDeoptInputs(bcIndex, deoptFrameState);
            AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ENV_INDEX),
                             frameState.GetLexicalEnv());
            return;
        }
        ASSERT(blockInfo->catchBlock != nullptr);
        const kungfu::BitSet &catchLiveIn = self->analysis_->GetLiveInOfBlock(blockInfo->catchBlock->rpoIndex);
        AppendLazyCommonDeoptInputs(bcIndex, deoptFrameState);
        AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ENV_INDEX), frameState.GetLexicalEnv());
        AppendLiveLocalsAndParams(deoptFrameState, 0,
                                  [&catchLiveIn](VRegIDType index) { return catchLiveIn.TestBit(index); });
    }

    // D+E (dependency + exception) lazy deopt.
    void BuildLazyDeoptInputsForDE(uint32_t bcIndex, LazyDeoptFrameState *deoptFrameState)
    {
        const BytecodeInfo *bcInfo = self->preproc_->GetBytecode(bcIndex);

        kungfu::BitSet liveSet(self->chunk_, self->analysis_->GetNumVRegs());
        liveSet.CopyFrom(self->analysis_->GetLiveInOfBytecode(bcIndex));
        if (blockInfo->catchBlock != nullptr) {
            liveSet.Union(self->analysis_->GetLiveInOfBlock(blockInfo->catchBlock->rpoIndex));
        }
        AppendLazyCommonDeoptInputs(bcIndex, deoptFrameState);
        AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ENV_INDEX), frameState.GetLexicalEnv());
        if (!bcInfo->AccOut()) {
            AppendDeoptInput(deoptFrameState, static_cast<int32_t>(SpecVregIndex::ACC_INDEX), frameState.GetAcc());
        }
        AppendLiveLocalsAndParams(deoptFrameState, 0, [&liveSet](VRegIDType index) { return liveSet.TestBit(index); });
    }

    const EagerDeoptFrameState *BuildEagerDeoptFrameState(uint32_t bcIndex, const kungfu::BitSet &liveSet)
    {
        auto *frameStateValues = self->chunk_->New<EagerDeoptFrameState>(self->chunk_);
        // Common inputs are variable: inlined units also carry the inline depth,
        // caller frame values and inlined actual arguments.
        AppendEagerCommonDeoptInputs(bcIndex, frameStateValues);
        const size_t liveCount = liveSet.Count();
        CHECK(liveCount <= frameStateValues->max_size() - frameStateValues->size());
        // Other inputs are a subset of liveSet. Avoid retaining intermediate growth buffers in the chunk.
        frameStateValues->reserve(frameStateValues->size() + liveCount);

        if (liveSet.TestBit(self->AccIndex())) {
            AppendDeoptInput(frameStateValues, static_cast<int32_t>(SpecVregIndex::ACC_INDEX), frameState.GetAcc());
        }
        AppendLiveLocalsAndParams(frameStateValues, FIXED_PARAM_VREG_COUNT,
                                  [&liveSet](VRegIDType index) { return liveSet.TestBit(index); });
        return frameStateValues;
    }

    const EagerDeoptFrameState *BuildCurrentEagerDeoptFrameState(uint32_t bcIndex)
    {
        if (lastEagerDeoptFrameState_ != nullptr && lastEagerBcIndex_ == bcIndex && lastEagerBlock_ == currentBlock &&
            lastEagerFrameData_ == frameState.GetDataIdentity() &&
            lastEagerFrameVersion_ == frameState.GetMutationVersion()) {
            return lastEagerDeoptFrameState_;
        }

        const auto &liveIn = self->analysis_->GetLiveInOfBytecode(bcIndex);
        if (blockInfo->catchBlock == nullptr) {
            // The analysis owns this set; frame construction only reads it.
            lastEagerDeoptFrameState_ = BuildEagerDeoptFrameState(bcIndex, liveIn);
        } else {
            // Catch-only values must still be restored. Merge into a separate set, preserving analysis data.
            kungfu::BitSet liveSet(self->chunk_, self->analysis_->GetNumVRegs());
            liveSet.CopyFrom(liveIn);
            liveSet.Union(self->analysis_->GetLiveInOfBlock(blockInfo->catchBlock->rpoIndex));
            lastEagerDeoptFrameState_ = BuildEagerDeoptFrameState(bcIndex, liveSet);
        }
        lastEagerBcIndex_ = bcIndex;
        lastEagerBlock_ = currentBlock;
        lastEagerFrameData_ = frameState.GetDataIdentity();
        lastEagerFrameVersion_ = frameState.GetMutationVersion();
        return lastEagerDeoptFrameState_;
    }

    template <class CallT>
    bool InputMayBeJSReceiver(CallT *call, size_t index) const
    {
        constexpr auto JS_RECEIVER = NodeInfo::NodeType::JS_RECEIVER;
        const NodeInfo::NodeType knownType = compileInfoFacts_->GetKnownType(call->GetInput(index));
        return NodeInfo::NodeTypeCanBe(knownType, JS_RECEIVER);
    }

    bool IsDependencySafeCommonStubCall(CallCommonStubVertex *call) const
    {
        constexpr auto JS_RECEIVER = NodeInfo::NodeType::JS_RECEIVER;
        switch (call->GetCommonStubID()) {
            // Strict equality is a reference/value comparison and never runs user-defined conversion.
            case CommonStubID::StrictEqual:
            case CommonStubID::StrictNotEqual:
                return true;
            // Boolean conversion follows ToBoolean and does not call user-defined conversion hooks.
            case CommonStubID::ToBooleanTrue:
            case CommonStubID::ToBooleanFalse:
                return true;
            // String-only conversion cannot run user hooks. It returns an intermediate
            // number before wrapper allocation, not the completed newobjrange result.
            case CommonStubID::ArkSteedStringToNumber:
                return compileInfoFacts_->CheckType(call->GetInput(0), NodeInfo::NodeType::STRING);
            // typeof is observable only through the input value category and does not mutate dependencies.
            case CommonStubID::TypeOf:
                return true;
            // A capacity slow call may run a native finalizer that invalidates dependencies.
            case CommonStubID::CreateEmptyArray:
            case CommonStubID::CreateArrayWithBuffer:
            case CommonStubID::ArkSteedNewObjectFromPrimitive:
                return false;
            // These allocation/constant-pool helpers create or load values without observing receiver hooks.
            case CommonStubID::CreateObjectHavingMethod:
            case CommonStubID::Definefunc:
            case CommonStubID::DefineNormalFuncForJit:
            case CommonStubID::DefineArrowFuncForJit:
            case CommonStubID::DefineBaseConstructorForJit:
            case CommonStubID::GetObjectFromConstPool:
            case CommonStubID::GetStringFromConstPool:
            case CommonStubID::CopyRestArgs:
            case CommonStubID::GetUnmappedArgs:
            case CommonStubID::FastNewThisObject:
            case CommonStubID::NewLexicalEnv:
            case CommonStubID::NewFloat32ArrayWithNoArgs:
                return true;
            // Abstract equality may call user-defined conversion on mixed object/non-object operands.
            // Unlike relational comparison, object-object equality is a reference check and skips ToPrimitive.
            case CommonStubID::Equal:
            case CommonStubID::NotEqual: {
                // 0 : left operand.
                ValueVertex *left = call->GetInput(0);
                // 1 : right operand.
                ValueVertex *right = call->GetInput(1);
                if (!NodeInfo::NodeTypeCanBe(compileInfoFacts_->GetKnownType(left), JS_RECEIVER) &&
                    !NodeInfo::NodeTypeCanBe(compileInfoFacts_->GetKnownType(right), JS_RECEIVER)) {
                    // If neither side can be an object, abstract equality cannot run user-defined conversion.
                    return true;
                }
                // If both sides are definitely objects, equality is a reference check and still skips conversion.
                return compileInfoFacts_->CheckType(left, JS_RECEIVER) &&
                       compileInfoFacts_->CheckType(right, JS_RECEIVER);
            }
            // Unary numeric stubs may run ToNumber/ToNumeric on the accumulator operand.
            case CommonStubID::Inc:
            case CommonStubID::Dec:
            case CommonStubID::Neg:
            case CommonStubID::Not:
                // 0 : accumulator operand.
                return !InputMayBeJSReceiver(call, 0);
            // Binary arithmetic and bitwise stubs may run ToPrimitive/ToNumeric/ToNumber on either operand.
            case CommonStubID::Add:
            case CommonStubID::Sub:
            case CommonStubID::Mul:
            case CommonStubID::Div:
            case CommonStubID::Mod:
            case CommonStubID::And:
            case CommonStubID::Or:
            case CommonStubID::Xor:
            case CommonStubID::Shl:
            case CommonStubID::Shr:
            case CommonStubID::Ashr:
            case CommonStubID::StringAdd:
                // 0 : left operand.
                // 1 : right operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            // Relational comparison runs ToPrimitive even for object-object inputs, so it cannot use the
            // object-object equality fast rejection above.
            case CommonStubID::Less:
            case CommonStubID::LessEq:
            case CommonStubID::Greater:
            case CommonStubID::GreaterEq:
                // 0 : left operand.
                // 1 : right operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            // The `in` operator can consult receiver-side property lookup hooks.
            case CommonStubID::IsIn:
                // 0 : property key operand.
                // 1 : object operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            // `instanceof` may call @@hasInstance on the constructor operand.
            case CommonStubID::InstanceofJit:
                // 1 : constructor operand (the object operand is input 0).
                return !InputMayBeJSReceiver(call, 1);
            // Define/st-own operations may run receiver/prototype/proxy paths or mutate object shapes.
            case CommonStubID::DefineField:
            case CommonStubID::StOwnByValue:
            case CommonStubID::StOwnByIndex:
            case CommonStubID::StOwnByName:
            case CommonStubID::StOwnByValueWithNameSet:
            case CommonStubID::StOwnByNameWithNameSet:
                // 0 : receiver operand.
                // 1 : property key operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            // Delete can mutate the receiver shape; the key may also run conversion logic.
            case CommonStubID::DeleteObjectProperty:
                // 0 : receiver operand.
                // 1 : property key operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            default:
                return false;
        }
    }

    bool IsDependencySafeRuntimeCall(CallRuntimeVertex *call) const
    {
        switch (call->GetRuntimeStubID()) {
            // Allocation and metadata helpers below do not execute user JS and do not invalidate dependencies.
            case RTSTUB_ID(GetMethodFromCache):
            case RTSTUB_ID(LdExternalModuleVarByIndexOnJSFunc):
            case RTSTUB_ID(LdLocalModuleVarByIndexOnJSFunc):
            case RTSTUB_ID(LdPatchVar):
            case RTSTUB_ID(OptNewLexicalEnvWithName):
            case RTSTUB_ID(PrintMethodName):
            case RTSTUB_ID(NewTaggedArray):
                return true;
            // NumberToString is dependency-safe only when the input cannot be a receiver.
            case RTSTUB_ID(NumberToString):
                // 0 : converted value operand.
                return !InputMayBeJSReceiver(call, 0);
            // Conversion stubs may invoke user-defined valueOf/toString/Symbol.toPrimitive on receiver inputs.
            case RTSTUB_ID(ToNumber):
            case RTSTUB_ID(ToNumeric):
            case RTSTUB_ID(ToPropertyKey):
                // 0 : converted value operand.
                return !InputMayBeJSReceiver(call, 0);
            // Iterator slow paths may perform property access or iterator-return callbacks on the receiver.
            case RTSTUB_ID(GetNextPropNameSlowpath):
                // 0 : iterator or receiver operand.
                return !InputMayBeJSReceiver(call, 0);
            // Changing an object's prototype directly invalidates hidden-class/prototype dependencies.
            case RTSTUB_ID(SetObjectWithProto):
                // 1 : object operand, after prototype operand.
                return !InputMayBeJSReceiver(call, 1);
            // Defining accessors mutates the receiver object's own-property layout.
            case RTSTUB_ID(DefineGetterSetterByValue):
                // 0 : receiver object operand.
                // 1 : property key operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            // Object spread copies through own-property reads and define-own-property writes.
            case RTSTUB_ID(CopyDataProperties):
                // 0 : target object operand.
                // 1 : source object operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            // Array spread writes elements to the destination array.
            case RTSTUB_ID(StArraySpread):
                // 0 : destination array operand.
                return !InputMayBeJSReceiver(call, 0);
            // Exponentiation may run ToNumeric on either operand.
            case RTSTUB_ID(Exp):
                // 0 : left operand.
                // 1 : right operand.
                return !InputMayBeJSReceiver(call, 0) && !InputMayBeJSReceiver(call, 1);
            default:
                return false;
        }
    }

    void LoadLazyDeoptFrameStateForThrowableCall(uint32_t bcIndex, Vertex *vertex, bool allowDependencyDeopt = true)
    {
        if (!self->IsLazyDeoptEnabled()) {
            return;
        }
        LazyDeoptimizableMixin *deoptMixin = LazyDeoptimizableMixinOf(vertex);
        if (deoptMixin == nullptr) {
            return;
        }
        // E refers to exception lazy-deopt
        bool needsE = HasNeverExecutedCatchBlock();
        // D refers to dependency lazy-deopt.
        bool needsD = vertex->Is<CallVertex>() || vertex->Is<CallKnownJSFunctionVertex>() ||
                      vertex->Is<CallKnownBuiltinVertex>() || vertex->Is<CallSelfVertex>() ||
                      vertex->Is<CallBaseConstructorVertex>() || vertex->Is<CallDerivedConstructorVertex>() ||
                      vertex->Is<CallNewObjRangeBaseVertex>() || vertex->Is<CallNewObjRangeDerivedVertex>() ||
                      vertex->Is<CallBaseConstructorSpreadVertex>() ||
                      vertex->Is<CallDerivedConstructorSpreadVertex>() ||
                      vertex->Is<CallBaseConstructorForwardAllArgsVertex>() ||
                      vertex->Is<CallDerivedConstructorForwardAllArgsVertex>();
        if (auto *call = vertex->TryCast<CallCommonStubVertex>()) {
            needsD = !IsDependencySafeCommonStubCall(call);
        } else if (auto *call = vertex->TryCast<CallRuntimeVertex>()) {
            needsD = !IsDependencySafeRuntimeCall(call);
        }
        needsD = needsD && allowDependencyDeopt;
        if (!needsE && !needsD) {
            return;
        }
        ThrowableMixin *throwableMixin = ThrowableMixinOf(vertex);
        ASSERT(!needsE || throwableMixin != nullptr);
        if (!deoptMixin->HasLazyDeoptFrameState()) {
            auto *deoptFrameState = self->chunk_->New<LazyDeoptFrameState>(self->chunk_);
            if (needsE && needsD) {
                // D+E uses one live-in payload.
                BuildLazyDeoptInputsForDE(bcIndex, deoptFrameState);
            } else if (needsE) {
                // E-only resumes at the catch handler entry, so only the handler live-ins are required.
                BuildLazyDeoptInputsForEOnly(bcIndex, deoptFrameState);
            } else {
                // D-only uses live-out payload
                BuildLazyDeoptInputsForDOnly(bcIndex, deoptFrameState);
            }
            deoptMixin->SetLazyDeoptFrameState(deoptFrameState, self->preproc_->GetBytecodeOffset(bcIndex));
        }
        if (needsE && throwableMixin && !throwableMixin->HasExceptionLazyDeopt()) {
            ASSERT(!throwableMixin->HasCatchBlock());
            throwableMixin->MarkExceptionLazyDeopt();
        }
    }

    // -------- Miscellaneous Helpers --------

    void EnterInternalBlock(BB *block)
    {
        ASSERT(currentBlock->GetControlVertex() != nullptr);
        ASSERT(internalExitFacts_.find(currentBlock) == internalExitFacts_.end());
        internalExitFacts_.emplace(currentBlock, compileInfoFacts_);
        CompileInfoFacts *facts = nullptr;
        for (BB *predecessor : block->GetPredecessors()) {
            auto it = internalExitFacts_.find(predecessor);
            ASSERT(it != internalExitFacts_.end());
            if (facts == nullptr) {
                facts = it->second->Clone();
            } else {
                facts->Merge(*it->second);
            }
        }
        ASSERT(facts != nullptr);
        currentBlock = block;
        compileInfoFacts_ = facts;
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    PhiVertex *BuildPhi(const InputRange &inputs, VRegIDType resultVreg)
    {
        PhiVertex *phi = self->NewPhiVertexWith(currentBlock, inputs, resultVreg);
        ASSERT(phi->GetInputCount() == currentBlock->PredecessorCount());
        RecordPhiType(compileInfoFacts_, phi, [this](uint32_t i) {
            auto it = internalExitFacts_.find(currentBlock->GetPredecessor(i));
            ASSERT(it != internalExitFacts_.end());
            return it->second;
        });
        return phi;
    }

    bool HasLocalCatchBlock() const
    {
        return reinterpret_cast<uintptr_t>(lazyCatchBlock) != NO_CATCH_BLOCK_TAG;
    }

    bool HasNeverExecutedCatchBlock() const
    {
        if (HasLocalCatchBlock()) {
            return blockInfo->catchBlockState == CatchBlockProfileState::NEVER_EXECUTED;
        }
        return self->inheritedCatchContext_ != nullptr &&
               self->inheritedCatchContext_->exceptionLazyDeopt;
    }

    InheritedCatchContext *BuildInlineCatchContext()
    {
        if (!HasLocalCatchBlock()) {
            return self->inheritedCatchContext_;
        }
        if (HasNeverExecutedCatchBlock() && self->IsLazyDeoptEnabled()) {
            return self->chunk_->New<InheritedCatchContext>(
                nullptr, nullptr, frameState, true, self->chunk_);
        }
        if (UNLIKELY(lazyCatchBlock == nullptr)) {
            lazyCatchBlock = self->ActivateCatchBlock(&lazyCatchBlockInputs, blockInfo->catchBlock->rpoIndex);
        }
        ASSERT(lazyCatchBlockInputs != nullptr);
        return self->chunk_->New<InheritedCatchContext>(
            lazyCatchBlock, lazyCatchBlockInputs, frameState, false, self->chunk_);
    }

    BB *JumpTarget() const
    {
        ASSERT(blockInfo->IsJump());
        return self->ActivateNonCatchBlock(blockInfo->jumpBlock->rpoIndex);
    }

    BB *FallthroughTarget() const
    {
        ASSERT(blockInfo->HasFallthrough());
        return self->ActivateNonCatchBlock(blockInfo->fallthroughBlock->rpoIndex);
    }

    template <class BranchVertexT, class BuildTrue, class BuildFalse, class... BranchArgs>
    ValueVertex *BuildSelect(std::initializer_list<ValueVertex *> branchInputs, VRegIDType resultVreg,
                             BuildTrue buildTrue, BuildFalse buildFalse, BranchArgs &&...branchArgs)
    {
        BB *trueBlock = self->NewBlock();
        BB *falseBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        BB *branchBlock = currentBlock;

        self->FinishBlockWithBranch<BranchVertexT>(branchBlock, branchInputs, trueBlock, falseBlock,
                                                   std::forward<BranchArgs>(branchArgs)...);

        EnterInternalBlock(trueBlock);
        ValueVertex *trueResult = buildTrue();
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(falseBlock);
        ValueVertex *falseResult = buildFalse();
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(doneBlock);
        return BuildPhi({trueResult, falseResult}, resultVreg);
    }

    template <class BranchVertexT, class BuildTrue, class BuildFalse, class... BranchArgs>
    ValueVertex *BuildSelectWithFacts(std::initializer_list<ValueVertex *> branchInputs, VRegIDType resultVreg,
                                      BuildTrue buildTrue, BuildFalse buildFalse, BranchArgs &&...branchArgs)
    {
        BB *trueBlock = self->NewBlock();
        BB *falseBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        CompileInfoFacts *entryFacts = compileInfoFacts_;

        self->FinishBlockWithBranch<BranchVertexT>(currentBlock, branchInputs, trueBlock, falseBlock,
                                                   std::forward<BranchArgs>(branchArgs)...);

        currentBlock = trueBlock;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *trueResult = buildTrue();
        CompileInfoFacts *mergedFacts = compileInfoFacts_;
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = falseBlock;
        compileInfoFacts_ = entryFacts->Clone();
        ValueVertex *falseResult = buildFalse();
        mergedFacts->Merge(*compileInfoFacts_);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        currentBlock = doneBlock;
        compileInfoFacts_ = mergedFacts;
        return self->NewPhiVertexWith(currentBlock, {trueResult, falseResult}, resultVreg);
    }

    ValueVertex *LoadRegister(const BytecodeInfo *bcInfo, int inputIndex) const
    {
        auto *vreg = std::get_if<VirtualRegister>(bcInfo->inputs.data() + inputIndex);
        ASSERT(vreg != nullptr);
        return frameState.Get(vreg->GetId());
    }

    ValueVertex *LoadParam(VRegIDType paramIndex) const
    {
        VRegIDType vreg = VRegOfParam(self->numLocal_, paramIndex);
        return frameState.Get(vreg);
    }

    template <class CastsTo = uint16_t>
    CastsTo GetConstDataId(const BytecodeInfo *bcInfo, int inputIndex) const
    {
        auto *constDataId = std::get_if<kungfu::ConstDataId>(bcInfo->inputs.data() + inputIndex);
        ASSERT(constDataId != nullptr);
        return static_cast<CastsTo>(constDataId->GetId());
    }

    template <class CastsTo = kungfu::ICSlotIdType>
    CastsTo GetICSlotId(const BytecodeInfo *bcInfo, int inputIndex) const
    {
        auto *icSlotId = std::get_if<kungfu::ICSlotId>(bcInfo->inputs.data() + inputIndex);
        ASSERT(icSlotId != nullptr);
        return static_cast<CastsTo>(icSlotId->GetId());
    }

    template <class CastsTo = kungfu::ImmValueType>
    CastsTo GetImmediate(const BytecodeInfo *bcInfo, int inputIndex) const
    {
        auto *imm = std::get_if<kungfu::Immediate>(bcInfo->inputs.data() + inputIndex);
        ASSERT(imm != nullptr);
        return static_cast<CastsTo>(imm->GetValue());
    }

    ValueVertex *GlobalEnv()
    {
        if (UNLIKELY(lazyGlobalEnv == nullptr)) {
            lazyGlobalEnv = self->ActivateGlobalEnv();  // Update self->lazyGlobalEnv_
        }
        return lazyGlobalEnv;
    }

    ValueVertex *ActualArgc()
    {
        ASSERT(self->actualArgc_ != nullptr);
        return self->actualArgc_;
    }

    ValueVertex *TaggedActualArgc()
    {
        ASSERT(self->taggedActualArgc_ != nullptr);
        return self->taggedActualArgc_;
    }

    std::optional<ArkSteedHeapRef> TryGetConstantHeapRef(ValueVertex *node) const
    {
        if (node == nullptr || !node->IsTagged()) {
            return std::nullopt;
        }

        if (auto *constant = node->TryCast<TaggedConstantVertex>()) {
            JSTaggedValue value(constant->GetValue());
            if (value.IsHole()) {
                auto *broker = self->pgoContext_.GetBroker();
                if (broker == nullptr) {
                    return std::nullopt;
                }
                return broker->MakeImmediateRef(value);
            }
            // Heap constants must be rooted before entering the graph.
            ASSERT(!value.IsHeapObject());
            return std::nullopt;
        }
        if (auto *constant = node->TryCast<HeapConstantVertex>()) {
            JitCompilationEnv *env = self->preproc_->GetEnv();
            if (env == nullptr || constant->GetHandleIndex() >= env->GetHeapConstantCount()) {
                return std::nullopt;
            }
            auto *broker = self->pgoContext_.GetBroker();
            if (broker == nullptr) {
                return std::nullopt;
            }
            ArkSteedHeapRef ref = broker->MakeObjectRef(env->GetHeapConstantHandle(constant->GetHandleIndex()));
            return ref.IsSafeForCompile() ? std::optional<ArkSteedHeapRef>(ref) : std::nullopt;
        }
        return std::nullopt;
    }

    bool IsEmptyStringRef(const ArkSteedHeapRef &stringRef) const
    {
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr || !stringRef.IsString()) {
            return false;
        }
        uint32_t length = 0;
        return broker->TryGetStringLength(stringRef, &length) && length == 0;
    }

    bool IsEmptyStringConstant(ValueVertex *value) const
    {
        if (std::optional<ArkSteedHeapRef> stringRef = TryGetConstantHeapRef(value)) {
            return IsEmptyStringRef(*stringRef);
        }

        auto *call = value->TryCast<CallCommonStubVertex>();
        if (call == nullptr || call->GetCommonStubID() != static_cast<uint32_t>(CommonStubID::GetStringFromConstPool)) {
            return false;
        }

        auto *stringId = call->GetInput(1)->TryCast<Int32ConstantVertex>();
        if (stringId == nullptr) {
            return false;
        }

        int32_t constDataId = stringId->GetValue();
        if (constDataId < 0 || constDataId > std::numeric_limits<uint16_t>::max()) {
            return false;
        }
        std::optional<ArkSteedNameRef> stringRef = TryGetNameRefFromConstDataId(static_cast<uint16_t>(constDataId));
        if (!stringRef.has_value()) {
            return false;
        }
        return IsEmptyStringRef(*stringRef);
    }

    PropertyKey PropertyKeyForConstDataId(uint32_t constDataId) const
    {
        // The owning method offset identifies the constant-pool scope within one JSPandaFile.
        return PropertyKey::ConstDataId(constDataId, self->preproc_->GetMethod()->GetMethodId().GetOffset());
    }

    std::optional<ArkSteedNameRef> TryGetNameRefFromConstDataId(uint16_t constDataId) const
    {
        if (self->preproc_->GetEnv() == nullptr || self->preproc_->GetEnv()->GetMethodLiteral() == nullptr) {
            return std::nullopt;
        }

        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr) {
            return std::nullopt;
        }

        ArkSteedNameRef name;
        if (!broker->TryGetNameFromConstantPool(constDataId, &name)) {
            return std::nullopt;
        }
        return name;
    }

    std::optional<PropertyLookupResult> TryLookupPropertyInPGOHClass(JSHClass *hclass,
                                                                     const ArkSteedNameRef &nameRef) const
    {
        auto *broker = self->pgoContext_.GetBroker();
        return broker == nullptr ? std::nullopt : broker->TryLookupProperty(hclass, nameRef);
    }

    std::optional<JSHClass *> TryResolveHClassRef(const ArkSteedHClassRef &hclassRef) const
    {
        auto *broker = self->pgoContext_.GetBroker();
        auto *hclass = broker == nullptr ? nullptr : broker->TryGetHClass(hclassRef);
        return hclass == nullptr ? std::nullopt : std::optional<JSHClass *>(hclass);
    }

    static bool IsSupportedNamedLoadAccessInfo(const PropertyAccessInfo &accessInfo)
    {
        if (accessInfo.IsStringReceiver()) {
            return accessInfo.IsStringLength();
        }
        if (accessInfo.IsTypedArrayLength()) {
            return accessInfo.mode == AccessMode::NAMED_LOAD && accessInfo.expectedHClass.IsSafeForCompile() &&
                !accessInfo.holderIsReceiver && accessInfo.hasProtoCell &&
                accessInfo.dependencies.canAssumeStableProtoChain;
        }
        if (accessInfo.mode != AccessMode::NAMED_LOAD || !accessInfo.IsDataField() ||
            (accessInfo.fieldRepresentation != AccessFieldRepresentation::TAGGED &&
             accessInfo.fieldRepresentation != AccessFieldRepresentation::UINT32) ||
            (accessInfo.fieldStorage != AccessFieldStorage::IN_OBJECT &&
             accessInfo.fieldStorage != AccessFieldStorage::PROPERTIES_ARRAY) ||
            !accessInfo.expectedHClass.IsSafeForCompile()) {
            return false;
        }
        return true;
    }

    std::optional<PropertyLookupResult> TryMakePropertyLookupResultFromAccessInfo(const PropertyAccessInfo &accessInfo,
                                                                                  JSHClass *holderHClass,
                                                                                  const ArkSteedNameRef &nameRef) const
    {
        std::optional<PropertyLookupResult> maybePlr = TryLookupPropertyInPGOHClass(holderHClass, nameRef);
        if (!maybePlr.has_value()) {
            return std::nullopt;
        }
        PropertyLookupResult plr = maybePlr.value();
        bool hasSameStorage = (accessInfo.fieldStorage == AccessFieldStorage::IN_OBJECT && plr.IsInlinedProps() &&
                               plr.GetOffset() == static_cast<uint32_t>(accessInfo.fieldOffset)) ||
                              (accessInfo.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY &&
                               !plr.IsInlinedProps() && plr.GetOffset() == accessInfo.fieldIndex);
        if (!plr.IsFound() || !plr.IsLocal() || plr.IsAccessor() || plr.IsFunction() || plr.IsLoadFromIterResult() ||
            plr.GetRepresentation() != Representation::TAGGED || !hasSameStorage) {
            return std::nullopt;
        }
        return plr;
    }

    std::optional<PropertyLookupResult> TryMakePropertyLookupResultFromAccessInfo(const PropertyAccessInfo &accessInfo,
                                                                                  JSHClass *holderHClass,
                                                                                  uint16_t constDataId) const
    {
        std::optional<ArkSteedNameRef> nameRef = TryGetNameRefFromConstDataId(constDataId);
        if (!nameRef.has_value()) {
            return std::nullopt;
        }
        return TryMakePropertyLookupResultFromAccessInfo(accessInfo, holderHClass, nameRef.value());
    }

    NamedLoadAccessInfoOpt TryConvertNamedLoadAccessInfo(const PropertyAccessInfo &accessInfo,
                                                         const ArkSteedNameRef &nameRef) const
    {
        if (!IsSupportedNamedLoadAccessInfo(accessInfo)) {
            return std::nullopt;
        }
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr) {
            return std::nullopt;
        }
        if (accessInfo.IsStringLength() || accessInfo.IsTypedArrayLength()) {
            auto receiverHClass = TryResolveHClassRef(accessInfo.expectedHClass);
            if (!receiverHClass.has_value()) {
                return std::nullopt;
            }
            NamedLoadAccessInfo result;
            result.receiverHClass = receiverHClass.value();
            result.lookupStartObjectHClasses = {receiverHClass.value()};
            result.lookupStartObjectHClassRefs = {accessInfo.expectedHClass};
            if (accessInfo.IsStringLength()) {
                result.isStringLength = true;
                return result;
            }
            if (!IsFixedLengthTypedArrayType(receiverHClass.value()->GetObjectType())) {
                return std::nullopt;
            }
            result.typedArrayLengthType = receiverHClass.value()->GetObjectType();
            result.typedArrayOnHeapMode = receiverHClass.value()->IsOnHeapFromBitField() ?
                OnHeapMode::ON_HEAP : OnHeapMode::NOT_ON_HEAP;
            result.hasStableProtoChain = true;
            return result;
        }
        ArkSteedObjectRef holderRef {};
        uint32_t holderHandleIndex = JitCompilationEnv::INVALID_HEAP_CONSTANT_INDEX;
        if (!accessInfo.holderIsReceiver) {
            if (!accessInfo.holder.IsSafeForCompile()) {
                return std::nullopt;
            }
            std::optional<uint32_t> recordedHolderHandleIndex = GetHeapConstantHandleIndex(accessInfo.holder);
            if (!recordedHolderHandleIndex.has_value()) {
                return std::nullopt;
            }
            holderRef = accessInfo.holder;
            holderHandleIndex = recordedHolderHandleIndex.value();
        }

        std::optional<JSHClass *> receiverHClass = TryResolveHClassRef(accessInfo.expectedHClass);
        if (!receiverHClass.has_value()) {
            return std::nullopt;
        }
        JSHClass *holderHClass = receiverHClass.value();
        uint32_t holderDepth = 0;
        std::vector<JSHClass *> expectedPrototypeHClasses;
        std::vector<ArkSteedHClassRef> expectedPrototypeHClassRefs;
        if (!accessInfo.holderIsReceiver) {
            std::optional<JSHClass *> holder = TryResolveHClassRef(accessInfo.fieldOwnerHClass);
            if (!holder.has_value()) {
                return std::nullopt;
            }
            holderHClass = holder.value();
            if (!broker->TryGetPrototypeHClasses(accessInfo.expectedHClass, accessInfo.fieldOwnerHClass,
                                                 &expectedPrototypeHClassRefs)) {
                return std::nullopt;
            }
            for (const auto &ref : expectedPrototypeHClassRefs) {
                auto hclass = TryResolveHClassRef(ref);
                if (!hclass.has_value()) {
                    return std::nullopt;
                }
                expectedPrototypeHClasses.push_back(*hclass);
            }
            holderDepth = expectedPrototypeHClasses.size();
        }
        bool isJSArrayLength = accessInfo.fieldRepresentation == AccessFieldRepresentation::UINT32;
        if (isJSArrayLength && (!accessInfo.holderIsReceiver || !holderHClass->IsJSArray() ||
            accessInfo.fieldStorage != AccessFieldStorage::IN_OBJECT ||
            accessInfo.fieldOffset != JSArray::LENGTH_OFFSET)) {
            return std::nullopt;
        }
        std::optional<PropertyLookupResult> plr = isJSArrayLength ? PropertyLookupResult() :
            TryMakePropertyLookupResultFromAccessInfo(accessInfo, holderHClass, nameRef);
        if (!plr.has_value()) {
            return std::nullopt;
        }
        bool hasStableProtoChain = holderDepth > 0 && accessInfo.dependencies.canAssumeStableProtoChain;
        NamedLoadAccessInfo result {
            .receiverHClass = receiverHClass.value(),
            .holderHClass = holderHClass,
            .holderRef = holderRef,
            .holderHandleIndex = holderHandleIndex,
            .lookupStartObjectHClasses = {receiverHClass.value()},
            .lookupStartObjectHClassRefs = {accessInfo.expectedHClass},
            .expectedPrototypeHClasses = std::move(expectedPrototypeHClasses),
            .expectedPrototypeHClassRefs = std::move(expectedPrototypeHClassRefs),
            .plr = plr.value(),
            .holderDepth = holderDepth,
            .isConst = false,
            .isJSArrayLength = isJSArrayLength,
            .canAssumeStableHClasses = accessInfo.dependencies.canAssumeStableHClass,
            .hasStableProtoChain = hasStableProtoChain,
        };
        return result;
    }

    NamedLoadAccessInfoOpt TryConvertNamedLoadAccessInfo(const PropertyAccessInfo &accessInfo,
                                                         uint16_t constDataId) const
    {
        std::optional<ArkSteedNameRef> nameRef = TryGetNameRefFromConstDataId(constDataId);
        if (!nameRef.has_value()) {
            return std::nullopt;
        }
        return TryConvertNamedLoadAccessInfo(accessInfo, nameRef.value());
    }

    static bool HasSameLoadFieldAccess(const NamedLoadAccessInfo &lhs, const NamedLoadAccessInfo &rhs)
    {
        if (lhs.isStringLength != rhs.isStringLength || lhs.isJSArrayLength != rhs.isJSArrayLength ||
            lhs.typedArrayLengthType != rhs.typedArrayLengthType ||
            lhs.typedArrayOnHeapMode != rhs.typedArrayOnHeapMode ||
            lhs.plr.GetData() != rhs.plr.GetData() || lhs.isConst != rhs.isConst ||
            lhs.holderDepth != rhs.holderDepth) {
            return false;
        }
        if (lhs.holderDepth == 0) {
            return true;
        }
        return lhs.holderHClass == rhs.holderHClass && lhs.holderHandleIndex == rhs.holderHandleIndex &&
               lhs.expectedPrototypeHClasses == rhs.expectedPrototypeHClasses;
    }

    static bool AppendHClassIfMissing(std::vector<JSHClass *> *hclasses, std::vector<ArkSteedHClassRef> *hclassRefs,
                                      JSHClass *hclass, const ArkSteedHClassRef &hclassRef)
    {
        ASSERT(hclasses != nullptr && hclassRefs != nullptr);
        ASSERT(hclasses->size() == hclassRefs->size());
        if (hclass == nullptr || !hclassRef.IsSafeForCompile()) {
            return false;
        }
        if (std::any_of(hclassRefs->begin(), hclassRefs->end(),
                        [&hclassRef](const ArkSteedHClassRef &existing) { return existing.Equals(hclassRef); })) {
            return true;
        }
        hclasses->push_back(hclass);
        hclassRefs->push_back(hclassRef);
        return true;
    }

    NamedLoadAccessInfosOpt TryGetLoadObjByNameAccessInfos(const PropertyAccessSet &accessSet,
                                                           const ArkSteedNameRef &nameRef) const
    {
        std::vector<NamedLoadAccessInfo> result;
        for (uint32_t i = 0; i < accessSet.caseCount && i < accessSet.cases.size(); ++i) {
            NamedLoadAccessInfoOpt accessInfo = TryConvertNamedLoadAccessInfo(accessSet.cases[i], nameRef);
            if (!accessInfo.has_value()) {
                return std::nullopt;
            }

            bool merged = false;
            for (NamedLoadAccessInfo &existing : result) {
                if (!HasSameLoadFieldAccess(existing, accessInfo.value())) {
                    continue;
                }
                ASSERT(accessInfo->lookupStartObjectHClasses.size() == accessInfo->lookupStartObjectHClassRefs.size());
                for (uint32_t i = 0; i < accessInfo->lookupStartObjectHClasses.size(); ++i) {
                    if (!AppendHClassIfMissing(
                            &existing.lookupStartObjectHClasses, &existing.lookupStartObjectHClassRefs,
                            accessInfo->lookupStartObjectHClasses[i], accessInfo->lookupStartObjectHClassRefs[i])) {
                        return std::nullopt;
                    }
                }
                existing.canAssumeStableHClasses =
                    existing.canAssumeStableHClasses && accessInfo->canAssumeStableHClasses;
                existing.hasStableProtoChain = existing.hasStableProtoChain && accessInfo->hasStableProtoChain;
                merged = true;
                break;
            }
            if (!merged) {
                result.push_back(std::move(accessInfo.value()));
            }
        }
        if (result.empty()) {
            return std::nullopt;
        }
        return result;
    }

    NamedLoadAccessInfosOpt TryGetLoadObjByNameAccessInfos(const PropertyAccessSet &accessSet,
                                                           uint16_t constDataId) const
    {
        std::optional<ArkSteedNameRef> nameRef = TryGetNameRefFromConstDataId(constDataId);
        if (!nameRef.has_value()) {
            return std::nullopt;
        }
        return TryGetLoadObjByNameAccessInfos(accessSet, nameRef.value());
    }
    std::optional<int32_t> TryGetInt32Value(ValueVertex *value) const
    {
        if (value == nullptr) {
            return std::nullopt;
        }
        if (auto *constant = value->TryCast<Int32ConstantVertex>()) {
            return constant->GetValue();
        }
        if (auto *constant = value->TryCast<TaggedConstantVertex>()) {
            JSTaggedValue tagged(constant->GetValue());
            return tagged.IsInt() ? std::optional<int32_t>(tagged.GetInt()) : std::nullopt;
        }
        return std::nullopt;
    }

    // Returns the double value of a double constant operand (a Float64ConstantVertex, or a
    // TaggedConstantVertex holding a tagged double). Int constants return nullopt so that int
    // DIV/MOD are not folded through the Float64 path.
    std::optional<double> TryGetFloat64Value(ValueVertex *value) const
    {
        if (value == nullptr) {
            return std::nullopt;
        }
        if (auto *constant = value->TryCast<Float64ConstantVertex>()) {
            return constant->GetValue();
        }
        if (auto *constant = value->TryCast<TaggedConstantVertex>()) {
            JSTaggedValue tagged(constant->GetValue());
            return tagged.IsDouble() ? std::optional<double>(tagged.GetDouble()) : std::nullopt;
        }
        return std::nullopt;
    }

    ValueVertex *BuildTaggedIntToI32(ValueVertex *value, UseRepresentation use = UseRepresentation::INT32)
    {
        value->MaybeRecordUseReprHint(use);
        if (std::optional<int32_t> constant = TryGetInt32Value(value)) {
            return self->graph_->GetInt32Constant(*constant);
        }
        if (ValueVertex *alternative = compileInfoFacts_->TryGetAlternative(value, AlternativeNodes::Kind::INT32)) {
            return alternative;
        }
        ValueVertex *i32 = self->NewVertex<TaggedIntToI32Vertex>(compileInfoFacts_, currentBlock, {value});
        compileInfoFacts_->SetAlternative(value, AlternativeNodes::Kind::INT32, i32);
        return i32;
    }

    ValueVertex *BuildCheckedTaggedIntToI32(ValueVertex *value, UseRepresentation use = UseRepresentation::INT32)
    {
        value->MaybeRecordUseReprHint(use);
        if (std::optional<int32_t> constant = TryGetInt32Value(value)) {
            return self->graph_->GetInt32Constant(*constant);
        }
        if (ValueVertex *alternative = compileInfoFacts_->TryGetAlternative(value, AlternativeNodes::Kind::INT32)) {
            return alternative;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            return BuildTaggedIntToI32(value);
        }
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<CheckedTaggedIntToI32Vertex>(inputs);
        return VertexBuilder<CheckedTaggedIntToI32Vertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<CheckedTaggedIntToI32Vertex>(currentBlock, inputs, self->chunk_,
                                                                        self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](CheckedTaggedIntToI32Vertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](CheckedTaggedIntToI32Vertex *i32) {
                compileInfoFacts_->UpdateInfoFor(value, [i32](NodeInfo &info) {
                    info.IntersectType(NodeInfo::NodeType::INT);
                    info.GetAlternatives().Set(AlternativeNodes::Kind::INT32, i32);
                });
            })
            .Build();
    }

    ValueVertex *BuildCheckedTaggedString(ValueVertex *value)
    {
        if (ValueVertex *checked = compileInfoFacts_->TryGetAlternative(value, AlternativeNodes::Kind::CHECKED_VALUE)) {
            return checked;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::STRING)) {
            return value;
        }
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<CheckedTaggedStringVertex>(inputs);
        return VertexBuilder<CheckedTaggedStringVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<CheckedTaggedStringVertex>(currentBlock, inputs, self->chunk_,
                                                                      self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](CheckedTaggedStringVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](CheckedTaggedStringVertex *checked) {
                compileInfoFacts_->UpdateInfoFor(value, [checked](NodeInfo &info) {
                    info.IntersectType(NodeInfo::NodeType::STRING);
                    info.GetAlternatives().Set(AlternativeNodes::Kind::CHECKED_VALUE, checked);
                });
                compileInfoFacts_->EnsureType(checked, NodeInfo::NodeType::STRING);
            })
            .Build();
    }

    void BuildDeoptIfNotNumber(ValueVertex *value)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NUMBER)) {
            return;
        }
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<DeoptIfNotNumberVertex>(inputs);
        VertexBuilder<DeoptIfNotNumberVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<DeoptIfNotNumberVertex>(currentBlock, inputs, self->chunk_,
                                                                   self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](DeoptIfNotNumberVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](DeoptIfNotNumberVertex *) {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::NUMBER);
            })
            .Build();
    }

    void BuildDeoptIfNotBoolean(ValueVertex *value)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::BOOLEAN)) {
            return;
        }
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<DeoptIfNotBooleanVertex>(inputs);
        VertexBuilder<DeoptIfNotBooleanVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<DeoptIfNotBooleanVertex>(currentBlock, inputs, self->chunk_,
                                                                    self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](DeoptIfNotBooleanVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](DeoptIfNotBooleanVertex *) {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::BOOLEAN);
            })
            .Build();
    }

    void BuildDeoptIfNotBigInt(ValueVertex *value)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::BIGINT)) {
            return;
        }
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<DeoptIfNotBigIntVertex>(inputs);
        VertexBuilder<DeoptIfNotBigIntVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<DeoptIfNotBigIntVertex>(currentBlock, inputs, self->chunk_,
                                                                   self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](DeoptIfNotBigIntVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](DeoptIfNotBigIntVertex *) {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::BIGINT);
            })
            .Build();
    }

    void BuildDeoptIfNotUndefinedOrNull(ValueVertex *value)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NULL_OR_UNDEFINED)) {
            return;
        }
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<DeoptIfNotUndefinedOrNullVertex>(inputs);
        VertexBuilder<DeoptIfNotUndefinedOrNullVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<DeoptIfNotUndefinedOrNullVertex>(currentBlock, inputs, self->chunk_,
                                                                            self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](DeoptIfNotUndefinedOrNullVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](DeoptIfNotUndefinedOrNullVertex *) {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::NULL_OR_UNDEFINED);
            })
            .Build();
    }

    ValueVertex *BuildNumberToStringCall(ValueVertex *value)
    {
        return BuildThrowableNode<NumberToStringVertex>(std::initializer_list<ValueVertex *> {value}, true, false, true);
    }

    ValueVertex *BuildNumberToString(ValueVertex *value)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::STRING)) {
            return value;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NUMBER)) {
            ValueVertex *result = BuildNumberToStringCall(value);
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::STRING);
            return result;
        }

        ValueVertex *result = BuildSelect<BranchIfTaggedStringVertex>(
            {value}, self->AccIndex(),
            [&]() -> ValueVertex * {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::STRING);
                return value;
            },
            [&]() -> ValueVertex * {
                BuildDeoptIfNotNumber(value);
                ValueVertex *numberResult = BuildNumberToStringCall(value);
                compileInfoFacts_->EnsureType(numberResult, NodeInfo::NodeType::STRING);
                return numberResult;
            });
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::STRING);
        return result;
    }

    ValueVertex *BuildTaggedI32Result(ValueVertex *rawResult)
    {
        ValueVertex *taggedResult = self->NewVertex<I32ToTaggedIntVertex>(compileInfoFacts_, currentBlock, {rawResult});
        compileInfoFacts_->UpdateInfoFor(taggedResult, [rawResult](NodeInfo &info) {
            info.IntersectType(NodeInfo::NodeType::INT);
            info.GetAlternatives().Set(AlternativeNodes::Kind::INT32, rawResult);
        });
        return taggedResult;
    }

    ValueVertex *BuildI32WithOverflowTagged(BinaryOpKind kind, ValueVertex *left, ValueVertex *right)
    {
        ValueVertex *leftI32 = BuildTaggedIntToI32(left);
        ValueVertex *rightI32 = BuildTaggedIntToI32(right);
        ValueVertex *rawResult = BuildI32BinOpWithOverflow(kind, leftI32, rightI32);
        ASSERT(rawResult != nullptr);
        return BuildTaggedI32Result(rawResult);
    }

    ValueVertex *BuildI32BinOpValue(BinaryOpKind kind, ValueVertex *leftI32, ValueVertex *rightI32)
    {
        auto inputs = {leftI32, rightI32};
        switch (kind) {
            case BinaryOpKind::ADD:
                return self->NewVertex<I32AddVertex>(compileInfoFacts_, currentBlock, inputs);
            case BinaryOpKind::SUB:
                return self->NewVertex<I32SubVertex>(compileInfoFacts_, currentBlock, inputs);
            case BinaryOpKind::MUL:
                return self->NewVertex<I32MulVertex>(compileInfoFacts_, currentBlock, inputs);
            case BinaryOpKind::DIV:
                return self->NewVertex<I32DivVertex>(compileInfoFacts_, currentBlock, inputs);
            default:
                return nullptr;
        }
    }

    ValueVertex *BuildI32TaggedBinOpValue(BinaryOpKind kind, ValueVertex *leftI32, ValueVertex *rightI32)
    {
        ValueVertex *rawResult = BuildI32BinOpValue(kind, leftI32, rightI32);
        ASSERT(rawResult != nullptr);
        return BuildTaggedI32Result(rawResult);
    }

    template <class VertexT, class... Args>
    ValueVertex *BuildCheckedI32Arithmetic(std::initializer_list<ValueVertex *> operands, Args... args)
    {
        static_assert(std::is_same_v<VertexT, I32AddWithOverflowVertex> ||
                      std::is_same_v<VertexT, I32SubWithOverflowVertex> ||
                      std::is_same_v<VertexT, I32MulWithOverflowVertex> ||
                      std::is_same_v<VertexT, I32DivWithOverflowVertex> ||
                      std::is_same_v<VertexT, CheckedI32ModVertex> ||
                      std::is_same_v<VertexT, I32DivByConstWithCheckVertex> ||
                      std::is_same_v<VertexT, I32IncWithOverflowVertex> ||
                      std::is_same_v<VertexT, I32DecWithOverflowVertex> ||
            std::is_same_v<VertexT, I32NegWithOverflowVertex>);
        auto query = MakeCseQuery<VertexT>(operands, args...);
        auto factory = [&]() {
            return self->NewVertexImpl<VertexT>(currentBlock, operands, self->chunk_,
                                                self->preproc_->GetBytecodeOffset(currentBcIndex), args...);
        };
        return VertexBuilder<VertexT>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Allocate the original arithmetic operation with unchanged operands.
            .CreateWith(factory)
            // Attach the current operation's eager snapshot before CSE publication.
            .WithEagerDeoptState([this](VertexT *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(currentBcIndex));
            })
            .Build();
    }

    ValueVertex *BuildI32BinOpWithOverflow(BinaryOpKind kind, ValueVertex *leftI32, ValueVertex *rightI32)
    {
        switch (kind) {
            case BinaryOpKind::ADD:
                return BuildCheckedI32Arithmetic<I32AddWithOverflowVertex>({leftI32, rightI32});
            case BinaryOpKind::SUB:
                return BuildCheckedI32Arithmetic<I32SubWithOverflowVertex>({leftI32, rightI32});
            case BinaryOpKind::MUL:
                return BuildCheckedI32Arithmetic<I32MulWithOverflowVertex>({leftI32, rightI32});
            case BinaryOpKind::DIV:
                return BuildCheckedI32Arithmetic<I32DivWithOverflowVertex>({leftI32, rightI32});
            case BinaryOpKind::MOD:
                return BuildCheckedI32Arithmetic<CheckedI32ModVertex>({leftI32, rightI32});
            default:
                return nullptr;
        }
    }

    struct SignedDivisorMagic {
        int32_t magic;
        uint32_t shift;
    };

    static SignedDivisorMagic ComputeSignedDivisorMagic(int32_t divisor)
    {
        ASSERT(divisor <= -2 || divisor >= 2);
        constexpr uint32_t BIT_WIDTH = 32;
        uint64_t highOne = 1ULL << (BIT_WIDTH - 1U);
        uint64_t ad =
            divisor < 0 ? static_cast<uint64_t>(-static_cast<int64_t>(divisor)) : static_cast<uint64_t>(divisor);
        uint64_t divisorBits = static_cast<uint64_t>(static_cast<int64_t>(divisor));
        uint64_t t = highOne + (divisorBits >> 63U);
        uint64_t anc = t - 1U - t % ad;
        int64_t p = BIT_WIDTH - 1U;
        uint64_t q1 = highOne / anc;
        uint64_t r1 = highOne - q1 * anc;
        uint64_t q2 = highOne / ad;
        uint64_t r2 = highOne - q2 * ad;
        uint64_t delta = 0U;

        do {
            ++p;
            q1 *= 2U;
            r1 *= 2U;
            if (r1 >= anc) {
                ++q1;
                r1 -= anc;
            }
            q2 *= 2U;
            r2 *= 2U;
            if (r2 >= ad) {
                ++q2;
                r2 -= ad;
            }
            delta = ad - r2;
        } while (q1 < delta || (q1 == delta && r1 == 0));

        int64_t magic = static_cast<int64_t>(q2) + 1;
        if (divisor < 0) {
            magic = -magic;
        }
        return {static_cast<int32_t>(magic), static_cast<uint32_t>(p - BIT_WIDTH)};
    }

    ValueVertex *BuildI32Operand(ValueVertex *value, bool knownInt)
    {
        return knownInt ? BuildTaggedIntToI32(value) : BuildCheckedTaggedIntToI32(value);
    }

    ValueVertex *TryReuseKnownIntOperand(ValueVertex *value, bool knownInt)
    {
        if (!knownInt) {
            return nullptr;
        }
        compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::INT);
        return value;
    }

    ValueVertex *BuildI32DivByConstWithCheckTagged(ValueVertex *left, bool leftKnownInt, int32_t divisor)
    {
        SignedDivisorMagic magic = ComputeSignedDivisorMagic(divisor);
        ValueVertex *leftI32 = BuildI32Operand(left, leftKnownInt);
        ValueVertex *rawResult = BuildCheckedI32Arithmetic<I32DivByConstWithCheckVertex>(
            {leftI32}, divisor, magic.magic, magic.shift);
        return BuildTaggedI32Result(rawResult);
    }

    void BuildDeoptIfInt32Condition(ValueVertex *leftI32, ValueVertex *rightI32, Condition condition,
                                    kungfu::DeoptType deoptType)
    {
        BuildEagerCseNode<DeoptIfInt32ConditionVertex>(
            currentBcIndex, std::initializer_list<ValueVertex *> {leftI32, rightI32}, condition, deoptType);
    }

    void BuildDeoptIfFloat64Condition(ValueVertex *leftF64, ValueVertex *rightF64, Condition condition,
                                      kungfu::DeoptType deoptType)
    {
        BuildEagerCseNode<DeoptIfFloat64ConditionVertex>(
            currentBcIndex, std::initializer_list<ValueVertex *> {leftF64, rightF64}, condition, deoptType);
    }

    ValueVertex *BuildTaggedIntConstant(int32_t value)
    {
        ValueVertex *constant = self->graph_->GetTaggedConstant(JSTaggedValue(value).GetRawData());
        compileInfoFacts_->EnsureType(constant, NodeInfo::NodeType::INT);
        return constant;
    }

    ValueVertex *TryBuildI32MulByZeroReduction(ValueVertex *value, bool valueKnownInt)
    {
        if (std::optional<int32_t> constant = TryGetInt32Value(value)) {
            if (*constant < 0) {
                return nullptr;
            }
            return BuildTaggedIntConstant(0);
        }

        ValueVertex *valueI32 = BuildI32Operand(value, valueKnownInt);
        BuildDeoptIfInt32Condition(valueI32, self->graph_->GetInt32Constant(0), Condition::LESS_THAN,
                                   kungfu::DeoptType::PRODUCTISNEGATIVEZERO);
        return BuildTaggedIntConstant(0);
    }

    ValueVertex *TryBuildI32DivByMinusOneReduction(ValueVertex *value, bool valueKnownInt)
    {
        std::optional<int32_t> constant = TryGetInt32Value(value);
        if (constant.has_value() && *constant == 0) {
            return nullptr;
        }

        ValueVertex *valueI32 = BuildI32Operand(value, valueKnownInt);
        ValueVertex *zeroI32 = self->graph_->GetInt32Constant(0);
        if (!constant.has_value()) {
            BuildDeoptIfInt32Condition(valueI32, zeroI32, Condition::EQUAL, kungfu::DeoptType::DIVZERO2);
        }
        ValueVertex *rawResult = BuildI32BinOpWithOverflow(BinaryOpKind::SUB, zeroI32, valueI32);
        return BuildTaggedI32Result(rawResult);
    }

    ValueVertex *TryBuildI32ModByOneReduction(ValueVertex *left, bool leftKnownInt, int32_t divisor)
    {
        ASSERT(divisor == 1 || divisor == -1);

        std::optional<int32_t> leftValue = TryGetInt32Value(left);
        if (leftValue.has_value()) {
            if (*leftValue < 0 || (divisor == -1 && *leftValue == std::numeric_limits<int32_t>::min())) {
                return nullptr;
            }
            return BuildTaggedIntConstant(0);
        }

        ValueVertex *leftI32 = BuildI32Operand(left, leftKnownInt);
        if (divisor == -1) {
            BuildDeoptIfInt32Condition(leftI32, self->graph_->GetInt32Constant(std::numeric_limits<int32_t>::min()),
                                       Condition::EQUAL, kungfu::DeoptType::INT32OVERFLOW1);
        }
        BuildDeoptIfInt32Condition(leftI32, self->graph_->GetInt32Constant(0), Condition::LESS_THAN,
                                   kungfu::DeoptType::REMAINDERISNEGATIVEZERO);
        return BuildTaggedIntConstant(0);
    }

    ValueVertex *TryBuildI32RightConstantReduction(BinaryOpKind kind, ValueVertex *left, bool leftKnownInt,
                                                   int32_t rightValue)
    {
        switch (kind) {
            case BinaryOpKind::ADD:
                if (rightValue == 1) {
                    // x + 1 -> ++x.
                    return BuildIntUnaryOp(CommonStubID::Inc, left, leftKnownInt);
                }
                if (rightValue == 0) {
                    // x + 0 -> x.
                    return TryReuseKnownIntOperand(left, leftKnownInt);
                }
                break;
            case BinaryOpKind::SUB:
                if (rightValue == 1) {
                    // x - 1 -> --x.
                    return BuildIntUnaryOp(CommonStubID::Dec, left, leftKnownInt);
                }
                if (rightValue == 0) {
                    // x - 0 -> x.
                    return TryReuseKnownIntOperand(left, leftKnownInt);
                }
                break;
            case BinaryOpKind::MUL:
                if (rightValue == 0) {
                    // x * 0 -> 0, guarding against -0.
                    return TryBuildI32MulByZeroReduction(left, leftKnownInt);
                }
                if (rightValue == 1) {
                    // x * 1 -> x.
                    return TryReuseKnownIntOperand(left, leftKnownInt);
                }
                break;
            case BinaryOpKind::DIV:
                if (rightValue == -1) {
                    // x / -1 -> -x, guarding zero and overflow.
                    return TryBuildI32DivByMinusOneReduction(left, leftKnownInt);
                }
                if (rightValue == 1) {
                    // x / 1 -> x.
                    return TryReuseKnownIntOperand(left, leftKnownInt);
                }
                if (rightValue != 0) {
                    // x / c -> checked constant-divisor path.
                    return BuildI32DivByConstWithCheckTagged(left, leftKnownInt, rightValue);
                }
                break;
            case BinaryOpKind::MOD:
                if (rightValue == 1 || rightValue == -1) {
                    // x % +/-1 -> 0, guarding -0 and overflow.
                    return TryBuildI32ModByOneReduction(left, leftKnownInt, rightValue);
                }
                break;
            default:
                break;
        }
        return nullptr;
    }

    ValueVertex *TryBuildI32LeftConstantReduction(BinaryOpKind kind, int32_t leftValue, ValueVertex *right,
                                                  bool rightKnownInt)
    {
        switch (kind) {
            case BinaryOpKind::ADD:
                if (leftValue == 1) {
                    // 1 + x -> ++x.
                    return BuildIntUnaryOp(CommonStubID::Inc, right, rightKnownInt);
                }
                if (leftValue == 0) {
                    // 0 + x -> x.
                    return TryReuseKnownIntOperand(right, rightKnownInt);
                }
                break;
            case BinaryOpKind::MUL:
                if (leftValue == 0) {
                    // 0 * x -> 0, guarding against -0.
                    return TryBuildI32MulByZeroReduction(right, rightKnownInt);
                }
                if (leftValue == 1) {
                    // 1 * x -> x.
                    return TryReuseKnownIntOperand(right, rightKnownInt);
                }
                break;
            default:
                break;
        }
        return nullptr;
    }

    ValueVertex *TryBuildI32BinaryReduction(BinaryOpKind kind, ValueVertex *left, ValueVertex *right, bool leftKnownInt,
                                            bool rightKnownInt)
    {
        if (std::optional<int32_t> rightValue = TryGetInt32Value(right)) {
            if (ValueVertex *reduced = TryBuildI32RightConstantReduction(kind, left, leftKnownInt, *rightValue)) {
                return reduced;
            }
        }

        if (std::optional<int32_t> leftValue = TryGetInt32Value(left)) {
            if (ValueVertex *reduced = TryBuildI32LeftConstantReduction(kind, *leftValue, right, rightKnownInt)) {
                return reduced;
            }
        }
        return nullptr;
    }

    ValueVertex *BuildI32BinOp(BinaryOpKind kind, ValueVertex *left, ValueVertex *right)
    {
        ASSERT(SupportsI32CheckedBinOp(kind));

        bool leftKnownInt = compileInfoFacts_->CheckType(left, NodeInfo::NodeType::INT);
        bool rightKnownInt = compileInfoFacts_->CheckType(right, NodeInfo::NodeType::INT);
        return BuildI32CheckedBinOp(kind, left, right, leftKnownInt, rightKnownInt);
    }

    ValueVertex *BuildI32CheckedBinOp(BinaryOpKind kind, ValueVertex *left, ValueVertex *right, bool leftKnownInt,
                                      bool rightKnownInt)
    {
        ASSERT(SupportsI32CheckedBinOp(kind));

        bool leftIsConst = TryGetInt32Value(left).has_value();
        bool rightIsConst = TryGetInt32Value(right).has_value();
        if (leftIsConst || rightIsConst) {
            if (ValueVertex *reduced = TryBuildI32BinaryReduction(kind, left, right, leftKnownInt, rightKnownInt)) {
                return reduced;
            }
        }

        if (leftKnownInt && rightKnownInt) {
            return BuildI32WithOverflowTagged(kind, left, right);
        }

        ValueVertex *leftI32 = leftKnownInt ? BuildTaggedIntToI32(left) : BuildCheckedTaggedIntToI32(left);
        ValueVertex *rightI32 = rightKnownInt ? BuildTaggedIntToI32(right) : BuildCheckedTaggedIntToI32(right);
        ValueVertex *rawResult = BuildI32BinOpWithOverflow(kind, leftI32, rightI32);
        ASSERT(rawResult != nullptr);
        return BuildTaggedI32Result(rawResult);
    }

    ValueVertex *TryBuildProvenIntBinOp(BinaryOpKind kind, ValueVertex *left, ValueVertex *right)
    {
        if (!SupportsI32CheckedBinOp(kind)) {
            return nullptr;
        }
        bool leftKnownInt = compileInfoFacts_->CheckType(left, NodeInfo::NodeType::INT);
        bool rightKnownInt = compileInfoFacts_->CheckType(right, NodeInfo::NodeType::INT);
        if (!leftKnownInt || !rightKnownInt) {
            return nullptr;
        }
        return BuildI32BinOp(kind, left, right);
    }

    ValueVertex *BuildCheckedNumberToF64(ValueVertex *value, UseRepresentation use = UseRepresentation::FLOAT64)
    {
        value->MaybeRecordUseReprHint(use);
        if (ValueVertex *alternative =
                compileInfoFacts_->TryGetAlternative(value, AlternativeNodes::Kind::HOLEY_FLOAT64)) {
            return alternative;
        }
        if (std::optional<double> constant = TryGetFloat64Value(value)) {
            return self->graph_->GetFloat64Constant(*constant);
        }
        if (std::optional<int32_t> constant = TryGetInt32Value(value)) {
            return self->graph_->GetFloat64Constant(static_cast<double>(*constant));
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            ValueVertex *i32 = BuildTaggedIntToI32(value, UseRepresentation::INT32);
            ValueVertex *f64 = self->NewVertex<I32ToF64Vertex>(compileInfoFacts_, currentBlock,
                                                               std::initializer_list<ValueVertex *> {i32});
            compileInfoFacts_->SetAlternative(value, AlternativeNodes::Kind::HOLEY_FLOAT64, f64);
            return f64;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::DOUBLE)) {
            ValueVertex *f64 = self->NewVertex<TaggedDoubleToF64Vertex>(compileInfoFacts_, currentBlock, {value});
            compileInfoFacts_->SetAlternative(value, AlternativeNodes::Kind::HOLEY_FLOAT64, f64);
            return f64;
        }
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::NUMBER)) {
            ValueVertex *f64 = self->NewVertex<TaggedNumberToF64Vertex>(compileInfoFacts_, currentBlock, {value});
            compileInfoFacts_->SetAlternative(value, AlternativeNodes::Kind::HOLEY_FLOAT64, f64);
            return f64;
        }
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<CheckedNumberToF64Vertex>(inputs);
        return VertexBuilder<CheckedNumberToF64Vertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<CheckedNumberToF64Vertex>(currentBlock, inputs, self->chunk_,
                                                                     self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](CheckedNumberToF64Vertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](CheckedNumberToF64Vertex *f64) {
                compileInfoFacts_->UpdateInfoFor(value, [f64](NodeInfo &info) {
                    info.IntersectType(NodeInfo::NodeType::NUMBER);
                    info.GetAlternatives().Set(AlternativeNodes::Kind::HOLEY_FLOAT64, f64);
                });
            })
            .Build();
    }

    ValueVertex *BuildF64BinOpValue(BinaryOpKind kind, ValueVertex *leftF64, ValueVertex *rightF64)
    {
        auto inputs = {leftF64, rightF64};
        switch (kind) {
            case BinaryOpKind::ADD:
                return self->NewVertex<F64AddVertex>(compileInfoFacts_, currentBlock, inputs);
            case BinaryOpKind::SUB:
                return self->NewVertex<F64SubVertex>(compileInfoFacts_, currentBlock, inputs);
            case BinaryOpKind::MUL:
                return self->NewVertex<F64MulVertex>(compileInfoFacts_, currentBlock, inputs);
            case BinaryOpKind::DIV:
                return self->NewVertex<F64DivVertex>(compileInfoFacts_, currentBlock, inputs);
            default:
                return nullptr;
        }
    }

    bool IsPositiveZero(ValueVertex *value) const
    {
        auto *constant = value->TryCast<Float64ConstantVertex>();
        return constant != nullptr && constant->GetValue() == 0.0 && !std::signbit(constant->GetValue());
    }

    bool IsNegativeZero(ValueVertex *value) const
    {
        auto *constant = value->TryCast<Float64ConstantVertex>();
        return constant != nullptr && constant->GetValue() == 0.0 && std::signbit(constant->GetValue());
    }

    bool IsFloat64One(ValueVertex *value) const
    {
        auto *constant = value->TryCast<Float64ConstantVertex>();
        return constant != nullptr && constant->GetValue() == 1.0;
    }

    ValueVertex *BuildTaggedF64Value(ValueVertex *rawResult)
    {
        ValueVertex *taggedResult =
            self->NewVertex<F64ToTaggedDoubleVertex>(compileInfoFacts_, currentBlock, {rawResult});
        compileInfoFacts_->UpdateInfoFor(taggedResult, [rawResult](NodeInfo &info) {
            info.IntersectType(NodeInfo::NodeType::DOUBLE);
            info.GetAlternatives().Set(AlternativeNodes::Kind::HOLEY_FLOAT64, rawResult);
        });
        return taggedResult;
    }

    ValueVertex *TryBuildF64Identity(BinaryOpKind kind, ValueVertex *leftF64, ValueVertex *rightF64)
    {
        switch (kind) {
            case BinaryOpKind::ADD:
                if (IsNegativeZero(rightF64)) {
                    return BuildTaggedF64Value(leftF64);
                }
                break;
            case BinaryOpKind::SUB:
                if (IsPositiveZero(rightF64)) {
                    return BuildTaggedF64Value(leftF64);
                }
                break;
            case BinaryOpKind::MUL:
            case BinaryOpKind::DIV:
                if (IsFloat64One(rightF64)) {
                    return BuildTaggedF64Value(leftF64);
                }
                break;
            default:
                break;
        }
        return nullptr;
    }

    ValueVertex *BuildF64TaggedBinOpValue(BinaryOpKind kind, ValueVertex *leftF64, ValueVertex *rightF64)
    {
        if (ValueVertex *identity = TryBuildF64Identity(kind, leftF64, rightF64)) {
            return identity;
        }
        ValueVertex *rawResult = BuildF64BinOpValue(kind, leftF64, rightF64);
        if (rawResult == nullptr) {
            return nullptr;
        }
        return BuildTaggedF64Value(rawResult);
    }

    ValueVertex *TryReuseDoubleIdentity(BinaryOpKind kind, ValueVertex *left, ValueVertex *right)
    {
        if (!compileInfoFacts_->CheckType(left, NodeInfo::NodeType::DOUBLE)) {
            return nullptr;
        }
        std::optional<double> constant = TryGetFloat64Value(right);
        if (!constant.has_value()) {
            if (std::optional<int32_t> integer = TryGetInt32Value(right)) {
                constant = static_cast<double>(*integer);
            }
        }
        if (!constant.has_value()) {
            return nullptr;
        }
        switch (kind) {
            case BinaryOpKind::ADD:
                return *constant == 0.0 && std::signbit(*constant) ? left : nullptr;
            case BinaryOpKind::SUB:
                return *constant == 0.0 && !std::signbit(*constant) ? left : nullptr;
            case BinaryOpKind::MUL:
            case BinaryOpKind::DIV:
                return *constant == 1.0 ? left : nullptr;
            default:
                return nullptr;
        }
    }

    ValueVertex *BuildF64NumberBinOp(BinaryOpKind kind, ValueVertex *left, ValueVertex *right)
    {
        ASSERT(SupportsF64BinOp(kind));
        if (ValueVertex *identity = TryReuseDoubleIdentity(kind, left, right)) {
            return identity;
        }
        ValueVertex *leftF64 = BuildCheckedNumberToF64(left);
        ValueVertex *rightF64 = BuildCheckedNumberToF64(right);
        ValueVertex *taggedResult = BuildF64TaggedBinOpValue(kind, leftF64, rightF64);
        ASSERT(taggedResult != nullptr);
        return taggedResult;
    }

    ValueVertex *BuildCheckedNonNegativeI32ToTaggedInt(ValueVertex *rawResult)
    {
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {rawResult};
        auto query = MakeCseQuery<CheckedNonNegativeI32ToTaggedIntVertex>(inputs);
        return VertexBuilder<CheckedNonNegativeI32ToTaggedIntVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<CheckedNonNegativeI32ToTaggedIntVertex>(
                    currentBlock, inputs, self->chunk_, self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](CheckedNonNegativeI32ToTaggedIntVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, rawResult](CheckedNonNegativeI32ToTaggedIntVertex *tagged) {
                compileInfoFacts_->UpdateInfoFor(tagged, [rawResult](NodeInfo &info) {
                    info.IntersectType(NodeInfo::NodeType::INT);
                    info.GetAlternatives().Set(AlternativeNodes::Kind::INT32, rawResult);
                });
            })
            .Build();
    }

    ValueVertex *BuildGenericBitwiseBinOp(IntBitwiseKind kind, ValueVertex *left, ValueVertex *right)
    {
        switch (kind) {
            case IntBitwiseKind::BITWISE_AND:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::And);
            case IntBitwiseKind::BITWISE_OR:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Or);
            case IntBitwiseKind::BITWISE_XOR:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Xor);
            case IntBitwiseKind::SHIFT_LEFT:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Shl);
            case IntBitwiseKind::SHIFT_RIGHT_LOGICAL:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Shr);
            case IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Ashr);
        }
        UNREACHABLE();
    }

    ValueVertex *TryBuildI32BitwiseReduction(IntBitwiseKind kind, ValueVertex *left, ValueVertex *right)
    {
        std::optional<int32_t> leftValue = TryGetInt32Value(left);
        std::optional<int32_t> rightValue = TryGetInt32Value(right);
        auto knownInt = [this](ValueVertex *value) -> ValueVertex * {
            compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::INT);
            return value;
        };
        auto taggedIntConstant = [this](int32_t value) -> ValueVertex * {
            ValueVertex *constant = self->graph_->GetTaggedConstant(JSTaggedValue(value).GetRawData());
            compileInfoFacts_->EnsureType(constant, NodeInfo::NodeType::INT);
            return constant;
        };

        if (leftValue.has_value() && rightValue.has_value()) {
            int32_t lhs = *leftValue;
            uint32_t shift = static_cast<uint32_t>(*rightValue) & 31U;
            switch (kind) {
                case IntBitwiseKind::BITWISE_AND:
                    return taggedIntConstant(lhs & *rightValue);
                case IntBitwiseKind::BITWISE_OR:
                    return taggedIntConstant(lhs | *rightValue);
                case IntBitwiseKind::BITWISE_XOR:
                    return taggedIntConstant(lhs ^ *rightValue);
                case IntBitwiseKind::SHIFT_LEFT:
                    return taggedIntConstant(static_cast<int32_t>(static_cast<uint32_t>(lhs) << shift));
                case IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC:
                    return taggedIntConstant(lhs >> static_cast<int32_t>(shift));
                case IntBitwiseKind::SHIFT_RIGHT_LOGICAL: {
                    // >>> yields a uint32; fold only when it fits int32 (non-negative), otherwise
                    // leave it so the SHR tagging path (CheckedNonNegativeI32ToTaggedInt) deopts
                    // to double as JS requires (e.g. (-1) >>> 0 === 4294967295).
                    uint32_t ur = static_cast<uint32_t>(lhs) >> shift;
                    if (ur > static_cast<uint32_t>(std::numeric_limits<int32_t>::max())) {
                        break;
                    }
                    return taggedIntConstant(static_cast<int32_t>(ur));
                }
                default:
                    break;
            }
        }

        if (rightValue.has_value()) {
            switch (kind) {
                case IntBitwiseKind::BITWISE_AND:
                    if (*rightValue == -1) {
                        return knownInt(left);
                    }
                    if (*rightValue == 0) {
                        return taggedIntConstant(0);
                    }
                    break;
                case IntBitwiseKind::BITWISE_OR:
                    if (*rightValue == 0) {
                        return knownInt(left);
                    }
                    if (*rightValue == -1) {
                        return taggedIntConstant(-1);
                    }
                    break;
                case IntBitwiseKind::BITWISE_XOR:
                    if (*rightValue == 0) {
                        return knownInt(left);
                    }
                    break;
                case IntBitwiseKind::SHIFT_LEFT:
                case IntBitwiseKind::SHIFT_RIGHT_ARITHMETIC:
                    if ((static_cast<uint32_t>(*rightValue) & 31U) == 0) {
                        return knownInt(left);
                    }
                    break;
                case IntBitwiseKind::SHIFT_RIGHT_LOGICAL:
                    break;
            }
        }

        if (leftValue.has_value()) {
            switch (kind) {
                case IntBitwiseKind::BITWISE_AND:
                    if (*leftValue == -1) {
                        return knownInt(right);
                    }
                    if (*leftValue == 0) {
                        return taggedIntConstant(0);
                    }
                    break;
                case IntBitwiseKind::BITWISE_OR:
                    if (*leftValue == 0) {
                        return knownInt(right);
                    }
                    if (*leftValue == -1) {
                        return taggedIntConstant(-1);
                    }
                    break;
                case IntBitwiseKind::BITWISE_XOR:
                    if (*leftValue == 0) {
                        return knownInt(right);
                    }
                    break;
                default:
                    break;
            }
        }

        return nullptr;
    }

    ValueVertex *BuildI32BitwiseTaggedValue(IntBitwiseKind kind, ValueVertex *leftI32, ValueVertex *rightI32)
    {
        ValueVertex *raw =
            self->NewVertex<I32BitwiseBinaryVertex>(compileInfoFacts_, currentBlock, {leftI32, rightI32}, kind);
        if (kind != IntBitwiseKind::SHIFT_RIGHT_LOGICAL) {
            return BuildTaggedI32Result(raw);
        }
        return BuildCheckedNonNegativeI32ToTaggedInt(raw);
    }

    ValueVertex *BuildI32BitwiseBinOp(IntBitwiseKind kind, ValueVertex *left, ValueVertex *right, bool leftKnownInt,
                                      bool rightKnownInt)
    {
        if (leftKnownInt && rightKnownInt) {
            if (ValueVertex *reduced = TryBuildI32BitwiseReduction(kind, left, right)) {
                return reduced;
            }
        }

        ValueVertex *leftI32 = leftKnownInt ? BuildTaggedIntToI32(left) : BuildCheckedTaggedIntToI32(left);
        ValueVertex *rightI32 = rightKnownInt ? BuildTaggedIntToI32(right) : BuildCheckedTaggedIntToI32(right);
        return BuildI32BitwiseTaggedValue(kind, leftI32, rightI32);
    }

    ValueVertex *BuildTruncatingNumberToInt32(ValueVertex *value)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            return BuildTaggedIntToI32(value, UseRepresentation::TRUNCATED_INT32);
        }
        ValueVertex *valueF64 = BuildCheckedNumberToF64(value, UseRepresentation::TRUNCATED_INT32);
        return self->NewVertex<DoubleToInt32Vertex>(compileInfoFacts_, currentBlock, {valueF64});
    }

    void BuildTruncatingNumberTypedArrayStore(ValueVertex *receiver, ValueVertex *index, ValueVertex *value,
                                              const ElementStoreAccessInfo &access)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            ValueVertex *intValue = BuildTaggedIntToI32(value);
            self->NewVertex<StoreIntTypedArrayElementVertex>(
                compileInfoFacts_, currentBlock, {receiver, index, intValue}, access.typedArrayType, access.onHeapMode);
            return;
        }

        ValueVertex *doubleValue = BuildCheckedNumberToF64(value);
        ValueVertex *minInt64 = self->graph_->GetFloat64Constant(-0x1p63);
        ValueVertex *maxInt64 = self->graph_->GetFloat64Constant(0x1p63);
        BB *checkUpperBlock = self->NewBlock();
        BB *fastBlock = self->NewBlock();
        BB *lowerOverflowBlock = self->NewBlock();
        BB *upperOverflowBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();

        self->FinishBlockWithBranch<BranchIfFloat64CompareVertex>(currentBlock, {doubleValue, minInt64},
                                                                  checkUpperBlock, lowerOverflowBlock,
                                                                  Condition::GREATER_THAN_OR_EQUAL);

        EnterInternalBlock(checkUpperBlock);
        self->FinishBlockWithBranch<BranchIfFloat64CompareVertex>(currentBlock, {doubleValue, maxInt64}, fastBlock,
                                                                  upperOverflowBlock, Condition::LESS_THAN);

        EnterInternalBlock(fastBlock);
        ValueVertex *fastValue = self->NewVertex<UnsafeF64ToI32Vertex>(
            compileInfoFacts_, currentBlock, std::initializer_list<ValueVertex *> {doubleValue});
        self->NewVertex<StoreIntTypedArrayElementVertex>(compileInfoFacts_, currentBlock, {receiver, index, fastValue},
                                                         access.typedArrayType, access.onHeapMode);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        for (BB *overflowBlock : {lowerOverflowBlock, upperOverflowBlock}) {
            EnterInternalBlock(overflowBlock);
            currentBlock->SetDeferred(true);
            ValueVertex *slowValue = self->NewVertex<DoubleToInt32CallVertex>(
                compileInfoFacts_, currentBlock, std::initializer_list<ValueVertex *> {doubleValue});
            self->NewVertex<StoreIntTypedArrayElementVertex>(compileInfoFacts_, currentBlock,
                                                             {receiver, index, slowValue}, access.typedArrayType,
                                                             access.onHeapMode);
            self->FinishBlockWithJump(currentBlock, doneBlock);
        }

        EnterInternalBlock(doneBlock);
    }

    void BuildClampedUint8TypedArrayStore(ValueVertex *receiver, ValueVertex *index, ValueVertex *value,
                                          const ElementStoreAccessInfo &access)
    {
        ValueVertex *clampedValue = nullptr;
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            ValueVertex *intValue = BuildTaggedIntToI32(value);
            clampedValue = self->NewVertex<I32ToUint8ClampedVertex>(compileInfoFacts_, currentBlock,
                                                                    std::initializer_list<ValueVertex *> {intValue});
        } else {
            ValueVertex *doubleValue = BuildCheckedNumberToF64(value);
            clampedValue = self->NewVertex<F64ToUint8ClampedVertex>(compileInfoFacts_, currentBlock,
                                                                    std::initializer_list<ValueVertex *> {doubleValue});
        }
        self->NewVertex<StoreIntTypedArrayElementVertex>(
            compileInfoFacts_, currentBlock, {receiver, index, clampedValue}, access.typedArrayType, access.onHeapMode);
    }

    ValueVertex *BuildBitwiseInt32Input(ValueVertex *value, ValueVertex *raw, bool knownInt)
    {
        if (raw != nullptr) {
            // This is a consumer-local truncation, not an exact alternative for value.
            return self->NewVertex<UnsafeF64ToI32Vertex>(compileInfoFacts_, currentBlock, {raw});
        }
        return knownInt ? BuildTaggedIntToI32(value) : BuildCheckedTaggedIntToI32(value);
    }

    ValueVertex *BuildBitwiseOperation(IntBitwiseKind kind)
    {
        ValueVertex *left = LoadRegister(currentBcInfo, 0);
        ValueVertex *right = frameState.GetAcc();
        bool leftKnownInt = compileInfoFacts_->CheckType(left, NodeInfo::NodeType::INT);
        bool rightKnownInt = compileInfoFacts_->CheckType(right, NodeInfo::NodeType::INT);
        if (leftKnownInt && rightKnownInt) {
            return BuildI32BitwiseBinOp(kind, left, right, leftKnownInt, rightKnownInt);
        }

        OperationFeedback feedback = self->pgoContext_.ReadOperationFeedback(currentBcInfo);
        if (feedback.hint == ArkSteedOperationHint::INT) {
            // TODO: Replace this direct-load pattern match with UINT32-based handling
            // once Uint32Array loads, conversions, and deopt reconstruction support it.
            auto directUint32Raw = [](ValueVertex *value) -> ValueVertex * {
                auto *tag = value->TryCast<F64ToTaggedDoubleVertex>();
                if (tag == nullptr) {
                    return nullptr;
                }
                auto *raw = tag->GetInput(F64ToTaggedDoubleVertex::INPUT_INDEX);
                auto *load = raw->TryCast<TypedArrayDoubleLoadElementVertex>();
                return load != nullptr && load->GetElementType() == JSType::JS_UINT32_ARRAY ? raw : nullptr;
            };
            ValueVertex *leftRaw = directUint32Raw(left);
            ValueVertex *rightRaw = directUint32Raw(right);
            if (leftRaw != nullptr || rightRaw != nullptr) {
                LogOperationFeedback(feedback, "Bitwise", "Uint32ArrayTruncatingI32BitwiseBinOp");
                ValueVertex *leftI32 = BuildBitwiseInt32Input(left, leftRaw, leftKnownInt);
                ValueVertex *rightI32 = BuildBitwiseInt32Input(right, rightRaw, rightKnownInt);
                return BuildI32BitwiseTaggedValue(kind, leftI32, rightI32);
            }
            LogOperationFeedback(feedback, "Bitwise", "I32BitwiseBinOp");
            return BuildI32BitwiseBinOp(kind, left, right, leftKnownInt, rightKnownInt);
        }
        if (feedback.hint == ArkSteedOperationHint::NUMBER) {
            LogOperationFeedback(feedback, "Bitwise", "TruncatingI32BitwiseBinOp");
            ValueVertex *leftI32 = BuildTruncatingNumberToInt32(left);
            ValueVertex *rightI32 = BuildTruncatingNumberToInt32(right);
            return BuildI32BitwiseTaggedValue(kind, leftI32, rightI32);
        }
        LogOperationFeedback(feedback, "Bitwise", "GenericBitwiseBinOp");
        return BuildGenericBitwiseBinOp(kind, left, right);
    }

    ValueVertex *BuildStringAdd(ValueVertex *left, ValueVertex *right)
    {
        ValueVertex *result = CommonStubCallToAccWithLazyDeopt(
            {left, right, self->graph_->GetInt32Constant(0), GlobalEnv()}, CommonStubID::StringAdd,
            SideEffectKind::SAFE_CALL);
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::STRING);
        return result;
    }

    ValueVertex *TryBuildStringAdd(ValueVertex *left, ValueVertex *right, const OperationFeedback &feedback)
    {
        bool leftKnownString = compileInfoFacts_->CheckType(left, NodeInfo::NodeType::STRING);
        bool rightKnownString = compileInfoFacts_->CheckType(right, NodeInfo::NodeType::STRING);

        if (leftKnownString && rightKnownString) {
            if (IsEmptyStringConstant(left)) {
                return right;
            }
            if (IsEmptyStringConstant(right)) {
                return left;
            }
            return BuildStringAdd(left, right);
        }

        switch (feedback.hint) {
            case ArkSteedOperationHint::STRING: {
                LogOperationFeedback(feedback, "BinaryStringAdd", "StringAdd");
                ValueVertex *checkedLeft = leftKnownString ? left : BuildCheckedTaggedString(left);
                ValueVertex *checkedRight = rightKnownString ? right : BuildCheckedTaggedString(right);
                if (leftKnownString && IsEmptyStringConstant(left)) {
                    return checkedRight;
                }
                if (rightKnownString && IsEmptyStringConstant(right)) {
                    return checkedLeft;
                }
                return BuildStringAdd(checkedLeft, checkedRight);
            }

            case ArkSteedOperationHint::NUMBER_OR_STRING: {
                LogOperationFeedback(feedback, "BinaryStringAdd", "StringAdd");
                if (leftKnownString) {
                    if (IsEmptyStringConstant(left)) {
                        return BuildNumberToString(right);
                    }
                    return BuildStringAdd(left, BuildNumberToString(right));
                }
                if (rightKnownString) {
                    if (IsEmptyStringConstant(right)) {
                        return BuildNumberToString(left);
                    }
                    return BuildStringAdd(BuildNumberToString(left), right);
                }
                return nullptr;
            }

            default:
                return nullptr;
        }
    }

    ValueVertex *GetBooleanConstant(bool value)
    {
        JSTaggedValue tagged(value ? JSTaggedValue::VALUE_TRUE : JSTaggedValue::VALUE_FALSE);
        return TaggedConstantFromFoldedValue(tagged);
    }

    ValueVertex *TryBuildKnownIntToBoolean(ValueVertex *value, bool trueIfNonZero)
    {
        if (!compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            return nullptr;
        }
        return BuildI32ToBoolean(BuildTaggedIntToI32(value), trueIfNonZero);
    }

    ValueVertex *BuildI32ToBoolean(ValueVertex *i32, bool trueIfNonZero)
    {
        ValueVertex *zero = self->graph_->GetInt32Constant(0);
        Condition condition = trueIfNonZero ? Condition::NOT_EQUAL : Condition::EQUAL;
        ValueVertex *result = self->NewVertex<I32ConditionCheckVertex>(
            compileInfoFacts_, currentBlock, {i32, zero}, condition);
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
        return result;
    }

    ValueVertex *BuildGenericCompareOp(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        CommonStubID stubId;
        switch (kind) {
            case JSCondition::EQUAL:
                stubId = CommonStubID::Equal;
                break;
            case JSCondition::NOT_EQUAL:
                stubId = CommonStubID::NotEqual;
                break;
            case JSCondition::LESS_THAN:
                stubId = CommonStubID::Less;
                break;
            case JSCondition::LESS_THAN_OR_EQUAL:
                stubId = CommonStubID::LessEq;
                break;
            case JSCondition::GREATER_THAN:
                stubId = CommonStubID::Greater;
                break;
            case JSCondition::GREATER_THAN_OR_EQUAL:
                stubId = CommonStubID::GreaterEq;
                break;
            case JSCondition::STRICT_EQUAL:
                stubId = CommonStubID::StrictEqual;
                break;
            case JSCondition::STRICT_NOT_EQUAL:
                stubId = CommonStubID::StrictNotEqual;
                break;
            default:
                UNREACHABLE();
        }
        SideEffectKind sideEffectKind = IsStrictEqualityCompare(kind)
            ? SideEffectKind::SAFE_CALL : SideEffectKind::UNKNOWN_CALL;
        ValueVertex *result =
            CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, stubId, sideEffectKind);
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
        return result;
    }

    ValueVertex *BuildTaggedEqual(ValueVertex *left, ValueVertex *right)
    {
        ValueVertex *result = self->NewVertex<TaggedEqualVertex>(compileInfoFacts_, currentBlock, {left, right});
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
        return result;
    }

    ValueVertex *BuildTaggedNotEqual(ValueVertex *left, ValueVertex *right)
    {
        ValueVertex *result = self->NewVertex<TaggedNotEqualVertex>(compileInfoFacts_, currentBlock, {left, right});
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
        return result;
    }

    ValueVertex *TryReduceLooseEqualityAgainstConstant(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        // Note: Only nullish cases are implemented currently.
        bool leftNullish = IsNullishRootValue(left);
        bool rightNullish = IsNullishRootValue(right);
        if (leftNullish && rightNullish) {
            // Every nullish-root pair is loosely equal to the other.
            return GetBooleanConstant(IsPositiveEqualityCompare(kind));
        }
        // Loose equality against a nullish root: `x == null` (and `x == undefined`)
        // The check reduces to `(x | 1) === null` (based on the fact that VALUE_UNDEFINED=0x2, VALUE_NULL=0x3)
        if (leftNullish || rightNullish) {
            ValueVertex *value = leftNullish ? right : left;
            ValueVertex *raw = self->NewVertex<TaggedToRawI64Vertex>(compileInfoFacts_, currentBlock, {value});
            ValueVertex *one = self->graph_->GetInt64Constant(1);
            ValueVertex *normalizedRaw = self->NewVertex<I64BitwiseBinaryVertex>(
                compileInfoFacts_, currentBlock, {raw, one}, IntBitwiseKind::BITWISE_OR);

            ValueVertex *nullRaw = self->graph_->GetInt64Constant(static_cast<int64_t>(JSTaggedValue::VALUE_NULL));
            ValueVertex *isEqual = self->NewVertex<I64ConditionCheckVertex>(
                compileInfoFacts_, currentBlock, {normalizedRaw, nullRaw}, Condition::EQUAL);
            compileInfoFacts_->EnsureType(isEqual, NodeInfo::NodeType::BOOLEAN);
            if (IsPositiveEqualityCompare(kind)) {
                return isEqual;
            }
            // Boolean negation via the TaggedNotEqual(x, true) idiom; branch
            // consumers re-fuse the polarity, so the chain stays cheap.
            return BuildTaggedNotEqual(isEqual, GetBooleanConstant(true));
        }
        return nullptr;
    }

    ValueVertex *TryReduceCompareEqualAgainstConstant(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        if (left == right && IsEqualityCompare(kind) && compileInfoFacts_->CheckType(left, NodeInfo::NodeType::INT)) {
            return GetBooleanConstant(IsPositiveEqualityCompare(kind));
        }
        if (!IsStrictEqualityCompare(kind)) {
            // Relational comparisons (<, <=, >, >=, those that are neither strict equality nor loose equality)
            // are skipped currently. Their optimization is TBD later.
            return IsLooseEqualityCompare(kind) ? TryReduceLooseEqualityAgainstConstant(kind, left, right) : nullptr;
        }
        bool equalResult = IsPositiveEqualityCompare(kind);
        NodeInfo::NodeType leftType = compileInfoFacts_->GetKnownType(left);
        NodeInfo::NodeType rightType = compileInfoFacts_->GetKnownType(right);
        if (left == right && !NodeInfo::NodeTypeCanBe(leftType, NodeInfo::NodeType::NUMBER)) {
            return GetBooleanConstant(equalResult);
        }
        if (!StrictTypesCanBeEqual(leftType, rightType)) {
            return GetBooleanConstant(!equalResult);
        }
        if (IsReferenceComparableRootValue(left) || IsReferenceComparableRootValue(right)) {
            return equalResult ? BuildTaggedEqual(left, right) : BuildTaggedNotEqual(left, right);
        }
        if (IsReferenceComparableType(leftType) && IsReferenceComparableType(rightType)) {
            return equalResult ? BuildTaggedEqual(left, right) : BuildTaggedNotEqual(left, right);
        }
        return nullptr;
    }

    std::optional<bool> TryGetFollowingCompareBranch() const
    {
        if (currentBcIndex + 1 != blockInfo->endBcIndex ||
            self->analysis_->GetLiveOutOfBytecode(currentBcIndex + 1).TestBit(self->AccIndex())) {
            return std::nullopt;
        }
        const BytecodeInfo *branch = self->preproc_->GetBytecode(currentBcIndex + 1);
        if (self->GetOptions()->GetCompilerArkSteedDeoptOnInsufficientProfile() && branch->IsInsufficientProfile()) {
            return std::nullopt;
        }
        switch (branch->GetOpcode()) {
            case kungfu::EcmaOpcode::JEQZ_IMM8:
            case kungfu::EcmaOpcode::JEQZ_IMM16:
            case kungfu::EcmaOpcode::JEQZ_IMM32:
                return false;
            case kungfu::EcmaOpcode::JNEZ_IMM8:
            case kungfu::EcmaOpcode::JNEZ_IMM16:
            case kungfu::EcmaOpcode::JNEZ_IMM32:
                return true;
            default:
                return std::nullopt;
        }
    }

    template <class CompareVertex, class BranchVertex>
    ValueVertex *BuildNumericCompare(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        Condition condition = ToMachineCondition(kind);
        if (std::optional<bool> jumpIfTrue = TryGetFollowingCompareBranch()) {
            BB *jump = JumpTarget();
            BB *fallthrough = FallthroughTarget();
            self->FinishBlockWithBranch<BranchVertex>(currentBlock, {left, right}, *jumpIfTrue ? jump : fallthrough,
                                                      *jumpIfTrue ? fallthrough : jump, condition);
            return nullptr;
        }
        ValueVertex *result = self->NewVertex<CompareVertex>(compileInfoFacts_, currentBlock, {left, right}, condition);
        compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
        return result;
    }

    ValueVertex *BuildI32CompareTaggedValue(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        std::optional<int32_t> leftValue = TryGetInt32Value(left);
        std::optional<int32_t> rightValue = TryGetInt32Value(right);
        if (leftValue.has_value() && rightValue.has_value()) {
            return GetBooleanConstant(EvaluateCompare(kind, *leftValue, *rightValue));
        }

        ValueVertex *leftI32 = BuildTaggedIntToI32(left);
        ValueVertex *rightI32 = BuildTaggedIntToI32(right);
        return BuildNumericCompare<I32ConditionCheckVertex, BranchIfInt32CompareVertex>(kind, leftI32, rightI32);
    }

    ValueVertex *BuildI32CompareOp(JSCondition kind, ValueVertex *left, ValueVertex *right, bool leftKnownInt,
                                   bool rightKnownInt)
    {
        if (leftKnownInt && rightKnownInt) {
            return BuildI32CompareTaggedValue(kind, left, right);
        }

        ValueVertex *leftI32 = leftKnownInt ? BuildTaggedIntToI32(left) : BuildCheckedTaggedIntToI32(left);
        ValueVertex *rightI32 = rightKnownInt ? BuildTaggedIntToI32(right) : BuildCheckedTaggedIntToI32(right);
        return BuildNumericCompare<I32ConditionCheckVertex, BranchIfInt32CompareVertex>(kind, leftI32, rightI32);
    }

    ValueVertex *BuildF64CompareTaggedValue(JSCondition kind, ValueVertex *leftF64, ValueVertex *rightF64)
    {
        if (auto *leftConst = leftF64->TryCast<Float64ConstantVertex>()) {
            if (auto *rightConst = rightF64->TryCast<Float64ConstantVertex>()) {
                return GetBooleanConstant(EvaluateCompare(kind, leftConst->GetValue(), rightConst->GetValue()));
            }
        }

        return BuildNumericCompare<F64ConditionCheckVertex, BranchIfFloat64CompareVertex>(kind, leftF64, rightF64);
    }

    ValueVertex *BuildF64CompareOp(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        ValueVertex *leftF64 = BuildCheckedNumberToF64(left);
        ValueVertex *rightF64 = BuildCheckedNumberToF64(right);
        return BuildF64CompareTaggedValue(kind, leftF64, rightF64);
    }

    ValueVertex *BuildStringCompareOp(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        if (kind == JSCondition::EQUAL || kind == JSCondition::STRICT_EQUAL) {
            ValidateCommonStubCallArgs({left, right, GlobalEnv()}, CommonStubID::FastStringEqual);
            ValueVertex *result = self->NewVertex<StringEqualVertex>(
                compileInfoFacts_, currentBlock, {left, right, GlobalEnv()});
            compileInfoFacts_->EnsureType(result, NodeInfo::NodeType::BOOLEAN);
            return result;
        }
        if (kind == JSCondition::NOT_EQUAL || kind == JSCondition::STRICT_NOT_EQUAL) {
            // NOT_EQUAL = !EQUAL: build StringEqual then negate the boolean.
            ValueVertex *equal = BuildStringCompareOp(NegateJSCondition(kind), left, right);
            return BuildTaggedNotEqual(equal, GetBooleanConstant(true));
        }
        return BuildGenericCompareOp(kind, left, right);
    }

    ValueVertex *TryBuildStringCompareOp(JSCondition kind, ValueVertex *left, ValueVertex *right,
                                         const OperationFeedback &feedback)
    {
        bool leftKnownString = compileInfoFacts_->CheckType(left, NodeInfo::NodeType::STRING);
        bool rightKnownString = compileInfoFacts_->CheckType(right, NodeInfo::NodeType::STRING);
        if (leftKnownString && rightKnownString) {
            return BuildStringCompareOp(kind, left, right);
        }
        if (feedback.hint != ArkSteedOperationHint::STRING) {
            return nullptr;
        }
        LogOperationFeedback(feedback, "CompareString", "StringCompareOp");
        ValueVertex *checkedLeft = leftKnownString ? left : BuildCheckedTaggedString(left);
        ValueVertex *checkedRight = rightKnownString ? right : BuildCheckedTaggedString(right);
        return BuildStringCompareOp(kind, checkedLeft, checkedRight);
    }

    ValueVertex *TryFoldUint32ComparedToNonPositive(JSCondition kind, ValueVertex *left, ValueVertex *right)
    {
        if (left == nullptr || !left->Is<CheckedNonNegativeI32ToTaggedIntVertex>()) {
            return nullptr;
        }
        std::optional<int32_t> rightValue = TryGetInt32Value(right);
        if (!rightValue.has_value() || *rightValue > 0) {
            return nullptr;
        }
        switch (kind) {
            case JSCondition::GREATER_THAN_OR_EQUAL:
                return GetBooleanConstant(true);  // uint32 >= 0 >= right
            case JSCondition::LESS_THAN:
                return GetBooleanConstant(false);  // uint32 >= 0, cannot be < right (<=0)
            case JSCondition::GREATER_THAN:
                if (*rightValue < 0) {
                    return GetBooleanConstant(true);  // uint32 >= 0 > right
                }
                return nullptr;  // right == 0: uint32 > 0 not always (could be 0)
            default:
                return nullptr;  // LE / equality: not always-resolvable
        }
    }

    ValueVertex *BuildCompareOperation(JSCondition kind)
    {
        ValueVertex *left = LoadRegister(currentBcInfo, 0);
        ValueVertex *right = frameState.GetAcc();

        if (ValueVertex *result = TryReduceCompareEqualAgainstConstant(kind, left, right)) {
            return result;
        }

        if (ValueVertex *result = TryFoldUint32ComparedToNonPositive(kind, left, right)) {
            return result;
        }

        bool leftKnownInt = compileInfoFacts_->CheckType(left, NodeInfo::NodeType::INT);
        bool rightKnownInt = compileInfoFacts_->CheckType(right, NodeInfo::NodeType::INT);
        if (leftKnownInt && rightKnownInt) {
            return BuildI32CompareOp(kind, left, right, leftKnownInt, rightKnownInt);
        }

        OperationFeedback feedback = self->pgoContext_.ReadOperationFeedback(currentBcInfo);
        if (feedback.hint == ArkSteedOperationHint::INT) {
            LogOperationFeedback(feedback, "Compare", "I32CompareOp");
            return BuildI32CompareOp(kind, left, right, leftKnownInt, rightKnownInt);
        }

        bool leftKnownNumber = compileInfoFacts_->CheckType(left, NodeInfo::NodeType::NUMBER);
        bool rightKnownNumber = compileInfoFacts_->CheckType(right, NodeInfo::NodeType::NUMBER);
        bool leftKnownNonIntNumber = leftKnownNumber && !leftKnownInt;
        bool rightKnownNonIntNumber = rightKnownNumber && !rightKnownInt;
        if (leftKnownNonIntNumber || rightKnownNonIntNumber || feedback.hint == ArkSteedOperationHint::NUMBER) {
            LogOperationFeedback(feedback, "Compare", "F64CompareOp");
            return BuildF64CompareOp(kind, left, right);
        }

        if (leftKnownInt && rightKnownInt) {
            return BuildI32CompareOp(kind, left, right, leftKnownInt, rightKnownInt);
        }

        if (ValueVertex *stringCompare = TryBuildStringCompareOp(kind, left, right, feedback)) {
            return stringCompare;
        }

        if (IsEqualityCompare(kind) && left == right &&
            compileInfoFacts_->CheckType(left, NodeInfo::NodeType::STRING)) {
            return GetBooleanConstant(IsPositiveEqualityCompare(kind));
        }

        return BuildGenericCompareOp(kind, left, right);
    }

    ValueVertex *BuildGenericBinOp(BinaryOpKind kind, ValueVertex *left, ValueVertex *right)
    {
        switch (kind) {
            case BinaryOpKind::ADD:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Add);
            case BinaryOpKind::SUB:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Sub);
            case BinaryOpKind::MUL:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Mul);
            case BinaryOpKind::DIV:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Div);
            case BinaryOpKind::MOD:
                return CommonStubCallToAccWithLazyDeopt({left, right, GlobalEnv()}, CommonStubID::Mod);
            case BinaryOpKind::EXP:
                return RuntimeCallToAccWithLazyDeopt({left, right}, RTSTUB_ID(Exp));
            default:
                break;
        }
        UNREACHABLE();
    }

    void LogOperationFeedback([[maybe_unused]] const OperationFeedback &feedback,
                              [[maybe_unused]] const char *opcodeName,
                              [[maybe_unused]] const char *chosenPath) const
    {
#ifndef NDEBUG
        LOG_COMPILER(DEBUG) << "ArkSteed operation feedback: op=" << opcodeName
                            << ", bcOffset=" << self->preproc_->GetBytecodeOffset(currentBcIndex)
                            << ", slotId=" << feedback.slotId
                            << ", rawTypeBits=" << feedback.rawTypeBits
                            << ", hint=" << static_cast<uint32_t>(feedback.hint)
                            << ", path=" << chosenPath;
#endif
    }

    ValueVertex *BuildNumericBinOp(BinaryOpKind kind, ValueVertex *left, ValueVertex *right,
                                   const OperationFeedback &feedback)
    {
        if (feedback.hint == ArkSteedOperationHint::INT && SupportsI32CheckedBinOp(kind)) {
            LogOperationFeedback(feedback, "BinaryNumeric", "I32BinOp");
            return BuildI32BinOp(kind, left, right);
        }
        if (feedback.hint == ArkSteedOperationHint::NUMBER && SupportsF64BinOp(kind)) {
            LogOperationFeedback(feedback, "BinaryNumeric", "F64NumberBinOp");
            return BuildF64NumberBinOp(kind, left, right);
        }
        LogOperationFeedback(feedback, "BinaryNumeric", "GenericBinOp");
        return BuildGenericBinOp(kind, left, right);
    }

    ValueVertex *BuildBinaryOperation(BinaryOpKind kind)
    {
        ValueVertex *left = LoadRegister(currentBcInfo, 0);
        ValueVertex *right = frameState.GetAcc();
        if (ValueVertex *constant = TryBuildConstantBinaryOperation(kind, left, right)) {
            JSTaggedValue value(constant->Cast<TaggedConstantVertex>()->GetValue());
            compileInfoFacts_->EnsureType(constant, NodeTypeFromJSTaggedValue(value));
            return constant;
        }
        OperationFeedback feedback = self->pgoContext_.ReadOperationFeedback(currentBcInfo);
        bool observedNonInt32Result = SupportsF64BinOp(kind) && feedback.hint == ArkSteedOperationHint::NUMBER;
        if (!observedNonInt32Result) {
            if (ValueVertex *provenInt = TryBuildProvenIntBinOp(kind, left, right)) {
                return provenInt;
            }
        }
        if (kind == BinaryOpKind::ADD) {
            if (ValueVertex *stringAdd = TryBuildStringAdd(left, right, feedback)) {
                return stringAdd;
            }
        }
        return BuildNumericBinOp(kind, left, right, feedback);
    }

    ValueVertex *BuildGenericUnaryOp(CommonStubID stubId, ValueVertex *value)
    {
        return CommonStubCallToAccWithLazyDeopt({value}, stubId);
    }

    bool IncrementCannotOverflowInCurrentBlock(ValueVertex *valueI32) const
    {
        // A loop header may still receive a backedge after its body has been built.
        if (currentBlock->IsLoopHeader() || currentBlock->PredecessorCount() != 1) {
            return false;
        }
        auto *control = currentBlock->GetPredecessor(0)->GetControlVertex();
        auto *branch = control->TryCast<BranchIfInt32CompareVertex>();
        if (branch == nullptr) {
            return false;
        }
        bool fromTrue = branch->IfTrue() == currentBlock;
        bool fromFalse = branch->IfFalse() == currentBlock;
        if (fromTrue == fromFalse) {
            return false;
        }
        ValueVertex *left = branch->GetInput(BranchIfInt32CompareVertex::LEFT_INDEX);
        ValueVertex *right = branch->GetInput(BranchIfInt32CompareVertex::RIGHT_INDEX);
        // Each accepted edge proves valueI32 < another signed Int32, hence valueI32 < INT32_MAX.
        switch (branch->GetCondition()) {
            case Condition::LESS_THAN:
                return fromTrue && left == valueI32;
            case Condition::GREATER_THAN_OR_EQUAL:
                return fromFalse && left == valueI32;
            case Condition::GREATER_THAN:
                return fromTrue && right == valueI32;
            case Condition::LESS_THAN_OR_EQUAL:
                return fromFalse && right == valueI32;
            default:
                return false;
        }
    }

    ValueVertex *BuildIntUnaryOp(CommonStubID stubId, ValueVertex *value, bool valueKnownInt)
    {
        ValueVertex *valueI32 = valueKnownInt ? BuildTaggedIntToI32(value) : BuildCheckedTaggedIntToI32(value);

        switch (stubId) {
            case CommonStubID::Inc: {
                if (IncrementCannotOverflowInCurrentBlock(valueI32)) {
                    ValueVertex *rawResult = self->NewVertex<I32IncVertex>(compileInfoFacts_, currentBlock, {valueI32});
                    return BuildTaggedI32Result(rawResult);
                }
                ValueVertex *rawResult = BuildCheckedI32Arithmetic<I32IncWithOverflowVertex>({valueI32});
                return BuildTaggedI32Result(rawResult);
            }
            case CommonStubID::Dec: {
                ValueVertex *rawResult = BuildCheckedI32Arithmetic<I32DecWithOverflowVertex>({valueI32});
                return BuildTaggedI32Result(rawResult);
            }
            case CommonStubID::Neg: {
                ValueVertex *rawResult = BuildCheckedI32Arithmetic<I32NegWithOverflowVertex>({valueI32});
                return BuildTaggedI32Result(rawResult);
            }
            case CommonStubID::Not: {
                ValueVertex *rawResult = self->NewVertex<I32BNotVertex>(
                    compileInfoFacts_, currentBlock, std::initializer_list<ValueVertex *> {valueI32});
                return BuildTaggedI32Result(rawResult);
            }
            default:
                return BuildGenericUnaryOp(stubId, value);
        }
    }

    ValueVertex *BuildTruncatingI32BNot(ValueVertex *value)
    {
        if (compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT)) {
            ValueVertex *valueI32 = BuildTaggedIntToI32(value, UseRepresentation::TRUNCATED_INT32);
            ValueVertex *rawResult = self->NewVertex<I32BNotVertex>(compileInfoFacts_, currentBlock, {valueI32});
            return BuildTaggedI32Result(rawResult);
        }
        ValueVertex *valueF64 = BuildCheckedNumberToF64(value, UseRepresentation::TRUNCATED_INT32);
        ValueVertex *truncI32 = self->NewVertex<DoubleToInt32Vertex>(compileInfoFacts_, currentBlock, {valueF64});
        ValueVertex *rawResult = self->NewVertex<I32BNotVertex>(compileInfoFacts_, currentBlock, {truncI32});
        return BuildTaggedI32Result(rawResult);
    }

    ValueVertex *BuildF64UnaryOp(CommonStubID stubId, ValueVertex *value)
    {
        ValueVertex *valueF64 = BuildCheckedNumberToF64(value);
        switch (stubId) {
            case CommonStubID::Neg: {
                ValueVertex *negF64 = self->NewVertex<F64NegVertex>(compileInfoFacts_, currentBlock, {valueF64});
                return BuildTaggedF64Value(negF64);
            }
            case CommonStubID::Inc: {
                ValueVertex *oneF64 = self->graph_->GetFloat64Constant(1.0);
                ValueVertex *addF64 =
                    self->NewVertex<F64AddVertex>(compileInfoFacts_, currentBlock, {valueF64, oneF64});
                return BuildTaggedF64Value(addF64);
            }
            case CommonStubID::Dec: {
                ValueVertex *oneF64 = self->graph_->GetFloat64Constant(1.0);
                ValueVertex *subF64 =
                    self->NewVertex<F64SubVertex>(compileInfoFacts_, currentBlock, {valueF64, oneF64});
                return BuildTaggedF64Value(subF64);
            }
            case CommonStubID::Not:
                return BuildTruncatingI32BNot(value);
            default:
                return BuildGenericUnaryOp(stubId, value);
        }
    }

    ValueVertex *BuildUnaryOperation(CommonStubID stubId)
    {
        ValueVertex *value = frameState.GetAcc();
        if (ValueVertex *constant = TryBuildConstantUnaryOperation(stubId, value)) {
            return constant;
        }

        OperationFeedback feedback = self->pgoContext_.ReadOperationFeedback(currentBcInfo);
        bool valueKnownInt = compileInfoFacts_->CheckType(value, NodeInfo::NodeType::INT);
        bool hasIntFeedback = feedback.hint == ArkSteedOperationHint::INT;
        bool hasNumberFeedback = feedback.hint == ArkSteedOperationHint::NUMBER ||
                                 feedback.hint == ArkSteedOperationHint::NUMBER_OR_STRING;

        switch (stubId) {
            case CommonStubID::Neg:
            case CommonStubID::Inc:
            case CommonStubID::Dec:
                if (hasNumberFeedback) {
                    // Int32 inputs can still produce -0 or overflow results. Checking valueKnownInt first would
                    // select Int32 lowering for these sites and repeatedly deoptimize.
                    LogOperationFeedback(feedback, "Unary", "F64UnaryOp");
                    return BuildF64UnaryOp(stubId, value);
                }
                if (valueKnownInt) {
                    return BuildIntUnaryOp(stubId, value, true);
                }
                if (hasIntFeedback) {
                    LogOperationFeedback(feedback, "Unary", "IntUnaryOp");
                    return BuildIntUnaryOp(stubId, value, false);
                }
                break;
            case CommonStubID::Not:
                if (valueKnownInt) {
                    return BuildIntUnaryOp(stubId, value, true);
                }
                if (hasIntFeedback) {
                    LogOperationFeedback(feedback, "Unary", "IntUnaryOp");
                    return BuildIntUnaryOp(stubId, value, false);
                }
                if (hasNumberFeedback) {
                    LogOperationFeedback(feedback, "Unary", "F64UnaryOp");
                    return BuildF64UnaryOp(stubId, value);
                }
                break;
            default:
                UNREACHABLE();
        }

        LogOperationFeedback(feedback, "Unary", "GenericUnaryOp");
        return BuildGenericUnaryOp(stubId, value);
    }

    ValueVertex *TryBuildConstantUnaryOperation(CommonStubID stubId, ValueVertex *value)
    {
        if (std::optional<int32_t> intValue = TryGetInt32Value(value)) {
            return TryBuildInt32ConstantUnaryOperation(stubId, *intValue);
        }
        auto *float64Constant = value->TryCast<Float64ConstantVertex>();
        if (float64Constant == nullptr) {
            return nullptr;
        }
        return TryBuildFloat64ConstantUnaryOperation(stubId, float64Constant->GetValue());
    }

    ValueVertex *TryBuildInt32ConstantUnaryOperation(CommonStubID stubId, int32_t value)
    {
        switch (stubId) {
            case CommonStubID::Inc:
                if (value == std::numeric_limits<int32_t>::max()) {
                    return nullptr;
                }
                return TaggedConstantFromFoldedValue(JSTaggedValue(value + 1));
            case CommonStubID::Dec:
                if (value == std::numeric_limits<int32_t>::min()) {
                    return nullptr;
                }
                return TaggedConstantFromFoldedValue(JSTaggedValue(value - 1));
            case CommonStubID::Neg:
                if (value == 0 || value == std::numeric_limits<int32_t>::min()) {
                    return nullptr;
                }
                return TaggedConstantFromFoldedValue(JSTaggedValue(-value));
            case CommonStubID::Not:
                return TaggedConstantFromFoldedValue(JSTaggedValue(~value));
            default:
                return nullptr;
        }
    }

    ValueVertex *TryBuildFloat64ConstantUnaryOperation(CommonStubID stubId, double value)
    {
        switch (stubId) {
            case CommonStubID::Inc:
                return TaggedConstantFromFoldedValue(JSTaggedValue(value + 1.0));
            case CommonStubID::Dec:
                return TaggedConstantFromFoldedValue(JSTaggedValue(value - 1.0));
            case CommonStubID::Neg:
                return TaggedConstantFromFoldedValue(JSTaggedValue(-value));
            default:
                return nullptr;
        }
    }

    ValueVertex *TryBuildFloat64ConstantBinaryOperation(BinaryOpKind kind, double lhs, double rhs)
    {
        double result = 0.0;
        switch (kind) {
            case BinaryOpKind::ADD:
                result = lhs + rhs;
                break;
            case BinaryOpKind::SUB:
                result = lhs - rhs;
                break;
            case BinaryOpKind::MUL:
                result = lhs * rhs;
                break;
            case BinaryOpKind::DIV:
                if (rhs == 0.0) {
                    // x / 0 -> Infinity / -Infinity / NaN; the sign and NaN rules are best left
                    // to the runtime F64DivVertex rather than reproduced at compile time.
                    return nullptr;
                }
                result = lhs / rhs;
                break;
            default:
                return nullptr;
        }
        return TaggedConstantFromFoldedValue(JSTaggedValue(result));
    }

    ValueVertex *TryBuildConstantBinaryOperation(BinaryOpKind kind, ValueVertex *left, ValueVertex *right)
    {
        std::optional<int32_t> leftValue = TryGetInt32Value(left);
        std::optional<int32_t> rightValue = TryGetInt32Value(right);
        if (leftValue.has_value() && rightValue.has_value()) {
            int32_t lhs = *leftValue;
            int32_t rhs = *rightValue;
            int64_t result = 0;
            switch (kind) {
                case BinaryOpKind::ADD:
                    result = static_cast<int64_t>(lhs) + static_cast<int64_t>(rhs);
                    break;
                case BinaryOpKind::SUB:
                    result = static_cast<int64_t>(lhs) - static_cast<int64_t>(rhs);
                    break;
                case BinaryOpKind::MUL:
                    if ((lhs == 0 || rhs == 0) && (lhs < 0 || rhs < 0)) {
                        return nullptr;
                    }
                    result = static_cast<int64_t>(lhs) * static_cast<int64_t>(rhs);
                    break;
                default:
                    // Int DIV/MOD/EXP are left unfolded.
                    return nullptr;
            }
            if (result < std::numeric_limits<int32_t>::min() || result > std::numeric_limits<int32_t>::max()) {
                return nullptr;
            }
            return self->graph_->GetTaggedConstant(JSTaggedValue(static_cast<int32_t>(result)).GetRawData());
        }

        // Float64 two-constant fold (ADD/SUB/MUL/DIV). Only fires for double constants, so int
        // DIV/MOD are unaffected.
        std::optional<double> leftF64 = TryGetFloat64Value(left);
        std::optional<double> rightF64 = TryGetFloat64Value(right);
        if (leftF64.has_value() && rightF64.has_value()) {
            return TryBuildFloat64ConstantBinaryOperation(kind, *leftF64, *rightF64);
        }
        return nullptr;
    }

    struct RequestedHClassInfo {
        ArkSteedHClassRef hclassRef {};
        bool hasExternalStableDependency {false};
    };

    class KnownHClassesMerger {
    public:
        KnownHClassesMerger(CompileInfoFacts *facts, ValueVertex *object,
                            const std::vector<RequestedHClassInfo> &requestedHClasses)
            : knownType_(facts->GetKnownType(object))
        {
            if (requestedHClasses.empty()) {
                return;
            }
            inputIsValid_ = true;
            for (const RequestedHClassInfo &requested : requestedHClasses) {
                if (!requested.hclassRef.IsJSHClass()) {
                    inputIsValid_ = false;
                    requestedHClasses_.clear();
                    requestedHClassRefs_.clear();
                    return;
                }
                NodeInfo::NodeType hclassType = NodeTypeFromHClass(requested.hclassRef);
                if (!NodeInfo::NodeTypeCanBe(knownType_, hclassType)) {
                    continue;
                }
                auto existing = std::find_if(
                    requestedHClasses_.begin(), requestedHClasses_.end(), [&requested](const auto &entry) {
                        return entry.hclassRef.Equals(requested.hclassRef);
                    });
                if (existing != requestedHClasses_.end()) {
                    existing->hasExternalStableDependency |= requested.hasExternalStableDependency;
                    continue;
                }
                requestedHClasses_.push_back(requested);
                requestedHClassRefs_.push_back(requested.hclassRef);
            }

            std::optional<NodeInfo::PossibleHClasses> knownHClasses = facts->TryGetPossibleHClasses(object);
            if (!knownHClasses.has_value()) {
                return;
            }
            existingFreshHClassesFound_ = true;
            knownHClasses_ = std::move(knownHClasses.value());
            knownHClassesAreSubset_ = true;
            for (ArkSteedHClassRef knownHClass : knownHClasses_) {
                if (FindRequestedInfo(knownHClass) == nullptr) {
                    knownHClassesAreSubset_ = false;
                    continue;
                }
                intersectSet_.push_back(knownHClass);
            }
        }

        bool InputIsValid() const
        {
            return inputIsValid_;
        }

        bool RequestedSetIsEmpty() const
        {
            return requestedHClasses_.empty();
        }

        bool ExistingFreshHClassesFound() const
        {
            return existingFreshHClassesFound_;
        }

        bool KnownHClassesAreSubset() const
        {
            return existingFreshHClassesFound_ && knownHClassesAreSubset_;
        }

        const NodeInfo::PossibleHClasses &KnownHClasses() const
        {
            return knownHClasses_;
        }

        const NodeInfo::PossibleHClasses &RequestedHClasses() const
        {
            return requestedHClassRefs_;
        }

        const NodeInfo::PossibleHClasses &IntersectSet() const
        {
            return intersectSet_;
        }

        const RequestedHClassInfo *FindRequestedInfo(ArkSteedHClassRef hclass) const
        {
            auto it = std::find_if(requestedHClasses_.begin(), requestedHClasses_.end(), [hclass](const auto &entry) {
                return entry.hclassRef.Equals(hclass);
            });
            return it == requestedHClasses_.end() ? nullptr : &*it;
        }

    private:
        NodeInfo::NodeType knownType_ {NodeInfo::NodeType::UNKNOWN};
        std::vector<RequestedHClassInfo> requestedHClasses_;
        NodeInfo::PossibleHClasses requestedHClassRefs_;
        NodeInfo::PossibleHClasses knownHClasses_;
        NodeInfo::PossibleHClasses intersectSet_;
        bool inputIsValid_ {false};
        bool existingFreshHClassesFound_ {false};
        bool knownHClassesAreSubset_ {false};
    };

    HClassCheckResult EmitUnconditionalHClassDeopt(uint32_t bcIndex)
    {
        auto *deopt =
            self->FinishBlockWith<DeoptVertex>(currentBlock, {}, self->chunk_, kungfu::DeoptType::KEYMISSMATCH,
                                               self->preproc_->GetBytecodeOffset(bcIndex));
        deopt->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
        return HClassCheckResult::UNREACHABLE;
    }

    HClassCheckResult EmitHClassCheck(uint32_t bcIndex, ValueVertex *object, const NodeInfo::PossibleHClasses &hclasses,
                                      const KnownHClassesMerger &merger)
    {
        ASSERT(!hclasses.empty());
        std::vector<uint32_t> expectedHClassHandleIndices;
        expectedHClassHandleIndices.reserve(hclasses.size());
        for (ArkSteedHClassRef hclass : hclasses) {
            const RequestedHClassInfo *requested = merger.FindRequestedInfo(hclass);
            if (requested == nullptr || !requested->hclassRef.IsSafeForCompile()) {
                return HClassCheckResult::FAILURE;
            }
            std::optional<uint32_t> handleIndex = GetHeapConstantHandleIndex(requested->hclassRef);
            if (!handleIndex.has_value()) {
                return HClassCheckResult::FAILURE;
            }
            expectedHClassHandleIndices.push_back(handleIndex.value());
        }
        std::sort(expectedHClassHandleIndices.begin(), expectedHClassHandleIndices.end());
        expectedHClassHandleIndices.erase(
            std::unique(expectedHClassHandleIndices.begin(), expectedHClassHandleIndices.end()),
            expectedHClassHandleIndices.end());
        if (expectedHClassHandleIndices.size() == 1) {
            auto factory = [&](const auto &inputs) {
                return self->NewVertexImpl<DeoptIfHClassMismatchVertex>(currentBlock, inputs, self->chunk_,
                                                                        expectedHClassHandleIndices.front(),
                                                                        self->preproc_->GetBytecodeOffset(bcIndex));
            };
            auto inputs = std::initializer_list<ValueVertex *> {object};
            auto query = MakeCseQuery<DeoptIfHClassMismatchVertex>(inputs, expectedHClassHandleIndices.front());
            VertexBuilder<DeoptIfHClassMismatchVertex>(*self, {compileInfoFacts_, currentBlock})
                .TryCse(query)
                // Retain the custom factory's constructor order, distinct from its CSE key.
                .CreateWith([&]() { return factory(inputs); })
                // Install the same bytecode's pre-operation snapshot on new vertices only.
                .WithEagerDeoptState([this, bcIndex](DeoptIfHClassMismatchVertex *vertex) {
                    vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
                })
                .Build();
            return HClassCheckResult::SUCCESS;
        }
        auto factory = [&](const auto &inputs) {
            return self->NewVertexImpl<DeoptIfHClassNotInVertex>(currentBlock, inputs, self->chunk_,
                                                                 expectedHClassHandleIndices,
                                                                 self->preproc_->GetBytecodeOffset(bcIndex));
        };
        auto inputs = std::initializer_list<ValueVertex *> {object};
        auto query = MakeCseQuery<DeoptIfHClassNotInVertex>(inputs, expectedHClassHandleIndices);
        VertexBuilder<DeoptIfHClassNotInVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Retain the custom factory's constructor order, distinct from its CSE key.
            .CreateWith([&]() { return factory(inputs); })
            // Install the same bytecode's pre-operation snapshot on new vertices only.
            .WithEagerDeoptState([this, bcIndex](DeoptIfHClassNotInVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            .Build();
        return HClassCheckResult::SUCCESS;
    }

    bool IsHClassStableForFacts(ArkSteedHClassRef hclass, bool hasExternalStableDependency) const
    {
        if (self->IsLazyDeoptEnabled() && hasExternalStableDependency) {
            return true;
        }
        bool isShared = false;
        self->pgoContext_.GetBroker()->TryReadRef(hclass, [&isShared](JSTaggedValue value) {
            isShared = value.IsInSharedHeap();
            return true;
        });
        return isShared;
    }

    HClassCheckResult ResolveHClassStability(const NodeInfo::PossibleHClasses &hclasses,
                                             const KnownHClassesMerger &merger, bool installStableDependencies,
                                             NodeInfo::PossibleHClassInfos *resolvedHClasses)
    {
        ASSERT(resolvedHClasses != nullptr);
        resolvedHClasses->clear();
        resolvedHClasses->reserve(hclasses.size());
        for (ArkSteedHClassRef hclass : hclasses) {
            const RequestedHClassInfo *requested = merger.FindRequestedInfo(hclass);
            ASSERT(requested != nullptr);
            bool isStable = IsHClassStableForFacts(hclass, requested->hasExternalStableDependency);
            bool shouldInstallDependency = installStableDependencies && self->IsLazyDeoptEnabled() &&
                !isStable;
            auto *broker = self->pgoContext_.GetBroker();
            if (shouldInstallDependency && broker->CheckStableHClass(hclass)) {
                isStable = broker->DependOnStableHClass(hclass);
                if (!isStable) {
                    return HClassCheckResult::FAILURE;
                }
            }
            resolvedHClasses->push_back(NodeInfo::PossibleHClassInfo {
                .hclass = hclass,
                .isStable = isStable,
            });
        }
        return HClassCheckResult::SUCCESS;
    }

    std::optional<HClassCheckResult> TryFoldConstantHClassCheck(uint32_t bcIndex, ValueVertex *object,
                                                                const KnownHClassesMerger &merger,
                                                                bool installStableDependencies)
    {
        std::optional<ArkSteedHeapRef> constantRef = TryGetConstantHeapRef(object);
        if (!constantRef.has_value()) {
            return std::nullopt;
        }
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (broker == nullptr) {
            return HClassCheckResult::FAILURE;
        }
        if (!constantRef->IsHeapObject()) {
            return EmitUnconditionalHClassDeopt(bcIndex);
        }
        ArkSteedHClassRef constantHClass;
        if (!broker->TryReadRef(*constantRef, [&](JSTaggedValue value) {
                constantHClass = broker->MakeHClassRef(JSTaggedValue(value.GetTaggedObject()->GetClass()));
                return constantHClass.IsJSHClass();
            })) {
            return HClassCheckResult::FAILURE;
        }
        if (merger.FindRequestedInfo(constantHClass) == nullptr) {
            return EmitUnconditionalHClassDeopt(bcIndex);
        }
        NodeInfo::PossibleHClassInfos resolvedHClasses;
        HClassCheckResult result =
            ResolveHClassStability({constantHClass}, merger, installStableDependencies, &resolvedHClasses);
        if (result != HClassCheckResult::SUCCESS) {
            return result;
        }
        if (resolvedHClasses.front().isStable) {
            compileInfoFacts_->RecordHClass(object, constantHClass, true);
            return HClassCheckResult::SUCCESS;
        }
        return std::nullopt;
    }

    HClassCheckResult BuildHClassCheck(uint32_t bcIndex, ValueVertex *object,
                                       const std::vector<RequestedHClassInfo> &requestedHClasses,
                                       bool installStableDependencies)
    {
        KnownHClassesMerger merger(compileInfoFacts_, object, requestedHClasses);
        if (!merger.InputIsValid()) {
            return HClassCheckResult::FAILURE;
        }
        if (merger.RequestedSetIsEmpty()) {
            return EmitUnconditionalHClassDeopt(bcIndex);
        }
        if (std::optional<HClassCheckResult> constantResult =
                TryFoldConstantHClassCheck(bcIndex, object, merger, installStableDependencies)) {
            return constantResult.value();
        }
        if (merger.KnownHClassesAreSubset()) {
            return HClassCheckResult::SUCCESS;
        }

        const NodeInfo::PossibleHClasses &checkedHClasses =
            merger.ExistingFreshHClassesFound() ? merger.IntersectSet() : merger.RequestedHClasses();
        if (checkedHClasses.empty()) {
            return EmitUnconditionalHClassDeopt(bcIndex);
        }
        NodeInfo::PossibleHClassInfos resolvedHClasses;
        HClassCheckResult stabilityResult =
            ResolveHClassStability(checkedHClasses, merger, installStableDependencies, &resolvedHClasses);
        if (stabilityResult != HClassCheckResult::SUCCESS) {
            return stabilityResult;
        }

        HClassCheckResult emissionResult = EmitHClassCheck(bcIndex, object, checkedHClasses, merger);
        if (emissionResult != HClassCheckResult::SUCCESS) {
            return emissionResult;
        }
        if (merger.ExistingFreshHClassesFound()) {
            compileInfoFacts_->UpdateInfoFor(object, [&](NodeInfo &current) {
                bool narrowed = current.NarrowPossibleHClasses(checkedHClasses);
                ASSERT(narrowed);
                for (const NodeInfo::PossibleHClassInfo &info : resolvedHClasses) {
                    if (info.isStable) {
                        bool marked = current.MarkPossibleHClassStable(info.hclass);
                        ASSERT(marked);
                    }
                }
            });
        } else {
            compileInfoFacts_->RecordPossibleHClasses(object, resolvedHClasses);
        }
        return HClassCheckResult::SUCCESS;
    }

    HClassCheckResult BuildCheckSingleHClass(uint32_t bcIndex, ValueVertex *object, JSHClass *hclass,
                                             const ArkSteedHClassRef &hclassRef, bool installStableDependency,
                                             bool hasExternalStableDependency)
    {
        ASSERT(hclass != nullptr);
        std::vector<RequestedHClassInfo> requested {{hclassRef, hasExternalStableDependency}};
        return BuildHClassCheck(bcIndex, object, requested, installStableDependency);
    }

    HClassCheckResult BuildCheckAnyOfHClasses(uint32_t bcIndex, ValueVertex *object,
                                              const std::vector<JSHClass *> &hclasses,
                                              const std::vector<ArkSteedHClassRef> &hclassRefs,
                                              bool installStableDependencies, bool hasExternalStableDependencies)
    {
        if (hclasses.size() != hclassRefs.size()) {
            return HClassCheckResult::FAILURE;
        }
        std::vector<RequestedHClassInfo> requested;
        requested.reserve(hclasses.size());
        for (size_t i = 0; i < hclasses.size(); ++i) {
            requested.push_back(RequestedHClassInfo {hclassRefs[i], hasExternalStableDependencies});
        }
        return BuildHClassCheck(bcIndex, object, requested, installStableDependencies);
    }

    class HClassInference {
    public:
        enum class Mode : uint8_t {
            FRESH_ONLY,
            ALLOW_STALE,
        };

        HClassInference(BytecodeVisitor *builder, ValueVertex *object, Mode mode = Mode::FRESH_ONLY)
            : builder_(builder),
              object_(object),
              facts_(builder->compileInfoFacts_),
              effectEpoch_(facts_->GetEffectEpoch())
        {
            std::optional<NodeInfo::PossibleHClasses> hclasses =
                mode == Mode::FRESH_ONLY ? facts_->TryGetPossibleHClasses(object_)
                                         : facts_->TryGetPossibleHClassesForRevalidation(object_);
            if (hclasses.has_value()) {
                hclasses_ = std::move(hclasses.value());
                allHClassesAreFresh_ = !facts_->PossibleHClassesAreStale(object_);
                return;
            }
            if (mode == Mode::FRESH_ONLY) {
                return;
            }
            std::optional<ArkSteedHeapRef> constantRef = builder_->TryGetConstantHeapRef(object_);
            ArkSteedHeapBroker *broker = builder_->self->pgoContext_.GetBroker();
            if (!constantRef.has_value() || broker == nullptr) {
                return;
            }
            broker->TryReadRef(*constantRef, [&](JSTaggedValue value) {
                if (!value.IsHeapObject()) {
                    return false;
                }
                hclasses_.push_back(broker->MakeHClassRef(JSTaggedValue(value.GetTaggedObject()->GetClass())));
                hclassesComeFromConstant_ = true;
                return true;
            });
        }

        bool HasHClasses() const
        {
            return !hclasses_.empty();
        }

        bool AllHClassesAreFresh() const
        {
            return HasHClasses() && allHClassesAreFresh_;
        }

        std::optional<NodeInfo::PossibleHClasses> TryGetPossibleHClasses() const
        {
            return HasHClasses() ? std::optional<NodeInfo::PossibleHClasses>(hclasses_) : std::nullopt;
        }

        HClassCheckResult EnsureHClassesFresh(uint32_t bcIndex)
        {
            if (!HasHClasses()) {
                return HClassCheckResult::FAILURE;
            }
            ASSERT(facts_ == builder_->compileInfoFacts_);
            ASSERT(effectEpoch_ == facts_->GetEffectEpoch());
            std::optional<NodeInfo::PossibleHClasses> freshHClasses = facts_->TryGetPossibleHClasses(object_);
            if (freshHClasses.has_value()) {
                if (!ContainsSameHClasses(freshHClasses.value(), hclasses_)) {
                    return HClassCheckResult::FAILURE;
                }
                allHClassesAreFresh_ = true;
                return HClassCheckResult::SUCCESS;
            }
            if (allHClassesAreFresh_) {
                return HClassCheckResult::FAILURE;
            }

            std::optional<NodeInfo::PossibleHClasses> storedHClasses;
            if (!hclassesComeFromConstant_) {
                storedHClasses = facts_->TryGetPossibleHClassesForRevalidation(object_);
                if (!storedHClasses.has_value() || !ContainsSameHClasses(storedHClasses.value(), hclasses_)) {
                    return HClassCheckResult::FAILURE;
                }
            }
            std::optional<std::vector<RequestedHClassInfo>> requestedHClasses = TryBuildRequestedHClasses();
            if (!requestedHClasses.has_value()) {
                return HClassCheckResult::FAILURE;
            }
            KnownHClassesMerger merger(facts_, object_, requestedHClasses.value());
            if (!merger.InputIsValid()) {
                return HClassCheckResult::FAILURE;
            }
            if (merger.RequestedSetIsEmpty()) {
                return builder_->EmitUnconditionalHClassDeopt(bcIndex);
            }
            HClassCheckResult emissionResult =
                builder_->EmitHClassCheck(bcIndex, object_, merger.RequestedHClasses(), merger);
            if (emissionResult != HClassCheckResult::SUCCESS) {
                return emissionResult;
            }
            if (hclassesComeFromConstant_) {
                facts_->RecordPossibleHClasses(object_, hclasses_,
                                               builder_->IsHClassStableForFacts(hclasses_.front(), false));
            } else {
                facts_->MarkPossibleHClassesFresh(object_);
            }
            allHClassesAreFresh_ = true;
            return HClassCheckResult::SUCCESS;
        }

    private:
        std::optional<std::vector<RequestedHClassInfo>> TryBuildRequestedHClasses() const
        {
            ArkSteedHeapBroker *broker = builder_->self->pgoContext_.GetBroker();
            if (broker == nullptr) {
                return std::nullopt;
            }
            std::vector<RequestedHClassInfo> requestedHClasses;
            requestedHClasses.reserve(hclasses_.size());

            for (ArkSteedHClassRef hclassRef : hclasses_) {
                if (!hclassRef.IsSafeForCompile()) {
                    return std::nullopt;
                }
                requestedHClasses.push_back(RequestedHClassInfo {hclassRef, false});
            }
            return requestedHClasses;
        }

        static bool ContainsSameHClasses(const NodeInfo::PossibleHClasses &lhs, const NodeInfo::PossibleHClasses &rhs)
        {
            if (lhs.size() != rhs.size()) {
                return false;
            }
            return std::all_of(lhs.begin(), lhs.end(), [&rhs](ArkSteedHClassRef hclass) {
                return std::any_of(rhs.begin(), rhs.end(),
                    [hclass](ArkSteedHClassRef candidate) { return candidate.Equals(hclass); });
            });
        }

        BytecodeVisitor *builder_ {nullptr};
        ValueVertex *object_ {nullptr};
        CompileInfoFacts *facts_ {nullptr};
        NodeInfo::PossibleHClasses hclasses_;
        uint32_t effectEpoch_ {0};
        bool allHClassesAreFresh_ {false};
        bool hclassesComeFromConstant_ {false};
    };

    ValueVertex *BuildLoadField(ValueVertex *object, PropertyLookupResult plr)
    {
        auto convertHoleToUndefined = [this, plr](ValueVertex *value) -> ValueVertex * {
            if (plr.IsNotHole() || !plr.IsLoadFromIterResult()) {
                return value;
            }
            return self->NewVertex<ConvertHoleToUndefinedVertex>(compileInfoFacts_, currentBlock, {value});
        };
        if (plr.IsInlinedProps()) {
            int32_t offset = static_cast<int32_t>(plr.GetOffset());
            ValueVertex *result =
                self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {object}, offset);
            return convertHoleToUndefined(result);
        }
        ValueVertex *properties = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {object}, static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));
        int32_t offset =
            static_cast<int32_t>(TaggedArray::DATA_OFFSET + plr.GetOffset() * JSTaggedValue::TaggedTypeSize());
        ValueVertex *result =
            self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {properties}, offset);
        return convertHoleToUndefined(result);
    }

    void BuildDeoptIfNotHeapObject(ValueVertex *value)
    {
        const uint32_t bcIndex = currentBcIndex;
        auto inputs = std::initializer_list<ValueVertex *> {value};
        auto query = MakeCseQuery<DeoptIfNotHeapObjectVertex>(inputs);
        VertexBuilder<DeoptIfNotHeapObjectVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Only create on a miss, retaining the standard eager constructor arguments.
            .CreateWith([&]() {
                return self->NewVertexImpl<DeoptIfNotHeapObjectVertex>(currentBlock, inputs, self->chunk_,
                                                                       self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Capture the pre-operation eager state only for a new vertex.
            .WithEagerDeoptState([this, bcIndex](DeoptIfNotHeapObjectVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            // Preserve the same result facts on both a cache hit and a new vertex.
            .UpdateFacts([this, value](DeoptIfNotHeapObjectVertex *) {
                compileInfoFacts_->EnsureType(value, NodeInfo::NodeType::ANY_HEAP_OBJECT);
            })
            .Build();
    }

    void BuildDeoptIfPrototypeChanged(uint32_t bcIndex, ValueVertex *receiver, bool checkProtoChangeMarker,
                                      bool checkNotPrototype)
    {
        auto factory = [&](const auto &inputs) {
            return self->NewVertexImpl<DeoptIfPrototypeChangedVertex>(currentBlock, inputs, self->chunk_,
                                                                      checkProtoChangeMarker, checkNotPrototype,
                                                                      self->preproc_->GetBytecodeOffset(bcIndex));
        };
        auto inputs = std::initializer_list<ValueVertex *> {receiver};
        auto query = MakeCseQuery<DeoptIfPrototypeChangedVertex>(inputs, checkProtoChangeMarker, checkNotPrototype);
        VertexBuilder<DeoptIfPrototypeChangedVertex>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Retain the custom factory's constructor order, distinct from its CSE key.
            .CreateWith([&]() { return factory(inputs); })
            // Install the same bytecode's pre-operation snapshot on new vertices only.
            .WithEagerDeoptState([this, bcIndex](DeoptIfPrototypeChangedVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            .Build();
    }

    void BuildDeoptIfArrayBufferDetached(ValueVertex *receiver, OnHeapMode onHeapMode)
    {
        if (OnHeap::IsOnHeap(onHeapMode)) {
            return;
        }
        BuildEagerCseNode<DeoptIfArrayBufferDetachedVertex>(
            currentBcIndex, std::initializer_list<ValueVertex *> {receiver}, onHeapMode);
    }

    void BuildDeoptIfCOWElements(ValueVertex *elements)
    {
        BuildEagerCseNode<DeoptIfCOWElementsVertex>(currentBcIndex, std::initializer_list<ValueVertex *> {elements});
    }

    void BuildDeoptIfElementsUnstable(ValueVertex *receiver)
    {
        BuildEagerCseNode<DeoptIfElementsUnstableVertex>(currentBcIndex,
                                                         std::initializer_list<ValueVertex *> {receiver});
    }

    void BuildStoreTaggedElement(ValueVertex *elements, ValueVertex *index, ValueVertex *value,
                                 ArkSteedWriteBarrierValueKind provenValueKind = ArkSteedWriteBarrierValueKind::Unknown)
    {
        ArkSteedWriteBarrierValueKind valueKind = provenValueKind == ArkSteedWriteBarrierValueKind::Unknown
                                                      ? ClassifyDirectWriteBarrierValueKind(value)
                                                      : provenValueKind;
        if (valueKind == ArkSteedWriteBarrierValueKind::NonHeap) {
            self->NewVertex<StoreTaggedElementVertex>(compileInfoFacts_, currentBlock, {elements, index, value});
            return;
        }
        self->NewVertex<StoreTaggedElementWithBarrierVertex>(compileInfoFacts_, currentBlock,
                                                             {elements, index, value}, valueKind);
    }

    ValueVertex *BuildCheckedElementIndex(ValueVertex *key)
    {
        if (ValueVertex *index =
                compileInfoFacts_->TryGetAlternative(key, AlternativeNodes::Kind::ELEMENT_INDEX_I32)) {
            return index;
        }
        if (compileInfoFacts_->CheckType(key, NodeInfo::NodeType::INT)) {
            return BuildTaggedIntToI32(key);
        }
        ValueVertex *keyF64 = BuildCheckedNumberToF64(key);
        ValueVertex *index = self->NewVertex<UnsafeF64ToI32Vertex>(compileInfoFacts_, currentBlock,
                                                                   std::initializer_list<ValueVertex *> {keyF64});
        ValueVertex *roundTrip = self->NewVertex<I32ToF64Vertex>(compileInfoFacts_, currentBlock,
                                                                 std::initializer_list<ValueVertex *> {index});
        BuildDeoptIfFloat64Condition(keyF64, roundTrip, Condition::NOT_EQUAL, kungfu::DeoptType::NOTINT7);
        compileInfoFacts_->SetAlternative(key, AlternativeNodes::Kind::ELEMENT_INDEX_I32, index);
        return index;
    }

    struct ResolvedElementStoreHClass {
        JSHClass *hclass {nullptr};
        ArkSteedHClassRef ref {};
    };

    struct ResolvedElementStoreTransitionGroup {
        ResolvedElementStoreHClass target {};
        ValueVertex *targetHClassConstant {nullptr};
        std::vector<ResolvedElementStoreHClass> transitionSources {};
        ElementsKind targetElementsKind {ElementsKind::NONE};
        bool useExactHClassTransition {false};
    };

    HClassCheckResult BuildCheckElementStoreHClasses(uint32_t bcIndex, ValueVertex *receiver,
                                                     const std::vector<ResolvedElementStoreHClass> &expectedHClasses)
    {
        if (expectedHClasses.empty()) {
            return HClassCheckResult::FAILURE;
        }

        std::vector<JSHClass *> rawHClasses;
        std::vector<ArkSteedHClassRef> hclassRefs;
        rawHClasses.reserve(expectedHClasses.size());
        hclassRefs.reserve(expectedHClasses.size());
        for (const ResolvedElementStoreHClass &expected : expectedHClasses) {
            if (expected.hclass == nullptr || !expected.ref.IsSafeForCompile()) {
                return HClassCheckResult::FAILURE;
            }
            rawHClasses.push_back(expected.hclass);
            hclassRefs.push_back(expected.ref);
        }
        return BuildCheckAnyOfHClasses(bcIndex, receiver, rawHClasses, hclassRefs, false, true);
    }

    bool ResolveElementStoreTransitionGroups(const ElementStoreAccessInfo &access,
                                             std::vector<ResolvedElementStoreTransitionGroup> *resolvedGroups)
    {
        if (!access.IsJSArray() || access.transitionGroupCount == 0) {
            return false;
        }

        std::vector<JSHClass *> seenHClasses;
        seenHClasses.reserve(access.caseCount);
        resolvedGroups->reserve(access.transitionGroupCount);
        for (uint32_t groupIndex = 0; groupIndex < access.transitionGroupCount; ++groupIndex) {
            const ElementStoreTransitionGroup &group = access.transitionGroups[groupIndex];
            ResolvedElementStoreTransitionGroup resolved;
            resolved.target.ref = group.targetHClass;
            if (!TryResolveHClassRef(group.targetHClass, &resolved.target.hclass) ||
                !resolved.target.hclass->IsJSArray() || group.targetElementsKind == ElementsKind::NONE ||
                resolved.target.hclass->GetElementsKind() != group.targetElementsKind ||
                std::find(seenHClasses.begin(), seenHClasses.end(), resolved.target.hclass) != seenHClasses.end()) {
                return false;
            }
            seenHClasses.push_back(resolved.target.hclass);
            resolved.targetElementsKind = group.targetElementsKind;
            resolved.useExactHClassTransition = group.useExactHClassTransition;
            if (resolved.useExactHClassTransition) {
                resolved.targetHClassConstant = GetHeapConstant(resolved.target.ref);
                if (resolved.targetHClassConstant == nullptr) {
                    return false;
                }
            }
            resolved.transitionSources.reserve(group.sourceCount);
            for (uint32_t sourceIndex = 0; sourceIndex < group.sourceCount; ++sourceIndex) {
                JSHClass *sourceHClass = nullptr;
                if (!TryResolveHClassRef(group.transitionSources[sourceIndex], &sourceHClass) ||
                    !sourceHClass->IsJSArray() ||
                    std::find(seenHClasses.begin(), seenHClasses.end(), sourceHClass) != seenHClasses.end()) {
                    return false;
                }
                seenHClasses.push_back(sourceHClass);
                resolved.transitionSources.push_back(
                    ResolvedElementStoreHClass {sourceHClass, group.transitionSources[sourceIndex]});
            }
            resolvedGroups->push_back(std::move(resolved));
        }
        return !seenHClasses.empty();
    }

    bool TryExpandAppendTransitionSources(std::vector<ResolvedElementStoreTransitionGroup> *groups)
    {
        for (ResolvedElementStoreTransitionGroup &group : *groups) {
            std::vector<ResolvedElementStoreHClass> expanded = group.transitionSources;
            if (expanded.empty()) {
                expanded.emplace_back(group.target);
            }
            std::vector<ResolvedElementStoreHClass> additions;
            for (const ResolvedElementStoreHClass &source : expanded) {
                ArkSteedHClassRef genericRef;
                JSHClass *generic = TryGetGenericInitialArrayHClass(source.hclass, &genericRef);
                if (generic == nullptr) {
                    continue;
                }
                bool alreadyAccepted = generic == group.target.hclass ||
                    std::any_of(group.transitionSources.begin(), group.transitionSources.end(),
                                [generic](const ResolvedElementStoreHClass &candidate) {
                                    return candidate.hclass == generic;
                                }) ||
                    std::any_of(additions.begin(), additions.end(),
                                [generic](const ResolvedElementStoreHClass &candidate) {
                                    return candidate.hclass == generic;
                                });
                if (!alreadyAccepted) {
                    additions.push_back(ResolvedElementStoreHClass {generic, genericRef});
                }
            }
            group.transitionSources.insert(group.transitionSources.end(), additions.begin(), additions.end());
        }
        return true;
    }

    template <class VertexT, class... Args>
    VertexT *NewElementsKindTransition(const NodeInfo::PossibleHClasses &sourceHClasses,
                                       std::initializer_list<ValueVertex *> inputs, Args &&...args)
    {
        static_assert(CanWrite(VertexT::PROPERTIES));
        auto factory = [&]() {
            return self->NewVertexImpl<VertexT>(currentBlock, inputs, std::forward<Args>(args)...);
        };
        auto classify = [&sourceHClasses](VertexT *) {
            SideEffectDescriptor effect {SideEffectKind::ELEMENTS_KIND_TRANSITION};
            effect.transitionSources = &sourceHClasses;
            return effect;
        };
        return VertexBuilder<VertexT>(*self, {compileInfoFacts_, currentBlock})
            // Create this transition without enabling CSE.
            .CreateWith(factory)
            // Preserve the source HClasses; Build() performs invalidation once.
            .WithEffectClassifier(classify)
            // Merge the exceptional state after invalidation, before normal completion.
            .WithCatchState([this](VertexT *vertex) {
                if constexpr (std::is_base_of_v<ThrowableMixin, VertexT>) {
                    UpdateCatchBlockData(vertex);
                }
            })
            // Keep dependency deopt disabled for this transition's lazy state.
            .WithLazyDeoptState([this](VertexT *vertex) {
                if constexpr (std::is_base_of_v<LazyDeoptimizableMixin, VertexT>) {
                    LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, vertex, false);
                }
            })
            .Build();
    }

    void BuildTransitionElementsKind(ValueVertex *receiver, const ResolvedElementStoreTransitionGroup &group,
                                     ArkSteedHClassRef knownSourceHClass = {})
    {
        NodeInfo::PossibleHClasses sourceHClasses;
        if (knownSourceHClass.IsJSHClass()) {
            sourceHClasses.push_back(knownSourceHClass);
        } else {
            sourceHClasses.reserve(group.transitionSources.size());
            for (const ResolvedElementStoreHClass &source : group.transitionSources) {
                sourceHClasses.push_back(source.ref);
            }
        }
        if (group.useExactHClassTransition) {
            ASSERT(group.targetHClassConstant != nullptr);
            NewElementsKindTransition<TransitionHClassWithBarrierVertex>(
                sourceHClasses, {receiver, group.targetHClassConstant});
            compileInfoFacts_->RecordHClass(receiver, group.target.ref, false);
            return;
        }
        // Mutant backing is rejected by the access-info factory, so changing to the canonical array HClass is enough.
        NewElementsKindTransition<CallRuntimeVertex>(
            sourceHClasses, {receiver, TaggedConstantFromInt32(static_cast<int32_t>(group.targetElementsKind))},
            RTSTUB_ID(UpdateHClassForElementsKind));
        compileInfoFacts_->RecordHClass(receiver, group.target.ref, false);
    }

    ValueVertex *BuildLoadJSArrayLength(ValueVertex *receiver)
    {
        if (ValueVertex *length = compileInfoFacts_->LookupLoadedProperty(receiver, PropertyKey::Length())) {
            return length;
        }
        ValueVertex *length = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {receiver}, static_cast<int32_t>(JSArray::LENGTH_OFFSET));
        compileInfoFacts_->RecordLoadedProperty(receiver, PropertyKey::Length(), length);
        return length;
    }

    ValueVertex *BuildLoadTypedArrayLength(ValueVertex *receiver, JSType type)
    {
        bool isFixedLength = IsFixedLengthTypedArrayType(type);
        if (isFixedLength) {
            if (ValueVertex *length = compileInfoFacts_->LookupLoadedConstantProperty(
                    receiver, PropertyKey::TypedArrayLength())) {
                return length;
            }
        }
        ValueVertex *length = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {receiver}, static_cast<int32_t>(JSTypedArray::ARRAY_LENGTH_OFFSET));
        if (isFixedLength) {
            compileInfoFacts_->RecordLoadedConstantProperty(receiver, PropertyKey::TypedArrayLength(), length);
        }
        return length;
    }

    ValueVertex *BuildLoadElements(ValueVertex *receiver)
    {
        if (ValueVertex *elements = compileInfoFacts_->LookupLoadedProperty(receiver, PropertyKey::Elements())) {
            return elements;
        }
        ValueVertex *elements = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {receiver}, static_cast<int32_t>(JSObject::ELEMENTS_OFFSET));
        compileInfoFacts_->RecordLoadedProperty(receiver, PropertyKey::Elements(), elements);
        return elements;
    }

    void BuildJSArrayElementAppend(ValueVertex *receiver, ValueVertex *index, ValueVertex *value,
                                   ElementsKind elementsKind, CommonStubID fallbackStubID)
    {
        std::optional<int32_t> constantIndex = TryGetInt32Value(index);
        ASSERT(constantIndex.has_value());

        BuildDeoptIfElementsUnstable(receiver);
        ValueVertex *length = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {receiver}, static_cast<int32_t>(JSArray::LENGTH_OFFSET));
        BuildDeoptIfInt32Condition(index, length, Condition::LESS_THAN, kungfu::DeoptType::NOTLEGALIDX1);

        ValueVertex *storedValue = value;
        ArkSteedWriteBarrierValueKind provenValueKind = ArkSteedWriteBarrierValueKind::Unknown;
        if (Elements::IsIntOrHoleInt(elementsKind)) {
            BuildCheckedTaggedIntToI32(value);
            provenValueKind = ArkSteedWriteBarrierValueKind::NonHeap;
        } else if (Elements::IsNumberOrHoleNumber(elementsKind)) {
            BuildCheckedNumberToF64(value);
            provenValueKind = ArkSteedWriteBarrierValueKind::NonHeap;
        } else if (Elements::IsStringOrHoleString(elementsKind)) {
            storedValue = BuildCheckedTaggedString(value);
            provenValueKind = ArkSteedWriteBarrierValueKind::HeapObject;
        } else if (elementsKind == ElementsKind::OBJECT || elementsKind == ElementsKind::HOLE_OBJECT) {
            BuildDeoptIfNotHeapObject(value);
            provenValueKind = ArkSteedWriteBarrierValueKind::HeapObject;
        }

        ValueVertex *elements = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {receiver}, static_cast<int32_t>(JSObject::ELEMENTS_OFFSET));
        ValueVertex *capacity = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {elements}, static_cast<int32_t>(TaggedArray::LENGTH_OFFSET));

        BB *inlineBlock = self->NewBlock();
        BB *growBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        growBlock->SetDeferred(true);
        self->FinishBlockWithBranch<BranchIfInt32CompareVertex>(
            currentBlock, {index, capacity}, inlineBlock, growBlock, Condition::BELOW);

        EnterInternalBlock(inlineBlock);
        BuildDeoptIfCOWElements(elements);
        BuildStoreTaggedElement(elements, index, storedValue, provenValueKind);
        // Inline path performs the store in-place and updates the length itself.
        self->NewVertex<StoreInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {receiver, self->graph_->GetInt32Constant(*constantIndex + 1)},
            static_cast<int32_t>(JSArray::LENGTH_OFFSET));
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(growBlock);
        // Hand off the entire store process (grow + element store + length update) to the
        // runtime stub. The stub matches the slow-path signature of the owning bytecode.
        CommonStubCallWithLazyDeopt({receiver, index, value, GlobalEnv()}, fallbackStubID);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(doneBlock);
    }

    ValueVertex *BuildEnsureWritableElements(ValueVertex *receiver, ValueVertex *elements)
    {
        ValueVertex *writableElements = self->NewVertex<EnsureWritableElementsVertex>(
            compileInfoFacts_, currentBlock, {elements, receiver});
        compileInfoFacts_->RecordLoadedProperty(receiver, PropertyKey::Elements(), writableElements);
        return writableElements;
    }

    void BuildJSArrayElementStore(ValueVertex *receiver, ValueVertex *index, ValueVertex *value,
                                  ElementsKind elementsKind, bool handlesCOW)
    {
        BuildDeoptIfElementsUnstable(receiver);
        ValueVertex *length = BuildLoadJSArrayLength(receiver);
        BuildDeoptIfInt32Condition(index, length, Condition::GREATER_THAN_OR_EQUAL,
                                   kungfu::DeoptType::NOTLEGALIDX1);
        ValueVertex *elements = BuildLoadElements(receiver);
        if (handlesCOW) {
            elements = BuildEnsureWritableElements(receiver, elements);
        } else {
            BuildDeoptIfCOWElements(elements);
        }
        if (Elements::IsIntOrHoleInt(elementsKind)) {
            BuildCheckedTaggedIntToI32(value);
            BuildStoreTaggedElement(elements, index, value, ArkSteedWriteBarrierValueKind::NonHeap);
            return;
        }
        if (Elements::IsNumberOrHoleNumber(elementsKind)) {
            BuildCheckedNumberToF64(value);
            BuildStoreTaggedElement(elements, index, value, ArkSteedWriteBarrierValueKind::NonHeap);
            return;
        }
        if (Elements::IsStringOrHoleString(elementsKind)) {
            ValueVertex *stringValue = BuildCheckedTaggedString(value);
            BuildStoreTaggedElement(elements, index, stringValue, ArkSteedWriteBarrierValueKind::HeapObject);
            return;
        }
        bool objectElements = elementsKind == ElementsKind::OBJECT || elementsKind == ElementsKind::HOLE_OBJECT;
        if (objectElements) {
            BuildDeoptIfNotHeapObject(value);
        }
        BuildStoreTaggedElement(elements, index, value,
                                objectElements ? ArkSteedWriteBarrierValueKind::HeapObject
                                               : ArkSteedWriteBarrierValueKind::Unknown);
    }

    bool BuildJSArrayElementStoreInBoundsDispatch(const ElementStoreAccessInfo &access,
                                                  const std::vector<ResolvedElementStoreTransitionGroup> &groups,
                                                  JSHClass *knownHClass, ValueVertex *receiver, ValueVertex *index,
                                                  ValueVertex *value)
    {
        return BuildJSArrayElementStoreDispatchImpl(
            access, groups, knownHClass, receiver, index, value,
            [this, handlesCOW = access.handlesCOW](ValueVertex *receiver, ValueVertex *index,
                                                  ValueVertex *value, ElementsKind kind) {
                BuildJSArrayElementStore(receiver, index, value, kind, handlesCOW);
            });
    }

    bool BuildJSArrayElementAppendDispatch(const ElementStoreAccessInfo &access,
                                           const std::vector<ResolvedElementStoreTransitionGroup> &groups,
                                           JSHClass *knownHClass, ValueVertex *receiver, ValueVertex *index,
                                           ValueVertex *value, CommonStubID fallbackStubID)
    {
        return BuildJSArrayElementStoreDispatchImpl(
            access, groups, knownHClass, receiver, index, value,
            [this, fallbackStubID](ValueVertex *receiver, ValueVertex *index, ValueVertex *value, ElementsKind kind) {
                BuildJSArrayElementAppend(receiver, index, value, kind, fallbackStubID);
            });
    }

    template <typename StoreAction>
    bool BuildJSArrayElementStoreDispatchImpl(const ElementStoreAccessInfo &access,
                                              const std::vector<ResolvedElementStoreTransitionGroup> &groups,
                                              JSHClass *knownHClass, ValueVertex *receiver, ValueVertex *index,
                                              ValueVertex *value, StoreAction storeAction)
    {
        if (knownHClass != nullptr) {
            for (const ResolvedElementStoreTransitionGroup &group : groups) {
                if (knownHClass == group.target.hclass) {
                    storeAction(receiver, index, value, group.targetElementsKind);
                    return true;
                }
                auto source = std::find_if(group.transitionSources.begin(), group.transitionSources.end(),
                                           [knownHClass](const ResolvedElementStoreHClass &candidate) {
                                               return candidate.hclass == knownHClass;
                                           });
                if (source != group.transitionSources.end()) {
                    BuildTransitionElementsKind(receiver, group, source->ref);
                    storeAction(receiver, index, value, group.targetElementsKind);
                    return true;
                }
            }
            UNREACHABLE();
        }

        struct DispatchEntry {
            const ResolvedElementStoreHClass *hclass {nullptr};
            uint32_t hclassHandleIndex {0};
            uint32_t groupIndex {0};
            bool needsTransition {false};
        };
        std::vector<DispatchEntry> entries;
        entries.reserve(access.caseCount + groups.size());
        for (uint32_t groupIndex = 0; groupIndex < groups.size(); ++groupIndex) {
            entries.push_back(DispatchEntry {&groups[groupIndex].target, 0, groupIndex, false});
            for (const ResolvedElementStoreHClass &source : groups[groupIndex].transitionSources) {
                entries.push_back(DispatchEntry {&source, 0, groupIndex, true});
            }
        }
        if (entries.empty()) {
            UNREACHABLE();
        }
        for (DispatchEntry &entry : entries) {
            std::optional<uint32_t> handleIndex = GetHeapConstantHandleIndex(entry.hclass->ref);
            if (!handleIndex.has_value()) {
                return false;
            }
            entry.hclassHandleIndex = handleIndex.value();
        }

        std::vector<BB *> checkBlocks;
        checkBlocks.reserve(entries.size());
        for (uint32_t i = 0; i < entries.size(); ++i) {
            checkBlocks.push_back(self->NewBlock());
        }
        std::vector<BB *> actionBlocks;
        std::vector<BB *> transitionBlocks;
        actionBlocks.reserve(groups.size());
        transitionBlocks.reserve(groups.size());
        for (const ResolvedElementStoreTransitionGroup &group : groups) {
            actionBlocks.push_back(self->NewBlock());
            transitionBlocks.push_back(group.transitionSources.empty() ? nullptr : self->NewBlock());
        }
        std::vector<BB *> dispatchLandingBlocks;
        dispatchLandingBlocks.reserve(entries.size());
        // Keep conditional dispatch edges out of shared action blocks so RA can emit edge moves on the landing jump.
        for (uint32_t i = 0; i < entries.size(); ++i) {
            dispatchLandingBlocks.push_back(self->NewBlock());
        }
        BB *primitiveDeoptBlock = self->NewBlock();
        BB *hclassMissDeoptBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        primitiveDeoptBlock->SetDeferred(true);
        hclassMissDeoptBlock->SetDeferred(true);

        self->FinishBlockWithBranch<BranchIfTaggedHeapObjectVertex>(currentBlock, {receiver}, checkBlocks.front(),
                                                                    primitiveDeoptBlock);

        ValueVertex *actualHClass = nullptr;
        for (uint32_t i = 0; i < entries.size(); ++i) {
            EnterInternalBlock(checkBlocks[i]);
            if (actualHClass == nullptr) {
                actualHClass = self->NewVertex<LoadHClassAddressVertex>(
                    compileInfoFacts_, currentBlock, std::initializer_list<ValueVertex *> {receiver});
            }
            BB *nextBlock = i + 1 < entries.size() ? checkBlocks[i + 1] : hclassMissDeoptBlock;
            self->FinishBlockWithBranch<BranchIfHClassInVertex>(
                currentBlock, {actualHClass}, dispatchLandingBlocks[i], nextBlock, self->chunk_,
                std::vector<uint32_t> {entries[i].hclassHandleIndex}, true);
        }

        for (uint32_t i = 0; i < entries.size(); ++i) {
            EnterInternalBlock(dispatchLandingBlocks[i]);
            BB *destination = entries[i].needsTransition ? transitionBlocks[entries[i].groupIndex]
                                                         : actionBlocks[entries[i].groupIndex];
            self->FinishBlockWithJump(currentBlock, destination);
        }

        for (uint32_t groupIndex = 0; groupIndex < groups.size(); ++groupIndex) {
            if (transitionBlocks[groupIndex] != nullptr) {
                EnterInternalBlock(transitionBlocks[groupIndex]);
                BuildTransitionElementsKind(receiver, groups[groupIndex]);
                self->FinishBlockWithJump(currentBlock, actionBlocks[groupIndex]);
            }

            EnterInternalBlock(actionBlocks[groupIndex]);
            // Both the target-map edge and the completed transition reach this block with the target HClass.
            compileInfoFacts_->RecordHClass(receiver, groups[groupIndex].target.ref, false);
            storeAction(receiver, index, value, groups[groupIndex].targetElementsKind);
            self->FinishBlockWithJump(currentBlock, doneBlock);
        }

        auto buildDeoptBlock = [&](BB *deoptBlock) {
            EnterInternalBlock(deoptBlock);
            auto *deopt =
                self->FinishBlockWith<DeoptVertex>(currentBlock, {}, self->chunk_, kungfu::DeoptType::KEYMISSMATCH,
                                                   self->preproc_->GetBytecodeOffset(currentBcIndex));
            deopt->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(currentBcIndex));
        };
        buildDeoptBlock(primitiveDeoptBlock);
        buildDeoptBlock(hclassMissDeoptBlock);

        EnterInternalBlock(doneBlock);
        return true;
    }

    // Find a known HClass among the transition groups. Returns nullptr if `receiver` is not known
    // to be one of the target / source HClasses of any group.
    JSHClass *FindKnownJSArrayHClass(
        ValueVertex *receiver, const std::vector<ResolvedElementStoreTransitionGroup> &groups)
    {
        JSHClass *knownJSArrayHClass = TryGetFreshKnownHClass(receiver);
        if (knownJSArrayHClass == nullptr) {
            return nullptr;
        }
        for (const ResolvedElementStoreTransitionGroup &group : groups) {
            if (knownJSArrayHClass == group.target.hclass) {
                return knownJSArrayHClass;
            }
            if (std::any_of(group.transitionSources.begin(), group.transitionSources.end(),
                            [knownJSArrayHClass](const ResolvedElementStoreHClass &source) {
                                return source.hclass == knownJSArrayHClass;
                            })) {
                return knownJSArrayHClass;
            }
        }
        return nullptr;
    }

    bool TryLowerElementStoreInBounds(uint32_t bcIndex, const ElementStoreAccessInfo &access,
                                      ValueVertex *receiver, ValueVertex *key, ValueVertex *value)
    {
        if ((!access.IsJSArray() && !access.IsTypedArray()) || access.caseCount == 0) {
            return false;
        }

        if (access.IsTypedArray()) {
            return TryLowerElementStoreTypedArray(bcIndex, access, receiver, key, value);
        }
        std::vector<ResolvedElementStoreTransitionGroup> jsArrayGroups;
        if (!ResolveElementStoreTransitionGroups(access, &jsArrayGroups)) {
            return false;
        }
        JSHClass *knownJSArrayHClass = FindKnownJSArrayHClass(receiver, jsArrayGroups);
        ValueVertex *index = BuildCheckedNonNegativeIndex(key);
        return BuildJSArrayElementStoreInBoundsDispatch(
            access, jsArrayGroups, knownJSArrayHClass, receiver, index, value);
    }

    bool TryLowerElementStoreAppend(uint32_t bcIndex, const ElementStoreAccessInfo &access,
                                    ValueVertex *receiver, ValueVertex *key, ValueVertex *value,
                                    CommonStubID fallbackStubID)
    {
        if (!access.IsJSArray() || access.caseCount == 0) {
            return false;
        }

        std::vector<ResolvedElementStoreTransitionGroup> jsArrayGroups;
        if (!ResolveElementStoreTransitionGroups(access, &jsArrayGroups)) {
            return false;
        }
        if (!TryExpandAppendTransitionSources(&jsArrayGroups)) {
            return false;
        }
        JSHClass *knownJSArrayHClass = FindKnownJSArrayHClass(receiver, jsArrayGroups);
        ValueVertex *index = BuildCheckedNonNegativeIndex(key);
        if (!TryGetInt32Value(index).has_value()) {
            return false;
        }
        return BuildJSArrayElementAppendDispatch(
            access, jsArrayGroups, knownJSArrayHClass, receiver, index, value, fallbackStubID);
    }

    ValueVertex *BuildCheckedNonNegativeIndex(ValueVertex *key)
    {
        ValueVertex *index = BuildCheckedElementIndex(key);
        ValueVertex *zero = self->graph_->GetInt32Constant(0);
        BuildDeoptIfInt32Condition(index, zero, Condition::LESS_THAN, kungfu::DeoptType::INDEXLESSZERO);
        return index;
    }

    bool TryLowerElementStoreTypedArray(uint32_t bcIndex, const ElementStoreAccessInfo &access,
                                        ValueVertex *receiver, ValueVertex *key, ValueVertex *value)
    {
        std::vector<ResolvedElementStoreHClass> receiverHClasses;
        receiverHClasses.reserve(access.caseCount);
        for (uint32_t i = 0; i < access.caseCount; ++i) {
            JSHClass *receiverHClass = nullptr;
            if (!TryResolveHClassRef(access.cases[i].expectedHClass, &receiverHClass) ||
                !receiverHClass->IsTypedArray() || receiverHClass->GetObjectType() != access.typedArrayType) {
                return false;
            }
            receiverHClasses.push_back(
                ResolvedElementStoreHClass {receiverHClass, access.cases[i].expectedHClass});
        }
        HClassCheckResult checkResult =
            BuildCheckElementStoreHClasses(bcIndex, receiver, receiverHClasses);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }

        ValueVertex *index = BuildCheckedNonNegativeIndex(key);
        BuildDeoptIfArrayBufferDetached(receiver, access.onHeapMode);
        ValueVertex *length = BuildLoadTypedArrayLength(receiver, access.typedArrayType);
        BuildDeoptIfInt32Condition(index, length, Condition::GREATER_THAN_OR_EQUAL,
                                   kungfu::DeoptType::NOTLEGALIDX1);
        switch (access.typedArrayType) {
            case JSType::JS_INT8_ARRAY:
            case JSType::JS_UINT8_ARRAY:
            case JSType::JS_INT16_ARRAY:
            case JSType::JS_UINT16_ARRAY:
            case JSType::JS_INT32_ARRAY:
            case JSType::JS_UINT32_ARRAY: {
                BuildTruncatingNumberTypedArrayStore(receiver, index, value, access);
                return true;
            }
            case JSType::JS_UINT8_CLAMPED_ARRAY:
                BuildClampedUint8TypedArrayStore(receiver, index, value, access);
                return true;
            case JSType::JS_FLOAT32_ARRAY:
            case JSType::JS_FLOAT64_ARRAY: {
                ValueVertex *doubleValue = BuildCheckedNumberToF64(value);
                self->NewVertex<StoreFloatTypedArrayElementVertex>(compileInfoFacts_, currentBlock,
                                                                   {receiver, index, doubleValue},
                                                                   access.typedArrayType, access.onHeapMode);
                return true;
            }
            default:
                UNREACHABLE();
        }
    }

    template <class VertexT, class InputRange = std::initializer_list<ValueVertex *>, class... Args>
    VertexT *NewFieldStore(PropertyKey key, const InputRange &inputs, Args &&...args)
    {
        static_assert(CanWrite(VertexT::PROPERTIES));
        auto factory = [&]() {
            return self->NewVertexImpl<VertexT>(currentBlock, inputs, std::forward<Args>(args)...);
        };
        auto classify = [key](VertexT *vertex) {
            SideEffectDescriptor effect = ArkSteedSideEffectClassifier::Classify(vertex);
            ASSERT(effect.kind == SideEffectKind::FIELD_WRITE);
            effect.propertyKey = key;
            return effect;
        };
        return VertexBuilder<VertexT>(*self, {compileInfoFacts_, currentBlock})
            // Create the original store without enabling CSE.
            .CreateWith(factory)
            // Install any eager snapshot before the store invalidates facts.
            .WithEagerDeoptState([this](VertexT *vertex) {
                if constexpr (CanEagerDeopt(VertexT::PROPERTIES)) {
                    vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(currentBcIndex));
                }
            })
            // Preserve property-key precision; Build() owns invalidation.
            .WithEffectClassifier(classify)
            // Merge catch state after invalidation and before normal completion.
            .WithCatchState([this](VertexT *vertex) {
                if constexpr (std::is_base_of_v<ThrowableMixin, VertexT>) {
                    UpdateCatchBlockData(vertex);
                }
            })
            // Preserve the existing exception-only lazy-deopt policy.
            .WithLazyDeoptState([this](VertexT *vertex) {
                if constexpr (std::is_base_of_v<LazyDeoptimizableMixin, VertexT>) {
                    LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, vertex, false);
                }
            })
            .Build();
    }

    void BuildStoreTaggedField(ValueVertex *object, int32_t offset, ValueVertex *value,
                               PropertyKey key = PropertyKey::Unknown(),
                               ArkSteedWriteBarrierValueKind provenValueKind = ArkSteedWriteBarrierValueKind::Unknown)
    {
        ArkSteedWriteBarrierValueKind valueKind = provenValueKind == ArkSteedWriteBarrierValueKind::Unknown
                                                      ? ClassifyDirectWriteBarrierValueKind(value)
                                                      : provenValueKind;
        if (valueKind == ArkSteedWriteBarrierValueKind::NonHeap) {
            NewFieldStore<StoreTaggedFieldVertex>(key, {object, value}, offset);
            return;
        }
        NewFieldStore<StoreTaggedFieldWithBarrierVertex>(key, {object, value}, offset, valueKind);
    }

    void BuildStoreField(ValueVertex *object, ValueVertex *value, PropertyLookupResult plr, PropertyKey key)
    {
        if (plr.IsInlinedProps()) {
            BuildStoreTaggedField(object, static_cast<int32_t>(plr.GetOffset()), value, key);
            return;
        }
        ValueVertex *properties = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {object}, static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));
        int32_t offset = static_cast<int32_t>(
            TaggedArray::DATA_OFFSET + plr.GetOffset() * JSTaggedValue::TaggedTypeSize());
        BuildStoreTaggedField(properties, offset, value, key);
    }

    ValueVertex *BuildPropertyLoadSource(uint32_t bcIndex, ValueVertex *object, const NamedLoadAccessInfo &accessInfo)
    {
        if (accessInfo.holderDepth <= 0) {
            return object;
        }
        if (accessInfo.hasStableProtoChain) {
            if (accessInfo.holderHandleIndex == JitCompilationEnv::INVALID_HEAP_CONSTANT_INDEX ||
                !accessInfo.holderRef.IsSafeForCompile()) {
                return nullptr;
            }
            return GetHeapConstant(accessInfo.holderRef);
        }
        if (accessInfo.expectedPrototypeHClassRefs.size() != accessInfo.holderDepth) {
            return nullptr;
        }
        std::vector<uint32_t> expectedHClassHandleIndices;
        if (!GetHeapConstantHandleIndices(accessInfo.expectedPrototypeHClassRefs, &expectedHClassHandleIndices)) {
            return nullptr;
        }
        return VertexBuilder<LoadPrototypeHolderByHClassVertex>(*self, {compileInfoFacts_, currentBlock})
            // This holder lookup stays uncached and keeps its specialized constructor order.
            .CreateWith([&]() {
                return self->NewVertexImpl<LoadPrototypeHolderByHClassVertex>(
                    currentBlock, {object}, self->chunk_, accessInfo.holderDepth, expectedHClassHandleIndices,
                    self->preproc_->GetBytecodeOffset(bcIndex));
            })
            // Install the same bytecode's eager snapshot immediately after creation.
            .WithEagerDeoptState([this, bcIndex](LoadPrototypeHolderByHClassVertex *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            .Build();
    }

    bool TryResolveHClassRef(const ArkSteedHClassRef &ref, JSHClass **hclass) const
    {
        auto *broker = self->pgoContext_.GetBroker();
        if (hclass == nullptr || broker == nullptr) {
            return false;
        }
        *hclass = broker->TryGetHClass(ref);
        return *hclass != nullptr;
    }

    JSHClass *TryGetGenericInitialArrayHClass(JSHClass *receiverHClass, ArkSteedHClassRef *genericHClassRef) const
    {
        auto *broker = self->pgoContext_.GetBroker();
        return broker == nullptr ? nullptr : broker->TryGetGenericInitialArrayHClass(receiverHClass, genericHClassRef);
    }

    std::optional<uint32_t> GetHeapConstantHandleIndex(const ArkSteedHeapRef &ref) const
    {
        auto *broker = self->pgoContext_.GetBroker();
        uint32_t handleIndex = JitCompilationEnv::INVALID_HEAP_CONSTANT_INDEX;
        if (g_isEnableCMCGC || broker == nullptr || !broker->TryGetHeapConstantIndex(ref, &handleIndex)) {
            return std::nullopt;
        }
        return handleIndex;
    }

    std::optional<uint32_t> GetHeapConstantNameHandleIndex(const ArkSteedNameRef &ref) const
    {
        return ref.IsName() ? GetHeapConstantHandleIndex(ref) : std::nullopt;
    }

    bool GetHeapConstantHandleIndices(const std::vector<ArkSteedHClassRef> &refs,
                                      std::vector<uint32_t> *handleIndices) const
    {
        if (handleIndices == nullptr) {
            return false;
        }
        handleIndices->clear();
        handleIndices->reserve(refs.size());
        for (const ArkSteedHClassRef &ref : refs) {
            std::optional<uint32_t> handleIndex = GetHeapConstantHandleIndex(ref);
            if (!handleIndex.has_value()) {
                return false;
            }
            handleIndices->push_back(handleIndex.value());
        }
        return true;
    }

    ValueVertex *GetHeapConstant(const ArkSteedHeapRef &ref)
    {
        auto handleIndex = GetHeapConstantHandleIndex(ref);
        if (!handleIndex.has_value()) {
            return nullptr;
        }
        JSType type;
        if (!self->pgoContext_.GetBroker()->TryGetObjectType(ref, &type)) {
            return nullptr;
        }
        return self->graph_->GetHeapConstant(handleIndex.value(), static_cast<uint16_t>(NodeTypeFromJSType(type)));
    }

    JSHClass *TryGetFreshKnownHClass(ValueVertex *receiver) const
    {
        return self->pgoContext_.GetBroker()->TryGetHClass(compileInfoFacts_->TryGetHClass(receiver));
    }

    HClassCheckResult RequireKnownHClass(uint32_t bcIndex, const NamedStoreAccessInfo &access, ValueVertex *receiver,
                                         JSHClass *receiverHClass)
    {
        if (receiverHClass == nullptr) {
            return HClassCheckResult::FAILURE;
        }
        return BuildCheckSingleHClass(bcIndex, receiver, receiverHClass, access.expectedHClass, false,
                                      access.dependencies.canAssumeStableHClass);
    }

    bool TryLowerNamedStoreShared(uint32_t bcIndex, const NamedStoreAccessInfo &access, ValueVertex *receiver,
                                  ValueVertex *value, PropertyKey key)
    {
        JSHClass *receiverHClass = nullptr;
        if (access.mode != AccessMode::NAMED_STORE || !access.isSharedStore || !access.holderIsReceiver ||
            !TryResolveHClassRef(access.expectedHClass, &receiverHClass)) {
            return false;
        }
        HClassCheckResult checkResult = RequireKnownHClass(bcIndex, access, receiver, receiverHClass);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }

        ValueVertex *storeTarget = receiver;
        if (access.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY) {
            storeTarget = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {receiver},
                                                                 static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));
        } else if (access.fieldStorage != AccessFieldStorage::IN_OBJECT) {
            return false;
        }

        auto *prepareField = BuildThrowableNode<PrepareSharedStoreFieldVertex>(
            std::initializer_list<ValueVertex *> {value}, true, false, false, access.handlerInfo);
        NewFieldStore<StoreSharedFieldWithBarrierVertex>(
            key, std::initializer_list<ValueVertex *> {storeTarget, prepareField}, access.fieldOffset);
        return true;
    }

    bool TryLowerNamedStoreAccessor(uint32_t bcIndex, const NamedStoreAccessInfo &access, ValueVertex *receiver,
                                    ValueVertex *value)
    {
        if (access.mode != AccessMode::NAMED_STORE || access.kind != AccessKind::ACCESSOR) {
            return false;
        }

        ValueVertex *holder = receiver;
        if (!access.holderIsReceiver) {
            holder = BuildPrototypeHolder(access);
            if (holder == nullptr) {
                return false;
            }
        }

        ValueVertex *accessorHolder = holder;
        if (access.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY) {
            accessorHolder = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {holder},
                                                                    static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));
        } else if (access.fieldStorage != AccessFieldStorage::IN_OBJECT) {
            return false;
        }
        ValueVertex *accessor = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock,
                                                                       {accessorHolder}, access.fieldOffset);

        BB *internalAccessorBlock = self->NewBlock();
        BB *loadSetterBlock = self->NewBlock();
        BB *undefinedSetterBlock = self->NewBlock();
        BB *callSetterBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        internalAccessorBlock->SetDeferred(true);
        undefinedSetterBlock->SetDeferred(true);

        self->FinishBlockWithBranch<BranchIfObjectTypeVertex>(currentBlock, {accessor}, internalAccessorBlock,
                                                              loadSetterBlock, JSType::INTERNAL_ACCESSOR);

        EnterInternalBlock(internalAccessorBlock);
        RuntimeCallWithLazyDeopt({receiver, accessor, value}, RTSTUB_ID(CallInternalSetter));
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(loadSetterBlock);
        ValueVertex *setter = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {accessor},
                                                                     static_cast<int32_t>(AccessorData::SETTER_OFFSET));

        self->FinishBlockWithBranch<BranchIfReferenceEqualVertex>(currentBlock, {setter, self->undefinedValue_},
                                                                  undefinedSetterBlock, callSetterBlock);

        EnterInternalBlock(undefinedSetterBlock);
        RuntimeCallWithLazyDeopt({}, RTSTUB_ID(ThrowSetterIsUndefinedException), SideEffectKind::UNKNOWN_CALL, false);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(callSetterBlock);
        ValueVertex *call = BuildCallVertex(
            std::initializer_list<ValueVertex *> {setter, self->undefinedValue_, receiver, value}, 1, nullptr, false);
        // A terminating inline has consumed the call-setter path already:
        // currentBlock is the inline terminal block and must not be finished again.
        if (call != nullptr) {
            self->FinishBlockWithJump(currentBlock, doneBlock);
        }

        EnterInternalBlock(doneBlock);
        return true;
    }

    bool BuildNamedStoreEagerGuards(uint32_t bcIndex, const NamedStoreAccessInfo &access, ValueVertex *receiver,
                                    bool checkNotPrototype = false)
    {
        bool needsStableProtoChain =
            access.hasProtoCell || !access.holderIsReceiver || access.kind == AccessKind::TRANSITION;
        bool needsProtoMarker = needsStableProtoChain && !access.dependencies.canAssumeStableProtoChain;
        checkNotPrototype = checkNotPrototype && !access.dependencies.canAssumeNotPrototype;
        if (!needsProtoMarker && !checkNotPrototype) {
            return true;
        }
        BuildDeoptIfPrototypeChanged(bcIndex, receiver, needsProtoMarker, checkNotPrototype);
        return true;
    }

    ValueVertex *BuildPrototypeHolder(const NamedStoreAccessInfo &access)
    {
        return access.holder.IsSafeForCompile() ? GetHeapConstant(access.holder) : nullptr;
    }

    ValueVertex *BuildCheckedNamedStoreValue(AccessFieldRepresentation representation, ValueVertex *value)
    {
        switch (representation) {
            case AccessFieldRepresentation::TAGGED:
                return value;
            case AccessFieldRepresentation::INT32:
                return BuildCheckedTaggedIntToI32(value);
            case AccessFieldRepresentation::DOUBLE:
                return BuildCheckedNumberToF64(value);
            default:
                return nullptr;
        }
    }

    void BuildPreparedNamedStoreField(ValueVertex *storeTarget, int32_t offset, ValueVertex *value,
                                      AccessFieldRepresentation representation,
                                      PropertyKey key = PropertyKey::Unknown())
    {
        switch (representation) {
            case AccessFieldRepresentation::TAGGED:
                BuildStoreTaggedField(storeTarget, offset, value, key);
                return;
            case AccessFieldRepresentation::INT32:
                NewFieldStore<StoreInt32FieldVertex>(
                    key, std::initializer_list<ValueVertex *> {storeTarget, value}, offset);
                return;
            case AccessFieldRepresentation::DOUBLE:
                NewFieldStore<StoreDoubleFieldVertex>(
                    key, std::initializer_list<ValueVertex *> {storeTarget, value}, offset);
                return;
            default:
                UNREACHABLE();
        }
    }

    bool TryLowerNamedStoreTransition(uint32_t bcIndex, const NamedStoreAccessInfo &access, ValueVertex *receiver,
                                      ValueVertex *value)
    {
        JSHClass *receiverHClass = nullptr;
        JSHClass *transitionHClass = nullptr;
        bool supportedRepresentation = access.fieldRepresentation == AccessFieldRepresentation::TAGGED ||
                                       access.fieldRepresentation == AccessFieldRepresentation::INT32 ||
                                       access.fieldRepresentation == AccessFieldRepresentation::DOUBLE;
        if (access.mode != AccessMode::NAMED_STORE || access.kind != AccessKind::TRANSITION ||
            !access.holderIsReceiver || !supportedRepresentation ||
            !TryResolveHClassRef(access.expectedHClass, &receiverHClass) ||
            !TryResolveHClassRef(access.transitionHClass, &transitionHClass)) {
            return false;
        }
        if (access.fieldStorage != AccessFieldStorage::IN_OBJECT &&
            access.fieldStorage != AccessFieldStorage::PROPERTIES_ARRAY) {
            return false;
        }
        ValueVertex *transitionHClassValue = GetHeapConstant(access.transitionHClass);
        if (transitionHClassValue == nullptr) {
            return false;
        }
        if (receiverHClass->IsPrototype()) {
            return false;
        }
        HClassCheckResult checkResult = RequireKnownHClass(bcIndex, access, receiver, receiverHClass);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }

        if (!BuildNamedStoreEagerGuards(bcIndex, access, receiver, true)) {
            return false;
        }
        ValueVertex *preparedValue = BuildCheckedNamedStoreValue(access.fieldRepresentation, value);
        if (preparedValue == nullptr) {
            return false;
        }

        self->NewVertex<TransitionHClassWithBarrierVertex>(compileInfoFacts_, currentBlock,
                                                           {receiver, transitionHClassValue});

        if (access.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY) {
            ValidateCommonStubCallArgs({receiver}, CommonStubID::EnsurePropertiesCapacity);
            auto *properties = BuildThrowableNode<EnsurePropertiesCapacityVertex>(
                std::initializer_list<ValueVertex *> {receiver}, true, false, false,
                static_cast<int32_t>(access.fieldIndex));
            BuildPreparedNamedStoreField(properties, access.fieldOffset, preparedValue, access.fieldRepresentation);
        } else {
            BuildPreparedNamedStoreField(receiver, access.fieldOffset, preparedValue, access.fieldRepresentation);
        }
        compileInfoFacts_->RecordHClass(
            receiver, access.transitionHClass, IsHClassStableForFacts(access.transitionHClass, false));
        return true;
    }

    bool CanLowerNamedStoreField(const NamedStoreAccessInfo &access) const
    {
        JSHClass *receiverHClass = nullptr;
        if (access.mode != AccessMode::NAMED_STORE || !TryResolveHClassRef(access.expectedHClass, &receiverHClass)) {
            return false;
        }
        bool hasSupportedStorage = access.fieldStorage == AccessFieldStorage::IN_OBJECT ||
                                   access.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY;
        if (!hasSupportedStorage) {
            return false;
        }
        if (access.kind == AccessKind::TRANSITION) {
            JSHClass *transitionHClass = nullptr;
            bool hasSupportedRepresentation = access.fieldRepresentation == AccessFieldRepresentation::TAGGED ||
                                              access.fieldRepresentation == AccessFieldRepresentation::INT32 ||
                                              access.fieldRepresentation == AccessFieldRepresentation::DOUBLE;
            return access.holderIsReceiver && hasSupportedRepresentation && !receiverHClass->IsPrototype() &&
                   TryResolveHClassRef(access.transitionHClass, &transitionHClass);
        }
        if (access.isSharedStore) {
            return access.holderIsReceiver;
        }
        if (access.kind == AccessKind::ACCESSOR) {
            if (access.holderIsReceiver) {
                return true;
            }
            JSHClass *holderHClass = nullptr;
            return access.HasHolderHClass() && TryResolveHClassRef(access.holderHClass, &holderHClass);
        }
        if (!access.IsDataField()) {
            return false;
        }
        return access.fieldRepresentation == AccessFieldRepresentation::TAGGED ||
               access.fieldRepresentation == AccessFieldRepresentation::INT32 ||
               access.fieldRepresentation == AccessFieldRepresentation::DOUBLE;
    }

    bool TryLowerNamedStoreField(uint32_t bcIndex, const NamedStoreAccessInfo &access,
                                 ValueVertex *receiver, ValueVertex *value, PropertyKey key)
    {
        if (access.kind == AccessKind::TRANSITION) {
            return TryLowerNamedStoreTransition(bcIndex, access, receiver, value);
        }
        if (access.isSharedStore) {
            return TryLowerNamedStoreShared(bcIndex, access, receiver, value, key);
        }
        if (access.mode != AccessMode::NAMED_STORE) {
            return false;
        }

        JSHClass *receiverHClass = nullptr;
        if (!TryResolveHClassRef(access.expectedHClass, &receiverHClass)) {
            return false;
        }
        HClassCheckResult checkResult = RequireKnownHClass(bcIndex, access, receiver, receiverHClass);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }
        if (!BuildNamedStoreEagerGuards(bcIndex, access, receiver)) {
            return false;
        }
        if (access.kind == AccessKind::ACCESSOR) {
            return TryLowerNamedStoreAccessor(bcIndex, access, receiver, value);
        }
        if (!access.IsDataField()) {
            return false;
        }

        ValueVertex *storeTarget = receiver;
        if (access.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY) {
            storeTarget = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {receiver},
                                                                 static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));
        } else if (access.fieldStorage != AccessFieldStorage::IN_OBJECT) {
            return false;
        }

        if (access.fieldRepresentation != AccessFieldRepresentation::TAGGED) {
            if (access.fieldRepresentation != AccessFieldRepresentation::INT32 &&
                access.fieldRepresentation != AccessFieldRepresentation::DOUBLE) {
                return false;
            }
            ChunkVector<ValueVertex *> storeInputs(self->chunk_);
            storeInputs.emplace_back(storeTarget);
            storeInputs.emplace_back(value);
            if (access.fieldRepresentation == AccessFieldRepresentation::INT32) {
                NewFieldStore<StoreInt32FieldWithRepVertex>(
                    key, storeInputs, self->chunk_, access.fieldOffset,
                    self->preproc_->GetBytecodeOffset(bcIndex));
            } else {
                NewFieldStore<StoreDoubleFieldWithRepVertex>(
                    key, storeInputs, self->chunk_, access.fieldOffset,
                    self->preproc_->GetBytecodeOffset(bcIndex));
            }
            return true;
        }

        BuildStoreTaggedField(storeTarget, access.fieldOffset, value, key);
        if (access.holderIsReceiver) {
            compileInfoFacts_->RecordLoadedProperty(receiver, key, value);
        }
        return true;
    }

    static bool IsLocalTaggedStoreField(const NamedStoreAccessInfo &access)
    {
        return access.mode == AccessMode::NAMED_STORE && !access.isSharedStore && !access.hasProtoCell &&
               access.IsDataField() && access.holderIsReceiver &&
               access.fieldRepresentation == AccessFieldRepresentation::TAGGED &&
               (access.fieldStorage == AccessFieldStorage::IN_OBJECT ||
                access.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY) &&
               access.expectedHClass.IsSafeForCompile();
    }

    static bool IsLocalPolyNamedStoreCase(const NamedStoreAccessInfo &access)
    {
        if (access.mode != AccessMode::NAMED_STORE || access.isSharedStore ||
            !access.expectedHClass.IsSafeForCompile()) {
            return false;
        }
        if (!access.holderIsReceiver && !access.hasProtoCell) {
            return false;
        }
        if (access.fieldStorage != AccessFieldStorage::IN_OBJECT &&
            access.fieldStorage != AccessFieldStorage::PROPERTIES_ARRAY) {
            return false;
        }
        if (access.kind == AccessKind::TRANSITION) {
            bool supportedRepresentation = access.fieldRepresentation == AccessFieldRepresentation::TAGGED ||
                                           access.fieldRepresentation == AccessFieldRepresentation::INT32 ||
                                           access.fieldRepresentation == AccessFieldRepresentation::DOUBLE;
            return access.holderIsReceiver && supportedRepresentation && access.transitionHClass.IsSafeForCompile();
        }
        if (access.kind == AccessKind::ACCESSOR) {
            return access.holderIsReceiver || (access.hasFieldHClass && access.fieldHClass.IsSafeForCompile());
        }
        if (!access.IsDataField()) {
            return false;
        }
        return access.fieldRepresentation == AccessFieldRepresentation::TAGGED ||
               access.fieldRepresentation == AccessFieldRepresentation::INT32 ||
               access.fieldRepresentation == AccessFieldRepresentation::DOUBLE;
    }

    static bool HasSameStoreFieldLocation(const NamedStoreAccessInfo &left, const NamedStoreAccessInfo &right)
    {
        return left.fieldStorage == right.fieldStorage && left.fieldOffset == right.fieldOffset;
    }

    bool TryLowerEquivalentNamedStoreFields(uint32_t bcIndex, const NamedStoreAccessSet &access,
                                            ValueVertex *receiver, ValueVertex *value, PropertyKey key)
    {
        if (access.caseCount < 2 || !IsLocalTaggedStoreField(access.cases[0])) {
            return false;
        }

        std::vector<JSHClass *> expectedHClasses;
        std::vector<RequestedHClassInfo> requestedHClasses;
        expectedHClasses.reserve(access.caseCount);
        requestedHClasses.reserve(access.caseCount);
        JSHClass *firstHClass = nullptr;
        if (!TryResolveHClassRef(access.cases[0].expectedHClass, &firstHClass)) {
            return false;
        }
        expectedHClasses.push_back(firstHClass);
        requestedHClasses.push_back(RequestedHClassInfo {
            access.cases[0].expectedHClass,
            access.cases[0].dependencies.canAssumeStableHClass,
        });
        for (uint32_t i = 1; i < access.caseCount; ++i) {
            if (!IsLocalTaggedStoreField(access.cases[i]) ||
                !HasSameStoreFieldLocation(access.cases[0], access.cases[i])) {
                return false;
            }
            JSHClass *expectedHClass = nullptr;
            if (!TryResolveHClassRef(access.cases[i].expectedHClass, &expectedHClass)) {
                return false;
            }
            if (std::find(expectedHClasses.begin(), expectedHClasses.end(), expectedHClass) != expectedHClasses.end()) {
                return false;
            }
            expectedHClasses.push_back(expectedHClass);
            requestedHClasses.push_back(RequestedHClassInfo {
                access.cases[i].expectedHClass,
                access.cases[i].dependencies.canAssumeStableHClass,
            });
        }

        HClassCheckResult checkResult = BuildHClassCheck(bcIndex, receiver, requestedHClasses, false);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }
        ValueVertex *storeTarget = receiver;
        if (access.cases[0].fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY) {
            storeTarget = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {receiver},
                                                                 static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));
        }
        BuildStoreTaggedField(storeTarget, access.cases[0].fieldOffset, value, key);
        compileInfoFacts_->RecordLoadedProperty(receiver, key, value);
        return true;
    }

    bool TryLowerPolyNamedStoreFields(uint32_t bcIndex, const NamedStoreAccessSet &access,
                                      ValueVertex *receiver, ValueVertex *value, PropertyKey key)
    {
        if (access.caseCount < 2) {
            return false;
        }

        std::vector<JSHClass *> expectedHClasses;
        NodeInfo::PossibleHClassInfos provenHClasses;
        std::vector<StoreTaggedFieldByHClassCase> storeCases;
        expectedHClasses.reserve(access.caseCount);
        provenHClasses.reserve(access.caseCount);
        storeCases.reserve(access.caseCount);
        for (uint32_t i = 0; i < access.caseCount; ++i) {
            const NamedStoreAccessInfo &storeCaseInfo = access.cases[i];
            if (!IsLocalTaggedStoreField(storeCaseInfo)) {
                return false;
            }

            JSHClass *expectedHClass = nullptr;
            if (!TryResolveHClassRef(storeCaseInfo.expectedHClass, &expectedHClass)) {
                return false;
            }
            if (std::find(expectedHClasses.begin(), expectedHClasses.end(), expectedHClass) != expectedHClasses.end()) {
                return false;
            }
            expectedHClasses.push_back(expectedHClass);
            std::optional<uint32_t> expectedHClassHandleIndex =
                GetHeapConstantHandleIndex(storeCaseInfo.expectedHClass);
            if (!expectedHClassHandleIndex.has_value()) {
                return false;
            }
            provenHClasses.push_back(NodeInfo::PossibleHClassInfo {
                .hclass = storeCaseInfo.expectedHClass,
                .isStable = IsHClassStableForFacts(
                    storeCaseInfo.expectedHClass, storeCaseInfo.dependencies.canAssumeStableHClass),
            });
            storeCases.push_back(StoreTaggedFieldByHClassCase {
                expectedHClassHandleIndex.value(),
                storeCaseInfo.fieldOffset,
                storeCaseInfo.fieldStorage == AccessFieldStorage::PROPERTIES_ARRAY,
            });
        }

        ChunkVector<ValueVertex *> storeInputs(self->chunk_);
        storeInputs.emplace_back(receiver);
        storeInputs.emplace_back(value);
        NewFieldStore<StoreTaggedFieldByHClassVertex>(
            key, storeInputs, self->chunk_, storeCases,
            ClassifyDirectWriteBarrierValueKind(value), self->preproc_->GetBytecodeOffset(bcIndex));
        compileInfoFacts_->RecordPossibleHClasses(receiver, provenHClasses);
        compileInfoFacts_->RecordLoadedProperty(receiver, key, value);
        return true;
    }

    bool TryLowerMixedPolyNamedStores(uint32_t bcIndex, const NamedStoreAccessSet &access,
                                      ValueVertex *receiver, ValueVertex *value, PropertyKey key)
    {
        if (access.caseCount < 2) {
            return false;
        }

        std::vector<JSHClass *> expectedHClasses;
        expectedHClasses.reserve(access.caseCount);
        for (uint32_t i = 0; i < access.caseCount; ++i) {
            const NamedStoreAccessInfo &storeCase = access.cases[i];
            if (!IsLocalPolyNamedStoreCase(storeCase)) {
                return false;
            }

            JSHClass *expectedHClass = nullptr;
            if (!TryResolveHClassRef(storeCase.expectedHClass, &expectedHClass) ||
                std::find(expectedHClasses.begin(), expectedHClasses.end(), expectedHClass) != expectedHClasses.end()) {
                return false;
            }
            expectedHClasses.push_back(expectedHClass);

            if (storeCase.kind == AccessKind::TRANSITION) {
                JSHClass *transitionHClass = nullptr;
                if (expectedHClass->IsPrototype() ||
                    !TryResolveHClassRef(storeCase.transitionHClass, &transitionHClass)) {
                    return false;
                }
            }
        }

        std::vector<BB *> checkBlocks;
        std::vector<BB *> caseBlocks;
        checkBlocks.reserve(access.caseCount);
        caseBlocks.reserve(access.caseCount);
        for (uint32_t i = 0; i < access.caseCount; ++i) {
            checkBlocks.push_back(self->NewBlock());
            caseBlocks.push_back(self->NewBlock());
        }
        BB *primitiveDeoptBlock = self->NewBlock();
        BB *hclassMissDeoptBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        primitiveDeoptBlock->SetDeferred(true);
        hclassMissDeoptBlock->SetDeferred(true);

        self->FinishBlockWithBranch<BranchIfTaggedHeapObjectVertex>(currentBlock, {receiver}, checkBlocks.front(),
                                                                    primitiveDeoptBlock);

        std::vector<uint32_t> expectedHClassHandleIndices;
        expectedHClassHandleIndices.reserve(access.caseCount);
        for (uint32_t i = 0; i < access.caseCount; ++i) {
            std::optional<uint32_t> expectedHClassHandleIndex =
                GetHeapConstantHandleIndex(access.cases[i].expectedHClass);
            if (!expectedHClassHandleIndex.has_value()) {
                return false;
            }
            expectedHClassHandleIndices.push_back(expectedHClassHandleIndex.value());
        }

        ValueVertex *actualHClass = nullptr;
        for (uint32_t i = 0; i < access.caseCount; ++i) {
            EnterInternalBlock(checkBlocks[i]);
            if (actualHClass == nullptr) {
                actualHClass = self->NewVertex<LoadHClassAddressVertex>(
                    compileInfoFacts_, currentBlock, std::initializer_list<ValueVertex *> {receiver});
            }
            BB *nextBlock = i + 1 < access.caseCount ? checkBlocks[i + 1] : hclassMissDeoptBlock;
            self->FinishBlockWithBranch<BranchIfHClassInVertex>(
                currentBlock, {actualHClass}, caseBlocks[i], nextBlock, self->chunk_,
                std::vector<uint32_t> {expectedHClassHandleIndices[i]}, true);

            EnterInternalBlock(caseBlocks[i]);
            compileInfoFacts_->RecordHClass(
                receiver, access.cases[i].expectedHClass,
                IsHClassStableForFacts(access.cases[i].expectedHClass,
                                       access.cases[i].dependencies.canAssumeStableHClass));
            bool lowered = TryLowerNamedStoreField(bcIndex, access.cases[i], receiver, value, key);
            ASSERT(lowered);
            if (!lowered) {
                UNREACHABLE();
            }
            self->FinishBlockWithJump(currentBlock, doneBlock);
        }

        auto buildDeoptBlock = [&](BB *deoptBlock) {
            EnterInternalBlock(deoptBlock);
            auto *deopt =
                self->FinishBlockWith<DeoptVertex>(currentBlock, {}, self->chunk_, kungfu::DeoptType::KEYMISSMATCH,
                                                   self->preproc_->GetBytecodeOffset(bcIndex));
            deopt->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
        };
        buildDeoptBlock(primitiveDeoptBlock);
        buildDeoptBlock(hclassMissDeoptBlock);

        EnterInternalBlock(doneBlock);
        return true;
    }

    bool TryLowerNamedStoreAccessSet(uint32_t bcIndex, const NamedStoreAccessSet &access,
                                     ValueVertex *receiver, ValueVertex *value, PropertyKey key)
    {
        if (access.caseCount == 0) {
            return false;
        }
        if (access.caseCount == 1) {
            JSHClass *expectedHClass = nullptr;
            if (!TryResolveHClassRef(access.cases[0].expectedHClass, &expectedHClass)) {
                return false;
            }
            HClassCheckResult checkResult =
                BuildCheckSingleHClass(bcIndex, receiver, expectedHClass, access.cases[0].expectedHClass, false,
                                       access.cases[0].dependencies.canAssumeStableHClass);
            if (checkResult != HClassCheckResult::SUCCESS) {
                return checkResult == HClassCheckResult::UNREACHABLE;
            }
            return TryLowerNamedStoreField(bcIndex, access.cases[0], receiver, value, key);
        }

        JSHClass *knownHClass = TryGetFreshKnownHClass(receiver);
        HClassInference inference(this, receiver, HClassInference::Mode::ALLOW_STALE);
        std::optional<NodeInfo::PossibleHClasses> inferredHClasses = inference.TryGetPossibleHClasses();
        if (knownHClass == nullptr && inferredHClasses.has_value() && inferredHClasses->size() == 1) {
            TryResolveHClassRef(inferredHClasses->front(), &knownHClass);
        }
        if (knownHClass != nullptr) {
            const NamedStoreAccessInfo *matched = nullptr;
            bool ambiguousMatch = false;
            for (uint32_t i = 0; i < access.caseCount; ++i) {
                JSHClass *caseHClass = nullptr;
                if (!TryResolveHClassRef(access.cases[i].expectedHClass, &caseHClass)) {
                    return false;
                }
                if (caseHClass != knownHClass) {
                    continue;
                }
                if (matched != nullptr) {
                    matched = nullptr;
                    ambiguousMatch = true;
                    break;
                }
                matched = &access.cases[i];
            }
            if (!ambiguousMatch && matched != nullptr && CanLowerNamedStoreField(*matched)) {
                HClassCheckResult freshnessResult = inference.EnsureHClassesFresh(bcIndex);
                if (freshnessResult == HClassCheckResult::UNREACHABLE) {
                    return true;
                }
                if (freshnessResult == HClassCheckResult::SUCCESS) {
                    return TryLowerNamedStoreField(bcIndex, *matched, receiver, value, key);
                }
            }
        }

        return TryLowerEquivalentNamedStoreFields(bcIndex, access, receiver, value, key) ||
            TryLowerPolyNamedStoreFields(bcIndex, access, receiver, value, key) ||
            TryLowerMixedPolyNamedStores(bcIndex, access, receiver, value, key);
    }

    void BuildTypedArrayLengthGuards(uint32_t bcIndex, ValueVertex *object, const NamedLoadAccessInfo &accessInfo)
    {
        // Replacing an accessor in place need not change its holder's HClass.
        BuildDeoptIfPrototypeChanged(bcIndex, object, true, false);
        BuildDeoptIfArrayBufferDetached(object, accessInfo.typedArrayOnHeapMode);
    }

    ValueVertex *TryBuildPropertyLoad(uint32_t bcIndex, ValueVertex *object, const LoadedPropertyKey &key,
                                      const NamedLoadAccessInfo &accessInfo)
    {
        if (accessInfo.isJSArrayLength) {
            return self->NewVertex<U32ToTaggedNumberVertex>(
                compileInfoFacts_, currentBlock, {BuildLoadJSArrayLength(object)});
        }
        if (accessInfo.typedArrayLengthType != JSType::INVALID) {
            BuildTypedArrayLengthGuards(bcIndex, object, accessInfo);
            return self->NewVertex<U32ToTaggedNumberVertex>(compileInfoFacts_, currentBlock,
                {BuildLoadTypedArrayLength(object, accessInfo.typedArrayLengthType)});
        }
        ValueVertex *cached = compileInfoFacts_->LookupLoadedProperty(key);
        if (cached == nullptr) {
            cached = compileInfoFacts_->LookupLoadedConstantProperty(key);
        }
        if (cached != nullptr) {
            return cached;
        }

        ValueVertex *loadSource = BuildPropertyLoadSource(bcIndex, object, accessInfo);
        if (loadSource == nullptr) {
            return nullptr;
        }
        ValueVertex *result = BuildLoadField(loadSource, accessInfo.plr);
        if (accessInfo.isConst) {
            compileInfoFacts_->RecordLoadedConstantProperty(key, result);
        } else {
            compileInfoFacts_->RecordLoadedProperty(key, result);
        }
        return result;
    }

    ValueVertex *BuildPolymorphicPropertyLoad(uint32_t bcIndex, ValueVertex *object,
                                              const NamedLoadAccessInfo &accessInfo)
    {
        if (accessInfo.isStringLength) {
            return BuildTaggedI32Result(BuildLoadStringLength(object).first);
        }
        if (accessInfo.isJSArrayLength) {
            ValueVertex *length = self->NewVertex<LoadInt32FieldVertex>(
                compileInfoFacts_, currentBlock, {object},
                                                                        static_cast<int32_t>(JSArray::LENGTH_OFFSET));
            return self->NewVertex<U32ToTaggedNumberVertex>(compileInfoFacts_, currentBlock, {length});
        }
        if (accessInfo.typedArrayLengthType != JSType::INVALID) {
            BuildTypedArrayLengthGuards(bcIndex, object, accessInfo);
            ValueVertex *length = self->NewVertex<LoadInt32FieldVertex>(
                compileInfoFacts_, currentBlock, {object}, static_cast<int32_t>(JSTypedArray::ARRAY_LENGTH_OFFSET));
            return self->NewVertex<U32ToTaggedNumberVertex>(compileInfoFacts_, currentBlock, {length});
        }
        ValueVertex *loadSource = BuildPropertyLoadSource(bcIndex, object, accessInfo);
        return BuildLoadField(loadSource, accessInfo.plr);
    }

    bool TryBuildPolymorphicNamedAccess(uint32_t bcIndex, ValueVertex *receiver, PropertyKey propertyKey,
                                        const std::vector<NamedLoadAccessInfo> &accessInfos)
    {
        ASSERT(accessInfos.size() > 1);
        std::vector<JSHClass *> allExpectedHClasses;
        NodeInfo::PossibleHClasses allExpectedHClassRefs;
        std::vector<std::vector<uint32_t>> expectedHClassHandleIndices;
        expectedHClassHandleIndices.reserve(accessInfos.size());
        for (const NamedLoadAccessInfo &accessInfo : accessInfos) {
            if (accessInfo.lookupStartObjectHClasses.empty() ||
                accessInfo.lookupStartObjectHClasses.size() != accessInfo.lookupStartObjectHClassRefs.size()) {
                return false;
            }
            for (uint32_t i = 0; i < accessInfo.lookupStartObjectHClasses.size(); ++i) {
                JSHClass *hclass = accessInfo.lookupStartObjectHClasses[i];
                if (hclass == nullptr ||
                    std::find(allExpectedHClasses.begin(), allExpectedHClasses.end(), hclass) !=
                        allExpectedHClasses.end()) {
                    return false;
                }
                allExpectedHClasses.push_back(hclass);
                allExpectedHClassRefs.push_back(accessInfo.lookupStartObjectHClassRefs[i]);
            }
            std::vector<uint32_t> groupHandleIndices;
            if (!GetHeapConstantHandleIndices(accessInfo.lookupStartObjectHClassRefs, &groupHandleIndices)) {
                return false;
            }
            expectedHClassHandleIndices.push_back(std::move(groupHandleIndices));
            if (accessInfo.holderDepth != 0 && !accessInfo.hasStableProtoChain) {
                std::vector<uint32_t> prototypeHandleIndices;
                if (!GetHeapConstantHandleIndices(accessInfo.expectedPrototypeHClassRefs, &prototypeHandleIndices)) {
                    return false;
                }
            }
        }

        std::vector<BB *> checkBlocks;
        std::vector<BB *> caseBlocks;
        checkBlocks.reserve(accessInfos.size());
        caseBlocks.reserve(accessInfos.size());
        for (uint32_t i = 0; i < accessInfos.size(); ++i) {
            checkBlocks.push_back(self->NewBlock());
            caseBlocks.push_back(self->NewBlock());
        }
        BB *primitiveDeoptBlock = self->NewBlock();
        BB *hclassMissDeoptBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        primitiveDeoptBlock->SetDeferred(true);
        hclassMissDeoptBlock->SetDeferred(true);

        self->FinishBlockWithBranch<BranchIfTaggedHeapObjectVertex>(currentBlock, {receiver}, checkBlocks.front(),
                                                                    primitiveDeoptBlock);

        ValueVertex *actualHClass = nullptr;
        for (uint32_t i = 0; i < accessInfos.size(); ++i) {
            EnterInternalBlock(checkBlocks[i]);
            if (actualHClass == nullptr) {
                actualHClass = self->NewVertex<LoadHClassAddressVertex>(
                    compileInfoFacts_, currentBlock, std::initializer_list<ValueVertex *> {receiver});
            }
            BB *nextBlock = i + 1 < accessInfos.size() ? checkBlocks[i + 1] : hclassMissDeoptBlock;
            self->FinishBlockWithBranch<BranchIfHClassInVertex>(currentBlock, {actualHClass}, caseBlocks[i], nextBlock,
                                                                self->chunk_, expectedHClassHandleIndices[i], true);
        }

        std::vector<ValueVertex *> results;
        results.reserve(accessInfos.size());
        for (uint32_t i = 0; i < accessInfos.size(); ++i) {
            EnterInternalBlock(caseBlocks[i]);
            ValueVertex *result = BuildPolymorphicPropertyLoad(bcIndex, receiver, accessInfos[i]);
            ASSERT(result != nullptr);
            if (result == nullptr) {
                UNREACHABLE();
            }
            results.push_back(result);
            self->FinishBlockWithJump(currentBlock, doneBlock);
        }

        auto buildDeoptBlock = [&](BB *deoptBlock) {
            EnterInternalBlock(deoptBlock);
            auto *deopt =
                self->FinishBlockWith<DeoptVertex>(currentBlock, {}, self->chunk_, kungfu::DeoptType::KEYMISSMATCH,
                                                   self->preproc_->GetBytecodeOffset(bcIndex));
            deopt->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
        };
        buildDeoptBlock(primitiveDeoptBlock);
        buildDeoptBlock(hclassMissDeoptBlock);

        EnterInternalBlock(doneBlock);
        if (!allExpectedHClasses.empty()) {
            compileInfoFacts_->RecordPossibleHClasses(receiver, allExpectedHClassRefs, false);
        }
        ValueVertex *mergedResult = BuildPhi(results, self->AccIndex());
        bool allDataFields = std::all_of(accessInfos.begin(), accessInfos.end(), [](const NamedLoadAccessInfo &info) {
            return !info.isJSArrayLength && info.typedArrayLengthType == JSType::INVALID && info.plr.IsFound() &&
                   !info.plr.IsAccessor() && !info.plr.IsFunction();
        });
        if (allDataFields) {
            compileInfoFacts_->RecordLoadedProperty(receiver, propertyKey, mergedResult);
        }
        frameState.SetAcc(mergedResult);
        return true;
    }

    bool TryBuildNamedAccess(uint32_t bcIndex, ValueVertex *receiver, uint16_t constDataId,
                             const std::vector<NamedLoadAccessInfo> &accessInfos)
    {
        if (accessInfos.empty()) {
            return false;
        }
        if (accessInfos.size() > 1) {
            return TryBuildPolymorphicNamedAccess(bcIndex, receiver, PropertyKeyForConstDataId(constDataId),
                                                  accessInfos);
        }
        const NamedLoadAccessInfo &accessInfo = accessInfos.front();
        const std::vector<JSHClass *> &maps = accessInfo.lookupStartObjectHClasses;
        bool hasHClassOfString = std::any_of(maps.begin(), maps.end(),
                                             [](JSHClass *hclass) { return hclass != nullptr && hclass->IsString(); });
        if (hasHClassOfString) {
            return false;
        }
        HClassCheckResult checkResult = BuildCheckAnyOfHClasses(
            bcIndex, receiver, maps, accessInfo.lookupStartObjectHClassRefs, false, accessInfo.canAssumeStableHClasses);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }
        LoadedPropertyKey propertyKey = LoadedPropertyKey::ConstDataId(
            receiver, constDataId, accessInfo.plr, self->preproc_->GetMethod()->GetMethodId().GetOffset());
        ValueVertex *result = TryBuildPropertyLoad(bcIndex, receiver, propertyKey, accessInfo);
        if (result == nullptr) {
            return false;
        }
        frameState.SetAcc(result);
        return true;
    }

    std::pair<ValueVertex *, ValueVertex *> BuildLoadStringLength(ValueVertex *receiver)
    {
        ValueVertex *lengthAndFlags = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {receiver}, static_cast<int32_t>(BaseString::LENGTH_AND_FLAGS_OFFSET));
        ValueVertex *lengthShift =
            self->graph_->GetInt32Constant(static_cast<int32_t>(BaseString::LengthBits::START_BIT));
        ValueVertex *length = self->NewVertex<I32BitwiseBinaryVertex>(
            compileInfoFacts_, currentBlock, {lengthAndFlags, lengthShift}, IntBitwiseKind::SHIFT_RIGHT_LOGICAL);
        return {length, lengthAndFlags};
    }

    bool TryBuildStringNamedLoad(ValueVertex *receiver, const PropertyAccessInfo &access)
    {
        if (access.IsStringLength()) {
            ValueVertex *checked = BuildCheckedTaggedString(receiver);
            ValueVertex *length = BuildLoadStringLength(checked).first;
            frameState.SetAcc(BuildTaggedI32Result(length));
            return true;
        }

        ASSERT(access.IsDataField());
        auto holderHClass = TryResolveHClassRef(access.holderHClass);
        if (!holderHClass.has_value()) {
            return false;
        }
        auto plr = TryMakePropertyLookupResultFromAccessInfo(access, *holderHClass, access.name);
        if (!plr.has_value()) {
            return false;
        }
        ValueVertex *holder = GetHeapConstant(access.holder);
        if (holder == nullptr) {
            return false;
        }

        auto *broker = self->pgoContext_.GetBroker();
        if (!broker->DependOnStableStringPrototypeChain(access.holder, *holderHClass, access.name)) {
            return false;
        }
        BuildCheckedTaggedString(receiver);
        frameState.SetAcc(BuildLoadField(holder, *plr));
        return true;
    }

    bool TryBuildLoadNamedProperty(const BytecodeInfo *bcInfo, uint32_t bcIndex, ValueVertex *receiver,
                                   uint16_t constDataId)
    {
        // Successful own-field stores cache the JS value independently of the field's physical layout.
        if (ValueVertex *stored =
                compileInfoFacts_->LookupLoadedProperty(receiver, PropertyKeyForConstDataId(constDataId))) {
            frameState.SetAcc(stored);
            return true;
        }
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        PropertyAccessSet accessSet;
        if (!factory.TryBuildNamedLoadAccessInfo(0, &accessSet)) {
            return false;
        }

        if (std::all_of(accessSet.cases.begin(), accessSet.cases.begin() + accessSet.caseCount,
                        [](const auto &info) { return info.IsStringReceiver(); })) {
            return TryBuildStringNamedLoad(receiver, accessSet.cases[0]);
        }
        NamedLoadAccessInfosOpt accessInfos = TryGetLoadObjByNameAccessInfos(accessSet, constDataId);
        if (!accessInfos.has_value()) {
            return false;
        }
        if (!TryBuildNamedAccess(bcIndex, receiver, constDataId, accessInfos.value())) {
            return false;
        }
        return true;
    }

    ValueVertex *LoadValueFeedbackKey(uint32_t slotId)
    {
        ValueVertex *function = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *profileCell = self->NewUncachedVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {function},
            static_cast<int32_t>(JSFunction::RAW_PROFILE_TYPE_INFO_OFFSET));
        ValueVertex *profile = self->NewUncachedVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {profileCell}, static_cast<int32_t>(ProfileTypeInfoCell::VALUE_OFFSET));
        int32_t slotOffset =
            static_cast<int32_t>(ProfileTypeInfo::DATA_OFFSET + slotId * JSTaggedValue::TaggedTypeSize());
        return self->NewUncachedVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {profile}, slotOffset);
    }

    void BuildCheckValueKey(uint32_t bcIndex, ValueVertex *key, uint32_t slotId)
    {
        ValueVertex *cachedKey = LoadValueFeedbackKey(slotId);
        BuildCheckTaggedCondition(bcIndex, key, cachedKey, Condition::NOT_EQUAL, kungfu::DeoptType::KEYMISSMATCH);
    }

    bool TryBuildNamedAccessByValue(uint32_t bcIndex, ValueVertex *receiver, uint32_t propertyKeyHandleIndex,
                                    const std::vector<NamedLoadAccessInfo> &accessInfos)
    {
        if (accessInfos.empty()) {
            return false;
        }
        if (accessInfos.size() > 1) {
            return TryBuildPolymorphicNamedAccess(bcIndex, receiver, PropertyKey::HeapConstant(propertyKeyHandleIndex),
                                                  accessInfos);
        }

        const NamedLoadAccessInfo &accessInfo = accessInfos.front();
        const std::vector<JSHClass *> &hclasses = accessInfo.lookupStartObjectHClasses;
        bool hasStringHClass = std::any_of(hclasses.begin(), hclasses.end(),
                                           [](JSHClass *hclass) { return hclass != nullptr && hclass->IsString(); });
        if (hasStringHClass) {
            return false;
        }
        HClassCheckResult checkResult =
            BuildCheckAnyOfHClasses(bcIndex, receiver, hclasses, accessInfo.lookupStartObjectHClassRefs, false,
                                    accessInfo.canAssumeStableHClasses);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }

        LoadedPropertyKey key = LoadedPropertyKey::HeapConstant(receiver, propertyKeyHandleIndex, accessInfo.plr);
        ValueVertex *result = TryBuildPropertyLoad(bcIndex, receiver, key, accessInfo);
        if (result == nullptr) {
            return false;
        }
        frameState.SetAcc(result);
        return true;
    }

    void BuildCheckTaggedCondition(uint32_t bcIndex, ValueVertex *left, ValueVertex *right, Condition condition,
                                   kungfu::DeoptType deoptType)
    {
        BuildEagerCseNode<DeoptIfTaggedConditionVertex>(bcIndex, std::initializer_list<ValueVertex *> {left, right},
                                                        condition, deoptType);
    }

    bool TryResolveNormalElementLoadHClass(const ElementLoadAccessInfo &accessInfo, JSHClass **receiverHClass)
    {
        if (accessInfo.kind != ElementLoadKind::NORMAL || HandlerBase::NeedSkipInPGODump(accessInfo.handlerInfo)) {
            return false;
        }

        if (!TryResolveHClassRef(accessInfo.expectedHClass, receiverHClass) || *receiverHClass == nullptr ||
            ((*receiverHClass)->GetObjectType() != JSType::JS_OBJECT && !(*receiverHClass)->IsJSArray()) ||
            (*receiverHClass)->IsDictionaryElement() ||
            HandlerBase::IsJSArray(accessInfo.handlerInfo) != (*receiverHClass)->IsJSArray()) {
            return false;
        }
        bool isMutantArrayEnabled = self->preproc_->GetEnv()->GetJSOptions().IsEnableMutantArray();
        if (isMutantArrayEnabled) {
            ElementsKind kind = (*receiverHClass)->GetElementsKind();
            if (Elements::IsIntOrHoleInt(kind) || Elements::IsNumberOrHoleNumber(kind)) {
                return false;
            }
        }
        return true;
    }

    bool AppendCompatibleNormalElementHClasses(JSHClass *receiverHClass, const ArkSteedHClassRef &receiverHClassRef,
                                               bool isMutantArrayEnabled, std::vector<JSHClass *> *receiverHClasses,
                                               std::vector<ArkSteedHClassRef> *receiverHClassRefs)
    {
        ASSERT(receiverHClasses != nullptr && receiverHClassRefs != nullptr);
        ASSERT(receiverHClasses->size() == receiverHClassRefs->size());
        if (receiverHClass == nullptr || !receiverHClassRef.IsSafeForCompile()) {
            return false;
        }
        if (std::find(receiverHClasses->begin(), receiverHClasses->end(), receiverHClass) == receiverHClasses->end()) {
            receiverHClasses->push_back(receiverHClass);
            receiverHClassRefs->push_back(receiverHClassRef);
        }

        // Large array literals currently use a specialized initial HClass in the interpreter but the generic
        // initial HClass after their creator tiers up. When mutant arrays are disabled, both layouts store tagged
        // elements, so accepting the generic companion avoids repeated deopts without weakening the element load.
        if (!isMutantArrayEnabled) {
            ArkSteedHClassRef genericHClassRef;
            JSHClass *genericHClass = TryGetGenericInitialArrayHClass(receiverHClass, &genericHClassRef);
            if (genericHClass != nullptr && std::find(receiverHClasses->begin(), receiverHClasses->end(),
                                                      genericHClass) == receiverHClasses->end()) {
                receiverHClasses->push_back(genericHClass);
                receiverHClassRefs->push_back(genericHClassRef);
            }
        }
        return true;
    }

    void BuildNormalElementLoad(uint32_t bcIndex, ValueVertex *receiver, ValueVertex *key)
    {
        //@ref panda::ecmascript::kungfu::StubBuilder::TryToElementsIndex()
        ValueVertex *index = BuildCheckedElementIndex(key);
        ValueVertex *elements = BuildLoadElements(receiver);
        ValueVertex *capacity = self->NewVertex<LoadInt32FieldVertex>(
            compileInfoFacts_, currentBlock, {elements}, static_cast<int32_t>(TaggedArray::LENGTH_OFFSET));
        BuildDeoptIfInt32Condition(
            index, capacity, Condition::ABOVE_OR_EQUAL, kungfu::DeoptType::RANGE_ERROR);

        ValueVertex *result =
            self->NewVertex<LoadTaggedElementVertex>(compileInfoFacts_, currentBlock, {elements, index});
        ValueVertex *hole = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_HOLE);
        BuildCheckTaggedCondition(bcIndex, result, hole, Condition::EQUAL, kungfu::DeoptType::BUILTINISHOLE1);
        frameState.SetAcc(result);
    }

    bool TryBuildNormalElementLoad(uint32_t bcIndex, ValueVertex *receiver, ValueVertex *key,
                                   const ElementLoadAccessInfo &accessInfo)
    {
        JSHClass *receiverHClass = nullptr;
        if (!TryResolveNormalElementLoadHClass(accessInfo, &receiverHClass)) {
            return false;
        }

        bool isMutantArrayEnabled = self->preproc_->GetEnv()->GetJSOptions().IsEnableMutantArray();
        std::vector<JSHClass *> receiverHClasses;
        std::vector<ArkSteedHClassRef> receiverHClassRefs;
        if (!AppendCompatibleNormalElementHClasses(receiverHClass, accessInfo.expectedHClass, isMutantArrayEnabled,
                                                   &receiverHClasses, &receiverHClassRefs)) {
            return false;
        }
        HClassCheckResult checkResult =
            receiverHClasses.size() == 1
                ? BuildCheckSingleHClass(bcIndex, receiver, receiverHClass, accessInfo.expectedHClass, true, false)
                : BuildCheckAnyOfHClasses(bcIndex, receiver, receiverHClasses, receiverHClassRefs, false, false);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }

        BuildNormalElementLoad(bcIndex, receiver, key);
        return true;
    }

    bool TryBuildStringElementLoad(uint32_t bcIndex, ValueVertex *receiver, ValueVertex *key,
                                   const ElementLoadAccessInfo &accessInfo)
    {
        if (accessInfo.kind != ElementLoadKind::STRING || HandlerBase::NeedSkipInPGODump(accessInfo.handlerInfo)) {
            return false;
        }

        JSHClass *receiverHClass = nullptr;
        if (!TryResolveHClassRef(accessInfo.expectedHClass, &receiverHClass) || receiverHClass == nullptr ||
            !receiverHClass->IsLineString()) {
            return false;
        }
        HClassCheckResult checkResult =
            BuildCheckSingleHClass(bcIndex, receiver, receiverHClass, accessInfo.expectedHClass, true, false);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }

        ValueVertex *index = BuildCheckedTaggedIntToI32(key);
        auto [length, lengthAndFlags] = BuildLoadStringLength(receiver);
        BuildDeoptIfInt32Condition(index, length, Condition::ABOVE_OR_EQUAL, kungfu::DeoptType::RANGE_ERROR);

        ValueVertex *charCode = self->NewVertex<LineStringLoadElementVertex>(compileInfoFacts_, currentBlock,
                                                                             {receiver, index, lengthAndFlags});

        // SingleCharTable caches one-character strings for codes [1, 0x7f].
        ValueVertex *one = self->graph_->GetInt32Constant(LoadSingleCharTableElementVertex::MIN_CHAR_CODE);
        ValueVertex *cachedRange = self->graph_->GetInt32Constant(LoadSingleCharTableElementVertex::MAX_CHAR_CODE -
                                                                  LoadSingleCharTableElementVertex::MIN_CHAR_CODE);
        ValueVertex *adjustedCharCode = self->NewVertex<I32SubVertex>(compileInfoFacts_, currentBlock, {charCode, one});

        BB *cachedCharBlock = self->NewBlock();
        BB *createCharBlock = self->NewBlock();
        BB *doneBlock = self->NewBlock();
        createCharBlock->SetDeferred(true);
        self->FinishBlockWithBranch<BranchIfInt32CompareVertex>(
            currentBlock, {adjustedCharCode, cachedRange}, cachedCharBlock, createCharBlock, Condition::BELOW_OR_EQUAL);

        EnterInternalBlock(cachedCharBlock);
        ValueVertex *cachedChar =
            self->NewVertex<LoadSingleCharTableElementVertex>(compileInfoFacts_, currentBlock, {charCode});
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(createCharBlock);
        ValueVertex *createdChar =
            CommonStubCallToAccWithLazyDeopt(
            {charCode, GlobalEnv()}, CommonStubID::CreateStringBySingleCharCode, SideEffectKind::SAFE_CALL);
        self->FinishBlockWithJump(currentBlock, doneBlock);

        EnterInternalBlock(doneBlock);
        frameState.SetAcc(BuildPhi({cachedChar, createdChar}, self->AccIndex()));
        return true;
    }

    bool TryFoldConstantStringElement(ValueVertex *receiver, ValueVertex *key)
    {
        std::optional<int32_t> index = TryGetInt32Value(key);
        if (!index.has_value() || *index < 0) {
            return false;
        }

        std::optional<ArkSteedHeapRef> stringRef = TryGetConstantHeapRef(receiver);
        if (!stringRef.has_value()) {
            auto *loadString = receiver->TryCast<CallCommonStubVertex>();
            if (loadString == nullptr ||
                loadString->GetCommonStubID() != static_cast<uint32_t>(CommonStubID::GetStringFromConstPool)) {
                return false;
            }
            auto *stringId = loadString->GetInput(1)->TryCast<Int32ConstantVertex>();
            if (stringId == nullptr || stringId->GetValue() < 0 ||
                stringId->GetValue() > std::numeric_limits<uint16_t>::max()) {
                return false;
            }
            stringRef = TryGetNameRefFromConstDataId(static_cast<uint16_t>(stringId->GetValue()));
        }
        JitCompilationEnv *env = self->preproc_->GetEnv();
        JSThread *thread = env == nullptr ? nullptr : env->GetJSThread();
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (!stringRef.has_value() || thread == nullptr || broker == nullptr) {
            return false;
        }

        uint16_t charCode = 0;
        if (!broker->TryGetStringChar(*stringRef, static_cast<uint32_t>(*index), &charCode)) {
            return false;
        }
        if (charCode < LoadSingleCharTableElementVertex::MIN_CHAR_CODE ||
            charCode > LoadSingleCharTableElementVertex::MAX_CHAR_CODE) {
            return false;
        }

        ValueVertex *charCodeConstant = self->graph_->GetInt32Constant(static_cast<int32_t>(charCode));
        frameState.SetAcc(self->NewVertex<LoadSingleCharTableElementVertex>(compileInfoFacts_, currentBlock,
                                                                            {charCodeConstant}));
        return true;
    }

    bool TryResolveTypedArrayElementLoadHClass(const ElementLoadAccessInfo &accessInfo, JSHClass **receiverHClass)
    {
        if (accessInfo.kind != ElementLoadKind::TYPED_ARRAY || HandlerBase::NeedSkipInPGODump(accessInfo.handlerInfo)) {
            return false;
        }

        if (!TryResolveHClassRef(accessInfo.expectedHClass, receiverHClass) || *receiverHClass == nullptr ||
            !(*receiverHClass)->IsTypedArray()) {
            return false;
        }
        JSType objectType = (*receiverHClass)->GetObjectType();
        if (objectType <= JSType::JS_TYPED_ARRAY_FIRST || objectType > JSType::JS_FLOAT64_ARRAY ||
            HandlerBase::IsOnHeap(accessInfo.handlerInfo) != (*receiverHClass)->IsOnHeapFromBitField()) {
            return false;
        }
        return true;
    }

    bool TryBuildTypedArrayElementLoad(uint32_t bcIndex, ValueVertex *receiver, ValueVertex *key,
                                       const ElementLoadAccessInfo &accessInfo, ValueVertex *checkedIndex = nullptr,
                                       bool buildHClassCheck = true)
    {
        JSHClass *receiverHClass = nullptr;
        if (!TryResolveTypedArrayElementLoadHClass(accessInfo, &receiverHClass)) {
            return false;
        }
        if (buildHClassCheck) {
            HClassCheckResult checkResult =
                BuildCheckSingleHClass(bcIndex, receiver, receiverHClass, accessInfo.expectedHClass, true, false);
            if (checkResult != HClassCheckResult::SUCCESS) {
                return checkResult == HClassCheckResult::UNREACHABLE;
            }
        }
        JSType objectType = receiverHClass->GetObjectType();

        ValueVertex *index = checkedIndex == nullptr ? BuildCheckedTaggedIntToI32(key) : checkedIndex;
        bool isOnHeap = receiverHClass->IsOnHeapFromBitField();
        ValueVertex *storage =
            self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {receiver},
                                                   static_cast<int32_t>(JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET));
        if (!isOnHeap) {
            storage = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {storage},
                                                             static_cast<int32_t>(JSArrayBuffer::DATA_OFFSET));
            ValueVertex *null = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_NULL);
            BuildCheckTaggedCondition(bcIndex, storage, null, Condition::EQUAL,
                                      kungfu::DeoptType::ARRAYBUFFERISDETACHED);
        }

        ValueVertex *length = BuildLoadTypedArrayLength(receiver, objectType);
        BuildDeoptIfInt32Condition(
            index, length, Condition::ABOVE_OR_EQUAL, kungfu::DeoptType::RANGE_ERROR);

        switch (objectType) {
            case JSType::JS_INT8_ARRAY:
            case JSType::JS_UINT8_ARRAY:
            case JSType::JS_UINT8_CLAMPED_ARRAY:
            case JSType::JS_INT16_ARRAY:
            case JSType::JS_UINT16_ARRAY:
            case JSType::JS_INT32_ARRAY: {
                ValueVertex *raw = self->NewVertex<TypedArrayIntLoadElementVertex>(
                    compileInfoFacts_, currentBlock, {receiver, index, storage}, objectType, isOnHeap);
                frameState.SetAcc(BuildTaggedI32Result(raw));
                break;
            }
            case JSType::JS_UINT32_ARRAY:
            case JSType::JS_FLOAT32_ARRAY:
            case JSType::JS_FLOAT64_ARRAY: {
                ValueVertex *raw = self->NewVertex<TypedArrayDoubleLoadElementVertex>(
                    compileInfoFacts_, currentBlock, {receiver, index, storage}, objectType, isOnHeap);
                frameState.SetAcc(BuildTaggedF64Value(raw));
                break;
            }
            default:
                UNREACHABLE();
        }
        return true;
    }

    bool TryBuildPolymorphicTypedArrayElementLoad(uint32_t bcIndex, ValueVertex *receiver, ValueVertex *key,
                                                  const ValueLoadAccessSet &access)
    {
        if (access.elementCount < 2) {
            return false;
        }

        std::vector<JSHClass *> expectedHClasses;
        std::vector<ArkSteedHClassRef> expectedHClassRefs;
        expectedHClasses.reserve(access.elementCount);
        expectedHClassRefs.reserve(access.elementCount);
        for (uint32_t i = 0; i < access.elementCount; ++i) {
            JSHClass *hclass = nullptr;
            if (!TryResolveTypedArrayElementLoadHClass(access.elements[i], &hclass) ||
                std::find(expectedHClasses.begin(), expectedHClasses.end(), hclass) != expectedHClasses.end()) {
                return false;
            }
            expectedHClasses.push_back(hclass);
            expectedHClassRefs.push_back(access.elements[i].expectedHClass);
        }
        HClassCheckResult checkResult =
            BuildCheckAnyOfHClasses(bcIndex, receiver, expectedHClasses, expectedHClassRefs, false, false);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }

        ValueVertex *index = BuildCheckedTaggedIntToI32(key);
        BB *doneBlock = self->NewBlock();

        ValueVertex *entryAcc = frameState.GetAcc();
        std::vector<ValueVertex *> results;
        results.reserve(access.elementCount);
        for (uint32_t i = 0; i + 1 < access.elementCount; ++i) {
            BB *caseBlock = self->NewBlock();
            BB *nextCaseBlock = self->NewBlock();
            std::optional<uint32_t> expectedHClassHandleIndex = GetHeapConstantHandleIndex(expectedHClassRefs[i]);
            if (!expectedHClassHandleIndex.has_value()) {
                return false;
            }
            self->FinishBlockWithBranch<BranchIfHClassInVertex>(
                currentBlock, {receiver}, caseBlock, nextCaseBlock, self->chunk_,
                std::vector<uint32_t> {expectedHClassHandleIndex.value()});

            EnterInternalBlock(caseBlock);
            frameState.SetAcc(entryAcc);
            if (!TryBuildTypedArrayElementLoad(bcIndex, receiver, key, access.elements[i], index, false)) {
                return false;
            }
            results.push_back(frameState.GetAcc());
            self->FinishBlockWithJump(currentBlock, doneBlock);
            EnterInternalBlock(nextCaseBlock);
        }

        frameState.SetAcc(entryAcc);
        if (!TryBuildTypedArrayElementLoad(bcIndex, receiver, key, access.elements[access.elementCount - 1], index,
                                           false)) {
            return false;
        }
        results.push_back(frameState.GetAcc());
        self->FinishBlockWithJump(currentBlock, doneBlock);
        EnterInternalBlock(doneBlock);
        frameState.SetAcc(BuildPhi(results, self->AccIndex()));
        return true;
    }

    bool TryBuildPolymorphicNormalElementLoad(uint32_t bcIndex, ValueVertex *receiver, ValueVertex *key,
                                              const ValueLoadAccessSet &access)
    {
        if (access.elementCount < 2) {
            return false;
        }

        bool isMutantArrayEnabled = self->preproc_->GetEnv()->GetJSOptions().IsEnableMutantArray();
        std::vector<JSHClass *> expectedHClasses;
        std::vector<JSHClass *> compatibleHClasses;
        std::vector<ArkSteedHClassRef> compatibleHClassRefs;
        expectedHClasses.reserve(access.elementCount);
        compatibleHClasses.reserve(access.elementCount + 1);
        std::optional<bool> isJSArray;
        for (uint32_t i = 0; i < access.elementCount; ++i) {
            JSHClass *hclass = nullptr;
            if (!TryResolveNormalElementLoadHClass(access.elements[i], &hclass) ||
                std::find(expectedHClasses.begin(), expectedHClasses.end(), hclass) != expectedHClasses.end()) {
                return false;
            }
            if (isJSArray.has_value() && *isJSArray != hclass->IsJSArray()) {
                return false;
            }
            isJSArray = hclass->IsJSArray();
            expectedHClasses.push_back(hclass);
            if (!AppendCompatibleNormalElementHClasses(hclass, access.elements[i].expectedHClass, isMutantArrayEnabled,
                                                       &compatibleHClasses, &compatibleHClassRefs)) {
                return false;
            }
        }

        HClassCheckResult checkResult =
            BuildCheckAnyOfHClasses(bcIndex, receiver, compatibleHClasses, compatibleHClassRefs, false, false);
        if (checkResult != HClassCheckResult::SUCCESS) {
            return checkResult == HClassCheckResult::UNREACHABLE;
        }
        BuildNormalElementLoad(bcIndex, receiver, key);
        return true;
    }

    bool TryBuildElementLoad(uint32_t bcIndex, ValueVertex *receiver, ValueVertex *key,
                             const ValueLoadAccessSet &access)
    {
        if (access.kind != ValueLoadAccessKind::ELEMENT || access.elementCount == 0) {
            return false;
        }
        if (access.elementCount > 1) {
            switch (access.elements[0].kind) {
                case ElementLoadKind::NORMAL:
                    return TryBuildPolymorphicNormalElementLoad(bcIndex, receiver, key, access);
                case ElementLoadKind::TYPED_ARRAY:
                    return TryBuildPolymorphicTypedArrayElementLoad(bcIndex, receiver, key, access);
                default:
                    return false;
            }
        }
        const ElementLoadAccessInfo &accessInfo = access.elements[0];
        switch (accessInfo.kind) {
            case ElementLoadKind::NORMAL:
                return TryBuildNormalElementLoad(bcIndex, receiver, key, accessInfo);
            case ElementLoadKind::STRING:
                return TryBuildStringElementLoad(bcIndex, receiver, key, accessInfo);
            case ElementLoadKind::TYPED_ARRAY:
                return TryBuildTypedArrayElementLoad(bcIndex, receiver, key, accessInfo);
            default:
                return false;
        }
    }

    bool TryBuildLoadPropertyByValue(const BytecodeInfo *bcInfo, uint32_t bcIndex, ValueVertex *receiver,
                                     ValueVertex *key)
    {
        auto factory = self->pgoContext_.CreateAccessInfoFactory(bcInfo);
        ValueLoadAccessSet access;
        if (!factory.TryBuildValueLoadAccessInfo(&access)) {
            return false;
        }
        if (access.kind == ValueLoadAccessKind::ELEMENT) {
            return TryBuildElementLoad(bcIndex, receiver, key, access);
        }
        if (access.kind != ValueLoadAccessKind::NAMED) {
            return false;
        }

        std::optional<uint32_t> propertyKeyHandleIndex = GetHeapConstantNameHandleIndex(access.key);
        if (!propertyKeyHandleIndex.has_value()) {
            return false;
        }
        NamedLoadAccessInfosOpt accessInfos = TryGetLoadObjByNameAccessInfos(access.named, access.key);
        if (!accessInfos.has_value()) {
            return false;
        }
        bool hasStringHClass = std::any_of(accessInfos->begin(), accessInfos->end(), [](const auto &accessInfo) {
            return std::any_of(accessInfo.lookupStartObjectHClasses.begin(), accessInfo.lookupStartObjectHClasses.end(),
                               [](JSHClass *hclass) { return hclass != nullptr && hclass->IsString(); });
        });
        if (hasStringHClass) {
            return false;
        }

        BuildCheckValueKey(bcIndex, key, access.feedback.slotId);
        return TryBuildNamedAccessByValue(bcIndex, receiver, propertyKeyHandleIndex.value(), accessInfos.value());
    }

    static std::optional<AccessFieldRepresentation> TryConvertPropertyRepresentation(Representation representation)
    {
        switch (representation) {
            case Representation::TAGGED:
                return AccessFieldRepresentation::TAGGED;
            case Representation::INT:
                return AccessFieldRepresentation::INT32;
            case Representation::DOUBLE:
                return AccessFieldRepresentation::DOUBLE;
            default:
                return std::nullopt;
        }
    }

    bool TryBuildStoreNamedProperty(uint32_t bcIndex, ValueVertex *receiver, uint16_t constDataId, ValueVertex *value)
    {
        HClassInference inference(this, receiver, HClassInference::Mode::ALLOW_STALE);
        std::optional<NodeInfo::PossibleHClasses> possibleHClasses = inference.TryGetPossibleHClasses();
        std::optional<ArkSteedNameRef> nameRef = TryGetNameRefFromConstDataId(constDataId);
        if (!possibleHClasses.has_value() || !nameRef.has_value()) {
            return false;
        }

        bool hasPlan = false;
        bool isInlinedProperties = false;
        uint32_t fieldOffset = 0;
        AccessFieldRepresentation fieldRepresentation = AccessFieldRepresentation::UNKNOWN;
        for (ArkSteedHClassRef hclassRef : possibleHClasses.value()) {
            JSHClass *hclass = nullptr;
            if (!TryResolveHClassRef(hclassRef, &hclass)) {
                return false;
            }
            std::optional<PropertyLookupResult> maybePlr = TryLookupPropertyInPGOHClass(hclass, nameRef.value());
            if (!maybePlr.has_value()) {
                return false;
            }
            PropertyLookupResult plr = maybePlr.value();
            std::optional<AccessFieldRepresentation> representation =
                TryConvertPropertyRepresentation(plr.GetRepresentation());
            if (!plr.IsFound() || !plr.IsLocal() || !plr.IsWritable() || plr.IsAccessor() ||
                !representation.has_value()) {
                return false;
            }
            if (!hasPlan) {
                hasPlan = true;
                isInlinedProperties = plr.IsInlinedProps();
                fieldOffset = plr.GetOffset();
                fieldRepresentation = representation.value();
                continue;
            }
            if (isInlinedProperties != plr.IsInlinedProps() || fieldOffset != plr.GetOffset() ||
                fieldRepresentation != representation.value()) {
                return false;
            }
        }
        if (!hasPlan) {
            return false;
        }

        NodeInfo::PossibleHClasses pendingStableHClasses;
        pendingStableHClasses.reserve(possibleHClasses->size());
        bool needsNotPrototypeGuard = false;
        auto *broker = self->pgoContext_.GetBroker();
        for (ArkSteedHClassRef hclass : possibleHClasses.value()) {
            bool isStable = IsHClassStableForFacts(hclass, false);
            if (!isStable && self->IsLazyDeoptEnabled() && broker->CheckStableHClass(hclass)) {
                isStable = broker->DependOnStableHClass(hclass);
                if (!isStable) {
                    return false;
                }
            }
            if (isStable) {
                pendingStableHClasses.push_back(hclass);
            }
            bool hasNotPrototypeDependency = self->IsLazyDeoptEnabled() &&
                broker->DependOnNotPrototype(hclass);
            needsNotPrototypeGuard |= !hasNotPrototypeDependency;
        }

        HClassCheckResult freshnessResult = inference.EnsureHClassesFresh(bcIndex);
        if (freshnessResult != HClassCheckResult::SUCCESS) {
            return freshnessResult == HClassCheckResult::UNREACHABLE;
        }
        for (ArkSteedHClassRef hclass : pendingStableHClasses) {
            bool marked = compileInfoFacts_->MarkPossibleHClassStable(receiver, hclass);
            ASSERT(marked);
        }
        if (needsNotPrototypeGuard) {
            BuildDeoptIfPrototypeChanged(bcIndex, receiver, false, true);
        }

        ValueVertex *preparedValue = BuildCheckedNamedStoreValue(fieldRepresentation, value);
        ASSERT(preparedValue != nullptr);
        ValueVertex *storeTarget = receiver;
        int32_t storeOffset = static_cast<int32_t>(fieldOffset);
        if (!isInlinedProperties) {
            storeTarget = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {receiver},
                                                                 static_cast<int32_t>(JSObject::PROPERTIES_OFFSET));
            storeOffset =
                static_cast<int32_t>(TaggedArray::DATA_OFFSET + fieldOffset * JSTaggedValue::TaggedTypeSize());
        }
        BuildPreparedNamedStoreField(storeTarget, storeOffset, preparedValue, fieldRepresentation,
                                     PropertyKeyForConstDataId(constDataId));
        return true;
    }

    std::optional<ArkSteedObjectRef> TryGetGlobalCellBox(const BytecodeInfo *bcInfo)
    {
        ArkSteedFeedbackReader reader(self->compilerThread_, bcInfo, self->pgoContext_.GetBroker());
        GlobalAccessFeedback feedback;
        if (!self->pgoContext_.GetBroker()->GetFeedbackForGlobalAccess(reader, &feedback)) {
            return std::nullopt;
        }
        return feedback.box;
    }

    ValueVertex *BuildGlobalCellBoxValue(uint32_t bcIndex, ValueVertex *box)
    {
        ValueVertex *value = self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {box},
                                                                    static_cast<int32_t>(PropertyBox::VALUE_OFFSET));
        if (!compileInfoFacts_->IsKnownNonHole(value)) {
            ValueVertex *hole = self->graph_->GetTaggedConstant(JSTaggedValue::VALUE_HOLE);
            BuildCheckTaggedCondition(bcIndex, value, hole, Condition::EQUAL, kungfu::DeoptType::PROPERTYBOXINVALID);
            compileInfoFacts_->RecordNonHole(value);
        }
        return value;
    }

    bool TryBuildLoadExternalModuleVar(ValueVertex *jsFunc, int32_t index)
    {
        if (!self->pgoContext_.GetBroker()->CanLoadExternalModuleVar(index, self->IsLazyDeoptEnabled())) {
            return false;
        }
        if (!self->IsLazyDeoptEnabled()) {
            ValueVertex *stage = self->NewVertex<LoadGlueI32FieldVertex>(
                compileInfoFacts_, currentBlock, {},
                static_cast<int32_t>(JSThread::GlueData::GetStageOfHotReloadOffset(false)));
            ValueVertex *patchMain =
                self->graph_->GetInt32Constant(static_cast<int32_t>(StageOfHotReload::LOAD_END_EXECUTE_PATCHMAIN));
            BuildDeoptIfInt32Condition(stage, patchMain, Condition::EQUAL, kungfu::DeoptType::HOTRELOAD_PATCHMAIN);
        }

        PropertyKey dictionaryKey = PropertyKey::ExternalModuleDictionary(index);
        PropertyKey targetIndexKey = PropertyKey::ExternalModuleIndex(index);
        ValueVertex *dictionary = compileInfoFacts_->LookupLoadedConstantProperty(jsFunc, dictionaryKey);
        ValueVertex *targetIndex = compileInfoFacts_->LookupLoadedConstantProperty(jsFunc, targetIndexKey);
        if (dictionary == nullptr) {
            ValueVertex *environment =
                compileInfoFacts_->LookupLoadedConstantProperty(jsFunc, PropertyKey::ModuleEnvironment());
            if (environment == nullptr) {
                ValueVertex *module = self->NewVertex<LoadTaggedFieldVertex>(
                    compileInfoFacts_, currentBlock, {jsFunc}, static_cast<int32_t>(JSFunction::ECMA_MODULE_OFFSET));
                environment = self->NewVertex<LoadAsObjectFromCompressedFieldVertex>(
                    compileInfoFacts_, currentBlock, {module},
                    static_cast<int32_t>(SourceTextModule::SOURCE_TEXT_MODULE_OFFSET));
                compileInfoFacts_->RecordLoadedConstantProperty(jsFunc, PropertyKey::ModuleEnvironment(), environment);
            }
            //@ref panda::ecmascript::ModuleValueAccessor::GetModuleValueOuter()
            ValueVertex *binding = GetValueFromTaggedArray(environment, static_cast<uint32_t>(index));
            ValueVertex *targetModule = self->NewVertex<LoadTaggedFieldVertex>(
                compileInfoFacts_, currentBlock, {binding}, static_cast<int32_t>(ResolvedIndexBinding::MODULE_OFFSET));
            targetIndex = self->NewVertex<LoadInt32FieldVertex>(
                compileInfoFacts_, currentBlock, {binding}, static_cast<int32_t>(ResolvedIndexBinding::INDEX_OFFSET));
            dictionary = self->NewVertex<LoadAsObjectFromCompressedFieldVertex>(compileInfoFacts_, currentBlock,
                {targetModule}, static_cast<int32_t>(SourceTextModule::NAME_DICTIONARY_OFFSET));
            compileInfoFacts_->RecordLoadedConstantProperty(jsFunc, dictionaryKey, dictionary);
            compileInfoFacts_->RecordLoadedConstantProperty(jsFunc, targetIndexKey, targetIndex);
        }
        ValueVertex *result =
            self->NewVertex<LoadTaggedElementVertex>(compileInfoFacts_, currentBlock, {dictionary, targetIndex});
        // An import initialized at compile time can never return to the TDZ.
        if (self->pgoContext_.GetBroker()->IsExternalModuleBindingInitialized(index)) {
            compileInfoFacts_->RecordNonHole(result);
        }
        frameState.SetAcc(result);
        return true;
    }

    bool TryBuildLoadLocalModuleVar(ValueVertex *jsFunc, int32_t index)
    {
        if (!self->pgoContext_.GetBroker()->CanLoadLocalModuleVar()) {
            return false;
        }
        //@ref panda::ecmascript::ModuleValueAccessor::GetModuleValueInner()
        ValueVertex *module = self->NewVertex<LoadTaggedFieldVertex>(
            compileInfoFacts_, currentBlock, {jsFunc}, static_cast<int32_t>(JSFunction::ECMA_MODULE_OFFSET));
        ValueVertex *dictionary = self->NewVertex<LoadAsObjectFromCompressedFieldVertex>(
            compileInfoFacts_, currentBlock, {module}, static_cast<int32_t>(SourceTextModule::NAME_DICTIONARY_OFFSET));
        frameState.SetAcc(GetValueFromTaggedArray(dictionary, static_cast<uint32_t>(index)));
        return true;
    }

    template <class VertexT>
    void UpdateCatchBlockData(VertexT *vertex)
    {
        ThrowableMixin *mixin = vertex;
        if (!HasLocalCatchBlock()) {
            InheritedCatchContext *context = self->inheritedCatchContext_;
            if (context == nullptr) {
                return;
            }
            if (context->exceptionLazyDeopt) {
                if constexpr (!std::is_base_of_v<LazyDeoptimizableMixin, VertexT>) {
                    UNREACHABLE();
                }
                return;
            }
            uint32_t catchPredIndex = context->inputs->AddCatchPredecessor(
                context->callerFrame, self->undefinedValue_);
            context->inputs->AddCompileInfoFacts(*compileInfoFacts_);
            mixin->LoadCatchBlock(context->block, catchPredIndex);
            return;
        }
        if (blockInfo->catchBlockState == CatchBlockProfileState::NEVER_EXECUTED && self->IsLazyDeoptEnabled()) {
            if constexpr (std::is_base_of_v<LazyDeoptimizableMixin, VertexT>) {
                return;  // The catch block is represented by lazy-deopt frame state instead of compiled code.
            }
        }
        if (UNLIKELY(lazyCatchBlock == nullptr)) {
            lazyCatchBlock = self->ActivateCatchBlock(&lazyCatchBlockInputs, blockInfo->catchBlock->rpoIndex);
        }
        ASSERT(lazyCatchBlockInputs != nullptr);
        uint32_t catchPredIndex = lazyCatchBlockInputs->AddCatchPredecessor(frameState, self->undefinedValue_);
        lazyCatchBlockInputs->AddCompileInfoFacts(*compileInfoFacts_);
        mixin->LoadCatchBlock(lazyCatchBlock, catchPredIndex);
    }

    template <class VertexT, class InputRange, class... Args>
    VertexT *BuildEagerCseNode(uint32_t bcIndex, const InputRange &inputs, const Args &...args)
    {
        static_assert(CanEagerDeopt(VertexT::PROPERTIES));
        auto query = MakeCseQuery<VertexT>(inputs, args...);
        return VertexBuilder<VertexT>(*self, {compileInfoFacts_, currentBlock})
            .TryCse(query)
            // Standard eager nodes keep semantic key parameters separate from chunk and PC.
            .CreateWith([&]() {
                return self->NewVertexImpl<VertexT>(currentBlock, inputs, self->chunk_,
                                                    self->preproc_->GetBytecodeOffset(bcIndex), args...);
            })
            // Only new nodes receive this bytecode's eager snapshot.
            .WithEagerDeoptState([this, bcIndex](VertexT *vertex) {
                vertex->SetEagerDeoptFrameState(BuildCurrentEagerDeoptFrameState(bcIndex));
            })
            .Build();
    }

    template <class VertexT, class InputRange, class... Args>
    VertexT *BuildThrowableNode(const InputRange &inputs, bool withLazyDeopt, bool toAcc, bool allowDependencyDeopt,
                                Args &&...args)
    {
        static_assert(std::is_base_of_v<ValueVertex, VertexT> && std::is_base_of_v<ThrowableMixin, VertexT>);
        return VertexBuilder<VertexT>(*self, {compileInfoFacts_, currentBlock})
            // Create the same throwable operation, without CSE.
            .CreateWith(
                [&]() { return self->NewVertexImpl<VertexT>(currentBlock, inputs, std::forward<Args>(args)...); })
            // Exceptional state must not observe the normal result in ACC.
            .WithCatchState([this](VertexT *vertex) { UpdateCatchBlockData(vertex); })
            .StoreToAcc(frameState, toAcc)
            // Capture normal completion after ACC, keeping both existing runtime policies.
            .WithLazyDeoptState([this, withLazyDeopt, allowDependencyDeopt](VertexT *vertex) {
                if (withLazyDeopt) {
                    LoadLazyDeoptFrameStateForThrowableCall(currentBcIndex, vertex, allowDependencyDeopt);
                }
            })
            .Build();
    }

    CallCommonStubVertex *CommonStubCallWithLazyDeopt(std::initializer_list<ValueVertex *> inputs, CommonStubID id,
                                                      SideEffectKind sideEffectKind = SideEffectKind::UNKNOWN_CALL,
                                                      bool allowDependencyDeopt = true)
    {
        ValidateCommonStubCallArgs(inputs, id);
        return BuildThrowableNode<CallCommonStubVertex>(inputs, true, false, allowDependencyDeopt, id, sideEffectKind);
    }

    CallCommonStubVertex *CommonStubCallToAccWithLazyDeopt(std::initializer_list<ValueVertex *> inputs, CommonStubID id,
                                                           SideEffectKind sideEffectKind = SideEffectKind::UNKNOWN_CALL)
    {
        ValidateCommonStubCallArgs(inputs, id);
        return BuildThrowableNode<CallCommonStubVertex>(inputs, true, true, true, id, sideEffectKind);
    }

    CallCommonStubVertex *CommonStubCallWithIC(const BytecodeInfo *bcInfo, std::initializer_list<ValueVertex *> inputs,
                                               CommonStubID id, bool withLazyDeopt, bool toAcc)
    {
        ChunkVector<ValueVertex *> allArgs(self->chunk_);
        allArgs.reserve(inputs.size() + CallVertex::FIRST_ARG_INDEX);

        allArgs.insert(allArgs.end(), inputs.begin(), inputs.end());
        allArgs.push_back(LoadParam(CALL_TARGET_PARAM_INDEX));
        allArgs.push_back(self->graph_->GetInt32Constant(GetICSlotId<int>(bcInfo, 0)));

        ValidateCommonStubCallArgs({allArgs.data(), allArgs.size()}, id);

        return BuildThrowableNode<CallCommonStubVertex>(allArgs, withLazyDeopt, toAcc, true, id);
    }

    CallCommonStubVertex *CommonStubCallWithICAndLazyDeopt(const BytecodeInfo *bcInfo,
                                                           std::initializer_list<ValueVertex *> inputs, CommonStubID id)
    {
        return CommonStubCallWithIC(bcInfo, inputs, id, true, false);
    }

    CallCommonStubVertex *CommonStubCallToAccWithICAndLazyDeopt(const BytecodeInfo *bcInfo,
                                                                std::initializer_list<ValueVertex *> inputs,
                                                                CommonStubID id)
    {
        return CommonStubCallWithIC(bcInfo, inputs, id, true, true);
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    CallRuntimeVertex *RuntimeCallToAccWithLazyDeopt(const InputRange &inputs, RuntimeStubID id,
                                                     SideEffectKind sideEffectKind = SideEffectKind::UNKNOWN_CALL)
    {
        return BuildThrowableNode<CallRuntimeVertex>(inputs, true, true, true, id, sideEffectKind);
    }

    template <class InputRange = std::initializer_list<ValueVertex *>>
    CallRuntimeVertex *RuntimeCallWithLazyDeopt(const InputRange &inputs, RuntimeStubID id,
                                                SideEffectKind sideEffectKind = SideEffectKind::UNKNOWN_CALL,
                                                bool allowDependencyDeopt = true)
    {
        return BuildThrowableNode<CallRuntimeVertex>(inputs, true, false, allowDependencyDeopt, id, sideEffectKind);
    }

    ValueVertex *TaggedConstantFromInt32(int value)
    {
        JSTaggedType taggedValue = JSTaggedValue(value).GetRawData();
        return self->graph_->GetTaggedConstant(taggedValue);
    }

    ValueVertex *BuildInlineActualArgumentsArray()
    {
        ASSERT(!self->preproc_->GetCompilationUnit()->IsTopLevel());
        uint32_t actualArgc = static_cast<uint32_t>(self->inlineActualArguments_.size());
        uint32_t frameArgc = actualArgc + FIXED_PARAM_VREG_COUNT;
        ValueVertex *taggedSize = TaggedConstantFromInt32(static_cast<int>(frameArgc));
        ValueVertex *taggedArray = RuntimeCallWithLazyDeopt({taggedSize}, RTSTUB_ID(NewTaggedArray));
        for (uint32_t index = 0; index < actualArgc; ++index) {
            SetValueToTaggedArray(taggedArray, index + FIXED_PARAM_VREG_COUNT,
                                  self->inlineActualArguments_[index]);
        }
        return taggedArray;
    }

    ValueVertex *TaggedArrayFromValueIn(
        const BytecodeInfo *bcInfo, ValueVertex *taggedInputSize, uint32_t inputSize, uint32_t startIndex = 0)
    {
        ValueVertex *taggedArray = RuntimeCallWithLazyDeopt({taggedInputSize}, RTSTUB_ID(NewTaggedArray));
        for (uint32_t idx = 0; idx < inputSize; ++idx) {
            ValueVertex *arg = LoadRegister(bcInfo, startIndex + idx);
            SetValueToTaggedArray(taggedArray, idx, arg);
        }
        return taggedArray;
    }

    ValueVertex *GetValueFromTaggedArray(ValueVertex *array, uint32_t index)
    {
        int32_t offset = static_cast<int32_t>(TaggedArray::DATA_OFFSET + index * JSTaggedValue::TaggedTypeSize());
        return self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {array}, offset);
    }

    void SetValueToTaggedArray(ValueVertex *array, uint32_t index, ValueVertex *value)
    {
        int32_t offset = static_cast<int32_t>(TaggedArray::DATA_OFFSET + index * JSTaggedValue::TaggedTypeSize());
        BuildStoreTaggedField(array, offset, value);
    }

    ValueVertex *SharedConstPool()
    {
        int32_t methodOffset = static_cast<int32_t>(JSFunctionBase::METHOD_OFFSET);
        int32_t constpoolOffset = static_cast<int32_t>(Method::CONSTANT_POOL_OFFSET);

        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        ValueVertex *method =
            self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {jsFunc}, methodOffset);
        return self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {method}, constpoolOffset);
    }

    ValueVertex *ModuleFromFunction()
    {
        int32_t moduleOffset = static_cast<int32_t>(JSFunction::ECMA_MODULE_OFFSET);
        ValueVertex *jsFunc = LoadParam(CALL_TARGET_PARAM_INDEX);
        return self->NewVertex<LoadTaggedFieldVertex>(compileInfoFacts_, currentBlock, {jsFunc}, moduleOffset);
    }

    bool TryGetConstPoolIndex(ValueVertex *indexVertex, uint32_t *index) const
    {
        ASSERT(index != nullptr);
        if (auto *constant = indexVertex->TryCast<Int32ConstantVertex>()) {
            if (constant->GetValue() < 0) {
                return false;
            }
            *index = static_cast<uint32_t>(constant->GetValue());
            return true;
        }
        if (auto *constant = indexVertex->TryCast<TaggedConstantVertex>()) {
            JSTaggedValue value(constant->GetValue());
            if (!value.IsInt() || value.GetInt() < 0) {
                return false;
            }
            *index = static_cast<uint32_t>(value.GetInt());
            return true;
        }
        return false;
    }

    ValueVertex *StringFromConstPool(ValueVertex *stringId)
    {
        uint32_t index = 0;
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (TryGetConstPoolIndex(stringId, &index) && index <= std::numeric_limits<uint16_t>::max() &&
            broker != nullptr) {
            ArkSteedNameRef stringRef;
            if (broker->TryGetNameFromConstantPool(static_cast<uint16_t>(index), &stringRef)) {
                if (ValueVertex *constant = GetHeapConstant(stringRef); constant != nullptr) {
                    return constant;
                }
            }
        }
        ValueVertex *constpool = SharedConstPool();
        return CommonStubCallWithLazyDeopt({constpool, stringId}, CommonStubID::GetStringFromConstPool,
                                           SideEffectKind::SAFE_CALL);
    }

    ValueVertex *ObjectFromConstPool(ValueVertex *index)
    {
        ValueVertex *constpool = SharedConstPool();
        ValueVertex *module = ModuleFromFunction();
        return CommonStubCallWithLazyDeopt({constpool, index, module}, CommonStubID::GetObjectFromConstPool);
    }

    ValueVertex *MethodFromConstPool(ValueVertex *index)
    {
        uint32_t methodIndex = 0;
        ArkSteedHeapBroker *broker = self->pgoContext_.GetBroker();
        if (TryGetConstPoolIndex(index, &methodIndex) && methodIndex <= std::numeric_limits<uint16_t>::max() &&
            broker != nullptr) {
            ArkSteedObjectRef methodRef;
            if (broker->TryGetMethodFromConstantPool(static_cast<uint16_t>(methodIndex), &methodRef)) {
                if (ValueVertex *constant = GetHeapConstant(methodRef); constant != nullptr) {
                    return constant;
                }
            }
        }
        ValueVertex *constpool = SharedConstPool();
        return RuntimeCallWithLazyDeopt({constpool, index}, RTSTUB_ID(GetMethodFromCache));
    }

    GraphBuilder *self;
    ValueVertex *lazyGlobalEnv;  // Equivalent to self->lazyGlobalEnv_. Cached for performance.
    const BasicBlockInfo *blockInfo;
    BB *currentBlock;    // Equivalent to self->blocks_[blockInfo->rpoIndex]. Cached for performance.
    BB *lazyCatchBlock;  // Equivalent to self->blocks_[blockInfo->catchBlock->rpoIndex]. Cached for performance.
    CompileInfoFacts *compileInfoFacts_;  // Equivalent to self->compileInfoFacts_[blockInfo->rpoIndex].
    ChunkMap<BB *, CompileInfoFacts *> internalExitFacts_ {self->chunk_};
    SharedBCFrameState frameState;
    const EagerDeoptFrameState *lastEagerDeoptFrameState_ {nullptr};
    ValueVertex *const *lastEagerFrameData_ {nullptr};
    uint64_t lastEagerFrameVersion_ {0};
    BB *lastEagerBlock_ {nullptr};
    uint32_t lastEagerBcIndex_ {0};
    CatchBlockInputData *lazyCatchBlockInputs;
    const BytecodeInfo *currentBcInfo {nullptr};
    uint32_t currentBcIndex {0};
};

#undef LOG_INLINE_DECISION

void GraphBuilder::AttachLoopEntryCheckpoint(SharedBCFrameState frameState, uint32_t rpoIndex)
{
    const BasicBlockInfo *headerInfo = preproc_->GetBasicBlockByRPO(rpoIndex);
    const BytecodeLoopInfo *loop = preproc_->TryGetLoopInfo(headerInfo);
    if (isOsr_ || loop == nullptr || loop->resumable) {
        return;
    }
    BB *header = BlockAt(rpoIndex);
    ASSERT(header->PredecessorCount() == 1);
    auto *jump = header->GetPredecessor(0)->GetControlVertex()->TryCast<JumpVertex>();
    if (jump == nullptr || jump->Target() != header) {
        return;
    }
    // A synthetic header has no interpreter PC. Its unconditional successors
    // have not executed yet, so resume at the first actual bytecode.
    const BasicBlockInfo *resume = headerInfo;
    uint32_t skippedBlocks = 0;
    while (resume->IsSynthetic()) {
        if (++skippedBlocks > preproc_->GetNumAllBasicBlocks() || resume->jumpBlock == nullptr ||
            resume->IsCatchBlockHeader()) {
            return;
        }
        resume = resume->jumpBlock;
    }
    BytecodeVisitor visitor {
        .self = this,
        .lazyGlobalEnv = lazyGlobalEnv_,
        .blockInfo = resume,
        .currentBlock = header,
        .lazyCatchBlock = reinterpret_cast<BB *>(NO_CATCH_BLOCK_TAG),
        .compileInfoFacts_ = CompileInfoFactsAt(rpoIndex),
        .frameState = frameState,
        .lazyCatchBlockInputs = reinterpret_cast<CatchBlockInputData *>(NO_CATCH_BLOCK_TAG),
    };
    const auto *source = visitor.BuildCurrentEagerDeoptFrameState(resume->startBcIndex);
    EagerDeoptimizableMixin::EagerDeoptFrameState checkpoint(chunk_);
    checkpoint.reserve(source->size());
    for (auto slot : *source) {
        // The check executes before the header: use the incoming value, never
        // a Phi defined in the header that has not executed yet.
        if (auto *phi = slot.value->TryCast<PhiVertex>();
            phi != nullptr && static_cast<Vertex *>(phi)->GetOwner() == header) {
            slot.value = phi->GetInput(0);
        }
        checkpoint.push_back(slot);
    }
    jump->SetPhiUntaggingFrameState(chunk_, checkpoint, preproc_->GetBytecodeOffset(resume->startBcIndex));
}

BB *GraphBuilder::VisitBytecodesOfBasicBlock(SharedBCFrameState frameState, uint32_t rpoIndex,
                                             CompileInfoFacts **outFacts)
{
    const BasicBlockInfo *blockInfo = preproc_->GetBasicBlockByRPO(rpoIndex);

    BB *catchBlock = reinterpret_cast<BB *>(NO_CATCH_BLOCK_TAG);
    CatchBlockInputData *caughtByData = reinterpret_cast<CatchBlockInputData *>(NO_CATCH_BLOCK_TAG);
    if (blockInfo->catchBlock != nullptr) {
        uint32_t catchBlockIndex = blockInfo->catchBlock->rpoIndex;
        // May be nullptr (indicating that the catch block is not activated yet)
        catchBlock = BlockAt(catchBlockIndex);
        caughtByData = CatchBlockInputsAt(catchBlockIndex);
    }

    BytecodeVisitor visitor {
        .self = this,
        .lazyGlobalEnv = lazyGlobalEnv_,
        .blockInfo = blockInfo,
        .currentBlock = BlockAt(rpoIndex),  // visitor.currentBlock may be updated by subgraph creation
        .lazyCatchBlock = catchBlock,
        .compileInfoFacts_ = CompileInfoFactsAt(rpoIndex),
        .frameState = frameState,
        .lazyCatchBlockInputs = caughtByData,
    };
    for (uint32_t bcIndex = blockInfo->startBcIndex; bcIndex <= blockInfo->endBcIndex; ++bcIndex) {
        // The previous Visit has returned: its raw heap temporaries are dead.
        // Persistent compiler state contains refs/handles or rooted non-moving
        // HClasses, not movable object addresses.
        static_cast<JitThread *>(compilerThread_)->HeapSafepoint();
        if (!visitor.Visit(preproc_->GetBytecode(bcIndex), bcIndex)) {
            break;
        }
    }
    compileInfoFacts_[rpoIndex] = visitor.compileInfoFacts_;

    if (visitor.currentBlock->GetControlVertex() == nullptr) {
        ASSERT(blockInfo->IsFallthrough());
        BB *target = ActivateNonCatchBlock(blockInfo->fallthroughBlock->rpoIndex);
        FinishBlockWithJump(visitor.currentBlock, target);
    }
    *outFacts = visitor.compileInfoFacts_;
    // Lowering may create internal subgraphs, so callers need the actual exit block rather than blocks_[rpoIndex].
    return visitor.currentBlock;
}
GraphBuilder::BytecodeVisitor ArkSteedGraphBuilderTestAccess::MakeInstanceofTestVisitor(GraphBuilder *builder,
                                                                                        SharedBCFrameState frameState,
                                                                                        const BytecodeInfo *bcInfo)
{
    builder->InitializeStartBlock(frameState);
    builder->RecordOutgoingBlockState(0, frameState);
    builder->InitCompileInfoFacts(1);
    const auto *blockInfo = builder->preproc_->GetBasicBlockByRPO(1);
    return {
        .self = builder,
        .lazyGlobalEnv = builder->lazyGlobalEnv_,
        .blockInfo = blockInfo,
        .currentBlock = builder->BlockAt(1),
        .lazyCatchBlock = reinterpret_cast<BB *>(NO_CATCH_BLOCK_TAG),
        .compileInfoFacts_ = builder->CompileInfoFactsAt(1),
        .frameState = frameState,
        .lazyCatchBlockInputs = reinterpret_cast<GraphBuilder::CatchBlockInputData *>(NO_CATCH_BLOCK_TAG),
        .currentBcInfo = bcInfo,
        .currentBcIndex = blockInfo->startBcIndex,
    };
}

bool ArkSteedGraphBuilderTestAccess::TryBuildInlineInstanceofWithConstants(GraphBuilder *builder,
                                                                           const BytecodeInfo *bcInfo,
                                                                           JSTaggedValue object, JSTaggedValue target,
                                                                           JSHClass *staleLhsHClass)
{
    SharedBCFrameState frameState(builder->preproc_->GetNumVRegs(), nullptr, builder->chunk_);
    auto visitor = MakeInstanceofTestVisitor(builder, frameState, bcInfo);
    ArkSteedHeapBroker *broker = builder->pgoContext_.GetBroker();
    if (broker == nullptr) {
        return false;
    }
    ArkSteedHeapBroker::NoGCScope scope(broker);
    ValueVertex *objectVertex = visitor.GetHeapConstant(broker->MakeObjectRef(object));
    ValueVertex *targetVertex = visitor.GetHeapConstant(broker->MakeObjectRef(target));
    if (objectVertex == nullptr || targetVertex == nullptr) {
        return false;
    }
    if (staleLhsHClass != nullptr) {
        visitor.compileInfoFacts_->RecordHClass(objectVertex, broker->MakeHClassRef(staleLhsHClass), true);
    }
    visitor.frameState.SetAcc(targetVertex);
    return visitor.TryBuildInlineInstanceof(bcInfo, objectVertex, targetVertex);
}

std::optional<BuiltinCallEntryKind> ArkSteedGraphBuilderTestAccess::TrySelectBuiltinConstructEntryKind(
    kungfu::BuiltinsStubCSigns::ID builtinId, uint32_t actualArgc)
{
    if (!CanOptimizeBuiltinConstructor(builtinId)) {
        return std::nullopt;
    }
    size_t globalEnvField = kungfu::BuiltinsStubCSigns::GetGlobalEnvIndex(builtinId);
    BuiltinConstructPlan plan(actualArgc, builtinId, static_cast<uint32_t>(globalEnvField));
    return plan.GetEntryKind();
}

}  // namespace panda::ecmascript::arksteed
