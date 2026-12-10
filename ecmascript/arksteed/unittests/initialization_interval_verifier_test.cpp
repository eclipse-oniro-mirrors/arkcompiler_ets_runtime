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

#include "ecmascript/arksteed/arksteed_graph_verifier.h"
#include "ecmascript/js_arguments.h"
#include "ecmascript/js_array.h"
#include "ecmascript/mem/native_area_allocator.h"
#include "ecmascript/tests/test_helper.h"

namespace panda::ecmascript::arksteed {

#ifndef NDEBUG
class ArkSteedInitializationIntervalVerifierTest : public testing::Test {
protected:
    enum Initializer { EMPTY_OBJECT, OBJECT_WITH_BUFFER, EMPTY_ARRAY, ARRAY_WITH_BUFFER };
    static constexpr Initializer INITIALIZERS[]
        = {EMPTY_OBJECT, OBJECT_WITH_BUFFER, EMPTY_ARRAY, ARRAY_WITH_BUFFER};

    // Builds the literal allocation contract used by the four creations:
    //
    //   entry: CanAllocateInYoung --BranchIfTrue--> fastBlock
    //       \____________________________--> slowBlock
    //   fastBlock: AllocateInYoung (bump)     --> Jump(merge)
    //   slowBlock: CallRuntime AllocateInYoung --> Jump(merge)
    //   merge: Phi(fast, slow) --> InitializeXXX --> rest
    struct Fixture {
        NativeAreaAllocator native;
        Chunk chunk {&native};
        Graph graph {&chunk};
        VertexLabelScope labels;
        BB* entry = BB::New(&chunk);
        BB* fastBlock = BB::New(&chunk);
        BB* slowBlock = BB::New(&chunk);
        BB* merge = BB::New(&chunk);
        ValueVertex* glue = graph.GetIntPtrConstant(0);
        ValueVertex* hclass = graph.GetHeapConstant(0, 0);
        ValueVertex* size;
        CanAllocateInYoungVertex* canAllocate;
        AllocateInYoungVertex* fastAllocation;
        CallRuntimeVertex* slowAllocation;
        PhiVertex* phi;
        uint32_t objectSize;
        uint64_t field = JSTaggedValue::Undefined().GetRawData();

        explicit Fixture(uint32_t bytes = JSArray::SIZE + JSTaggedValue::TaggedTypeSize())
            : size(graph.GetInt64Constant(bytes)), objectSize(bytes)
        {
            Allocate();
        }

        void Allocate()
        {
            for (BB* block: {entry, fastBlock, slowBlock, merge}) {
                graph.Add(block);
            }
            canAllocate = New<CanAllocateInYoungVertex>({size});
            Fixture::AddVertex(entry, canAllocate);
            Fixture::SetControl(entry, New<BranchIfTrueVertex>({canAllocate}, fastBlock, slowBlock));
            fastBlock->AddPredecessor(entry);
            slowBlock->AddPredecessor(entry);
            fastAllocation = New<AllocateInYoungVertex>({size});
            Fixture::AddVertex(fastBlock, fastAllocation);
            Fixture::SetControl(fastBlock, New<JumpVertex>({}, merge));
            merge->AddPredecessor(fastBlock);
            slowAllocation = New<CallRuntimeVertex>(
                {graph.GetTaggedConstant(static_cast<uint64_t>(objectSize) | JSTaggedValue::TAG_INT)},
                RTSTUB_ID(AllocateInYoung));
            Fixture::AddVertex(slowBlock, slowAllocation);
            Fixture::SetControl(slowBlock, New<JumpVertex>({}, merge));
            merge->AddPredecessor(slowBlock);
            phi = New<PhiVertex>({fastAllocation, slowAllocation}, VirtualRegister(0));
            Fixture::AddPhi(merge, phi);
            SetControl(merge, New<ReturnVertex>({hclass}));
        }

        explicit Fixture(Initializer kind): Fixture()
        {
            Initialize(kind);
        }

        void SetSlowAllocationArguments(std::initializer_list<ValueVertex*> arguments)
        {
            slowAllocation = New<CallRuntimeVertex>(arguments, RTSTUB_ID(AllocateInYoung));
            slowBlock->GetVertices().clear();
            Fixture::AddVertex(slowBlock, slowAllocation);
            phi->SetInput(1, slowAllocation);
        }

