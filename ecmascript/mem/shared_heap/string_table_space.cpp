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

#include "common_components/log/log.h"
#include "ecmascript/mem/cms_mem/slot_space_config.h"
#include "ecmascript/mem/heap.h"
#include "ecmascript/mem/heap_region_allocator.h"
#include "ecmascript/mem/shared_heap/string_table_space-inl.h"

namespace panda::ecmascript {

StringTableSpace::StringTableSpace(SharedHeap *heap, size_t initialCapacity, size_t maximumCapacity)
    : Space(heap, heap->GetHeapRegionAllocator(), MemSpaceType::SHARED_STRING_TABLE_SPACE, initialCapacity,
             maximumCapacity),
      stringTableSweeper_(heap, this)
{
    allocator_.Initialize(ENTRY_SLOT_SIZE, &regionChainManager_);
    // nullptr local heap: this space belongs to SharedHeap and is used by every VM in the process.
    regionChainManager_.Initialize(nullptr, ENTRY_SLOT_SIZE, this);
    // A concurrent sweep reports the manager that just finished through this callback; the
    // space parks it until TryFillSweptRegion()/FinishFillSweptRegion() drains it.
    regionChainManager_.SetSweptChainManagerCallback([](Space *ownerSpace,
                                                        CMSRegionChainManager *sweptManager) {
        static_cast<StringTableSpace *>(ownerSpace)->AddSweptRegionChainManager(sweptManager);
    });
    gcAllocator_.Initialize(ENTRY_SLOT_SIZE, &gcRegionChainManager_);
    gcRegionChainManager_.Initialize(nullptr, ENTRY_SLOT_SIZE, this);
}

StringTableSpace::~StringTableSpace()
{
    // A sweep queues its emptied regions here and nothing else reaches them, so they have to be
    // freed by ReclaimRegions() before the space goes away.
    ASSERT(pendingReclaimFromRegions_.empty());
}

Region *StringTableSpace::AllocateRegion(JSThread *thread, Mutex *allocateLock)
{
    // A region carries the slot free list of its own size class, so the allocator needs the size.
    return heapRegionAllocator_->AllocateAlignedRegion(this, DEFAULT_REGION_SIZE, thread, heap_,
                                                       false, ENTRY_SLOT_SIZE, allocateLock);
}

uintptr_t StringTableSpace::ExpandAndAllocate(JSThread *thread)
{
    // One lock covers try-allocate, the region allocation and the retry, like
    // SharedSparseSpace::AllocateWithExpand: a slow OOM path inside AllocateAlignedRegion
    // unlocks it before it can take the suspend locks.
    LockHolder lock(allocateLock_);
    // In order to avoid expand twice by different threads, try allocate first.
    uintptr_t result = TryAllocateFromAllocatorNoLock();
    if (LIKELY(result > 0)) {
        return result;
    }
    Region *region = AllocateRegion(thread, &allocateLock_);
    allocator_.Expand(region);
    IncreaseCommitted(region->GetCapacity());
    result = TryAllocateFromAllocatorNoLock();
    // The fresh region hands out at least one slot, and real OOM never returns from
    // AllocateAlignedRegion (it throws or fatals), so this is an invariant, not an error path.
    ASSERT(result != 0);
    return result;
}

void StringTableSpace::PrepareSweeping()
{
    // STW: no mutator is allocating, so allocateLock_ is not needed here. The manager resets the
    // alive counters while summing them, and that sum is this round's survivor size.
    allocator_.Discard();
    lastRoundAliveSize_ = regionChainManager_.PrepareSweeping(pendingReclaimFromRegions_);
}

void StringTableSpace::Sweep()
{
    allocator_.Discard();
    // Same snapshot as PrepareSweeping, for the inline sweep path.
    lastRoundAliveSize_ = regionChainManager_.Sweep(pendingReclaimFromRegions_);
}

void StringTableSpace::AsyncSweep([[maybe_unused]] bool isMain)
{
    // The manager is published through the callback once its last pending region is done.
    regionChainManager_.ConcurrentSweep(CMSRegionChainManager::SweepMode::SWEEP_ALL);
}

void StringTableSpace::AddSweptRegionChainManager(CMSRegionChainManager *sweptRegionChainManager)
{
    LockHolder holder(sweptChainManagerMutex_);
    sweptChainManagers_.emplace_back(sweptRegionChainManager);
}

void StringTableSpace::DrainSweptChainManagers()
{
    std::vector<CMSRegionChainManager *> sweptChainManagers;
    {
        LockHolder holder(sweptChainManagerMutex_);
        std::swap(sweptChainManagers_, sweptChainManagers);
    }
    for (CMSRegionChainManager *sweptRegionChainManager : sweptChainManagers) {
        sweptRegionChainManager->FinishSweeping();
    }
}

bool StringTableSpace::TryFillSweptRegion()
{
    // The finished concurrent sweep is drained in the call that observes it: leaving a half finished
    // manager behind would keep its regions out of the next sweep.
    DrainSweptChainManagers();
    return true;
}

bool StringTableSpace::FinishFillSweptRegion()
{
    DrainSweptChainManagers();
    return true;
}

void StringTableSpace::ReclaimFromRegions()
{
    std::vector<Region *> regions;
    std::swap(regions, pendingReclaimFromRegions_);
    for (Region *region : regions) {
        // The committed size was already decreased by the sweep through ownerSpace_ when the region
        // became empty, so only the memory itself is released here.
        region->DeleteLocalToShareRSet();
        heapRegionAllocator_->FreeRegion(region, 0);
    }
}

void StringTableSpace::ReclaimRegions(size_t cachedSize)
{
    // The in-flight free list points into the regions freed below, so drop it first: the next
    // Allocate() must expand again instead of handing out memory that went back to the system.
    allocator_.Discard();
    // Regions a sweep emptied are no longer reachable through the region chain, so the pending
    // queue has to be drained first or those regions leak.
    ReclaimFromRegions();
    EnumerateRegions([this, cachedSize](Region *region) {
        ClearAndFreeRegion(region, cachedSize);
    });
    // Those chain nodes now point at freed regions, and GetRegionCount()/EnumerateRegions() walk
    // them, so the chain must be dropped together with the regions.
    regionChainManager_.ClearRegionList();
    // The cached free lists point into the regions freed above, so they have to go as well.
    regionChainManager_.DiscardSlotFreeLists();
    // A failed or interrupted compaction can leave target regions behind, so the space still owns
    // them and has to release them here. The per-thread bump allocators live in the pass driver,
    // which finalized them when its last task finished.
    gcAllocator_.Discard();
    gcRegionChainManager_.EnumerateRegions([this](Region *region) {
        heapRegionAllocator_->FreeRegion(region, 0);
    });
    gcRegionChainManager_.ClearRegionList();
    committedSize_ = 0;
}

void StringTableSpace::PrepareForCompaction()
{
    ASSERT(gcRegionChainManager_.IsEmpty());
    // The in-flight free list may point into a region that is about to be parked, so mutators
    // must take the expansion slow path into a fresh region afterwards.
    allocator_.Discard();
    regionChainManager_.PrepareCompact(pendingReclaimFromRegions_);
    // Every region left the chain, so the committed size restarts from zero; fresh regions and
    // the to-regions merged at finalize account for themselves again. The per-thread bump
    // allocators were finalized at the end of the previous pass and start this one empty.
    committedSize_ = 0;
}

std::pair<uintptr_t, size_t> StringTableSpace::AllocateBufferSync()
{
    // Mirrors SlotSpace::AllocateBufferSyncByIdx for the single entry size class: try the current
    // to-region first, then attach a fresh one. The gcAllocator_ only ever bumps through fresh
    // regions, so the carved buffer is contiguous.
    size_t maxBufferSize = (SlotSpaceConfig::MAX_GC_TLAB_BUFFER_SIZE + ENTRY_SLOT_SIZE - 1) /
                            ENTRY_SLOT_SIZE * ENTRY_SLOT_SIZE;
    LockHolder holder(gcAllocatorMutex_);
    auto result = gcAllocator_.TryAllocateBuffer(maxBufferSize);
    if (result.first > 0) {
        return result;
    }
    // The OOM path reports through the allocating thread when one is given and fatals
    // otherwise; it never returns nullptr.
    Region *region = AllocateRegion(nullptr, &gcAllocatorMutex_);
    gcAllocator_.Expand(region);
    result = gcAllocator_.TryAllocateBuffer(maxBufferSize);
    ASSERT(result.first > 0);
    return result;
}

void StringTableSpace::MergeToGCRegions()
{
    // Every caller reaches here inside SuspendAll (SharedHeap::Reclaim, GlobalCC finalize), and
    // the concurrent sweep of the main chain finished before the merge, so no lock is needed
    // The pass driver finalized the per-thread to-slot bump allocators before its last
    // waiter returned, so no cursor points into the regions published here.
    gcAllocator_.Discard();
    gcRegionChainManager_.EnumerateRegions([this](Region *region) {
        region->ResetSwept();
        region->ClearMarkGCBitset();
        region->ResetAliveObject();
        regionChainManager_.AddNewRegion(region);
        IncreaseCommitted(region->GetCapacity());
    });
    gcRegionChainManager_.ClearRegionList();
    // The round just rebuilt the table densely, and the copies carry no marks, so the region
    // sweep cannot supply an alive sum; recording the merged committed size keeps the next
    // round from compacting twice in a row.
    lastRoundAliveSize_ = committedSize_;
}

bool StringTableSpace::MarkSlot(uintptr_t entry)
{
    Region *objectRegion = Region::ObjectAddressToRange(entry);
    ASSERT(objectRegion != nullptr);
    ASSERT(objectRegion->InStringTableSpace());
    if (objectRegion->AtomicMark(reinterpret_cast<void *>(entry))) {
        objectRegion->IncreaseAliveObject(ENTRY_SLOT_SIZE);
        return true;
    }
    return false;
}

}  // namespace panda::ecmascript
