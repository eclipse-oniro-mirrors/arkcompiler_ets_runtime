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
#include <unordered_set>

#include "ecmascript/byte_array.h"
#include "ecmascript/js_arraybuffer.h"
#include "ecmascript/js_native_pointer.h"
#include "ecmascript/js_typed_array.h"
#include "ecmascript/compiler/aot_compilation_env.h"
#include "ecmascript/compiler/dead_code_elimination.h"
#include "ecmascript/compiler/early_elimination.h"
#include "ecmascript/compiler/gate_accessor.h"
#include "ecmascript/compiler/graph_linearizer.h"
#include "ecmascript/compiler/mcr_lowering.h"
#include "ecmascript/compiler/post_schedule.h"
#include "ecmascript/compiler/type.h"
#include "ecmascript/compiler/verifier.h"
#include "ecmascript/compiler/typed_bytecode_lowering.h"
#include "ecmascript/compiler/typed_hcr_lowering.h"
#include "ecmascript/mem/chunk.h"
#include "ecmascript/mem/native_area_allocator.h"
#include "ecmascript/tests/test_helper.h"
#include "gtest/gtest-death-test.h"
#include "gtest/gtest.h"

namespace panda::test {
class TypedArrayLoweringTests : public testing::Test {
};
using ecmascript::ByteArray;
using ecmascript::JSArrayBuffer;
using ecmascript::JSNativePointer;
using ecmascript::JSTypedArray;
using ecmascript::kungfu::Circuit;
using ecmascript::kungfu::GateAccessor;
using ecmascript::kungfu::GateRef;
using ecmascript::kungfu::OpCode;
using ecmascript::kungfu::GateType;
using ecmascript::kungfu::MachineType;
using ecmascript::kungfu::CircuitBuilder;
using ecmascript::kungfu::Verifier;
using ecmascript::kungfu::Environment;
using ecmascript::kungfu::CombinedPassVisitor;
using ecmascript::kungfu::TypedHCRLowering;
using ecmascript::kungfu::GateId;
using ecmascript::OnHeapMode;
using ecmascript::kungfu::ParamType;
using ecmascript::kungfu::CompilationConfig;

#ifdef ENABLE_FLOAT_ARRAY_VECTORIZATION
namespace {
constexpr size_t PTR_ADD_INPUT_COUNT = 2;
constexpr int32_t TYPED_ARRAY_TEST_INDEX = 1;
constexpr size_t LOAD_ARRAY32_ARG_INDEX = 1;
constexpr size_t LOAD_ARRAY64_ARG_INDEX = 2;
constexpr size_t STORE_ARRAY32_ARG_INDEX = 3;
constexpr size_t STORE_ARRAY64_ARG_INDEX = 4;
constexpr size_t MIXED_FLOAT_ON_HEAP_PAIR_COUNT = 12U;
constexpr size_t MIXED_FLOAT_NOT_ON_HEAP_PAIR_COUNT = 48U;

struct MixedFloatLoadStoreGraph {
    GateRef loadArray32;
    GateRef loadArray64;
    GateRef storeArray32;
    GateRef storeArray64;
    GateRef loadElement32;
    GateRef loadElement64;
    GateRef storeElement32;
    GateRef storeElement64;
    GateRef ret;
};

struct MixedFloatOnHeapAliasInfo {
    GateRef loadByteArray32;
    GateRef loadByteArray64;
    GateRef storeByteArray32;
    GateRef storeByteArray64;
    GateRef store32;
    GateRef store64;
};

struct MixedFloatNotOnHeapAliasInfo {
    GateRef loadArrayBuffer32;
    GateRef loadData32;
    GateRef loadBlock32;
    GateRef loadByteOffset32;
    GateRef loadArrayBuffer64;
    GateRef loadData64;
    GateRef loadBlock64;
    GateRef loadByteOffset64;
    GateRef storeArrayBuffer32;
    GateRef storeData32;
    GateRef storeBlock32;
    GateRef storeByteOffset32;
    GateRef storeArrayBuffer64;
    GateRef storeData64;
    GateRef storeBlock64;
    GateRef storeByteOffset64;
    GateRef store32;
    GateRef store64;
};

std::unordered_set<GateId> ToGateIdSet(const std::vector<GateId> &gateIds)
{
    return std::unordered_set<GateId>(gateIds.begin(), gateIds.end());
}

std::unordered_set<GateId> MakeGateIdSet(std::initializer_list<GateId> gateIds)
{
    return std::unordered_set<GateId>(gateIds.begin(), gateIds.end());
}

std::unordered_set<GateId> MakeGateIdSetFromGates(GateAccessor &acc, std::initializer_list<GateRef> gates)
{
    std::unordered_set<GateId> gateIds;
    for (auto gate : gates) {
        gateIds.insert(acc.GetId(gate));
    }
    return gateIds;
}

void SetGateTypeToAny(GateAccessor &acc, std::initializer_list<GateRef> gates)
{
    for (auto gate : gates) {
        acc.SetGateType(gate, GateType::AnyType());
    }
}

bool IsConstValue(GateAccessor &acc, GateRef gate, size_t expected)
{
    return acc.IsConstant(gate) && acc.GetConstantValue(gate) == expected;
}

bool IsPtrAddWithBaseAndOffset(GateAccessor &acc, GateRef gate, GateRef base, size_t offset)
{
    return acc.GetOpCode(gate) == OpCode::ADD &&
           acc.GetMachineType(gate) == MachineType::ARCH &&
           acc.GetNumValueIn(gate) == PTR_ADD_INPUT_COUNT &&
           acc.GetValueIn(gate, 0) == base &&
           IsConstValue(acc, acc.GetValueIn(gate, 1), offset);
}

GateRef FindUniqueLoadConstOffset(GateAccessor &acc, GateRef base, size_t offset)
{
    std::vector<GateRef> gates;
    acc.GetAllGates(gates);
    GateRef found = Circuit::NullGate();
    for (auto gate : gates) {
        if (acc.GetOpCode(gate) != OpCode::LOAD_CONST_OFFSET) {
            continue;
        }
        if (acc.GetOffset(gate) != offset || acc.GetValueIn(gate, 0) != base) {
            continue;
        }
        EXPECT_EQ(found, Circuit::NullGate());
        found = gate;
    }
    EXPECT_NE(found, Circuit::NullGate());
    return found;
}

GateRef FindUniqueLoadByBaseAndOffset(GateAccessor &acc, OpCode op, GateRef base, size_t offset)
{
    std::vector<GateRef> gates;
    acc.GetAllGates(gates);
    GateRef found = Circuit::NullGate();
    for (auto gate : gates) {
        if (acc.GetOpCode(gate) != op) {
            continue;
        }
        size_t numValueIn = acc.GetNumValueIn(gate);
        if (numValueIn == 0) {
            continue;
        }
        GateRef addr = acc.GetValueIn(gate, numValueIn - 1);
        if (!IsPtrAddWithBaseAndOffset(acc, addr, base, offset)) {
            continue;
        }
        EXPECT_EQ(found, Circuit::NullGate());
        found = gate;
    }
    EXPECT_NE(found, Circuit::NullGate());
    return found;
}

GateRef FindUniqueOnHeapStoreByByteArray(GateAccessor &acc, GateRef byteArray)
{
    std::vector<GateRef> gates;
    acc.GetAllGates(gates);
    GateRef found = Circuit::NullGate();
    for (auto gate : gates) {
        if (acc.GetOpCode(gate) != OpCode::STORE_MEMORY) {
            continue;
        }
        GateRef receiver = acc.GetValueIn(gate, 0);
        if (!IsPtrAddWithBaseAndOffset(acc, receiver, byteArray, ByteArray::DATA_OFFSET)) {
            continue;
        }
        EXPECT_EQ(found, Circuit::NullGate());
        found = gate;
    }
    EXPECT_NE(found, Circuit::NullGate());
    return found;
}

GateRef FindUniqueStoreByReceiver(GateAccessor &acc, GateRef receiver)
{
    std::vector<GateRef> gates;
    acc.GetAllGates(gates);
    GateRef found = Circuit::NullGate();
    for (auto gate : gates) {
        if (acc.GetOpCode(gate) != OpCode::STORE_MEMORY || acc.GetValueIn(gate, 0) != receiver) {
            continue;
        }
        EXPECT_EQ(found, Circuit::NullGate());
        found = gate;
    }
    EXPECT_NE(found, Circuit::NullGate());
    return found;
}

MixedFloatLoadStoreGraph BuildMixedFloatLoadStoreGraph(
    CircuitBuilder &builder, GateAccessor &acc, OnHeapMode onHeapMode)
{
    MixedFloatLoadStoreGraph graph {};
    graph.loadArray32 = builder.Arguments(LOAD_ARRAY32_ARG_INDEX);
    graph.loadArray64 = builder.Arguments(LOAD_ARRAY64_ARG_INDEX);
    graph.storeArray32 = builder.Arguments(STORE_ARRAY32_ARG_INDEX);
    graph.storeArray64 = builder.Arguments(STORE_ARRAY64_ARG_INDEX);
    SetGateTypeToAny(acc, {graph.loadArray32, graph.loadArray64, graph.storeArray32, graph.storeArray64});
    auto index = builder.Int32(TYPED_ARRAY_TEST_INDEX);
    graph.loadElement32 = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT32ARRAY_LOAD_ELEMENT>(
        graph.loadArray32, index, onHeapMode);
    graph.loadElement64 = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT64ARRAY_LOAD_ELEMENT>(
        graph.loadArray64, index, onHeapMode);
    acc.SetMachineType(graph.loadElement32, MachineType::F64);
    acc.SetGateType(graph.loadElement32, GateType::NJSValue());
    acc.SetMachineType(graph.loadElement64, MachineType::F64);
    acc.SetGateType(graph.loadElement64, GateType::NJSValue());
    graph.storeElement32 = builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT32ARRAY_STORE_ELEMENT>(
        graph.storeArray32, index, graph.loadElement32, onHeapMode);
    graph.storeElement64 = builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT64ARRAY_STORE_ELEMENT>(
        graph.storeArray64, index, graph.loadElement64, onHeapMode);
    graph.ret = builder.Return(builder.Undefined());
    return graph;
}

size_t RunTypedArrayLowering(Circuit &circuit, ecmascript::Chunk &chunk, const char *name)
{
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    CombinedPassVisitor visitor(&circuit, false, name, &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    circuit.CommitNoAliasLoadPairs();
    auto pairCount = circuit.GetAllNoAliasGatePairs().size();
    circuit.CommitNoAliasLoadPairs();
    return pairCount;
}

void ExpectMixedFloatLoweringCommon(Circuit &circuit, GateAccessor &acc, const MixedFloatLoadStoreGraph &graph,
                                    size_t pairCount, size_t expectedPairCount)
{
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(graph.loadElement32), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(graph.loadElement64), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(graph.storeElement32), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(graph.storeElement64), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(acc.GetDep(graph.ret)), OpCode::STORE_MEMORY);
    EXPECT_EQ(pairCount, expectedPairCount);
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), pairCount);
}

