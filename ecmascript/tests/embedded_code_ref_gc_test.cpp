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

#include "ecmascript/tests/local_cc_test.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <set>
#include <thread>
#include <vector>

#include "ecmascript/dfx/hprof/heap_snapshot.h"
#include "ecmascript/dfx/hprof/rawheap_dump.h"
#include "ecmascript/global_env.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/jit/jit_task.h"
#include "ecmascript/linked_hash_table.h"
#include "ecmascript/mem/concurrent_marker.h"
#include "ecmascript/mem/concurrent_sweeper.h"
#include "ecmascript/mem/embedded_code_ref_set.h"
#include "ecmascript/mem/global_cc/global_concurrent_marker.h"
#include "ecmascript/mem/global_cc/global_mark_work_manager.h"
#include "ecmascript/mem/heap-inl.h"
#include "ecmascript/mem/jit_fort.h"
#include "ecmascript/mem/machine_code.h"
#include "ecmascript/mem/region-inl.h"
#include "ecmascript/runtime_lock.h"

using namespace panda::ecmascript;

namespace panda::test {
class EmbeddedCodeRefGCTest : public LocalCCTest {
public:
    static constexpr int leafValue = 12345;
    static constexpr int gcCycleCount = 2;
    static constexpr int cleanupGcCycleCount = 3;

    void SetUp() override
    {
        LocalCCTest::SetUp();
        auto *jit = Jit::GetInstance();
        jitFortEnabled_ = jit->IsEnableJitFort();
        asyncCopyEnabled_ = jit->IsEnableAsyncCopyToFort();
        if (!JitFort::InitJitFort()) {
            GTEST_SKIP() << "JitFort is unavailable in this test process";
        }
        if (!jit->IsDisableCodeSign()) {
            JitFort::InitJitFortResource();
            if (!JitFort::IsResourceAvailable()) {
                GTEST_SKIP() << "JitFort is unavailable on this thread";
            }
        }
        jit->SetEnableJitFort(true);
        jit->SetEnableAsyncCopyToFort(true);
        instance->GetJSOptions().SetEnableJitFort(true);
        instance->GetJSOptions().SetEnableAsyncCopyToFort(true);
    }

    void TearDown() override
    {
        LocalCCTest::TearDown();
        auto *jit = Jit::GetInstance();
        jit->SetEnableAsyncCopyToFort(asyncCopyEnabled_);
        jit->SetEnableJitFort(jitFortEnabled_);
    }

    bool NewOwner(JSHandle<MachineCode> &owner)
    {
        FuncEntryDes entry {};
        MachineCodeDesc desc;
        desc.codeType = MachineCodeType::ARKSTEED_CODE;
        // Reserve a literal in JitFort. Install() writes it before any test reads it.
        desc.codeSize = sizeof(JSTaggedType);
        desc.isAsyncCompileMode = true;
        desc.funcEntryDesAddr = reinterpret_cast<uintptr_t>(&entry);
        size_t payloadSize = JitTask::ComputePayLoadSize(desc);
        JSHandle<JSFunction> function(instance->GetGlobalEnv()->GetArrayFunction());
        JSHandle<Method> method(thread, function->GetMethod(thread));
        desc.instructionsAddr = heap_->GetMachineCodeSpace()->JitFortAllocate(&desc);
        if (desc.instructionsAddr == 0) {
            return false;
        }
        auto *factory = instance->GetFactory();
        JIT_WRITE_SCOPE(jitWriteScope, true);
        auto *object = factory->NewMachineCodeObject(payloadSize, desc);
        if (object != nullptr) {
            owner = factory->SetMachineCodeObjectData(object, payloadSize, desc, method);
        }
        auto *fort = heap_->GetOrCreateJitFort();
        if (owner.IsEmpty()) {
            fort->ClearJitFortMemAwaitInstall(desc.instructionsAddr, fort->FortAllocSize(desc.instructionsSize));
            return false;
        }
        fort->MarkJitFortMemInstalled(*owner, desc.isHugeObj);
        return true;
    }

    bool Install(const JSHandle<MachineCode> &owner, JSTaggedValue target, uint32_t offset = 0)
    {
#if defined(PANDA_TARGET_AMD64)
        constexpr auto kind = EmbeddedCodeRefRelocKind::X64_MOVABS_IMM64;
#else
        constexpr auto kind = EmbeddedCodeRefRelocKind::ARM64_LITERAL64;
#endif
        return heap_->GetEmbeddedCodeRefSet()->InstallOwner(
            thread, owner.GetObject<MachineCode>(), {{offset, kind, sizeof(JSTaggedType), target.GetRawData()}});
    }

