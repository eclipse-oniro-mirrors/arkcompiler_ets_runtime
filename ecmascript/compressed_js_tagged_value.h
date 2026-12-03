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

#ifndef ECMASCRIPT_COMPRESSED_JS_TAGGED_VALUE_H
#define ECMASCRIPT_COMPRESSED_JS_TAGGED_VALUE_H

#include "ecmascript/js_tagged_value.h"
#include "ecmascript/mem/tagged_state_word.h"

namespace panda::ecmascript {
class CompressedJSTaggedValue;
// A temporary JSTaggedValue for decompressing CompressedJSTaggedValue
class TemporaryJSTaggedValue : public JSTaggedValueInternals {
public:
    static_assert(std::is_unsigned<JSTaggedType>::value);
    static_assert(std::is_unsigned<CompressedJSTaggedType>::value);
    static_assert(sizeof(JSTaggedType) >= sizeof(CompressedJSTaggedType));

    ARK_INLINE explicit constexpr TemporaryJSTaggedValue(TaggedObject *v)
        : TemporaryJSTaggedValue(static_cast<JSTaggedType>(ToUintPtr(v)))
    {
    }

    static ARK_INLINE constexpr TemporaryJSTaggedValue Hole();

    static ARK_INLINE constexpr TemporaryJSTaggedValue Undefined();

    static ARK_INLINE constexpr TemporaryJSTaggedValue Null();

    ARK_INLINE bool operator==(const TemporaryJSTaggedValue &other) const
    {
        return value_ == other.value_;
    }

    ARK_INLINE bool IsHole() const;

    ARK_INLINE bool IsUndefined() const;

    ARK_INLINE bool IsNull() const;

    ARK_INLINE bool IsSpecial() const;

    ARK_INLINE bool IsHeapObject() const;

    ARK_INLINE bool IsInt() const
    {
        // fixme: compressed pointer : support int for compressed value
        return false;
    }

    ARK_INLINE bool IsWeakForHeapObject() const
    {
        ASSERT(IsHeapObject());
        return ConvertHeapObjectToJSTaggedValue().IsWeakForHeapObject();
    }

    ARK_INLINE bool IsWeak() const
    {
        return IsHeapObject() && IsWeakForHeapObject();
    }
    
    ARK_INLINE bool IsInSharedSweepableSpace() const;

    // never use `GetRawDataUnsafe()` or anything else to get the raw `value` outside, only if you know the conversion
    // between `JSTaggedValue` and `CompressedJSTaggedValue`
    ARK_INLINE JSTaggedType GetRawDataUnsafe() const
    {
        return value_;
    }

    ARK_INLINE int GetInt() const
    {
        LOG_ECMA(FATAL) << "not support";
        UNREACHABLE();
    }

    ARK_INLINE JSTaggedValue ConvertHeapObjectToJSTaggedValue() const
    {
        JSTaggedValue res(value_);
        ASSERT(IsHeapObject());
        ASSERT(res.IsHeapObject());
        return res;
    }

    ARK_INLINE JSTaggedValue ConvertIntToJSTaggedValue() const
    {
        // fixme: compressed pointer : support int
        LOG_ECMA(FATAL) << "not support";
        UNREACHABLE();
    }

    ARK_INLINE JSTaggedValue ConvertSpecialToJSTaggedValue() const
    {
        ASSERT(IsSpecial());
        return JSTaggedValue(static_cast<JSTaggedType>(static_cast<CompressedJSTaggedType>(value_)));
    }

    ARK_INLINE TaggedObject *GetTaggedObject() const
    {
        ASSERT(IsHeapObject());
        return ConvertHeapObjectToJSTaggedValue().GetTaggedObject();
    }

    ARK_INLINE TaggedObject *GetHeapObject() const
    {
        ASSERT(IsHeapObject());
        if (IsWeakForHeapObject()) {
            return GetTaggedWeakRef();
        }
        return GetTaggedObject();
    }

    ARK_INLINE TaggedObject *GetTaggedWeakRef() const
    {
        ASSERT(IsHeapObject());
        return ConvertHeapObjectToJSTaggedValue().GetTaggedWeakRef();
    }

    //  This function returns the heap object pointer which may have the weak tag.
    ARK_INLINE TaggedObject *GetRawHeapObject() const
    {
        ASSERT(IsHeapObject());
        return ConvertHeapObjectToJSTaggedValue().GetRawHeapObject();
    }