MixedFloatOnHeapAliasInfo CollectMixedFloatOnHeapAliasInfo(
    GateAccessor &acc, const MixedFloatLoadStoreGraph &graph)
{
    MixedFloatOnHeapAliasInfo info {};
    info.loadByteArray32 = FindUniqueLoadConstOffset(
        acc, graph.loadArray32, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.loadByteArray64 = FindUniqueLoadConstOffset(
        acc, graph.loadArray64, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.storeByteArray32 = FindUniqueLoadConstOffset(
        acc, graph.storeArray32, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.storeByteArray64 = FindUniqueLoadConstOffset(
        acc, graph.storeArray64, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.store32 = FindUniqueOnHeapStoreByByteArray(acc, info.storeByteArray32);
    info.store64 = FindUniqueOnHeapStoreByByteArray(acc, info.storeByteArray64);
    return info;
}

void ExpectMixedFloatOnHeapNoAliasCollections(
    Circuit &circuit, GateAccessor &acc, const MixedFloatOnHeapAliasInfo &info)
{
    auto storeKeys = ToGateIdSet(circuit.GetAllNoAliasStoreKeys());
    auto loadPartners = MakeGateIdSetFromGates(acc, {info.store32, info.store64});
    EXPECT_EQ(storeKeys, loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.store32))),
              MakeGateIdSetFromGates(acc, {info.storeByteArray32, info.loadByteArray32, info.loadByteArray64}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.store64))),
              MakeGateIdSetFromGates(acc, {info.storeByteArray64, info.loadByteArray32, info.loadByteArray64}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadByteArray32))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadByteArray64))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeByteArray32))),
              MakeGateIdSetFromGates(acc, {info.store32}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeByteArray64))),
              MakeGateIdSetFromGates(acc, {info.store64}));
}

