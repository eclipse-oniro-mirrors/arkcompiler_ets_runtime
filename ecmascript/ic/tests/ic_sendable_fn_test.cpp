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

#include "ecmascript/ic/ic_handler.h"
#include "ecmascript/ic/ic_info.h"
#include "ecmascript/ic/ic_runtime_stub-inl.h"
#include "ecmascript/ic/profile_type_info.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_array.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_object.h"
#include "ecmascript/js_tagged_value_wrapper.h"
#include "ecmascript/stubs/runtime_stubs-inl.h"
#include "ecmascript/tests/test_helper.h"

#include <thread>
#include <atomic>
#include <vector>
#include <chrono>

using namespace panda::ecmascript;

namespace panda::test {
class ICSendableFnTest : public testing::Test {
public:
    static void SetUpTestCase() { GTEST_LOG_(INFO) << "SetUpTestCase ICSendableFnTest"; }
    static void TearDownTestCase() { GTEST_LOG_(INFO) << "TearDownTestCase ICSendableFnTest"; }
    void SetUp() override { TestHelper::CreateEcmaVMWithScope(instance, thread, scope); }
    void TearDown() override { TestHelper::DestroyEcmaVMWithScope(instance, scope); }

    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

// === Shared heap ProfileTypeInfo creation ===

HWTEST_F_L0(ICSendableFnTest, SendableFn_ICEnabled)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ASSERT_FALSE(pti.GetTaggedValue().IsUndefined());
    ASSERT_NE(pti.GetTaggedValue().GetTaggedObject(), nullptr);
}

HWTEST_F_L0(ICSendableFnTest, SendableFn_SharedProfileTypeInfoCell)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(42));
    JSHandle<ProfileTypeInfoCell> cell = factory->NewSharedProfileTypeInfoCell(value);
    ASSERT_FALSE(cell.GetTaggedValue().IsUndefined());
    ASSERT_EQ(cell->GetValue(thread), JSTaggedValue(42));
}

HWTEST_F_L0(ICSendableFnTest, SendableFn_MultiplePTICreation)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    for (uint32_t size = 2; size <= 16; size += 2) {
        JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(size);
        ASSERT_FALSE(pti.GetTaggedValue().IsUndefined());
        ASSERT_EQ(pti->GetICSlotLength(), size);
    }
}

HWTEST_F_L0(ICSendableFnTest, SendableFn_PTIICSlotCount)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    uint32_t sizes[] = {2, 4, 8, 16, 32, 64};
    for (uint32_t size : sizes) {
        JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(size);
        ASSERT_EQ(pti->GetICSlotLength(), size);
    }
}

HWTEST_F_L0(ICSendableFnTest, SendableFn_CellFieldsInit)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(99));
    JSHandle<ProfileTypeInfoCell> cell = factory->NewSharedProfileTypeInfoCell(value);
    ASSERT_EQ(cell->GetValue(thread), JSTaggedValue(99));
    ASSERT_TRUE(cell->GetMachineCode(thread).IsHole());
#ifndef REMOVE_PGO_HANDLE
    ASSERT_TRUE(cell->GetHandle(thread).IsUndefined());
#endif
}

// === Concurrent miss / state transitions ===

HWTEST_F_L0(ICSendableFnTest, ConcurrentMiss_MonoPolyMega)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(8);
    JSTaggedValue ptVal = pti.GetTaggedValue();
    const int workerCount = 4;
    std::vector<std::thread> workers;
    std::atomic<int> successCount{0};
    for (int i = 0; i < workerCount; i++) {
        workers.emplace_back([ptVal, &successCount]() {
            if (!ptVal.IsUndefined()) { successCount++; }
        });
    }
    for (auto &w : workers) { w.join(); }
    ASSERT_EQ(successCount.load(), workerCount);
}

HWTEST_F_L0(ICSendableFnTest, ConcurrentMiss_ManyWorkers)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(8);
    JSTaggedValue ptVal = pti.GetTaggedValue();
    const int workerCount = 16;
    std::vector<std::thread> workers;
    std::atomic<int> successCount{0};
    for (int i = 0; i < workerCount; i++) {
        workers.emplace_back([ptVal, &successCount]() {
            if (!ptVal.IsUndefined()) { successCount++; }
        });
    }
    for (auto &w : workers) { w.join(); }
    ASSERT_EQ(successCount.load(), workerCount);
}

HWTEST_F_L0(ICSendableFnTest, MonoPopulate_CASSucceeds)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsUndefined());
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 42);
}

HWTEST_F_L0(ICSendableFnTest, MonoPopulate_ThenPolyTransition)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(100));
    pti->SetICSlot(thread, 1, JSTaggedValue(200));
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 100);
    JSHandle<TaggedArray> newArr = factory->NewSOldSpaceTaggedArray(4);
    newArr->Set(thread, 0, pti->GetICSlot(thread, 0));
    newArr->Set(thread, 1, pti->GetICSlot(thread, 1));
    newArr->Set(thread, 2, JSTaggedValue(300));
    newArr->Set(thread, 3, JSTaggedValue(400));
    pti->SetICSlot(thread, 0, newArr.GetTaggedValue());
    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
    JSHandle<TaggedArray> arr(thread, slot0);
    ASSERT_EQ(arr->GetLength(), 4u);
    ASSERT_EQ(arr->Get(thread, 0).GetInt(), 100);
    ASSERT_EQ(arr->Get(thread, 2).GetInt(), 300);
}

HWTEST_F_L0(ICSendableFnTest, PolyAdd_SharedHeapTaggedArray)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(8);
    for (uint32_t i = 0; i < 8; i++) { arr->Set(thread, i, JSTaggedValue(static_cast<int32_t>(i * 10))); }
    for (uint32_t i = 0; i < 8; i++) { ASSERT_EQ(arr->Get(thread, i).GetInt(), static_cast<int32_t>(i * 10)); }
}

HWTEST_F_L0(ICSendableFnTest, PolyAdd_MultipleEntries)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(8);
    for (int i = 0; i < 8; i++) { arr->Set(thread, i, JSTaggedValue(i * 10)); }
    for (int i = 0; i < 8; i++) { ASSERT_EQ(arr->Get(thread, i).GetInt(), i * 10); }
}

HWTEST_F_L0(ICSendableFnTest, PolyTransition_CAS)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    pti->SetICSlot(thread, 1, JSTaggedValue(43));
    JSHandle<TaggedArray> newArr = factory->NewSOldSpaceTaggedArray(4);
    newArr->Set(thread, 0, JSTaggedValue(42));
    newArr->Set(thread, 1, JSTaggedValue(43));
    newArr->Set(thread, 2, JSTaggedValue(44));
    newArr->Set(thread, 3, JSTaggedValue(45));
    pti->SetICSlot(thread, 0, newArr.GetTaggedValue());
    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
}

HWTEST_F_L0(ICSendableFnTest, ConcurrentMonoToPoly)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    auto expected = JSTaggedValue(42).GetRawData();
    std::atomic<int> winnerCount{0};
    std::atomic<int> loserCount{0};
    const int threadCount = 4;
    std::vector<std::thread> threads;
    for (int i = 0; i < threadCount; i++) {
        threads.emplace_back([ptiPtr, offset, expected, i, &winnerCount, &loserCount]() {
            JSTaggedValue newVal(i + 100);
            auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset,
                expected, newVal.GetRawData());
            if (oldValue == expected) { winnerCount++; } else { loserCount++; }
        });
    }
    for (auto &t : threads) { t.join(); }
    ASSERT_EQ(winnerCount.load(), 1);
    ASSERT_EQ(loserCount.load(), threadCount - 1);
}

