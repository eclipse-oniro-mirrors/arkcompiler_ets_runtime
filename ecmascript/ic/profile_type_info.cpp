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

#include "ecmascript/ic/profile_type_info.h"

#include "ecmascript/ecma_string-inl.h"
#include "ecmascript/ic/ic_handler.h"
#include "ecmascript/ic/ic_info.h"
#include "ecmascript/ic/ic_runtime.h"
#include "ecmascript/ic/ic_runtime_stub-inl.h"
#include "ecmascript/jit/tiering_manager.h"
#include "ecmascript/js_function.h"
#include "ecmascript/mem/barriers-inl.h"
#include "ecmascript/tagged_array-inl.h"

namespace panda::ecmascript {

namespace {

JSTaggedValue GetElementStoreHandlerInfo(JSThread *thread, JSTaggedValue handler)
{
    if (handler.IsTransitionHandler()) {
        return TransitionHandler::Cast(handler.GetTaggedObject())->GetHandlerInfo(thread);
    }
    if (handler.IsTransWithProtoHandler()) {
        return TransWithProtoHandler::Cast(handler.GetTaggedObject())->GetHandlerInfo(thread);
    }
    if (handler.IsPrototypeHandler()) {
        return PrototypeHandler::Cast(handler.GetTaggedObject())->GetHandlerInfo(thread);
    }
    return handler;
}

uint64_t MergeElementStoreModeBits(uint64_t newRawInfo, uint64_t oldInfo)
{
    constexpr uint64_t MASK = (1ULL << HandlerBase::SHandleCOWBit::START_BIT) |
                              (1ULL << HandlerBase::SOutOfBoundsBit::START_BIT);
    return newRawInfo | (oldInfo & MASK);
}

bool ElementStoreHandlerIsUpToDate(JSTaggedValue oldHandler, JSTaggedValue handler)
{
    if (!oldHandler.IsInt() || !handler.IsInt()) {
        return false;
    }
    JSTaggedType merged = MergeElementStoreModeBits(handler.GetRawData(), oldHandler.GetLargeUInt());
    return merged == oldHandler.GetRawData();
}

JSTaggedValue MergeElementStoreMode(JSThread *thread, JSTaggedValue oldHandler, JSTaggedValue handler)
{
    JSTaggedValue oldInfo = GetElementStoreHandlerInfo(thread, oldHandler);
    JSTaggedValue newInfo = GetElementStoreHandlerInfo(thread, handler);
    if (!oldInfo.IsInt() || !newInfo.IsInt()) {
        return handler;
    }
    auto merged = JSTaggedValue(MergeElementStoreModeBits(newInfo.GetRawData(), oldInfo.GetLargeUInt()));
    if (handler.IsTransitionHandler()) {
        TransitionHandler::Cast(handler.GetTaggedObject())->SetHandlerInfo(thread, merged);
    } else if (handler.IsTransWithProtoHandler()) {
        TransWithProtoHandler::Cast(handler.GetTaggedObject())->SetHandlerInfo(thread, merged);
    } else if (handler.IsPrototypeHandler()) {
        PrototypeHandler::Cast(handler.GetTaggedObject())->SetHandlerInfo(thread, merged);
    } else {
        return merged;
    }
    return handler;
}

}  // namespace

inline void ProfileTypeInfoNexus::SetMultiIcSlotLocked(uint32_t firstIdx, const JSTaggedValue &firstValue,
                                                       uint32_t secondIdx, const JSTaggedValue &secondValue) const
{
    IcAccessorLockScope accessorLockScope(thread_);
    ASSERT(firstIdx < pti_->GetICSlotLength());
    ASSERT(secondIdx < pti_->GetICSlotLength());
    pti_->SetICSlot(thread_, firstIdx, firstValue);
    pti_->SetICSlot(thread_, secondIdx, secondValue);
}

// Unified ownership gate. Returns true when this miss may be cached.
// handler will be in local heap, Shared PTI cannot hold local heap.
bool ProfileTypeInfoNexus::CanCacheSendableIC(
    JSHandle<JSTaggedValue> hclass, JSHandle<JSTaggedValue> handler) const
{
    if (!isSharedFunction_) {
        return true;
    }
    // The hclass weak ref will be stored in a shared-heap array.
    if (!hclass.GetTaggedValue().IsInSharedHeap()) {
        SetAsMega();
        return false;
    }
    // Heap-object handlers must live in the shared heap; int handlers always pass.
    if (handler->IsHeapObject() && !handler->IsInSharedHeap()) {
        SetAsMega();
        return false;
    }
    return true;
}

void ProfileTypeInfoNexus::AddElementHandler(JSHandle<JSTaggedValue> hclass, JSHandle<JSTaggedValue> handler) const
{
    if (!CanCacheSendableIC(hclass, handler)) {
        return;
    }
    if (isSharedFunction_) {
        AddHandlerWithoutKey(hclass, handler);
        return;
    }
    TieringManager::NotifyICChanged(thread_, pti_->GetMethod(thread_));
    ALLOW_LOCAL_TO_SHARE_WEAK_REF_HANDLE;
    auto profileData = pti_->GetICSlot(thread_, slotId_);
    ASSERT(!profileData.IsHole());
    auto index = slotId_;
    if (profileData.IsUndefined()) {
        SetMultiIcSlotLocked(index, GetWeakRef(hclass.GetTaggedValue()), index + 1, handler.GetTaggedValue());
        return;
    }
    // clear key ic
    if (!profileData.IsWeak() && (profileData.IsString() || profileData.IsSymbol())) {
        SetMultiIcSlotLocked(index, GetWeakRef(hclass.GetTaggedValue()), index + 1, handler.GetTaggedValue());
        return;
    }
    if (kind_ != ICKind::StoreIC) {
        AddHandlerWithoutKey(hclass, handler);
        return;
    }
    const JSTaggedValue handlerValue = handler.GetTaggedValue();
    const JSTaggedValue weakHClass = GetWeakRef(hclass.GetTaggedValue());
    // A newly observed store mode updates its case; it must not add a duplicate HClass.
    if (profileData == weakHClass) {
        // Skips IcAccessorLockScope if MergeElementStoreMode() makes no change
        if (!ElementStoreHandlerIsUpToDate(pti_->GetICSlot(thread_, index + 1), handlerValue)) {
            IcAccessorLockScope accessorLockScope(thread_);
            JSTaggedValue merged = MergeElementStoreMode(thread_, pti_->GetICSlot(thread_, index + 1), handlerValue);
            pti_->SetICSlot(thread_, index + 1, merged);
        }
        return;
    }
    if (!profileData.IsWeak() && profileData.IsTaggedArray()) {
        TaggedArray *cases = TaggedArray::Cast(profileData.GetTaggedObject());
        for (uint32_t i = 0; i < cases->GetLength(); i += 2) {  // 2 : Length of [weakHClass, handler] pair
            if (cases->Get(thread_, i) != weakHClass) {
                continue;
            }
            // Skips IcAccessorLockScope if MergeElementStoreMode() makes no change
            if (!ElementStoreHandlerIsUpToDate(cases->Get(thread_, i + 1), handlerValue)) {
                IcAccessorLockScope accessorLockScope(thread_);
                JSTaggedValue merged = MergeElementStoreMode(thread_, cases->Get(thread_, i + 1), handlerValue);
                cases->Set(thread_, i + 1, merged);
            }
            return;
        }
    }
    AddHandlerWithoutKey(hclass, handler);
}

void ProfileTypeInfoNexus::AddWithoutKeyPoly(JSHandle<JSTaggedValue> hclass, JSHandle<JSTaggedValue> handler,
                                             uint32_t index, JSTaggedValue profileData,
                                             JSHandle<JSTaggedValue> keyForMegaIC,
                                             MegaICCache::MegaICKind kind) const
{
    // Slot[index+1] == Hole may not be visible in Sendable. Skip hole-check in sendable function.
    ASSERT(pti_->GetICSlot(thread_, index + 1).IsHole() || isSharedFunction_);
    JSHandle<TaggedArray> arr(thread_, profileData);
    const uint32_t step = 2;
    uint32_t newLen = arr->GetLength() + step;
    if (newLen > CACHE_MAX_LEN) {
        // Sendable function IC skips MegaICCache.
        if (isSharedFunction_) {
            SetAsMega();
            return;
        }
        if (!enableICMega_ || keyForMegaIC.IsEmpty() || !keyForMegaIC->IsString()) {
            SetMultiIcSlotLocked(index, JSTaggedValue::Hole(), index + 1, JSTaggedValue::Hole());
            return;
        }
        ASSERT(keyForMegaIC->IsString());
        ASSERT(kind != MegaICCache::None);
        MegaICCache *cache = nullptr;
        if (kind == MegaICCache::Load) {
            cache = thread_->GetLoadMegaICCache();
        } else {
            cache = thread_->GetStoreMegaICCache();
        }

        uint32_t i = 0;
        for (; i < arr->GetLength(); i += step) {
            if (arr->Get(thread_, i) == JSTaggedValue::Undefined()) {
                continue;
            }
            cache->Set(JSHClass::Cast(arr->Get(thread_, i).GetWeakReferentUnChecked()), keyForMegaIC.GetTaggedValue(),
                       arr->Get(thread_, i + 1), thread_);
        }
        SetMultiIcSlotLocked(index, JSTaggedValue::Hole(), index + 1, keyForMegaIC.GetTaggedValue());
        return;
    }

    // Dedup: if this hclass is already in the array (can happen when two
    // Workers miss the same shape concurrently before either CAS succeeds),
    // skip the add — no need to duplicate the entry.
    if (isSharedFunction_) {
        auto *hc = JSHClass::Cast(hclass.GetTaggedValue().GetTaggedObject());
        for (uint32_t pos = 0; pos < arr->GetLength(); pos += step) {
            auto entry = arr->Get(thread_, pos);
            if (!entry.IsUndefined() && entry.GetWeakReferentUnChecked() == hc) {
                return;
            }
        }
    }

    // For Sendable function IC, allocate TaggedArray on shared heap.
    // Use CAS to atomically swap the old POLY array with the new one.
    auto factory = thread_->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> newArr = isSharedFunction_
        ? factory->NewSOldSpaceTaggedArray(newLen)
        : factory->NewTaggedArray(newLen);
    uint32_t newArrPos = 0;
    for (uint32_t pos = 0; pos < arr->GetLength(); pos += step) {
        if (arr->Get(thread_, pos).IsUndefined()) {
            continue;
        }
        newArr->Set(thread_, newArrPos, arr->Get(thread_, pos));
        newArr->Set(thread_, newArrPos + 1, arr->Get(thread_, pos + 1));
        newArrPos += step;
    }
    newArr->Set(thread_, newArrPos++, GetWeakRef(hclass.GetTaggedValue()));
    newArr->Set(thread_, newArrPos++, handler.GetTaggedValue());
    if (newLen > newArrPos) {
        newArr->Trim(thread_, newArrPos);
    }

    if (isSharedFunction_) {
        // CAS: atomically replace old POLY array with new expanded one
        auto firstOffset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * index;
        auto *ptiPtr = static_cast<void *>(*pti_);
        auto expected = arr.GetTaggedValue().GetRawData();
        auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, firstOffset,
            expected, newArr.GetTaggedValue().GetRawData());
        if (oldValue != expected) {
            // CAS lost: another Worker already changed the array. Do NOT SetAsMega. Skip caching.
            return;
        }
        // CAS won. Publish barrier: AtomicSetPrimitive is a raw CAS with no barrier bookkeeping.
        WriteBarrier(thread_, ptiPtr, firstOffset, newArr.GetTaggedValue().GetRawData());
        // Companion Hole: TryLoadICByValue's element poly branch
        // requires slot[index+1] == Hole. Named IC never reads slot[index+1].
        pti_->SetICSlot(thread_, index + 1, JSTaggedValue::Hole());
    } else {
        SetMultiIcSlotLocked(index, newArr.GetTaggedValue(), index + 1, JSTaggedValue::Hole());
    }
}

