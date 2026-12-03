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

#ifndef ECMASCRIPT_ARKSTEED_ASSEMBLER_H
#define ECMASCRIPT_ARKSTEED_ASSEMBLER_H

#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "ecmascript/arksteed/arksteed_comment.h"
#include "ecmascript/arksteed/arksteed_condition_code.h"
#include "ecmascript/arksteed/arksteed_deopt_helper.h"
#include "ecmascript/mem/embedded_code_ref.h"
#include "ecmascript/arksteed/arksteed_regalloc_types.h"
#include "ecmascript/compiler/assembler/assembler.h"
#include "ecmascript/frames.h"
#include "ecmascript/js_hclass.h"
#include "ecmascript/js_thread.h"
#include "libpandabase/macros.h"

#if defined(PANDA_TARGET_AMD64)
#include "ecmascript/compiler/assembler/x64/assembler_x64.h"
#elif defined(PANDA_TARGET_ARM64)
#include "ecmascript/compiler/assembler/aarch64/assembler_aarch64.h"
#include "ecmascript/mem/chunk_containers.h"
#endif

namespace panda::ecmascript::arksteed {

class ArkSteedDisassembler;
class Graph;
class ArkSteedAssembler;
class TemporaryRegisterScope;
enum class IntBitwiseKind : uint8_t;
class TemporaryTaggedRegister;

#if defined(PANDA_TARGET_AMD64)
constexpr x64::Register X64_SCRATCH_REGISTER = ARKSTEED_EAGER_DEOPT_ENTRY_TARGET_REGISTER;
constexpr x64::DoubleRegister X64_SCRATCH_DOUBLE_REGISTER = x64::xmm15;
static_assert(!GetAllocatableGeneralRegisters().Has(X64_SCRATCH_REGISTER));
static_assert(!GetAllocatableDoubleRegisters().Has(X64_SCRATCH_DOUBLE_REGISTER));
#elif defined(PANDA_TARGET_ARM64)
constexpr aarch64::Register kScratchRegister = ARKSTEED_EAGER_DEOPT_ENTRY_TARGET_REGISTER;
constexpr aarch64::Register kScratchRegister2 = ARKSTEED_EAGER_DEOPT_ENTRY_GLUE_REGISTER;
constexpr aarch64::DoubleRegister kScratchDoubleRegister = aarch64::d30;
constexpr aarch64::DoubleRegister kScratchDoubleRegister2 = aarch64::d31;
// x16 carries the shared-entry address, x17 carries the current glue and lr carries the JIT continuation PC.
static_assert(!GetAllocatableGeneralRegisters().Has(kScratchRegister));
static_assert(!GetAllocatableGeneralRegisters().Has(kScratchRegister2));
static_assert(!GetAllocatableDoubleRegisters().Has(kScratchDoubleRegister));
static_assert(!GetAllocatableDoubleRegisters().Has(kScratchDoubleRegister2));
#endif

// =============================================================================
// ArkSteedAssembler - Platform-agnostic assembler interface
// =============================================================================

class ArkSteedAssembler {
public:
    ArkSteedAssembler(Chunk *chunk, JSThread *compilerThread);
    ~ArkSteedAssembler();

    // =========================================================================
    // Register Move Operations
    // =========================================================================

#if defined(PANDA_TARGET_AMD64)
    using MemoryOperand = x64::Operand;
    static constexpr int NUM_ARG_REGISTERS = 6;
    static constexpr ArkSteedRegister CALLEE_TARGET_REGISTER = x64::r12;
    static constexpr ArkSteedRegister CALLEE_CONTEXT_REGISTER = x64::rbx;
    // Holds glue_addr for the whole execution of ArkSteed code: loaded by the
    // SteedCall* trampolines, excluded from allocation, preserved across calls
    // (SysV callee-saved). Matches the GHC interpreter and eager-deopt glue
    // registers, so entering deopt needs no reload.
    static constexpr ArkSteedRegister GLUE_ROOT_REGISTER = x64::r13;
#elif defined(PANDA_TARGET_ARM64)
    using MemoryOperand = aarch64::MemoryOperand;
    static constexpr int NUM_ARG_REGISTERS = 8;
    static constexpr ArkSteedRegister CALLEE_TARGET_REGISTER = aarch64::x20;
    static constexpr ArkSteedRegister CALLEE_CONTEXT_REGISTER = aarch64::x19;
    // Same contract as the x64 glue root register. x28 is AAPCS64 callee-saved;
    // x18 is caller-saved and therefore unusable for this purpose.
    static constexpr ArkSteedRegister GLUE_ROOT_REGISTER = aarch64::x28;
#endif
    static_assert(!GetAllocatableGeneralRegisters().Has(GLUE_ROOT_REGISTER));
    static constexpr ArkSteedRegister GetParameterRegister(int i);
    inline void LoadGlue(ArkSteedRegister dst);
    inline void LoadStubEntry(ArkSteedRegister dst, kungfu::RuntimeStubCSigns::ID stubId);
    inline void LoadStubEntry(ArkSteedRegister dst, kungfu::CommonStubCSigns::ID stubId);

    static constexpr int FRAME_SLOT_SIZE = 8;

    inline MemoryOperand GetStackSlot(const AllocatedState &operand);
    inline MemoryOperand ToMemOperand(const InstructionOperand &operand);

    // Get memory operand for C calling convention stack argument slot (SP-relative)
    inline MemoryOperand GetCallArgSlot(int32_t slotIndex);
    void LoadCallArgv(ArkSteedRegister dst);
    // Reserves the aligned frame and writes its first two Word64 slots.
    void ReserveCallArgSlotsWithHeader(int32_t slotCount, int32_t first, int32_t second);

