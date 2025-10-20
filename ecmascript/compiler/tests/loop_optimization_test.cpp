/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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
#include "ecmascript/compiler/bytecodes.h"
#include "ecmascript/compiler/circuit_builder.h"
#include "ecmascript/compiler/early_elimination.h"
#include "ecmascript/compiler/gate_accessor.h"
#include "ecmascript/compiler/graph_editor.h"
#include "ecmascript/compiler/induction_variable_range_analysis.h"
#include "ecmascript/compiler/loop_analysis.h"
#include "ecmascript/compiler/loop_peeling.h"
#include "ecmascript/compiler/number_gate_info.h"
#include "ecmascript/compiler/pass.h"
#include "ecmascript/compiler/range_analysis.h"
#include "ecmascript/compiler/stub_builder.h"
#include "ecmascript/compiler/type.h"
#include "ecmascript/compiler/variable_type.h"
#include "ecmascript/compiler/verifier.h"
#include "ecmascript/compiler/typed_bytecode_lowering.h"
#include "ecmascript/compiler/typed_hcr_lowering.h"
#include "ecmascript/pgo_profiler/types/pgo_profiler_type.h"
#include "ecmascript/mem/chunk.h"
#include "ecmascript/mem/native_area_allocator.h"
#include "ecmascript/tests/test_helper.h"
#include "gtest/gtest-death-test.h"
#include "gtest/gtest.h"