        void AddSlowAllocationHClass()
        {
            SetSlowAllocationArguments({slowAllocation->GetInput(0), hclass});
        }

        template<typename VertexT, typename... Args>
        VertexT* New(std::initializer_list<ValueVertex*> inputs, Args&&... args)
        {
            return Vertex::New<VertexT>(&chunk, inputs, std::forward<Args>(args)...);
        }

        static void AddVertex(BB* block, NonControlVertex* vertex)
        {
            vertex->SetOwner(block);
            block->AddVertex(vertex);
        }

        static void AddPhi(BB* block, PhiVertex* phi)
        {
            // PhiVertex::GetOwner names its virtual register, not its block.
            static_cast<Vertex*>(phi)->SetOwner(block);
            block->AddPhiVertex(phi);
        }

        static void SetControl(BB* block, ControlVertex* control)
        {
            if (control != nullptr) {
                control->SetOwner(block);
                // Match the builder for a new edge, or retain an existing edge's slot.
                if (auto* jump = control->TryCast<UnconditionalControlVertex>()) {
                    uint32_t index = 0;
                    while (index < jump->Target()->PredecessorCount()
                           && jump->Target()->GetPredecessor(index) != block) {
                        ++index;
                    }
                    jump->SetPredecessorId(index);
                }
            }
            block->SetControlVertex(control);
        }

        static void PrependVertex(BB* block, NonControlVertex* vertex)
        {
            vertex->SetOwner(block);
            block->GetVertices().insert(block->GetVertices().begin(), vertex);
        }

        CreateObjectWithBufferInfo Snapshot()
        {
            CreateObjectWithBufferInfo info;
            info.objectSize = objectSize;
            info.fieldCount = 1;
            info.fieldValues = Span<const uint64_t>(&field, 1);
            return info;
        }

        BB* AddSuccessor(BB* block)
        {
            auto* successor = BB::New(&chunk);
            graph.Add(successor);
            Fixture::SetControl(block, New<JumpVertex>({}, successor));
            successor->AddPredecessor(block);
            SetControl(successor, New<ReturnVertex>({hclass}));
            return successor;
        }

        ValueVertex* Initialize(Initializer kind = EMPTY_OBJECT)
        {
            ValueVertex* result = nullptr;
            switch (kind) {
                case EMPTY_OBJECT:
                    result = New<InitializeEmptyObjectVertex>({phi, hclass, size}, objectSize);
                    break;
                case OBJECT_WITH_BUFFER:
                    result = New<InitializeObjectWithBufferVertex>({phi, hclass, hclass}, Snapshot());
                    break;
                case EMPTY_ARRAY:
                    result = New<InitializeEmptyArrayVertex>({phi, hclass, hclass}, objectSize);
                    break;
                case ARRAY_WITH_BUFFER:
                    result = New<InitializeArrayWithBufferVertex>({phi, hclass, hclass}, objectSize);
                    break;
                default:
                    UNREACHABLE();
            }
            Fixture::AddVertex(merge, result);
            return result;
        }

        void BeforeCheck(NonControlVertex* vertex)
        {
            vertex->SetOwner(entry);
            entry->GetVertices().insert(entry->GetVertices().end() - 1, vertex);
        }

        I64ToTaggedIntVertex* EncodeSize(ValueVertex* bytes)
        {
            auto* tagged = New<I64ToTaggedIntVertex>({bytes});
            BeforeCheck(tagged);
            return tagged;
        }

        void SetSize(ValueVertex* bytes)
        {
            size = bytes;
            canAllocate->SetInput(CanAllocateInYoungVertex::SIZE_INDEX, size);
            fastAllocation->SetInput(AllocateInYoungVertex::SIZE_INDEX, size);
            if (auto* constant = bytes->TryCast<Int64ConstantVertex>()) {
                slowAllocation->SetInput(
                    0,
                    graph.GetTaggedConstant(static_cast<uint64_t>(constant->GetValue()) | JSTaggedValue::TAG_INT));
            } else {
                slowAllocation->SetInput(0, EncodeSize(bytes));
            }
        }

