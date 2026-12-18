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

#ifndef ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SPACE_H
#define ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SPACE_H

#include <utility>
#include <vector>

#include "ecmascript/mem/cms_mem/cms_region_chain_manager.h"
#include "ecmascript/mem/cms_mem/slot_allocator.h"
#include "ecmascript/mem/space.h"
#include "ecmascript/mem/visitor.h"
#include "ecmascript/mem/shared_heap/string_table_sweeper.h"
#include "ecmascript/platform/mutex.h"
#include "ecmascript/string/entry_allocator.h"

namespace panda::ecmascript {

class SharedHeap;

// Holds the entries of the shared string table. An entry is a 16-byte slot, not a JS object: it is
// never freed on its own, it only dies together with its region when a sweep finds it unmarked.
class StringTableSpace : public Space, public EntryAllocator {
public:
    static constexpr size_t ENTRY_SLOT_SIZE = 16;
    // Compaction pays off only when less than this fraction of the committed slot memory stayed
    // alive in the previous round: the copy costs roughly the alive bytes while the reclaim
    // saves the dead bytes.
    static constexpr double COMPACT_ALIVE_RATIO_THRESHOLD = 0.5;

    StringTableSpace(SharedHeap *heap, size_t initialCapacity, size_t maximumCapacity);
    ~StringTableSpace() override;
    NO_COPY_SEMANTIC(StringTableSpace);
    NO_MOVE_SEMANTIC(StringTableSpace);

    inline uint32_t GetRegionCount() const override;
    void ReclaimRegions(size_t cachedSize = 0) override;

    // Frees the regions the last sweep emptied. SharedHeap calls it once all sweep tasks
    // have finished, so the queue is drained without a lock.
    void ReclaimFromRegions();
    // Regions queued by the last sweep that still wait to be freed. Tests use it to check
    // that a reclaim path really drains the queue.
    size_t GetPendingReclaimCount() const
    {
        return pendingReclaimFromRegions_.size();
    }

    template <typename Callback>
    void EnumerateRegions(Callback &&cb) const
    {
        regionChainManager_.EnumerateRegions(cb);
    }

    // Marks one entry slot alive; the string table weak pass and NewEntry call it for every entry
    // they keep. The concurrent sweep may call it from several threads, which is safe because
    // AtomicMark() is atomic per mark bit and the alive size is only accumulated once per slot.
    static bool MarkSlot(uintptr_t entry);

    // Decides the round's slot GC mode from the previous round's survival snapshot: compact
    // when the table is fragmented enough that copying the survivors beats sweeping in place.
    // A zero committed size means an empty space, which never needs compaction.
    bool ShouldCompact() const
    {
        if (committedSize_ == 0) {
            return false;
        }
        double aliveRatio = static_cast<double>(lastRoundAliveSize_) / static_cast<double>(committedSize_);
        return aliveRatio < COMPACT_ALIVE_RATIO_THRESHOLD;
    }

    // STW: every mutator is suspended while these run.
    void PrepareSweeping();
    void Sweep();
    void AsyncSweep(bool isMain);
    bool TryFillSweptRegion();
    bool FinishFillSweptRegion();
    // Called through the callback the constructor registers on the region chain manager.
    void AddSweptRegionChainManager(CMSRegionChainManager *sweptRegionChainManager);

    void MergeToGCRegions();

    // Entry compaction for SharedCC and SharedFullGC. Called in STW before the string table
    // weak pass: parks the whole main chain; the fused weak pass then relocates every live
    // entry out of the parked regions (region-driven: only FROM-flagged regions move) while
    // mutators, when running at all, can only expand into fresh regions.
    // Caller contract: the previous round's async clear task and slot sweep must already be
    // waited and drained when this is entered — SharedHeap::Prepare(true) provides both on
    // every production entry. PrepareCompact's assertions only check that settled state; the
    // guarantee itself comes from the upstream preparation flow.
    void PrepareForCompaction();

    // Carves a contiguous to-slot buffer for one compaction pass thread: tries the current
    // to-region first and attaches a fresh one under gcAllocatorMutex_ when it ran out. The
    // per-thread bump allocators live in the pass driver (EcmaStringTableCleaner), which
    // finalizes them before the merge.
    std::pair<uintptr_t, size_t> AllocateBufferSync();

    // Returns a ENTRY_SLOT_SIZE aligned slot, or 0 when no region can be provided any more.
    template <size_t SIZE>
    ARK_INLINE uintptr_t Allocate(JSThread *thread);

    // EntryAllocator: the single-size, template-free allocation path ChainedHashMap uses for
    // every entry.
    inline uintptr_t AllocateEntry(JSThread *thread) override;

    // The dedicated sweep driver this space owns; SharedHeap::GetStringTableSweeper()
    // delegates here.
    StringTableSweeper *GetStringTableSweeper()
    {
        return &stringTableSweeper_;
    }

private:
    Region *AllocateRegion(JSThread *thread, Mutex *allocateLock);
    uintptr_t ExpandAndAllocate(JSThread *thread);
    // Caller must hold allocateLock_.
    inline uintptr_t TryAllocateFromAllocatorNoLock();
    // Finishes every region chain manager that completed a concurrent sweep.
    void DrainSweptChainManagers();

    // One lock covers the fast try-allocate, the region allocation and the retry, mirroring
    // SharedSparseSpace::AllocateWithExpand: the OOM path inside AllocateAlignedRegion needs it
    // handed over so it can unlock before taking the suspend locks.
    Mutex allocateLock_;
    SlotAllocator allocator_ {};
    CMSRegionChainManager regionChainManager_ {};
    // Compaction target: kept on its own chain manager so the sweep of the current GC never sees
    // the to-regions. The two must always be paired: SlotAllocator::Expand() adds to the manager
    // it was initialized with.
    SlotAllocator gcAllocator_ {};
    CMSRegionChainManager gcRegionChainManager_ {};
    // Serializes the to-slot buffer refills (buffer carving plus fresh-region expansion).
    Mutex gcAllocatorMutex_ {};

    StringTableSweeper stringTableSweeper_;
    // Alive bytes of the round that just ended, captured by the region sweep (which resets the
    // counters while summing them) or by the compaction merge; the next round's ShouldCompact()
    // reads it.
    size_t lastRoundAliveSize_ {0};
    std::vector<Region *> pendingReclaimFromRegions_ {};
    std::vector<CMSRegionChainManager *> sweptChainManagers_ {};
    Mutex sweptChainManagerMutex_ {};
};

}  // namespace panda::ecmascript
#endif  // ECMASCRIPT_MEM_SHARED_HEAP_STRING_TABLE_SPACE_H
