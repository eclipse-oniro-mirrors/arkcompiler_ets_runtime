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

#include "ecmascript/base/config.h"

#if ENABLE_CONCURRENT_COPY
#include "ecmascript/mem/young_gc_evacuator-inl.h"

#include "ecmascript/free_object.h"
#include "ecmascript/mem/barriers.h"
#include "ecmascript/mem/concurrent_young_gc.h"
#include "ecmascript/mem/heap-inl.h"
#include "ecmascript/mem/sparse_space.h"

namespace panda::ecmascript {
void YoungGCTlabAllocator::Setup(Heap *heap)
{
    heap_ = heap;
    survivor_.space = heap->GetYoungToSpace();
    survivor_.prepareOldToNew = false;
    promotion_.space = heap->GetToSpace();
    promotion_.prepareOldToNew = true;
}

void YoungGCTlabAllocator::Initialize()
{
    ASSERT(survivor_.region == nullptr);
    ASSERT(promotion_.region == nullptr);
    survivor_.allocator.Reset();
    promotion_.allocator.Reset();
}

void YoungGCTlabAllocator::Retire(AllocationBuffer &buffer)
{
    if (buffer.region == nullptr) {
        return;
    }
    uintptr_t top = buffer.allocator.GetTop();
    if (buffer.allocator.Available() != 0) {
        FreeObject::FillFreeObject(heap_, top, buffer.allocator.Available());
    }
    buffer.region->SetHighWaterMark(top);
    buffer.allocator.Reset();
    buffer.region = nullptr;
}

void YoungGCTlabAllocator::Finalize()
{
    Retire(survivor_);
    Retire(promotion_);
}

uintptr_t YoungGCTlabAllocator::Allocate(AllocationBuffer &buffer, size_t size, bool allowFailure)
{
    uintptr_t result = buffer.allocator.Allocate(size);
    if (result != 0) {
        return result;
    }
    Retire(buffer);
    Region *region = allowFailure ? buffer.space->TryExpandSync(buffer.prepareOldToNew)
                                  : buffer.space->ForceExpandSync(buffer.prepareOldToNew);
    if (region == nullptr) {
        return 0;
    }
    buffer.region = region;
    buffer.allocator.Reset(region->GetBegin(), region->GetEnd());
    result = buffer.allocator.Allocate(size);
    ASSERT(result != 0);
    return result;
}

uintptr_t YoungGCTlabAllocator::Allocate(size_t size, bool promote, bool &actualPromoted)
{
    ASSERT(AlignUp(size, static_cast<size_t>(MemAlignment::MEM_ALIGN_OBJECT)) == size);
    if (!promote) {
        uintptr_t result = Allocate(survivor_, size, true);
        if (result != 0) {
            actualPromoted = false;
            return result;
        }
    }
    actualPromoted = true;
    return Allocate(promotion_, size, false);
}

TaggedObject *YoungGCEvacuator::Copy(TaggedObject *fromObject)
{
    youngGC_->BeginCopy();
    MarkWord markWord(fromObject, ACQUIRE_LOAD);
    if (markWord.IsForwardingAddress()) {
        youngGC_->EndCopy();
        return markWord.ToForwardingAddress();
    }
    Region *fromRegion = Region::ObjectAddressToRange(fromObject);
    ASSERT(fromRegion->IsFromRegion());
    ASSERT(fromRegion->InYoungSpace());
    ASSERT(fromRegion->Test(fromObject));

    JSHClass *klass = markWord.GetJSHClass();
    size_t size = klass->SizeFromJSHClass(fromObject);
    bool shouldPromote =
        fromRegion->BelowAgeMark() || (fromRegion->HasAgeMark() && ToUintPtr(fromObject) < youngGC_->GetWaterLine());
    bool actualPromoted = false;
    uintptr_t toAddress = allocator_->Allocate(size, shouldPromote, actualPromoted);
    ASSERT(toAddress != 0);
    if (memcpy_s(ToVoidPtr(toAddress), size, fromObject, size) != EOK) {
        LOG_FULL(FATAL) << "Young concurrent evacuation memcpy_s failed";
    }

    std::atomic_thread_fence(std::memory_order_seq_cst);
    MarkWordType oldValue = markWord.GetValue();
    MarkWordType result =
        Barriers::AtomicSetPrimitive(fromObject, 0, oldValue, MarkWord::FromForwardingAddress(toAddress));
    if (result == oldValue) {
        auto toObject = reinterpret_cast<TaggedObject *>(toAddress);
        Region *toRegion = Region::ObjectAddressToRange(toObject);
        toRegion->AtomicMark(toObject);
        toRegion->IncreaseAliveObject(size);
        youngGC_->RecordCopy(actualPromoted, size);
        heap_->OnMoveEvent(ToUintPtr(fromObject), toObject, size);
        youngGC_->EndCopy();
        return toObject;
    }

    // The failed CAS reads the winner's forwarding address with relaxed ordering.
    std::atomic_thread_fence(std::memory_order_acquire);
    ASSERT(MarkWord::IsForwardingAddress(result));
    FreeObject::FillFreeObject(heap_, toAddress, size);
    TaggedObject *toObject = MarkWord::ToForwardingAddress(result);
    youngGC_->EndCopy();
    return toObject;
}
}  // namespace panda::ecmascript
#endif  // ENABLE_CONCURRENT_COPY
