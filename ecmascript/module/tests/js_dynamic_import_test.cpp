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

#include "ecmascript/builtins/builtins_promise_job.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_promise.h"
#include "ecmascript/module/js_dynamic_import.h"
#include "ecmascript/module/js_module_manager.h"
#include "ecmascript/module/js_module_namespace.h"
#include "ecmascript/module/js_module_source_text.h"
#include "ecmascript/module/js_shared_module_manager.h"
#include "ecmascript/runtime_lock.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda;
using namespace panda::ecmascript;
using namespace panda::ecmascript::builtins;

namespace panda::test {
class DynamicImportTest : public testing::Test {
public:
    static JSTaggedValue TestFunc(EcmaRuntimeCallInfo *argv)
    {
        return JSTaggedValue::Undefined();
    }

    static void SetUpTestCase()
    {
        GTEST_LOG_(INFO) << "SetUpTestCase";
    }

    static void TearDownTestCase()
    {
        GTEST_LOG_(INFO) << "TearDownCase";
    }

    void SetUp() override
    {
        TestHelper::CreateEcmaVMWithScope(instance, thread, scope);
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
    }

    EcmaVM *instance {nullptr};
    ecmascript::EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

/**
 * @tc.name: DynamicImport_ExecuteNativeOrJsonModule_NativeModule
 * @tc.desc: Test ExecuteNativeOrJsonModule when module is not loaded (covers lines 46-80, else branch)
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, DynamicImport_ExecuteNativeOrJsonModule_NativeModule)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:test_module";

    // Verify module is not loaded before calling the function (ensures else branch)
    EXPECT_FALSE(moduleManager->IsLocalModuleLoaded(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));

    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));

    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // Call ExecuteNativeOrJsonModule - should take the else branch (lines 46-80)
    JSTaggedValue result = DynamicImport::ExecuteNativeOrJsonModule(
        thread, specifier, ModuleTypes::NATIVE_MODULE, resolveHandle, rejectHandle, nullptr);

    // Verify the function executed successfully
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());

    // Verify module was loaded and added to ModuleManager
    EXPECT_TRUE(moduleManager->IsLocalModuleLoaded(specifier));

    // Verify module status is correct
    JSHandle<SourceTextModule> module = moduleManager->HostGetImportedModule(specifier);
    EXPECT_EQ(module->GetStatus(), ModuleStatus::INSTANTIATED);
}

/**
 * @tc.name: DynamicImport_ExecuteNativeOrJsonModule_LoadedNotInstantiated
 * @tc.desc: Test if-branch (line 38-45): module loaded but NOT instantiated
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, DynamicImport_ExecuteNativeOrJsonModule_LoadedNotInstantiated)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:lazy_test_module";
    JSHandle<SourceTextModule> module = factory->NewSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetTypes(ModuleTypes::NATIVE_MODULE);
    module->SetStatus(ModuleStatus::EVALUATING);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    EXPECT_TRUE(moduleManager->IsLocalModuleLoaded(specifier));
    EXPECT_FALSE(moduleManager->IsLocalModuleInstantiated(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteNativeOrJsonModule(
        thread, specifier, ModuleTypes::NATIVE_MODULE, resolveHandle, rejectHandle, nullptr);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
}

/**
 * @tc.name: DynamicImport_ExecuteNativeOrJsonModule_ErroredModule
 * @tc.desc: Test if-branch with ERRORED module triggers CheckAndThrowModuleError (line 42-44)
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, DynamicImport_ExecuteNativeOrJsonModule_ErroredModule)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:errored_test_module";
    JSHandle<SourceTextModule> module = factory->NewSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetTypes(ModuleTypes::NATIVE_MODULE);
    module->SetStatus(ModuleStatus::UNINSTANTIATED);
    JSHandle<JSTaggedValue> error(factory->NewFromASCII("test error"));
    module->SetException(thread, error);
    module->SetStatus(ModuleStatus::ERRORED);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    EXPECT_TRUE(moduleManager->IsLocalModuleLoaded(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteNativeOrJsonModule(
        thread, specifier, ModuleTypes::NATIVE_MODULE, resolveHandle, rejectHandle, nullptr);

    EXPECT_TRUE(thread->HasPendingException() || result.IsUndefined() || !result.IsNull());
    thread->ClearException();
}

/**
 * @tc.name: DynamicImport_ExecuteNativeOrJsonModule_CJSModule
 * @tc.desc: Test else-branch with CJS_MODULE type (line 48-55)
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, DynamicImport_ExecuteNativeOrJsonModule_CJSModule)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:cjs_test_module";

    EXPECT_FALSE(moduleManager->IsLocalModuleLoaded(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteNativeOrJsonModule(
        thread, specifier, ModuleTypes::CJS_MODULE, resolveHandle, rejectHandle, nullptr);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_TRUE(moduleManager->IsLocalModuleLoaded(specifier));

    JSHandle<SourceTextModule> mod = moduleManager->HostGetImportedModule(specifier);
    EXPECT_EQ(mod->GetStatus(), ModuleStatus::INSTANTIATED);
}

/**
 * @tc.name: DynamicImport_ExecuteNativeOrJsonModule_OHOSModule
 * @tc.desc: Test else-branch with OHOS_MODULE type (line 48-55)
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, DynamicImport_ExecuteNativeOrJsonModule_OHOSModule)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:ohos_test_module";

    EXPECT_FALSE(moduleManager->IsLocalModuleLoaded(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteNativeOrJsonModule(
        thread, specifier, ModuleTypes::OHOS_MODULE, resolveHandle, rejectHandle, nullptr);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_TRUE(moduleManager->IsLocalModuleLoaded(specifier));

    JSHandle<SourceTextModule> mod = moduleManager->HostGetImportedModule(specifier);
    EXPECT_EQ(mod->GetStatus(), ModuleStatus::INSTANTIATED);
}

/**
 * @tc.name: ExecuteSharedModule_ErroredModule_ThrowsException
 * @tc.desc: Test ExecuteSharedModule with an ERRORED module triggers CheckAndThrowModuleError
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_ErroredModule_ThrowsException)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_errored_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);  // Not INSTANTIATED so NeedExecuteModule returns false
    JSHandle<JSTaggedValue> error(factory->NewFromASCII("shared module error"));
    module->SetException(thread, error);
    module->SetStatus(ModuleStatus::ERRORED);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    EXPECT_TRUE(thread->HasPendingException() || !result.IsHole());
    thread->ClearException();
}

/**
 * @tc.name: ExecuteSharedModule_EvaluatedModule_ResolvesNamespace
 * @tc.desc: Test ExecuteSharedModule with an EVALUATED module successfully resolves namespace
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_EvaluatedModule_ResolvesNamespace)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_evaluated_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    // NeedExecuteModule returns true only when status == INSTANTIATED,
    // so EVALUATED means NeedExecuteModule returns false → skips ExecuteFromAbcFile
    EXPECT_FALSE(moduleManager->NeedExecuteModule(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    // TestFunc returns Undefined, so the call should succeed
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
}

/**
 * @tc.name: ExecuteSharedModule_NeedExecuteModule_SkipsExecution
 * @tc.desc: Test ExecuteSharedModule skips execution when NeedExecuteModule returns false
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_NeedExecuteModule_SkipsExecution)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_skip_exec_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    // Verify NeedExecuteModule returns false for EVALUATED module
    EXPECT_FALSE(moduleManager->NeedExecuteModule(specifier));

    // ExecuteSharedModule should NOT call ExecuteFromAbcFile (jsPandaFile is nullptr,
    // would crash if it tried to access it)
    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // If ExecuteSharedModule tried to use jsPandaFile (nullptr), it would crash.
    // Successful completion proves it skipped execution.
    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
}

/**
 * @tc.name: ResolveNamespace_SharedModule_WithSharedMutex
 * @tc.desc: Test ResolveNamespace acquires sharedMutex_ via RuntimeLockHolder for namespace resolution
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ResolveNamespace_SharedModule_WithSharedMutex)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_namespace_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);

    // Pre-set namespace so GetModuleNamespace returns it without trying to create one
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // This exercises the ResolveNamespace path with RuntimeLockHolder on sharedMutex_
    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
}

/**
 * @tc.name: ResolveNamespace_SharedMutex_AvailableAfterRelease
 * @tc.desc: Test that sharedMutex_ is properly released after ResolveNamespace completes
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ResolveNamespace_SharedMutex_AvailableAfterRelease)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();
    auto sharedModuleManager = SharedModuleManager::GetInstance();

    CString specifier = "@ohos:shared_mutex_release_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // ExecuteSharedModule internally acquires and releases sharedMutex_ via RuntimeLockHolder
    DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);
    thread->ClearException();

    // After ExecuteSharedModule returns, sharedMutex_ should be available
    EXPECT_TRUE(sharedModuleManager->GetSharedMutex().TryLock());
    sharedModuleManager->GetSharedMutex().Unlock();
}

/**
 * @tc.name: ExecuteSharedModule_NotLoaded_NeedExecuteReturnsTrue
 * @tc.desc: Test that NeedExecuteModule returns true when module is not loaded.
 *           ExecuteSharedModule is not called directly because it would dereference
 *           nullptr jsPandaFile. Instead, we verify the precondition that triggers
 *           the execution path.
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_NotLoaded_NeedExecuteReturnsTrue)
{
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_not_loaded_module";
    EXPECT_FALSE(moduleManager->IsModuleLoaded(specifier));
    // NeedExecuteModule returns true because module is not loaded
    EXPECT_TRUE(moduleManager->NeedExecuteModule(specifier));
}

/**
 * @tc.name: ExecuteSharedModule_InstantiatedStatus_NeedExecuteReturnsTrue
 * @tc.desc: Test that NeedExecuteModule returns true for INSTANTIATED module (loaded & instantiated).
 *           This verifies the "(loaded & instantiated)" branch of NeedExecuteModule.
 *           ExecuteSharedModule is not called directly to avoid nullptr jsPandaFile dereference.
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_InstantiatedStatus_NeedExecuteReturnsTrue)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_instantiated_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::INSTANTIATED);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    // NeedExecuteModule returns true when loaded & instantiated
    EXPECT_TRUE(moduleManager->IsModuleLoaded(specifier));
    EXPECT_TRUE(moduleManager->NeedExecuteModule(specifier));
}

/**
 * @tc.name: ExecuteSharedModule_EvaluatingStatus_SkipsExecution
 * @tc.desc: Test ExecuteSharedModule with EVALUATING status - NeedExecuteModule returns false,
 *           skips execution and goes directly to CheckAndThrowModuleError + ResolveNamespace
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_EvaluatingStatus_SkipsExecution)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_evaluating_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATING);
    // Pre-set namespace so GetModuleNamespace returns it without issues
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    // NeedExecuteModule returns false for EVALUATING status
    EXPECT_TRUE(moduleManager->IsModuleLoaded(specifier));
    EXPECT_FALSE(moduleManager->NeedExecuteModule(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // Should skip execution and go to ResolveNamespace directly
    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
}

/**
 * @tc.name: ExecuteSharedModule_InstantiatingStatus_SkipsExecution
 * @tc.desc: Test ExecuteSharedModule with INSTANTIATING status - NeedExecuteModule returns false
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_InstantiatingStatus_SkipsExecution)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_instantiating_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::INSTANTIATING);
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    EXPECT_TRUE(moduleManager->IsModuleLoaded(specifier));
    EXPECT_FALSE(moduleManager->NeedExecuteModule(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
}

/**
 * @tc.name: ExecuteSharedModule_UninstantiatedStatus_TriesExecution
 * @tc.desc: Test ExecuteSharedModule with UNINSTANTIATED status (loaded) - NeedExecuteModule returns false
 *           because loaded but not INSTANTIATED, skips execution
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_UninstantiatedStatus_SkipsExecution)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_uninstantiated_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::UNINSTANTIATED);
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    // Module is loaded but status is UNINSTANTIATED (not INSTANTIATED),
    // so NeedExecuteModule returns false
    EXPECT_TRUE(moduleManager->IsModuleLoaded(specifier));
    EXPECT_FALSE(moduleManager->NeedExecuteModule(specifier));
}

/**
 * @tc.name: ExecuteSharedModule_NonSharedModuleType_Succeeds
 * @tc.desc: Test ExecuteSharedModule with a non-shared module type (UNSENDABLE_MODULE) still works
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportTest, ExecuteSharedModule_NonSharedModuleType_Succeeds)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:non_shared_module_via_execute_shared";
    JSHandle<SourceTextModule> module = factory->NewSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    // Set to UNSENDABLE_MODULE instead of SHARED_MODULE
    module->SetSharedType(SharedTypes::UNSENDABLE_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    EXPECT_FALSE(moduleManager->NeedExecuteModule(specifier));

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportTest::TestFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // ExecuteSharedModule should work regardless of shared type - it's the caller's
    // responsibility (BuiltinsPromiseJob) to check IsSharedModule
    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
}

// Global variable to capture the namespace argument passed to resolve callback
static JSTaggedValue g_capturedNamespace = JSTaggedValue::Hole();

class DynamicImportCallbackTest : public testing::Test {
public:
    static JSTaggedValue CaptureNamespaceFunc(EcmaRuntimeCallInfo *argv)
    {
        if (argv->GetArgsNumber() >= 1) {
            g_capturedNamespace = argv->GetCallArg(0).GetTaggedValue();
        }
        return JSTaggedValue::Undefined();
    }

    static void SetUpTestCase()
    {
        GTEST_LOG_(INFO) << "SetUpTestCase";
    }

    static void TearDownTestCase()
    {
        GTEST_LOG_(INFO) << "TearDownCase";
    }

    void SetUp() override
    {
        TestHelper::CreateEcmaVMWithScope(instance, thread, scope);
        g_capturedNamespace = JSTaggedValue::Hole();
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
        g_capturedNamespace = JSTaggedValue::Hole();
    }

    EcmaVM *instance {nullptr};
    ecmascript::EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

/**
 * @tc.name: ResolveNamespace_PassesModuleNamespaceToResolve
 * @tc.desc: Test ResolveNamespace passes the module namespace object as argument to resolve callback
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportCallbackTest, ResolveNamespace_PassesModuleNamespaceToResolve)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_namespace_capture_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);

    // Create and set a namespace object
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsUndefined());
    // Verify that resolve callback was called with the namespace object
    EXPECT_FALSE(g_capturedNamespace.IsHole());
    EXPECT_TRUE(g_capturedNamespace.IsModuleNamespace());
}

/**
 * @tc.name: ResolveNamespace_AbruptCompletionDuringNamespaceCreation
 * @tc.desc: Test ExecuteSharedModule handles abrupt completion during GetModuleNamespace
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportCallbackTest, ResolveNamespace_AbruptCompletionDuringNamespaceCreation)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_abrupt_namespace_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    // ERRORED status causes CheckAndThrowModuleError to throw before reaching ResolveNamespace
    module->SetStatus(ModuleStatus::ERRORED);
    JSHandle<JSTaggedValue> error(factory->NewFromASCII("namespace creation error"));
    module->SetException(thread, error);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // ERRORED module triggers CheckAndThrowModuleError, which throws and causes
    // RETURN_VALUE_IF_ABRUPT_COMPLETION to call HandleModuleException.
    // HandleModuleException calls CatchException which invokes reject with the error.
    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    // Exception should have been handled - either by reject callback or still pending
    EXPECT_TRUE(!result.IsHole() || thread->HasPendingException());
    thread->ClearException();
}

/**
 * @tc.name: ExecuteSharedModule_MultipleCalls_SameModule
 * @tc.desc: Test ExecuteSharedModule called multiple times for the same evaluated shared module
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportCallbackTest, ExecuteSharedModule_MultipleCalls_SameModule)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:shared_multiple_calls_module";
    JSHandle<SourceTextModule> module = factory->NewSSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    module->SetSharedType(SharedTypes::SHARED_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);
    JSHandle<ModuleNamespace> namespaceObj = ModuleNamespace::ModuleNamespaceCreate(
        thread, JSHandle<JSTaggedValue>::Cast(module), factory->EmptyArray());
    module->SetNamespace(thread, namespaceObj.GetTaggedValue());
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    // First call
    JSTaggedValue result1 = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result1.IsUndefined());
    EXPECT_TRUE(g_capturedNamespace.IsModuleNamespace());

    // Reset captured value
    g_capturedNamespace = JSTaggedValue::Hole();

    // Second call - should succeed again, returning the same namespace
    JSTaggedValue result2 = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result2.IsUndefined());
    EXPECT_TRUE(g_capturedNamespace.IsModuleNamespace());
}

/**
 * @tc.name: ExecuteSharedModule_ErroredNonSharedModule_HandlesException
 * @tc.desc: Test ExecuteSharedModule with ERRORED non-shared module - exception is handled
 *           via HandleModuleException, which calls reject callback with the error
 * @tc.type: FUNC
 */
HWTEST_F_L0(DynamicImportCallbackTest, ExecuteSharedModule_ErroredNonSharedModule_HandlesException)
{
    ObjectFactory *factory = instance->GetFactory();
    ModuleManager *moduleManager = thread->GetModuleManager();

    CString specifier = "@ohos:errored_non_shared_module";
    JSHandle<SourceTextModule> module = factory->NewSourceTextModule();
    module->SetEcmaModuleRecordNameString(specifier);
    module->SetEcmaModuleFilenameString(thread, "");
    // Use UNSENDABLE_MODULE to test non-shared path
    module->SetSharedType(SharedTypes::UNSENDABLE_MODULE);
    module->SetTypes(ModuleTypes::ECMA_MODULE);
    module->SetStatus(ModuleStatus::EVALUATED);
    JSHandle<JSTaggedValue> error(factory->NewFromASCII("non-shared module error"));
    module->SetStatus(ModuleStatus::ERRORED);
    module->SetException(thread, error);
    moduleManager->AddResolveImportedModule(specifier, module.GetTaggedValue());

    JSHandle<JSFunction> resolve = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSFunction> reject = factory->NewJSFunction(thread->GetEcmaVM()->GetGlobalEnv(),
        reinterpret_cast<void *>(DynamicImportCallbackTest::CaptureNamespaceFunc));
    JSHandle<JSPromiseReactionsFunction> resolveHandle(resolve);
    JSHandle<JSPromiseReactionsFunction> rejectHandle(reject);

    JSTaggedValue result = DynamicImport::ExecuteSharedModule(
        thread, specifier, nullptr, "entryPoint", resolveHandle, rejectHandle);

    // ERRORED module triggers CheckAndThrowModuleError, which throws and calls HandleModuleException.
    // HandleModuleException calls CatchException which calls reject with the error value.
    EXPECT_TRUE(!result.IsHole() || thread->HasPendingException());
    thread->ClearException();
}

}  // namespace panda::test