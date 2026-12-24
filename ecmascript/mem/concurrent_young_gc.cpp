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
#include "ecmascript/mem/gc_pause_scope.h"
#include "ecmascript/mem/concurrent_young_gc.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "common_components/taskpool/taskpool.h"
#include "ecmascript/frames.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/js_array.h"
#include "ecmascript/dfx/hprof/moved_object_scanner.h"
#include "ecmascript/mem/parallel_evacuator.h"
#include "ecmascript/mem/concurrent_sweeper.h"
#include "ecmascript/mem/mem_controller.h"
#include "ecmascript/mem/object_xray.h"
#include "ecmascript/mem/partial_gc.h"
#include "ecmascript/mem/verification.h"
#include "ecmascript/mem/work_manager-inl.h"
#include "ecmascript/mem/young_gc_evacuator-inl.h"

namespace panda::ecmascript {
namespace {
constexpr size_t YOUNG_HEADROOM_REGION_COUNT = 2;
constexpr double DEFAULT_YOUNG_SURVIVAL_RATE = 0.5;

size_t AlignPredictedBytes(double bytes, size_t limit)
{
    if (!std::isfinite(bytes) || bytes >= static_cast<double>(limit)) {
        return limit;
    }
    return std::min(AlignUp(static_cast<size_t>(std::max(bytes, 0.0)), DEFAULT_REGION_SIZE), limit);
}

// Entry guards prevent new compiled calls while copying. Frames already
// running at the safepoint can return directly into unbarriered code.
// In that case keep this evacuation in PartialGC's stop-the-world path.
bool CanResumeDuringYoungCopy(JSThread *thread)
{
    if (!thread->HasSwitchedToStwStub()) {
        return true;
    }
    auto *vm = thread->GetEcmaVM();
    if (thread->IsInSubStack() || vm->IsEnableBaselineJit() || vm->IsEnableOsr()) {
        return false;
    }
    auto *frame = const_cast<JSTaggedType *>(thread->GetLastLeaveFrame());
    for (FrameIterator it(frame, thread); !it.Done(); it.Advance()) {
        if (it.IsAotOrJitFunctionFrame()) {
            return false;
        }
    }
    return true;
}

size_t GrowCapacityToFit(size_t capacity, size_t requiredCapacity, size_t maximumCapacity)
{
    while (capacity < requiredCapacity && capacity < maximumCapacity) {
        capacity = std::min(capacity * 2, maximumCapacity);
    }
    return capacity;
}
}  // namespace

ConcurrentYoungGC::ConcurrentYoungGC(Heap *heap) : heap_(heap), thread_(heap->GetJSThread())
{
    for (auto &allocator : tlabAllocators_) {
        allocator.Setup(heap);
    }
    auto mainEvacuator = new YoungGCEvacuator(heap_, GetTlabAllocator(MAIN_THREAD_INDEX), this);
    thread_->InstallYoungGCEvacuator(mainEvacuator);
}

bool ConcurrentYoungGC::CanStart() const
{
    return !G_USE_CMS_GC && !heap_->GetCmsGC() && heap_->IsYoungMark() && heap_->IsParallelGCEnabled() &&
           !heap_->GetEvacuateNonMovableSpace() && !thread_->IsGlobalConcurrentMarking() &&
           !thread_->NeedReadBarrier() && !SharedHeap::GetInstance()->NeedSwitchRBStub() &&
           common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum() > 0;
}

bool ConcurrentYoungGC::TryStart()
{
    if (!CanStart()) {
        return false;
    }
    if (!CanResumeDuringYoungCopy(thread_)) {
        if (heap_->GetEcmaVM()->GetJSOptions().EnableGCTracer()) {
            LOG_GC(INFO) << "ConcurrentYoungGC synchronous evacuation: compiled stack";
        }
        return false;
    }
    // The daemon drains local copies before STW. Never wait for it in the
    // middle of PartialGC: finish synchronously if the drain has started.
    auto *shared = SharedHeap::GetInstance();
    {
        LockHolder lock(shared->localCCDrainMutex_);
        if (shared->localCCCopyStartBlocked_) {
            return false;
        }
        ++shared->activeLocalCCCount_;
    }
    ASSERT(!thread_->IsConcurrentCopying());
    ASSERT(heap_->GetYoungToSpace()->GetRegionCount() == 0);
    ASSERT(heap_->GetToSpace()->GetRegionCount() == 0);

    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::InitialPause", "");
    TRACE_GC(GCStats::Scope::ScopeId::Evacuate, heap_->GetEcmaVM()->GetEcmaGCStats());
    heap_->GetEvacuator()->ProcessWeakLinkedHashMaps();
    heap_->GetPartialGC()->FinishMarking();
    InitializeRelocation();
    // Normalize all roots before resuming the mutator, including weak roots
    // and GlobalEnv fields accessed without a read barrier. As in Local CC,
    // subsequent root stores must use current values obtained through handles
    // or read barriers; roots are not revisited when relocation finishes.
    UpdateRootsAndWeakReferences();
    StartCopyTasks();
    return true;
}

void ConcurrentYoungGC::InitializeRelocation()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::InitializeRelocation", "");
    cycleId_++;
    initialPauseMs_ = 0;
    initialRootForwardCount_ = 0;
    weakForwardCount_ = 0;
    weakClearCount_ = 0;
    copyTaskCount_ = 0;
    updateTaskCount_ = 0;
    waterLine_ = heap_->GetNewSpace()->GetWaterLine();
    originalNewSpaceSize_ = heap_->GetNewSpace()->GetSurvivalObjectSize() +
                            heap_->GetNewSpace()->GetAllocatedSizeSinceGC(heap_->GetNewSpace()->GetTop());
    PrepareYoungSpaceBudget();
    copiedSize_.store(0, std::memory_order_relaxed);
    promotedSize_.store(0, std::memory_order_relaxed);
    activeCopyCount_.store(0, std::memory_order_relaxed);
    sourceRegions_.clear();
    copyRegions_.clear();
    wholeYoungRegions_.clear();
    wholePromotedRegions_.clear();
    copyRegionIndex_.store(0, std::memory_order_relaxed);
    updateWorkloads_.clear();
    updateWorkloadIndex_.store(0, std::memory_order_relaxed);
    frozenRSetRegions_.clear();
    {
        LockHolder lock(waitMutex_);
        updateFinished_ = false;
    }

