/*
 * Copyright (c) 2022-2025 Huawei Device Co., Ltd.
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

#ifdef ENABLE_HEAP_ALLOCATION_PROFILE
#include "ecmascript/mem/heap.h"
#endif
#include "ecmascript/mem/gc_pause_scope.h"
#include "ecmascript/checkpoint/thread_state_transition.h"
#if defined(ECMASCRIPT_SUPPORT_CPUPROFILER)
#include "ecmascript/dfx/cpu_profiler/cpu_profiler.h"
#endif

#include <algorithm>
#include <limits>

#include "common_components/taskpool/taskpool.h"
#include "ecmascript/cross_vm/unified_gc/unified_gc.h"
#include "ecmascript/cross_vm/unified_gc/unified_gc_marker.h"
#include "ecmascript/js_native_pointer.h"
#include "ecmascript/mem/cms_mem/sticky_sweep_gc.h"
#include "ecmascript/mem/cms_mem/sweep_gc.h"
#include "ecmascript/mem/global_cc/global_cc.h"
#include "ecmascript/mem/global_cc/global_concurrent_marker.h"
#include "ecmascript/mem/global_cc/global_mark_work_manager.h"
#include "ecmascript/mem/concurrent_young_gc.h"
#include "ecmascript/mem/idle_gc_trigger.h"
#include "ecmascript/mem/module_space.h"
#include "ecmascript/mem/local_cmc/cc_evacuator-inl.h"
#include "ecmascript/mem/mem_map_allocator.h"
#include "ecmascript/mem/local_cmc/concurrent_copy_gc.h"
#include "ecmascript/mem/native_area_allocator.h"
#include "ecmascript/mem/native_pointer_space.h"
#include "ecmascript/mem/partial_gc.h"
#include "ecmascript/mem/parallel_evacuator.h"
#include "ecmascript/mem/parallel_marker.h"
#include "ecmascript/mem/shared_heap/shared_concurrent_marker.h"
#include "ecmascript/mem/shared_heap/shared_concurrent_sweeper.h"
#include "ecmascript/mem/shared_heap/shared_full_gc.h"
#include "ecmascript/mem/shared_heap/shared_gc_evacuator.h"
#include "ecmascript/mem/shared_heap/shared_gc_marker-inl.h"
#include "ecmascript/mem/shared_heap/global_gc.h"
#include "ecmascript/mem/shared_heap/global_gc_marker.h"
#include "ecmascript/mem/shared_heap/shared_gc.h"
#include "ecmascript/mem/shared_heap/shared_partial_gc.h"
#include "ecmascript/mem/shared_heap/shared_cc.h"
#include "ecmascript/mem/verification.h"
#include "ecmascript/runtime_call_id.h"
#include "ecmascript/runtime_lock.h"
#include "ecmascript/runtime.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/platform/map.h"
#if !WIN_OR_MAC_OR_IOS_PLATFORM
#include "ecmascript/dfx/hprof/heap_profiler_interface.h"
#include "ecmascript/dfx/hprof/heap_profiler.h"
#endif
#if defined(ECMASCRIPT_SUPPORT_CPUPROFILER)
#include "ecmascript/dfx/cpu_profiler/cpu_profiler.h"
#endif
#include "ecmascript/dfx/tracing/tracing.h"
#include "ecmascript/napi/include/jsnapi_expo.h"
#if defined(ENABLE_DUMP_IN_FAULTLOG)
#include "syspara/parameter.h"
#endif

#ifdef PANDA_JS_ETS_HYBRID_MODE
#include <unistd.h>

#include "ecmascript/cross_vm/cross_vm_operator.h"
#include "ecmascript/dfx/hprof/hybrid/hybrid_heap_profiler.h"
#include "libpandabase/utils/time.h"
#endif

#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT) && defined(PANDA_TARGET_OHOS) && defined(ENABLE_HISYSEVENT)
#include "parameters.h"
#include "hisysevent.h"
static constexpr uint32_t DEC_TO_INT = 100;
static size_t g_threshold = OHOS::system::GetUintParameter<size_t>("persist.dfx.leak.threshold", 85);
static uint64_t g_lastHeapDumpTime = 0;
static bool g_debugLeak = OHOS::system::GetBoolParameter("debug.dfx.tags.enableleak", false);
static constexpr uint64_t HEAP_DUMP_REPORT_INTERVAL = 24 * 3600 * 1000;
static bool g_betaVersion = OHOS::system::GetParameter("const.logsystem.versiontype", "unknown") == "beta";
static bool g_developMode = (OHOS::system::GetParameter("persist.hiview.leak_detector", "unknown") == "enable") ||
                            (OHOS::system::GetParameter("persist.hiview.leak_detector", "unknown") == "true");
static bool g_futVersion = OHOS::system::GetIntParameter("const.product.dfx.fans.stage", 0) == 1;
#endif

namespace panda::ecmascript {

#ifdef PANDA_JS_ETS_HYBRID_MODE
using common::dump::DumpExecutionMode;
using common::dump::DumpReason;
using common::dump::DumpRequest;
using common::dump::DumpScope;

/**
 * @brief Execute a hybrid OOM binary dump.
 *
 * The caller selects this path only for a hybrid runtime. Once selected, the
 * OOM is fully handled here and must not fall back to the legacy dynamic-only
 * dump, even if one participant fails.
 */
static void DumpHybridHeapSnapshotBeforeOOM(EcmaVM *vm, DumpReason reason, bool isProcDump,
                                            const std::string &spaceType, const std::string &heapType)
{
    LOG_ECMA(INFO) << "[HybDump][Dyn] OOM dump begin: scope=" << (isProcDump ? "process" : "vm");
    DumpRequest request;
    request.reason = reason;
    request.oom.spaceType = spaceType;
    request.oom.heapType = heapType;
    request.policy.triggerGC = false;
    request.policy.scope = isProcDump ? DumpScope::PROCESS : DumpScope::VM;
    request.policy.executionMode = DumpExecutionMode::IN_PROCESS;
    request.identity = {static_cast<int32_t>(getpid()), static_cast<int32_t>(JSThread::GetCurrentThreadId()),
                        panda::time::GetCurrentTimeInMillis(true)};
    auto *crossVMOperator = vm == nullptr ? nullptr : vm->GetCrossVMOperator();
    auto *ecmaInterface = crossVMOperator == nullptr ? nullptr : crossVMOperator->GetEcmaVMInterface();
    if (ecmaInterface == nullptr) {
        LOG_ECMA(ERROR) << "[HybDump][Dyn] OOM dump failed: dynamic interface unavailable";
        return;
    }
    auto *stsInterface = Runtime::GetInstance()->GetSTSVMInterface();
    if (stsInterface == nullptr) {
        LOG_ECMA(ERROR) << "[HybDump][Dyn] OOM dump failed: static interface unavailable";
        return;
    }
    bool dumpStaticHeap = stsInterface->IsCurrentThreadAttached();
    if (!dumpStaticHeap) {
        LOG_ECMA(INFO) << "[HybDump][Dyn] Static dump skipped: current thread is not attached to static VM";
    }
    if (!stsInterface->ExecuteHeapDump(request, ecmaInterface, dumpStaticHeap)) {
        LOG_ECMA(ERROR) << "[HybDump][Dyn] OOM dump failed";
    }
}
#endif  // PANDA_JS_ETS_HYBRID_MODE

namespace {
void SwapBackAndPopNativePointerList(NativePointerList &list, NativePointerList::iterator &iter)
{
    *iter = list.back();
    if (iter + 1 == list.end()) {
        list.pop_back();
        iter = list.end();
    } else {
        list.pop_back();
    }
}

void ShrinkNativePointerListWithFactor(NativePointerList &list)
{
    constexpr size_t shrinkFactor = 2;
    if (list.size() < list.capacity() / shrinkFactor) {
        list.shrink_to_fit();
    }
}
}  // namespace

SharedHeap *SharedHeap::instance_ = nullptr;

void SharedHeap::CreateNewInstance()
{
    ASSERT(instance_ == nullptr);
    size_t heapShared = 0;
#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT) && defined(PANDA_TARGET_OHOS) && defined(ENABLE_HISYSEVENT)
    heapShared = OHOS::system::GetUintParameter<size_t>("persist.ark.heap.sharedsize", 0) * 1_MB;
    if (Runtime::GetInstance()->GetEnableLargeHeap()) {
        heapShared = panda::ecmascript::MAX_SHARED_HEAP_SIZE;
    }
#endif
    EcmaParamConfiguration config(EcmaParamConfiguration::HeapType::SHARED_HEAP,
        MemMapAllocator::GetInstance()->GetCapacity(), heapShared);

#if defined(PANDA_TARGET_OHOS) && !defined(STANDALONE_MODE)
    EcmaVM::InitConfigurableParam(config);
#endif
    instance_ = new SharedHeap(config);
}

SharedHeap *SharedHeap::GetInstance()
{
    ASSERT(instance_ != nullptr);
    return instance_;
}

void SharedHeap::DestroyInstance()
{
    ASSERT(instance_ != nullptr);
    instance_->Destroy();
    delete instance_;
    instance_ = nullptr;
}

void SharedHeap::ForceCollectGarbageWithoutDaemonThread(TriggerGCType gcType, GCReason gcReason, JSThread *thread)
{
    GCPauseScope pause(thread, gcType, GCPauseScope::Phase::MAIN);
    ASSERT(gcType != TriggerGCType::SHARED_CC);
    RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
    {
        SuspendAllScope scope(thread);
        SharedGCScope sharedGCScope;  // SharedGCScope should be after SuspendAllScope.
        RecursionScope recurScope(this, HeapType::SHARED_HEAP);
        CheckProfilerEnabled();
        GetEcmaGCStats()->RecordStatisticBeforeGC(gcType, gcReason);
        if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
            // pre gc heap verify
            LOG_ECMA(DEBUG) << "pre gc shared heap verify";
            sharedGCMarker_->MergeBackAndResetRSetWorkListHandler();
            SharedHeapVerification(this, VerifyKind::VERIFY_PRE_SHARED_GC).VerifyAll();
        }
        switch (gcType) { // LCOV_EXCL_BR_LINE
            case TriggerGCType::SHARED_PARTIAL_GC:
            case TriggerGCType::SHARED_GC: {
                sharedGC_->RunPhases();
                break;
            }
            case TriggerGCType::SHARED_FULL_GC: {
                sharedFullGC_->RunPhases();
                break;
            }
            case TriggerGCType::GLOBAL_GC: {
                globalGC_->RunPhases();
                break;
            }
            default: // LOCV_EXCL_BR_LINE
                LOG_ECMA(FATAL) << "this branch is unreachable";
                UNREACHABLE();
                break;
        }
        if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
            // pre gc heap verify
            LOG_ECMA(DEBUG) << "after gc shared heap verify";
            SharedHeapVerification(this, VerifyKind::VERIFY_POST_SHARED_GC).VerifyAll();
        }
        CollectGarbageFinish(false, gcType);
        InvokeSharedNativePointerCallbacks();
    }
    if (gcType != TriggerGCType::SHARED_FULL_GC && gcType != TriggerGCType::GLOBAL_GC &&
        sharedGC_->IsConcurrentProcessStringTable()) {
        Runtime::GetInstance()->GetEcmaStringTable()->GetCleaner()->WaitConcurrentSweepWeakRefTaskAndSuspend(thread);
        SetGCThreadQosPriority(common::PriorityMode::FOREGROUND);
    }
}

void SharedHeap::PushToSendableModuleList(JSTaggedValue module)
{
    ASSERT(module.IsHeapObject() && module.IsInSharedHeap());
    std::lock_guard<std::mutex> lock(sSendableModuleListMutex_);
    sendableModuleList_.emplace_back(module);
}

void SharedHeap::ProcessSendableModuleDelete(const WeakRootVisitor& visitor, DeadObjectHandler onDead)
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedHeap::ProcessSendableModuleDelete", "");
    auto iter = sendableModuleList_.begin();
    while (iter != sendableModuleList_.end()) {
        auto *object = (*iter).GetTaggedObject();
        auto fwd = visitor(object);
        if (fwd == nullptr) {
            // Extract native fields now, release after GC.
            onDead(object);
            SwapBackAndPop(sendableModuleList_, iter);
        } else {
            if (fwd != object) {
                *iter = JSTaggedValue(fwd);
            }
            ++iter;
        }
    }
    ShrinkWithFactor(sendableModuleList_);
}

void SharedHeap::IteratorSendableModuleList(WeakVisitor &visitor, DeadObjectHandler onDead)
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedHeap::IteratorSendableModuleList", "");
    // CMC counterpart of ProcessSendableModuleDelete, using slot-based weak visiting.
    auto iter = sendableModuleList_.begin();
    while (iter != sendableModuleList_.end()) {
        ObjectSlot slot(reinterpret_cast<uintptr_t>(&(*iter)));
        bool isAlive = visitor.VisitRoot(Root::ROOT_VM, slot);
        if (!isAlive) {
            onDead((*iter).GetTaggedObject());
            SwapBackAndPop(sendableModuleList_, iter);
        } else {
            ++iter;
        }
    }
    ShrinkWithFactor(sendableModuleList_);
}

bool SharedHeap::CheckAndTriggerSharedGC(JSThread *thread)
{
    if (thread->IsSharedConcurrentMarkingOrFinished() && !ObjectExceedMaxHeapSize()) {
        return false;
    }
    size_t sharedGCThreshold = globalSpaceAllocLimit_ + spaceOvershoot_.load(std::memory_order_relaxed);
    if ((OldSpaceExceedLimit() || GetHeapObjectSize() > sharedGCThreshold) &&
        !NeedStopCollection()) {
        CollectGarbage<TriggerGCType::SHARED_GC, GCReason::ALLOCATION_LIMIT>(thread);
        return true;
    }
    return false;
}

bool SharedHeap::CheckHugeAndTriggerSharedGC(JSThread *thread, size_t size)
{
    if (sHugeObjectSpace_->CheckOOM(size)) {
        CollectGarbage<TriggerGCType::SHARED_GC, GCReason::ALLOCATION_LIMIT>(thread);
        return true;
    }
    if (thread->IsSharedConcurrentMarkingOrFinished() && !ObjectExceedMaxHeapSize()) {
        return false;
    }
    if (GetHeapObjectSize() > globalSpaceAllocLimit_ && !NeedStopCollection()) {
        CollectGarbage<TriggerGCType::SHARED_GC, GCReason::ALLOCATION_LIMIT>(thread);
        return true;
    }
    return false;
}

void SharedHeap::CollectGarbageNearOOM(JSThread *thread)
{
    auto fragmentationSize = sOldSpace_->GetCommittedSize() - sOldSpace_->GetHeapObjectSize();
    if (fragmentationSize >= fragmentationLimitForSharedFullGC_) {
        CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::ALLOCATION_FAILED>(thread);
    } else {
        CollectGarbage<TriggerGCType::SHARED_GC, GCReason::ALLOCATION_FAILED>(thread);
    }
}
// Shared gc trigger
void SharedHeap::AdjustGlobalSpaceAllocLimit()
{
    globalSpaceAllocLimit_ = std::max(static_cast<size_t>(GetHeapObjectSize() * growingFactor_),
                                      config_.GetDefaultGlobalAllocLimit());
    globalSpaceAllocLimit_ = std::min(std::min(globalSpaceAllocLimit_, GetCommittedSize() + growingStep_),
                                      config_.GetMaxHeapSize());
    globalSpaceConcurrentMarkLimit_ = static_cast<size_t>(globalSpaceAllocLimit_ *
                                                          triggerSharedConcurrentMarkingObjectLimitRate_);
    constexpr double OBJECT_INCREMENT_FACTOR_FOR_MARK_LIMIT = 1.1;
    size_t markLimitByIncrement = static_cast<size_t>(GetHeapObjectSize() * OBJECT_INCREMENT_FACTOR_FOR_MARK_LIMIT);
    globalSpaceConcurrentMarkLimit_ = std::max(globalSpaceConcurrentMarkLimit_, markLimitByIncrement);
    LOG_ECMA_IF(optionalLogEnabled_, INFO) << "Shared gc adjust global space alloc limit to: "
        << globalSpaceAllocLimit_;
}

bool SharedHeap::ObjectExceedMaxHeapSize() const
{
    return OldSpaceExceedLimit() || sHugeObjectSpace_->CommittedSizeExceed();
}

void SharedHeap::StartConcurrentMarking(TriggerGCType gcType, MarkReason markReason)
{
    ASSERT(JSThread::GetCurrent() == dThread_);
    GetEcmaGCStats()->SetMarkReason(markReason);
    sConcurrentMarker_->Mark(gcType);
}

bool SharedHeap::CheckCanTriggerConcurrentMarking(JSThread *thread)
{
    return thread->IsReadyToSharedConcurrentMark() &&
           sConcurrentMarker_ != nullptr && sConcurrentMarker_->IsEnabled();
}

void SharedHeap::Initialize(NativeAreaAllocator *nativeAreaAllocator, HeapRegionAllocator *heapRegionAllocator,
    const JSRuntimeOptions &option, DaemonThread *dThread)
{
    sGCStats_ = new SharedGCStats(this, option.EnableGCTracer());
    nativeAreaAllocator_ = nativeAreaAllocator;
    heapRegionAllocator_ = heapRegionAllocator;
    shouldVerifyHeap_ = option.EnableHeapVerify();
    parallelGC_ = option.EnableParallelGC();
    concurrentMarkEnabled_ = option.EnableConcurrentMark();
    optionalLogEnabled_ = option.EnableOptionalLog();
    size_t maxHeapSize = config_.GetMaxHeapSize();
    recordSensitiveSize_ = maxHeapSize;
    size_t nonmovableSpaceCapacity = config_.GetDefaultNonMovableSpaceSize();
    sNonMovableSpace_ = new SharedNonMovableSpace(this, nonmovableSpaceCapacity, nonmovableSpaceCapacity);

    size_t readOnlySpaceCapacity = config_.GetDefaultReadOnlySpaceSize();
    size_t oldSpaceCapacity =
        AlignUp((maxHeapSize - nonmovableSpaceCapacity - readOnlySpaceCapacity) / 2, DEFAULT_REGION_SIZE); // 2: half
    triggerSharedConcurrentMarkingObjectLimitRate_ = config_.GetSharedConcurrentMarkRate();
    globalSpaceAllocLimit_ = config_.GetDefaultGlobalAllocLimit();
    globalSpaceConcurrentMarkLimit_ = static_cast<size_t>(globalSpaceAllocLimit_ *
                                                          triggerSharedConcurrentMarkingObjectLimitRate_);

    sOldSpace_ = new SharedOldSpace(this, oldSpaceCapacity, oldSpaceCapacity);
    sCompressSpace_ = new SharedOldSpace(this, oldSpaceCapacity, oldSpaceCapacity);
    sReadOnlySpace_ = new SharedReadOnlySpace(this, readOnlySpaceCapacity, readOnlySpaceCapacity);
    sHugeObjectSpace_ = new SharedHugeObjectSpace(this, heapRegionAllocator_, oldSpaceCapacity, oldSpaceCapacity);
    sharedMemController_ = new SharedMemController(this);
    externalStringTable_ = new ExternalStringTable();
    sAppSpawnSpace_ = new SharedAppSpawnSpace(this, oldSpaceCapacity);
    growingFactor_ = config_.GetSharedHeapLimitGrowingFactor();
    growingStep_ = config_.GetSharedHeapLimitGrowingStep();
    incNativeSizeTriggerSharedCM_= config_.GetStepNativeSizeInc();
    incNativeSizeTriggerSharedGC_ = config_.GetMaxNativeSizeInc();
    fragmentationLimitForSharedFullGC_ = config_.GetFragmentationLimitForSharedFullGC();
    dThread_ = dThread;
}

void SharedHeap::Destroy()
{
    if (sWorkManager_ != nullptr) {
        delete sWorkManager_;
        sWorkManager_ = nullptr;
    }
    if (sOldSpace_ != nullptr) {
        sOldSpace_->Reset();
        delete sOldSpace_;
        sOldSpace_ = nullptr;
    }
    if (sCompressSpace_ != nullptr) {
        sCompressSpace_->Reset();
        delete sCompressSpace_;
        sCompressSpace_ = nullptr;
    }
    if (sNonMovableSpace_ != nullptr) {
        sNonMovableSpace_->Reset();
        delete sNonMovableSpace_;
        sNonMovableSpace_ = nullptr;
    }
    if (sHugeObjectSpace_ != nullptr) {
        sHugeObjectSpace_->Destroy();
        delete sHugeObjectSpace_;
        sHugeObjectSpace_ = nullptr;
    }
    if (sReadOnlySpace_ != nullptr) {
        sReadOnlySpace_->ClearReadOnly();
        sReadOnlySpace_->Destroy();
        delete sReadOnlySpace_;
        sReadOnlySpace_ = nullptr;
    }
    if (sAppSpawnSpace_ != nullptr) {
        sAppSpawnSpace_->Reset();
        delete sAppSpawnSpace_;
        sAppSpawnSpace_ = nullptr;
    }
    if (sharedGC_ != nullptr) {
        delete sharedGC_;
        sharedGC_ = nullptr;
    }
    if (sharedPartialGC_ != nullptr) {
        delete sharedPartialGC_;
        sharedPartialGC_ = nullptr;
    }
    if (globalGC_ != nullptr) {
        delete globalGC_;
        globalGC_ = nullptr;
    }
    if (globalGCMarker_ != nullptr) {
        delete globalGCMarker_;
        globalGCMarker_ = nullptr;
    }
    if (globalGCWorkManager_ != nullptr) {
        delete globalGCWorkManager_;
        globalGCWorkManager_ = nullptr;
    }
    // Global CC singletons (delete marker/workManager before the coordinator, which only
    // holds copies).
    if (globalCCMarker_ != nullptr) {
        delete globalCCMarker_;
        globalCCMarker_ = nullptr;
    }
    if (globalCCWorkManager_ != nullptr) {
        delete globalCCWorkManager_;
        globalCCWorkManager_ = nullptr;
    }
    if (globalCC_ != nullptr) {
        delete globalCC_;
        globalCC_ = nullptr;
    }
    if (sharedFullGC_ != nullptr) {
        delete sharedFullGC_;
        sharedFullGC_ = nullptr;
    }
    if (sEvacuator_ != nullptr) {
        delete sEvacuator_;
        sEvacuator_ = nullptr;
    }
    nativeAreaAllocator_ = nullptr;
    heapRegionAllocator_ = nullptr;

    if (sSweeper_ != nullptr) {
        delete sSweeper_;
        sSweeper_ = nullptr;
    }
    if (sConcurrentMarker_ != nullptr) {
        delete sConcurrentMarker_;
        sConcurrentMarker_ = nullptr;
    }
    if (sharedGCMarker_ != nullptr) {
        delete sharedGCMarker_;
        sharedGCMarker_ = nullptr;
    }
    if (sharedGCMovableMarker_ != nullptr) {
        delete sharedGCMovableMarker_;
        sharedGCMovableMarker_ = nullptr;
    }
    if (sharedMemController_ != nullptr) {
        delete sharedMemController_;
        sharedMemController_ = nullptr;
    }
    if (externalStringTable_ != nullptr) {
        delete externalStringTable_;
        externalStringTable_ = nullptr;
    }
    if (Runtime::GetInstance()->IsHybridVm() && unifiedGC_ != nullptr) {
        delete unifiedGC_;
        unifiedGC_ = nullptr;
    }

    dThread_ = nullptr;
}

void SharedHeap::PostInitialization(const JSRuntimeOptions &option)
{
    uint32_t totalThreadNum = common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum();
    maxMarkTaskCount_ = totalThreadNum - 1;
    markTaskMonitor_ = std::make_shared<EpochGuardedTaskMonitor>(maxMarkTaskCount_);
    globalMarkTaskMonitor_ = std::make_shared<EpochGuardedTaskMonitor>(maxMarkTaskCount_);
    sWorkManager_ = new SharedGCWorkManager(this, totalThreadNum + 1);
    sharedGCMarker_ = new SharedGCMarker(sWorkManager_);
    sharedGCMovableMarker_ = new SharedGCMovableMarker(sWorkManager_);
    bool concurrentMarkerEnabled = option.EnableSharedConcurrentMark();
#if ECMASCRIPT_DISABLE_CONCURRENT_MARKING
    concurrentMarkerEnabled = false;
#endif
    sConcurrentMarker_ = new SharedConcurrentMarker(concurrentMarkerEnabled ?
        EnableConcurrentMarkType::ENABLE : EnableConcurrentMarkType::CONFIG_DISABLE);
    sSweeper_ = new SharedConcurrentSweeper(this, option.EnableConcurrentSweep() ?
        EnableConcurrentSweepType::ENABLE : EnableConcurrentSweepType::CONFIG_DISABLE);
    sharedGC_ = new SharedGC(this);
    sharedPartialGC_ = new SharedPartialGC(this);
    globalGCWorkManager_ = new GlobalGCWorkManager(this, totalThreadNum + 1);
    globalGCMarker_ = new GlobalGCMarker();
    globalGC_ = new GlobalGC(this);
    // Global CC: SharedHeap owns the coordinator + work manager + marker (global singletons,
    // mirrored from sWorkManager_/sConcurrentMarker_). GlobalCC holds only copies.
    globalCC_ = new GlobalCC(this);
    globalCCWorkManager_ = new GlobalCCWorkManager(this, totalThreadNum + 1);
    globalCCMarker_ = new GlobalCCMarker(globalCC_);
    globalCC_->SetWorkManager(globalCCWorkManager_);
    globalCC_->SetMarker(globalCCMarker_);
    sEvacuator_ = new SharedGCEvacuator(this);
    sharedFullGC_ = new SharedFullGC(this);
    sharedCC_ = new SharedCC(this);
    if (Runtime::GetInstance()->IsHybridVm()) {
        unifiedGC_ = new UnifiedGC();
    }
}

void SharedHeap::TryPostGCMarkingTask(SharedParallelMarkPhase sharedTaskPhase)
{
    auto [succ, currentEpoch] = markTaskMonitor_->TryPostTask();
    if (succ) {
        common::Taskpool::GetCurrentTaskpool()->PostTask(std::make_unique<ParallelMarkTask>(dThread_->GetThreadId(),
            this, sharedTaskPhase, markTaskMonitor_, currentEpoch));
    }
}

void SharedHeap::TryPostGlobalCCMarkingTask()
{
    auto [succ, currentEpoch] = markTaskMonitor_->TryPostTask();
    if (succ) {
        common::Taskpool::GetCurrentTaskpool()->PostTask(std::make_unique<GlobalCCMarkTask>(dThread_->GetThreadId(),
            this, markTaskMonitor_, currentEpoch));
    }
}

bool SharedHeap::ParallelMarkTask::Scheduable()
{
    return monitor_->TryRunTask(epoch_);
}