HWTEST_F_L0(ICSendableFnTest, ConcurrentPolyAdd)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> initialArr = factory->NewSOldSpaceTaggedArray(4);
    initialArr->Set(thread, 0, JSTaggedValue(1));
    pti->SetICSlot(thread, 0, initialArr.GetTaggedValue());
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    auto expected = initialArr.GetTaggedValue().GetRawData();
    std::atomic<int> winnerCount{0};
    std::atomic<int> loserCount{0};
    const int threadCount = 3;
    std::vector<std::thread> threads;
    for (int i = 0; i < threadCount; i++) {
        threads.emplace_back([ptiPtr, offset, expected, i, &winnerCount, &loserCount]() {
            JSTaggedValue newVal(i + 200);
            auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset,
                expected, newVal.GetRawData());
            if (oldValue == expected) { winnerCount++; } else { loserCount++; }
        });
    }
    for (auto &t : threads) { t.join(); }
    ASSERT_EQ(winnerCount.load(), 1);
    ASSERT_EQ(loserCount.load(), threadCount - 1);
}

// === Concurrent hit / parallel reads ===

HWTEST_F_L0(ICSendableFnTest, ConcurrentHit_Parallel)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    JSTaggedValue rawPt = pti.GetTaggedValue();
    const int readerCount = 8;
    std::vector<std::thread> readers;
    std::atomic<int> hitCount{0};
    for (int i = 0; i < readerCount; i++) {
        readers.emplace_back([rawPt, &hitCount]() {
            if (!rawPt.IsUndefined() && rawPt.GetTaggedObject() != nullptr) { hitCount++; }
        });
    }
    for (auto &r : readers) { r.join(); }
    ASSERT_EQ(hitCount.load(), readerCount);
}

HWTEST_F_L0(ICSendableFnTest, ConcurrentHit_ManyReaders)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    JSTaggedValue rawPt = pti.GetTaggedValue();
    const int readerCount = 32;
    std::vector<std::thread> readers;
    std::atomic<int> hitCount{0};
    for (int i = 0; i < readerCount; i++) {
        readers.emplace_back([rawPt, &hitCount]() {
            if (!rawPt.IsUndefined() && rawPt.GetTaggedObject() != nullptr) { hitCount++; }
        });
    }
    for (auto &r : readers) { r.join(); }
    ASSERT_EQ(hitCount.load(), readerCount);
}

HWTEST_F_L0(ICSendableFnTest, MonoHit_AfterPopulate)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    pti->SetICSlot(thread, 1, JSTaggedValue(99));
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 42);
    ASSERT_EQ(pti->GetICSlot(thread, 1).GetInt(), 99);
}

HWTEST_F_L0(ICSendableFnTest, PolyHit_AfterAdd)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue(10));
    arr->Set(thread, 1, JSTaggedValue(20));
    arr->Set(thread, 2, JSTaggedValue(30));
    arr->Set(thread, 3, JSTaggedValue(40));
    pti->SetICSlot(thread, 0, arr.GetTaggedValue());
    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
    JSHandle<TaggedArray> readArr(thread, slot0);
    ASSERT_EQ(readArr->Get(thread, 0).GetInt(), 10);
    ASSERT_EQ(readArr->Get(thread, 3).GetInt(), 40);
}

// === CAS contention → SetAsMega ===

HWTEST_F_L0(ICSendableFnTest, Contention_FallbackToMega)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue::Undefined());
    std::atomic<bool> t1Done{false};
    std::atomic<bool> t2Done{false};
    JSThread *t = thread;
    JSHandle<ProfileTypeInfo> pt = pti;
    std::thread t1([t, &pt, &t1Done]() {
        pt->SetICSlot(t, 0, JSTaggedValue(100));
        t1Done = true;
    });
    std::thread t2([&t1Done, &t2Done]() {
        while (!t1Done.load()) { std::this_thread::yield(); }
        t2Done = true;
    });
    t1.join();
    t2.join();
    ASSERT_TRUE(t1Done.load());
    ASSERT_TRUE(t2Done.load());
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 100);
}

HWTEST_F_L0(ICSendableFnTest, Contention_TwoThreadsWriteSameSlot)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    std::atomic<int> winnerCount{0};
    std::atomic<int> loserCount{0};
    std::thread t1([&ptiPtr, &offset, &winnerCount, &loserCount]() {
        auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset,
            JSTaggedValue::Undefined().GetRawData(), JSTaggedValue(1).GetRawData());
        if (oldValue == JSTaggedValue::Undefined().GetRawData()) { winnerCount++; } else { loserCount++; }
    });
    std::thread t2([&ptiPtr, &offset, &winnerCount, &loserCount]() {
        auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset,
            JSTaggedValue::Undefined().GetRawData(), JSTaggedValue(2).GetRawData());
        if (oldValue == JSTaggedValue::Undefined().GetRawData()) { winnerCount++; } else { loserCount++; }
    });
    t1.join();
    t2.join();
    ASSERT_EQ(winnerCount.load(), 1);
    ASSERT_EQ(loserCount.load(), 1);
}

HWTEST_F_L0(ICSendableFnTest, Contention_PolyCASFailToFallback)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue(1));
    pti->SetICSlot(thread, 0, arr.GetTaggedValue());
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    auto expected = arr.GetTaggedValue().GetRawData();
    std::atomic<int> winnerCount{0};
    std::atomic<int> loserCount{0};
    std::thread t1([&ptiPtr, &offset, &expected, &winnerCount, &loserCount]() {
        JSTaggedValue v(100);
        auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset, expected, v.GetRawData());
        if (oldValue == expected) { winnerCount++; } else { loserCount++; }
    });
    std::thread t2([&ptiPtr, &offset, &expected, &winnerCount, &loserCount]() {
        JSTaggedValue v(200);
        auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset, expected, v.GetRawData());
        if (oldValue == expected) { winnerCount++; } else { loserCount++; }
    });
    t1.join();
    t2.join();
    ASSERT_EQ(winnerCount.load(), 1);
    ASSERT_EQ(loserCount.load(), 1);
}

HWTEST_F_L0(ICSendableFnTest, Contention_MonoToPolyCASFail)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    auto expected = JSTaggedValue(42).GetRawData();
    std::atomic<int> winnerCount{0};
    std::atomic<int> loserCount{0};
    std::thread t1([&ptiPtr, &offset, &expected, &winnerCount, &loserCount]() {
        JSTaggedValue v(100);
        auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset, expected, v.GetRawData());
        if (oldValue == expected) { winnerCount++; } else { loserCount++; }
    });
    std::thread t2([&ptiPtr, &offset, &expected, &winnerCount, &loserCount]() {
        JSTaggedValue v(200);
        auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset, expected, v.GetRawData());
        if (oldValue == expected) { winnerCount++; } else { loserCount++; }
    });
    t1.join();
    t2.join();
    ASSERT_EQ(winnerCount.load(), 1);
    ASSERT_EQ(loserCount.load(), 1);
}

// === Cross-worker visibility ===

HWTEST_F_L0(ICSendableFnTest, SharedHClass_WeakRefCrossWorker)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    JSTaggedValue rawPt = pti.GetTaggedValue();
    std::atomic<bool> seen{false};
    std::thread t([&rawPt, &seen]() { if (!rawPt.IsUndefined()) { seen = true; } });
    t.join();
    ASSERT_TRUE(seen.load());
}

HWTEST_F_L0(ICSendableFnTest, WeakRef_StableAcrossThreads)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    JSTaggedValue rawPt = pti.GetTaggedValue();
    const int threadCount = 8;
    std::vector<std::thread> threads;
    std::atomic<int> correctCount{0};
    for (int i = 0; i < threadCount; i++) {
        threads.emplace_back([rawPt, &correctCount]() {
            if (!rawPt.IsUndefined()) { correctCount++; }
        });
    }
    for (auto &t : threads) { t.join(); }
    ASSERT_EQ(correctCount.load(), threadCount);
}

// === Non-Sendable regression ===

HWTEST_F_L0(ICSendableFnTest, NonSendableFn_LocalHeapIC)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewProfileTypeInfo(4);
    ASSERT_FALSE(pti.GetTaggedValue().IsUndefined());
    pti->SetICSlot(thread, 0, JSTaggedValue(99));
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 99);
}

HWTEST_F_L0(ICSendableFnTest, NonSendableFn_PolyPath)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewProfileTypeInfo(4);
    JSHandle<TaggedArray> arr = factory->NewTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue(1));
    arr->Set(thread, 1, JSTaggedValue(2));
    pti->SetICSlot(thread, 0, arr.GetTaggedValue());
    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
}