    heap_->GetNewSpace()->EnumerateRegions([this](Region *region) { sourceRegions_.emplace_back(region); });
    heap_->SwapNewSpace();
    heap_->GetNewSpace()->SetInitialCapacity(edenReserveCapacity_);
    heap_->GetNewSpace()->SetOverShootSize(0);
    // This waterline separates allocations made during the concurrent window from
    // survivors.
    heap_->GetNewSpace()->SetWaterLine(false);
    SelectWholeRegions();
    FinalizeYoungSpaceBudget();
    FreezeIncomingRSets();
    PrepareWholeRegionRSets();

#ifndef EXCLUDE_PGO
    if (auto profiler = heap_->GetEcmaVM()->GetPGOProfiler()) {
        profiler->SuspendByGC();
    }
#endif
    thread_->SetConcurrentYoungGC(true);
    thread_->AcquireReadBarrier(ReadBarrierOwner::YOUNG_GC);
    thread_->SetCCStatus(CCStatus::COPYING);
    GetTlabAllocator(MAIN_THREAD_INDEX)->Initialize();
    concurrentCycleStartTimeMs_ = MemController::GetSystemTimeInMs();
}

void ConcurrentYoungGC::PrepareYoungSpaceBudget()
{
    SemiSpace *newSpace = heap_->GetNewSpace();
    size_t maximumCapacity = newSpace->GetMaximumCapacity();
    size_t targetCapacity = std::clamp(newSpace->GetInitialCapacity(), DEFAULT_REGION_SIZE, maximumCapacity);
    // Use the same effective capacity as the concurrent marking trigger. The
    // overshoot granted before this cycle must not disappear when reserving
    // survivor and mutator space; it is folded into the bounded copy budget.
    targetCapacity += std::min(newSpace->GetOvershootSize(), maximumCapacity - targetCapacity);
    MemController *memController = heap_->GetMemController();
    double allocationSpeed = std::max(memController->GetNewSpaceAllocationThroughputPerMS(),
                                      memController->GetConcurrentYoungAllocationThroughputPerMS());
    double markSpeed = memController->GetNewSpaceConcurrentMarkSpeedPerMS();
    double markDuration = markSpeed > 0 ? static_cast<double>(originalNewSpaceSize_) / markSpeed : 0;
    double evacuationDuration = memController->GetPredictedConcurrentYoungDuration(originalNewSpaceSize_);

    size_t minimumReserve = std::min(maximumCapacity, YOUNG_HEADROOM_REGION_COUNT * DEFAULT_REGION_SIZE);
    size_t edenReserve = 0;
    if (allocationSpeed > 0 && (markDuration > 0 || evacuationDuration > 0)) {
        size_t predictedAllocation =
            AlignPredictedBytes(allocationSpeed * (markDuration + evacuationDuration), maximumCapacity);
        edenReserve = predictedAllocation > maximumCapacity - minimumReserve
                          ? maximumCapacity
                          : predictedAllocation + minimumReserve;
    } else {
        edenReserve = std::max(minimumReserve, AlignUp(targetCapacity / 2, DEFAULT_REGION_SIZE));
    }
    edenReserve = std::min(edenReserve, maximumCapacity);

    double survivalRate = memController->GetPredictedSurvivalRate();
    if (survivalRate <= 0) {
        survivalRate = DEFAULT_YOUNG_SURVIVAL_RATE;
    }
    size_t predictedSurvivor =
        AlignPredictedBytes(static_cast<double>(originalNewSpaceSize_) * survivalRate, maximumCapacity);
    size_t requiredCapacity = edenReserve > maximumCapacity - predictedSurvivor
                                  ? maximumCapacity
                                  : edenReserve + predictedSurvivor;
    targetCapacity = GrowCapacityToFit(targetCapacity, requiredCapacity, maximumCapacity);

    size_t minimumCapacity = std::clamp(heap_->GetEcmaParamConfiguration().GetMinSemiSpaceSize(),
                                        DEFAULT_REGION_SIZE, maximumCapacity);
    nextYoungCapacityFloor_ = GrowCapacityToFit(minimumCapacity, requiredCapacity, maximumCapacity);
    GCStats *gcStats = heap_->GetEcmaVM()->GetEcmaGCStats();
    GCReason reason = gcStats->GetGCReason();
    bool allocationTriggered = reason == GCReason::ALLOCATION_LIMIT || reason == GCReason::ALLOCATION_FAILED ||
        (reason == GCReason::HANDLE_MARKING_FINISHED && gcStats->GetMarkReason() == MarkReason::ALLOCATION_LIMIT);
    if (thread_->IsMainThreadFast() && !Runtime::GetInstance()->IsInBackground() && allocationTriggered) {
        // Shrinking a foreground allocation cycle immediately spends the same
        // root/remark/finalization costs again and promotes short-lived objects
        // earlier. Retain its bounded budget until an idle, background or
        // explicitly requested collection can reconsider the memory footprint.
        nextYoungCapacityFloor_ = targetCapacity;
    }

    youngTargetCapacity_ = targetCapacity;
    edenReserveCapacity_ = std::min(edenReserve, youngTargetCapacity_);
    wholeYoungCapacity_ = 0;
    copiedSurvivorCapacity_ = youngTargetCapacity_ - edenReserveCapacity_;
}

