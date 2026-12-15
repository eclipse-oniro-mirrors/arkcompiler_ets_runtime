/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "stringhashtruncation_fuzzer.h"

#include <cstdint>
#include <string_view>
#include <vector>

#include "common_components/base/utf_helper.h"
#include "ecmascript/ecma_handle_scope.h"
#include "ecmascript/ecma_string-inl.h"
#include "ecmascript/js_thread.h"
#include "ecmascript/napi/include/jsnapi.h"
#include "ecmascript/napi/jsnapi_helper.h"

using namespace panda;
using namespace panda::ecmascript;

namespace OHOS {
namespace {
// Input layout: [0] prefix length selector, [1] trap high byte selector, [2] trap digit selector,
// [3] mode flags, [4..] payload (digit selectors and, in raw mode, little-endian UTF-16 code units).
constexpr size_t HEADER_SIZE = 4;
constexpr uint32_t BITS_PER_BYTE = 8;
constexpr uint32_t LATIN1_MAX = 0xFF;
constexpr uint32_t NON_ASCII_START = 0x80;
constexpr uint32_t DECIMAL_FACTOR = 10;
constexpr uint32_t MAX_PREFIX_LEN = BaseString::MAX_ELEMENT_INDEX_LEN - 1;
constexpr uint16_t REPLACEMENT_CHAR = 0xFFFD;
constexpr uint16_t SURROGATE_FIRST = 0xD800;
constexpr uint16_t LEAD_SURROGATE_LAST = 0xDBFF;
constexpr uint16_t TRAIL_SURROGATE_FIRST = 0xDC00;
constexpr uint16_t SURROGATE_LAST = 0xDFFF;
constexpr uint32_t SUPPLEMENTARY_PLANE_START = 0x10000;
constexpr uint32_t SURROGATE_OFFSET_BITS = 10;
constexpr uint8_t MODE_APPEND_SUFFIX = 0x1;
constexpr uint8_t MODE_RAW_VARIANT = 0x2;
constexpr uint32_t SUFFIX_LEN_SHIFT = 2;
constexpr uint32_t SUFFIX_LEN_MASK = 0x7;
constexpr uint32_t UTF8_TWO_BYTE_START = 0x800;
constexpr uint32_t UTF8_THREE_BYTE_START = 0x10000;
constexpr uint8_t UTF8_LEAD_2BYTE = 0xC0;
constexpr uint8_t UTF8_LEAD_3BYTE = 0xE0;
constexpr uint8_t UTF8_LEAD_4BYTE = 0xF0;
constexpr uint8_t UTF8_CONT_MASK = 0x3F;
constexpr uint8_t UTF8_CONT_BASE = 0x80;
constexpr uint32_t UTF8_SHIFT_6 = 6;
constexpr uint32_t UTF8_SHIFT_12 = 12;
constexpr uint32_t UTF8_SHIFT_18 = 18;
constexpr size_t MAX_UTF8_BYTES_PER_CODE_POINT = 4;
constexpr size_t UTF8_SEQ_LEN_2 = 2;
constexpr size_t UTF8_SEQ_LEN_3 = 3;
constexpr size_t BYTES_PER_CODE_UNIT = 2;
// A surrogate pair spans 4 raw bytes (byte-index step in CreateValidUtf16) but only 2 uint16_t
// code units (code-unit-index step in EncodeUtf16ToUtf8). Keep the two granularities separate.
constexpr size_t SURROGATE_PAIR_STEP = 4;
constexpr size_t SURROGATE_PAIR_CODE_UNITS = 2;
constexpr uint32_t NON_ZERO_DIGIT_COUNT = 9;

bool IsSurrogate(uint16_t codeUnit)
{
    return codeUnit >= SURROGATE_FIRST && codeUnit <= SURROGATE_LAST;
}

bool IsAsciiDigit(uint16_t codeUnit)
{
    return codeUnit >= '0' && codeUnit <= '9';
}

// A uint8-truncation trap char: full value out of uint8_t range but low byte is an ASCII digit,
// e.g. U+0130 -> 0x30 '0'. The former uint8_t ComputeIntegerHash parameter misread it as a digit.
bool IsTruncationTrap(uint16_t codeUnit)
{
    return codeUnit > LATIN1_MAX && IsAsciiDigit(static_cast<uint16_t>(codeUnit & LATIN1_MAX));
}

[[noreturn]] void FailCheck(const char *reason, uint32_t expected, uint32_t actual)
{
    // FATAL is the runtime's idiomatic fatal path: it logs and terminates the process, which is
    // exactly the failure signal a fuzzer needs on an invariant violation.
    LOG_ECMA(FATAL) << "StringHashTruncationFuzz invariant violated: " << reason
                    << ", expected=" << expected << ", actual=" << actual;
    UNREACHABLE();
}

// Encode a non-surrogate code point (scalar value) to UTF-8, return the number of bytes written.
size_t EncodeCodePointToUtf8(uint32_t codePoint, uint8_t *out)
{
    if (codePoint < NON_ASCII_START) {
        *out = static_cast<uint8_t>(codePoint);
        return 1;
    }
    if (codePoint < UTF8_TWO_BYTE_START) {
        *out++ = static_cast<uint8_t>(UTF8_LEAD_2BYTE | (codePoint >> UTF8_SHIFT_6));
        *out = static_cast<uint8_t>(UTF8_CONT_BASE | (codePoint & UTF8_CONT_MASK));
        return UTF8_SEQ_LEN_2;
    }
    if (codePoint < UTF8_THREE_BYTE_START) {
        *out++ = static_cast<uint8_t>(UTF8_LEAD_3BYTE | (codePoint >> UTF8_SHIFT_12));
        *out++ = static_cast<uint8_t>(UTF8_CONT_BASE | ((codePoint >> UTF8_SHIFT_6) & UTF8_CONT_MASK));
        *out = static_cast<uint8_t>(UTF8_CONT_BASE | (codePoint & UTF8_CONT_MASK));
        return UTF8_SEQ_LEN_3;
    }
    *out++ = static_cast<uint8_t>(UTF8_LEAD_4BYTE | (codePoint >> UTF8_SHIFT_18));
    *out++ = static_cast<uint8_t>(UTF8_CONT_BASE | ((codePoint >> UTF8_SHIFT_12) & UTF8_CONT_MASK));
    *out++ = static_cast<uint8_t>(UTF8_CONT_BASE | ((codePoint >> UTF8_SHIFT_6) & UTF8_CONT_MASK));
    *out = static_cast<uint8_t>(UTF8_CONT_BASE | (codePoint & UTF8_CONT_MASK));
    return MAX_UTF8_BYTES_PER_CODE_POINT;
}

// Encode sanitized UTF-16 units (valid surrogate pairs kept, no lone surrogates) to UTF-8.
// canBeCompress reports whether the content is pure ASCII, mirroring the string creation path.
std::vector<uint8_t> EncodeUtf16ToUtf8(const std::vector<uint16_t> &units, bool &canBeCompress)
{
    std::vector<uint8_t> result;
    result.reserve(units.size());
    canBeCompress = true;
    for (size_t i = 0; i < units.size();) {
        uint32_t codePoint = units[i];
        if (units[i] >= SURROGATE_FIRST && units[i] <= LEAD_SURROGATE_LAST && i + 1 < units.size() &&
            units[i + 1] >= TRAIL_SURROGATE_FIRST && units[i + 1] <= SURROGATE_LAST) {
            codePoint = SUPPLEMENTARY_PLANE_START +
                        ((static_cast<uint32_t>(units[i]) - SURROGATE_FIRST) << SURROGATE_OFFSET_BITS) +
                        (units[i + 1] - TRAIL_SURROGATE_FIRST);
            i += SURROGATE_PAIR_CODE_UNITS;
        } else {
            i++;
        }
        if (codePoint >= NON_ASCII_START) {
            canBeCompress = false;
        }
        uint8_t buf[MAX_UTF8_BYTES_PER_CODE_POINT];
        size_t len = EncodeCodePointToUtf8(codePoint, buf);
        result.insert(result.end(), buf, buf + len);
    }
    return result;
}

uint16_t ReadCodeUnit(const uint8_t *data, size_t index)
{
    return static_cast<uint16_t>(data[index]) | (static_cast<uint16_t>(data[index + 1]) << BITS_PER_BYTE);
}

// Interpret raw fuzz bytes as little-endian UTF-16 code units. Valid surrogate pairs are kept,
// lone surrogates become U+FFFD so the content always has a valid UTF-8 encoding.
std::vector<uint16_t> CreateValidUtf16(const uint8_t *data, size_t size)
{
    std::vector<uint16_t> result;
    result.reserve(size / BYTES_PER_CODE_UNIT);
    size_t i = 0;
    while (i + 1 < size) {
        uint16_t codeUnit = ReadCodeUnit(data, i);
        if (!IsSurrogate(codeUnit)) {
            result.push_back(codeUnit);
            i += BYTES_PER_CODE_UNIT;
            continue;
        }
        if (codeUnit <= LEAD_SURROGATE_LAST && i + SURROGATE_PAIR_STEP <= size) {
            uint16_t next = ReadCodeUnit(data, i + BYTES_PER_CODE_UNIT);
            if (next >= TRAIL_SURROGATE_FIRST && next <= SURROGATE_LAST) {
                result.push_back(codeUnit);
                result.push_back(next);
                i += SURROGATE_PAIR_STEP;
                continue;
            }
        }
        result.push_back(REPLACEMENT_CHAR);
        i += BYTES_PER_CODE_UNIT;
    }
    return result;
}

// Static hash level: the same content must get the identical hash from a UTF-8 source
// (ComputeHashcodeUtf8) and a UTF-16 source (ComputeHashcodeUtf16). Content containing a
// truncation-trap char must never get an IS_INTEGER hash. Returns the UTF-16 sourced hash.
uint32_t CheckStaticConsistency(const std::vector<uint16_t> &units, bool expectNonInteger)
{
    bool canBeCompress = true;
    std::vector<uint8_t> utf8 = EncodeUtf16ToUtf8(units, canBeCompress);
    uint32_t hash16 = BaseString::ComputeHashcodeUtf16(units.data(), static_cast<uint32_t>(units.size()));
    uint32_t hash8 = BaseString::ComputeHashcodeUtf8(utf8.data(), utf8.size(), canBeCompress);
    if (hash8 != hash16) {
        FailCheck("utf8/utf16 source hash mismatch", hash8, hash16);
    }
    if (expectNonInteger && (hash16 & BaseString::IS_INTEGER_MASK) != 0) {
        FailCheck("truncation-trap string got IS_INTEGER hash", 0, hash16 & BaseString::IS_INTEGER_MASK);
    }
    return hash16;
}

// Positive control: a genuine small-integer string (no leading zero, length < MAX_ELEMENT_INDEX_LEN,
// value <= MAX_INTEGER_HASH_NUMBER) must keep the IS_INTEGER hash on both source paths.
void CheckIntegerPrefix(const std::vector<uint16_t> &prefix, uint32_t num)
{
    uint32_t hash16 = CheckStaticConsistency(prefix, false);
    uint32_t expected = BaseString::MixHashcode(num, BaseString::IS_INTEGER);
    if (hash16 != expected) {
        FailCheck("integer prefix lost its IS_INTEGER hash", expected, hash16);
    }
}

// The trap content must not collide with the hash of its truncated integer interpretation
// (e.g. "1İ" must not hash as the integer string "10").
void CheckNoTruncatedCollision(const std::vector<uint16_t> &content, uint32_t prefixNum,
                               uint16_t trapChar, uint32_t hash16)
{
    if (content.size() >= BaseString::MAX_ELEMENT_INDEX_LEN) {
        return;  // integer hash is not attempted at this length
    }
    uint32_t truncatedNum = prefixNum * DECIMAL_FACTOR + ((trapChar & LATIN1_MAX) - '0');
    if (truncatedNum > BaseString::MAX_INTEGER_HASH_NUMBER) {
        return;
    }
    uint32_t truncatedHash = BaseString::MixHashcode(truncatedNum, BaseString::IS_INTEGER);
    if (hash16 == truncatedHash) {
        FailCheck("hash collides with truncated integer interpretation", truncatedHash, hash16);
    }
}

// String table level: interning the same content from a UTF-8 source and a UTF-16 source must
// yield the identical hash code and the identical interned string object.
void CheckInternConsistency(EcmaVM *vm, const std::vector<uint16_t> &units, bool expectNonInteger)
{
    JSThread *thread = vm->GetJSThread();
    ObjectFactory *factory = vm->GetFactory();
    bool canBeCompress = true;
    std::vector<uint8_t> utf8 = EncodeUtf16ToUtf8(units, canBeCompress);
    JSHandle<EcmaString> fromUtf8 = factory->NewFromUtf8(
        std::string_view(reinterpret_cast<const char *>(utf8.data()), utf8.size()));
    JSHandle<EcmaString> fromUtf16 = factory->NewFromUtf16(units.data(), static_cast<uint32_t>(units.size()));
    uint32_t hash8 = EcmaStringAccessor(*fromUtf8).GetHashcode(thread);
    uint32_t hash16 = EcmaStringAccessor(*fromUtf16).GetHashcode(thread);
    if (hash8 != hash16) {
        FailCheck("interned utf8/utf16 source hash mismatch", hash8, hash16);
    }
    if (*fromUtf8 != *fromUtf16) {
        FailCheck("same content interned to different string objects", 1, 0);
    }
    if (expectNonInteger && (hash16 & BaseString::IS_INTEGER_MASK) != 0) {
        FailCheck("interned truncation-trap string got IS_INTEGER hash", 0, hash16 & BaseString::IS_INTEGER_MASK);
    }
}

// Digit prefix of length 1..9: first digit '1'..'9' (no leading zero), the rest '0'..'9'.
std::vector<uint16_t> MakeDigitPrefix(const uint8_t *data, size_t size, uint32_t prefixLen, uint32_t &num)
{
    std::vector<uint16_t> prefix;
    prefix.reserve(prefixLen);
    num = 0;
    // The caller guarantees size >= HEADER_SIZE; keep an explicit non-zero divisor guard.
    const size_t selectorMod = (size == 0) ? 1 : size;
    for (uint32_t i = 0; i < prefixLen; ++i) {
        uint8_t selector = data[(HEADER_SIZE + i) % selectorMod];
        uint16_t digit = (i == 0) ? static_cast<uint16_t>('1' + selector % NON_ZERO_DIGIT_COUNT)
                                  : static_cast<uint16_t>('0' + selector % DECIMAL_FACTOR);
        prefix.push_back(digit);
        num = num * DECIMAL_FACTOR + (digit - '0');
    }
    return prefix;
}

void AppendDigitSuffix(const uint8_t *data, size_t size, std::vector<uint16_t> &content, uint32_t suffixLen)
{
    // The caller guarantees size >= HEADER_SIZE; keep an explicit non-zero divisor guard.
    const size_t selectorMod = (size == 0) ? 1 : size;
    for (uint32_t i = 0; i < suffixLen; ++i) {
        content.push_back(static_cast<uint16_t>('0' + data[(HEADER_SIZE + i) % selectorMod] % DECIMAL_FACTOR));
    }
}

// The string variants derived from one fuzz input, shared by the static and string-table checks.
struct FuzzVariants {
    std::vector<uint16_t> prefix;
    std::vector<uint16_t> trapContent;
    std::vector<uint16_t> rawUnits;
    bool hasTrapVariant = false;
    bool rawHasTrap = false;
};

// Trap variant content: digit prefix + truncation-trap char (+ optional digit suffix).
std::vector<uint16_t> BuildTrapContent(const uint8_t *data, size_t size, const std::vector<uint16_t> &prefix,
                                       uint16_t trapChar, uint8_t mode)
{
    std::vector<uint16_t> content = prefix;
    content.push_back(trapChar);
    if ((mode & MODE_APPEND_SUFFIX) != 0) {
        AppendDigitSuffix(data, size, content, (mode >> SUFFIX_LEN_SHIFT) & SUFFIX_LEN_MASK);
    }
    return content;
}

bool HasTruncationTrap(const std::vector<uint16_t> &units)
{
    for (uint16_t unit : units) {
        if (IsTruncationTrap(unit)) {
            return true;
        }
    }
    return false;
}

// Raw variant: fuzz payload interpreted as UTF-16 content, checked for the same invariants.
void CheckRawVariant(const uint8_t *data, size_t size, uint8_t mode, FuzzVariants &variants)
{
    if ((mode & MODE_RAW_VARIANT) == 0) {
        return;
    }
    variants.rawUnits = CreateValidUtf16(data + HEADER_SIZE, size - HEADER_SIZE);
    if (variants.rawUnits.empty()) {
        return;
    }
    variants.rawHasTrap = HasTruncationTrap(variants.rawUnits);
    CheckStaticConsistency(variants.rawUnits, variants.rawHasTrap);
}

// String table level: intern every variant from both sources and require identical hashes and
// identical interned objects.
void CheckStringTableLevel(const FuzzVariants &variants)
{
    RuntimeOption option;
    option.SetLogLevel(common::LOG_LEVEL::ERROR);
    EcmaVM *vm = JSNApi::CreateJSVM(option);
    JSThread *jsThread = vm->GetJSThread();
    // Run the allocations as managed code with a handle scope, mirroring the L0 test fixture,
    // so a triggered GC passes the jsthread running-state check.
    jsThread->ManagedCodeBegin();
    {
        EcmaHandleScope handleScope(jsThread);
        CheckInternConsistency(vm, variants.prefix, false);
        if (variants.hasTrapVariant) {
            CheckInternConsistency(vm, variants.trapContent, true);
        }
        if (!variants.rawUnits.empty()) {
            CheckInternConsistency(vm, variants.rawUnits, variants.rawHasTrap);
        }
    }
    jsThread->ManagedCodeEnd();
    JSNApi::DestroyJSVM(vm);
}

void StringHashTruncationFuzzTest(const uint8_t *data, size_t size)
{
    if (data == nullptr || size < HEADER_SIZE) {
        LOG_ECMA(ERROR) << "illegal input!";
        return;
    }
    uint32_t prefixLen = 1 + data[0] % MAX_PREFIX_LEN;
    uint32_t highByte = 1 + data[1] % LATIN1_MAX;  // 1..255: out of the uint8_t truncation range
    uint16_t trapChar = static_cast<uint16_t>((highByte << BITS_PER_BYTE) | ('0' + data[2] % DECIMAL_FACTOR));
    uint8_t mode = data[3];

    FuzzVariants variants;
    uint32_t prefixNum = 0;
    variants.prefix = MakeDigitPrefix(data, size, prefixLen, prefixNum);
    CheckIntegerPrefix(variants.prefix, prefixNum);

    // Lone surrogates have no valid UTF-8 encoding, so skip the trap variant for surrogate traps.
    variants.hasTrapVariant = !IsSurrogate(trapChar);
    if (variants.hasTrapVariant) {
        variants.trapContent = BuildTrapContent(data, size, variants.prefix, trapChar, mode);
        uint32_t hash16 = CheckStaticConsistency(variants.trapContent, true);
        CheckNoTruncatedCollision(variants.trapContent, prefixNum, trapChar, hash16);
    }
    CheckRawVariant(data, size, mode, variants);
    CheckStringTableLevel(variants);
}
} // namespace
} // namespace OHOS

// Fuzzer entry point.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    // Run your code on data.
    OHOS::StringHashTruncationFuzzTest(data, size);
    return 0;
}