namespace panda::test {
class LoopOptimizationTest : public testing::Test {
};
using ecmascript::ChunkVector;
using ecmascript::kungfu::Circuit;
using ecmascript::kungfu::GateAccessor;
using ecmascript::kungfu::GateType;
using ecmascript::kungfu::MachineType;
using ecmascript::kungfu::CircuitBuilder;
using ecmascript::kungfu::Label;
using ecmascript::kungfu::OpCode;
using ecmascript::kungfu::GateRef;
using ecmascript::kungfu::Variable;
using ecmascript::kungfu::VariableType;
using ecmascript::kungfu::Verifier;
using ecmascript::kungfu::LoopAnalysis;
using ecmascript::kungfu::Environment;
using ecmascript::kungfu::LoopPeeling;
using ecmascript::kungfu::EarlyElimination;
using ecmascript::kungfu::CombinedPassVisitor;
using ecmascript::kungfu::TypedBinOp;
using ecmascript::kungfu::PGOTypeRef;
using ecmascript::kungfu::PGOSampleType;
using ecmascript::kungfu::GraphLinearizer;
using ecmascript::kungfu::InductionVariableRangeAnalysis;
using ecmascript::kungfu::ParamType;
using ecmascript::kungfu::RangeInfo;
using ecmascript::kungfu::RangeAnalysis;
using ecmascript::kungfu::TypeInfo;

#ifdef ENABLE_FLOAT_ARRAY_VECTORIZATION
namespace {
GateRef BuildTypedCompare(CircuitBuilder &builder, GateRef left, GateRef right, TypedBinOp op)
{
    switch (op) {
        case TypedBinOp::TYPED_LESS:
            return builder.TypedBinaryOp<TypedBinOp::TYPED_LESS>(left, right, ParamType::IntType());
        case TypedBinOp::TYPED_LESSEQ:
            return builder.TypedBinaryOp<TypedBinOp::TYPED_LESSEQ>(left, right, ParamType::IntType());
        case TypedBinOp::TYPED_GREATER:
            return builder.TypedBinaryOp<TypedBinOp::TYPED_GREATER>(left, right, ParamType::IntType());
        case TypedBinOp::TYPED_GREATEREQ:
            return builder.TypedBinaryOp<TypedBinOp::TYPED_GREATEREQ>(left, right, ParamType::IntType());
        default:
            UNREACHABLE();
    }
}

GateRef BuildTypedUpdate(CircuitBuilder &builder, GateRef index, GateRef step, TypedBinOp op,
                         ParamType type, bool reverseOperands)
{
    switch (op) {
        case TypedBinOp::TYPED_ADD:
            return builder.TypedBinaryOp<TypedBinOp::TYPED_ADD>(index, step, type);
        case TypedBinOp::TYPED_SUB:
            return reverseOperands ? builder.TypedBinaryOp<TypedBinOp::TYPED_SUB>(step, index, type)
                                   : builder.TypedBinaryOp<TypedBinOp::TYPED_SUB>(index, step, type);
        case TypedBinOp::TYPED_MUL:
            return builder.TypedBinaryOp<TypedBinOp::TYPED_MUL>(index, step, type);
        default:
            UNREACHABLE();
    }
}

GateRef BuildTypedIntLoop(CircuitBuilder &builder, GateAccessor &acc, Environment &env, GateRef start,
                          GateRef limit, GateRef step, TypedBinOp cmpOp, TypedBinOp updateOp,
                          ParamType updateType = ParamType::IntType(), bool reverseUpdateOperands = false)
{
    DEFVALUE(index, (&builder), VariableType::INT32(), start);
    Label loopHead(&env);
    Label loopBody(&env);
    Label loopExit(&env);
    builder.Jump(&loopHead);
    builder.LoopBegin(&loopHead);
    GateRef selector = *index;
    GateRef cmp = BuildTypedCompare(builder, selector, limit, cmpOp);
    acc.SetMachineType(cmp, MachineType::I1);
    builder.Branch(cmp, &loopBody, &loopExit);
    builder.Bind(&loopBody);
    GateRef next = BuildTypedUpdate(builder, *index, step, updateOp, updateType, reverseUpdateOperands);
    acc.SetMachineType(next, MachineType::I32);
    index = next;
    builder.LoopEnd(&loopHead);
    builder.Bind(&loopExit);
    builder.LoopExit({&index});
    builder.Return(builder.ConvertInt32ToTaggedInt(*index));
    return selector;
}

GateRef BuildCountedIntLoop(CircuitBuilder &builder, GateAccessor &acc, Environment &env, int32_t start,
                            GateRef limit, int32_t stride, TypedBinOp cmpOp)
{
    GateRef step = builder.Int32(stride >= 0 ? stride : -stride);
    TypedBinOp updateOp = stride >= 0 ? TypedBinOp::TYPED_ADD : TypedBinOp::TYPED_SUB;
    return BuildTypedIntLoop(builder, acc, env, builder.Int32(start), limit, step, cmpOp, updateOp);
}

void PeelTypedLoop(Circuit &circuit, GateAccessor &acc, ecmascript::Chunk &chunk, GateRef selector,
                   const char *name)
{
    LoopAnalysis loopAnalysis(nullptr, &circuit, &chunk);
    ecmascript::kungfu::LoopInfo loopInfo(&chunk, acc.GetState(selector));
    loopAnalysis.CollectLoopBody(&loopInfo);
    LoopPeeling(nullptr, &circuit, false, name, &chunk, &loopInfo).Peel();
}

void RunRangeAnalysis(Circuit &circuit, ecmascript::Chunk &chunk, const char *name,
                      ChunkVector<TypeInfo> &typeInfos, ChunkVector<RangeInfo> &rangeInfos)
{
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    CombinedPassVisitor visitor(&circuit, false, name, &chunk);
    RangeAnalysis analysis(&circuit, &visitor, &chunk, typeInfos, rangeInfos);
    visitor.AddPass(&analysis);
    visitor.VisitGraph();
}
}  // namespace
#endif
HWTEST_F_L0(LoopOptimizationTest, LoopInt32TypedArraySumOptimizationTest)
{
    // construct a circuit
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    // after number speculative runner
    builder.SetEnvironment(&env);
    auto array = builder.Arguments(1);

    DEFVALUE(index, (&builder), VariableType::INT32(), builder.Int32(0));
    DEFVALUE(sum, (&builder), VariableType::INT32(), builder.Int32(0));

    Label loopHead(&env);
    Label loopBody(&env);
    Label loopExit(&env);
    builder.Jump(&loopHead);
    builder.LoopBegin(&loopHead);
    auto loopBegin = builder.GetState();
    EXPECT_TRUE(acc.IsLoopHead(loopBegin));
    auto loadLength = builder.LoadTypedArrayLength(array, ParamType::AnyType());
    acc.SetMachineType(loadLength, MachineType::I32);
    acc.SetGateType(loadLength, GateType::NJSValue());
    auto cmp = builder.TypedBinaryOp<TypedBinOp::TYPED_ADD>(*index, loadLength, ParamType::IntType());
    acc.SetMachineType(cmp, MachineType::I1);
    builder.Branch(cmp, &loopBody, &loopExit);
    builder.Bind(&loopBody);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::INT32ARRAY_LOAD_ELEMENT>(array, *index);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto sumAdd = builder.TypedBinaryOp<TypedBinOp::TYPED_ADD>(*sum, loadElement, ParamType::IntType());
    acc.SetMachineType(sumAdd, MachineType::I32);
    sum = sumAdd;
    auto indexInc = builder.TypedBinaryOp<TypedBinOp::TYPED_ADD>(*index, builder.Int32(1), ParamType::IntType());
    acc.SetMachineType(indexInc, MachineType::I32);
    index = indexInc;
    builder.LoopEnd(&loopHead);
    builder.Bind(&loopExit);
    builder.LoopExit({&sum});
    auto convert = builder.ConvertInt32ToTaggedInt(*sum);
    builder.Return(convert);
    LoopAnalysis analysis(nullptr, &circuit, &chunk);
    ecmascript::kungfu::LoopInfo beforeOpt(&chunk, loopBegin);
    ecmascript::kungfu::LoopInfo afterOpt(&chunk, loopBegin);
    analysis.CollectLoopBody(&beforeOpt);
    bool foundLengthBeforeOpt = false;
    for (auto gate : beforeOpt.loopBodys) {
        if (acc.GetOpCode(gate) == OpCode::LOAD_TYPED_ARRAY_LENGTH) {
            foundLengthBeforeOpt = true;
        }
    }
    EXPECT_TRUE(foundLengthBeforeOpt);
    analysis.PrintLoop(&beforeOpt);
    LoopPeeling(nullptr, &circuit, false, "LoopInt32TypedArraySumOptimizationTest", &chunk, &beforeOpt).Peel();
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "LoopInt32TypedArraySumOptimizationTest", &chunk);
    EarlyElimination earlyElimination(&circuit, &visitor, &chunk, true, true);
    visitor.AddPass(&earlyElimination);
    visitor.VisitGraph();
    analysis.CollectLoopBody(&afterOpt);
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_TRUE(beforeOpt.loopBodys.size() > afterOpt.loopBodys.size());
    bool foundLengthAfterOpt = false;
    for (auto gate : afterOpt.loopBodys) {
        if (acc.GetOpCode(gate) == OpCode::LOAD_TYPED_ARRAY_LENGTH) {
            foundLengthAfterOpt = true;
        }
    }
    EXPECT_FALSE(foundLengthAfterOpt);
}