MixedFloatNotOnHeapAliasInfo CollectMixedFloatNotOnHeapAliasInfo(
    GateAccessor &acc, const MixedFloatLoadStoreGraph &graph)
{
    MixedFloatNotOnHeapAliasInfo info {};
    info.loadArrayBuffer32 = FindUniqueLoadConstOffset(
        acc, graph.loadArray32, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.loadData32 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.loadArrayBuffer32, JSArrayBuffer::DATA_OFFSET);
    info.loadBlock32 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.loadData32, JSNativePointer::POINTER_OFFSET);
    info.loadByteOffset32 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD_WITHOUT_BARRIER, graph.loadArray32, JSTypedArray::BYTE_OFFSET_OFFSET);
    info.loadArrayBuffer64 = FindUniqueLoadConstOffset(
        acc, graph.loadArray64, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.loadData64 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.loadArrayBuffer64, JSArrayBuffer::DATA_OFFSET);
    info.loadBlock64 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.loadData64, JSNativePointer::POINTER_OFFSET);
    info.loadByteOffset64 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD_WITHOUT_BARRIER, graph.loadArray64, JSTypedArray::BYTE_OFFSET_OFFSET);
    info.storeArrayBuffer32 = FindUniqueLoadConstOffset(
        acc, graph.storeArray32, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.storeData32 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.storeArrayBuffer32, JSArrayBuffer::DATA_OFFSET);
    info.storeBlock32 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.storeData32, JSNativePointer::POINTER_OFFSET);
    info.storeByteOffset32 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD_WITHOUT_BARRIER, graph.storeArray32, JSTypedArray::BYTE_OFFSET_OFFSET);
    info.storeArrayBuffer64 = FindUniqueLoadConstOffset(
        acc, graph.storeArray64, JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET);
    info.storeData64 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.storeArrayBuffer64, JSArrayBuffer::DATA_OFFSET);
    info.storeBlock64 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD, info.storeData64, JSNativePointer::POINTER_OFFSET);
    info.storeByteOffset64 = FindUniqueLoadByBaseAndOffset(
        acc, OpCode::LOAD_WITHOUT_BARRIER, graph.storeArray64, JSTypedArray::BYTE_OFFSET_OFFSET);
    info.store32 = FindUniqueStoreByReceiver(acc, info.storeBlock32);
    info.store64 = FindUniqueStoreByReceiver(acc, info.storeBlock64);
    return info;
}

void ExpectMixedFloatNotOnHeapNoAliasCollections(Circuit &circuit, GateAccessor &acc,
                                                 const MixedFloatNotOnHeapAliasInfo &info)
{
    auto storeKeys = ToGateIdSet(circuit.GetAllNoAliasStoreKeys());
    auto loadPartners = MakeGateIdSetFromGates(acc, {info.store32, info.store64});
    EXPECT_EQ(storeKeys, loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.store32))),
              MakeGateIdSetFromGates(acc, {info.storeArrayBuffer32, info.storeData32, info.storeBlock32,
                                           info.storeByteOffset32, info.loadArrayBuffer32, info.loadData32,
                                           info.loadBlock32, info.loadByteOffset32, info.loadArrayBuffer64,
                                           info.loadData64, info.loadBlock64, info.loadByteOffset64}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.store64))),
              MakeGateIdSetFromGates(acc, {info.storeArrayBuffer64, info.storeData64, info.storeBlock64,
                                           info.storeByteOffset64, info.loadArrayBuffer32, info.loadData32,
                                           info.loadBlock32, info.loadByteOffset32, info.loadArrayBuffer64,
                                           info.loadData64, info.loadBlock64, info.loadByteOffset64}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadArrayBuffer32))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadData32))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadBlock32))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadByteOffset32))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadArrayBuffer64))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadData64))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadBlock64))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.loadByteOffset64))), loadPartners);
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeArrayBuffer32))),
              MakeGateIdSetFromGates(acc, {info.store32}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeData32))),
              MakeGateIdSetFromGates(acc, {info.store32}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeBlock32))),
              MakeGateIdSetFromGates(acc, {info.store32}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeByteOffset32))),
              MakeGateIdSetFromGates(acc, {info.store32}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeArrayBuffer64))),
              MakeGateIdSetFromGates(acc, {info.store64}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeData64))),
              MakeGateIdSetFromGates(acc, {info.store64}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeBlock64))),
              MakeGateIdSetFromGates(acc, {info.store64}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(info.storeByteOffset64))),
              MakeGateIdSetFromGates(acc, {info.store64}));
}
}  // namespace
#endif

HWTEST_F_L0(TypedArrayLoweringTests, LoadTypedArrayLength)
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
    auto loadLength = builder.LoadTypedArrayLength(array, ParamType::AnyType());
    acc.SetMachineType(loadLength, MachineType::I32);
    acc.SetGateType(loadLength, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadLength);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "LoadTypedArrayLength", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadLength), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::LOAD_CONST_OFFSET);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::I32);
}

HWTEST_F_L0(TypedArrayLoweringTests, Int32ArrayLoadElement)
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
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::INT32ARRAY_LOAD_ELEMENT>(array, index);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int32ArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::VALUE_SELECTOR);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::I32);
    auto numIn = acc.GetNumValueIn(result);
    EXPECT_EQ(numIn, 2);
    for (size_t i = 0; i < numIn; ++i) {
        EXPECT_TRUE(acc.GetOpCode(acc.GetValueIn(result, i)) == OpCode::LOAD ||
                    acc.GetOpCode(acc.GetValueIn(result, i)) == OpCode::LOAD_WITHOUT_BARRIER);
    }
}

