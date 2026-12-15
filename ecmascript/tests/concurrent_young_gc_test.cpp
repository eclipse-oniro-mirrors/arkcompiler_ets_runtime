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

#include "ecmascript/tests/test_helper.h"

#include <thread>

#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_handle.h"
#include "ecmascript/jspandafile/program_object.h"
#include "ecmascript/mem/concurrent_marker.h"
#include "ecmascript/mem/concurrent_young_gc.h"
#include "ecmascript/mem/heap-inl.h"
#include "ecmascript/mem/verification.h"

using namespace panda::ecmascript;

namespace panda::test {
#if !USE_CMS_GC
class ConcurrentYoungGCTest : public BaseTestWithScope<false> {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        thread = instance->GetJSThread();
        instance->GetJSOptions().SetEnableForceGC(false);
        instance->GetJSOptions().SetOpenArkTools(true);
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
        instance->SetEnableForceGC(false);
        heap_ = const_cast<Heap *>(thread->GetEcmaVM()->GetHeap());
        heap_->GetConcurrentMarker()->EnableConcurrentMarking(EnableConcurrentMarkType::ENABLE);
        heap_->Prepare();
        if (heap_->CheckOngoingConcurrentMarking()) {
            heap_->GetConcurrentMarker()->Reset();
        }
    }

    class IgnoreGCScope {
    public:
        explicit IgnoreGCScope(Heap *heap) : heap_(heap)
        {
            heap_->SetSensitiveStatus(AppSensitiveStatus::ENTER_HIGH_SENSITIVE);
            heap_->SetOnSerializeEvent(true);
        }

        ~IgnoreGCScope()
        {
            heap_->SetOnSerializeEvent(false);
            heap_->SetSensitiveStatus(AppSensitiveStatus::NORMAL_SCENE);
        }
    private:
        Heap *heap_ {nullptr};
    };

    Heap *heap_ {nullptr};
};

HWTEST_F_L0(ConcurrentYoungGCTest, YoungGCRespectsBuildConfiguration)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    ASSERT_TRUE(heap_->IsParallelGCEnabled());
    auto live = instance->GetFactory()->NewTaggedArray(1);
    live->Set(thread, 0, JSTaggedValue(123));
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    EXPECT_EQ(thread->IsConcurrentYoungGC(), static_cast<bool>(ENABLE_CONCURRENT_COPY));
    EXPECT_EQ(thread->NeedReadBarrier(), static_cast<bool>(ENABLE_CONCURRENT_COPY));
    heap_->WaitAndHandleCCFinished();
    EXPECT_FALSE(thread->IsConcurrentYoungGC());
    EXPECT_FALSE(thread->NeedReadBarrier());
    EXPECT_EQ(live->Get(thread, 0), JSTaggedValue(123));
}

#if ENABLE_CONCURRENT_COPY
namespace {
// Keep the probe alive after simulated NAPI environment teardown so a stale
// callback is reported deterministically instead of dereferencing freed data.
struct WeakFinalizeProbe {
    JSThread *thread {nullptr};
    uintptr_t global {0};
    size_t freeGlobalCalls {0};
    size_t finalizeCalls {0};
    JSThread *finalizerThread {nullptr};
    size_t callsAfterTeardown {0};
    bool envDestroyed {false};

    static void FreeGlobal(void *data)
    {
        auto probe = static_cast<WeakFinalizeProbe *>(data);
        probe->thread->DisposeGlobalHandle(probe->global);
        probe->global = 0;
        probe->freeGlobalCalls++;
    }