void ConcurrentYoungGC::FinalizeYoungSpaceBudget()
{
    ASSERT(edenReserveCapacity_ + wholeYoungCapacity_ <= youngTargetCapacity_);
    copiedSurvivorCapacity_ = youngTargetCapacity_ - edenReserveCapacity_ - wholeYoungCapacity_;

    SemiSpace *newSpace = heap_->GetNewSpace();
    size_t concurrentActiveCapacity = edenReserveCapacity_ + wholeYoungCapacity_;
    ASSERT(newSpace->GetCommittedSize() <= concurrentActiveCapacity);
    newSpace->SetInitialCapacity(concurrentActiveCapacity);
    newSpace->SetOverShootSize(0);

    YoungToSpace *youngToSpace = heap_->GetYoungToSpace();
    ASSERT(youngToSpace->GetCommittedSize() == 0);
    youngToSpace->SetInitialCapacity(copiedSurvivorCapacity_);
    youngToSpace->SetMaximumCapacity(copiedSurvivorCapacity_);
    youngToSpace->SetOvershootSize(0);
}

void ConcurrentYoungGC::RecordConcurrentCycle()
{
    SemiSpace *newSpace = heap_->GetNewSpace();
    size_t allocatedSize = newSpace->GetAllocatedSizeSinceGC(newSpace->GetTop());
    double duration = MemController::GetSystemTimeInMs() - concurrentCycleStartTimeMs_;
    heap_->GetMemController()->RecordConcurrentYoungCycle(originalNewSpaceSize_, allocatedSize, duration);
}

void ConcurrentYoungGC::SelectWholeRegions()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::SelectWholeRegions", "");
    std::vector<std::pair<size_t, Region *>> sortedRegions;
    sortedRegions.reserve(sourceRegions_.size());
    for (Region *region : sourceRegions_) {
        if (region->IsFreshRegion() && TryMoveWholeRegion(region)) {
            continue;
        }
        sortedRegions.emplace_back(region->AliveObject(), region);
    }
    std::sort(sortedRegions.begin(), sortedRegions.end());
    for (auto iterator = sortedRegions.rbegin(); iterator != sortedRegions.rend(); iterator++) {
        Region *region = iterator->second;
        if (TryMoveWholeRegion(region)) {
            continue;
        }
        region->SetRegionTypeFlag(RegionTypeFlag::FROM);
        copyRegions_.emplace_back(region);
    }
}

