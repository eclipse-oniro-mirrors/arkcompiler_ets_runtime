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

#include "ecmascript/arksteed/arksteed_opcode.h"

#include "ecmascript/arksteed/arksteed_assembler-inl.h"  // IWYU pragma: keep
#include "ecmascript/arksteed/arksteed_bb.h"
#include "ecmascript/arksteed/arksteed_condition_code.h"
#include "ecmascript/arksteed/arksteed_dump_helper.h"
#include "ecmascript/arksteed/arksteed_graph_processor.h"
#include "ecmascript/arksteed/arksteed_opcode_list.h"
#include "ecmascript/arksteed/arksteed_vertex.h"
#include "ecmascript/compiler/common_stub_csigns.h"
#include "ecmascript/compiler/rt_call_signature.h"
#include "ecmascript/js_tagged_value.h"
#include <ios>
#include <sstream>
#include <type_traits>

namespace panda::ecmascript::arksteed {

std::optional<int32_t> TryGetInt32Constant(const ValueVertex *value)
{
    if (value != nullptr) {
        if (auto *constant = value->TryCast<Int32ConstantVertex>()) {
            return constant->GetValue();
        }
    }
    return std::nullopt;
}

std::optional<int64_t> TryGetInt64Constant(const ValueVertex *value)
{
    if (value != nullptr) {
        if (auto *constant = value->TryCast<Int64ConstantVertex>()) {
            return constant->GetValue();
        }
    }
    return std::nullopt;
}

std::optional<uint64_t> TryGetTaggedConstant(const ValueVertex *value)
{
    if (value != nullptr) {
        if (auto *constant = value->TryCast<TaggedConstantVertex>()) {
            uint64_t bits = constant->GetValue();
            if (!JSTaggedValue(bits).IsHeapObject()) {
                return bits;
            }
        }
    }
    return std::nullopt;
}

namespace {
template <typename T>
void SetCompareInputConstraints(Vertex *vertex, Condition condition, std::optional<T> left, std::optional<T> right)
{
    constexpr uint32_t leftIndex = 0;
    constexpr uint32_t rightIndex = 1;
    UseRegister(vertex->Arg(leftIndex));
    UseRegister(vertex->Arg(rightIndex));
    if (right && ArkSteedAssembler::CanUseCompareImmediate(*right)) {
        UseAny(vertex->Arg(rightIndex));
    } else if (left && ArkSteedAssembler::CanUseCompareImmediate(*left) && SwapCompareCondition(condition)) {
        UseAny(vertex->Arg(leftIndex));
    }
}

void SetInt32ArithmeticConstraints(ValueVertex *vertex, bool isAdd, bool withOverflow)
{
    constexpr uint32_t leftIndex = 0;
    constexpr uint32_t rightIndex = 1;
    UseRegister(vertex->Arg(leftIndex));
    UseRegister(vertex->Arg(rightIndex));
    auto right = TryGetInt32Constant(vertex->GetInput(rightIndex));
    bool constantLeft = false;
    if (right && ArkSteedAssembler::CanUseAddSubImmediate(*right)) {
        UseAny(vertex->Arg(rightIndex));
    } else {
        auto left = TryGetInt32Constant(vertex->GetInput(leftIndex));
        if (left && ((isAdd && ArkSteedAssembler::CanUseAddSubImmediate(*left)) || (!isAdd && *left == 0))) {
            UseAny(vertex->Arg(leftIndex));
            constantLeft = true;
        }
    }
#if defined(PANDA_TARGET_AMD64)
    if (constantLeft) {
        DefineAsRegisterReusingInputs(vertex);
    } else {
        DefineSameAsFirst(vertex);
    }
    (void)withOverflow;
#else
    if (withOverflow) {
        DefineAsRegister(vertex);
    } else {
        DefineAsRegisterReusingInputs(vertex);
    }
    (void)constantLeft;
#endif
}

void UseDeoptFrameSlot(InputLocation *location)
{
    location->GetOperand() = UnallocatedState(UnallocatedState::ExtendedPolicy::MUST_HAVE_SLOT,
                                              UnallocatedState::LifetimeFlag::USED_AT_END, NO_VREG);
}

void UseEagerDeoptFrameSlots(EagerDeoptimizableMixin *deopt)
{
    for (uint32_t index = 0; index < deopt->GetDeoptFrameValueCount(); ++index) {
        UseDeoptFrameSlot(deopt->GetDeoptSourceLocation(index));
    }
}

void UseLazyDeoptFrameSlots(LazyDeoptimizableMixin *deopt)
{
    if (!deopt->HasLazyDeoptFrameState()) {
        return;
    }
    for (uint32_t index = 0, valueCount = deopt->GetDeoptFrameValueCount(); index < valueCount; ++index) {
        UseDeoptFrameSlot(deopt->GetDeoptSourceLocation(index));
    }
}

uint32_t TypedArrayElementShift(JSType type)
{
    constexpr uint32_t elementShift32Bit = 2;
    constexpr uint32_t elementShift64Bit = 3;
    switch (type) {
        case JSType::JS_INT8_ARRAY:
        case JSType::JS_UINT8_ARRAY:
        case JSType::JS_UINT8_CLAMPED_ARRAY:
            return 0;
        case JSType::JS_INT16_ARRAY:
        case JSType::JS_UINT16_ARRAY:
            return 1;
        case JSType::JS_INT32_ARRAY:
        case JSType::JS_UINT32_ARRAY:
        case JSType::JS_FLOAT32_ARRAY:
            return elementShift32Bit;
        case JSType::JS_FLOAT64_ARRAY:
            return elementShift64Bit;
        default:
            UNREACHABLE();
    }
}

}  // namespace

#define __ masm->

// Pins the inputs of a stub call that follows the glue-first stub C ABI
// (CCallConv): parameter 0 is the glue slot, installed out of band instead
// of from an IR input, so vertex input i is the i-th non-glue stub argument
// and is pinned to C parameter i + 1 (the +1 skips the glue slot). Used by
// the common-stub line (glue installed by ArkSteedAssembler::CallCommonStub)
// and by the write-barrier line (glue installed by the write-barrier
// emitter). Inputs beyond the last argument register fall back to stack
// slots, marshalled by PrepareCommonStubStackArguments.
void SetCommonStubArgConstraints(Vertex *vertex, size_t inputCount)
{
    for (size_t inputIdx = 0; inputIdx < inputCount; inputIdx++) {
        if (inputIdx + 1 < static_cast<size_t>(ArkSteedAssembler::NUM_ARG_REGISTERS)) {
            ArkSteedRegister paramReg =
                ArkSteedAssembler::GetParameterRegister(static_cast<int>(inputIdx) + 1);
            UseAndClobberFixed(vertex->Arg(inputIdx), paramReg);
        } else {
            UseAny(vertex->Arg(inputIdx));
        }
    }
}

// Pins the inputs of a runtime-stub call: input i is pinned to C parameter i
// and later spilled to the runtime argv area by
// PrepareRuntimeStubStackArguments. Parameter 0 carries a real argument on
// this line because glue travels out of band, in the return register
// (installed by ArkSteedAssembler::CallRuntime after the spill).
void SetRuntimeStubArgConstraints(Vertex *vertex, size_t inputCount)
{
    for (size_t inputIdx = 0; inputIdx < inputCount; inputIdx++) {
        if (inputIdx < static_cast<size_t>(ArkSteedAssembler::NUM_ARG_REGISTERS)) {
            ArkSteedRegister paramReg = ArkSteedAssembler::GetParameterRegister(static_cast<int>(inputIdx));
            UseAndClobberFixed(vertex->Arg(inputIdx), paramReg);
        } else {
            UseAny(vertex->Arg(inputIdx));
        }
    }
}

// ========================================= Common Value Opcode =========================================

void Int32ConstantVertex::DoLoadToRegister(ArkSteedAssembler *masm, ArkSteedRegister reg) const
{
    __ Move(reg, GetValue());
}

void Int32ConstantVertex::SetValueLocationConstraints()
{
    DefineAsConstant(this);
}

void Int64ConstantVertex::DoLoadToRegister(ArkSteedAssembler *masm, ArkSteedRegister reg) const
{
    __ Move(reg, static_cast<int64_t>(GetValue()));
}

void Int64ConstantVertex::SetValueLocationConstraints()
{
    DefineAsConstant(this);
}

void Float64ConstantVertex::DoLoadToRegister(ArkSteedAssembler *masm, ArkSteedDoubleRegister reg) const
{
    __ Move(reg, GetValue());
}

void Float64ConstantVertex::SetValueLocationConstraints()
{
    DefineAsConstant(this);
}

void TaggedConstantVertex::SetValueLocationConstraints()
{
    DefineAsConstant(this);
}

void TaggedConstantVertex::DoLoadToRegister(ArkSteedAssembler *masm, ArkSteedRegister reg) const
{
    __ Move(reg, GetValue());
}

void HeapConstantVertex::SetValueLocationConstraints()
{
    DefineAsConstant(this);
}

void HeapConstantVertex::DoLoadToRegister(ArkSteedAssembler *masm, ArkSteedRegister reg) const
{
    masm->MoveEmbeddedTagged(reg, GetHandleIndex());
}

void InitialValueVertex::SetValueLocationConstraints()
{
    // Convert fp-slot index (word units from fp) to tagged-slot index.
    // tagged_slot[0] is at fp-slot -4 (i.e. FP + 4n where n = pointer size).
    constexpr int32_t kTaggedSlot0FpSlotIndex = -4;
    int32_t taggedSlotIndex = kTaggedSlot0FpSlotIndex - frameSlotIndex_;
    Result().SetUnallocated(UnallocatedState::BasicPolicy::FIXED_SLOT, taggedSlotIndex);
}

void ActualArgcVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
}

void LoadActualArgumentVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INDEX_INDEX));
    SetTemporariesNeeded(1);
}

void NumberToStringVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    UseRegister(Arg(0));
    SetTemporariesNeeded(1);
    UseLazyDeoptFrameSlots(this);
}

void CallRuntimeVertex::SetValueLocationConstraints()
{
    // Define return value in x0/rax (C calling convention)
    DefineAsFixed(this, 0);

    SetRuntimeStubArgConstraints(this, GetArgCount());
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void ObjSizeTrackingStepVertex::SetValueLocationConstraints()
{
    // The read-modify-write runs in one scratch; the deferred FinishObjSizeTracking
    // call materializes its own C arguments after preserving live registers.
    SetTemporariesNeeded(1);
    UseRegister(Arg(HCLASS_INDEX));
}

void CallVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
#if defined(PANDA_TARGET_AMD64)
    // Reserve temporaries for the function guards and call argument preparation.
    SetTemporariesNeeded(2);
#elif defined(PANDA_TARGET_ARM64)
    // The guards run before the call scratch is acquired; retain the call's temporary budget.
    SetTemporariesNeeded(3);  // 3: arm64: call guards plus the call scratch budget (see above)
#else
    SetTemporariesNeeded(1);
#endif
    UseRegister(Arg(TARGET_INDEX));
    for (uint32_t i = NEW_TARGET_INDEX; i < GetInputCount(); i++) {
        UseAny(Arg(i));
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallNewObjRangeBaseVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(3);  // 3: arm64 scratch registers for the constructor-call sequence
#else
    SetTemporariesNeeded(2);  // 2: x64 scratch registers for the constructor-call sequence
#endif
    if (UsesCommonStub()) {
        using Inputs = kungfu::ArkSteedCallConstructorBodyInputs;
        UseAndClobberFixed(Arg(TARGET_INDEX), ArkSteedAssembler::GetParameterRegister(Inputs::TARGET));
        UseAndClobberFixed(Arg(NEW_TARGET_INDEX), ArkSteedAssembler::GetParameterRegister(Inputs::NEW_TARGET));
        UseSlot(Arg(THIS_INDEX));
    } else {
        UseAndClobberFixed(Arg(TARGET_INDEX), ArkSteedAssembler::CALLEE_TARGET_REGISTER);
        UseAny(Arg(NEW_TARGET_INDEX));
        UseSlot(Arg(THIS_INDEX));
    }
    for (uint32_t index = FIRST_ARG_INDEX; index < GetInputCount(); index++) {
        UseAny(Arg(index));
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallNewObjRangeDerivedVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(3);  // 3: arm64 scratch registers for the derived constructor call
#else
    SetTemporariesNeeded(2);  // 2: x64 scratch registers for the derived constructor call
#endif
    if (UsesCommonStub()) {
        using Inputs = kungfu::ArkSteedCallConstructorBodyInputs;
        UseAndClobberFixed(Arg(TARGET_INDEX), ArkSteedAssembler::GetParameterRegister(Inputs::TARGET));
        UseAndClobberFixed(Arg(NEW_TARGET_INDEX), ArkSteedAssembler::GetParameterRegister(Inputs::NEW_TARGET));
        UseAndClobberFixed(Arg(THIS_INDEX), ArkSteedAssembler::GetParameterRegister(Inputs::RECEIVER));
    } else {
        UseAndClobberFixed(Arg(TARGET_INDEX), ArkSteedAssembler::CALLEE_TARGET_REGISTER);
        UseAny(Arg(NEW_TARGET_INDEX));
        UseAny(Arg(THIS_INDEX));
    }
    for (uint32_t index = FIRST_ARG_INDEX; index < GetInputCount(); index++) {
        UseAny(Arg(index));
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void BranchIfECMAObjectVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(0));
    SetTemporariesNeeded(1);
}

void CallKnownJSFunctionVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    // One scratch survives the compiled-code check and one holds the code entry.
    SetTemporariesNeeded(2);
    UseRegister(Arg(TARGET_INDEX));
    for (uint32_t i = NEW_TARGET_INDEX; i < GetInputCount(); i++) {
        UseAny(Arg(i));
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

uint32_t CallKnownBuiltinVertex::GetReservedCallSlotCount() const
{
    uint32_t logicalSlotCount = 0;
    if (UsesFastStub()) {
        constexpr uint32_t BUILTIN_ARG_COUNT = static_cast<uint32_t>(kungfu::BuiltinsArgs::NUM_OF_INPUTS);
        uint32_t registerArgCount = static_cast<uint32_t>(ArkSteedAssembler::NUM_ARG_REGISTERS);
        logicalSlotCount = BUILTIN_ARG_COUNT > registerArgCount ? BUILTIN_ARG_COUNT - registerArgCount : 0;
    } else if (UsesFastStubWithArgv()) {
        constexpr uint32_t builtinWithArgvArgCount = static_cast<uint32_t>(kungfu::BuiltinsArgs::ARG0_OR_ARGV) + 1U;
        uint32_t registerArgCount = static_cast<uint32_t>(ArkSteedAssembler::NUM_ARG_REGISTERS);
        logicalSlotCount = builtinWithArgvArgCount > registerArgCount ? builtinWithArgvArgCount - registerArgCount : 0;
    } else {
        logicalSlotCount = actualArgc_ + NUM_MANDATORY_JSFUNC_ARGS + 2U;  // Glue and total argc.
    }
    return (logicalSlotCount + 1U) & ~1U;
}

void CallKnownBuiltinVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    if (UsesFastStub() || UsesFastStubWithArgv()) {
        UseAndClobberFixed(Arg(TARGET_INDEX), ArkSteedAssembler::GetParameterRegister(2));  // 2: builtin call target
        UseAndClobberFixed(Arg(NEW_TARGET_INDEX), ArkSteedAssembler::GetParameterRegister(3));  // 3: builtin newTarget
        UseAndClobberFixed(Arg(RECEIVER_INDEX), ArkSteedAssembler::GetParameterRegister(4));  // 4: builtin this value
        constexpr uint32_t firstUserArgParameter = static_cast<uint32_t>(kungfu::BuiltinsArgs::ARG0_OR_ARGV);
        for (uint32_t index = 0; index < actualArgc_; index++) {
            uint32_t parameterIndex = firstUserArgParameter + index;
            if (UsesFastStub() && parameterIndex < static_cast<uint32_t>(ArkSteedAssembler::NUM_ARG_REGISTERS)) {
                UseAndClobberFixed(Arg(FIRST_ARG_INDEX + index),
                                   ArkSteedAssembler::GetParameterRegister(static_cast<int>(parameterIndex)));
            } else {
                UseAny(Arg(FIRST_ARG_INDEX + index));
            }
        }
    } else {
        UseRegister(Arg(TARGET_INDEX));
        for (uint32_t index = NEW_TARGET_INDEX; index < GetInputCount(); index++) {
            UseAny(Arg(index));
        }
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallSelfVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    UseAndClobberFixed(Arg(TARGET_INDEX), ArkSteedAssembler::CALLEE_TARGET_REGISTER);
    UseAny(Arg(NEW_TARGET_INDEX));
    UseAny(Arg(RECEIVER_INDEX));
    UseAndClobberFixed(Arg(CONTEXT_INDEX), ArkSteedAssembler::CALLEE_CONTEXT_REGISTER);
    for (uint32_t index = FIRST_ARG_INDEX; index < GetInputCount(); ++index) {
        UseAny(Arg(index));
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CanAllocateInYoungVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(SIZE_INDEX));
    DefineAsRegister(this);
    SetTemporariesNeeded(2);  // 2: scratch registers for young-space top and end bounds
}

void AllocateInYoungVertex::SetValueLocationConstraints()
{
    // The fast path uses ordinary result allocation, preserving all input registers.
    DefineAsRegister(this);
    UseRegister(Arg(SIZE_INDEX));
    SetTemporariesNeeded(1);
}

void InitializeEmptyArrayVertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
    for (uint32_t index = 0; index < NUM_INPUTS; ++index) {
        UseRegister(Arg(index));
    }
    SetTemporariesNeeded(1);
}

void InitializeArrayWithBufferVertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
    for (uint32_t index = 0; index < NUM_INPUTS; ++index) {
        UseRegister(Arg(index));
    }
    SetTemporariesNeeded(1);
}

void InitializeUnmappedArgumentsElementsVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    SetTemporariesNeeded(1);
    UseRegister(Arg(NUM_ARGS_INDEX));
    UseRegister(Arg(ALLOCATION_INDEX));
    UseRegister(Arg(HCLASS_INDEX));
}

void StoreArraySpreadFastVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    // The element barrier takes (glue, backing, byte offset, value). The header is
    // already installed when its register is reused for the tag check and glue.
    UseAndClobberFixed(Arg(HCLASS_INDEX), ArkSteedAssembler::GetParameterRegister(0));
    UseFixed(Arg(ALLOCATION_INDEX), static_cast<uint32_t>(ArkSteedAssembler::GetParameterRegister(1).Code()));
    RequireSpecificTemporary(this,
                             ArkSteedAssembler::GetParameterRegister(2)); // 2: byte offset in the backing array
    RequireSpecificTemporary(this, ArkSteedAssembler::GetParameterRegister(3)); // 3: element value to store
    for (auto reg : GetASMFastWriteBarrierClobberedGeneralRegisters()) {
        RequireSpecificTemporary(this, reg);
    }
    SetTemporariesNeeded(1); // Copy index, live across the barrier call.
    UseRegister(Arg(ARRAY_INDEX));
    UseRegister(Arg(VALUE_INDEX));
    UseRegister(Arg(LENGTH_INDEX));
}

void BranchIfStoreArraySpreadAdmittedVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(ARRAY_INDEX));
    UseRegister(Arg(VALUE_INDEX));
    UseRegister(Arg(GLOBAL_ENV_INDEX));
    // JumpIfNotFastSpreadArray holds hclass/bitfield/scratch three RA
    // temporaries across its checks and JumpIfNotTaggedHeapObject takes one
    // more on top; the destination checks fit inside those four.
    SetTemporariesNeeded(4);
}

void InitializeUnmappedArgumentsVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    SetTemporariesNeeded(3);  // 3 : value and two internally acquired write-barrier region scratches
    UseRegister(Arg(NUM_ARGS_INDEX));
    UseRegister(Arg(ALLOCATION_INDEX));
    UseRegister(Arg(ELEMENTS_INDEX));
    UseRegister(Arg(GLOBAL_ENV_INDEX));
    UseRegister(Arg(HCLASS_INDEX));
}

void CallBaseConstructorVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    // Pre-call: the call scratch plus the compiled-code guard bitfield. Post-call:
    // JumpIfNotEcmaObject needs two concurrent scratch registers on arm64 (hclass
    // plus objectType) but only one on x64, on top of the vertex-level scratch
    // held across the call for the slot-loaded select.
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(3);  // 3: arm64: hclass and objectType scratches plus the vertex-level scratch
#else
    SetTemporariesNeeded(2);  // 2: x64: objectType scratch plus the vertex-level scratch (see above)
#endif
    UseRegister(Arg(TARGET_INDEX));
    UseAny(Arg(NEW_TARGET_INDEX));
    // this must live in a spill slot: the not-object arm of the inline result
    // select reads it after the embedded call, which clobbers every register, and
    // the deopt bundle references the same slot as BASE_CONSTRUCTOR_THIS_INDEX.
    // Call-argument placement reads slot operands fine.
    UseSlot(Arg(THIS_INDEX));
    for (uint32_t i = FIRST_ARG_INDEX; i < GetInputCount(); i++) {
        UseAny(Arg(i));
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallDerivedConstructorVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    // Pre-call: the call scratch plus the compiled-code guard bitfield. Post-call:
    // JumpIfNotEcmaObject needs two concurrent scratch registers on arm64 (hclass
    // plus objectType) but only one on x64. The cold throw path marshals its
    // runtime id through reserved scratch, not RA temporaries.
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(3);  // 3: arm64: two concurrent check scratches plus the vertex-level scratch
#else
    SetTemporariesNeeded(2);  // 2: x64 scratch registers (see comment above)
#endif
    UseRegister(Arg(TARGET_INDEX));
    UseAny(Arg(NEW_TARGET_INDEX));
    // this is the undefined placeholder, pure call-argument forwarding: nothing
    // reads it after the embedded call (the derived normalization only tests the
    // result), so unlike the base variant any location is fine.
    UseAny(Arg(THIS_INDEX));
    for (uint32_t i = FIRST_ARG_INDEX; i < GetInputCount(); i++) {
        UseAny(Arg(i));
    }
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallCommonStubVertex::SetValueLocationConstraints()
{
    // Define return value in x0/rax (C calling convention)
    DefineAsFixed(this, 0);

    SetCommonStubArgConstraints(this, GetArgCount());
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallBaseConstructorSpreadVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    // Runtime-argc variant of CallBaseConstructor. Concurrency: the vertex keeps
    // scratch/length/elements three RA temporaries live through the call
    // preparation, and the element copy loop acquires index/elem two more on top
    // (the count register is still live as the undefined-fill counter), peaking
    // at five. Post-call the JumpIfNotEcmaObject tail needs the same
    // two-on-arm64/one-on-x64 as the non-spread variant, on top of the
    // vertex-level scratch held across the call for the slot-loaded select.
    SetTemporariesNeeded(5);
    UseRegister(Arg(TARGET_INDEX));
    UseAny(Arg(NEW_TARGET_INDEX));
    // this must live in a spill slot, same contract as CallBaseConstructor: the
    // not-object arm of the inline result select reads it after the embedded call
    // and the deopt bundle references the same slot as BASE_CONSTRUCTOR_THIS_INDEX.
    UseSlot(Arg(THIS_INDEX));
    UseAny(Arg(FUNC_INDEX));
    // The array feeds the length/elements loads and the copy loop; a register keeps
    // the loop setup to two loads.
    UseRegister(Arg(ARRAY_INDEX));
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallDerivedConstructorSpreadVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    // Same pre-call concurrency as the base spread variant (three vertex
    // temporaries plus the copy loop's two); post-call JumpIfNotEcmaObject as
    // the non-spread variant.
    SetTemporariesNeeded(5);
    UseRegister(Arg(TARGET_INDEX));
    UseAny(Arg(NEW_TARGET_INDEX));
    // this is the undefined placeholder, pure call-argument forwarding.
    UseAny(Arg(THIS_INDEX));
    UseAny(Arg(FUNC_INDEX));
    UseRegister(Arg(ARRAY_INDEX));
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallBaseConstructorForwardAllArgsVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    // Runtime-argc variant of CallBaseConstructor with the frame as the
    // argument source. Concurrency mirrors the spread variant with one fewer
    // live pre-call register (no elements pointer): scratch (the undefined-fill
    // counter) and the user-argc temporary stay live through the frame-copy
    // loop, which acquires index/elem two more on top (srcBase a third on
    // arm64); the full frame argc rides the ARGC input register, not a
    // temporary. Post-call JumpIfNotEcmaObject needs two-on-arm64/one-on-x64.
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(5);
#else
    SetTemporariesNeeded(4);
#endif
    UseRegister(Arg(TARGET_INDEX));
    UseAny(Arg(NEW_TARGET_INDEX));
    // this must live in a spill slot, same contract as CallBaseConstructor: the
    // not-object arm of the inline result select reads it after the embedded call
    // and the deopt bundle references the same slot as BASE_CONSTRUCTOR_THIS_INDEX.
    UseSlot(Arg(THIS_INDEX));
    UseRegister(Arg(ARGC_INDEX));
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void CallDerivedConstructorForwardAllArgsVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    // Same pre-call concurrency as the base forward-all-args variant; post-call
    // JumpIfNotEcmaObject as the non-spread variant.
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(5);
#else
    SetTemporariesNeeded(4);
#endif
    UseRegister(Arg(TARGET_INDEX));
    UseAny(Arg(NEW_TARGET_INDEX));
    // this is the undefined placeholder, pure call-argument forwarding.
    UseAny(Arg(THIS_INDEX));
    UseRegister(Arg(ARGC_INDEX));
    UseLazyDeoptFrameSlots(static_cast<LazyDeoptimizableMixin *>(this));
}

void LineStringLoadElementVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(STRING_INDEX));
    UseRegister(Arg(ELEMENT_INDEX));
    UseRegister(Arg(LENGTH_AND_FLAGS_INDEX));
}

