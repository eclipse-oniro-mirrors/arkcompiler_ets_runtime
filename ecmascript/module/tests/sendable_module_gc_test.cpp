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

#include "ecmascript/ecma_handle_scope.h"
#include "ecmascript/module/js_shared_module.h"

#include "ecmascript/ecma_vm.h"
#include "ecmascript/mem/heap.h"
#include "ecmascript/module/js_module_manager.h"
#include "ecmascript/module/js_module_source_text.h"
#include "ecmascript/module/js_shared_module_manager.h"
#include "ecmascript/runtime.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda;
using namespace panda::ecmascript;

namespace panda::test {

class SendableModuleGcTest : public testing::Test {
public:
    static void SetUpTestCase() { GTEST_LOG_(INFO) << "SetUpTestCase"; }

    static void TearDownTestCase() { GTEST_LOG_(INFO) << "TearDownCase"; }

    void SetUp() override { TestHelper::CreateEcmaVMWithScope(instance, thread, scope); }

    void TearDown() override { TestHelper::DestroyEcmaVMWithScope(instance, scope); }

    EcmaVM *instance {nullptr};
    ecmascript::EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

/**
 * @tc.name: SendableModuleGcTest_NativeFieldHelpers
 * @tc.desc: Test Extract/ReleaseSharedModuleNativeFields helpers: extract nulls fields
 *   (idempotent), release frees raw pointers per build config, null-safe.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, NativeFieldHelpers)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<SourceTextModule> sModule = factory->NewSSourceTextModule();
    sModule->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
#if ENABLE_MODULE_MEMORY_OPTIMIZATION
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
    size_t storageSize = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
#endif
    sModule->SetEcmaSharedModuleFilenameString("sendable_module_gc_helper.abc");
    bool *lazyArray = new bool[2] {false, false};
    sModule->SetLazyImportArray(lazyArray);
    CString recordName = "sendable_module_gc_helper_record";
    sModule->SetEcmaModuleRecordNameString(recordName);

    // First extract returns the raw pointers and nulls the fields.
    auto fields = sModule->ExtractSharedModuleNativeFields();
    EXPECT_EQ(fields.lazyImportArray, lazyArray);
    EXPECT_NE(fields.filename, nullptr);
    EXPECT_NE(fields.recordName, nullptr);
    EXPECT_EQ(sModule->GetEcmaModuleFilename(), 0U);
    EXPECT_EQ(sModule->GetLazyImportStatusArray(), nullptr);
    EXPECT_EQ(sModule->GetEcmaModuleRecordNameString(), "");

    // Second extract returns all nulls.
    auto fieldsAgain = sModule->ExtractSharedModuleNativeFields();
    EXPECT_EQ(fieldsAgain.lazyImportArray, nullptr);
    EXPECT_EQ(fieldsAgain.filename, nullptr);
    EXPECT_EQ(fieldsAgain.recordName, nullptr);

    // Release frees the extracted pointers.
    SourceTextModule::ReleaseSharedModuleNativeFields(fields);
#if ENABLE_MODULE_MEMORY_OPTIMIZATION
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageSize);
#endif

    // Release is null-safe.
    SourceTextModule::ReleaseSharedModuleNativeFields(SourceTextModule::NativeFields {});
}

/**
 * @tc.name: SendableModuleGcTest.SendableFuncModuleGcCallbackOnCollect
 * @tc.desc: AC-1.1: an unreachable sendable func module is detected during SharedGC;
 *   its native fields are extracted before sweep and released after GC, exactly once.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SendableFuncModuleGcCallbackOnCollect)
{
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
    size_t storageSize = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    {
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> sModule = factory->NewSSourceTextModule();
        sModule->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
        sModule->SetEcmaSharedModuleFilenameString("sendable_module_gc_dead.abc");
        sModule->SetLazyImportArray(new bool[2] {false, false});
        sModule->SetEcmaModuleRecordNameString("sendable_module_gc_dead_record");
        sHeap->PushToSendableModuleList(sModule.GetTaggedValue());
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), 1U);
    } // innerScope closes: module unreachable
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), 0U);
    // Filename storage restored.
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageSize);
}

/**
 * @tc.name: SendableModuleGcTest.SendableFuncModuleGcCallbackAliveFuncGuard
 * @tc.desc: AC-1.2: a module still referenced by a live handle (as a live jsFunction would)
 *   survives SharedGC: no cleanup happens while it is reachable; once the reference is
 *   dropped, the next SharedGC reaps it.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SendableFuncModuleGcCallbackAliveFuncGuard)
{
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
    size_t storageSize = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    {
        // Live handle keeps the module alive.
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> sModule = factory->NewSSourceTextModule();
        sModule->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
        sModule->SetEcmaSharedModuleFilenameString("sendable_module_gc_alive.abc");
        sModule->SetLazyImportArray(new bool[2] {false, false});
        sHeap->PushToSendableModuleList(sModule.GetTaggedValue());

        sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), 1U);
        EXPECT_EQ(sModule->GetEcmaModuleFilenameString(), "sendable_module_gc_alive.abc");
    } // innerScope closes
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), 0U);
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageSize);
}
/**
 * @tc.name: SendableModuleGcTest.SendableFuncModuleGcCallbackAfterExplicitDestroy
 * @tc.desc: AC-1.3: a module already cleaned by the explicit path (NativeObjDestroy, which runs
 *   DestroySharedModuleCNativeFields) must not be double-released when GC later reaps it:
 *   extraction finds null fields, nothing is queued. The explicit path only owns
 *   lazyImportArray/filename: recordName survives it and is released by the GC path instead.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SendableFuncModuleGcCallbackAfterExplicitDestroy)
{
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
    size_t storageSize = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    CString recordName = "sendable_module_gc_explicit";
    {
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> sModule = factory->NewSSourceTextModule();
        sModule->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
        sModule->SetEcmaSharedModuleFilenameString("sendable_module_gc_explicit.abc");
        sModule->SetLazyImportArray(new bool[2] {false, false});
        sModule->SetEcmaModuleRecordNameString(recordName);
        thread->GetModuleManager()->AddSendableModuleToCache(recordName, sModule.GetTaggedValue());
        sHeap->PushToSendableModuleList(sModule.GetTaggedValue());
        // Explicit path: NativeObjDestroy runs DestroySharedModuleCNativeFields.
        thread->GetModuleManager()->NativeObjDestroy();
        EXPECT_NE(sModule->GetEcmaModuleFilename(), 0U);
        EXPECT_EQ(sModule->GetLazyImportStatusArray(), nullptr);
        // recordName survives the explicit path.
        EXPECT_EQ(sModule->GetEcmaModuleRecordNameString(), recordName);
        // Drop the strong cache: module becomes unreachable.
        thread->GetModuleManager()->ClearSendableModulesForTest();
    }
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), 0U);
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageSize);
}

/**
 * @tc.name: SendableModuleGcTest.SendableFuncModuleCacheResidentAcrossGC
 * @tc.desc: AC-2.1: while the VM is alive, resolvedSendableModules_ keeps the module strongly
 *   rooted across repeated compacting SharedGCs; the cache keeps returning that module (handle
 *   slots are updated on forwarding, so both reads happen post-GC).
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SendableFuncModuleCacheResidentAcrossGC)
{
    ObjectFactory *factory = instance->GetFactory();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    ModuleManager *moduleManager = thread->GetModuleManager();
    JSHandle<SourceTextModule> localModule = factory->NewSourceTextModule();
    CString recordName = "sendable_module_gc_resident_src";
    localModule->SetEcmaModuleRecordNameString(recordName);

    JSHandle<JSTaggedValue> sendable = moduleManager->GenerateSendableFuncModule(
        JSHandle<JSTaggedValue>::Cast(localModule));
    ASSERT_TRUE(sendable->IsSourceTextModule());
    for (int i = 0; i < 2; i++) {
        sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
        // Cache hit after compacting GC.
        JSHandle<JSTaggedValue> again = moduleManager->GenerateSendableFuncModule(
            JSHandle<JSTaggedValue>::Cast(localModule));
        EXPECT_TRUE(again->IsSourceTextModule());
        EXPECT_EQ(again.GetTaggedValue(), sendable.GetTaggedValue());
    }
    EXPECT_TRUE(moduleManager->TryGetSendableModule(recordName)->IsSourceTextModule());
}

/**
 * @tc.name: SendableModuleGcTest.SendableFuncModuleAutoRegistered
 * @tc.desc: GenerateSendableFuncModule registers the newly created module in the weak list:
 *   after the module cache is cleared (VM teardown simulation) and references drop, SharedGC
 *   reaps the module and releases its native fields.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SendableFuncModuleAutoRegistered)
{
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
    size_t storageSize = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    {
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> localModule = factory->NewSourceTextModule();
        CString recordName = "sendable_module_gc_auto_src";
        localModule->SetEcmaModuleRecordNameString(recordName);
        ModuleManager *moduleManager = thread->GetModuleManager();
        JSHandle<JSTaggedValue> sendable = moduleManager->GenerateSendableFuncModule(
            JSHandle<JSTaggedValue>::Cast(localModule));
        ASSERT_TRUE(sendable->IsSourceTextModule());
        SourceTextModule *sModule = SourceTextModule::Cast(sendable->GetTaggedObject());
        sModule->SetEcmaSharedModuleFilenameString("sendable_module_gc_auto.abc");
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), 1U);
        // Simulate VM teardown.
        moduleManager->ClearSendableModulesForTest();
    }
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), 0U);
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageSize);
}
/**
 * @tc.name: SendableModuleGcTest.SendableFuncModuleGcCallbackOncePerModule
 * @tc.desc: AC-1.4 (idempotence half): even if a module is (erroneously) registered twice in
 *   the weak list, its native fields are released exactly once: the first dead-entry
 *   extraction nulls the fields, the second finds nulls and queues nothing.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SendableFuncModuleGcCallbackOncePerModule)
{
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
    size_t storageSize = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    {
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> sModule = factory->NewSSourceTextModule();
        sModule->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
        sModule->SetEcmaSharedModuleFilenameString("sendable_module_gc_twice.abc");
        sModule->SetLazyImportArray(new bool[2] {false, false});
        // Simulate an abnormal double registration.
        sHeap->PushToSendableModuleList(sModule.GetTaggedValue());
        sHeap->PushToSendableModuleList(sModule.GetTaggedValue());
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), 2U);
    }
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    // Both entries removed, storage restored exactly once.
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), 0U);
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageSize);
}

/**
 * @tc.name: SendableModuleGcTest.TwoModulesTwoCallbacks
 * @tc.desc: AC-1.4 (per-module granularity): two distinct modules are reaped in the same GC
 *   and each one's native fields are released (storage count drops by exactly two).
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, TwoModulesTwoCallbacks)
{
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
    size_t storageSize = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
    SharedHeap *sHeap = SharedHeap::GetInstance();
    {
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> moduleA = factory->NewSSourceTextModule();
        moduleA->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
        moduleA->SetEcmaSharedModuleFilenameString("sendable_module_gc_a.abc");
        moduleA->SetLazyImportArray(new bool[2] {false, false});
        JSHandle<SourceTextModule> moduleB = factory->NewSSourceTextModule();
        moduleB->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
        moduleB->SetEcmaSharedModuleFilenameString("sendable_module_gc_b.abc");
        moduleB->SetLazyImportArray(new bool[2] {false, false});
        sHeap->PushToSendableModuleList(moduleA.GetTaggedValue());
        sHeap->PushToSendableModuleList(moduleB.GetTaggedValue());
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), 2U);
    }
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), 0U);
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageSize);
}

/**
 * @tc.name: SendableModuleGcTest.SharedModuleNativeFieldsDeferredOnNativeObjDestroy
 * @tc.desc: Regression for the cross-thread crash: a shared module still cached in the
 *   resolving VM's resolvedModules_ (the temporary window before transfer, see
 *   ResolveSharedImportedModuleWithMerge) must NOT have its recordName destroyed when
 *   that VM tears down — another thread may hold the very module (sendable function
 *   Module slot) and keeps reading its name. Same split as the sendable func module:
 *   lazy array and filename are released by the explicit teardown path, recordName is
 *   released by the SharedGC deferred path (creation-time weak registration) only
 *   once the module is truly unreachable. Teardown itself must not push the module
 *   into the weak list again (no duplicate registration).
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SharedModuleNativeFieldsDeferredOnNativeObjDestroy)
{
    SharedModuleManager *sharedModuleManager = SharedModuleManager::GetInstance();
#if ENABLE_MODULE_MEMORY_OPTIMIZATION
    size_t storageBaseline = sharedModuleManager->GetModuleFilenameStorageSizeForTest();
#endif
    SharedHeap *sHeap = SharedHeap::GetInstance();
    size_t listBaseline = sHeap->GetSendableModuleListSize();
    ModuleManager *moduleManager = thread->GetModuleManager();
    CString recordName = "shared_module_deferred_record";
    {
        // The live handle models thread B holding the shared module through a
        // sendable function's Module slot while thread A tears down.
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> sharedModule = factory->NewSSourceTextModule();
        sharedModule->SetSharedType(SharedTypes::SHARED_MODULE);
        sharedModule->SetEcmaSharedModuleFilenameString("shared_module_deferred.abc");
        sharedModule->SetLazyImportArray(new bool[2] {false, false});
        sharedModule->SetEcmaModuleRecordNameString(recordName);
        // Creation-time weak registration, as ParseSharedModule does for real
        // shared modules (the only registration point; teardown never re-pushes).
        sHeap->PushToSendableModuleList(sharedModule.GetTaggedValue());
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline + 1U);
        // Temporary window: resolved but not yet transferred to the process-wide table.
        moduleManager->AddResolveImportedModule(recordName, sharedModule.GetTaggedValue());
 
        // Thread A teardown. Before the fix this deleted recordName while thread B
        // could still read it (dangling/empty name -> crash).
        moduleManager->NativeObjDestroy();
 
        // Lazy array and filename are released immediately (explicit path); the
        // filename storage refcount drops back at once.
        EXPECT_NE(sharedModule->GetEcmaModuleFilenameString(), "");
        EXPECT_EQ(sharedModule->GetLazyImportStatusArray(), nullptr);
#if ENABLE_MODULE_MEMORY_OPTIMIZATION
        EXPECT_NE(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageBaseline);
#endif
        // recordName survives teardown for cross-thread readers.
        EXPECT_EQ(sharedModule->GetEcmaModuleRecordNameString(), recordName);
        // No duplicate registration: teardown did not push the module again.
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline + 1U);
 
        // A live holder keeps the module (and its deferred recordName) alive across SharedGC.
        sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline + 1U);
        EXPECT_EQ(sharedModule->GetEcmaModuleRecordNameString(), recordName);
 
        // The resolving VM drops its map entry (module was never transferred).
        moduleManager->ClearResolvedModules();
    } // innerScope closes: no holder left, module unreachable
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    // Reaped: weak entry drained, recordName released exactly once.
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline);
#if ENABLE_MODULE_MEMORY_OPTIMIZATION
    EXPECT_EQ(sharedModuleManager->GetModuleFilenameStorageSizeForTest(), storageBaseline);
#endif
}
 
/**
 * @tc.name: SendableModuleGcTest.LocalModuleStillDestroyedOnNativeObjDestroy
 * @tc.desc: Unshared local-heap modules have no cross-thread holders: VM teardown keeps
 *   destroying their native fields immediately (behavior unchanged by the deferred
 *   release, which only applies to SHARED_MODULE).
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, LocalModuleStillDestroyedOnNativeObjDestroy)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<SourceTextModule> localModule = factory->NewSourceTextModule();
    localModule->SetEcmaModuleFilenameString(thread, "local_module_teardown.abc");
    CString recordName = "local_module_teardown_record";
    localModule->SetEcmaModuleRecordNameString(recordName);
    ModuleManager *moduleManager = thread->GetModuleManager();
    moduleManager->AddResolveImportedModule(recordName, localModule.GetTaggedValue());
 
    moduleManager->NativeObjDestroy();
    EXPECT_EQ(localModule->GetEcmaModuleRecordNameString(), "");
    EXPECT_EQ(localModule->GetEcmaModuleFilename(), 0U);
    EXPECT_EQ(localModule->GetLazyImportStatusArray(), nullptr);
}
 
/**
 * @tc.name: SendableModuleGcTest.SendableFuncTypeModuleKeepsOriginalTeardown
 * @tc.desc: The deferred recordName release is scoped to SHARED_MODULE only. A
 *   SENDABLE_FUNCTION_MODULE reaching this path (defensive; they normally live in
 *   resolvedSendableModules_) keeps the original teardown logic: filename released
 *   via the shared storage AND recordName destroyed immediately.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SendableFuncTypeModuleKeepsOriginalTeardown)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<SourceTextModule> sFuncModule = factory->NewSSourceTextModule();
    sFuncModule->SetSharedType(SharedTypes::SENDABLE_FUNCTION_MODULE);
    sFuncModule->SetEcmaSharedModuleFilenameString("sendable_func_type_teardown.abc");
    CString recordName = "sendable_func_type_teardown_record";
    sFuncModule->SetEcmaModuleRecordNameString(recordName);
    ModuleManager *moduleManager = thread->GetModuleManager();
    moduleManager->AddResolveImportedModule(recordName, sFuncModule.GetTaggedValue());
 
    moduleManager->NativeObjDestroy();
    EXPECT_EQ(sFuncModule->GetEcmaModuleRecordNameString(), "");
    EXPECT_EQ(sFuncModule->GetEcmaModuleFilename(), 0U);
    EXPECT_EQ(sFuncModule->GetLazyImportStatusArray(), nullptr);
}
/**
 * @tc.name: SendableModuleGcTest.SharedModuleWeakEntryErasedOnTransferToGlobalTable
 * @tc.desc: When a shared module is transferred from the resolving VM's local map to
 *   the process-wide table, its weak deferred-release registration is removed at once:
 *   from then on the module is strongly rooted by the table (which never shrinks
 *   before the last VM's Destroy) and its native fields are handled by the last-VM
 *   teardown, so the stale entry would only add weak-list residency and per-GC
 *   iteration cost. The module itself keeps living normally after the erase.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, SharedModuleWeakEntryErasedOnTransferToGlobalTable)
{
    SharedHeap *sHeap = SharedHeap::GetInstance();
    size_t listBaseline = sHeap->GetSendableModuleListSize();
    CString recordName = "shared_module_transfer_erase_record";
    JSHandle<SourceTextModule> sharedModule;
    {
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        sharedModule = factory->NewSSourceTextModule();
        sharedModule->SetSharedType(SharedTypes::SHARED_MODULE);
        sharedModule->SetEcmaSharedModuleFilenameString("shared_module_transfer_erase.abc");
        sharedModule->SetEcmaModuleRecordNameString(recordName);
        sharedModule->SetStatus(ModuleStatus::EVALUATED);
        // Creation-time weak registration, as ParseSharedModule does.
        sHeap->PushToSendableModuleList(sharedModule.GetTaggedValue());
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline + 1U);
        thread->GetModuleManager()->AddResolveImportedModule(recordName, sharedModule.GetTaggedValue());
 
        // Local -> process-wide table transfer erases the weak entry immediately.
        ASSERT_TRUE(SharedModuleManager::GetInstance()->TransferFromLocalToSharedModuleMap(
            thread, sharedModule));
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline);
 
        // The module is strongly rooted by the global table: alive across SharedGC
        // and still fully readable after the erase.
        sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline);
        EXPECT_EQ(sharedModule->GetEcmaModuleRecordNameString(), recordName);
        EXPECT_TRUE(SharedModuleManager::GetInstance()->GetSModule(
            thread, recordName).GetTaggedValue() == sharedModule.GetTaggedValue());
    }
}
 
/**
 * @tc.name: SendableModuleGcTest.LoserCloneKeepsWeakEntryAndReapedLater
 * @tc.desc: The erase is scoped to the winner only. A stale local clone discarded by
 *   CheckAndUpdateModule (a process-wide winner already exists for the record) keeps
 *   its weak entry: it becomes garbage once unreferenced and SharedGC must still reap
 *   it and release its native fields — the delayed-release guarantee for non-
 *   transferred modules is preserved.
 * @tc.type: FUNC
 */
HWTEST_F_L0(SendableModuleGcTest, LoserCloneKeepsWeakEntryAndReapedLater)
{
    SharedHeap *sHeap = SharedHeap::GetInstance();
    size_t listBaseline = sHeap->GetSendableModuleListSize();
    CString recordName = "shared_module_loser_clone_record";
    {
        // Winner: transferred to the global table (its entry erased on transfer).
        EcmaHandleScope innerScope(thread);
        ObjectFactory *factory = instance->GetFactory();
        JSHandle<SourceTextModule> winner = factory->NewSSourceTextModule();
        winner->SetSharedType(SharedTypes::SHARED_MODULE);
        winner->SetEcmaModuleRecordNameString(recordName);
        winner->SetStatus(ModuleStatus::EVALUATED);
        sHeap->PushToSendableModuleList(winner.GetTaggedValue());
        ASSERT_TRUE(SharedModuleManager::GetInstance()->TransferFromLocalToSharedModuleMap(thread, winner));
 
        // Loser clone of the same record: creation-registered and cached locally.
        JSHandle<SourceTextModule> loser = factory->NewSSourceTextModule();
        loser->SetSharedType(SharedTypes::SHARED_MODULE);
        loser->SetEcmaSharedModuleFilenameString("shared_module_loser_clone.abc");
        loser->SetLazyImportArray(new bool[2] {false, false});
        loser->SetEcmaModuleRecordNameString(recordName);
        loser->SetStatus(ModuleStatus::INSTANTIATED);
        sHeap->PushToSendableModuleList(loser.GetTaggedValue());
        thread->GetModuleManager()->AddResolveImportedModule(recordName, loser.GetTaggedValue());
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline + 1U);
 
        // CheckAndUpdateModule drops the loser from the local map and returns the
        // winner; the loser's weak entry must survive for its delayed release.
        JSHandle<SourceTextModule> resolved =
            SharedModuleManager::GetInstance()->CheckAndUpdateModule(thread, loser);
        EXPECT_TRUE(resolved.GetTaggedValue() == winner.GetTaggedValue());
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline + 1U);
 
        // Alive holder keeps the loser (and its entry) across SharedGC.
        sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
        EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline + 1U);
        EXPECT_EQ(loser->GetEcmaModuleRecordNameString(), recordName);
    } // loser handle drops: unreachable (already removed from the local map)
    sHeap->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    // Reaped exactly once: entry drained, deferred recordName released.
    EXPECT_EQ(sHeap->GetSendableModuleListSize(), listBaseline);
    // The transferred winner stays alive in the process-wide table.
    EXPECT_TRUE(SharedModuleManager::GetInstance()->GetSModule(
        thread, recordName).GetTaggedValue().IsSourceTextModule());
}
}  // namespace panda::test