bool ConcurrentYoungGC::TryMoveWholeRegion(Region *region)
{
    double aliveRate = static_cast<double>(region->AliveObject()) / region->GetSize();
    bool moveToOld = region->BelowAgeMark() && aliveRate >= MIN_OBJECT_SURVIVAL_RATE;
    bool moveToYoung =
        region->IsFreshRegion() ||
        (!region->HasAgeMark() && !region->BelowAgeMark() &&
         (aliveRate >= MIN_OBJECT_SURVIVAL_RATE || heap_->GetFromSpaceDuringEvacuation()->CommittedSizeIsLarge()));
    if (moveToOld && heap_->MoveYoungRegionToOld(region)) {
        wholePromotedRegions_.emplace_back(region);
        RecordCopy(true, region->AliveObject());
        return true;
    }
    if (!moveToYoung) {
        return false;
    }
    size_t regionCapacity = region->GetCapacity();
    if (regionCapacity > youngTargetCapacity_ - edenReserveCapacity_ - wholeYoungCapacity_) {
        return false;
    }
    wholeYoungCapacity_ += regionCapacity;
    if (!heap_->MoveYoungRegion(region)) {
        wholeYoungCapacity_ -= regionCapacity;
        return false;
    }
    wholeYoungRegions_.emplace_back(region);
    RecordCopy(false, region->AliveObject());
    return true;
}

void ConcurrentYoungGC::PrepareWholeRegionRSets()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::PrepareWholeRegionRSets", "");
    auto prepareLocalToShare = [](Region *region) {
        region->CreateLocalToShareRememberedSet();
        region->SwapLocalToShareRSetForCS();
    };
    for (Region *region : wholeYoungRegions_) {
        prepareLocalToShare(region);
    }
    for (Region *region : wholePromotedRegions_) {
        prepareLocalToShare(region);
        region->CreateOldToNewRememberedSet();
        region->SwapOldToNewRSetForCS();
    }
}

void ConcurrentYoungGC::FreezeIncomingRSets()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::FreezeIncomingRSets", "");
    heap_->EnumerateNonNewSpaceRegions([this](Region *region) {
        if (region->InNewToOldSet()) {
            return;
        }
        region->SwapOldToNewRSetForCS();
        // A region without a frozen set needs neither an update workload nor
        // a merge. Concurrent mutator stores still use its active RSet.
        if (region->HasSweepingOldToNewRSet()) {
            frozenRSetRegions_.emplace_back(region);
        }
    });
}

TaggedObject *ConcurrentYoungGC::UpdateWeakRoot(TaggedObject *object)
{
    Region *region = Region::ObjectAddressToRange(object);
    if (region->InNewToNewSet() || region->InNewToOldSet()) {
        return region->Test(object) ? object : nullptr;
    }
    if (region->InSharedHeap() || !region->InYoungSpace() || !region->IsFromRegion()) {
        return object;
    }
    if (!region->Test(object)) {
        return nullptr;
    }
    MarkWord markWord(object, ACQUIRE_LOAD);
    if (markWord.IsForwardingAddress()) {
        return markWord.ToForwardingAddress();
    }
    return thread_->GetYoungGCEvacuator()->Copy(object);
}

WeakRootVisitor ConcurrentYoungGC::CreateWeakRootVisitor()
{
    return [this](TaggedObject *object) -> TaggedObject * {
        TaggedObject *updated = UpdateWeakRoot(object);
        if (updated == nullptr) {
            weakClearCount_++;
        } else if (updated != object) {
            weakForwardCount_++;
        }
        return updated;
    };
}

void ConcurrentYoungGC::UpdateRootsAndWeakReferences()
{
    {
        ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::UpdateWeakRoots", "");
        WeakRootVisitor weakVisitor = CreateWeakRootVisitor();
        heap_->GetEcmaVM()->ProcessReferences(weakVisitor);
        thread_->IterateWeakEcmaGlobalStorage(weakVisitor);
        heap_->GetEcmaVM()->ProcessSnapShotEnv(weakVisitor);
        heap_->GetEcmaVM()->ProcessPendingRemovalLocalModules(weakVisitor);
        thread_->UpdateJitCodeMapReference(weakVisitor);
        heap_->GetEcmaVM()->IterateWeakGlobalEnvList(weakVisitor);
    }
    YoungGCUpdateRootVisitor rootVisitor(thread_->GetYoungGCEvacuator());
    {
        ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::UpdateRoots", "");
        // Young tracking includes newly created normal handles and the xref
        // roots. Old normal handles cannot themselves need Young forwarding.
        ObjectXRay::VisitVMRoots(heap_->GetEcmaVM(), rootVisitor, GlobalVisitType::YOUNG_GLOBAL_VISIT);
    }
    // GlobalEnv accessors and generated stubs load these fields without a read
    // barrier. Update every live environment before the mutator resumes, just
    // as Local CC does; updating the environment object alone is not enough.
    {
        ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::UpdateGlobalEnv", "");
        heap_->GetEcmaVM()->IterateGlobalEnvField(rootVisitor);
    }
#if ECMASCRIPT_ENABLE_ARK_STEED
    auto *refs = heap_->GetEmbeddedCodeRefSet();
    if (!refs->IsEmpty()) {
        refs->VisitYoungTargets(rootVisitor);
        if (!refs->UpdateYoungTargets()) {
            LOG_GC(FATAL) << "Failed to update ArkSteed embedded young references";
        }
    }
#endif
    initialRootForwardCount_ = rootVisitor.GetForwardedCount();
    weakClearCount_ += rootVisitor.GetClearedCount();
}

