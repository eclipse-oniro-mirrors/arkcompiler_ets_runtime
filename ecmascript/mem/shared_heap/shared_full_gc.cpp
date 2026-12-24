/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "ecmascript/mem/shared_heap/shared_full_gc-inl.h"

#include "ecmascript/dfx/hprof/moved_object_scanner.h"

#include "common_components/taskpool/taskpool.h"
#include "ecmascript/ecma_string_table.h"
#include "ecmascript/mem/shared_heap/shared_concurrent_marker.h"
#include "ecmascript/mem/shared_heap/string_table_visitor.h"
#include "ecmascript/mem/shared_heap/shared_concurrent_sweeper.h"
#include "ecmascript/mem/shared_heap/shared_gc_marker-inl.h"
#include "ecmascript/mem/shared_heap/string_table_space-inl.h"
#include "ecmascript/string/base_string-inl.h"
#include "ecmascript/string/chained_hash_map-inl.h"

namespace panda::ecmascript {
void SharedFullGC::RunPhases()
{
    ASSERT("SharedFullGC should be disabled" && !g_isEnableCMCGC);
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, ("SharedFullGC::RunPhases;GCReason"
        + std::to_string(static_cast<int>(sHeap_->GetEcmaGCStats()->GetGCReason()))
        + ";Sensitive" + std::to_string(static_cast<int>(sHeap_->GetSensitiveStatus()))
        + ";IsInBackground" + std::to_string(Runtime::GetInstance()->IsInBackground())
        + ";Startup" + std::to_string(static_cast<int>(sHeap_->GetStartupStatus()))
        + ";Old" + std::to_string(sHeap_->GetOldSpace()->GetCommittedSize())
        + ";huge" + std::to_string(sHeap_->GetHugeObjectSpace()->GetCommittedSize())
        + ";NonMov" + std::to_string(sHeap_->GetNonMovableSpace()->GetCommittedSize())
        + ";TotCommit" + std::to_string(sHeap_->GetCommittedSize())
        + ";NativeBindingSize" + std::to_string(sHeap_->GetNativeSizeAfterLastGC())
        + ";NativeLimitGC" + std::to_string(sHeap_->GetNativeSizeTriggerSharedGC())
        + ";NativeLimitCM" + std::to_string(sHeap_->GetNativeSizeTriggerSharedCM())).c_str(), "");
    TRACE_GC(GCStats::Scope::ScopeId::TotalGC, sHeap_->GetEcmaGCStats());
    Initialize();
    Mark();
    Sweep();
    Finish();
}

void SharedFullGC::Initialize()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedFullGC::Initialize", "");
    TRACE_GC(GCStats::Scope::ScopeId::Initialize, sHeap_->GetEcmaGCStats());
    sHeap_->Prepare(true);
    // Prepare(true) only guarantees the weak-ref task finished. On the concurrent finisher path
    // it can post the slot sweep after Prepare's first sweeper wait, so join and drain it here.
    // This must stay inside the collector's SuspendAll and before Reset(true) / the slot mark
    // clear below: the sweep decides liveness from those marks, so running it after the clear
    // would free live entries.
    sHeap_->GetStringTableSweeper()->EnsureTaskFinished();
    if (UNLIKELY(sHeap_->CheckOngoingConcurrentMarking())) {
        // Concurrent shared mark should always trigger shared gc without moving.
        sHeap_->GetConcurrentMarker()->Reset(true);
    }
    sHeap_->GetAppSpawnSpace()->EnumerateRegions([](Region *current) {
        current->ClearMarkGCBitset();
        current->ClearCrossRegionRSet();
    });
    sHeap_->EnumerateOldSpaceRegions([](Region *current) {
        ASSERT(current->InSharedSweepableSpace());
        current->ResetAliveObject();
    });
    // Same reason as in SharedGC::Initialize(): the slot marks of the previous round must be gone.
    sHeap_->GetStringTableSpace()->EnumerateRegions([](Region *current) {
        current->ClearMarkGCBitset();
        current->ResetAliveObject();
    });
    sWorkManager_->Initialize(TriggerGCType::SHARED_FULL_GC, SharedParallelMarkPhase::SHARED_COMPRESS_TASK, 0);
}