void DeoptIfReferenceNotEqualVertex::SetValueLocationConstraints()
{
    SetCompareInputConstraints(this, Condition::NOT_EQUAL, TryGetTaggedConstant(GetInput(LEFT_INDEX)),
                               TryGetTaggedConstant(GetInput(RIGHT_INDEX)));
}

void DeoptIfHClassMismatchVertex::SetValueLocationConstraints()
{
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: for actual hclass
#endif
    UseRegister(Arg(RECEIVER_INDEX));
}

void DeoptIfHClassNotInVertex::SetValueLocationConstraints()
{
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: for actual hclass
#endif
    UseRegister(Arg(RECEIVER_INDEX));
}

void DeoptIfPrototypeChangedVertex::SetValueLocationConstraints()
{
    SetTemporariesNeeded(2);  // 2: traversed object/hclass and compressed-load scratch
    UseRegister(Arg(RECEIVER_INDEX));
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfTaggedConditionVertex::SetValueLocationConstraints()
{
    SetCompareInputConstraints(this, GetCondition(), TryGetTaggedConstant(GetInput(LEFT_INDEX)),
                               TryGetTaggedConstant(GetInput(RIGHT_INDEX)));
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfInt32ConditionVertex::SetValueLocationConstraints()
{
    SetCompareInputConstraints(this, GetCondition(), TryGetInt32Constant(GetInput(LEFT_INDEX)),
                               TryGetInt32Constant(GetInput(RIGHT_INDEX)));
}

void DeoptIfFloat64ConditionVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
    UseEagerDeoptFrameSlots(this);
}
void DeoptIfNotNumberVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: for tag mask bits
#endif
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfNotBooleanVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfNotBigIntVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: for object type
#endif
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfNotUndefinedOrNullVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfNotHeapObjectVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: for heap-object tag bits
#endif
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfNotJSHClassVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: for loaded hclass
#endif
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfArrayBufferDetachedVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(RECEIVER_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: hclass bitfield and data pointer
#endif
    UseEagerDeoptFrameSlots(this);
}

void DeoptIfCOWElementsVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(ELEMENTS_INDEX));
    UseEagerDeoptFrameSlots(this);
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: object type
#endif
}

void DeoptIfElementsUnstableVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(RECEIVER_INDEX));
    UseEagerDeoptFrameSlots(this);
    SetTemporariesNeeded(1);
}
void DeoptVertex::SetValueLocationConstraints()
{
    for (uint32_t i = 0, n = GetInputCount(); i < n; i++) {
        UseSlot(Arg(i));
    }
    UseEagerDeoptFrameSlots(this);
}

// ========================================= Slow Value Opcode =========================================

void LoadTaggedFromAddressVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
}

void LoadI32FromAddressVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
}

void LoadI64FromAddressVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
}

void LoadF64FromAddressVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
}

void LoadExceptionVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
}

void LoadGlueTaggedFieldVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
}

void LoadGlueI32FieldVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
}

void LoadTaggedFieldVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
}

void LoadAsObjectFromCompressedFieldVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
}

void LoadInt32FieldVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
}

void LoadTaggedElementVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(ELEMENTS_INDEX));
    auto index = TryGetInt32Constant(GetInput(INDEX_INDEX));
    if (index && ArkSteedAssembler::TryGetTaggedElementOffset(*index)) {
        UseAny(Arg(INDEX_INDEX));
    } else {
        UseRegister(Arg(INDEX_INDEX));
    }
}

void LoadSingleCharTableElementVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    auto index = TryGetInt32Constant(GetInput(CHAR_CODE_INDEX));
    if (index && ArkSteedAssembler::TryGetTaggedElementOffset(*index)) {
        UseAny(Arg(CHAR_CODE_INDEX));
    } else {
        UseRegister(Arg(CHAR_CODE_INDEX));
    }
    SetTemporariesNeeded(1);
}

void TypedArrayIntLoadElementVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(RECEIVER_INDEX));
    const auto index = TryGetInt32Constant(GetInput(ELEMENT_INDEX));
    if (ArkSteedAssembler::TryGetScaledElementOffset(index, TypedArrayElementShift(GetElementType()))) {
        UseAny(Arg(ELEMENT_INDEX));
    } else {
        UseRegister(Arg(ELEMENT_INDEX));
    }
    UseRegister(Arg(STORAGE_INDEX));
    SetTemporariesNeeded(2);  // 2: data-pointer and element-load scratches
}

void TypedArrayDoubleLoadElementVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(RECEIVER_INDEX));
    const auto index = TryGetInt32Constant(GetInput(ELEMENT_INDEX));
    if (ArkSteedAssembler::TryGetScaledElementOffset(index, TypedArrayElementShift(GetElementType()))) {
        UseAny(Arg(ELEMENT_INDEX));
    } else {
        UseRegister(Arg(ELEMENT_INDEX));
    }
    UseRegister(Arg(STORAGE_INDEX));
    SetTemporariesNeeded(2);  // 2: data-pointer and element-load scratches
}

void LoadFunctionPrototypeVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(FUNCTION_INDEX));
    SetTemporariesNeeded(1);
}

void LoadPrototypeFromNonJSProxyObjectVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
#ifdef USE_COMPRESSED_POINTER
    // The PROTOTYPE_OFFSET load goes through LoadCanonicalFromCompressedField (the value
    // can be a heap object or Null and escapes in canonical form), which consumes one RA
    // temporary (plus one arch scratch, outside this budget) from the regalloc-provided pool.
    SetTemporariesNeeded(1);
#endif
}

void HasInPrototypeChainVertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
    UseAndClobberRegister(Arg(OBJECT_INDEX));
    UseRegister(Arg(PROTOTYPE_INDEX));
    UseAndClobberRegister(Arg(DEPTH_INDEX));
    SetTemporariesNeeded(3);  // 3: current object, hclass address and type check value
}

void LoadPrototypeHolderByHClassVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(RECEIVER_INDEX));
    SetTemporariesNeeded(2);  // 2: current hclass and expected hclass (marker load scratch)
}

void ConvertHoleToUndefinedVertex::SetValueLocationConstraints()
{
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
    UseRegister(Arg(VALUE_INDEX));
}

void LoadHClassAddressVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(OBJECT_INDEX));
    SetTemporariesNeeded(1);
}

void StoreTaggedToAddressVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(OBJECT_INDEX));
    auto constant = TryGetTaggedConstant(GetInput(VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        UseAny(Arg(VALUE_INDEX));
    } else {
        UseRegister(Arg(VALUE_INDEX));
    }
}

void StoreI32ToAddressVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(OBJECT_INDEX));
    auto constant = TryGetInt32Constant(GetInput(VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        UseAny(Arg(VALUE_INDEX));
    } else {
        UseRegister(Arg(VALUE_INDEX));
    }
}

void StoreI64ToAddressVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(OBJECT_INDEX));
    UseRegister(Arg(VALUE_INDEX));
}

void StoreF64ToAddressVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(OBJECT_INDEX));
    UseRegister(Arg(VALUE_INDEX));
}

void StoreTaggedFieldVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(OBJECT_INDEX));
    auto constant = TryGetTaggedConstant(GetInput(VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        UseAny(Arg(VALUE_INDEX));
    } else {
        UseRegister(Arg(VALUE_INDEX));
    }
}

void StoreTaggedFieldWithBarrierVertex::SetValueLocationConstraints()
{
    SetTemporariesNeeded(2);  // 2: object and value region scratch registers
    UseRegister(Arg(OBJECT_INDEX));
    UseRegister(Arg(VALUE_INDEX));
}

void StoreTaggedElementVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(OBJECT_INDEX));
    auto index = TryGetInt32Constant(GetInput(INDEX_INDEX));
    auto offset = index ? ArkSteedAssembler::TryGetTaggedElementOffset(*index) : std::nullopt;
    if (offset) {
        UseAny(Arg(INDEX_INDEX));
    } else {
        UseRegister(Arg(INDEX_INDEX));
    }
    auto constant = TryGetTaggedConstant(GetInput(VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        UseAny(Arg(VALUE_INDEX));
    } else {
        UseRegister(Arg(VALUE_INDEX));
    }
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(offset ? 0 : 1);
#else
    SetTemporariesNeeded(0);
#endif
}

