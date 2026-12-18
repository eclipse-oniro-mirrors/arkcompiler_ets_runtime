/*
 * Copyright (c) 2021-2024 Huawei Device Co., Ltd.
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

#ifndef ECMASCRIPT_STRING_TABLE_H
#define ECMASCRIPT_STRING_TABLE_H

#include <array>
#include "common_components/taskpool/task.h"
#include "ecmascript/daemon/daemon_thread.h"
#include "ecmascript/ecma_string.h"
#include "ecmascript/js_tagged_value_wrapper.h"
#include "ecmascript/mem/c_containers.h"
#include "ecmascript/mem/space.h"
#include "ecmascript/mem/visitor.h"
#include "ecmascript/mem/shared_heap/string_table_gc_allocator.h"
#include "ecmascript/platform/mutex.h"
#include "ecmascript/tagged_array.h"
#include "ecmascript/string/base_string.h"
#include "ecmascript/string/chained_hash_map.h"

namespace panda::ecmascript {
class EcmaString;
class EcmaVM;
class JSPandaFile;
class JSThread;

// Slot GC mode of the current round: sweep rounds keep every live entry in place and
// sweep the regions; compact rounds park the main chain and relocate every live entry into
// to-regions, which the collector merges back at its STW finish. The collector sets the mode at
// its STW prepare, before it posts the pass.
enum class SlotGCPassMode { Sweep, Compact };

class EcmaStringTable;
class EcmaStringTableCleaner {
public:
    using IteratorPtr = std::shared_ptr<std::atomic<uint32_t>>;
    // Taskpool worker ids are 1-based, so N workers use 1..N and the inline (daemon-side) run of
    // the weak pass takes N + 1. The array therefore reserves one slot past the worker range and
    // one more, which keeps the inline slot from aliasing the last worker's allocator when N is
    // at its maximum.
    static constexpr uint32_t GC_ALLOCATOR_RESERVED_SLOTS = 2;
    EcmaStringTableCleaner(EcmaStringTable *stringTable) : stringTable_(stringTable) {}
    ~EcmaStringTableCleaner()
    {
        stringTable_ = nullptr;
    }
    void PostUpdateWeakRefTask(const WeakRootVisitor &visitor, const MarkVisitor &markVisitor);
    void JoinAndWaitUpdateWeakRefTask(const WeakRootVisitor &visitor, const MarkVisitor &markVisitor);
    void WaitUpdateWeakRefTaskFinished();

    void PostConcurrentUpdateWeakRefTask(const WeakRootVisitor &visitor, const MarkVisitor &markVisitor);
    void WaitConcurrentUpdateWeakRefTaskAndSuspend(JSThread *thread);
    void WaitConcurrentUpdateWeakRefTaskAndSuspendByDaemonThread(DaemonThread *dThread);
    void FinishConcurrentSweepInSTW(DaemonThread *dThread);
    void WaitConcurrentUpdateWeakRefTaskFinished();

    bool IsEnableConcurrentSweep() const
    {
        return enableConcurrentSweep_;
    }

    void SetEnableConcurrentSweep(bool enableConcurrentSweep)
    {
        enableConcurrentSweep_ = enableConcurrentSweep;
    }

    void SetSlotGCPassMode(SlotGCPassMode mode)
    {
        slotGCPassMode_ = mode;
    }

    SlotGCPassMode GetSlotGCPassMode() const
    {
        return slotGCPassMode_;
    }

    // The compaction pass's per-thread to-slot bump allocator for the given taskpool thread
    // index. The pass tasks and the tests that drive the pass by hand use it.
    StringTableGCAllocator &GetGCAllocator(uint32_t threadIndex)
    {
        ASSERT(threadIndex < gcAllocators_.size());
        return gcAllocators_[threadIndex];
    }

    // End of the compaction pass: returns every allocator's unused tail to its to-region.
    // Defined out of line because it calls StringTableGCAllocator::Finalize(), whose body lives in
    // string_table_gc_allocator-inl.h and is not visible to every includer of this header.
    void FinalizeGCAllocators();
private:
    NO_COPY_SEMANTIC(EcmaStringTableCleaner);
    NO_MOVE_SEMANTIC(EcmaStringTableCleaner);
    void ProcessUpdateWeakRef(IteratorPtr &iter, const WeakRootVisitor &visitor,
                              const MarkVisitor &markVisitor, uint32_t threadIndex,
                              SlotGCPassMode mode);
    void ProcessConcurrentUpdateWeakRef(IteratorPtr &iter, const WeakRootVisitor &visitor,
                                        const MarkVisitor &markVisitor, uint32_t threadIndex,
                                        SlotGCPassMode mode);
    void StartUpdateWeakRefTask();
    void WaitUpdateWeakRefTask();
    void WaitConcurrentUpdateWeakRefTask();
    void SignalUpdateWeakRefTaskFinish();
    void SignalUpdateWeakRefTaskPending();
    void SuspendAllAndFinishUpdatingWeakRef(JSThread *thread);
    void SuspendAllAndFinishUpdatingWeakRefByDaemonThread(DaemonThread *dThread);
    void FinishUpdatingWeakRefInternal();
    //only sweep rounds trigger the region sweep from the STW finish paths.
    void RequestSweepIfSweepMode();
    //tail of the SharedGC family's suspend finish - sweep or merge by round mode.
    void FinishSlotGCPhase();

    static inline uint32_t GetNextIndexId(IteratorPtr &iter)
    {
        return iter->fetch_add(1U, std::memory_order_relaxed);
    }

    static inline bool ReduceCountAndCheckFinish(EcmaStringTableCleaner *cleaner)
    {
        return (cleaner->PendingTaskCount_.fetch_sub(1U, std::memory_order_acq_rel) == 1U);
    }

    class UpdateWeakRefTask : public common::Task {
    public:
        UpdateWeakRefTask(IteratorPtr iter, EcmaStringTableCleaner *cleaner, const WeakRootVisitor &visitor,
                         const MarkVisitor &markVisitor, SlotGCPassMode mode)
            : common::Task(0), iter_(iter), cleaner_(cleaner), visitor_(visitor), markVisitor_(markVisitor),
              mode_(mode)
        {
        }
        ~UpdateWeakRefTask() = default;

        bool Run(uint32_t threadIndex) override;

        NO_COPY_SEMANTIC(UpdateWeakRefTask);
        NO_MOVE_SEMANTIC(UpdateWeakRefTask);

    private:
        IteratorPtr iter_;
        EcmaStringTableCleaner *cleaner_;
        const WeakRootVisitor &visitor_;
        const MarkVisitor &markVisitor_;
        SlotGCPassMode mode_;
    };

    class ConcurrentUpdateWeakRefTask : public common::Task {
    public:
        ConcurrentUpdateWeakRefTask(IteratorPtr iter, EcmaStringTableCleaner *cleaner,
                                   const WeakRootVisitor &visitor, const MarkVisitor &markVisitor,
                                   SlotGCPassMode mode)
            : common::Task(0), iter_(iter), cleaner_(cleaner), visitor_(visitor), markVisitor_(markVisitor),
              mode_(mode)
        {
        }
        ~ConcurrentUpdateWeakRefTask() = default;

        bool Run(uint32_t threadIndex) override;

        NO_COPY_SEMANTIC(ConcurrentUpdateWeakRefTask);
        NO_MOVE_SEMANTIC(ConcurrentUpdateWeakRefTask);

    private:
        IteratorPtr iter_;
        EcmaStringTableCleaner *cleaner_;
        WeakRootVisitor visitor_;
        MarkVisitor markVisitor_;
        SlotGCPassMode mode_;
    };

    // sweepWeakRefFinished_'s publication protocol — two paths, do not conflate:
    // - STW rounds: the worker that processes the last partition publishes FINISHED
    //   (ProcessUpdateWeakRef). At that point only the partitions are done: the allocator
    //   tail return and the sweep request still belong to the joiner
    //   (JoinAndWaitUpdateWeakRefTask), so on this path FINISHED must not be read as
    //   whole-round finalization.
    // - Concurrent rounds: workers publish PENDING when the partitions complete
    //   (ProcessConcurrentUpdateWeakRef); FINISHED is published only by the round
    //   finishers, after FinalizeGCAllocators and the suspend finish. There it means
    //   the weak-ref pass itself is finalized — not that the slot sweep workers have
    //   exited or that any region is reclaimed: the SharedCC/GlobalCC compact paths
    //   still merge the to-regions after the cleaner returns.
    enum class SweepState {
        SWEEPING,
        PENDING,
        FINISHED
    };

    IteratorPtr iter_;
    EcmaStringTable *stringTable_;
    std::atomic<uint32_t> PendingTaskCount_ {0U};
    bool enableConcurrentSweep_ {false};
    Mutex sweepWeakRefMutex_;
    SweepState sweepWeakRefFinished_ { SweepState::FINISHED };
    ConditionVariable sweepWeakRefCV_;
    std::array<StringTableGCAllocator,
               common::MAX_TASKPOOL_THREAD_NUM + GC_ALLOCATOR_RESERVED_SLOTS> gcAllocators_ {};
    SlotGCPassMode slotGCPassMode_ {SlotGCPassMode::Sweep};
    // The round's weak visitor, captured at post time for the STW finish: fresh entries
    // inserted after their partition was walked are judged there, not by the worker pass.
    // Post and finish run on the same thread and rounds are serialized, so no lock is needed.
    WeakRootVisitor concurrentRoundVisitor_ {};
};

class EcmaStringTableImpl final {
public:
    EcmaStringTableImpl() {}

    EcmaString *GetOrInternFlattenString(EcmaVM *vm, EcmaString *string);
    EcmaString *GetOrInternFlattenStringNoGC(EcmaVM *vm, EcmaString *string);
    EcmaString *GetOrInternStringFromCompressedSubString(EcmaVM *vm, const JSHandle<EcmaString> &string,
                                                         uint32_t offset, uint32_t utf8Len);
    EcmaString *GetOrInternString(EcmaVM *vm, EcmaString *string);

    template <typename LoaderCallback, typename EqualsCallback>
    EcmaString *GetOrInternString(EcmaVM *vm, uint32_t hashcode, LoaderCallback loaderCallback,
                                  EqualsCallback equalsCallback);
    EcmaString *GetOrInternString(EcmaVM *vm, const JSHandle<EcmaString> &firstString,
                                  const JSHandle<EcmaString> &secondString);
    EcmaString *GetOrInternString(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf8Len, bool canBeCompress,
                                  MemSpaceType type = MemSpaceType::SHARED_OLD_SPACE);
    EcmaString *GetOrInternString(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf16Len, MemSpaceType type);
    EcmaString *GetOrInternString(EcmaVM *vm, const uint16_t *utf16Data, uint32_t utf16Len, bool canBeCompress);
    // This is ONLY for JIT Thread, since JIT could not create JSHandle so need to allocate String with holding
    // lock_ --- need to support JSHandle
    EcmaString *GetOrInternStringWithoutJSHandleForJit(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf16Len,
                                                       MemSpaceType type);
    EcmaString *GetOrInternStringWithoutJSHandleForJit(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf8Len,
                                                       bool canBeCompress, MemSpaceType type);
    EcmaString *TryGetInternString(JSThread *thread, const JSHandle<EcmaString> &string);

    void UpdateWeakRef(const WeakRootVisitor &visitor, const MarkVisitor &markVisitor, uint32_t partitionID,
                       StringTableGCAllocator &gcAllocator, SlotGCPassMode mode);

    void ConcurrentUpdateWeakRef(const WeakRootVisitor &visitor, const MarkVisitor &markVisitor,
                                 uint32_t partitionID, StringTableGCAllocator &gcAllocator,
                                 SlotGCPassMode mode);

    bool CheckStringTableValidity(JSThread *thread);

    NO_COPY_SEMANTIC(EcmaStringTableImpl);
    NO_MOVE_SEMANTIC(EcmaStringTableImpl);

    /**
     *
     * These are some "incorrect" functions, which need to fix the call chain to be removed.
     *
     */
    // This should only call in Debugger Signal, and need to fix and remove
    EcmaString *GetOrInternStringThreadUnsafe(EcmaVM *vm, const JSHandle<EcmaString> firstString,
                                              const JSHandle<EcmaString> secondString);
    // This should only call in Debugger Signal, and need to fix and remove
    EcmaString* GetOrInternStringThreadUnsafe(EcmaVM* vm, const uint8_t* utf8Data, uint32_t utf8Len,
                                              bool canBeCompress);

    // Internal use only: the GC sweep drives the table through this map. Its entries live in the
    // shared string table space, so they are never deleted individually, only released with their region.
    ChainedHashMap *GetChainedHashMap() const
    {
        return const_cast<ChainedHashMap *>(&chainedHashMap_);
    }