        ValueVertex* ArgumentsSize(ValueVertex* argc)
        {
            auto* count = New<I64SubVertex>({argc, graph.GetInt64Constant(NUM_MANDATORY_JSFUNC_ARGS)});
            auto* dataSize = New<I64ShiftLeftVertex>({count}, TAGGED_TYPE_SIZE_LOG);
            auto* bytes = New<I64AddVertex>({dataSize, graph.GetInt64Constant(TaggedArray::DATA_OFFSET)});
            BeforeCheck(count);
            BeforeCheck(dataSize);
            BeforeCheck(bytes);
            return bytes;
        }

        ActualArgcVertex* ActualArgc()
        {
            auto* argc = New<ActualArgcVertex>({});
            BeforeCheck(argc);
            return argc;
        }

        InitializeUnmappedArgumentsElementsVertex* InitializeElements(ValueVertex* argc)
        {
            auto* result = New<InitializeUnmappedArgumentsElementsVertex>({argc, phi, hclass});
            Fixture::AddVertex(merge, result);
            return result;
        }

        InitializeUnmappedArgumentsVertex* InitializeArguments(ValueVertex* argc)
        {
            // Model allocation/header contracts only. The production lowering
            // fills all elements in a safepoint-free loop before this allocation;
            // JS tests cover that loop and survival across the following GC.
            auto* elements = InitializeElements(argc);
            auto* previous = merge;
            entry = BB::New(&chunk);
            fastBlock = BB::New(&chunk);
            slowBlock = BB::New(&chunk);
            merge = BB::New(&chunk);
            Fixture::SetControl(previous, New<JumpVertex>({}, entry));
            entry->AddPredecessor(previous);
            objectSize = JSArguments::GetInlinedPropertyOffset(JSArguments::LENGTH_OF_INLINE_PROPERTIES);
            size = graph.GetInt64Constant(objectSize);
            Allocate();
            AddSlowAllocationHClass();
            auto* result = New<InitializeUnmappedArgumentsVertex>({argc, phi, elements, hclass, hclass});
            Fixture::AddVertex(merge, result);
            return result;
        }

        void Verify(bool afterRegalloc = false)
        {
            GraphProcessor<ArkSteedGraphVerifier> verifier(&chunk, afterRegalloc);
            verifier.Run(&graph);
        }

        CallRuntimeVertex* Call()
        {
            return New<CallRuntimeVertex>({glue}, RTSTUB_ID(CreateEmptyObject));
        }

        auto* LazyFrame(ValueVertex* value)
        {
            auto* frame = chunk.New<LazyDeoptimizableMixin::LazyDeoptFrameState>(&chunk);
            frame->emplace_back(0, value, DeoptTranslationKind::TAGGED);
            return frame;
        }

        void AddLazyFrame(ValueVertex* value, BB* block)
        {
            auto* call = Call();
            call->SetLazyDeoptFrameState(LazyFrame(value), 0);
            Fixture::AddVertex(block, call);
        }

        void AddEagerFrame(ValueVertex* value)
        {
            auto* deopt = New<DeoptVertex>({}, &chunk, kungfu::DeoptType::NOTINT1, 0);
            EagerDeoptimizableMixin::EagerDeoptFrameState frame(&chunk);
            frame.emplace_back(0, value, DeoptTranslationKind::TAGGED);
            deopt->SetEagerDeoptFrameState(std::move(frame));
            Fixture::SetControl(merge, deopt);
        }

        static AllocatedState Register()
        {
            return AllocatedState(LocationState::REGISTER,
                                  MachineRepresentation::Tagged,
                                  GetAllocatableList<ArkSteedRegister>().First().Code());
        }