HWTEST_F_L0(TypedArrayLoweringTests, Int32OnHeapArrayLoadElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::INT32ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int32OnHeapArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_TRUE(acc.GetOpCode(result) == OpCode::LOAD || acc.GetOpCode(result) == OpCode::LOAD_WITHOUT_BARRIER);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::I32);
}

HWTEST_F_L0(TypedArrayLoweringTests, Float64OnHeapArrayLoadElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT64ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Float64OnHeapArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_TRUE(acc.GetOpCode(result) == OpCode::LOAD || acc.GetOpCode(result) == OpCode::LOAD_WITHOUT_BARRIER ||
        acc.GetOpCode(result) == OpCode::VALUE_SELECTOR);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::F64);
}

HWTEST_F_L0(TypedArrayLoweringTests, FLOAT32OnHeapArrayLoadElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT32ARRAY_LOAD_ELEMENT>(array,
        index, OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "FLOAT32OnHeapArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::VALUE_SELECTOR);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::F64);
    auto load = acc.GetValueIn(result, 0);
    EXPECT_TRUE(acc.GetOpCode(load) == OpCode::LOAD || acc.GetOpCode(load) == OpCode::LOAD_WITHOUT_BARRIER ||
        acc.GetOpCode(load) == OpCode::CONSTANT);
    EXPECT_EQ(acc.GetMachineType(load), MachineType::F64);
}

HWTEST_F_L0(TypedArrayLoweringTests, Int8OnHeapArrayLoadElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::INT8ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int8OnHeapArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::SEXT);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::I32);
    auto load = acc.GetValueIn(result, 0);
    EXPECT_TRUE(acc.GetOpCode(load) == OpCode::LOAD || acc.GetOpCode(load) == OpCode::LOAD_WITHOUT_BARRIER);
    EXPECT_EQ(acc.GetMachineType(load), MachineType::I8);
}

HWTEST_F_L0(TypedArrayLoweringTests, UInt8OnHeapArrayLoadElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::UINT8ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "UInt8OnHeapArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::ZEXT);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::I32);
    auto load = acc.GetValueIn(result, 0);
    EXPECT_TRUE(acc.GetOpCode(load) == OpCode::LOAD || acc.GetOpCode(load) == OpCode::LOAD_WITHOUT_BARRIER);
    EXPECT_EQ(acc.GetMachineType(load), MachineType::I8);
}

HWTEST_F_L0(TypedArrayLoweringTests, Int16OnHeapArrayLoadElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::INT16ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int16OnHeapArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::SEXT);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::I32);
    auto load = acc.GetValueIn(result, 0);
    EXPECT_TRUE(acc.GetOpCode(load) == OpCode::LOAD || acc.GetOpCode(load) == OpCode::LOAD_WITHOUT_BARRIER);
    EXPECT_EQ(acc.GetMachineType(load), MachineType::I16);
}

HWTEST_F_L0(TypedArrayLoweringTests, UInt16OnHeapArrayLoadElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::UINT16ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::I32);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto convert = builder.ConvertInt32ToTaggedInt(loadElement);
    builder.Return(convert);
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "UInt16OnHeapArrayLoadElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    auto result = acc.GetValueIn(convert, 0);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::ZEXT);
    EXPECT_EQ(acc.GetMachineType(result), MachineType::I32);
    auto load = acc.GetValueIn(result, 0);
    EXPECT_TRUE(acc.GetOpCode(load) == OpCode::LOAD || acc.GetOpCode(load) == OpCode::LOAD_WITHOUT_BARRIER);
    EXPECT_EQ(acc.GetMachineType(load), MachineType::I16);
}

#ifdef ENABLE_FLOAT_ARRAY_VECTORIZATION
HWTEST_F_L0(TypedArrayLoweringTests, Float32OnHeapLoadStoreTrackNoAliasPairs)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);
    auto array = builder.Arguments(1);
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT32ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::F64);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT32ARRAY_STORE_ELEMENT>(array, index, loadElement,
            OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));

    CombinedPassVisitor visitor(&circuit, false, "Float32OnHeapLoadStoreTrackNoAliasPairs", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    circuit.CommitNoAliasLoadPairs();
    auto pairCount = circuit.GetAllNoAliasGatePairs().size();
    circuit.CommitNoAliasLoadPairs();

    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(acc.GetDep(ret)), OpCode::STORE_MEMORY);
    EXPECT_FALSE(circuit.GetAllNoAliasStoreKeys().empty());
    EXPECT_GE(circuit.GetAllNoAliasGatePairs().size(), 2U);
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), pairCount);
}

HWTEST_F_L0(TypedArrayLoweringTests, Float64OnHeapLoadStoreTrackNoAliasPairs)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);
    auto array = builder.Arguments(1);
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT64ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::F64);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT64ARRAY_STORE_ELEMENT>(array, index, loadElement,
            OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));

    CombinedPassVisitor visitor(&circuit, false, "Float64OnHeapLoadStoreTrackNoAliasPairs", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    circuit.CommitNoAliasLoadPairs();
    auto pairCount = circuit.GetAllNoAliasGatePairs().size();
    circuit.CommitNoAliasLoadPairs();

    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(acc.GetDep(ret)), OpCode::STORE_MEMORY);
    EXPECT_FALSE(circuit.GetAllNoAliasStoreKeys().empty());
    EXPECT_GE(circuit.GetAllNoAliasGatePairs().size(), 2U);
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), pairCount);
}

HWTEST_F_L0(TypedArrayLoweringTests, Float32NotOnHeapLoadStoreTrackNoAliasPairs)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);
    auto array = builder.Arguments(1);
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT32ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::NOT_ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::F64);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT32ARRAY_STORE_ELEMENT>(array, index, loadElement,
            OnHeapMode::NOT_ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));

    CombinedPassVisitor visitor(&circuit, false, "Float32NotOnHeapLoadStoreTrackNoAliasPairs", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    circuit.CommitNoAliasLoadPairs();
    auto pairCount = circuit.GetAllNoAliasGatePairs().size();
    circuit.CommitNoAliasLoadPairs();

    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(acc.GetDep(ret)), OpCode::STORE_MEMORY);
    EXPECT_FALSE(circuit.GetAllNoAliasStoreKeys().empty());
    EXPECT_GE(circuit.GetAllNoAliasGatePairs().size(), 8U);
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), pairCount);
}