private:
    ChainedHashMap chainedHashMap_;
};


class EcmaStringTable final {
public:
    EcmaStringTable()
    {
        cleaner_ = new EcmaStringTableCleaner(this);
    }

    ~EcmaStringTable()
    {
        if (cleaner_ != nullptr) {
            delete cleaner_;
            cleaner_ = nullptr;
        }
    }

    EcmaString *GetOrInternFlattenString(EcmaVM *vm, EcmaString *string);
    EcmaString *GetOrInternFlattenStringNoGC(EcmaVM *vm, EcmaString *string);
    EcmaString *GetOrInternStringFromCompressedSubString(EcmaVM *vm, const JSHandle<EcmaString> &string,
                                                         uint32_t offset, uint32_t utf8Len);
    EcmaString *GetOrInternString(EcmaVM *vm, EcmaString *string);

    template <typename LoaderCallback, typename EqualsCallback>
    EcmaString *GetOrInternString(EcmaVM *vm, uint32_t hashcode, LoaderCallback loaderCallback,
                                  EqualsCallback equalsCallback);
    EcmaString *GetOrInternString(EcmaVM *vm, const JSHandle<EcmaString> &firstString,
                                  const JSHandle<EcmaString> &secondString);
    EcmaString *GetOrInternString(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf8Len, bool canBeCompress,
                                  MemSpaceType type = MemSpaceType::SHARED_OLD_SPACE);
    EcmaString *GetOrInternString(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf16Len, MemSpaceType type);
    EcmaString *GetOrInternString(EcmaVM *vm, const uint16_t *utf16Data, uint32_t utf16Len, bool canBeCompress);
    // This is ONLY for JIT Thread, since JIT could not create JSHandle so need to allocate String with holding
    // lock_ --- need to support JSHandle
    EcmaString *GetOrInternStringWithoutJSHandleForJit(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf16Len,
                                                       MemSpaceType type);
    EcmaString *GetOrInternStringWithoutJSHandleForJit(EcmaVM *vm, const uint8_t *utf8Data, uint32_t utf8Len,
                                                       bool canBeCompress, MemSpaceType type);
    EcmaString *TryGetInternString(JSThread *thread, const JSHandle<EcmaString> &string);

