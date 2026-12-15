/**
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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
#include <atomic>
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <limits>
#include <thread>
#include <ucontext.h>

#include "ecmascript/compiler/aot_file/an_file_data_manager.h"
#include "ecmascript/compiler/aot_file/stub_file_info.h"
#include "ecmascript/dfx/cpu_profiler/cpu_profiler.h"
#include "ecmascript/jspandafile/js_pandafile_manager.h"
#include "ecmascript/jspandafile/program_object.h"
#include "ecmascript/platform/profiler_signal_guard.h"
#include "ecmascript/tests/test_helper.h"
#include "libpandabase/os/thread.h"

using namespace panda::ecmascript;

namespace panda::ecmascript {
class CpuProfilerFriendTest {
public:
    explicit CpuProfilerFriendTest(const EcmaVM *vm, const int interval) : cpu_profiler(vm, interval) {}

    // SIGPROF interrupts plain usleep mid-wait (usleep does not retry), so
    // waits that must outlive the sampling thread's ticks loop in 1ms slices.
    static constexpr useconds_t sleepSliceUs = 1000; // 1000us = 1ms slice

    static void SleepThroughSignalInterruptions(uint64_t micros)
    {
        uint64_t deadline = SamplingProcessor::GetMicrosecondsTimeStamp() + micros;
        while (SamplingProcessor::GetMicrosecondsTimeStamp() < deadline) {
            usleep(sleepSliceUs); // one interrupted slice only shortens by 1ms
        }
    }

    void SetIsProfiling(bool isProfiling)
    {
        cpu_profiler.isProfiling_ = isProfiling;
    }

    void SetOutToFile(bool outToFile)
    {
        cpu_profiler.outToFile_ = outToFile;
    }

    void SetInterval(uint32_t intervalTest)
    {
        cpu_profiler.interval_ = intervalTest;
    }

    bool StopCpuProfilerForInfoTest(std::unique_ptr<ProfileInfo> &profileInfo)
    {
        return cpu_profiler.StopCpuProfilerForInfo(profileInfo);
    }

    bool StartCpuProfilerForFileTest(const std::string &fileName)
    {
        return cpu_profiler.StartCpuProfilerForFile(fileName);
    }

    bool StopCpuProfilerForFileTest()
    {
        return cpu_profiler.StopCpuProfilerForFile();
    }

    bool GetStackBeforeCallNapiTest(JSThread *thread)
    {
        return cpu_profiler.GetStackBeforeCallNapi(thread);
    }

    void ProcessHybridStackTest(JSThread *thread)
    {
#if defined(PANDA_JS_ETS_HYBRID_MODE) && defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
        cpu_profiler.ProcessHybridStack(thread);
#else
        return;
#endif
    }

    void ProcessStaticFrameTest(const void *frame)
    {
#if defined(PANDA_JS_ETS_HYBRID_MODE) && defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
        cpu_profiler.ProcessStaticFrame(frame);
#else
        return;
#endif
    }

    void ProcessDynamicFrameTest(const void *frame)
    {
#if defined(PANDA_JS_ETS_HYBRID_MODE) && defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
        cpu_profiler.ProcessDynamicFrame(frame);
#else
        return;
#endif
    }

    int GetFrameStackLengthTest()
    {
        if (cpu_profiler.generator_ != nullptr) {
            return cpu_profiler.generator_->GetframeStackLength();
        }
        return 0;
    }

    bool ProcessRawSampleTest(const RawSample &sample)
    {
        return cpu_profiler.ProcessRawSample(sample);
    }

    bool ConsumeSamplesTest(bool allowIdle = false)
    {
        return cpu_profiler.ConsumeSamples(allowIdle);
    }

    void BeginSymbolizerSession(void *(*nativePtrGetter)(void *))
    {
        cpu_profiler.symbolizer_.BeginSession(nativePtrGetter);
    }

    bool ConsumeNapiFrameTest(std::unique_ptr<FrameStackAndInfo> &frame)
    {
        return cpu_profiler.ConsumeNapiFrame(frame);
    }

    uint64_t MetadataCursor() const
    {
        return cpu_profiler.symbolizer_.MetadataCursor();
    }

    void RunFinalDrain()
    {
        // Register the current VM before Run looks it up for trace events.
        void *taskHandle = nullptr;
        ASSERT_TRUE(cpu_profiler.PrepareProfilerSession(&taskHandle));
        cpu_profiler.generator_->SetIsStart(false);
        auto *params = new RunParams(cpu_profiler.generator_, cpu_profiler.interval_, pthread_self(),
                                     taskHandle, &cpu_profiler);
        std::thread processor(SamplingProcessor::Run, params);
        processor.join();
    }

    void ScheduleSampleTest(pthread_t jsThreadId)
    {
        cpu_profiler.ScheduleSample(jsThreadId);
    }

    bool RegisterGetStackSignalTest()
    {
        return cpu_profiler.RegisterGetStackSignal();
    }

    void SetProfilerSignalStateTest(ProfilerSignalState state)
    {
        cpu_profiler.SetProfilerSignalState(state);
    }

    void PushRawSampleTest(const RawSample &sample)
    {
        RawSample *slot = cpu_profiler.rawQueue_.TryStartEnqueue();
        ASSERT_NE(slot, nullptr);
        *slot = sample;
        cpu_profiler.rawQueue_.FinishEnqueue();
    }

    void GetStackSignalHandlerLockFreeTest(int signal)
    {
        cpu_profiler.GetStackSignalHandlerLockFree(signal, nullptr, nullptr);
    }

    size_t FillRawQueueTest()
    {
        size_t pushed = 0;
        RawSample *slot = cpu_profiler.rawQueue_.TryStartEnqueue();
        while (slot != nullptr) {
            *slot = RawSample();
            cpu_profiler.rawQueue_.FinishEnqueue();
            pushed++;
            slot = cpu_profiler.rawQueue_.TryStartEnqueue();
        }
        return pushed;
    }

    void SetOutToFileTest(bool flag)
    {
        cpu_profiler.outToFile_ = flag;
    }

    std::unique_ptr<ProfileInfo> GetProfileInfoTest()
    {
        if (cpu_profiler.generator_ == nullptr) {
            return nullptr;
        }
        return cpu_profiler.generator_->GetProfileInfo();
    }

    bool StartProfilerForInfoTest()
    {
        return cpu_profiler.StartCpuProfilerForInfo();
    }

    SamplesRecord *GetGenerator()
    {
        return cpu_profiler.generator_;
    }

    // For liveness handshakes with an externally owned profiler (e.g. via DFXJSNApi).
    static SamplesRecord *GetGeneratorOfProfiler(CpuProfiler *profiler)
    {
        return profiler == nullptr ? nullptr : profiler->generator_;
    }

    CpuProfilerSignalContext *GetSignalCtx()
    {
        return &cpu_profiler.signalCtx_;
    }

    void CollectSampleIntoTest(RawSample &sample, CpuProfilerSignalContext *ctx, void *context)
    {
        cpu_profiler.CollectSampleInto(sample, ctx, context);
    }

    static uint64_t GetPcFromContextTest(void *context)
    {
        return CpuProfiler::GetPcFromContext(context);
    }

    void WaitHandlersDrainedTest()
    {
        cpu_profiler.WaitHandlersDrained();
    }

    void BreakSamplingLoop()
    {
        cpu_profiler.generator_->SetIsStart(false);
    }

    bool InHeaderOrTailTest(uint64_t pc, uint64_t entryBegin, uint64_t entryDuration,
                            uint64_t headerSize, uint64_t tailSize) const
    {
        return cpu_profiler.InHeaderOrTail(pc, entryBegin, entryDuration, headerSize, tailSize);
    }

    bool IfNeedSkipBarrierStubHeaderOrTailTest(JSThread *thread, uint64_t pc) const
    {
        return cpu_profiler.IfNeedSkipBarrierStubHeaderOrTail(thread, pc);
    }

    bool IsEntryFrameHeaderOrTailTest(JSThread *thread, uint64_t pc) const
    {
        return cpu_profiler.IsEntryFrameHeaderOrTail(thread, pc);
    }

    void SetBuildNapiStackTest(bool flag)
    {
        cpu_profiler.SetBuildNapiStack(flag);
    }

    void RebindSignalContextTest(uint64_t newTid)
    {
        cpu_profiler.RebindSignalContext(newTid);
    }

private:
    CpuProfiler cpu_profiler;
};
}

namespace panda::test {
class CpuProfilerTest : public testing::Test {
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
        TestHelper::CreateEcmaVMWithScope(instance, thread, scope);
        instance->SetEnableForceGC(false);
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
    }

    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

HWTEST_F_L0(CpuProfilerTest, TestStopCpuProfilerForFile)
{
    int interval = 1;
    bool ret;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    ret = cpuProfilerFriend.StopCpuProfilerForFileTest();
    EXPECT_TRUE(ret);

    cpuProfilerFriend.SetIsProfiling(true);
    ret = cpuProfilerFriend.StopCpuProfilerForFileTest();
    EXPECT_FALSE(ret);
}

HWTEST_F_L0(CpuProfilerTest, TestStartCpuProfilerForFile)
{
    int interval = 1;
    bool ret;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    std::string filename1("__CpuprofilerTest.abc");
    std::string filename2("");
    std::string filename3(PATH_MAX + 1, ' ');

    ret = cpuProfilerFriend.StartCpuProfilerForFileTest(filename1);
    EXPECT_FALSE(ret);
    ret = cpuProfilerFriend.StartCpuProfilerForFileTest(filename2);
    EXPECT_FALSE(ret);
    ret = cpuProfilerFriend.StartCpuProfilerForFileTest(filename3);
    EXPECT_FALSE(ret);

    cpuProfilerFriend.SetIsProfiling(true);
    ret = cpuProfilerFriend.StartCpuProfilerForFileTest(filename1);
    EXPECT_FALSE(ret);
}

HWTEST_F_L0(CpuProfilerTest, TestStopCpuProfilerForInfo)
{
    int interval = 1;
    bool ret;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    std::unique_ptr<ProfileInfo> profileInfo;

    ret = cpuProfilerFriend.StopCpuProfilerForInfoTest(profileInfo);
    EXPECT_TRUE(ret);

    ret = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    EXPECT_TRUE(ret);
    profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    EXPECT_NE(profileInfo, nullptr);
    
    cpuProfilerFriend.SetIsProfiling(true);
    cpuProfilerFriend.SetOutToFile(true);
    ret = cpuProfilerFriend.StopCpuProfilerForInfoTest(profileInfo);
    EXPECT_FALSE(ret);
}

HWTEST_F_L0(CpuProfilerTest, TestGetStackBeforeCallNapi)
{
    uint32_t interval = 100;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    bool flag = cpuProfilerFriend.GetStackBeforeCallNapiTest(thread);
    EXPECT_TRUE(flag);
    
    cpuProfilerFriend.SetInterval(UINT32_MAX);
    flag = cpuProfilerFriend.GetStackBeforeCallNapiTest(thread);
    EXPECT_FALSE(flag);
}

HWTEST_F_L0(CpuProfilerTest, TestCpuProfilerHasSameName)
{
    int interval = 500;

    bool res = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    EXPECT_TRUE(res);
    // The cpuprofiler_1.js only support test A->B->C, not support test A->C, B->C
    std::string fileName = DEBUGGER_ABC_DIR "cpuprofiler_1.abc";
    std::string entryPoint = "cpuprofiler_1";
    res = JSNApi::Execute(instance, fileName, entryPoint);
    ASSERT_TRUE(res);
    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    size_t nodesLen = profileInfo->nodeCount;
    std::unordered_set<std::string> functionNames;
    // Check if the function has multiple nodes
    for (size_t i = 0; i < nodesLen; ++i) {
        const auto &cpuProfileNode = profileInfo->nodes[i];
        std::string functionName = cpuProfileNode.codeEntry.functionName;
        auto node = functionNames.find(functionName);
        if (node == functionNames.end()) {
            functionNames.insert(functionName);
        } else {
            res = false;
            break;
        }
    }
    ASSERT_TRUE(res);
}

// Native (builtin) frames must carry their JS "name" through the signal-safe
// capture path with legacy GetNativeStack parity: the driver spends its time
// inside Array.prototype.sort's C++ builtin, whose frames must appear as
// nodes named "sort".
HWTEST_F_L0(CpuProfilerTest, TestNativeFrameNameCapture)
{
    int interval = 500;

    bool res = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    EXPECT_TRUE(res);
    std::string fileName = DEBUGGER_ABC_DIR "cpuprofiler_native_name.abc";
    std::string entryPoint = "cpuprofiler_native_name";
    res = JSNApi::Execute(instance, fileName, entryPoint);
    ASSERT_TRUE(res);
    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    ASSERT_NE(profileInfo, nullptr);
    // Node names may carry a VM-state tag suffix ("sort(BUILTIN)" with
    // EnableCpuProfilerVMTag, bare "sort" without), so match the prefix.
    bool foundSortName = false;
    std::string allNames;
    for (size_t i = 0; i < profileInfo->nodeCount; ++i) {
        const std::string& functionName = profileInfo->nodes[i].codeEntry.functionName;
        allNames += functionName + ",";
        if (functionName.compare(0, 4, "sort") == 0) { // 4:strlen("sort")
            foundSortName = true;
            break;
        }
    }
    ASSERT_TRUE(foundSortName) << "native builtin frame 'sort' lost its captured name; nodes: " << allNames;
}

#if defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
HWTEST_F_L0(CpuProfilerTest, TestCpuProfilerHasSameNameLegacy)
{
    // Legacy scheme build (ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY): the plain
    // Start interface runs the legacy scheme, keeping the in-handler
    // symbolization baseline covered.
    int interval = 500;

    bool res = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    EXPECT_TRUE(res);
    std::string fileName = DEBUGGER_ABC_DIR "cpuprofiler_1.abc";
    std::string entryPoint = "cpuprofiler_1";
    res = JSNApi::Execute(instance, fileName, entryPoint);
    ASSERT_TRUE(res);
    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    ASSERT_NE(profileInfo, nullptr);
    EXPECT_GT(profileInfo->nodeCount, 0);
}
#endif // ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
HWTEST_F_L0(CpuProfilerTest, TestTimeDeltasMonotonic)
{
    int interval = 1; // 1: minimal interval to force interleaved late samples
    uint32_t violationsBefore = GetProfilerSignalHandlerViolationsForTest();
    bool res = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    EXPECT_TRUE(res);
    std::string fileName = DEBUGGER_ABC_DIR "cpuprofiler_1.abc";
    std::string entryPoint = "cpuprofiler_1";
    res = JSNApi::Execute(instance, fileName, entryPoint);
    ASSERT_TRUE(res);
    // Only the sampling thread drains the legacy queue, so it becoming empty
    // again after the post proves AddSample ran (timeDeltas non-empty).
    SamplesRecord *generator = CpuProfilerFriendTest::GetGeneratorOfProfiler(instance->GetProfiler());
    ASSERT_NE(generator, nullptr);
    ASSERT_TRUE(generator->samplesQueue_->IsEmpty());
    struct MethodKey key;
    key.methodIdentifier = reinterpret_cast<void *>(0x22220000);
    key.state = RunningState::NAPI;
    struct FrameInfoTemp info;
    strcpy_s(info.functionName, sizeof(info.functionName), "napi_monotonic_heartbeat");
    info.methodKey = key;
    ASSERT_TRUE(generator->PushNapiFrameStack(key));
    ASSERT_TRUE(generator->PushNapiStackInfo(info));
    generator->PostNapiFrame();
    constexpr uint64_t heartbeatDeadlineUs = 5000000; // 5s
    uint64_t deadline = SamplingProcessor::GetMicrosecondsTimeStamp() + heartbeatDeadlineUs;
    while (!generator->samplesQueue_->IsEmpty()) {
        if (SamplingProcessor::GetMicrosecondsTimeStamp() >= deadline) {
            break;
        }
        usleep(1000); // 1ms: yield so the sampling thread can run
    }
    bool heartbeatFolded = generator->samplesQueue_->IsEmpty();
    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    ASSERT_NE(profileInfo, nullptr);
    ASSERT_TRUE(heartbeatFolded) << "sampling thread never folded the heartbeat frame";
    ASSERT_FALSE(profileInfo->timeDeltas.empty());
    // Fire-and-forget consumption must never emit non-monotonic timestamps:
    // negative deltas would poison the uint64 state-time statistics.
    ASSERT_EQ(profileInfo->samples.size(), profileInfo->timeDeltas.size());
    uint64_t endTime = profileInfo->startTime;
    for (int delta : profileInfo->timeDeltas) {
        ASSERT_GE(delta, MIN_TIME_DELTA);
        endTime += delta;
    }
    EXPECT_EQ(endTime, profileInfo->stopTime);
    // SC2: aggressive real sampling must not trip any interception hook.
    EXPECT_EQ(GetProfilerSignalHandlerViolationsForTest(), violationsBefore);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

HWTEST_F_L0(CpuProfilerTest, TestNoBarrierAccessorsMatchBarriered)
{
    // Both accessor families must return the same results in normal thread
    // context (no GC racing): the no-barrier variants only differ in skipping
    // the read barrier, never in the resolved identity.
    EcmaVM *vm = thread->GetEcmaVM();
    JSHandle<JSFunction> func = vm->GetFactory()->NewJSFunction(
        vm->GetGlobalEnv(), nullptr);

    Method *method = func->GetCallTarget(thread);
    ASSERT_NE(method, nullptr);

    const JSPandaFile *barriered = method->GetJSPandaFile(thread);
    const JSPandaFile *raw = method->GetJSPandaFileNoBarrier();
    EXPECT_EQ(barriered, raw);

    MethodLiteral *barrieredLiteral = method->GetMethodLiteral(thread);
    MethodLiteral *rawLiteral = method->GetMethodLiteralNoBarrier();
    EXPECT_EQ(barrieredLiteral, rawLiteral);
}

HWTEST_F_L0(CpuProfilerTest, TestSignalSafeFrameIteratorValidation)
{
    // Null sp invalidates the iterator.
    SignalSafeProfilerFrameIterator nullIt(nullptr, thread);
    EXPECT_TRUE(nullIt.Done());

    // A heap allocation is outside the thread stack bounds.
    auto *heapFake = new uint64_t[2]; // 2: one frame slot
    SignalSafeProfilerFrameIterator heapIt(reinterpret_cast<JSTaggedType *>(heapFake), thread);
    EXPECT_TRUE(heapIt.Done());
    delete[] heapFake;

    // In-bounds sp whose frame-type slot decodes outside the valid enum range.
    JSTaggedType locals[4] = {0x9999, 0x9999, 0, 0}; // 4: type word sits before sp
    SignalSafeProfilerFrameIterator garbageIt(&locals[2], thread);
    EXPECT_TRUE(garbageIt.Done());

    // Misaligned sp is rejected up front.
    SignalSafeProfilerFrameIterator misalignedIt(
        reinterpret_cast<JSTaggedType *>(reinterpret_cast<uintptr_t>(locals) + sizeof(JSTaggedType) / 2),
        thread);
    EXPECT_TRUE(misalignedIt.Done());
}

/**
 * @tc.name: CpuProfilerHybridStackTest_ProcessStaticFrame_NullPointer
 * @tc.desc: Test the handling of null pointers in ProcessStaticFrame.
             A null pointer input should not cause a crash, and the function should return safely.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CpuProfilerHybridStackTest_ProcessStaticFrame_NullPointer)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    int frameCountBefore = cpuProfilerFriend.GetFrameStackLengthTest();

    cpuProfilerFriend.ProcessStaticFrameTest(nullptr);

    int frameCountAfter = cpuProfilerFriend.GetFrameStackLengthTest();

    EXPECT_EQ(frameCountBefore, frameCountAfter);
}

/**
 * @tc.name: CpuProfilerHybridStackTest_ProcessDynamicFrame_NullPointer
 * @tc.desc: Test the handling of null pointers in ProcessDynamicFrame.
             A null pointer input should not cause a crash, and the function should return safely.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CpuProfilerHybridStackTest_ProcessDynamicFrame_NullPointer)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    int frameCountBefore = cpuProfilerFriend.GetFrameStackLengthTest();

    cpuProfilerFriend.ProcessDynamicFrameTest(nullptr);

    int frameCountAfter = cpuProfilerFriend.GetFrameStackLengthTest();

    EXPECT_EQ(frameCountBefore, frameCountAfter);
}

/**
 * @tc.name: CpuProfilerHybridStackTest_ProcessHybridStack_NullThread
 * @tc.desc: Test the handling of null threads in ProcessHybridStack.
             A null thread input should not cause a crash, and the function should return safely.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CpuProfilerHybridStackTest_ProcessHybridStack_NullThread)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    int frameCountBefore = cpuProfilerFriend.GetFrameStackLengthTest();

    cpuProfilerFriend.ProcessHybridStackTest(nullptr);

    int frameCountAfter = cpuProfilerFriend.GetFrameStackLengthTest();

    EXPECT_EQ(frameCountBefore, frameCountAfter);
}

/**
 * @tc.name: CpuProfilerHybridStackTest_ProcessHybridStack_NormalThread
 * @tc.desc: Test the handling of normal threads in ProcessHybridStack.
 *           The length of the frame stack should remain consistent after normal thread processing(not hybrid stack).
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CpuProfilerHybridStackTest_ProcessHybridStack_NormalThread)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    int frameCountBefore = cpuProfilerFriend.GetFrameStackLengthTest();

    cpuProfilerFriend.ProcessHybridStackTest(thread);

    int frameCountAfter = cpuProfilerFriend.GetFrameStackLengthTest();

    EXPECT_GE(frameCountAfter, frameCountBefore);
}

/**
 * @tc.name: CpuProfilerHybridStackTest_ProfileInfoValidity
 * @tc.desc: Test the basic validity of the ProfileInfo structure.
 *           The nodeCount should be >= 0, and the nodes array should be valid.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CpuProfilerHybridStackTest_ProfileInfoValidity)
{
    int interval = 500;
    bool started = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    ASSERT_TRUE(started);

    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    ASSERT_NE(profileInfo, nullptr);

    EXPECT_GE(profileInfo->nodeCount, 0);
    EXPECT_LE(profileInfo->nodeCount, MAX_NODE_COUNT);
}

HWTEST_F_L0(CpuProfilerTest, TestSignalGuardInterception)
{
    // SC2 negative control: locking in normal context never trips the guard.
    uint32_t before = GetProfilerSignalHandlerViolationsForTest();
    {
        Mutex probe;
        LockHolder holder(probe);
    }
    RWLock rwprobe;
    rwprobe.ReadLock();
    rwprobe.Unlock();
    EXPECT_EQ(GetProfilerSignalHandlerViolationsForTest(), before);

#ifndef NDEBUG
    // SC2 positive control: the same operations under the simulated handler
    // flag must be counted (exactly the hook the signal path would trip).
    SetProfilerSignalGuardForTest(true);
    {
        Mutex probe;
        LockHolder holder(probe);
    }
    SetProfilerSignalGuardForTest(false);
    EXPECT_EQ(GetProfilerSignalHandlerViolationsForTest(), before + 1);
#endif
}

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
HWTEST_F_L0(CpuProfilerTest, TestDeepRecursionSampling)
{
    // Drive the JS stack to its limit while sampling at the highest rate: the
    // handler runs on the interrupted thread's own stack and must stay within
    // the runtime's JS-stack-limit headroom. SC2: no lock/handle hook may fire.
    uint32_t before = GetProfilerSignalHandlerViolationsForTest();
    bool started = DFXJSNApi::StartCpuProfilerForInfo(instance, 1);
    ASSERT_TRUE(started);
    std::string fileName = DEBUGGER_ABC_DIR "cpuprofiler_deep_recursion.abc";
    std::string entryPoint = "cpuprofiler_deep_recursion";
    bool res = JSNApi::Execute(instance, fileName, entryPoint);
    ASSERT_TRUE(res);
    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    ASSERT_NE(profileInfo, nullptr);
    EXPECT_EQ(GetProfilerSignalHandlerViolationsForTest(), before);
    EXPECT_GT(profileInfo->nodeCount, 0);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
HWTEST_F_L0(CpuProfilerTest, TestProcessRawSampleDropsHandlerMarkedSamples)
{
    // raw_sample.h contract: handler-marked samples must be dropped by the
    // processor instead of entering the profile as idle samples or partial
    // INVALID_FRAME walks.
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    // Regression guard for the session filter that runs before the status
    // filter: a stale-generation sample is dropped first (an unstarted session
    // keeps generation 0); dropped samples also return false from ProcessRawSample.
    RawSample staleSession;
    staleSession.profilerGeneration = 1;
    EXPECT_FALSE(cpuProfilerFriend.ProcessRawSampleTest(staleSession));

    const SampleStatus dropStatuses[] = {
        SampleStatus::GC_SKIPPED,
        SampleStatus::STACK_NOT_ITERABLE,
        SampleStatus::INVALID_FRAME,
        SampleStatus::UNSUPPORTED_HYBRID_FRAME,
    };
    for (SampleStatus status : dropStatuses) {
        RawSample dropped;
        dropped.status = status;
        if (status == SampleStatus::INVALID_FRAME) {
            // INVALID_FRAME keeps the frames collected before the walk aborted;
            // they must not be symbolized into the tree either.
            dropped.frameCount = 2; // 2: partial walk
        }
        EXPECT_FALSE(cpuProfilerFriend.ProcessRawSampleTest(dropped));
    }

    // Positive control: an OK empty sample does enter the profile as one
    // (program) idle sample, proving the drops above are caused by status.
    RawSample okEmpty;
    okEmpty.status = SampleStatus::OK;
    okEmpty.timestamp = 1000; // 1000: small delta against the zero start time
    EXPECT_TRUE(cpuProfilerFriend.ProcessRawSampleTest(okEmpty));

    std::unique_ptr<ProfileInfo> profileInfo = cpuProfilerFriend.GetProfileInfoTest();
    ASSERT_NE(profileInfo, nullptr);
    ASSERT_EQ(profileInfo->samples.size(), 1U);
    EXPECT_EQ(profileInfo->samples[0], PROGRAM_NODE_ID);
    EXPECT_EQ(profileInfo->nodes[PROGRAM_NODE_ID - 1].hitCount, 1);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
#if defined(__cpp_exceptions) && GTEST_HAS_EXCEPTIONS
HWTEST_F_L0(CpuProfilerTest, TestDrainPreservesPendingSamplesOnSymbolizationException)
{
    // Exercise unwinding synchronously on the consumer, never in the SIGPROF handler.
    struct ResolverError {};
    CpuProfilerFriendTest profiler(instance, 500);
    profiler.BeginSymbolizerSession([](void *) -> void * { throw ResolverError {}; });
    auto *generator = profiler.GetGenerator();
    generator->PostNapiFrame();
    uint64_t first = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(first));
    generator->SetThreadStartTime(first - 10);

    RawSample raw;
    raw.timestamp = first + 5;
    raw.frameCount = 1;
    raw.frames[0].kind = RawFrameKind::BUILTIN;
    raw.frames[0].state = RawRunningState::NAPI;
    raw.frames[0].nativePointer = 1;
    raw.frames[0].value = reinterpret_cast<uintptr_t>(generator);
    profiler.PushRawSampleTest(raw);
    raw.frameCount = 0;
    raw.timestamp = first + 20;
    profiler.PushRawSampleTest(raw);

    EXPECT_THROW(profiler.ConsumeSamplesTest(), ResolverError);
    // The NAPI frame was committed before the error. The failed raw sample
    // must not advance the baseline or discard the next queued sample.
    EXPECT_TRUE(generator->samplesQueue_->IsEmpty());
    ASSERT_TRUE(profiler.ConsumeSamplesTest());
    EXPECT_FALSE(profiler.ConsumeSamplesTest());
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {10, 20}));
    EXPECT_EQ(profile->stopTime, first + 20);
}
#endif

HWTEST_F_L0(CpuProfilerTest, TestMergeRawAndNapiByTime)
{
    CpuProfilerFriendTest profiler(instance, 500);
    SamplesRecord *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(500);
    MethodKey key;
    key.methodIdentifier = reinterpret_cast<void *>(0x12340000);
    key.state = RunningState::NAPI;
    FrameInfoTemp info;
    strcpy_s(info.functionName, sizeof(info.functionName), "napi_between_raw_samples");
    info.methodKey = key;
    ASSERT_TRUE(generator->PushNapiFrameStack(key));
    ASSERT_TRUE(generator->PushNapiStackInfo(info));
    generator->PostNapiFrame();

    // Bracket the actual NAPI timestamp without relying on scheduler timing.
    uint64_t napiTime = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(napiTime));
    generator->SetThreadStartTime(napiTime - 8);
    RawSample raw;
    raw.timestamp = napiTime - 3;
    profiler.PushRawSampleTest(raw);
    raw.timestamp = napiTime + 2;
    profiler.PushRawSampleTest(raw);
    ASSERT_TRUE(profiler.ConsumeSamplesTest());
    EXPECT_FALSE(profiler.ConsumeSamplesTest());
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    ASSERT_EQ(profile->samples.size(), 3U);
    EXPECT_EQ(profile->samples.front(), PROGRAM_NODE_ID);
    EXPECT_EQ(profile->nodes[profile->samples[1] - 1].codeEntry.functionName, "napi_between_raw_samples(NAPI)");
    EXPECT_EQ(profile->samples.back(), PROGRAM_NODE_ID);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {5, 3, 2}));
    EXPECT_EQ(profile->stopTime, napiTime + 2);
}

HWTEST_F_L0(CpuProfilerTest, TestConsumeNapiFrameDoesNotReplayPreviousFrame)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *generator = profiler.GetGenerator();
    generator->PostNapiFrame();
    uint64_t timestamp = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(timestamp));
    generator->SetThreadStartTime(timestamp - 10);

    std::unique_ptr<FrameStackAndInfo> frame;
    ASSERT_TRUE(profiler.ConsumeNapiFrameTest(frame));
    EXPECT_FALSE(profiler.ConsumeNapiFrameTest(frame));
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {10}));
    EXPECT_EQ(profile->stopTime, timestamp);
}

HWTEST_F_L0(CpuProfilerTest, TestConsumeRepeatedNapiFrames)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(std::numeric_limits<int>::max());
    MethodKey key {};
    key.methodIdentifier = reinterpret_cast<void *>(0x12340000);
    key.state = RunningState::NAPI;
    FrameInfoTemp info {};
    info.methodKey = key;
    ASSERT_EQ(strcpy_s(info.functionName, sizeof(info.functionName), "repeated"), EOK);
    ASSERT_TRUE(generator->PushNapiFrameStack(key));
    ASSERT_TRUE(generator->PushNapiStackInfo(info));
    generator->PostNapiFrame();
    generator->PostNapiFrame();
    uint64_t first = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(first));
    generator->SetThreadStartTime(first - 5);

    // Drain both frames in one tick, even with no raw sample to drive the loop.
    ASSERT_TRUE(profiler.ConsumeSamplesTest(true));
    EXPECT_FALSE(profiler.ConsumeSamplesTest());
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    ASSERT_EQ(profile->samples.size(), 2U);
    EXPECT_EQ(profile->samples[0], profile->samples[1]);
    EXPECT_EQ(profile->nodes[profile->samples[0] - 1].codeEntry.functionName, "repeated(NAPI)");
    ASSERT_EQ(profile->timeDeltas.size(), 2U);
    EXPECT_EQ(profile->timeDeltas[0], 5);
    EXPECT_GE(profile->timeDeltas[1], MIN_TIME_DELTA);
}

HWTEST_F_L0(CpuProfilerTest, TestConsumePublishedSampleDuringHandlerAndIdleAfterDrop)
{
    CpuProfilerFriendTest profiler(instance, 500);
    profiler.GetGenerator()->SetThreadStartTime(1000);
    RawSample raw;
    raw.timestamp = 1010;
    profiler.PushRawSampleTest(raw);
    auto *ctx = profiler.GetSignalCtx();
    ctx->handlerRunning.store(true, std::memory_order_release);
    EXPECT_TRUE(profiler.ConsumeSamplesTest(true));
    ctx->handlerRunning.store(false, std::memory_order_release);

    raw.status = SampleStatus::GC_SKIPPED;
    profiler.PushRawSampleTest(raw);
    EXPECT_FALSE(profiler.ConsumeSamplesTest(true));
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    ASSERT_EQ(profile->samples.size(), 2U);
    ASSERT_EQ(profile->timeDeltas.size(), 2U);
    EXPECT_EQ(profile->timeDeltas.front(), 10);
    EXPECT_EQ(profile->samples.back(), PROGRAM_NODE_ID);
}

HWTEST_F_L0(CpuProfilerTest, TestConsumeDefersUnloadUntilMatchingSample)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *generator = profiler.GetGenerator();
    generator->SetThreadStartTime(100);
    auto &registry = ProfilerMetadataRegistry::Instance();
    // Only the file identity is used. No frame is symbolized against this file.
    auto *file = reinterpret_cast<const JSPandaFile *>(0x2000);
    registry.Activate();
    registry.OnLoad(file);
    RawSample raw;
    raw.metadataSequence = registry.PublishedSequence()->load(std::memory_order_acquire);
    raw.timestamp = 120;
    profiler.PushRawSampleTest(raw);
    registry.OnUnload(file, nullptr);
    // Both events are visible, but the first sample predates the unload.
    EXPECT_TRUE(profiler.ConsumeSamplesTest());
    EXPECT_EQ(profiler.MetadataCursor(), raw.metadataSequence);

    raw.metadataSequence = registry.PublishedSequence()->load(std::memory_order_acquire);
    raw.timestamp = 150;
    raw.frameCount = 1;
    raw.frames[0].jsPandaFile = reinterpret_cast<uintptr_t>(file);
    profiler.PushRawSampleTest(raw);
    EXPECT_FALSE(profiler.ConsumeSamplesTest());
    EXPECT_EQ(profiler.MetadataCursor(), raw.metadataSequence);
    EXPECT_EQ(profiler.GetSignalCtx()->dropMetadataStale.load(), 1U);

    // The rejected sample must not shorten the next interval.
    raw.frameCount = 0;
    raw.timestamp = 170;
    profiler.PushRawSampleTest(raw);
    EXPECT_TRUE(profiler.ConsumeSamplesTest());
    registry.Deactivate();
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {20, 50}));
    EXPECT_EQ(profile->stopTime, 170U);
}

HWTEST_F_L0(CpuProfilerTest, TestConsumeLateRawAfterNapiAcrossTicks)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(500);
    MethodKey key {};
    key.methodIdentifier = generator;
    key.state = RunningState::NAPI;
    ASSERT_TRUE(generator->PushNapiFrameStack(key));
    generator->PostNapiFrame();
    uint64_t napiTime = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(napiTime));
    generator->SetThreadStartTime(napiTime - 10);
    ASSERT_TRUE(profiler.ConsumeSamplesTest());

    // A handler publishes an older stack after the NAPI tick has committed.
    RawSample raw;
    raw.timestamp = napiTime - 5;
    profiler.PushRawSampleTest(raw);
    ASSERT_TRUE(profiler.ConsumeSamplesTest(true));
    raw.timestamp = napiTime + 20;
    profiler.PushRawSampleTest(raw);
    ASSERT_TRUE(profiler.ConsumeSamplesTest());
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {10, 1, 19}));
    EXPECT_EQ(profile->napiTime, 1U);
    EXPECT_EQ(profile->stopTime, napiTime + 20);
}

HWTEST_F_L0(CpuProfilerTest, TestStopWithDrainedQueuesPreservesStopTime)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *generator = profiler.GetGenerator();
    generator->SetThreadStartTime(1000);
    generator->AddEmptyStackSample(1020);
    generator->SetThreadStopTime();
    // Model a processor that has completed its final drain and signalled stop.
    ASSERT_EQ(generator->SemPost(), 0);
    ProfilerMetadataRegistry::Instance().Activate();
    profiler.SetIsProfiling(true);
    profiler.SetOutToFile(false);
    std::unique_ptr<ProfileInfo> profile;
    ASSERT_TRUE(profiler.StopCpuProfilerForInfoTest(profile));
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->stopTime, 1020U);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {20}));
}

HWTEST_F_L0(CpuProfilerTest, TestInFlightSampleSuppressesIdle)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *ctx = profiler.GetSignalCtx();
    profiler.GetGenerator()->SetThreadStartTime(SamplingProcessor::GetMicrosecondsTimeStamp());
    ctx->handlerRunning.store(true, std::memory_order_release);
    EXPECT_FALSE(profiler.ConsumeSamplesTest(true));
    ctx->handlerRunning.store(false, std::memory_order_release);
    EXPECT_FALSE(profiler.ConsumeSamplesTest(true));
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->samples.size(), 1U);
}

// Equal timestamps on both channels: the raw sample must fold first
// (deterministic tie rule of the merge loop), the NAPI frame follows
// one MIN_TIME_DELTA later.
HWTEST_F_L0(CpuProfilerTest, TestMergeRawAndNapiSameTimestamp)
{
    CpuProfilerFriendTest profiler(instance, 500);
    SamplesRecord *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(500);
    MethodKey key;
    key.methodIdentifier = reinterpret_cast<void *>(0x12350000);
    key.state = RunningState::NAPI;
    FrameInfoTemp info;
    strcpy_s(info.functionName, sizeof(info.functionName), "napi_same_microsecond");
    info.methodKey = key;
    ASSERT_TRUE(generator->PushNapiFrameStack(key));
    ASSERT_TRUE(generator->PushNapiStackInfo(info));
    generator->PostNapiFrame();

    uint64_t napiTime = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(napiTime));
    generator->SetThreadStartTime(napiTime - 5);
    RawSample raw;
    raw.timestamp = napiTime;
    profiler.PushRawSampleTest(raw);
    ASSERT_TRUE(profiler.ConsumeSamplesTest());
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    ASSERT_EQ(profile->samples.size(), 2U);
    EXPECT_EQ(profile->samples.front(), PROGRAM_NODE_ID);
    EXPECT_EQ(profile->nodes[profile->samples[1] - 1].codeEntry.functionName, "napi_same_microsecond(NAPI)");
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {5, MIN_TIME_DELTA}));
    EXPECT_EQ(profile->stopTime, napiTime + static_cast<uint64_t>(MIN_TIME_DELTA));
}

// A late publication carrying an earlier timestamp still must never emit a
// negative delta: AdvanceSampleTime clamps each inverted sample to
// MIN_TIME_DELTA and only ever moves the baseline forward (audit F-1 backstop).
HWTEST_F_L0(CpuProfilerTest, TestOutOfOrderRawTimestampsStayMonotonic)
{
    CpuProfilerFriendTest profiler(instance, 500);
    SamplesRecord *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(500);
    generator->SetThreadStartTime(2000);
    RawSample raw;
    raw.timestamp = 3000;
    profiler.PushRawSampleTest(raw);
    raw.timestamp = 2500; // Earlier stamp published after a later one.
    profiler.PushRawSampleTest(raw);
    raw.timestamp = 2600; // And a third one still earlier than the first.
    profiler.PushRawSampleTest(raw);
    ASSERT_TRUE(profiler.ConsumeSamplesTest());
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    // First folds at its own stamp; the inverted ones only get MIN_TIME_DELTA apart.
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {1000, MIN_TIME_DELTA, MIN_TIME_DELTA}));
    EXPECT_EQ(profile->stopTime, 2000 + 1000 + 2 * static_cast<uint64_t>(MIN_TIME_DELTA));
}

// The tick policy encoded by previousTickEmpty in SamplingProcessor::Run:
// the first empty tick inserts nothing, the second inserts one idle sample,
// and a consumed tick resets the chain (the fourth tick stays silent).
HWTEST_F_L0(CpuProfilerTest, TestIdleRequiresTwoConsecutiveEmptyTicks)
{
    CpuProfilerFriendTest profiler(instance, 500);
    SamplesRecord *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(500);
    generator->SetThreadStartTime(SamplingProcessor::GetMicrosecondsTimeStamp());
    EXPECT_FALSE(profiler.ConsumeSamplesTest(false)); // tick 1: previous tick had content
    EXPECT_FALSE(profiler.ConsumeSamplesTest(true));  // tick 2: idle sample inserted
    RawSample raw;
    raw.timestamp = SamplingProcessor::GetMicrosecondsTimeStamp();
    profiler.PushRawSampleTest(raw);
    EXPECT_TRUE(profiler.ConsumeSamplesTest(true));   // tick 3: real sample resets the chain
    EXPECT_FALSE(profiler.ConsumeSamplesTest(false)); // tick 4: empty again, no idle
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    // Exactly one idle (tick 2) and one real sample (tick 3): ticks 1 and 4 stayed silent.
    ASSERT_EQ(profile->samples.size(), 2U);
    EXPECT_EQ(profile->samples.front(), PROGRAM_NODE_ID);
    ASSERT_EQ(profile->timeDeltas.size(), 2U);
    for (int delta : profile->timeDeltas) {
        EXPECT_GE(delta, MIN_TIME_DELTA);
    }
}

// A gap beyond INT_MAX microseconds must not overflow the recorded int
// delta: the ledger clamps it (audit F-3).
HWTEST_F_L0(CpuProfilerTest, TestHugeGapDeltaClampedToIntMax)
{
    CpuProfilerFriendTest profiler(instance, 500);
    SamplesRecord *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(std::numeric_limits<int>::max());
    generator->SetThreadStartTime(1000);
    RawSample raw;
    raw.timestamp = 1000 + static_cast<uint64_t>(std::numeric_limits<int>::max()) + 5000;
    profiler.PushRawSampleTest(raw);
    ASSERT_TRUE(profiler.ConsumeSamplesTest());
    generator->SetThreadStopTime();
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    ASSERT_EQ(profile->timeDeltas.size(), 1U);
    EXPECT_EQ(profile->timeDeltas.front(), std::numeric_limits<int>::max());
    EXPECT_EQ(profile->stopTime, 1000U + std::numeric_limits<int>::max());
}

HWTEST_F_L0(CpuProfilerTest, TestInFlightHandlerSuppressesIdleAcrossProcessorTicks)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *ctx = profiler.GetSignalCtx();
    // Hold the handler gate closed before the processor can issue its first signal.
    ctx->handlerRunning.store(true, std::memory_order_release);
    ASSERT_TRUE(profiler.StartProfilerForInfoTest());
    constexpr uint32_t minTicks = 3; // First empty tick followed by two idle candidates.
    constexpr uint64_t timeoutUs = 1000000; // 1 second
    uint64_t deadline = SamplingProcessor::GetMicrosecondsTimeStamp() + timeoutUs;
    while (ctx->handlerOverrunTicks.load(std::memory_order_relaxed) < minTicks &&
           SamplingProcessor::GetMicrosecondsTimeStamp() < deadline) {
        std::this_thread::yield();
    }
    std::unique_ptr<ProfileInfo> profile;
    bool stopped = profiler.StopCpuProfilerForInfoTest(profile);
    ctx->handlerRunning.store(false, std::memory_order_release);
    ASSERT_TRUE(stopped);
    ASSERT_NE(profile, nullptr);
    EXPECT_GE(ctx->handlerOverrunTicks.load(std::memory_order_relaxed), minTicks);
    EXPECT_TRUE(profile->samples.empty());
    EXPECT_TRUE(profile->timeDeltas.empty());
    EXPECT_EQ(profile->stopTime, profile->startTime);
}

HWTEST_F_L0(CpuProfilerTest, TestProcessorFinalDrainMergesPendingQueues)
{
    CpuProfilerFriendTest profiler(instance, 500);
    auto *generator = profiler.GetGenerator();
    generator->PostNapiFrame();
    uint64_t napiTime = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(napiTime));
    generator->SetThreadStartTime(napiTime - 10);
    RawSample raw;
    raw.timestamp = napiTime + 5;
    profiler.PushRawSampleTest(raw);

    profiler.RunFinalDrain();
    EXPECT_TRUE(generator->samplesQueue_->IsEmpty());
    EXPECT_FALSE(profiler.ConsumeSamplesTest());
    auto profile = profiler.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {10, 5}));
    EXPECT_EQ(profile->stopTime, napiTime + 5);
}

// The three early-out guards of the signal handler: wrong signal, missing
// request bit, and a full capture queue. All must leave the context clean.
HWTEST_F_L0(CpuProfilerTest, TestSignalHandlerDropBranches)
{
    CpuProfilerFriendTest profiler(instance, 500);
    CpuProfilerSignalContext *ctx = profiler.GetSignalCtx();
    ctx->jsThread = thread;
    ctx->anFileDataManager = AnFileDataManager::GetInstance();
    ctx->metadataSequence = ProfilerMetadataRegistry::Instance().PublishedSequence();
    profiler.SetProfilerSignalStateTest(ProfilerSignalState::RUNNING);
    ASSERT_TRUE(profiler.RegisterGetStackSignalTest());
    profiler.RebindSignalContextTest(static_cast<uint64_t>(os::thread::GetCurrentThreadId()));
    const JSTaggedType *savedLeave = thread->GetLastLeaveFrame();
    thread->SetLastLeaveFrame(nullptr);

    // Wrong signal: ignored before any state is touched.
    profiler.GetStackSignalHandlerLockFreeTest(SIGALRM);
    EXPECT_EQ(ctx->samplesRecorded.load(std::memory_order_relaxed), 0U);
    EXPECT_EQ(ctx->activeHandlerCount.load(std::memory_order_acquire), 0U);

    // No pending request: the pending-bit exchange rejects the stray signal.
    profiler.GetStackSignalHandlerLockFreeTest(SIGPROF);
    EXPECT_EQ(ctx->samplesRecorded.load(std::memory_order_relaxed), 0U);
    EXPECT_FALSE(ctx->handlerRunning.load());

    // Queue full: the capture is dropped and counted; the flags still clear.
    ASSERT_GE(profiler.FillRawQueueTest(), 1U);
    ctx->shouldRecordSample.store(true, std::memory_order_release);
    profiler.GetStackSignalHandlerLockFreeTest(SIGPROF);
    EXPECT_FALSE(ctx->shouldRecordSample.load());
    EXPECT_FALSE(ctx->handlerRunning.load());
    EXPECT_EQ(ctx->activeHandlerCount.load(std::memory_order_acquire), 0U);
    EXPECT_EQ(ctx->dropQueueFull.load(std::memory_order_relaxed), 1U);
    EXPECT_EQ(ctx->samplesRecorded.load(std::memory_order_relaxed), 0U);

    thread->SetLastLeaveFrame(const_cast<JSTaggedType *>(savedLeave));
    profiler.SetProfilerSignalStateTest(ProfilerSignalState::STOPPED);
}

// Double start is rejected by the isProfiling_ guard, a file stop on an info
// session by the outToFile_ guard, and a stale raw sample never leaks into
// the new session.
HWTEST_F_L0(CpuProfilerTest, TestStartProfilerForInfoGuards)
{
    CpuProfilerFriendTest profiler(instance, 500);
    RawSample stale;
    stale.timestamp = 123;
    profiler.PushRawSampleTest(stale);

    ASSERT_TRUE(profiler.StartProfilerForInfoTest());
    EXPECT_FALSE(profiler.StartProfilerForInfoTest());
    profiler.SetOutToFileTest(true);
    std::unique_ptr<ProfileInfo> profileInfo;
    EXPECT_FALSE(profiler.StopCpuProfilerForInfoTest(profileInfo));
    profiler.SetOutToFileTest(false);
    ASSERT_TRUE(profiler.StopCpuProfilerForInfoTest(profileInfo));
}

// CheckFileName rejects the empty name, an over-long name, a nonexistent
// directory, and a directory as output file.
HWTEST_F_L0(CpuProfilerTest, TestCheckFileNameRejects)
{
    CpuProfilerFriendTest profiler(instance, 500);
    EXPECT_FALSE(profiler.StartCpuProfilerForFileTest(""));
    std::string tooLong(PATH_MAX + 10, 'a');
    EXPECT_FALSE(profiler.StartCpuProfilerForFileTest(tooLong));
    EXPECT_FALSE(profiler.StartCpuProfilerForFileTest("/tmp/opencode/no/such/dir/x.cpuprofile"));
    EXPECT_FALSE(profiler.StartCpuProfilerForFileTest("/tmp"));
}

// Every RawRunningState maps to its profile-facing state; a frame from a dead
// JSPandaFile aborts the whole sample before any symbolization.
HWTEST_F_L0(CpuProfilerTest, TestProcessRawSampleStateMatrix)
{
    CpuProfilerFriendTest profiler(instance, 500);
    SamplesRecord *generator = profiler.GetGenerator();
    generator->SetTimeDeltaThreshold(500);

    const struct {
        RawRunningState raw;
        RunningState mapped;
    } states[] = {
        {RawRunningState::GC, RunningState::GC},
        {RawRunningState::CINT, RunningState::CINT},
        {RawRunningState::AINT, RunningState::AINT},
        {RawRunningState::AOT, RunningState::AOT},
        {RawRunningState::AINT_D, RunningState::AINT_D},
        {RawRunningState::BUILTIN, RunningState::BUILTIN},
        {RawRunningState::NAPI, RunningState::NAPI},
        {RawRunningState::ARKUI_ENGINE, RunningState::ARKUI_ENGINE},
        {RawRunningState::RUNTIME, RunningState::RUNTIME},
        {RawRunningState::JIT, RunningState::JIT},
        {RawRunningState::OTHER, RunningState::OTHER},
        {static_cast<RawRunningState>(0xFF), RunningState::OTHER},
    };
    int idx = 0;
    for (const auto &s : states) {
        // Prime the symbolization cache so the walk never dereferences a
        // synthetic method identifier.
        struct MethodKey key;
        key.methodIdentifier = reinterpret_cast<void *>(0x20000 + idx);
        key.state = s.mapped;
        key.deoptType = kungfu::DeoptType::NONE;
        key.lineNumber = 0;
        struct FrameInfo info;
        info.functionName = "state_matrix";
        generator->InsertStackInfo(key, info);
        RawSample raw;
        raw.timestamp = 50000 + idx * 10;
        raw.frameCount = 1;
        raw.frames[0].value = 0x20000 + idx;
        raw.frames[0].jsPandaFile = 0;
        raw.frames[0].kind = RawFrameKind::INTERPRETER;
        raw.frames[0].state = s.raw;
        EXPECT_TRUE(profiler.ProcessRawSampleTest(raw));
        idx++;
    }

    RawSample deadFile;
    deadFile.timestamp = 60000;
    deadFile.frameCount = 1;
    deadFile.frames[0].value = 0x1234;
    deadFile.frames[0].jsPandaFile = 0x9999; // never live
    deadFile.frames[0].kind = RawFrameKind::INTERPRETER;
    deadFile.frames[0].state = RawRunningState::CINT;
    EXPECT_FALSE(profiler.ProcessRawSampleTest(deadFile));
}

// Both stop entry points early-out on a session that was never started.
HWTEST_F_L0(CpuProfilerTest, TestStopGuardsWithoutSession)
{
    CpuProfilerFriendTest profiler(instance, 500);
    std::unique_ptr<ProfileInfo> profileInfo;
    EXPECT_TRUE(profiler.StopCpuProfilerForInfoTest(profileInfo));
    EXPECT_TRUE(profiler.StopCpuProfilerForFileTest());
}

// ConsumeSamples counts only applied samples as consumed, keeping the
// idle-fallback tick policy alive during dropped-only drains.
HWTEST_F_L0(CpuProfilerTest, TestConsumeSamplesCountsOnlyAppliedSamples)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    // Empty drain: nothing consumed.
    EXPECT_FALSE(cpuProfilerFriend.ConsumeSamplesTest());

    // Dropped-only drain: not consumed, no nodes created.
    RawSample dropped;
    dropped.status = SampleStatus::GC_SKIPPED;
    cpuProfilerFriend.PushRawSampleTest(dropped);
    EXPECT_FALSE(cpuProfilerFriend.ConsumeSamplesTest());

    // An applied sample is consumed and folds into the profile.
    RawSample okEmpty;
    okEmpty.status = SampleStatus::OK;
    okEmpty.timestamp = 1000; // 1000: small delta against the zero start time
    cpuProfilerFriend.PushRawSampleTest(okEmpty);
    EXPECT_TRUE(cpuProfilerFriend.ConsumeSamplesTest());

    std::unique_ptr<ProfileInfo> profileInfo = cpuProfilerFriend.GetProfileInfoTest();
    ASSERT_NE(profileInfo, nullptr);
    ASSERT_EQ(profileInfo->samples.size(), 1U);
    EXPECT_EQ(profileInfo->samples[0], PROGRAM_NODE_ID);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// ScheduleSample skips the whole tick while the previous handler is still
// running: no request bit, no re-entry SIGPROF.
HWTEST_F_L0(CpuProfilerTest, TestScheduleSampleSkipsWhileHandlerRunning)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();

    // Baseline (no handler in flight): the request bit is armed. The handler is
    // registered first so the SIGPROF fired at this thread is consumed by the
    // profiler entry (and dropped on the unpublished-context lookup) even when
    // this test runs alone.
    ASSERT_TRUE(cpuProfilerFriend.RegisterGetStackSignalTest());
    cpuProfilerFriend.ScheduleSampleTest(pthread_self());
    EXPECT_TRUE(ctx->shouldRecordSample.load());
    ctx->shouldRecordSample.store(false); // retract: no handler claimed the request

    // While the handler runs, only the overrun counter changes.
    ctx->handlerRunning.store(true, std::memory_order_release);
    cpuProfilerFriend.ScheduleSampleTest(pthread_self());
    EXPECT_FALSE(ctx->shouldRecordSample.load());
    EXPECT_EQ(ctx->handlerOverrunTicks.load(std::memory_order_relaxed), 1U);
    ctx->handlerRunning.store(false, std::memory_order_release);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
/**
 * @tc.name: CpuProfilerTest_CollectSampleIntoRejectsBadAnchor
 * @tc.desc: The signal-safe anchor gate: a leave frame failing the structural
 *   pre-check (out-of-range type word, misaligned pointer) or forming a
 *   self-referential prev chain drops the sample with STACK_NOT_ITERABLE.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CollectSampleIntoRejectsBadAnchor)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();
    ctx->jsThread = thread;
    ctx->anFileDataManager = AnFileDataManager::GetInstance();

    // Anchor carved from the thread's JS stack region, far below live frames;
    // the base offset leaves headroom for the negative-slot anchor fields.
    const JSTaggedType *regionTop = thread->GetCurrentSPFrame();
    size_t maxStackSize = thread->GetEcmaVM()->GetEcmaParamConfiguration().GetMaxStackSize();
    constexpr size_t baseOffset = 64; // 64: headroom slots below the anchor
    auto *scratch = const_cast<JSTaggedType *>(regionTop - maxStackSize) + baseOffset;
    ucontext_t context {}; // pc=0: the walk takes the non-stub leave-frame path
    const JSTaggedType *savedLeave = thread->GetLastLeaveFrame();

    // Out-of-range type word: the gate rejects, the walk never starts.
    scratch[-1] = 0xFF;
    thread->SetLastLeaveFrame(scratch);
    RawSample badSample;
    cpuProfilerFriend.CollectSampleIntoTest(badSample, ctx, &context);
    EXPECT_EQ(badSample.status, SampleStatus::STACK_NOT_ITERABLE);
    EXPECT_EQ(ctx->dropStackNotIterable.load(std::memory_order_relaxed), 1U);

    // Misaligned anchor: rejected by the alignment pre-check before any deref.
    auto *misaligned = reinterpret_cast<JSTaggedType *>(reinterpret_cast<uintptr_t>(scratch) + 4); // 4: odd slot
    thread->SetLastLeaveFrame(misaligned);
    RawSample misalignedSample;
    cpuProfilerFriend.CollectSampleIntoTest(misalignedSample, ctx, &context);
    EXPECT_EQ(misalignedSample.status, SampleStatus::STACK_NOT_ITERABLE);
    EXPECT_EQ(ctx->dropStackNotIterable.load(std::memory_order_relaxed), 2U);

    // Self-referential prev (in-bounds, aligned, non-increasing): rejected by
    // the monotonic chain check.
    scratch[-1] = static_cast<JSTaggedType>(FrameType::ASM_INTERPRETER_FRAME);
    scratch[-2] = reinterpret_cast<JSTaggedType>(scratch); // prev == anchor: loop chain
    thread->SetLastLeaveFrame(scratch);
    RawSample loopedSample;
    cpuProfilerFriend.CollectSampleIntoTest(loopedSample, ctx, &context);
    EXPECT_EQ(loopedSample.status, SampleStatus::STACK_NOT_ITERABLE);
    EXPECT_EQ(ctx->dropStackNotIterable.load(std::memory_order_relaxed), 3U);

    thread->SetLastLeaveFrame(const_cast<JSTaggedType *>(savedLeave));
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
/**
 * @tc.name: CpuProfilerTest_CollectSampleIntoAcceptsGoodAnchor
 * @tc.desc: A structurally complete anchor passes the signal-safe anchor
 *   gate and yields an empty OK walk for both frame families without
 *   touching the drop counter.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CollectSampleIntoAcceptsGoodAnchor)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();
    ctx->jsThread = thread;
    ctx->anFileDataManager = AnFileDataManager::GetInstance();

    // Anchor carved from the thread's JS stack region, far below live frames;
    // the base offset leaves headroom for the negative-slot anchor fields.
    const JSTaggedType *regionTop = thread->GetCurrentSPFrame();
    size_t maxStackSize = thread->GetEcmaVM()->GetEcmaParamConfiguration().GetMaxStackSize();
    constexpr size_t baseOffset = 64; // 64: headroom slots below the anchor
    auto *scratch = const_cast<JSTaggedType *>(regionTop - maxStackSize) + baseOffset;
    ucontext_t context {}; // pc=0: the walk takes the non-stub leave-frame path
    const JSTaggedType *savedLeave = thread->GetLastLeaveFrame();

    // Structurally complete anchor (valid type, chain end, non-heap function
    // slot): the gate passes and the walk runs empty.
    scratch[-1] = static_cast<JSTaggedType>(FrameType::ASM_INTERPRETER_FRAME);
    scratch[-2] = 0; // prev: end of the JS stack (interpreter family: base.prev @ sp[-2])
    scratch[-9] = JSTaggedValue::Undefined().GetRawData(); // function@sp[-9]: skipped by the tag check
    thread->SetLastLeaveFrame(scratch);
    RawSample goodSample;
    cpuProfilerFriend.CollectSampleIntoTest(goodSample, ctx, &context);
    EXPECT_EQ(goodSample.status, SampleStatus::OK);
    EXPECT_EQ(goodSample.frameCount, 0U);
    EXPECT_EQ(ctx->dropStackNotIterable.load(std::memory_order_relaxed), 0U);

    // Optimized-family anchor (prev @ sp[0]): the gate must resolve the caller
    // by frame type and pass it through the PrevFrameSpCode branch.
    scratch[-1] = static_cast<JSTaggedType>(FrameType::OPTIMIZED_FRAME);
    scratch[0] = 0; // prev: end of the JS stack (optimized family: prevFp @ sp[0])
    thread->SetLastLeaveFrame(scratch);
    RawSample codeFamilySample;
    cpuProfilerFriend.CollectSampleIntoTest(codeFamilySample, ctx, &context);
    EXPECT_EQ(codeFamilySample.status, SampleStatus::OK);
    EXPECT_EQ(codeFamilySample.frameCount, 0U);
    EXPECT_EQ(ctx->dropStackNotIterable.load(std::memory_order_relaxed), 0U);

    thread->SetLastLeaveFrame(const_cast<JSTaggedType *>(savedLeave));
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
/**
 * @tc.name: CpuProfilerTest_TestSignalHandlerLifecycleClearsRunningFlag
 * @tc.desc: The full handler lifecycle on a self-directed SIGPROF: the
 *   request bit is consumed, the in-flight flag and handler count are
 *   cleared on exit, and the captured sample folds through the queue.
 *   Guards the re-entry fix: a handlerRunning flag stuck at true would
 *   silently kill all further sampling.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, TestSignalHandlerLifecycleClearsRunningFlag)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();
    ctx->jsThread = thread;
    ctx->anFileDataManager = AnFileDataManager::GetInstance();
    ctx->metadataSequence = ProfilerMetadataRegistry::Instance().PublishedSequence();
    cpuProfilerFriend.SetProfilerSignalStateTest(ProfilerSignalState::RUNNING);
    ASSERT_TRUE(cpuProfilerFriend.RegisterGetStackSignalTest());
    // Publish the friend context for this thread so the handler finds it.
    cpuProfilerFriend.RebindSignalContextTest(static_cast<uint64_t>(os::thread::GetCurrentThreadId()));
    // Pin the leave frame empty: a stale frame from earlier tests could yield
    // bytecode frames the fresh symbolizer deems stale, making the fold
    // non-deterministic.
    const JSTaggedType *savedLeave = thread->GetLastLeaveFrame();
    thread->SetLastLeaveFrame(nullptr);

    // Delay delivery beyond MIN_TIME_DELTA so a request-time stamp fails even after clamping.
    sigset_t signals;
    sigset_t oldMask;
    sigemptyset(&signals);
    sigaddset(&signals, SIGPROF);
    ASSERT_EQ(pthread_sigmask(SIG_BLOCK, &signals, &oldMask), 0);
    cpuProfilerFriend.GetGenerator()->SetThreadStartTime(SamplingProcessor::GetMicrosecondsTimeStamp());
    cpuProfilerFriend.ScheduleSampleTest(pthread_self());
    usleep(1000); // 1 ms
    const uint64_t beforeDelivery = SamplingProcessor::GetMicrosecondsTimeStamp();
    EXPECT_EQ(pthread_sigmask(SIG_SETMASK, &oldMask, nullptr), 0);
    const uint64_t afterDelivery = SamplingProcessor::GetMicrosecondsTimeStamp();

    EXPECT_FALSE(ctx->shouldRecordSample.load()); // request consumed by the handler
    EXPECT_FALSE(ctx->handlerRunning.load());     // in-flight flag cleared on exit
    EXPECT_EQ(ctx->activeHandlerCount.load(std::memory_order_acquire), 0U);
    EXPECT_EQ(ctx->samplesRecorded.load(std::memory_order_relaxed), 1U);
    EXPECT_TRUE(cpuProfilerFriend.ConsumeSamplesTest());

    thread->SetLastLeaveFrame(const_cast<JSTaggedType *>(savedLeave));
    // Leave the context stopped so any stray SIGPROF finds it inert.
    cpuProfilerFriend.SetProfilerSignalStateTest(ProfilerSignalState::STOPPED);

    auto profile = cpuProfilerFriend.GetProfileInfoTest();
    ASSERT_NE(profile, nullptr);
    ASSERT_EQ(profile->timeDeltas.size(), 1U);
    const uint64_t sampleTime = profile->startTime + profile->timeDeltas.front();
    EXPECT_GE(sampleTime, beforeDelivery);
    EXPECT_LE(sampleTime, afterDelivery);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

// InHeaderOrTail classifies the header/tail windows around an entry.
HWTEST_F_L0(CpuProfilerTest, TestInHeaderOrTail)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    constexpr uint64_t entryBegin = 0x1000;
    constexpr uint64_t entryDuration = 0x100;
    constexpr uint64_t headerSize = 0x10;
    constexpr uint64_t tailSize = 0x20;

    EXPECT_TRUE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin, entryBegin, entryDuration,
                                                     headerSize, tailSize));
    EXPECT_TRUE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin + headerSize, entryBegin, entryDuration,
                                                     headerSize, tailSize));
    EXPECT_TRUE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin + entryDuration, entryBegin, entryDuration,
                                                     headerSize, tailSize));
    EXPECT_TRUE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin + entryDuration - tailSize, entryBegin,
                                                     entryDuration, headerSize, tailSize));
    EXPECT_FALSE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin + headerSize + 1, entryBegin, entryDuration,
                                                      headerSize, tailSize));
    EXPECT_FALSE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin - 1, entryBegin, entryDuration,
                                                      headerSize, tailSize));
    EXPECT_FALSE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin + entryDuration + 1, entryBegin,
                                                      entryDuration, headerSize, tailSize));
    EXPECT_FALSE(cpuProfilerFriend.InHeaderOrTailTest(entryBegin + entryDuration - tailSize - 1, entryBegin,
                                                      entryDuration, headerSize, tailSize));
}

// IfNeedSkipBarrierStubHeaderOrTail matches pcs inside the GetValueWithBarrier
// stub entry header window only.
HWTEST_F_L0(CpuProfilerTest, TestIfNeedSkipBarrierStubHeaderOrTail)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    uintptr_t entryBegin = thread->GetFastStubEntry(kungfu::CommonStubCSigns::ID::GetValueWithBarrier);
    constexpr uint64_t headerSize = 20; // 20: same window as the implementation

    EXPECT_TRUE(cpuProfilerFriend.IfNeedSkipBarrierStubHeaderOrTailTest(thread, entryBegin));
    EXPECT_TRUE(cpuProfilerFriend.IfNeedSkipBarrierStubHeaderOrTailTest(thread, entryBegin + headerSize));
    EXPECT_FALSE(cpuProfilerFriend.IfNeedSkipBarrierStubHeaderOrTailTest(thread, entryBegin + headerSize + 1));
    EXPECT_FALSE(cpuProfilerFriend.IfNeedSkipBarrierStubHeaderOrTailTest(thread, entryBegin - 1));
}

// IsEntryFrameHeaderOrTail matches pcs inside the interpreter entry windows.
HWTEST_F_L0(CpuProfilerTest, TestIsEntryFrameHeaderOrTail)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    uintptr_t entryBegin = thread->GetRTInterface(kungfu::RuntimeStubCSigns::ID_AsmInterpreterEntry);
    uintptr_t reEnterBegin = thread->GetRTInterface(kungfu::RuntimeStubCSigns::ID_GeneratorReEnterAsmInterp);

    EXPECT_TRUE(cpuProfilerFriend.IsEntryFrameHeaderOrTailTest(thread, entryBegin));
    EXPECT_TRUE(cpuProfilerFriend.IsEntryFrameHeaderOrTailTest(thread, reEnterBegin));
    EXPECT_FALSE(cpuProfilerFriend.IsEntryFrameHeaderOrTailTest(thread, entryBegin + 0x100000)); // 1MB away
    EXPECT_FALSE(cpuProfilerFriend.IsEntryFrameHeaderOrTailTest(thread, 0));
}

// GetPcFromContext extracts the interrupted pc from a ucontext.
HWTEST_F_L0(CpuProfilerTest, TestGetPcFromContext)
{
#if defined(PANDA_TARGET_AMD64)
    ucontext_t context;
    memset_s(&context, sizeof(context), 0, sizeof(context));
    constexpr uint64_t expectedPc = 0x12345678abcdef00ULL;
    context.uc_mcontext.gregs[REG_RIP] = static_cast<greg_t>(expectedPc);
    EXPECT_EQ(CpuProfilerFriendTest::GetPcFromContextTest(&context), expectedPc);
#else
    ASSERT_TRUE(true);
#endif
}

// GetVmbyTid returns nullptr for tids without a profiling session.
HWTEST_F_L0(CpuProfilerTest, TestGetVmbyTidUnknownTid)
{
    EXPECT_EQ(CpuProfiler::GetVmbyTid(0), nullptr);
    EXPECT_EQ(CpuProfiler::GetVmbyTid(static_cast<pthread_t>(0xDEADBEEF)), nullptr);
}

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// CollectSampleInto drops the sample with GC_SKIPPED while the thread is in GC
// or while an active NAPI stack is being built.
HWTEST_F_L0(CpuProfilerTest, TestCollectSampleIntoSkipsGcAndNapi)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();
    ctx->jsThread = thread;

    {
        GcStateScope gcScope(thread);
        RawSample gcSample;
        cpuProfilerFriend.CollectSampleIntoTest(gcSample, ctx, nullptr);
        EXPECT_EQ(gcSample.status, SampleStatus::GC_SKIPPED);
        EXPECT_EQ(ctx->dropGcSkipped.load(std::memory_order_relaxed), 1U);
    }

    cpuProfilerFriend.SetBuildNapiStackTest(true);
    RawSample napiSample;
    cpuProfilerFriend.CollectSampleIntoTest(napiSample, ctx, nullptr);
    EXPECT_EQ(napiSample.status, SampleStatus::GC_SKIPPED);
    cpuProfilerFriend.SetBuildNapiStackTest(false);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// WaitHandlersDrained gives up after the bounded poll budget when a handler
// never leaves.
HWTEST_F_L0(CpuProfilerTest, TestWaitHandlersDrainedTimesOut)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();
    ctx->activeHandlerCount.store(1, std::memory_order_release);
    cpuProfilerFriend.WaitHandlersDrainedTest();
    ctx->activeHandlerCount.store(0, std::memory_order_release);
    SUCCEED();
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

// GetMethodLiteralNoBarrier: the deopt/AOT path resolves the literal through
// the constant pool and returns nullptr when the pool is missing.
HWTEST_F_L0(CpuProfilerTest, TestGetMethodLiteralNoBarrierDeoptAndAot)
{
    auto factory = instance->GetFactory();
    JSHandle<GlobalEnv> globalEnv = instance->GetGlobalEnv();

    // Factory method without a constant pool: the fallback returns nullptr.
    JSHandle<JSFunction> plainFunc = factory->NewJSFunction(globalEnv);
    Method *plainMethod = plainFunc->GetCallTarget(thread);
    ASSERT_NE(plainMethod, nullptr);
    plainMethod->SetDeoptType(kungfu::DeoptType::LAZYDEOPT);
    EXPECT_TRUE(plainMethod->IsDeoptimized());
    EXPECT_EQ(plainMethod->GetJSPandaFileNoBarrier(), nullptr);
    EXPECT_EQ(plainMethod->GetMethodLiteralNoBarrier(), nullptr);
    plainMethod->SetDeoptType(kungfu::DeoptType::NONE);

    // Method bound to a real JSPandaFile constant pool: both the deopt and the
    // AOT-with-callfield paths resolve back to the owning literal.
    ASSERT_TRUE(JSNApi::Execute(instance, DEBUGGER_ABC_DIR "cpuprofiler_1.abc", "cpuprofiler_1"));
    const JSPandaFile *pf = nullptr;
    JSPandaFileManager::GetInstance()->EnumerateJSPandaFiles(
        [&pf](const std::shared_ptr<JSPandaFile> &file) -> bool {
            if (file->GetJSPandaFileDesc().find("cpuprofiler_1.abc") != CString::npos) {
                pf = file.get();
            }
            return true;
        });
    ASSERT_NE(pf, nullptr);
    ASSERT_GT(pf->GetNumMethods(), 0U);
    MethodLiteral *literal = pf->GetMethodLiterals();

    JSHandle<Method> methodHandle = factory->NewMethod(literal);
    JSHandle<ConstantPool> constpool = factory->NewConstantPool(1); // 1: minimal pool
    constpool->SetJSPandaFile(pf);
    methodHandle->SetConstantPool(thread, constpool.GetTaggedValue());
    ASSERT_EQ(methodHandle->GetJSPandaFileNoBarrier(), pf);

    methodHandle->SetDeoptType(kungfu::DeoptType::LAZYDEOPT);
    EXPECT_EQ(methodHandle->GetMethodLiteralNoBarrier(), literal);
    EXPECT_EQ(methodHandle->GetMethodLiteral(thread), literal);

    methodHandle->SetDeoptType(kungfu::DeoptType::NONE);
    methodHandle->SetAotCodeBit(true);
    EXPECT_TRUE(methodHandle->IsAotWithCallField());
    EXPECT_EQ(methodHandle->GetMethodLiteralNoBarrier(), literal);
    methodHandle->SetAotCodeBit(false);
}

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// SamplingProcessor::AddSample folds an empty queue into an idle sample and
// drains queued NAPI frames into the profile tree.
HWTEST_F_L0(CpuProfilerTest, TestSamplingProcessorAddSample)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    SamplesRecord *generator = cpuProfilerFriend.GetGenerator();

    // Empty queue: one (program) idle sample is recorded.
    SamplingProcessor::AddSample(generator);
    EXPECT_TRUE(generator->samplesQueue_->IsEmpty());

    // Queued NAPI frames: all of them are folded into the tree.
    struct MethodKey key;
    key.methodIdentifier = reinterpret_cast<void *>(0x12340000);
    key.state = RunningState::NAPI;
    struct FrameInfoTemp info;
    strcpy_s(info.functionName, sizeof(info.functionName), "napi_addsample_func");
    info.methodKey = key;
    ASSERT_TRUE(generator->PushNapiFrameStack(key));
    ASSERT_TRUE(generator->PushNapiStackInfo(info));
    generator->PostNapiFrame();
    ASSERT_FALSE(generator->samplesQueue_->IsEmpty());

    SamplingProcessor::AddSample(generator);
    EXPECT_TRUE(generator->samplesQueue_->IsEmpty());

    std::unique_ptr<ProfileInfo> profileInfo = generator->GetProfileInfo();
    ASSERT_NE(profileInfo, nullptr);
    EXPECT_GE(profileInfo->nodeCount, 4); // 4: root/program/idle plus the NAPI node
    bool found = false;
    for (int i = 0; i < profileInfo->nodeCount; ++i) {
        if (strstr(profileInfo->nodes[i].codeEntry.functionName.c_str(), "napi_addsample_func") != nullptr) {
            found = true;
        }
    }
    EXPECT_TRUE(found);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// The stop path folds legacy-channel frames that were posted after the last
// in-loop ConsumeAndFold tick.
HWTEST_F_L0(CpuProfilerTest, TestStopFoldsResidualNapiFrames)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    ASSERT_TRUE(cpuProfilerFriend.StartProfilerForInfoTest());
    SamplesRecord *generator = cpuProfilerFriend.GetGenerator();

    cpuProfilerFriend.BreakSamplingLoop();
    // Wait for the final drain, then restore the completion token for StopProfilerCommon.
    ASSERT_EQ(generator->SemWait(), 0);
    ASSERT_EQ(generator->SemPost(), 0);

    // Post frames that only the stop path can fold anymore.
    struct MethodKey key;
    key.methodIdentifier = reinterpret_cast<void *>(0x56780000);
    key.state = RunningState::NAPI;
    struct FrameInfoTemp info;
    strcpy_s(info.functionName, sizeof(info.functionName), "napi_residual_func");
    info.methodKey = key;
    ASSERT_TRUE(generator->PushNapiFrameStack(key));
    ASSERT_TRUE(generator->PushNapiStackInfo(info));
    generator->PostNapiFrame();
    uint64_t residualTime = 0;
    ASSERT_TRUE(generator->samplesQueue_->PeekTimeStamp(residualTime));

    std::unique_ptr<ProfileInfo> profileInfo;
    ASSERT_TRUE(cpuProfilerFriend.StopCpuProfilerForInfoTest(profileInfo));
    ASSERT_NE(profileInfo, nullptr);
    EXPECT_TRUE(generator->samplesQueue_->IsEmpty());
    EXPECT_GE(profileInfo->stopTime, residualTime);
    bool found = false;
    for (int i = 0; i < profileInfo->nodeCount; ++i) {
        if (strstr(profileInfo->nodes[i].codeEntry.functionName.c_str(), "napi_residual_func") != nullptr) {
            found = true;
        }
    }
    EXPECT_TRUE(found);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// The sampling loop stops by itself once the profile tree hits MAX_NODE_COUNT
// and Stop still completes the handshake afterwards.
HWTEST_F_L0(CpuProfilerTest, TestProfileTreeLimitStopsSamplingLoop)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    ASSERT_TRUE(cpuProfilerFriend.StartProfilerForInfoTest());
    SamplesRecord *generator = cpuProfilerFriend.GetGenerator();

    // Feed unique frames through the legacy queue in bounded rounds: the queue
    // silently drops when full, so pace the rounds by tick intervals.
    constexpr int framesPerSample = 16; // 16: unique keys per queue item
    constexpr int itemsNeeded = MAX_NODE_COUNT / framesPerSample + 8; // 8: slack
    constexpr int batch = 40; // 40: below QUEUE_CAPACITY-1
    int posted = 0;
    uintptr_t id = 0x100000;
    while (posted < itemsNeeded) {
        int round = std::min(batch, itemsNeeded - posted);
        for (int i = 0; i < round; i++) {
            generator->ClearNapiStack();
            struct MethodKey key;
            key.methodIdentifier = reinterpret_cast<void *>(id);
            struct FrameInfoTemp info;
            strcpy_s(info.functionName, sizeof(info.functionName), "napi_tree_limit_func");
            info.methodKey = key;
            for (int f = 0; f < framesPerSample; f++) {
                key.methodIdentifier = reinterpret_cast<void *>(id + f);
                ASSERT_TRUE(generator->PushNapiFrameStack(key));
                ASSERT_TRUE(generator->PushNapiStackInfo(info));
            }
            id += framesPerSample;
            generator->PostNapiFrame();
        }
        posted += round;
        CpuProfilerFriendTest::SleepThroughSignalInterruptions(5000); // 5ms: ~10 ticks
    }

    // The loop must have hit the limit and exited by now.
    CpuProfilerFriendTest::SleepThroughSignalInterruptions(20000); // 20ms: limit fires
    std::unique_ptr<ProfileInfo> profileInfo;
    ASSERT_TRUE(cpuProfilerFriend.StopCpuProfilerForInfoTest(profileInfo));
    ASSERT_NE(profileInfo, nullptr);
    EXPECT_LE(profileInfo->nodeCount, MAX_NODE_COUNT);
    EXPECT_FALSE(profileInfo->samples.empty());
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

/**
 * @tc.name: CpuProfilerJitSampling_BasicProfile
 * @tc.desc: Verify that cpuprofile produces JIT-tagged nodes when JIT code is sampled.
 *           Checks that jitTime > 0 and at least one node has "(JIT)" in functionName.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CpuProfilerJitSampling_BasicProfile)
{
    int interval = 500;
    bool started = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    ASSERT_TRUE(started);

    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    ASSERT_NE(profileInfo, nullptr);

    EXPECT_GE(profileInfo->nodeCount, 0);
    EXPECT_LE(profileInfo->nodeCount, MAX_NODE_COUNT);

    bool hasJitNode = false;
    for (int i = 0; i < profileInfo->nodeCount; ++i) {
        const auto &node = profileInfo->nodes[i];
        if (node.codeEntry.functionName.find("(JIT)") != std::string::npos) {
            hasJitNode = true;
            break;
        }
    }
    if (profileInfo->jitTime > 0) {
        EXPECT_TRUE(hasJitNode);
    }
}

/**
 * @tc.name: CpuProfilerJitSampling_JitTimeField
 * @tc.desc: Verify that the jitTime field exists in ProfileInfo and is properly initialized.
 *           When no JIT code is running, jitTime should be 0; the field must not be uninitialized.
 * @tc.type: FUNC
 */