bool SharedHeap::ParallelMarkTask::RunInternal(uint32_t threadIndex)
{
    ASSERT(!monitor_->IsExpired(epoch_));
    // Synchronizes-with. Ensure that WorkManager::Initialize must be seen by MarkerThreads.
    while (!sHeap_->GetWorkManager()->HasInitialized());
    switch (taskPhase_) {
        case SharedParallelMarkPhase::SHARED_MARK_TASK:
            sHeap_->GetSharedGCMarker()->ProcessMarkStack(threadIndex);
            break;
        case SharedParallelMarkPhase::SHARED_COMPRESS_TASK:
            sHeap_->GetSharedGCMovableMarker()->ProcessMarkStack(threadIndex);
            break;
        default: // LOCV_EXCL_BR_LINE
            break;
    }
    monitor_->NotifyFinish();
    return true;
}

bool SharedHeap::GlobalCCMarkTask::Scheduable()
{
    return monitor_->TryRunTask(epoch_);
}

bool SharedHeap::GlobalCCMarkTask::RunInternal(uint32_t threadIndex)
{
    ASSERT(!monitor_->IsExpired(epoch_));
    // Synchronizes-with. Ensure that WorkManager::Initialize must be seen by MarkerThreads.
    while (!sHeap_->GetGlobalCCWorkManager()->HasInitialized());
    sHeap_->GetGlobalCCMarker()->ProcessMarkStack(threadIndex);
    monitor_->NotifyFinish();
    return true;
}

void SharedHeap::TryPostGlobalGCMarkingTask()
{
    auto [succ, currentEpoch] = globalMarkTaskMonitor_->TryPostTask();
    if (succ) {
        common::Taskpool::GetCurrentTaskpool()->PostTask(std::make_unique<GlobalGCMarkTask>(
            dThread_->GetThreadId(), this, globalMarkTaskMonitor_, currentEpoch));
    }
}

void SharedHeap::WaitGlobalGCMarkTaskFinished()
{
    globalMarkTaskMonitor_->WaitRunningTaskFinished();
}

bool SharedHeap::GlobalGCMarkTask::Scheduable()
{
    return monitor_->TryRunTask(epoch_);
}

bool SharedHeap::GlobalGCMarkTask::RunInternal(uint32_t threadIndex)
{
    ASSERT(!monitor_->IsExpired(epoch_));
    while (!sHeap_->GetGlobalGCWorkManager()->HasInitialized()) {}
    sHeap_->GetGlobalGCMarker()->ProcessMarkStack(sHeap_->GetGlobalGCWorkManager(), threadIndex);
    monitor_->NotifyFinish();
    return true;
}

bool SharedHeap::AsyncClearTask::Run([[maybe_unused]] uint32_t threadIndex)
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedHeap::AsyncClearTask::Run", "");
    sHeap_->ReclaimRegions(gcType_, true);
    return true;
}

void SharedHeap::NotifyGCCompleted()
{
    ASSERT(JSThread::GetCurrent() == dThread_);
    LockHolder lock(sharedGCSyncMutex_);
    gcFinished_ = true;
    sharedGCSyncCV_.SignalAll();
}

void SharedHeap::WaitGCFinished(JSThread *thread)
{
    GCPauseScope pause(thread, TriggerGCType::SHARED_GC, GCPauseScope::Phase::WAIT);
    ASSERT(thread->GetThreadId() != dThread_->GetThreadId());
    ASSERT(thread->IsInRunningState());
    ThreadSuspensionScope scope(thread);
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SuspendTime::WaitGCFinished", "");
    LockHolder lock(sharedGCSyncMutex_);
    thread->SetWaitingSharedGCFinished(true);
    sharedGCSyncCV_.SignalAll();
    while (!gcFinished_) {
        sharedGCSyncCV_.Wait(&sharedGCSyncMutex_);
    }
    thread->SetWaitingSharedGCFinished(false);
}

void SharedHeap::WaitGCFinishedAfterAllJSThreadEliminated()
{
    ASSERT(Runtime::GetInstance()->vmCount_ == 0);
    LockHolder lock(sharedGCSyncMutex_);
    while (!gcFinished_) {
        sharedGCSyncCV_.Wait(&sharedGCSyncMutex_);
    }
}

SharedHeap::LocalCCDrainScope::LocalCCDrainScope([[maybe_unused]] JSThread *thread)
{
    CHECK_DAEMON_THREAD();
    ASSERT(!thread->IsInRunningState());
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedHeap::WaitLocalCCDrain", "");
    SharedHeap *sHeap = SharedHeap::GetInstance();
    LockHolder lock(sHeap->localCCDrainMutex_);
    ASSERT(!sHeap->localCCCopyStartBlocked_);
    sHeap->localCCCopyStartBlocked_ = true;
    while (sHeap->activeLocalCCCount_ > 0) {
        sHeap->localCCDrainCV_.Wait(&sHeap->localCCDrainMutex_);
    }
}

SharedHeap::LocalCCDrainScope::~LocalCCDrainScope()
{
    CHECK_DAEMON_THREAD();
    ASSERT(!JSThread::GetCurrent()->IsInRunningState());
    SharedHeap *sHeap = SharedHeap::GetInstance();
    LockHolder lock(sHeap->localCCDrainMutex_);
    sHeap->localCCCopyStartBlocked_ = false;
    sHeap->localCCDrainCV_.SignalAll();
}

void SharedHeap::TriggerSharedCC(GCReason gcReason)
{
    ASSERT(JSThread::GetCurrent() == dThread_);
    // Initial mark runs before the daemon GC scope.
    sharedCC_->RunConcurrentMarkPhase(gcReason);
    DaemonCollectGarbage(TriggerGCType::SHARED_CC, gcReason);
}

void SharedHeap::RunSharedGC(TriggerGCType gcType, GCReason gcReason)
{
    ASSERT(gcType != TriggerGCType::SHARED_CC);
    CheckProfilerEnabled();
    gcType_ = gcType;
    GetEcmaGCStats()->RecordStatisticBeforeGC(gcType, gcReason);
    if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
        LOG_ECMA(DEBUG) << "pre gc shared heap verify";
        sharedGCMarker_->MergeBackAndResetRSetWorkListHandler();
        SharedHeapVerification(this, VerifyKind::VERIFY_PRE_SHARED_GC).VerifyAll();
    }
    switch (gcType) {
        case TriggerGCType::SHARED_PARTIAL_GC:
        case TriggerGCType::SHARED_GC:
            sharedGC_->RunPhases();
            break;
        case TriggerGCType::SHARED_FULL_GC:
            sharedFullGC_->RunPhases();
            break;
        default: // LOCV_EXCL_BR_LINE
            LOG_ECMA(FATAL) << "this branch is unreachable";
            UNREACHABLE();
            break;
    }
    if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
        LOG_ECMA(DEBUG) << "after gc shared heap verify";
        SharedHeapVerification(this, VerifyKind::VERIFY_POST_SHARED_GC).VerifyAll();
    }
    CollectGarbageFinish(true, gcType);
}

bool SharedHeap::NeedSwitchRBStub() const
{
    return (sharedPartialGC_ && sharedPartialGC_->IsConcurrentUpdating()) ||
           (sharedCC_ && sharedCC_->IsRunning());
}

void SharedHeap::DaemonCollectGarbageWithFlip([[maybe_unused]]TriggerGCType gcType, GCReason gcReason)
{
    RecursionScope recurScope(this, HeapType::SHARED_HEAP);
    Mutex& suspensionRequestMutex = SharedHeap::GetInstance()->GetSuspensionRequestMutex();
    RuntimeLock(dThread_, suspensionRequestMutex);
    sharedPartialGC_->RunFlip(gcReason);
    InvokeSharedNativePointerCallbacks();
    // Don't process weak node nativeFinalizeCallback here. These callbacks would be called after localGC.
    if (sharedPartialGC_->IsConcurrentProcessStringTable()) {
        Runtime::GetInstance()->GetEcmaStringTable()->GetCleaner()->
            WaitConcurrentSweepWeakRefTaskAndSuspendByDaemonThread(dThread_);
        SetGCThreadQosPriority(common::PriorityMode::FOREGROUND);
    }
    RuntimeUnLock(suspensionRequestMutex);
}

void SharedHeap::DaemonCollectGarbage([[maybe_unused]]TriggerGCType gcType, [[maybe_unused]]GCReason gcReason)
{
    ASSERT(gcType == TriggerGCType::SHARED_GC || gcType == TriggerGCType::SHARED_PARTIAL_GC ||
        gcType == TriggerGCType::SHARED_FULL_GC || gcType == TriggerGCType::GLOBAL_GC ||
        gcType == TriggerGCType::SHARED_CC
    );
    ASSERT(JSThread::GetCurrent() == dThread_);
    RecursionScope recurScope(this, HeapType::SHARED_HEAP);
    Mutex& suspensionRequestMutex = SharedHeap::GetInstance()->GetSuspensionRequestMutex();
    RuntimeLock(dThread_, suspensionRequestMutex);
    if (gcType == TriggerGCType::SHARED_CC) {
        ASSERT(sConcurrentMarker_->IsTriggeredConcurrentMark());
        SetGCThreadQosPriority(common::PriorityMode::STW);
        sharedCC_->RunPhases(gcReason);
        InvokeSharedNativePointerCallbacks();
        SetGCThreadQosPriority(common::PriorityMode::FOREGROUND);
        RuntimeUnLock(suspensionRequestMutex);
        return;
    }
    {
        LocalCCDrainScope localCCDrainScope(dThread_);
        ThreadManagedScope runningScope(dThread_);
        SetGCThreadQosPriority(common::PriorityMode::STW);
        SuspendAllScope scope(dThread_);
        SharedGCScope sharedGCScope;  // SharedGCScope should be after SuspendAllScope.
        CheckProfilerEnabled();
        gcType_ = gcType;
        GetEcmaGCStats()->RecordStatisticBeforeGC(gcType, gcReason);
        if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
            // pre gc heap verify
            LOG_ECMA(DEBUG) << "pre gc shared heap verify";
            sharedGCMarker_->MergeBackAndResetRSetWorkListHandler();
            SharedHeapVerification(this, VerifyKind::VERIFY_PRE_SHARED_GC).VerifyAll();
        }
        switch (gcType) {
            case TriggerGCType::SHARED_PARTIAL_GC:
            case TriggerGCType::SHARED_GC: {
                sharedGC_->RunPhases();
                break;
            }
            case TriggerGCType::SHARED_FULL_GC: {
                sharedFullGC_->RunPhases();
                break;
            }
            case TriggerGCType::GLOBAL_GC: {
                globalGC_->RunPhases();
                break;
            }
            default: // LOCV_EXCL_BR_LINE
                LOG_ECMA(FATAL) << "this branch is unreachable";
                UNREACHABLE();
                break;
        }

        if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
            // after gc heap verify
            LOG_ECMA(DEBUG) << "after gc shared heap verify";
            SharedHeapVerification(this, VerifyKind::VERIFY_POST_SHARED_GC).VerifyAll();
        }
        CollectGarbageFinish(true, gcType);
    }
    InvokeSharedNativePointerCallbacks();
    // Don't process weak node nativeFinalizeCallback here. These callbacks would be called after localGC.
    if (gcType != TriggerGCType::SHARED_FULL_GC && gcType != TriggerGCType::GLOBAL_GC &&
        sharedGC_->IsConcurrentProcessStringTable()) {
        Runtime::GetInstance()->GetEcmaStringTable()->GetCleaner()->
            WaitConcurrentSweepWeakRefTaskAndSuspendByDaemonThread(dThread_);
    }
    SetGCThreadQosPriority(common::PriorityMode::FOREGROUND);
    RuntimeUnLock(suspensionRequestMutex);
}

void SharedHeap::WaitAllTasksFinished(JSThread *thread)
{
    WaitGCFinished(thread);
    // This path does not drain SharedCC; its callers do not trigger SharedCC.
    sharedPartialGC_->WaitConcurrentUpdateFinished(thread);
    sSweeper_->WaitAllTaskFinished();
    Runtime::GetInstance()->GetEcmaStringTable()->TransferToNativeAndWaitSweepWeakRefTaskFinished(thread);
    WaitClearTaskFinished();
}

void SharedHeap::WaitAllTasksFinishedAfterAllJSThreadEliminated()
{
    sharedPartialGC_->WaitConcurrentUpdateFinished();
    WaitGCFinishedAfterAllJSThreadEliminated();
    sSweeper_->WaitAllTaskFinished();
    Runtime::GetInstance()->GetEcmaStringTable()->WaitSweepWeakRefTaskFinished();
    WaitClearTaskFinished();
}

bool SharedHeap::CheckOngoingConcurrentMarking()
{
    if (sConcurrentMarker_->IsEnabled() && !dThread_->IsReadyToConcurrentMark() &&
        sConcurrentMarker_->IsTriggeredConcurrentMark()) {
        // This is only called in SharedGC to decide whether to remark, so do not need to wait marking finish here
        return true;
    }
    return false;
}

void SharedHeap::CheckProfilerEnabled()
{
#if defined(ECMASCRIPT_SUPPORT_HEAPPROFILER)
    profilerEnabled_ = Runtime::GetInstance()->IsHiProfilerEnabled();
    Runtime::GetInstance()->GCIterateThreadList([this](JSThread *thread) {
        if (thread->GetEcmaVM()->GetHeapProfile() != nullptr) {
            profilerEnabled_ = true;
            return;
        }
    });
#else
    profilerEnabled_ = false;
#endif
}

void SharedHeap::Prepare(bool inTriggerGCThread)
{
    WaitAllMarkTaskFinished();
    if (inTriggerGCThread) {
        sSweeper_->EnsureAllTaskFinished();
    } else {
        sSweeper_->WaitAllTaskFinished();
    }
    sharedPartialGC_->WaitConcurrentUpdateFinished();
    Runtime::GetInstance()->GetEcmaStringTable()->WaitSweepWeakRefTaskFinished();
    WaitClearTaskFinished();
}

void SharedHeap::PrepareByJSThread(JSThread *thread, bool inTriggerGCThread)
{
    WaitAllMarkTaskFinished();
    if (inTriggerGCThread) {
        sSweeper_->EnsureAllTaskFinished();
    } else {
        sSweeper_->WaitAllTaskFinished();
    }
    sharedPartialGC_->WaitConcurrentUpdateFinished(thread);
    Runtime::GetInstance()->GetEcmaStringTable()->TransferToNativeAndWaitSweepWeakRefTaskFinished(thread);
    WaitClearTaskFinished();
}

SharedHeap::SharedGCScope::SharedGCScope()
{
    Runtime::GetInstance()->GCIterateThreadList([](JSThread *thread) {
        auto heap = thread->GetEcmaVM()->GetHeap();
        heap->WaitAndHandleCCFinished(false);
#ifndef EXCLUDE_PGO
        std::shared_ptr<pgo::PGOProfiler> pgoProfiler =  thread->GetEcmaVM()->GetPGOProfiler();
        if (pgoProfiler != nullptr) {
            pgoProfiler->SuspendByGC();
        }
#endif
#if defined(ECMASCRIPT_SUPPORT_CPUPROFILER)
        thread->SetGcState(true);
#endif
    });
}

SharedHeap::SharedGCScope::~SharedGCScope()
{
    Runtime::GetInstance()->GCIterateThreadList([](JSThread *thread) {
        ASSERT(thread->IsSuspended() || thread->HasLaunchedSuspendAll() ||
               os::thread::GetCurrentThreadId() == DaemonThread::GetInstance()->GetThreadId());
        const_cast<Heap *>(thread->GetEcmaVM()->GetHeap())->ProcessGCListeners();
#ifndef EXCLUDE_PGO
        std::shared_ptr<pgo::PGOProfiler> pgoProfiler =  thread->GetEcmaVM()->GetPGOProfiler();
        if (pgoProfiler != nullptr) {
            pgoProfiler->ResumeByGC();
        }
#endif
#if defined(ECMASCRIPT_SUPPORT_CPUPROFILER)
        thread->SetGcState(false);
#endif
    });
}

void SharedHeap::PrepareRecordRegionsForReclaim()
{
    sOldSpace_->SetRecordRegion();
    sNonMovableSpace_->SetRecordRegion();
    sHugeObjectSpace_->SetRecordRegion();
}

void SharedHeap::Reclaim(TriggerGCType gcType)
{
    PrepareRecordRegionsForReclaim();

    if (parallelGC_) {
        clearTaskFinished_ = false;
        common::Taskpool::GetCurrentTaskpool()->PostTask(
            std::make_unique<AsyncClearTask>(dThread_->GetThreadId(), this, gcType));
    } else {
        ReclaimRegions(gcType, false);
    }
}

void SharedHeap::ReclaimRegions(TriggerGCType gcType, bool gcThread)
{
#if ENABLE_HUGE_PAGE_MEM
    bool shouldBatchHugeSlotRelease =
        MemMapAllocator::GetInstance()->ShouldBatchHugePageSlotRelease(gcType, true);
    if (shouldBatchHugeSlotRelease) {
        MemMapAllocator::GetInstance()->BeginHugePageSlotReleaseBatch();
    }
#endif
    if (gcType == TriggerGCType::SHARED_FULL_GC || gcType == TriggerGCType::SHARED_CC) {
        sCompressSpace_->Reset();
    }
    if (gcThread) {
        Runtime::GetInstance()->GetEcmaStringTable()->WaitSweepWeakRefTaskFinished();
    } else {
        ASSERT(!Runtime::GetInstance()->GetEcmaStringTable()->IsSweeping());
    }
    sHugeObjectSpace_->ReclaimHugeRegion();
    sOldSpace_->ReclaimCSets();
    sWorkManager_->FinishBase();
#if ENABLE_HUGE_PAGE_MEM
    if (shouldBatchHugeSlotRelease) {
        MemMapAllocator::GetInstance()->EndHugePageSlotReleaseBatch();
        MemMapAllocator::GetInstance()->NotifyGCReclaimFinished(gcType);
    }
#endif
    sSweeper_->WaitAllTaskFinished();
    EnumerateOldSpaceRegionsWithRecord([] (Region *region) {
        region->ClearMarkGCBitset();
        region->ClearCrossRegionRSet();
        region->ResetRegionTypeFlag();
    });
    if (!clearTaskFinished_) {
        LockHolder holder(waitClearTaskFinishedMutex_);
        clearTaskFinished_ = true;
        waitClearTaskFinishedCV_.SignalAll();
    }
    NotifyDeferFreezeFinish(gcType);
}

void SharedHeap::DisableParallelGC(JSThread *thread)
{
    WaitAllTasksFinished(thread);
    dThread_->Stop();
    parallelGC_ = false;
    UpdateMaxMarkTaskCount(0);
    sSweeper_->ConfigConcurrentSweep(false);
    sConcurrentMarker_->ConfigConcurrentMark(false);
}

void SharedHeap::EnableParallelGC(JSRuntimeOptions &option)
{
    uint32_t totalThreadNum = common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum();
    UpdateMaxMarkTaskCount(totalThreadNum - 1);
    parallelGC_ = option.EnableParallelGC();
    if (auto workThreadNum = sWorkManager_->GetTotalThreadNum();
        workThreadNum != totalThreadNum + 1) {
        LOG_ECMA_MEM(ERROR) << "TheadNum mismatch, totalThreadNum(sWorkerManager): " << workThreadNum << ", "
                            << "totalThreadNum(taskpool): " << (totalThreadNum + 1);
        delete sWorkManager_;
        sWorkManager_ = new SharedGCWorkManager(this, totalThreadNum + 1);
        delete globalGCWorkManager_;
        globalGCWorkManager_ = new GlobalGCWorkManager(this, totalThreadNum + 1);
        UpdateWorkManager(sWorkManager_);
        delete globalCCWorkManager_;
        globalCCWorkManager_ = new GlobalCCWorkManager(this, totalThreadNum + 1);
        UpdateGlobalCCWorkManager(globalCCWorkManager_);
    }
    bool concurrentMarkerEnabled = option.EnableSharedConcurrentMark();
#if ECMASCRIPT_DISABLE_CONCURRENT_MARKING
    concurrentMarkerEnabled = false;
#endif
    sConcurrentMarker_->ConfigConcurrentMark(concurrentMarkerEnabled);
    sSweeper_->ConfigConcurrentSweep(option.EnableConcurrentSweep());
}

void SharedHeap::UpdateWorkManager(SharedGCWorkManager *sWorkManager)
{
    sConcurrentMarker_->ResetWorkManager(sWorkManager);
    sharedGCMarker_->ResetWorkManager(sWorkManager);
    sharedGCMovableMarker_->ResetWorkManager(sWorkManager);
    sharedGC_->ResetWorkManager(sWorkManager);
    sharedPartialGC_->ResetWorkManager(sWorkManager);
    sharedFullGC_->ResetWorkManager(sWorkManager);
    globalGC_->ResetWorkManager(globalGCWorkManager_);
}

void SharedHeap::UpdateGlobalCCWorkManager(GlobalCCWorkManager *workManager)
{
    // The GlobalCCMarker routes through GlobalCC::GetWorkManager(), so refreshing the
    // GlobalCC copy is all that's needed when the work manager is replaced.
    globalCC_->SetWorkManager(workManager);
}

void SharedHeap::TryTriggerLocalConcurrentMarking()
{
    if (localFullMarkTriggered_) {
        return;
    }
    if (reinterpret_cast<std::atomic<bool>*>(&localFullMarkTriggered_)->exchange(true, std::memory_order_relaxed)
            != false) { // LCOV_EXCL_BR_LINE
        return;
    }
    ASSERT(localFullMarkTriggered_ == true);
    Runtime::GetInstance()->GCIterateThreadList([](JSThread *thread) {
        thread->SetFullMarkRequest();
    });
}

size_t SharedHeap::VerifyHeapObjects(VerifyKind verifyKind) const
{
    size_t failCount = 0;
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        sOldSpace_->IterateOverObjects(verifier);
    }
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        sNonMovableSpace_->IterateOverObjects(verifier);
    }
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        sHugeObjectSpace_->IterateOverObjects(verifier);
    }
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        sAppSpawnSpace_->IterateOverMarkedObjects(verifier);
    }
    return failCount;
}

void SharedHeap::FinishGCTask()
{
    ASSERT(JSThread::GetCurrent() == dThread_);
    dThread_->FinishRunningTask();
    if (InSensitiveStatus()) {
        recordSensitiveSize_ = GetHeapObjectSize();
    }
    smartGCStats_.forceGC_ = false;
}

void SharedHeap::UpdateGCThresholds(TriggerGCType gcType)
{
    UpdateHeapStatsAfterGC(gcType);
    AdjustGlobalSpaceAllocLimit();
    spaceOvershoot_.store(0, std::memory_order_relaxed);
}

void SharedHeap::FinishGCStats(TriggerGCType gcType)
{
    localFullMarkTriggered_ = false;
    UpdateGCThresholds(gcType);
    GetEcmaGCStats()->RecordStatisticAfterGC();
    GetEcmaGCStats()->PrintGCStatistic();
    ProcessAllGCListeners();
    if (shouldForceThrowOOMError_) {
        DumpHeapSnapshotBeforeOOM(Runtime::GetInstance()->GetMainThread(), SharedHeapOOMSource::SHARED_GC,
                                  "", 0, SHARED_HEAP_STR);
    }
    if (Runtime::GetInstance()->IsMainThreadAliveForMemoryPressure()) {
        Runtime::GetInstance()->GetMainThread()->GetEcmaVM()->CheckSharedHeapMemoryPressure();
    }
}

void SharedHeap::CollectGarbageFinish(bool inDaemon, TriggerGCType gcType)
{
    if (inDaemon) {
        ASSERT(JSThread::GetCurrent() == dThread_);
#ifndef NDEBUG
        ASSERT(dThread_->HasLaunchedSuspendAll());
#endif
        FinishGCTask();
        // Release reaped modules' native fields.
        Runtime::GetInstance()->InvokeSendableModuleCleanup();
        NotifyGCCompleted();
    }
    FinishGCStats(gcType);
}

void SharedHeap::NotifyDeferFreezeFinish(TriggerGCType gcType)
{
    if (gcType == TriggerGCType::SHARED_FULL_GC || gcType == TriggerGCType::SHARED_CC) {
        auto notifyDeferFreezeCallback = Runtime::GetInstance()->GetNotifyDeferFreezeCallback();
        if (notifyDeferFreezeCallback != nullptr) {
            notifyDeferFreezeCallback(true);
        }
    }
}

void SharedHeap::SetGCThreadQosPriority(common::PriorityMode mode)
{
    dThread_->SetQosPriority(mode);
    common::Taskpool::GetCurrentTaskpool()->SetThreadPriority(mode);
}

bool SharedHeap::IsReadyToConcurrentMark() const
{
    return dThread_->IsReadyToConcurrentMark();
}

bool SharedHeap::ObjectExceedJustFinishStartupThresholdForGC() const
{
    size_t heapObjectSizeThresholdForGC = config_.GetMaxHeapSize() * JUST_FINISH_STARTUP_SHARED_THRESHOLD_RATIO;
    return ObjectExceedMaxHeapSize() || GetHeapObjectSize() > heapObjectSizeThresholdForGC;
}

bool SharedHeap::ObjectExceedJustFinishStartupThresholdForCM() const
{
    size_t heapObjectSizeThresholdForGC = config_.GetMaxHeapSize() * JUST_FINISH_STARTUP_SHARED_THRESHOLD_RATIO;
    size_t heapObjectSizeThresholdForCM = heapObjectSizeThresholdForGC
                                        * JUST_FINISH_STARTUP_SHARED_CONCURRENT_MARK_RATIO;
    return ObjectExceedMaxHeapSize() || GetHeapObjectSize() > heapObjectSizeThresholdForCM;
}

bool SharedHeap::CheckIfNeedStopCollectionByStartup()
{
    StartupStatus startupStatus = GetStartupStatus();
    switch (startupStatus) {
        case StartupStatus::ON_STARTUP:
            if (!ObjectExceedMaxHeapSize()) {
                return true;
            }
            break;
        case StartupStatus::JUST_FINISH_STARTUP:
            if (!ObjectExceedJustFinishStartupThresholdForGC()) {
                return true;
            }
            break;
        default:
            break;
    }
    return false;
}

bool SharedHeap::NeedStopCollection()
{
    if (CheckIfNeedStopCollectionByStartup()) {
        return true;
    }

    if (!InSensitiveStatus()) {
        return false;
    }

    if (!ObjectExceedMaxHeapSize()) {
        return true;
    }
    return false;
}

void SharedHeap::TryAdjustSpaceOvershootByConfigSize()
{
    if (InGC() || !IsReadyToConcurrentMark()) {
        // no need to reserve space if SharedGC or SharedConcurrentMark is already triggered
        return;
    }
    // set overshoot size to increase gc threashold larger 8MB than current heap size.
    int64_t heapObjectSize = static_cast<int64_t>(GetHeapObjectSize());
    int64_t remainSizeBeforeGC = static_cast<int64_t>(globalSpaceAllocLimit_) - heapObjectSize;
    int64_t overshootSize = static_cast<int64_t>(config_.GetOldSpaceStepOvershootSize()) - remainSizeBeforeGC;
    // overshoot size should be larger than 0.
    spaceOvershoot_.store(std::max(overshootSize, (int64_t)0), std::memory_order_relaxed);
}