uint32_t ConcurrentYoungGC::CalculateTaskCount(size_t workloadCount) const
{
    uint32_t maxTaskCount =
        std::min(heap_->GetMaxEvacuateTaskCount(), common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum());
    ASSERT(maxTaskCount > 0);
    constexpr size_t REGION_PER_TASK = 8;
    size_t desired = std::max<size_t>(1, (workloadCount + REGION_PER_TASK - 1) / REGION_PER_TASK);
    return static_cast<uint32_t>(std::min<size_t>(desired, maxTaskCount));
}

void ConcurrentYoungGC::StartCopyTasks()
{
    if (copyRegions_.empty()) {
        // No source objects can be copied by the mutator either. Root updates
        // have completed synchronously before this entry point.
        ASSERT(activeCopyCount_.load(std::memory_order_acquire) == 0);
        StartUpdateTasks();
        return;
    }
    uint32_t taskCount = CalculateTaskCount(copyRegions_.size());
    copyTaskCount_ = taskCount;
    runningCopyTaskCount_.store(taskCount, std::memory_order_seq_cst);
    for (uint32_t index = 0; index < taskCount; index++) {
        common::Taskpool::GetCurrentTaskpool()->PostTask(
            std::make_unique<ConcurrentYoungCopyTask>(thread_->GetThreadId(), this));
    }
}

Region *ConcurrentYoungGC::GetNextCopyRegion()
{
    size_t index = copyRegionIndex_.fetch_add(1, std::memory_order_relaxed);
    return index < copyRegions_.size() ? copyRegions_[index] : nullptr;
}

void ConcurrentYoungGC::ProcessCopyTask(uint32_t threadIndex)
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::CopyTask", "");
    YoungGCTlabAllocator *allocator = GetTlabAllocator(threadIndex);
    allocator->Initialize();
    YoungGCEvacuator evacuator(heap_, allocator, this);
    Region *region = GetNextCopyRegion();
    while (region != nullptr) {
        ASSERT(region->IsFromRegion() && region->InYoungSpace());
        region->IterateAllMarkedBits([&evacuator](void *memory) {
            auto object = reinterpret_cast<TaggedObject *>(memory);
            MarkWord markWord(object, ACQUIRE_LOAD);
            TaggedObject *toObject =
                markWord.IsForwardingAddress() ? markWord.ToForwardingAddress() : evacuator.Copy(object);
            Region::ObjectAddressToRange(toObject)->AtomicMark(toObject);
        });
        region = GetNextCopyRegion();
    }
    allocator->Finalize();
    if (runningCopyTaskCount_.fetch_sub(1, std::memory_order_seq_cst) == 1) {
        WaitForCopyQuiescence();
        StartUpdateTasks();
    }
}

void ConcurrentYoungGC::WaitForCopyQuiescence()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::WaitForCopyQuiescence", "");
    // A mutator that lost a forwarding CAS may still be retiring its allocation.
    // Pair this check with EndCopy so the last assist cannot miss the waiter.
    LockHolder lock(waitMutex_);
    waitingForCopy_.store(true, std::memory_order_seq_cst);
    while (activeCopyCount_.load(std::memory_order_seq_cst) != 0) {
        waitCV_.Wait(&waitMutex_);
    }
    waitingForCopy_.store(false, std::memory_order_seq_cst);
}

void ConcurrentYoungGC::StartUpdateTasks()
{
    updateWorkloads_.clear();
    updateWorkloadIndex_.store(0, std::memory_order_relaxed);
    heap_->GetYoungToSpace()->EnumerateRegions([this](Region *region) {
        updateWorkloads_.push_back({region, UpdateWorkloadKind::DESTINATION});
    });
    heap_->GetToSpace()->EnumerateRegions([this](Region *region) {
        updateWorkloads_.push_back({region, UpdateWorkloadKind::DESTINATION});
    });
    for (Region *region : wholeYoungRegions_) {
        updateWorkloads_.push_back({region, UpdateWorkloadKind::WHOLE_YOUNG_DESTINATION});
    }
    for (Region *region : wholePromotedRegions_) {
        updateWorkloads_.push_back({region, UpdateWorkloadKind::DESTINATION});
    }
    for (Region *region : frozenRSetRegions_) {
        updateWorkloads_.push_back({region, UpdateWorkloadKind::INCOMING_RSET});
    }

    if (updateWorkloads_.empty()) {
        NotifyUpdateFinished();
        return;
    }
    uint32_t taskCount = CalculateTaskCount(updateWorkloads_.size());
    updateTaskCount_ = taskCount;
    runningUpdateTaskCount_.store(taskCount, std::memory_order_seq_cst);
    for (uint32_t index = 0; index < taskCount; index++) {
        common::Taskpool::GetCurrentTaskpool()->PostTask(
            std::make_unique<ConcurrentYoungUpdateTask>(thread_->GetThreadId(), this));
    }
}