    bool IsAOTLiteralInfo() const;
    bool IsDictionary() const;
    bool IsECMAObject() const;
    bool IsEnumCache() const;
    bool IsJSHClass() const;
    bool IsJSObject() const;
    bool IsJSProxy() const;
    bool IsJSShared() const;
    bool IsJSSharedArray() const;
    bool IsProtoChangeDetails() const;
    bool IsProtoChangeMarker() const;
    bool IsTaggedArray() const;

    bool PUBLIC_API IsInSharedHeap() const;
private:
    ARK_INLINE explicit constexpr TemporaryJSTaggedValue(JSTaggedType v) : value_{v}
    {
    }

    // never use `GetRawDataUnsafe()` or anything else to get the raw `value` outside, only if you know the conversion
    // between `JSTaggedValue` and `CompressedJSTaggedValue`
    JSTaggedType value_;

    friend class CompressedJSTaggedValue;
};

class CompressedJSTaggedValue : public CompressedJSTaggedValueInternals {
public:
    static_assert(std::is_unsigned<JSTaggedType>::value);
    static_assert(std::is_unsigned<CompressedJSTaggedType>::value);
    static_assert(sizeof(JSTaggedType) >= sizeof(CompressedJSTaggedType));

    static constexpr JSTaggedType RESERVED_LOW_BIT_MASK =
        static_cast<JSTaggedType>(~static_cast<CompressedJSTaggedType>(0ULL));
    static constexpr JSTaggedType COMPRESSED_HIGH_BIT_MASK =
        (~static_cast<JSTaggedType>(0ULL)) ^ RESERVED_LOW_BIT_MASK;

    static ARK_INLINE constexpr size_t CompressedTaggedTypeSize()
    {
        return sizeof(CompressedJSTaggedType);
    }

    static ARK_INLINE constexpr size_t CompressFactorToJSTaggedValue()
    {
        static_assert(JSTaggedValue::TaggedTypeSize() % CompressedTaggedTypeSize() == 0);
        return JSTaggedValue::TaggedTypeSize() / CompressedTaggedTypeSize();
    }

    static ARK_INLINE constexpr CompressedJSTaggedValue Hole()
    {
        return CompressedJSTaggedValue(COMPRESSED_VALUE_HOLE);
    }

    static ARK_INLINE constexpr CompressedJSTaggedValue Undefined()
    {
        return CompressedJSTaggedValue(COMPRESSED_VALUE_UNDEFINED);
    }

    static ARK_INLINE constexpr CompressedJSTaggedValue Null()
    {
        return CompressedJSTaggedValue(COMPRESSED_VALUE_NULL);
    }

    static ARK_INLINE size_t AlignUpSizeToJSTaggedValue(size_t size)
    {
        ASSERT(size % CompressedTaggedTypeSize() == 0);
        return AlignUp(size, JSTaggedValue::TaggedTypeSize());
    }

    ARK_INLINE explicit constexpr CompressedJSTaggedValue(CompressedJSTaggedType v) : value_(v)
    {
    }

    ARK_INLINE CompressedJSTaggedType GetCompressedRawData() const
    {
        return value_;
    }

    ARK_INLINE bool IsCompressedHeapObject() const
    {
        return ((value_ & TAG_COMPRESSED_HEAPOBJECT_MASK) == 0U);
    }

    ARK_INLINE bool IsCompressedHole() const
    {
        return value_ == COMPRESSED_VALUE_HOLE;
    }

    ARK_INLINE bool IsCompressedUndefined() const
    {
        return value_ == COMPRESSED_VALUE_UNDEFINED;
    }

    ARK_INLINE bool IsCompressedNull() const
    {
        return value_ == COMPRESSED_VALUE_NULL;
    }

    static ARK_INLINE CompressedJSTaggedValue Compress(JSTaggedValue value)
    {
        // fixme: compressed pointer : support int for compressed value
        ASSERT(value.IsHeapObject() || value.IsHole() || value.IsUndefined() || value.IsNull());
        JSTaggedType raw = value.GetRawData();
        ASSERT(!value.IsHeapObject() || TaggedStateWord::BASE_ADDRESS == 0 ||
               (raw & COMPRESSED_HIGH_BIT_MASK) == TaggedStateWord::BASE_ADDRESS);
        JSTaggedType lowRaw = raw & RESERVED_LOW_BIT_MASK;
        ASSERT((lowRaw & COMPRESSED_HIGH_BIT_MASK) == 0);
        return CompressedJSTaggedValue(static_cast<CompressedJSTaggedType>(lowRaw));
    }