void SharedHeap::CompactHeapBeforeFork(JSThread *thread)
{
    ThreadManagedScope managedScope(thread);
    WaitGCFinished(thread);
    sharedFullGC_->SetForAppSpawn(true);
    CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    sharedFullGC_->SetForAppSpawn(false);
}

void SharedHeap::MoveOldSpaceToAppspawn()
{
    auto committedSize = sOldSpace_->GetCommittedSize();
    sAppSpawnSpace_->SetInitialCapacity(committedSize);
    sAppSpawnSpace_->SetMaximumCapacity(committedSize);
    sOldSpace_->SetInitialCapacity(sOldSpace_->GetInitialCapacity() - committedSize);
    sOldSpace_->SetMaximumCapacity(sOldSpace_->GetMaximumCapacity() - committedSize);
    sCompressSpace_->SetInitialCapacity(sOldSpace_->GetInitialCapacity());
    sCompressSpace_->SetMaximumCapacity(sOldSpace_->GetMaximumCapacity());
#ifdef ECMASCRIPT_SUPPORT_HEAPSAMPLING
    sAppSpawnSpace_->SwapAllocationCounter(sOldSpace_);
#endif
    sOldSpace_->EnumerateRegions([&](Region *region) {
        region->SetRegionSpaceFlag(RegionSpaceFlag::IN_SHARED_APPSPAWN_SPACE);
        region->ResetRegionTypeFlag();
        // Region in SharedHeap do not need PageTag threadId.
        PageTag(region, region->GetCapacity(), PageTagType::HEAP, region->GetSpaceTypeName());
        sAppSpawnSpace_->AddRegion(region);
        sAppSpawnSpace_->IncreaseLiveObjectSize(region->AliveObject());
    });
    sOldSpace_->GetRegionList().Clear();
    sOldSpace_->Reset();
}

void SharedHeap::ReclaimForAppSpawn()
{
    sSweeper_->WaitAllTaskFinished();
    ASSERT(!Runtime::GetInstance()->GetEcmaStringTable()->IsSweeping());
    sHugeObjectSpace_->ReclaimHugeRegion();
    sCompressSpace_->Reset();
    MoveOldSpaceToAppspawn();
    auto cb = [] (Region *region) {
        region->ClearMarkGCBitset();
    };
    sNonMovableSpace_->EnumerateRegions(cb);
    sHugeObjectSpace_->EnumerateRegions(cb);
}

void SharedHeap::DumpHeapSnapshotBeforeOOM([[maybe_unused]] JSThread *thread,
                                           [[maybe_unused]] SharedHeapOOMSource source,
                                           [[maybe_unused]] const std::string &spaceType,
                                           [[maybe_unused]] size_t lastAllocObjSize,
                                           [[maybe_unused]] const std::string &heapType)
{
#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT) && defined(ENABLE_DUMP_IN_FAULTLOG)
    if (!HeapProfilerInterface::TryStartOOMDump()) {
        LOG_ECMA(INFO) << "SharedHeap::DumpHeapSnapshotBeforeOOM, OOM dump already triggered.";
        return;
    }
    AppFreezeFilterCallback appfreezeCallback = Runtime::GetInstance()->GetAppFreezeFilterCallback();
    std::string eventConfig;
    bool shouldDump = (appfreezeCallback == nullptr || appfreezeCallback(getprocpid(), true, eventConfig));
    EcmaVM *vm = thread->GetEcmaVM();
    if (thread->IsThrowingOOMError()) {
        return;
    }
    vm->GetEcmaGCKeyStats()->SendSysEventBeforeDump("OOMDump", GetEcmaParamConfiguration().GetMaxHeapSize(),
        GetHeapObjectSize(), eventConfig, spaceType, lastAllocObjSize, heapType);
    if (!shouldDump) {
        LOG_ECMA(INFO) << "SharedHeap::DumpHeapSnapshotBeforeOOM, no dump quota.";
        SEND_HISYSEVENT(ARKTS_RUNTIME, ARK_STATS_OOM, STATISTIC, "STATUS", 1, "MESSAGE", "Dump not permitted.",
                        "OOM_TYPE", "SHARED_OOM");
        return;
    }
#endif
#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT)
#if defined(ENABLE_DUMP_IN_FAULTLOG)
#ifdef PANDA_JS_ETS_HYBRID_MODE
    auto *runtime = Runtime::GetInstance();
    if (runtime->IsHybridVm()) {
        const auto dumpReason = source == SharedHeapOOMSource::SHARED_GC ? DumpReason::DYNAMIC_SHARED_GC_OOM
                                                                        : DumpReason::DYNAMIC_SHARED_OOM;
        DumpHybridHeapSnapshotBeforeOOM(vm, dumpReason, runtime->IsEnableProcDumpInSharedOOM(), spaceType,
                                        heapType);
        return;
    }
#endif  // PANDA_JS_ETS_HYBRID_MODE
    HeapProfilerInterface *heapProfile = nullptr;
    if (source == SharedHeapOOMSource::SHARED_GC) {
#ifndef NDEBUG
        // If OOM during SharedGC, use main JSThread and create a new HeapProfile instancre to dump when GC completed.
        ASSERT(thread == Runtime::GetInstance()->GetMainThread() && JSThread::GetCurrent()->HasLaunchedSuspendAll());
#endif
        heapProfile = HeapProfilerInterface::CreateNewInstance(vm);
    } else {
        if (vm->GetHeapProfile() != nullptr) {
            LOG_ECMA(ERROR) << "SharedHeap::DumpHeapSnapshotBeforeOOM, HeapProfile is nullptr";
            return;
        }
        heapProfile = HeapProfilerInterface::GetInstance(vm);
    }
    // Filter appfreeze when dump.
    LOG_ECMA(INFO) << "SharedHeap::DumpHeapSnapshotBeforeOOM, trigger oom dump";
    base::BlockHookScope blockScope;
    DumpSnapShotOption dumpOption;
    dumpOption.dumpFormat = DumpFormat::BINARY;
    dumpOption.isVmMode = true;
    dumpOption.isPrivate = false;
    dumpOption.captureNumericValue = false;
    dumpOption.isFullGC = false;
    dumpOption.isSimplify = true;
    dumpOption.isSync = false;
    dumpOption.isBeforeFill = false;
    dumpOption.isDumpOOM = true;
    dumpOption.isForSharedOOM = true;
    dumpOption.isProcDump = Runtime::GetInstance()->IsEnableProcDumpInSharedOOM();
    dumpOption.spaceType = spaceType;
    dumpOption.heapType = heapType;
    if (source == SharedHeapOOMSource::SHARED_GC) {
        heapProfile->DumpHeapSnapshotForOOM(dumpOption, true);
        HeapProfilerInterface::DestroyInstance(heapProfile);
    } else {
        heapProfile->DumpHeapSnapshotForOOM(dumpOption);
        HeapProfilerInterface::Destroy(vm);
    }
#endif // ENABLE_DUMP_IN_FAULTLOG
#endif // ECMASCRIPT_SUPPORT_SNAPSHOT
}

Heap::Heap(EcmaVM *ecmaVm)
    : BaseHeap(ecmaVm->GetEcmaParamConfiguration()),
      ecmaVm_(ecmaVm), thread_(ecmaVm->GetJSThread()), sHeap_(SharedHeap::GetInstance()) {}

void Heap::Initialize()
{
    enablePageTagThreadId_ = ecmaVm_->GetJSOptions().EnablePageTagThreadId();
    memController_ = new MemController(this);
    nativeAreaAllocator_ = ecmaVm_->GetNativeAreaAllocator();
    heapRegionAllocator_ = ecmaVm_->GetHeapRegionAllocator();

    InitializeSpaces();

    // whether should verify heap duration gc
    shouldVerifyHeap_ = ecmaVm_->GetJSOptions().EnableHeapVerify();
    parallelGC_ = ecmaVm_->GetJSOptions().EnableParallelGC();
    bool concurrentMarkerEnabled = ecmaVm_->GetJSOptions().EnableConcurrentMark();
    markType_ = MarkType::MARK_YOUNG;
#if ECMASCRIPT_DISABLE_CONCURRENT_MARKING
    concurrentMarkerEnabled = false;
#endif
    workManager_ = new WorkManager(this, common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum() + 1);
    fullGC_ = new FullGC(this);
    ccGC_ = new ConcurrentCopyGC(this);
    if constexpr (G_USE_CMS_GC) {
        if constexpr (G_USE_STICKY_CMS_GC) {
            stickySweepGC_ = new StickySweepGC(this);
        }
        sweepGC_ = new SweepGC(this);
    } else {
        partialGC_ = new PartialGC(this);
#if ENABLE_CONCURRENT_COPY
        concurrentYoungGC_ = new ConcurrentYoungGC(this);
#endif
    }
    sweeper_ = new ConcurrentSweeper(this, ecmaVm_->GetJSOptions().EnableConcurrentSweep() ?
        EnableConcurrentSweepType::ENABLE : EnableConcurrentSweepType::CONFIG_DISABLE);
    concurrentMarker_ = new ConcurrentMarker(this, concurrentMarkerEnabled ? EnableConcurrentMarkType::ENABLE :
        EnableConcurrentMarkType::CONFIG_DISABLE);
    nonMovableMarker_ = new NonMovableMarker(this);
    compressGCMarker_ = new CompressGCMarker(this);
    if (Runtime::GetInstance()->IsHybridVm()) {
        unifiedGCMarker_ = new UnifiedGCMarker(this);
    }
    evacuator_ = new ParallelEvacuator(this);
    gcListeners_.reserve(16U);
    nativeSizeTriggerGCThreshold_ = config_.GetMaxNativeSizeInc();
    incNativeSizeTriggerGC_ = config_.GetStepNativeSizeInc();
    nativeSizeOvershoot_ = config_.GetNativeSizeOvershoot();
    asyncClearNativePointerThreshold_ = config_.GetAsyncClearNativePointerThreshold();
    idleGCTrigger_ = new IdleGCTrigger(this, sHeap_, thread_, GetEcmaVM()->GetJSOptions().EnableOptionalLog());
}

void Heap::InitializeSpaces()
{
    sOldTlab_ = new ThreadLocalAllocationBuffer(this);
    thread_->ReSetSOldSpaceAllocationAddress(sOldTlab_->GetTopAddress(), sOldTlab_->GetEndAddress());
    sNonMovableTlab_ = new ThreadLocalAllocationBuffer(this);
    thread_->ReSetSNonMovableSpaceAllocationAddress(sNonMovableTlab_->GetTopAddress(),
                                                    sNonMovableTlab_->GetEndAddress());

    // not set up from space
    size_t maxHeapSize = config_.GetMaxHeapSize();
    size_t readOnlySpaceCapacity = config_.GetDefaultReadOnlySpaceSize();
    readOnlySpace_ = new ReadOnlySpace(this, readOnlySpaceCapacity, readOnlySpaceCapacity);
    appSpawnSpace_ = new AppSpawnSpace(this, maxHeapSize);
    size_t nonmovableSpaceCapacity = config_.GetDefaultNonMovableSpaceSize();
    if (ecmaVm_->GetJSOptions().WasSetMaxNonmovableSpaceCapacity()) { // LCOV_EXCL_BR_LINE
        nonmovableSpaceCapacity = ecmaVm_->GetJSOptions().MaxNonmovableSpaceCapacity();
    }
    nonMovableSpace_ = new NonMovableSpace(this, nonmovableSpaceCapacity, nonmovableSpaceCapacity);
    if (!g_isEnableCMCGC) {
        nonMovableSpace_->Initialize();
    }
    size_t snapshotSpaceCapacity = config_.GetDefaultSnapshotSpaceSize();
    snapshotSpace_ = new SnapshotSpace(this, snapshotSpaceCapacity, snapshotSpaceCapacity);
    moduleSpace_ = new ModuleSpace(this);
    size_t machineCodeSpaceCapacity = config_.GetDefaultMachineCodeSpaceSize();
    machineCodeSpace_ = new MachineCodeSpace(this, machineCodeSpaceCapacity, machineCodeSpaceCapacity);

    size_t oldSpaceCapacity = 0;
    if constexpr (!G_USE_CMS_GC) {
        size_t minSemiSpaceCapacity = config_.GetMinSemiSpaceSize();
        size_t maxSemiSpaceCapacity = config_.GetMaxSemiSpaceSize();
        activeSemiSpace_ = new SemiSpace(this, minSemiSpaceCapacity, maxSemiSpaceCapacity);
        activeSemiSpace_->Restart();
        activeSemiSpace_->SetWaterLine(false);
        inactiveSemiSpace_ = new SemiSpace(this, minSemiSpaceCapacity, maxSemiSpaceCapacity);

        auto topAddress = activeSemiSpace_->GetAllocationTopAddress();
        auto endAddress = activeSemiSpace_->GetAllocationEndAddress();
        thread_->ReSetNewSpaceAllocationAddress(topAddress, endAddress);

        size_t capacities = minSemiSpaceCapacity * 2 + nonmovableSpaceCapacity + snapshotSpaceCapacity +
            machineCodeSpaceCapacity + readOnlySpaceCapacity;
        if (maxHeapSize < capacities || maxHeapSize - capacities < MIN_OLD_SPACE_LIMIT) { // LOCV_EXCL_BR_LINE
            LOG_ECMA_MEM(FATAL) << "HeapSize is too small to initialize oldspace, heapSize = " << maxHeapSize;
        }
        oldSpaceCapacity = maxHeapSize - capacities;

        oldSpace_ = new OldSpace(this, oldSpaceCapacity, oldSpaceCapacity);
        compressSpace_ = new OldSpace(this, oldSpaceCapacity, oldSpaceCapacity);
        toSpace_ = new ToSpace(this, oldSpaceCapacity, oldSpaceCapacity);
#if ENABLE_CONCURRENT_COPY
        youngToSpace_ = new YoungToSpace(this, maxSemiSpaceCapacity, maxSemiSpaceCapacity);
#endif
        oldSpace_->Initialize();
        nativePointerSpace_ = new NativePointerSpace(this, oldSpaceCapacity, oldSpaceCapacity);
        nativePointerSpace_->Initialize();

        globalSpaceAllocLimit_ = maxHeapSize - minSemiSpaceCapacity;
        globalSpaceNativeLimit_ = INIT_GLOBAL_SPACE_NATIVE_SIZE_LIMIT;

        LOG_GC(DEBUG) << "heap initialize: heap size = " << (maxHeapSize / 1_MB) << "MB"
                    << ", semispace capacity = " << (minSemiSpaceCapacity / 1_MB) << "MB"
                    << ", nonmovablespace capacity = " << (nonmovableSpaceCapacity / 1_MB) << "MB"
                    << ", snapshotspace capacity = " << (snapshotSpaceCapacity / 1_MB) << "MB"
                    << ", machinecodespace capacity = " << (machineCodeSpaceCapacity / 1_MB) << "MB"
                    << ", oldspace capacity = " << (oldSpaceCapacity / 1_MB) << "MB"
                    << ", globallimit = " << (globalSpaceAllocLimit_ / 1_MB) << "MB"
                    << ", gcThreadNum = " << maxMarkTaskCount_;
    } else {
        // todo: remove this, adapt tlab
        size_t minSemiSpaceCapacity = config_.GetMinSemiSpaceSize();
        size_t maxSemiSpaceCapacity = config_.GetMaxSemiSpaceSize();
        activeSemiSpace_ = new SemiSpace(this, minSemiSpaceCapacity, maxSemiSpaceCapacity);
        activeSemiSpace_->Restart();
        auto topAddress = activeSemiSpace_->GetAllocationTopAddress();
        auto endAddress = activeSemiSpace_->GetAllocationEndAddress();
        thread_->ReSetNewSpaceAllocationAddress(topAddress, endAddress);

        size_t capacities = nonmovableSpaceCapacity + snapshotSpaceCapacity + machineCodeSpaceCapacity +
            readOnlySpaceCapacity;
        oldSpaceCapacity = maxHeapSize - capacities;
        size_t minSlotSpaceCapacity = config_.GetMinSlotSpaceSize();
        slotSpace_ = new SlotSpace(this, minSlotSpaceCapacity, oldSpaceCapacity);
        const void *allocatorsAddress = slotSpace_->GetAllocatorsAddress();
        thread_->SetSlotSpaceAllocatorsAddress(allocatorsAddress);

        globalSpaceAllocLimit_ = maxHeapSize - minSemiSpaceCapacity;
        globalSpaceNativeLimit_ = INIT_GLOBAL_SPACE_NATIVE_SIZE_LIMIT;

        LOG_GC(DEBUG) << "heap initialize: heap size = " << (maxHeapSize / 1_MB) << "MB"
                    << ", nonmovablespace capacity = " << (nonmovableSpaceCapacity / 1_MB) << "MB"
                    << ", snapshotspace capacity = " << (snapshotSpaceCapacity / 1_MB) << "MB"
                    << ", machinecodespace capacity = " << (machineCodeSpaceCapacity / 1_MB) << "MB"
                    << ", oldspace capacity = " << (oldSpaceCapacity / 1_MB) << "MB"
                    << ", globallimit = " << (globalSpaceAllocLimit_ / 1_MB) << "MB"
                    << ", gcThreadNum = " << maxMarkTaskCount_;
    }
    hugeObjectSpace_ = new HugeObjectSpace(this, heapRegionAllocator_, oldSpaceCapacity, oldSpaceCapacity);
    hugeMachineCodeSpace_ = new HugeMachineCodeSpace(this, heapRegionAllocator_, oldSpaceCapacity, oldSpaceCapacity);
    maxEvacuateTaskCount_ = common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum();
    maxMarkTaskCount_ = std::min<size_t>(ecmaVm_->GetJSOptions().GetGcThreadNum(),
        maxEvacuateTaskCount_ - 1);
    markTaskMonitor_ = std::make_shared<EpochGuardedTaskMonitor>(maxMarkTaskCount_);
}

void Heap::SelectFromSpace()
{
    if constexpr (G_USE_CMS_GC) {
        GetSlotSpace()->PrepareCompact();
    } else {
        size_t liveObjectSize = 0;
        activeSemiSpace_->EnumerateRegions([&liveObjectSize, this](Region *current) {
            liveObjectSize += current->IsFreshRegion() ? current->GetAllocatedBytes() : current->AliveObject();
            current->SetRegionTypeFlag(RegionTypeFlag::FROM);
        });
        liveObjectSize = std::min(activeSemiSpace_->GetHeapObjectSize(), liveObjectSize);
        oldSpace_->EnumerateRegions([&liveObjectSize](Region *current) {
            liveObjectSize += current->AliveObject();
            current->SetRegionTypeFlag(RegionTypeFlag::FROM);
        });
        SwapOldSpace();
        SwapNewSpace();
        oldSpace_->SetPreservedSize(liveObjectSize);
    }
}

void Heap::ResetLargeCapacity(size_t heapSize)
{
    const_cast<EcmaParamConfiguration &>(config_).SetMaxHeapSize(heapSize);
    size_t minSemiSpaceCapacity = config_.GetMinSemiSpaceSize();
    size_t readOnlySpaceCapacity = config_.GetDefaultReadOnlySpaceSize();
    size_t nonMovableSpaceCapacity = config_.GetDefaultNonMovableSpaceSize();
    if (ecmaVm_->GetJSOptions().WasSetMaxNonmovableSpaceCapacity()) {
        nonMovableSpaceCapacity = ecmaVm_->GetJSOptions().MaxNonmovableSpaceCapacity();
    }
    size_t machineCodeSpaceCapacity = config_.GetDefaultMachineCodeSpaceSize();
    size_t capacities = nonMovableSpaceCapacity + machineCodeSpaceCapacity + readOnlySpaceCapacity;
    // fixme: refactor?
    if constexpr (!G_USE_CMS_GC) {
        capacities += minSemiSpaceCapacity * 2; // 2 means double.
    }
    if (heapSize < capacities || heapSize - capacities < MIN_OLD_SPACE_LIMIT) {
        LOG_ECMA_MEM(FATAL) << "Capacities is too big to reset oldspace: " << capacities;
    }
    size_t newOldCapacity = heapSize - capacities;
    LOG_ECMA(INFO) << "Main thread heap reset old capacity size: " << newOldCapacity;
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        slotSpace_->SetInitialCapacity(newOldCapacity);
        slotSpace_->SetMaximumCapacity(newOldCapacity);
    } else {
        oldSpace_->SetInitialCapacity(newOldCapacity);
        oldSpace_->SetMaximumCapacity(newOldCapacity);
        compressSpace_->SetInitialCapacity(newOldCapacity);
        compressSpace_->SetMaximumCapacity(newOldCapacity);
        nativePointerSpace_->SetInitialCapacity(newOldCapacity);
        nativePointerSpace_->SetMaximumCapacity(newOldCapacity);
    }
    hugeObjectSpace_->SetInitialCapacity(newOldCapacity);
    hugeObjectSpace_->SetMaximumCapacity(newOldCapacity);
}

void SharedHeap::ResetLargeCapacity(size_t heapSize)
{
    const_cast<EcmaParamConfiguration &>(config_).SetMaxHeapSize(heapSize);
    size_t nonMovableSpaceCapacity = config_.GetDefaultNonMovableSpaceSize();
    size_t readOnlySpaceCapacity = config_.GetDefaultReadOnlySpaceSize();
    size_t capacities = nonMovableSpaceCapacity + readOnlySpaceCapacity;
    if (heapSize < capacities || heapSize - capacities < MIN_OLD_SPACE_LIMIT) {
        LOG_ECMA_MEM(FATAL) << "Shared capacities is too big to reset oldspace: " << capacities;
    }
    size_t newOldCapacity = AlignUp((heapSize - capacities) / 2, DEFAULT_REGION_SIZE);
    LOG_ECMA(INFO) << "Shared heap reset old capacity size: " << newOldCapacity;
    sOldSpace_->SetInitialCapacity(newOldCapacity);
    sOldSpace_->SetMaximumCapacity(newOldCapacity);
    sCompressSpace_->SetInitialCapacity(newOldCapacity);
    sCompressSpace_->SetMaximumCapacity(newOldCapacity);
    sHugeObjectSpace_->SetInitialCapacity(newOldCapacity);
    sHugeObjectSpace_->SetMaximumCapacity(newOldCapacity);
}

void Heap::ResetTlab()
{
    sOldTlab_->Reset();
    sNonMovableTlab_->Reset();
}

void Heap::FillBumpPointerForTlab()
{
    sOldTlab_->FillBumpPointer();
    sNonMovableTlab_->FillBumpPointer();
}

void Heap::ProcessSharedGCMarkingLocalBuffer()
{
    if (sharedGCData_.sharedConcurrentMarkingLocalBuffer_ != nullptr) {
        ASSERT(thread_->IsSharedConcurrentMarkingOrFinished());
        sHeap_->GetWorkManager()->PushLocalBufferToGlobal(sharedGCData_.sharedConcurrentMarkingLocalBuffer_);
        ASSERT(sharedGCData_.sharedConcurrentMarkingLocalBuffer_ == nullptr);
    }
}

void Heap::ProcessSharedGCRSetWorkList()
{
    if (sharedGCData_.rSetWorkListHandler_ != nullptr) {
        ASSERT(this == sharedGCData_.rSetWorkListHandler_->GetHeap());
        SharedCC *cc = sHeap_->GetSharedCC();
        if (cc->IsRunning()) {
            cc->ProcessRSetFromBoundJSThread(sharedGCData_.rSetWorkListHandler_);
        } else if (sHeap_->GetSharedPartialGC()->IsConcurrentUpdating()) {
            ASSERT(thread_->NeedReadBarrier());
            sHeap_->GetSharedGCEvacuator()
                ->ProcessThenMergeBackRSetFromBoundJSThread(sharedGCData_.rSetWorkListHandler_);
        } else {
            ASSERT(thread_->IsSharedConcurrentMarkingOrFinished());
            sHeap_->GetSharedGCMarker()->ProcessThenMergeBackRSetFromBoundJSThread(sharedGCData_.rSetWorkListHandler_);
        }
        // The current thread may end earlier than the deamon thread.
        // To ensure the accuracy of the state range, set true is executed on js thread and deamon thread.
        // Reentrant does not cause exceptions because all the values are set to false.
        thread_->SetProcessingLocalToSharedRset(false);
        ASSERT(sharedGCData_.rSetWorkListHandler_ == nullptr);
    }
}

const GlobalEnvConstants *Heap::GetGlobalConst() const
{
    return thread_->GlobalConstants();
}

void Heap::Destroy()
{
    ProcessSharedGCRSetWorkList();
    ProcessSharedGCMarkingLocalBuffer();
    if (sOldTlab_ != nullptr) {
        sOldTlab_->Reset();
        delete sOldTlab_;
        sOldTlab_ = nullptr;
    }
    if (sNonMovableTlab_!= nullptr) {
        sNonMovableTlab_->Reset();
        delete sNonMovableTlab_;
        sNonMovableTlab_= nullptr;
    }
    if (workManager_ != nullptr) {
        delete workManager_;
        workManager_ = nullptr;
    }
    if (activeSemiSpace_ != nullptr) {
        activeSemiSpace_->Destroy();
        delete activeSemiSpace_;
        activeSemiSpace_ = nullptr;
    }
    if (inactiveSemiSpace_ != nullptr) {
        inactiveSemiSpace_->Destroy();
        delete inactiveSemiSpace_;
        inactiveSemiSpace_ = nullptr;
    }
    if (oldSpace_ != nullptr) {
        oldSpace_->Reset();
        delete oldSpace_;
        oldSpace_ = nullptr;
    }
    if (compressSpace_ != nullptr) {
        compressSpace_->Destroy();
        delete compressSpace_;
        compressSpace_ = nullptr;
    }
    if (slotSpace_ != nullptr) {
        slotSpace_->Destroy();
        delete slotSpace_;
        slotSpace_ = nullptr;
    }
    if (moduleSpace_ != nullptr) {
        moduleSpace_->Destroy();
        delete moduleSpace_;
        moduleSpace_ = nullptr;
    }
    if (nativePointerSpace_ != nullptr) {
        nativePointerSpace_->Destroy();
        delete nativePointerSpace_;
        nativePointerSpace_ = nullptr;
    }
    if (toSpace_ != nullptr) {
        toSpace_->Destroy();
        delete toSpace_;
        toSpace_ = nullptr;
    }
#if ENABLE_CONCURRENT_COPY
    if (youngToSpace_ != nullptr) {
        youngToSpace_->Destroy();
        delete youngToSpace_;
        youngToSpace_ = nullptr;
    }
#endif
    if (nonMovableSpace_ != nullptr) {
        nonMovableSpace_->Reset();
        delete nonMovableSpace_;
        nonMovableSpace_ = nullptr;
    }
    if (snapshotSpace_ != nullptr) {
        snapshotSpace_->Destroy();
        delete snapshotSpace_;
        snapshotSpace_ = nullptr;
    }
#if ECMASCRIPT_ENABLE_ARK_STEED
    embeddedCodeRefSet_.Clear();
#endif
    if (machineCodeSpace_ != nullptr) {
        machineCodeSpace_->Reset();
        delete machineCodeSpace_;
        machineCodeSpace_ = nullptr;
    }
    if (hugeObjectSpace_ != nullptr) {
        hugeObjectSpace_->Destroy();
        delete hugeObjectSpace_;
        hugeObjectSpace_ = nullptr;
    }
    if (hugeMachineCodeSpace_ != nullptr) {
        hugeMachineCodeSpace_->Destroy();
        delete hugeMachineCodeSpace_;
        hugeMachineCodeSpace_ = nullptr;
    }
    if (readOnlySpace_ != nullptr && mode_ != HeapMode::SHARE) {
        readOnlySpace_->ClearReadOnly();
        readOnlySpace_->Destroy();
        delete readOnlySpace_;
        readOnlySpace_ = nullptr;
    }
    if (appSpawnSpace_ != nullptr) {
        appSpawnSpace_->Reset();
        delete appSpawnSpace_;
        appSpawnSpace_ = nullptr;
    }
    if (partialGC_ != nullptr) {
        delete partialGC_;
        partialGC_ = nullptr;
    }
    if (stickySweepGC_ != nullptr) {
        delete stickySweepGC_;
        stickySweepGC_ = nullptr;
    }
    if (sweepGC_ != nullptr) {
        delete sweepGC_;
        sweepGC_ = nullptr;
    }
    if (ccGC_ != nullptr) {
        delete ccGC_;
        ccGC_ = nullptr;
    }
#if ENABLE_CONCURRENT_COPY
    if (concurrentYoungGC_ != nullptr) {
        delete concurrentYoungGC_;
        concurrentYoungGC_ = nullptr;
    }
#endif
    if (fullGC_ != nullptr) {
        delete fullGC_;
        fullGC_ = nullptr;
    }

    nativeAreaAllocator_ = nullptr;
    heapRegionAllocator_ = nullptr;

    if (memController_ != nullptr) {
        delete memController_;
        memController_ = nullptr;
    }
    if (sweeper_ != nullptr) {
        delete sweeper_;
        sweeper_ = nullptr;
    }
    if (concurrentMarker_ != nullptr) {
        delete concurrentMarker_;
        concurrentMarker_ = nullptr;
    }
    if (nonMovableMarker_ != nullptr) {
        delete nonMovableMarker_;
        nonMovableMarker_ = nullptr;
    }
    if (compressGCMarker_ != nullptr) {
        delete compressGCMarker_;
        compressGCMarker_ = nullptr;
    }
    if (unifiedGCMarker_ != nullptr) {
        delete unifiedGCMarker_;
        unifiedGCMarker_ = nullptr;
    }
    if (evacuator_ != nullptr) {
        delete evacuator_;
        evacuator_ = nullptr;
    }
    if (GetEcmaVM()->GetJSOptions().GetEnableJitFort() && jitFort_ != nullptr) {
        delete jitFort_;
        jitFort_ = nullptr;
    }
}