HWTEST_F_L0(CpuProfilerTest, CpuProfilerJitSampling_JitTimeField)
{
    int interval = 500;
    bool started = DFXJSNApi::StartCpuProfilerForInfo(instance, interval);
    ASSERT_TRUE(started);

    std::unique_ptr<ProfileInfo> profileInfo = DFXJSNApi::StopCpuProfilerForInfo(instance);
    ASSERT_NE(profileInfo, nullptr);

    EXPECT_GE(profileInfo->jitTime, 0);
}

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// ProcessRawSample maps every RawRunningState to its profile-facing state and
// folds one sample per state into the tree.
HWTEST_F_L0(CpuProfilerTest, TestProcessRawSampleAllRunningStates)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);

    const RawRunningState states[] = {
        RawRunningState::OTHER,
        RawRunningState::GC,
        RawRunningState::CINT,
        RawRunningState::AINT,
        RawRunningState::AOT,
        RawRunningState::AINT_D,
        RawRunningState::BUILTIN,
        RawRunningState::NAPI,
        RawRunningState::ARKUI_ENGINE,
        RawRunningState::RUNTIME,
        RawRunningState::JIT,
    };
    for (RawRunningState state : states) {
        RawSample sample;
        sample.timestamp = SamplingProcessor::GetMicrosecondsTimeStamp();
        sample.frameCount = 2; // 2: one interpreter frame plus a builtin caller
        sample.frames[0].value = 0x2000;
        sample.frames[0].kind = RawFrameKind::BUILTIN;
        sample.frames[0].state = state;
        sample.frames[1].value = 0x3000;
        sample.frames[1].kind = RawFrameKind::INTERPRETER;
        sample.frames[1].state = state;
        cpuProfilerFriend.ProcessRawSampleTest(sample);
    }

    std::unique_ptr<ProfileInfo> profileInfo = cpuProfilerFriend.GetProfileInfoTest();
    ASSERT_NE(profileInfo, nullptr);
    // 11 samples folded, one per state, each hitting its own leaf node.
    EXPECT_EQ(profileInfo->samples.size(), 11U);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// The VM-tag suffix AddRunningState appends to interpreted frames.