HWTEST_F_L0(LoopOptimizationTest, LoopNumberCalculationOptimizationTest)
{
    // construct a circuit
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    // after slowpath lowering
    builder.SetEnvironment(&env);
    auto arg = builder.Arguments(1);
    acc.SetMachineType(arg, MachineType::I32);
    DEFVALUE(index, (&builder), VariableType::INT32(), builder.Int32(0));
    DEFVALUE(sum, (&builder), VariableType::INT32(), builder.Int32(0));

    Label loopHead(&env);
    Label loopBody(&env);
    Label loopExit(&env);
    builder.Jump(&loopHead);
    builder.LoopBegin(&loopHead);
    auto loopBegin = builder.GetState();
    auto loopEntry = acc.GetState(loopBegin);
    auto invariant = builder.Int32Mul(arg, builder.Int32(5));
    builder.Branch(builder.Int32LessThan(*index, invariant), &loopBody, &loopExit);
    builder.Bind(&loopBody);
    auto variant = builder.Int32Add(*sum, builder.Int32(2));
    sum = variant;
    index = builder.Int32Add(*index, builder.Int32(1));
    builder.LoopEnd(&loopHead);
    builder.Bind(&loopExit);
    builder.Return(builder.ConvertInt32ToTaggedInt(*sum));
    EXPECT_TRUE(Verifier::Run(&circuit));
    std::vector<std::vector<GateRef>> cfg;
    auto linearizer = GraphLinearizer(&circuit, false, "LoopNumberCalculationOptimizationTest", &chunk, false, false);
    linearizer.Run(cfg);
    EXPECT_EQ(acc.GetOpCode(linearizer.GetStateOfSchedulableGate(invariant)), OpCode::IF_BRANCH);
    EXPECT_EQ(acc.GetOpCode(linearizer.GetStateOfSchedulableGate(variant)), OpCode::LOOP_BACK);
    std::vector<std::vector<GateRef>> cfg2;
    auto linearizer2 = GraphLinearizer(&circuit, false, "LoopNumberCalculationOptimizationTest", &chunk, false, true);
    linearizer2.Run(cfg2);
    EXPECT_EQ(linearizer2.GetStateOfSchedulableGate(invariant), loopEntry);
    EXPECT_EQ(acc.GetOpCode(linearizer2.GetStateOfSchedulableGate(variant)), OpCode::LOOP_BACK);
}