void Heap::Prepare(bool cleanCallback)
{
    MEM_ALLOCATE_AND_GC_TRACE(ecmaVm_, HeapPrepare);
    WaitAndHandleCCFinished(cleanCallback);
    WaitAllMarkTaskFinished();
    sweeper_->EnsureAllTaskFinished();
    WaitClearTaskFinished();
}

void Heap::PrepareForIteration() const
{
    const_cast<Heap*>(this)->WaitAndHandleCCFinished(false);
    sweeper_->EnsureAllTaskFinished();
}

void Heap::GetHeapPrepare(JSThread *thread)
{
    // Ensure local and shared heap prepared.
    Prepare();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    sHeap->PrepareByJSThread(thread, false);
}

void Heap::Resume(TriggerGCType gcType, bool cmsGC)
{
    activeSemiSpace_->SetWaterLine(cmsGC);

    if (mode_ != HeapMode::SPAWN) {
        // fixme: refactor?
        if constexpr (G_USE_CMS_GC) {
            slotSpace_->AdjustCapacity(thread_);
        } else {
            if (activeSemiSpace_->AdjustCapacity(inactiveSemiSpace_->GetAllocatedSizeSinceGC(), thread_)) {
                inactiveSemiSpace_->SetInitialCapacity(activeSemiSpace_->GetInitialCapacity());
            }
        }
    }

    PrepareRecordRegionsForReclaim();
    if (parallelGC_) {
        if constexpr (!G_USE_CMS_GC) {
            if (gcType == TriggerGCType::OLD_GC) {
                isCSetClearing_.store(true, std::memory_order_release);
            }
        }
        clearTaskFinished_ = false;
        common::Taskpool::GetCurrentTaskpool()->PostTask(
            std::make_unique<AsyncClearTask>(GetJSThread()->GetThreadId(), this, gcType, cmsGC));
    } else {
        ReclaimRegions(gcType, cmsGC);
    }
}

#if ENABLE_CONCURRENT_COPY
void Heap::ResumeConcurrentYoungGC()
{
    ASSERT(!G_USE_CMS_GC);
    if (mode_ != HeapMode::SPAWN) {
        activeSemiSpace_->AdjustCapacity(inactiveSemiSpace_->GetAllocatedSizeSinceGC(), thread_);
    }
    size_t capacity = std::max({activeSemiSpace_->GetInitialCapacity(), activeSemiSpace_->GetCommittedSize(),
                                concurrentYoungGC_->GetNextYoungCapacityFloor()});
    capacity = std::min(capacity, activeSemiSpace_->GetMaximumCapacity());
    activeSemiSpace_->SetInitialCapacity(capacity);
    activeSemiSpace_->SetOverShootSize(0);
    inactiveSemiSpace_->SetInitialCapacity(capacity);
    inactiveSemiSpace_->SetOverShootSize(0);

    PrepareRecordRegionsForReclaim();
    if (parallelGC_) {
        clearTaskFinished_ = false;
        common::Taskpool::GetCurrentTaskpool()->PostTask(
            std::make_unique<AsyncClearTask>(GetJSThread()->GetThreadId(), this,
                                             TriggerGCType::YOUNG_GC, false));
    } else {
        ReclaimRegions(TriggerGCType::YOUNG_GC, false);
    }
}
#endif

void Heap::ResumeCC()
{
    ASSERT(!GetCmsGC());
    ASSERT(!GetEvacuateNonMovableSpace());
    PrepareRecordRegionsForReclaim();
    if (parallelGC_) {
        clearTaskFinished_ = false;
        common::Taskpool::GetCurrentTaskpool()->PostTask(
            std::make_unique<AsyncClearTask>(GetJSThread()->GetThreadId(), this, TriggerGCType::LOCAL_CC, GetCmsGC()));
    } else {
        ReclaimRegions(TriggerGCType::LOCAL_CC, GetCmsGC());
    }
}

void Heap::ResumeForAppSpawn()
{
    sweeper_->WaitAllTaskFinished();
    hugeObjectSpace_->ReclaimHugeRegion();
    hugeMachineCodeSpace_->ReclaimHugeRegion();
    // fixme: reafactor?
    if constexpr (G_USE_CMS_GC) {
        slotSpace_->ReclaimFromRegions(false);
    } else {
        moduleSpace_->ReclaimFromRegions();
        inactiveSemiSpace_->ReclaimRegions();
        nativePointerSpace_->ReclaimFromRegions();
        oldSpace_->Reset();
    }
    auto cb = [] (Region *region) {
        if constexpr (!G_USE_STICKY_CMS_GC) {
            region->ClearMarkGCBitset();
        }
        // fixme: refactor?
        if constexpr (G_USE_CMS_GC) {
            region->ResetAliveObject();
        }
    };
    EnumerateNonNewSpaceRegions(cb);
}

void Heap::ClearGCBitSetForCMS()
{
    auto cb = [] (Region *region) {
        region->ClearMarkGCBitset();
    };
    slotSpace_->EnumerateRegions(cb);
    snapshotSpace_->EnumerateRegions(cb);
    nonMovableSpace_->EnumerateRegions(cb);
    hugeObjectSpace_->EnumerateRegions(cb);
    machineCodeSpace_->EnumerateRegions(cb);
    hugeMachineCodeSpace_->EnumerateRegions(cb);
}

void Heap::CompactHeapBeforeFork()
{
    CollectGarbage(TriggerGCType::APPSPAWN_FULL_GC);
}

void Heap::DisableParallelGC()
{
    WaitAllTasksFinished();
#if ENABLE_LOCALCC_OPTIMIZATION
    WaitLocalCCNativePointerCallbacks();
#endif  // ENABLE_LOCALCC_OPTIMIZATION
    parallelGC_ = false;
    maxEvacuateTaskCount_ = 0;
    UpdateMaxMarkTaskCount(0);
    sweeper_->ConfigConcurrentSweep(false);
    concurrentMarker_->ConfigConcurrentMark(false);
    common::Taskpool::GetCurrentTaskpool()->Destroy(GetJSThread()->GetThreadId());
}

void Heap::EnableParallelGC()
{
    parallelGC_ = ecmaVm_->GetJSOptions().EnableParallelGC();
    maxEvacuateTaskCount_ = common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum();
    if (auto totalThreadNum = workManager_->GetTotalThreadNum();
        totalThreadNum != maxEvacuateTaskCount_ + 1) {
        LOG_ECMA_MEM(WARN) << "TheadNum mismatch, totalThreadNum(workerManager): " << totalThreadNum << ", "
                           << "totalThreadNum(taskpool): " << (maxEvacuateTaskCount_ + 1);
        delete workManager_;
        workManager_ = new WorkManager(this, maxEvacuateTaskCount_ + 1);
        UpdateWorkManager(workManager_);
    }
    ASSERT(maxEvacuateTaskCount_ > 0);
    UpdateMaxMarkTaskCount(std::min<size_t>(ecmaVm_->GetJSOptions().GetGcThreadNum(),
                           maxEvacuateTaskCount_ - 1));
    bool concurrentMarkerEnabled = ecmaVm_->GetJSOptions().EnableConcurrentMark();
#if ECMASCRIPT_DISABLE_CONCURRENT_MARKING
    concurrentMarkerEnabled = false;
#endif
    sweeper_->ConfigConcurrentSweep(ecmaVm_->GetJSOptions().EnableConcurrentSweep());
    concurrentMarker_->ConfigConcurrentMark(concurrentMarkerEnabled);
}

size_t Heap::GetOldSpaceSize() const
{
    size_t size = oldSpace_->GetHeapObjectSize();
    if constexpr (!G_USE_CMS_GC) {
        size += moduleSpace_->GetHeapObjectSize();
        size += nativePointerSpace_->GetHeapObjectSize();
    }
    return size;
}

size_t Heap::GetOldSpaceCommittedSize() const
{
    size_t size = oldSpace_->GetCommittedSize();
    if constexpr (!G_USE_CMS_GC) {
        size += moduleSpace_->GetCommittedSize();
        size += nativePointerSpace_->GetCommittedSize();
    }
    return size;
}

TriggerGCType Heap::SelectGCType() const
{
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        return OLD_GC;
    }
    // If concurrent mark is enabled, the TryTriggerConcurrentMarking decide which GC to choose.
    if (concurrentMarker_->IsEnabled() && !thread_->IsReadyToConcurrentMark()) {
        return YOUNG_GC;
    }
    if (!OldSpaceExceedLimit() && !OldSpaceExceedCapacity(activeSemiSpace_->GetCommittedSize()) &&
        GetHeapObjectSize() <= globalSpaceAllocLimit_  + oldSpace_->GetOvershootSize() &&
        !GlobalNativeSizeLargerThanLimit()) {
        return YOUNG_GC;
    }
    return OLD_GC;
}

// fixme: refactor, decouple gc from heap
void Heap::CollectGarbageImpl(TriggerGCType gcType, GCReason reason)
{
    // fixme: check gc type outside
    if constexpr (G_USE_STICKY_CMS_GC) {
        if (gcType != FULL_GC && concurrentMarker_->IsEnabled() && concurrentMarker_->IsTriggeredConcurrentMark()) {
            if (IsFullMark()) {
                gcType = TriggerGCType::CMS_GC;
            } else {
                gcType = TriggerGCType::STICKY_CMS_GC;
            }
        } else if (gcType == TriggerGCType::YOUNG_GC) {
            gcType = TriggerGCType::STICKY_CMS_GC;
        } else if (gcType == TriggerGCType::OLD_GC || gcType == TriggerGCType::CMS_GC) {
            gcType = TriggerGCType::CMS_GC;
        }
    } else if constexpr (G_USE_CMS_GC) {
        if (gcType == TriggerGCType::YOUNG_GC || gcType == TriggerGCType::OLD_GC) {
            gcType = TriggerGCType::CMS_GC;
        }
    }
    ASSERT("CollectGarbageImpl should not be called" && !g_isEnableCMCGC);
#ifndef EXCLUDE_JIT
    Jit::JitGCLockHolder lock(GetEcmaVM()->GetJSThread());
#endif
    {
#if ECMASCRIPT_ENABLE_THREAD_STATE_CHECK
        if (UNLIKELY(!thread_->IsInRunningStateOrProfiling())) { // LOCV_EXCL_BR_LINE
            LOG_ECMA(FATAL) << "Local GC must be in jsthread running state";
            UNREACHABLE();
        }
#endif
        if (thread_->IsCrossThreadExecutionEnable() || GetOnSerializeEvent()) {
            ProcessGCListeners();
            return;
        }
        RecursionScope recurScope(this, HeapType::LOCAL_HEAP);
#if defined(ECMASCRIPT_SUPPORT_CPUPROFILER)
        [[maybe_unused]] GcStateScope scope(thread_);
#endif
        CHECK_NO_GC;
        if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
            // pre gc heap verify
            LOG_ECMA(DEBUG) << "pre gc heap verify";
            ProcessSharedGCRSetWorkList();
            if (gcType == TriggerGCType::STICKY_CMS_GC && !thread_->IsMarking()) {
                Verification(this, VerifyKind::VERIFY_PRE_STICKY_GC).VerifyAll();
            } else {
                Verification(this, VerifyKind::VERIFY_PRE_GC).VerifyAll();
            }
        }

#if ECMASCRIPT_SWITCH_GC_MODE_TO_FULL_GC
        gcType = TriggerGCType::FULL_GC;
#endif
        if (fullGCRequested_ && thread_->IsReadyToConcurrentMark() && gcType == TriggerGCType::YOUNG_GC) {
            gcType = TriggerGCType::FULL_GC;
        }
        if (oldGCRequested_ && gcType == TriggerGCType::YOUNG_GC) {
            gcType = TriggerGCType::OLD_GC;
        }
        if (shouldThrowOOMError_) {
            // Force Full GC after failed Old GC to avoid OOM
            LOG_ECMA(INFO) << "Old space is almost OOM, attempt trigger full gc to avoid OOM.";
            gcType = TriggerGCType::FULL_GC;
        }
        oldGCRequested_ = false;

        // fixme: refactor?
        size_t originalNewSpaceSize = 0;
        if constexpr (!G_USE_CMS_GC) {
            originalNewSpaceSize = activeSemiSpace_->GetHeapObjectSize();
        }
        // fixme: Discard SlotSpace before do statistic
        // fixme: refactor?
        if constexpr (G_USE_CMS_GC) {
            GetEcmaGCStats()->RecordStatisticBeforeGC(gcType, reason);
        } else {
            if (GetJSThread()->IsConcurrentMarkingOrFinished() && markType_ == MarkType::MARK_FULL) {
                GetEcmaGCStats()->SetGCReason(reason);
            } else {
                GetEcmaGCStats()->RecordStatisticBeforeGC(gcType, reason);
            }
        }
        memController_->StartCalculationBeforeGC();
        StatisticHeapObject(gcType);
        gcType_ = gcType;
        GCPauseScope::SetCollectionType(gcType_);
#ifndef EXCLUDE_PGO
        {
            pgo::PGODumpPauseScope pscope(GetEcmaVM()->GetPGOProfiler());
#endif
            switch (gcType) {
                case TriggerGCType::YOUNG_GC:
                    oldSpace_->AdjustOvershootSize();
                    // Use partial GC for young generation.
                    if (!concurrentMarker_->IsEnabled()) {
                        SetMarkType(MarkType::MARK_YOUNG);
                    }
                    if (markType_ == MarkType::MARK_FULL) {
                        // gcType_ must be sure. Functions ProcessNativeReferences need to use it.
                        gcType_ = TriggerGCType::OLD_GC;
                        GCPauseScope::SetCollectionType(gcType_);
                    }
                    partialGC_->RunPhases();
                    break;
                case TriggerGCType::OLD_GC: {
                    oldSpace_->AdjustOvershootSize();
                    bool fullConcurrentMarkRequested = false;
                    // Check whether it's needed to trigger full concurrent mark instead of trigger old gc
                    if (concurrentMarker_->IsEnabled() &&
                        (thread_->IsReadyToConcurrentMark() || markType_ == MarkType::MARK_YOUNG) &&
                        reason == GCReason::ALLOCATION_LIMIT) {
                        fullConcurrentMarkRequested = true;
                    }
                    if (concurrentMarker_->IsEnabled() && markType_ == MarkType::MARK_YOUNG) {
                        // Wait for existing concurrent marking tasks to be finished (if any),
                        // and reset concurrent marker's status for full mark.
                        bool concurrentMark = CheckOngoingConcurrentMarking();
                        if (concurrentMark) {
                            concurrentMarker_->Reset();
                        }
                    }
                    SetMarkType(MarkType::MARK_FULL);
                    if (fullConcurrentMarkRequested) {
                        LOG_ECMA(INFO)
                            << "Trigger old gc here may cost long time, trigger full concurrent mark instead";
                        oldSpace_->SetOvershootSize(config_.GetOldSpaceStepOvershootSize());
                        TriggerConcurrentMarking(MarkReason::OLD_GC_WITHOUT_FULLMARK);
                        oldGCRequested_ = true;
                        ProcessGCListeners();
                        memController_->ResetCalculationWithoutGC();
                        return;
                    }
                    partialGC_->RunPhases();
                    break;
                }
                case TriggerGCType::STICKY_CMS_GC:
                    stickySweepGC_->RunPhases();
                    break;
                case TriggerGCType::CMS_GC:
                    sweepGC_->RunPhases();
                    break;
                case TriggerGCType::FULL_GC:
                    // fixme: refactor?
                    if constexpr (!G_USE_CMS_GC) {
                        oldSpace_->AdjustOvershootSize();
                    }
                    fullGC_->SetForAppSpawn(false);
                    fullGC_->RunPhases();
                    if (fullGCRequested_) {
                        fullGCRequested_ = false;
                    }
                    break;
                case TriggerGCType::APPSPAWN_FULL_GC:
                    // fixme: refactor?
                    if constexpr (!G_USE_CMS_GC) {
                        oldSpace_->AdjustOvershootSize();
                    }
                    fullGC_->SetForAppSpawn(true);
                    fullGC_->RunPhasesForAppSpawn();
                    break;
                default: // LOCV_EXCL_BR_LINE
                    LOG_ECMA(FATAL) << "this branch is unreachable";
                    UNREACHABLE();
                    break;
            }
            ASSERT(thread_->IsPropertyCacheCleared());
#ifndef EXCLUDE_PGO
        }
#endif
        UpdateHeapStatsAfterGC(gcType_);
        // Adjust the old space capacity and global limit for the first partial GC with full mark.
        // Trigger full mark next time if the current survival rate is much less than half the average survival rates.
        if (!thread_->IsConcurrentYoungGC()) {
            AdjustBySurvivalRate(originalNewSpaceSize);
        }
        memController_->StopCalculationAfterGC(gcType);
        if (gcType == TriggerGCType::FULL_GC || IsConcurrentFullMark()) {
            // Only when the gc type is not semiGC and after the old space sweeping has been finished,
            // the limits of old space and global space can be recomputed.
            RecomputeLimits();
            ResetNativeSizeAfterLastGC();
            OPTIONAL_LOG(ecmaVm_, INFO) << " GC after: is full mark" << IsConcurrentFullMark()
                                        << " global object size " << GetHeapObjectSize()
                                        << " global committed size " << GetCommittedSize()
                                        << " global limit " << globalSpaceAllocLimit_;
            markType_ = MarkType::MARK_YOUNG;
        }
        if (concurrentMarker_->IsRequestDisabled()) {
            concurrentMarker_->EnableConcurrentMarking(EnableConcurrentMarkType::DISABLE);
        }
        // GC log
#if ENABLE_CONCURRENT_COPY
        if (thread_->IsConcurrentYoungGC()) {
            concurrentYoungGC_->RecordInitialPause();
        }
#endif
        GetEcmaGCStats()->RecordStatisticAfterGC();
#ifdef ENABLE_HISYSEVENT
        GetEcmaGCKeyStats()->IncGCCount();
        if (GetEcmaGCKeyStats()->CheckIfMainThread() && GetEcmaGCKeyStats()->CheckIfKeyPauseTime()) {
            GetEcmaGCKeyStats()->AddGCStatsToKey();
        }
#endif
        GetEcmaGCStats()->PrintGCStatistic();
    }

    if (thread_->IsConcurrentYoungGC()) {
        SetGCState(true);
        return;
    }

    if (gcType_ == TriggerGCType::OLD_GC) {
        // During full concurrent mark, non movable space can have 2M overshoot size temporarily, which means non
        // movable space max heap size can reach to 18M temporarily, but after partial old gc, the size must retract to
        // below 16M, Otherwise, old GC will be triggered frequently. Non-concurrent mark period, non movable space max
        // heap size is 16M, if exceeded, an OOM exception will be thrown, this check is to do this.
        CheckNonMovableSpaceOOM();
    }
    // OOMError object is not allowed to be allocated during gc process, so throw OOMError after gc
    if (shouldThrowOOMError_ && gcType_ == TriggerGCType::FULL_GC) {
        oldSpace_->ResetCommittedOverSizeLimit();
        if (oldSpace_->CommittedSizeExceed()) { // LCOV_EXCL_BR_LINE
            sweeper_->EnsureAllTaskFinished();
            DumpHeapSnapshotBeforeOOM(false, "old space", 0, LOCAL_HEAP_STR);
            StatisticHeapDetail();
            ThrowOutOfMemoryError(thread_, oldSpace_->GetMergeSize(),
                " OldSpace::Merge, local heap oom, used size: " + std::to_string(GetHeapObjectSize()) +
                " bytes, committed size: " + std::to_string(GetCommittedSize()) + " bytes");
        }
        oldSpace_->ResetMergeSize();
        shouldThrowOOMError_ = false;
    }
    // Allocate region failed during GC, MUST throw OOM here
    if (shouldForceThrowOOMError_) {
        sweeper_->EnsureAllTaskFinished();
        DumpHeapSnapshotBeforeOOM(false, "", 0, LOCAL_HEAP_STR);
        StatisticHeapDetail();
        ThrowOutOfMemoryError(thread_, DEFAULT_REGION_SIZE, " HeapRegionAllocator::AllocateAlignedRegion");
    }
    // Update record heap object size after gc if in sensitive status
    if (GetSensitiveStatus() == AppSensitiveStatus::ENTER_HIGH_SENSITIVE) {
        SetRecordHeapObjectSizeBeforeSensitive(GetHeapObjectSize());
    }

    if (UNLIKELY(ShouldVerifyHeap())) { // LCOV_EXCL_BR_LINE
        // verify post gc heap verify
        LOG_ECMA(DEBUG) << "post gc heap verify";
        Verification(this, VerifyKind::VERIFY_POST_GC).VerifyAll();
    }

#if defined(ECMASCRIPT_SUPPORT_TRACING)
    auto tracing = GetEcmaVM()->GetTracing();
    if (tracing != nullptr) {
        tracing->TraceEventRecordMemory();
    }
#endif
    ProcessGCListeners();

#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT) && defined(PANDA_TARGET_OHOS) && defined(ENABLE_HISYSEVENT)
    if (!hasOOMDump_ && (g_betaVersion || g_developMode)) {
        ThresholdReachedDump();
    }
#endif

    if (GetEcmaGCKeyStats()->CheckIfMainThread()) {
        GetEcmaGCKeyStats()->ProcessLongGCEvent();
    }

    if (GetEcmaVM()->IsEnableBaselineJit() || GetEcmaVM()->IsEnableFastJit()) {
        // check machine code space if enough
        int remainSize = static_cast<int>(config_.GetDefaultMachineCodeSpaceSize()) -
            static_cast<int>(GetMachineCodeSpace()->GetHeapObjectSize());
#ifndef EXCLUDE_JIT
        Jit::GetInstance()->CheckMechineCodeSpaceMemory(GetEcmaVM()->GetJSThread(), remainSize);
#endif
    }
}

void Heap::CollectGarbage(TriggerGCType gcType, GCReason reason)
{
    GCPauseScope pause(thread_, gcType, GCPauseScope::Phase::MAIN);
    if (g_isEnableCMCGC) {
        common::GCReason cmcReason = common::GC_REASON_USER;
        bool async = true;
        if (gcType == TriggerGCType::FULL_GC || gcType == TriggerGCType::SHARED_FULL_GC ||
            gcType == TriggerGCType::APPSPAWN_FULL_GC || gcType == TriggerGCType::APPSPAWN_SHARED_FULL_GC ||
            gcType == TriggerGCType::SHARED_CC ||
            reason == GCReason::ALLOCATION_FAILED) {
            cmcReason = common::GC_REASON_BACKUP;
            async = false;
        }
        ThreadNativeScope scope(thread_);
        common::BaseRuntime::RequestGC(cmcReason, async, common::GC_TYPE_FULL);
        return;
    }
    if (thread_->IsConcurrentCopying()) {
        WaitAndHandleCCFinished(false);
    } else if (IsCCMark()) {
        if (gcType != TriggerGCType::FULL_GC && !shouldThrowOOMError_) {
            CollectGarbageFromCCMark(reason);
            return;
        }
        CheckOngoingConcurrentMarking();
        concurrentMarker_->Reset();
    }
    CollectGarbageImpl(gcType, reason);
    if (!thread_->IsConcurrentYoungGC()) {
        ProcessGCCallback();
    }
    if (gcType != TriggerGCType::YOUNG_GC) {
        GetEcmaVM()->CheckHeapMemoryPressure(this);
    }
}

void Heap::CollectGarbageFromCCMark(GCReason reason)
{
    GCPauseScope pause(thread_, TriggerGCType::LOCAL_CC, GCPauseScope::Phase::MAIN);
    GCPauseScope::SetCollectionType(TriggerGCType::LOCAL_CC);
    ASSERT(IsCCMark() && !thread_->IsConcurrentCopying());
    if (thread_->IsCrossThreadExecutionEnable() || GetOnSerializeEvent()) {
        return;
    }
    CHECK_NO_GC;
    CheckOngoingConcurrentMarking();
    ASSERT(thread_->IsMarkFinished());
    if (!ccGC_->StartLocalCCCopy()) {
        ASSERT(thread_->IsGlobalConcurrentMarking());
        SharedHeap::GetInstance()->WaitGCFinished(thread_);
        return;
    }
#if defined(ECMASCRIPT_SUPPORT_CPUPROFILER)
    [[maybe_unused]] GcStateScope scope(thread_);
#endif
    gcType_ = TriggerGCType::LOCAL_CC;
    GetEcmaGCStats()->RecordStatisticBeforeGC(gcType_, reason);
    memController_->StartCalculationBeforeGC();
    concurrentMarker_->ReMark();
    ccGC_->RunPhase();
    ASSERT(thread_->IsConcurrentCopying());

    UpdateHeapStatsAfterGC(gcType_);
    memController_->StopCalculationAfterGC(gcType_);
    RecomputeLimits();
    ResetNativeSizeAfterLastGC();
    GetEcmaGCStats()->RecordStatisticAfterGC();
#ifdef ENABLE_HISYSEVENT
    GetEcmaGCKeyStats()->IncGCCount();
#endif
    GetEcmaGCStats()->PrintGCStatistic();
    markType_ = MarkType::MARK_YOUNG;
#if ENABLE_LOCALCC_OPTIMIZATION
    ProcessLocalCCGCCallback();
#else
    ProcessGCCallback();
#endif  // ENABLE_LOCALCC_OPTIMIZATION
}

