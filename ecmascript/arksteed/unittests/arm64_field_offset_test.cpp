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

#include "ecmascript/arksteed/arksteed_assembler-inl.h"
#include "ecmascript/arksteed/arch/arm64/arksteed_assembler_arm64-inl.h"
#include "ecmascript/mem/native_area_allocator.h"
#include "ecmascript/tests/test_helper.h"
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace panda::ecmascript::arksteed {
using panda::test::BaseTestWithScope;

class ArkSteedArm64FieldOffsetTest : public BaseTestWithScope<false> {};

#if defined(PANDA_TARGET_ARM64)
namespace {
// Decoders for the instruction classes this file relies on.
constexpr uint32_t LDRB_W = 0x39400000;   // ldrb wN, [xM, #imm12]
constexpr uint32_t STRB_W = 0x39000000;   // strb wN, [xM, #imm12]
constexpr uint32_t STRH_W = 0x79000000;   // strh wN, [xM, #imm12 << 1]
constexpr uint32_t STR_S = 0xBD000000;   // str sN, [xM, #imm12 << 2]
constexpr uint32_t LDR_W = 0xB9400000;   // ldr wN, [xM, #imm12 << 2]
constexpr uint32_t STLR_W = 0x889FFC00;   // stlr wN, [xM]
constexpr uint32_t MOVZ_X = 0xD2800000;   // movz xN, #imm16, lsl #hw * 16
constexpr uint32_t MOVK_X = 0xF2800000;   // movk xN, #imm16, lsl #hw * 16
constexpr uint32_t ADD_X_IMM = 0x91000000;  // add xN, xM, #imm12 [, lsl #12]
constexpr uint32_t SUB_X_IMM = 0xD1000000;  // sub xN, xM, #imm12 [, lsl #12]
constexpr uint32_t ADD_X_EXT = 0x8B200000;  // add xD, xN, xM, uxtx (bit 21: extended form)

bool IsLdrbW(uint32_t w) { return (w & 0xFFC00000) == LDRB_W; }
bool IsStrbW(uint32_t w) { return (w & 0xFFC00000) == STRB_W; }
bool IsStrhW(uint32_t w) { return (w & 0xFFC00000) == STRH_W; }
bool IsStrS(uint32_t w) { return (w & 0xFFC00000) == STR_S; }
bool IsLdrW(uint32_t w) { return (w & 0xFFC00000) == LDR_W; }
bool IsStlrW(uint32_t w) { return (w & 0xFFFFFC00) == STLR_W; }
bool IsMovzX(uint32_t w) { return (w & 0xFF800000) == MOVZ_X; }
bool IsMovkX(uint32_t w) { return (w & 0xFF800000) == MOVK_X; }
bool IsAddXExt(uint32_t w)
{
    // option (bits 15-13) = UXTX (011), imm3 (bits 12-10) = 0
    return (w & 0xFFE0FC00) == (ADD_X_EXT | (3U << 13));
}
// add/sub xD, xN, #imm12 [, lsl #12] (64-bit, flags not updated)
bool IsAddXImm(uint32_t w) { return (w & 0xFF800000) == ADD_X_IMM; }
bool IsSubXImm(uint32_t w) { return (w & 0xFF800000) == SUB_X_IMM; }

uint32_t Rm(uint32_t w) { return (w >> 16) & 31; }
uint32_t Rn(uint32_t w) { return (w >> 5) & 31; }
uint32_t Rd(uint32_t w) { return w & 31; }
uint32_t Rt(uint32_t w) { return w & 31; }
uint32_t Imm12(uint32_t w) { return (w >> 10) & 0xFFF; }
uint32_t Imm16(uint32_t w) { return (w >> 5) & 0xFFFF; }
uint32_t Hw(uint32_t w) { return (w >> 21) & 3; }
bool Imm12Shifted(uint32_t w) { return ((w >> 22) & 1U) != 0; }

std::string Dump(const std::vector<uint32_t> &words)
{
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (uint32_t w : words) {
        out << std::setw(8) << w << ' ';
    }
    return out.str();
}

class FieldOffsetEmit {
public:
    FieldOffsetEmit() : assembler_(&chunk_, nullptr) {}

    ArkSteedAssembler &Asm()
    {
        return assembler_;
    }

    std::vector<uint32_t> Words()
    {
        const uint8_t *begin = assembler_.GetCodeBuffer();
        size_t size = assembler_.GetCodeSize();
        std::vector<uint32_t> words(size / sizeof(uint32_t));
        if (size != 0) {
            errno_t ret = memcpy_s(words.data(), words.size() * sizeof(uint32_t), begin, size);
            EXPECT_EQ(ret, EOK);
        }
        return words;
    }

private:
    NativeAreaAllocator native_;
    Chunk chunk_ {&native_};
    ArkSteedAssembler assembler_;
};

constexpr ArkSteedRegister GLUE = ArkSteedAssembler::GLUE_ROOT_REGISTER;
constexpr ArkSteedRegister DST = aarch64::x9;
constexpr ArkSteedRegister SRC = aarch64::x9;
// Fits the scaled immediate of every access granularity used below (a multiple of 4 and within
// 12 bits) and also the unscaled 9-bit immediate form.
constexpr int32_t SMALL_OFFSET = 0x54;
// The largest byte offset the 32-bit access' scaled immediate can encode.
constexpr int32_t MAX_WORD32_SCALED_BYTE_OFFSET = 0xFFF * 4;
// Inputs that exceed every scaled immediate form by construction and therefore need an explicit
// address computation.
constexpr int32_t ADD_FORM_OFFSET = 0x5000;     // fits one ADD immediate with lsl #12
constexpr int32_t MOV_FORM_OFFSET = 0x23456;    // needs movz + movk before the ADD
static_assert(ADD_FORM_OFFSET > MAX_WORD32_SCALED_BYTE_OFFSET);
static_assert(MOV_FORM_OFFSET > MAX_WORD32_SCALED_BYTE_OFFSET);

// A general-purpose register value while walking the instructions emitted before the access:
// unknown, `base + value`, or a known constant.
struct AddressValue {
    enum class Kind : uint8_t { UNKNOWN, BASE_RELATIVE, CONSTANT };
    Kind kind {Kind::UNKNOWN};
    int64_t value {0};
};

AddressValue Constant(int64_t value)
{
    return {AddressValue::Kind::CONSTANT, value};
}

AddressValue Add(const AddressValue &lhs, const AddressValue &rhs)
{
    if (lhs.kind == AddressValue::Kind::CONSTANT && rhs.kind == AddressValue::Kind::CONSTANT) {
        return Constant(lhs.value + rhs.value);
    }
    if (lhs.kind == AddressValue::Kind::BASE_RELATIVE && rhs.kind == AddressValue::Kind::CONSTANT) {
        return {AddressValue::Kind::BASE_RELATIVE, lhs.value + rhs.value};
    }
    if (lhs.kind == AddressValue::Kind::CONSTANT && rhs.kind == AddressValue::Kind::BASE_RELATIVE) {
        return {AddressValue::Kind::BASE_RELATIVE, lhs.value + rhs.value};
    }
    return {};
}

AddressValue Sub(const AddressValue &lhs, const AddressValue &rhs)
{
    if (lhs.kind == AddressValue::Kind::CONSTANT && rhs.kind == AddressValue::Kind::CONSTANT) {
        return Constant(lhs.value - rhs.value);
    }
    if (lhs.kind == AddressValue::Kind::BASE_RELATIVE && rhs.kind == AddressValue::Kind::CONSTANT) {
        return {AddressValue::Kind::BASE_RELATIVE, lhs.value - rhs.value};
    }
    return {};
}

// Walks the instructions before the final access and tracks the emitted integer operations, so
// the test checks the address that is actually computed instead of one specific instruction
// sequence. Unrelated instructions (e.g. the fcvt before a float store) are ignored.
void TrackRegisterValues(const std::vector<uint32_t> &words, uint32_t base, AddressValue (&regs)[32])
{
    regs[base] = {AddressValue::Kind::BASE_RELATIVE, 0};
    for (size_t i = 0; i + 1 < words.size(); i++) {
        uint32_t w = words[i];
        if (IsAddXImm(w) || IsSubXImm(w)) {
            if (Rd(w) == 31) {
                continue;
            }
            int64_t immediate = static_cast<int64_t>(Imm12(w)) << (Imm12Shifted(w) ? 12 : 0);
            regs[Rd(w)] = IsAddXImm(w) ? Add(regs[Rn(w)], Constant(immediate))
                                       : Sub(regs[Rn(w)], Constant(immediate));
        } else if (IsMovzX(w)) {
            if (Rd(w) != 31) {
                regs[Rd(w)] = Constant(static_cast<int64_t>(Imm16(w)) << (Hw(w) * 16U));
            }
        } else if (IsMovkX(w)) {
            if (Rd(w) != 31) {
                AddressValue &reg = regs[Rd(w)];
                if (reg.kind == AddressValue::Kind::CONSTANT) {
                    uint64_t shift = Hw(w) * 16U;
                    uint64_t value = static_cast<uint64_t>(reg.value);
                    value = (value & ~(0xFFFFULL << shift)) | (static_cast<uint64_t>(Imm16(w)) << shift);
                    reg = Constant(static_cast<int64_t>(value));
                } else {
                    reg = {};
                }
            }
        } else if (IsAddXExt(w)) {
            if (Rd(w) != 31) {
                regs[Rd(w)] = Add(regs[Rn(w)], regs[Rm(w)]);
            }
        }
    }
}

// The last emitted instruction accesses `dataReg` at `base + byteOffset`. `isOp` recognizes the
// instruction and `scale` is the byte scale of its unsigned immediate field (0 for instructions
// without an immediate offset, e.g. STLR).
void ExpectAccessTo(const std::vector<uint32_t> &words, bool (*isOp)(uint32_t), uint32_t dataReg, uint32_t base,
                    int64_t byteOffset, int64_t scale)
{
    ASSERT_FALSE(words.empty());
    uint32_t access = words.back();
    ASSERT_TRUE(isOp(access)) << std::hex << access << " words: " << Dump(words);
    EXPECT_EQ(Rt(access), dataReg);

    AddressValue regs[32] {};
    TrackRegisterValues(words, base, regs);
    const AddressValue &address = regs[Rn(access)];
    ASSERT_TRUE(address.kind == AddressValue::Kind::BASE_RELATIVE) << Dump(words);
    int64_t immediate = scale == 0 ? 0 : static_cast<int64_t>(Imm12(access)) * scale;
    EXPECT_EQ(address.value + immediate, byteOffset) << Dump(words);
}
}  // namespace

// Byte loads have the narrowest scaled form (12 bits, no shift): an offset above 4095 was
// truncated silently (e.g. 24712 into 136) and read a different field.
HWTEST_F_L0(ArkSteedArm64FieldOffsetTest, LoadUint8FieldMaterializesLargeOffset)
{
    for (int64_t offset : {static_cast<int64_t>(SMALL_OFFSET), static_cast<int64_t>(ADD_FORM_OFFSET),
                           static_cast<int64_t>(MOV_FORM_OFFSET)}) {
        SCOPED_TRACE(::testing::Message() << "offset " << offset);
        FieldOffsetEmit emit;
        emit.Asm().LoadUint8Field(DST, GLUE, static_cast<int32_t>(offset));
        ExpectAccessTo(emit.Words(), IsLdrbW, DST.GetId(), GLUE.GetId(), offset, 1);
    }
}

HWTEST_F_L0(ArkSteedArm64FieldOffsetTest, StoreInt8FieldMaterializesLargeOffset)
{
    for (int64_t offset : {static_cast<int64_t>(SMALL_OFFSET), static_cast<int64_t>(ADD_FORM_OFFSET),
                           static_cast<int64_t>(MOV_FORM_OFFSET)}) {
        SCOPED_TRACE(::testing::Message() << "offset " << offset);
        FieldOffsetEmit emit;
        emit.Asm().StoreInt8Field(SRC, GLUE, static_cast<int32_t>(offset));
        ExpectAccessTo(emit.Words(), IsStrbW, SRC.GetId(), GLUE.GetId(), offset, 1);
    }
}

HWTEST_F_L0(ArkSteedArm64FieldOffsetTest, StoreInt16FieldMaterializesLargeOffset)
{
    for (int64_t offset : {static_cast<int64_t>(SMALL_OFFSET), static_cast<int64_t>(ADD_FORM_OFFSET),
                           static_cast<int64_t>(MOV_FORM_OFFSET)}) {
        SCOPED_TRACE(::testing::Message() << "offset " << offset);
        FieldOffsetEmit emit;
        emit.Asm().StoreInt16Field(SRC, GLUE, static_cast<int32_t>(offset));
        ExpectAccessTo(emit.Words(), IsStrhW, SRC.GetId(), GLUE.GetId(), offset, 2);
    }
}

HWTEST_F_L0(ArkSteedArm64FieldOffsetTest, StoreFloat32FieldMaterializesLargeOffset)
{
    for (int64_t offset : {static_cast<int64_t>(SMALL_OFFSET), static_cast<int64_t>(ADD_FORM_OFFSET),
                           static_cast<int64_t>(MOV_FORM_OFFSET)}) {
        SCOPED_TRACE(::testing::Message() << "offset " << offset);
        FieldOffsetEmit emit;
        emit.Asm().StoreFloat32Field(aarch64::VRegister::Create(0, 64), aarch64::VRegister::Create(1, 128), GLUE,
                                     static_cast<int32_t>(offset));
        auto words = emit.Words();
        ASSERT_GE(words.size(), 2U);  // fcvt s_scratch, d_src precedes the store
        ExpectAccessTo(words, IsStrS, aarch64::v1.GetId(), GLUE.GetId(), offset, 4);
    }
}

// STLR only has the offset-0 form; a non-zero offset used to be dropped silently.
HWTEST_F_L0(ArkSteedArm64FieldOffsetTest, StoreInt32FieldReleaseReachesNonZeroOffset)
{
    for (int64_t offset : {int64_t{0}, static_cast<int64_t>(SMALL_OFFSET), static_cast<int64_t>(MOV_FORM_OFFSET)}) {
        SCOPED_TRACE(::testing::Message() << "offset " << offset);
        FieldOffsetEmit emit;
        emit.Asm().StoreInt32FieldRelease(SRC, GLUE, static_cast<int32_t>(offset));
        // STLR has no immediate-offset field, so `scale` is 0 here.
        ExpectAccessTo(emit.Words(), IsStlrW, SRC.GetId(), GLUE.GetId(), offset, 0);
    }
}

// 32-bit loads share the generic scaled/materialized path; the largest scaled offset and an
// offset that needs an explicit address computation are both covered.
HWTEST_F_L0(ArkSteedArm64FieldOffsetTest, LoadInt32FieldCoversMaxScaledAndMaterializedOffsets)
{
    for (int64_t offset : {static_cast<int64_t>(MAX_WORD32_SCALED_BYTE_OFFSET),
                           static_cast<int64_t>(MOV_FORM_OFFSET)}) {
        SCOPED_TRACE(::testing::Message() << "offset " << offset);
        FieldOffsetEmit emit;
        emit.Asm().LoadInt32Field(DST, GLUE, static_cast<int32_t>(offset));
        ExpectAccessTo(emit.Words(), IsLdrW, DST.GetId(), GLUE.GetId(), offset, 4);
    }
}
#else
// The arm64 field accessors only exist in arm64 builds.
HWTEST_F_L0(ArkSteedArm64FieldOffsetTest, NotApplicableOnThisArch)
{
    SUCCEED();
}
#endif
}  // namespace panda::ecmascript::arksteed