HWTEST_F_L0(TypedArrayLoweringTests, Float64NotOnHeapLoadStoreTrackNoAliasPairs)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);
    auto array = builder.Arguments(1);
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto loadElement = builder.LoadElement<ecmascript::kungfu::TypedLoadOp::FLOAT64ARRAY_LOAD_ELEMENT>(array, index,
        OnHeapMode::NOT_ON_HEAP);
    acc.SetMachineType(loadElement, MachineType::F64);
    acc.SetGateType(loadElement, GateType::NJSValue());
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT64ARRAY_STORE_ELEMENT>(array, index, loadElement,
            OnHeapMode::NOT_ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));

    CombinedPassVisitor visitor(&circuit, false, "Float64NotOnHeapLoadStoreTrackNoAliasPairs", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    circuit.CommitNoAliasLoadPairs();
    auto pairCount = circuit.GetAllNoAliasGatePairs().size();
    circuit.CommitNoAliasLoadPairs();

    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(loadElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    EXPECT_EQ(acc.GetOpCode(acc.GetDep(ret)), OpCode::STORE_MEMORY);
    EXPECT_FALSE(circuit.GetAllNoAliasStoreKeys().empty());
    EXPECT_GE(circuit.GetAllNoAliasGatePairs().size(), 8U);
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), pairCount);
}

HWTEST_F_L0(TypedArrayLoweringTests, MixedFloatOnHeapLoadStoresTrackExactNoAliasCollections)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);
    auto graph = BuildMixedFloatLoadStoreGraph(builder, acc, OnHeapMode::ON_HEAP);
    EXPECT_TRUE(Verifier::Run(&circuit));
    auto pairCount = RunTypedArrayLowering(circuit, chunk, "MixedFloatOnHeapLoadStoresTrackExactNoAliasCollections");
    ExpectMixedFloatLoweringCommon(circuit, acc, graph, pairCount, MIXED_FLOAT_ON_HEAP_PAIR_COUNT);
    auto info = CollectMixedFloatOnHeapAliasInfo(acc, graph);
    ExpectMixedFloatOnHeapNoAliasCollections(circuit, acc, info);
}

HWTEST_F_L0(TypedArrayLoweringTests, MixedFloatNotOnHeapLoadStoresTrackExactNoAliasCollections)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);
    auto graph = BuildMixedFloatLoadStoreGraph(builder, acc, OnHeapMode::NOT_ON_HEAP);
    EXPECT_TRUE(Verifier::Run(&circuit));
    auto pairCount = RunTypedArrayLowering(circuit, chunk, "MixedFloatNotOnHeapLoadStoresTrackExactNoAliasCollections");
    ExpectMixedFloatLoweringCommon(circuit, acc, graph, pairCount, MIXED_FLOAT_NOT_ON_HEAP_PAIR_COUNT);
    auto info = CollectMixedFloatNotOnHeapAliasInfo(acc, graph);
    ExpectMixedFloatNotOnHeapNoAliasCollections(circuit, acc, info);
}