void Heap::ProcessGCCallback()
{
    // Weak node nativeFinalizeCallback may execute JS and change the weakNodeList status,
    // even lead to another GC, so this have to invoke after this GC process.
    if (g_isEnableCMCGC) {
        thread_->InvokeWeakNodeFreeGlobalCallBack();
    }
    thread_->InvokeWeakNodeNativeFinalizeCallback();
    // PostTask for ProcessNativeDelete
    CleanCallback();
    JSFinalizationRegistry::CheckAndCall(thread_);
    // clear env cache
    thread_->ClearCache();
}

void Heap::ProcessLocalCCGCCallback()
{
    if (g_isEnableCMCGC) {
        thread_->InvokeWeakNodeFreeGlobalCallBack();
    }
    thread_->InvokeWeakNodeNativeFinalizeCallback();
    CleanCallback();
    JSFinalizationRegistry::CheckAndCall(thread_);
    thread_->ClearCache();
}

void BaseHeap::ThrowOutOfMemoryError(JSThread *thread, size_t size, std::string functionName,
    bool NonMovableObjNearOOM)
{ // LCOV_EXCL_START
    GetEcmaGCStats()->PrintGCMemoryStatistic();
    std::ostringstream oss;
    if (NonMovableObjNearOOM) {
        oss << "OutOfMemory when nonmovable live obj size: " << size << " bytes"
            << " function name: " << functionName.c_str();
    } else {
        oss << "OutOfMemory when trying to allocate " << size << " bytes" << " function name: "
            << functionName.c_str();
    }
    LOG_ECMA_MEM(ERROR) << oss.str().c_str();
    THROW_OOM_ERROR(thread, oss.str().c_str());
} // LCOV_EXCL_STOP

void BaseHeap::SetMachineCodeOutOfMemoryError(JSThread *thread, size_t size, std::string functionName)
{
    std::ostringstream oss;
    oss << "OutOfMemory when trying to allocate " << size << " bytes" << " function name: "
        << functionName.c_str();
    LOG_ECMA_MEM(ERROR) << oss.str().c_str();

    EcmaVM *ecmaVm = thread->GetEcmaVM();
    ObjectFactory *factory = ecmaVm->GetFactory();
    JSHandle<JSObject> error = factory->GetJSError(ErrorType::OOM_ERROR, oss.str().c_str(), StackCheck::NO);
    thread->SetException(error.GetTaggedValue());
}

void BaseHeap::ThrowOutOfMemoryErrorForDefault(JSThread *thread, size_t size, std::string functionName,
    bool NonMovableObjNearOOM)
{ // LCOV_EXCL_START
    GetEcmaGCStats()->PrintGCMemoryStatistic();
    std::ostringstream oss;
    if (NonMovableObjNearOOM) {
        oss << "OutOfMemory when nonmovable live obj size: " << size << " bytes"
            << " function name: " << functionName.c_str();
    } else {
        oss << "OutOfMemory when trying to allocate " << size << " bytes" << " function name: " << functionName.c_str();
    }
    LOG_ECMA_MEM(ERROR) << oss.str().c_str();
    EcmaVM *ecmaVm = thread->GetEcmaVM();
    JSHandle<GlobalEnv> env = ecmaVm->GetGlobalEnv();
    JSHandle<JSObject> error = JSHandle<JSObject>::Cast(env->GetOOMErrorObject());

    thread->SetException(error.GetTaggedValue());
    ecmaVm->HandleUncatchableError();
} // LCOV_EXCL_STOP

void BaseHeap::FatalOutOfMemoryError(size_t size, std::string functionName)
{ // LCOV_EXCL_START
    GetEcmaGCStats()->PrintGCMemoryStatistic();
    LOG_ECMA_MEM(FATAL) << "OOM fatal when trying to allocate " << size << " bytes"
                        << " function name: " << functionName.c_str();
} // LCOV_EXCL_STOP

void Heap::CheckNonMovableSpaceOOM()
{
    if (nonMovableSpace_->GetHeapObjectSize() > MAX_NONMOVABLE_LIVE_OBJ_SIZE) { // LCOV_EXCL_BR_LINE
        sweeper_->EnsureAllTaskFinished();
        DumpHeapSnapshotBeforeOOM(false, ToSpaceTypeName(nonMovableSpace_->GetSpaceType()),
                                  nonMovableSpace_->GetHeapObjectSize(), LOCAL_HEAP_STR);
        StatisticHeapDetail();
        ThrowOutOfMemoryError(thread_, nonMovableSpace_->GetHeapObjectSize(),
            "Heap::CheckNonMovableSpaceOOM, local heap oom, used size: " + std::to_string(GetHeapObjectSize()) +
            " bytes, committed size: " + std::to_string(GetCommittedSize()) + " bytes", true);
    }
}

void Heap::AdjustBySurvivalRate(size_t originalNewSpaceSize)
{
    // fixme: support SlotSpace
    if constexpr (G_USE_CMS_GC) {
        return;
    }
    AdjustBySurvivalRate(originalNewSpaceSize, activeSemiSpace_->GetHeapObjectSize(),
                         GetEvacuator()->GetPromotedSize());
}

void Heap::AdjustBySurvivalRate(size_t originalNewSpaceSize, size_t copiedSize, size_t promotedSize)
{
    promotedSize_ = promotedSize;
    if (originalNewSpaceSize <= 0) {
        return;
    }
    semiSpaceCopiedSize_ = copiedSize;
    double copiedRate = semiSpaceCopiedSize_ * 1.0 / originalNewSpaceSize;
    double promotedRate = promotedSize_ * 1.0 / originalNewSpaceSize;
    double survivalRate = std::min(copiedRate + promotedRate, 1.0);
    OPTIONAL_LOG(ecmaVm_, INFO) << " copiedRate: " << copiedRate << " promotedRate: " << promotedRate
                                << " survivalRate: " << survivalRate;
    if (!oldSpaceLimitAdjusted_) {
        memController_->AddSurvivalRate(survivalRate);
        AdjustOldSpaceLimit();
    } else {
        double averageSurvivalRate = memController_->GetAverageSurvivalRate();
        // 2 means half
        if ((averageSurvivalRate / 2) > survivalRate && averageSurvivalRate > GROW_OBJECT_SURVIVAL_RATE) {
            SetFullMarkRequestedState(true);
            OPTIONAL_LOG(ecmaVm_, INFO) << " Current survival rate: " << survivalRate
                << " is less than half the average survival rates: " << averageSurvivalRate
                << ". Trigger full mark next time.";
            // Survival rate of full mark is precise. Reset recorded survival rates.
            memController_->ResetRecordedSurvivalRates();
        }
        memController_->AddSurvivalRate(survivalRate);
    }
}

size_t Heap::VerifyHeapObjects(VerifyKind verifyKind) const
{
    size_t failCount = 0;
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        activeSemiSpace_->IterateOverObjects(verifier);
    }

    {
        if (verifyKind == VerifyKind::VERIFY_EVACUATE_YOUNG ||
            verifyKind == VerifyKind::VERIFY_EVACUATE_OLD ||
            verifyKind == VerifyKind::VERIFY_EVACUATE_FULL) {
                // fixme: refactor?
                if constexpr (!G_USE_CMS_GC) {
                    inactiveSemiSpace_->EnumerateRegions([this](Region *region) {
                        region->IterateAllMarkedBits([this](void *addr) {
                            VerifyObjectVisitor::VerifyInactiveSemiSpaceMarkedObject(this, addr);
                        });
                    });
                }
            }
    }

    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        // fixme: refactor?
        if constexpr (G_USE_CMS_GC) {
            slotSpace_->IterateOverObjects(verifier);
        } else {
            oldSpace_->IterateOverObjects(verifier);
        }
    }

    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        appSpawnSpace_->IterateOverMarkedObjects(verifier);
    }

    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        nonMovableSpace_->IterateOverObjects(verifier);
    }

    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        hugeObjectSpace_->IterateOverObjects(verifier);
    }
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        hugeMachineCodeSpace_->IterateOverObjects(verifier);
    }
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        machineCodeSpace_->IterateOverObjects(verifier);
    }
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        snapshotSpace_->IterateOverObjects(verifier);
    }
    {
        VerifyObjectVisitor verifier(this, &failCount, verifyKind);
        moduleSpace_->IterateOverObjects(verifier);
    }
    return failCount;
}

size_t Heap::VerifyOldToNewRSet(VerifyKind verifyKind) const
{
    size_t failCount = 0;
    VerifyObjectVisitor verifier(this, &failCount, verifyKind);
    oldSpace_->IterateOldToNewOverObjects(verifier);
    appSpawnSpace_->IterateOldToNewOverObjects(verifier);
    nonMovableSpace_->IterateOldToNewOverObjects(verifier);
    machineCodeSpace_->IterateOldToNewOverObjects(verifier);
    moduleSpace_->IterateOldToNewOverObjects(verifier);
    return failCount;
}

void Heap::AdjustOldSpaceLimit()
{
    if (oldSpaceLimitAdjusted_) {
        return;
    }
    size_t minGrowingStep = ecmaVm_->GetEcmaParamConfiguration().GetMinGrowingStep();
    size_t oldSpaceAllocLimit = GetOldSpace()->GetInitialCapacity();
    size_t newOldSpaceAllocLimit = std::max(GetOldSpaceSize() + minGrowingStep,
        static_cast<size_t>(oldSpaceAllocLimit * memController_->GetAverageSurvivalRate()));
    if (newOldSpaceAllocLimit <= oldSpaceAllocLimit) {
        GetOldSpace()->SetInitialCapacity(newOldSpaceAllocLimit);
    } else {
        oldSpaceLimitAdjusted_ = true;
    }

    size_t newGlobalSpaceAllocLimit = std::max(GetHeapObjectSize() + minGrowingStep,
        static_cast<size_t>(globalSpaceAllocLimit_ * memController_->GetAverageSurvivalRate()));
    if (newGlobalSpaceAllocLimit < globalSpaceAllocLimit_) {
        globalSpaceAllocLimit_ = newGlobalSpaceAllocLimit;
    }
    OPTIONAL_LOG(ecmaVm_, INFO) << "AdjustOldSpaceLimit oldSpaceAllocLimit_: " << oldSpaceAllocLimit
        << " globalSpaceAllocLimit_: " << globalSpaceAllocLimit_;
}

void BaseHeap::OnAllocateEvent([[maybe_unused]] EcmaVM *ecmaVm, [[maybe_unused]] TaggedObject* address,
                               [[maybe_unused]] size_t size)
{
#if defined(ECMASCRIPT_SUPPORT_HEAPPROFILER)
    if (Runtime::GetInstance()->IsHiProfilerEnabled()) {
        MEMORY_TRACE_ALLOCATE(address, size);
    }
    HeapProfilerInterface *profiler = ecmaVm->GetHeapProfile();
    if (profiler != nullptr) {
        base::BlockHookScope blockScope;
#ifdef ENABLE_HEAP_ALLOCATION_PROFILE
        profiler->UpdateObjectAllocationStatistics(size);
#endif
        if (address != nullptr) {
            profiler->AllocationEvent(address, size);
        }
    }
#endif
}

void Heap::DumpHeapSnapshotBeforeOOM(bool isProcDump, [[maybe_unused]] const std::string &spaceType,
                                     [[maybe_unused]] size_t lastAllocObjSize,
                                     [[maybe_unused]] const std::string &heapType)
{
#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT) && defined(ENABLE_DUMP_IN_FAULTLOG)
    if (!HeapProfilerInterface::TryStartOOMDump()) {
        LOG_ECMA(INFO) << "Heap::DumpHeapSnapshotBeforeOOM, OOM dump already triggered.";
        return;
    }
    AppFreezeFilterCallback appfreezeCallback = Runtime::GetInstance()->GetAppFreezeFilterCallback();
    std::string eventConfig;
    bool shouldDump = (appfreezeCallback == nullptr || appfreezeCallback(getprocpid(), true, eventConfig));
    if (thread_->IsThrowingOOMError()) {
        return;
    }
    GetEcmaGCKeyStats()->SendSysEventBeforeDump("OOMDump", GetHeapLimitSize(), GetLiveObjectSize(), eventConfig,
                                                spaceType, lastAllocObjSize, heapType);
    if (!shouldDump) {
        LOG_ECMA(INFO) << "Heap::DumpHeapSnapshotBeforeOOM, no dump quota.";
        SEND_HISYSEVENT(ARKTS_RUNTIME, ARK_STATS_OOM, STATISTIC, "STATUS", 1, "MESSAGE", "Dump not permitted.",
                        "OOM_TYPE", "LOCAL_OOM");
        return;
    }
#endif
#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT)
#if defined(ENABLE_DUMP_IN_FAULTLOG)
#ifdef PANDA_JS_ETS_HYBRID_MODE
    if (Runtime::GetInstance()->IsHybridVm()) {
        DumpHybridHeapSnapshotBeforeOOM(GetEcmaVM(), DumpReason::DYNAMIC_LOCAL_OOM, isProcDump, spaceType,
                                        heapType);
        hasOOMDump_ = true;
        return;
    }
#endif  // PANDA_JS_ETS_HYBRID_MODE
    if (ecmaVm_->GetHeapProfile() != nullptr) {
        LOG_ECMA(ERROR) << "Heap::DumpHeapSnapshotBeforeOOM, HeapProfile is nullptr";
        return;
    }
    // Filter appfreeze when dump.
    LOG_ECMA(INFO) << " Heap::DumpHeapSnapshotBeforeOOM, trigger oom dump";
    base::BlockHookScope blockScope;
    HeapProfilerInterface *heapProfile = HeapProfilerInterface::GetInstance(ecmaVm_);
    hasOOMDump_ = true;
    // Vm should always allocate young space successfully. Really OOM will occur in the non-young spaces.
    DumpSnapShotOption dumpOption;
    dumpOption.dumpFormat = DumpFormat::BINARY;
    dumpOption.isVmMode = true;
    dumpOption.isPrivate = false;
    dumpOption.captureNumericValue = false;
    dumpOption.isFullGC = false;
    dumpOption.isSimplify = true;
    dumpOption.isSync = false;
    dumpOption.isBeforeFill = false;
    dumpOption.isDumpOOM = true;
    dumpOption.isProcDump = isProcDump;
    dumpOption.spaceType = spaceType;
    dumpOption.heapType = heapType;
    heapProfile->DumpHeapSnapshotForOOM(dumpOption);
    HeapProfilerInterface::Destroy(ecmaVm_);
#endif // ENABLE_DUMP_IN_FAULTLOG
#endif // ECMASCRIPT_SUPPORT_SNAPSHOT
}

void Heap::AdjustSpaceSizeForAppSpawn()
{
    SetHeapMode(HeapMode::SPAWN);
    auto committedSize = appSpawnSpace_->GetCommittedSize();
    appSpawnSpace_->SetInitialCapacity(committedSize);
    appSpawnSpace_->SetMaximumCapacity(committedSize);
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        // fixme: add impl
    } else {
        size_t minSemiSpaceCapacity = config_.GetMinSemiSpaceSize();
        activeSemiSpace_->SetInitialCapacity(minSemiSpaceCapacity);
        oldSpace_->SetInitialCapacity(oldSpace_->GetInitialCapacity() - committedSize);
        oldSpace_->SetMaximumCapacity(oldSpace_->GetMaximumCapacity() - committedSize);
    }
}

void Heap::AddAllocationInspectorToAllSpaces(AllocationInspector *inspector)
{
    ASSERT(inspector != nullptr);
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        slotSpace_->AddAllocationInspector(inspector);
    } else {
        // activeSemiSpace_/inactiveSemiSpace_:
        // only add an inspector to activeSemiSpace_, and while sweeping for gc, inspector need be swept.
        activeSemiSpace_->AddAllocationInspector(inspector);
        // oldSpace_/compressSpace_:
        // only add an inspector to oldSpace_, and while sweeping for gc, inspector need be swept.
        oldSpace_->AddAllocationInspector(inspector);
        nativePointerSpace_->AddAllocationInspector(inspector);
    }
    // readOnlySpace_ need not allocationInspector.
    // appSpawnSpace_ need not allocationInspector.
    nonMovableSpace_->AddAllocationInspector(inspector);
    machineCodeSpace_->AddAllocationInspector(inspector);
    hugeObjectSpace_->AddAllocationInspector(inspector);
    hugeMachineCodeSpace_->AddAllocationInspector(inspector);
    moduleSpace_->AddAllocationInspector(inspector);
}

void Heap::ClearAllocationInspectorFromAllSpaces()
{
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        slotSpace_->ClearAllocationInspector();
    } else {
        activeSemiSpace_->ClearAllocationInspector();
        oldSpace_->ClearAllocationInspector();
        nativePointerSpace_->ClearAllocationInspector();
    }
    nonMovableSpace_->ClearAllocationInspector();
    machineCodeSpace_->ClearAllocationInspector();
    hugeObjectSpace_->ClearAllocationInspector();
    hugeMachineCodeSpace_->ClearAllocationInspector();
    moduleSpace_->ClearAllocationInspector();
}

void Heap::RecomputeLimits()
{
    // fixme: support cms
    if constexpr (G_USE_CMS_GC) {
        return;
    }
    double gcSpeed = memController_->CalculateMarkCompactSpeedPerMS();
    double mutatorSpeed = memController_->GetCurrentOldSpaceAllocationThroughputPerMS();
    size_t oldSpaceSize = GetOldSpaceSize() + hugeObjectSpace_->GetHeapObjectSize() +
        hugeMachineCodeSpace_->GetHeapObjectSize();
    size_t newSpaceCapacity = activeSemiSpace_->GetInitialCapacity();

    double growingFactor = memController_->CalculateGrowingFactor(gcSpeed, mutatorSpeed);
    size_t maxOldSpaceCapacity = oldSpace_->GetMaximumCapacity() - newSpaceCapacity;
    size_t newOldSpaceLimit = memController_->CalculateAllocLimit(oldSpaceSize, MIN_OLD_SPACE_LIMIT,
        maxOldSpaceCapacity, newSpaceCapacity, growingFactor);
    size_t maxGlobalSize = config_.GetMaxHeapSize() - newSpaceCapacity;
    size_t newGlobalSpaceLimit = memController_->CalculateAllocLimit(GetHeapObjectSize(), MIN_HEAP_SIZE,
                                                                     maxGlobalSize, newSpaceCapacity, growingFactor);
    globalSpaceAllocLimit_ = newGlobalSpaceLimit;
    oldSpace_->SetInitialCapacity(newOldSpaceLimit);
    globalSpaceNativeLimit_ = memController_->CalculateAllocLimit(GetGlobalNativeSize(), MIN_HEAP_SIZE,
                                                                  MAX_GLOBAL_NATIVE_LIMIT, newSpaceCapacity,
                                                                  growingFactor);
    globalSpaceNativeLimit_ = std::max(globalSpaceNativeLimit_, GetGlobalNativeSize()
                                        + config_.GetMinNativeLimitGrowingStep());
    OPTIONAL_LOG(ecmaVm_, INFO) << "RecomputeLimits oldSpaceAllocLimit_: " << newOldSpaceLimit
        << " globalSpaceAllocLimit_: " << globalSpaceAllocLimit_
        << " globalSpaceNativeLimit_:" << globalSpaceNativeLimit_;
    if ((GetOldSpaceSize() * 1.0 / SHRINK_OBJECT_SURVIVAL_RATE) < GetOldSpaceCommittedSize() &&
        (GetOldSpaceCommittedSize() / 2) > newOldSpaceLimit) { // 2: means half
        OPTIONAL_LOG(ecmaVm_, INFO) << " Old space heap object size is too much lower than committed size"
                                    << " heapObjectSize: "<< GetOldSpaceSize()
                                    << " Committed Size: " << GetOldSpaceCommittedSize();
        SetFullMarkRequestedState(true);
    }
}

bool Heap::CheckAndTriggerOldGC(size_t size)
{
    // fixme: just a proto impl
    if constexpr (G_USE_CMS_GC) {
        return false;
    }
    bool isFullMarking = IsConcurrentFullMark() && GetJSThread()->IsMarking();
    bool isNativeSizeLargeTrigger = isFullMarking ? false : GlobalNativeSizeLargerThanLimit();
    if (isFullMarking && oldSpace_->GetOvershootSize() == 0) {
        oldSpace_->SetOvershootSize(config_.GetOldSpaceStepOvershootSize());
    }
    if ((isNativeSizeLargeTrigger || OldSpaceExceedLimit() || OldSpaceExceedCapacity(size) ||
        GetHeapObjectSize() > globalSpaceAllocLimit_ + oldSpace_->GetOvershootSize()) &&
        !NeedStopCollection()) {
        if (isFullMarking && oldSpace_->GetOvershootSize() < config_.GetOldSpaceMaxOvershootSize()) {
            oldSpace_->IncreaseOvershootSize(config_.GetOldSpaceStepOvershootSize());
            return false;
        }
#if ENABLE_V70_OPTIMIZATION
        if (IsProcessingLocalToSharedRSet() && oldSpace_->GetOvershootSize() < config_.GetOldSpaceMaxOvershootSize()) {
            oldSpace_->IncreaseOvershootSize(config_.GetOldSpaceStepOvershootSize());
            return false;
        }
#endif
        CollectGarbage(TriggerGCType::OLD_GC, GCReason::ALLOCATION_LIMIT);
        if (!oldGCRequested_) {
            return true;
        }
    }
    return false;
}

bool Heap::CheckAndTriggerHintGC(MemoryReduceDegree degree, GCReason reason)
{
    if (InSensitiveStatus()) {
        return false;
    }
    if (g_isEnableCMCGC) {
        common::MemoryReduceDegree cmcDegree = common::MemoryReduceDegree::LOW;
        if (degree == MemoryReduceDegree::HIGH) {
            cmcDegree = common::MemoryReduceDegree::HIGH;
        }
        return common::BaseRuntime::CheckAndTriggerHintGC(cmcDegree);
    }
    LOG_GC(INFO) << "HintGC degree:"<< static_cast<int>(degree) << " reason:" << GCStats::GCReasonToString(reason);
    switch (degree) {
        case MemoryReduceDegree::LOW: {
            if (idleGCTrigger_->HintGCInLowDegree<Heap>(this)) {
                if (CheckCanTriggerConcurrentMarking()) {
                    markType_ = MarkType::MARK_FULL;
                    TriggerConcurrentMarking(MarkReason::HINT_GC);
                    LOG_GC(INFO) << " MemoryReduceDegree::LOW TriggerConcurrentMark.";
                    return true;
                }
            }
            if (idleGCTrigger_->HintGCInLowDegree<SharedHeap>(sHeap_)) {
                if (sHeap_->CheckCanTriggerConcurrentMarking(thread_)) {
                    LOG_GC(INFO) << " MemoryReduceDegree::LOW TriggerSharedConcurrentMark.";
                    sHeap_->TriggerConcurrentMarking<TriggerGCType::SHARED_GC, MarkReason::HINT_GC>(thread_);
                    return true;
                }
            }
            break;
        }
        case MemoryReduceDegree::MIDDLE: {
            if (idleGCTrigger_->HintGCInMiddleDegree<Heap>(this)) {
                CollectGarbage(TriggerGCType::FULL_GC, reason);
                return true;
            }
            if (idleGCTrigger_->HintGCInMiddleDegree<SharedHeap>(sHeap_)) {
                sHeap_->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::HINT_GC>(thread_);
                return true;
            }
            break;
        }
        case MemoryReduceDegree::HIGH: {
            bool result = false;
            if (idleGCTrigger_->HintGCInHighDegree<Heap>(this)) {
                CollectGarbage(TriggerGCType::FULL_GC, reason);
                result = true;
            }
            if (idleGCTrigger_->HintGCInHighDegree<SharedHeap>(sHeap_)) {
                sHeap_->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::HINT_GC>(thread_);
                result = true;
            }
            return result;
        }
        default: // LCOV_EXCL_BR_LINE
            LOG_GC(INFO) << "HintGC invalid degree value: " << static_cast<int>(degree);
            break;
    }
    return false;
}

void Heap::CheckAndTriggerHintLocalCC(UrgencyLevel level)
{
    bool shouldTrigger = false;
    size_t heapAliveSizeAfterGC = GetHeapAliveSizeAfterGC();
    size_t currentObjectSize = GetHeapObjectSize();
    LOG_GC(INFO) << "HintGC: heap alive size after last gc: " << heapAliveSizeAfterGC
        << ", current obj size: " << currentObjectSize << ", urgency level: " << static_cast<int>(level);
    size_t expectHeapSize = 0;

    switch (level) {
        case UrgencyLevel::LOW: {
            expectHeapSize = std::max(static_cast<size_t>(heapAliveSizeAfterGC * LOW_LEVEL_MIN_INC_RATIO),
                heapAliveSizeAfterGC + LOW_LEVEL_MIN_INC_STEP);
            break;
        }
        case UrgencyLevel::MEDIUM: {
            expectHeapSize = heapAliveSizeAfterGC + LOW_LEVEL_MIN_INC_STEP;
            break;
        }
        case UrgencyLevel::HIGH: {
            expectHeapSize = heapAliveSizeAfterGC + HIGH_LEVEL_MIN_INC_STEP;
            break;
        }
        default: // LCOV_EXCL_BR_LINE
            LOG_GC(FATAL) << "HintGC invalid urgency level value: " << static_cast<int>(level);
            break;
    }
    shouldTrigger = currentObjectSize >= expectHeapSize;
    if (shouldTrigger) {
        DFXJSNApi::TriggerLocalCCWithVm(GetEcmaVM());
    }
}

bool Heap::CheckOngoingConcurrentMarkingImpl(ThreadType threadType, int threadIndex,
                                             [[maybe_unused]] const char* traceName)
{
    if (!concurrentMarker_->IsEnabled() || !concurrentMarker_->IsTriggeredConcurrentMark() ||
        thread_->IsReadyToConcurrentMark()) {
        return false;
    }
    TRACE_GC(GCStats::Scope::ScopeId::WaitConcurrentMarkFinished, GetEcmaVM()->GetEcmaGCStats());
    if (thread_->IsMarking()) {
        ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, traceName, "");
        if (threadType == ThreadType::JS_THREAD) {
            MEM_ALLOCATE_AND_GC_TRACE(ecmaVm_, WaitConcurrentMarkingFinished);
            GetNonMovableMarker()->ProcessMarkStack(threadIndex);
            WaitConcurrentMarkingFinished();
        } else if (threadType == ThreadType::DAEMON_THREAD) {
            CHECK_DAEMON_THREAD();
            GetNonMovableMarker()->ProcessMarkStack(threadIndex);
            WaitConcurrentMarkingFinished();
        }
    }
    WaitRunningMarkTaskFinished();
    memController_->RecordAfterConcurrentMark(markType_, concurrentMarker_);
    return true;
}

