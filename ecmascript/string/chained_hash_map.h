/*
* Copyright (c) 2025 Huawei Device Co., Ltd.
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

#ifndef ECMASCRIPT_STRING_TABLE_CHAINED_HASH_MAP_H
#define ECMASCRIPT_STRING_TABLE_CHAINED_HASH_MAP_H

#include <memory>
#include <mutex>
#include <new>

#include "base/common.h"
#include "common_components/heap/heap.h"
#include "common_components/log/log.h"
#include "ecmascript/ecma_macros.h"
#include "ecmascript/mem/visitor.h"
#include "ecmascript/string/base_string-inl.h"
#include "ecmascript/string/base_string.h"
#include "ecmascript/string/entry_allocator.h"
#include "objects/readonly_handle.h"

namespace panda::ecmascript {
class TaggedObject;
class JSThread;
class ChainedHashMapConfig {
public:
    static constexpr uint32_t SWEEP_PARTITION_BIT = 11U;
    static constexpr uint32_t SWEEP_PARTITION_COUNT = (1 << SWEEP_PARTITION_BIT);
    // MAP_BIT (bucket-count exponent) is configurable at runtime via the system
    // parameter "const.ark.string_table_map_bit"; see GetConfiguredMapBit().
    // MIN_MAP_BIT == SWEEP_PARTITION_BIT keeps MAP_SIZE a multiple of
    // SWEEP_PARTITION_COUNT so sweeping can split the map evenly.
    // MAX_MAP_BIT bounds the array to 1 << 24 buckets and keeps the index within uint32_t.
    static constexpr uint32_t DEFAULT_MAP_BIT = 16U;
    static constexpr uint32_t MIN_MAP_BIT = SWEEP_PARTITION_BIT;
    static constexpr uint32_t MAX_MAP_BIT = 24U;
    enum SlotBarrier { NeedSlotBarrier, NoSlotBarrier };
    enum LivePolicy { MarkLive, RelocateLive };
};

// Defined in chained_hash_map.cpp to keep the OHOS parameter dependency out of
// this widely-included header.
uint32_t GetConfiguredMapBit();

class ChainedHashMapEntry final {
public:
    // Do not use 57-64bits, HWAsan uses 57-64 bits as pointer tag
    static constexpr uint64_t POINTER_LENGTH = 48;
    // Used by CMC concurrent sweep to tag entries inserted during sweeping.
    // The tag is cleared during sweep finalization.
    static constexpr uint64_t TO_SPACE_TAG_MASK = 1ULL << POINTER_LENGTH;

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // A slice of the entry's mix hashcode packed above the pointer bits of
    // bitField_ (bit 48 is the CMC to-space tag). FindInChain compares it
    // against the lookup key to skip entries whose hash cannot match without
    // dereferencing the stored string. Under HWAsan, pointers carry a tag in
    // the top byte (bits 56-63), so the slice is limited to 7 bits; otherwise
    // 15 bits are used for a stronger filter.
#ifdef USE_HWASAN
    static constexpr uint32_t PARTIAL_HASH_BITS = 7;
#else
    static constexpr uint32_t PARTIAL_HASH_BITS = 15;
#endif
    static constexpr uint64_t PARTIAL_HASH_SHIFT = 49;
    static constexpr uint64_t PARTIAL_HASH_FIELD_MASK =
        ((1ULL << PARTIAL_HASH_BITS) - 1) << PARTIAL_HASH_SHIFT;
    static constexpr uint32_t PARTIAL_HASH_KEY_SHIFT = 32U - PARTIAL_HASH_BITS;
#endif

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    static constexpr uint64_t FORWARDING_EXTRA_MASK = PARTIAL_HASH_FIELD_MASK;
#else
    static constexpr uint64_t FORWARDING_EXTRA_MASK = 0;
#endif

    using Pointer = common::BitField<uint64_t, 0, POINTER_LENGTH>;
    // BitField view of the CMC concurrent-sweep to-space tag.
    using ToSpaceBit = Pointer::NextFlag;

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    ChainedHashMapEntry(BaseString* v, uint32_t hash = 0): overflow_(nullptr)
    {
        // CMC GC assumes strings are non-young objects and skips them during young GC.
        ASSERT_LOGF(common::Heap::GetHeap().IsHeapAddress(v) ? common::Heap::GetHeap().InRecentSpace(v) == false
                                                             : true,
                    "Violate CMC-GC assumption: should not be young object");
        StoreWord(reinterpret_cast<uint64_t>(v) |
                    (static_cast<uint64_t>(hash >> PARTIAL_HASH_KEY_SHIFT) << PARTIAL_HASH_SHIFT));
    }

    // Build an entry with an optional CMC concurrent-sweep to-space tag.
    ChainedHashMapEntry(BaseString* v, bool toSpaceTag, uint32_t hash = 0): overflow_(nullptr)
    {
        if (toSpaceTag) {
            StoreWord((TO_SPACE_TAG_MASK | reinterpret_cast<uint64_t>(v) |
                         (static_cast<uint64_t>(hash >> PARTIAL_HASH_KEY_SHIFT) << PARTIAL_HASH_SHIFT)));
        } else {
            StoreWord(reinterpret_cast<uint64_t>(v) |
                        (static_cast<uint64_t>(hash >> PARTIAL_HASH_KEY_SHIFT) << PARTIAL_HASH_SHIFT));
        }
    }
#else
    ChainedHashMapEntry(BaseString* v): overflow_(nullptr)
    {
        // CMC GC assumes strings are non-young objects and skips them during young GC.
        ASSERT_LOGF(common::Heap::GetHeap().IsHeapAddress(v) ? common::Heap::GetHeap().InRecentSpace(v) == false
                                                             : true,
                    "Violate CMC-GC assumption: should not be young object");
        StoreWord(reinterpret_cast<uint64_t>(v));
    }

    // Build an entry with an optional CMC concurrent-sweep to-space tag.
    ChainedHashMapEntry(BaseString* v, bool toSpaceTag): overflow_(nullptr)
    {
        if (toSpaceTag) {
            StoreWord((TO_SPACE_TAG_MASK | reinterpret_cast<uint64_t>(v)));
        } else {
            StoreWord(reinterpret_cast<uint64_t>(v));
        }
    }
#endif

    ChainedHashMapEntry(uint64_t copiedWord, ChainedHashMapEntry* copiedNext)
        : bitField_(copiedWord), overflow_(copiedNext) {}

    template<ChainedHashMapConfig::SlotBarrier SlotBarrier>
    static BaseString* ValueFromWord(uint64_t word)
    {
        uint64_t value = Pointer::Decode(word);
        if constexpr (SlotBarrier == ChainedHashMapConfig::NoSlotBarrier) {
            return reinterpret_cast<BaseString*>(static_cast<uintptr_t>(value));
        }
        return reinterpret_cast<BaseString*>(
            static_cast<uintptr_t>(Barriers::ReadBarrierForStringTableSlot(value, JSThread::GetCurrent())));
    }

    template<ChainedHashMapConfig::SlotBarrier SlotBarrier>
    BaseString* Value() const
    {
        return ValueFromWord<SlotBarrier>(bitField_.load(std::memory_order_relaxed));
    }

    void SetValue(BaseString* v)
    {
        // CMC GC assumes strings are non-young objects and skips them during young GC.
        ASSERT_LOGF(common::Heap::GetHeap().IsHeapAddress(v) ? common::Heap::GetHeap().InRecentSpace(v) == false
                                                             : true,
                    "Violate CMC-GC assumption: should not be young object");
        // A bucket has a single weak-pass writer. Mutators only publish new entries.
        StoreWord(WithValue(LoadWord(), v));
    }

    static uint64_t WithValue(uint64_t word, BaseString* value)
    {
        return (word & FORWARDING_EXTRA_MASK) | reinterpret_cast<uint64_t>(value);
    }

    // Clear the CMC concurrent-sweep to-space tag during sweep finalization.
    void ClearToSpaceTag()
    {
        bitField_.fetch_and(~TO_SPACE_TAG_MASK, std::memory_order_relaxed);
    }

    std::atomic<ChainedHashMapEntry*>& Overflow()
    {
        return overflow_;
    }

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // Returns the cached top bits of the stored string's mix hashcode.
    uint32_t GetPartialHash() const
    {
        return static_cast<uint32_t>((LoadWord() >> PARTIAL_HASH_SHIFT) & ((1ULL << PARTIAL_HASH_BITS) - 1));
    }
#endif

    // Query whether an entry was inserted during CMC concurrent sweeping.
    bool IsToSpaceObject() const
    {
        return ToSpaceBit::Decode(bitField_.load(std::memory_order_relaxed));
    }

    static constexpr uint64_t FORWARDING_TAG = 1ULL;

    static bool TryGetForwarded(uint64_t word, uintptr_t& out)
    {
        if ((word & FORWARDING_TAG) == 0) {
            return false;
        }
        out = static_cast<uintptr_t>(word & ~(FORWARDING_TAG | FORWARDING_EXTRA_MASK));
        return true;
    }

    bool TryGetForwarded(uintptr_t& out) const
    {
        return TryGetForwarded(bitField_.load(std::memory_order_relaxed), out);
    }

    bool IsForwarding() const
    {
        uintptr_t forwarded = 0;
        return TryGetForwarded(forwarded);
    }

    void SetForwarding(uintptr_t newAddress)
    {
        SetForwarding(newAddress, LoadWord());
    }

    void SetForwarding(uintptr_t newAddress, uint64_t sourceWord)
    {
        ASSERT((newAddress & FORWARDING_TAG) == 0);
        ASSERT((static_cast<uint64_t>(newAddress) & FORWARDING_EXTRA_MASK) == 0);
        const uint64_t hash = sourceWord & FORWARDING_EXTRA_MASK;
        bitField_.store(static_cast<uint64_t>(newAddress) | FORWARDING_TAG | hash, std::memory_order_release);
    }

    uintptr_t GetForwardingAddress() const
    {
        uintptr_t forwarded = 0;
        [[maybe_unused]] bool isForwarding = TryGetForwarded(forwarded);
        ASSERT(isForwarding);
        return forwarded;
    }

    uint64_t LoadWord(std::memory_order order = std::memory_order_relaxed) const
    {
        return bitField_.load(order);
    }

    void StoreWord(uint64_t word)
    {
        bitField_.store(word, std::memory_order_relaxed);
    }

    // Follows the forwarding when `word` — a relaxed snapshot of entry->bitField_
    // taken by the caller — tags one. The address must come from an acquire re-read of
    // the same field: that is the object SetForwarding release-stored, so the acquire
    // pairs with it and orders the target entry's subsequent relaxed reads after the
    // publication. Forwarding is a one-shot sticky publication, so a probe that saw
    // the tag cannot regress to a pre-forwarding word on the re-read. The decode runs
    // in ordinary code, never only inside the assertions.
    static ChainedHashMapEntry* ResolveForwarded(ChainedHashMapEntry* entry, uint64_t word)
    {
        uintptr_t forwarded = 0;
        if (TryGetForwarded(word, forwarded)) {
            uint64_t fwdWord = entry->LoadWord(std::memory_order_acquire);
            [[maybe_unused]] bool stillForwarded = TryGetForwarded(fwdWord, forwarded);
            ASSERT(stillForwarded);
            entry = reinterpret_cast<ChainedHashMapEntry*>(forwarded);
            ASSERT(!entry->IsForwarding());
        }
        return entry;
    }

    // Single-probe entry point for callers that have not read the entry yet: one relaxed
    // load on the fast path, and the acquire re-read only when a forwarding is followed.
    static ChainedHashMapEntry* ResolveForwarded(ChainedHashMapEntry* entry)
    {
        return entry == nullptr ? nullptr : ResolveForwarded(entry, entry->LoadWord());
    }

private:
    // Atomic storage eliminates the data race between the concurrent weak-ref pass
    // (GC workers write SetValue/SetForwarding) and mutator reads (LoadWord).
    std::atomic<uint64_t> bitField_ {};
    std::atomic<ChainedHashMapEntry*> overflow_;
};

constexpr size_t CHAINED_HASH_MAP_ENTRY_BYTES = 16;
static_assert(sizeof(ChainedHashMapEntry) == CHAINED_HASH_MAP_ENTRY_BYTES,
              "ChainedHashMapEntry must fit the shared string table's 16-byte slot");

class ChainedHashMap {
public:
    using Entry = ChainedHashMapEntry;
    ChainedHashMap()
        : mapBit_(GetConfiguredMapBit()),
          mapSize_(1U << mapBit_),
          mapBitMask_(mapSize_ - 1U),
          sweepPartitionToMapShift_(mapBit_ - ChainedHashMapConfig::SWEEP_PARTITION_BIT),
          buckets_(nullptr)
    {
        // MIN_MAP_BIT == SWEEP_PARTITION_BIT guarantees this sweep invariant.
        ASSERT(mapBit_ >= ChainedHashMapConfig::SWEEP_PARTITION_BIT);

        buckets_.reset(new (std::nothrow) std::atomic<ChainedHashMapEntry*>[mapSize_]);
        if (buckets_ == nullptr) {
            LOG_COMMON(FATAL) << "ChainedHashMap: failed to allocate bucket array";
            UNREACHABLE_CC();
        }
        for (uint32_t i = 0; i < mapSize_; i++) {
            buckets_[i].store(nullptr, std::memory_order_relaxed);
        }
    }

    ~ChainedHashMap()
    {
        Clear();
    };

    uint32_t GetMapSize() const
    {
        return mapSize_;
    }

    uint32_t GetMapBitMask() const
    {
        return mapBitMask_;
    }

    // Calls fn(bucketHead, bucketIndex) for every non-empty bucket in the given
    // sweep partition. Bucket heads are loaded with `order`: concurrent weak-ref
    // callers pass acquire so a freshly inserted head's construction is visible
    // (Insert() publishes it with a release store); stop-the-world callers keep
    // the relaxed default — SuspendAll already orders them with every mutator
    // write.
    template<typename Fn>
    void ForEachBucketHeadInPartition(uint32_t partitionID, Fn&& fn,
                                      std::memory_order order = std::memory_order_relaxed);

    void Clear()
    {
        for (uint32_t i = 0; i < mapSize_; i++) {
            // Atomically replace the bucket head with nullptr and obtain the old head.
            buckets_[i].exchange(nullptr, std::memory_order_relaxed);
        }
    }

    // Access bucket heads for production sweep paths and tests.
    const std::atomic<ChainedHashMapEntry*>& GetBucket(uint32_t index) const
    {
        DCHECK_CC(index < mapSize_);
        return buckets_[index];
    }

    // Caller must hold the mutex (or be in a single-threaded GC/debugger context),
    // and oldEntry must have been re-read from the bucket after the caller's last
    // GC-capable operation: the STW string-table sweep frees entries and rewrites
    // buckets without taking the mutex, so Entry pointers do not survive a safepoint.
    // Performs two sequential release stores without CAS.
    void Insert(const uint32_t mapIndex, Entry* oldEntry, Entry* newEntry)
    {
        newEntry->Overflow().store(oldEntry, std::memory_order_release);
        buckets_[mapIndex].store(newEntry, std::memory_order_release);
    }

    void StoreBucket(uint32_t mapIndex, Entry* newEntry)
    {
        buckets_[mapIndex].store(newEntry, std::memory_order_relaxed);
    }

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // Lock-free bucket-head publication used by the LoadOrStore fast path.
    // On failure, expected receives the current bucket head.
    bool CompareExchangeBucket(uint32_t mapIndex, Entry*& expected, Entry* newEntry)
    {
        return buckets_[mapIndex].compare_exchange_strong(expected, newEntry);
    }
#endif

    uint32_t GetInuseCount() const
    {
        return inuseCount_.load();
    }

    void IncreaseInuseCount()
    {
        inuseCount_.fetch_add(1);
    }

    void DecreaseInuseCount()
    {
        inuseCount_.fetch_sub(1);
    }

    Mutex& GetMutex()
    {
        return mu_;
    }

    // Closing STW only. A dead entry may retain partial hash bits.
    static Entry* ResolveLiveEntry(Entry* entry, bool healForwarding)
    {
        while (entry != nullptr) {
            if (healForwarding) {
                entry = Entry::ResolveForwarded(entry);
            }
            if (entry->Value<ChainedHashMapConfig::NoSlotBarrier>() != nullptr) {
                break;
            }
            entry = entry->Overflow().load(std::memory_order_relaxed);
        }
        return entry;
    }

    // Workers repair the interior of their snapshot. Concurrent inserts only prepend,
    // so the remaining incoming edges belong to fresh entries and bucket heads.
    void CheckAndFreeHeadEntries(uint32_t partitionId, bool healForwarding)
    {
        ForEachBucketHeadInPartition(partitionId, [this, healForwarding](Entry* head, uint32_t index) {
            Entry* live = ResolveLiveEntry(head, healForwarding);
            if (live != head) {
                StoreBucket(index, live);
            }
        });
    }

    // A worker may already have cleared the tag between publication and registration.
    void AddWaitClearToSpaceTagEntry(Entry* entry)
    {
        if (!IsUpdatingWeakRef()) {
            return;
        }
        std::lock_guard<std::mutex> lock(waitClearToSpaceTagEntriesLock_);
        waitClearToSpaceTagEntries_.push_back(entry);
    }

    // CMC GC only: can be removed after CMC GC is adapted.
    void ClearToSpaceTagForFreshEntries()
    {
        std::lock_guard<std::mutex> lock(waitClearToSpaceTagEntriesLock_);
        for (ChainedHashMapEntry* entry: waitClearToSpaceTagEntries_) {
            entry->ClearToSpaceTag();
        }
        waitClearToSpaceTagEntries_.clear();
    }

    // STW-only view of the fresh entries recorded during the weak-ref window: the record is
    // protected by the registration mutex during insertion and consumed under the closing suspend.
    const std::vector<Entry*>& GetFreshEntries() const
    {
        return waitClearToSpaceTagEntries_;
    }

    void ClearFreshEntries()
    {
        waitClearToSpaceTagEntries_.clear();
    }

    bool IsUpdatingWeakRef() const
    {
        return updatingWeakRef_;
    }

    const MarkVisitor& GetMarkVisitor() const
    {
        return markVisitor_;
    }

    void StartUpdatingWeakRef(const MarkVisitor &visitor, bool markFreshEntries = true)
    {
        markVisitor_ = visitor;
        markFreshEntries_ = markFreshEntries;
        updatingWeakRef_ = true;
    }

    bool ShouldMarkFreshEntriesOnInsert() const
    {
        return markFreshEntries_;
    }

    void FinishUpdatingWeakRef()
    {
        updatingWeakRef_ = false;
        markFreshEntries_ = false;
    }

    void SetEntryAllocator(EntryAllocator *entryAllocator)
    {
        entryAllocator_ = entryAllocator;
    }

    EntryAllocator *GetEntryAllocator() const
    {
        return entryAllocator_;
    }

private:
    // Bucket-count exponent and derived sizes, fixed at construction from
    // GetConfiguredMapBit(). Declared before buckets_ so the constructor's member
    // initialization order is well-defined.
    const uint32_t mapBit_;
    const uint32_t mapSize_;
    const uint32_t mapBitMask_;
    const uint32_t sweepPartitionToMapShift_;
    std::unique_ptr<std::atomic<ChainedHashMapEntry*>[]> buckets_;

    Mutex mu_;
    std::vector<Entry*> waitClearToSpaceTagEntries_ {};
    // Guards waitClearToSpaceTagEntries_: lock-free publishes register tagged
    // entries from multiple threads during a concurrent sweep.
    std::mutex waitClearToSpaceTagEntriesLock_ {};
    std::atomic<uint32_t> inuseCount_ {0};
    bool updatingWeakRef_ {false};
    bool markFreshEntries_ {false};
    MarkVisitor markVisitor_ {};
    EntryAllocator *entryAllocator_ {nullptr};
};

template<ChainedHashMapConfig::SlotBarrier SlotBarrier>
class ChainedHashMapOperation {
public:
    using WeakRootVisitor = std::function<panda::ecmascript::TaggedObject*(panda::ecmascript::TaggedObject* p)>;
    using Entry = ChainedHashMapEntry;
    explicit ChainedHashMapOperation(ChainedHashMap* chainedHashMap): chainedHashMap_(chainedHashMap) { }

    ~ChainedHashMapOperation() { }

#if ECMASCRIPT_ENABLE_TRACE_STRING_TABLE
    class StringTableTracer {
    public:
        static constexpr uint32_t DUMP_THRESHOLD = 40000;
        static StringTableTracer& GetInstance()
        {
            static StringTableTracer tracer;
            return tracer;
        }

        NO_COPY_SEMANTIC_CC(StringTableTracer);
        NO_MOVE_SEMANTIC_CC(StringTableTracer);

        void TraceFindSuccess(uint32_t chainDepth)
        {
            totalDepth_.fetch_add(chainDepth, std::memory_order_relaxed);
            uint64_t currentSuccess = totalSuccessNum_.fetch_add(1, std::memory_order_relaxed) + 1;
            if (currentSuccess >= lastDumpPoint_.load(std::memory_order_relaxed) + DUMP_THRESHOLD) {
                DumpWithLock(currentSuccess);
            }
        }

        void TraceFindFail()
        {
            totalFailNum_.fetch_add(1, std::memory_order_relaxed);
        }

    private:
        StringTableTracer() = default;

        void DumpWithLock(uint64_t triggerPoint)
        {
            std::lock_guard<std::mutex> lock(mu_);

            if (triggerPoint >= lastDumpPoint_.load(std::memory_order_relaxed) + DUMP_THRESHOLD) {
                lastDumpPoint_ = triggerPoint;
                DumpInfo();
            }
        }

        void DumpInfo() const
        {
            uint64_t depth = totalDepth_.load(std::memory_order_relaxed);
            uint64_t success = totalSuccessNum_.load(std::memory_order_relaxed);
            uint64_t fail = totalFailNum_.load(std::memory_order_relaxed);

            double avgDepth = (static_cast<double>(depth) / success);

            LOG_COMMON(INFO) << "------------------------------------------------------------"
                             << "---------------------------------------------------------";
            LOG_COMMON(INFO) << "StringTableTotalSuccessFindNum: " << success;
            LOG_COMMON(INFO) << "StringTableTotalInsertNum: " << fail;
            LOG_COMMON(INFO) << "StringTableAverageDepth: " << avgDepth;
            LOG_COMMON(INFO) << "------------------------------------------------------------"
                             << "---------------------------------------------------------";
        }

        std::mutex mu_;
        std::atomic<uint64_t> totalDepth_ {0};
        std::atomic<uint64_t> totalSuccessNum_ {0};
        std::atomic<uint64_t> totalFailNum_ {0};
        std::atomic<uint64_t> lastDumpPoint_ {0};
    };

    void TraceFindSuccessDepth(uint32_t chainDepth)
    {
        StringTableTracer::GetInstance().TraceFindSuccess(chainDepth);
    }

    void TraceFindFail()
    {
        StringTableTracer::GetInstance().TraceFindFail();
    }
#endif
    template<typename ReadBarrier>
    BaseString* Load(ReadBarrier&& readBarrier, uint32_t key, BaseString* value);

    template <bool threadState = true, typename ReadBarrier, typename HandleType>
    BaseString* StoreOrLoad(JSThread* thread, ReadBarrier&& readBarrier, uint32_t key, HandleType str);

    template<typename ReadBarrier>
    BaseString* Load(ReadBarrier&& readBarrier,
                     uint32_t key,
                     const common::ReadOnlyHandle<BaseString>& string,
                     uint32_t offset,
                     uint32_t utf8Len);

    template <typename LoaderCallback, typename EqualsCallback>
    BaseString* StoreOrLoad(JSThread* thread, uint32_t key, LoaderCallback loaderCallback,
                            EqualsCallback equalsCallback);

    template<bool IsCheck, typename ReadBarrier>
    BaseString* Load(ReadBarrier&& readBarrier, uint32_t key, BaseString* value);

    template <bool IsLock, typename LoaderCallback, typename EqualsCallback>
    BaseString* LoadOrStore(JSThread* thread, uint32_t key, LoaderCallback loaderCallback,
                            EqualsCallback equalsCallback);

    template <typename LoaderCallback, typename EqualsCallback>
    BaseString* LoadOrStoreForJit(JSThread* thread, uint32_t key, LoaderCallback loaderCallback,
                                  EqualsCallback equalsCallback);

    static constexpr uint32_t ID_SHIFT_RIGHT = 11;
    static constexpr uint32_t ID_SHIFT_LEFT = 9;

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    static constexpr uint32_t ID_SHIFT = 16;
    static constexpr uint32_t MUR_HASH_NUM = 0x45d9f3bU;

    uint32_t GetIDFromHash(uint32_t hash) const
    {
        hash ^= hash >> ID_SHIFT;
        hash *= MUR_HASH_NUM;
        hash ^= hash >> ID_SHIFT;
        return hash & chainedHashMap_->GetMapBitMask();
    }
#else
    uint32_t GetIDFromHash(uint32_t hash) const
    {
        hash ^= hash >> ID_SHIFT_RIGHT;
        hash ^= hash << ID_SHIFT_LEFT;
        return (hash & chainedHashMap_->GetMapBitMask());
    }
#endif

    inline Entry* GetBucketHead(uint32_t mapIndex)
    {
        return chainedHashMap_->GetBucket(mapIndex).load(std::memory_order_acquire);
    }

    template <ChainedHashMapConfig::LivePolicy Policy>
    bool WeakWalk(Entry* parent, uint32_t index, const WeakRootVisitor& visitor,
                  const MarkVisitor& markVisitor);

    template <ChainedHashMapConfig::LivePolicy Policy, typename Allocator>
    bool WeakWalk(Entry* parent, uint32_t index, const WeakRootVisitor& visitor,
                  const MarkVisitor& markVisitor, Allocator&& toSlotAllocator);

    // STW finalize for the entries the window recorded: one inserted after its bucket's
    // partition was walked never reached CheckWeakRef. A tagged entry whose value sits in a
    // region this round evacuates is judged here — healed to its forwarding copy or killed —
    // before the tag clear can hide it from the reclaim. Clears every tag and the record.
    void FinalizeFreshEntries(const WeakRootVisitor& visitor, bool healForwarding);

    template <typename Allocator>
    Entry* EvacuateOrKeep(Entry* prev, Entry* current, Entry* next, uint32_t index,
                          Allocator&& toSlotAllocator, uint64_t resolvedWord);

    // Iterator
    template<typename ReadBarrier>
    void Range(ReadBarrier&& readBarrier, bool& isValid)
    {
        // Range has no safepoint, so the phase snapshot remains valid for the traversal.
        bool sweeping = chainedHashMap_->IsUpdatingWeakRef();
        std::function<bool(Entry*)> iter = [readBarrier, &isValid, this, sweeping](Entry* node) {
            BaseString* value = GetValue(node, sweeping);
            if (!IsNull(value) && !this->CheckValidity(readBarrier, value, isValid)) {
                return false;
            }
            return true;
        };
        Range(iter);
    }

    void Range(std::function<bool(Entry*)>& iter)
    {
        for (uint32_t i = 0; i < chainedHashMap_->GetMapSize(); i++) {
            if (!Iter(chainedHashMap_->GetBucket(i).load(std::memory_order_acquire), iter)) {
                return;
            }
        }
    }

private:
    ChainedHashMap* chainedHashMap_ {nullptr};

    // Walks the bucket chain from head, calling pred on every live entry whose
    // hash equals key; returns the first entry pred accepts, or nullptr.
    // Lock-free traversal: safe with or without the map mutex held.
    template<bool FilterByPartialHash = true, typename Pred>
    BaseString* FindInChain(Entry* head, uint32_t key, Pred&& pred);

#if ENABLE_CHAIN_HASH_OPTIMIZATION
    // Lock-free fast path of LoadOrStore: re-reads the bucket head, re-scans
    // the whole chain from it, then publishes |newEntry| with CAS.
    template<typename EqualsCallback>
    BaseString* TryPublishLockFree(uint32_t mapIndex, uint32_t key, Entry* newEntry,
                                   BaseString* value, EqualsCallback&& equalsCallback);

    // Publishes a fully constructed entry at the head of its bucket with CAS.
    // The bucket head is re-read and the chain re-scanned before every CAS
    // attempt, so a racing insert is never unlinked and an equal string
    // published in the meantime is returned instead of being duplicated.
    // Returns that existing string (caller must then delete newEntry), or
    // nullptr on successful publication. Must be called with the map mutex held.
    template<typename EqualsCallback>
    BaseString* PublishEntryNoClobber(uint32_t mapIndex, uint32_t key, Entry* newEntry,
                                      EqualsCallback&& equalsCallback);
#endif

    // Publishes value as a new interned entry at the head of its bucket.
    // Caller must hold the map mutex; the bucket head is re-read here, and no
    // code on this path can reach a GC safepoint, so the Insert() freshness
    // precondition holds by construction.
    void InsertWithLockHeld(JSThread* thread, uint32_t mapIndex, BaseString* value);

    bool Iter(Entry* node, std::function<bool(Entry*)>& iter);

    // Return true for dead entries. A live result carries the complete word for the destination.
    static bool CheckWeakRef(const WeakRootVisitor& visitor, uint64_t word, uint64_t& resolvedWord);

    template<typename ReadBarrier>
    bool CheckValidity(ReadBarrier&& readBarrier, BaseString* value, bool& isValid);

    BaseString* GetValue(Entry* entry, bool sweeping) const
    {
        uint64_t word = entry->LoadWord();
        if (!sweeping) {
            return Entry::ValueFromWord<ChainedHashMapConfig::NoSlotBarrier>(word);
        }
        uintptr_t forwarded = 0;
        if (Entry::TryGetForwarded(word, forwarded)) {
            // Pass the probed word: the shared follower's acquire re-read of the same
            // field pairs with SetForwarding's release and decodes the address from the
            // acquired word, so the target's relaxed reads below are ordered.
            entry = Entry::ResolveForwarded(entry, word);
            word = entry->LoadWord();
        }
        if ((word & Entry::TO_SPACE_TAG_MASK) != 0) {
            return Entry::ValueFromWord<ChainedHashMapConfig::NoSlotBarrier>(word);
        }
        return Entry::ValueFromWord<ChainedHashMapConfig::NeedSlotBarrier>(word);
    }

    Entry* NewEntry(JSThread* thread, BaseString* value)
    {
        EntryAllocator *entryAllocator = chainedHashMap_->GetEntryAllocator();
        ASSERT(entryAllocator != nullptr);
        void *mem = reinterpret_cast<void *>(entryAllocator->AllocateEntry(thread));
#if ENABLE_CHAIN_HASH_OPTIMIZATION
        if (!chainedHashMap_->IsUpdatingWeakRef()) {
            return new (mem) Entry(value, value->GetMixHashcode());
        }
        if (chainedHashMap_->ShouldMarkFreshEntriesOnInsert()) {
            chainedHashMap_->GetMarkVisitor()(reinterpret_cast<uintptr_t>(mem));
        }
        Entry* newEntry = new (mem) Entry(value, true, value->GetMixHashcode());
#else
        if (!chainedHashMap_->IsUpdatingWeakRef()) {
            return new (mem) Entry(value);
        }
        if (chainedHashMap_->ShouldMarkFreshEntriesOnInsert()) {
            chainedHashMap_->GetMarkVisitor()(reinterpret_cast<uintptr_t>(mem));
        }
        Entry* newEntry = new (mem) Entry(value, true);
#endif
        return newEntry;
    }

    constexpr static bool IsNull(BaseString* value)
    {
        return value == nullptr;
    }
};

class ChainedHashMapInUseScope {
public:
    ChainedHashMapInUseScope(ChainedHashMap* chainedHashMap): chainedHashMap_(chainedHashMap)
    {
        chainedHashMap_->IncreaseInuseCount();
    }

    ~ChainedHashMapInUseScope()
    {
        chainedHashMap_->DecreaseInuseCount();
    }

    NO_COPY_SEMANTIC_CC(ChainedHashMapInUseScope);
    NO_MOVE_SEMANTIC_CC(ChainedHashMapInUseScope);

private:
    ChainedHashMap* chainedHashMap_;
};
}
#endif //ECMASCRIPT_STRING_TABLE_CHAINED_HASH_MAP_H