    void StoreCallArg(ArkSteedRegister reg, int32_t slotIndex);
    // sp[slotIndex] <- first;   sp[slotIndex + 1] <- second
    void StoreCallArgPair(ArkSteedRegister first, ArkSteedRegister second, int32_t slotIndex);
    void StoreCallArgPair(ArkSteedDoubleRegister first, ArkSteedDoubleRegister second, int32_t slotIndex);
    // first <- sp[slotIndex];   second <- sp[slotIndex + 1]
    void LoadCallArgPair(ArkSteedRegister first, ArkSteedRegister second, int32_t slotIndex);
    void LoadCallArgPair(ArkSteedDoubleRegister first, ArkSteedDoubleRegister second, int32_t slotIndex);
    bool TryCopyCallArgPair(const InstructionOperand &first, const InstructionOperand &second, int32_t firstCallSlot);
    // Fills one call-arg slot pair with undefined (falls back to two stores).
    void FillCallArgPairWithUndefined(int32_t firstSlot);
    void ReserveCallArgSlots(int32_t slotCount);
    void FreeCallArgSlots(int32_t slotCount);
    void ReserveCallArgSlots(ArkSteedRegister slotCount);
    void FreeCallArgSlots(ArkSteedRegister slotCount);
    void RestoreStackPointerToFrameBottom(Graph *graph);
    void PushUndefinedForSteedCall(ArkSteedRegister fillSlotCount, uint32_t userArgc);
    // Runtime-argc variant: fills the `fillSlotCount` call-arg slots ending at
    // slot `lastIndex` (inclusive, pre-summed by the caller as
    // firstOptionalSlot - 1 + fillSlotCount — x86 addressing allows a single
    // index register) with undefined, so a callee expecting more arguments
    // than the spread provided reads well-formed values. Both registers are
    // decremented in the loop and left at (base-1, 0) on exit.
    void PushUndefinedForSteedSpreadCall(ArkSteedRegister fillSlotCount, ArkSteedRegister lastIndex);
    // Copies `length` tagged elements from the TaggedArray backing `elements`
    // into consecutive call-arg slots starting at slot `firstUserArgSlot` (the
    // steed layout passes argc + NUM_MANDATORY_JSFUNC_ARGS = 4, the trampoline
    // layout passes argc + argv + NUM_MANDATORY = 5), mapping holes to undefined
    // (sound under the BranchIfFastSpreadArray guardians bit). `length` is
    // preserved; `elements` may be clobbered (it is advanced past the TaggedArray
    // header on arm64 and is dead after the copy).
    void CopySpreadElementsToCallArgSlots(ArkSteedRegister elements, ArkSteedRegister length,
                                          int32_t firstUserArgSlot);
    // Copies `length` tagged values from the current frame's incoming user
    // arguments (the LoadActualArgument source area, fp-relative) into
    // consecutive call-arg slots starting at slot `firstUserArgSlot`. Frame
    // slots hold no holes, so no undefined mapping is needed. `length` is
    // preserved; no inputs are clobbered.
    void CopyCallerArgsToCallArgSlots(ArkSteedRegister length, int32_t firstUserArgSlot);
    void PrepareSteedCalleeContext(ArkSteedRegister target, ArkSteedRegister codeEntry);

    inline int32_t GetFramePointerOffsetForStackSlot(int32_t slotIndex, MachineRepresentation rep) const
    {
        // to do: refactor
        constexpr int32_t kTaggedSlot0OffsetFromFp = -4 * FRAME_SLOT_SIZE;  // -4: 4 slots below fp for frame header
        if (rep == MachineRepresentation::Tagged) {
            return kTaggedSlot0OffsetFromFp - slotIndex * FRAME_SLOT_SIZE;
        } else {
            const int32_t kUntaggedSlot0OffsetFromFp =
                kTaggedSlot0OffsetFromFp - static_cast<int32_t>(taggedStackSlots_) * FRAME_SLOT_SIZE;
            return kUntaggedSlot0OffsetFromFp - slotIndex * FRAME_SLOT_SIZE;
        }
    }

    void Move(ArkSteedRegister dst, ArkSteedRegister src);
    void Move(ArkSteedRegister dst, int32_t immediate);
    void Move(ArkSteedRegister dst, int64_t immediate);
    void Move(ArkSteedRegister dst, uint64_t immediate);
    void Move(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister src);
    void Move(ArkSteedDoubleRegister dst, double immediate);
    void Move(ArkSteedDoubleRegister dst, double immediate, ArkSteedRegister scratch);
    void Move(ArkSteedDoubleRegister dst, ArkSteedRegister src);
    void Move(ArkSteedRegister dst, ArkSteedDoubleRegister src);

    template <typename Dest, typename Source>
    inline void MoveRepr(MachineRepresentation repr, Dest dst, Source src);

    void LoadTaggedValue(ArkSteedRegister dst, uint64_t taggedValue);
    void MoveEmbeddedTagged(ArkSteedRegister dst, uint32_t handleIndex);
    void FinalizeEmbeddedRefs();

    const std::vector<EmbeddedCodeRefReloc> &GetEmbeddedRefRelocations() const
    {
        return embeddedRefRelocations_;
    }

    // =========================================================================
    // Memory Operations
    // =========================================================================

