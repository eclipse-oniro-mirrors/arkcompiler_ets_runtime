/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>

#include "gtest/gtest.h"

#include "ecmascript/pgo_profiler/pgo_info.h"
#include "ecmascript/pgo_profiler/pgo_profiler_manager.h"
#include "ecmascript/pgo_profiler/pgo_profiler_encoder.h"
#include "ecmascript/pgo_profiler/pgo_utils.h"
#include "ecmascript/platform/file.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda;
using namespace panda::ecmascript;
using namespace panda::ecmascript::pgo;

static int g_firstCallbackCount = 0;

namespace panda::test {
class PGOProfilerManagerTest : public testing::Test {
public:
    static void SetUpTestCase()
    {
        GTEST_LOG_(INFO) << "SetUpTestCase";
    }

    static void TearDownTestCase()
    {
        GTEST_LOG_(INFO) << "TearDownTestCase";
    }

    void SetUp() override
    {
        PGOProfilerManager::GetInstance()->Destroy();
        TestHelper::CreateEcmaVMWithScope(instance, thread, scope);
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
        PGOProfilerManager::GetInstance()->Destroy();
    }

protected:
    // Create a real directory so that RealPath/ResetOutPath can succeed.
    static void MakeTestDir(const std::string& dir)
    {
        mkdir(dir.c_str(), S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);
    }

    EcmaVM *GetVM() const
    {
        return instance;
    }

    JSThread *GetThread() const
    {
        return thread;
    }

private:
    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

HWTEST_F_L0(PGOProfilerManagerTest, GetInstanceTest)
{
    auto* instance1 = PGOProfilerManager::GetInstance();
    auto* instance2 = PGOProfilerManager::GetInstance();
    ASSERT_EQ(instance1, instance2);
}

HWTEST_F_L0(PGOProfilerManagerTest, InitializeAndIsInitializedTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    ASSERT_FALSE(manager->IsInitialized());
    manager->Initialize("test_output_dir/", 1);
    ASSERT_FALSE(manager->IsInitialized());
}

HWTEST_F_L0(PGOProfilerManagerTest, SetAndGetBundleNameTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    std::string testBundleName = "com.example.test";
    manager->SetBundleName(testBundleName);
    ASSERT_EQ(manager->GetBundleName(), testBundleName);
}

HWTEST_F_L0(PGOProfilerManagerTest, IsEnableTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    ASSERT_FALSE(manager->IsEnable());
    manager->Initialize("test_output_dir/", 1);
    ASSERT_FALSE(manager->IsEnable());
    manager->SetDisablePGO(true);
    ASSERT_FALSE(manager->IsEnable());
    manager->SetDisablePGO(false);
    ASSERT_FALSE(manager->IsEnable());
}

HWTEST_F_L0(PGOProfilerManagerTest, MaxAotMethodSizeTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    ASSERT_EQ(manager->GetMaxAotMethodSize(), 0U);
    uint32_t testSize = 1000;
    manager->SetMaxAotMethodSize(testSize);
    ASSERT_EQ(manager->GetMaxAotMethodSize(), testSize);
}

HWTEST_F_L0(PGOProfilerManagerTest, IsBigMethodTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    ASSERT_FALSE(manager->IsBigMethod(100));
    manager->SetMaxAotMethodSize(1000);
    ASSERT_FALSE(manager->IsBigMethod(500));   // Smaller than max
    ASSERT_TRUE(manager->IsBigMethod(1500));   // Larger than max
    ASSERT_FALSE(manager->IsBigMethod(1000));  // Equal to max
}

HWTEST_F_L0(PGOProfilerManagerTest, SetAndGetApGenModeTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    ASSERT_EQ(manager->GetApGenMode(), ApGenMode::MERGE);
    manager->SetApGenMode(ApGenMode::OVERWRITE);
    ASSERT_EQ(manager->GetApGenMode(), ApGenMode::OVERWRITE);
}

HWTEST_F_L0(PGOProfilerManagerTest, GetPGOInfoTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    auto pgoInfoBefore = manager->GetPGOInfo();
    manager->Initialize("test_output_dir/", 1);
    auto pgoInfoAfter = manager->GetPGOInfo();
    ASSERT_NE(pgoInfoAfter, nullptr);
}

HWTEST_F_L0(PGOProfilerManagerTest, ResetOutPathTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 1);
    std::string testFileName = "test.ap";
    ASSERT_TRUE(manager->ResetOutPath(testFileName));
}

HWTEST_F_L0(PGOProfilerManagerTest, ResetOutPathByModuleNameTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 1);
    std::string moduleName = "testModule";
    ASSERT_TRUE(manager->ResetOutPathByModuleName(moduleName));
    ASSERT_FALSE(manager->ResetOutPathByModuleName(""));
    ASSERT_FALSE(manager->ResetOutPathByModuleName("anotherModule"));
}