void ProfileTypeInfoNexus::AddHandlerWithoutKey(JSHandle<JSTaggedValue> hclass, JSHandle<JSTaggedValue> handler,
                                                JSHandle<JSTaggedValue> keyForMegaIC,
                                                MegaICCache::MegaICKind kind) const
{
    if (!CanCacheSendableIC(hclass, handler)) {
        return;
    }
    TieringManager::NotifyICChanged(thread_, pti_->GetMethod(thread_));
    ALLOW_LOCAL_TO_SHARE_WEAK_REF_HANDLE;
    auto index = slotId_;
    if (IsNamedGlobalIC(GetKind())) {
        pti_->SetICSlot(thread_, index, handler.GetTaggedValue());
        return;
    }
    auto profileData = pti_->GetICSlot(thread_, slotId_);
    ASSERT(!profileData.IsHole() || isSharedFunction_);

    // Sendable function IC — shared-heap ProfileTypeInfo is visible across Workers.
    // All slot transitions are single-slot CAS so that the [WHC, Handler] pair is never observed in
    // a half-written state. MONO is stored as a shared-heap TaggedArray of MONO_CASE_NUM(2)
    // [WeakHClass, Handler] in slot[index]; slot[index+1] is the companion Hole
    // which TryLoadICByValue's element poly branch requires and the named IC never reads.
    if (isSharedFunction_) {
        // Acquire fence: Pair with the writer's release CAS so array field writes (WHC, Hdl) are visible.
        std::atomic_thread_fence(std::memory_order_acquire);
        if (profileData.IsUndefined()) {
            auto factory = thread_->GetEcmaVM()->GetFactory();
            JSHandle<TaggedArray> monoArr = factory->NewSOldSpaceTaggedArray(MONO_CASE_NUM);
            // hclass/handler ownership is guaranteed by CanCacheSendableIC: both writes below
            // are legal shared->shared references and go through the regular write barrier.
            monoArr->Set(thread_, 0, GetWeakRef(hclass.GetTaggedValue()));
            monoArr->Set(thread_, 1, handler.GetTaggedValue());
            auto firstOffset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * index;
            auto *ptiPtr = static_cast<void *>(*pti_);
            auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, firstOffset,
                JSTaggedValue::Undefined().GetRawData(),
                monoArr.GetTaggedValue().GetRawData());
            if (oldValue == JSTaggedValue::Undefined().GetRawData()) {
                // CAS won, publish barrier: raw CAS has no GC bookkeeping.
                WriteBarrier(thread_, ptiPtr, firstOffset, monoArr.GetTaggedValue().GetRawData());
                // Companion Hole.
                pti_->SetICSlot(thread_, index + 1, JSTaggedValue::Hole());
            }
            // CAS lost: another Worker already populated the slot. Do NOT SetAsMega. Just
            // skip caching this miss; the winner's state stays.
            return;
        }
        if (profileData.IsTaggedArray()) {
            // MONO(2)→POLY(4) or POLY add.
            AddWithoutKeyPoly(hclass, handler, index, profileData, keyForMegaIC, kind);
            return;
        }
        SetAsMega();
        return;
    }

    if (profileData.IsUndefined()) {
        SetMultiIcSlotLocked(index, GetWeakRef(hclass.GetTaggedValue()),
            index + 1, handler.GetTaggedValue());
        return;
    }
    if (!profileData.IsWeak() && profileData.IsTaggedArray()) {  // POLY
        AddWithoutKeyPoly(hclass, handler, index, profileData, keyForMegaIC, kind);
        return;
    }
    // MONO to POLY
    auto factory = thread_->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> newArr = factory->NewTaggedArray(POLY_CASE_NUM);
    uint32_t arrIndex = 0;
    newArr->Set(thread_, arrIndex++, pti_->GetICSlot(thread_, index));
    newArr->Set(thread_, arrIndex++, pti_->GetICSlot(thread_, index + 1));
    newArr->Set(thread_, arrIndex++, GetWeakRef(hclass.GetTaggedValue()));
    newArr->Set(thread_, arrIndex, handler.GetTaggedValue());

    SetMultiIcSlotLocked(index, newArr.GetTaggedValue(), index + 1, JSTaggedValue::Hole());
}