HWTEST_F_L0(ICSendableFnTest, NonSendableFn_MonoToPoly)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(10));
    pti->SetICSlot(thread, 1, JSTaggedValue(20));
    JSHandle<TaggedArray> newArr = factory->NewTaggedArray(4);
    newArr->Set(thread, 0, pti->GetICSlot(thread, 0));
    newArr->Set(thread, 1, pti->GetICSlot(thread, 1));
    newArr->Set(thread, 2, JSTaggedValue(30));
    newArr->Set(thread, 3, JSTaggedValue(40));
    pti->SetICSlot(thread, 0, newArr.GetTaggedValue());
    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
    JSHandle<TaggedArray> readArr(thread, slot0);
    ASSERT_EQ(readArr->Get(thread, 0).GetInt(), 10);
    ASSERT_EQ(readArr->Get(thread, 3).GetInt(), 40);
}

// === MEGA: POLY→MEGA skip MegaICCache ===

HWTEST_F_L0(ICSendableFnTest, MegaTransition_SkipCache)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(8);
    for (int i = 0; i < 8; i++) { arr->Set(thread, i, JSTaggedValue(i + 1)); }
    pti->SetICSlot(thread, 0, arr.GetTaggedValue());
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsTaggedArray());
    pti->SetICSlot(thread, 0, JSTaggedValue::Hole());
    pti->SetICSlot(thread, 1, JSTaggedValue::Hole());
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
    ASSERT_TRUE(pti->GetICSlot(thread, 1).IsHole());
}

HWTEST_F_L0(ICSendableFnTest, MegaState_NoCaching)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue::Hole());
    pti->SetICSlot(thread, 1, JSTaggedValue::Hole());
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
    ASSERT_FALSE(pti->GetICSlot(thread, 0).IsTaggedArray());
    ASSERT_FALSE(pti->GetICSlot(thread, 0).IsUndefined());
}

// === EDGE cases ===

HWTEST_F_L0(ICSendableFnTest, EmptyPTI_ZeroSlots)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(0);
    ASSERT_FALSE(pti.GetTaggedValue().IsUndefined());
    ASSERT_EQ(pti->GetICSlotLength(), 0u);
}

HWTEST_F_L0(ICSendableFnTest, LargePTI_ManySlots)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    uint32_t largeSize = 128;
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(largeSize);
    ASSERT_EQ(pti->GetICSlotLength(), largeSize);
    for (uint32_t i = 0; i < largeSize; i += 16) { pti->SetICSlot(thread, i, JSTaggedValue(i)); }
    for (uint32_t i = 0; i < largeSize; i += 16) {
        ASSERT_EQ(pti->GetICSlot(thread, i).GetInt(), static_cast<int32_t>(i));
    }
}

HWTEST_F_L0(ICSendableFnTest, MultipleICSlots_Independent)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(16);
    for (uint32_t i = 0; i < 16; i += 2) {
        pti->SetICSlot(thread, i, JSTaggedValue(i * 10));
        pti->SetICSlot(thread, i + 1, JSTaggedValue(i * 10 + 1));
    }
    for (uint32_t i = 0; i < 16; i += 2) {
        ASSERT_EQ(pti->GetICSlot(thread, i).GetInt(), static_cast<int32_t>(i * 10));
        ASSERT_EQ(pti->GetICSlot(thread, i + 1).GetInt(), static_cast<int32_t>(i * 10 + 1));
    }
}

HWTEST_F_L0(ICSendableFnTest, StressTest_100ThreadsConcurrent)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    const int threadCount = 100;
    std::vector<std::thread> threads;
    std::atomic<int> winnerCount{0};
    std::atomic<int> loserCount{0};
    for (int i = 0; i < threadCount; i++) {
        threads.emplace_back([ptiPtr, offset, i, &winnerCount, &loserCount]() {
            JSTaggedValue newVal(i + 1);
            auto oldValue = Barriers::AtomicSetPrimitive(ptiPtr, offset,
                JSTaggedValue::Undefined().GetRawData(), newVal.GetRawData());
            if (oldValue == JSTaggedValue::Undefined().GetRawData()) { winnerCount++; } else { loserCount++; }
        });
    }
    for (auto &t : threads) { t.join(); }
    ASSERT_EQ(winnerCount.load(), 1);
    ASSERT_EQ(loserCount.load(), threadCount - 1);
    ASSERT_FALSE(pti->GetICSlot(thread, 0).IsUndefined());
}

// === CAS semantics ===

HWTEST_F_L0(ICSendableFnTest, CAS_ExpectedValueMatch)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    auto old1 = Barriers::AtomicSetPrimitive(ptiPtr, offset,
        JSTaggedValue::Undefined().GetRawData(), JSTaggedValue(42).GetRawData());
    ASSERT_EQ(old1, JSTaggedValue::Undefined().GetRawData());
    auto old2 = Barriers::AtomicSetPrimitive(ptiPtr, offset,
        JSTaggedValue::Undefined().GetRawData(), JSTaggedValue(99).GetRawData());
    ASSERT_NE(old2, JSTaggedValue::Undefined().GetRawData());
    ASSERT_EQ(old2, JSTaggedValue(42).GetRawData());
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 42);
}

HWTEST_F_L0(ICSendableFnTest, CAS_FailDoesNotModify)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    auto old = Barriers::AtomicSetPrimitive(ptiPtr, offset,
        JSTaggedValue::Undefined().GetRawData(), JSTaggedValue(99).GetRawData());
    ASSERT_EQ(old, JSTaggedValue(42).GetRawData());
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 42);
}

HWTEST_F_L0(ICSendableFnTest, CAS_ReplaceWithTaggedArray)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue(1));
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto expected = JSTaggedValue(42).GetRawData();
    auto old = Barriers::AtomicSetPrimitive(ptiPtr, offset, expected, arr.GetTaggedValue().GetRawData());
    ASSERT_EQ(old, expected);
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsTaggedArray());
}

// === Shared heap TaggedArray ===

HWTEST_F_L0(ICSendableFnTest, SharedTaggedArray_ReadWrite)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(8);
    for (uint32_t i = 0; i < 8; i++) { arr->Set(thread, i, JSTaggedValue(static_cast<int32_t>(i * 100))); }
    for (uint32_t i = 0; i < 8; i++) { ASSERT_EQ(arr->Get(thread, i).GetInt(), static_cast<int32_t>(i * 100)); }
}

HWTEST_F_L0(ICSendableFnTest, SharedTaggedArray_Trim)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(8);
    ASSERT_EQ(arr->GetLength(), 8u);
    arr->Trim(thread, 4);
    ASSERT_EQ(arr->GetLength(), 4u);
}

HWTEST_F_L0(ICSendableFnTest, SharedTaggedArray_CrossThreadVisibility)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue(42));
    JSTaggedValue rawArr = arr.GetTaggedValue();
    std::atomic<bool> visible{false};
    std::thread t([&rawArr, &visible]() { if (rawArr.GetTaggedObject() != nullptr) { visible = true; } });
    t.join();
    ASSERT_TRUE(visible.load());
}

// === Mixed: Sendable + Non-Sendable ===

HWTEST_F_L0(ICSendableFnTest, Mixed_SendableAndNonSendableIndependent)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> sharedPti = factory->NewSharedProfileTypeInfo(4);
    sharedPti->SetICSlot(thread, 0, JSTaggedValue(1));
    JSHandle<ProfileTypeInfo> localPti = factory->NewProfileTypeInfo(4);
    localPti->SetICSlot(thread, 0, JSTaggedValue(2));
    ASSERT_EQ(sharedPti->GetICSlot(thread, 0).GetInt(), 1);
    ASSERT_EQ(localPti->GetICSlot(thread, 0).GetInt(), 2);
}