    void LoadField(ArkSteedRegister dst, ArkSteedRegister base, int32_t offset);
    TemporaryTaggedRegister LoadFromCompressedField(ArkSteedRegister dst, ArkSteedRegister base, int32_t offset);
    // One-step canonical form of LoadFromCompressedField: loads the 4-byte value zero
    // extended (a special value is already the canonical constant) and ORs in the heap
    // high bits only when the compressed tag says heap object, so the result is a plain
    // register usable as a general tagged value. Use this when the consumer cannot prove
    // the slot holds a heap object (vertex contracts requiring canonical tagged output);
    // do not load and convert in two steps. The lowering is per-arch: arm64 encodes
    // COMPRESSED_HIGH_BIT_MASK as a logical immediate (single-instruction heap-base
    // capture); x64 has no AND imm64 and materializes the mask (Movabs + AND).
    ArkSteedRegister LoadCanonicalFromCompressedField(ArkSteedRegister dst, ArkSteedRegister base, int32_t offset);
    // One-step form of LoadFromCompressedField for slots statically known to hold a heap
    // object: the raw decompressed value already is the canonical tagged pointer, so no
    // special-value normalization is emitted. Use only when the slot cannot hold a special value.
    ArkSteedRegister LoadAsObjectFromCompressedField(ArkSteedRegister dst, ArkSteedRegister base, int32_t offset);
    void LoadHClassFromObject(ArkSteedRegister dst, ArkSteedRegister object);
    void LoadObjectType(ArkSteedRegister dst, ArkSteedRegister object);
    void LoadInt32Field(ArkSteedRegister dst, ArkSteedRegister base, int32_t offset);
    void LoadUint8Field(ArkSteedRegister dst, ArkSteedRegister base, int32_t offset);
    // Return the full TaggedArray byte offset only when one direct memory access can encode it.
    static std::optional<int32_t> TryGetTaggedElementOffset(int32_t index);
    void LoadTaggedElement(ArkSteedRegister dst, ArkSteedRegister elements, ArkSteedRegister index);
#if defined(PANDA_TARGET_AMD64)
    void StoreTaggedElement(ArkSteedRegister elements, ArkSteedRegister index, ArkSteedRegister value);
    void StoreTaggedElement(ArkSteedRegister elements, ArkSteedRegister index, int32_t value);
#else
    void StoreTaggedElement(ArkSteedRegister elements, ArkSteedRegister index, int32_t value, ArkSteedRegister scratch);
#endif
    // Returns a direct byte offset for a non-negative constant index and a scaled memory operand.
    static std::optional<int32_t> TryGetScaledElementOffset(std::optional<int32_t> index, uint32_t elementShift,
                                                           int32_t headerOffset = 0);
    // The write barrier consumes a register byte offset rather than a memory immediate.
    static std::optional<int32_t> TryGetTaggedElementBarrierOffset(std::optional<int32_t> index);
    void ComputeTaggedElementByteOffset(ArkSteedRegister dst, ArkSteedRegister index);
    void StoreTaggedElement(ArkSteedRegister elements, ArkSteedRegister index, ArkSteedRegister value,
                            ArkSteedRegister scratch);
    void LoadLineStringCharCode(ArkSteedRegister dst, ArkSteedRegister string, ArkSteedRegister index,
                                ArkSteedRegister lengthAndFlags);
    void LoadTypedArrayDataPointer(ArkSteedRegister dst, ArkSteedRegister receiver, ArkSteedRegister storage,
                                   ArkSteedRegister scratch, bool isOnHeap);
    void LoadTypedArrayIntElementByIndex(ArkSteedRegister dst, ArkSteedRegister data, ArkSteedRegister index,
                                         JSType elementType);
    void LoadTypedArrayIntElementByOffset(ArkSteedRegister dst, ArkSteedRegister data, int32_t offset,
                                          JSType elementType);
    void LoadTypedArrayDoubleElementByIndex(ArkSteedDoubleRegister dst, ArkSteedRegister data, ArkSteedRegister index,
                                            ArkSteedRegister scratch, JSType elementType);
    void LoadTypedArrayDoubleElementByOffset(ArkSteedDoubleRegister dst, ArkSteedRegister data, int32_t offset,
                                             ArkSteedRegister scratch, JSType elementType);
    void StoreTypedArrayIntElement(ArkSteedRegister value, ArkSteedRegister data, ArkSteedRegister index,
                                   JSType elementType);
    // Full-width direct constant data is encoded as signed imm32 or the target zero register.
    static bool CanStoreConstant(uint64_t bits);
    void StoreField(int32_t value, ArkSteedRegister base, int32_t offset);
    void StoreField(ArkSteedRegister src, ArkSteedRegister base, int32_t offset);
    void StoreField(ArkSteedRegister src, ArkSteedRegister base, ArkSteedRegister offset);
    void StoreInt8Field(ArkSteedRegister src, ArkSteedRegister base, int32_t offset);
    void StoreInt16Field(ArkSteedRegister src, ArkSteedRegister base, int32_t offset);
    // Direct constant data requires no ordinary value register; the operation writes four bytes.
    static bool CanStoreConstant(int32_t value);
    void StoreInt32Field(int32_t value, ArkSteedRegister base, int32_t offset);
    void StoreInt32Field(ArkSteedRegister src, ArkSteedRegister base, int32_t offset);
    void StoreInt32FieldRelease(ArkSteedRegister src, ArkSteedRegister base, int32_t offset);
    // Store a full-width HClass word at the zero-offset object header with
    // release ordering.
    void StoreHeaderRelease(ArkSteedRegister src, ArkSteedRegister object);
    void StoreFloat64Field(ArkSteedDoubleRegister src, ArkSteedRegister base, int32_t offset);
    void StoreFloat32Field(ArkSteedDoubleRegister src, ArkSteedDoubleRegister scratch, ArkSteedRegister base,
                           int32_t offset);
    void LoadActualArgc(ArkSteedRegister dst);
    // Load the current frame's user argument at a zero-based dynamic index.
    void LoadActualArgument(ArkSteedRegister dst, ArkSteedRegister index, ArkSteedRegister scratch);

    void LoadFloat64(ArkSteedDoubleRegister dst, MemoryOperand srcOp);
    void StoreFloat64(MemoryOperand dstOp, ArkSteedDoubleRegister src);
    void StoreFloat64Constant(MemoryOperand dstOp, double immediate, ArkSteedRegister scratchGPR,
                              ArkSteedDoubleRegister scratchFPR);
    void ConvertInt32ToDouble(ArkSteedDoubleRegister dst, ArkSteedRegister src);

    // =========================================================================
    // Arithmetic Operations
    // =========================================================================