HWTEST_F_L0(TypedArrayLoweringTests, NoAliasGatePairUpdateRebindsPartnersExactly)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto oldStore = builder.Arguments(1);
    auto newStore = builder.Arguments(2);
    auto loadGate = builder.Arguments(3);

    circuit.AddNoAliasGatePair(acc.GetId(oldStore), acc.GetId(newStore));
    circuit.AddNoAliasGatePair(acc.GetId(oldStore), acc.GetId(loadGate));
    circuit.UpdateNoAliasGatePair(acc.GetId(oldStore), acc.GetId(newStore));
    circuit.UpdateNoAliasGatePair(acc.GetId(newStore), acc.GetId(newStore));

    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(oldStore)).empty());
    EXPECT_EQ(ToGateIdSet(circuit.GetAllNoAliasStoreKeys()), MakeGateIdSet({acc.GetId(newStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(newStore))), MakeGateIdSet({acc.GetId(loadGate)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(loadGate))), MakeGateIdSet({acc.GetId(newStore)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);
}

HWTEST_F_L0(TypedArrayLoweringTests, NoAliasGatePairRemoveCleansSymmetricEntries)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto removedStore = builder.Arguments(1);
    auto keptStore = builder.Arguments(2);
    auto loadA = builder.Arguments(3);
    auto loadB = builder.Arguments(4);
    auto loadC = builder.Arguments(5);

    circuit.AddNoAliasGatePair(acc.GetId(removedStore), acc.GetId(loadA));
    circuit.AddNoAliasGatePair(acc.GetId(removedStore), acc.GetId(loadB));
    circuit.AddNoAliasGatePair(acc.GetId(keptStore), acc.GetId(loadC));
    circuit.RemoveNoAliasGatePair(acc.GetId(removedStore));

    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(removedStore)).empty());
    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(loadA)).empty());
    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(loadB)).empty());
    EXPECT_EQ(ToGateIdSet(circuit.GetAllNoAliasStoreKeys()), MakeGateIdSet({acc.GetId(keptStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(keptStore))), MakeGateIdSet({acc.GetId(loadC)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(loadC))), MakeGateIdSet({acc.GetId(keptStore)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);
}

HWTEST_F_L0(TypedArrayLoweringTests, NoAliasGatePairRejectsSelfLoopAndDuplicatePairs)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto store = builder.Arguments(1);
    auto load = builder.Arguments(2);

    circuit.AddNoAliasGatePair(acc.GetId(store), acc.GetId(store));
    EXPECT_TRUE(circuit.GetAllNoAliasGatePairs().empty());
    EXPECT_TRUE(circuit.GetAllNoAliasStoreKeys().empty());

    circuit.AddNoAliasGatePair(acc.GetId(store), acc.GetId(load));
    circuit.AddNoAliasGatePair(acc.GetId(store), acc.GetId(load));
    circuit.AddNoAliasGatePair(acc.GetId(load), acc.GetId(store));

    EXPECT_EQ(ToGateIdSet(circuit.GetAllNoAliasStoreKeys()), MakeGateIdSet({acc.GetId(store)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(store))), MakeGateIdSet({acc.GetId(load)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(load))), MakeGateIdSet({acc.GetId(store)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);
}

HWTEST_F_L0(TypedArrayLoweringTests, NoAliasAnalysisIsDisabledByDefault)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto store = builder.Arguments(1);
    auto load = builder.Arguments(2);
    circuit.AddNoAliasGatePair(acc.GetId(store), acc.GetId(load));
    circuit.AddNoAliasLoadGate(acc.GetId(load));
    circuit.CommitNoAliasLoadPairs();

    EXPECT_TRUE(circuit.GetAllNoAliasGatePairs().empty());
    EXPECT_TRUE(circuit.GetAllNoAliasStoreKeys().empty());
}

HWTEST_F_L0(TypedArrayLoweringTests, EarlyEliminationUpdatesNoAliasPairsForEquivalentLoads)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto entry = acc.GetStateRoot();
    auto depend = acc.GetDependRoot();
    auto base = builder.Arguments(1);
    auto offset = builder.Arguments(2);
    auto partnerStore = builder.Arguments(3);
    auto dead = circuit.DeadGate();
    auto icmp = circuit.NewGate(circuit.Icmp(1), MachineType::I1, {base, offset}, GateType::NJSValue());
    auto ifBranch = circuit.NewGate(circuit.IfBranch(0), {entry, icmp});
    circuit.NewGate(circuit.IfTrue(), {ifBranch});
    auto ifFalse = circuit.NewGate(circuit.IfFalse(), {ifBranch});
    auto merge = circuit.NewGate(circuit.Merge(2), {dead, ifFalse});
    auto valueSelector = circuit.NewGate(circuit.ValueSelector(2), {merge, base, base});
    auto load1 = circuit.NewGate(circuit.LoadElement(2), MachineType::I64,
                                 {merge, depend, valueSelector, offset}, GateType::AnyType());
    auto load2 = circuit.NewGate(circuit.LoadElement(2), MachineType::I64,
                                 {load1, load1, valueSelector, offset}, GateType::AnyType());
    circuit.NewGate(circuit.Return(), {load2, load2, load2, circuit.GetReturnRoot()});
    circuit.AddNoAliasGatePair(acc.GetId(partnerStore), acc.GetId(load2));

    CombinedPassVisitor visitor(&circuit, false,
        "EarlyEliminationUpdatesNoAliasPairsForEquivalentLoads", &chunk);
    ecmascript::kungfu::DeadCodeElimination deadCodeElimination(&circuit, &visitor, &chunk);
    ecmascript::kungfu::EarlyElimination earlyElimination(&circuit, &visitor, &chunk, true, true);
    visitor.AddPass(&deadCodeElimination);
    visitor.AddPass(&earlyElimination);
    visitor.VisitGraph();

    EXPECT_EQ(ToGateIdSet(circuit.GetAllNoAliasStoreKeys()), MakeGateIdSet({acc.GetId(partnerStore)}));
    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(load2)).empty());
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(load1))), MakeGateIdSet({acc.GetId(partnerStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(partnerStore))), MakeGateIdSet({acc.GetId(load1)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);
}

HWTEST_F_L0(TypedArrayLoweringTests, PostScheduleNoBarrierStoreUpdatesNoAliasPairs)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto glue = builder.Arguments(0);
    auto base = builder.Arguments(1);
    auto value = builder.Arguments(2);
    auto partnerLoad = builder.Arguments(3);
    acc.SetMachineType(glue, MachineType::ARCH);
    acc.SetGateType(glue, GateType::NJSValue());
    acc.SetMachineType(base, MachineType::ARCH);
    acc.SetGateType(base, GateType::TaggedPointer());
    acc.SetMachineType(value, MachineType::I64);
    acc.SetGateType(value, GateType::TaggedValue());
    auto offset = builder.IntPtr(16);
    builder.Store(ecmascript::kungfu::VariableType::JS_ANY(), glue, base, offset, value,
                  ecmascript::kungfu::MemoryAttribute::NoBarrier());
    auto oldStore = builder.GetDepend();
    auto ret = builder.Return(builder.Undefined());
    circuit.AddNoAliasGatePair(acc.GetId(oldStore), acc.GetId(partnerLoad));

    EXPECT_TRUE(Verifier::Run(&circuit));
    std::vector<std::vector<GateRef>> cfg;
    ecmascript::kungfu::GraphLinearizer linearizer(
        &circuit, false, "PostScheduleNoBarrierStoreUpdatesNoAliasPairs", &chunk, false, false);
    linearizer.Run(cfg);
    ecmascript::kungfu::PostSchedule postSchedule(
        &circuit, false, "PostScheduleNoBarrierStoreUpdatesNoAliasPairs", &chunk, nullptr);
    postSchedule.Run(cfg);

    EXPECT_TRUE(Verifier::Run(&circuit));
    auto newStore = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(newStore), OpCode::STORE_WITHOUT_BARRIER);
    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(oldStore)).empty());
    EXPECT_EQ(ToGateIdSet(circuit.GetAllNoAliasStoreKeys()), MakeGateIdSet({acc.GetId(newStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(newStore))), MakeGateIdSet({acc.GetId(partnerLoad)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(partnerLoad))), MakeGateIdSet({acc.GetId(newStore)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);
}

HWTEST_F_L0(TypedArrayLoweringTests, PostScheduleNoBarrierLoadUpdatesNoAliasPairs)
{
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto glue = builder.Arguments(0);
    auto base = builder.Arguments(1);
    auto partnerStore = builder.Arguments(2);
    acc.SetMachineType(glue, MachineType::ARCH);
    acc.SetGateType(glue, GateType::NJSValue());
    acc.SetMachineType(base, MachineType::ARCH);
    acc.SetGateType(base, GateType::TaggedPointer());
    auto offset = builder.IntPtr(24);
    auto oldLoad = builder.Load(ecmascript::kungfu::VariableType::JS_ANY(), glue, base, offset,
                                ecmascript::kungfu::MemoryAttribute::NoBarrier());
    auto ret = builder.Return(oldLoad);
    circuit.AddNoAliasGatePair(acc.GetId(partnerStore), acc.GetId(oldLoad));

    EXPECT_TRUE(Verifier::Run(&circuit));
    std::vector<std::vector<GateRef>> cfg;
    ecmascript::kungfu::GraphLinearizer linearizer(
        &circuit, false, "PostScheduleNoBarrierLoadUpdatesNoAliasPairs", &chunk, false, false);
    linearizer.Run(cfg);
    ecmascript::kungfu::PostSchedule postSchedule(
        &circuit, false, "PostScheduleNoBarrierLoadUpdatesNoAliasPairs", &chunk, nullptr);
    postSchedule.Run(cfg);

    EXPECT_TRUE(Verifier::Run(&circuit));
    auto newLoad = acc.GetValueIn(ret);
    EXPECT_EQ(acc.GetOpCode(newLoad), OpCode::LOAD_WITHOUT_BARRIER);
    EXPECT_NE(newLoad, oldLoad);
    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(oldLoad)).empty());
    EXPECT_EQ(ToGateIdSet(circuit.GetAllNoAliasStoreKeys()), MakeGateIdSet({acc.GetId(partnerStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(newLoad))), MakeGateIdSet({acc.GetId(partnerStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(partnerStore))), MakeGateIdSet({acc.GetId(newLoad)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);
}

HWTEST_F_L0(TypedArrayLoweringTests, MCRLoweringLoadConstOffsetUpdatesNoAliasPairs)
{
    EcmaVM *instance = nullptr;
    JSThread *thread = nullptr;
    EcmaHandleScope *scope = nullptr;
    TestHelper::CreateEcmaVMWithScope(instance, thread, scope);

    ecmascript::AOTCompilationEnv aotCompilationEnv(instance);
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto glue = builder.Arguments(0);
    auto receiver = builder.Arguments(1);
    auto partnerStore = builder.Arguments(2);
    acc.SetMachineType(glue, MachineType::ARCH);
    acc.SetGateType(glue, GateType::NJSValue());
    acc.SetMachineType(receiver, MachineType::ARCH);
    acc.SetGateType(receiver, GateType::TaggedPointer());

    auto oldLoad = builder.LoadConstOffset(ecmascript::kungfu::VariableType::JS_ANY(), receiver,
                                           JSTypedArray::VIEWED_ARRAY_BUFFER_OFFSET,
                                           ecmascript::kungfu::MemoryAttribute::NoBarrier());
    auto ret = builder.Return(oldLoad);
    circuit.AddNoAliasGatePair(acc.GetId(partnerStore), acc.GetId(oldLoad));

    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "MCRLoweringLoadConstOffsetUpdatesNoAliasPairs", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    ecmascript::kungfu::MCRLowering lowering(&aotCompilationEnv, &circuit, &visitor, &cmpCfg, &chunk);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();

    EXPECT_TRUE(Verifier::Run(&circuit));
    auto newLoad = acc.GetValueIn(ret);
    EXPECT_EQ(acc.GetOpCode(newLoad), OpCode::LOAD);
    EXPECT_NE(newLoad, oldLoad);
    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(oldLoad)).empty());
    EXPECT_EQ(ToGateIdSet(circuit.GetAllNoAliasStoreKeys()), MakeGateIdSet({acc.GetId(partnerStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(newLoad))), MakeGateIdSet({acc.GetId(partnerStore)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(partnerStore))), MakeGateIdSet({acc.GetId(newLoad)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);

    TestHelper::DestroyEcmaVMWithScope(instance, scope);
}

HWTEST_F_L0(TypedArrayLoweringTests, MCRLoweringStoreMemoryUpdatesNoAliasPairs)
{
    EcmaVM *instance = nullptr;
    JSThread *thread = nullptr;
    EcmaHandleScope *scope = nullptr;
    TestHelper::CreateEcmaVMWithScope(instance, thread, scope);

    ecmascript::AOTCompilationEnv aotCompilationEnv(instance);
    ecmascript::NativeAreaAllocator allocator;
    Circuit circuit(&allocator);
    circuit.SetEnableFloatArrayAliasAnalysis(true);
    ecmascript::Chunk chunk(&allocator);
    GateAccessor acc(&circuit);
    CircuitBuilder builder(&circuit);
    Environment env(0, &builder);
    builder.SetEnvironment(&env);

    auto glue = builder.Arguments(0);
    auto base = builder.Arguments(1);
    auto value = builder.Arguments(2);
    auto partnerLoad = builder.Arguments(3);
    acc.SetMachineType(glue, MachineType::ARCH);
    acc.SetGateType(glue, GateType::NJSValue());
    acc.SetMachineType(base, MachineType::ARCH);
    acc.SetGateType(base, GateType::TaggedPointer());
    acc.SetMachineType(value, MachineType::I64);
    acc.SetGateType(value, GateType::TaggedValue());

    auto offset = builder.IntPtr(40);
    auto oldStore = builder.StoreMemory(ecmascript::kungfu::MemoryType::ELEMENT_TYPE,
                                        ecmascript::kungfu::VariableType::JS_ANY(), base, offset, value);
    auto ret = builder.Return(builder.Undefined());
    circuit.AddNoAliasGatePair(acc.GetId(oldStore), acc.GetId(partnerLoad));

    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "MCRLoweringStoreMemoryUpdatesNoAliasPairs", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    ecmascript::kungfu::MCRLowering lowering(&aotCompilationEnv, &circuit, &visitor, &cmpCfg, &chunk);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();

    EXPECT_TRUE(Verifier::Run(&circuit));
    auto newStore = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(newStore), OpCode::STORE);
    EXPECT_NE(newStore, oldStore);
    EXPECT_TRUE(circuit.GetNoAliasGate(acc.GetId(oldStore)).empty());
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(newStore))), MakeGateIdSet({acc.GetId(partnerLoad)}));
    EXPECT_EQ(ToGateIdSet(circuit.GetNoAliasGate(acc.GetId(partnerLoad))), MakeGateIdSet({acc.GetId(newStore)}));
    EXPECT_EQ(circuit.GetAllNoAliasGatePairs().size(), 2U);

    TestHelper::DestroyEcmaVMWithScope(instance, scope);
}

#endif

HWTEST_F_L0(TypedArrayLoweringTests, Int32ArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Int32(2);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::INT32ARRAY_STORE_ELEMENT>(array, index, value);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int32ArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::DEPEND_SELECTOR);
    auto numIn = acc.GetDependCount(result);
    EXPECT_EQ(numIn, 2);
    for (size_t i = 0; i < numIn; ++i) {
        auto input = acc.GetDep(result, i);
        EXPECT_EQ(acc.GetOpCode(input), OpCode::STORE_MEMORY);
        EXPECT_EQ(value, acc.GetValueIn(input, 2));
    }
}