#ifdef ENABLE_FLOAT_ARRAY_VECTORIZATION
HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangePositiveStrideTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildCountedIntLoop(builder, acc, env, 0, builder.Int32(0), 1, TypedBinOp::TYPED_LESSEQ);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangePositiveStrideTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_EQ(acc.GetOpCode(selector), OpCode::VALUE_SELECTOR);
    auto range = rangeInfos[acc.GetId(selector)];
    EXPECT_EQ(range.GetMin(), 0);
    EXPECT_EQ(range.GetMax(), 1);
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeNegativeStrideTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildCountedIntLoop(builder, acc, env, 1, builder.Int32(0), -1, TypedBinOp::TYPED_GREATER);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeNegativeStrideTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    auto range = rangeInfos[acc.GetId(selector)];
    EXPECT_EQ(range.GetMin(), 0);
    EXPECT_EQ(range.GetMax(), 1);
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeAfterPeelingSingletonStartTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildCountedIntLoop(builder, acc, env, 0, builder.Int32(2), 1,
                                           TypedBinOp::TYPED_LESSEQ);
    PeelTypedLoop(circuit, acc, chunk, selector, "InductionVariableRangeAfterPeelingSingletonStartTest");
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_NE(acc.GetOpCode(acc.GetValueIn(selector, 0)), OpCode::CONSTANT);

    ChunkVector<TypeInfo> typeInfos(&chunk);
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    RunRangeAnalysis(circuit, chunk, "InductionVariableRangeAfterPeelingSingletonStartTest",
                     typeInfos, rangeInfos);
    auto peeledStartRange = rangeInfos[acc.GetId(acc.GetValueIn(selector, 0))];
    EXPECT_EQ(peeledStartRange.GetMin(), 1);
    EXPECT_EQ(peeledStartRange.GetMax(), 1);

    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeAfterPeelingSingletonStartTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    auto range = rangeInfos[acc.GetId(selector)];
    RangeInfo expected(1, 3);
    EXPECT_EQ(range.GetMin(), expected.GetMin());
    EXPECT_EQ(range.GetMax(), expected.GetMax());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeAfterPeelingRangedStartTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef argument = builder.Arguments(1);
    acc.SetMachineType(argument, MachineType::I32);
    GateRef rangedStart = builder.RangeGuard(argument, 0, 1);
    acc.SetMachineType(rangedStart, MachineType::I32);
    GateRef selector = BuildTypedIntLoop(builder, acc, env, rangedStart, builder.Int32(5000), builder.Int32(1),
                                         TypedBinOp::TYPED_LESSEQ, TypedBinOp::TYPED_ADD);
    PeelTypedLoop(circuit, acc, chunk, selector, "InductionVariableRangeAfterPeelingRangedStartTest");
    EXPECT_TRUE(Verifier::Run(&circuit));

    ChunkVector<TypeInfo> typeInfos(&chunk);
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    RunRangeAnalysis(circuit, chunk, "InductionVariableRangeAfterPeelingRangedStartTest", typeInfos, rangeInfos);
    auto peeledStartRange = rangeInfos[acc.GetId(acc.GetValueIn(selector, 0))];
    RangeInfo expectedPeeledStart(1, 2);
    EXPECT_EQ(peeledStartRange.GetMin(), expectedPeeledStart.GetMin());
    EXPECT_EQ(peeledStartRange.GetMax(), expectedPeeledStart.GetMax());
    RangeInfo before = rangeInfos[acc.GetId(selector)];

    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeAfterPeelingRangedStartTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    auto range = rangeInfos[acc.GetId(selector)];
    RangeInfo expected(expectedPeeledStart.GetMin(), 5001);
    EXPECT_EQ(range.GetMin(), expected.GetMin());
    EXPECT_EQ(range.GetMax(), expected.GetMax());
    EXPECT_NE(range, before);
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeAfterPeelingNegativeRangedStartTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef argument = builder.Arguments(1);
    acc.SetMachineType(argument, MachineType::I32);
    GateRef rangedStart = builder.RangeGuard(argument, 1, RangeInfo::TYPED_ARRAY_ONHEAP_MAX - 1);
    acc.SetMachineType(rangedStart, MachineType::I32);
    GateRef selector = BuildTypedIntLoop(builder, acc, env, rangedStart, builder.Int32(0), builder.Int32(1),
                                         TypedBinOp::TYPED_GREATER, TypedBinOp::TYPED_SUB);
    PeelTypedLoop(circuit, acc, chunk, selector, "InductionVariableRangeAfterPeelingNegativeRangedStartTest");
    EXPECT_TRUE(Verifier::Run(&circuit));

    ChunkVector<TypeInfo> typeInfos(&chunk);
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    RunRangeAnalysis(circuit, chunk, "InductionVariableRangeAfterPeelingNegativeRangedStartTest",
                     typeInfos, rangeInfos);
    auto peeledStartRange = rangeInfos[acc.GetId(acc.GetValueIn(selector, 0))];
    RangeInfo expectedPeeledStart(0, RangeInfo::TYPED_ARRAY_ONHEAP_MAX - 2);
    EXPECT_EQ(peeledStartRange.GetMin(), expectedPeeledStart.GetMin());
    EXPECT_EQ(peeledStartRange.GetMax(), expectedPeeledStart.GetMax());

    InductionVariableRangeAnalysis analysis(&circuit,
                                            "InductionVariableRangeAfterPeelingNegativeRangedStartTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    auto range = rangeInfos[acc.GetId(selector)];
    RangeInfo expected(0, expectedPeeledStart.GetMax());
    EXPECT_EQ(range.GetMin(), expected.GetMin());
    EXPECT_EQ(range.GetMax(), expected.GetMax());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsRangedStartWithWideStrideTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef argument = builder.Arguments(1);
    acc.SetMachineType(argument, MachineType::I32);
    GateRef rangedStart = builder.RangeGuard(argument, 0, 1);
    acc.SetMachineType(rangedStart, MachineType::I32);
    GateRef selector = BuildTypedIntLoop(builder, acc, env, rangedStart, builder.Int32(6), builder.Int32(2),
                                         TypedBinOp::TYPED_LESSEQ, TypedBinOp::TYPED_ADD);
    PeelTypedLoop(circuit, acc, chunk, selector, "InductionVariableRangeRejectsRangedStartWithWideStrideTest");
    EXPECT_TRUE(Verifier::Run(&circuit));

    ChunkVector<TypeInfo> typeInfos(&chunk);
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    RunRangeAnalysis(circuit, chunk, "InductionVariableRangeRejectsRangedStartWithWideStrideTest",
                     typeInfos, rangeInfos);
    RangeInfo before = rangeInfos[acc.GetId(selector)];

    InductionVariableRangeAnalysis analysis(&circuit,
                                            "InductionVariableRangeRejectsRangedStartWithWideStrideTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_EQ(rangeInfos[acc.GetId(selector)], before);
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeMultipleIterationsBucketedTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildCountedIntLoop(builder, acc, env, 0, builder.Int32(2), 1, TypedBinOp::TYPED_LESSEQ);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeMultipleIterationsBucketedTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    auto range = rangeInfos[acc.GetId(selector)];
    RangeInfo expected(0, 3);
    EXPECT_EQ(range.GetMin(), expected.GetMin());
    EXPECT_EQ(range.GetMax(), expected.GetMax());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeGreaterEqualBoundaryTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildCountedIntLoop(builder, acc, env, 1, builder.Int32(1), -1, TypedBinOp::TYPED_GREATEREQ);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeGreaterEqualBoundaryTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    auto range = rangeInfos[acc.GetId(selector)];
    EXPECT_EQ(range.GetMin(), 0);
    EXPECT_EQ(range.GetMax(), 1);
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeZeroIterationTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildCountedIntLoop(builder, acc, env, 1, builder.Int32(1), 1, TypedBinOp::TYPED_LESS);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeZeroIterationTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    auto range = rangeInfos[acc.GetId(selector)];
    EXPECT_EQ(range.GetMin(), 1);
    EXPECT_EQ(range.GetMax(), 1);
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsZeroStrideTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildCountedIntLoop(builder, acc, env, 0, builder.Int32(1), 0, TypedBinOp::TYPED_LESS);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeRejectsZeroStrideTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_TRUE(rangeInfos[acc.GetId(selector)].IsNone());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsNonConstantStartTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto start = builder.Arguments(1);
    acc.SetMachineType(start, MachineType::I32);
    GateRef selector = BuildTypedIntLoop(builder, acc, env, start, builder.Int32(3), builder.Int32(1),
                                         TypedBinOp::TYPED_LESS, TypedBinOp::TYPED_ADD);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeRejectsNonConstantStartTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_TRUE(rangeInfos[acc.GetId(selector)].IsNone());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsNonConstantLimitTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto limit = builder.Arguments(1);
    acc.SetMachineType(limit, MachineType::I32);
    GateRef selector = BuildCountedIntLoop(builder, acc, env, 0, limit, 1, TypedBinOp::TYPED_LESS);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeRejectsNonConstantLimitTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_TRUE(rangeInfos[acc.GetId(selector)].IsNone());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsNonConstantStrideTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto stride = builder.Arguments(1);
    acc.SetMachineType(stride, MachineType::I32);
    constexpr int32_t loopLimit = 3;
    GateRef selector = BuildTypedIntLoop(builder, acc, env, builder.Int32(0), builder.Int32(loopLimit), stride,
                                         TypedBinOp::TYPED_LESS, TypedBinOp::TYPED_ADD);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeRejectsNonConstantStrideTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_TRUE(rangeInfos[acc.GetId(selector)].IsNone());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsNonIntUpdateTypeTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildTypedIntLoop(builder, acc, env, builder.Int32(0), builder.Int32(3), builder.Int32(1),
                                         TypedBinOp::TYPED_LESS, TypedBinOp::TYPED_ADD, ParamType::DoubleType());

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeRejectsNonIntUpdateTypeTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_TRUE(rangeInfos[acc.GetId(selector)].IsNone());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsMulUpdateTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildTypedIntLoop(builder, acc, env, builder.Int32(1), builder.Int32(8), builder.Int32(2),
                                         TypedBinOp::TYPED_LESS, TypedBinOp::TYPED_MUL);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeRejectsMulUpdateTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_TRUE(rangeInfos[acc.GetId(selector)].IsNone());
}

HWTEST_F_L0(LoopOptimizationTest, InductionVariableRangeRejectsReversedSubtractionTest)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    GateRef selector = BuildTypedIntLoop(builder, acc, env, builder.Int32(0), builder.Int32(3), builder.Int32(1),
                                         TypedBinOp::TYPED_LESS, TypedBinOp::TYPED_SUB,
                                         ParamType::IntType(), true);

    EXPECT_TRUE(Verifier::Run(&circuit));
    ChunkVector<RangeInfo> rangeInfos(&chunk);
    rangeInfos.resize(circuit.GetMaxGateId() + 1, RangeInfo::NONE());
    ChunkVector<TypeInfo> typeInfos(&chunk);
    InductionVariableRangeAnalysis analysis(&circuit, "InductionVariableRangeRejectsReversedSubtractionTest", &chunk,
                                            rangeInfos, typeInfos);
    analysis.Run();

    EXPECT_TRUE(rangeInfos[acc.GetId(selector)].IsNone());
}
#endif