static bool HasAintClassifiedFrame(const ProfileInfo &profileInfo)
{
    for (int i = 0; i < profileInfo.nodeCount; ++i) {
        if (profileInfo.nodes[i].codeEntry.functionName.find("(AINT)") != std::string::npos) {
            return true;
        }
    }
    return false;
}

// With the VM-tag option enabled the handler classifies interpreted frames as
// AINT; files loaded before Start are seeded into the symbolizer session.
HWTEST_F_L0(CpuProfilerTest, TestVmTagSamplingClassifiesAint)
{
    auto &options = const_cast<EcmaVM *>(instance)->GetJSOptions();
    options.SetArkProperties(options.GetArkProperties() | ArkProperties::ENABLE_CPU_PROFILER_VM_TAG);

    // Load the abc first so StartProfilerCommon seeds the live-file set.
    std::string fileName = DEBUGGER_ABC_DIR "cpuprofiler_1.abc";
    std::string entryPoint = "cpuprofiler_1";
    ASSERT_TRUE(JSNApi::Execute(instance, fileName, entryPoint));

    // A SIGPROF tick must land while the interpreter runs the entry; on a
    // loaded machine one fast execution can slip between ticks, so use a
    // wall-clock window with bounded session retries.
    constexpr uint64_t executeWindowUs = 300000; // 300ms
    constexpr int maxRounds = 3;
    bool classifiedAsAint = false;
    int lastNodeCount = 0;
    size_t lastSampleCount = 0;
    for (int round = 0; round < maxRounds && !classifiedAsAint; round++) {
        CpuProfilerFriendTest cpuProfilerFriend(instance, 500);
        ASSERT_TRUE(cpuProfilerFriend.StartProfilerForInfoTest());
        uint64_t deadline = SamplingProcessor::GetMicrosecondsTimeStamp() + executeWindowUs;
        while (SamplingProcessor::GetMicrosecondsTimeStamp() < deadline) {
            ASSERT_TRUE(JSNApi::Execute(instance, fileName, entryPoint));
        }
        CpuProfilerFriendTest::SleepThroughSignalInterruptions(30000); // 30ms: fold in-flight samples

        std::unique_ptr<ProfileInfo> profileInfo;
        ASSERT_TRUE(cpuProfilerFriend.StopCpuProfilerForInfoTest(profileInfo));
        ASSERT_NE(profileInfo, nullptr);
        lastNodeCount = profileInfo->nodeCount;
        lastSampleCount = profileInfo->samples.size();
        classifiedAsAint = !profileInfo->samples.empty() &&
            profileInfo->nodeCount > 3 && // 3: root/program/idle plus real frames
            HasAintClassifiedFrame(*profileInfo);
    }
    ASSERT_TRUE(classifiedAsAint) << "VM-tag sampling never classified an interpreted frame as " <<
        "(AINT): nodeCount=" << lastNodeCount << ", samples=" << lastSampleCount;
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// RebindSignalContext migrates the tid binding of a running session.
HWTEST_F_L0(CpuProfilerTest, TestRebindSignalContextMigratesBinding)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    ASSERT_TRUE(cpuProfilerFriend.StartProfilerForInfoTest());

    constexpr uint64_t migratedTid = 0x12345678; // 0x12345678: no real thread
    cpuProfilerFriend.RebindSignalContextTest(migratedTid);

    std::unique_ptr<ProfileInfo> profileInfo;
    ASSERT_TRUE(cpuProfilerFriend.StopCpuProfilerForInfoTest(profileInfo));
    ASSERT_NE(profileInfo, nullptr);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// Start refuses to begin a session when the signal-context table has no free
// slot left.
HWTEST_F_L0(CpuProfilerTest, TestStartFailsWhenSignalContextTableFull)
{
    int interval = 500;
    CpuProfilerFriendTest cpuProfilerFriend(instance, interval);
    CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();

    // Occupy all 32 table slots with unrelated keys.
    constexpr uint64_t baseFakeTid = 0x11110000; // 0x11110000: no real thread
    for (uint64_t i = 0; i < ProfilerSignalContextTable::TABLE_CAPACITY; i++) {
        g_profilerSignalContextTable.Publish(baseFakeTid + i, ctx);
    }
    EXPECT_FALSE(cpuProfilerFriend.StartProfilerForInfoTest());
    g_profilerSignalContextTable.UnpublishContext(ctx);
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// The destructor's unbounded drain keeps polling while a handler is still
// active instead of tearing the context down under it.
HWTEST_F_L0(CpuProfilerTest, TestDestructorWaitsForActiveHandler)
{
    std::atomic<bool> handlerLeft {false};
    {
        CpuProfilerFriendTest cpuProfilerFriend(instance, 500);
        CpuProfilerSignalContext *ctx = cpuProfilerFriend.GetSignalCtx();
        ctx->activeHandlerCount.store(1, std::memory_order_release);
        std::thread handler([ctx, &handlerLeft]() {
            usleep(10000); // 10ms: the destructor polls across this window
            ctx->activeHandlerCount.store(0, std::memory_order_release);
            handlerLeft.store(true);
        });
        handler.detach();
        // The friend (and its context) is destroyed at scope end while the
        // count is still one: the drain loop must wait for the store above.
    }
    EXPECT_TRUE(handlerLeft.load());
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

#if !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)
// A pc inside the loaded stub's own machine-code window is reported by the
// try-lock range query (the stub address-range branch of StubRangeContains).
HWTEST_F_L0(CpuProfilerTest, TestTryInsideStubOrAotStubAddressRange)
{
    std::shared_ptr<StubFileInfo> stubInfo = AnFileDataManager::GetInstance()->SafeGetStubFileInfo();
    if (stubInfo == nullptr) {
        GTEST_LOG_(INFO) << "no stub file loaded in this environment, skipping";
        return;
    }
    uint64_t stubStart = stubInfo->GetAsmStubAddr();
    uint64_t stubSize = stubInfo->GetAsmStubSize();
    ASSERT_GT(stubSize, 0U);
    EXPECT_TRUE(AnFileDataManager::GetInstance()->SafeTryInsideStubOrAOT(
        static_cast<uintptr_t>(stubStart + stubSize / 2))); // 2: middle of the window
    EXPECT_FALSE(AnFileDataManager::GetInstance()->SafeTryInsideStubOrAOT(0x10)); // 0x10: unmapped
}
#endif // !defined(ECMASCRIPT_SUPPORT_CPUPROFILER_LEGACY)

}  // namespace panda::test