HWTEST_F_L0(TypedArrayLoweringTests, Int32OnHeapArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Int32(2);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::INT32ARRAY_STORE_ELEMENT>(array, index, value,
                                                                                         OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int32OnHeapArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::STORE_MEMORY);
    auto storeValue = acc.GetValueIn(result, 2);
    EXPECT_EQ(value, storeValue);
}

HWTEST_F_L0(TypedArrayLoweringTests, Float64OnHeapArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Double(1.5);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT64ARRAY_STORE_ELEMENT>(array, index, value,
                                                                                         OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Float64OnHeapArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::STORE_MEMORY);
    auto storeValue = acc.GetValueIn(result, 2);
    EXPECT_EQ(acc.GetOpCode(storeValue), OpCode::VALUE_SELECTOR);
    EXPECT_EQ(acc.GetMachineType(storeValue), MachineType::F64);
    // phi node inputs: one is original value, the other is NaN
    bool foundValue = false;
    auto numIn = acc.GetNumValueIn(storeValue);
    for (size_t i = 0; i < numIn; i++) {
        if (acc.GetValueIn(storeValue, i) == value) {
            foundValue = true;
        }
    }
    EXPECT_TRUE(foundValue);
}

HWTEST_F_L0(TypedArrayLoweringTests, Int8OnHeapArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Int32(2);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::INT8ARRAY_STORE_ELEMENT>(array, index, value,
                                                                                         OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int8OnHeapArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::STORE_MEMORY);
    auto storeValue = acc.GetValueIn(result, 2);
    EXPECT_EQ(value, acc.GetValueIn(storeValue));
    EXPECT_EQ(acc.GetOpCode(storeValue), OpCode::TRUNC);
    EXPECT_EQ(acc.GetMachineType(storeValue), MachineType::I8);
}