    void CollectDependencyChainGarbage(TriggerGCType type, bool concurrent)
    {
        if (type == TriggerGCType::LOCAL_CC) {
            ASSERT_TRUE(heap_->TryTriggerCCMarking(MarkReason::OTHER));
            heap_->CollectGarbageFromCCMark(GCReason::OTHER);
            ASSERT_TRUE(thread->IsConcurrentCopying());
            heap_->SetNearGCInSensitive(true);
            heap_->WaitAndHandleCCFinished();
            return;
        }
        heap_->GetConcurrentMarker()->ConfigConcurrentMark(concurrent);
        if (concurrent) {
            heap_->SetFullMarkRequestedState(true);
            ASSERT_TRUE(heap_->TryTriggerConcurrentMarking(MarkReason::OTHER));
        }
        heap_->CollectGarbage(type);
    }

    void CheckPatchedDependencyChain(const JSHandle<MachineCode> &root, JSTaggedValue weakLeaf, size_t chainLength)
    {
        // Read the actual patched machine-code constants, not the ref set.
        auto *owner = root.GetObject<MachineCode>();
        for (size_t link = 0; link < chainLength; ++link) {
            JSTaggedType target;
            ASSERT_EQ(memcpy_s(&target, sizeof(target), reinterpret_cast<void *>(owner->GetText()), sizeof(target)),
                      EOK);
            auto *array = TaggedArray::Cast(JSTaggedValue(target).GetTaggedObject());
            owner = MachineCode::Cast(array->Get(thread, 0).GetTaggedObject());
        }
        JSTaggedType target;
        ASSERT_EQ(memcpy_s(&target, sizeof(target), reinterpret_cast<void *>(owner->GetText()), sizeof(target)), EOK);
        EXPECT_EQ(JSTaggedValue(target).GetTaggedObject(), weakLeaf.GetTaggedWeakRef());
        auto *leaf = TaggedArray::Cast(JSTaggedValue(target).GetTaggedObject());
        EXPECT_EQ(leaf->Get(thread, 0).GetInt(), leafValue);
    }

    void CheckDependencyChain(TriggerGCType type, bool concurrent = false, size_t chainLength = 2)
    {
        auto *factory = instance->GetFactory();
        JSHandle<MachineCode> root;
        ASSERT_TRUE(NewOwner(root));
        auto observations = factory->NewTaggedArray(2); // live leaf and unreachable cycle
        {
            EcmaHandleScope temporary(thread);
            auto owner = root;
            for (size_t link = 0; link < chainLength; ++link) {
                JSHandle<MachineCode> nextOwner;
                ASSERT_TRUE(NewOwner(nextOwner));
                auto array = factory->NewTaggedArray(1);
                array->Set(thread, 0, nextOwner.GetTaggedValue());
                ASSERT_TRUE(Install(owner, array.GetTaggedValue()));
                owner = nextOwner;
            }
            auto leaf = factory->NewTaggedArray(2);
            leaf->Set(thread, 0, JSTaggedValue(leafValue));
            leaf->Set(thread, 1, root.GetTaggedValue()); // reachable cycle must terminate
            ASSERT_TRUE(Install(owner, leaf.GetTaggedValue()));
            auto weakLeaf = leaf.GetTaggedValue();
            weakLeaf.CreateWeakRef();
            observations->Set(thread, 0, weakLeaf);

            JSHandle<MachineCode> deadA;
            ASSERT_TRUE(NewOwner(deadA));
            JSHandle<MachineCode> deadB;
            ASSERT_TRUE(NewOwner(deadB));
            ASSERT_TRUE(Install(deadA, deadB.GetTaggedValue()));
            ASSERT_TRUE(Install(deadB, deadA.GetTaggedValue()));
            auto weakDead = deadA.GetTaggedValue();
            weakDead.CreateWeakRef();
            observations->Set(thread, 1, weakDead);
        }
        // Only root and the weak observations survive this handle scope. Each
        // next owner is discovered by draining ordinary object fields, so the
        // test does not depend on unordered_map iteration order.
        for (int cycle = 0; cycle < gcCycleCount; ++cycle) {
            ASSERT_NO_FATAL_FAILURE(CollectDependencyChainGarbage(type, concurrent));
            auto weakLeaf = observations->Get(thread, 0);
            ASSERT_TRUE(weakLeaf.IsWeak());
            EXPECT_TRUE(observations->Get(thread, 1).IsUndefined());
            ASSERT_NO_FATAL_FAILURE(CheckPatchedDependencyChain(root, weakLeaf, chainLength));
        }
    }

    void AddUnreachableWeakMapCycle(const JSHandle<WeakLinkedHashMap> &map, const JSHandle<TaggedArray> &observations)
    {
        auto deadKey = instance->GetFactory()->NewTaggedArray(1);
        JSHandle<MachineCode> deadOwner;
        ASSERT_TRUE(NewOwner(deadOwner));
        ASSERT_TRUE(Install(deadOwner, deadKey.GetTaggedValue()));
        auto updated = WeakLinkedHashMap::SetWeakRef(thread, map, JSHandle<JSTaggedValue>(deadKey),
                                                     JSHandle<JSTaggedValue>(deadOwner));
        ASSERT_EQ(*map, *updated);
        auto weakDead = deadOwner.GetTaggedValue();
        weakDead.CreateWeakRef();
        observations->Set(thread, 1, weakDead);
    }