    static void Finalize(void *data)
    {
        auto probe = static_cast<WeakFinalizeProbe *>(data);
        probe->finalizerThread = JSThread::GetCurrent();
        probe->finalizeCalls++;
        if (probe->envDestroyed) {
            probe->callsAfterTeardown++;
        }
    }
};

void CreateWeakFinalizeProbe(EcmaVM *vm, WeakFinalizeProbe &probe)
{
    probe.thread = vm->GetJSThread();
    EcmaHandleScope scope(probe.thread);
    auto object = vm->GetFactory()->NewTaggedArray(1);
    probe.global = probe.thread->NewGlobalHandle(object.GetTaggedType());
    probe.global = probe.thread->SetWeak(probe.global, &probe, WeakFinalizeProbe::FreeGlobal,
                                         WeakFinalizeProbe::Finalize);
}
}  // namespace

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCFinalizesWeakCallbackOnce)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    WeakFinalizeProbe probe;
    CreateWeakFinalizeProbe(instance, probe);
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    EXPECT_EQ(probe.freeGlobalCalls, 1U);
    EXPECT_EQ(probe.finalizeCalls, 0U);
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(probe.finalizeCalls, 1U);
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    EXPECT_EQ(probe.finalizeCalls, 1U);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCWeakGlobalCreatedDuringCopy)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    heap_->EnableHeapVerication(true);
    WeakFinalizeProbe initialProbe;
    WeakFinalizeProbe newProbe;
    CreateWeakFinalizeProbe(instance, initialProbe);
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    EXPECT_EQ(initialProbe.freeGlobalCalls, 1U);
    EXPECT_EQ(initialProbe.finalizeCalls, 0U);
    // This referent was allocated after marking. Its weak root must survive
    // finalization of this cycle and become eligible in the following cycle.
    CreateWeakFinalizeProbe(instance, newProbe);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(initialProbe.finalizeCalls, 1U);
    EXPECT_EQ(newProbe.freeGlobalCalls, 0U);
    EXPECT_EQ(newProbe.finalizeCalls, 0U);
    ASSERT_NE(newProbe.global, 0U);
    EXPECT_TRUE(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(newProbe.global)).IsHeapObject());

    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    EXPECT_EQ(newProbe.freeGlobalCalls, 1U);
    EXPECT_EQ(newProbe.finalizeCalls, 0U);
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(newProbe.finalizeCalls, 1U);
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    EXPECT_EQ(initialProbe.finalizeCalls, 1U);
    EXPECT_EQ(newProbe.finalizeCalls, 1U);
    heap_->EnableHeapVerication(false);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCIgnoresPendingFinalizerAfterEnvTeardown)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    WeakFinalizeProbe probe;
    CreateWeakFinalizeProbe(instance, probe);
    size_t finalizeTaskCalls = 0;
    JSNApi::SetWeakFinalizeTaskCallback(instance, [&finalizeTaskCalls]() { finalizeTaskCalls++; });
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    EXPECT_EQ(probe.freeGlobalCalls, 1U);
    EXPECT_EQ(probe.finalizeCalls, 0U);
    JSNApi::IgnoreFinalizeCallback(instance);
    probe.envDestroyed = true;
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(probe.callsAfterTeardown, 0U);
    EXPECT_EQ(probe.finalizeCalls, 0U);
    EXPECT_EQ(finalizeTaskCalls, 0U);
    JSNApi::SetWeakFinalizeTaskCallback(instance, nullptr);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCIgnoresFinalizersRegisteredBeforeTeardown)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    WeakFinalizeProbe probe;
    CreateWeakFinalizeProbe(instance, probe);
    JSNApi::IgnoreFinalizeCallback(instance);
    probe.envDestroyed = true;
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    heap_->WaitAndHandleCCFinished();
    // Global-handle reclamation must still run even when finalizers are ignored.
    EXPECT_EQ(probe.freeGlobalCalls, 1U);
    EXPECT_EQ(probe.finalizeCalls, 0U);
    EXPECT_EQ(probe.callsAfterTeardown, 0U);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCWorkerDestroyAfterEnvTeardown)
{
    std::thread worker([]() {
        JSRuntimeOptions options;
        options.SetEnableForceGC(false);
        auto vm = JSNApi::CreateEcmaVM(options);
        ASSERT_NE(vm, nullptr);
        auto workerThread = vm->GetJSThread();
        workerThread->ManagedCodeBegin();
        auto heap = const_cast<Heap *>(vm->GetHeap());
        heap->CollectGarbage(TriggerGCType::FULL_GC);
        heap->EnableHeapVerication(true);
        WeakFinalizeProbe probe;
        CreateWeakFinalizeProbe(vm, probe);
        heap->CollectGarbage(TriggerGCType::YOUNG_GC);
        EXPECT_TRUE(workerThread->IsConcurrentYoungGC());
        EXPECT_EQ(probe.freeGlobalCalls, 1U);
        EXPECT_EQ(probe.finalizeCalls, 0U);
        // Match NativeEngine::Deinit followed by cleanEnv / DestroyJSVM. The
        // outstanding concurrent cycle is completed inside the VM destructor.
        JSNApi::IgnoreFinalizeCallback(vm);
        probe.envDestroyed = true;
        workerThread->ManagedCodeEnd();
        JSNApi::DestroyJSVM(vm);
        EXPECT_EQ(probe.callsAfterTeardown, 0U);
        EXPECT_EQ(probe.finalizeCalls, 0U);
    });
    worker.join();
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCVerifyConservativeOldToNew)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto factory = instance->GetFactory();
    auto owner = factory->NewTaggedArray(2, JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
    auto oldValue = factory->NewTaggedArray(1, JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
    auto youngValue = factory->NewTaggedArray(1);
    heap_->EnableHeapVerication(true);
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    heap_->GetConcurrentYoungGC()->WaitFinished();
    ASSERT_TRUE(Region::ObjectAddressToRange(*youngValue)->InYoungSpace());

    // The mutator may still run after the update tasks finish and before the
    // final safepoint. Its barrier records the first store, but does not clear
    // that conservative entry when the same slot is overwritten with oldValue.
    owner->Set(thread, 0, youngValue.GetTaggedValue());
    owner->Set(thread, 0, oldValue.GetTaggedValue());
    owner->Set(thread, 1, youngValue.GetTaggedValue());
    auto region = Region::ObjectAddressToRange(*owner);
    auto slot = ToUintPtr(owner->GetData());
    ASSERT_TRUE(region->TestOldToNew<ReferenceType::NORMAL>(slot));
    ASSERT_TRUE(region->TestOldToNew<ReferenceType::NORMAL>(slot + JSTaggedValue::TaggedTypeSize()));
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(owner->Get(thread, 0), oldValue.GetTaggedValue());
    EXPECT_EQ(owner->Get(thread, 1), youngValue.GetTaggedValue());

    // The following cycle must still retain and relocate the real young edge.
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    heap_->WaitAndHandleCCFinished();
    EXPECT_FALSE(region->TestOldToNew<ReferenceType::NORMAL>(slot));
    EXPECT_EQ(owner->Get(thread, 0), oldValue.GetTaggedValue());
    EXPECT_EQ(owner->Get(thread, 1), youngValue.GetTaggedValue());
    heap_->EnableHeapVerication(false);
}

#if GTEST_HAS_DEATH_TEST
HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCVerifyStillRejectsMissingYoungEdge)
{
    ::testing::FLAGS_gtest_death_test_style = "threadsafe";
    auto factory = instance->GetFactory();
    auto owner = factory->NewTaggedArray(1, JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
    auto value = factory->NewTaggedArray(1);
    owner->Set<false>(thread, 0, value.GetTaggedValue());
    auto region = Region::ObjectAddressToRange(*owner);
    ASSERT_FALSE(region->TestOldToNew<ReferenceType::NORMAL>(ToUintPtr(owner->GetData())));
    EXPECT_DEATH({
        size_t failCount = 0;
        VerifyObjectVisitor(heap_, &failCount, VerifyKind::VERIFY_EVACUATE_YOUNG)(*owner);
    }, "slot old_to_new bit = 0, but YoungSpace object");
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCVerifyStillRejectsFromSpaceEdge)
{
    ::testing::FLAGS_gtest_death_test_style = "threadsafe";
    auto factory = instance->GetFactory();
    auto owner = factory->NewTaggedArray(1, JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
    auto value = factory->NewTaggedArray(1);
    owner->Set(thread, 0, value.GetTaggedValue());
    ASSERT_TRUE(Region::ObjectAddressToRange(*owner)->TestOldToNew<ReferenceType::NORMAL>(ToUintPtr(owner->GetData())));
    EXPECT_DEATH({
        // Keep an unforwarded, structurally valid object in FromSpace so the
        // failure specifically tests the region check, not a damaged header.
        heap_->EnableHeapVerication(true);
        heap_->SwapNewSpace();
        size_t failCount = 0;
        VerifyObjectVisitor(heap_, &failCount, VerifyKind::VERIFY_EVACUATE_YOUNG)(*owner);
    }, "slot old_to_new bit = 1, but NOT InactiveSpace");
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCVerifyStillRejectsMissingSharedEdge)
{
    ::testing::FLAGS_gtest_death_test_style = "threadsafe";
    auto factory = instance->GetFactory();
    auto owner = factory->NewTaggedArray(1, JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
    auto young = factory->NewTaggedArray(1);
    auto shared = factory->NewSTaggedArray(1);
    ASSERT_TRUE(Region::ObjectAddressToRange(*shared)->InSharedSweepableSpace());
    owner->Set(thread, 0, young.GetTaggedValue());
    owner->Set<false>(thread, 0, shared.GetTaggedValue());
    auto region = Region::ObjectAddressToRange(*owner);
    auto slot = ToUintPtr(owner->GetData());
    ASSERT_TRUE(region->TestOldToNew<ReferenceType::NORMAL>(slot));
    ASSERT_FALSE(region->TestLocalToShare<ReferenceType::NORMAL>(slot));
    EXPECT_DEATH({
        size_t failCount = 0;
        VerifyObjectVisitor(heap_, &failCount, VerifyKind::VERIFY_EVACUATE_YOUNG)(*owner);
    }, "slot local_to_share bit = 0, but SharedHeap object");
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCVerifyStillChecksForwardingAddresses)
{
    ::testing::FLAGS_gtest_death_test_style = "threadsafe";
    auto value = instance->GetFactory()->NewTaggedArray(1);
    EXPECT_DEATH({
        heap_->EnableHeapVerication(true);
        heap_->SwapNewSpace();
        Region::ObjectAddressToRange(*value)->AtomicMark(*value);
        heap_->VerifyHeapObjects(VerifyKind::VERIFY_EVACUATE_YOUNG);
    }, "Verify InactiveSemiSpaceMarkedObject: not forwarding address");
}

#endif  // GTEST_HAS_DEATH_TEST

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCHonorsOvershootBudget)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto newSpace = heap_->GetNewSpace();
    constexpr size_t BASE_CAPACITY = 2_MB;
    constexpr size_t EXTRA_CAPACITY = 6_MB;
    ASSERT_GE(newSpace->GetMaximumCapacity(), BASE_CAPACITY + EXTRA_CAPACITY);
    newSpace->SetInitialCapacity(BASE_CAPACITY);
    newSpace->SetOverShootSize(EXTRA_CAPACITY);
    {
        IgnoreGCScope ignoreGC(heap_);
        EcmaHandleScope garbageScope(thread);
        for (size_t i = 0; i < 128; i++) {
            instance->GetFactory()->NewTaggedArray(256);
        }
    }
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC, GCReason::ALLOCATION_LIMIT);
    auto youngGC = heap_->GetConcurrentYoungGC();
    EXPECT_TRUE(thread->IsConcurrentYoungGC());
    EXPECT_GE(youngGC->GetYoungTargetCapacity(), BASE_CAPACITY + EXTRA_CAPACITY);
    EXPECT_LE(youngGC->GetYoungTargetCapacity(), heap_->GetNewSpace()->GetMaximumCapacity());
    EXPECT_LE(youngGC->GetEdenReserveCapacity() + youngGC->GetCopiedSurvivorCapacity(),
              youngGC->GetYoungTargetCapacity());
    EXPECT_EQ(youngGC->GetNextYoungCapacityFloor(), youngGC->GetYoungTargetCapacity());
    heap_->WaitAndHandleCCFinished();
    EXPECT_GE(heap_->GetNewSpace()->GetInitialCapacity(), BASE_CAPACITY + EXTRA_CAPACITY);

    // A very large scene allowance must not bypass the concurrent-copy limit.
    newSpace = heap_->GetNewSpace();
    newSpace->SetOverShootSize(newSpace->GetMaximumCapacity());
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    EXPECT_EQ(youngGC->GetYoungTargetCapacity(), heap_->GetNewSpace()->GetMaximumCapacity());
    heap_->WaitAndHandleCCFinished();
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCRetainsOnlyForegroundAllocationBudget)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto youngGC = heap_->GetConcurrentYoungGC();
    auto runtime = Runtime::GetInstance();
    ASSERT_FALSE(runtime->IsInBackground());
    ASSERT_TRUE(thread->IsMainThreadFast());
    auto collect = [&](GCReason reason) {
        auto newSpace = heap_->GetNewSpace();
        newSpace->SetInitialCapacity(newSpace->GetMaximumCapacity());
        newSpace->SetOverShootSize(0);
        heap_->CollectGarbage(TriggerGCType::YOUNG_GC, reason);
        EXPECT_TRUE(thread->IsConcurrentYoungGC());
    };

    collect(GCReason::ALLOCATION_LIMIT);
    EXPECT_EQ(youngGC->GetNextYoungCapacityFloor(), youngGC->GetYoungTargetCapacity());
    heap_->WaitAndHandleCCFinished();

    // Idle/background cycles release the foreground floor. The existing
    // adaptive policy still decides whether enough was allocated to shrink.
    collect(GCReason::IDLE);
    EXPECT_LT(youngGC->GetNextYoungCapacityFloor(), youngGC->GetYoungTargetCapacity());
    heap_->WaitAndHandleCCFinished();

    runtime->SetInBackground(true);
    collect(GCReason::ALLOCATION_LIMIT);
    EXPECT_LT(youngGC->GetNextYoungCapacityFloor(), youngGC->GetYoungTargetCapacity());
    heap_->WaitAndHandleCCFinished();
    runtime->SetInBackground(false);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCEmptyYoungCompletes)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    ASSERT_EQ(heap_->GetNewSpace()->GetHeapObjectSize(), 0U);
    heap_->EnableHeapVerication(true);
    for (size_t cycle = 0; cycle < 3; cycle++) {
        heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
        ASSERT_TRUE(thread->IsConcurrentYoungGC());
        heap_->WaitAndHandleCCFinished();
        EXPECT_FALSE(thread->IsConcurrentYoungGC());
        EXPECT_EQ(heap_->GetConcurrentYoungGC()->GetCopiedSize(), 0U);
        EXPECT_EQ(heap_->GetConcurrentYoungGC()->GetPromotedSize(), 0U);
        EXPECT_FALSE(thread->NeedReadBarrier());
    }
    heap_->EnableHeapVerication(false);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCFinalScopesDoNotLeakIntoNextCycle)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto stats = instance->GetEcmaGCStats();
    size_t count = stats->GetGCCount();
    for (size_t cycle = 0; cycle < 3; cycle++) {
        auto value = instance->GetFactory()->NewTaggedArray(4);
        value->Set(thread, 0, JSTaggedValue(123));
        heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
        ASSERT_TRUE(thread->IsConcurrentYoungGC());
        EXPECT_EQ(stats->GetGCCount(), ++count);
        heap_->WaitAndHandleCCFinished();
        EXPECT_EQ(value->Get(thread, 0), JSTaggedValue(123));
        EXPECT_EQ(stats->GetGCCount(), count);
        EXPECT_FLOAT_EQ(stats->GetScopeDuration(GCStats::Scope::ScopeId::EvacuateSpace), 0.0f);
        EXPECT_FLOAT_EQ(stats->GetScopeDuration(GCStats::Scope::ScopeId::EvacuateRegion), 0.0f);
        EXPECT_FLOAT_EQ(stats->GetScopeDuration(GCStats::Scope::ScopeId::Finish), 0.0f);
        EXPECT_FLOAT_EQ(stats->GetScopeDuration(GCStats::Scope::ScopeId::WaitConcurrentMarkFinished), 0.0f);
    }
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCGenerationalGlobalsAndNewRoots)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto factory = instance->GetFactory();
    uintptr_t youngGlobal = 0;
    uintptr_t oldGlobal = 0;
    uintptr_t weakGlobal = 0;
    TaggedObject *fromObject = nullptr;
    {
        IgnoreGCScope ignoreGC(heap_);
        EcmaHandleScope objects(thread);
        auto value = factory->NewTaggedArray(1);
        value->Set(thread, 0, JSTaggedValue(321));
        auto owner = factory->NewTaggedArray(1, JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
        owner->Set(thread, 0, value.GetTaggedValue());
        youngGlobal = thread->NewGlobalHandle(value.GetTaggedType());
        oldGlobal = thread->NewGlobalHandle(owner.GetTaggedType());
        weakGlobal = thread->SetWeak(thread->NewGlobalHandle(value.GetTaggedType()));
        fromObject = *value;
        for (size_t i = 0; i < 128; i++) {
            factory->NewTaggedArray(256);
        }
    }
    heap_->EnableHeapVerication(true);
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    auto forwarded = JSTaggedValue(*reinterpret_cast<JSTaggedType *>(youngGlobal));
    ASSERT_NE(forwarded.GetTaggedObject(), fromObject);
    EXPECT_EQ(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(weakGlobal)), forwarded);
    auto owner = TaggedArray::Cast(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(oldGlobal)).GetTaggedObject());
    // Read through the mutator barrier while workers may still be updating
    // this old-to-young edge, then establish new strong and weak roots.
    JSHandle<JSTaggedValue> lateLocal(thread, owner->Get(thread, 0));
    uintptr_t lateGlobal = thread->NewGlobalHandle(lateLocal.GetTaggedType());
    uintptr_t lateWeak = thread->SetWeak(thread->NewGlobalHandle(lateLocal.GetTaggedType()));
    EXPECT_EQ(lateLocal.GetTaggedValue(), forwarded);
    EXPECT_EQ(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(lateGlobal)), forwarded);
    EXPECT_EQ(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(lateWeak)), forwarded);
    heap_->GetConcurrentYoungGC()->WaitFinished();
    // Changing root strength after worker completion must also preserve the
    // destination address without relying on a final root update pass.
    lateWeak = thread->ClearWeak(lateWeak);
    lateGlobal = thread->SetWeak(lateGlobal);
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(lateGlobal)), forwarded);
    EXPECT_EQ(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(lateWeak)), forwarded);
    EXPECT_EQ(JSTaggedValue(*reinterpret_cast<JSTaggedType *>(weakGlobal)), forwarded);
    EXPECT_EQ(lateLocal.GetTaggedValue(), forwarded);
    EXPECT_EQ(owner->Get(thread, 0), forwarded);
    EXPECT_EQ(TaggedArray::Cast(forwarded.GetTaggedObject())->Get(thread, 0), JSTaggedValue(321));
    thread->DisposeGlobalHandle(lateWeak);
    thread->DisposeGlobalHandle(lateGlobal);
    thread->DisposeGlobalHandle(weakGlobal);
    thread->DisposeGlobalHandle(youngGlobal);
    thread->DisposeGlobalHandle(oldGlobal);
    heap_->EnableHeapVerication(false);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCUpdatesHeapWeakFields)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto factory = instance->GetFactory();
    auto owner = factory->NewTaggedArray(2, JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
    auto live = factory->NewTaggedArray(1);
    live->Set(thread, 0, JSTaggedValue(789));
    auto fromObject = *live;
    {
        IgnoreGCScope ignoreGC(heap_);
        EcmaHandleScope objects(thread);
        auto dead = factory->NewTaggedArray(1);
        JSTaggedValue liveWeak = live.GetTaggedValue();
        liveWeak.CreateWeakRef();
        JSTaggedValue deadWeak = dead.GetTaggedValue();
        deadWeak.CreateWeakRef();
        owner->Set(thread, 0, liveWeak);
        owner->Set(thread, 1, deadWeak);
        for (size_t i = 0; i < 128; i++) {
            factory->NewTaggedArray(256);
        }
    }
    heap_->EnableHeapVerication(true);
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    ASSERT_NE(*live, fromObject);
    heap_->WaitAndHandleCCFinished();
    JSTaggedValue liveWeak = owner->Get(thread, 0);
    ASSERT_TRUE(liveWeak.IsWeak());
    EXPECT_EQ(liveWeak.GetTaggedWeakRef(), *live);
    EXPECT_TRUE(owner->Get(thread, 1).IsUndefined());
    EXPECT_EQ(live->Get(thread, 0), JSTaggedValue(789));
    heap_->EnableHeapVerication(false);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCNewRSetAfterFreeze)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto factory = instance->GetFactory();
    // A separate huge region gives this owner no pre-existing old-to-young set.
    auto owner = factory->NewTaggedArray(DEFAULT_REGION_SIZE / sizeof(JSTaggedType),
                                         JSTaggedValue::Undefined(), MemSpaceType::OLD_SPACE);
    auto region = Region::ObjectAddressToRange(*owner);
    ASSERT_TRUE(region->InHugeObjectSpace());
    auto value = factory->NewTaggedArray(1);
    value->Set(thread, 0, JSTaggedValue(456));
    heap_->EnableHeapVerication(true);
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    ASSERT_FALSE(region->HasSweepingOldToNewRSet());
    heap_->GetConcurrentYoungGC()->WaitFinished();
    // This region was omitted from incoming update/merge workloads. Its new
    // mutator RSet must survive finalization and retain the edge next cycle.
    owner->Set(thread, 0, value.GetTaggedValue());
    heap_->WaitAndHandleCCFinished();
    EXPECT_TRUE(region->TestOldToNew<ReferenceType::NORMAL>(ToUintPtr(owner->GetData())));
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(owner->Get(thread, 0), value.GetTaggedValue());
    EXPECT_EQ(TaggedArray::Cast(owner->Get(thread, 0).GetTaggedObject())->Get(thread, 0), JSTaggedValue(456));
    heap_->EnableHeapVerication(false);
}