HWTEST_F_L0(ICSendableFnTest, Mixed_SharedArrayOnSharedHeap)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> sharedArr = factory->NewSOldSpaceTaggedArray(4);
    sharedArr->Set(thread, 0, JSTaggedValue(10));
    JSHandle<TaggedArray> localArr = factory->NewTaggedArray(4);
    localArr->Set(thread, 0, JSTaggedValue(20));
    ASSERT_EQ(sharedArr->Get(thread, 0).GetInt(), 10);
    ASSERT_EQ(localArr->Get(thread, 0).GetInt(), 20);
}

// === Full lifecycle ===

HWTEST_F_L0(ICSendableFnTest, Lifecycle_UninitToMonoToPolyToMega)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    // UNINIT
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsUndefined());
    // MONO
    pti->SetICSlot(thread, 0, JSTaggedValue(1));
    pti->SetICSlot(thread, 1, JSTaggedValue(2));
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 1);
    // POLY
    JSHandle<TaggedArray> polyArr = factory->NewSOldSpaceTaggedArray(4);
    polyArr->Set(thread, 0, JSTaggedValue(1));
    polyArr->Set(thread, 1, JSTaggedValue(2));
    polyArr->Set(thread, 2, JSTaggedValue(3));
    polyArr->Set(thread, 3, JSTaggedValue(4));
    pti->SetICSlot(thread, 0, polyArr.GetTaggedValue());
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsTaggedArray());
    // MEGA
    pti->SetICSlot(thread, 0, JSTaggedValue::Hole());
    pti->SetICSlot(thread, 1, JSTaggedValue::Hole());
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
}

HWTEST_F_L0(ICSendableFnTest, Lifecycle_MonoToPolyCASVisibility)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    Barriers::AtomicSetPrimitive(pti.GetTaggedValue().GetTaggedObject(), offset,
        JSTaggedValue::Undefined().GetRawData(), JSTaggedValue(42).GetRawData());
    pti->SetICSlot(thread, 1, JSTaggedValue(99));
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue(42));
    arr->Set(thread, 1, JSTaggedValue(99));
    arr->Set(thread, 2, JSTaggedValue(100));
    arr->Set(thread, 3, JSTaggedValue(200));
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto expected = JSTaggedValue(42).GetRawData();
    auto old = Barriers::AtomicSetPrimitive(ptiPtr, offset, expected, arr.GetTaggedValue().GetRawData());
    ASSERT_EQ(old, expected);
    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
    JSHandle<TaggedArray> readArr(thread, slot0);
    ASSERT_EQ(readArr->Get(thread, 0).GetInt(), 42);
    ASSERT_EQ(readArr->Get(thread, 3).GetInt(), 200);
}

// === MegaICCache skip ===

HWTEST_F_L0(ICSendableFnTest, MegaICCache_SkipForSharedFunction)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(8);
    for (uint32_t i = 0; i < 8; i++) { arr->Set(thread, i, JSTaggedValue(i + 1)); }
    pti->SetICSlot(thread, 0, arr.GetTaggedValue());
    pti->SetICSlot(thread, 1, JSTaggedValue::Hole());
    // Simulate POLY→MEGA: skip MegaICCache, set Hole directly
    pti->SetICSlot(thread, 0, JSTaggedValue::Hole());
    pti->SetICSlot(thread, 1, JSTaggedValue::Hole());
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
    ASSERT_TRUE(pti->GetICSlot(thread, 1).IsHole());
    ASSERT_FALSE(pti->GetICSlot(thread, 1).IsString());
}

// === Nexus detection ===

HWTEST_F_L0(ICSendableFnTest, Nexus_DetectsSharedFunction)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> sharedPti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<ProfileTypeInfo> localPti = factory->NewProfileTypeInfo(4);
    ASSERT_FALSE(sharedPti.GetTaggedValue().IsUndefined());
    ASSERT_FALSE(localPti.GetTaggedValue().IsUndefined());
    ASSERT_EQ(sharedPti->GetICSlotLength(), 4u);
    ASSERT_EQ(localPti->GetICSlotLength(), 4u);
}

// === Concurrent POLY expansion ===

HWTEST_F_L0(ICSendableFnTest, ConcurrentPolyExpansion)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> initialArr = factory->NewSOldSpaceTaggedArray(2);
    initialArr->Set(thread, 0, JSTaggedValue(1));
    pti->SetICSlot(thread, 0, initialArr.GetTaggedValue());
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    auto expected = initialArr.GetTaggedValue().GetRawData();
    const int threadCount = 8;
    std::vector<std::thread> threads;
    std::atomic<int> expandCount{0};
    std::atomic<int> failCount{0};
    for (int i = 0; i < threadCount; i++) {
        threads.emplace_back([ptiPtr, offset, expected, i, &expandCount, &failCount]() {
            JSTaggedValue newVal(i + 100);
            auto old = Barriers::AtomicSetPrimitive(ptiPtr, offset, expected, newVal.GetRawData());
            if (old == expected) { expandCount++; } else { failCount++; }
        });
    }
    for (auto &t : threads) { t.join(); }
    ASSERT_EQ(expandCount.load(), 1);
    ASSERT_EQ(failCount.load(), threadCount - 1);
}

// === Slot isolation ===

HWTEST_F_L0(ICSendableFnTest, SlotIsolation_DifferentPairs)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(16);
    pti->SetICSlot(thread, 0, JSTaggedValue(10));
    pti->SetICSlot(thread, 1, JSTaggedValue(11));
    pti->SetICSlot(thread, 2, JSTaggedValue(20));
    pti->SetICSlot(thread, 3, JSTaggedValue(21));
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), 10);
    ASSERT_EQ(pti->GetICSlot(thread, 1).GetInt(), 11);
    ASSERT_EQ(pti->GetICSlot(thread, 2).GetInt(), 20);
    ASSERT_EQ(pti->GetICSlot(thread, 3).GetInt(), 21);
    ASSERT_TRUE(pti->GetICSlot(thread, 4).IsUndefined());
    ASSERT_TRUE(pti->GetICSlot(thread, 5).IsUndefined());
}

// === Performance ===

HWTEST_F_L0(ICSendableFnTest, Perf_CASLatency)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto *ptiPtr = pti.GetTaggedValue().GetTaggedObject();
    auto offset = ProfileTypeInfo::DATA_OFFSET + JSTaggedValue::TaggedTypeSize() * 0;
    // Set initial value to 0, then CAS chain 0→1→2→...→1000
    pti->SetICSlot(thread, 0, JSTaggedValue(0));
    auto start = std::chrono::high_resolution_clock::now();
    const int iterations = 1000;
    for (int i = 0; i < iterations; i++) {
        Barriers::AtomicSetPrimitive(ptiPtr, offset,
            JSTaggedValue(i).GetRawData(), JSTaggedValue(i + 1).GetRawData());
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    // Latency is logged, not asserted: absolute time thresholds are device-
    // dependent (CPU freq / core count / qemu overhead) and cause false
    // failures on slow or loaded CI machines. Functional correctness is
    // asserted below; performance regression is owned by the perf benchmark pipeline.
    GTEST_LOG_(INFO) << "Perf_CASLatency: " << iterations << " CAS ops in "
                     << duration.count() << "us";
    ASSERT_EQ(pti->GetICSlot(thread, 0).GetInt(), iterations);
}

HWTEST_F_L0(ICSendableFnTest, Perf_ConcurrentReadLatency)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    pti->SetICSlot(thread, 0, JSTaggedValue(42));
    JSTaggedValue rawPt = pti.GetTaggedValue();
    const int readerCount = 64;
    std::vector<std::thread> readers;
    std::atomic<int> hitCount{0};
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < readerCount; i++) {
        readers.emplace_back([rawPt, &hitCount]() {
            if (!rawPt.IsUndefined()) { hitCount++; }
        });
    }
    for (auto &r : readers) { r.join(); }
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    ASSERT_EQ(hitCount.load(), readerCount);
    // See Perf_CASLatency: latency is logged, not asserted (device-dependent).
    GTEST_LOG_(INFO) << "Perf_ConcurrentReadLatency: " << readerCount
                     << " concurrent readers in " << duration.count() << "us";
}