    void Add(ArkSteedRegister dst, ArkSteedRegister src);
    void Add(ArkSteedRegister dst, int32_t immediate);
    void Add(ArkSteedRegister dst, int64_t immediate);
    void Add(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    // Encodes a Float64 as a tagged value with a canonical NaN on tag overflow.
    // Preserves the input and may clobber an assembler scratch register and flags.
    void EncodeTaggedDouble(ArkSteedRegister dst, ArkSteedDoubleRegister input);
    // Decodes tagged double bits. tagMarkScratch holds TAG_MARK on entry and may be overwritten.
    void DecodeTaggedDouble(ArkSteedRegister dst, ArkSteedRegister value, ArkSteedRegister tagMarkScratch);
    void Sub(ArkSteedRegister dst, ArkSteedRegister src);
    void Sub(ArkSteedRegister dst, int32_t immediate);
    void Sub(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void SignExtendInt32ToInt64(ArkSteedRegister dst, ArkSteedRegister src);
    static bool CanUseAddSubImmediate(int32_t value);
    // Immediate forms allow a separate result; the checked forms set signed-overflow flags.
    void Int32Add(ArkSteedRegister dst, ArkSteedRegister src, int32_t immediate, bool setFlags);
    void Int32Sub(ArkSteedRegister dst, ArkSteedRegister src, int32_t immediate, bool setFlags);
    void Int32Add(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Int32Add(ArkSteedRegister dst, ArkSteedRegister left, int32_t immediate);
    void Int32Sub(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Int32Sub(ArkSteedRegister dst, ArkSteedRegister left, int32_t immediate);
    void Int32Mul(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32Mul(ArkSteedRegister dst, int32_t immediate);
    void Int32Mul(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Int32Mul(ArkSteedRegister dst, ArkSteedRegister left, int32_t immediate);
    void Int32MulWide(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Int32MulHigh(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    // Writes a signed Int32 product and branches on overflow or negative zero.
    // The exit state must not depend on dst. May clobber flags and assembler scratch.
    // ARM64 requires dst distinct from left and right; its slow path uses assembler scratch,
    // not a node temporary.
    // x64 requires dst == left and uses one node temporary.
    void Int32MulWithOverflow(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right,
                              Label *overflowExit, Label *negativeZeroExit);
    // Returns divisor - 1 for a supported positive power of two greater than one.
    static std::optional<int32_t> TryGetInt32PowerOfTwoMask(std::optional<int32_t> divisor);
    // Writes the signed Int32 quotient or branches on negative zero or a fractional result.
    // ARM64 requires dst distinct from dividend; its power-of-two path uses no node temporaries,
    // and its general path uses one.
    // x64 uses RAX (dst), RDX, RCX and R8. Only negative divisors have negativeZeroExit.
    // Flags and temporary registers are clobbered.
    void Int32DivByConstWithCheck(ArkSteedRegister dst, ArkSteedRegister dividend, int32_t divisor, int32_t magic,
                                 uint32_t shift, Label *negativeZeroExit, Label *notIntExit);
    void Int32Div(ArkSteedRegister dst, ArkSteedRegister dividend, ArkSteedRegister divisor);
    // Writes the signed quotient or branches for zero divisor, overflow, a fraction, or negative zero.
    // ARM64 borrows an assembler scratch. x64 requires RAX (dst) and RDX. Flags are clobbered.
    void CheckedInt32Div(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right,
                         Label *divideZeroExit, Label *overflowExit, Label *notIntExit, Label *negativeZeroExit);
    // Checks overflow and optionally rejects zero before a signed Int32 unary operation.
    // The exit state must not depend on dst. May clobber flags and assembler scratch.
    void Int32UnaryWithOverflow(ArkSteedRegister dst, ArkSteedRegister input,
                                void (ArkSteedAssembler::*operation)(ArkSteedRegister, ArkSteedRegister),
                                bool checkZero, Label *deoptExit);
    void Int32DivAndRemainder(ArkSteedRegister quotient, ArkSteedRegister remainder, ArkSteedRegister dividend,
                              ArkSteedRegister divisor);
    void PositiveInt32Mod(ArkSteedRegister dst, ArkSteedRegister dividend, ArkSteedRegister divisor);
    // Writes the signed Int32 remainder or branches for zero divisor, INT_MIN % -1, or negative zero.
    // A supported power-of-two mask replaces the right register and the two divisor checks.
    // The general path uses assembler scratch on ARM64 and fixed RAX/RDX on x64. Flags are clobbered.
    void CheckedInt32Mod(ArkSteedRegister dst, ArkSteedRegister left, std::optional<ArkSteedRegister> right,
                         std::optional<int32_t> mask, Label *divideZeroExit, Label *overflowExit,
                         Label *negativeZeroExit);
    void Int32ToFloat64(ArkSteedDoubleRegister dst, ArkSteedRegister src);
    void Uint32ToFloat64(ArkSteedDoubleRegister dst, ArkSteedRegister src);
    void Float64Add(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister src);
    void Float64Add(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister left, ArkSteedDoubleRegister right);
    void Float64Sub(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister src);
    void Float64Sub(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister left, ArkSteedDoubleRegister right);
    void Float64Mul(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister src);
    void Float64Mul(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister left, ArkSteedDoubleRegister right);
    void Float64Div(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister src);
    void Float64Div(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister left, ArkSteedDoubleRegister right);
    void Float64Neg(ArkSteedDoubleRegister dst, ArkSteedDoubleRegister src);
    void CompareFloat64(ArkSteedDoubleRegister left, ArkSteedDoubleRegister right);
    void TruncateFloat64ToInt32(ArkSteedRegister dst, ArkSteedDoubleRegister src);
    bool TryConvertFloat64ToInt32(ArkSteedRegister dst, ArkSteedDoubleRegister src);
    void TruncateFloat64ToInt32OrSlow(ArkSteedRegister dst, ArkSteedDoubleRegister src, Label *slow);
#if defined(PANDA_TARGET_ARM64)
    void RoundFloat64ToNearestInt32(ArkSteedRegister dst, ArkSteedDoubleRegister src, ArkSteedDoubleRegister scratch);
#endif
    void Word64And(ArkSteedRegister dst, ArkSteedRegister src);

    // =========================================================================
    // Bitwise Operations
    // =========================================================================

    static bool CanUseLogicalImmediate(uint64_t bits);
    // Three-operand forms support result aliasing with either register input.
    void And(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Or(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    // Immediate forms require CanUseLogicalImmediate and preserve the full 64-bit mask.
    void And(ArkSteedRegister dst, ArkSteedRegister src, int64_t immediate);
    void Or(ArkSteedRegister dst, ArkSteedRegister src, int64_t immediate);
    void Or(ArkSteedRegister dst, int32_t immediate);
    void Or(ArkSteedRegister dst, int64_t immediate);
    void Or(ArkSteedRegister dst, ArkSteedRegister src);
    void TestTagBits(ArkSteedRegister value, uint64_t mask);
    void And(ArkSteedRegister dst, int32_t immediate);
    void And(ArkSteedRegister dst, int64_t immediate);
    void And(ArkSteedRegister dst, ArkSteedRegister src);
    // Computes dst &= src and sets the zero condition for the resulting word.
    // Other condition flags are unspecified; neither register is a temporary.
    void AndSetZeroCondition(ArkSteedRegister dst, ArkSteedRegister src);
    // Uses a signed 32-bit immediate mask at the destination register's operand width.
    void AndSetZeroCondition(ArkSteedRegister dst, int32_t immediate);
    void AndSetZeroCondition(ArkSteedRegister dst, int64_t immediate);
    void Lsr(ArkSteedRegister dst, uint32_t shift);
    void ExtractBitField(ArkSteedRegister dst, uint32_t startBit, uint32_t bitWidth);
    void ShiftRightLogical(ArkSteedRegister dst, uint32_t shift);
    void ShiftLeft(ArkSteedRegister dst, uint32_t shift);
    void ShiftRightLogical(ArkSteedRegister dst, ArkSteedRegister src, uint32_t shift);
    void ShiftLeft(ArkSteedRegister dst, ArkSteedRegister src, uint32_t shift);
    void ShiftRightLogical32(ArkSteedRegister dst, uint32_t shift);
    void MoveBitMask32(ArkSteedRegister dst, ArkSteedRegister bitIndex);
    void Int32Neg(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32Inc(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32Dec(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32BNot(ArkSteedRegister dst);
    void Int32BNot(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32And(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32And(ArkSteedRegister dst, int32_t immediate);
    void Int32Or(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32Or(ArkSteedRegister dst, int32_t immediate);
    void Int32Xor(ArkSteedRegister dst, ArkSteedRegister src);
    void Int32Xor(ArkSteedRegister dst, int32_t immediate);
    void Int32ShiftLeft(ArkSteedRegister dst, uint32_t shift);
    void Int32ShiftLeftByRegister(ArkSteedRegister dst, ArkSteedRegister shift);
    void Int32ShiftRightLogical(ArkSteedRegister dst, uint32_t shift);
    void Int32ShiftRightLogicalByRegister(ArkSteedRegister dst, ArkSteedRegister shift);
    void Int32ShiftRightArithmetic(ArkSteedRegister dst, uint32_t shift);
    void Int32ShiftRightArithmeticByRegister(ArkSteedRegister dst, ArkSteedRegister shift);
#if defined(PANDA_TARGET_ARM64)
    void Int32And(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Int32And(ArkSteedRegister dst, ArkSteedRegister left, int32_t immediate);
    void Int32Or(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Int32Or(ArkSteedRegister dst, ArkSteedRegister left, int32_t immediate);
    void Int32Xor(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister right);
    void Int32Xor(ArkSteedRegister dst, ArkSteedRegister left, int32_t immediate);
    void Int32ShiftLeft(ArkSteedRegister dst, ArkSteedRegister left, uint32_t shift);
    void Int32ShiftLeftByRegister(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister shift);
    void Int32ShiftRightLogical(ArkSteedRegister dst, ArkSteedRegister left, uint32_t shift);
    void Int32ShiftRightLogicalByRegister(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister shift);
    void Int32ShiftRightArithmetic(ArkSteedRegister dst, ArkSteedRegister left, uint32_t shift);
    void Int32ShiftRightArithmeticByRegister(ArkSteedRegister dst, ArkSteedRegister left, ArkSteedRegister shift);
    void SetTaggedBoolean(ArkSteedRegister dst, Condition condition);
#endif
    void Int32BitwiseBinary(ArkSteedRegister dst, ArkSteedRegister left, int32_t right, IntBitwiseKind kind);
    bool TryJumpOnZeroCompare(ArkSteedRegister value, Condition condition, Label *target, bool isInt32);

    // =========================================================================
    // Comparison Operations
    // =========================================================================

    // True guarantees a direct immediate comparison with the specified operand width.
    static bool CanUseCompareImmediate(int32_t value);
    static bool CanUseCompareImmediate(int64_t value);
    static bool CanUseCompareImmediate(uint64_t bits);

    void Compare(ArkSteedRegister lhs, ArkSteedRegister rhs);
    void CompareInt32(ArkSteedRegister lhs, ArkSteedRegister rhs);
    void Compare(ArkSteedRegister lhs, int32_t immediate);
    void Compare(ArkSteedRegister lhs, int64_t immediate);
    void CompareTaggedTrue(ArkSteedRegister value);
    void CompareInt32(ArkSteedRegister lhs, int32_t immediate);
    void CompareField(ArkSteedRegister base, int32_t offset, ArkSteedRegister rhs);

    // =========================================================================
    // Control Flow
    // =========================================================================

    void Jump(Label *target);
#if defined(PANDA_TARGET_AMD64)
    void Jump(ArkSteedRegister target);
#endif
    void JumpIf(Condition condition, Label *target);
    // Branches on a single set bit. The input is a disposable temporary and flags are unspecified.
    void BranchOnBitSet(ArkSteedRegister value, uint32_t bit, Label *ifTrue, bool trueFallsThrough,
                        Label *ifFalse, bool falseFallsThrough);
    // Reads value, may clobber scratch and flags, and branches to target on failure.
    // scratch is caller-owned and must not alias value.
    void JumpIfNotTaggedInt(ArkSteedRegister value, ArkSteedRegister scratch, Label *target);
    // Sets the zero condition according to the tagged-number mask.
    void TestTaggedNumber(ArkSteedRegister value);
    // Falls through on success and branches to deopt on failure.
    void CheckTaggedNumber(ArkSteedRegister value, Label *deopt);
    // Checks a tagged receiver's HClass.
    void CheckHClass(ArkSteedRegister receiver, uint32_t expectedHandleIndex, Label *deopt);
    // Checks that a tagged receiver's HClass matches at least one expected candidate.
    void CheckHClassIn(ArkSteedRegister receiver, const uint32_t *expectedHandleIndices, uint32_t count,
                       Label *deopt);
    // Checks the receiver's stable-elements bit. Uses one node temporary.
    void CheckStableElements(ArkSteedRegister receiver, Label *deopt);
    void JumpIfNotTaggedHeapObject(ArkSteedRegister value, Label *target);
    // Caller-supplied scratch must not alias value; acquires no RA temporaries.
    void JumpIfNotTaggedHeapObject(ArkSteedRegister value, ArkSteedRegister scratch, Label *target);
    void JumpIfNotStrongHeapObject(ArkSteedRegister value, Label *target);
    void JumpIfNotECMAObject(ArkSteedRegister value, Label *target);
    void JumpIfNotJSFunction(ArkSteedRegister value, Label *target);
    // Rejects non-JSFunction objects and class constructors in one HClass bitfield load.
    void JumpIfNotNonClassJSFunction(ArkSteedRegister value, Label *target);
    void JumpIfNotEcmaObject(ArkSteedRegister value, Label *target);
    void JumpIfNotJSConstructorFunction(ArkSteedRegister value, Label *target);
    void JumpIfNewTargetHClassNotReady(ArkSteedRegister value, Label *target);
    void JumpIfConstructorIsBase(ArkSteedRegister jsFunc, Label *target);
    // The spread fast path is length-capped: both spread call arms size their
    // machine-stack slot reservation from the elements backing's length with
    // no sp check at the call site (the cross-tier call convention), so the
    // admission rejects longer arrays to the runtime slow path, which
    // materializes the argv buffer on the heap under its own stack checks.
    static constexpr int32_t MAX_FAST_SPREAD_ELEMENTS = 100;
    // Precondition: `value` and `globalEnv` must be valid tagged pointers (the
    // first check only rejects non-heap-object `value`s before the hclass load).
    // Admits exactly the arrays whose spread materialization is a tagged-slot
    // copy and whose elements backing holds at most MAX_FAST_SPREAD_ELEMENTS
    // slots; the consumers must map holes to undefined (sound under the
    // ArrayElementsGuardians bit checked here). With checkHoles, any hole in
    // the copied range (the array length) is additionally rejected to the
    // runtime slow path, which resolves it through the prototype chain instead.
    void JumpIfNotFastSpreadArray(ArkSteedRegister value, ArkSteedRegister globalEnv, Label *target, bool checkHoles);
    void JumpIfStoreArraySpreadNotAdmitted(ArkSteedRegister array, ArkSteedRegister value,
                                           ArkSteedRegister globalEnv, Label *target);
    void JumpIfClassConstructor(ArkSteedRegister jsFunc, Label *target);
    void JumpIfFunctionNotCompiled(ArkSteedRegister jsFunc, Label *target);
    void Bind(Label *label);
#if defined(PANDA_TARGET_ARM64)
    // Zero branches preserve flags and participate in label and veneer management.
    void JumpIfZero(ArkSteedRegister value, Label *target);
    void JumpIfNotZero(ArkSteedRegister value, Label *target);
    // Supports unbound or distant targets even across a long emission interval.
    void JumpOnInt32Sign(ArkSteedRegister value, bool negative, Label *target);
    void TestAndBranchIfZero(ArkSteedRegister value, int32_t bit, Label *target);
    void TestAndBranchIfNotZero(ArkSteedRegister value, int32_t bit, Label *target);
    void CheckCodePools(bool precedingCodeCanFallThrough, size_t protectedCodeSize = 0U);
    void FinalizeVeneers();
#endif
    inline void Branch(Condition condition, Label *ifTrue, bool fallthroughWhenTrue, Label *ifFalse,
                       bool fallthroughWhenFalse);

    // =========================================================================
    // Allocation
    // =========================================================================

    // Work registers are supplied by the caller; these helpers acquire no RA temporaries.
    // Runtime-mode checks preserve glue and clobber temp.
    void FillTaggedFields(ArkSteedRegister object, uint32_t startOffset, uint32_t endOffset, ArkSteedRegister value);
    void InitializeObjectHeader(ArkSteedRegister glue, ArkSteedRegister object, ArkSteedRegister temp);
    void InitializeArrayFields(ArkSteedRegister glue, ArkSteedRegister object, uint32_t objectSize,
                               ArkSteedRegister value);
    inline void JumpIfCMSGCEnabled(Label* target);
    inline void JumpIfCMCGCEnabled(ArkSteedRegister glue, ArkSteedRegister temp, Label* target);
    inline void JumpIfHeapSamplingActive(ArkSteedRegister glue, ArkSteedRegister temp, Label* target);

    // =========================================================================
    // Call/Return
    // =========================================================================

    void Call(ArkSteedRegister target);
    void Call(Label *target);
    inline void CallRuntime(kungfu::RuntimeStubCSigns::ID runtimeId);
    inline void CallTrampoline(kungfu::RuntimeStubCSigns::ID stubId);
    inline void CallNativeBuiltinTrampoline(ArkSteedRegister nativeCode);
    inline void CallNGCRuntime(kungfu::RuntimeStubCSigns::ID runtimeId);
    inline void CallCommonStub(kungfu::CommonStubCSigns::ID stubId);
    inline void LoadBuiltinStubEntry(ArkSteedRegister dst, ArkSteedRegister glue, uint32_t builtinId);
    void ReturnWithPendingException();
    // Branch to target if no pending exception exists in JSThread.
    void BranchIfNoPendingException(Label *target);
    // Branch to target if a pending exception exists in JSThread (condition
    // inverted w.r.t. BranchIfNoPendingException; glue policy stays in sync).
    void BranchIfPendingException(Label *target);
    void LoadAndClearPendingException(ArkSteedRegister dst, ArkSteedRegister glue);
    void Return();

    // =========================================================================
    // Deoptimization
    // =========================================================================

    void CallDeoptHandler(kungfu::DeoptType deoptType);
    // Restores the normal ArkSteed cold-block link/alignment state before the GC-capable overflow path.
    void NormalizeEagerDeoptOverflowLink();
    // Calls the global no-GC entry while preserving the fixed-exit return PC.
    void CallArkSteedDeoptimizationEntry();

    // =========================================================================
    // Stack Operations
    // =========================================================================

    void Push(ArkSteedRegister reg);
    void Pop(ArkSteedRegister reg);
    void Push(ArkSteedDoubleRegister reg);
    void Pop(ArkSteedDoubleRegister reg);
    void PushAll(const ArkSteedRegList &registers);
    void PopAll(const ArkSteedRegList &registers);
    void PushAll(const ArkDoubleRegList &registers);
    void PopAll(const ArkDoubleRegList &registers);

    // =========================================================================
    // Function Prologue/Epilogue
    // =========================================================================

    void RecordCodeEntry();
    void Prologue(Graph *graph);
    void Epilogue();
    // Branches to handler when sp <= stack limit (method-entry stack check).
    void CheckStackOverflow(Label *handler, ArkSteedRegister scratch);

    // =========================================================================
    // Code Access
    // =========================================================================

    uint8_t *GetCodeBuffer();
    size_t GetCodeSize();
    uint32_t GetPcOffset() const
    {
        return static_cast<uint32_t>(assembler_.GetCurrentPosition());
    }

    void EnableComments(bool enable)
    {
        enableComments_ = enable;
    }
    void RecordComment(const char *str);
    void RecordCommentAt(uint32_t pcOffset, const char *str);
    bool IsCommentEnabled() const
    {
        return enableComments_;
    }
    CommentList &GetCommentList()
    {
        return comments_;
    }

    void Disassemble(std::ostream &os, const uint8_t *commentsData, uint32_t commentsSize);

    void SetHasFrame(bool hasFrame)
    {
        hasFrame_ = hasFrame;
    }

#ifdef JIT_ENABLE_CODE_SIGN
    void EnableCodeSign(OHOS::Security::CodeSign::JitCodeSigner *signer)
    {
        assembler_.SetTaskCodeSigner(signer);
        assembler_.SetDoCodeSign();
    }
#endif

private:
    friend class TemporaryRegisterScope;

    static bool CanStoreCallArgPair(int32_t firstCallSlot);

#if defined(PANDA_TARGET_AMD64)
    using PlatformAssembler = x64::AssemblerX64;
#elif defined(PANDA_TARGET_ARM64)
    using PlatformAssembler = aarch64::AssemblerAarch64;
    enum class AddSubImmediateOp : uint8_t {
        ADD,
        SUB,
        ADDS,
        SUBS,
    };

    void TestMask(ArkSteedRegister value, ArkSteedRegister mask);
    void TestDoubleEncodeOverflow(ArkSteedRegister raw, ArkSteedRegister encodeOffset);
    void TestInt32Mask(ArkSteedRegister value, uint32_t mask);
    aarch64::Condition ToPhysicalCondition(Condition condition) const;
    void EmitAddSubImmediate(ArkSteedRegister dst, ArkSteedRegister src, uint64_t immediate,
                             AddSubImmediateOp operation);
    static bool FitsScaledImmediateOffset(int64_t byteOffset, int64_t scale);
    static bool FitsScaledImmediateOffset(const aarch64::MemoryOperand &operand, bool is64Bit);
    aarch64::MemoryOperand MaterializeAddress(const aarch64::MemoryOperand &operand);
    void LoadRegisterWithOperand(const aarch64::Register &dst, const aarch64::MemoryOperand &src);
    void StoreRegisterWithOperand(const aarch64::Register &src, const aarch64::MemoryOperand &dst);
    void PushPair(ArkSteedRegister reg1, ArkSteedRegister reg2);
    void PopPair(ArkSteedRegister reg1, ArkSteedRegister reg2);
    void PushPair(ArkSteedDoubleRegister reg1, ArkSteedDoubleRegister reg2);
    void PopPair(ArkSteedDoubleRegister reg1, ArkSteedDoubleRegister reg2);
    static constexpr uint32_t VENEER_INSTRUCTION_SIZE = sizeof(uint32_t);  // One ARM64 instruction is 4 bytes.
    static constexpr uint32_t VENEER_DISTANCE_MARGIN = 4U * 1024U;         // Check 4 KiB before the encoding limit.
    static constexpr uint32_t EMBEDDED_LITERAL_MAX_FORWARD_DISPLACEMENT = ((1U << 18U) - 1U) * sizeof(uint32_t);
    static constexpr uint32_t EMBEDDED_LITERAL_DISTANCE_MARGIN = 4U * 1024U;
    static constexpr uint32_t EMBEDDED_LITERAL_SIZE = sizeof(JSTaggedType);
    static constexpr uint32_t EMBEDDED_LITERAL_POOL_PREFIX_RESERVE = 2U * sizeof(uint32_t);
    static bool IsVeneerBranchOrCall(uint32_t instruction);
    static bool IsVeneerConditionOrCompareBranch(uint32_t instruction);
    static bool IsVeneerTestBranch(uint32_t instruction);
    bool IsVeneerBranchInRange(uint32_t instruction, int64_t displacement) const;
    uint32_t GetVeneerBranchDeadline(uint32_t branchPc, uint32_t instruction) const;
    uint64_t GetPotentialVeneerPoolSize() const;
    void UpdateVeneerPoolCheck();
    void CheckVeneerPool(bool precedingCodeCanFallThrough, size_t protectedCodeSize);
    void RecordVeneerBranch(uint32_t branchPc, Label *target);
    void PatchVeneerBranchTarget(uint32_t branchPc, uint32_t targetPc);
    void BindVeneerLabel(Label *label);
    void UpdateEmbeddedLiteralPoolCheck(uint32_t loadOffset, size_t literalIndex);
    uint64_t GetEmbeddedLiteralPoolMaxSize() const;
    void EmitEmbeddedLiteralPool(bool precedingCodeCanFallThrough);
    bool TryJumpOnBoundBit(ArkSteedRegister value, int32_t bit, bool whenSet, Label *target);
#endif

    PlatformAssembler assembler_;
#if defined(PANDA_TARGET_ARM64)
    Chunk *chunk_;
    ChunkMap<Label *, ChunkVector<uint32_t>> veneerBranches_;
    uint32_t nextVeneerPoolCheck_ {UINT32_MAX};  // UINT32_MAX means that no pool check is pending.
    uint32_t nextEmbeddedLiteralPoolCheck_ {UINT32_MAX};
    bool emittingVeneerPool_ {false};
    bool emittingEmbeddedLiteralPool_ {false};

    struct PendingEmbeddedLiteral {
        Label label {};
        uint32_t handleIndex {0};
        std::vector<uint32_t> loadOffsets {};
    };
    std::vector<std::unique_ptr<PendingEmbeddedLiteral>> pendingEmbeddedLiterals_ {};
    std::unordered_map<uint32_t, size_t> embeddedLiteralIndexByHandle_ {};
#endif
    std::vector<EmbeddedCodeRefReloc> embeddedRefRelocations_ {};
    bool enableComments_ = false;
    bool hasFrame_ = false;
    uint32_t taggedStackSlots_ = 0;
    TemporaryRegisterScope *temporaryRegisterScope_ = nullptr;
    CommentList comments_;
    [[maybe_unused]] JSThread *compilerThread_;

    NO_COPY_SEMANTIC(ArkSteedAssembler);
    NO_MOVE_SEMANTIC(ArkSteedAssembler);
};

class TemporaryRegisterScope {
public:
    explicit TemporaryRegisterScope(ArkSteedAssembler *assembler) : assembler_(assembler)
    {
        previous_ = assembler_->temporaryRegisterScope_;
        if (previous_ != nullptr) {
            availableTemporaryGPRs_ = previous_->availableTemporaryGPRs_;
            availableTemporaryFPRs_ = previous_->availableTemporaryFPRs_;
            requiredSpecificGPRs_ = previous_->requiredSpecificGPRs_;
            requiredSpecificFPRs_ = previous_->requiredSpecificFPRs_;
            availableScratchGPRs_ = previous_->availableScratchGPRs_;
            availableScratchFPRs_ = previous_->availableScratchFPRs_;
        } else {
#if defined(PANDA_TARGET_AMD64)
            availableScratchGPRs_.Set(X64_SCRATCH_REGISTER);
            availableScratchFPRs_.Set(X64_SCRATCH_DOUBLE_REGISTER);
#elif defined(PANDA_TARGET_ARM64)
            availableScratchGPRs_.Set(kScratchRegister);
            availableScratchGPRs_.Set(kScratchRegister2);
            availableScratchFPRs_.Set(kScratchDoubleRegister);
            availableScratchFPRs_.Set(kScratchDoubleRegister2);
#endif
        }
        assembler_->temporaryRegisterScope_ = this;
    }

    ~TemporaryRegisterScope()
    {
        ASSERT(assembler_->temporaryRegisterScope_ == this);
        assembler_->temporaryRegisterScope_ = previous_;
    }

    NO_COPY_SEMANTIC(TemporaryRegisterScope);
    NO_MOVE_SEMANTIC(TemporaryRegisterScope);

    void Include(const ArkSteedRegList &registers)
    {
        ASSERT((registers - GetAllocatableGeneralRegisters()).IsEmpty());
        availableTemporaryGPRs_ |= registers;
    }

    void IncludeDouble(const ArkDoubleRegList &registers)
    {
        ASSERT((registers - GetAllocatableDoubleRegisters()).IsEmpty());
        availableTemporaryFPRs_ |= registers;
    }

    void IncludeSpecific(const ArkSteedRegList &registers)
    {
        ASSERT((registers - GetAllocatableGeneralRegisters()).IsEmpty());
        requiredSpecificGPRs_ |= registers;
    }

    void IncludeSpecificDouble(const ArkDoubleRegList &registers)
    {
        ASSERT((registers - GetAllocatableDoubleRegisters()).IsEmpty());
        requiredSpecificFPRs_ |= registers;
    }

    template <size_t N = 1>
    auto Acquire() /* -> ArkSteedRegister if N == 1, std::array<ArkSteedRegister, N> otherwise */
    {
        auto acquireFn = [this] {
            if (UNLIKELY(availableTemporaryGPRs_.IsEmpty())) {
                AbortByExhaustedGPR();
            }
            return availableTemporaryGPRs_.PopFirst();
        };
        if constexpr (N > 2) {
            return std::tuple_cat(std::make_tuple(acquireFn()), Acquire<N - 1>());
        } else if constexpr (N == 2) {
            return std::make_pair(acquireFn(), acquireFn());
        } else {
            static_assert(N == 1, "N >= 1 required.");
            return acquireFn();
        }
    }

    template <size_t N = 1>
    auto AcquireDouble() /* -> ArkSteedDoubleRegister if N == 1, std::array<ArkSteedDoubleRegister, N> otherwise */
    {
        auto acquireFn = [this] {
            if (UNLIKELY(availableTemporaryFPRs_.IsEmpty())) {
                AbortByExhaustedFPR();
            }
            return availableTemporaryFPRs_.PopFirst();
        };
        if constexpr (N > 2) {
            return std::tuple_cat(std::make_tuple(acquireFn()), AcquireDouble<N - 1>());
        } else if constexpr (N == 2) {
            return std::make_pair(acquireFn(), acquireFn());
        } else {
            static_assert(N == 1, "N >= 1 required.");
            return acquireFn();
        }
    }

    ArkSteedRegister AcquireSpecific(ArkSteedRegister reg) const
    {
        if (!requiredSpecificGPRs_.Has(reg)) {
            LOG_JIT(FATAL) << "Undeclared specific GPR temporary: " << static_cast<int32_t>(reg.Code());
        }
        return reg;
    }

    ArkSteedDoubleRegister AcquireSpecificDouble(ArkSteedDoubleRegister reg) const
    {
        if (!requiredSpecificFPRs_.Has(reg)) {
            LOG_JIT(FATAL) << "Undeclared specific FPR temporary: " << static_cast<int32_t>(reg.Code());
        }
        return reg;
    }

    bool HasScratchRegisters(uint32_t count) const
    {
        return availableScratchGPRs_.Count() >= count;
    }

    ArkSteedRegister AcquireScratch()
    {
        if (availableScratchGPRs_.IsEmpty()) {
            LOG_JIT(FATAL) << "Architecture scratch GPR pool exhausted";
        }
        return availableScratchGPRs_.PopFirst();
    }

    ArkSteedDoubleRegister AcquireDoubleScratch()
    {
        if (availableScratchFPRs_.IsEmpty()) {
            LOG_JIT(FATAL) << "Architecture scratch FPR pool exhausted";
        }
        return availableScratchFPRs_.PopFirst();
    }

private:
    [[noreturn]] static void AbortByExhaustedGPR();
    [[noreturn]] static void AbortByExhaustedFPR();

    ArkSteedAssembler *assembler_;
    TemporaryRegisterScope *previous_ = nullptr;
    ArkSteedRegList availableTemporaryGPRs_;
    ArkDoubleRegList availableTemporaryFPRs_;
    ArkSteedRegList requiredSpecificGPRs_;
    ArkDoubleRegList requiredSpecificFPRs_;
    ArkSteedRegList availableScratchGPRs_;
    ArkDoubleRegList availableScratchFPRs_;
};

// A Wrapper to hold temporary tagged value for compressed pointer
class TemporaryTaggedRegister {
public:
    TemporaryTaggedRegister() = delete;

    void JumpIfNotHeapObject(Label *target);
    void JumpIfNull(Label *target);

    ArkSteedRegister ConvertAsHeapObject();

private:
    TemporaryTaggedRegister(ArkSteedRegister reg, ArkSteedAssembler *assembler)
        : reg_(reg), assembler_(assembler) {}
    friend class ArkSteedAssembler;

    ArkSteedRegister reg_;
    ArkSteedAssembler *assembler_;
};

}  // namespace panda::ecmascript::arksteed

#endif  // ECMASCRIPT_ARKSTEED_ASSEMBLER_H