bool Heap::CheckCanTriggerConcurrentMarking()
{
    return concurrentMarker_->IsEnabled() && thread_->IsReadyToConcurrentMark() && !thread_->IsConcurrentYoungGC();
}

namespace {
// An active STW-only frame cannot be fixed by switching entry tables.
// With parallel Young GC the interpreter uses dynamic barriers from VM
// startup, including builtin callbacks. Keep the empty-stack rule otherwise.
bool CanStartLocalCCWithStack(JSThread *thread)
{
    auto vm = thread->GetEcmaVM();
    return thread->GetLastLeaveFrame() == nullptr ||
        (ENABLE_CONCURRENT_COPY && !g_isEnableCMCGC && !G_USE_CMS_GC && vm->GetJSOptions().EnableParallelGC() &&
         !thread->HasSwitchedToStwStub() && !vm->IsEnableFastJit() && !vm->IsEnableBaselineJit());
}

bool TryAutomaticLocalCC(Heap *heap, MarkReason reason)
{
    JSThread *thread = heap->GetJSThread();
    if (!ENABLE_AUTO_LOCALCC || G_USE_CMS_GC || g_isEnableCMCGC || !thread->IsMainThreadFast() ||
        !heap->IsParallelGCEnabled() || thread->IsGlobalConcurrentMarking() ||
        thread->IsCrossThreadExecutionEnable() || heap->GetOnSerializeEvent()) {
        return false;
    }
    return heap->TryTriggerCCMarking(reason);
}
}  // namespace

bool Heap::TryTriggerConcurrentMarking(MarkReason markReason)
{
    if (g_isEnableCMCGC) {
        return false;
    }
#if ENABLE_CONCURRENT_COPY
    if (concurrentMarker_->IsEnabled() && thread_->IsConcurrentYoungGC()) {
        RequestPendingYoungMark(markReason);
        return true;
    }
#endif
    // When concurrent marking is enabled, concurrent marking will be attempted to trigger.
    // When the size of old space or global space reaches the limit, isFullMarkNeeded will be set to true.
    // If the predicted duration of current full mark may not result in the new and old spaces reaching their limit,
    // full mark will be triggered.
    // In the same way, if the size of the new space reaches the capacity, and the predicted duration of current
    // young mark may not result in the new space reaching its limit, young mark can be triggered.
    // If it spends much time in full mark, the compress full GC will be requested when the spaces reach the limit.
    // If the global space is larger than half max heap size, we will turn to use full mark and trigger partial GC.
    if (!CheckCanTriggerConcurrentMarking()) {
        return false;
    }
    if (InSensitiveStatus() && !ObjectExceedHighSensitiveThresholdForCM()) {
        return false;
    }
    if (IsJustFinishStartup() && !ObjectExceedJustFinishStartupThresholdForCM()) {
        return false;
    }
    if (fullMarkRequested_) {
        if (markReason == MarkReason::SHARED_LIMIT && !shouldThrowOOMError_ &&
            TryAutomaticLocalCC(this, markReason)) {
            return true;
        }
        markType_ = MarkType::MARK_FULL;
        OPTIONAL_LOG(ecmaVm_, INFO) << " fullMarkRequested, trigger full mark.";
        TriggerConcurrentMarking(markReason);
        return true;
    }

    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        double slotSpaceAllocSpeed = memController_->GetSlotAndHugeSpaceAllocationThroughputPerMS();
        double fullSpaceConcurrentMarkSpeed = memController_->GetFullSpaceConcurrentMarkSpeedPerMS();
        size_t slotSpaceHeapObjectSize = slotSpace_->GetHeapObjectSize() + hugeObjectSpace_->GetHeapObjectSize() +
            hugeMachineCodeSpace_->GetHeapObjectSize();
        size_t globalHeapObjectSize = GetHeapObjectSize();
        size_t slotSpaceAllocLimit = slotSpace_->GetInitialCapacity();
        if (slotSpaceAllocSpeed == 0 || fullSpaceConcurrentMarkSpeed == 0) {
            if (slotSpace_->GetCommittedSize() >= config_.GetSlotSpaceTriggerConcurrentMark()) {
                markType_ = MarkType::MARK_FULL;
                TriggerConcurrentMarking(markReason);
                OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger the first full mark" << fullGCRequested_;
                return true;
            }
        } else {
            if (slotSpaceHeapObjectSize >= slotSpaceAllocLimit || globalHeapObjectSize >= globalSpaceAllocLimit_ ||
                GlobalNativeSizeLargerThanLimit()) {
                markType_ = MarkType::MARK_FULL;
                OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger the first full mark";
                TriggerConcurrentMarking(markReason);
                return true;
            }
            double slotSpaceUsableSize = slotSpaceAllocLimit - slotSpaceHeapObjectSize;
            double slotSpaceAllocToLimitDuration = slotSpaceUsableSize / slotSpaceAllocSpeed;
            double fullSpaceMarkDuration = globalHeapObjectSize / fullSpaceConcurrentMarkSpeed;
            // slotSpaceRemainSize means the predicted size which can be allocated after the full concurrent mark.
            double slotSpaceRemainSize = (slotSpaceAllocToLimitDuration - fullSpaceMarkDuration) * slotSpaceAllocSpeed;
            if (slotSpaceRemainSize < DEFAULT_REGION_SIZE) {
                markType_ = MarkType::MARK_FULL;
                TriggerConcurrentMarking(markReason);
                OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger full mark";
                return true;
            }

            if constexpr (G_USE_STICKY_CMS_GC) {
                if (slotSpace_->GetAllocateAfterLastGC() >= std::max(double(config_.GetMinSlotSpaceSize()),
                                                                     slotSpaceHeapObjectSize * 0.1)) { // 0.1: factor
                    markType_ = MarkType::MARK_YOUNG;
                    TriggerConcurrentMarking(markReason);
                    OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger young mark";
                    return true;
                }
            }
        }
        return false;
    }

    double oldSpaceMarkDuration = 0;
    double oldSpaceAllocToLimitDuration = 0;
    double oldSpaceAllocSpeed = memController_->GetOldSpaceAllocationThroughputPerMS();
    double oldSpaceConcurrentMarkSpeed = memController_->GetFullSpaceConcurrentMarkSpeedPerMS();
    size_t oldSpaceHeapObjectSize = GetOldSpaceSize() + hugeObjectSpace_->GetHeapObjectSize() +
        hugeMachineCodeSpace_->GetHeapObjectSize();
    size_t globalHeapObjectSize = GetHeapObjectSize();
    size_t oldSpaceAllocLimit = oldSpace_->GetInitialCapacity();
    if (oldSpaceConcurrentMarkSpeed == 0 || oldSpaceAllocSpeed == 0) {
        if (oldSpaceHeapObjectSize >= oldSpaceAllocLimit || globalHeapObjectSize >= globalSpaceAllocLimit_ ||
            GlobalNativeSizeLargerThanLimit()) {
            if (!shouldThrowOOMError_ && TryAutomaticLocalCC(this, markReason)) {
                return true;
            }
            markType_ = MarkType::MARK_FULL;
            OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger the first full mark";
            TriggerConcurrentMarking(markReason);
            return true;
        }
    } else {
        if (oldSpaceHeapObjectSize >= oldSpaceAllocLimit || globalHeapObjectSize >= globalSpaceAllocLimit_ ||
            GlobalNativeSizeLargerThanLimit()) {
            if (!shouldThrowOOMError_ && TryAutomaticLocalCC(this, markReason)) {
                return true;
            }
            markType_ = MarkType::MARK_FULL;
            TriggerConcurrentMarking(markReason);
            OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger full mark";
            return true;
        }
        oldSpaceAllocToLimitDuration = (oldSpaceAllocLimit - oldSpaceHeapObjectSize) / oldSpaceAllocSpeed;
        oldSpaceMarkDuration = GetHeapObjectSize() / oldSpaceConcurrentMarkSpeed;
        // oldSpaceRemainSize means the predicted size which can be allocated after the full concurrent mark.
        double oldSpaceRemainSize = (oldSpaceAllocToLimitDuration - oldSpaceMarkDuration) * oldSpaceAllocSpeed;
        if (oldSpaceRemainSize > 0 && oldSpaceRemainSize < DEFAULT_REGION_SIZE) {
            if (!shouldThrowOOMError_ && TryAutomaticLocalCC(this, markReason)) {
                return true;
            }
            markType_ = MarkType::MARK_FULL;
            TriggerConcurrentMarking(markReason);
            OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger full mark";
            return true;
        }
    }

#if ENABLE_CONCURRENT_COPY
    constexpr double ALLOCATION_SPEED_SAFETY_FACTOR = 1.25;
    constexpr size_t YOUNG_HEADROOM_REGION_COUNT = 2;
    double newSpaceAllocSpeed = std::max(memController_->GetNewSpaceAllocationThroughputPerMS(),
                                         memController_->GetConcurrentYoungAllocationThroughputPerMS()) *
                                ALLOCATION_SPEED_SAFETY_FACTOR;
#else
    double newSpaceAllocSpeed = memController_->GetNewSpaceAllocationThroughputPerMS();
#endif
    double newSpaceConcurrentMarkSpeed = memController_->GetNewSpaceConcurrentMarkSpeedPerMS();
    if (newSpaceConcurrentMarkSpeed == 0 || newSpaceAllocSpeed == 0) {
        if (activeSemiSpace_->GetCommittedSize() >= config_.GetSemiSpaceTriggerConcurrentMark()) {
            markType_ = MarkType::MARK_YOUNG;
            TriggerConcurrentMarking(markReason);
            OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger the first semi mark" << fullGCRequested_;
            return true;
        }
        return false;
    }
#if ENABLE_CONCURRENT_COPY
    // Startup and sensitive-scene policies grant additional allocation room.
    // Ignoring it starts a new mark at the small base capacity even though the
    // mutator is allowed to keep allocating. Keep the concurrent copy budget
    // bounded by the configured maximum, including this temporary headroom.
    size_t semiSpaceCapacity =
        std::min(activeSemiSpace_->GetInitialCapacity(), activeSemiSpace_->GetMaximumCapacity());
    semiSpaceCapacity += std::min(activeSemiSpace_->GetOvershootSize(),
                                  activeSemiSpace_->GetMaximumCapacity() - semiSpaceCapacity);
#else
    size_t semiSpaceCapacity = activeSemiSpace_->GetInitialCapacity() + activeSemiSpace_->GetOvershootSize();
#endif
    size_t semiSpaceCommittedSize = activeSemiSpace_->GetCommittedSize();
    bool triggerMark = semiSpaceCapacity <= semiSpaceCommittedSize;
    if (!triggerMark) {
#if ENABLE_CONCURRENT_COPY
        double youngObjectSize = static_cast<double>(activeSemiSpace_->GetSurvivalObjectSize() +
            activeSemiSpace_->GetAllocatedSizeSinceGC(activeSemiSpace_->GetTop()));
        double markDuration = youngObjectSize / newSpaceConcurrentMarkSpeed;
        double margin = static_cast<double>(YOUNG_HEADROOM_REGION_COUNT * DEFAULT_REGION_SIZE);
        double markHeadroom = newSpaceAllocSpeed * markDuration + margin;
        double freeCapacity = static_cast<double>(semiSpaceCapacity - semiSpaceCommittedSize);

        double survivalRate = memController_->GetPredictedSurvivalRate();
        survivalRate = survivalRate > 0 ? survivalRate : 0.5;
        double predictedSourceSize = youngObjectSize + newSpaceAllocSpeed * markDuration;
        double evacuationDuration =
            memController_->GetPredictedConcurrentYoungDuration(static_cast<size_t>(predictedSourceSize));
        double cycleNeed = predictedSourceSize * survivalRate +
                           newSpaceAllocSpeed * (evacuationDuration + markDuration) + margin;
        triggerMark = freeCapacity <= markHeadroom || cycleNeed >= static_cast<double>(semiSpaceCapacity);
#else
        double newSpaceAllocToLimitDuration = (semiSpaceCapacity - semiSpaceCommittedSize) / newSpaceAllocSpeed;
        double newSpaceMarkDuration = activeSemiSpace_->GetHeapObjectSize() / newSpaceConcurrentMarkSpeed;
        // newSpaceRemainSize means the predicted size which can be allocated after the semi concurrent mark.
        double newSpaceRemainSize = (newSpaceAllocToLimitDuration - newSpaceMarkDuration) * newSpaceAllocSpeed;
        triggerMark = newSpaceRemainSize < DEFAULT_REGION_SIZE;
#endif
    }

    if (triggerMark) {
        markType_ = MarkType::MARK_YOUNG;
        TriggerConcurrentMarking(markReason);
        OPTIONAL_LOG(ecmaVm_, INFO) << "Trigger semi mark";
        return true;
    }
    return false;
}

bool Heap::TryTriggerCCMarking(MarkReason markReason)
{
    if (!LocalCCEnabled() || !CanStartLocalCCWithStack(thread_)) {
        return false;
    }
    if (CheckCanTriggerConcurrentMarking() && !thread_->IsConcurrentCopying() &&
        !fullGCRequested_ && ConcurrentMarker::TryIncreaseTaskCounts()) {
        GetEcmaGCStats()->SetMarkReason(markReason);
        SetMarkType(MarkType::MARK_FOR_CC);
        thread_->HoldReadBarrier(ReadBarrierOwner::LOCAL_CC);
        ASSERT(CanStartLocalCCWithStack(thread_));
        GetConcurrentMarker()->Mark();
        return true;
    }
    return false;
}

bool Heap::TryReserveLocalCCTrigger()
{
    if (localCCTriggerCount_ > 0) {
        return false;
    }
    localCCTriggerCount_ = 1;
    return true;
}

void Heap::ReleaseLocalCCTrigger()
{
    localCCTriggerCount_ = 0;
}

void Heap::TryTriggerFullMarkOrGCByNativeSize()
{
    // In high sensitive scene and native size larger than limit, trigger old gc directly
    if (InSensitiveStatus() && GlobalNativeSizeLargerToTriggerGC()) {
        CollectGarbage(TriggerGCType::OLD_GC, GCReason::NATIVE_LIMIT);
    } else if (GlobalNativeSizeLargerThanLimit()) {
        if (concurrentMarker_->IsEnabled()) {
            SetFullMarkRequestedState(true);
            TryTriggerConcurrentMarking(MarkReason::NATIVE_LIMIT);
        } else {
            CheckAndTriggerOldGC();
        }
    }
}

bool Heap::TryTriggerFullMarkBySharedLimit()
{
    bool keepFullMarkRequest = false;
    if (concurrentMarker_->IsEnabled()) {
        if (!CheckCanTriggerConcurrentMarking()) {
            return keepFullMarkRequest;
        }
        WaitAndHandleCCFinished(false);
        if (!shouldThrowOOMError_ && TryAutomaticLocalCC(this, MarkReason::SHARED_LIMIT)) {
            return false;
        }
        markType_ = MarkType::MARK_FULL;
        if (ConcurrentMarker::TryIncreaseTaskCounts()) {
            GetEcmaGCStats()->SetMarkReason(MarkReason::SHARED_LIMIT);
            concurrentMarker_->Mark();
        } else {
            // need retry full mark request again.
            keepFullMarkRequest = true;
        }
    }
    return keepFullMarkRequest;
}

void Heap::CheckAndTriggerTaskFinishedGC()
{
    if (g_isEnableCMCGC) {
        return;
    }
    size_t objectSizeOfTaskBegin = GetRecordObjectSize();
    size_t objectSizeOfTaskFinished = GetHeapObjectSize();
    size_t nativeSizeOfTaskBegin = GetRecordNativeSize();
    size_t nativeSizeOfTaskFinished = GetGlobalNativeSize();
    // GC would be triggered when heap size increase more than Max(20M, 10%*SizeOfTaskBegin)
    bool objectSizeFlag = objectSizeOfTaskFinished > objectSizeOfTaskBegin &&
        objectSizeOfTaskFinished - objectSizeOfTaskBegin > std::max(TRIGGER_OLDGC_OBJECT_SIZE_LIMIT,
            TRIGGER_OLDGC_OBJECT_LIMIT_RATE * objectSizeOfTaskBegin);
    bool nativeSizeFlag = nativeSizeOfTaskFinished > nativeSizeOfTaskBegin &&
        nativeSizeOfTaskFinished - nativeSizeOfTaskBegin > std::max(TRIGGER_OLDGC_NATIVE_SIZE_LIMIT,
            TRIGGER_OLDGC_NATIVE_LIMIT_RATE * nativeSizeOfTaskBegin);
    if (objectSizeFlag || nativeSizeFlag) {
        CollectGarbage(TriggerGCType::OLD_GC, GCReason::TRIGGER_BY_TASKPOOL);
        RecordOrResetObjectSize(0);
        RecordOrResetNativeSize(0);
    }
}

bool Heap::IsMarking() const
{
    return thread_->IsMarking();
}

void Heap::TryTriggerFullMarkBySharedSize(size_t size)
{
    newAllocatedSharedObjectSize_ += size;
    if (newAllocatedSharedObjectSize_ >= NEW_ALLOCATED_SHARED_OBJECT_SIZE_LIMIT) {
        if (thread_->IsMarkFinished() && GetConcurrentMarker()->IsTriggeredConcurrentMark() &&
            !GetOnSerializeEvent() && InSensitiveStatus()) {
            GetConcurrentMarker()->HandleMarkingFinished(GCReason::SHARED_LIMIT);
            newAllocatedSharedObjectSize_ = 0;
        } else if (concurrentMarker_->IsEnabled()) {
            SetFullMarkRequestedState(true);
            TryTriggerConcurrentMarking(MarkReason::SHARED_LIMIT);
            newAllocatedSharedObjectSize_ = 0;
        }
    }
}

bool Heap::IsReadyToConcurrentMark() const
{
    return thread_->IsReadyToConcurrentMark();
}

void Heap::IncreaseNativeBindingSize(JSNativePointer *object)
{
    size_t size = object->GetBindingSize();
    IncreaseNativeBindingSize(size);
}

void Heap::IncreaseNativeBindingSize(size_t size)
{
    if (size == 0) {
        return;
    }
    nativeBindingSize_.fetch_add(size, std::memory_order_relaxed);
}

void Heap::DecreaseNativeBindingSize(size_t size)
{
    [[maybe_unused]] size_t oldValue = nativeBindingSize_.fetch_sub(size, std::memory_order_relaxed);
    ASSERT(size <= oldValue);
}

void Heap::PrepareRecordRegionsForReclaim()
{
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        slotSpace_->SetRecordRegion();
    } else {
        activeSemiSpace_->SetRecordRegion();
        oldSpace_->SetRecordRegion();
        // ReclaimRegions clears bits only up to recordRegion_: stale dangles, null never clears.
        moduleSpace_->SetRecordRegion();
        nativePointerSpace_->SetRecordRegion();
    }
    snapshotSpace_->SetRecordRegion();
    nonMovableSpace_->SetRecordRegion();
    hugeObjectSpace_->SetRecordRegion();
    machineCodeSpace_->SetRecordRegion();
    hugeMachineCodeSpace_->SetRecordRegion();
}

void Heap::PrepareRecordNonmovableRegions()
{
    snapshotSpace_->SetRecordRegion();
    appSpawnSpace_->SetRecordRegion();
    nonMovableSpace_->SetRecordRegion();
    hugeObjectSpace_->SetRecordRegion();
    machineCodeSpace_->SetRecordRegion();
    hugeMachineCodeSpace_->SetRecordRegion();
    moduleSpace_->SetRecordRegion();
}

void Heap::TriggerConcurrentMarking(MarkReason markReason)
{
#if ENABLE_CONCURRENT_COPY
    if (concurrentMarker_->IsEnabled() && thread_->IsConcurrentYoungGC()) {
        RequestPendingYoungMark(markReason);
        return;
    }
#endif
    if (concurrentMarker_->IsEnabled() && !fullGCRequested_ && ConcurrentMarker::TryIncreaseTaskCounts()) {
        WaitAndHandleCCFinished(false);
        GetEcmaGCStats()->SetMarkReason(markReason);
        concurrentMarker_->Mark();
    }
}

#if ENABLE_CONCURRENT_COPY
void Heap::RequestPendingYoungMark(MarkReason markReason)
{
    pendingYoungMarkReason_ = markReason;
    pendingYoungMark_ = true;
}

bool Heap::TryTriggerPendingYoungMark()
{
    if (!pendingYoungMark_) {
        return false;
    }
    MarkReason markReason = pendingYoungMarkReason_;
    pendingYoungMark_ = false;
    if (!CheckCanTriggerConcurrentMarking()) {
        return false;
    }
    return TryTriggerConcurrentMarking(markReason);
}
#endif

void Heap::WaitAllTasksFinished()
{
    WaitAndHandleCCFinished(false);
    WaitAllMarkTaskFinished();
    sweeper_->EnsureAllTaskFinished();
    WaitClearTaskFinished();
    if (concurrentMarker_->IsEnabled() && thread_->IsMarking() && concurrentMarker_->IsTriggeredConcurrentMark()) {
        concurrentMarker_->WaitMarkingFinished();
    }
}

void Heap::WaitConcurrentMarkingFinished()
{
    concurrentMarker_->WaitMarkingFinished();
}

void Heap::WaitCCFinished() const
{
#if ENABLE_CONCURRENT_COPY
    if (thread_->IsConcurrentYoungGC()) {
        concurrentYoungGC_->WaitFinished();
        return;
    }
#endif
    if (thread_->IsConcurrentCopying()) {
        ccGC_->WaitFinished();
    }
}

void Heap::WaitAndHandleCCFinished(bool cleanCallback)
{
#if ENABLE_CONCURRENT_COPY
    if (thread_->IsConcurrentYoungGC()) {
        pendingYoungMark_ = false;
        concurrentYoungGC_->HandleUpdateFinished();
        return;
    }
#endif
    if (thread_->IsConcurrentCopying()) {
        GCPauseScope pause(thread_, TriggerGCType::LOCAL_CC, GCPauseScope::Phase::FINAL);
        ccGC_->WaitFinished();
        ccGC_->HandleUpdateFinished(cleanCallback);
    }
}

void Heap::TryPostParallelGCTask(ParallelGCTaskPhase gcTask)
{
    auto [succ, currentEpoch] = markTaskMonitor_->TryPostTask();
    if (succ) {
        common::Taskpool::GetCurrentTaskpool()->PostTask(
            std::make_unique<ParallelGCTask>(GetJSThread()->GetThreadId(), this, gcTask,
            markTaskMonitor_, currentEpoch));
    }
}

void Heap::PostParallelGCTask(ParallelGCTaskPhase gcTask)
{
    uint32_t currentEpoch = markTaskMonitor_->ForcePostTask();
    common::Taskpool::GetCurrentTaskpool()->PostTask(
        std::make_unique<ParallelGCTask>(GetJSThread()->GetThreadId(), this, gcTask,
        markTaskMonitor_, currentEpoch));
}

void Heap::ChangeGCParams(bool inBackground)
{
    const double doubleOne = 1.0;
#if ENABLE_HUGE_PAGE_MEM
    if (inBackground) {
        MemMapAllocator::GetInstance()->NotifyApplicationBackground();
    } else {
        MemMapAllocator::GetInstance()->NotifyApplicationForeground();
    }
#endif
    if (g_isEnableCMCGC) {
        common::BaseRuntime::ChangeGCParams(inBackground);
        return;
    }
    if (inBackground) {
        LOG_GC(INFO) << "app is inBackground";
        if (GetHeapObjectSize() - heapAliveSizeAfterGC_ > BACKGROUND_GROW_LIMIT &&
            GetCommittedSize() >= MIN_BACKGROUNG_GC_LIMIT &&
            doubleOne * GetHeapObjectSize() / GetCommittedSize() <= MIN_OBJECT_SURVIVAL_RATE) {
            CollectGarbage(TriggerGCType::FULL_GC, GCReason::SWITCH_BACKGROUND);
        }
        if (GetMemGrowingType() != MemGrowingType::PRESSURE) {
            SetMemGrowingType(MemGrowingType::CONSERVATIVE);
            LOG_GC(DEBUG) << "Heap Growing Type CONSERVATIVE";
        }
        common::Taskpool::GetCurrentTaskpool()->SetThreadPriority(common::PriorityMode::BACKGROUND);
    } else {
        LOG_GC(INFO) << "app is not inBackground";
        if (GetMemGrowingType() != MemGrowingType::PRESSURE) {
            SetMemGrowingType(MemGrowingType::HIGH_THROUGHPUT);
            LOG_GC(DEBUG) << "Heap Growing Type HIGH_THROUGHPUT";
        }
        concurrentMarker_->EnableConcurrentMarking(EnableConcurrentMarkType::ENABLE);
        sweeper_->EnableConcurrentSweep(EnableConcurrentSweepType::ENABLE);
        UpdateMaxMarkTaskCount(std::min<size_t>(ecmaVm_->GetJSOptions().GetGcThreadNum(),
            common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum() - 1));
        maxEvacuateTaskCount_ = common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum();
        common::Taskpool::GetCurrentTaskpool()->SetThreadPriority(common::PriorityMode::FOREGROUND);
    }
#if ENABLE_HUGE_PAGE_MEM
    MemMapAllocator::GetInstance()->DumpGlobalMemUsageSummaryDfx();
#endif
}

GCStats *Heap::GetEcmaGCStats()
{
    return ecmaVm_->GetEcmaGCStats();
}

GCKeyStats *Heap::GetEcmaGCKeyStats()
{
    return ecmaVm_->GetEcmaGCKeyStats();
}

JSObjectResizingStrategy *Heap::GetJSObjectResizingStrategy()
{
    return ecmaVm_->GetJSObjectResizingStrategy();
}

void Heap::NotifyMemoryPressure(bool inHighMemoryPressure)
{
    if (inHighMemoryPressure) {
        LOG_GC(INFO) << "app is inHighMemoryPressure";
        SetMemGrowingType(MemGrowingType::PRESSURE);
    } else {
        LOG_GC(INFO) << "app is not inHighMemoryPressure";
        SetMemGrowingType(MemGrowingType::CONSERVATIVE);
    }
}