HWTEST_F_L0(PGOProfilerManagerTest, SetDisablePGOTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 1);
    ASSERT_FALSE(manager->IsEnable());
    manager->SetDisablePGO(true);
    ASSERT_FALSE(manager->IsEnable());
    manager->SetDisablePGO(false);
    ASSERT_FALSE(manager->IsEnable());
}

HWTEST_F_L0(PGOProfilerManagerTest, DestroyTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 1);
    manager->Destroy();
    ASSERT_FALSE(manager->IsInitialized());
}

HWTEST_F_L0(PGOProfilerManagerTest, IsApFileCompatibleTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    ASSERT_TRUE(manager->GetIsApFileCompatible());
    manager->SetIsApFileCompatible(false);
    ASSERT_FALSE(manager->GetIsApFileCompatible());
    manager->SetIsApFileCompatible(true);
    ASSERT_TRUE(manager->GetIsApFileCompatible());
}

HWTEST_F_L0(PGOProfilerManagerTest, GetPandaFileIdTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 1);
    CString abcName = "test.abc";
    ApEntityId entryId(0);
    ASSERT_FALSE(manager->GetPandaFileId(abcName, entryId));
}

HWTEST_F_L0(PGOProfilerManagerTest, GetPandaFileDescTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 1);
    ApEntityId abcId(0);
    CString desc;
    ASSERT_FALSE(manager->GetPandaFileDesc(abcId, desc));
}

HWTEST_F_L0(PGOProfilerManagerTest, MultipleInitializeTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir_1/", 1);
    ASSERT_NE(manager->GetPGOInfo(), nullptr);
    manager->Initialize("test_output_dir_2/", 2);
    ASSERT_NE(manager->GetPGOInfo(), nullptr);
}

HWTEST_F_L0(PGOProfilerManagerTest, BinaryToTextLoadFullFailuresTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    bool result1 = manager->BinaryToText("nonexistent.ap", "test_output.txt", 5);
    EXPECT_FALSE(result1);

    bool result2 = manager->BinaryToText("test.txt", "test_output2.txt", 5);
    EXPECT_FALSE(result2);
}

HWTEST_F_L0(PGOProfilerManagerTest, BinaryToTextWithInvalidOutPathTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    std::string inPath = "test_input.ap";
    std::string outPath = "/invalid/path/that/does/not/exist/output.txt";
    bool result = manager->BinaryToText(inPath, outPath, 5);
    EXPECT_FALSE(result);
}

HWTEST_F_L0(PGOProfilerManagerTest, InitializeDataAlreadyInitializedTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 5);
    auto pgoInfo = manager->GetPGOInfo();
    EXPECT_NE(pgoInfo, nullptr);
}

HWTEST_F_L0(PGOProfilerManagerTest, RequestAotWithoutCallbackTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    // Callback is not set, RequestAot should fail.
    EXPECT_FALSE(manager->RequestAot("bundle", "module", RequestAotMode::RE_COMPILE_ON_IDLE));
}

HWTEST_F_L0(PGOProfilerManagerTest, RequestAotWithCallbackTest)
{
    const std::string dir = "pgo_mgr_aot/";
    MakeTestDir(dir);
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize(dir, 2);
    // Register the first (and persistent) callback. Only the first
    // registration takes effect, so it must not capture test locals.
    manager->SetRequestAotCallback([](const std::string& bundleName, const std::string& moduleName,
                                      int32_t mode) -> int {
        g_firstCallbackCount++;
        if (bundleName == "bundle" && moduleName == "module" &&
            mode == static_cast<int32_t>(RequestAotMode::RE_COMPILE_ON_IDLE)) {
            return 0;
        }
        return -1;
    });
    EXPECT_TRUE(manager->RequestAot("bundle", "module", RequestAotMode::RE_COMPILE_ON_IDLE));
    EXPECT_FALSE(manager->RequestAot("bundle", "otherModule", RequestAotMode::RE_COMPILE_ON_IDLE));
    // No-arg version needs both bundle name and module name.
    manager->SetBundleName("bundle");
    manager->ResetOutPathByModuleName("module");
    manager->RequestAot();
    rmdir(dir.c_str());
}