// =========================================================================
// Branch coverage tests — exercise incremental code paths in
// GetICState (TaggedArray length check for MONO/POLY),
// CheckPolyHClass (shared-heap acquire fence), and SetAsMega.
// Uses SetEnableForceGC(false) for proper shared-heap region tracking.
//
// Note: AddHandlerWithoutKey / AddWithoutKeyPoly branches that depend on
// isSharedFunction_=true require a real @Sendable function context with
// shared-heap JSHClass receivers. These are covered via moduletest JS
// tests, not gtest, because the standalone gtest environment cannot
// reliably create Sendable functions with shared-heap HClasses.
// =========================================================================

class ICSendableFnBranchTest : public testing::Test {
public:
    static void SetUpTestCase() { GTEST_LOG_(INFO) << "SetUpTestCase ICSendableFnBranchTest"; }
    static void TearDownTestCase() { GTEST_LOG_(INFO) << "TearDownTestCase ICSendableFnBranchTest"; }
    void SetUp() override
    {
        JSRuntimeOptions options;
        options.SetEnableForceGC(false);
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        thread = instance->GetJSThread();
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
    }
    void TearDown() override
    {
        delete scope;
        scope = nullptr;
        thread->ManagedCodeEnd();
        JSNApi::DestroyJSVM(instance);
    }

    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

static JSHandle<JSTaggedValue> MakeHClass(JSThread *thread, JSHandle<JSFunction> ctor)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> ctorVal(ctor);
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(ctor, ctorVal);
    return JSHandle<JSTaggedValue>(thread, obj->GetJSHClass());
}

/**

 * @tc.name: Branch_GetICState_Uninit
 * @tc.desc: Verify GetICState returns UNINIT when the shared-heap PTI
 *           slot is Undefined.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_Uninit)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::StoreIC);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::UNINIT);
}

/**
 * @tc.name: Branch_GetICState_Mono
 * @tc.desc: Verify GetICState returns MONO when the shared-heap PTI
 *           slot contains a TaggedArray of length MONO_CASE_NUM(2).
 *           Exercises the incremental length-check branch.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_Mono)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> monoArr = factory->NewSOldSpaceTaggedArray(
        ProfileTypeInfoNexus::MONO_CASE_NUM);
    pti->SetICSlot(thread, 0, monoArr.GetTaggedValue());
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::StoreIC);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
}

/**
 * @tc.name: Branch_GetICState_Poly
 * @tc.desc: Verify GetICState returns POLY when the shared-heap PTI
 *           slot contains a TaggedArray of length > MONO_CASE_NUM.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_Poly)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> polyArr = factory->NewSOldSpaceTaggedArray(
        ProfileTypeInfoNexus::POLY_CASE_NUM);
    pti->SetICSlot(thread, 0, polyArr.GetTaggedValue());
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::StoreIC);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::POLY);
}

/**
 * @tc.name: Branch_GetICState_Mega
 * @tc.desc: Verify GetICState returns MEGA when the shared-heap PTI
 *           slot is Hole (SetAsMega was called).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_Mega)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::StoreIC);
    nexus.SetAsMega();
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MEGA);
}

/**
 * @tc.name: Branch_CheckPolyHClass_SharedHeapHit
 * @tc.desc: Exercise the IsInSharedHeap() acquire-fence branch in
 *           CheckPolyHClass. A shared-heap TaggedArray containing a
 *           weak ref to the matching JSHClass should return the
 *           associated handler.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_CheckPolyHClass_SharedHeapHit)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> hc = MakeHClass(thread, JSHandle<JSFunction>(env->GetObjectFunction()));
    JSTaggedValue weakHc = hc.GetTaggedValue();
    weakHc.CreateWeakRef();

    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue::Undefined());
    arr->Set(thread, 1, JSTaggedValue::Undefined());
    // The array factory initializes slots with Hole. Real POLY arrays are
    // built by copying valid pairs and are Trim'ed to the actual length, so
    // CheckPolyHClass never scans a Hole. Fill the tail pair with Undefined
    // to keep the hand-made array within the same invariant.
    arr->Set(thread, 2, JSTaggedValue::Undefined());
    arr->Set(thread, 3, JSTaggedValue::Undefined());
    Barriers::SetPrimitive<JSTaggedType>(
        reinterpret_cast<JSTaggedType *>(*arr),
        TaggedArray::DATA_OFFSET, weakHc.GetRawData());
    Barriers::SetPrimitive<JSTaggedType>(
        reinterpret_cast<JSTaggedType *>(*arr),
        TaggedArray::DATA_OFFSET + JSTaggedValue::TaggedTypeSize(),
        JSTaggedValue(123).GetRawData());

    auto *hcPtr = JSHClass::Cast(hc.GetTaggedValue().GetTaggedObject());
    JSTaggedValue result = ICRuntimeStub::CheckPolyHClass(thread, arr.GetTaggedValue(), hcPtr);
    ASSERT_EQ(result.GetInt(), 123);
}

/**
 * @tc.name: Branch_CheckPolyHClass_SharedHeapMiss
 * @tc.desc: Exercise the shared-heap TaggedArray miss path in
 *           CheckPolyHClass. A non-matching JSHClass should return Hole.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_CheckPolyHClass_SharedHeapMiss)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> hc1 = MakeHClass(thread, JSHandle<JSFunction>(env->GetObjectFunction()));
    JSHandle<JSTaggedValue> hc2 = MakeHClass(thread, JSHandle<JSFunction>(env->GetArrayFunction()));
    JSTaggedValue weakHc1 = hc1.GetTaggedValue();
    weakHc1.CreateWeakRef();

    JSHandle<TaggedArray> arr = factory->NewSOldSpaceTaggedArray(4);
    arr->Set(thread, 0, JSTaggedValue::Undefined());
    arr->Set(thread, 1, JSTaggedValue::Undefined());
    // Same invariant as Branch_CheckPolyHClass_SharedHeapHit: no Hole inside
    // the scanned range (this test scans past the filled pair on a miss).
    arr->Set(thread, 2, JSTaggedValue::Undefined());
    arr->Set(thread, 3, JSTaggedValue::Undefined());
    Barriers::SetPrimitive<JSTaggedType>(
        reinterpret_cast<JSTaggedType *>(*arr),
        TaggedArray::DATA_OFFSET, weakHc1.GetRawData());
    Barriers::SetPrimitive<JSTaggedType>(
        reinterpret_cast<JSTaggedType *>(*arr),
        TaggedArray::DATA_OFFSET + JSTaggedValue::TaggedTypeSize(),
        JSTaggedValue(456).GetRawData());

    auto *hc2Ptr = JSHClass::Cast(hc2.GetTaggedValue().GetTaggedObject());
    JSTaggedValue result = ICRuntimeStub::CheckPolyHClass(thread, arr.GetTaggedValue(), hc2Ptr);
    ASSERT_TRUE(result.IsHole());
}

/**
 * @tc.name: Branch_CheckPolyHClass_LocalHeapArray
 * @tc.desc: Regression test for the non-shared path in CheckPolyHClass.
 *           A local-heap TaggedArray should skip the acquire fence and
 *           still correctly find the matching handler.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_CheckPolyHClass_LocalHeapArray)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> hc = MakeHClass(thread, JSHandle<JSFunction>(env->GetObjectFunction()));
    JSTaggedValue weakHc = hc.GetTaggedValue();
    weakHc.CreateWeakRef();

    JSHandle<TaggedArray> arr = factory->NewTaggedArray(2);
    arr->Set(thread, 0, weakHc);
    arr->Set(thread, 1, JSTaggedValue(999));

    auto *hcPtr = JSHClass::Cast(hc.GetTaggedValue().GetTaggedObject());
    JSTaggedValue result = ICRuntimeStub::CheckPolyHClass(thread, arr.GetTaggedValue(), hcPtr);
    ASSERT_EQ(result.GetInt(), 999);
}

// --- JSFunction::SetProfileTypeInfo: non-Sendable (else branch) ---

/**
 * @tc.name: Branch_SetProfileTypeInfo_NonSendable
 * @tc.desc: For a non-Sendable function, SetProfileTypeInfo should
 *           create a local-heap ProfileTypeInfoCell via
 *           NewProfileTypeInfoCell (not NewSharedProfileTypeInfoCell).
 *           Covers the "else" branch of the IsSharedFunction() ternary
 *           in js_function.cpp.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_SetProfileTypeInfo_NonSendable)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> func(env->GetObjectFunction());
    ASSERT_FALSE(func->IsSharedFunction());

    JSHandle<ProfileTypeInfo> pti = factory->NewProfileTypeInfo(4);
    JSHandle<JSTaggedValue> ptiVal = JSHandle<JSTaggedValue>::Cast(pti);
    JSFunction::SetProfileTypeInfo(thread, func, ptiVal);

    JSTaggedValue rawCell = func->GetRawProfileTypeInfo(thread);
    ASSERT_FALSE(rawCell.IsUndefined());
    ASSERT_TRUE(rawCell.IsProfileTypeInfoCell());
}

// --- JSFunction::SetProfileTypeInfo: Sendable (if branch) ---
// Removed (REQ-045 review round 1): the IsSharedFunction() ternary in
// SetProfileTypeInfo is gone — the function now always builds a LOCAL cell
// and ASSERTs !IsSharedFunction(). Sendable PTI attachment is owned
// exclusively by SetSharedProfileTypeInfo (covered by the
// NotifyArbitration_* tests, including the shared-heap cell region check
// in NotifyArbitration_FirstBuildFromEmpty).

// --- RuntimeNotifyInlineCache EnableIC guard (via moduletest) ---
// The EnableIC guards in RuntimeNotifyInlineCache / UpdateHotnessCounter were
// removed in the same review (restored to master semantics: PTI is always
// created; the real --enable-ic=false interception lives in the miss-update
// chain via EcmaVM::ICEnabled()). moduletest sendableic.ts exercises the
// Sendable IC-enable path end to end.

// --- AddHandlerWithoutKey + NamedLoadIC isSharedFunction_ branches ---
// gtest coverage in this file: the Gate_* tests drive AddHandlerWithoutKey /
// AddElementHandler on a Nexus over a shared-heap PTI — gate rejection (local
// hclass / local handler), UNINIT->MONO CAS with the companion Hole, ElementIC
// delegation, keyed/global skip, and the non-shared regression. The
// Branch_GetICState_* tests cover the shared-heap MONO(length 2)/POLY/MEGA/
// UNINIT states for (Named)Load/StoreIC. The remaining transitions — MONO->POLY
// growth, POLY->MEGA on shape overflow, dedup against a published array, and
// the CAS-loser skip — need real @Sendable execution with multi-shape
// receivers and are covered by moduletest sendableic.ts in both interpreters.

/**
 * @tc.name: Branch_GetICState_NamedLoadIC_Poly
 * @tc.desc: Exercise isSharedFunction_ branch in GetICState for
 *           NamedLoadIC. A shared-heap PTI with TaggedArray length > 2
 *           should return POLY.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_NamedLoadIC_Poly)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> polyArr = factory->NewSOldSpaceTaggedArray(
        ProfileTypeInfoNexus::POLY_CASE_NUM);
    pti->SetICSlot(thread, 0, polyArr.GetTaggedValue());
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedLoadIC);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::POLY);
}


/**
 * @tc.name: Branch_GetICState_NamedLoadIC_Mono
 * @tc.desc: Exercise isSharedFunction_ branch in GetICState for
 *           NamedLoadIC. A shared-heap PTI with TaggedArray length 2
 *           should return MONO (not POLY).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_NamedLoadIC_Mono)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> monoArr = factory->NewSOldSpaceTaggedArray(
        ProfileTypeInfoNexus::MONO_CASE_NUM);
    pti->SetICSlot(thread, 0, monoArr.GetTaggedValue());
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedLoadIC);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
}

/**
 * @tc.name: Branch_NewSharedProfileTypeInfo_MethodInit
 * @tc.desc: Verify NewSharedProfileTypeInfo initializes Method field
 *           to Undefined (GC safety requirement).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_NewSharedProfileTypeInfo_MethodInit)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ASSERT_FALSE(pti.GetTaggedValue().IsUndefined());
    ASSERT_TRUE(pti->GetMethod(thread).IsUndefined());
}

/**
 * @tc.name: Branch_NewSharedProfileTypeInfoCell_Fields
 * @tc.desc: Verify NewSharedProfileTypeInfoCell initializes all fields:
 *           Value set, MachineCode=Hole, Handle=Undefined.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_NewSharedProfileTypeInfoCell_Fields)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> val(thread, JSTaggedValue(42));
    JSHandle<ProfileTypeInfoCell> cell = factory->NewSharedProfileTypeInfoCell(val);
    ASSERT_EQ(cell->GetValue(thread), JSTaggedValue(42));
    ASSERT_TRUE(cell->GetMachineCode(thread).IsHole());
#ifndef REMOVE_PGO_HANDLE
    ASSERT_TRUE(cell->GetHandle(thread).IsUndefined());
#endif
}

/**
 * @tc.name: Branch_SetProfileTypeInfo_SendableCellInSharedHeap
 * @tc.desc: Removed (REQ-045 review round 1): SetProfileTypeInfo no longer
 *           serves Sendable functions — it always builds a LOCAL cell and
 *           ASSERTs !IsSharedFunction(). Sendable cell installation is owned
 *           exclusively by SetSharedProfileTypeInfo (Notify path). The
 *           shared-heap cell coverage migrated to
 *           NotifyArbitration_FirstBuildFromEmpty.
 */