void StoreTaggedElementWithBarrierVertex::SetValueLocationConstraints()
{
    // Write-barrier stub ABI (glue-first, glue installed by the write-barrier
    // emitter): object lands on C parameter 1 and value on C parameter 3
    UseFixed(Arg(OBJECT_INDEX), static_cast<uint32_t>(ArkSteedAssembler::GetParameterRegister(1).Code()));
    const auto index = TryGetInt32Constant(GetInput(INDEX_INDEX));
    if (ArkSteedAssembler::TryGetTaggedElementBarrierOffset(index)) {
        UseAny(Arg(INDEX_INDEX));
    } else {
        UseRegister(Arg(INDEX_INDEX));
    }
    // 3: value parameter slot of the write-barrier stub
    UseFixed(Arg(VALUE_INDEX), static_cast<uint32_t>(ArkSteedAssembler::GetParameterRegister(3).Code()));
    // 2: byteOffset parameter slot, doubles as the element-address scratch
    RequireSpecificTemporary(this, ArkSteedAssembler::GetParameterRegister(2));
    SetTemporariesNeeded(1);
}

void StoreIntTypedArrayElementVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(RECEIVER_INDEX));
    const auto index = TryGetInt32Constant(GetInput(INDEX_INDEX));
    if (ArkSteedAssembler::TryGetScaledElementOffset(index, TypedArrayElementShift(GetType()))) {
        UseAny(Arg(INDEX_INDEX));
    } else {
        UseRegister(Arg(INDEX_INDEX));
    }
    UseRegister(Arg(VALUE_INDEX));
    // 1: on-heap data-pointer scratch; 2: off-heap adds the backing-offset scratch
    SetTemporariesNeeded(OnHeap::IsOnHeap(onHeapMode_) ? 1 : 2);
}

void StoreFloatTypedArrayElementVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(RECEIVER_INDEX));
    const auto index = TryGetInt32Constant(GetInput(INDEX_INDEX));
    if (ArkSteedAssembler::TryGetScaledElementOffset(index, TypedArrayElementShift(GetType()))) {
        UseAny(Arg(INDEX_INDEX));
    } else {
        UseRegister(Arg(INDEX_INDEX));
    }
    UseRegister(Arg(VALUE_INDEX));
    // 2: base and byteOffset scratches; 3: off-heap adds the backing offset
    SetTemporariesNeeded(OnHeap::IsOnHeap(onHeapMode_) ? 2 : 3);
    SetDoubleTemporariesNeeded(1);
}
void StoreSharedFieldWithBarrierVertex::SetValueLocationConstraints()
{
    SetTemporariesNeeded(2);  // 2: object and value region scratch registers
    UseRegister(Arg(OBJECT_INDEX));
    UseRegister(Arg(VALUE_INDEX));
}

void TransitionHClassWithBarrierVertex::SetValueLocationConstraints()
{
    SetTemporariesNeeded(2);  // 2: object and HClass region scratch registers
    UseRegister(Arg(OBJECT_INDEX));
    UseRegister(Arg(HCLASS_INDEX));
}

void EnsureWritableElementsVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(ELEMENTS_INDEX));
    UseRegister(Arg(OBJECT_INDEX));
    DefineSameAsFirst(this);
    SetTemporariesNeeded(1);
}

void PrepareSharedStoreFieldVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    SetTemporariesNeeded(1);
    SetRuntimeStubArgConstraints(this, GetArgCount());
    UseLazyDeoptFrameSlots(this);
}

void EnsurePropertiesCapacityVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    SetTemporariesNeeded(2);  // 2: properties and length
    SetCommonStubArgConstraints(this, GetArgCount());
    UseLazyDeoptFrameSlots(this);
}

void InitializeEmptyObjectVertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
    for (uint32_t index = 0; index < NUM_INPUTS; ++index) {
        UseRegister(Arg(index));
    }
    SetTemporariesNeeded(1);
}

void GetObjectSizeFromHClassVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(HCLASS_INDEX));
}

void IsObjSizeTrackingInProgressVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(HCLASS_INDEX));
    SetTemporariesNeeded(1);
}

void InitializeEmptyObjectWithSizeVertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
    for (uint32_t index = 0; index < NUM_INPUTS; ++index) {
        UseRegister(Arg(index));
    }
    // The fill loop walks [JSObject::SIZE, size) with a work/end pointer pair;
    // the fill value arrives in a register.
    SetTemporariesNeeded(2);
}

void InitializeObjectWithBufferVertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
    for (uint32_t index = 0; index < NUM_INPUTS; ++index) {
        UseRegister(Arg(index));
    }
    SetTemporariesNeeded(1);
}

void StoreInt32FieldVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(STORE_TARGET_INDEX));
    auto constant = TryGetInt32Constant(GetInput(VALUE_INDEX));
    if (constant && ArkSteedAssembler::CanStoreConstant(*constant)) {
        UseAny(Arg(VALUE_INDEX));
    } else {
        UseRegister(Arg(VALUE_INDEX));
    }
}

void StoreDoubleFieldVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(STORE_TARGET_INDEX));
    UseRegister(Arg(VALUE_INDEX));
}

void StoreInt32FieldWithRepVertex::SetValueLocationConstraints()
{
    SetTemporariesNeeded(2);  // 2: tag and expected tag
    UseRegister(Arg(STORE_TARGET_INDEX));
    UseRegister(Arg(VALUE_INDEX));
    UseEagerDeoptFrameSlots(this);
}

void StoreDoubleFieldWithRepVertex::SetValueLocationConstraints()
{
    SetTemporariesNeeded(2);  // 2: tag and expected tag
    UseRegister(Arg(STORE_TARGET_INDEX));
    UseRegister(Arg(VALUE_INDEX));
    UseEagerDeoptFrameSlots(this);
}

void StoreTaggedFieldByHClassVertex::SetValueLocationConstraints()
{
    SetTemporariesNeeded(3);  // 3: HClass dispatch and write-barrier scratch registers
    UseRegister(Arg(OBJECT_INDEX));
    UseRegister(Arg(VALUE_INDEX));
    UseEagerDeoptFrameSlots(this);
}

void StoreEnvSlotVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(ENV_INDEX));
    UseRegister(Arg(VALUE_INDEX));
}

void SetValueWithBarrierVertex::SetValueLocationConstraints()
{
    // Write-barrier stub ABI (glue-first, glue installed by the write-barrier
    // emitter): object lands on C parameter 1 and value on C parameter 3
    UseFixed(Arg(OBJECT_INDEX), static_cast<uint32_t>(ArkSteedAssembler::GetParameterRegister(1).Code()));
    // 3: value parameter slot of the write-barrier stub
    UseFixed(Arg(VALUE_INDEX), static_cast<uint32_t>(ArkSteedAssembler::GetParameterRegister(3).Code()));
}

void TaggedIntToI32Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void CheckedTaggedIntToI32Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: tag mask bits
#endif
}

void CheckedTaggedStringVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(INPUT_INDEX));
    DefineSameAsFirst(this);
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: hclass type-range check
#endif
}

void I32ConditionCheckVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    SetCompareInputConstraints(this, GetCondition(), TryGetInt32Constant(GetInput(LEFT_INDEX)),
                               TryGetInt32Constant(GetInput(RIGHT_INDEX)));
}

void I64ConditionCheckVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    SetCompareInputConstraints(this, GetCondition(), TryGetInt64Constant(GetInput(LEFT_INDEX)),
                               TryGetInt64Constant(GetInput(RIGHT_INDEX)));
}

void F64ConditionCheckVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
}

void Float64ToBooleanVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(1);
}

void TaggedNumberToBooleanVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);  // 2: scratch registers for the tagged-number boolean decode
    UseEagerDeoptFrameSlots(this);
}

void NumberToBooleanVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);
}

void DoubleToBooleanVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);
}

void StringToBooleanVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(1);
}

void TaggedDoubleToBooleanVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);  // 2: scratch registers for the tagged-double boolean decode
    UseEagerDeoptFrameSlots(this);
}

void TaggedEqualVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    SetCompareInputConstraints(this, Condition::EQUAL, TryGetTaggedConstant(GetInput(LEFT_INDEX)),
                               TryGetTaggedConstant(GetInput(RIGHT_INDEX)));
}

void TaggedNotEqualVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    SetCompareInputConstraints(this, Condition::NOT_EQUAL, TryGetTaggedConstant(GetInput(LEFT_INDEX)),
                               TryGetTaggedConstant(GetInput(RIGHT_INDEX)));
}

void StringEqualVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    SetCommonStubArgConstraints(this, GetInputCount());
}

void I32AddWithOverflowVertex::SetValueLocationConstraints()
{
    SetInt32ArithmeticConstraints(this, true, true);
}

void I32SubWithOverflowVertex::SetValueLocationConstraints()
{
    SetInt32ArithmeticConstraints(this, false, true);
}

void I32MulWithOverflowVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
#if defined(PANDA_TARGET_AMD64)
    DefineSameAsFirst(this);
    SetTemporariesNeeded(1);
#else
    DefineAsRegister(this);
#endif
}