HWTEST_F_L0(PGOProfilerManagerTest, SetRequestAotCallbackTwiceTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    int firstCallCount = 0;
    int secondCallCount = 0;
    auto firstCallback = [&firstCallCount](const std::string&, const std::string&, int32_t) -> int {
        firstCallCount++;
        return 0;
    };
    auto secondCallback = [&secondCallCount](const std::string&, const std::string&, int32_t) -> int {
        secondCallCount++;
        return 0;
    };

    manager->SetRequestAotCallback(firstCallback);
    manager->SetRequestAotCallback(secondCallback);
}

HWTEST_F_L0(PGOProfilerManagerTest, RequestAotWithMissingParamsTest)
{
    auto* manager = PGOProfilerManager::GetInstance();

    // Clear bundleName to test empty parameter scenario
    manager->SetBundleName("");
    manager->RequestAot();
}

HWTEST_F_L0(PGOProfilerManagerTest, ResetWithNullProfilerTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    std::shared_ptr<PGOProfiler> nullProfiler = nullptr;
    manager->Reset(nullProfiler, true);
}

HWTEST_F_L0(PGOProfilerManagerTest, SamplePandaFileInfoWithoutPgoInfoTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->SamplePandaFileInfo(123, "test.abc");
}

HWTEST_F_L0(PGOProfilerManagerTest, SamplePandaFileInfoWithPgoInfoTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 5);
    manager->SamplePandaFileInfo(123, "test.abc");
}

HWTEST_F_L0(PGOProfilerManagerTest, IsBigMethodWithZeroMaxTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->SetMaxAotMethodSize(0);
    EXPECT_FALSE(manager->IsBigMethod(0));
    EXPECT_FALSE(manager->IsBigMethod(100));
    EXPECT_FALSE(manager->IsBigMethod(UINT32_MAX));
}

HWTEST_F_L0(PGOProfilerManagerTest, MergeApFilesChecksumEmptyListTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    std::unordered_map<CString, uint32_t> fileNameToChecksumMap;
    PGOProfilerDecoder merger("", 5);  // Empty path
    bool result = manager->MergeApFiles(fileNameToChecksumMap, merger);
    // pgoFileNamesVector.empty() should return true
    EXPECT_TRUE(result);
}

HWTEST_F_L0(PGOProfilerManagerTest, IsProfilerDestroyedTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    PGOProfiler* fakeProfiler = reinterpret_cast<PGOProfiler*>(0x12345678);
    bool result = manager->IsProfilerDestroyed(fakeProfiler);
    // profiler not in set, should return true (destroyed)
    EXPECT_TRUE(result);
}

HWTEST_F_L0(PGOProfilerManagerTest, SetIsTaskRunningTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->SetIsTaskRunning(true);
    EXPECT_TRUE(manager->IsTaskRunning());
    manager->SetIsTaskRunning(false);
    EXPECT_FALSE(manager->IsTaskRunning());
}

HWTEST_F_L0(PGOProfilerManagerTest, SetForceDumpTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->SetForceDump(true);
    EXPECT_TRUE(manager->IsForceDump());
    manager->SetForceDump(false);
    EXPECT_FALSE(manager->IsForceDump());
}

HWTEST_F_L0(PGOProfilerManagerTest, SavingSignalHandlerWithWrongSignalTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    // Send wrong signal number
    PGOProfilerManager::SavingSignalHandler(99);
    EXPECT_FALSE(manager->IsForceDump());
}

HWTEST_F_L0(PGOProfilerManagerTest, SavingSignalHandlerWithCorrectSignalTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    // Send correct signal number (50 = PGO_SAVING_SIGNAL)
    PGOProfilerManager::SavingSignalHandler(50);
    // should set forceDump to true
    EXPECT_TRUE(manager->IsForceDump());
    // Reset for other tests
    manager->SetForceDump(false);
}