void ProfileTypeInfoNexus::AddHandlerWithKey(JSHandle<JSTaggedValue> key, JSHandle<JSTaggedValue> hclass,
                                             JSHandle<JSTaggedValue> handler) const
{
    // Keyed IC layout stores the key (a local-heap string) in
    // slot[i] and a TaggedArray in slot[i+1] — it cannot be installed with a
    // single-pointer CAS and both values are local-heap objects on this path.
    if (isSharedFunction_) {
        SetAsMega();
        return;
    }
    TieringManager::NotifyICChanged(thread_, pti_->GetMethod(thread_));
    ALLOW_LOCAL_TO_SHARE_WEAK_REF_HANDLE;
    if (IsValueGlobalIC(GetKind())) {
        AddGlobalHandlerKey(key, handler);
        return;
    }
    auto profileData = pti_->GetICSlot(thread_, slotId_);
    ASSERT(!profileData.IsHole());
    auto index = slotId_;
    if (profileData.IsUndefined()) {
        const int arrayLength = 2;
        JSHandle<TaggedArray> newArr = thread_->GetEcmaVM()->GetFactory()->NewTaggedArray(arrayLength);
        newArr->Set(thread_, 0, GetWeakRef(hclass.GetTaggedValue()));
        newArr->Set(thread_, 1, handler.GetTaggedValue());
        SetMultiIcSlotLocked(index, key.GetTaggedValue(), index + 1, newArr.GetTaggedValue());
        return;
    }
    if (key.GetTaggedValue() != profileData) {
        SetMultiIcSlotLocked(index, JSTaggedValue::Hole(), index + 1, JSTaggedValue::Hole());
        return;
    }
    JSTaggedValue patchValue = pti_->GetICSlot(thread_, index + 1);
    ASSERT(patchValue.IsTaggedArray());
    JSHandle<TaggedArray> arr(thread_, patchValue);
    const uint32_t step = 2;
    if (arr->GetLength() > step) {  // POLY
        uint32_t newLen = arr->GetLength() + step;
        if (newLen > CACHE_MAX_LEN) {
            SetMultiIcSlotLocked(index, JSTaggedValue::Hole(), index + 1, JSTaggedValue::Hole());
            return;
        }
        auto factory = thread_->GetEcmaVM()->GetFactory();
        JSHandle<TaggedArray> newArr = factory->NewTaggedArray(newLen);
        newArr->Set(thread_, 0, GetWeakRef(hclass.GetTaggedValue()));
        newArr->Set(thread_, 1, handler.GetTaggedValue());
        for (uint32_t i = 0; i < arr->GetLength(); i += step) {
            newArr->Set(thread_, i + step, arr->Get(thread_, i));
            newArr->Set(thread_, i + step + 1, arr->Get(thread_, i + 1));
        }
        pti_->SetICSlot(thread_, index + 1, newArr.GetTaggedValue());
        return;
    }
    // MONO
    auto factory = thread_->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> newArr = factory->NewTaggedArray(POLY_CASE_NUM);
    uint32_t arrIndex = 0;
    newArr->Set(thread_, arrIndex++, arr->Get(thread_, 0));
    newArr->Set(thread_, arrIndex++, arr->Get(thread_, 1));
    newArr->Set(thread_, arrIndex++, GetWeakRef(hclass.GetTaggedValue()));
    newArr->Set(thread_, arrIndex++, handler.GetTaggedValue());

    pti_->SetICSlot(thread_, index + 1, newArr.GetTaggedValue());
}