HWTEST_F_L0(ConcurrentYoungGCTest, ConcurrentYoungGCGlobalEnvRoots)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    heap_->SetMarkType(MarkType::MARK_YOUNG);
    ASSERT_TRUE(heap_->GetConcurrentYoungGC()->CanStart());
    auto env = instance->GetGlobalEnv();
    JSHandle<JSTaggedValue> originalPrototype(thread, env->GetStringPrototype().GetTaggedValue());
    auto factory = instance->GetFactory();
    JSHandle<JSObject> prototype;
    {
        IgnoreGCScope ignoreGC(heap_);
        prototype = factory->NewJSObjectByConstructor(JSHandle<JSFunction>::Cast(env->GetObjectFunction()));
        // Keep the source region sparse so this object is copied instead of
        // moving the entire region without changing its address.
        EcmaHandleScope garbageScope(thread);
        for (size_t i = 0; i < 128; i++) {
            factory->NewTaggedArray(256);
        }
        env->SetStringPrototype(thread, prototype);
    }
    auto fromObject = prototype.GetTaggedValue().GetTaggedObject();
    ASSERT_TRUE(Region::ObjectAddressToRange(fromObject)->InYoungSpace());
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    EXPECT_TRUE(thread->IsConcurrentYoungGC());
    EXPECT_TRUE(thread->NeedReadBarrier());
    EXPECT_NE(prototype.GetTaggedValue().GetTaggedObject(), fromObject);
    // Generated stubs and GlobalEnv handles load this field without a read
    // barrier, including while evacuation and reference updating are running.
    EXPECT_EQ(env->GetStringPrototype().GetTaggedValue(), prototype.GetTaggedValue());
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(env->GetStringPrototype().GetTaggedValue(), prototype.GetTaggedValue());
    env->SetStringPrototype(thread, originalPrototype);
}