    void CheckSynchronousOwnerCleanup(TriggerGCType type)
    {
        heap_->GetSweeper()->ConfigConcurrentSweep(false);
        heap_->GetConcurrentMarker()->ConfigConcurrentMark(type == TriggerGCType::LOCAL_CC);
        auto *refs = heap_->GetEmbeddedCodeRefSet();
        ASSERT_TRUE(refs->IsEmpty());
        auto observations = instance->GetFactory()->NewTaggedArray(1);
        for (int cycle = 0; cycle < cleanupGcCycleCount; ++cycle) {
            {
                EcmaHandleScope temporary(thread);
                JSHandle<MachineCode> owner;
                ASSERT_TRUE(NewOwner(owner));
                auto target = instance->GetFactory()->NewTaggedArray(1);
                ASSERT_TRUE(Install(owner, target.GetTaggedValue()));
                auto weakOwner = owner.GetTaggedValue();
                weakOwner.CreateWeakRef();
                observations->Set(thread, 0, weakOwner);
            }
            ASSERT_FALSE(refs->IsEmpty());
            if (type == TriggerGCType::LOCAL_CC) {
                ASSERT_TRUE(heap_->TryTriggerCCMarking(MarkReason::OTHER));
                heap_->CollectGarbageFromCCMark(GCReason::OTHER);
                ASSERT_TRUE(thread->IsConcurrentCopying());
                heap_->SetNearGCInSensitive(true);
                heap_->WaitAndHandleCCFinished();
            } else {
                heap_->CollectGarbage(type);
            }
            EXPECT_TRUE(observations->Get(thread, 0).IsUndefined());
            // The owner is dead: no record may survive to conflict with a new
            // allocation at the same address or be dereferenced during Clear.
            ASSERT_TRUE(refs->IsEmpty());
        }
    }