void Heap::NotifyFinishColdStart(bool isMainThread)
{
    if (!FinishStartupEvent()) {
        LOG_GC(WARN) << "SmartGC: app cold start last status is not ON_STARTUP, just return";
        return;
    }
    ASSERT(!OnStartupEvent());
    LOG_GC(INFO) << "SmartGC: app cold start just finished";

    if (isMainThread && ObjectExceedJustFinishStartupThresholdForCM()) {
        TryTriggerConcurrentMarking(MarkReason::OTHER);
    }

    auto startIdleMonitor = JSNApi::GetStartIdleMonitorCallback();
    if (startIdleMonitor != nullptr) {
        startIdleMonitor();
    }

    if (startupDurationInMs_ == 0) {
        startupDurationInMs_ = DEFAULT_STARTUP_DURATION_MS;
    }

    // restrain GC from 2s to 8s
    uint64_t delayTimeInMs = FINISH_STARTUP_TIMEPOINT_MS - startupDurationInMs_;
    common::Taskpool::GetCurrentTaskpool()->PostDelayedTask(
        std::make_unique<FinishGCRestrainTask>(GetJSThread()->GetThreadId(), this),
        delayTimeInMs);
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK,
        "SmartGC: app startup just finished, FinishGCRestrainTask create", "");
}

void Heap::NotifyFinishColdStartSoon()
{
    if (!OnStartupEvent()) {
        return;
    }

    // post 2s task
    startupDurationInMs_ = DEFAULT_STARTUP_DURATION_MS;
#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT) && defined(PANDA_TARGET_OHOS) && defined(ENABLE_HISYSEVENT)
    startupDurationInMs_ = OHOS::system::GetUintParameter<uint64_t>("const.ark.startup_duration",
                                                                    DEFAULT_STARTUP_DURATION_MS);
    startupDurationInMs_ = std::max(startupDurationInMs_, static_cast<uint64_t>(MIN_CONFIGURABLE_STARTUP_DURATION_MS));
    startupDurationInMs_ = std::min(startupDurationInMs_, static_cast<uint64_t>(MAX_CONFIGURABLE_STARTUP_DURATION_MS));
#endif
    common::Taskpool::GetCurrentTaskpool()->PostDelayedTask(
        std::make_unique<FinishColdStartTask>(GetJSThread()->GetThreadId(), this),
        startupDurationInMs_);
}

void Heap::NotifyWarmStartup()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SmartGC: warm startup GC restrain start", "");
    // warm startup use the same GC restrain policy as cold startup
    LOG_GC(INFO) << "SmartGC: warm startup use the same GC restrain policy as cold startup";
    if (g_isEnableCMCGC) {
        common::BaseRuntime::NotifyWarmStart();
        return;
    }
    if (AllowWarmStartGcRestrain()) {
        NotifyPostFork();
        NotifyFinishColdStartSoon();
    }
}

bool Heap::AllowWarmStartGcRestrain()
{
    bool hasFinishedMark = ecmaVm_->GetJSThread()->IsConcurrentMarkingOrFinished();
    if (hasFinishedMark) {
        LOG_ECMA(WARN) << "SmartGC: app warm start gc, but gc mark is concurrent marking or finished, skip";
        return false;
    }
    StartupStatus status = GetStartupStatus();
    bool isGcRestraining = (status == StartupStatus::ON_STARTUP || status == StartupStatus::JUST_FINISH_STARTUP);
    if (isGcRestraining) {
        LOG_ECMA(WARN) << "SmartGC: app warm start gc, but it is already in GC restraining now, skip";
        return false;
    }
    return true;
}

void Heap::NotifyHighSensitive(bool isStart)
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK,
        ("SmartGC: set high sensitive status: " + std::to_string(isStart)).c_str(), "");
    isStart ? SetSensitiveStatus(AppSensitiveStatus::ENTER_HIGH_SENSITIVE)
        : SetSensitiveStatus(AppSensitiveStatus::EXIT_HIGH_SENSITIVE);
    LOG_GC(DEBUG) << "SmartGC: set high sensitive status: " << isStart;

    if (g_isEnableCMCGC) {
        common::BaseRuntime::NotifyHighSensitive(isStart);
    }
}

bool Heap::HandleExitHighSensitiveEvent()
{
    AppSensitiveStatus status = GetSensitiveStatus();
    if (status == AppSensitiveStatus::EXIT_HIGH_SENSITIVE
        && CASSensitiveStatus(status, AppSensitiveStatus::NORMAL_SCENE) && !OnStartupEvent()) {
        // Set record heap obj size 0 after exit high senstive
        SetRecordHeapObjectSizeBeforeSensitive(0);

        bool success = TryTriggerConcurrentMarking(MarkReason::EXIT_HIGH_SENSITIVE);
        if (success) {
            // set overshoot size to increase gc threashold larger 8MB than current heap size.
            TryIncreaseNewSpaceOvershootByConfigSize();
        }
        return success;
    }
    return false;
}

// On high sensitive scene, heap object size can reach to MaxHeapSize - 8M temporarily, 8M is reserved for
// concurrent mark
bool Heap::ObjectExceedMaxHeapSize() const
{
    size_t configMaxHeapSize = config_.GetMaxHeapSize();
    size_t overshootSize = config_.GetOldSpaceStepOvershootSize();
    return GetHeapObjectSize() > configMaxHeapSize - overshootSize;
}

bool Heap::ObjectExceedHighSensitiveThresholdForCM() const
{
    size_t recordSizeBeforeSensitive = GetRecordHeapObjectSizeBeforeSensitive();
    return GetHeapObjectSize() > (recordSizeBeforeSensitive + config_.GetIncObjSizeThresholdInSensitive())
                                 * MIN_SENSITIVE_OBJECT_SURVIVAL_RATE;
}

bool Heap::ObjectExceedJustFinishStartupThresholdForGC() const
{
    size_t heapObjectSizeThresholdForGC = config_.GetMaxHeapSize() * JUST_FINISH_STARTUP_LOCAL_THRESHOLD_RATIO;
    return GetHeapObjectSize() > heapObjectSizeThresholdForGC;
}

bool Heap::ObjectExceedJustFinishStartupThresholdForCM() const
{
    size_t heapObjectSizeThresholdForGC = config_.GetMaxHeapSize() * JUST_FINISH_STARTUP_LOCAL_THRESHOLD_RATIO;
    size_t heapObjectSizeThresholdForCM = heapObjectSizeThresholdForGC
                                        * JUST_FINISH_STARTUP_LOCAL_CONCURRENT_MARK_RATIO;
    return GetHeapObjectSize() > heapObjectSizeThresholdForCM;
}

void Heap::TryIncreaseNewSpaceOvershootByConfigSize()
{
    if (InGC()) {
        // when handle finish startup by child thread, it is no need to adjust
        // overshoot size here if main thread is currently performing GC
        return;
    }
    // need lock because conflict may occur when handle exit sensitive status by main thread
    // and handle finish startup by child thread happen at the same time
    LockHolder lock(setNewSpaceOvershootSizeMutex_);
    // set overshoot size to increase gc threashold larger 8MB than current heap size.
    int64_t initialCapacity = static_cast<int64_t>(GetNewSpace()->GetInitialCapacity());
    int64_t committedSize = static_cast<int64_t>(GetNewSpace()->GetCommittedSize());
    int64_t semiRemainSize = initialCapacity - committedSize;
    int64_t overshootSize =
        static_cast<int64_t>(config_.GetOldSpaceStepOvershootSize()) - semiRemainSize;
    // overshoot size should be larger than 0.
    GetNewSpace()->SetOverShootSize(std::max(overshootSize, (int64_t)0));
}

void Heap::TryIncreaseOvershootByConfigSize()
{
    TryIncreaseNewSpaceOvershootByConfigSize();
    sHeap_->TryAdjustSpaceOvershootByConfigSize();
}

bool Heap::CheckIfNeedStopCollectionByStartup()
{
    StartupStatus startupStatus = GetStartupStatus();
    switch (startupStatus) {
        case StartupStatus::ON_STARTUP:
            // During app cold start, gc threshold adjust to max heap size
            if (!ObjectExceedMaxHeapSize()) {
                return true;
            }
            break;
        case StartupStatus::JUST_FINISH_STARTUP:
            // During app cold start just finished, gc threshold adjust to a quarter of max heap size
            if (!ObjectExceedJustFinishStartupThresholdForGC()) {
                return true;
            }
            break;
        default:
            break;
    }
    return false;
}

bool Heap::CheckIfNeedStopCollectionByHighSensitive()
{
    AppSensitiveStatus sensitiveStatus = GetSensitiveStatus();
    if (sensitiveStatus != AppSensitiveStatus::ENTER_HIGH_SENSITIVE) {
        return false;
    }

    size_t objSize = GetHeapObjectSize();
    size_t recordSizeBeforeSensitive = GetRecordHeapObjectSizeBeforeSensitive();
    if (recordSizeBeforeSensitive == 0) {
        recordSizeBeforeSensitive = objSize;
        SetRecordHeapObjectSizeBeforeSensitive(recordSizeBeforeSensitive);
    }

    if (!IsNearGCInSensitive()) {
        if (objSize > (recordSizeBeforeSensitive + config_.GetIncObjSizeThresholdInSensitive())
            * MIN_SENSITIVE_OBJECT_SURVIVAL_RATE) {
            SetNearGCInSensitive(true);
        }
        if (activeSemiSpace_->GetCommittedSize() > config_.GetSemiSpaceCommittedSizeThresholdForCmsInSensitive()) {
            SetDisableCmsGC(true);
        }
    }

    if (objSize < recordSizeBeforeSensitive + config_.GetIncObjSizeThresholdInSensitive()
        && !ObjectExceedMaxHeapSize()) {
        return true;
    }

    OPTIONAL_LOG(ecmaVm_, INFO) << "SmartGC: heap obj size: " << GetHeapObjectSize()
        << ", exceed sensitive gc threshold";
    return false;
}

bool Heap::NeedStopCollection()
{
    // gc is not allowed during value serialize
    if (onSerializeEvent_) {
        return true;
    }

    // check high sensitive before checking startup because we still need to record
    // current heap object size when high sensitive happens in startup duration
    if (CheckIfNeedStopCollectionByHighSensitive()) {
        return true;
    }

    if (CheckIfNeedStopCollectionByStartup()) {
        return true;
    }

    return false;
}

bool Heap::ParallelGCTask::Scheduable()
{
    return monitor_->TryRunTask(epoch_);
}

bool Heap::ParallelGCTask::RunInternal(uint32_t threadIndex)
{
    JIT_WRITE_SCOPE(jitWriteScope, true);
    // Register before any marker heap access.
    uint64_t generation = heap_->RegisterRunningMarkTask();
    ASSERT(!monitor_->IsExpired(epoch_));
    // Synchronizes-with. Ensure that WorkManager::Initialize must be seen by MarkerThreads.
    ASSERT(heap_->GetWorkManager()->HasInitialized());
    while (!heap_->GetWorkManager()->HasInitialized());
    switch (taskPhase_) {
        case ParallelGCTaskPhase::HANDLE_GLOBAL_POOL_TASK:
            heap_->GetNonMovableMarker()->ProcessMarkStack(threadIndex);
            break;
        case ParallelGCTaskPhase::COMPRESS_HANDLE_GLOBAL_POOL_TASK:
            heap_->GetCompressGCMarker()->ProcessMarkStack(threadIndex);
            break;
        case ParallelGCTaskPhase::CONCURRENT_HANDLE_GLOBAL_POOL_TASK:
            heap_->GetConcurrentMarker()->ProcessConcurrentMarkTask(threadIndex);
            break;
        case ParallelGCTaskPhase::UNIFIED_HANDLE_GLOBAL_POOL_TASK:
            heap_->GetUnifiedGCMarker()->ProcessMarkStack(threadIndex);
            break;
        default: // LOCV_EXCL_BR_LINE
            LOG_GC(FATAL) << "this branch is unreachable, type: " << static_cast<int>(taskPhase_);
            UNREACHABLE();
    }
    heap_->UnregisterRunningMarkTask(generation);
    monitor_->NotifyFinish();
    return true;
}

uint64_t Heap::RegisterRunningMarkTask()
{
    LockHolder lock(runningMarkTaskMutex_);
    runningMarkTaskCount_++;
    return runningMarkTaskGeneration_;
}

void Heap::UnregisterRunningMarkTask(uint64_t generation)
{
    std::shared_ptr<RunningMarkTaskSnapshot> snapshot;
    {
        LockHolder lock(runningMarkTaskMutex_);
        if (generation == runningMarkTaskGeneration_) {
            ASSERT(runningMarkTaskCount_ > 0);
            runningMarkTaskCount_--;
            return;
        }
        ASSERT(runningMarkTaskSnapshot_ != nullptr &&
               generation == runningMarkTaskSnapshot_->generation_);
        snapshot = runningMarkTaskSnapshot_;
    }
    snapshot->NotifyTaskFinished();
}

std::shared_ptr<RunningMarkTaskSnapshot> Heap::SnapshotRunningMarkTasks()
{
    LockHolder lock(runningMarkTaskMutex_);
    ASSERT(runningMarkTaskSnapshot_ == nullptr || runningMarkTaskSnapshot_->IsFinished());
    runningMarkTaskSnapshot_ = std::make_shared<RunningMarkTaskSnapshot>(
        runningMarkTaskGeneration_, runningMarkTaskCount_);
    runningMarkTaskGeneration_++;
    runningMarkTaskCount_ = 0;
    return runningMarkTaskSnapshot_;
}

bool Heap::AsyncClearTask::Run([[maybe_unused]] uint32_t threadIndex)
{
    JIT_WRITE_SCOPE(jitWriteScope, true);
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "AsyncClearTask::Run", "");
    heap_->ReclaimRegions(gcType_, cmsGC_);
    return true;
}

bool Heap::FinishColdStartTask::Run([[maybe_unused]] uint32_t threadIndex)
{
    heap_->NotifyFinishColdStart(false);
    return true;
}

bool Heap::FinishGCRestrainTask::Run([[maybe_unused]] uint32_t threadIndex)
{
    heap_->CancelJustFinishStartupEvent();
    LOG_GC(INFO) << "SmartGC: app cold start finished";
    return true;
}

void Heap::AddDeadNativeSize(ProcessNativePointerTaskResult &result, size_t bindingSize, NativeFlag nativeFlag)
{
    size_t index = static_cast<size_t>(nativeFlag);
    if (index < result.deadNativeSizeByFlag.size()) {
        result.deadNativeSizeByFlag[index] += bindingSize;
    }
}

void Heap::ProcessNativePointerRange(NativePointerList &list, size_t begin, size_t end,
                                     const WeakRootVisitor &visitor, ProcessNativePointerTaskResult &result)
{
    for (size_t index = begin; index < end; index++) {
        JSNativePointer *object = reinterpret_cast<JSNativePointer *>(list[index].GetTaggedObject());
        auto fwd = visitor(reinterpret_cast<TaggedObject *>(object));
        if (fwd == nullptr) {
            size_t bindingSize = object->GetBindingSize();
            result.deadIndexes.emplace_back(index);
            result.deadObjects.emplace_back(object);
            AddDeadNativeSize(result, bindingSize, object->GetNativeFlag());
            continue;
        }

        result.liveBindingSize += JSNativePointer::Cast(fwd)->GetBindingSize();
        if (fwd != reinterpret_cast<TaggedObject *>(object)) {
            list[index] = JSTaggedValue(fwd);
        }
    }
}

void Heap::ProcessNativePointerBlocks(NativePointerList &list, std::atomic<size_t> &nextIndex, size_t listSize,
                                      size_t blockSize, const WeakRootVisitor &visitor,
                                      ProcessNativePointerTaskResult &result)
{
    for (size_t begin = nextIndex.fetch_add(blockSize, std::memory_order_relaxed); begin < listSize;
         begin = nextIndex.fetch_add(blockSize, std::memory_order_relaxed)) {
        ProcessNativePointerRange(list, begin, std::min(begin + blockSize, listSize), visitor, result);
    }
}

void Heap::BuildDeadNativePointerCallbacks(const ProcessNativePointerTaskResult &result,
                                           LocalCCNativePointerCallbackBucket &bucket)
{
    bucket.Reset();
    size_t count = result.deadObjects.size();
    if (count == 0) {
        return;
    }
    if (count > std::numeric_limits<size_t>::max() / sizeof(LocalCCNativePointerCallbackData)) {
        LOG_ECMA_MEM(FATAL) << "Native pointer callback allocation size overflow, count: " << count;
        UNREACHABLE();
    }

    bucket.callbacks.reset(new LocalCCNativePointerCallbackData[count]);
    bucket.size = count;
    auto *callbacks = bucket.callbacks.get();
    for (size_t index = 0; index < count; index++) {
        JSNativePointer *object = result.deadObjects[index];
        callbacks[index] = LocalCCNativePointerCallbackData {
            object->GetDeleter(),
            object->GetExternalPointer(),
            object->GetData()
        };
    }
}

void Heap::CollectDeadIndexes(const std::vector<ProcessNativePointerTaskResult> &results, size_t deadCount,
                              std::vector<size_t> &deadIndexes)
{
    deadIndexes.reserve(deadCount);
    for (const auto &result : results) {
        deadIndexes.insert(deadIndexes.end(), result.deadIndexes.begin(), result.deadIndexes.end());
    }
}

void Heap::MarkDeadIndexes(const std::vector<ProcessNativePointerTaskResult> &results, std::vector<uint8_t> &deadFlags)
{
    for (const auto &result : results) {
        for (size_t deadIndex : result.deadIndexes) {
            deadFlags[deadIndex] = 1;
        }
    }
}

void Heap::CompactNativePointerListInOrder(NativePointerList &list, const std::vector<uint8_t> &deadFlags)
{
    size_t writeIndex = 0;
    for (size_t readIndex = 0; readIndex < list.size(); readIndex++) {
        if (deadFlags[readIndex] != 0) {
            continue;
        }
        if (writeIndex != readIndex) {
            list[writeIndex] = list[readIndex];
        }
        writeIndex++;
    }
    list.resize(writeIndex);
}

void Heap::CompactNativePointerListUnordered(NativePointerList &list, const std::vector<size_t> &deadIndexes)
{
    size_t newSize = list.size();
    size_t deadIndexPos = deadIndexes.size();
    while (deadIndexPos > 0) {
        size_t deadIndex = deadIndexes[--deadIndexPos];
        if (deadIndex >= newSize) {
            continue;
        }
        while (newSize > 0 && deadIndexPos > 0 && deadIndexes[deadIndexPos - 1] == newSize - 1) {
            deadIndexPos--;
            newSize--;
        }
        if (deadIndex >= newSize) {
            continue;
        }
        newSize--;
        if (deadIndex != newSize) {
            list[deadIndex] = list[newSize];
        }
    }
    list.resize(newSize);
}

void Heap::CompactNativePointerList(NativePointerList &list,
                                    const std::vector<ProcessNativePointerTaskResult> &results, size_t deadCount)
{
    constexpr size_t UNORDERED_COMPACT_DEAD_RATIO = 4;
    if (deadCount * UNORDERED_COMPACT_DEAD_RATIO <= list.size()) {
        std::vector<size_t> deadIndexes;
        CollectDeadIndexes(results, deadCount, deadIndexes);
        std::sort(deadIndexes.begin(), deadIndexes.end());
        CompactNativePointerListUnordered(list, deadIndexes);
    } else {
        std::vector<uint8_t> deadFlags(list.size(), 0);
        MarkDeadIndexes(results, deadFlags);
        CompactNativePointerListInOrder(list, deadFlags);
    }
}

void Heap::ApplyDeadNativeSizeStats(NativeAreaAllocator *allocator,
                                    const std::array<size_t, NATIVE_FLAG_COUNT> &deadNativeSizeByFlag)
{
    for (size_t index = 0; index < deadNativeSizeByFlag.size(); index++) {
        allocator->DecreaseNativeSizeStats(deadNativeSizeByFlag[index], static_cast<NativeFlag>(index));
    }
}

size_t Heap::ProcessNativePointerListSerial(NativePointerList &list, const WeakRootVisitor &visitor)
{
    if (list.empty()) {
        return 0;
    }

    size_t liveBindingSize = 0;
    auto iter = list.begin();
    while (iter != list.end()) {
        JSNativePointer *object = reinterpret_cast<JSNativePointer *>((*iter).GetTaggedObject());
        auto fwd = visitor(reinterpret_cast<TaggedObject *>(object));
        if (fwd == nullptr) {
            size_t bindingSize = object->GetBindingSize();
            AddAsyncNativePointerCallback(
                std::make_pair(object->GetDeleter(),
                               std::make_tuple(thread_->GetEnv(), object->GetExternalPointer(), object->GetData())),
                bindingSize);
            nativeAreaAllocator_->DecreaseNativeSizeStats(bindingSize, object->GetNativeFlag());
            SwapBackAndPopNativePointerList(list, iter);
            continue;
        }
        liveBindingSize += JSNativePointer::Cast(fwd)->GetBindingSize();
        if (fwd != reinterpret_cast<TaggedObject *>(object)) {
            *iter = JSTaggedValue(fwd);
        }
        ++iter;
    }
    ShrinkNativePointerListWithFactor(list);
    return liveBindingSize;
}

uint32_t Heap::PrepareConcurrentNativePointerTasksForLocalCC()
{
    ASSERT(localCCConcurrentNativePointerProcessing_);
    ASSERT(localCCConcurrentNativePointerTaskResults_.empty());
    localCCConcurrentNativePointerSnapshotSize_ = localCCConcurrentNativePointerList_.size();
    localCCConcurrentNativePointerNextIndex_.store(0, std::memory_order_relaxed);

    uint32_t taskCount = CalculateProcessReferencesTaskCount(localCCConcurrentNativePointerSnapshotSize_);
    ASSERT(taskCount > 0);
    localCCConcurrentNativePointerTaskResults_.resize(taskCount);
    if (localCCConcurrentNativePointerSnapshotSize_ == 0) {
        localCCConcurrentNativePointerBlockSize_ = 1;
        return taskCount;
    }

    auto &localCCCallbacks = GetEcmaVM()->GetLocalCCConcurrentNativePointerCallbacks();
    ASSERT(localCCCallbacks.empty());
    localCCCallbacks.resize(taskCount);
    size_t chunkSize = (localCCConcurrentNativePointerSnapshotSize_ + taskCount - 1) / taskCount;
    for (auto &result : localCCConcurrentNativePointerTaskResults_) {
        result.deadIndexes.reserve(chunkSize);
        result.deadObjects.reserve(chunkSize);
    }
    constexpr size_t PROCESS_REFERENCES_BLOCK_SIZE = 4096;
    localCCConcurrentNativePointerBlockSize_ = std::min(PROCESS_REFERENCES_BLOCK_SIZE, chunkSize);
    return taskCount;
}

void Heap::ProcessConcurrentNativePointerTaskForLocalCC(ConcurrentCopyGC *localCCGC, uint32_t threadIndex,
                                                        uint32_t taskIndex)
{
    ASSERT(threadIndex != MAIN_THREAD_INDEX);
    ASSERT(taskIndex < localCCConcurrentNativePointerTaskResults_.size());
    if (localCCConcurrentNativePointerSnapshotSize_ == 0) {
        return;
    }

    auto &localCCCallbacks = GetEcmaVM()->GetLocalCCConcurrentNativePointerCallbacks();
    ASSERT(localCCCallbacks.size() == localCCConcurrentNativePointerTaskResults_.size());
    auto allocator = localCCGC->GetTlabAllocator(threadIndex);
    allocator->Initialize();
    {
        CCEvacuator evacuator(this, allocator);
        ProcessNativePointerBlocks(localCCConcurrentNativePointerList_,
            localCCConcurrentNativePointerNextIndex_, localCCConcurrentNativePointerSnapshotSize_,
            localCCConcurrentNativePointerBlockSize_, ConcurrentCopyGC::CreateUpdateWeakVisitor(&evacuator),
            localCCConcurrentNativePointerTaskResults_[taskIndex]);
        BuildDeadNativePointerCallbacks(localCCConcurrentNativePointerTaskResults_[taskIndex],
                                        localCCCallbacks[taskIndex]);
    }
    allocator->Finalize();
}

void Heap::MergeConcurrentNativePointerTaskResultsForLocalCC(uint32_t threadIndex)
{
    NativePointerList &list = localCCConcurrentNativePointerList_;
    size_t listSize = localCCConcurrentNativePointerSnapshotSize_;
    ASSERT(!localCCConcurrentNativePointerTaskResults_.empty());
    ASSERT(list.size() == listSize);
    ASSERT(localCCConcurrentNativePointerNextIndex_.load(std::memory_order_relaxed) >= listSize);
    size_t liveBindingSize = 0;
    size_t deadCount = 0;
    std::array<size_t, NATIVE_FLAG_COUNT> deadNativeSizeByFlag {};
    for (const auto &result : localCCConcurrentNativePointerTaskResults_) {
        liveBindingSize += result.liveBindingSize;
        deadCount += result.deadIndexes.size();
        for (size_t index = 0; index < deadNativeSizeByFlag.size(); index++) {
            deadNativeSizeByFlag[index] += result.deadNativeSizeByFlag[index];
        }
    }

    if (deadCount > 0) {
        CompactNativePointerList(list, localCCConcurrentNativePointerTaskResults_, deadCount);
    }

    localCCConcurrentNativePointerLiveBindingSize_ = liveBindingSize;
    localCCDeadNativeSizeByFlag_ = deadNativeSizeByFlag;
    localCCConcurrentNativePointerTaskResults_.clear();
    localCCConcurrentNativePointerNextIndex_.store(0, std::memory_order_relaxed);
    localCCConcurrentNativePointerSnapshotSize_ = 0;
    localCCConcurrentNativePointerBlockSize_ = 0;
}

uint32_t Heap::CalculateProcessReferencesTaskCount(size_t itemCount) const
{
    constexpr size_t PROCESS_REFERENCES_MIN_ITEMS_PER_TASK = 8192;
    if (itemCount < PROCESS_REFERENCES_MIN_ITEMS_PER_TASK) {
        return 1;
    }
    uint32_t taskpoolThreadCount = common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum();
    uint32_t maxTaskCount = std::min(GetMaxEvacuateTaskCount(), taskpoolThreadCount);
    uint32_t taskCountBySize = static_cast<uint32_t>((itemCount + PROCESS_REFERENCES_MIN_ITEMS_PER_TASK - 1) /
        PROCESS_REFERENCES_MIN_ITEMS_PER_TASK);
    return std::max(1U, std::min(maxTaskCount, taskCountBySize));
}

void Heap::ProcessReferencesForLocalCC(const WeakRootVisitor &visitor)
{
    if (!IsYoungGC()) {
        ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK,
            ("ProcessReferencesNum:" + std::to_string(nativePointerList_.size())
            + ";ConcurrentNum:" + std::to_string(concurrentNativePointerList_.size())).c_str(), "");

        ASSERT(!localCCConcurrentNativePointerProcessing_);
    localCCNativeBindingSizeBeforeGC_ = GetNativeBindingSize();
        localCCNativePointerLiveBindingSize_ = ProcessNativePointerListSerial(nativePointerList_, visitor);
        ASSERT(localCCConcurrentNativePointerList_.empty());
        concurrentNativePointerList_.swap(localCCConcurrentNativePointerList_);
        localCCConcurrentNativePointerLiveBindingSize_ = 0;
        localCCDeadNativeSizeByFlag_.fill(0);
        localCCNativePointerCallbackEnv_ = thread_->GetEnv();
        localCCConcurrentNativePointerProcessing_ = true;
    }
}