        void AddMoves()
        {
            auto slot = AllocatedState(LocationState::STACK_SLOT, MachineRepresentation::Tagged, 0);
            Fixture::AddVertex(merge, New<GapMoveVertex>({}, Register(), slot));
            Fixture::AddVertex(merge, New<GapMoveVertex>({}, slot, Register()));
            Fixture::AddVertex(merge, New<ConstantGapMoveVertex>({}, hclass, Register()));
        }
    };
};

TEST_F(ArkSteedInitializationIntervalVerifierTest, AcceptsAllFourInitializersAndMovesOnlyAfterRegalloc)
{
    for (auto kind: INITIALIZERS) {
        SCOPED_TRACE(kind);
        Fixture f;
        auto* result = f.Initialize(kind);
        Fixture::SetControl(f.merge, f.New<ReturnVertex>({result}));
        f.Verify();
        f.Verify(true);
        f.merge->GetVertices().clear();
        f.AddMoves();
        Fixture::AddVertex(f.merge, result);
        f.Verify(true);
    }
}

TEST_F(ArkSteedInitializationIntervalVerifierTest, AcceptsAllocationWithHClassBeforeInitialization)
{
    for (auto kind: INITIALIZERS) {
        SCOPED_TRACE(kind);
        Fixture f(kind);
        f.AddSlowAllocationHClass();
        EXPECT_TRUE(f.slowAllocation->ReturnsUninitializedAllocation());
        EXPECT_TRUE(IsUninitializedAllocation(f.slowAllocation));
        EXPECT_TRUE(f.slowAllocation->IsCall());
        EXPECT_TRUE(f.slowAllocation->CanAllocate());
        f.Verify();
        f.Verify(true);
        auto* initializer = f.merge->GetVertices().back();
        f.merge->GetVertices().clear();
        f.AddMoves();
        Fixture::AddVertex(f.merge, initializer);
        f.Verify(true);
    }
}

TEST_F(ArkSteedInitializationIntervalVerifierTest, AcceptsCompletedValuesInFramesAndPhi)
{
    {
        Fixture f;
        auto* result = f.Initialize();
        f.AddLazyFrame(result, f.merge);
        f.AddEagerFrame(result);
        f.Verify();
    }
    Fixture f;
    auto* result = f.Initialize();
    auto* exit = f.AddSuccessor(f.merge);
    auto* merged = f.New<PhiVertex>({result}, VirtualRegister(0));
    Fixture::AddPhi(exit, merged);
    Fixture::SetControl(exit, f.New<ReturnVertex>({merged}));
    f.Verify();
}

TEST_F(ArkSteedInitializationIntervalVerifierTest, AcceptsDynamicArgumentsAndNonGCInitializationBarriers)
{
    for (bool object: {false, true}) {
        Fixture f;
        f.AddSlowAllocationHClass();
        auto* argc = f.ActualArgc();
        f.SetSize(f.ArgumentsSize(argc));
        auto* elementsAllocation = f.slowAllocation;
        ValueVertex* result = object ? static_cast<ValueVertex*>(f.InitializeArguments(argc))
                                     : static_cast<ValueVertex*>(f.InitializeElements(argc));
        ASSERT_EQ(elementsAllocation->GetInputCount(), 2U);
        EXPECT_EQ(elementsAllocation->GetInput(1), f.hclass);
        ASSERT_EQ(f.slowAllocation->GetInputCount(), 2U);
        EXPECT_EQ(f.slowAllocation->GetInput(1), f.hclass);
        if (object) {
            EXPECT_NE(elementsAllocation, f.slowAllocation);
        }
        Fixture::SetControl(f.merge, f.New<ReturnVertex>({result}));
        f.Verify();
        f.Verify(true);
        f.merge->GetVertices().clear();
        f.AddMoves();
        Fixture::AddVertex(f.merge, result);
        f.Verify(true);
    }
}

TEST_F(ArkSteedInitializationIntervalVerifierTest, AcceptsConstantArgumentsSizesIncludingHugeAndFullWidth)
{
    for (int64_t count: {int64_t {0},
                         int64_t {1},
                         // 8: divisor keeping the size within the regular-object limit
                         static_cast<int64_t>(MAX_REGULAR_HEAP_OBJECT_SIZE / 8),
                         int64_t {1} << 29,
                         static_cast<int64_t>(INT32_MAX)}) {
        SCOPED_TRACE(count);
        Fixture f;
        f.AddSlowAllocationHClass();
        auto* argc = f.graph.GetInt64Constant(count + NUM_MANDATORY_JSFUNC_ARGS);
        int64_t bytes = count * JSTaggedValue::TaggedTypeSize() + TaggedArray::DATA_OFFSET;
        f.SetSize(f.graph.GetInt64Constant(bytes));
        f.InitializeElements(argc);
        EXPECT_EQ(
            JSTaggedValue(f.slowAllocation->GetInput(0)->Cast<TaggedConstantVertex>()->GetValue()).GetLargeUInt(),
            static_cast<uint64_t>(bytes));
        f.Verify();
        f.Verify(true);

        auto* tagged = f.EncodeSize(f.size);
        f.slowAllocation->SetInput(0, tagged);
        f.Verify();
        f.Verify(true);
    }
}

TEST_F(ArkSteedInitializationIntervalVerifierTest, CapacityPredicateHasReadOnlyTransientValueConstraints)
{
    Fixture f;
    auto* check = f.canAllocate;
    check->SetRegallocInfo(
        f.chunk.New<RegallocValueVertexInfo>(&f.chunk, check->GetInputCount(), check->GetMachineRepresentation()));
    check->SetValueLocationConstraints();
    using Policy = UnallocatedState::ExtendedPolicy;
    EXPECT_EQ(UnallocatedState::Cast(check->Result().GetOperand()).GetExtendedPolicy(), Policy::MUST_HAVE_REGISTER);
    for (uint32_t i = 0; i < check->GetInputCount(); ++i) {
        auto input = UnallocatedState::Cast(check->GetInputLocation(i)->GetOperand());
        EXPECT_EQ(input.GetExtendedPolicy(), Policy::MUST_HAVE_REGISTER);
        EXPECT_FALSE(input.IsUsedAtStart());
    }
    EXPECT_EQ(check->GetValueRepresentation(), ValueRepresentation::TAGGED);
    EXPECT_EQ(CanAllocateInYoungVertex::INPUT_TYPES[CanAllocateInYoungVertex::SIZE_INDEX],
              ValueRepresentation::INT64);
    EXPECT_EQ(check->GetNumTemporariesNeeded<ArkSteedRegister>(), 2U);
    EXPECT_TRUE(check->CanRead());
    EXPECT_TRUE(check->IsNotIdempotent());
    EXPECT_FALSE(CanParticipateInCSE(CanAllocateInYoungVertex::PROPERTIES));
    EXPECT_FALSE(check->CanWrite());
    EXPECT_FALSE(check->CanAllocate());
    EXPECT_FALSE(check->IsCall());
    EXPECT_FALSE(check->IsDeferredCall());
    EXPECT_FALSE(check->CanThrow());
    EXPECT_FALSE(check->CanEagerDeopt());
    EXPECT_FALSE(check->CanLazyDeopt());
    f.Initialize();
    check->SetRegallocInfo(nullptr);
    f.Verify();
}

TEST_F(ArkSteedInitializationIntervalVerifierTest, AcceptsEffectsBeforePredicateAndMovesAfterRegalloc)
{
    Fixture f(EMPTY_OBJECT);
    Fixture::PrependVertex(f.entry, f.Call());
    f.Verify();
    auto slot = AllocatedState(LocationState::STACK_SLOT, MachineRepresentation::Tagged, 0);
    Fixture::AddVertex(f.entry, f.New<GapMoveVertex>({}, Fixture::Register(), slot));
    Fixture::AddVertex(f.entry, f.New<ConstantGapMoveVertex>({}, f.hclass, Fixture::Register()));
    Fixture::PrependVertex(f.fastBlock, f.New<GapMoveVertex>({}, slot, Fixture::Register()));
    f.Verify(true);
}

TEST_F(ArkSteedInitializationIntervalVerifierTest, AcceptsReorderedPhiPredecessors)
{
    Fixture f(EMPTY_OBJECT);
    std::swap(f.merge->GetPredecessors()[0], f.merge->GetPredecessors()[1]);
    f.fastBlock->GetControlVertex()->Cast<JumpVertex>()->SetPredecessorId(1);
    f.slowBlock->GetControlVertex()->Cast<JumpVertex>()->SetPredecessorId(0);
    f.phi->SetInput(0, f.slowAllocation);
    f.phi->SetInput(1, f.fastAllocation);
    f.Verify();
}
#else
TEST(ArkSteedInitializationIntervalVerifierTest, RequiresDebugAssertions)
{
    GTEST_SKIP() << "Initialization interval verification is debug-only";
}
#endif

} // namespace panda::ecmascript::arksteed