void ProfileTypeInfoNexus::AddGlobalHandlerKey(JSHandle<JSTaggedValue> key, JSHandle<JSTaggedValue> handler) const
{
    // PropertyBox handlers are local-heap objects and global
    // records are per-worker state — never cache them into a shared PTI.
    if (isSharedFunction_) {
        SetAsMega();
        return;
    }
    ALLOW_LOCAL_TO_SHARE_WEAK_REF_HANDLE;
    auto index = slotId_;
    const uint8_t step = 2;
    JSTaggedValue indexVal = pti_->GetICSlot(thread_, index);
    if (indexVal.IsUndefined()) {
        auto factory = thread_->GetEcmaVM()->GetFactory();
        JSHandle<TaggedArray> newArr = factory->NewTaggedArray(step);
        newArr->Set(thread_, 0, GetWeakRef(key.GetTaggedValue()));
        newArr->Set(thread_, 1, handler.GetTaggedValue());
        pti_->SetICSlot(thread_, index, newArr.GetTaggedValue());
        return;
    }
    ASSERT(indexVal.IsTaggedArray());
    JSHandle<TaggedArray> arr(thread_, indexVal);
    uint32_t newLen = arr->GetLength() + step;
    if (newLen > CACHE_MAX_LEN) {
        pti_->SetICSlot(thread_, index, JSTaggedValue::Hole());
        return;
    }
    auto factory = thread_->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> newArr = factory->NewTaggedArray(newLen);
    newArr->Set(thread_, 0, GetWeakRef(key.GetTaggedValue()));
    newArr->Set(thread_, 1, handler.GetTaggedValue());

    for (uint32_t i = 0; i < arr->GetLength(); i += step) {
        newArr->Set(thread_, i + step, arr->Get(thread_, i));
        newArr->Set(thread_, i + step + 1, arr->Get(thread_, i + 1));
    }
    pti_->SetICSlot(thread_, index, newArr.GetTaggedValue());
}

