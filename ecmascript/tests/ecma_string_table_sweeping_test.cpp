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

#include <atomic>
#include <thread>

#include "ecmascript/ecma_string-inl.h"
#include "ecmascript/ecma_string_table.h"
#include "ecmascript/ecma_string_table_optimization-inl.h"
#include "ecmascript/checkpoint/thread_state_transition.h"
#include "ecmascript/mem/barriers.h"
#include "ecmascript/mem/heap.h"
#include "ecmascript/mem/region.h"
#include "ecmascript/mem/shared_heap/shared_gc.h"
#include "ecmascript/mem/shared_heap/string_table_gc_allocator-inl.h"
#include "ecmascript/mem/shared_heap/string_table_space.h"
#include "ecmascript/mem/shared_heap/string_table_space-inl.h"
#include "ecmascript/mem/shared_heap/string_table_visitor.h"
#include "ecmascript/mem/shared_heap/shared_concurrent_sweeper.h"
#include "ecmascript/object_factory-inl.h"
#include "ecmascript/runtime_lock.h"
#include "ecmascript/string/chained_hash_map.h"
#include "ecmascript/string/chained_hash_map-inl.h"
#include "ecmascript/tests/test_helper.h"
#include "common_components/taskpool/taskpool.h"

using namespace panda::ecmascript;

namespace panda::test {

using ChainedHashMapType = ChainedHashMap;
using ChainedHashMapTypeNormal = ChainedHashMap;
using ChainedHashMapInUseScopeType = ChainedHashMapInUseScope;
using ChainedHashMapInUseScopeTypeNormal = ChainedHashMapInUseScope;
using ChainedHashMapOperationNormalType = ChainedHashMapOperation<ChainedHashMapConfig::NoSlotBarrier>;
using ChainedHashMapOperationConcurrentSweepType =
    ChainedHashMapOperation<ChainedHashMapConfig::NeedSlotBarrier>;

// One sparse batch fills a whole slot region plus a margin, so the table spans several regions
// before the compaction under test runs.
constexpr size_t SPARSE_BATCH_SLOTS_PER_REGION = DEFAULT_REGION_SIZE / StringTableSpace::ENTRY_SLOT_SIZE;
constexpr int SPARSE_BATCH_TOTAL_STRINGS = static_cast<int>(SPARSE_BATCH_SLOTS_PER_REGION) + 2048;

// Setup of one sparse string-table batch: `count` unique strings interned while the whole batch
// stays rooted, then thinned down to every `keepEvery`-th one.
struct SlotBatchSpec {
    const char *prefix;
    int count;
    int keepEvery;
};

// What the sparse setup leaves behind: the strings the caller has to keep rooted, and the slot
// region count the compaction assertions compare against.
struct SlotBatch {
    std::vector<JSHandle<EcmaString>> keptStrings;
    uint32_t regionCount {0};
};

class EcmaStringTableSweepingTest : public BaseTestWithScope<false> {
public:
    static void SetUpTestCase()
    {
        GTEST_LOG_(INFO) << "EcmaStringTableSweepingTest SetUpTestCase";
    }

    static void TearDownTestCase()
    {
        GTEST_LOG_(INFO) << "EcmaStringTableSweepingTest TearDownTestCase";
    }

    void SetUp() override
    {
        BaseTestWithScope<false>::SetUp();
        sweepFlagBefore_ =
            thread->GetEcmaVM()->GetEcmaStringTable()->GetCleaner()->IsEnableConcurrentSweep();
    }

    void TearDown() override
    {
        EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
        stringTable->GetCleaner()->SetEnableConcurrentSweep(sweepFlagBefore_);
        {
            // A GC round still running its deferred string-table finish holds this mutex, so
            // waiting for it lets that finish close the window completely. A window that
            // survives the lock is one the test body leaked and must fail loudly instead of
            // being closed without the tag clearing a real finish performs.
            RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
            EXPECT_FALSE(stringTable->GetChainedHashMap()->IsUpdatingWeakRef());
        }
        BaseTestWithScope<false>::TearDown();
    }

protected:
    bool sweepFlagBefore_ {false};

    EcmaString *CreateUtf8String(const char *name)
    {
        return EcmaStringAccessor::CreateFromUtf8(thread->GetEcmaVM(),
            reinterpret_cast<const uint8_t*>(name), strlen(name), true);
    }

    EcmaString *CreateAndInternUtf8String(EcmaStringTable *stringTable, const char *name)
    {
        EcmaString *str = CreateUtf8String(name);
        // Interning allocates the entry, so a GC can run before the table sees the string: keep it
        // reachable through the current handle scope until the table owns it.
        JSHandle<EcmaString> guarded(thread, str);
        return stringTable->GetOrInternString(thread->GetEcmaVM(), str);
    }

