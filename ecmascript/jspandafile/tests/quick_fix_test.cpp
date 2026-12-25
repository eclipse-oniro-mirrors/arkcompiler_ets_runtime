/**
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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

#include <fstream>
#include <iterator>

#include "assembler/assembly-emitter.h"
#include "assembler/assembly-parser.h"

#include "ecmascript/jspandafile/js_pandafile.h"
#include "ecmascript/jspandafile/js_pandafile_manager.h"
#include "ecmascript/tests/test_helper.h"
#include "ecmascript/napi/include/jsnapi.h"
#include "ecmascript/patch/quick_fix_manager.h"
#include "ecmascript/jspandafile/program_object.h"
#include "ecmascript/module/js_module_manager.h"
#include "ecmascript/module/module_resolver.h"

using namespace panda::ecmascript;
using namespace panda::panda_file;
using namespace panda::pandasm;

namespace panda::test {
using Program = panda::ecmascript::Program;
class QuickFixTest : public testing::Test {
public:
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
        TestHelper::CreateEcmaVMWithScope(instance, thread, scope, false, false, false);
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope, false);
    }

    JSTaggedValue FindCachedMethod(const JSPandaFile *file, const CString &name)
    {
        auto pools = instance->FindConstpools(file);
        if (!pools.has_value()) {
            return JSTaggedValue::Hole();
        }
        for (const auto &entry : pools.value().get()) {
            if (entry.second.IsHole()) {
                continue;
            }
            auto pool = ConstantPool::Cast(entry.second.GetTaggedObject());
            for (uint32_t index = 0; index < pool->GetNumOfCacheElement(); index++) {
                JSTaggedValue cached = pool->GetObjectFromCache(thread, index);
                if (cached.IsMethod() &&
                    MethodLiteral::ParseFunctionNameToCString(file, Method::Cast(cached)->GetMethodId()) == name) {
                    return cached;
                }
            }
        }
        return JSTaggedValue::Hole();
    }

    void SetSavedJitState(const JSHandle<Method> &method, TieringDecision decision)
    {
        constexpr int32_t savedHotness = 1000000000;
        method->SetTieringDecision(decision);
        method->SetDeoptCount(Method::MAX_DEOPT_COUNT);
        method->SetHotnessCounter(savedHotness);
    }

    void CheckResetJitState(const JSHandle<Method> &method, const JSPandaFile *file)
    {
        ASSERT_EQ(method->GetJSPandaFile(thread), file);
        MethodLiteral *literal = file->FindMethodLiteral(method->GetMethodId().GetOffset());
        ASSERT_NE(literal, nullptr);
        EXPECT_EQ(MethodLiteral::ParseFunctionNameToCString(file, literal->GetMethodId()), CString("foo"));
        auto fresh = instance->GetFactory()->NewSMethod(literal, SHARED_OLD_SPACE, file);
        EXPECT_EQ(method->GetHotnessCounter(), fresh->GetHotnessCounter());
        EXPECT_EQ(method->GetTieringDecision(), TieringDecision::PENDING);
        EXPECT_EQ(method->GetDeoptCount(), 0);
        EXPECT_EQ(method->GetFunctionKind(), ecmascript::FunctionKind::ARROW_FUNCTION);
    }

    void CheckColdStart(const std::string &patchPath, const std::string &expectedVersion)
    {
        const std::string basePath = QUICKFIX_ABC_PATH "single_file/base/cold.abc";
        std::ifstream input(patchPath, std::ios::binary);
        ASSERT_TRUE(input.good());
        patchBytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        ASSERT_FALSE(patchBytes.empty());
        JSNApi::SetBundle(instance, false);
        JSNApi::EnableUserUncaughtErrorHandler(instance);
        JSNApi::RegisterQuickFixQueryFunc(instance,
            [this, basePath, patchPath](std::string base, std::string &patch, uint8_t **buffer, size_t &size) {
                if (base != basePath) {
                    return false;
                }
                queried = true;
                patch = patchPath;
                *buffer = patchBytes.data();
                size = patchBytes.size();
                return true;
            });

        ASSERT_TRUE(JSNApi::Execute(instance, basePath, "cold"));
        ASSERT_TRUE(queried);
        ASSERT_FALSE(thread->HasPendingException());
        auto global = JSNApi::GetGlobalObject(instance);
        EXPECT_EQ(global->Get(instance, "quickFixVersion")->ToString(instance)->ToString(instance), expectedVersion);
    }

    bool ExecuteColdPatch(const JSPandaFile *file, const PatchInfo &info, const CString &recordName)
    {
        return QuickFixManager::ExecuteColdPatch(thread, file, info, recordName);
    }

    PatchInfo *FindLoadedPatch(const CString &base)
    {
        auto &patches = instance->GetQuickFixManager()->methodInfos_;
        auto iter = patches.find(base);
        return iter == patches.end() ? nullptr : &iter->second;
    }

    bool HasPatchMapping(const CString &patch, const CString &base) const
    {
        const auto &files = instance->GetQuickFixManager()->patchAndBaseFileNameMap_;
        auto iter = files.find(patch);
        return iter != files.end() && iter->second == base;
    }

    void CheckColdPatchThrowFallsBackToBase();
    void CheckMissingBaseConstpool();
    void CheckInvalidSavedConstpool();

    bool queried {false};
    std::vector<uint8_t> patchBytes;
    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

void QuickFixTest::CheckColdPatchThrowFallsBackToBase()
{
    ecmascript::ThreadManagedScope managedScope(thread);
    const auto stage = thread->GetStageOfHotReload();
    ASSERT_NO_FATAL_FAILURE(CheckColdStart(QUICKFIX_ABC_PATH "single_file/throw/cold.abc", "base"));
    EXPECT_EQ(thread->GetStageOfHotReload(), stage);
    EXPECT_EQ(instance->GetStageOfColdReload(), StageOfColdReload::NOT_COLD_RELOAD);
    EXPECT_TRUE(instance->FindPatchModule("cold")->IsHole());
    auto global = JSNApi::GetGlobalObject(instance);
    EXPECT_EQ(global->Get(instance, "failedPatchVersion")->ToString(instance)->ToString(instance), "throw");
    auto module = thread->GetModuleManager()->TryGetImportedModule("cold");
    ASSERT_TRUE(module->IsSourceTextModule());
    EXPECT_EQ(JSHandle<SourceTextModule>::Cast(module)->GetEcmaModuleFilenameString(),
              CString(QUICKFIX_ABC_PATH "single_file/base/cold.abc"));
}

HWTEST_F_L0(QuickFixTest, ColdPatchThrowFallsBackToBase)
{
    CheckColdPatchThrowFallsBackToBase();
}

HWTEST_F_L0(QuickFixTest, ApplicationEntryThrowIsPropagated)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    JSNApi::SetBundle(instance, false);
    JSNApi::EnableUserUncaughtErrorHandler(instance);
    EXPECT_FALSE(JSNApi::Execute(instance, QUICKFIX_ABC_PATH "single_file/throw/cold.abc", "cold"));
    ASSERT_TRUE(thread->HasPendingException());
    auto exception = JSNApi::GetAndClearUncaughtException(instance);
    EXPECT_NE(exception->ToString(instance)->ToString(instance).find("cold patch initialization failed"),
              std::string::npos);
}

HWTEST_F_L0(QuickFixTest, ColdPatchUsesPatchedMethod)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    ASSERT_NO_FATAL_FAILURE(CheckColdStart(QUICKFIX_ABC_PATH "single_file/patch/cold.abc", "patch"));
    EXPECT_FALSE(instance->FindPatchModule("cold")->IsHole());
}

HWTEST_F_L0(QuickFixTest, ColdPatchLookupPreservesPendingException)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    ASSERT_NO_FATAL_FAILURE(CheckColdStart(QUICKFIX_ABC_PATH "single_file/patch/cold.abc", "patch"));
    auto base = JSPandaFileManager::GetInstance()->FindJSPandaFile(QUICKFIX_ABC_PATH "single_file/base/cold.abc");
    ASSERT_NE(base, nullptr);
    auto *manager = instance->GetQuickFixManager();
    const File::EntityId entry(base->GetMainMethodIndex("cold"));
    const JSTaggedValue pendingException(42);
    thread->SetException(pendingException);
    EXPECT_TRUE(manager->CheckAndGetPatch(thread, base.get(), entry).IsHole());
    EXPECT_EQ(thread->GetException(), pendingException);
    thread->ClearException();

    // A later lookup should reuse the initialized module.
    auto module = instance->FindPatchModule("cold");
    EXPECT_TRUE(manager->CheckAndGetPatch(thread, base.get(), entry).IsMethod());
    EXPECT_EQ(instance->FindPatchModule("cold").GetTaggedValue(), module.GetTaggedValue());
}

HWTEST_F_L0(QuickFixTest, ColdPatchMissingEntryRollsBackResolvedModules)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    JSNApi::SetBundle(instance, false);
    const CString path = QUICKFIX_ABC_PATH "single_file/patch/cold.abc";
    auto file = JSPandaFileManager::GetInstance()->LoadJSPandaFile(thread, path, "cold");
    ASSERT_NE(file, nullptr);
    PatchInfo info;
    info.patchFileName = path;
    info.replacedRecordNames.emplace("cold");
    const auto stage = thread->GetStageOfHotReload();

    // The patch evaluates successfully but does not provide the requested entry.
    EXPECT_FALSE(ExecuteColdPatch(file.get(), info, "missing"));
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_EQ(thread->GetStageOfHotReload(), stage);
    EXPECT_TRUE(instance->FindPatchModule("cold")->IsHole());
    EXPECT_TRUE(thread->GetModuleManager()->TryGetImportedModule("cold")->IsUndefined());
    auto global = JSNApi::GetGlobalObject(instance);
    EXPECT_EQ(global->Get(instance, "quickFixVersion")->ToString(instance)->ToString(instance), "patch");
}

HWTEST_F_L0(QuickFixTest, ColdPatchResolutionFailurePreservesCachedModule)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    ASSERT_NO_FATAL_FAILURE(CheckColdStart(QUICKFIX_ABC_PATH "single_file/patch/cold.abc", "patch"));
    JSHandle<JSTaggedValue> cached(thread, instance->FindPatchModule("cold").GetTaggedValue());
    ASSERT_FALSE(cached->IsHole());
    const auto stage = thread->GetStageOfHotReload();
    const CString path = QUICKFIX_ABC_PATH "single_file/patch/index.abc";
    auto file = JSPandaFileManager::GetInstance()->LoadJSPandaFile(thread, path, "index");
    ASSERT_NE(file, nullptr);
    PatchInfo info;
    info.patchFileName = path;
    info.replacedRecordNames = {"cold", "missing"};

    EXPECT_FALSE(ExecuteColdPatch(file.get(), info, "missing"));
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_EQ(thread->GetStageOfHotReload(), stage);
    EXPECT_EQ(instance->FindPatchModule("cold").GetTaggedValue(), cached.GetTaggedValue());
    EXPECT_TRUE(thread->GetModuleManager()->TryGetImportedModule("missing")->IsUndefined());
}

HWTEST_F_L0(QuickFixTest, ColdPatchFailurePreservesExceptionDuringTermination)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    JSNApi::SetBundle(instance, false);
    const CString path = QUICKFIX_ABC_PATH "single_file/throw/cold.abc";
    auto file = JSPandaFileManager::GetInstance()->LoadJSPandaFile(thread, path, "cold");
    ASSERT_NE(file, nullptr);
    PatchInfo info;
    info.patchFileName = path;
    info.replacedRecordNames.emplace("cold");

    thread->SetVMTerminated(true);
    EXPECT_FALSE(ExecuteColdPatch(file.get(), info, "cold"));
    EXPECT_TRUE(thread->HasPendingException());
    EXPECT_TRUE(instance->FindPatchModule("cold")->IsHole());
    thread->SetVMTerminated(false);
    thread->ClearExceptionAndExtraErrorMessage();
}

HWTEST_F_L0(QuickFixTest, ColdPatchThrowLeavesOtherPatchLoaded)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    const std::string base = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    const std::string patch = QUICKFIX_ABC_PATH "single_file/patch/index.abc";
    JSNApi::SetBundle(instance, false);
    ASSERT_EQ(JSNApi::LoadPatch(instance, patch, base), JSNApi::PatchErrorCode::SUCCESS);
    ASSERT_NO_FATAL_FAILURE(CheckColdStart(QUICKFIX_ABC_PATH "single_file/throw/cold.abc", "base"));
    EXPECT_EQ(instance->GetStageOfColdReload(), StageOfColdReload::IS_COLD_RELOAD);
    EXPECT_EQ(JSNApi::UnloadPatch(instance, patch), JSNApi::PatchErrorCode::SUCCESS);
}

HWTEST_F_L0(QuickFixTest, ColdPatchWithEmptyMethodTableSkipsConstpoolCreation)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    auto *files = JSPandaFileManager::GetInstance();
    auto base = files->LoadJSPandaFile(thread, QUICKFIX_ABC_PATH "single_file/base/index.abc", "index");
    ASSERT_NE(base, nullptr);
    ASSERT_FALSE(instance->HasCachedConstpool(base.get()));
    // Open without translating the bytecode so the method literal table is still empty.
    auto patch = files->OpenJSPandaFile(QUICKFIX_ABC_PATH "single_file/variables/index.abc");
    ASSERT_NE(patch, nullptr);
    const auto &methods = patch->GetMethodLiteralMap();
    ASSERT_EQ(methods.begin(), methods.end());

    PatchInfo info;
    ASSERT_EQ(PatchLoader::LoadPatchInternal(thread, base.get(), patch.get(), info, {}), PatchErrorCode::SUCCESS);
    EXPECT_TRUE(info.patchMethodLiterals.empty());
    EXPECT_FALSE(instance->HasCachedConstpool(patch.get()));
}

HWTEST_F_L0(QuickFixTest, UnloadVariableOnlyPatchReleasesConstpools)
{
    ecmascript::ThreadManagedScope managedScope(thread);
    const std::string base = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    const std::string patch = QUICKFIX_ABC_PATH "single_file/variables/index.abc";
    JSNApi::SetBundle(instance, false);
    ASSERT_TRUE(JSNApi::Execute(instance, base, "index"));
    const auto initialHandles = thread->GetGlobalHandleCount();
    const CString baseKey = ConvertToString(base);
    constexpr size_t rounds = 3;
    for (size_t i = 0; i < rounds; ++i) {
        ASSERT_EQ(JSNApi::LoadPatch(instance, patch, base), JSNApi::PatchErrorCode::SUCCESS);
        const auto *info = FindLoadedPatch(baseKey);
        ASSERT_NE(info, nullptr);
        ASSERT_TRUE(info->baseMethodInfo.empty());
        ASSERT_FALSE(info->baseConstpools.empty());
        std::weak_ptr<SustainingJSHandle> roots = info->constpoolRoots;
        EXPECT_FALSE(roots.expired());

        // Exclude cached module handles from the balance check.
        instance->ClearPatchModules();
        SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
        ASSERT_NE(JSPandaFileManager::GetInstance()->FindJSPandaFile(patch.c_str()), nullptr);
        ASSERT_EQ(JSNApi::UnloadPatch(instance, patch), JSNApi::PatchErrorCode::SUCCESS);
        EXPECT_TRUE(roots.expired());
        EXPECT_EQ(thread->GetGlobalHandleCount(), initialHandles);
    }
}

void QuickFixTest::CheckMissingBaseConstpool()
{
    ecmascript::ThreadManagedScope managedScope(thread);
    const CString base = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    const CString patch = QUICKFIX_ABC_PATH "single_file/patch/index.abc";
    auto *files = JSPandaFileManager::GetInstance();
    auto baseFile = files->LoadJSPandaFile(thread, base, "index");
    auto patchFile = files->LoadJSPandaFile(thread, patch, "index");
    ASSERT_NE(baseFile, nullptr);
    ASSERT_NE(patchFile, nullptr);
    ASSERT_FALSE(instance->HasCachedConstpool(baseFile.get()));
    auto *literal = baseFile->FindMethodLiteral(baseFile->GetMainMethodIndex("index"));
    ASSERT_NE(literal, nullptr);
    PatchInfo info;
    info.baseMethodInfo.emplace(BaseMethodIndex {0, 0}, literal);
    EXPECT_EQ(PatchLoader::UnloadPatchInternal(thread, patch, base, info), PatchErrorCode::INTERNAL_ERROR);
}

void QuickFixTest::CheckInvalidSavedConstpool()
{
    ecmascript::ThreadManagedScope managedScope(thread);
    const std::string base = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    const std::string patch = QUICKFIX_ABC_PATH "single_file/patch/index.abc";
    JSNApi::SetBundle(instance, false);
    ASSERT_TRUE(JSNApi::Execute(instance, base, "index"));
    ASSERT_EQ(JSNApi::LoadPatch(instance, patch, base), PatchErrorCode::SUCCESS);
    const CString baseKey = ConvertToString(base);
    const CString patchKey = ConvertToString(patch);
    auto *info = FindLoadedPatch(baseKey);
    ASSERT_NE(info, nullptr);
    ASSERT_FALSE(info->baseMethodInfo.empty());
    ASSERT_FALSE(info->replacedPatchMethods.empty());
    const auto index = info->baseMethodInfo.begin()->first.constpoolNum;
    auto pool = info->baseConstpools.find(index);
    ASSERT_NE(pool, info->baseConstpools.end());
    const auto saved = pool->second;
    info->baseConstpools.erase(pool);
    ASSERT_EQ(JSNApi::UnloadPatch(instance, patch), PatchErrorCode::INTERNAL_ERROR);
    ASSERT_EQ(FindLoadedPatch(baseKey), info);
    EXPECT_TRUE(HasPatchMapping(patchKey, baseKey));
    EXPECT_FALSE(info->replacedPatchMethods.empty());

    info->baseConstpools.emplace(index, JSHandle<JSTaggedValue>());
    ASSERT_EQ(JSNApi::UnloadPatch(instance, patch), PatchErrorCode::INTERNAL_ERROR);
    ASSERT_EQ(FindLoadedPatch(baseKey), info);
    info->baseConstpools.at(index) = saved;
    EXPECT_EQ(JSNApi::UnloadPatch(instance, patch), PatchErrorCode::SUCCESS);
    EXPECT_EQ(FindLoadedPatch(baseKey), nullptr);
    EXPECT_FALSE(HasPatchMapping(patchKey, baseKey));
}

HWTEST_F_L0(QuickFixTest, UnloadRejectsMissingBaseConstpool)
{
    CheckMissingBaseConstpool();
}

HWTEST_F_L0(QuickFixTest, UnloadPreservesPatchOnInvalidSavedConstpool)
{
    CheckInvalidSavedConstpool();
}

// Error handling and rollback must also work when the VM filters out error logs.
class QuickFixFatalLogTest : public QuickFixTest {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        options.SetLogLevel("fatal");
        options.SetEnableForceGC(true);
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_NE(instance, nullptr);
        instance->SetEnableForceGC(true);
        thread = instance->GetJSThread();
        scope = new EcmaHandleScope(thread);
    }
};

HWTEST_F_L0(QuickFixFatalLogTest, UnloadRejectsMissingBaseConstpool)
{
    CheckMissingBaseConstpool();
}

HWTEST_F_L0(QuickFixFatalLogTest, UnloadPreservesPatchOnInvalidSavedConstpool)
{
    CheckInvalidSavedConstpool();
}

HWTEST_F_L0(QuickFixFatalLogTest, ColdPatchThrowFallsBackToBase)
{
    CheckColdPatchThrowFallsBackToBase();
}

HWTEST_F_L0(QuickFixTest, HotReload_SingleFile)
{
    std::string baseFileName = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    std::string patchFileName = QUICKFIX_ABC_PATH "single_file/patch/index.abc";

    JSNApi::EnableUserUncaughtErrorHandler(instance);

    JSNApi::SetBundle(instance, false);

    bool result = JSNApi::Execute(instance, baseFileName, "index");
    EXPECT_TRUE(result);

    auto res = JSNApi::LoadPatch(instance, patchFileName, baseFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);

    Local<ObjectRef> exception = JSNApi::GetAndClearUncaughtException(instance);
    result = JSNApi::IsQuickFixCausedException(instance, exception, patchFileName);
    EXPECT_FALSE(result);

    res = JSNApi::UnloadPatch(instance, patchFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);
}

HWTEST_F_L0(QuickFixTest, HotReload_MultiFile)
{
    std::string baseFileName = QUICKFIX_ABC_PATH "multi_file/base/merge.abc";
    std::string patchFileName = QUICKFIX_ABC_PATH "multi_file/patch/merge.abc";

    JSNApi::EnableUserUncaughtErrorHandler(instance);

    JSNApi::SetBundle(instance, false);

    bool result = JSNApi::Execute(instance, baseFileName, "main");
    EXPECT_TRUE(result);

    auto res = JSNApi::LoadPatch(instance, patchFileName, baseFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);

    Local<ObjectRef> exception = JSNApi::GetAndClearUncaughtException(instance);
    result = JSNApi::IsQuickFixCausedException(instance, exception, patchFileName);
    EXPECT_FALSE(result);

    res = JSNApi::UnloadPatch(instance, patchFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);
}

HWTEST_F_L0(QuickFixTest, HotReload_MultiHap)
{
    std::string baseFileName1 = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    std::string patchFileName1 = QUICKFIX_ABC_PATH "single_file/patch/index.abc";

    std::string baseFileName2 = QUICKFIX_ABC_PATH "multi_file/base/merge.abc";
    std::string patchFileName2 = QUICKFIX_ABC_PATH "multi_file/patch/merge.abc";

    JSNApi::SetBundle(instance, false);

    bool result = JSNApi::Execute(instance, baseFileName1, "index");
    EXPECT_TRUE(result);

    result = JSNApi::Execute(instance, baseFileName2, "main");
    EXPECT_TRUE(result);

    auto res = JSNApi::LoadPatch(instance, patchFileName1, baseFileName1);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);

    res = JSNApi::LoadPatch(instance, patchFileName2, baseFileName2);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);

    res = JSNApi::UnloadPatch(instance, patchFileName1);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);

    res = JSNApi::UnloadPatch(instance, patchFileName2);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);
}

HWTEST_F_L0(QuickFixTest, HotReload_Buffer)
{
    const char *baseFileName = "__base.pa";
    const char *baseData = R"(
        .function void foo() {}
    )";
    const char *patchFileName = "__patch.pa";
    const char *patchData = R"(
        .function void foo() {}
    )";

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    Parser parser;
    auto res = parser.Parse(patchData);
    std::unique_ptr<const File> basePF = pandasm::AsmEmitter::Emit(res.Value());
    std::unique_ptr<const File> patchPF = pandasm::AsmEmitter::Emit(res.Value());
    std::shared_ptr<JSPandaFile> baseFile = pfManager->NewJSPandaFile(basePF.release(), CString(baseFileName));
    std::shared_ptr<JSPandaFile> patchFile = pfManager->NewJSPandaFile(patchPF.release(), CString(patchFileName));
    pfManager->AddJSPandaFile(baseFile);
    pfManager->AddJSPandaFile(patchFile);

    auto result = JSNApi::LoadPatch(instance, patchFileName, (uint8_t *)patchData, sizeof(patchData),
                                    baseFileName, (uint8_t *)baseData, sizeof(baseData));
    EXPECT_FALSE(result == PatchErrorCode::SUCCESS);

    pfManager->RemoveJSPandaFile(baseFile.get());
    pfManager->RemoveJSPandaFile(patchFile.get());
}

HWTEST_F_L0(QuickFixTest, HotReload_Instantiate)
{
    ecmascript::ThreadManagedScope managedScope(thread);

    CString baseFileName = QUICKFIX_ABC_PATH "multi_file/base/merge.abc";
    std::shared_ptr<JSPandaFile> baseFile =
        JSPandaFileManager::GetInstance()->LoadJSPandaFile(thread, baseFileName, "");
    EXPECT_TRUE(baseFile != nullptr);

    CString patchFileName = QUICKFIX_ABC_PATH "multi_file/patch/merge.abc";
    std::shared_ptr<JSPandaFile> patchFile =
        JSPandaFileManager::GetInstance()->LoadJSPandaFile(thread, patchFileName, "");
    EXPECT_TRUE(patchFile != nullptr);

    CString replacedRecordName = "main";
    thread->SetStageOfHotReload(StageOfHotReload::BEGIN_EXECUTE_PATCHMAIN);

    JSHandle<JSTaggedValue> module = ModuleResolver::HostResolveImportedModuleForHotReload(thread,
        patchFileName, replacedRecordName);
    EXPECT_FALSE(module->IsHole());

    JSHandle<Program> program =
        JSPandaFileManager::GetInstance()->GenerateProgram(instance, patchFile.get(), replacedRecordName);
    EXPECT_FALSE(program.IsEmpty());

    SourceTextModule::Instantiate(thread, module);
    EXPECT_TRUE(JSHandle<SourceTextModule>::Cast(module)->GetStatus() == ModuleStatus::INSTANTIATED);

    thread->SetStageOfHotReload(StageOfHotReload::LOAD_END_EXECUTE_PATCHMAIN);
    JSHandle<SourceTextModule>::Cast(module)->SetStatus(ModuleStatus::UNINSTANTIATED);
    SourceTextModule::Instantiate(thread, module);
    EXPECT_TRUE(JSHandle<SourceTextModule>::Cast(module)->GetStatus() == ModuleStatus::INSTANTIATED);
}

bool QuickFixQueryFunc(
    std::string baseFileName, std::string &patchFileName, uint8_t ** patchBuffer, size_t &patchBufferSize)
{
    if (baseFileName != QUICKFIX_ABC_PATH "multi_file/base/merge.abc") {
        return false;
    }

    patchFileName = "__index.pa";
    const char data[] = R"(
        .function void foo() {}
    )";

    Parser parser;
    auto res = parser.Parse(data);
    uint8_t *bufferData = reinterpret_cast<uint8_t *>((const_cast<char *>(data)));
    *patchBuffer = bufferData;
    patchBufferSize = sizeof(data);
    return true;
}

HWTEST_F_L0(QuickFixTest, HotReload_RegisterQuickFixQueryFunc)
{
    std::string baseFileName = QUICKFIX_ABC_PATH "multi_file/base/merge.abc";
    std::string patchFileName = "__index.pa";
    JSNApi::RegisterQuickFixQueryFunc(instance, QuickFixQueryFunc);

    std::shared_ptr<JSPandaFile> baseFile =
        JSPandaFileManager::GetInstance()->LoadJSPandaFile(thread, baseFileName.c_str(), "");
    EXPECT_TRUE(baseFile != nullptr);
    std::shared_ptr<JSPandaFile> patchFile =
        JSPandaFileManager::GetInstance()->FindJSPandaFile(patchFileName.c_str());
    EXPECT_TRUE(patchFile == nullptr);

    QuickFixManager *quickFixManager = instance->GetQuickFixManager();
    quickFixManager->LoadPatchIfNeeded(thread, baseFile.get());

    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    pfManager->RemoveJSPandaFile(baseFile.get());
}

HWTEST_F_L0(QuickFixTest, HotReload_UpdateModule)
{
    ecmascript::ThreadManagedScope managedScope(thread);

    std::string baseFileName = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    std::string patchFileName = QUICKFIX_ABC_PATH "single_file/patch/index.abc";
    CString replacedRecordName = "index";

    JSNApi::EnableUserUncaughtErrorHandler(instance);
    JSNApi::SetBundle(instance, false);
    bool result = JSNApi::Execute(instance, baseFileName, replacedRecordName.c_str());
    EXPECT_TRUE(result);
    auto res = JSNApi::LoadPatch(instance, patchFileName, baseFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);

    ObjectFactory *factory = instance->GetFactory();
    JSMutableHandle<SourceTextModule> module(thread, factory->NewSourceTextModule());
    module->SetEcmaModuleRecordNameString(replacedRecordName);
    EXPECT_TRUE(module->GetEcmaModuleFilenameString().empty());

    QuickFixManager *quickFixManager = instance->GetQuickFixManager();
    thread->SetStageOfHotReload(StageOfHotReload::BEGIN_EXECUTE_PATCHMAIN);
    quickFixManager->UpdateHotReloadModule(thread, module);
    EXPECT_TRUE(module->GetEcmaModuleFilenameString().empty());

    thread->SetStageOfHotReload(StageOfHotReload::LOAD_END_EXECUTE_PATCHMAIN);
    quickFixManager->UpdateHotReloadModule(thread, module);
    EXPECT_FALSE(module->GetEcmaModuleFilenameString().empty());

    res = JSNApi::UnloadPatch(instance, patchFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);
}

HWTEST_F_L0(QuickFixTest, HotReload_UpdateModuleAndNamespace)
{
    ecmascript::ThreadManagedScope managedScope(thread);

    std::string baseFileName = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    std::string patchFileName = QUICKFIX_ABC_PATH "single_file/patch/index.abc";
    CString replacedRecordName = "index";

    JSNApi::EnableUserUncaughtErrorHandler(instance);
    JSNApi::SetBundle(instance, false);
    bool result = JSNApi::Execute(instance, baseFileName, replacedRecordName.c_str());
    EXPECT_TRUE(result);
    auto res = JSNApi::LoadPatch(instance, patchFileName, baseFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);

    ObjectFactory *factory = instance->GetFactory();
    JSMutableHandle<SourceTextModule> module(thread, factory->NewSourceTextModule());
    module->SetEcmaModuleRecordNameString(replacedRecordName);
    JSMutableHandle<ModuleNamespace> moduleNamespace(thread, factory->NewModuleNamespace());
    EXPECT_TRUE(module->GetEcmaModuleFilenameString().empty());
    EXPECT_EQ(moduleNamespace->GetModule(thread), JSTaggedValue::Undefined());

    QuickFixManager *quickFixManager = instance->GetQuickFixManager();
    thread->SetStageOfHotReload(StageOfHotReload::BEGIN_EXECUTE_PATCHMAIN);
    quickFixManager->UpdateHotReloadModuleAndNamespace(thread, module, moduleNamespace);
    EXPECT_TRUE(module->GetEcmaModuleFilenameString().empty());
    EXPECT_EQ(moduleNamespace->GetModule(thread), JSTaggedValue::Undefined());

    thread->SetStageOfHotReload(StageOfHotReload::LOAD_END_EXECUTE_PATCHMAIN);
    quickFixManager->UpdateHotReloadModuleAndNamespace(thread, module, moduleNamespace);
    EXPECT_FALSE(module->GetEcmaModuleFilenameString().empty());
    EXPECT_NE(moduleNamespace->GetModule(thread), JSTaggedValue::Undefined());

    res = JSNApi::UnloadPatch(instance, patchFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);
}

HWTEST_F_L0(QuickFixTest, PatchLoaderUpdateJSFunctionTest)
{
    ThreadManagedScope managedScope(thread);
    const char *source = R"(
        .function void foo() {}
    )";
    const CString fileName = "test.pa";
    // create MethodLiteral
    Parser parser;
    auto res = parser.Parse(source, "SRC.pa");
    EXPECT_EQ(parser.ShowError().err, Error::ErrorType::ERR_NONE);
    std::unique_ptr<const File> pfPtr = AsmEmitter::Emit(res.Value());
    JSPandaFileManager *pfManager = JSPandaFileManager::GetInstance();
    std::shared_ptr<JSPandaFile> pf = pfManager->NewJSPandaFile(pfPtr.release(), fileName);
    MethodLiteral *methodLiterals = pf->GetMethodLiterals();
    MethodLiteral& methodLiteral = methodLiterals[0];

    auto factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> globalEnv = thread->GetGlobalEnv();
    JSHandle<Method> oriMethod = factory->NewMethod(&methodLiterals[0]);
    JSHandle<ConstantPool> constPool = factory->NewConstantPool(4);
    constPool->SetJSPandaFile(pf.get());
    oriMethod->SetConstantPool(thread, constPool);
    JSHandle<JSFunction> oriFunction = factory->NewJSFunction(globalEnv, oriMethod);
    JSHandle<SourceTextModule> oriModule = factory->NewSourceTextModule();
    oriModule->SetEcmaModuleRecordNameString("oriModule");
    oriFunction->SetModule(thread, oriModule.GetTaggedValue());

    JSHandle<SourceTextModule> patchModule = factory->NewSourceTextModule();
    patchModule->SetEcmaModuleRecordNameString("patchModule");
    thread->GetEcmaVM()->AddPatchModule("patchModule", JSHandle<JSTaggedValue>::Cast(patchModule));

    PatchInfo info;
    ReplacedMethod method {methodLiteral.GetMethodId(), fileName};
    info.replacedPatchMethods[method] = "patchModule";

    PatchLoader::UpdateJSFunction(thread, info);

    JSHandle<SourceTextModule> moduleAfterPatch(thread, oriFunction->GetModule(thread));
    EXPECT_EQ(moduleAfterPatch->GetEcmaModuleRecordNameString(), "patchModule");
}

HWTEST_F_L0(QuickFixTest, HotReloadResetsJitState)
{
    std::string baseFileName = QUICKFIX_ABC_PATH "single_file/base/index.abc";
    std::string patchFileName = QUICKFIX_ABC_PATH "single_file/patch/index.abc";
    JSNApi::EnableUserUncaughtErrorHandler(instance);
    JSNApi::SetBundle(instance, false);
    ASSERT_TRUE(JSNApi::Execute(instance, baseFileName, "index"));

    ThreadManagedScope managedScope(thread);
    auto pfManager = JSPandaFileManager::GetInstance();
    auto baseFile = pfManager->FindJSPandaFile(baseFileName.c_str());
    ASSERT_NE(baseFile, nullptr);
    JSTaggedValue cached = FindCachedMethod(baseFile.get(), "foo");
    ASSERT_TRUE(cached.IsMethod());
    JSHandle<Method> method(thread, cached);
    EntityId baseMethodId = method->GetMethodId();
    // Use a non-default kind supported when unload executes the base definition again.
    method->SetFunctionKind(ecmascript::FunctionKind::ARROW_FUNCTION);
    SetSavedJitState(method, TieringDecision::ARKSTEED_SUBMITTED);

    ASSERT_EQ(JSNApi::LoadPatch(instance, patchFileName, baseFileName), PatchErrorCode::SUCCESS);
    auto patchFile = pfManager->FindJSPandaFile(patchFileName.c_str());
    ASSERT_NE(patchFile, nullptr);
    CheckResetJitState(method, patchFile.get());

    SetSavedJitState(method, TieringDecision::DISABLED);
    ASSERT_EQ(JSNApi::UnloadPatch(instance, patchFileName), PatchErrorCode::SUCCESS);
    CheckResetJitState(method, baseFile.get());
    EXPECT_EQ(method->GetMethodId(), baseMethodId);
}
}  // namespace panda::test