ConcurrentYoungGC::UpdateWorkload *ConcurrentYoungGC::GetNextUpdateWorkload()
{
    size_t index = updateWorkloadIndex_.fetch_add(1, std::memory_order_relaxed);
    return index < updateWorkloads_.size() ? &updateWorkloads_[index] : nullptr;
}

void ConcurrentYoungGC::UpdateDestinationRegion(Region *region, YoungGCConcurrentUpdateVisitor &visitor)
{
    ASSERT(region->IsToRegion() || region->InNewToNewSet() || region->InNewToOldSet());
    region->IterateAllMarkedBits([&visitor](void *memory) {
        auto object = reinterpret_cast<TaggedObject *>(memory);
        JSHClass *hclass = object->SynchronizedGetClass();
        ObjectXRay::VisitObjectBody<VisitType::OLD_GC_VISIT>(object, hclass, visitor);
    });
}

void ConcurrentYoungGC::UpdateWholeYoungRegion(Region *region, YoungGCConcurrentUpdateVisitor &visitor)
{
    ASSERT(region->InNewToNewSet());
    uintptr_t freeStart = region->GetBegin();
    uintptr_t allocatedEnd = region->GetBegin() + region->GetAllocatedBytes();
    auto materializeDeadRange = [this, region](uintptr_t start, uintptr_t end) {
        if (start == end) {
            return;
        }
        FreeObject::FillFreeObject(heap_, start, end - start);
        // The pre-GC LocalToShare RSet is frozen in the sweeping set. Mutator writes
        // use the active set and must not be cleared by the concurrent updater.
        region->AtomicClearSweepingLocalToShareRSetInRange(start, end);
    };
    region->IterateAllMarkedBits([&visitor, &freeStart, &materializeDeadRange](void *memory) {
        uintptr_t objectStart = ToUintPtr(memory);
        ASSERT(freeStart <= objectStart);
        materializeDeadRange(freeStart, objectStart);

        auto object = reinterpret_cast<TaggedObject *>(memory);
        JSHClass *hclass = object->SynchronizedGetClass();
        size_t objectSize = hclass->SizeFromJSHClass(object);
        ObjectXRay::VisitObjectBody<VisitType::OLD_GC_VISIT>(object, hclass, visitor);
        freeStart = objectStart + objectSize;
    });
    ASSERT(freeStart <= allocatedEnd);
    materializeDeadRange(freeStart, allocatedEnd);
}

void ConcurrentYoungGC::UpdateIncomingRSet(Region *region, YoungGCConcurrentUpdateVisitor &visitor)
{
    region->AtomicIterateAllSweepingOldToNewRSetBits([&visitor, region](void *memory, auto type) -> bool {
        return visitor.UpdateSlot(ObjectSlotBase<decltype(type)::value>(ToUintPtr(memory)), region, false);
    });
}

void ConcurrentYoungGC::ProcessUpdateTask([[maybe_unused]] uint32_t threadIndex)
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::UpdateTask", "");
    YoungGCConcurrentUpdateVisitor visitor(thread_);
    UpdateWorkload *workload = GetNextUpdateWorkload();
    while (workload != nullptr) {
        switch (workload->kind) {
            case UpdateWorkloadKind::DESTINATION:
                UpdateDestinationRegion(workload->region, visitor);
                break;
            case UpdateWorkloadKind::WHOLE_YOUNG_DESTINATION:
                UpdateWholeYoungRegion(workload->region, visitor);
                break;
            case UpdateWorkloadKind::INCOMING_RSET:
                UpdateIncomingRSet(workload->region, visitor);
                break;
            default:
                UNREACHABLE();
        }
        workload = GetNextUpdateWorkload();
    }
    if (runningUpdateTaskCount_.fetch_sub(1, std::memory_order_seq_cst) == 1) {
        NotifyUpdateFinished();
    }
}

void ConcurrentYoungGC::NotifyUpdateFinished()
{
    auto *shared = SharedHeap::GetInstance();
    LockHolder lock(waitMutex_);
    thread_->SetCCStatus(CCStatus::COPY_FINISHED);
    thread_->SetCheckSafePointStatus();
    updateFinished_ = true;
    waitCV_.SignalAll();
    // The daemon can now stop the mutator and finish the merge on its behalf.
    LockHolder drainLock(shared->localCCDrainMutex_);
    ASSERT(shared->activeLocalCCCount_ > 0);
    if (--shared->activeLocalCCCount_ == 0) {
        shared->localCCDrainCV_.SignalAll();
    }
}

