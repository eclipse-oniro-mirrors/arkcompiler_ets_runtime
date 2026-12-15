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

#ifndef ECMASCRIPT_MEM_CONCURRENT_YOUNG_GC_H
#define ECMASCRIPT_MEM_CONCURRENT_YOUNG_GC_H

#include <array>
#include <atomic>
#include <vector>

#include "common_components/taskpool/task.h"
#include "ecmascript/mem/heap.h"
#include "ecmascript/mem/young_gc_evacuator.h"
#include "ecmascript/platform/mutex.h"

namespace panda::ecmascript {
class ConcurrentYoungGC {
public:
    explicit ConcurrentYoungGC(Heap *heap);
    ~ConcurrentYoungGC() = default;

    NO_COPY_SEMANTIC(ConcurrentYoungGC);
    NO_MOVE_SEMANTIC(ConcurrentYoungGC);

    bool CanStart() const;
    bool TryStart();
    void RecordInitialPause();
    void WaitFinished();
    void HandleUpdateFinished();
    void HandleDeferredCallback();

    size_t GetFrozenRSetRegionCount() const
    {
        return frozenRSetRegions_.size();
    }

    uintptr_t GetWaterLine() const
    {
        return waterLine_;
    }

    size_t GetPromotedSize() const
    {
        return promotedSize_.load(std::memory_order_relaxed);
    }

    size_t GetCopiedSize() const
    {
        return copiedSize_.load(std::memory_order_relaxed);
    }

    size_t GetYoungTargetCapacity() const
    {
        return youngTargetCapacity_;
    }

    size_t GetEdenReserveCapacity() const
    {
        return edenReserveCapacity_;
    }

    size_t GetCopiedSurvivorCapacity() const
    {
        return copiedSurvivorCapacity_;
    }

    size_t GetNextYoungCapacityFloor() const
    {
        return nextYoungCapacityFloor_;
    }

    void RecordCopy(bool promoted, size_t size)
    {
        if (promoted) {
            promotedSize_.fetch_add(size, std::memory_order_relaxed);
        } else {
            copiedSize_.fetch_add(size, std::memory_order_relaxed);
        }
    }

    void BeginCopy()
    {
        activeCopyCount_.fetch_add(1, std::memory_order_acquire);
    }

    void EndCopy()
    {
        if (activeCopyCount_.fetch_sub(1, std::memory_order_seq_cst) == 1 &&
            waitingForCopy_.load(std::memory_order_seq_cst)) {
            LockHolder lock(waitMutex_);
            waitCV_.SignalAll();
        }
    }

private:
    enum class UpdateWorkloadKind : uint8_t {
        DESTINATION,
        WHOLE_YOUNG_DESTINATION,
        INCOMING_RSET,
    };

    struct UpdateWorkload {
        Region *region {nullptr};
        UpdateWorkloadKind kind {UpdateWorkloadKind::DESTINATION};
    };

    YoungGCTlabAllocator *GetTlabAllocator(uint32_t threadIndex)
    {
        return &tlabAllocators_.at(threadIndex);
    }

    void InitializeRelocation();
    void PrepareYoungSpaceBudget();
    void FinalizeYoungSpaceBudget();
    void RecordConcurrentCycle();
    void SelectWholeRegions();
    bool TryMoveWholeRegion(Region *region);
    void PrepareWholeRegionRSets();
    void FreezeIncomingRSets();
    void UpdateRootsAndWeakReferences();
    WeakRootVisitor CreateWeakRootVisitor();
    TaggedObject *UpdateWeakRoot(TaggedObject *object);

    void StartCopyTasks();
    void ProcessCopyTask(uint32_t threadIndex);
    Region *GetNextCopyRegion();
    void WaitForCopyQuiescence();
    uint32_t CalculateTaskCount(size_t workloadCount) const;

    void StartUpdateTasks();
    void ProcessUpdateTask(uint32_t threadIndex);
    UpdateWorkload *GetNextUpdateWorkload();
    void UpdateDestinationRegion(Region *region, YoungGCConcurrentUpdateVisitor &visitor);
    void UpdateWholeYoungRegion(Region *region, YoungGCConcurrentUpdateVisitor &visitor);
    void UpdateIncomingRSet(Region *region, YoungGCConcurrentUpdateVisitor &visitor);
    void NotifyUpdateFinished();

    void UpdatePromotedTrackInfo();
    void SweepWholeRegions();
    void MergeRememberedSets();
    void Finish();
    void PostGC();
    void FinishStatistics();

    Heap *heap_ {nullptr};
    JSThread *thread_ {nullptr};
    uintptr_t waterLine_ {0};
    size_t originalNewSpaceSize_ {0};
    size_t youngTargetCapacity_ {0};
    size_t edenReserveCapacity_ {0};
    size_t wholeYoungCapacity_ {0};
    size_t copiedSurvivorCapacity_ {0};
    size_t nextYoungCapacityFloor_ {0};
    double concurrentCycleStartTimeMs_ {0};
    uint64_t cycleId_ {0};
    float initialPauseMs_ {0};
    size_t initialRootForwardCount_ {0};
    size_t weakForwardCount_ {0};
    size_t weakClearCount_ {0};
    uint32_t copyTaskCount_ {0};
    uint32_t updateTaskCount_ {0};
    std::atomic<size_t> copiedSize_ {0};
    std::atomic<size_t> promotedSize_ {0};
    std::atomic<size_t> activeCopyCount_ {0};

    std::array<YoungGCTlabAllocator, common::MAX_TASKPOOL_THREAD_NUM + 1> tlabAllocators_ {};
    std::vector<Region *> sourceRegions_ {};
    std::vector<Region *> copyRegions_ {};
    std::vector<Region *> wholeYoungRegions_ {};
    std::vector<Region *> wholePromotedRegions_ {};
    std::atomic<size_t> copyRegionIndex_ {0};
    std::atomic<size_t> runningCopyTaskCount_ {0};

    std::vector<Region *> frozenRSetRegions_ {};
    std::vector<UpdateWorkload> updateWorkloads_ {};
    std::atomic<size_t> updateWorkloadIndex_ {0};
    std::atomic<size_t> runningUpdateTaskCount_ {0};

    std::atomic<bool> waitingForCopy_ {false};
    bool updateFinished_ {false};
    Mutex waitMutex_ {};
    ConditionVariable waitCV_ {};

    friend class ConcurrentYoungCopyTask;
    friend class ConcurrentYoungUpdateTask;
};

class ConcurrentYoungCopyTask final : public common::Task {
public:
    ConcurrentYoungCopyTask(int32_t id, ConcurrentYoungGC *youngGC) : Task(id), youngGC_(youngGC) {}
    ~ConcurrentYoungCopyTask() override = default;

    bool Run(uint32_t threadIndex) override;

    NO_COPY_SEMANTIC(ConcurrentYoungCopyTask);
    NO_MOVE_SEMANTIC(ConcurrentYoungCopyTask);

private:
    ConcurrentYoungGC *youngGC_ {nullptr};
};

class ConcurrentYoungUpdateTask final : public common::Task {
public:
    ConcurrentYoungUpdateTask(int32_t id, ConcurrentYoungGC *youngGC) : Task(id), youngGC_(youngGC) {}
    ~ConcurrentYoungUpdateTask() override = default;

    bool Run(uint32_t threadIndex) override;

    NO_COPY_SEMANTIC(ConcurrentYoungUpdateTask);
    NO_MOVE_SEMANTIC(ConcurrentYoungUpdateTask);

private:
    ConcurrentYoungGC *youngGC_ {nullptr};
};
}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_MEM_CONCURRENT_YOUNG_GC_H