    void UpdateWeakRef(const WeakRootVisitor &visitor, const MarkVisitor &markVisitor, uint32_t partitionID,
                       StringTableGCAllocator &gcAllocator, SlotGCPassMode mode);
    void ConcurrentUpdateWeakRef(const WeakRootVisitor &visitor, const MarkVisitor &markVisitor,
                                 uint32_t partitionID, StringTableGCAllocator &gcAllocator,
                                 SlotGCPassMode mode);

    bool CheckStringTableValidity(JSThread *thread);

    // Publishing the visitor is what opens the window; `markFreshEntries` selects whether a new
    // entry is marked (sweep round) or only to-space tagged (compact round), see
    // ChainedHashMap::StartUpdatingWeakRef().
    void StartUpdatingWeakRef(const MarkVisitor &visitor, bool markFreshEntries = true)
    {
        impl_.GetChainedHashMap()->StartUpdatingWeakRef(visitor, markFreshEntries);
    }

    void FinishUpdatingWeakRef()
    {
        impl_.GetChainedHashMap()->FinishUpdatingWeakRef();
    }

    EcmaStringTableCleaner *GetCleaner()
    {
        return cleaner_;
    }

    void WaitUpdateWeakRefTaskFinished()
    {
        cleaner_->WaitUpdateWeakRefTaskFinished();
    }