void ConcurrentYoungGC::WaitFinished()
{
    GCPauseScope pause(thread_, TriggerGCType::YOUNG_GC, GCPauseScope::Phase::WAIT);
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::WaitFinished", "");
    LockHolder lock(waitMutex_);
    while (!updateFinished_) {
        waitCV_.Wait(&waitMutex_);
    }
}

void ConcurrentYoungGC::UpdatePromotedTrackInfo()
{
#ifndef EXCLUDE_PGO
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::UpdatePromotedTrackInfo", "");
    if (!thread_->IsPGOProfilerEnable()) {
        return;
    }
    std::shared_ptr<pgo::PGOProfiler> profiler = thread_->GetEcmaVM()->GetPGOProfiler();
    if (profiler == nullptr) {
        return;
    }
    auto updateRegion = [this, &profiler](Region *region) {
        region->IterateAllMarkedBits([this, &profiler](void *memory) {
            auto object = reinterpret_cast<TaggedObject *>(memory);
            JSHClass *hclass = object->GetClass();
            if (!hclass->IsJSArray()) {
                return;
            }
            JSTaggedValue trackInfo = JSArray::Cast(object)->GetTrackInfo(thread_);
            if (trackInfo.IsHeapObject()) {
                profiler->UpdateTrackSpaceFlag(trackInfo.GetTaggedObject(), RegionSpaceFlag::IN_OLD_SPACE);
            }
        });
    };
    heap_->GetToSpace()->EnumerateRegions(updateRegion);
    for (Region *region : wholePromotedRegions_) {
        updateRegion(region);
    }
#endif
}

void ConcurrentYoungGC::SweepWholeRegions()
{
    TRACE_GC(GCStats::Scope::ScopeId::SweepNewToOldRegions, heap_->GetEcmaVM()->GetEcmaGCStats());
    if (!wholePromotedRegions_.empty()) {
        heap_->GetSweeper()->SweepNewToOldRegions();
        heap_->GetSweeper()->PostTask(TriggerGCType::YOUNG_GC);
    }
}

void ConcurrentYoungGC::MergeRememberedSets()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::MergeRememberedSets", "");
    for (Region *region : frozenRSetRegions_) {
        region->MergeOldToNewRSetForCS();
    }
    for (Region *region : wholeYoungRegions_) {
        region->MergeLocalToShareRSetForCS();
    }
    for (Region *region : wholePromotedRegions_) {
        region->MergeOldToNewRSetForCS();
        region->MergeLocalToShareRSetForCS();
    }
}

void ConcurrentYoungGC::Finish()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::FinalPause", "");
    ASSERT(thread_->NeedReadBarrier());
    ASSERT(thread_->IsConcurrentYoungGC());
    TRACE_GC(GCStats::Scope::ScopeId::EvacuateSpace, heap_->GetEcmaVM()->GetEcmaGCStats());

    RecordConcurrentCycle();
    MovedObjectScanner::ScanLocalPartialGC(heap_);
    // Initial root updates and the mutator's read barriers keep roots current.
    // Workers have completed heap-field updates before this pause. Finalizers
    // queued during initial weak-root processing run in HandleUpdateFinished.
    GetTlabAllocator(MAIN_THREAD_INDEX)->Finalize();
    UpdatePromotedTrackInfo();
    MergeRememberedSets();
    SweepWholeRegions();
    heap_->GetNewSpace()->SetInitialCapacity(youngTargetCapacity_);
    heap_->GetNewSpace()->SetOverShootSize(0);
    heap_->GetNewSpace()->MergeYoungToSpace(heap_->GetYoungToSpace());
    ASSERT(heap_->GetNewSpace()->GetCommittedSize() <= youngTargetCapacity_);
    heap_->GetNewSpace()->SetWaterLineAfterConcurrentYoungGC();
    heap_->GetYoungToSpace()->SetInitialCapacity(heap_->GetNewSpace()->GetMaximumCapacity());
    heap_->GetYoungToSpace()->SetMaximumCapacity(heap_->GetNewSpace()->GetMaximumCapacity());
    heap_->GetYoungToSpace()->SetOvershootSize(0);
    heap_->GetOldSpace()->MergeYoungPromotionToSpace(heap_->GetToSpace());
    heap_->GetJSThread()->UpdateYoungGlobalList();
    heap_->GetJSThread()->ClearToBeDeletedNodes();
    heap_->AdjustBySurvivalRate(originalNewSpaceSize_, GetCopiedSize(), GetPromotedSize());

    if (UNLIKELY(heap_->ShouldVerifyHeap())) {
        Verification::VerifyEvacuate(heap_);
    }
    heap_->GetPartialGC()->FinishConcurrentYoungGC();

    thread_->ReleaseReadBarrier(ReadBarrierOwner::YOUNG_GC);
    thread_->SetCCStatus(CCStatus::READY);
    thread_->SetConcurrentYoungGC(false);
    heap_->ResumeConcurrentYoungGC();
    heap_->ProcessGCListeners();
}