HWTEST_F_L0(ConcurrentYoungGCTest, SharedFullGCDrainsYoungCopy)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    WeakFinalizeProbe probe;
    CreateWeakFinalizeProbe(instance, probe);
    auto live = instance->GetFactory()->NewTaggedArray(1);
    live->Set(thread, 0, JSTaggedValue(567));
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    EXPECT_FALSE(thread->IsConcurrentYoungGC());
    thread->CheckSafepoint();
    EXPECT_EQ(probe.finalizerThread, thread);
    EXPECT_EQ(probe.finalizeCalls, 1U);
    EXPECT_EQ(live->Get(thread, 0), JSTaggedValue(567));
}

HWTEST_F_L0(ConcurrentYoungGCTest, SynchronousFallbackWithoutParallelGC)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto live = instance->GetFactory()->NewTaggedArray(1);
    live->Set(thread, 0, JSTaggedValue(123));
    bool enabled = heap_->IsParallelGCEnabled();
    heap_->SetParallelGCEnabled(false);
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    heap_->SetParallelGCEnabled(enabled);
    EXPECT_FALSE(thread->IsConcurrentYoungGC());
    EXPECT_FALSE(thread->NeedReadBarrier());
    EXPECT_EQ(live->Get(thread, 0), JSTaggedValue(123));
}

