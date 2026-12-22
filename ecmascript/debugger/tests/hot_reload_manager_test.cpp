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

#include "ecmascript/tests/test_helper.h"

#include "ecmascript/debugger/hot_reload_manager.h"
#include "ecmascript/debugger/js_debugger_manager.h"
#include "ecmascript/jspandafile/js_pandafile_manager.h"
#include "ecmascript/napi/include/jsnapi.h"

namespace panda::ecmascript::tooling {
// dummy class for test only
class ProtocolHandler {};
}

namespace panda::test {
using namespace panda::ecmascript;
using PatchErrorCode = panda::JSNApi::PatchErrorCode;
using ProtocolHandler = tooling::ProtocolHandler;

class HotReloadManagerTest : public testing::Test {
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
        TestHelper::CreateEcmaVMWithScope(ecmaVm, thread, scope);
        JSNApi::SetBundle(ecmaVm, false);
        ecmaVm->GetJsDebuggerManager()->SetDebuggerHandler(new ProtocolHandler());
    }

    void TearDown() override
    {
        ecmaVm->GetJsDebuggerManager()->SetDebuggerHandler(nullptr);
        TestHelper::DestroyEcmaVMWithScope(ecmaVm, scope);
    }

    EcmaVM *ecmaVm {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

HWTEST_F_L0(HotReloadManagerTest, UnloadPreservesOtherPatchWithSameSource)
{
    auto *files = JSPandaFileManager::GetInstance();
    auto base = files->LoadJSPandaFile(thread, DEBUGGER_ABC_DIR "single_file/base/index.abc", "index");
    auto first = files->LoadJSPandaFile(thread, DEBUGGER_ABC_DIR "single_file/patch/index.abc", "index");
    ASSERT_NE(base, nullptr);
    ASSERT_NE(first, nullptr);
    auto second = files->LoadJSPandaFile(thread, "second.abc", "index", first->GetBase(), first->GetFileSize());
    ASSERT_NE(second, nullptr);
    ASSERT_NE(first, second);

    auto *manager = ecmaVm->GetJsDebuggerManager()->GetHotReloadManager();
    const std::string source = DEBUGGER_JS_DIR "patch/index.js";
    manager->NotifyPatchLoaded(base.get(), first.get());
    manager->NotifyPatchLoaded(base.get(), second.get());
    ASSERT_EQ(manager->GetPatchExtractors(source).size(), 2U);

    manager->NotifyPatchUnloaded(first.get());
    // A repeated unload must leave the remaining patch untouched.
    manager->NotifyPatchUnloaded(first.get());
    const auto remaining = manager->GetPatchExtractors(source);
    ASSERT_EQ(remaining.size(), 1U);
    EXPECT_EQ(remaining.front(), files->GetJSPtExtractor(second.get()));
    EXPECT_EQ(manager->GetBaseJSPandaFile(second.get()), base.get());
    manager->NotifyPatchUnloaded(second.get());
    EXPECT_TRUE(manager->GetPatchExtractors(source).empty());
}

HWTEST_F_L0(HotReloadManagerTest, UnloadBeforeBaseExecution)
{
    const std::string base = DEBUGGER_ABC_DIR "single_file/base/index.abc";
    const std::string patch = DEBUGGER_ABC_DIR "single_file/patch/index.abc";
    const std::string source = DEBUGGER_JS_DIR "patch/index.js";
    auto *manager = ecmaVm->GetJsDebuggerManager()->GetHotReloadManager();

    ASSERT_EQ(JSNApi::LoadPatch(ecmaVm, patch, base), PatchErrorCode::SUCCESS);
    ASSERT_FALSE(manager->GetPatchExtractors(source).empty());
    SharedHeap::GetInstance()->CollectGarbage<TriggerGCType::SHARED_FULL_GC, GCReason::OTHER>(thread);
    ASSERT_NE(JSPandaFileManager::GetInstance()->FindJSPandaFile(patch.c_str()), nullptr);
    ASSERT_EQ(JSNApi::UnloadPatch(ecmaVm, patch), PatchErrorCode::SUCCESS);
    EXPECT_TRUE(manager->GetPatchExtractors(source).empty());
}

HWTEST_F_L0(HotReloadManagerTest, LoadAndUnload)
{
    std::string baseFileName = DEBUGGER_ABC_DIR "single_file/base/index.abc";
    std::string patchFileName = DEBUGGER_ABC_DIR "single_file/patch/index.abc";
    std::string sourceFile = DEBUGGER_JS_DIR "patch/index.js";

    const auto *hotReloadManager = ecmaVm->GetJsDebuggerManager()->GetHotReloadManager();
    JSNApi::EnableUserUncaughtErrorHandler(ecmaVm);

    bool result = JSNApi::Execute(ecmaVm, baseFileName, "index");
    EXPECT_TRUE(result);

    auto baseFile = JSPandaFileManager::GetInstance()->FindJSPandaFile(baseFileName.c_str());
    EXPECT_TRUE(baseFile != nullptr);
    EXPECT_TRUE(hotReloadManager->GetBaseJSPandaFile(baseFile.get()) == baseFile.get());

    auto res = JSNApi::LoadPatch(ecmaVm, patchFileName, baseFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);
    auto patchFile = JSPandaFileManager::GetInstance()->FindJSPandaFile(patchFileName.c_str());
    EXPECT_TRUE(patchFile != nullptr);
    EXPECT_TRUE(hotReloadManager->GetBaseJSPandaFile(patchFile.get()) == baseFile.get());

    [[maybe_unused]] auto patchExtractors = hotReloadManager->GetPatchExtractors(sourceFile);
    EXPECT_TRUE(!patchExtractors.empty());

    Local<ObjectRef> exception = JSNApi::GetAndClearUncaughtException(ecmaVm);
    result = JSNApi::IsQuickFixCausedException(ecmaVm, exception, patchFileName);
    EXPECT_FALSE(result);

    res = JSNApi::UnloadPatch(ecmaVm, patchFileName);
    EXPECT_TRUE(res == PatchErrorCode::SUCCESS);
    EXPECT_TRUE(hotReloadManager->GetBaseJSPandaFile(patchFile.get()) != baseFile.get());
    EXPECT_TRUE(hotReloadManager->GetPatchExtractors(sourceFile).empty());
}
}  // namespace panda::test