HWTEST_F_L0(PGOProfilerManagerTest, RegisterSavingSignalNotInitializedTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->RegisterSavingSignal();
}

HWTEST_F_L0(PGOProfilerManagerTest, RegisterSavingSignalAfterInitializedTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize("test_output_dir/", 5);
}

HWTEST_F_L0(PGOProfilerManagerTest, MergeApFilesWithNonApExtensionTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    std::string inFiles = "test.txt,test2.ap";
    std::string outPath = "/tmp/test_output.ap";
    bool result = manager->MergeApFiles(inFiles, outPath, 5, ApGenMode::MERGE);
    EXPECT_FALSE(result);
}

HWTEST_F_L0(PGOProfilerManagerTest, MergeApFilesWithNonExistentFileTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    std::string inFiles = "nonexistent.ap";
    std::string outPath = "/tmp/test_output.ap";
    bool result = manager->MergeApFiles(inFiles, outPath, 5, ApGenMode::MERGE);
    EXPECT_FALSE(result);
}

HWTEST_F_L0(PGOProfilerManagerTest, InitializeDataAndDestroyTest)
{
    const std::string dir = "pgo_mgr_init/";
    MakeTestDir(dir);
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize(dir, 2);
    ASSERT_FALSE(manager->IsEnable());
    // BuildProfiler with isEnable=true triggers InitializeData(), which
    // resets out path, registers saving signal and marks initialized.
    auto profiler = manager->BuildProfiler(GetVM(), true);
    ASSERT_NE(profiler, nullptr);
    ASSERT_TRUE(manager->IsInitialized());
    ASSERT_TRUE(manager->IsEnable());
    // pgoInfo_ exists but no panda file is sampled.
    ApEntityId entryId(0);
    CString abcName = "test.abc";
    EXPECT_FALSE(manager->GetPandaFileId(abcName, entryId));
    CString desc;
    EXPECT_FALSE(manager->GetPandaFileDesc(entryId, desc));
    EXPECT_FALSE(manager->IsProfilerDestroyed(profiler.get()));
    profiler->TrySave();
    // Destroy profiler with thread, covers Destroy(JSThread*, profiler).
    auto profilerRef = profiler;
    manager->Destroy(GetThread(), profilerRef);
    ASSERT_TRUE(manager->IsProfilerDestroyed(profiler.get()));
    // Destroy manager with isInitialized_=true, PGO info is saved to out path.
    manager->Destroy();
    ASSERT_FALSE(manager->IsInitialized());
    ASSERT_TRUE(FileExist((dir + "modules.ap").c_str()));
    unlink((dir + "modules.ap").c_str());
    rmdir(dir.c_str());
}

HWTEST_F_L0(PGOProfilerManagerTest, ResetProfilerTest)
{
    const std::string dir = "pgo_mgr_reset/";
    MakeTestDir(dir);
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize(dir, 2);
    auto profiler = manager->BuildProfiler(GetVM(), false);
    ASSERT_NE(profiler, nullptr);
    manager->Reset(profiler, true);
    ASSERT_TRUE(manager->IsEnable());
    manager->Reset(profiler, false);
    auto profilerRef = profiler;
    manager->Destroy(GetThread(), profilerRef);
    manager->Destroy();
    rmdir(dir.c_str());
}

HWTEST_F_L0(PGOProfilerManagerTest, SetModuleNameTest)
{
    auto* manager = PGOProfilerManager::GetInstance();
    // Empty module name returns early.
    manager->SetModuleName("");
    // First valid module name posts a reset-out-path task, the second returns early.
    manager->SetModuleName("pgo_test_module");
    manager->SetModuleName("pgo_test_module2");
}

HWTEST_F_L0(PGOProfilerManagerTest, ResetOutPathBranchesTest)
{
    const std::string dir = "pgo_mgr_path/";
    MakeTestDir(dir);
    std::string realPath;
    // Empty path fails RealPath.
    EXPECT_FALSE(PGOProfilerManager::ResetOutPath("", realPath, "modules.ap"));
    // Directory path does not end with .ap suffix, file name is appended.
    ASSERT_TRUE(PGOProfilerManager::ResetOutPath(dir, realPath, "modules.ap"));
    EXPECT_NE(realPath.rfind("/modules.ap"), std::string::npos);
    // Path ends with .ap suffix, file name is not appended.
    std::string apFilePath = dir + "existing.ap";
    {
        std::ofstream fileWriter(apFilePath);
        fileWriter.close();
    }
    ASSERT_TRUE(PGOProfilerManager::ResetOutPath(apFilePath, realPath, "ignored.ap"));
    EXPECT_EQ(realPath.rfind("/ignored.ap"), std::string::npos);
    unlink(apFilePath.c_str());
    rmdir(dir.c_str());
}