HWTEST_F_L0(ConcurrentYoungGCTest, CompressedConstantPoolSlots)
{
    heap_->CollectGarbage(TriggerGCType::FULL_GC);
    auto pool = instance->GetFactory()->NewConstantPool(2);
    {
        EcmaHandleScope objects(thread);
        auto value = instance->GetFactory()->NewTaggedArray(1);
        value->Set(thread, 0, JSTaggedValue(234));
        // Only the old constant pool keeps the young target alive.
        pool->SetObjectToCache(thread, 0, value.GetTaggedValue());
        pool->SetObjectToCache(thread, 1, value.GetTaggedValue());
    }
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(thread->IsConcurrentYoungGC());
    JSHandle<TaggedArray> forwarded(thread, pool->GetObjectFromCache(thread, 0));
    EXPECT_EQ(forwarded->Get(thread, 0), JSTaggedValue(234));
    heap_->WaitAndHandleCCFinished();
    // Slot 1 was never read by the mutator and must be updated by the worker.
    EXPECT_EQ(pool->GetObjectFromCache(thread, 1), forwarded.GetTaggedValue());
    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    heap_->WaitAndHandleCCFinished();
    EXPECT_EQ(pool->GetObjectFromCache(thread, 0), forwarded.GetTaggedValue());
    EXPECT_EQ(pool->GetObjectFromCache(thread, 1), forwarded.GetTaggedValue());
}
#endif  // ENABLE_CONCURRENT_COPY
#endif  // !USE_CMS_GC
}  // namespace panda::test