void I32DivWithOverflowVertex::SetValueLocationConstraints()
{
#if defined(PANDA_TARGET_AMD64)
    DefineAsFixed(this, x64::rax);
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
    RequireSpecificTemporary(this, x64::rax);
    RequireSpecificTemporary(this, x64::rdx);
#else
    DefineAsRegister(this);
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
#endif
}

void I32DivByConstWithCheckVertex::SetValueLocationConstraints()
{
#if defined(PANDA_TARGET_AMD64)
    DefineAsFixed(this, x64::rax);
    UseRegister(Arg(INPUT_INDEX));
    RequireSpecificTemporary(this, x64::rax);
    RequireSpecificTemporary(this, x64::rdx);
    RequireSpecificTemporary(this, x64::rcx);
    RequireSpecificTemporary(this, x64::r8);
#else
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    if (!ArkSteedAssembler::TryGetInt32PowerOfTwoMask(GetDivisor())) {
        SetTemporariesNeeded(1);  // 1: work scratch; dividend is preserved
    }
#endif
}

void I32AddVertex::SetValueLocationConstraints()
{
    SetInt32ArithmeticConstraints(this, true, false);
}

void I32SubVertex::SetValueLocationConstraints()
{
    SetInt32ArithmeticConstraints(this, false, false);
}

void I32MulVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(LEFT_INDEX));
    if (GetInput(RIGHT_INDEX)->Is<Int32ConstantVertex>()) {
        UseAny(Arg(RIGHT_INDEX));
    } else {
        UseRegister(Arg(RIGHT_INDEX));
    }
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

void I32DivVertex::SetValueLocationConstraints()
{
#if defined(PANDA_TARGET_AMD64)
    DefineAsFixed(this, x64::rax);
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
    RequireSpecificTemporary(this, x64::rax);
    RequireSpecificTemporary(this, x64::rdx);
#else
    DefineAsRegister(this);
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
#endif
}

void CheckedI32ModVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(LEFT_INDEX));
    if (ArkSteedAssembler::TryGetInt32PowerOfTwoMask(TryGetInt32Constant(GetInput(RIGHT_INDEX)))) {
        UseAny(Arg(RIGHT_INDEX));
    } else {
        UseRegister(Arg(RIGHT_INDEX));
    }
#if defined(PANDA_TARGET_AMD64)
    RequireSpecificTemporary(this, x64::rax);
    RequireSpecificTemporary(this, x64::rdx);
#endif
}

void I32BitwiseBinaryVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(LEFT_INDEX));
    if (RightInputIsConstant()) {
        UseAny(Arg(RIGHT_INDEX));
    } else if (IsShift()) {
#if defined(PANDA_TARGET_AMD64)
        UseFixed(Arg(RIGHT_INDEX), x64::rcx);
#else
        UseRegister(Arg(RIGHT_INDEX));
#endif
    } else {
        UseRegister(Arg(RIGHT_INDEX));
    }
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

void CheckedNonNegativeI32ToTaggedIntVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void I32BNotVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

#if defined(PANDA_TARGET_AMD64)
#define DEFINE_I32_UNARY_WITH_OVERFLOW_RESULT_CONSTRAINT() DefineSameAsFirst(this)
#else
#define DEFINE_I32_UNARY_WITH_OVERFLOW_RESULT_CONSTRAINT() DefineAsRegister(this)
#endif

#define DEFINE_I32_UNARY_WITH_OVERFLOW_CONSTRAINTS(Name)     \
    void I32##Name##WithOverflowVertex::SetValueLocationConstraints() \
    {                                                         \
        UseRegister(Arg(VALUE_INDEX));                       \
        DEFINE_I32_UNARY_WITH_OVERFLOW_RESULT_CONSTRAINT();  \
    }

DEFINE_I32_UNARY_WITH_OVERFLOW_CONSTRAINTS(Neg)
DEFINE_I32_UNARY_WITH_OVERFLOW_CONSTRAINTS(Inc)
DEFINE_I32_UNARY_WITH_OVERFLOW_CONSTRAINTS(Dec)
#undef DEFINE_I32_UNARY_WITH_OVERFLOW_CONSTRAINTS
#undef DEFINE_I32_UNARY_WITH_OVERFLOW_RESULT_CONSTRAINT

void I32ToF64Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void I32ToI64Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void I32IncVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    DefineSameAsFirst(this);
#else
    DefineAsRegister(this);
#endif
}

void TaggedDoubleToF64Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);
}

void U32ToF64Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void TaggedNumberToF64Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);
}

void CheckedNumberToF64Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);  // 2: tag-bits and tag-constant scratches for the int/double decode
}

void CheckedF64ToI32Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetTemporariesNeeded(2);
    SetDoubleTemporariesNeeded(1);
}

void UnsafeF64ToI32Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void DoubleToInt32Vertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void I32ToUint8ClampedVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(INPUT_INDEX));
    DefineSameAsFirst(this);
}

void F64ToUint8ClampedVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(INPUT_INDEX));
    DefineAsRegister(this);
#if defined(PANDA_TARGET_ARM64)
    SetTemporariesNeeded(1);
#else
    SetTemporariesNeeded(2);
#endif
    SetDoubleTemporariesNeeded(1);
}

void DoubleToInt32CallVertex::SetValueLocationConstraints()
{
    DefineAsFixed(this, 0);
    UseFixed(Arg(INPUT_INDEX), ArkSteedDoubleRegister::FromCode(0));
}

void NumberToTaggedVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(0));
    SetTemporariesNeeded(2);
    SetDoubleTemporariesNeeded(1);
}

void F64ToTaggedDoubleVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void F64NegVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    DefineSameAsFirst(this);
#else
    DefineAsRegisterReusingInputs(this);
#endif
}

#if defined(PANDA_TARGET_ARM64)
#define DEFINE_F64_BINOP_RESULT_CONSTRAINT() DefineAsRegisterReusingInputs(this)
#else
#define DEFINE_F64_BINOP_RESULT_CONSTRAINT() DefineSameAsFirst(this)
#endif

#define DEFINE_F64_BINOP_CONSTRAINTS(Name)       \
    void F64##Name##Vertex::SetValueLocationConstraints() \
    {                                           \
        UseRegister(Arg(LEFT_INDEX));           \
        UseRegister(Arg(RIGHT_INDEX));          \
        DEFINE_F64_BINOP_RESULT_CONSTRAINT();   \
    }

DEFINE_F64_BINOP_CONSTRAINTS(Add)
DEFINE_F64_BINOP_CONSTRAINTS(Sub)
DEFINE_F64_BINOP_CONSTRAINTS(Mul)
DEFINE_F64_BINOP_CONSTRAINTS(Div)
#undef DEFINE_F64_BINOP_CONSTRAINTS
#undef DEFINE_F64_BINOP_RESULT_CONSTRAINT

// ========================================= Control Opcode =========================================

void JumpVertex::SetValueLocationConstraints() {}

void JumpLoopVertex::SetValueLocationConstraints() {}

void BranchIfTrueVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(0));
}

void BranchIfTaggedNumberVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: tag mask bits
#endif
}

void BranchIfTaggedBooleanVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
}

void BranchIfTaggedStringVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: hclass type-range check
#endif
}

void BranchIfHClassInVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
    // 1: expected-hclass scratch; 2: adds the actual-hclass load scratch
    SetTemporariesNeeded(InputIsHClassAddress() ? 1 : 2);
}

void BranchIfInt32CompareVertex::SetValueLocationConstraints()
{
    SetCompareInputConstraints(this, GetCondition(), TryGetInt32Constant(GetInput(LEFT_INDEX)),
                               TryGetInt32Constant(GetInput(RIGHT_INDEX)));
}

void BranchIfInt64CompareVertex::SetValueLocationConstraints()
{
    SetCompareInputConstraints(this, GetCondition(), TryGetInt64Constant(GetInput(LEFT_INDEX)),
                               TryGetInt64Constant(GetInput(RIGHT_INDEX)));
}

void BranchIfFloat64CompareVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
}

void BranchIfReferenceEqualVertex::SetValueLocationConstraints()
{
    SetCompareInputConstraints(this, Condition::EQUAL, TryGetTaggedConstant(GetInput(LEFT_INDEX)),
                               TryGetTaggedConstant(GetInput(RIGHT_INDEX)));
}

void BranchIfObjectTypeVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: object type
#endif
}

void BranchIfCallableVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: hclass bitfield
#endif
}

void ReturnVertex::SetValueLocationConstraints()
{
    UseFixed(Arg(0), 0);
}

void ThrowVertex::SetValueLocationConstraints()
{
    SetRuntimeStubArgConstraints(this, GetArgCount());
}

// ========================================= Non-Value Opcode =========================================

void BranchIfTaggedHeapObjectVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
#if defined(PANDA_TARGET_AMD64)
    SetTemporariesNeeded(1);  // 1: heap-object tag bits
#endif
}

void BranchIfJSConstructorFunctionVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
    // 1 : JumpIfNotJSConstructorFunction chains hclass -> bitfield -> type through one RA temporary on every platform.
    SetTemporariesNeeded(1);
}

void BranchIfNewTargetHClassReadyVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
    // JumpIfNewTargetHClassNotReady keeps the loaded proto-or-hclass slot live while
    // the hclass checks chain through a second RA temporary on every platform.
    SetTemporariesNeeded(2);  // 2 : See above
}

void BranchIfBaseVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
    // 2 : JumpIfConstructorIsBase acquires two RA temporaries (method pointer + function kind).
    SetTemporariesNeeded(2);
}

void BranchIfFastSpreadArrayVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(VALUE_INDEX));
    UseRegister(Arg(GLOBAL_ENV_INDEX));
    // JumpIfNotFastSpreadArray holds hclass/bitfield/scratch three RA temporaries
    // across its checks and JumpIfNotTaggedHeapObject takes one more on top.
    SetTemporariesNeeded(4);
}

void GapMoveVertex::SetValueLocationConstraints()
{
    UNREACHABLE();
}

void ConstantGapMoveVertex::SetValueLocationConstraints()
{
    UNREACHABLE();
}

void PhiVertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
}

void I32ToTaggedIntVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
}

void I64ToTaggedIntVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(INPUT_INDEX));
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

void U32ToTaggedNumberVertex::SetValueLocationConstraints()
{
    DefineAsRegister(this);
    UseRegister(Arg(INPUT_INDEX));
    SetDoubleTemporariesNeeded(1);
}

void TaggedToRawI64Vertex::SetValueLocationConstraints()
{
    DefineSameAsFirst(this);
    UseRegister(Arg(INPUT_INDEX));
}

void I64AddVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

void I64SubVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

void I64ShiftLeftVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(INPUT_INDEX));
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

void I64ShiftRightLogicalVertex::SetValueLocationConstraints()
{
    UseRegister(Arg(INPUT_INDEX));
#if defined(PANDA_TARGET_ARM64)
    DefineAsRegisterReusingInputs(this);
#else
    DefineSameAsFirst(this);
#endif
}

void I64BitwiseBinaryVertex::SetValueLocationConstraints()
{
    DefineAsRegisterReusingInputs(this);
    UseRegister(Arg(LEFT_INDEX));
    UseRegister(Arg(RIGHT_INDEX));
    auto right = TryGetInt64Constant(GetInput(RIGHT_INDEX));
    if (right && ArkSteedAssembler::CanUseLogicalImmediate(static_cast<uint64_t>(*right))) {
        UseAny(Arg(RIGHT_INDEX));
    } else {
        auto left = TryGetInt64Constant(GetInput(LEFT_INDEX));
        if (left && ArkSteedAssembler::CanUseLogicalImmediate(static_cast<uint64_t>(*left))) {
            UseAny(Arg(LEFT_INDEX));
        }
    }
}

namespace {
#define HAS_COMMON_MIXIN(Field, _) +std::is_base_of_v<Field##Mixin, VertexT>

template <class VertexT>
struct DumpCommonHelper {
    static constexpr int COMMON_COUNT = COMMON_MIXINS_LIST(HAS_COMMON_MIXIN) +
                                        std::is_base_of_v<EagerDeoptimizableMixin, VertexT> +
                                        std::is_base_of_v<LazyDeoptimizableMixin, VertexT>;

    static constexpr bool HAS_COMMON = static_cast<bool>(COMMON_COUNT);

