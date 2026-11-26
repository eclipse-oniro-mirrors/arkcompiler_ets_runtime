/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <getopt.h>
#include <initializer_list>
#include <mutex>
#include <set>
#include <thread>

#include "ecmascript/mem/region.h"
#include "ecmascript/mem/machine_code.h"

#include "ecmascript/mem/jit_fort.h"

#include "ecmascript/checkpoint/thread_state_transition.h"
#include "ecmascript/global_env.h"
#include "ecmascript/ic/profile_type_info.h"
#include "ecmascript/interpreter/slow_runtime_stub.h"
#include "ecmascript/napi/include/jsnapi.h"
#include "ecmascript/object_factory-inl.h"
#include "ecmascript/tests/test_helper.h"
#include "ecmascript/jit/jit_task.h"
#include "ecmascript/jit/tiering_manager.h"
#if ECMASCRIPT_ENABLE_ARK_STEED
#include "ecmascript/arksteed/arksteed_task.h"
#include "ecmascript/deoptimizer/deoptimizer.h"
#include "ecmascript/mem/concurrent_marker.h"
#include "ecmascript/mem/heap_region_allocator.h"
#include "ecmascript/mem/work_manager-inl.h"
#include "ecmascript/platform/map.h"
#endif

using namespace panda::ecmascript;
using namespace testing::ext;

namespace panda::test {
namespace {
constexpr std::chrono::seconds RENDEZVOUS_TIMEOUT {10};
constexpr int FP_DELTA_PREV_FRAME_SP = static_cast<int>(sizeof(uint64_t) + sizeof(uint64_t));
}

class JitOptionsTest : public testing::Test {
protected:
    static bool ParseOption(JSRuntimeOptions &options, const char *name, const char *value)
    {
        int savedOptind = optind;
        int savedOpterr = opterr;
        optind = 1;
#if defined(PANDA_TARGET_MACOS)
        optreset = 1;
#endif
        const char *argv[] = {"ark_js_vm", name, value};
        bool result = options.ParseCommand(3, argv);
        optind = savedOptind;
        opterr = savedOpterr;
        return result;
    }
};

HWTEST_F_L0(JitOptionsTest, ColdJitCodeAgeOptionValidation)
{
    JSRuntimeOptions options;
    EXPECT_EQ(options.GetJitColdCodeAgeThreshold(), 180U);
    for (uint32_t seconds : {2U, 15U, 180U, 255U, 256U, UINT32_MAX}) {
        auto value = std::to_string(seconds);
        ASSERT_TRUE(ParseOption(options, "--compiler-jit-coldcode-age-threshold", value.c_str()));
        EXPECT_EQ(options.GetJitColdCodeAgeThreshold(), seconds);
    }
    ASSERT_TRUE(ParseOption(options, "--compiler-jit-coldcode-age-threshold", "000180"));
    EXPECT_EQ(options.GetJitColdCodeAgeThreshold(), 180U);
    options.SetJitColdCodeAgeThreshold(15);
    for (uint32_t seconds : {0U, 1U}) {
        auto value = std::to_string(seconds);
        EXPECT_FALSE(ParseOption(options, "--compiler-jit-coldcode-age-threshold", value.c_str())) << value;
        EXPECT_EQ(options.GetJitColdCodeAgeThreshold(), 15U);
    }
}

HWTEST_F_L0(JitOptionsTest, WorkerCountDefaultsAndValidValues)
{
    JSRuntimeOptions options;
    EXPECT_EQ(options.GetCompilerJitWorkerCount(), JitTaskpool::DEFAULT_WORKER_COUNT);
    for (uint32_t count = 1; count <= common::MAX_TASKPOOL_THREAD_NUM; ++count) {
        std::string value = std::to_string(count);
        ASSERT_TRUE(ParseOption(options, "--compiler-jit-worker-count", value.c_str()));
        EXPECT_EQ(options.GetCompilerJitWorkerCount(), count);
    }
    options.SetCompilerJitWorkerCount(2);
    EXPECT_EQ(options.GetCompilerJitWorkerCount(), 2U);
}

HWTEST_F_L0(JitOptionsTest, WorkerCountRejectsInvalidValues)
{
    JSRuntimeOptions options;
    options.SetCompilerJitWorkerCount(2);
    const char *invalidValues[] = {
        "", "0", "6", "-1", "+1", "1.5", "2junk", " 2", "2 ", "0x2", "abc", "4294967297",
        "18446744073709551616",
    };
    for (const char *value : invalidValues) {
        EXPECT_FALSE(ParseOption(options, "--compiler-jit-worker-count", value)) << value;
        EXPECT_EQ(options.GetCompilerJitWorkerCount(), 2U);
    }
}

class JitTest : public testing::Test {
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
        TestHelper::CreateEcmaVMWithScope(instance_, thread_, scope_, false, false, true, true);
        thread_ = instance_->GetJSThread();
        ThreadNativeScope scope(thread_);
        auto *pool = JitTaskpool::GetCurrentTaskpool();
        pool->Destroy();
        pool->Initialize(!Jit::GetInstance()->IsDisableCodeSign(), 1);
        pool->WaitForJitTaskPoolReady();
        jit_ = Jit::GetInstance();
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance_, scope_);
    }

    EcmaVM *instance_ {nullptr};
    EcmaHandleScope *scope_ {nullptr};
    JSThread *thread_ {nullptr};
    Jit *jit_ {nullptr};
};

/**
 * @tc.name: IsEnableFastJit
 * @tc.desc: check jit is enable fast.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JitTest, IsEnableFastJit)
{
    EXPECT_TRUE(jit_->IsEnableFastJit());
}

/**
 * @tc.name: NewJitTask
 * @tc.desc: check new jit task.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JitTest, NewJitTask)
{
    JSHandle<JSFunction> emptyHandle;
    CString methodName("methodName");
    std::shared_ptr<JitTask> jitTask = std::make_shared<JitTask>(thread_, nullptr,
        jit_, emptyHandle, CompilerTier(CompilerTier::Tier::FAST), methodName, 0,
        JitCompileMode(JitCompileMode::Mode::SYNC));
    EXPECT_TRUE(jitTask->GetHostThread() == thread_);
    EXPECT_EQ(jitTask->GetCompilerThread(), nullptr);
    EXPECT_EQ(jitTask->GetCompilerTask(), nullptr);
    EXPECT_EQ(JitTaskpool::GetCurrentTaskpool()->GetCompilerVm(), nullptr);
}

HWTEST_F_L0(JitTest, LegacyTaskBindsCompilerOnWorker)
{
    JSHandle<JSFunction> empty;
    CString name("legacy-worker-binding");
    auto task = std::make_shared<JitTask>(thread_, nullptr, jit_, empty, CompilerTier::Tier::FAST, name,
                                         MachineCode::INVALID_OSR_OFFSET, JitCompileMode::Mode::SYNC);
    ASSERT_TRUE(JitTaskpool::GetCurrentTaskpool()->PostTask(
        std::make_unique<JitTask::AsyncTask>(task, thread_->GetThreadId())));
    task->WaitFinish();
    EXPECT_TRUE(task->IsCompileSuccess());
    ASSERT_NE(task->GetCompilerThread(), nullptr);
    EXPECT_TRUE(task->GetCompilerThread()->IsJitThread());
    EXPECT_NE(task->GetCompilerVM(), instance_);
}

HWTEST_F_L0(JitTest, CancelledLegacyTasksFinishAndClearFlags)
{
    auto *pool = JitTaskpool::GetCurrentTaskpool();
    for (auto tier : {CompilerTier::Tier::FAST, CompilerTier::Tier::BASELINE}) {
        for (auto mode : {JitCompileMode::Mode::SYNC, JitCompileMode::Mode::ASYNC}) {
            auto function = instance_->GetFactory()->NewJSFunction(instance_->GetGlobalEnv());
            bool fast = tier == CompilerTier::Tier::FAST;
            function->SetJitCompilingFlag(fast);
            function->SetBaselinejitCompilingFlag(!fast);
            CString name("cancelled-legacy");
            auto task = std::make_shared<JitTask>(thread_, nullptr, jit_, function, tier, name,
                                                 MachineCode::INVALID_OSR_OFFSET, mode);
            auto asyncTask = std::make_unique<JitTask::AsyncTask>(task, thread_->GetThreadId());
            asyncTask->Terminated();
            ASSERT_TRUE(pool->PostTask(std::move(asyncTask)));
            task->WaitFinish();
            {
                ThreadNativeScope native(thread_);
                pool->Destroy();
            }
            EXPECT_FALSE(task->IsCompileSuccess());
            EXPECT_EQ(task->GetCompilerThread(), nullptr);
            EXPECT_EQ(task->GetCompilerTask(), nullptr);
            if (mode == JitCompileMode::Mode::SYNC) {
                task->InstallCode();
            } else {
                jit_->InstallTasks(thread_);
            }
            EXPECT_FALSE(function->IsJitCompiling());
            EXPECT_FALSE(function->IsBaselinejitCompiling());
            task.reset();
            EXPECT_EQ(jit_->GetRunningTaskCnt(instance_), 0U);
            {
                ThreadNativeScope native(thread_);
                pool->Initialize(!jit_->IsDisableCodeSign(), 1);
                ASSERT_TRUE(pool->WaitForJitTaskPoolReady());
            }
        }
    }
}
/**
 * @tc.name: SetEnableOrDisable_BaselineStubBuildGate
 * @tc.desc: Build capability constrains Baseline requests without coupling the Fast JIT state.
 * @tc.type: FUNC
 * @tc.require: 20260803825096
 */