    void TransferToNativeAndWaitUpdateWeakRefTaskFinished(JSThread *thread);
    void FinishConcurrentSweepInSTW(DaemonThread *dThread)
    {
        cleaner_->FinishConcurrentSweepInSTW(dThread);
    }
    void WaitConcurrentUpdateWeakRefTaskFinished()
    {
        cleaner_->WaitConcurrentUpdateWeakRefTaskFinished();
    }

    bool IsUpdatingWeakRef() const
    {
        return impl_.GetChainedHashMap()->IsUpdatingWeakRef();
    }

    bool IsInUse() const
    {
        return impl_.GetChainedHashMap()->GetInuseCount() > 0;
    }

    ChainedHashMap *GetChainedHashMap() const
    {
        return impl_.GetChainedHashMap();
    }

private:
    NO_COPY_SEMANTIC(EcmaStringTable);
    NO_MOVE_SEMANTIC(EcmaStringTable);

    /**
     *
     * These are some "incorrect" functions, which need to fix the call chain to be removed.
     *
     */
    // This should only call in Debugger Signal, and need to fix and remove
    EcmaString *GetOrInternStringThreadUnsafe(EcmaVM *vm, const JSHandle<EcmaString> firstString,
                                              const JSHandle<EcmaString> secondString);
    // This should only call in Debugger Signal, and need to fix and remove
    EcmaString* GetOrInternStringThreadUnsafe(EcmaVM* vm, const uint8_t* utf8Data, uint32_t utf8Len,
                                              bool canBeCompress);

    EcmaStringTableImpl impl_;

    EcmaStringTableCleaner *cleaner_ = nullptr;
    friend class SnapshotProcessor;
    friend class BaseDeserializer;
};

class SingleCharTable : public TaggedArray {
public:
    static SingleCharTable *Cast(TaggedObject *object)
    {
        return reinterpret_cast<SingleCharTable*>(object);
    }
    static JSTaggedValue CreateSingleCharTable(JSThread *thread);
    JSTaggedValue GetStringFromSingleCharTable(JSThread *thread, int32_t ch)
    {
        return Get(thread, ch);
    }
private:
    SingleCharTable() = default;
    ~SingleCharTable() = default;
    NO_COPY_SEMANTIC(SingleCharTable);
    NO_MOVE_SEMANTIC(SingleCharTable);
    static constexpr uint32_t MAX_ONEBYTE_CHARCODE = 128; // 0X00-0X7F
};
}  // namespace panda::ecmascript

#endif  // ECMASCRIPT_STRING_TABLE_H