HWTEST_F_L0(TypedArrayLoweringTests, UInt8OnHeapArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Int32(2);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::UINT8ARRAY_STORE_ELEMENT>(array, index, value,
                                                                                         OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "UInt8OnHeapArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::STORE_MEMORY);
    auto storeValue = acc.GetValueIn(result, 2);
    EXPECT_EQ(value, acc.GetValueIn(storeValue));
    EXPECT_EQ(acc.GetOpCode(storeValue), OpCode::TRUNC);
    EXPECT_EQ(acc.GetMachineType(storeValue), MachineType::I8);
}

HWTEST_F_L0(TypedArrayLoweringTests, Int16OnHeapArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Int32(2);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::INT16ARRAY_STORE_ELEMENT>(array, index, value,
                                                                                         OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Int16OnHeapArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::STORE_MEMORY);
    auto storeValue = acc.GetValueIn(result, 2);
    EXPECT_EQ(value, acc.GetValueIn(storeValue));
    EXPECT_EQ(acc.GetOpCode(storeValue), OpCode::TRUNC);
    EXPECT_EQ(acc.GetMachineType(storeValue), MachineType::I16);
}

HWTEST_F_L0(TypedArrayLoweringTests, UInt16OnHeapArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Int32(2);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::UINT16ARRAY_STORE_ELEMENT>(array, index, value,
                                                                                         OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "UInt16OnHeapArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::STORE_MEMORY);
    auto storeValue = acc.GetValueIn(result, 2);
    EXPECT_EQ(value, acc.GetValueIn(storeValue));
    EXPECT_EQ(acc.GetOpCode(storeValue), OpCode::TRUNC);
    EXPECT_EQ(acc.GetMachineType(storeValue), MachineType::I16);
}

HWTEST_F_L0(TypedArrayLoweringTests, Float32OnHeapArrayStoreElement)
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
    acc.SetGateType(array, GateType::AnyType());
    auto index = builder.Int32(1);
    auto value = builder.Double(1.5);
    auto storeElement =
        builder.StoreElement<ecmascript::kungfu::TypedStoreOp::FLOAT32ARRAY_STORE_ELEMENT>(array, index, value,
                                                                                           OnHeapMode::ON_HEAP);
    auto ret = builder.Return(builder.Undefined());
    EXPECT_TRUE(Verifier::Run(&circuit));
    CombinedPassVisitor visitor(&circuit, false, "Float32OnHeapArrayStoreElement", &chunk);
    CompilationConfig cmpCfg = CompilationConfig("x86_64-unknown-linux-gnu");
    TypedHCRLowering lowering(&circuit, nullptr, &visitor, &cmpCfg, &chunk, false);
    visitor.AddPass(&lowering);
    visitor.VisitGraph();
    EXPECT_TRUE(Verifier::Run(&circuit));
    EXPECT_EQ(acc.GetOpCode(storeElement), OpCode::NOP);
    auto result = acc.GetDep(ret);
    EXPECT_EQ(acc.GetOpCode(result), OpCode::STORE_MEMORY);
    auto storeValue = acc.GetValueIn(result, 2);
    EXPECT_EQ(acc.GetOpCode(storeValue), OpCode::FTRUNC);
    EXPECT_EQ(acc.GetMachineType(storeValue), MachineType::F32);
    auto ftruncInput = acc.GetValueIn(storeValue);
    EXPECT_EQ(acc.GetOpCode(ftruncInput), OpCode::VALUE_SELECTOR);
    EXPECT_EQ(acc.GetMachineType(ftruncInput), MachineType::F64);
    // phi node inputs: one is original value, the other is NaN
    bool foundValue = false;
    auto numIn = acc.GetNumValueIn(ftruncInput);
    for (size_t i = 0; i < numIn; i++) {
        if (acc.GetValueIn(ftruncInput, i) == value) {
            foundValue = true;
        }
    }
    EXPECT_TRUE(foundValue);
}
} // namespace panda::test