HWTEST_F_L0(PGOProfilerManagerTest, MergeApFilesSuccessTest)
{
    const std::string dir = "pgo_mgr_merge/";
    MakeTestDir(dir);
    const std::string inApFile = dir + "in.ap";
    const std::string inApFile2 = dir + "in2.ap";
    const std::string mergedApFile = dir + "merged.ap";
    // Prepare valid ap files with encoder.
    auto info = std::make_shared<PGOInfo>(2);
    info->SamplePandaFileInfoSafe(123, "a.abc");
    PGOProfilerEncoder encoder(inApFile, ApGenMode::OVERWRITE);
    ASSERT_TRUE(encoder.Save(info));
    auto info2 = std::make_shared<PGOInfo>(2);
    info2->SamplePandaFileInfoSafe(456, "b.abc");
    PGOProfilerEncoder encoder2(inApFile2, ApGenMode::OVERWRITE);
    ASSERT_TRUE(encoder2.Save(info2));
    // Merge with itself, covers the success path of the static overload.
    EXPECT_TRUE(PGOProfilerManager::MergeApFiles(inApFile + ":" + inApFile,
                                                 mergedApFile, 2, ApGenMode::OVERWRITE));
    EXPECT_TRUE(PGOProfilerManager::GetInstance()->GetIsApFileCompatible());
    // Merge ap files with different panda file infos, the mismatch one is skipped.
    EXPECT_TRUE(PGOProfilerManager::MergeApFiles(inApFile + ":" + inApFile2,
                                                 mergedApFile, 2, ApGenMode::OVERWRITE));
    // Merge with decoder overload.
    PGOProfilerDecoder merger(inApFile + ":" + inApFile, 2);
    std::unordered_map<CString, uint32_t> fileNameToChecksumMap;
    fileNameToChecksumMap.emplace("a.abc", 123);
    EXPECT_TRUE(PGOProfilerManager::MergeApFiles(fileNameToChecksumMap, merger));
    // BinaryToText success path.
    EXPECT_TRUE(PGOProfilerManager::GetInstance()->BinaryToText(mergedApFile, dir + "merged.txt", 2));
    unlink(inApFile.c_str());
    unlink(inApFile2.c_str());
    unlink(mergedApFile.c_str());
    unlink((dir + "merged.txt").c_str());
    rmdir(dir.c_str());
}

HWTEST_F_L0(PGOProfilerManagerTest, DumpTaskTest)
{
    const std::string dir = "pgo_mgr_dump/";
    MakeTestDir(dir);
    auto* manager = PGOProfilerManager::GetInstance();
    manager->Initialize(dir, 2);
    auto profiler = manager->BuildProfiler(GetVM(), true);
    ASSERT_NE(profiler, nullptr);
    // Force dump path of pending profilers dump thread.
    manager->SetForceDump(true);
    EXPECT_TRUE(manager->IsForceDump());
    manager->PushAllProfilersToPendingList();
    manager->DumpPendingProfilersByDumpThread();
    EXPECT_FALSE(manager->IsForceDump());
    EXPECT_TRUE(FileExist((dir + "modules.ap").c_str()));
    // TryDispatchDumpTask early returns when a dump task is already
    // running. Do not post a real background dump task here: an async
    // PGODumpTask racing with the profiler teardown below can enter
    // DumpPendingProfilersByDumpThread on two threads and trip the
    // ConcurrentGuard fatal check (SIGABRT).
    manager->SetIsTaskRunning(true);
    manager->TryDispatchDumpTask(nullptr);
    manager->SetIsTaskRunning(false);
    auto profilerRef = profiler;
    manager->Destroy(GetThread(), profilerRef);
    manager->Destroy();
    unlink((dir + "modules.ap").c_str());
    rmdir(dir.c_str());
}

}  // namespace panda::test