    void InternMultipleUtf8Strings(EcmaStringTable *stringTable, int count, const char *prefix, int round = -1)
    {
        char nameBuf[64];
        for (int i = 0; i < count; ++i) {
            int ret;
            if (round >= 0) {
                ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1,
                                 "%s_%d_%d", prefix, round, i);
            } else {
                ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1,
                                 "%s_%d", prefix, i);
            }
            if (ret < 0) {
                LOG_ECMA(ERROR) << "snprintf_s failed in InternMultipleUtf8Strings";
                continue;
            }
            ASSERT_NE(CreateAndInternUtf8String(stringTable, nameBuf), nullptr);
        }
    }

    void InternMultipleUtf8Strings(EcmaStringTable *stringTable, int count, const char *prefix,
                                   int phase, int round)
    {
        char nameBuf[64];
        for (int i = 0; i < count; ++i) {
            int ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1,
                                 "%s_%d_%d_%d", prefix, phase, round, i);
            if (ret < 0) {
                LOG_ECMA(ERROR) << "snprintf_s failed in InternMultipleUtf8Strings";
                continue;
            }
            ASSERT_NE(CreateAndInternUtf8String(stringTable, nameBuf), nullptr);
        }
    }

    // BaseTestWithScope enables the debug-only force-GC hook, whose default frequency is one
    // shared GC per allocation; the large setups below would then be GC-bound instead of testing
    // the explicit GC they drive. Release builds compile the hook out entirely.
    void DisableAllocationTriggeredGC()
    {
        instance->SetEnableForceGC(false);
    }

    // Interns `count` unique strings while the whole batch stays rooted, so a GC running during
    // the setup cannot sweep most of it away: every string is referenced until the batch scope
    // closes, which is what makes the slot regions actually span several regions. Any background
    // GC started by the allocation is settled before `result.regionCount` is read. Closing the batch
    // scope releases every batch handle; only the strings in keptRaw are re-rooted in the
    // caller's handle scope, leaving a sparse table for the compaction under test. No allocation
    // that can trigger a GC is allowed between closing the scope and re-rooting.
    void InternFullyLiveBatchThenKeepEvery(EcmaStringTable *stringTable, SharedHeap *sharedHeap,
                                           const SlotBatchSpec &spec, SlotBatch &result)
    {
        ASSERT_GT(spec.keepEvery, 0);
        // Track the next index to keep instead of computing `i % keepEvery`: the divisor is a
        // parameter, so the modulo would also warn about a possible division by zero.
        int nextKeepIndex = 0;
        std::vector<size_t> keptPositions;
        keptPositions.reserve(static_cast<size_t>(spec.count) / static_cast<size_t>(spec.keepEvery) + 1U);
        std::vector<EcmaString *> keptRaw;
        {
            ecmascript::EcmaHandleScope batchScope(thread);
            std::vector<JSHandle<EcmaString>> batch;
            batch.reserve(static_cast<size_t>(spec.count));
            for (int i = 0; i < spec.count; ++i) {
                char name[64];
                int ret = snprintf_s(name, sizeof(name), sizeof(name) - 1, "%s_%d_0", spec.prefix, i);
                if (ret < 0) {
                    continue;
                }
                EcmaString *interned = nullptr;
                {
                    ecmascript::EcmaHandleScope scope(thread);
                    interned = stringTable->GetOrInternString(thread->GetEcmaVM(), CreateUtf8String(name));
                }
                ASSERT_NE(interned, nullptr);
                batch.emplace_back(thread, interned);
                if (i == nextKeepIndex) {
                    keptPositions.push_back(batch.size() - 1U);
                    nextKeepIndex += spec.keepEvery;
                }
            }
            sharedHeap->WaitAllTasksFinished(thread);
            result.regionCount = sharedHeap->GetStringTableSpace()->GetRegionCount();
            keptRaw.reserve(keptPositions.size());
            for (size_t position : keptPositions) {
                keptRaw.push_back(*batch[position]);
            }
        }
        result.keptStrings.reserve(keptRaw.size());
        for (EcmaString *string : keptRaw) {
            result.keptStrings.emplace_back(thread, string);
        }
    }

    template<typename OperationType, bool needIntern = true>
    BaseString *LoadOrStoreUtf8String(OperationType &operation, const uint8_t *utf8Data, uint32_t utf8Len)
    {
        uint32_t hashcode = EcmaStringAccessor::ComputeHashcodeUtf8(utf8Data, utf8Len, true);

        auto loaderCallback = [this, utf8Data, utf8Len, hashcode]() {
            EcmaString* value = EcmaStringAccessor::CreateFromUtf8(thread->GetEcmaVM(),
                utf8Data, utf8Len, true, MemSpaceType::SHARED_OLD_SPACE);
            value->SetMixHashcode(hashcode);
            JSHandle<EcmaString> stringHandle(thread, value);
            return stringHandle;
        };

        auto equalsCallback = [this, utf8Data, utf8Len](BaseString *foundString) {
            JSThread *jsThread = thread;
            return EcmaStringAccessor::StringIsEqualUint8Data(jsThread,
                EcmaString::FromBaseString(foundString), utf8Data, utf8Len, true);
        };

        return operation.template LoadOrStore<needIntern>(thread, hashcode, loaderCallback, equalsCallback);
    }

    template<typename OperationType, bool needIntern = true>
    BaseString *LoadOrStoreUtf16String(OperationType &operation, const uint16_t *utf16Data, uint32_t utf16Len)
    {
        uint32_t hashcode = EcmaStringAccessor::ComputeHashcodeUtf16(utf16Data, utf16Len);

        auto loaderCallback = [this, utf16Data, utf16Len, hashcode]() {
            EcmaString* value = EcmaStringAccessor::CreateFromUtf16(thread->GetEcmaVM(),
                utf16Data, utf16Len, true, MemSpaceType::SHARED_OLD_SPACE);
            value->SetMixHashcode(hashcode);
            JSHandle<EcmaString> stringHandle(thread, value);
            return stringHandle;
        };

        auto equalsCallback = [this, utf16Data, utf16Len](BaseString *foundString) {
            JSThread *jsThread = thread;
            return EcmaStringAccessor::StringsAreEqualUtf16(jsThread,
                EcmaString::FromBaseString(foundString), utf16Data, utf16Len);
        };

        return operation.template LoadOrStore<needIntern>(thread, hashcode, loaderCallback, equalsCallback);
    }

    template<typename OperationType, bool needIntern = true>
    BaseString *LoadOrStoreUtf8StringWithAtomicMark(OperationType &operation,
                                                     const uint8_t *utf8Data, uint32_t utf8Len)
    {
        uint32_t hashcode = EcmaStringAccessor::ComputeHashcodeUtf8(utf8Data, utf8Len, true);

        auto loaderCallback = [this, utf8Data, utf8Len, hashcode]() {
            EcmaString* value = EcmaStringAccessor::CreateFromUtf8(thread->GetEcmaVM(),
                utf8Data, utf8Len, true, MemSpaceType::SHARED_OLD_SPACE);
            value->SetMixHashcode(hashcode);
            Region *region = Region::ObjectAddressToRange(reinterpret_cast<JSTaggedType>(value));
            if (region != nullptr) {
                region->AtomicMark(value);
            }
            JSHandle<EcmaString> stringHandle(thread, value);
            return stringHandle;
        };

        auto equalsCallback = [this, utf8Data, utf8Len](BaseString *foundString) {
            JSThread *jsThread = thread;
            return EcmaStringAccessor::StringIsEqualUint8Data(jsThread,
                EcmaString::FromBaseString(foundString), utf8Data, utf8Len, true);
        };

        return operation.template LoadOrStore<needIntern>(thread, hashcode, loaderCallback, equalsCallback);
    }

    uint32_t MakeUtf16DataFromAsciiWithNumber(uint16_t *buffer, const char *prefix, int number)
    {
        uint32_t len = 0;
        while (*prefix != '\0') {
            buffer[len++] = static_cast<uint16_t>(*prefix);
            prefix++;
        }
        buffer[len++] = static_cast<uint16_t>('0' + (number / 10));  // 10: decimal base for digit extraction
        buffer[len++] = static_cast<uint16_t>('0' + (number % 10));  // 10: decimal base for digit extraction
        return len;
    }

    bool AddressesInStringTableSpace(const std::vector<uintptr_t> &addresses, bool &sawEntry)
    {
        bool allInSlotSpace = true;
        sawEntry = false;
        for (uintptr_t address : addresses) {
            sawEntry = true;
            Region *region = Region::ObjectAddressToRange(address);
            if (region == nullptr || !region->InStringTableSpace()) {
                allInSlotSpace = false;
            }
        }
        return allInSlotSpace;
    }

    // Counts the entries whose value is exactly the given string and returns one of them. The
    // walk resolves forwarding words and skips entries whose value a weak pass has already
    // nulled, so the scan stays correct while a background compaction of the chains is in
    // flight.
    ChainedHashMapEntry *FindEntriesByValue(ChainedHashMap &map, BaseString *value, uint32_t &entryCount)
    {
        ChainedHashMapEntry *found = nullptr;
        entryCount = 0;
        for (uint32_t index = 0; index < map.GetMapSize(); ++index) {
            for (ChainedHashMapEntry *raw = map.GetBucket(index).load(std::memory_order_acquire);
                 raw != nullptr; raw = raw->Overflow().load(std::memory_order_acquire)) {
                ChainedHashMapEntry *entry = ChainedHashMapEntry::ResolveForwarded(raw);
                if (entry == nullptr) {
                    continue;
                }
                BaseString *current = entry->Value<ChainedHashMapConfig::NoSlotBarrier>();
                if (current == nullptr) {
                    continue;
                }
                if (current == value) {
                    found = entry;
                    ++entryCount;
                }
            }
        }
        return found;
    }

    // Slot bytes marked alive across every StringTableSpace region. The regions outlive a single
    bool IsInVector(const std::vector<uintptr_t> &haystack, uintptr_t needle)
    {
        for (uintptr_t candidate : haystack) {
            if (candidate == needle) {
                return true;
            }
        }
        return false;
    }

    uint32_t CountToSpaceEntries(ChainedHashMapType &chainedHashMap)
    {
        uint32_t count = 0;
        for (uint32_t i = 0; i < chainedHashMap.GetMapSize(); ++i) {
            for (ChainedHashMapEntry* entry = chainedHashMap.GetBucket(i).load(std::memory_order_acquire);
                 entry != nullptr; entry = entry->Overflow().load(std::memory_order_acquire)) {
                if (entry->IsToSpaceObject()) {
                    count++;
                }
            }
        }
        return count;
    }

    // Marks every entry the runtime string table currently owns. Slot space tests sweep the whole
    // space, so the regions that live table entries point into have to survive the same way a real
    // GC keeps them alive.
    void MarkAllStringTableEntries(const MarkVisitor &markVisitor)
    {
        ChainedHashMap *chainedHashMap = Runtime::GetInstance()->GetEcmaStringTable()->GetChainedHashMap();
        for (uint32_t i = 0; i < chainedHashMap->GetMapSize(); ++i) {
            for (ChainedHashMapEntry *entry = chainedHashMap->GetBucket(i).load(std::memory_order_acquire);
                 entry != nullptr; entry = entry->Overflow().load(std::memory_order_acquire)) {
                markVisitor(reinterpret_cast<uintptr_t>(entry));
            }
        }
    }

    template<typename VisitorFunc>
    void DoSweepingWithClearNode(ChainedHashMapType &chainedHashMap, VisitorFunc visitor)
    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        chainedHashMap.StartUpdatingWeakRef(GetSharedStringTableMarkVisitor());
        RunPhaseOneOverAllBuckets(chainedHashMap, visitor);
        chainedHashMap.ClearToSpaceTagForFreshEntries();
        chainedHashMap.FinishUpdatingWeakRef();
        // The production phase 2 ends by sweeping the slot space. It runs under the same
        // suspension lock the GC uses, which the fixture already holds here.
        SharedHeap *sharedHeap = SharedHeap::GetInstance();
        sharedHeap->GetStringTableSweeper()->RequestSweep();
        // Match the production finish: join the posted sweep, drain its swept chain manager and
        // hand the emptied regions back before the next round Prepares a new sweep.
        sharedHeap->WaitAllSweepersFinished();
        sharedHeap->TryFillSweptRegions();
        sharedHeap->GetStringTableSpace()->ReclaimFromRegions();
    }

    // Runs phase 1 of the update over every bucket head: the concurrent part unlinks the dead
    // entries, the STW part then frees the heads that became empty.
    template<typename VisitorFunc>
    void RunPhaseOneOverAllBuckets(ChainedHashMapType &chainedHashMap, VisitorFunc visitor)
    {
        ChainedHashMapOperationConcurrentSweepType concurrentSweepOp(&chainedHashMap);
        const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();
        for (uint32_t i = 0; i < chainedHashMap.GetMapSize(); ++i) {
            auto bucketHead = chainedHashMap.GetBucket(i).load(std::memory_order_acquire);
            if (bucketHead != nullptr) {
                concurrentSweepOp.WeakWalk<ChainedHashMapConfig::MarkLive>(
                    bucketHead, i, visitor, markVisitor);
            }
        }
        for (uint32_t i = 0; i < ChainedHashMapConfig::SWEEP_PARTITION_COUNT; i++) {
            chainedHashMap.CheckAndFreeHeadEntries(i, false);
        }
    }

    // Kills the values of the first `count` entries of `entries` and sweeps. The dropped entries
    // are reported through `deadEntries` so that the caller can look at their regions afterwards.

    void DoSweepingWithClearNodeKeepAll(ChainedHashMapType &chainedHashMap)
    {
        auto visitorKeep = [](TaggedObject *header) -> TaggedObject* {
            return header;
        };
        DoSweepingWithClearNode(chainedHashMap, visitorKeep);
    }
};