void ProfileTypeInfoNexus::AddGlobalRecordHandler(JSHandle<JSTaggedValue> handler) const
{
    // PropertyBox is a local-heap object, SharedToLocal is prohibited.
    if (isSharedFunction_) {
        SetAsMega();
        return;
    }
    TieringManager::NotifyICChanged(thread_, pti_->GetMethod(thread_));
    uint32_t index = slotId_;
    pti_->SetICSlot(thread_, index, handler.GetTaggedValue());
}

void ProfileTypeInfoNexus::SetAsMega() const
{
    if (!pti_->GetICSlot(thread_, slotId_).IsHole()) {
        TieringManager::NotifyICChanged(thread_, pti_->GetMethod(thread_));
    }
    if (IsGlobalIC(kind_)) {
        pti_->SetICSlot(thread_, slotId_, JSTaggedValue::Hole());
    } else {
        SetMultiIcSlotLocked(slotId_, JSTaggedValue::Hole(), slotId_ + 1, JSTaggedValue::Hole());
    }
}

void ProfileTypeInfoNexus::SetAsMegaIfUndefined() const
{
    if (pti_->GetICSlot(thread_, slotId_).IsUndefined()) {
        SetAsMega();
    }
}

void ProfileTypeInfoNexus::SetAsMegaForTraceSlowMode([[maybe_unused]] ObjectOperator &op) const
{
#if ECMASCRIPT_ENABLE_TRACE_LOAD
    if (op.IsFoundDict()) {
        SetAsMegaForTrace(JSTaggedValue(ProfileTypeInfoNexus::MegaState::DICT_MEGA));
    } else if (!op.IsFound()) {
        SetAsMegaForTrace(JSTaggedValue(ProfileTypeInfoNexus::MegaState::NOTFOUND_MEGA));
    } else {
        SetAsMega();
    }
#else
    SetAsMega();
#endif
}