HWTEST_F_L0(LoopOptimizationTest, LoopLoadConstOptimizationTest)
{
    // construct a circuit
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    // after slowpath lowering
    builder.SetEnvironment(&env);
    auto arg1 = builder.Arguments(1);
    acc.SetGateType(arg1, GateType::TaggedPointer());
    auto arg2 = builder.Arguments(2);
    acc.SetMachineType(arg2, MachineType::ARCH);
    auto bits = ecmascript::kungfu::LoadStoreAccessor::ToValue(ecmascript::kungfu::MemoryAttribute::Default());
    GateRef invariant = circuit.NewGate(circuit.LoadWithoutBarrier(bits), MachineType::I32,
        { circuit.GetDependRoot(), arg2 }, GateType::NJSValue());

    DEFVALUE(index, (&builder), VariableType::INT32(), builder.Int32(0));
    DEFVALUE(sum, (&builder), VariableType::INT32(), builder.Int32(0));

    Label loopHead(&env);
    Label loopBody(&env);
    Label loopExit(&env);
    builder.Jump(&loopHead);
    builder.LoopBegin(&loopHead);
    auto loopBegin = builder.GetState();
    auto loopEntry = acc.GetState(loopBegin);

    builder.Branch(builder.Int32LessThan(*index, invariant), &loopBody, &loopExit);
    builder.Bind(&loopBody);
    auto variant = builder.LoadWithoutBarrier(VariableType::INT32(), arg1, builder.PtrAdd(arg2, *index));
    sum = builder.Int32Add(*sum, variant);
    index = builder.Int32Add(*index, builder.Int32(1));
    builder.LoopEnd(&loopHead);
    builder.Bind(&loopExit);
    builder.Return(builder.ConvertInt32ToTaggedInt(*sum));
    EXPECT_TRUE(Verifier::Run(&circuit));
    std::vector<std::vector<GateRef>> cfg;
    auto linearizer = GraphLinearizer(&circuit, false, "LoopNumberCalculationOptimizationTest", &chunk, false, false);
    linearizer.Run(cfg);
    EXPECT_EQ(acc.GetOpCode(linearizer.GetStateOfSchedulableGate(invariant)), OpCode::IF_BRANCH);
    EXPECT_EQ(acc.GetOpCode(linearizer.GetStateOfSchedulableGate(variant)), OpCode::LOOP_BACK);
    std::vector<std::vector<GateRef>> cfg2;
    auto linearizer2 = GraphLinearizer(&circuit, false, "LoopNumberCalculationOptimizationTest", &chunk, false, true);
    linearizer2.Run(cfg2);
    EXPECT_EQ(linearizer2.GetStateOfSchedulableGate(invariant), loopEntry);
    EXPECT_EQ(acc.GetOpCode(linearizer2.GetStateOfSchedulableGate(variant)), OpCode::LOOP_BACK);
}
} // namespace panda::test
