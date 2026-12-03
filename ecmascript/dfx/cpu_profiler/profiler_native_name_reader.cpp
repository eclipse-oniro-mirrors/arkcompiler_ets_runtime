/**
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

#include "ecmascript/dfx/cpu_profiler/profiler_native_name_reader.h"

#include "common_components/base/utf_helper.h"
#include "ecmascript/ecma_string-inl.h"
#include "ecmascript/ecma_string.h"
#include "ecmascript/js_hclass.h"
#include "ecmascript/js_object.h"
#include "ecmascript/js_tagged_value.h"
#include "ecmascript/layout_info.h"
#include "ecmascript/mem/barriers.h"
#include "ecmascript/property_attributes.h"
#include "ecmascript/tagged_array.h"
#include "ecmascript/tagged_dictionary.h"

namespace panda::ecmascript {
// Restricted own-"name"-property reader used from the SIGPROF handler
// (plan §6 contract: plain loads only; no allocation, no locks, no handles,
// no logging, no JS execution). Safety argument, same class as
// profiler_raw_reads.h:
//  - the interrupted thread is frozen, so every heap object it can reach is
//    self-consistent from a plain-load reader (same-thread observation);
//  - concurrent-GC hazards are bounded by reading only single words
//    (64-bit tagged loads are atomic) and validating every derived index
//    against the object's own length/size fields before use;
//  - a torn hclass/layout/properties view (mid property-add transition) can
//    at worst produce a not-a-string or out-of-bounds index, both of which
//    are rejected by the gates below; the degraded result is an empty name.
namespace {
// Layout pins, compile-time only: the reader below walks these structures
// with raw loads instead of barriered accessors, so it encodes their memory
// layout. Each assertion ties that knowledge to the layout owner: an
// object-model change that invalidates a pin must break this translation
// unit instead of silently degrading every captured native name to empty.
// Long term the right home for this knowledge is a VM-owned no-barrier
// own-property probe API; until one exists this file is its caretaker.
static_assert(JSHClass::LAYOUT_OFFSET ==
    JSHClass::PROTOTYPE_OFFSET + CompressedJSTaggedValue::CompressedTaggedTypeSize(),
    "Layout must stay a tagged slot right after Proto: the reader loads it as CompressedJSTaggedType");
static_assert(JSHClass::PROTOTYPE_OFFSET == JSHClass::BIT_FIELD1_OFFSET + sizeof(uint32_t),
    "BitField1 must stay a uint32 slot: GetBitField1 decodes InlinedPropsStart/ObjectSizeInWords");
static_assert(JSTaggedValue::TaggedTypeSize() == sizeof(JSTaggedType),
    "tagged slot size and raw-load width must stay consistent");
static_assert(JSObject::PROPERTIES_OFFSET % sizeof(JSTaggedType) == 0,
    "properties must stay a tagged-aligned slot: raw offset math assumes it");
static_assert(TaggedArray::DATA_OFFSET % sizeof(JSTaggedType) == 0,
    "TaggedArray data must stay tagged-slot aligned: slot index math assumes it");
static_assert(LayoutInfo::ELEMENTS_INDEX_LOG2 == 1 && LayoutInfo::ATTR_INDEX_OFFSET == 1,
    "LayoutInfo entries must stay two tagged slots with attr right after key");
static_assert(NameDictionary::ENTRY_KEY_INDEX == 0 &&
                  NameDictionary::ENTRY_VALUE_INDEX == NameDictionary::ENTRY_KEY_INDEX + 1 &&
                  NameDictionary::ENTRY_DETAILS_INDEX == NameDictionary::ENTRY_VALUE_INDEX + 1 &&
                  NameDictionary::ENTRY_SIZE == NameDictionary::ENTRY_DETAILS_INDEX + 1,
    "NameDictionary entries must stay ordered key|value|details triples with key at slot 0");

constexpr uint32_t NAME_KEY_LENGTH = 4; // 4:strlen("name")
constexpr char NAME_KEY_UTF8[NAME_KEY_LENGTH + 1] = "name"; // 1:NUL terminator

uint32_t ConvertUtf16ToUtf8(const uint16_t *data, uint32_t length, char *out, uint32_t outMax)
{
    size_t needed = common::UtfUtils::Utf16ToUtf8Size(data, length, false);
    if (needed > static_cast<size_t>(outMax) + 1) {
        return 0;
    }
    size_t written = common::UtfUtils::DebuggerConvertRegionUtf16ToUtf8(
        data, reinterpret_cast<uint8_t *>(out), length, outMax, 0, false, false);
    out[written] = '\0';
    return static_cast<uint32_t>(written);
}

// Own-property keys of "name" are always interned ASCII line strings (every
// registration path defines the property through the canonical "name"
// constant), so a content match on a flat UTF-8 key is exact. Content
// matching (not pointer identity) keeps the match valid across compacting-GC
// moves of the interned string.
bool IsNameKey(JSTaggedValue key)
{
    if (!key.IsLineString()) {
        return false; // tree/sliced keys and non-string keys cannot be "name"
    }
    EcmaStringAccessor accessor(static_cast<EcmaString *>(key.GetTaggedObject()));
    if (accessor.GetLength() != NAME_KEY_LENGTH || accessor.IsUtf16()) {
        return false;
    }
    const uint8_t *data = accessor.GetDataUtf8();
    if (data == nullptr) {
        return false;
    }
    for (uint32_t i = 0; i < NAME_KEY_LENGTH; i++) {
        if (data[i] != static_cast<uint8_t>(NAME_KEY_UTF8[i])) {
            return false;
        }
    }
    return true;
}

// Copies the flat string bytes into out when the value is a capturable
// string; returns the UTF-8 byte length, 0 on any decline. outCap includes
// the NUL: a name of outCap bytes or more is dropped (legacy CheckAndCopy
// semantics at functionName[100]).
uint32_t CopyFlatStringBytes(JSTaggedValue value, char *out, uint32_t outCap)
{
    if (!value.IsLineString() && !value.IsCachedExternalString()) {
        return 0; // tree/sliced strings are not flat; non-strings carry no name
    }
    EcmaStringAccessor accessor(static_cast<EcmaString *>(value.GetTaggedObject()));
    uint32_t length = accessor.GetLength();
    if (length >= outCap) {
        return 0;
    }
    if (accessor.IsUtf16()) {
        return ConvertUtf16ToUtf8(accessor.GetDataUtf16(), length, out, outCap - 1);
    }
    const uint8_t *data = accessor.GetDataUtf8();
    for (uint32_t i = 0; i < length; i++) {
        out[i] = static_cast<char>(data[i]);
    }
    out[length] = '\0';
    return length;
}

JSTaggedValue LoadValueFromPropertiesArray(TaggedObject *obj, JSHClass *hclass, uint32_t offset)
{
    JSTaggedType arrayRaw = Barriers::GetPrimitive<JSTaggedType>(obj, JSObject::PROPERTIES_OFFSET);
    JSTaggedValue arrayVal(arrayRaw);
    if (!arrayVal.IsHeapObject()) {
        return JSTaggedValue::Undefined();
    }
    TaggedArray *array = static_cast<TaggedArray *>(arrayVal.GetTaggedObject());
    uint32_t inlined = hclass->GetInlinedProperties();
    if (offset < inlined || offset - inlined >= array->GetLength()) {
        return JSTaggedValue::Undefined(); // torn hclass/properties pair: out of range
    }
    return JSTaggedValue(Barriers::GetPrimitive<JSTaggedType>(
        array, TaggedArray::DATA_OFFSET + (offset - inlined) * sizeof(JSTaggedType)));
}

JSTaggedValue LoadValueInObject(TaggedObject *obj, JSHClass *hclass, uint32_t offset)
{
    uint32_t bits = hclass->GetBitField1();
    uint32_t start = JSHClass::InlinedPropsStartBits::Decode(bits);
    uint32_t sizeWords = JSHClass::ObjectSizeInWordsBits::Decode(bits);
    if (offset >= hclass->GetInlinedProperties() || start + offset >= sizeWords) {
        return JSTaggedValue::Undefined(); // offset outside the object allocation
    }
    return JSTaggedValue(
        Barriers::GetPrimitive<JSTaggedType>(obj, (start + offset) * JSTaggedValue::TaggedTypeSize()));
}

JSTaggedValue FindOwnNameInLayout(TaggedObject *obj, JSHClass *hclass)
{
    CompressedJSTaggedType layoutRaw =
        Barriers::GetPrimitive<CompressedJSTaggedType>(hclass, JSHClass::LAYOUT_OFFSET);
    TemporaryJSTaggedValue layoutVal = CompressedJSTaggedValue(layoutRaw).Decompress(ToUintPtr(hclass));
    if (!layoutVal.IsHeapObject()) {
        return JSTaggedValue::Undefined();
    }
    LayoutInfo *layout = LayoutInfo::UncheckCast(layoutVal.GetTaggedObject());
    uint32_t arrayLen = layout->GetLength();
    uint32_t props = hclass->NumberOfProps();
    if (props > arrayLen / 2U) { // 2:two tagged slots per layout entry
        props = arrayLen / 2U;
    }
    for (uint32_t i = 0; i < props; i++) {
        uint32_t keyIdx = layout->GetKeyIndex(static_cast<int>(i));
        if (keyIdx >= arrayLen) {
            break;
        }
        JSTaggedValue key(Barriers::GetPrimitive<JSTaggedType>(
            layout, TaggedArray::DATA_OFFSET + keyIdx * sizeof(JSTaggedType)));
        if (!IsNameKey(key)) {
            continue;
        }
        JSTaggedValue attrTagged(Barriers::GetPrimitive<JSTaggedType>(
            layout, TaggedArray::DATA_OFFSET + layout->GetAttrIndex(static_cast<int>(i)) * sizeof(JSTaggedType)));
        PropertyAttributes attr(attrTagged);
        // Accessors would need the getter invoked (legacy did; unsafe here);
        // unboxed representations cannot hold a string name.
        if (attr.IsAccessor() || !attr.IsTaggedRep()) {
            return JSTaggedValue::Undefined();
        }
        uint32_t offset = attr.GetOffset();
        if (attr.IsInlinedProps()) {
            return LoadValueInObject(obj, hclass, offset);
        }
        return LoadValueFromPropertiesArray(obj, hclass, offset);
    }
    return JSTaggedValue::Undefined();
}

JSTaggedValue FindOwnNameInDictionary(TaggedObject *obj)
{
    JSTaggedType tableRaw = Barriers::GetPrimitive<JSTaggedType>(obj, JSObject::PROPERTIES_OFFSET);
    JSTaggedValue tableVal(tableRaw);
    if (!tableVal.IsHeapObject()) {
        return JSTaggedValue::Undefined();
    }
    NameDictionary *dict = static_cast<NameDictionary *>(tableVal.GetTaggedObject());
    uint32_t tableLen = dict->GetLength();
    int capacity = dict->Size();
    constexpr int maxDictScan = 1024; // 1024:defense-in-depth bound on a corrupt size word
    if (capacity <= 0 || capacity > maxDictScan) {
        return JSTaggedValue::Undefined();
    }
    for (int entry = 0; entry < capacity; entry++) {
        int keyIdx = NameDictionary::GetKeyIndex(entry);
        int detailsIdx = keyIdx + NameDictionary::ENTRY_DETAILS_INDEX;
        if (detailsIdx >= static_cast<int>(tableLen)) {
            break;
        }
        JSTaggedValue key(dict->GetPrimitive(static_cast<uint32_t>(keyIdx)).GetRawData());
        if (!IsNameKey(key)) {
            continue; // empty/deleted slots hold holes: they simply do not match
        }
        PropertyAttributes attr(dict->GetPrimitive(static_cast<uint32_t>(detailsIdx)));
        if (attr.IsAccessor()) {
            return JSTaggedValue::Undefined();
        }
        return dict->GetPrimitive(static_cast<uint32_t>(NameDictionary::GetValueIndex(entry)));
    }
    return JSTaggedValue::Undefined();
}
} // namespace

uint32_t TryReadFunctionNameSignalSafe(JSTaggedValue function, char *out, uint32_t outCap)
{
    out[0] = '\0';
    if (outCap < 2U || !function.CheckIsJSFunctionBase()) {
        return 0;
    }
    TaggedObject *obj = function.GetTaggedObject();
    JSHClass *hclass = obj->GetClass();
    JSTaggedValue name = hclass->IsDictionaryMode() ? FindOwnNameInDictionary(obj)
                                                    : FindOwnNameInLayout(obj, hclass);
    return CopyFlatStringBytes(name, out, outCap);
}
} // namespace panda::ecmascript