void ProfileTypeInfoNexus::SetAsMegaForTrace(JSTaggedValue value) const
{
    if (IsGlobalIC(kind_)) {
        pti_->SetICSlot(thread_, slotId_, JSTaggedValue::Hole());
    } else if (isSharedFunction_) {
        SetMultiIcSlotLocked(slotId_, JSTaggedValue::Hole(), slotId_ + 1, JSTaggedValue::Hole());
    } else {
        SetMultiIcSlotLocked(slotId_, JSTaggedValue::Hole(), slotId_ + 1, value);
    }
}

ProfileTypeInfoNexus::ICState ProfileTypeInfoNexus::GetMegaState() const
{
    if (IsGlobalIC(kind_)) {
        return ICState::MEGA;
    }
    auto profileDataSecond = pti_->GetICSlot(thread_, slotId_ + 1);
    if (profileDataSecond.IsString()) {
        return ICState::IC_MEGA;
    } else {
        return ICState::MEGA;
    }
}

ProfileTypeInfoNexus::ICState ProfileTypeInfoNexus::GetICState() const
{
    auto profileData = pti_->GetICSlot(thread_, slotId_);
    if (profileData.IsUndefined()) {
        return ICState::UNINIT;
    }

    if (profileData.IsHole()) {
        return GetMegaState();
    }

    switch (kind_) {
        case ICKind::NamedLoadIC:
        case ICKind::NamedStoreIC:
            if (profileData.IsWeak()) {
                return ICState::MONO;
            }
            ASSERT(profileData.IsTaggedArray());
            // Sendable MONO is a TaggedArray[WHC, Hdl] (length 2).
            // Non-Sendable MONO is a WeakRef, so any TaggedArray is POLY.
            if (isSharedFunction_) {
                auto *arr = TaggedArray::Cast(profileData.GetTaggedObject());
                return arr->GetLength() == MONO_CASE_NUM ? ICState::MONO : ICState::POLY;
            }
            return ICState::POLY;
        case ICKind::LoadIC:
        case ICKind::StoreIC: {
            if (profileData.IsWeak()) {
                return ICState::MONO;
            }
            if (profileData.IsTaggedArray()) {
                TaggedArray *array = TaggedArray::Cast(profileData.GetTaggedObject());
                return array->GetLength() == MONO_CASE_NUM ? ICState::MONO : ICState::POLY;
            }
            profileData = pti_->GetICSlot(thread_, slotId_ + 1);
            TaggedArray *array = TaggedArray::Cast(profileData.GetTaggedObject());
            return array->GetLength() == MONO_CASE_NUM ? ICState::MONO : ICState::POLY;
        }
        case ICKind::NamedGlobalLoadIC:
        case ICKind::NamedGlobalStoreIC:
        case ICKind::NamedGlobalTryLoadIC:
        case ICKind::NamedGlobalTryStoreIC:
            ASSERT(profileData.IsPropertyBox());
            return ICState::MONO;
        case ICKind::GlobalLoadIC:
        case ICKind::GlobalStoreIC: {
            ASSERT(profileData.IsTaggedArray());
            TaggedArray *array = TaggedArray::Cast(profileData.GetTaggedObject());
            return array->GetLength() == MONO_CASE_NUM ? ICState::MONO : ICState::POLY;
        }
        default:
            LOG_ECMA(FATAL) << "this branch is unreachable";
            UNREACHABLE();
            break;
    }
    return ICState::UNINIT;
}

std::string ProfileTypeInfoNexus::ICStateToString(ProfileTypeInfoNexus::ICState state)
{
    switch (state) {
        case ICState::UNINIT:
            return "uninit";
        case ICState::MONO:
            return "mono";
        case ICState::POLY:
            return "poly";
        case ICState::MEGA:
            return "mega";
        case ICState::IC_MEGA:
            return "ic_mega";
        default:
            LOG_ECMA(FATAL) << "this branch is unreachable";
            UNREACHABLE();
            break;
    }
}

}  // namespace panda::ecmascript