    static void Dump(std::ostream &out, const VertexT *vertex)
    {
        if constexpr (std::is_base_of_v<CommonStubIDMixin, VertexT>) {
            out << "  " << kungfu::CommonStubCSigns::GetName(vertex->GetCommonStubID());
        }
        if constexpr (std::is_base_of_v<RuntimeStubIDMixin, VertexT>) {
            out << "  " << kungfu::RuntimeStubCSigns::GetRTName(vertex->GetRuntimeStubID());
        }
        if constexpr (std::is_base_of_v<ConditionMixin, VertexT>) {
            out << "  cc = " << ConditionName(vertex->GetCondition());
        }
        if constexpr (std::is_base_of_v<OffsetMixin, VertexT>) {
            out << "  offset = " << vertex->GetOffset();
        }
        if constexpr (std::is_base_of_v<EagerDeoptimizableMixin, VertexT>) {
            out << "  bpc = " << vertex->GetBytecodeOffset();
        }
        if constexpr (std::is_base_of_v<LazyDeoptimizableMixin, VertexT>) {
            if (vertex->HasLazyDeoptFrameState()) {
                out << "  bpc = " << vertex->GetBytecodeOffset();
            }
        }
    }
};

#undef HAS_COMMON_MIXIN

template <class VertexT>
struct DumpExtraHelper {
    static constexpr bool HAS_EXTRA = false;
};

#define DUMP_EXTRA(Type)                                                                        \
    template <>                                                                                 \
    struct DumpExtraHelper<Type##Vertex> {                                                      \
        static constexpr bool HAS_EXTRA = true;                                                 \
        static void Dump(std::ostream &out, const Type##Vertex *vertex);                        \
    };                                                                                          \
    void DumpExtraHelper<Type##Vertex>::Dump(std::ostream &out, const Type##Vertex *vertex)

DUMP_EXTRA(Int32Constant)
{
    int32_t value = vertex->GetValue();
    uint32_t uValue = static_cast<uint32_t>(value);
    out << "  value = " << value << " (0x" << std::hex << uValue << ')' << std::dec;
}

DUMP_EXTRA(Int64Constant)
{
    int64_t value = vertex->GetValue();
    uint64_t uValue = static_cast<uint64_t>(value);
    out << "  value = " << value << " (0x" << std::hex << uValue << ')' << std::dec;
}

DUMP_EXTRA(Float64Constant)
{
    double value = vertex->GetValue();
    out << "  value = " << value << " (0x" << std::hex << value << ')' << std::dec;
}

DUMP_EXTRA(TaggedConstant)
{
    JSTaggedType rawValue = vertex->GetValue();
    JSTaggedValue value(rawValue);
    out << "  value = 0x" << std::hex << rawValue << std::dec << " (";

    if (value.IsInt()) {
        out << "tagged int: " << value.GetInt() << ')';
        return;
    }
    if (value.IsDouble()) {
        out << "tagged double: " << value.GetDouble() << ')';
        return;
    }
    switch (rawValue) {
        case JSTaggedValue::VALUE_UNDEFINED:
            out << "tagged undefined)";
            return;
        case JSTaggedValue::VALUE_NULL:
            out << "tagged null)";
            return;
        case JSTaggedValue::VALUE_TRUE:
            out << "tagged true)";
            return;
        case JSTaggedValue::VALUE_FALSE:
            out << "tagged false)";
            return;
        case JSTaggedValue::VALUE_HOLE:
            out << "tagged hole)";
            return;
        case JSTaggedValue::VALUE_EXCEPTION:
            out << "tagged exception)";
            return;
        default:
            break;
    }
    if (value.IsObject()) {
        out << "tagged heap object)";
        return;
    }
    out << "unknown)";
}

DUMP_EXTRA(InitialValue)
{
    out << "  frameSlot = " << vertex->GetFrameSlotIndex();
}

DUMP_EXTRA(Call)
{
    out << "  actualArgc = " << vertex->GetActualArgc();
}

DUMP_EXTRA(CallNewObjRangeBase)
{
    out << "  actualArgc = " << vertex->GetActualArgc();
    if (vertex->UsesCommonStub()) {
        out << "  commonStub = ArkSteedCallConstructorBody";
        return;
    }
    if (vertex->HasKnownExpectedParameterCount()) {
        out << "  expectedParameterCount = " << vertex->GetExpectedParameterCount() << "  argumentPreparation = "
            << (vertex->GetActualArgc() == vertex->GetExpectedParameterCount() ? "fixed" : "dynamic");
    } else {
        out << "  expectedParameterCount = unknown  argumentPreparation = dynamic";
    }
}

DUMP_EXTRA(CallNewObjRangeDerived)
{
    out << "  actualArgc = " << vertex->GetActualArgc();
    if (vertex->UsesCommonStub()) {
        out << "  commonStub = ArkSteedCallConstructorBody";
        return;
    }
    if (vertex->HasKnownExpectedParameterCount()) {
        out << "  expectedParameterCount = " << vertex->GetExpectedParameterCount() << "  argumentPreparation = "
            << (vertex->GetActualArgc() == vertex->GetExpectedParameterCount() ? "fixed" : "dynamic");
    } else {
        out << "  expectedParameterCount = unknown  argumentPreparation = dynamic";
    }
}

DUMP_EXTRA(CallKnownJSFunction)
{
    out << "  actualArgc = " << vertex->GetActualArgc()
        << ", expectedArgc = " << vertex->GetExpectedArgc()
        << ", callCount = " << vertex->GetCallCount();
}

DUMP_EXTRA(CallKnownBuiltin)
{
    const char *entryName = "native-cpp";
    if (vertex->UsesFastStub()) {
        entryName = "fast-stub";
    } else if (vertex->UsesFastStubWithArgv()) {
        entryName = "fast-stub-with-argv";
    }
    out << "  actualArgc = " << vertex->GetActualArgc()
        << "  builtin = " << kungfu::BuiltinsStubCSigns::GetBuiltinName(vertex->GetBuiltinId())
        << "  entry = " << entryName
        << "  reservedCallSlotCount = " << vertex->GetReservedCallSlotCount()
        << "  source = feedback";
}

DUMP_EXTRA(CallSelf)
{
    out << "  actualArgc = " << vertex->GetActualArgc()
        << "  expectedParameterCount = " << vertex->GetExpectedParameterCount()
        << "  reservedCallSlotCount = " << vertex->GetReservedCallSlotCount();
}

DUMP_EXTRA(DeoptIfReferenceNotEqual)
{
    out << "  type = " << static_cast<int>(vertex->GetDeoptType());
}

DUMP_EXTRA(DeoptIfNotJSHClass)
{
    out << "  type = " << static_cast<int>(vertex->GetDeoptType());
}

DUMP_EXTRA(DeoptIfHClassMismatch)
{
    out << "  expected = heap#" << vertex->GetExpectedHClassHandleIndex();
}

DUMP_EXTRA(HasInPrototypeChain)
{
    out << "  bpc = " << vertex->GetBytecodeOffset();
}

DUMP_EXTRA(DeoptIfHClassNotIn)
{
    out << "  expected = [";
    for (uint32_t i = 0; i < vertex->GetExpectedHClassCount(); ++i) {
        if (i != 0) {
            out << ", ";
        }
        out << "heap#" << vertex->GetExpectedHClassHandleIndex(i);
    }
    out << ']';
}

DUMP_EXTRA(DeoptIfPrototypeChanged)
{
    out << std::boolalpha;
    out << "  checkProtoChangeMarker = " << vertex->ShouldCheckProtoChangeMarker()
        << ", checkNotPrototype = " << vertex->ShouldCheckNotPrototype();
    out << std::noboolalpha;
}

DUMP_EXTRA(DeoptIfInt32Condition)
{
    out << "  type = " << static_cast<int>(vertex->GetDeoptType());
}

DUMP_EXTRA(Deopt)
{
    out << "  type = " << static_cast<int>(vertex->GetDeoptType());
}

DUMP_EXTRA(LoadPrototypeHolderByHClass)
{
    out << "  depth = " << vertex->GetHolderDepth() << "  prototypes = [";
    for (uint32_t i = 0; i < vertex->GetHolderDepth(); ++i) {
        if (i != 0) {
            out << ", ";
        }
        out << "heap#" << vertex->GetExpectedHClassHandleIndex(i);
    }
    out << "]";
}

DUMP_EXTRA(PrepareSharedStoreField)
{
    out << "  handlerInfo = 0x" << std::hex << vertex->GetHandlerInfo() << std::dec;
}

DUMP_EXTRA(EnsurePropertiesCapacity)
{
    out << "  fieldIndex = " << vertex->GetFieldIndex();
}

DUMP_EXTRA(InitializeEmptyArray)
{
    out << "  objectSize = " << vertex->GetObjectSize();
}

DUMP_EXTRA(I64ShiftLeft)
{
    out << "  shift = " << vertex->GetShift();
}

DUMP_EXTRA(InitializeArrayWithBuffer)
{
    out << "  objectSize = " << vertex->GetObjectSize();
}

DUMP_EXTRA(InitializeEmptyObject)
{
    out << "  objectSize = " << vertex->GetObjectSize();
}

DUMP_EXTRA(InitializeObjectWithBuffer)
{
    const auto& info = vertex->GetInfo();
    out << "  objectSize = " << info.objectSize << "  fieldCount = " << info.fieldCount << "  fieldConstants = [";
    for (uint32_t i = 0; i < info.fieldCount; ++i) {
        out << (i == 0 ? "" : ", ") << info.fieldValues[i];
    }
    out << "]";
}

DUMP_EXTRA(StoreTaggedFieldByHClass)
{
    out << "  numCases = " << vertex->GetCases().size()
        << "  value_kind = " << WriteBarrierValueKindName(vertex->GetValueKind());
    for (uint32_t i = 0; i < vertex->GetCases().size(); ++i) {
        const StoreTaggedFieldByHClassCase &storeCase = vertex->GetCases()[i];
        out << "  case[" << i << "] = { hclass = heap#" << storeCase.expectedHClassHandleIndex
            << ", offset = " << storeCase.fieldOffset
            << ", storage = " << (storeCase.propertiesArray ? "properties" : "in-object") << " }";
    }
}

DUMP_EXTRA(StoreTaggedFieldWithBarrier)
{
    out << "  value_kind = " << WriteBarrierValueKindName(vertex->GetValueKind());
}

DUMP_EXTRA(StoreSharedFieldWithBarrier)
{
    out << "  value_kind = " << WriteBarrierValueKindName(vertex->GetValueKind());
}

DUMP_EXTRA(I32DivByConstWithCheck)
{
    out << "  divisor = " << vertex->GetDivisor() << "  magic = " << vertex->GetMagic()
        << "  shift = " << vertex->GetShift();
}

DUMP_EXTRA(I32BitwiseBinary)
{
    out << "  kind = " << IntBitwiseKindName(vertex->GetKind());
}

DUMP_EXTRA(NumberToBoolean)
{
    out << "  true_if_truthy = " << vertex->IsTrueIfNonZero();
}

DUMP_EXTRA(DoubleToBoolean)
{
    out << "  true_if_truthy = " << vertex->IsTrueIfNonZero();
}

DUMP_EXTRA(StringToBoolean)
{
    out << "  true_if_truthy = " << vertex->IsTrueIfNonZero();
}

DUMP_EXTRA(BranchIfHClassIn)
{
    out << "  expected = [";
    for (uint32_t i = 0; i < vertex->GetExpectedHClassCount(); ++i) {
        if (i != 0) {
            out << ", ";
        }
        out << "heap#" << vertex->GetExpectedHClassHandleIndex(i);
    }
    out << "]";
}

DUMP_EXTRA(BranchIfObjectType)
{
    CString name = JSHClass::DumpJSType(vertex->GetExpectedType());
    out << "  expected = " << name;
}

DUMP_EXTRA(GapMove)
{
    out << "-> " << vertex->GetTarget().GetRegisterCode();
}

DUMP_EXTRA(ConstantGapMove)
{
    out << "-> " << vertex->GetTarget().GetRegisterCode();
}

#undef DUMP_EXTRA
}  // namespace

void Vertex::Dump(std::ostream &out, bool withColors) const
{
    out << FormatVertexLabel(this) << ":  ";
    WITH_ANSI_COLOR_SCOPE(BrightRed(out, withColors))
    {
        out << OpcodeToString(GetOpcode());
    }
    ValueRepresentation repr = GetValueRepresentation();
    if (repr != ValueRepresentation::NONE) {
        out << " [";
        WITH_ANSI_COLOR_SCOPE(BrightRed(out, withColors))
        {
            out << ValueRepresentationName(repr);
        }
        out << ']';
    }
    uint32_t n = GetInputCount();
    if (n > 0) {
        out << "  (";
        for (uint32_t i = 0; i < n; i++) {
            if (i != 0) {
                out << ", ";
            }
            out << FormatVertexLabel(GetInput(i));
        }
        out << ")";
    }

    auto doDumpFields = [&out](const auto *self) {
        using VertexT = std::remove_const_t<std::remove_pointer_t<decltype(self)>>;
        if constexpr (DumpCommonHelper<VertexT>::HAS_COMMON) {
            DumpCommonHelper<VertexT>::Dump(out, self);
        }
        if constexpr (DumpExtraHelper<VertexT>::HAS_EXTRA) {
            DumpExtraHelper<VertexT>::Dump(out, self);
        }
    };
    WITH_ANSI_COLOR_SCOPE(BrightGreen(out, withColors))
    {
        switch (GetOpcode()) {
#define CASE(Type)                                  \
            case VertexOpcode::Type:                \
                doDumpFields(Cast<Type##Vertex>()); \
                break;
            ALL_VERTEX_LIST(CASE)
#undef CASE
            default:
                break;  // No-op otherwise
        }
    }
}

std::string Vertex::Dump(bool withColors) const
{
    std::ostringstream out;
    Dump(out, withColors);
    return out.str();
}

}  // namespace panda::ecmascript::arksteed