    static ARK_INLINE CompressedJSTaggedValue Compress(TemporaryJSTaggedValue temporaryValue)
    {
        // fixme: compressed pointer : support int for compressed value
        ASSERT(temporaryValue.IsHeapObject() || temporaryValue.IsSpecial());
        // never use `GetRawDataUnsafe` or anything else to get the raw `value` in `TemporaryJSTaggedValue`,
        // only if you know the conversion between `JSTaggedValue` and `CompressedJSTaggedValue`
        JSTaggedType raw = temporaryValue.GetRawDataUnsafe();
        ASSERT(!temporaryValue.IsHeapObject() || TaggedStateWord::BASE_ADDRESS == 0 ||
               (raw & COMPRESSED_HIGH_BIT_MASK) == TaggedStateWord::BASE_ADDRESS);
        JSTaggedType lowRaw = raw & RESERVED_LOW_BIT_MASK;
        ASSERT((lowRaw & COMPRESSED_HIGH_BIT_MASK) == 0);
        return CompressedJSTaggedValue(static_cast<CompressedJSTaggedType>(lowRaw));
    }

    // `Hole` will be decompress to a object-like address, but not an object, `IsHeapObject()` returns false.
    // Do more processing after checking `IsHeapObject()`.
    ARK_INLINE TemporaryJSTaggedValue Decompress(JSTaggedValue helper)
    {
        return Decompress(static_cast<uintptr_t>(helper.GetRawData()));
    }

    // `Hole` will be decompress to a object-like address, but not an object, `IsHeapObject()` returns false.
    // Do more processing after checking `IsHeapObject()`.
    ARK_INLINE TemporaryJSTaggedValue Decompress(uintptr_t helper)
    {
        JSTaggedType highBit = static_cast<JSTaggedType>(helper) & COMPRESSED_HIGH_BIT_MASK;
        JSTaggedType lowBit = static_cast<JSTaggedType>(value_);
        ASSERT((lowBit & COMPRESSED_HIGH_BIT_MASK) == 0);
        return TemporaryJSTaggedValue(highBit | lowBit);
    }

    ARK_INLINE TemporaryJSTaggedValue DecompressAsSpecial()
    {
        ASSERT(IsCompressedHole() || IsCompressedUndefined() || IsCompressedNull());
        return TemporaryJSTaggedValue(static_cast<JSTaggedType>(value_));
    }

private:
    CompressedJSTaggedType value_;
};

ARK_INLINE constexpr TemporaryJSTaggedValue TemporaryJSTaggedValue::Hole()
{
    return TemporaryJSTaggedValue(
        static_cast<JSTaggedType>(CompressedJSTaggedValue::Hole().GetCompressedRawData()));
}

ARK_INLINE constexpr TemporaryJSTaggedValue TemporaryJSTaggedValue::Undefined()
{
    return TemporaryJSTaggedValue(
        static_cast<JSTaggedType>(CompressedJSTaggedValue::Undefined().GetCompressedRawData()));
}

ARK_INLINE constexpr TemporaryJSTaggedValue TemporaryJSTaggedValue::Null()
{
    return TemporaryJSTaggedValue(
        static_cast<JSTaggedType>(CompressedJSTaggedValue::Null().GetCompressedRawData()));
}

inline ARK_INLINE bool TemporaryJSTaggedValue::IsHole() const
{
    return CompressedJSTaggedValue(static_cast<CompressedJSTaggedType>(value_)).IsCompressedHole();
}

inline ARK_INLINE bool TemporaryJSTaggedValue::IsUndefined() const
{
    return CompressedJSTaggedValue(static_cast<CompressedJSTaggedType>(value_)).IsCompressedUndefined();
}

inline ARK_INLINE bool TemporaryJSTaggedValue::IsNull() const
{
    return CompressedJSTaggedValue(static_cast<CompressedJSTaggedType>(value_)).IsCompressedNull();
}

inline ARK_INLINE bool TemporaryJSTaggedValue::IsSpecial() const
{
    return IsHole() || IsUndefined() || IsNull();
}

inline ARK_INLINE bool TemporaryJSTaggedValue::IsHeapObject() const
{
    return CompressedJSTaggedValue(static_cast<CompressedJSTaggedType>(value_)).IsCompressedHeapObject();
}
}  // namespace panda::ecmascript
#endif  // ECMASCRIPT_COMPRESSED_JS_TAGGED_VALUE_H