void Heap::FinalizeConcurrentNativePointerListForLocalCC()
{
    if (!localCCConcurrentNativePointerProcessing_) {
        return;
    }

    NativePointerList &snapshot = localCCConcurrentNativePointerList_;
    size_t survivorCount = snapshot.size();
    size_t registeredDuringCopyCount = concurrentNativePointerList_.size();
    if (survivorCount != 0) {
        if (registeredDuringCopyCount == 0) {
            concurrentNativePointerList_.swap(snapshot);
        } else {
            ASSERT(registeredDuringCopyCount <= snapshot.max_size() - survivorCount);
            size_t requiredCapacity = survivorCount + registeredDuringCopyCount;
            if (requiredCapacity > snapshot.capacity()) {
                snapshot.reserve(requiredCapacity);
            }
            snapshot.insert(snapshot.end(), concurrentNativePointerList_.begin(), concurrentNativePointerList_.end());
            concurrentNativePointerList_.clear();
            concurrentNativePointerList_.swap(snapshot);
            ShrinkNativePointerListWithFactor(concurrentNativePointerList_);
        }
    }
    ASSERT(snapshot.empty());

    size_t liveBindingSize = localCCNativePointerLiveBindingSize_ +
        localCCConcurrentNativePointerLiveBindingSize_;
    size_t rebuiltNativeBindingSize = liveBindingSize;
    size_t currentNativeBindingSize = GetNativeBindingSize();
    if (currentNativeBindingSize >= localCCNativeBindingSizeBeforeGC_) {
        rebuiltNativeBindingSize += currentNativeBindingSize - localCCNativeBindingSizeBeforeGC_;
    } else {
        size_t removedDuringCopy = localCCNativeBindingSizeBeforeGC_ - currentNativeBindingSize;
        if (removedDuringCopy >= rebuiltNativeBindingSize) {
            rebuiltNativeBindingSize = 0;
        } else {
            rebuiltNativeBindingSize -= removedDuringCopy;
        }
    }
    ResetNativeBindingSize();
    IncreaseNativeBindingSize(rebuiltNativeBindingSize);
    nativeBindingSizeAfterLastGC_ = liveBindingSize;

    std::array<size_t, NATIVE_FLAG_COUNT> deadNativeSizeByFlag = localCCDeadNativeSizeByFlag_;
    localCCNativePointerLiveBindingSize_ = 0;
    localCCConcurrentNativePointerLiveBindingSize_ = 0;
    localCCNativeBindingSizeBeforeGC_ = 0;
    localCCDeadNativeSizeByFlag_.fill(0);
    localCCConcurrentNativePointerProcessing_ = false;

    ApplyDeadNativeSizeStats(nativeAreaAllocator_, deadNativeSizeByFlag);
    RecomputeLimits();
}

std::unique_ptr<common::Task> Heap::PrepareLocalCCCallback()
{
    auto &localCCCallbacks = this->GetEcmaVM()->GetLocalCCConcurrentNativePointerCallbacks();
    void *callbackEnv = localCCNativePointerCallbackEnv_;
    localCCNativePointerCallbackEnv_ = nullptr;
    if (localCCCallbacks.empty()) {
        return nullptr;
    }
    bool hasCallbacks = false;
    for (const auto &callbacks : localCCCallbacks) {
        if (!callbacks.Empty()) {
            hasCallbacks = true;
            break;
        }
    }
    if (!hasCallbacks) {
        localCCCallbacks.clear();
        return nullptr;
    }
    {
        LockHolder lock(localCCNativePointerCallbackMutex_);
        runningLocalCCNativePointerCallbackTasks_++;
    }
    return std::make_unique<LocalCCDeleteCallbackTask>(
        thread_->GetThreadId(), this, localCCCallbacks, callbackEnv);
}

void Heap::WaitLocalCCNativePointerCallbacks()
{
    LockHolder lock(localCCNativePointerCallbackMutex_);
    while (runningLocalCCNativePointerCallbackTasks_ > 0) {
        localCCNativePointerCallbackCV_.Wait(&localCCNativePointerCallbackMutex_);
    }
}

void Heap::NotifyLocalCCNativePointerCallbacksFinished()
{
    LockHolder lock(localCCNativePointerCallbackMutex_);
    ASSERT(runningLocalCCNativePointerCallbackTasks_ > 0);
    runningLocalCCNativePointerCallbackTasks_--;
    if (runningLocalCCNativePointerCallbackTasks_ == 0) {
        localCCNativePointerCallbackCV_.SignalAll();
    }
}

bool Heap::HasPendingNativePointerCallbacks()
{
    LockHolder lock(nativePointerCallbackMutex_);
    return !GetEcmaVM()->GetConcurrentNativePointerCallbacks().empty() ||
           !GetEcmaVM()->GetAsyncNativePointerCallbacksPack().TotallyEmpty();
}

void Heap::CleanCallback()
{
    auto &concurrentCallbacks = this->GetEcmaVM()->GetConcurrentNativePointerCallbacks();
    {
        LockHolder lock(nativePointerCallbackMutex_);
        if (!concurrentCallbacks.empty()) {
            common::Taskpool::GetCurrentTaskpool()->PostTask(
                std::make_unique<DeleteCallbackTask>(thread_->GetThreadId(), concurrentCallbacks));
        }
        ASSERT(concurrentCallbacks.empty());
    }

    AsyncNativeCallbacksPack &asyncCallbacksPack = this->GetEcmaVM()->GetAsyncNativePointerCallbacksPack();
    AsyncNativeCallbacksPack* asyncCallbacks = new AsyncNativeCallbacksPack();
    {
        LockHolder lock(nativePointerCallbackMutex_);
        std::swap(*asyncCallbacks, asyncCallbacksPack);
        ASSERT(asyncCallbacksPack.TotallyEmpty());
    }
    if (asyncCallbacks->Empty()) {
        ASSERT(asyncCallbacks->TotallyEmpty());
        delete asyncCallbacks;
        return;
    }
    NativePointerTaskCallback asyncTaskCb = thread_->GetAsyncCleanTaskCallback();
    size_t currentSize = asyncCallbacks->GetTotalBindingSize();
    if (asyncTaskCb != nullptr && thread_->IsMainThreadFast() &&
        (pendingAsyncNativeCallbackSize_ + currentSize) < asyncClearNativePointerThreshold_) {
        IncreasePendingAsyncNativeCallbackSize(asyncCallbacks->GetTotalBindingSize());
        asyncCallbacks->RegisterFinishNotify([this] (size_t bindingSize) {
            this->DecreasePendingAsyncNativeCallbackSize(bindingSize);
        });
        asyncTaskCb(asyncCallbacks);
    } else {
        ThreadNativeScope nativeScope(thread_);
        asyncCallbacks->ProcessAll("ArkCompiler");
        delete asyncCallbacks;
    }
}

void Heap::CollectDeadNativePointerCallbacks()
{
    if constexpr (!G_USE_CMS_GC) {
        nativePointerSpace_->CollectDeadCallbacks();
    }
}

void Heap::ProcessNativePointerCallbacks()
{
    if constexpr (!G_USE_CMS_GC) {
        nativePointerSpace_->ProcessDeadCallbacks();
    }
}

void Heap::AddConcurrentNativePointerCallback(NativePointerCallbackData callback)
{
    LockHolder lock(nativePointerCallbackMutex_);
    GetEcmaVM()->GetConcurrentNativePointerCallbacks().emplace_back(std::move(callback));
}

void Heap::AddAsyncNativePointerCallback(NativePointerCallbackData callback, size_t bindingSize)
{
    LockHolder lock(nativePointerCallbackMutex_);
    GetEcmaVM()->GetAsyncNativePointerCallbacksPack().AddCallback(std::move(callback), bindingSize);
}

void Heap::AddNativePointerCallbacks(const std::vector<NativePointerCallbackData> &concurrentCallbacks,
                                     const std::vector<NativePointerCallbackData> &asyncCallbacks,
                                     size_t asyncBindingSize)
{
    if (concurrentCallbacks.empty() && asyncCallbacks.empty()) {
        return;
    }
    LockHolder lock(nativePointerCallbackMutex_);
    auto &concurrentNativeCallbacks = GetEcmaVM()->GetConcurrentNativePointerCallbacks();
    concurrentNativeCallbacks.insert(concurrentNativeCallbacks.end(), concurrentCallbacks.begin(),
                                     concurrentCallbacks.end());
    GetEcmaVM()->GetAsyncNativePointerCallbacksPack().AddCallbacks(asyncCallbacks, asyncBindingSize);
}

void Heap::HandleDeferredCleanCallback()
{
#if ENABLE_CONCURRENT_COPY
    if (UNLIKELY(deferredYoungCallback_.load(std::memory_order_acquire))) {
        concurrentYoungGC_->HandleDeferredCallback();
    }
#endif
    if (deferredCleanCallback_.exchange(false, std::memory_order_acq_rel)) {
        CleanCallback();
    }
}

void Heap::DeferCleanCallback()
{
    deferredCleanCallback_.store(true, std::memory_order_release);
}

bool Heap::DeleteCallbackTask::Run([[maybe_unused]] uint32_t threadIndex)
{
    for (auto iter : nativePointerCallbacks_) {
        if (iter.first != nullptr) {
            iter.first(std::get<0>(iter.second),
                std::get<1>(iter.second), std::get<2>(iter.second)); // 2 is the param.
        }
    }
    return true;
}

Heap::LocalCCDeleteCallbackTask::~LocalCCDeleteCallbackTask()
{
    if (heap_ != nullptr) {
        heap_->NotifyLocalCCNativePointerCallbacksFinished();
    }
}

bool Heap::LocalCCDeleteCallbackTask::Run([[maybe_unused]] uint32_t threadIndex)
{
    for (auto &bucket : nativePointerCallbackBuckets_) {
        LocalCCNativePointerCallbackData *callbacks = bucket.callbacks.get();
        for (size_t index = 0; index < bucket.size; index++) {
            auto &callbackData = callbacks[index];
            if (callbackData.callback != nullptr) {
                callbackData.callback(env_, callbackData.pointer, callbackData.data);
            }
        }
    }
    Heap *heap = heap_;
    heap_ = nullptr;
    heap->NotifyLocalCCNativePointerCallbacksFinished();
    return true;
}

size_t Heap::GetArrayBufferSize() const
{
    size_t result = 0;
    PrepareForIteration();
    this->IterateOverObjects([&result](TaggedObject *obj) {
        JSHClass* jsClass = obj->GetClass();
        result += jsClass->IsArrayBuffer() ? jsClass->GetObjectSize() : 0;
    });
    return result;
}

size_t Heap::GetLiveObjectSize() const
{
    size_t objectSize = 0;
    PrepareForIteration();
    this->IterateOverObjects([&objectSize]([[maybe_unused]] TaggedObject *obj) {
        objectSize += obj->GetSize();
    });
    return objectSize;
}

size_t Heap::GetHeapLimitSize() const
{
    // Obtains the theoretical upper limit of space that can be allocated to JS heap.
    return config_.GetMaxHeapSize();
}

bool BaseHeap::IsAlive(TaggedObject *object) const
{
    if (g_isEnableCMCGC) {
        if (!common::Heap::IsHeapAddress(object)) {
            LOG_GC(ERROR) << "The region is already free";
            return false;
        }
    } else {
        if (!ContainObject(object)) {
            LOG_GC(ERROR) << "The region is already free";
            return false;
        }
    }

    bool isFree = object->GetClass() != nullptr && FreeObject::Cast(ToUintPtr(object))->IsFreeObject();
    if (isFree) {
        Region *region = Region::ObjectAddressToRange(object);
        LOG_GC(ERROR) << "The object " << object << " in "
                            << region->GetSpaceTypeName()
                            << " already free";
    }
    return !isFree;
}

bool BaseHeap::ContainObject(TaggedObject *object) const
{
    /*
     * fixme: There's no absolutely safe appraoch to doing this, given that the region object is currently
     * allocated and maintained in the JS object heap. We cannot safely tell whether a region object
     * calculated from an object address is still valid or alive in a cheap way.
     * This will introduce inaccurate result to verify if an object is contained in the heap, and it may
     * introduce additional incorrect memory access issues.
     * Unless we can tolerate the performance impact of iterating the region list of each space and change
     * the implementation to that approach, don't rely on current implementation to get accurate result.
     */
    Region *region = Region::ObjectAddressToRange(object);
    return region->InHeapSpace();
}

void SharedHeap::UpdateHeapStatsAfterGC(TriggerGCType gcType)
{
    heapAliveSizeAfterGC_ = GetHeapObjectSize();
    fragmentSizeAfterGC_ = GetCommittedSize() - GetHeapObjectSize();
    if (gcType == TriggerGCType::SHARED_FULL_GC || gcType == TriggerGCType::APPSPAWN_SHARED_FULL_GC ||
        gcType == TriggerGCType::SHARED_CC) {
        heapBasicLoss_ = fragmentSizeAfterGC_;
    }
}

void Heap::UpdateHeapStatsAfterGC(TriggerGCType gcType)
{
    if (gcType == TriggerGCType::YOUNG_GC) {
        return;
    }
    heapAliveSizeAfterGC_ = GetHeapObjectSize();
    // fixme: refactor?
    if constexpr (!G_USE_CMS_GC) {
        heapAliveSizeExcludesYoungAfterGC_ = heapAliveSizeAfterGC_ - activeSemiSpace_->GetHeapObjectSize();
    }
    fragmentSizeAfterGC_ = GetCommittedSize() - heapAliveSizeAfterGC_;
    if (gcType == TriggerGCType::FULL_GC || gcType == TriggerGCType::LOCAL_CC
        || gcType == TriggerGCType::APPSPAWN_FULL_GC) {
        heapBasicLoss_ = fragmentSizeAfterGC_;
    }
}

void Heap::PrintHeapInfo(TriggerGCType gcType) const
{
    OPTIONAL_LOG(ecmaVm_, INFO) << "-----------------------Statistic Heap Object------------------------";
    OPTIONAL_LOG(ecmaVm_, INFO) << "GC Reason:" << ecmaVm_->GetEcmaGCStats()->GCReasonToString()
                                << ";OnStartup:" << static_cast<int>(GetStartupStatus())
                                << ";OnHighSensitive:" << static_cast<int>(GetSensitiveStatus())
                                << ";ConcurrentMark Status:" << static_cast<int>(thread_->GetMarkStatus());
    OPTIONAL_LOG(ecmaVm_, INFO) << "Heap::CollectGarbage, gcType(" << gcType << "), Concurrent Mark("
                                << concurrentMarker_->IsEnabled() << "), Full Mark(" << IsConcurrentFullMark();
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        OPTIONAL_LOG(ecmaVm_, INFO)
            << "), SlotSpace(" << slotSpace_->GetHeapObjectSize()
                << "/" << slotSpace_->GetCommittedSize() << "/" << slotSpace_->GetInitialCapacity()
            << "), NonMovable(" << nonMovableSpace_->GetHeapObjectSize()
                << "/" << nonMovableSpace_->GetCommittedSize() << "/" << nonMovableSpace_->GetInitialCapacity()
            << "), HugeObject(" << hugeObjectSpace_->GetHeapObjectSize()
                << "/" << hugeObjectSpace_->GetCommittedSize() << "/" << hugeObjectSpace_->GetInitialCapacity()
            << "), ReadOnlySpace(" << readOnlySpace_->GetCommittedSize()
                << "/" << readOnlySpace_->GetInitialCapacity()
            << "), AppspawnSpace(" << appSpawnSpace_->GetHeapObjectSize()
                << "/" << appSpawnSpace_->GetCommittedSize() << "/" << appSpawnSpace_->GetInitialCapacity()
            << "), NativeBindingSize(" << GetNativeBindingSize()
            << "), NativeLimitSize(" << globalSpaceNativeLimit_
            << "), GlobalLimitSize(" << globalSpaceAllocLimit_ << ").";
    } else {
        OPTIONAL_LOG(ecmaVm_, INFO)
            << "), ActiveSemi(" << activeSemiSpace_->GetHeapObjectSize()
                << "/" << activeSemiSpace_->GetInitialCapacity()
            << "), NonMovable(" << nonMovableSpace_->GetHeapObjectSize()
                << "/" << nonMovableSpace_->GetCommittedSize() << "/" << nonMovableSpace_->GetInitialCapacity()
            << "), Old(" << GetOldSpaceSize()
                << "/" << GetOldSpaceCommittedSize() << "/" << oldSpace_->GetInitialCapacity()
            << "), HugeObject(" << hugeObjectSpace_->GetHeapObjectSize()
                << "/" << hugeObjectSpace_->GetCommittedSize() << "/" << hugeObjectSpace_->GetInitialCapacity()
            << "), Module(" << moduleSpace_->GetHeapObjectSize()
                << "/" << moduleSpace_->GetCommittedSize()
            << "), ReadOnlySpace(" << readOnlySpace_->GetCommittedSize()
                << "/" << readOnlySpace_->GetInitialCapacity()
            << "), AppspawnSpace(" << appSpawnSpace_->GetHeapObjectSize()
                << "/" << appSpawnSpace_->GetCommittedSize() << "/" << appSpawnSpace_->GetInitialCapacity()
            << "), NativeBindingSize(" << GetNativeBindingSize()
            << "), NativeLimitSize(" << globalSpaceNativeLimit_
            << "), GlobalLimitSize(" << globalSpaceAllocLimit_ << ").";
    }
}

void Heap::StatisticHeapObject(TriggerGCType gcType) const
{
    PrintHeapInfo(gcType);
#if ECMASCRIPT_ENABLE_HEAP_DETAIL_STATISTICS
    StatisticHeapDetail();
#endif
}

void Heap::StatisticHeapDetail()
{
    Prepare();
    static constexpr int JS_TYPE_SUM = static_cast<int>(JSType::TYPE_LAST) + 1;
    int typeCount[JS_TYPE_SUM] = { 0 };
    static constexpr int MIN_COUNT_THRESHOLD = 1000;

    auto CheckAndLog = [&typeCount]() {
        for (int i = 0; i < JS_TYPE_SUM; i++) {
            if (typeCount[i] > MIN_COUNT_THRESHOLD) {
                LOG_ECMA(INFO) << "NonMovable space type " << JSHClass::DumpJSType(JSType(i))
                            << " count:" << typeCount[i];
            }
            typeCount[i] = 0;
        }
    };
    nonMovableSpace_->IterateOverObjects([&typeCount] (TaggedObject *object) {
        typeCount[static_cast<int>(object->GetClass()->GetObjectType())]++;
    });
    CheckAndLog();

    // fixme: refactor
    if constexpr (G_USE_CMS_GC) {
        slotSpace_->IterateOverObjects([&typeCount] (TaggedObject *object) {
            typeCount[static_cast<int>(object->GetClass()->GetObjectType())]++;
        });
        CheckAndLog();
    } else {
        oldSpace_->IterateOverObjects([&typeCount] (TaggedObject *object) {
            typeCount[static_cast<int>(object->GetClass()->GetObjectType())]++;
        });
        CheckAndLog();

        activeSemiSpace_->IterateOverObjects([&typeCount] (TaggedObject *object) {
            typeCount[static_cast<int>(object->GetClass()->GetObjectType())]++;
        });
        CheckAndLog();

        moduleSpace_->IterateOverObjects([&typeCount] (TaggedObject *object) {
            typeCount[static_cast<int>(object->GetClass()->GetObjectType())]++;
        });
        CheckAndLog();
    }
}

void Heap::UpdateWorkManager(WorkManager *workManager)
{
    concurrentMarker_->workManager_ = workManager;
    fullGC_->workManager_ = workManager;
    nonMovableMarker_->workManager_ = workManager;
    compressGCMarker_->workManager_ = workManager;
    if (unifiedGCMarker_ != nullptr) {
        unifiedGCMarker_->workManager_ = workManager;
    }
    // fixme: refactor?
    if constexpr (G_USE_CMS_GC) {
        if constexpr (G_USE_STICKY_CMS_GC) {
            stickySweepGC_->workManager_ = workManager;
        }
        sweepGC_->workManager_ = workManager;
    } else {
        partialGC_->workManager_ = workManager;
    }
}

MachineCode *Heap::GetMachineCodeObject(uintptr_t pc) const
{
    MachineCodeSpace *machineCodeSpace = GetMachineCodeSpace();
    MachineCode *machineCode = reinterpret_cast<MachineCode*>(machineCodeSpace->GetMachineCodeObject(pc));
    if (machineCode != nullptr) {
        return machineCode;
    }
    HugeMachineCodeSpace *hugeMachineCodeSpace = GetHugeMachineCodeSpace();
    return reinterpret_cast<MachineCode*>(hugeMachineCodeSpace->GetMachineCodeObject(pc));
}

void Heap::SetMachineCodeObject(uintptr_t start, uintptr_t end, uintptr_t address) const
{
    machineCodeSpace_->StoreMachineCodeObjectLocation(start, end, address);
}

std::tuple<uint64_t, uint8_t *, int, kungfu::CalleeRegAndOffsetVec> Heap::CalCallSiteInfo(uintptr_t retAddr) const
{
    MachineCodeSpace *machineCodeSpace = GetMachineCodeSpace();
    MachineCode *code = nullptr;
    // 1. find return
    // 2. gc
    machineCodeSpace->IterateOverObjects([&code, &retAddr](TaggedObject *obj) {
        if (code != nullptr || !JSTaggedValue(obj).IsMachineCodeObject()) {
            return;
        }
        if (MachineCode::Cast(obj)->IsInText(retAddr)) {
            code = MachineCode::Cast(obj);
            return;
        }
    });
    if (code == nullptr) {
        HugeMachineCodeSpace *hugeMachineCodeSpace = GetHugeMachineCodeSpace();
        hugeMachineCodeSpace->IterateOverObjects([&code, &retAddr](TaggedObject *obj) {
            if (code != nullptr || !JSTaggedValue(obj).IsMachineCodeObject()) {
                return;
            }
            if (MachineCode::Cast(obj)->IsInText(retAddr)) {
                code = MachineCode::Cast(obj);
                return;
            }
        });
    }

    if (code == nullptr ||
        (code->GetPayLoadSizeInBytes() ==
         code->GetInstructionsSize() + code->GetStackMapOrOffsetTableSize())) { // baseline code
        return {};
    }
    return code->CalCallSiteInfo();
};

GCListenerId Heap::AddGCListener(FinishGCListener listener, void *data)
{
    gcListeners_.emplace_back(std::make_pair(listener, data));
    return std::prev(gcListeners_.cend());
}

void Heap::ProcessGCListeners()
{
    for (auto &&[listener, data] : gcListeners_) {
        listener(data);
    }
}

void SharedHeap::ProcessAllGCListeners()
{
    Runtime::GetInstance()->GCIterateThreadList([](JSThread *thread) {
        ASSERT(thread->IsSuspended() || thread->HasLaunchedSuspendAll() ||
               os::thread::GetCurrentThreadId() == DaemonThread::GetInstance()->GetThreadId());
        const_cast<Heap *>(thread->GetEcmaVM()->GetHeap())->ProcessGCListeners();
    });
}

#if defined(ECMASCRIPT_SUPPORT_SNAPSHOT) && defined(PANDA_TARGET_OHOS) && defined(ENABLE_HISYSEVENT)
uint64_t Heap::GetCurrentTickMillseconds()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Heap::SetJsDumpThresholds(size_t thresholds) const
{
    if (thresholds < MIN_JSDUMP_THRESHOLDS || thresholds > MAX_JSDUMP_THRESHOLDS) {
        LOG_GC(INFO) << "SetJsDumpThresholds thresholds is invaild" << thresholds;
        return;
    }
    g_threshold = thresholds;
}

void Heap::ThresholdReachedDump()
{
    size_t limitSize = GetHeapLimitSize();
    if (limitSize == 0) {
        LOG_GC(INFO) << "ThresholdReachedDump limit size is invalid";
        return;
    }

    size_t currentPercent = GetHeapObjectSize() * DEC_TO_INT / limitSize;
    uint64_t currentTime = GetCurrentTickMillseconds();
    bool reportIntervalElapsed =
        g_lastHeapDumpTime == 0 || currentTime - g_lastHeapDumpTime > HEAP_DUMP_REPORT_INTERVAL;
    if (!g_debugLeak && (currentPercent < g_threshold || !reportIntervalElapsed)) {
        return;
    }

    size_t liveObjectSize = GetLiveObjectSize();
    size_t liveObjectPercent = liveObjectSize * DEC_TO_INT / limitSize;
    LOG_GC(INFO) << "ThresholdReachedDump live object percent is " << liveObjectPercent;
    if (liveObjectPercent < g_threshold) {
        return;
    }

    g_lastHeapDumpTime = currentTime;
    base::BlockHookScope blockScope;
    AppFreezeFilterCallback appfreezeCallback = Runtime::GetInstance()->GetAppFreezeFilterCallback();
    std::string eventConfig;
    bool shouldDump = appfreezeCallback == nullptr || appfreezeCallback(getprocpid(), true, eventConfig);
    GetEcmaGCKeyStats()->SendSysEventBeforeDump("thresholdReachedDump", GetHeapLimitSize(), liveObjectSize,
                                                eventConfig, "", 0, LOCAL_HEAP_STR);
    if (!shouldDump) {
        LOG_ECMA(WARN) << "ThresholdReachedDump but avoid freeze failed.";
        return;
    }
    LOG_ECMA(INFO) << "ThresholdReachedDump and avoid freeze success.";

    DumpSnapShotOption dumpOption;
    dumpOption.dumpFormat = DumpFormat::BINARY;
    dumpOption.isVmMode = true;
    dumpOption.isPrivate = false;
    dumpOption.captureNumericValue = false;
    dumpOption.isFullGC = false;
    dumpOption.isSimplify = true;
    dumpOption.isSync = false;
    dumpOption.isBeforeFill = false;
#ifdef PANDA_JS_ETS_HYBRID_MODE
    if (Runtime::GetInstance()->IsHybridVm()) {
        auto *hybridProfiler = HybridHeapProfiler::GetInstance();
        if (hybridProfiler == nullptr || !hybridProfiler->BinaryDump(ecmaVm_, dumpOption)) {
            LOG_ECMA(ERROR) << "[HybDump][Dyn] Threshold dump failed";
        }
        hasOOMDump_ = false;
        return;
    }
#endif
    HeapProfilerInterface *heapProfile = HeapProfilerInterface::GetInstance(ecmaVm_);
    heapProfile->DumpHeapSnapshotForOOM(dumpOption);
    hasOOMDump_ = false;
    HeapProfilerInterface::Destroy(ecmaVm_);
}
#endif

void Heap::RemoveGCListener(GCListenerId listenerId)
{
    gcListeners_.erase(listenerId);
}

void BaseHeap::WaitAllMarkTaskFinished()
{
    markTaskMonitor_->WaitAllTaskFinished();
}

void BaseHeap::WaitRunningMarkTaskFinished()
{
    markTaskMonitor_->WaitRunningTaskFinished();
}

void BaseHeap::WaitClearTaskFinished()
{
    LockHolder holder(waitClearTaskFinishedMutex_);
    while (!clearTaskFinished_) {
        waitClearTaskFinishedCV_.Wait(&waitClearTaskFinishedMutex_);
    }
}
}  // namespace panda::ecmascript