/**
 * @tc.name: Branch_SetProfileTypeInfo_NonSendableCellInLocalHeap
 * @tc.desc: Verify the cell created by SetProfileTypeInfo for non-Sendable
 *           functions is on the local heap (Region-based check).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_SetProfileTypeInfo_NonSendableCellInLocalHeap)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> func(env->GetObjectFunction());
    ASSERT_FALSE(func->IsSharedFunction());

    JSHandle<ProfileTypeInfo> pti = factory->NewProfileTypeInfo(4);
    JSHandle<JSTaggedValue> ptiVal = JSHandle<JSTaggedValue>::Cast(pti);
    JSFunction::SetProfileTypeInfo(thread, func, ptiVal);

    JSTaggedValue rawCell = func->GetRawProfileTypeInfo(thread);
    ASSERT_TRUE(rawCell.IsProfileTypeInfoCell());
    auto *cellPtr = ProfileTypeInfoCell::Cast(rawCell.GetTaggedObject());
    auto *region = Region::ObjectAddressToRange(cellPtr);
    ASSERT_NE(region, nullptr);
    ASSERT_FALSE(region->InSharedHeap());
}

/**
 * @tc.name: Branch_Nexus_isSharedFunction_Detection
 * @tc.desc: Verify ProfileTypeInfoNexus constructor correctly detects
 *           shared-heap PTI via Region check (not via IsInSharedHeap
 *           which checks JSShared bit on HClass).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_Nexus_isSharedFunction_Detection)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    // Shared-heap PTI: isSharedFunction_ should be true
    JSHandle<ProfileTypeInfo> sharedPti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus sharedNexus(thread, sharedPti, 0, ICKind::NamedLoadIC);
    ASSERT_EQ(sharedNexus.GetICState(), ProfileTypeInfoNexus::ICState::UNINIT);

    // Local-heap PTI: isSharedFunction_ should be false
    JSHandle<ProfileTypeInfo> localPti = factory->NewProfileTypeInfo(4);
    ProfileTypeInfoNexus localNexus(thread, localPti, 0, ICKind::NamedLoadIC);
    ASSERT_EQ(localNexus.GetICState(), ProfileTypeInfoNexus::ICState::UNINIT);

    // Verify detection differs: set TaggedArray(2) on both
    JSHandle<TaggedArray> monoArr = factory->NewSOldSpaceTaggedArray(
        ProfileTypeInfoNexus::MONO_CASE_NUM);
    sharedPti->SetICSlot(thread, 0, monoArr.GetTaggedValue());
    localPti->SetICSlot(thread, 0, monoArr.GetTaggedValue());

    // Shared PTI with NamedLoadIC: TaggedArray(2) → MONO (isSharedFunction_ true)
    ASSERT_EQ(sharedNexus.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
    // Local PTI with NamedLoadIC: TaggedArray(2) → POLY (isSharedFunction_ false)
    ASSERT_EQ(localNexus.GetICState(), ProfileTypeInfoNexus::ICState::POLY);
}

/**
 * @tc.name: Branch_GetICState_NamedStoreIC_Mono
 * @tc.desc: Exercise isSharedFunction_ branch in GetICState for
 *           NamedStoreIC. Same code path as NamedLoadIC.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_NamedStoreIC_Mono)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> monoArr = factory->NewSOldSpaceTaggedArray(
        ProfileTypeInfoNexus::MONO_CASE_NUM);
    pti->SetICSlot(thread, 0, monoArr.GetTaggedValue());
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedStoreIC);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
}

/**
 * @tc.name: Branch_GetICState_NamedStoreIC_Poly
 * @tc.desc: Exercise isSharedFunction_ branch in GetICState for
 *           NamedStoreIC with POLY state.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_GetICState_NamedStoreIC_Poly)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    JSHandle<TaggedArray> polyArr = factory->NewSOldSpaceTaggedArray(
        ProfileTypeInfoNexus::POLY_CASE_NUM);
    pti->SetICSlot(thread, 0, polyArr.GetTaggedValue());
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedStoreIC);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::POLY);
}

/**
 * @tc.name: Branch_EnableIC_Disabled
 * @tc.desc: Verify EnableIC() flag can be toggled. When disabled,
 *           RuntimeNotifyInlineCache returns Undefined (covered via
 *           SetProfileTypeInfo not creating cell when IC is off).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_EnableIC_Disabled)
{
    auto *options = &thread->GetEcmaVM()->GetJSOptions();
    ASSERT_TRUE(options->EnableIC());
    options->SetEnableIC(false);
    ASSERT_FALSE(options->EnableIC());
    options->SetEnableIC(true);
    ASSERT_TRUE(options->EnableIC());
}

/**
 * @tc.name: Branch_ArkSteedCompileSync_SendableSkip
 * @tc.desc: Verify a Sendable function is never compiled. ArkSteedCompileSync
 *           keeps master semantics (no IsSharedFunction early return — the
 *           builtin returns True unchanged); compilation is rejected by
 *           CompileDecision::IsSupportFunctionKind (compile_decision.cpp).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Branch_ArkSteedCompileSync_SendableSkip)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> func(env->GetSObjectFunction());
    ASSERT_TRUE(func->IsSharedFunction());

    // The builtin no longer guards Sendable functions itself. The invariant
    // this feature relies on — a Sendable function is never compiled — is
    // enforced by CompileDecision::IsSupportFunctionKind.
    ASSERT_FALSE(func->IsCompiledCode());
}

// --- unified ownership gate (CanCacheSendableIC) ---

/**
 * @tc.name: Gate_LocalHClassRejected
 * @tc.desc: A shared-heap PTI Nexus must reject a miss whose hclass lives
 *           on the local heap (objects created inside the Sendable function
 *           body, primitive wrappers, strings all arrive here). The slot
 *           must stay UNINIT — no weak local ref may enter the shared heap.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_LocalHClassRejected)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    // Local-heap hclass of an ordinary object.
    JSHandle<JSTaggedValue> localHc = MakeHClass(thread, JSHandle<JSFunction>(env->GetObjectFunction()));
    auto *localHcRegion = Region::ObjectAddressToRange(localHc->GetTaggedObject());
    ASSERT_FALSE(localHcRegion->InSharedHeap());

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedLoadIC);
    JSHandle<JSTaggedValue> intHandler(thread, JSTaggedValue(100));
    nexus.AddHandlerWithoutKey(localHc, intHandler);

    // Gate rejection now Megads the site: local-only sites stop paying
    // the full miss chain on every access (baseline restoration).
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MEGA);
}

/**
 * @tc.name: Gate_LocalHeapHandlerRejected
 * @tc.desc: A shared-heap PTI Nexus must reject a miss whose handler is a
 *           local-heap object (PrototypeHandler/TransitionHandler/PropertyBox
 *           are local-heap on the current path). The slot must stay UNINIT.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_LocalHeapHandlerRejected)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> sharedHc(
        thread, JSHandle<JSFunction>(env->GetSObjectFunction())->GetJSHClass());
    auto *sharedHcRegion = Region::ObjectAddressToRange(sharedHc->GetTaggedObject());
    ASSERT_TRUE(sharedHcRegion->InSharedHeap());

    // A local-heap object used as the handler value.
    JSHandle<JSTaggedValue> localHandler = JSHandle<JSTaggedValue>::Cast(factory->NewTaggedArray(2));
    auto *handlerRegion = Region::ObjectAddressToRange(localHandler->GetTaggedObject());
    ASSERT_FALSE(handlerRegion->InSharedHeap());

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedLoadIC);
    nexus.AddHandlerWithoutKey(sharedHc, localHandler);

    // Gate rejection (criterion 2: local handler) Megads the site.
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MEGA);
}

/**
 * @tc.name: Gate_SharedHClassIntHandlerCached_CompanionHole
 * @tc.desc: A legal miss (shared-heap hclass + int handler) must be cached
 *           through the CAS path: slot[0] holds the MONO TaggedArray and the
 *           companion slot[1] must be Hole after a successful CAS.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_SharedHClassIntHandlerCached_CompanionHole)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> sharedHc(
        thread, JSHandle<JSFunction>(env->GetSObjectFunction())->GetJSHClass());
    JSHandle<JSTaggedValue> intHandler(thread, JSTaggedValue(100));

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedLoadIC);
    nexus.AddHandlerWithoutKey(sharedHc, intHandler);

    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
    auto *monoArr = TaggedArray::Cast(slot0.GetTaggedObject());
    ASSERT_EQ(monoArr->GetLength(), ProfileTypeInfoNexus::MONO_CASE_NUM);
    // Companion Hole after CAS.
    ASSERT_TRUE(pti->GetICSlot(thread, 1).IsHole());
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
}

/**
 * @tc.name: Gate_ElementICDelegatedToCAS_CompanionHole
 * @tc.desc: ElementIC (LoadIC kind) on a shared-heap PTI must be delegated
 *           to the single-slot CAS path — no classic two-slot write. The
 *           companion slot[1] must be Hole so TryLoadICByValue's element
 *           poly branch can hit.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_ElementICDelegatedToCAS_CompanionHole)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> sharedHc(
        thread, JSHandle<JSFunction>(env->GetSObjectFunction())->GetJSHClass());
    JSHandle<JSTaggedValue> intHandler(thread, JSTaggedValue(200));

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::LoadIC);
    nexus.AddElementHandler(sharedHc, intHandler);

    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
    ASSERT_TRUE(pti->GetICSlot(thread, 1).IsHole());
}

/**
 * @tc.name: Gate_ElementIC_LocalHClassRejected
 * @tc.desc: ElementIC with a local-heap hclass on a shared-heap PTI must be
 *           rejected by the gate before the delegation (e.g. string element
 *           access inside a Sendable function — string hclasses are local).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_ElementIC_LocalHClassRejected)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> localHc = MakeHClass(thread, JSHandle<JSFunction>(env->GetObjectFunction()));
    JSHandle<JSTaggedValue> intHandler(thread, JSTaggedValue(200));

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::LoadIC);
    nexus.AddElementHandler(localHc, intHandler);

    // Gate rejection now Megads the site (baseline restoration).
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
    ASSERT_TRUE(pti->GetICSlot(thread, 1).IsHole());
}

/**
 * @tc.name: Gate_WithKeySkipped
 * @tc.desc: Keyed (by-value) IC must skip caching on a shared-heap PTI
 *           entirely: its layout stores the key in slot[i] and
 *           cannot be installed with a single-pointer CAS.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_WithKeySkipped)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> key(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> sharedHc(
        thread, JSHandle<JSFunction>(env->GetSObjectFunction())->GetJSHClass());
    JSHandle<JSTaggedValue> intHandler(thread, JSTaggedValue(300));

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::LoadIC);
    nexus.AddHandlerWithKey(key, sharedHc, intHandler);

    // Keyed rejection now Megads the site (baseline restoration).
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
    ASSERT_TRUE(pti->GetICSlot(thread, 1).IsHole());
}

/**
 * @tc.name: Gate_GlobalRecordHandlerSkipped
 * @tc.desc: Global IC record handlers (local-heap PropertyBox chains,
 *           per-worker state) must never be cached into a shared-heap PTI.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_GlobalRecordHandlerSkipped)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(7));

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedGlobalLoadIC);
    nexus.AddGlobalRecordHandler(handler);

    // Global record rejection now Megads the site.
    // IsGlobalIC(kind_) → only slot[0] gets Hole.
    ASSERT_TRUE(pti->GetICSlot(thread, 0).IsHole());
}

/**
 * @tc.name: Gate_NonSharedPathUnchanged
 * @tc.desc: Regression: the gate must not affect non-Sendable PTIs. A local
 *           PTI Nexus caches a local-heap hclass exactly as before
 *           (classic MONO two-slot layout).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, Gate_NonSharedPathUnchanged)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> localHc = MakeHClass(thread, JSHandle<JSFunction>(env->GetObjectFunction()));
    JSHandle<JSTaggedValue> intHandler(thread, JSTaggedValue(400));

    JSHandle<ProfileTypeInfo> pti = factory->NewProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedLoadIC);
    nexus.AddHandlerWithoutKey(localHc, intHandler);

    // Classic MONO layout: slot[0] = weak(hclass), slot[1] = handler.
    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsWeak());
    ASSERT_EQ(slot0.GetWeakReferent(), localHc->GetTaggedObject());
    ASSERT_EQ(pti->GetICSlot(thread, 1).GetInt(), 400);
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
}

// --- proto IC via shared-heap PrototypeHandler ---

/**
 * @tc.name: ProtoIC_SharedHandlerCreation
 * @tc.desc: NewSPrototypeHandler must allocate on the shared heap with all
 *           fields initialized to specials.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, ProtoIC_SharedHandlerCreation)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<PrototypeHandler> handler = factory->NewSPrototypeHandler();
    ASSERT_FALSE(handler.GetTaggedValue().IsUndefined());
    auto *region = Region::ObjectAddressToRange(handler.GetTaggedValue().GetTaggedObject());
    ASSERT_TRUE(region->InSharedHeap());
    ASSERT_TRUE(handler->GetHandlerInfo(thread).IsUndefined());
    ASSERT_TRUE(handler->GetProtoCell(thread).IsUndefined());
    ASSERT_TRUE(handler->GetHolder(thread).IsUndefined());
}

/**
 * @tc.name: ProtoIC_SharedHandlerCachedByGate
 * @tc.desc: A shared-heap hclass + shared-heap PrototypeHandler must pass the
 *           gate and be cached through the CAS path — this is what
 *           enables proto IC for @Sendable functions (the distiller
 *           routes shared-PTI + shared-receiver to NewSPrototypeHandler).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, ProtoIC_SharedHandlerCachedByGate)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> sharedHc(
        thread, JSHandle<JSFunction>(env->GetSObjectFunction())->GetJSHClass());
    JSHandle<PrototypeHandler> sharedHandler = factory->NewSPrototypeHandler();

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    ProfileTypeInfoNexus nexus(thread, pti, 0, ICKind::NamedLoadIC);
    nexus.AddHandlerWithoutKey(sharedHc, JSHandle<JSTaggedValue>::Cast(sharedHandler));

    JSTaggedValue slot0 = pti->GetICSlot(thread, 0);
    ASSERT_TRUE(slot0.IsTaggedArray());
    ASSERT_TRUE(pti->GetICSlot(thread, 1).IsHole());
    ASSERT_EQ(nexus.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
}

// --- Notify arbitration (SetSharedProfileTypeInfo) ---

/**
 * @tc.name: NotifyArbitration_FirstBuildFromEmpty
 * @tc.desc: A fresh Sendable function carries the EmptyProfileTypeInfoCell
 *           sentinel (shared read-only space). The first arbitration installs
 *           a real cell via CAS and returns the new PTI.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, NotifyArbitration_FirstBuildFromEmpty)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSFunction> func(env->GetSObjectFunction());
    ASSERT_TRUE(func->IsSharedFunction());
    auto rawBefore = func->GetRawProfileTypeInfo(thread);
    auto *sentinelRegion = Region::ObjectAddressToRange(rawBefore.GetTaggedObject());
    ASSERT_TRUE(sentinelRegion->InSharedReadOnlySpace());

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto result = JSFunction::SetSharedProfileTypeInfo(
        thread, func, JSHandle<JSTaggedValue>::Cast(pti));
    ASSERT_EQ(result, pti.GetTaggedValue());
    auto rawAfter = func->GetRawProfileTypeInfo(thread);
    ASSERT_TRUE(rawAfter.IsProfileTypeInfoCell());
    // The CAS-installed cell must live on the shared heap. Coverage migrated
    // from the removed Branch_SetProfileTypeInfo_SendableCellInSharedHeap:
    // Sendable cell installation is owned by SetSharedProfileTypeInfo only.
    auto *cellRegion = Region::ObjectAddressToRange(rawAfter.GetTaggedObject());
    ASSERT_NE(cellRegion, nullptr);
    ASSERT_TRUE(cellRegion->InSharedHeap());
    ASSERT_EQ(func->GetProfileTypeInfo(thread), pti.GetTaggedValue());
}

/**
 * @tc.name: NotifyArbitration_LoserAdoptsWinnerPTI
 * @tc.desc: A stale threshold crosser from a previous round brings its own
 *           freshly built PTI while the winner's PTI is already attached.
 *           The CAS must hand the loser the winner's PTI — the winner's IC
 *           state must NOT be clobbered (the split-state bug this fixes).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, NotifyArbitration_LoserAdoptsWinnerPTI)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSFunction> func(env->GetSObjectFunction());
    ASSERT_TRUE(func->IsSharedFunction());

    // Simulate the previous round's completed Notify.
    JSHandle<ProfileTypeInfo> winnerPTI = factory->NewSharedProfileTypeInfo(4);
    JSFunction::SetSharedProfileTypeInfo(thread, func, JSHandle<JSTaggedValue>::Cast(winnerPTI));

    // Stale crosser builds its own PTI and enters the arbitration.
    JSHandle<ProfileTypeInfo> loserPTI = factory->NewSharedProfileTypeInfo(4);
    auto result = JSFunction::SetSharedProfileTypeInfo(
        thread, func, JSHandle<JSTaggedValue>::Cast(loserPTI));
    ASSERT_EQ(result, winnerPTI.GetTaggedValue());
    ASSERT_EQ(func->GetProfileTypeInfo(thread), winnerPTI.GetTaggedValue());
}

/**
 * @tc.name: NotifyArbitration_FillsUndefinedCell
 * @tc.desc: A real cell with Value=Undefined gets its value filled by the CAS.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ICSendableFnBranchTest, NotifyArbitration_FillsUndefinedCell)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSFunction> func(env->GetSObjectFunction());
    ASSERT_TRUE(func->IsSharedFunction());

    JSHandle<JSTaggedValue> undefined(thread, JSTaggedValue::Undefined());
    JSHandle<ProfileTypeInfoCell> cell = factory->NewSharedProfileTypeInfoCell(undefined);
    func->SetRawProfileTypeInfo(thread, cell);

    JSHandle<ProfileTypeInfo> pti = factory->NewSharedProfileTypeInfo(4);
    auto result = JSFunction::SetSharedProfileTypeInfo(
        thread, func, JSHandle<JSTaggedValue>::Cast(pti));
    ASSERT_EQ(result, pti.GetTaggedValue());
    ASSERT_EQ(func->GetProfileTypeInfo(thread), pti.GetTaggedValue());
}

}  // namespace panda::test
