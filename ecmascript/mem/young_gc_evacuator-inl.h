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

#ifndef ECMASCRIPT_MEM_YOUNG_GC_EVACUATOR_INL_H
#define ECMASCRIPT_MEM_YOUNG_GC_EVACUATOR_INL_H

#include "ecmascript/mem/young_gc_evacuator.h"

#include "ecmascript/js_hclass-inl.h"
#include "ecmascript/mem/object_xray.h"
#include "ecmascript/mem/region-inl.h"

namespace panda::ecmascript {
inline void YoungGCUpdateRootVisitor::VisitRoot([[maybe_unused]] Root type, ObjectSlot slot)
{
    HandleSlot(slot);
}

inline void YoungGCUpdateRootVisitor::VisitRangeRoot([[maybe_unused]] Root type, ObjectSlot start, ObjectSlot end)
{
    for (ObjectSlot slot = start; slot < end; slot++) {
        HandleSlot(slot);
    }
}

inline void YoungGCUpdateRootVisitor::VisitBaseAndDerivedRoot([[maybe_unused]] Root type, ObjectSlot base,
                                                              ObjectSlot derived, uintptr_t baseOldObject)
{
    if (JSTaggedValue(base.GetTaggedType()).IsHeapObject()) {
        derived.Update(base.GetTaggedType() + derived.GetTaggedType() - baseOldObject);
    }
}

inline void YoungGCUpdateRootVisitor::HandleSlot(ObjectSlot slot)
{
    JSTaggedValue value(slot.GetTaggedType());
    if (!value.IsHeapObject()) {
        return;
    }
    bool isWeak = value.IsWeakForHeapObject();
    TaggedObject *object = value.GetHeapObject();
    Region *region = Region::ObjectAddressToRange(object);
    if (region->InSharedHeap()) {
        return;
    }
    if (region->InNewToNewSet() || region->InNewToOldSet()) {
        if (isWeak && !region->Test(object)) {
            slot.Clear();
            clearedCount_++;
        }
        return;
    }
    if (!region->IsFromRegion()) {
        return;
    }
    ASSERT(region->InYoungSpace());
    if (isWeak && !region->Test(object)) {
        slot.Clear();
        clearedCount_++;
        return;
    }
    ASSERT(region->Test(object));
    MarkWord markWord(object, ACQUIRE_LOAD);
    TaggedObject *toObject = markWord.IsForwardingAddress() ? markWord.ToForwardingAddress() : evacuator_->Copy(object);
    forwardedCount_++;
    if (isWeak) {
        slot.UpdateWeak(ToUintPtr(toObject));
    } else {
        slot.Update(toObject);
    }
}

inline void YoungGCConcurrentUpdateVisitor::VisitObjectRangeImpl(BaseObject *root, ObjectSlot startSlot,
                                                                ObjectSlot endSlot, VisitObjectArea area)
{
    auto rootObject = TaggedObject::Cast(root);
    Region *rootRegion = Region::ObjectAddressToRange(rootObject);
    if (UNLIKELY(area == VisitObjectArea::IN_OBJECT)) {
        JSHClass *hclass = rootObject->SynchronizedGetClass();
        ASSERT(!hclass->IsAllTaggedProp());
        int index = 0;
        LayoutInfo *layout = LayoutInfo::UncheckCast(hclass->GetLayout(thread_).GetTaggedObject());
        ObjectSlot realEnd(startSlot);
        realEnd += layout->GetPropertiesCapacity();
        endSlot = endSlot > realEnd ? realEnd : endSlot;
        for (ObjectSlot slot = startSlot; slot < endSlot; slot++) {
            PropertyAttributes attr = layout->GetAttr(thread_, index++);
            if (attr.IsTaggedRep()) {
                UpdateSlot(slot, rootRegion, true);
            }
        }
        return;
    }
    for (ObjectSlot slot = startSlot; slot < endSlot; slot++) {
        UpdateSlot(slot, rootRegion, true);
    }
}

inline void YoungGCConcurrentUpdateVisitor::VisitCompressedObjectRangeImpl(BaseObject *root,
    CompressedObjectSlot start, CompressedObjectSlot end)
{
    Region *region = Region::ObjectAddressToRange(TaggedObject::Cast(root));
    for (auto slot = start; slot < end; slot++) {
        UpdateSlot(slot, region, true);
    }
}

template <ReferenceType refType>
inline bool YoungGCConcurrentUpdateVisitor::UpdateSlot(ObjectSlotBase<refType> slot, Region *rootRegion,
                                                      bool recordDestinationRSet)
{
    while (true) {
        auto current = slot.AtomicGetRawValue();
        auto value = [&]() {
            if constexpr (ReferenceIsCompressed<refType>) {
                return CompressedJSTaggedValue(current).Decompress(slot.SlotAddress());
            } else {
                return JSTaggedValue(current);
            }
        }();
        if (!value.IsHeapObject()) {
            return false;
        }
        TaggedObject *object = value.GetHeapObject();
        Region *valueRegion = Region::ObjectAddressToRange(object);
        if (!valueRegion->InSharedHeap() && valueRegion->IsFromRegion()) {
            MarkWord markWord(object, ACQUIRE_LOAD);
            if (!markWord.IsForwardingAddress()) {
                ASSERT(value.IsWeakForHeapObject() && !valueRegion->Test(object));
                if constexpr (!ReferenceIsCompressed<refType>) {
                    if (!slot.AtomicUpdate(current, JSTaggedValue::VALUE_UNDEFINED)) {
                        continue;
                    }
                }
                return false;
            }
            TaggedObject *target = markWord.ToForwardingAddress();
            JSTaggedValue forwarded(target);
            if (value.IsWeakForHeapObject()) {
                forwarded.CreateWeakRef();
            }
            if constexpr (ReferenceIsCompressed<refType>) {
                if (!slot.AtomicUpdate(current, CompressedJSTaggedValue::Compress(forwarded).GetCompressedRawData())) {
                    continue;
                }
            } else if (!slot.AtomicUpdate(current, forwarded.GetRawData())) {
                continue;
            }
            valueRegion = Region::ObjectAddressToRange(target);
        } else if constexpr (!ReferenceIsCompressed<refType>) {
            if (value.IsWeakForHeapObject() && (valueRegion->InNewToNewSet() || valueRegion->InNewToOldSet()) &&
                !valueRegion->Test(object)) {
                if (!slot.AtomicUpdate(current, JSTaggedValue::VALUE_UNDEFINED)) {
                    continue;
                }
                return false;
            }
        }
        if (recordDestinationRSet) {
            if (valueRegion->InSharedSweepableSpace()) {
                rootRegion->InsertSweepingLocalToShareRSetForCC<refType>(slot.SlotAddress());
            } else if (rootRegion->InGeneralOldSpace() && valueRegion->InYoungSpace()) {
                rootRegion->InsertSweepingOldToNewRSetForCC<refType>(slot.SlotAddress());
            }
        }
        return valueRegion->InYoungSpace();
    }
}
}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_YOUNG_GC_EVACUATOR_INL_H