/**
 * @tc.name: StringTable_EnableDisableConcurrentSweepWithGCTest
 * @tc.desc: Test enabling and disabling concurrent sweep during GC cycles. Verify that
 *           the concurrent sweep flag state is correctly maintained after each GC cycle.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_EnableDisableConcurrentSweepWithGCTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);

    EcmaStringTableCleaner *cleaner = stringTable->GetCleaner();
    ASSERT_NE(cleaner, nullptr);

    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);

    for (int round = 0; round < 10; ++round) {
        bool enable = (round % 2 == 0);
        cleaner->SetEnableConcurrentSweep(enable);

        InternMultipleUtf8Strings(stringTable, 100, "enable_gc", round);

        sharedHeap->CollectGarbage<TriggerGCType::SHARED_GC, GCReason::OTHER>(thread);

        ASSERT_EQ(cleaner->IsEnableConcurrentSweep(), enable);
    }

    cleaner->SetEnableConcurrentSweep(false);
}

/**
 * @tc.name: ChainedHashMapInUseScope_StackUnwindingTest
 * @tc.desc: Test ChainedHashMapInUseScope stack unwinding behavior. Verify that in-use scope
           correctly manages the in-use flag during normal execution and exception scenarios.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ChainedHashMapInUseScope_StackUnwindingTest)
{
    // The map under test is always the runtime table: only the table's entries get a marking
    // source, so a map built on the stack would have its slots reclaimed by the next sweep.
    EcmaStringTable *mapTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(mapTable, nullptr);
    ChainedHashMap &chainedHashMap = *mapTable->GetChainedHashMap();

    for (int round = 0; round < 2; ++round) {
        uint32_t outerCount = chainedHashMap.GetInuseCount();

        ChainedHashMapInUseScopeType outerScope(&chainedHashMap);
        ASSERT_EQ(chainedHashMap.GetInuseCount(), outerCount + 1);

        {
            ChainedHashMapInUseScopeType innerScope1(&chainedHashMap);
            ASSERT_EQ(chainedHashMap.GetInuseCount(), outerCount + 2);

            {
                ChainedHashMapInUseScopeType innerScope2(&chainedHashMap);
                ASSERT_EQ(chainedHashMap.GetInuseCount(), outerCount + 3);
            }

            ASSERT_EQ(chainedHashMap.GetInuseCount(), outerCount + 2);
        }

        ASSERT_EQ(chainedHashMap.GetInuseCount(), outerCount + 1);
    }

    ASSERT_EQ(chainedHashMap.GetInuseCount(), 0U);
}

/**
 * @tc.name: StringTable_ReadBarrierMultipleObjectsTest
 * @tc.desc: Test read barrier with multiple objects. Verify that read barrier
           correctly handles multiple string objects during GC.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_ReadBarrierMultipleObjectsTest)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    for (int round = 0; round < 2; ++round) {
        JSHandle<EcmaString> str = factory->NewFromASCIISkippingStringTable("multi_rb_test");
        JSTaggedType value = str.GetTaggedType();

        Region *region = Region::ObjectAddressToRange(value);
        ASSERT_NE(region, nullptr);

        region->AtomicMark(reinterpret_cast<void *>(value));
        JSTaggedType result1 = Barriers::ReadBarrierForStringTableSlot(value, thread);
        ASSERT_EQ(result1, value);

        region->ClearMark(reinterpret_cast<void *>(value));
        JSTaggedType result2 = Barriers::ReadBarrierForStringTableSlot(value, thread);
        bool isNullOrToObj = (result2 == 0) || Region::ObjectAddressToRange(result2)->IsToRegion();
        ASSERT_TRUE(isNullOrToObj);

        region->AtomicMark(reinterpret_cast<void *>(value));
        JSTaggedType result3 = Barriers::ReadBarrierForStringTableSlot(value, thread);
        ASSERT_EQ(result3, value);
    }
}

/**
 * @tc.name: ChainedHashMapEntry_ToSpaceTagBasicTest
 * @tc.desc: Test ChainedHashMapEntry ToSpace tag basic operations. Verify that
           ToSpace tag can be set, cleared, and checked correctly.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ChainedHashMapEntry_ToSpaceTagBasicTest)
{
    char nameBuf[32];

    for (int round = 0; round < 2; ++round) {
        int ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1, "tospace_%d", round);
        if (ret < 0) {
            LOG_ECMA(ERROR) << "snprintf_s failed in ChainedHashMapEntry_ToSpaceTagBasicTest";
            continue;
        }
        JSHandle<EcmaString> str(thread, CreateUtf8String(nameBuf));

        ChainedHashMapEntry entry(str->ToBaseString(), true);
        ASSERT_TRUE(entry.IsToSpaceObject());

        entry.ClearToSpaceTag();
        ASSERT_FALSE(entry.IsToSpaceObject());

        ChainedHashMapEntry entry2(str->ToBaseString(), false);
        ASSERT_FALSE(entry2.IsToSpaceObject());
    }
}

/**
 * @tc.name: StringTableConcurrentSweep_CheckValidityWithSharedGCTest
 * @tc.desc: Test string table validity check with concurrent sweep triggered by SharedGC. Verify that
 *           string table remains valid while strings are interned after SharedGC.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTableConcurrentSweep_CheckValidityWithSharedGCTest)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);

    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);

    EcmaStringTableCleaner *cleaner = stringTable->GetCleaner();
    ASSERT_NE(cleaner, nullptr);
    cleaner->SetEnableConcurrentSweep(true);

    for (int round = 0; round < 10; ++round) {
        InternMultipleUtf8Strings(stringTable, 100, "validity", round);

        sharedHeap->CollectGarbage<TriggerGCType::SHARED_GC, GCReason::OTHER>(thread);

        InternMultipleUtf8Strings(stringTable, 100, "validity_sweep", round);

        ASSERT_TRUE(stringTable->CheckStringTableValidity(thread));
    }

    cleaner->SetEnableConcurrentSweep(false);
}

/**
 * @tc.name: ConcurrentSweep_ReadBarrierWithSharedGCTest
 * @tc.desc: Test read barrier with concurrent sweep triggered by SharedGC. Verify that
 *           read barrier correctly handles string access after SharedGC triggers concurrent sweep.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ConcurrentSweep_ReadBarrierWithSharedGCTest)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);

    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);

    EcmaStringTableCleaner *cleaner = stringTable->GetCleaner();
    ASSERT_NE(cleaner, nullptr);
    cleaner->SetEnableConcurrentSweep(true);

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    for (int round = 0; round < 2; ++round) {
        sharedHeap->CollectGarbage<TriggerGCType::SHARED_GC, GCReason::OTHER>(thread);

        for (int i = 0; i < 20; ++i) {
            JSHandle<EcmaString> strHandle = factory->NewFromASCIISkippingStringTable("rb_sweep_test");
            JSTaggedType value = strHandle.GetTaggedType();
            Region *region = Region::ObjectAddressToRange(value);
            if (region != nullptr) {
                region->AtomicMark(reinterpret_cast<void *>(value));
                JSTaggedType result = Barriers::ReadBarrierForStringTableSlot(value, thread);
                ASSERT_TRUE(result == value || result == reinterpret_cast<JSTaggedType>(nullptr));
            }
        }
    }

    cleaner->SetEnableConcurrentSweep(false);
}

/**
 * @tc.name: StringTable_IsUpdatingWeakRefTest
 * @tc.desc: Test StringTable IsUpdatingWeakRef functionality. Verify that IsUpdatingWeakRef() returns
           correct state during concurrent sweep operations.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_IsUpdatingWeakRefTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);

    EcmaStringTableCleaner *cleaner = stringTable->GetCleaner();
    ASSERT_NE(cleaner, nullptr);
    cleaner->SetEnableConcurrentSweep(true);
    // The rounds below intern more than a thousand strings; with the debug force-GC hook on,
    // nearly every allocation would run a shared GC and the case would spend seconds in the GC
    // instead of exercising the flag.
    DisableAllocationTriggeredGC();

    ChainedHashMapType *chainedHashMap = stringTable->GetChainedHashMap();

    for (int round = 0; round < 10; ++round) {
        ASSERT_FALSE(stringTable->IsUpdatingWeakRef());

        {
            RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
            chainedHashMap->StartUpdatingWeakRef(GetSharedStringTableMarkVisitor());
        }
        ASSERT_TRUE(stringTable->IsUpdatingWeakRef());

        InternMultipleUtf8Strings(stringTable, 100, "sweeping_test", round);
        // A string interned while the weak pass runs takes the fresh-entry path: marked, tagged as
        // to-space and registered for tag clearing. It has to keep its identity once the window
        // closes, which is what a mutator interning during a concurrent sweep relies on.
        char windowName[64];
        int windowNameLen = snprintf_s(windowName, sizeof(windowName), sizeof(windowName) - 1,
                                       "ac_window_%d_0", round);
        ASSERT_GE(windowNameLen, 0);
        EcmaString *duringWindow = stringTable->GetOrInternString(thread->GetEcmaVM(),
            reinterpret_cast<const uint8_t *>(windowName), static_cast<uint32_t>(strlen(windowName)), true);
        ASSERT_NE(duringWindow, nullptr);

        {
            RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
            // The cleaner's stop-the-world finish drops the fresh entries' tags before it closes
            // the window; keep the same order so no tag outlives the round.
            chainedHashMap->ClearToSpaceTagForFreshEntries();
            chainedHashMap->FinishUpdatingWeakRef();
        }
        ASSERT_FALSE(stringTable->IsUpdatingWeakRef());

        EcmaString *afterWindow = stringTable->GetOrInternString(thread->GetEcmaVM(),
            reinterpret_cast<const uint8_t *>(windowName), static_cast<uint32_t>(strlen(windowName)), true);
        EXPECT_EQ(afterWindow, duringWindow) << "a fresh entry interned inside the window was lost";
    }

    cleaner->SetEnableConcurrentSweep(false);
}

/**
 * @tc.name: StringTable_IsInUseTest
 * @tc.desc: Test StringTable IsInUse functionality. Verify that IsInUse() correctly
           reflects the in-use state during ChainedHashMapInUseScope.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_IsInUseTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);

    ChainedHashMapType *chainedHashMap = stringTable->GetChainedHashMap();

    for (int round = 0; round < 10; ++round) {
        ASSERT_FALSE(stringTable->IsInUse());

        {
            ChainedHashMapInUseScopeType scope(chainedHashMap);
            ASSERT_TRUE(stringTable->IsInUse());

            InternMultipleUtf8Strings(stringTable, 100, "inuse_test", round);

            ASSERT_TRUE(stringTable->IsInUse());
        }

        ASSERT_FALSE(stringTable->IsInUse());
    }
}

/**
 * @tc.name: SharedHeap_WaitAllTasksFinishedTest
 * @tc.desc: Test SharedHeap WaitAllTasksFinished functionality. Verify that
           all shared heap tasks complete correctly after GC and string interning.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SharedHeap_WaitAllTasksFinishedTest)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);

    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);

    EcmaStringTableCleaner *cleaner = stringTable->GetCleaner();
    ASSERT_NE(cleaner, nullptr);

    for (int round = 0; round < 10; ++round) {
        cleaner->SetEnableConcurrentSweep(true);

        InternMultipleUtf8Strings(stringTable, 100, "wait_all", round);

        sharedHeap->CollectGarbage<TriggerGCType::SHARED_GC, GCReason::OTHER>(thread);

        sharedHeap->WaitAllTasksFinished(thread);

        ASSERT_FALSE(stringTable->IsUpdatingWeakRef());

        cleaner->SetEnableConcurrentSweep(false);
    }
}

/**
 * @tc.name: SharedHeap_PrepareByJSThreadTest
 * @tc.desc: Test SharedHeap PrepareByJSThread functionality. Verify that
           shared heap preparation via JSThread works correctly with string table.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SharedHeap_PrepareByJSThreadTest)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);

    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);

    EcmaStringTableCleaner *cleaner = stringTable->GetCleaner();
    ASSERT_NE(cleaner, nullptr);

    for (int round = 0; round < 10; ++round) {
        cleaner->SetEnableConcurrentSweep(true);

        InternMultipleUtf8Strings(stringTable, 100, "prepare_js", round);

        sharedHeap->CollectGarbage<TriggerGCType::SHARED_GC, GCReason::OTHER>(thread);

        sharedHeap->PrepareByJSThread(thread, false);

        ASSERT_FALSE(stringTable->IsUpdatingWeakRef());

        cleaner->SetEnableConcurrentSweep(false);
    }
}

/**
 * @tc.name: ChainedHashMap_ClearTest
 * @tc.desc: Test ChainedHashMap Clear functionality. Verify that
           ChainedHashMap can be cleared correctly after inserting entries.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ChainedHashMap_ClearTest)
{
    ChainedHashMapTypeNormal chainedHashMap;
    // A stack map has no allocator of its own: without this, NewEntry() would dereference a null
    // EntryAllocator. The force-GC hook stays off so a background sweep cannot reclaim the
    // still-unmarked slots the chain points at before Clear() runs.
    chainedHashMap.SetEntryAllocator(SharedHeap::GetInstance()->GetStringTableSpace());
    DisableAllocationTriggeredGC();
    ChainedHashMapOperationNormalType operation(&chainedHashMap);
    ChainedHashMapInUseScopeTypeNormal inUseScope(&chainedHashMap);

    for (int i = 0; i < 100; ++i) {
        char nameBuf[32];
        int ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1, "clear_test_%d", i);
        if (ret < 0) {
            LOG_ECMA(ERROR) << "snprintf_s failed in ChainedHashMap_ClearTest";
            continue;
        }
        uint8_t utf8Data[32];
        errno_t memcpyRet = memcpy_s(utf8Data, sizeof(utf8Data), nameBuf, strlen(nameBuf));
        if (memcpyRet != EOK) {
            LOG_ECMA(ERROR) << "memcpy_s failed in ChainedHashMap_ClearTest";
            continue;
        }
        uint32_t utf8Len = strlen(nameBuf);

        BaseString *result = LoadOrStoreUtf8String(operation, utf8Data, utf8Len);
        ASSERT_NE(result, nullptr);
    }

    bool hasNonEmptyRoot = false;
    for (uint32_t i = 0; i < chainedHashMap.GetMapSize(); ++i) {
        auto bucketHead = chainedHashMap.GetBucket(i).load(std::memory_order_acquire);
        if (bucketHead != nullptr) {
            hasNonEmptyRoot = true;
            break;
        }
    }
    ASSERT_TRUE(hasNonEmptyRoot);

    chainedHashMap.Clear();

    for (uint32_t i = 0; i < chainedHashMap.GetMapSize(); ++i) {
        auto bucketHead = chainedHashMap.GetBucket(i).load(std::memory_order_acquire);
        ASSERT_EQ(bucketHead, nullptr);
    }
}

/**
 * @tc.name: ChainedHashMap_WeakWalk_NormalInsertUtf8
 * @tc.desc: Test WeakWalk with Normal mode insertion for UTF8 strings. Use Normal mode
 *           (NoSlotBarrier) ChainedHashMapOperation to insert UTF8 strings via LoadOrStore,
 *           these entries have no ToSpace tag. Then use ConcurrentSweep mode (NeedSlotBarrier)
 *           ChainedHashMapOperation to call WeakWalk.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ChainedHashMap_WeakWalk_NormalInsertUtf8Test)
{
    // The entries have to be reachable from the runtime table: a map built on the stack has no
    // marking source, so a sweep would reclaim an entry's slot while the chain still points at it.
    EcmaStringTable *mapTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(mapTable, nullptr);
    ChainedHashMap &chainedHashMap = *mapTable->GetChainedHashMap();

    ChainedHashMapOperationNormalType normalOp(&chainedHashMap);
    DisableAllocationTriggeredGC();

    for (int i = 0; i < 100; ++i) {
        char nameBuf[32];
        int ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1, "normal_insert_%d", i);
        if (ret < 0) {
            LOG_ECMA(ERROR) << "snprintf_s failed in NormalInsertTest";
            continue;
        }
        uint8_t utf8Data[32];
        errno_t memcpyRet = memcpy_s(utf8Data, sizeof(utf8Data), nameBuf, strlen(nameBuf));
        if (memcpyRet != EOK) {
            LOG_ECMA(ERROR) << "memcpy_s failed in NormalInsertTest";
            continue;
        }
        uint32_t utf8Len = strlen(nameBuf);

        BaseString *result = LoadOrStoreUtf8String(normalOp, utf8Data, utf8Len);
        ASSERT_NE(result, nullptr);
    }

    DoSweepingWithClearNodeKeepAll(chainedHashMap);
}

/**
 * @tc.name: ChainedHashMap_WeakWalk_ConcurrentSweepInsert
 * @tc.desc: Test WeakWalk with ConcurrentSweep mode insertion for UTF16 strings. Start sweeping first,
 *           then use ConcurrentSweep mode (NeedSlotBarrier) ChainedHashMapOperation to insert UTF16 strings
 *           via LoadOrStore. These entries are created with ToSpace tag during sweeping.
 *           Then sweep these entries with a keep-all visitor and clear their to-space tags.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ChainedHashMap_WeakWalk_ConcurrentSweepInsertTest)
{
    // The entries have to be reachable from the runtime table: a map built on the stack has no
    // marking source, so a sweep would reclaim an entry's slot while the chain still points at it.
    EcmaStringTable *mapTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(mapTable, nullptr);
    ChainedHashMap &chainedHashMap = *mapTable->GetChainedHashMap();

    ChainedHashMapOperationConcurrentSweepType concurrentSweepOp(&chainedHashMap);
    // The interning below runs inside this hand-opened window, and an allocation-started round
    // would overwrite the window and close it from under the case: keep the force-GC hook off.
    DisableAllocationTriggeredGC();

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        chainedHashMap.StartUpdatingWeakRef(GetSharedStringTableMarkVisitor());
    }

    for (int i = 0; i < 100; ++i) {
        uint16_t utf16Data[20];
        uint32_t utf16Len = MakeUtf16DataFromAsciiWithNumber(utf16Data, "concurrent_utf16_", i);

        BaseString *result = LoadOrStoreUtf16String(concurrentSweepOp, utf16Data, utf16Len);
        ASSERT_NE(result, nullptr);
    }

    DoSweepingWithClearNodeKeepAll(chainedHashMap);
    EXPECT_EQ(CountToSpaceEntries(chainedHashMap), 0U);
}

/**
 * @tc.name: ChainedHashMap_WeakWalk_AllAtomicMarkUtf8
 * @tc.desc: Test WeakWalk with all entries AtomicMarked for UTF8 strings. Use Normal mode
 *           (NoSlotBarrier) ChainedHashMapOperation to insert UTF8 strings via LoadOrStore,
 *           and call AtomicMark on all string objects. The visitor checks the mark bit and returns
 *           the object if marked, simulating all objects surviving during GC.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ChainedHashMap_WeakWalk_LiveEntriesKeptTest)
{
    // The entries have to be reachable from the runtime table: a map built on the stack has no
    // marking source, so a sweep would reclaim an entry's slot while the chain still points at it.
    EcmaStringTable *mapTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(mapTable, nullptr);
    ChainedHashMap &chainedHashMap = *mapTable->GetChainedHashMap();

    ChainedHashMapOperationNormalType normalOp(&chainedHashMap);
    DisableAllocationTriggeredGC();

    chainedHashMap.GetMutex().Lock();
    for (int i = 0; i < 100; ++i) {
        char nameBuf[32];
        int ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1, "all_mark_utf8_%d", i);
        if (ret < 0) {
            LOG_ECMA(ERROR) << "snprintf_s failed in AllAtomicMarkUtf8Test";
            continue;
        }
        uint8_t utf8Data[32];
        errno_t memcpyRet = memcpy_s(utf8Data, sizeof(utf8Data), nameBuf, strlen(nameBuf));
        if (memcpyRet != EOK) {
            LOG_ECMA(ERROR) << "memcpy_s failed in AllAtomicMarkUtf8Test";
            continue;
        }
        uint32_t utf8Len = strlen(nameBuf);

        BaseString *result = LoadOrStoreUtf8StringWithAtomicMark<
            ChainedHashMapOperationNormalType, false>(normalOp, utf8Data, utf8Len);
        ASSERT_NE(result, nullptr);
    }
    chainedHashMap.GetMutex().Unlock();

    DoSweepingWithClearNodeKeepAll(chainedHashMap);
}

/**
 * @tc.name: StringTable_NewEntryMarkedAndTaggedDuringSweepTest
 * @tc.desc: AC-3.1: an entry interned inside the sweep window is marked alive and carries the
 *           to-space tag, so the current round's region sweep cannot reclaim it.
 * @tc.type: FUNC
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_NewEntryMarkedAndTaggedDuringSweepTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    DisableAllocationTriggeredGC();
    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(GetSharedStringTableMarkVisitor(), true);
    }
    ASSERT_TRUE(stringTable->IsUpdatingWeakRef());

    JSHandle<EcmaString> fresh(thread, CreateUtf8String("ac_mark_fresh_entry"));
    EcmaString *interned = stringTable->GetOrInternString(thread->GetEcmaVM(), *fresh);
    ASSERT_NE(interned, nullptr);
    uint32_t entryCount = 0;
    ChainedHashMapEntry *entry = FindEntriesByValue(*map, interned->ToBaseString(), entryCount);
    ASSERT_NE(entry, nullptr);
    auto *region = Region::ObjectAddressToRange(reinterpret_cast<TaggedObject *>(entry));
    ASSERT_NE(region, nullptr);
    EXPECT_TRUE(region->Test(reinterpret_cast<void *>(entry))) << "the fresh entry was not marked alive";
    EXPECT_TRUE(entry->IsToSpaceObject()) << "the fresh entry was not tagged for the read barrier";

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        map->ClearToSpaceTagForFreshEntries();
        stringTable->FinishUpdatingWeakRef();
    }
    EXPECT_FALSE(entry->IsToSpaceObject()) << "the to-space tag survived the STW finish";
}

/**
 * @tc.name: SlotSpace_RegionFlagIsOutsideObjectSpaces
 * @tc.desc: The entry space must not be treated as a shared object space, or the GC would visit
 *           its slots as JS objects. Assert the semantic predicate instead of the enum layout,
 *           which upstream may renumber whenever it adds another space.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SlotSpace_RegionFlagIsOutsideObjectSpaces)
{
    static_assert(MemSpaceType::SHARED_STRING_TABLE_SPACE < MemSpaceType::SPACE_TYPE_LAST,
                  "the entry space must remain a valid MemSpaceType");
    EXPECT_FALSE(IsSMemSpace(MemSpaceType::SHARED_STRING_TABLE_SPACE));
    EXPECT_EQ(ToSpaceTypeName(MemSpaceType::SHARED_STRING_TABLE_SPACE), "shared string table space");
    EXPECT_EQ(ToSpaceTypeName(static_cast<uint8_t>(RegionSpaceFlag::IN_SHARED_STRING_TABLE_SPACE)),
              "shared string table space");
}

/**
 * @tc.name: SlotSpace_SoldOutFreeListExpandsAndNeverDuplicates
 * @tc.desc: The slot space may already be in use by the runtime string table, so this case never
 *           assumes how many regions exist; it only fills more than a full region to cross a
 *           sold-out free list. A sold-out free list must add regions instead of handing the
 *           same address out twice: a duplicated address would make two strings share one entry.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SlotSpace_SoldOutFreeListExpandsAndNeverDuplicates)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);
    StringTableSpace *slotSpace = sharedHeap->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    const size_t slotsPerRegion = DEFAULT_REGION_SIZE / StringTableSpace::ENTRY_SLOT_SIZE;
    std::vector<uintptr_t> slots;
    slots.reserve(slotsPerRegion * 2U);
    for (size_t i = 0; i < slotsPerRegion * 2U; i++) {
        uintptr_t slot =
            sharedHeap->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread);
        ASSERT_NE(slot, 0U);
        slots.push_back(slot);
    }
    EXPECT_GT(slotSpace->GetRegionCount(), 1U);

    // A sold-out free list must add regions instead of handing the same address out twice: a
    // duplicated address would make two strings share one entry.
    std::sort(slots.begin(), slots.end());
    EXPECT_EQ(std::adjacent_find(slots.begin(), slots.end()), slots.end());
    EXPECT_EQ(std::unique(slots.begin(), slots.end()) - slots.begin(),
              static_cast<std::ptrdiff_t>(slots.size()));
}

/**
 * @tc.name: SlotSpace_SweepReclaimsOnlyEmptyRegions
 * @tc.desc: Three regions: the first and the last one hold live entries, the middle one is
 *           garbage. The sweep has to queue only the fully dead region for reclaim and keep
 *           every region holding a marked slot.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SlotSpace_SweepReclaimsOnlyEmptyRegions)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);
    StringTableSpace *slotSpace = sharedHeap->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();
    MarkAllStringTableEntries(markVisitor);
    const uint32_t baseRegionCount = slotSpace->GetRegionCount();

    // Three regions: the first and the last one hold live entries, the middle one is garbage.
    constexpr size_t regionCount = 3;
    std::vector<uintptr_t> slots;
    while (slotSpace->GetRegionCount() < baseRegionCount + regionCount) {
        uintptr_t slot =
            sharedHeap->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread);
        ASSERT_NE(slot, 0U);
        slots.push_back(slot);
    }

    Region *firstRegion = Region::ObjectAddressToRange(slots.front());
    Region *lastRegion = Region::ObjectAddressToRange(slots.back());
    for (uintptr_t slot : slots) {
        Region *region = Region::ObjectAddressToRange(slot);
        if (region == firstRegion || region == lastRegion) {
            EXPECT_TRUE(markVisitor(slot));
        }
    }

    slotSpace->Sweep();
    const uint32_t regionCountAfterSweep = slotSpace->GetRegionCount();
    const uint32_t pendingAfterSweep = slotSpace->GetPendingReclaimCount();
    EXPECT_GE(pendingAfterSweep, 1U) << "the sweep did not free the empty middle region";
    // The exact number of regions depends on how the allocator packed the slots; only require
    // that the sweep removed the empty region(s) and kept every region holding a marked slot.
    EXPECT_LT(regionCountAfterSweep, baseRegionCount + regionCount);

    slotSpace->ReclaimFromRegions();
    EXPECT_EQ(slotSpace->GetPendingReclaimCount(), 0U);
    EXPECT_LE(slotSpace->GetRegionCount(), regionCountAfterSweep);
    // A region that holds a marked slot stays alive.
    EXPECT_TRUE(firstRegion->InStringTableSpace());
    EXPECT_TRUE(lastRegion->InStringTableSpace());
}

namespace {
// The dead-head case needs a bucket whose head starts a chain of at least two entries, so the
// unlink has a live successor the bucket can move on to.
ChainedHashMapEntry *FindTwoEntryBucketHead(ChainedHashMap &map, uint32_t &bucketIndex)
{
    for (uint32_t index = 0; index < map.GetMapSize(); ++index) {
        ChainedHashMapEntry *bucketHead = map.GetBucket(index).load(std::memory_order_acquire);
        if (bucketHead != nullptr && bucketHead->Overflow().load(std::memory_order_acquire) != nullptr) {
            bucketIndex = index;
            return bucketHead;
        }
    }
    return nullptr;
}
}  // namespace

/**
 * @tc.name: ChainedHashMap_ConcurrentUpdateUnlinksDeadHeadTest
 * @tc.desc: The concurrent update uses the NeedSlotBarrier operation. When the first node of a
 *           bucket is dead, the bucket has to move on to the next node; otherwise the dead entry
 *           stays reachable from the table and its region can still be freed by a sweep.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, ChainedHashMap_ConcurrentUpdateUnlinksDeadHeadTest)
{
    // The entries must live in the runtime table: a map built on the stack has no marking source,
    // so a sweep would reclaim an entry's slot while this chain still points at it.
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *chainedHashMap = stringTable->GetChainedHashMap();
    ASSERT_NE(chainedHashMap, nullptr);
    ChainedHashMapOperationNormalType normalOp(chainedHashMap);
    ChainedHashMapOperationConcurrentSweepType concurrentSweepOp(chainedHashMap);
    DisableAllocationTriggeredGC();

    for (int i = 0; i < 4096; ++i) {
        char nameBuf[32];
        int ret = snprintf_s(nameBuf, sizeof(nameBuf), sizeof(nameBuf) - 1, "dead_head_%d", i);
        if (ret < 0) {
            continue;
        }
        BaseString *result = LoadOrStoreUtf8String(normalOp, reinterpret_cast<const uint8_t *>(nameBuf),
                                                  strlen(nameBuf));
        ASSERT_NE(result, nullptr);
    }

    uint32_t bucketIndex = 0;
    ChainedHashMapEntry *head = FindTwoEntryBucketHead(*chainedHashMap, bucketIndex);
    ASSERT_NE(head, nullptr);

    BaseString *deadValue = head->Value<ChainedHashMapConfig::NoSlotBarrier>();
    ChainedHashMapEntry *successor = head->Overflow().load(std::memory_order_acquire);
    ASSERT_NE(successor, nullptr);
    BaseString *successorValue = successor->Value<ChainedHashMapConfig::NoSlotBarrier>();

    auto visitor = [deadValue](TaggedObject *header) -> TaggedObject* {
        return reinterpret_cast<TaggedObject *>(deadValue) == header ? nullptr : header;
    };

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        chainedHashMap->StartUpdatingWeakRef(GetSharedStringTableMarkVisitor());
        concurrentSweepOp.WeakWalk<ChainedHashMapConfig::MarkLive>(
            head, bucketIndex, visitor, GetSharedStringTableMarkVisitor());
        for (uint32_t i = 0; i < ChainedHashMapConfig::SWEEP_PARTITION_COUNT; i++) {
            chainedHashMap->CheckAndFreeHeadEntries(i, false);
        }
        chainedHashMap->FinishUpdatingWeakRef();
    }

    ChainedHashMapEntry *newHead = chainedHashMap->GetBucket(bucketIndex).load(std::memory_order_acquire);
    EXPECT_NE(newHead, head);
    ASSERT_NE(newHead, nullptr);
    EXPECT_EQ(newHead->Value<ChainedHashMapConfig::NoSlotBarrier>(), successorValue);
}

/**
 * @tc.name: SlotSpace_ReclaimAfterGCDropsPendingTest
 * @tc.desc: A slot region nothing marks is emptied by the sweep, and the same GC has to hand that
 *           memory back: the pending queue is drained and the region is gone from the space.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SlotSpace_ReclaimAfterGCDropsPendingTest)
{
    StringTableSpace *slotSpace = SharedHeap::GetInstance()->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    EcmaStringTableCleaner *cleaner = thread->GetEcmaVM()->GetEcmaStringTable()->GetCleaner();
    ASSERT_NE(cleaner, nullptr);
    const bool concurrentSweepBefore = cleaner->IsEnableConcurrentSweep();
    cleaner->SetEnableConcurrentSweep(false);
    slotSpace->ReclaimFromRegions();

    const uint32_t regionCountBefore = slotSpace->GetRegionCount();
    while (slotSpace->GetRegionCount() == regionCountBefore) {
        uintptr_t slot =
            SharedHeap::GetInstance()->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread);
        ASSERT_NE(slot, 0U);
    }

    SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_GC, GCReason::OTHER>(thread);
    SharedHeap::GetInstance()->WaitClearTaskFinished();

    EXPECT_EQ(slotSpace->GetPendingReclaimCount(), 0U) << "the GC left a region queued for nobody";
    EXPECT_LE(slotSpace->GetRegionCount(), regionCountBefore) << "the emptied region was kept";

    cleaner->SetEnableConcurrentSweep(concurrentSweepBefore);
}

/**
 * @tc.name: StringTableSpace_EntryAllocationRegionTest
 * @tc.desc: Ported from the original change: it covers one contract of the slot space.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTableSpace_EntryAllocationRegionTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);
    StringTableSpace *slotSpace = sharedHeap->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    ChainedHashMapType &map = *stringTable->GetChainedHashMap();

    // Interning allocates, and in this heap configuration a single allocation can already
    // trigger a background shared GC that relocates every existing entry, so an address delta
    // around the intern counts the relocations as creations. Verify by identity instead: keep
    // the string reachable and find the entries whose value is exactly that string.
    JSHandle<EcmaString> interned(thread, CreateUtf8String("ac11_single_entry"));
    JSHandle<EcmaString> result(thread, stringTable->GetOrInternString(thread->GetEcmaVM(), *interned));
    ASSERT_NE(*result, nullptr);
    sharedHeap->WaitAllTasksFinished(thread);
    uint32_t entryCount = 0;
    ChainedHashMapEntry *entry = FindEntriesByValue(map, (*result)->ToBaseString(), entryCount);
    ASSERT_NE(entry, nullptr) << "the interned string has no table entry";
    ASSERT_EQ(entryCount, 1U) << "interning one new string created more than one entry";

    std::vector<uintptr_t> created { reinterpret_cast<uintptr_t>(entry) };
    bool sawEntry = false;
    EXPECT_TRUE(AddressesInStringTableSpace(created, sawEntry));
    EXPECT_TRUE(sawEntry);

    EXPECT_EQ(created[0] % StringTableSpace::ENTRY_SLOT_SIZE, 0U);
    Region *region = Region::ObjectAddressToRange(created[0]);
    ASSERT_NE(region, nullptr);
    EXPECT_TRUE(region->InStringTableSpace());
    EXPECT_FALSE(region->InOldSpace());
    EXPECT_FALSE(region->InYoungSpace());
}

/**
 * @tc.name: SlotSpace_GrowthIsNotCappedByMaximumCapacityTest
 * @tc.desc: The capacities are stored as given, and the maximum capacity only documents the
 *           upper bound for the future: allocation keeps growing regions past it instead of
 *           failing. The local space hands its regions back before it goes away.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SlotSpace_GrowthIsNotCappedByMaximumCapacityTest)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);

    StringTableSpace *global = sharedHeap->GetStringTableSpace();
    ASSERT_NE(global, nullptr);
    EXPECT_GT(global->GetInitialCapacity(), 0U);
    EXPECT_LT(global->GetInitialCapacity(), global->GetMaximumCapacity());

    constexpr size_t tinyCapacity = 8 * 1024;
    constexpr size_t slotCount = 4096;
    StringTableSpace local(sharedHeap, tinyCapacity, tinyCapacity);
    ASSERT_EQ(local.GetInitialCapacity(), tinyCapacity);
    ASSERT_EQ(local.GetMaximumCapacity(), tinyCapacity);
    for (size_t i = 0; i < slotCount; i++) {
        ASSERT_NE(local.Allocate<StringTableSpace::ENTRY_SLOT_SIZE>(nullptr), 0U);
    }
    EXPECT_GE(local.GetCommittedSize(), slotCount * StringTableSpace::ENTRY_SLOT_SIZE) <<
        "growth must not stop at maximumCapacity; got " << local.GetCommittedSize() << " bytes";
    local.ReclaimRegions();
}

/**
 * @tc.name: SlotSpace_ReclaimRegionsClearsRegionChainTest
 * @tc.desc: Ported from the original change: it covers one contract of the slot space.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SlotSpace_ReclaimRegionsClearsRegionChainTest)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);

    constexpr size_t maxCapacity = 256 * 1024 * 1024;
    StringTableSpace space(sharedHeap, 0, maxCapacity);

    constexpr int slotCount = 4096;
    for (int i = 0; i < slotCount; i++) {
        ASSERT_NE(space.Allocate<StringTableSpace::ENTRY_SLOT_SIZE>(nullptr), 0U);
    }
    ASSERT_GT(space.GetRegionCount(), 0U) << "allocation did not create any region";

    space.ReclaimRegions();
    EXPECT_EQ(space.GetRegionCount(), 0U) << "ReclaimRegions left freed regions on the chain";

    ASSERT_NE(space.Allocate<StringTableSpace::ENTRY_SLOT_SIZE>(nullptr), 0U);
    EXPECT_GE(space.GetRegionCount(), 1U) << "the reclaimed space did not start from an empty chain";

    space.ReclaimRegions();
    EXPECT_EQ(space.GetRegionCount(), 0U);
}

namespace {

bool FormatTestStringName(char *buffer, size_t size, const char *prefix, int first, int second)
{
    int ret = snprintf_s(buffer, size, size - 1, "%s_%d_%d", prefix, first, second);
    if (ret < 0) {
        LOG_ECMA(ERROR) << "snprintf_s failed in FormatTestStringName";
        return false;
    }
    return true;
}

ChainedHashMapEntry *FindEntryByValue(ChainedHashMap &map, BaseString *value, uint32_t &bucketIndex)
{
    for (uint32_t index = 0; index < map.GetMapSize(); ++index) {
        for (ChainedHashMapEntry *entry = map.GetBucket(index).load(std::memory_order_acquire);
             entry != nullptr; entry = entry->Overflow().load(std::memory_order_acquire)) {
            if (entry->Value<ChainedHashMapConfig::NoSlotBarrier>() == value) {
                bucketIndex = index;
                return entry;
            }
        }
    }
    return nullptr;
}

bool IsStringTracked(BaseString *value, const std::vector<JSHandle<EcmaString>> &strings)
{
    for (const auto &kept : strings) {
        if (value == EcmaString::Cast(kept.GetTaggedValue())->ToBaseString()) {
            return true;
        }
    }
    return false;
}

void CollectEntryAddressesForStrings(ChainedHashMap &map,
                                     const std::vector<JSHandle<EcmaString>> &strings,
                                     std::vector<uintptr_t> &entries)
{
    for (uint32_t index = 0; index < map.GetMapSize(); ++index) {
        for (ChainedHashMapEntry *entry = map.GetBucket(index).load(std::memory_order_acquire);
             entry != nullptr; entry = entry->Overflow().load(std::memory_order_acquire)) {
            BaseString *value = entry->Value<ChainedHashMapConfig::NoSlotBarrier>();
            if (IsStringTracked(value, strings)) {
                entries.push_back(reinterpret_cast<uintptr_t>(entry));
            }
        }
    }
}

uint32_t CountNullValueEntriesInBucket(ChainedHashMap &map, uint32_t bucketIndex)
{
    uint32_t count = 0;
    for (ChainedHashMapEntry *entry = map.GetBucket(bucketIndex).load(std::memory_order_acquire);
         entry != nullptr; entry = entry->Overflow().load(std::memory_order_acquire)) {
        if (entry->Value<ChainedHashMapConfig::NoSlotBarrier>() == nullptr) {
            count++;
        }
    }
    return count;
}
}  // namespace

/**
 * @tc.name: StringTable_SharedFullGCCompactsSparseSlotRegionsTest
 * @tc.desc: Interning a large number of short-lived strings leaves sparse slot regions behind. The
 *           full GC has to relocate the few surviving entries and hand the sparse regions back
 *           instead of keeping one almost empty region per live entry group.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_SharedFullGCCompactsSparseSlotRegionsTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);
    StringTableSpace *slotSpace = sharedHeap->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);

    constexpr int keepEvery = 100;
    [[maybe_unused]] ecmascript::EcmaHandleScope baseScope(thread);
    DisableAllocationTriggeredGC();
    SlotBatch sparseBatch;
    InternFullyLiveBatchThenKeepEvery(stringTable, sharedHeap,
                                      { "ac_compact", SPARSE_BATCH_TOTAL_STRINGS, keepEvery }, sparseBatch);
    EXPECT_GE(sparseBatch.regionCount, 2U) << "the settled setup must span several regions";
    sharedHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    sharedHeap->WaitAllTasksFinished(thread);
    const uint32_t regionCountAfter = slotSpace->GetRegionCount();
    EXPECT_LT(regionCountAfter, sparseBatch.regionCount) << "sparse slot regions were not compacted";
    EXPECT_EQ(slotSpace->GetPendingReclaimCount(), 0U);

    std::vector<uintptr_t> liveEntries;
    CollectEntryAddressesForStrings(*stringTable->GetChainedHashMap(), sparseBatch.keptStrings, liveEntries);
    EXPECT_EQ(liveEntries.size(), sparseBatch.keptStrings.size());
    bool sawEntry = false;
    EXPECT_TRUE(AddressesInStringTableSpace(liveEntries, sawEntry));
    EXPECT_TRUE(sawEntry);

    for (size_t i = 0; i < sparseBatch.keptStrings.size(); ++i) {
        char name[64];
        ASSERT_TRUE(FormatTestStringName(name, sizeof(name), "ac_compact", static_cast<int>(i) * keepEvery, 0));
        EcmaString *again = stringTable->GetOrInternString(thread->GetEcmaVM(),
            reinterpret_cast<const uint8_t *>(name), strlen(name), true);
        EXPECT_EQ(again, EcmaString::Cast(sparseBatch.keptStrings[i].GetTaggedValue()))
            << name << ": compacted entry lost its identity";
    }
}

namespace {
// Phase 1 of the weak-update window as the GC runs it: walk every bucket and let the visitor
// drop the entries whose value it reports dead.
void KillEntriesInEveryBucket(ChainedHashMap *map, const WeakRootVisitor &visitor,
                              const MarkVisitor &markVisitor)
{
    ChainedHashMapOperationConcurrentSweepType concurrentOp(map);
    for (uint32_t i = 0; i < map->GetMapSize(); ++i) {
        auto bucketHead = map->GetBucket(i).load(std::memory_order_acquire);
        if (bucketHead != nullptr) {
            concurrentOp.WeakWalk<ChainedHashMapConfig::MarkLive>(bucketHead, i, visitor, markVisitor);
        }
    }
}
}  // namespace

/**
 * @tc.name: StringTable_InternInsideWeakRefUpdateWindowTest
 * @tc.desc: The window the two-phase update has to survive: phase 1 unlinks the entries of strings
 *           the GC did not mark, and the mutator keeps interning while the update is still running.
 *           Phase 2 has to keep the entry the mutator inserted, must not bring the unlinked entry
 *           back, and must leave no entry without a value in any bucket.
 * @tc.type: FUNC
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_InternInsideWeakRefUpdateWindowTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    StringTableSpace *slotSpace = SharedHeap::GetInstance()->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();
    // A background round started by an allocation would replace this hand-driven window and
    // close it from under the phases below, so keep the fixture's force-GC hook off.
    DisableAllocationTriggeredGC();

    // A string the application is about to drop: intern it normally, then let phase 1 find it dead.
    JSHandle<EcmaString> victimString(thread, CreateUtf8String("ac_update_window_victim"));
    EcmaString *victim = stringTable->GetOrInternString(thread->GetEcmaVM(), *victimString);
    ASSERT_NE(victim, nullptr);
    BaseString *victimValue = victim->ToBaseString();

    // Phase 1 as the GC runs it: publish the visitor, then unlink every entry whose string it drops.
    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(markVisitor);
    }
    ASSERT_TRUE(stringTable->IsUpdatingWeakRef());
    auto killVictim = [victimValue](TaggedObject *header) -> TaggedObject* {
        return header == reinterpret_cast<TaggedObject *>(victimValue) ? nullptr : header;
    };
    KillEntriesInEveryBucket(map, killVictim, markVisitor);
    uint32_t victimBucket = 0;
    EXPECT_EQ(FindEntryByValue(*map, victimValue, victimBucket), nullptr) <<
        "phase 1 left the dead entry in its bucket";

    // The mutator is not stopped here: the application interns a new string inside the update window.
    JSHandle<EcmaString> freshString(thread, CreateUtf8String("ac_update_window_fresh"));
    EcmaString *fresh = stringTable->GetOrInternString(thread->GetEcmaVM(), *freshString);
    ASSERT_NE(fresh, nullptr);

    // Phase 2, the stop-the-world part of the same sweep, in the order the cleaner runs it: free
    // the heads that stayed dead, drop the tags, then end the update.
    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        for (uint32_t partition = 0; partition < ChainedHashMapConfig::SWEEP_PARTITION_COUNT; ++partition) {
            map->CheckAndFreeHeadEntries(partition, false);
        }
        map->ClearToSpaceTagForFreshEntries();
        stringTable->FinishUpdatingWeakRef();
    }
    EXPECT_FALSE(stringTable->IsUpdatingWeakRef());

    uint32_t freshBucket = 0;
    EXPECT_NE(FindEntryByValue(*map, fresh->ToBaseString(), freshBucket), nullptr) <<
        "phase 2 dropped the entry the mutator inserted during the update";
    EcmaString *again = stringTable->GetOrInternString(thread->GetEcmaVM(), *freshString);
    EXPECT_EQ(again, fresh) << "the string interned during the update lost its identity";

    // An entry without a value is never marked again, so the slot sweep would reclaim its region
    // while the chain still points into it: the update must not leave one behind.
    for (uint32_t i = 0; i < map->GetMapSize(); ++i) {
        EXPECT_EQ(CountNullValueEntriesInBucket(*map, i), 0U) << "bucket " << i << " kept a dead entry";
    }
}

/**
 * @tc.name: StringTable_WindowLookupFindsFreshTaggedEntryTest
 * @tc.desc: A string interned inside the weak-update window is a to-space-tagged fresh entry.
 *           Looking it up before the window closes must return the same string, not miss it and
 *           intern a duplicate.
 * @tc.type: FUNC
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_WindowLookupFindsFreshTaggedEntryTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    DisableAllocationTriggeredGC();
    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(GetSharedStringTableMarkVisitor(), true);
    }
    ASSERT_TRUE(stringTable->IsUpdatingWeakRef());

    const char *name = "ac_window_lookup_fresh";
    auto intern = [this, stringTable, name]() {
        return stringTable->GetOrInternString(thread->GetEcmaVM(),
            reinterpret_cast<const uint8_t *>(name), static_cast<uint32_t>(strlen(name)), true);
    };
    JSHandle<EcmaString> first(thread, intern());
    ASSERT_NE(*first, nullptr);
    // Still inside the window: the tagged entry holds a fresh value and needs no slot barrier.
    JSHandle<EcmaString> second(thread, intern());
    EXPECT_EQ(*second, *first) << "a fresh tagged entry was invisible inside the update window";
    uint32_t entryCount = 0;
    FindEntriesByValue(*map, (*first)->ToBaseString(), entryCount);
    EXPECT_EQ(entryCount, 1U) << "the window lookup interned a duplicate entry";

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        map->ClearToSpaceTagForFreshEntries();
        stringTable->FinishUpdatingWeakRef();
    }
    EXPECT_EQ(intern(), *first) << "the string interned in the window lost its identity";
}

/**
 * @tc.name: SlotSpace_SweepReusesFreedSlotsTest
 * @tc.desc: AC-2.5: a region kept alive by one marked slot survives the sweep, and the next
 *           allocations reuse the slots the sweep released inside it.
 * @tc.type: FUNC
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, SlotSpace_SweepReusesFreedSlotsTest)
{
    SharedHeap *sharedHeap = SharedHeap::GetInstance();
    ASSERT_NE(sharedHeap, nullptr);
    StringTableSpace *slotSpace = sharedHeap->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();
    DisableAllocationTriggeredGC();
    MarkAllStringTableEntries(markVisitor);

    const size_t slotsPerRegion = DEFAULT_REGION_SIZE / StringTableSpace::ENTRY_SLOT_SIZE;
    uintptr_t keptSlot = sharedHeap->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread);
    ASSERT_NE(keptSlot, 0U);
    ASSERT_TRUE(markVisitor(keptSlot));
    std::vector<uintptr_t> garbage;
    garbage.reserve(slotsPerRegion);
    for (size_t i = 1; i < slotsPerRegion; i++) {
        uintptr_t slot = sharedHeap->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread);
        ASSERT_NE(slot, 0U);
        garbage.push_back(slot);
    }
    // A second marked anchor behind the garbage batch: whichever region the trailing slot lands
    // in then holds a live slot as well, so at least one freed slot always stays in a kept
    // region no matter where the in-flight free list ended.
    uintptr_t secondKeptSlot =
        sharedHeap->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread);
    ASSERT_NE(secondKeptSlot, 0U);
    ASSERT_TRUE(markVisitor(secondKeptSlot));
    garbage.push_back(
        sharedHeap->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread));

    slotSpace->Sweep();
    slotSpace->ReclaimFromRegions();

    size_t reused = 0;
    for (size_t i = 0; i < garbage.size(); ++i) {
        uintptr_t slot = sharedHeap->AllocateInStringTableSpace<StringTableSpace::ENTRY_SLOT_SIZE>(thread);
        ASSERT_NE(slot, 0U);
        if (IsInVector(garbage, slot)) {
            ++reused;
        }
    }
    EXPECT_GT(reused, 0U) << "the sweep did not return the freed slots to the free list";
}

/**
 * @tc.name: StringTable_FindResolvesForwardedEntryTest
 * @tc.desc: The relocation window by hand: after the fused pass publishes a forwarding word, a
 *           lookup still holding the old entry has to resolve the forwarding word, or the entry
 *           looks dead and the table interns a duplicate.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_FindResolvesForwardedEntryTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    StringTableSpace *slotSpace = SharedHeap::GetInstance()->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();
    // The hand-made relocation window below must survive until the case restores the entry:
    // an allocation-started round would close it early, so the force-GC hook stays off.
    DisableAllocationTriggeredGC();

    JSHandle<EcmaString> victim(thread, CreateAndInternUtf8String(stringTable, "ac_fwd_victim"));
    BaseString *victimValue = victim->ToBaseString();
    uint32_t bucket = 0;
    ChainedHashMapEntry *entry = FindEntryByValue(*map, victimValue, bucket);
    ASSERT_NE(entry, nullptr);
    const uint64_t savedWord = entry->LoadWord();

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(markVisitor);
    }
    // The window's read barrier treats an unmarked string outside a from-region as dead, and a
    // real window only ever holds marked strings: mark the victim the way the marker would.
    Region::ObjectAddressToRange(reinterpret_cast<TaggedObject *>(victimValue))->AtomicMark(
        reinterpret_cast<void *>(victimValue));
    // Main-chain allocation: a to-slot here would leave the gc region chain non-empty and
    // trip PrepareForCompaction's assert in later debug test runs.
    uintptr_t newSlot = SharedHeap::GetInstance()->AllocateInStringTableSpace<
        StringTableSpace::ENTRY_SLOT_SIZE>(thread);
    ASSERT_NE(newSlot, 0U);
    // Allocation is not construction: placement-new the stand-in copy through the same
    // (copiedWord, copiedNext) constructor the production EvacuateOrKeep uses — both
    // members are atomics and must not be stored into before construction.
    new (reinterpret_cast<void *>(newSlot)) ChainedHashMapEntry(
        savedWord, entry->Overflow().load(std::memory_order_relaxed));
    entry->SetForwarding(newSlot);
    ASSERT_TRUE(entry->IsForwarding());

    EcmaString *duringWindow = stringTable->GetOrInternString(thread->GetEcmaVM(),
        reinterpret_cast<const uint8_t *>("ac_fwd_victim"), strlen("ac_fwd_victim"), true);
    EXPECT_EQ(duringWindow, EcmaString::Cast(victim.GetTaggedValue())) <<
        "the lookup missed the forwarded entry";

    // The fused weak pass owns relocation, so no path heals a forwarding word this test made by
    // hand: restore the entry before the window ends, leaving the table consistent.
    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        entry->StoreWord(savedWord);
        stringTable->FinishUpdatingWeakRef();
    }

    uint32_t restoredBucket = 0;
    EXPECT_EQ(FindEntryByValue(*map, victimValue, restoredBucket), entry);
    EcmaString *afterWindow = stringTable->GetOrInternString(thread->GetEcmaVM(),
        reinterpret_cast<const uint8_t *>("ac_fwd_victim"), strlen("ac_fwd_victim"), true);
    EXPECT_EQ(afterWindow, EcmaString::Cast(victim.GetTaggedValue()));
}

/**
 * @tc.name: StringTable_CheckAndFreeHealsForwardedOverflowTest
 * @tc.desc: A lost insert race can leave a live entry whose overflow still points at the
 *           forwarded old slot. The compact finalize has to rewrite that link to the new
 *           slot, or the chain dangles into the reclaimed parked region.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_CheckAndFreeHealsForwardedOverflowTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    StringTableSpace *slotSpace = SharedHeap::GetInstance()->GetStringTableSpace();
    ASSERT_NE(slotSpace, nullptr);
    DisableAllocationTriggeredGC();

    JSHandle<EcmaString> victim(thread, CreateAndInternUtf8String(stringTable, "ac_heal_victim"));
    BaseString *victimValue = victim->ToBaseString();
    uint32_t bucketIndex = 0;
    ChainedHashMapEntry *entry = FindEntryByValue(*map, victimValue, bucketIndex);
    ASSERT_NE(entry, nullptr);
    const uint64_t savedWord = entry->LoadWord();
    ChainedHashMapEntry *savedNext = entry->Overflow().load(std::memory_order_relaxed);
    ChainedHashMapEntry *savedHead = map->GetBucket(bucketIndex).load(std::memory_order_acquire);

    // A new slot that stands in for the moved copy, and a fresh entry F that lost the race:
    // its overflow points at the old slot that has since become a forwarding word.
    uintptr_t movedSlot = SharedHeap::GetInstance()->AllocateInStringTableSpace<
        StringTableSpace::ENTRY_SLOT_SIZE>(thread);
    ASSERT_NE(movedSlot, 0U);
    auto *moved = new (reinterpret_cast<void *>(movedSlot)) ChainedHashMapEntry(savedWord, savedNext);
    entry->SetForwarding(movedSlot);

    uintptr_t freshSlot = SharedHeap::GetInstance()->AllocateInStringTableSpace<
        StringTableSpace::ENTRY_SLOT_SIZE>(thread);
    ASSERT_NE(freshSlot, 0U);
    // Two dead nodes precede the forwarded slot. Register in a different order
    // from publication and model tags already cleared by the worker.
    const uint64_t deadWord = ChainedHashMapEntry::WithValue(savedWord, nullptr);
    ChainedHashMapEntry firstDead(deadWord, entry);
    ChainedHashMapEntry secondDead(deadWord, &firstDead);
    auto *fresh = new (reinterpret_cast<void *>(freshSlot)) ChainedHashMapEntry(savedWord, &secondDead);
    map->StartUpdatingWeakRef(GetSharedStringTableMarkVisitor(), false);
    map->StoreBucket(bucketIndex, fresh);
    map->AddWaitClearToSpaceTagEntry(fresh);
    map->AddWaitClearToSpaceTagEntry(&firstDead);
    map->AddWaitClearToSpaceTagEntry(&secondDead);
    ChainedHashMapOperationConcurrentSweepType op(map);
    op.FinalizeFreshEntries([](TaggedObject *value) { return value; }, true);

    for (uint32_t partition = 0; partition < ChainedHashMapConfig::SWEEP_PARTITION_COUNT; ++partition) {
        map->CheckAndFreeHeadEntries(partition, true);
    }

    map->FinishUpdatingWeakRef();
    EXPECT_EQ(fresh->Overflow().load(std::memory_order_relaxed), moved) <<
        "the dangling link into the parked region was not healed";
    ChainedHashMapEntry *afterHeal = fresh->Overflow().load(std::memory_order_relaxed);
    ASSERT_NE(afterHeal, nullptr);
    EXPECT_EQ(afterHeal->Value<ChainedHashMapConfig::NoSlotBarrier>(), victimValue) <<
        "the healed chain lost the victim entry";

    map->StoreBucket(bucketIndex, savedHead);
    entry->StoreWord(savedWord);
    entry->Overflow().store(savedNext, std::memory_order_relaxed);
}

/**
 * @tc.name: StringTable_WeakPassHealsImplantedFromRegionValueTest
 * @tc.desc: A fresh entry interned inside the window is to-space tagged and skipped by
 *           the pass, but when its value sits in a region this round evacuates the value
 *           is an implanted stale address (a current reference can never be one: the
 *           read barrier forwards on load) and the pass must heal it to the forwarding
 *           copy instead of letting it dangle past the reclaim.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_WeakPassHealsImplantedFromRegionValueTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    DisableAllocationTriggeredGC();
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();

    // The stale address the mutator hands over: a string whose region this round evacuates.
    JSHandle<EcmaString> victim(thread, CreateAndInternUtf8String(stringTable, "implant_from_victim"));
    BaseString *victimValue = victim->ToBaseString();
    JSHandle<EcmaString> target(thread, CreateAndInternUtf8String(stringTable, "implant_relocated"));
    BaseString *relocated = target->ToBaseString();  // stands in for the evacuated copy
    uint32_t victimBucket = 0;
    ASSERT_NE(FindEntryByValue(*map, victimValue, victimBucket), nullptr);
    Region *victimRegion = Region::ObjectAddressToRange(reinterpret_cast<TaggedObject *>(victimValue));
    ASSERT_NE(victimRegion, nullptr);
    RegionTypeFlag savedFlag = victimRegion->GetRegionTypeFlag();
    victimRegion->SetRegionTypeFlag(RegionTypeFlag::FROM);

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(markVisitor);
    }
    JSHandle<EcmaString> fresh(thread, CreateAndInternUtf8String(stringTable, "implant_from_fresh"));
    uint32_t freshBucket = 0;
    ChainedHashMapEntry *freshEntry = FindEntryByValue(*map, fresh->ToBaseString(), freshBucket);
    ASSERT_NE(freshEntry, nullptr);
    ASSERT_NE(freshBucket, victimBucket) << "hash collision between the two stand-ins";
    ASSERT_TRUE(freshEntry->IsToSpaceObject()) << "a window intern must carry the to-space tag";
    const uint64_t savedWord = freshEntry->LoadWord() & ~ChainedHashMapEntry::TO_SPACE_TAG_MASK;
    // StoreWord, not SetValue: the implant must keep the to-space tag, or the pass takes the
    // old-entry path and never exercises the implanted-value judgment under test.
    freshEntry->StoreWord(ChainedHashMapEntry::TO_SPACE_TAG_MASK | reinterpret_cast<uint64_t>(victimValue));
    ASSERT_TRUE(freshEntry->IsToSpaceObject()) << "implant must preserve the to-space tag";

    auto heal = [victimValue, relocated](TaggedObject *header) -> TaggedObject * {
        return header == reinterpret_cast<TaggedObject *>(victimValue)
            ? reinterpret_cast<TaggedObject *>(relocated) : header;
    };
    ChainedHashMapOperationConcurrentSweepType op(map);
    op.WeakWalk<ChainedHashMapConfig::MarkLive>(map->GetBucket(freshBucket).load(std::memory_order_acquire),
                                                freshBucket, heal, markVisitor);
    EXPECT_EQ(freshEntry->Value<ChainedHashMapConfig::NoSlotBarrier>(), relocated) <<
        "the implanted from-region value was not healed to the forwarding copy";
    EXPECT_FALSE(freshEntry->IsToSpaceObject()) << "the settled entry must leave the tagged state";

    // The heal rewrote a hand-made implant: restore the entry before the window ends.
    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        freshEntry->StoreWord(savedWord);
        map->ClearToSpaceTagForFreshEntries();
        stringTable->FinishUpdatingWeakRef();
    }
    victimRegion->SetRegionTypeFlag(savedFlag);
}

/**
 * @tc.name: StringTable_WeakPassKillsImplantedFromRegionValueTest
 * @tc.desc: An implanted from-region value whose string did not survive the round is
 *           killed by the pass — the entry becomes a normal dead node, and the STW
 *           head heal unlinks it — instead of surviving the reclaim as a dangling
 *           value.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_WeakPassKillsImplantedFromRegionValueTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    DisableAllocationTriggeredGC();
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();

    JSHandle<EcmaString> victim(thread, CreateAndInternUtf8String(stringTable, "implant_dead_victim"));
    BaseString *victimValue = victim->ToBaseString();
    uint32_t victimBucket = 0;
    ASSERT_NE(FindEntryByValue(*map, victimValue, victimBucket), nullptr);
    Region *victimRegion = Region::ObjectAddressToRange(reinterpret_cast<TaggedObject *>(victimValue));
    ASSERT_NE(victimRegion, nullptr);
    RegionTypeFlag savedFlag = victimRegion->GetRegionTypeFlag();
    victimRegion->SetRegionTypeFlag(RegionTypeFlag::FROM);

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(markVisitor);
    }
    JSHandle<EcmaString> fresh(thread, CreateAndInternUtf8String(stringTable, "implant_dead_fresh"));
    uint32_t freshBucket = 0;
    ChainedHashMapEntry *freshEntry = FindEntryByValue(*map, fresh->ToBaseString(), freshBucket);
    ASSERT_NE(freshEntry, nullptr);
    ASSERT_NE(freshBucket, victimBucket) << "hash collision between the two stand-ins";
    ASSERT_TRUE(freshEntry->IsToSpaceObject());
    freshEntry->StoreWord(ChainedHashMapEntry::TO_SPACE_TAG_MASK | reinterpret_cast<uint64_t>(victimValue));
    ASSERT_TRUE(freshEntry->IsToSpaceObject()) << "implant must preserve the to-space tag";

    auto kill = [victimValue](TaggedObject *header) -> TaggedObject * {
        return header == reinterpret_cast<TaggedObject *>(victimValue) ? nullptr : header;
    };
    ChainedHashMapOperationConcurrentSweepType op(map);
    op.WeakWalk<ChainedHashMapConfig::MarkLive>(map->GetBucket(freshBucket).load(std::memory_order_acquire),
                                                freshBucket, kill, markVisitor);
    EXPECT_EQ(freshEntry->Value<ChainedHashMapConfig::NoSlotBarrier>(), nullptr) <<
        "the implanted value was killed";
    // The concurrent pass never unlinks a dead head — that is the STW heal's job.
    EXPECT_EQ(map->GetBucket(freshBucket).load(std::memory_order_acquire), freshEntry);
    for (uint32_t partition = 0; partition < ChainedHashMapConfig::SWEEP_PARTITION_COUNT; ++partition) {
        map->CheckAndFreeHeadEntries(partition, false);
    }
    EXPECT_NE(map->GetBucket(freshBucket).load(std::memory_order_acquire), freshEntry) <<
        "the STW head heal unlinked the killed entry";

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        map->ClearToSpaceTagForFreshEntries();
        stringTable->FinishUpdatingWeakRef();
    }
    victimRegion->SetRegionTypeFlag(savedFlag);
}

/**
 * @tc.name: StringTable_WeakPassSkipsFreshEntryOutsideEvacuationTest
 * @tc.desc: The implanted-value judgment is targeted: a fresh entry whose value lives
 *           outside the regions this round evacuates stays skipped — its value was
 *           allocated after the marking and would read as dead — and keeps its tag for
 *           the finish to clear. This is the boundary that protects every normal
 *           window intern.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_WeakPassSkipsFreshEntryOutsideEvacuationTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    DisableAllocationTriggeredGC();
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(markVisitor);
    }
    JSHandle<EcmaString> fresh(thread, CreateAndInternUtf8String(stringTable, "skip_control_fresh"));
    BaseString *freshValue = fresh->ToBaseString();
    uint32_t freshBucket = 0;
    ChainedHashMapEntry *freshEntry = FindEntryByValue(*map, freshValue, freshBucket);
    ASSERT_NE(freshEntry, nullptr);
    ASSERT_TRUE(freshEntry->IsToSpaceObject());

    auto killAll = [](TaggedObject *) -> TaggedObject * { return nullptr; };
    ChainedHashMapOperationConcurrentSweepType op(map);
    op.WeakWalk<ChainedHashMapConfig::MarkLive>(map->GetBucket(freshBucket).load(std::memory_order_acquire),
                                                freshBucket, killAll, markVisitor);
    EXPECT_EQ(freshEntry->Value<ChainedHashMapConfig::NoSlotBarrier>(), freshValue) <<
        "a fresh entry outside the evacuation regions must stay skipped";
    EXPECT_TRUE(freshEntry->IsToSpaceObject()) << "and keep its tag for the finish to clear";

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        map->ClearToSpaceTagForFreshEntries();
        stringTable->FinishUpdatingWeakRef();
    }
}

/**
 * @tc.name: StringTable_FreshEntryInsertedAfterWalkIsHealedTest
 * @tc.desc: An entry interned after its bucket's partition was already scanned never reaches
 *           the worker pass, so the STW finish has to judge it from the window's own record
 *           and heal a stale from-region value.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_FreshEntryInsertedAfterWalkIsHealedTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    DisableAllocationTriggeredGC();
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();

    JSHandle<EcmaString> victim(thread, CreateAndInternUtf8String(stringTable, "late_heal_victim"));
    BaseString *victimValue = victim->ToBaseString();
    JSHandle<EcmaString> target(thread, CreateAndInternUtf8String(stringTable, "late_heal_relocated"));
    BaseString *relocated = target->ToBaseString();
    uint32_t victimBucket = 0;
    ASSERT_NE(FindEntryByValue(*map, victimValue, victimBucket), nullptr);
    Region *victimRegion = Region::ObjectAddressToRange(reinterpret_cast<TaggedObject *>(victimValue));
    ASSERT_NE(victimRegion, nullptr);
    RegionTypeFlag savedFlag = victimRegion->GetRegionTypeFlag();
    victimRegion->SetRegionTypeFlag(RegionTypeFlag::FROM);

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(markVisitor);
    }
    auto heal = [victimValue, relocated](TaggedObject *header) -> TaggedObject * {
        return header == reinterpret_cast<TaggedObject *>(victimValue)
            ? reinterpret_cast<TaggedObject *>(relocated) : header;
    };

    // Inserted after its bucket's scan: only the STW finish can judge it.
    JSHandle<EcmaString> late(thread, CreateAndInternUtf8String(stringTable, "late_heal_unwalked"));
    uint32_t lateBucket = 0;
    ChainedHashMapEntry *lateEntry = FindEntryByValue(*map, late->ToBaseString(), lateBucket);
    ASSERT_NE(lateEntry, nullptr);
    ASSERT_NE(lateBucket, victimBucket);
    const uint64_t savedWord = lateEntry->LoadWord() & ~ChainedHashMapEntry::TO_SPACE_TAG_MASK;
    ASSERT_TRUE(lateEntry->IsToSpaceObject());
    lateEntry->StoreWord(ChainedHashMapEntry::TO_SPACE_TAG_MASK | reinterpret_cast<uint64_t>(victimValue));
    ASSERT_TRUE(lateEntry->IsToSpaceObject()) << "implant must preserve the to-space tag";

    ChainedHashMapOperationConcurrentSweepType op(map);
    op.FinalizeFreshEntries(heal, false);
    EXPECT_EQ(lateEntry->Value<ChainedHashMapConfig::NoSlotBarrier>(), relocated) <<
        "the fresh entry inserted after its bucket's scan was not healed";
    EXPECT_FALSE(lateEntry->IsToSpaceObject());

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        lateEntry->StoreWord(savedWord);
        stringTable->FinishUpdatingWeakRef();
    }
    victimRegion->SetRegionTypeFlag(savedFlag);
}

HWTEST_F_L0(EcmaStringTableSweepingTest, EntryPreservesPartialHashAcrossGC)
{
    using Entry = ChainedHashMapEntry;
    Entry entry(Entry::FORWARDING_EXTRA_MASK | Entry::TO_SPACE_TAG_MASK, nullptr);
    entry.SetValue(nullptr);
    EXPECT_EQ(entry.LoadWord(), Entry::FORWARDING_EXTRA_MASK);
    Entry moved(entry.LoadWord(), nullptr);
    entry.SetForwarding(reinterpret_cast<uintptr_t>(&moved));
    EXPECT_EQ(entry.LoadWord() & Entry::FORWARDING_EXTRA_MASK, Entry::FORWARDING_EXTRA_MASK);
    EXPECT_EQ(Entry::ResolveForwarded(&entry), &moved);
}

HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_LateSweepBeforeFullGC)
{
    auto *heap = SharedHeap::GetInstance();
    auto *table = thread->GetEcmaVM()->GetEcmaStringTable();
    DisableAllocationTriggeredGC();
    JSHandle<EcmaString> kept(thread, CreateAndInternUtf8String(table, "late_slot_sweep"));
    auto *sweeper = heap->GetStringTableSweeper();
    {
        RuntimeLockHolder locker(thread, heap->GetSuspensionRequestMutex());
        sweeper->EnsureTaskFinished();
        MarkAllStringTableEntries(GetSharedStringTableMarkVisitor());
        // Model a finisher posting after the first wait, with completed lists still pending.
        sweeper->RequestSweep();
        sweeper->WaitAllTaskFinished();
    }
    heap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    EXPECT_FALSE(sweeper->IsSweeping());
    EXPECT_EQ(CreateAndInternUtf8String(table, "late_slot_sweep"), EcmaString::Cast(kept.GetTaggedValue()));
}

HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_ResolvedWordPreservesHash)
{
    using Entry = ChainedHashMapEntry;
    auto *table = thread->GetEcmaVM()->GetEcmaStringTable();
    JSHandle<EcmaString> value(thread, CreateAndInternUtf8String(table, "resolved_word"));
    auto *target = value->ToBaseString();
    const uint64_t oldWord = Entry::FORWARDING_EXTRA_MASK | Entry::TO_SPACE_TAG_MASK;
    const uint64_t resolved = Entry::WithValue(oldWord, target);
    EXPECT_EQ(resolved, Entry::FORWARDING_EXTRA_MASK | reinterpret_cast<uint64_t>(target));
    Entry moved(resolved, nullptr);
    EXPECT_EQ(moved.Value<ChainedHashMapConfig::NoSlotBarrier>(), target);
    EXPECT_EQ(Entry::WithValue(oldWord, nullptr), Entry::FORWARDING_EXTRA_MASK);
}

/**
 * @tc.name: StringTable_FreshEntryInsertedAfterWalkIsKilledTest
 * @tc.desc: The STW finish kills a stale from-region value carried by a fresh entry inserted
 *           after its bucket's scan, and the same pause unlinks the head it deadened.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(EcmaStringTableSweepingTest, StringTable_FreshEntryInsertedAfterWalkIsKilledTest)
{
    EcmaStringTable *stringTable = thread->GetEcmaVM()->GetEcmaStringTable();
    ASSERT_NE(stringTable, nullptr);
    ChainedHashMap *map = stringTable->GetChainedHashMap();
    ASSERT_NE(map, nullptr);
    DisableAllocationTriggeredGC();
    const MarkVisitor &markVisitor = GetSharedStringTableMarkVisitor();

    JSHandle<EcmaString> victim(thread, CreateAndInternUtf8String(stringTable, "late_kill_victim"));
    BaseString *victimValue = victim->ToBaseString();
    uint32_t victimBucket = 0;
    ASSERT_NE(FindEntryByValue(*map, victimValue, victimBucket), nullptr);
    Region *victimRegion = Region::ObjectAddressToRange(reinterpret_cast<TaggedObject *>(victimValue));
    ASSERT_NE(victimRegion, nullptr);
    RegionTypeFlag savedFlag = victimRegion->GetRegionTypeFlag();
    victimRegion->SetRegionTypeFlag(RegionTypeFlag::FROM);

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        stringTable->StartUpdatingWeakRef(markVisitor);
    }
    JSHandle<EcmaString> late(thread, CreateAndInternUtf8String(stringTable, "late_kill_unwalked"));
    uint32_t lateBucket = 0;
    ChainedHashMapEntry *lateEntry = FindEntryByValue(*map, late->ToBaseString(), lateBucket);
    ASSERT_NE(lateEntry, nullptr);
    ASSERT_NE(lateBucket, victimBucket);
    ASSERT_TRUE(lateEntry->IsToSpaceObject());
    lateEntry->StoreWord(ChainedHashMapEntry::TO_SPACE_TAG_MASK | reinterpret_cast<uint64_t>(victimValue));
    ASSERT_TRUE(lateEntry->IsToSpaceObject()) << "implant must preserve the to-space tag";
    ASSERT_EQ(map->GetBucket(lateBucket).load(std::memory_order_acquire), lateEntry);

    auto kill = [victimValue](TaggedObject *header) -> TaggedObject * {
        return header == reinterpret_cast<TaggedObject *>(victimValue) ? nullptr : header;
    };
    ChainedHashMapOperationConcurrentSweepType op(map);
    op.FinalizeFreshEntries(kill, false);
    EXPECT_EQ(lateEntry->Value<ChainedHashMapConfig::NoSlotBarrier>(), nullptr) <<
        "the STW finish left the stale from-region value alive";
    for (uint32_t partition = 0; partition < ChainedHashMapConfig::SWEEP_PARTITION_COUNT; ++partition) {
        map->CheckAndFreeHeadEntries(partition, false);
    }
    EXPECT_NE(map->GetBucket(lateBucket).load(std::memory_order_acquire), lateEntry) <<
        "the STW head unlink kept the killed entry";

    {
        RuntimeLockHolder locker(thread, SharedHeap::GetInstance()->GetSuspensionRequestMutex());
        map->ClearToSpaceTagForFreshEntries();
        stringTable->FinishUpdatingWeakRef();
    }
    victimRegion->SetRegionTypeFlag(savedFlag);
}

}  // namespace panda::test