void ConcurrentYoungGC::PostGC()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::PostGC", "");
    TRACE_GC(GCStats::Scope::ScopeId::EvacuateRegion, heap_->GetEcmaVM()->GetEcmaGCStats());
    if (thread_->TryRestoreNormalStubs()) {
#ifndef EXCLUDE_PGO
        if (auto profiler = heap_->GetEcmaVM()->GetPGOProfiler()) {
            profiler->ResumeByGC();
        }
#endif
    }
    heap_->SetGCState(false);
}

void ConcurrentYoungGC::HandleUpdateFinished()
{
    GCPauseScope pause(thread_, TriggerGCType::YOUNG_GC, GCPauseScope::Phase::FINAL);
    ASSERT(thread_->IsConcurrentYoungGC());
    // Safepoints can observe COPY_FINISHED before the last worker releases
    // the shared-heap drain counter and stops using this collector.
    WaitFinished();
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "ConcurrentYoungGC::HandleUpdateFinished", "");
    bool onOwner = JSThread::GetCurrent() == thread_;
    {
#ifndef EXCLUDE_JIT
        // The shared GC daemon already stopped all mutators and JIT threads.
        std::optional<Jit::JitGCLockHolder> lock;
        if (onOwner) {
            lock.emplace(thread_);
            // LockJitMutex can park the owner, allowing a shared GC to finish this cycle.
            if (!thread_->IsConcurrentYoungGC()) {
                return;
            }
        }
#endif
        TRACE_GC(GCStats::Scope::ScopeId::Finish, heap_->GetEcmaVM()->GetEcmaGCStats());
        Finish();
        PostGC();
    }
    FinishStatistics();
    if (onOwner) {
        heap_->ProcessGCCallback();
    } else {
        // A shared collection may drain this heap under STW. Finalizers can
        // execute JS and must run on the owner after it resumes.
        heap_->deferredYoungCallback_.store(true, std::memory_order_release);
        thread_->SetCheckSafePointStatus();
    }
}

void ConcurrentYoungGC::HandleDeferredCallback()
{
    if (heap_->deferredYoungCallback_.exchange(false, std::memory_order_acq_rel)) {
        GCPauseScope pause(thread_, TriggerGCType::YOUNG_GC, GCPauseScope::Phase::CALLBACK);
        heap_->ProcessGCCallback();
    }
}

void ConcurrentYoungGC::RecordInitialPause()
{
    initialPauseMs_ = heap_->GetEcmaVM()->GetEcmaGCStats()->GetScopeDuration(GCStats::Scope::ScopeId::TotalGC);
}

void ConcurrentYoungGC::FinishStatistics()
{
    GCStats *stats = heap_->GetEcmaVM()->GetEcmaGCStats();
    if (heap_->GetEcmaVM()->GetJSOptions().EnableGCTracer()) {
        // One GC is counted by the initial summary. This completion record
        // reports its separate final pause and completed relocation sizes.
        LOG_GC(INFO) << "ConcurrentYoungGC complete: vm=" << heap_->GetEcmaVM()
                     << " cycle=" << cycleId_ << " initialPauseMs=" << initialPauseMs_
                     << " finalPauseMs=" << stats->GetScopeDuration(GCStats::Scope::ScopeId::EvacuateSpace)
                     << " finalWithPostGCMs=" << stats->GetScopeDuration(GCStats::Scope::ScopeId::Finish)
                     << " copiedBytes=" << GetCopiedSize() << " promotedBytes=" << GetPromotedSize()
                     << " initialRootForwards=" << initialRootForwardCount_
                     << " initialWeakForwards=" << weakForwardCount_
                     << " initialWeakClears=" << weakClearCount_
                     << " copyTasks=" << copyTaskCount_ << " updateTasks=" << updateTaskCount_
                     << " incomingRSetRegions=" << frozenRSetRegions_.size()
                     << " heapBytes=" << heap_->GetHeapObjectSize();
    }
    // Every final-pause Scope above must end before this reset. Finalizers can
    // invoke JS and start another GC, so reset before ProcessGCCallback().
    stats->ClearConcurrentYoungGCScopes();
}

bool ConcurrentYoungCopyTask::Run(uint32_t threadIndex)
{
    youngGC_->ProcessCopyTask(threadIndex);
    return true;
}

bool ConcurrentYoungUpdateTask::Run(uint32_t threadIndex)
{
    youngGC_->ProcessUpdateTask(threadIndex);
    return true;
}
}  // namespace panda::ecmascript
#endif  // ENABLE_CONCURRENT_COPY