void SharedFullGC::MarkRoots(SharedMarkType markType, RootVisitor &rootVisitor)
{
    SharedGCMovableMarker *marker = static_cast<SharedGCMovableMarker*>(sHeap_->GetSharedGCMovableMarker());
    marker->MarkRoots(rootVisitor, markType);
}

void SharedFullGC::Mark()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedFullGC::Mark", "");
    TRACE_GC(GCStats::Scope::ScopeId::Mark, sHeap_->GetEcmaGCStats());
    SharedGCMovableMarker *marker = sHeap_->GetSharedGCMovableMarker();

    SharedFullGCRunner sRunner(sHeap_, sWorkManager_->GetSharedGCWorkNodeHolder(DAEMON_THREAD_INDEX));
    SharedFullGCMarkRootVisitor &rootVisitor = sRunner.GetMarkRootVisitor();
    SharedFullGCMarkLocalToShareRSetVisitor &rSetVisitor = sRunner.GetMarkLocalToShareRSetVisitor();

    MarkRoots(SharedMarkType::NOT_CONCURRENT_MARK, rootVisitor);
    marker->ProcessLocalToShareRSet(rSetVisitor);
    marker->ProcessMarkStack(DAEMON_THREAD_INDEX);
    marker->MergeBackAndResetRSetWorkListHandler();
    sHeap_->WaitRunningMarkTaskFinished();
#if ECMASCRIPT_ENABLE_ARK_STEED
    // SharedFullGC keeps mutators suspended, so no embedded references can be installed after root marking.
    // Keep patching after marking finishes and before Sweep can invoke external callbacks.
    if (marker->hasEmbeddedRefs_) {
        Runtime::GetInstance()->GCIterateThreadList([](JSThread *thread) {
            Heap *heap = const_cast<Heap *>(thread->GetEcmaVM()->GetHeap());
            if (!heap->GetEmbeddedCodeRefSet()->UpdateSharedTargets()) {
                LOG_GC(FATAL) << "Failed to update ArkSteed embedded shared-heap references";
            }
        });
    }
#endif
}

void SharedFullGC::Sweep()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedFullGC::Sweep", "");
    TRACE_GC(GCStats::Scope::ScopeId::Sweep, sHeap_->GetEcmaGCStats());
    auto stringTableCleaner = Runtime::GetInstance()->GetEcmaStringTable()->GetCleaner();
    //FullGC forces the compact mode - the whole heap is being rebuilt anyway - except
    // the appspawn round, which must not move regions that child processes share: it sweeps.
    const bool slotGCCompact = !isAppspawn_;
    if (slotGCCompact) {
        // Park the slot regions before the weak pass: its fused walk relocates every live entry
        // out of them, so the table compacts with no separate copy or chain-rebuild phase.
        sHeap_->GetStringTableSpace()->PrepareForCompaction();
    }
    stringTableCleaner->SetSlotGCPassMode(
        slotGCCompact ? SlotGCPassMode::Compact : SlotGCPassMode::Sweep);
    UpdateRecordWeakReference();
    WeakRootVisitor gcUpdateWeak = [](TaggedObject *header) {
        Region *objectRegion = Region::ObjectAddressToRange(header);
        if (!objectRegion) {
            // existence of string table entry with null value is possible
            // only if concurrent sweeping for string table is enabled
            return reinterpret_cast<TaggedObject *>(ToUintPtr(nullptr));
        }
        if (objectRegion->InSharedOldSpace()) {
            MarkWord markWord(header, RELAXED_LOAD);
            if (markWord.IsForwardingAddress()) {
                return markWord.ToForwardingAddress();
            }
            return reinterpret_cast<TaggedObject *>(ToUintPtr(nullptr));
        }
        if (!objectRegion->InSharedSweepableSpace() || objectRegion->Test(header)) {
            return header;
        }
        return reinterpret_cast<TaggedObject *>(ToUintPtr(nullptr));
    };
    stringTableCleaner->PostUpdateWeakRefTask(gcUpdateWeak, GetSharedStringTableMarkVisitor());
    Runtime::GetInstance()->ProcessSharedDelete(gcUpdateWeak);
    Runtime::GetInstance()->GCIterateThreadList([&](JSThread *thread) {
        ASSERT(thread->IsSuspended() || thread->HasLaunchedSuspendAll());
        thread->IterateWeakRoots(gcUpdateWeak);
        thread->IterateWeakEcmaGlobalStorage(gcUpdateWeak, GCKind::SHARED_GC);
        thread->GetEcmaVM()->ProcessSnapShotEnv(gcUpdateWeak);
        const_cast<Heap*>(thread->GetEcmaVM()->GetHeap())->ResetTlab();
        thread->ClearVMCachedConstantPool();
    });

    // The join runs the pass and, for the appspawn sweep round, triggers the region sweep
    // itself; the compact round skips the sweep and Finish merges the to-regions.
    stringTableCleaner->JoinAndWaitUpdateWeakRefTask(gcUpdateWeak,
                                                     GetSharedStringTableMarkVisitor());
    sHeap_->GetSweeper()->Sweep(true);
    sHeap_->GetSweeper()->PostTask(true);
}