HWTEST_F(JitTest, SetEnableOrDisable_BaselineStubBuildGate, TestSize.Level1)
{
    ASSERT_NE(jit_, nullptr);
    const auto &options = instance_->GetJSOptions();
    for (bool fastRequested : {false, true}) {
        for (bool baselineRequested : {false, true}) {
            jit_->SetEnableOrDisable(options, fastRequested, baselineRequested);
            EXPECT_EQ(jit_->IsEnableFastJit(), fastRequested);
#if defined(ECMASCRIPT_ENABLE_BASELINE_STUB)
            EXPECT_EQ(jit_->IsEnableBaselineJit(), baselineRequested);
#else
            EXPECT_FALSE(jit_->IsEnableBaselineJit());
#endif
        }
    }
    // Restore the fixture's initial policy before its VM and task pool are destroyed.
    jit_->SetEnableOrDisable(options, true, false);
    EXPECT_TRUE(jit_->IsEnableFastJit());
    EXPECT_FALSE(jit_->IsEnableBaselineJit());
}

/**
 * @tc.name: WorkerTieringGate
 * @tc.desc: main-VM-only tiering affinity: worker runtimes skip the jit profile
 *           stub switch and stay on the baseline interpreter stubs, so no
 *           profiling or hotness instrumentation runs on them, while
 *           ProfileTypeInfo is still allocated to keep ic feedback working.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JitTest, WorkerTieringGate)
{
    EXPECT_TRUE(thread_->IsMainThreadFast());
    // The fixture main VM went through the normal profile stub switch.
    EXPECT_EQ(thread_->GetBCStubStatus(), BCStubStatus::PROFILE_BC_STUB);

    ObjectFactory *mainFactory = instance_->GetFactory();
    JSHandle<ProfileTypeInfo> mainProfileTypeInfo = mainFactory->NewProfileTypeInfo(4);  // 4: ic slot size
    EXPECT_EQ(mainProfileTypeInfo->GetPeriodIndex(), ProfileTypeInfo::INITIAL_PERIOD_INDEX);

    RuntimeOption workerOption;
    workerOption.SetIsWorker();
    std::thread workerThread([&workerOption]() {
        EcmaVM *workerVm = JSNApi::CreateJSVM(workerOption);
        ASSERT_TRUE(workerVm != nullptr);
        JSThread *workerThread = workerVm->GetJSThread();
        {
            ThreadManagedScope managedScope(workerThread);
            EcmaHandleScope handleScope(workerThread);
            EXPECT_FALSE(workerThread->IsMainThreadFast());
            // Worker runtimes skip the jit profile stub switch: they stay on the
            // non-profiling baseline stub set (NORMAL or its STW-copy running
            // set), so profiling data collection and hotness tier-up never
            // trigger on them.
            EXPECT_NE(workerThread->GetBCStubStatus(), BCStubStatus::PROFILE_BC_STUB);
            EXPECT_NE(workerThread->GetBCStubStatus(), BCStubStatus::JIT_PROFILE_BC_STUB);

            // ProfileTypeInfo is still allocated on worker runtimes for ic feedback;
            // hotness thresholds now live in Method::HotnessCounterField and are
            // managed by TieringManager, so worker compile is gated in
            // Jit::CompileArkSteed instead. PGO profiler is forced off on workers.
            EXPECT_FALSE(workerThread->IsPGOProfilerEnable());
            JSHandle<JSTaggedValue> objFun = workerVm->GetGlobalEnv()->GetObjectFunction();
            JSFunction *function = JSFunction::Cast(objFun->GetTaggedObject());
            JSTaggedValue profileTypeInfoValue = SlowRuntimeStub::NotifyInlineCache(workerThread, function);
            ASSERT_TRUE(profileTypeInfoValue.IsProfileTypeInfo());
            JSHandle<ProfileTypeInfo> workerProfileTypeInfo(workerThread, profileTypeInfoValue);
            EXPECT_EQ(workerProfileTypeInfo->GetPeriodIndex(), ProfileTypeInfo::INITIAL_PERIOD_INDEX);
        }
        JSNApi::DestroyJSVM(workerVm);
    });
    workerThread.join();
}

// This fixture explicitly requests the production default. The older JitTest
// fixture pins one worker because it deliberately borrows that worker's VM.
class ParallelJitTest : public testing::Test {
public:
    void SetUp() override
    {
        TestHelper::CreateEcmaVMWithScope(vm_, host_, handles_, false, false, true, true);
        ThreadNativeScope native(host_);
        ASSERT_TRUE(JitTaskpool::GetCurrentTaskpool()->WaitForJitTaskPoolReady());
    }

    void TearDown() override
    {
        if (vm_ != nullptr) {
            TestHelper::DestroyEcmaVMWithScope(vm_, handles_);
        }
    }

protected:
    EcmaVM *vm_ {nullptr};
    JSThread *host_ {nullptr};
    EcmaHandleScope *handles_ {nullptr};
};

struct WorkerRendezvous {
    std::mutex mutex;
    std::condition_variable cv;
    std::set<EcmaVM *> workerVms;
    std::set<uint32_t> indices;
    bool release {false};
};

class RendezvousTask final : public common::Task {
public:
    RendezvousTask(std::shared_ptr<JitTask> task, WorkerRendezvous &rendezvous)
        : common::Task(task->GetHostThread()->GetThreadId()), task_(task), rendezvous_(rendezvous)
    {
    }

    bool Run(uint32_t index) override
    {
        JitAsyncTaskRunScope binding(task_.get());
        EXPECT_TRUE(binding.IsBound());
        if (!binding.IsBound()) {
            task_->FinishWithoutCompile();
            return false;
        }
        auto *compiler = static_cast<JitThread *>(task_->GetCompilerThread());
        EXPECT_EQ(JSThread::GetCurrent(), compiler);
        EXPECT_EQ(JitTaskpool::GetCurrentTaskpool()->GetCompilerVm(), compiler->GetJitVM());
        EXPECT_EQ(compiler->GetHostThread(), task_->GetHostThread());
        EXPECT_EQ(compiler->GetCurrentTask(), task_.get());
        EXPECT_EQ(compiler->GetThreadId(), os::thread::GetCurrentThreadId());
        // A test latch must never block a RUNNING mutator needed by shared GC.
        EXPECT_FALSE(compiler->IsInRunningState());
        std::unique_lock<std::mutex> lock(rendezvous_.mutex);
        rendezvous_.workerVms.insert(compiler->GetJitVM());
        rendezvous_.indices.insert(index);
        rendezvous_.cv.notify_all();
        rendezvous_.cv.wait(lock, [this] { return rendezvous_.release; });
        return true;
    }

private:
    std::shared_ptr<JitTask> task_;
    WorkerRendezvous &rendezvous_;
};

HWTEST_F_L0(ParallelJitTest, DefaultWorkersHaveDistinctVMsAndOverlap)
{
    auto *pool = JitTaskpool::GetCurrentTaskpool();
    uint32_t count = pool->GetWorkerCount();
#if ECMASCRIPT_ENABLE_ARK_STEED
    EXPECT_EQ(count, g_isEnableCMCGC ? 1U : 3U);
#else
    EXPECT_EQ(count, 1U);
#endif
    WorkerRendezvous rendezvous;
    std::vector<std::shared_ptr<JitTask>> tasks;
    JSHandle<JSFunction> empty;
    CString name("worker-rendezvous");
    for (uint32_t i = 0; i < count; ++i) {
        auto task = std::make_shared<JitTask>(
            host_, nullptr, Jit::GetInstance(), empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
            MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
        tasks.push_back(task);
        pool->PostTask(std::make_unique<RendezvousTask>(task, rendezvous));
    }
    bool allEntered;
    {
        ThreadNativeScope native(host_);
        std::unique_lock<std::mutex> lock(rendezvous.mutex);
        allEntered = rendezvous.cv.wait_for(
            lock, RENDEZVOUS_TIMEOUT, [&] { return rendezvous.workerVms.size() == count; });
        // Release even on timeout, so failures cannot strand the worker pool.
        rendezvous.release = true;
        rendezvous.cv.notify_all();
    }
    for (auto &task : tasks) {
        task->WaitFinish();
    }
    EXPECT_TRUE(allEntered);
    EXPECT_EQ(rendezvous.workerVms.size(), count);
    EXPECT_EQ(rendezvous.indices.size(), count);
}

HWTEST_F_L0(ParallelJitTest, DestroyHostDrainsPendingResults)
{
    auto *jit = Jit::GetInstance();
    JSHandle<JSFunction> empty;
    CString name("pending-install-result");
    auto task = std::make_shared<JitTask>(host_, nullptr, jit, empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
                                          MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::ASYNC));
    task->FinishWithoutCompile();
    jit->RequestInstallCode(task);
    std::weak_ptr<JitTask> pending = task;
    task.reset();  // Only the Host installation queue owns the completed task.
    ASSERT_FALSE(pending.expired());
    EXPECT_EQ(jit->GetRunningTaskCnt(vm_), 1U);

    EXPECT_TRUE(jit->IsEnableFastJit());
    TestHelper::DestroyEcmaVMWithScope(vm_, handles_);
    vm_ = nullptr;
    host_ = nullptr;
    handles_ = nullptr;
    EXPECT_TRUE(pending.expired());
}

HWTEST_F_L0(ParallelJitTest, ClearHostWithoutTasksIsRepeatable)
{
    auto *jit = Jit::GetInstance();
    jit->ClearTaskWithVm(vm_);
    jit->ClearTaskWithVm(vm_);
    // A no-op cleanup must not leave skipInstallTask_ set for this Host.
    JSHandle<JSFunction> empty;
    CString name("after-empty-host-cleanup");
    auto task = std::make_shared<JitTask>(host_, nullptr, jit, empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
                                          MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
    EXPECT_EQ(jit->GetRunningTaskCnt(vm_), 1U);
}

HWTEST_F_L0(ParallelJitTest, AcceptsTasksBeyondFormerAdmissionLimits)
{
    auto *jit = Jit::GetInstance();
    auto *pool = JitTaskpool::GetCurrentTaskpool();
    JSHandle<JSFunction> empty;
    CString name("unbounded-admission");
    // Keep all tasks alive to exercise both the former 16/Host and 64/pool limits.
    constexpr size_t taskCount = 65;
    std::vector<std::shared_ptr<JitTask>> tasks;
    for (size_t i = 0; i < taskCount; i++) {
        auto task =
            std::make_shared<JitTask>(host_, nullptr, jit, empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
                                      MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
        bool posted = pool->PostTask(std::make_unique<JitTask::AsyncTask>(task, host_->GetThreadId()));
        EXPECT_TRUE(posted);
        if (!posted) {
            task->FinishWithoutCompile();
        }
        tasks.push_back(std::move(task));
    }
    EXPECT_EQ(jit->GetRunningTaskCnt(vm_), taskCount);
    for (const auto &task : tasks) {
        task->WaitFinish();
        EXPECT_TRUE(task->IsCompileSuccess());
    }
}

#if ECMASCRIPT_ENABLE_ARK_STEED
HWTEST_F_L0(ParallelJitTest, CancelBeforeRunNotifiesSynchronousWaiter)
{
    JSHandle<JSFunction> empty;
    CString name("cancel-before-run");
    auto task = std::make_shared<arksteed::ArkSteedTask>(
        host_, nullptr, Jit::GetInstance(), empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
        MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
    auto asyncTask = std::make_unique<arksteed::ArkSteedTask::AsyncTask>(task, host_->GetThreadId());
    asyncTask->Terminated();
    ASSERT_TRUE(JitTaskpool::GetCurrentTaskpool()->PostTask(std::move(asyncTask)));
    task->WaitFinish();
    EXPECT_TRUE(task->IsFinish());
    EXPECT_FALSE(task->IsCompileSuccess());
    EXPECT_EQ(task->GetCompilerThread(), nullptr);
}

static void StopAndDrainPool(JitTaskpool *pool, WorkerRendezvous &rendezvous,
                             std::shared_ptr<arksteed::ArkSteedTask> &queued, JSThread *host)
{
    {
        ThreadNativeScope native(host);
        {
            std::unique_lock<std::mutex> lock(rendezvous.mutex);
            EXPECT_TRUE(rendezvous.cv.wait_for(lock, RENDEZVOUS_TIMEOUT,
                                               [&] { return rendezvous.workerVms.size() == pool->GetWorkerCount(); }));
        }
        EXPECT_TRUE(pool->PostTask(std::make_unique<arksteed::ArkSteedTask::AsyncTask>(queued, host->GetThreadId())));
        std::atomic<bool> destroyed {false};
        std::thread stopper([&] {
            pool->Destroy();
            destroyed.store(true);
        });
        auto deadline = std::chrono::steady_clock::now() + RENDEZVOUS_TIMEOUT;
        bool stopped = false;
        do {
            stopped = !pool->WaitForJitTaskPoolReady();
            if (stopped) {
                break;
            }
            std::this_thread::yield();
        } while (std::chrono::steady_clock::now() < deadline);
        EXPECT_TRUE(stopped);
        EXPECT_FALSE(destroyed.load());
        if (stopped) {
            EXPECT_FALSE(
                pool->PostTask(std::make_unique<arksteed::ArkSteedTask::AsyncTask>(queued, host->GetThreadId())));
            // Enumeration is not part of the shared contract while draining;
            // teardown-time cancellation is owned by Runner::TerminateThread.
        }
        {
            std::lock_guard<std::mutex> lock(rendezvous.mutex);
            rendezvous.release = true;
            rendezvous.cv.notify_all();
        }
        stopper.join();
        EXPECT_TRUE(destroyed.load());
        EXPECT_FALSE(pool->WaitForJitTaskPoolReady());
        pool->Destroy();
        EXPECT_EQ(pool->GetCompilerVm(), nullptr);
    }
}

HWTEST_F_L0(ParallelJitTest, StopClosesAdmissionAndDrainsWorkers)
{
    auto *pool = JitTaskpool::GetCurrentTaskpool();
    uint32_t count = pool->GetWorkerCount();
    WorkerRendezvous rendezvous;
    std::vector<std::shared_ptr<JitTask>> tasks;
    JSHandle<JSFunction> empty;
    CString name("stop-bound-worker");
    for (uint32_t i = 0; i < count; ++i) {
        auto task = std::make_shared<JitTask>(
            host_, nullptr, Jit::GetInstance(), empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
            MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
        tasks.push_back(task);
        EXPECT_TRUE(pool->PostTask(std::make_unique<RendezvousTask>(task, rendezvous)));
    }
    auto queued = std::make_shared<arksteed::ArkSteedTask>(
        host_, nullptr, Jit::GetInstance(), empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
        MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
    StopAndDrainPool(pool, rendezvous, queued, host_);
    for (auto &task : tasks) {
        task->WaitFinish();
        EXPECT_EQ(task->GetCompilerThread(), nullptr);
    }
    queued->WaitFinish();
    EXPECT_FALSE(queued->IsCompileSuccess());
    EXPECT_EQ(queued->GetCompilerThread(), nullptr);
    tasks.clear();
    queued.reset();
    EXPECT_EQ(Jit::GetInstance()->GetRunningTaskCnt(vm_), 0U);
    {
        ThreadNativeScope native(host_);
        pool->Initialize(true, count);
        ASSERT_TRUE(pool->WaitForJitTaskPoolReady());
        pool->Initialize(true, count == 1 ? 3 : 1);
        EXPECT_EQ(pool->GetWorkerCount(), count);
    }
    auto fresh = std::make_shared<arksteed::ArkSteedTask>(
        host_, nullptr, Jit::GetInstance(), empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
        MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
    auto asyncTask = std::make_unique<arksteed::ArkSteedTask::AsyncTask>(fresh, host_->GetThreadId());
    asyncTask->Terminated();
    ASSERT_TRUE(pool->PostTask(std::move(asyncTask)));
    fresh->WaitFinish();
    EXPECT_FALSE(fresh->IsCompileSuccess());
}

static void PrepareFortText(EcmaVM *vm, JSThread *host, MachineCodeDesc &desc, const std::vector<uint8_t> &bytes,
                            size_t size)
{
    if (desc.isHugeObj) {
        desc.hugeObjRegion = reinterpret_cast<uintptr_t>(
            vm->GetHeap()->GetHugeMachineCodeSpace()->AllocateFort(size + MachineCode::SIZE, host, &desc));
        ASSERT_NE(desc.hugeObjRegion, 0U);
    } else {
        desc.instructionsAddr = vm->GetHeap()->GetMachineCodeSpace()->JitFortAllocate(&desc);
    }
    ASSERT_NE(desc.instructionsAddr, 0U);
    std::copy_n(bytes.data(), bytes.size(), reinterpret_cast<uint8_t *>(desc.instructionsAddr));
    desc.isAsyncCompileMode = true;
}

static void InstallHostFortCode(EcmaVM *vm, JSThread *host, JSHandle<JSFunction> &function, JSHandle<Method> &method,
                                CString &name, bool prepared, size_t codeSize, uintptr_t *installedText = nullptr,
                                std::initializer_list<uint8_t> prefix = {})
{
    // Installation temporaries must not keep the code alive in the caller's next GC.
    EcmaHandleScope installScope(host);
    arksteed::ArkSteedTask task(host, nullptr, Jit::GetInstance(), function,
                                CompilerTier(CompilerTier::Tier::ARKSTEED), name,
                                MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::ASYNC));
    std::vector<uint8_t> bytes(codeSize, 0x5A);
    ASSERT_LE(prefix.size(), bytes.size());
    std::copy(prefix.begin(), prefix.end(), bytes.begin());
    FuncEntryDes entry {};
    entry.funcSize_ = codeSize;
    entry.fpDeltaPrevFrameSp_ = FP_DELTA_PREV_FRAME_SP;
    auto &desc = task.GetMachineCodeDesc();
    desc.codeType = MachineCodeType::ARKSTEED_CODE;
    desc.codeSize = bytes.size();
    size_t size = JitTask::ComputePayLoadSize(desc);
    ASSERT_EQ(desc.instructionsAddr, 0U);
    ASSERT_EQ(desc.hugeObjRegion, 0U);
    EXPECT_EQ(desc.isHugeObj, codeSize > g_maxRegularHeapObjectSize);
#if defined(PANDA_TARGET_MACOS)
    JitWriteScope writeScope;
#endif
    desc.fortAllocationFailed = true;
    if (prepared) {
        ASSERT_NO_FATAL_FAILURE(PrepareFortText(vm, host, desc, bytes, size));
    }
    task.SetCodeData(bytes.data(), bytes.size(), entry);
    if (prepared) {
        EXPECT_EQ(desc.codeAddr, 0U);
    }
    auto *factory = vm->GetFactory();
    TaggedObject *object = factory->NewMachineCodeObject(size, desc);
    ASSERT_NE(object, nullptr);
    desc.hugeObjRegion = 0;
    auto code = factory->SetMachineCodeObjectData(object, size, desc, method);
    ASSERT_FALSE(code.IsEmpty());
    EXPECT_FALSE(desc.fortAllocationFailed);
    EXPECT_EQ(std::memcmp(reinterpret_cast<void *>(code->GetText()), bytes.data(), bytes.size()), 0);
    vm->GetHeap()->GetOrCreateJitFort()->MarkJitFortMemInstalled(code.GetObject<MachineCode>(), desc.isHugeObj);
    if (installedText != nullptr) {
        function->SetJitCompiledFuncEntry(host, code, code->GetIsFastCall());
        function->SetJitMachineCodeCache(host, code);
        *installedText = code->GetText();
    }
    desc.instructionsAddr = 0;
}

HWTEST_F_L0(ParallelJitTest, HostInstallsPreparedAndUnpreparedFortCode)
{
    if (g_isEnableCMCGC || !Jit::GetInstance()->IsEnableJitFort()) {
        GTEST_SKIP() << "Requires the supported non-CMC Fort path";
    }
    struct RestoreAsyncCopyOptions {
        JSRuntimeOptions &options;
        bool hostValue;
        bool jitValue;
        ~RestoreAsyncCopyOptions()
        {
            options.SetEnableAsyncCopyToFort(hostValue);
            Jit::GetInstance()->SetEnableAsyncCopyToFort(jitValue);
        }
    } restore {vm_->GetJSOptions(), vm_->GetJSOptions().GetEnableAsyncCopyToFort(),
               Jit::GetInstance()->IsEnableAsyncCopyToFort()};
    JSHandle<JSFunction> function(vm_->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(host_, function->GetMethod(host_));
    CString name("host-fort-copy");
    for (bool prepared : {false, true}) {
        vm_->GetJSOptions().SetEnableAsyncCopyToFort(prepared);
        Jit::GetInstance()->SetEnableAsyncCopyToFort(prepared);
        for (size_t codeSize : {size_t(32), size_t(g_maxRegularHeapObjectSize) + 64}) {
            InstallHostFortCode(vm_, host_, function, method, name, prepared, codeSize);
        }
    }
}

static constexpr size_t COLD_TEST_CODE_SIZE = 32_KB;
static JSHandle<JSFunction> NewColdTestFunction(EcmaVM *vm, JSThread *host, JSHandle<Method> method)
{
    auto fn = vm->GetFactory()->NewJSFunction(vm->GetGlobalEnv(), method);
    auto feedback = vm->GetFactory()->NewProfileTypeInfo(2);
    JSFunction::SetProfileTypeInfo(host, fn, JSHandle<JSTaggedValue>(feedback));
    return fn;
}

static std::vector<uintptr_t> FillFort(JitFort *fort, MachineCodeDesc &request)
{
    std::vector<uintptr_t> reserved;
    while (uintptr_t addr = fort->Allocate(&request)) {
        reserved.push_back(addr);
    }
    return reserved;
}

static void CheckReplacementEntry(EcmaVM *vm, JSThread *host, JSHandle<Method> method, uintptr_t text, size_t codeSize)
{
    auto *heap = vm->GetHeap();
    const bool prepared = vm->GetJSOptions().GetEnableAsyncCopyToFort();
    CString name("replacement-fort-block");
    // Install a second MachineCode with its own entry. A later collection must not
    // clear or release the block now owned by the replacement.
    auto replacement = NewColdTestFunction(vm, host, method);
    uintptr_t reused = 0;
#if defined(PANDA_TARGET_AMD64)
    // mov eax, 42; ret
    constexpr uint8_t result = 42;
    InstallHostFortCode(vm, host, replacement, method, name, prepared, codeSize, &reused,
                        {0xB8, result, 0, 0, 0, 0xC3});
#elif defined(PANDA_TARGET_ARM64)
    // mov w0, #42; ret
    constexpr uint8_t result = 42;
    InstallHostFortCode(vm, host, replacement, method, name, prepared, codeSize, &reused,
                        {0x40, 0x05, 0x80, 0x52, 0xC0, 0x03, 0x5F, 0xD6});
#endif
    ASSERT_EQ(reused, text);
    auto *start = reinterpret_cast<char *>(reused);
    __builtin___clear_cache(start, start + codeSize);
    using Entry = uint32_t (*)();
    EXPECT_EQ(reinterpret_cast<Entry>(replacement->GetCodeEntry())(), result);
    vm->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_EQ(replacement->GetCodeEntry(), reused);
    EXPECT_EQ(reinterpret_cast<Entry>(replacement->GetCodeEntry())(), result);
    {
        auto *current = MachineCode::Cast(replacement->GetMachineCode(host).GetTaggedObject());
        current->ResetAge();
    }
    vm->CollectGarbage(TriggerGCType::OLD_GC);
    heap->GetSweeper()->EnsureAllTaskFinished();
    EXPECT_TRUE(replacement->IsCompiledCode());
    ASSERT_EQ(replacement->GetCodeEntry(), reused);
    EXPECT_EQ(reinterpret_cast<Entry>(replacement->GetCodeEntry())(), result);
}

static void CheckFortAllocationFailureReason(JitFort *fort, const MachineCodeDesc &request)
{
    EXPECT_TRUE(request.fortAllocationFailed);
    auto oversized = request;
    oversized.instructionsSize = SIZE_MAX;
    EXPECT_EQ(fort->Allocate(&oversized), 0U);
    EXPECT_FALSE(oversized.fortAllocationFailed);
}

static void PrepareColdJitCodeBlockReuse(EcmaVM *vm, JSThread *host, JSHandle<JSFunction> function,
                                         TriggerGCType type, size_t codeSize, bool sweepInstallationMarks,
                                         MachineCodeDesc &request, uintptr_t &text, uintptr_t &weak)
{
    const bool prepared = vm->GetJSOptions().GetEnableAsyncCopyToFort();
    JSHandle<Method> method(host, function->GetMethod(host));
    CString name("cold-fort-block");
    {
        EcmaHandleScope install(host);
        InstallHostFortCode(vm, host, function, method, name, prepared, codeSize, &text);
        ASSERT_NE(text, 0U);
        auto value = function->GetMachineCode(host);
        request.isHugeObj = codeSize > g_maxRegularHeapObjectSize;
        request.instructionsSize = MachineCode::Cast(value.GetTaggedObject())->GetInstructionsSize();
        weak = host->SetWeak(host->NewGlobalHandle(value.GetRawData()), nullptr, [](void *) {});
    }
    vm->CollectGarbage(TriggerGCType::YOUNG_GC);
    ASSERT_TRUE(function->IsCompiledCode());
    ASSERT_NE(*reinterpret_cast<JSTaggedType *>(weak), JSTaggedValue::Undefined().GetRawData());

    // Consume installation marks in a normal live-code sweep before testing steady-state reuse.
    if (sweepInstallationMarks) {
        vm->CollectGarbage(type);
        vm->GetHeap()->GetSweeper()->EnsureAllTaskFinished();
        ASSERT_TRUE(function->IsCompiledCode());
        ASSERT_TRUE(function->GetMachineCode(host).IsHeapObject());
    }
}

static void CheckColdJitCodeBlockReuse(EcmaVM *vm, JSThread *host, TriggerGCType type,
                                       size_t codeSize = COLD_TEST_CODE_SIZE, bool sweepInstallationMarks = true)
{
    if (!Jit::GetInstance()->IsEnableJitFort()) {
        GTEST_SKIP() << "Requires a local Fort";
    }
    auto *heap = vm->GetHeap();
    auto *fort = heap->GetOrCreateJitFort();
    constexpr uint32_t coldAgeSeconds = 2;
    vm->GetJSOptions().SetJitColdCodeAgeThreshold(coldAgeSeconds);
    JSHandle<JSFunction> array(vm->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(host, array->GetMethod(host));
    auto function = NewColdTestFunction(vm, host, method);
    JSHandle<JSTaggedValue> feedback(host, function->GetProfileTypeInfo(host));
    uintptr_t text = 0;
    uintptr_t weak = 0;
    MachineCodeDesc request{};
    ASSERT_NO_FATAL_FAILURE(PrepareColdJitCodeBlockReuse(vm, host, function, type, codeSize,
                                                         sweepInstallationMarks, request, text, weak));
    // Leave no other block of this size. Awaiting-install reservations survive the collection.
    auto reserved = FillFort(fort, request);
    ASSERT_TRUE(fort->IsCapacityExhausted());
    CheckFortAllocationFailureReason(fort, request);
    MachineCode::Cast(function->GetMachineCode(host).GetTaggedObject())->SetAge(coldAgeSeconds);
    vm->CollectGarbage(type);
    ASSERT_EQ(heap->GetGCType(), type);
    heap->GetSweeper()->WaitAllTaskFinished();
    heap->GetSweeper()->TryFillSweptRegion();
    EXPECT_FALSE(function->IsCompiledCode());
    EXPECT_TRUE(function->GetMachineCode(host).IsUndefined());
    EXPECT_EQ(*reinterpret_cast<JSTaggedType *>(weak), JSTaggedValue::Undefined().GetRawData());
    EXPECT_EQ(function->GetProfileTypeInfo(host), feedback.GetTaggedValue());
    if (!sweepInstallationMarks) {
        // The first sweep consumes the allocation marks without freeing this block.
        EXPECT_EQ(fort->Allocate(&request), 0U);
        vm->CollectGarbage(type);
        heap->GetSweeper()->EnsureAllTaskFinished();
        heap->GetSweeper()->TryFillSweptRegion();
    }
    ASSERT_NO_FATAL_FAILURE(CheckReplacementEntry(vm, host, method, text, codeSize));
    EXPECT_EQ(*reinterpret_cast<JSTaggedType *>(weak), JSTaggedValue::Undefined().GetRawData());
    for (uintptr_t addr : reserved) {
        fort->ClearJitFortMemAwaitInstall(addr, fort->FortAllocSize(request.instructionsSize));
    }
    host->DisposeGlobalHandle(weak);
}

HWTEST_F_L0(ParallelJitTest, CollectionsWithoutCodeDoNotCreateFort)
{
    auto *heap = vm_->GetHeap();
    ASSERT_EQ(heap->GetJitFort(), nullptr);
    for (auto type : {TriggerGCType::YOUNG_GC, TriggerGCType::OLD_GC, TriggerGCType::FULL_GC}) {
        vm_->CollectGarbage(type);
        heap->GetSweeper()->EnsureAllTaskFinished();
        EXPECT_EQ(heap->GetJitFort(), nullptr);
    }
}

HWTEST_F_L0(ParallelJitTest, DisabledJitPreservesColdEntry)
{
    JSHandle<JSFunction> array(vm_->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(host_, array->GetMethod(host_));
    auto function = NewColdTestFunction(vm_, host_, method);
    CString name("disabled-jit-cold-entry");
    uintptr_t text = 0;
    InstallHostFortCode(vm_, host_, function, method, name, true, COLD_TEST_CODE_SIZE, &text);
    ASSERT_NE(text, 0U);
    ASSERT_NE(vm_->GetHeap()->GetJitFort(), nullptr);
    auto *jit = Jit::GetInstance();
    struct RestoreJit {
        Jit *jit;
        const JSRuntimeOptions &options;
        ~RestoreJit() { jit->SetEnableOrDisable(options, true, false); }
    } restore{jit, vm_->GetJSOptions()};
    jit->SetEnableOrDisable(vm_->GetJSOptions(), false, false);
    ASSERT_FALSE(vm_->IsEnableFastJit());
    for (auto type : {TriggerGCType::OLD_GC, TriggerGCType::FULL_GC}) {
        MachineCode::Cast(function->GetMachineCode(host_).GetTaggedObject())->SetAge(UINT32_MAX);
        vm_->CollectGarbage(type);
        vm_->GetHeap()->GetSweeper()->EnsureAllTaskFinished();
        ASSERT_TRUE(function->IsCompiledCode());
        ASSERT_TRUE(function->GetMachineCode(host_).IsHeapObject());
        EXPECT_EQ(MachineCode::Cast(function->GetMachineCode(host_).GetTaggedObject())->LoadAge(), UINT32_MAX);
    }
}

HWTEST_F_L0(ParallelJitTest, ColdCollectionsReclaimAndReuseFortBlocks)
{
    for (auto type : {TriggerGCType::OLD_GC, TriggerGCType::FULL_GC}) {
        for (size_t size : {COLD_TEST_CODE_SIZE, size_t(g_maxRegularHeapObjectSize) + 64}) {
            for (bool sweepInstallationMarks : {false, true}) {
                SCOPED_TRACE(testing::Message() << "GC=" << static_cast<int>(type) << " size=" << size
                                               << " sweepInstallationMarks=" << sweepInstallationMarks);
                // Release the previous scenario's code before checking exact block reuse.
                vm_->CollectGarbage(TriggerGCType::FULL_GC);
                vm_->GetHeap()->GetSweeper()->EnsureAllTaskFinished();
                EcmaHandleScope scope(host_);
                ASSERT_NO_FATAL_FAILURE(CheckColdJitCodeBlockReuse(vm_, host_, type, size, sweepInstallationMarks));
            }
        }
    }
}

#if ECMASCRIPT_ENABLE_ARK_STEED
static void CheckDeoptimizedColdCandidate(EcmaVM *vm, JSThread *host, JSHandle<JSFunction> function,
                                          JSHandle<Method> method)
{
    auto *heap = vm->GetHeap();
    auto *holder = heap->GetWorkManager()->GetWorkNodeHolder(MAIN_THREAD_INDEX);
    MachineCode::Cast(function->GetMachineCode(host).GetTaggedObject())->SetAge(UINT32_MAX);
    ASSERT_TRUE(JitFort::AgeAndTryDeferJitCode(*function, holder));
    Deoptimizier::ClearCompiledCodeStatusWhenDeopt(host, *function, *method, kungfu::DeoptType::NOTINT1, true);
    ASSERT_TRUE(function->GetMachineCode(host).IsUndefined());
    auto entry = function->GetCodeEntry();
    auto decision = method->GetTieringDecision();
    auto budget = method->GetHotnessCounter();
    heap->GetJitFort()->DetachColdJitCode(heap);
    EXPECT_TRUE(function->GetMachineCode(host).IsUndefined());
    EXPECT_FALSE(function->IsCompiledCode());
    EXPECT_EQ(function->GetCodeEntry(), entry);
    EXPECT_EQ(method->GetTieringDecision(), decision);
    EXPECT_EQ(method->GetHotnessCounter(), budget);
    EXPECT_EQ(holder->GetColdJitCodeCandidateQueue()->PopBack(), nullptr);
}

HWTEST_F_L0(ParallelJitTest, CandidateCleanupPreservesReplacementBinding)
{
    if (!Jit::GetInstance()->IsEnableJitFort()) {
        GTEST_SKIP() << "Requires Fort marking";
    }
    auto *heap = vm_->GetHeap();
    auto *fort = heap->GetOrCreateJitFort();
    JSHandle<JSFunction> array(vm_->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(host_, array->GetMethod(host_));
    auto function = NewColdTestFunction(vm_, host_, method);
    auto replacement = NewColdTestFunction(vm_, host_, method);
    CString name("cold-candidate-replacement");
    uintptr_t oldText = 0;
    uintptr_t newText = 0;
    InstallHostFortCode(vm_, host_, function, method, name, true, 32, &oldText);
    InstallHostFortCode(vm_, host_, replacement, method, name, true, 32, &newText);
    JSHandle<MachineCode> oldCode(host_, function->GetMachineCode(host_));
    JSHandle<MachineCode> newCode(host_, replacement->GetMachineCode(host_));
    oldCode->SetAge(vm_->GetJSOptions().GetJitColdCodeAgeThreshold());
    auto *manager = heap->GetWorkManager();
    manager->Finish();
    manager->Initialize(TriggerGCType::OLD_GC, ParallelGCTaskPhase::HANDLE_GLOBAL_POOL_TASK);
    fort->BeginColdJitCodeMark(heap);
    ASSERT_TRUE(JitFort::AgeAndTryDeferJitCode(
        *function, heap->GetWorkManager()->GetWorkNodeHolder(MAIN_THREAD_INDEX)));
    function->SetJitCompiledFuncEntry(host_, newCode, newCode->GetIsFastCall());
    function->SetJitMachineCodeCache(host_, newCode);
    // The replacement is independently alive when candidates are consumed.
    Region::ObjectAddressToRange(*newCode)->NonAtomicMark(*newCode);
    // The old version no longer belongs to the current entry.
    Region::ObjectAddressToRange(*oldCode)->ClearMark(*oldCode);
    auto decision = method->GetTieringDecision();
    auto budget = method->GetHotnessCounter();
    fort->DetachColdJitCode(heap);
    EXPECT_TRUE(function->IsCompiledCode());
    EXPECT_EQ(function->GetMachineCode(host_), newCode.GetTaggedValue());
    EXPECT_EQ(function->GetCodeEntry(), newText);
    auto *cell = ProfileTypeInfoCell::Cast(function->GetRawProfileTypeInfo(host_));
    ASSERT_TRUE(cell->GetMachineCode(host_).IsWeak());
    EXPECT_EQ(cell->GetMachineCode(host_).GetWeakReferent(), *newCode);
    EXPECT_EQ(method->GetTieringDecision(), decision);
    EXPECT_EQ(method->GetHotnessCounter(), budget);
    EXPECT_EQ(oldCode->GetText(), oldText);
    ASSERT_NO_FATAL_FAILURE(CheckDeoptimizedColdCandidate(vm_, host_, function, method));
    manager->Finish();
}
#endif

static void CheckFailedFortInstallState(JSThread *host, JSHandle<JSFunction> function, JSHandle<Method> method)
{
    CString name("failed-fort-install-state");
    for (bool allocationFailed : {false, true}) {
        for (auto decision : {TieringDecision::ARKSTEED_SUBMITTED, TieringDecision::DISABLED,
                              TieringDecision::PREHEATED}) {
            SCOPED_TRACE(testing::Message() << "allocationFailed=" << allocationFailed
                                           << " decision=" << static_cast<int>(decision));
            method->SetTieringDecision(decision);
            method->SetHotnessCounter(TieringManager::MAX_BUDGET);
            function->SetJitCompilingFlag(true);
            arksteed::ArkSteedTask task(host, nullptr, Jit::GetInstance(), function,
                                       CompilerTier(CompilerTier::Tier::ARKSTEED), name,
                                       MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::ASYNC));
            task.SetCompileFailed();
            task.GetMachineCodeDesc().fortAllocationFailed = allocationFailed;
            task.InstallCode();
            EXPECT_FALSE(function->IsJitCompiling());
            bool retry = allocationFailed && decision == TieringDecision::ARKSTEED_SUBMITTED;
            EXPECT_EQ(method->GetTieringDecision(), retry ? TieringDecision::PREHEATED : decision);
            EXPECT_EQ(method->GetHotnessCounter(),
                      retry ? TieringManager::HotnessBudgetFor(host, method) : TieringManager::MAX_BUDGET);
        }
    }
}

HWTEST_F_L0(ParallelJitTest, ColdRetirementPreservesSiblingCacheAndDisabledMethod)
{
    if (!Jit::GetInstance()->IsEnableJitFort()) {
        GTEST_SKIP() << "Requires Fort marking";
    }
    JSHandle<JSFunction> array(vm_->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(host_, array->GetMethod(host_));
    auto originalDecision = method->GetTieringDecision();
    auto originalBudget = method->GetHotnessCounter();
    CString name("cold-retirement-shared-cache");
    for (auto type : {TriggerGCType::OLD_GC, TriggerGCType::FULL_GC}) {
        EcmaHandleScope scope(host_);
        auto cold = NewColdTestFunction(vm_, host_, method);
        auto hot = NewColdTestFunction(vm_, host_, method);
        uintptr_t coldText = 0;
        uintptr_t hotText = 0;
        InstallHostFortCode(vm_, host_, cold, method, name, true, 32, &coldText);
        InstallHostFortCode(vm_, host_, hot, method, name, true, 32, &hotText);
        cold->SetRawProfileTypeInfo(host_, hot->GetRawProfileTypeInfo(host_));
        MachineCode::Cast(cold->GetMachineCode(host_).GetTaggedObject())->SetAge(
            vm_->GetJSOptions().GetJitColdCodeAgeThreshold());
        MachineCode::Cast(hot->GetMachineCode(host_).GetTaggedObject())->ResetAge();
        method->SetTieringDecision(TieringDecision::DISABLED);
        method->SetHotnessCounter(TieringManager::MAX_BUDGET);
        vm_->CollectGarbage(type);
        vm_->GetHeap()->GetSweeper()->EnsureAllTaskFinished();
        EXPECT_FALSE(cold->IsCompiledCode());
        EXPECT_TRUE(hot->IsCompiledCode());
        EXPECT_EQ(hot->GetCodeEntry(), hotText);
        auto *cell = ProfileTypeInfoCell::Cast(hot->GetRawProfileTypeInfo(host_));
        EXPECT_EQ(cell->GetMachineCode(host_), hot->GetMachineCode(host_).CreateAndGetWeakRef());
        EXPECT_EQ(method->GetTieringDecision(), TieringDecision::DISABLED);
        EXPECT_EQ(method->GetHotnessCounter(), TieringManager::MAX_BUDGET);
    }
    auto function = NewColdTestFunction(vm_, host_, method);
    ASSERT_NO_FATAL_FAILURE(CheckFailedFortInstallState(host_, function, method));
    method->SetTieringDecision(originalDecision);
    method->SetHotnessCounter(originalBudget);
}

static bool AreColdJitCodeCandidatesEmpty(WorkManager *manager)
{
    for (uint32_t i = 0; i < manager->GetTotalThreadNum(); i++) {
        auto *holder = manager->GetWorkNodeHolder(i);
        auto *queue = holder->GetColdJitCodeCandidateQueue();
        auto *function = queue == nullptr ? nullptr : queue->PopBack();
        if (function != nullptr) {
            queue->PushBack(function);
            return false;
        }
    }
    return true;
}

static void CheckConcurrentColdCandidates(EcmaVM *vm, JSThread *host, TriggerGCType collection)
{
    auto *heap = vm->GetHeap();
    auto *marker = heap->GetConcurrentMarker();
    marker->EnableConcurrentMarking(EnableConcurrentMarkType::ENABLE);
    ASSERT_TRUE(marker->IsEnabled());
    JSHandle<JSFunction> array(vm->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(host, array->GetMethod(host));
    auto function = NewColdTestFunction(vm, host, method);
    CString name("concurrent-cold-candidate");
    uintptr_t text = 0;
    uintptr_t weak = 0;
    {
        EcmaHandleScope installScope(host);
        constexpr uint32_t instructionSize = 32;
        InstallHostFortCode(vm, host, function, method, name, true, instructionSize, &text);
        auto value = function->GetMachineCode(host);
        MachineCode::Cast(value.GetTaggedObject())->SetAge(vm->GetJSOptions().GetJitColdCodeAgeThreshold());
        weak = host->SetWeak(host->NewGlobalHandle(value.GetRawData()), nullptr, [](void *) {});
    }
    heap->SetMarkType(MarkType::MARK_FULL);
    marker->Mark();
    ASSERT_TRUE(heap->CheckOngoingConcurrentMarking());
    heap->WaitRunningMarkTaskFinished();
    ASSERT_FALSE(AreColdJitCodeCandidatesEmpty(heap->GetWorkManager()));
    EXPECT_TRUE(function->IsCompiledCode());
    vm->CollectGarbage(collection);
    heap->GetSweeper()->EnsureAllTaskFinished();
    EXPECT_FALSE(function->IsCompiledCode());
    EXPECT_TRUE(function->GetMachineCode(host).IsUndefined());
    EXPECT_EQ(ObjectSlot(weak).GetTaggedValue(), JSTaggedValue::Undefined());
    EXPECT_TRUE(AreColdJitCodeCandidatesEmpty(heap->GetWorkManager()));
    host->DisposeGlobalHandle(weak);
}

HWTEST_F_L0(ParallelJitTest, ColdCollectionsFinishConcurrentCandidates)
{
    for (auto type : {TriggerGCType::OLD_GC, TriggerGCType::FULL_GC}) {
        SCOPED_TRACE(testing::Message() << "GC=" << static_cast<int>(type));
        EcmaHandleScope scope(host_);
        ASSERT_NO_FATAL_FAILURE(CheckConcurrentColdCandidates(vm_, host_, type));
    }
}

static void CheckColdJitCodeAgeClock(EcmaVM *vm, JSThread *host)
{
    if (!Jit::GetInstance()->IsEnableJitFort()) {
        GTEST_SKIP() << "Requires a local Fort clock";
    }
    JSHandle<JSFunction> array(vm->GetGlobalEnv()->GetArrayFunction());
    JSHandle<Method> method(host, array->GetMethod(host));
    auto function = NewColdTestFunction(vm, host, method);
    CString name("cold-code-age-clock");
    uintptr_t text = 0;
    ASSERT_EQ(vm->GetHeap()->GetJitFort(), nullptr);
    constexpr size_t instructionSize = 32;
    InstallHostFortCode(vm, host, function, method, name, true, instructionSize, &text);
    ASSERT_NE(text, 0U);
    auto *fort = vm->GetHeap()->GetJitFort();
    ASSERT_NE(fort, nullptr);
    JSHandle<MachineCode> code(host, function->GetMachineCode(host));
    code->SetAge(1);
    auto *manager = vm->GetHeap()->GetWorkManager();
    manager->Finish();
    manager->Initialize(TriggerGCType::OLD_GC, ParallelGCTaskPhase::HANDLE_GLOBAL_POOL_TASK);
    struct Observation {
        int64_t milliseconds;
        uint32_t age;
    };
    const Observation observations[] = {
        {100000, 1}, {100600, 1}, {101200, 2}, {101900, 2}, {102100, 2}, {102200, 3},
        {(static_cast<int64_t>(UINT32_MAX) + 200) * 1000, UINT32_MAX}
    };
    auto baseline = std::chrono::steady_clock::now().time_since_epoch() -
                    std::chrono::seconds(static_cast<int64_t>(UINT32_MAX) + 200);
    // Inject the clock directly: first sample, subsecond accumulation, discarded remainder and saturation.
    // End at the current time so teardown does not observe a future baseline. Discard candidates without detaching.
    for (const auto &observation : observations) {
        SCOPED_TRACE(testing::Message() << "milliseconds=" << observation.milliseconds);
        fort->UpdateJitCodeAgeDelta(baseline + std::chrono::milliseconds(observation.milliseconds));
        JitFort::AgeAndTryDeferJitCode(*function, manager->GetWorkNodeHolder(MAIN_THREAD_INDEX));
        EXPECT_EQ(code->LoadAge(), observation.age);
    }
    manager->Finish();
}

HWTEST_F_L0(ParallelJitTest, JitCodeAgeUsesElapsedSecondsAndSaturates)
{
    alignas(MachineCode) std::array<uint8_t, MachineCode::SIZE> storage{};
    auto *code = reinterpret_cast<MachineCode *>(storage.data());
    code->ResetAge();
    code->IncreaseAge(0);
    EXPECT_EQ(code->LoadAge(), 0U);
    code->IncreaseAge(180);
    EXPECT_EQ(code->LoadAge(), 1U);
    code->IncreaseAge(178);
    EXPECT_EQ(code->LoadAge(), 179U);
    code->IncreaseAge(1);
    EXPECT_EQ(code->LoadAge(), 180U);
    code->IncreaseAge(UINT32_MAX);
    EXPECT_EQ(code->LoadAge(), UINT32_MAX);
    code->IncreaseAge(1);
    EXPECT_EQ(code->LoadAge(), UINT32_MAX);
    code->ResetAge();
    code->IncreaseAge(2);
    EXPECT_EQ(code->LoadAge(), 1U);
    // Allocation-triggered debug GC must not initialize the clock before its first injected sample.
    struct RestoreForceGC {
        EcmaVM *vm;
        bool enabled;
        ~RestoreForceGC() { vm->SetEnableForceGC(enabled); }
    } restore {vm_, vm_->GetJSOptions().EnableForceGC()};
    vm_->SetEnableForceGC(false);
    ASSERT_NO_FATAL_FAILURE(CheckColdJitCodeAgeClock(vm_, host_));
}

HWTEST_F_L0(ParallelJitTest, DiscardedFortCodeReleasesReservations)
{
    if (g_isEnableCMCGC || !Jit::GetInstance()->IsEnableJitFort()) {
        GTEST_SKIP() << "Requires the supported non-CMC Fort path";
    }
    auto *heap = vm_->GetHeap();
    auto *fort = heap->GetOrCreateJitFort();
    auto *allocator = heap->GetHeapRegionAllocator();
    JSHandle<JSFunction> empty;
    CString name("discard-fort-code");
    for (size_t codeSize : {size_t(32), size_t(g_maxRegularHeapObjectSize) + 64}) {
        for (bool copied : {false, true}) {
            size_t memoryBefore = allocator->GetAnnoMemoryUsage();
            uintptr_t text = 0;
            auto isReserved = [&]() {
                auto *region = fort->ObjectAddressToRange(text);
                bool reserved = !region->AtomicMark(reinterpret_cast<void *>(text));
                if (!reserved) {
                    region->ClearMark(reinterpret_cast<void *>(text));
                }
                return reserved;
            };
            {
                arksteed::ArkSteedTask task(
                    host_, nullptr, Jit::GetInstance(), empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
                    MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::ASYNC));
                auto &desc = task.GetMachineCodeDesc();
                desc.codeType = MachineCodeType::ARKSTEED_CODE;
                desc.codeSize = codeSize;
                size_t size = JitTask::ComputePayLoadSize(desc);
                if (desc.isHugeObj) {
                    desc.hugeObjRegion = reinterpret_cast<uintptr_t>(
                        heap->GetHugeMachineCodeSpace()->AllocateFort(size + MachineCode::SIZE, host_, &desc));
                    ASSERT_NE(desc.hugeObjRegion, 0U);
                } else {
                    desc.instructionsAddr = heap->GetMachineCodeSpace()->JitFortAllocate(&desc);
                }
                text = desc.instructionsAddr;
                ASSERT_NE(text, 0U);
                desc.isAsyncCompileMode = copied;
                EXPECT_TRUE(isReserved());
            }
            EXPECT_FALSE(isReserved());
            EXPECT_EQ(allocator->GetAnnoMemoryUsage(), memoryBefore);
        }
    }
}

HWTEST_F_L0(ParallelJitTest, CancelledAsyncTaskClearsCompilingFlag)
{
    auto *pool = JitTaskpool::GetCurrentTaskpool();
    uint32_t count = pool->GetWorkerCount();
    JSHandle<GlobalEnv> env = vm_->GetGlobalEnv();
    auto function = vm_->GetFactory()->NewJSFunction(env);
    function->SetJitCompilingFlag(true);
    CString name("cancelled-async");
    auto task = std::make_shared<arksteed::ArkSteedTask>(
        host_, nullptr, Jit::GetInstance(), function, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
        MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::ASYNC));
    auto asyncTask = std::make_unique<arksteed::ArkSteedTask::AsyncTask>(task, host_->GetThreadId());
    asyncTask->Terminated();
    ASSERT_TRUE(pool->PostTask(std::move(asyncTask)));
    task->WaitFinish();
    // FINISH precedes completion-queue publication. Join completes publication
    // before the Host consumes the failed result; no task is resubmitted.
    {
        ThreadNativeScope native(host_);
        pool->Destroy();
    }
    EXPECT_FALSE(task->IsCompileSuccess());
    EXPECT_EQ(task->GetCompilerThread(), nullptr);
    EXPECT_EQ(task->GetCompilerTask(), nullptr);
    Jit::GetInstance()->InstallTasks(host_);
    EXPECT_FALSE(function->IsJitCompiling());
    task.reset();
    EXPECT_EQ(Jit::GetInstance()->GetRunningTaskCnt(vm_), 0U);
    {
        ThreadNativeScope native(host_);
        pool->Initialize(true, count);
        ASSERT_TRUE(pool->WaitForJitTaskPoolReady());
    }
}

HWTEST_F_L0(ParallelJitTest, CancelledArkSteedTaskDoesNotBindAWorker)
{
    JSHandle<JSFunction> empty;
    CString name("cancel-arksteed-before-run");
    auto task = std::make_shared<arksteed::ArkSteedTask>(
        host_, nullptr, Jit::GetInstance(), empty, CompilerTier(CompilerTier::Tier::ARKSTEED), name,
        MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
    auto asyncTask = std::make_unique<arksteed::ArkSteedTask::AsyncTask>(task, host_->GetThreadId());
    asyncTask->Terminated();
    ASSERT_TRUE(JitTaskpool::GetCurrentTaskpool()->PostTask(std::move(asyncTask)));
    task->WaitFinish();
    EXPECT_TRUE(task->IsFinish());
    EXPECT_FALSE(task->IsCompileSuccess());
    EXPECT_EQ(task->GetCompilerThread(), nullptr);
    EXPECT_EQ(task->GetCompilerTask(), nullptr);
}

HWTEST_F_L0(ParallelJitTest, DetachedOutputDoesNotBorrowCompilerBuffers)
{
    JSHandle<JSFunction> empty;
    CString name("detached-output");
    for (bool prepared : {false, true}) {
        arksteed::ArkSteedTask task(host_, nullptr, Jit::GetInstance(), empty,
                                    CompilerTier(CompilerTier::Tier::ARKSTEED), name,
                                    MachineCode::INVALID_OSR_OFFSET, JitCompileMode(JitCompileMode::Mode::SYNC));
        auto &desc = task.GetMachineCodeDesc();
        desc.isAsyncCompileMode = prepared;
        {
            std::vector<uint8_t> code {1, 2, 3, 4};
            FuncEntryDes entry {};
            entry.fpDeltaPrevFrameSp_ = FP_DELTA_PREV_FRAME_SP;
            entry.funcSize_ = code.size();
            task.SetCodeData(prepared ? nullptr : code.data(), code.size(), entry);
            code.assign(code.size(), 0);
            entry.fpDeltaPrevFrameSp_ = 0;
        }
        ASSERT_EQ(desc.codeSize, 4U);
        if (prepared) {
            EXPECT_EQ(desc.codeAddr, 0U);
        } else {
            EXPECT_EQ(reinterpret_cast<const uint8_t *>(desc.codeAddr)[0], 1);
        }
        auto *entry = reinterpret_cast<const FuncEntryDes *>(desc.funcEntryDesAddr);
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(entry->fpDeltaPrevFrameSp_, FP_DELTA_PREV_FRAME_SP);
        EXPECT_EQ(entry->funcSize_, 4U);
    }
}
#endif
}  // namespace panda::test