    void CheckInstallAfterOwnerScanned(bool localCC)
    {
        JSHandle<MachineCode> root;
        ASSERT_TRUE(NewOwner(root));
        auto observations = instance->GetFactory()->NewTaggedArray(1);
        JSTaggedValue target;
        {
            EcmaHandleScope temporary(thread);
            auto array = instance->GetFactory()->NewTaggedArray(1);
            auto leaf = instance->GetFactory()->NewTaggedArray(1);
            leaf->Set(thread, 0, JSTaggedValue(leafValue));
            array->Set(thread, 0, leaf.GetTaggedValue());
            target = array.GetTaggedValue();
            auto weak = leaf.GetTaggedValue();
            weak.CreateWeakRef();
            observations->Set(thread, 0, weak);
        }
        // No strong handle to target at the initial root scan. The raw address
        // remains valid until sweeping; installation below does not allocate.
        if (localCC) {
            ASSERT_TRUE(heap_->TryTriggerCCMarking(MarkReason::OTHER));
        } else {
            heap_->SetFullMarkRequestedState(true);
            ASSERT_TRUE(heap_->TryTriggerConcurrentMarking(MarkReason::OTHER));
        }
        heap_->GetConcurrentMarker()->WaitMarkingFinished();
        heap_->WaitRunningMarkTaskFinished();
        ASSERT_TRUE(thread->IsConcurrentMarkingOrFinished());
        ASSERT_TRUE(Region::ObjectAddressToRange(root.GetTaggedValue().GetTaggedObject())
                        ->Test(root.GetTaggedValue().GetTaggedObject()));
        auto *targetObject = target.GetTaggedObject();
        auto *region = Region::ObjectAddressToRange(targetObject);
        ASSERT_FALSE(region->Test(targetObject));
        ASSERT_TRUE(Install(root, target));
        // Must be shaded at installation, not rescued by a final whole-table
        // scan.
        EXPECT_TRUE(region->Test(targetObject));
        if (localCC) {
            heap_->CollectGarbageFromCCMark(GCReason::OTHER);
            ASSERT_TRUE(thread->IsConcurrentCopying());
            heap_->SetNearGCInSensitive(true);
            heap_->WaitAndHandleCCFinished();
        } else {
            heap_->CollectGarbage(TriggerGCType::OLD_GC);
        }
        auto weak = observations->Get(thread, 0);
        ASSERT_TRUE(weak.IsWeak());
        JSTaggedType patched;
        ASSERT_EQ(memcpy_s(&patched, sizeof(patched), reinterpret_cast<void *>(root->GetText()), sizeof(patched)), EOK);
        auto *array = TaggedArray::Cast(JSTaggedValue(patched).GetTaggedObject());
        EXPECT_EQ(array->Get(thread, 0).GetTaggedObject(), weak.GetTaggedWeakRef());
        EXPECT_EQ(TaggedArray::Cast(weak.GetTaggedWeakRef())->Get(thread, 0).GetInt(), leafValue);
    }

private:
    bool jitFortEnabled_ {false};
    bool asyncCopyEnabled_ {false};
};

static bool SnapshotHasNode(const HeapSnapshot &snapshot, JSTaggedType addr)
{
    const auto &nodes = *snapshot.GetNodes();
    return std::any_of(nodes.begin(), nodes.end(), [addr](const HprofNode *node) {
        return node->GetAddress() == addr;
    });
}

static bool SnapshotHasInternalEdge(const HeapSnapshot &snapshot, JSTaggedType from, JSTaggedType to)
{
    const auto &edges = *snapshot.GetEdges();
    return std::any_of(edges.begin(), edges.end(), [from, to](const Edge *edge) {
        return edge->GetFrom()->GetAddress() == from && edge->GetTo()->GetAddress() == to &&
               edge->GetType() == EdgeType::INTERNAL;
    });
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, HeapDumpTracesReachableCodeTargets)
{
    IgnoreGCScope noGC(heap_);
    auto *factory = instance->GetFactory();
    auto env = instance->GetGlobalEnv();
    JSHandle<JSFunction> builtin(env->GetArrayFunction());
    JSHandle<Method> method(thread, builtin->GetMethod(thread));
    auto function = factory->NewJSFunction(env, method);
    JSTaggedType codeAddr;
    JSTaggedType targetAddr;
    JSTaggedType childAddr;
    JSTaggedType deadTargetAddr;
    {
        EcmaHandleScope temporary(thread);
        JSHandle<MachineCode> owner;
        ASSERT_TRUE(NewOwner(owner));
        auto target = factory->NewSTaggedArray(1);
        auto child = factory->NewSTaggedArray(1);
        target->Set(thread, 0, child);
        ASSERT_TRUE(Install(owner, target.GetTaggedValue()));
        function->SetMachineCode(thread, owner);
        auto deadTarget = factory->NewTaggedArray(1);
        JSHandle<MachineCode> deadOwner;
        ASSERT_TRUE(NewOwner(deadOwner));
        ASSERT_TRUE(Install(deadOwner, deadTarget.GetTaggedValue()));
        codeAddr = owner.GetTaggedValue().GetRawData();
        targetAddr = target.GetTaggedValue().GetRawData();
        childAddr = child.GetTaggedValue().GetRawData();
        deadTargetAddr = deadTarget.GetTaggedValue().GetRawData();
    }
    DumpSnapShotOption option;
    option.isVmMode = true;
    ObjectMarker marker(instance, &option);
    marker.MarkRootObjects();
    marker.ProcessMarkObjectsFromRoot();
    EXPECT_TRUE(marker.IsMarked(targetAddr));
    EXPECT_TRUE(marker.IsMarked(childAddr));
    EXPECT_FALSE(marker.IsMarked(deadTargetAddr));

    HeapProfiler profiler(instance);
    HeapSnapshot snapshot(instance, profiler.GetEcmaStringTable(), option, false, profiler.GetEntryIdMap());
    snapshot.UpdateNodes();
    EXPECT_TRUE(SnapshotHasNode(snapshot, targetAddr));
    EXPECT_TRUE(SnapshotHasNode(snapshot, childAddr));
    EXPECT_FALSE(SnapshotHasNode(snapshot, deadTargetAddr));

    HeapSnapshot vmSnapshot(instance, profiler.GetEcmaStringTable(), option, false, profiler.GetEntryIdMap());
    ASSERT_TRUE(vmSnapshot.BuildUp());
    EXPECT_TRUE(SnapshotHasNode(vmSnapshot, childAddr));
    EXPECT_FALSE(SnapshotHasNode(vmSnapshot, deadTargetAddr));
    EXPECT_TRUE(SnapshotHasInternalEdge(vmSnapshot, function.GetTaggedValue().GetRawData(), codeAddr));
    EXPECT_TRUE(SnapshotHasInternalEdge(vmSnapshot, codeAddr, targetAddr));
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, OldGCDependencyChain)
{
    CheckDependencyChain(TriggerGCType::OLD_GC);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, ConcurrentMarkDependencyChain)
{
    CheckDependencyChain(TriggerGCType::OLD_GC, true);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, FullGCDependencyChain)
{
    CheckDependencyChain(TriggerGCType::FULL_GC);
}

// A full collection promotes the surviving young target of an owner into old space. The entry
// has to leave the young range together with its target: an entry left behind is visited and
// patched again by the next young collection, whose marking would then set a mark bit on an
// old-space object.
HWTEST_F_L0(EmbeddedCodeRefGCTest, FullGCReclassifiesPromotedYoungTarget)
{
    auto *factory = instance->GetFactory();
    JSHandle<MachineCode> owner;
    ASSERT_TRUE(NewOwner(owner));
    auto target = factory->NewTaggedArray(2);
    target->Set(thread, 0, JSTaggedValue(leafValue));
    ASSERT_TRUE(Install(owner, target.GetTaggedValue()));
    {
        auto *entries = owner.GetObject<MachineCode>()->GetEmbeddedCodeRefs();
        ASSERT_NE(entries, nullptr);
        EXPECT_EQ(entries->youngEnd, 1U);
        EXPECT_EQ(entries->localEnd, 1U);
    }
    ASSERT_NO_FATAL_FAILURE(CollectDependencyChainGarbage(TriggerGCType::FULL_GC, false));
    {
        auto *entries = owner.GetObject<MachineCode>()->GetEmbeddedCodeRefs();
        ASSERT_NE(entries, nullptr);
        auto *region = Region::ObjectAddressToRange(target.GetTaggedValue().GetRawHeapObject());
        EXPECT_FALSE(region->InYoungSpace());
        EXPECT_EQ(entries->entries[0].target, target.GetTaggedValue().GetRawData());
        EXPECT_EQ(entries->youngEnd, 0U);
        EXPECT_EQ(entries->localEnd, 1U);
    }
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, LocalCCDependencyChain)
{
    CheckDependencyChain(TriggerGCType::LOCAL_CC);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, LongDependencyChain)
{
    CheckDependencyChain(TriggerGCType::OLD_GC, false, 256);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, OldGCSynchronousOwnerCleanup)
{
    CheckSynchronousOwnerCleanup(TriggerGCType::OLD_GC);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, FullGCSynchronousOwnerCleanup)
{
    CheckSynchronousOwnerCleanup(TriggerGCType::FULL_GC);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, LocalCCSynchronousOwnerCleanup)
{
    CheckSynchronousOwnerCleanup(TriggerGCType::LOCAL_CC);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, InstallAfterConcurrentOwnerScan)
{
    CheckInstallAfterOwnerScanned(false);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, InstallAfterLocalCCOwnerScan)
{
    CheckInstallAfterOwnerScanned(true);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, YoungTargetsBeforeAndAfterInitialScan)
{
    JSHandle<MachineCode> firstOwner;
    ASSERT_TRUE(NewOwner(firstOwner));
    JSHandle<MachineCode> lateOwner;
    ASSERT_TRUE(NewOwner(lateOwner));
    JSTaggedValue firstTarget;
    JSTaggedValue lateTarget;
    {
        EcmaHandleScope temporary(thread);
        auto newTarget = [this]() {
            auto array = instance->GetFactory()->NewTaggedArray(1);
            auto leaf = instance->GetFactory()->NewTaggedArray(1);
            leaf->Set(thread, 0, JSTaggedValue(leafValue));
            array->Set(thread, 0, leaf.GetTaggedValue());
            return array;
        };
        auto first = newTarget();
        auto late = newTarget();
        firstTarget = first.GetTaggedValue();
        lateTarget = late.GetTaggedValue();
        ASSERT_TRUE(Region::ObjectAddressToRange(*first)->InYoungSpace());
        ASSERT_TRUE(Region::ObjectAddressToRange(*late)->InYoungSpace());
        ASSERT_TRUE(Install(firstOwner, firstTarget));
    }
    heap_->SetMarkType(MarkType::MARK_YOUNG);
    heap_->TriggerConcurrentMarking(MarkReason::OTHER);
    ASSERT_TRUE(thread->IsConcurrentMarkingOrFinished());
    heap_->GetConcurrentMarker()->WaitMarkingFinished();
    heap_->WaitRunningMarkTaskFinished();
    // At this point remark has not run, and neither target has a strong handle.
    auto *first = firstTarget.GetTaggedObject();
    auto *late = lateTarget.GetTaggedObject();
    EXPECT_TRUE(Region::ObjectAddressToRange(first)->Test(first));
    ASSERT_FALSE(Region::ObjectAddressToRange(late)->Test(late));
    ASSERT_TRUE(Install(lateOwner, lateTarget));
    EXPECT_TRUE(Region::ObjectAddressToRange(late)->Test(late));

    heap_->CollectGarbage(TriggerGCType::YOUNG_GC);
    for (auto owner : {firstOwner, lateOwner}) {
        JSTaggedType patched;
        ASSERT_EQ(memcpy_s(&patched, sizeof(patched), reinterpret_cast<void *>(owner->GetText()),
                          sizeof(patched)), EOK);
        auto child = TaggedArray::Cast(JSTaggedValue(patched).GetTaggedObject())->Get(thread, 0);
        ASSERT_TRUE(child.IsTaggedArray());
        EXPECT_EQ(TaggedArray::Cast(child.GetTaggedObject())->Get(thread, 0).GetInt(), leafValue);
    }
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, GlobalCCFollowsEmbeddedTargetsFromLiveOwner)
{
    JSHandle<MachineCode> root;
    ASSERT_TRUE(NewOwner(root));
    JSHandle<MachineCode> nextOwner;
    ASSERT_TRUE(NewOwner(nextOwner));
    auto *factory = instance->GetFactory();
    auto shared = factory->NewSTaggedArray(1);
    auto leaf = factory->NewSTaggedArray(1);
    shared->Set(thread, 0, leaf.GetTaggedValue());
    ASSERT_TRUE(Install(root, nextOwner.GetTaggedValue()));
    ASSERT_TRUE(Install(nextOwner, shared.GetTaggedValue()));

    auto *sharedHeap = SharedHeap::GetInstance();
    auto *work = sharedHeap->GetGlobalCCWorkManager();
    ASSERT_FALSE(work->HasInitialized());
    TaggedObject *chain[] = {*root, *nextOwner, *shared, *leaf};
    for (auto *object : chain) {
        ASSERT_FALSE(Region::ObjectAddressToRange(object)->Test(object));
    }

    // Seed just the first owner. The mark stack must discover the full chain before remark.
    work->Initialize();
    auto *holder = work->GetHolder(MAIN_THREAD_INDEX);
    EXPECT_TRUE(Region::ObjectAddressToRange(*root)->AtomicMark(*root));
    holder->Push(*root);
    sharedHeap->GetGlobalCCMarker()->ProcessMarkStack(MAIN_THREAD_INDEX);
    work->Finish();

    for (auto *object : chain) {
        auto *region = Region::ObjectAddressToRange(object);
        EXPECT_TRUE(region->Test(object));
        region->ClearMark(object);
    }
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, InstallRoutesBothHeapsToGlobalCC)
{
    JSHandle<MachineCode> localOwner;
    ASSERT_TRUE(NewOwner(localOwner));
    JSHandle<MachineCode> sharedOwner;
    ASSERT_TRUE(NewOwner(sharedOwner));
    auto local = instance->GetFactory()->NewTaggedArray(1);
    auto shared = instance->GetFactory()->NewSTaggedArray(1);
    auto *work = SharedHeap::GetInstance()->GetGlobalCCWorkManager();
    auto &buffer = heap_->GetGlobalCCMarkingLocalBuffer();
    ASSERT_FALSE(thread->IsGlobalConcurrentMarking());
    ASSERT_FALSE(work->HasInitialized());
    ASSERT_EQ(buffer, nullptr);
    ASSERT_FALSE(Region::ObjectAddressToRange(*local)->Test(*local));
    ASSERT_FALSE(Region::ObjectAddressToRange(*shared)->Test(*shared));

    // Exercise just the installation barrier and inspect the same buffer that global remark drains.
    work->Initialize();
    thread->SetGlobalConcurrentMarking(true);
    EXPECT_TRUE(Install(localOwner, local.GetTaggedValue()));
    EXPECT_TRUE(Install(sharedOwner, shared.GetTaggedValue()));
    thread->SetGlobalConcurrentMarking(false);
    work->FlushLocalMarkingBuffer(buffer);
    std::set<TaggedObject *> queued;
    TaggedObject *object = nullptr;
    while (work->GetHolder(MAIN_THREAD_INDEX)->Pop(&object)) {
        queued.insert(object);
    }
    work->Finish();
    EXPECT_EQ(queued, (std::set<TaggedObject *> {*local, *shared}));
    Region::ObjectAddressToRange(*local)->ClearMark(*local);
    Region::ObjectAddressToRange(*shared)->ClearMark(*shared);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, InstallAfterSharedRootScan)
{
    auto *sharedHeap = SharedHeap::GetInstance();
    JSHandle<MachineCode> installedOwner;
    ASSERT_TRUE(NewOwner(installedOwner));
    JSHandle<MachineCode> lateOwner;
    ASSERT_TRUE(NewOwner(lateOwner));
    JSTaggedValue installedTarget;
    JSTaggedValue lateTarget;
    {
        EcmaHandleScope temporary(thread);
        auto *factory = instance->GetFactory();
        installedTarget = factory->NewSTaggedArray(1).GetTaggedValue();
        auto array = factory->NewSTaggedArray(1);
        auto child = factory->NewSTaggedArray(1);
        child->Set(thread, 0, JSTaggedValue(leafValue));
        array->Set(thread, 0, child.GetTaggedValue());
        lateTarget = array.GetTaggedValue();
        ASSERT_TRUE(Install(installedOwner, installedTarget));
    }
    {
        // Let the initial root scan run, but keep the daemon from starting remark.
        RuntimeLockHolder holdRemark(thread, sharedHeap->GetSuspensionRequestMutex());
        ASSERT_TRUE(sharedHeap->CheckCanTriggerConcurrentMarking(thread));
        sharedHeap->TriggerConcurrentMarking<TriggerGCType::SHARED_GC, MarkReason::OTHER>(thread);
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!thread->IsSharedConcurrentMarkingOrFinished() && std::chrono::steady_clock::now() < deadline) {
            thread->CheckSafepointIfSuspended();
            std::this_thread::yield();
        }
        ASSERT_TRUE(thread->IsSharedConcurrentMarkingOrFinished());
        ASSERT_FALSE(thread->IsConcurrentMarkingOrFinished());
        auto *existing = installedTarget.GetTaggedObject();
        EXPECT_TRUE(Region::ObjectAddressToRange(existing)->Test(existing));
        auto *target = lateTarget.GetTaggedObject();
        auto *region = Region::ObjectAddressToRange(target);
        ASSERT_FALSE(region->Test(target));
        ASSERT_TRUE(Install(lateOwner, lateTarget));
        ASSERT_TRUE(region->Test(target));
    }
    sharedHeap->WaitGCFinished(thread);
    JSTaggedType patched;
    ASSERT_EQ(memcpy_s(&patched, sizeof(patched), reinterpret_cast<void *>(lateOwner->GetText()),
                      sizeof(patched)), EOK);
    auto child = TaggedArray::Cast(JSTaggedValue(patched).GetTaggedObject())->Get(thread, 0);
    ASSERT_TRUE(child.IsTaggedArray());
    EXPECT_EQ(TaggedArray::Cast(child.GetTaggedObject())->Get(thread, 0).GetInt(), leafValue);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, GlobalGCTracesLocalCodeTarget)
{
    JSHandle<MachineCode> owner;
    ASSERT_TRUE(NewOwner(owner));
    {
        EcmaHandleScope temporary(thread);
        auto target = instance->GetFactory()->NewTaggedArray(1);
        auto child = instance->GetFactory()->NewTaggedArray(1);
        child->Set(thread, 0, JSTaggedValue(leafValue));
        target->Set(thread, 0, child);
        ASSERT_TRUE(Install(owner, target.GetTaggedValue()));
    }
    SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::GLOBAL_GC, GCReason::OTHER>(thread);
    JSTaggedType patched;
    ASSERT_EQ(memcpy_s(&patched, sizeof(patched), reinterpret_cast<void *>(owner->GetText()), sizeof(patched)), EOK);
    ASSERT_TRUE(JSTaggedValue(patched).IsTaggedArray());
    auto child = TaggedArray::Cast(JSTaggedValue(patched).GetTaggedObject())->Get(thread, 0);
    ASSERT_TRUE(child.IsTaggedArray());
    EXPECT_EQ(TaggedArray::Cast(child.GetTaggedObject())->Get(thread, 0).GetInt(), leafValue);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, GlobalGCRetiresDeadCodeBeforeReuse)
{
    auto *refs = heap_->GetEmbeddedCodeRefSet();
    for (int cycle = 0; cycle < cleanupGcCycleCount; ++cycle) {
        {
            EcmaHandleScope temporary(thread);
            JSHandle<MachineCode> owner;
            ASSERT_TRUE(NewOwner(owner));
            auto target = instance->GetFactory()->NewTaggedArray(1);
            ASSERT_TRUE(Install(owner, target.GetTaggedValue()));
            bool found = false;
            heap_->GetMachineCodeSpace()->IterateOverObjects([&owner, &found](TaggedObject *object) {
                found |= object == owner.GetObject<MachineCode>();
            });
            ASSERT_TRUE(found);
        }
        SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::GLOBAL_GC, GCReason::OTHER>(thread);
        ASSERT_TRUE(refs->IsEmpty());
    }
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, PublishedRecordLifecycle)
{
    JSHandle<MachineCode> owner;
    ASSERT_TRUE(NewOwner(owner));
    auto first = instance->GetFactory()->NewTaggedArray(1);
    auto second = instance->GetFactory()->NewTaggedArray(1);
    auto *refs = heap_->GetEmbeddedCodeRefSet();
    EXPECT_EQ(owner->GetEmbeddedCodeRefs(), nullptr);
    EXPECT_TRUE(refs->InstallOwner(thread, *owner, {}));
    EXPECT_EQ(owner->GetEmbeddedCodeRefs(), nullptr);
    EXPECT_FALSE(Install(owner, first.GetTaggedValue(), owner->GetInstructionsSize()));
    EXPECT_EQ(owner->GetEmbeddedCodeRefs(), nullptr);

    ASSERT_TRUE(Install(owner, first.GetTaggedValue()));
    auto *record = owner->GetEmbeddedCodeRefs();
    ASSERT_NE(record, nullptr);
    EXPECT_FALSE(Install(owner, second.GetTaggedValue()));
    EXPECT_EQ(owner->GetEmbeddedCodeRefs(), record);
    JSTaggedType patched;
    ASSERT_EQ(memcpy_s(&patched, sizeof(patched), reinterpret_cast<void *>(owner->GetText()), sizeof(patched)), EOK);
    EXPECT_EQ(patched, first.GetTaggedValue().GetRawData());

    // Removal is only allowed once no marker can still use the record.
    refs->RemoveOwner(*owner);
    EXPECT_EQ(owner->GetEmbeddedCodeRefs(), nullptr);
    size_t visits = 0;
    EmbeddedCodeRefSet::VisitOwnerLocalTargets(*owner, [&visits](ObjectSlot) { ++visits; });
    EXPECT_EQ(visits, 0U);
    ASSERT_TRUE(Install(owner, second.GetTaggedValue()));
    EmbeddedCodeRefSet::VisitOwnerLocalTargets(*owner, [&visits, &second](ObjectSlot slot) {
        ++visits;
        EXPECT_EQ(slot.GetTaggedValue(), second.GetTaggedValue());
    });
    EXPECT_EQ(visits, 1U);
    refs->Clear();
    EXPECT_EQ(owner->GetEmbeddedCodeRefs(), nullptr);
    EXPECT_TRUE(refs->IsEmpty());
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, ConcurrentPublicationAndTableGrowth)
{
    IgnoreGCScope noGC(heap_);
    constexpr size_t ownerCount = 512;
    std::vector<JSHandle<MachineCode>> owners;
    owners.reserve(ownerCount);
    for (size_t i = 0; i < ownerCount; ++i) {
        owners.emplace_back();
        ASSERT_TRUE(NewOwner(owners.back()));
    }
    auto target = instance->GetFactory()->NewTaggedArray(1);
    const JSTaggedType expected = target.GetTaggedValue().GetRawData();
    std::atomic<bool> started{false};
    std::atomic<bool> finished{false};
    bool invalid = false;
    size_t visits = 0;
    auto checkTarget = [expected, &invalid, &visits](ObjectSlot slot) {
        invalid |= slot.GetTaggedValue().GetRawData() != expected;
        ++visits;
    };
    auto scan = [&owners, &checkTarget]() {
        for (const auto &owner : owners) {
            EmbeddedCodeRefSet::VisitOwnerLocalTargets(*owner, checkTarget);
        }
    };
    std::thread marker([&started, &finished, &scan]() {
        started.store(true, std::memory_order_release);
        while (!finished.load(std::memory_order_acquire)) {
            scan();
        }
        scan();
    });
    while (!started.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    for (const auto &owner : owners) {
        // Publication races with scanning while insertion grows/rehashes the
        // registry. Markers must only read each owner's published record.
        EXPECT_TRUE(Install(owner, target.GetTaggedValue()));
    }
    finished.store(true, std::memory_order_release);
    marker.join();
    EXPECT_FALSE(invalid);
    EXPECT_GE(visits, ownerCount);
}

HWTEST_F_L0(EmbeddedCodeRefGCTest, FullGCWeakMapDependencyChain)
{
    auto *factory = instance->GetFactory();
    JSHandle<MachineCode> root;
    ASSERT_TRUE(NewOwner(root));
    auto map = WeakLinkedHashMap::Create(thread, 8);
    auto observations = factory->NewTaggedArray(2);
    {
        EcmaHandleScope temporary(thread);
        auto firstKey = factory->NewTaggedArray(1);
        auto secondKey = factory->NewTaggedArray(1);
        JSHandle<MachineCode> firstOwner;
        ASSERT_TRUE(NewOwner(firstOwner));
        JSHandle<MachineCode> secondOwner;
        ASSERT_TRUE(NewOwner(secondOwner));
        auto leaf = factory->NewTaggedArray(1);
        leaf->Set(thread, 0, JSTaggedValue(leafValue));
        // root -> key1 -> WeakMap value (code1) -> key2 -> code2 -> leaf.
        ASSERT_TRUE(Install(root, firstKey.GetTaggedValue()));
        ASSERT_TRUE(Install(firstOwner, secondKey.GetTaggedValue()));
        ASSERT_TRUE(Install(secondOwner, leaf.GetTaggedValue()));
        auto updated = WeakLinkedHashMap::SetWeakRef(thread, map, JSHandle<JSTaggedValue>(firstKey),
                                                     JSHandle<JSTaggedValue>(firstOwner));
        // The preallocated map must stay rooted by the outer handle.
        ASSERT_EQ(*map, *updated);
        updated = WeakLinkedHashMap::SetWeakRef(thread, map, JSHandle<JSTaggedValue>(secondKey),
                                                JSHandle<JSTaggedValue>(secondOwner));
        ASSERT_EQ(*map, *updated);
        auto weakLeaf = leaf.GetTaggedValue();
        weakLeaf.CreateWeakRef();
        observations->Set(thread, 0, weakLeaf);

        ASSERT_NO_FATAL_FAILURE(AddUnreachableWeakMapCycle(map, observations));
    }
    for (int cycle = 0; cycle < gcCycleCount; ++cycle) {
        heap_->CollectGarbage(TriggerGCType::FULL_GC);
        auto weakLeaf = observations->Get(thread, 0);
        ASSERT_TRUE(weakLeaf.IsWeak());
        EXPECT_EQ(TaggedArray::Cast(weakLeaf.GetTaggedWeakRef())->Get(thread, 0).GetInt(), leafValue);
#if ENABLE_MEMORY_OPTIMIZATION
        EXPECT_TRUE(observations->Get(thread, 1).IsUndefined());
        EXPECT_EQ(map->NumberOfElements(), 2);
#endif
    }
}
}  // namespace panda::test