void SharedFullGC::Finish()
{
    ECMA_BYTRACE_NAME(HITRACE_LEVEL_COMMERCIAL, HITRACE_TAG_ARK, "SharedFullGC::Finish", "");
    TRACE_GC(GCStats::Scope::ScopeId::Finish, sHeap_->GetEcmaGCStats());
    MovedObjectScanner::ScanSharedFullGC(sHeap_);
    sHeap_->SwapOldSpace();
    sWorkManager_->Finish();
    if (!isAppspawn_) {
        //the compact round's to-regions rejoin the main chain at the collector's own STW
        // finish, before the reclaim below frees the parked from-regions.
        ASSERT(!Runtime::GetInstance()->GetEcmaStringTable()->IsUpdatingWeakRef());
        sHeap_->GetStringTableSpace()->MergeToGCRegions();
        sHeap_->Reclaim(TriggerGCType::SHARED_FULL_GC);
    } else {
        sHeap_->ReclaimForAppSpawn();
    }

    sHeap_->TryFillSweptRegions();
}

void SharedFullGC::UpdateRecordWeakReference()
{
    auto processWeakReference = [this](SharedGCWorkNodeHolder *holder) {
        ForEachReferenceType([this, holder](auto referenceTypeWrapper) {
            constexpr ReferenceType refType = decltype(referenceTypeWrapper)::value;
            DrainRecordWeakReferenceQueue<refType>(holder);
        });
    };
    auto totalThreadCount = common::Taskpool::GetCurrentTaskpool()->GetTotalThreadNum() + 1;
    for (uint32_t i = 0; i < totalThreadCount; i++) {
        processWeakReference(sWorkManager_->GetSharedGCWorkNodeHolder(i));
    }
    sWorkManager_->ForEachExtraTemporaryWorkNodeHolder(processWeakReference);
}

template <ReferenceType refType>
void SharedFullGC::DrainRecordWeakReferenceQueue(SharedGCWorkNodeHolder *holder)
{
    auto queue = holder->GetWeakReferenceQueue<refType>();
    while (true) {
        auto obj = queue->PopBack();
        if (UNLIKELY(obj == nullptr)) {
            break;
        }
        ObjectSlotBase<refType> slot(ToUintPtr(obj));
        TaggedValueType<refType> value = slot.GetTaggedValue();
        ASSERT(value.IsWeak());
        auto header = value.GetTaggedWeakRef();
        Region *objectRegion = Region::ObjectAddressToRange(header);
        if (!objectRegion->InSharedOldSpace()) {
            if (!objectRegion->Test(header)) {
                slot.Clear();
            }
        } else {
            MarkWord markWord(header, RELAXED_LOAD);
            if (markWord.IsForwardingAddress()) {
                slot.UpdateWeak(ToUintPtr(markWord.ToForwardingAddress()));
            } else {
                slot.Clear();
            }
        }
    }
}

void SharedFullGC::ResetWorkManager(SharedGCWorkManager *sWorkManager)
{
    sWorkManager_ = sWorkManager;
}
}  // namespace panda::ecmascript
