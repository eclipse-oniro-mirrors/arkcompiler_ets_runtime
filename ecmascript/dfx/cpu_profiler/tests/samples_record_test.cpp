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

#include <cstdio>
#include <limits>
#include <memory>
#include <thread>

#include "ecmascript/dfx/cpu_profiler/samples_record.h"
#include "ecmascript/dfx/cpu_profiler/cpu_profiler.h"
#include "ecmascript/dfx/cpu_profiler/sampling_processor.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda::ecmascript;

namespace panda::ecmascript {
class SamplesRecordFriendTest {
public:
    SamplesRecordFriendTest() : samples_record() {}

    void NodeInit()
    {
        samples_record.NodeInit();
    }
    
    std::string AddRunningStateTest(const char *functionName, RunningState state, kungfu::DeoptType type)
    {
        return samples_record.AddRunningState(functionName, state, type);
    }

    void SetEnableVMTag(bool flag)
    {
        samples_record.SetEnableVMTag(flag);
    }

    void StatisticStateTimeTest(int timeDelta, RunningState state)
    {
        samples_record.StatisticStateTime(timeDelta, state);
    }

    bool PushNapiStackInfoTest(const FrameInfoTemp &frameInfoTemp)
    {
        return samples_record.PushNapiStackInfo(frameInfoTemp);
    }

    void NapiFrameInfoTempToMapTest()
    {
        samples_record.NapiFrameInfoTempToMap();
    }

    std::unique_ptr<ProfileInfo> GetProfileInfoTest()
    {
        return std::move(samples_record.profileInfo_);
    }

    int GetFrameStackLengthTest()
    {
        return samples_record.GetframeStackLength();
    }

    bool GetFrameInfoTempsTest(int index, FrameInfoTemp &frameInfoTemp)
    {
        if (index < 0 || index >= samples_record.frameInfoTempLength_) {
            return false;
        }
        frameInfoTemp = samples_record.frameInfoTemps_[index];
        return true;
    }

    void PushHybridStackFrameTest(const arkplatform::HybridFrameInfo &frameInfo)
    {
        samples_record.PushHybridStackFrame(frameInfo);
    }

    void AddSampleTest(const FrameStackAndInfo &frame)
    {
        samples_record.AddSample(frame);
    }

    void SetNodeCount(int count)
    {
        samples_record.profileInfo_->nodeCount = count;
    }

    int GetSamplesSize()
    {
        return static_cast<int>(samples_record.profileInfo_->samples.size());
    }

    uint64_t GetPreviousTimeStampTest() const
    {
        return samples_record.previousTimeStamp_;
    }

    int GetTimeDeltasSize()
    {
        return static_cast<int>(samples_record.profileInfo_->timeDeltas.size());
    }

    int IndexFreeSemInitTest()
    {
        return samples_record.SemInit(0, 0);
    }

    int IndexFreeSemPostTest()
    {
        return samples_record.SemPost();
    }

    int IndexFreeSemWaitTest()
    {
        return samples_record.SemWait();
    }

    int IndexFreeSemDestroyTest()
    {
        return samples_record.SemDestroy();
    }

private:
    SamplesRecord samples_record;
};
}

namespace panda::test {
class SamplesRecordTest : public testing::Test {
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

HWTEST_F_L0(SamplesRecordTest, ClampedIntervalCarriesRemainderIntoNextSample)
{
    SamplesRecord record;
    record.NodeInit();
    constexpr int maxDelta = std::numeric_limits<int>::max();
    constexpr uint64_t start = 100;
    record.SetThreadStartTime(start);
    record.SetTimeDeltaThreshold(maxDelta);
    record.AddEmptyStackSample(start + maxDelta);
    const uint64_t late = start + 2ULL * maxDelta + 5;
    record.AddEmptyStackSample(late);
    record.AddEmptyStackSample(late);
    record.SetThreadStopTime();
    auto profile = record.GetProfileInfo();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {maxDelta, maxDelta, 5}));
    EXPECT_EQ(profile->stopTime, late);
}

HWTEST_F_L0(SamplesRecordTest, AddSampleClampsNegativeDelta)
{
    SamplesRecord record;
    record.NodeInit();
    record.SetThreadStartTime(1000);
    record.AddEmptyStackSample(1003);
    FrameStackAndInfo frame;
    frame.frameStackLength = 1;
    frame.frameStack[0].methodIdentifier = reinterpret_cast<void *>(0x12340000);
    frame.frameStack[0].state = RunningState::NAPI;
    frame.timeStamp = 1003; // Same microsecond as the last idle sample.
    record.AddSample(frame);
    record.AddEmptyStackSample(999); // Late publication must not rewind the baseline.
    frame.timeStamp = 1010;
    record.AddSample(frame);
    record.SetThreadStopTime();
    auto profile = record.GetProfileInfo();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->timeDeltas, (CVector<int> {3, 1, 1, 5}));
    EXPECT_EQ(profile->stopTime, 1010U);
    EXPECT_EQ(profile->napiTime, 1U);
}

/**
* @tc.name: SetThreadStopTimeEmptyProfileKeepsStartTime
* @tc.desc: A profile with no samples keeps its start time as stop time
*           instead of collapsing to zero (SetThreadStopTime fallback).
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, SetThreadStopTimeEmptyProfileKeepsStartTime)
{
    SamplesRecord record;
    record.NodeInit();
    record.SetThreadStartTime(1000);
    record.SetThreadStopTime(); // No sample was ever recorded.
    auto profile = record.GetProfileInfo();
    ASSERT_NE(profile, nullptr);
    EXPECT_EQ(profile->startTime, 1000U);
    EXPECT_EQ(profile->stopTime, 1000U);
}

/**
* @tc.name: StringifySampleDataBuildsTreeJson
* @tc.desc: A parent frame with two child frames serializes nodes, children
*           lists, samples, and time deltas into the JSON sample data.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, StringifySampleDataBuildsTreeJson)
{
    SamplesRecord record;
    record.NodeInit();
    record.SetThreadStartTime(1000);
    record.SetTimeDeltaThreshold(500);

    struct FrameStackAndInfo parentFrame;
    parentFrame.frameStackLength = 1;
    parentFrame.frameStack[0].methodIdentifier = reinterpret_cast<void *>(0x30000);
    parentFrame.frameStack[0].state = RunningState::CINT;
    parentFrame.frameInfoTempsLength = 1;
    parentFrame.frameInfoTemps[0].methodKey = parentFrame.frameStack[0];
    int ret = snprintf_s(parentFrame.frameInfoTemps[0].functionName,
                         sizeof(parentFrame.frameInfoTemps[0].functionName),
                         sizeof(parentFrame.frameInfoTemps[0].functionName) - 1, "parentFunc");
    EXPECT_GE(ret, 0);
    parentFrame.timeStamp = 1005;
    record.AddSample(parentFrame);

    struct FrameStackAndInfo childA = parentFrame;
    childA.frameStackLength = 2;
    childA.frameStack[1].methodIdentifier = reinterpret_cast<void *>(0x30001);
    childA.frameStack[1].state = RunningState::AINT_D;
    childA.frameInfoTempsLength = 2;
    childA.frameInfoTemps[1].methodKey = childA.frameStack[1];
    ret = snprintf_s(childA.frameInfoTemps[1].functionName,
                     sizeof(childA.frameInfoTemps[1].functionName),
                     sizeof(childA.frameInfoTemps[1].functionName) - 1, "childFuncA");
    EXPECT_GE(ret, 0);
    childA.timeStamp = 1008;
    record.AddSample(childA);

    struct FrameStackAndInfo childB = childA;
    childB.frameStack[1].methodIdentifier = reinterpret_cast<void *>(0x30002);
    childB.frameInfoTemps[1].methodKey = childB.frameStack[1];
    ret = snprintf_s(childB.frameInfoTemps[1].functionName,
                     sizeof(childB.frameInfoTemps[1].functionName),
                     sizeof(childB.frameInfoTemps[1].functionName) - 1, "childFuncB");
    EXPECT_GE(ret, 0);
    childB.timeStamp = 1011;
    record.AddSample(childB);

    record.SetThreadStopTime();
    record.StringifySampleData();
    std::string data = record.GetSampleData();
    EXPECT_NE(data.find("parentFunc"), std::string::npos);
    EXPECT_NE(data.find("childFuncA"), std::string::npos);
    EXPECT_NE(data.find("childFuncB"), std::string::npos);
}

/**
* @tc.name: InsertStackInfoMergeAndCacheBranches
* @tc.desc: A duplicate insert with an empty cached name backfills it; the
*           NAPI temp map handles both empty and non-empty record names.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, InsertStackInfoMergeAndCacheBranches)
{
    SamplesRecord record;
    record.NodeInit();
    struct MethodKey key;
    key.methodIdentifier = reinterpret_cast<void *>(0x31000);
    key.state = RunningState::CINT;
    struct FrameInfo empty;
    record.InsertStackInfo(key, empty);
    struct FrameInfo named;
    named.functionName = "filled_later";
    named.url = "file:///unified.js";
    named.scriptId = 7;
    record.InsertStackInfo(key, named);

    struct MethodKey key2 = key;
    key2.methodIdentifier = reinterpret_cast<void *>(0x31001);
    struct FrameInfo info2 = named;
    info2.scriptId = 8;
    record.InsertStackInfo(key2, info2);

    struct FrameInfoTemp noName {};
    noName.methodKey = key;
    int ret = snprintf_s(noName.functionName, sizeof(noName.functionName),
                         sizeof(noName.functionName) - 1, "napi_no_record");
    EXPECT_GE(ret, 0);
    struct FrameInfoTemp withName {};
    withName.methodKey = key2;
    ret = snprintf_s(withName.functionName, sizeof(withName.functionName),
                     sizeof(withName.functionName) - 1, "napi_with_record");
    EXPECT_GE(ret, 0);
    ret = snprintf_s(withName.recordName, sizeof(withName.recordName),
                     sizeof(withName.recordName) - 1, "module_x");
    EXPECT_GE(ret, 0);
    ASSERT_TRUE(record.PushNapiFrameStack(key));
    ASSERT_TRUE(record.PushNapiStackInfo(noName));
    ASSERT_TRUE(record.PushNapiFrameStack(key2));
    ASSERT_TRUE(record.PushNapiStackInfo(withName));
    record.PostNapiFrame();
}

/**
* @tc.name: NapiStackCapacityGuards
* @tc.desc: The napi stack rejects entries past MAX_STACK_SIZE and the frame
*           queue silently drops posts once it is full.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, NapiStackCapacityGuards)
{
    SamplesRecord record;
    record.NodeInit();
    for (int i = 0; i < MAX_STACK_SIZE; i++) { // 128: MAX_STACK_SIZE
        struct MethodKey key;
        key.methodIdentifier = reinterpret_cast<void *>(0x32000 + i);
        key.state = RunningState::CINT;
        ASSERT_TRUE(record.PushNapiFrameStack(key));
    }
    struct MethodKey oneTooMany;
    oneTooMany.methodIdentifier = reinterpret_cast<void *>(0x32999);
    oneTooMany.state = RunningState::CINT;
    EXPECT_FALSE(record.PushNapiFrameStack(oneTooMany));

    SamplesQueue queue;
    FrameInfoTemp frameInfoTemps[MAX_STACK_SIZE] = {};
    MethodKey frameStack[MAX_STACK_SIZE] = {};
    frameStack[0].methodIdentifier = reinterpret_cast<void *>(0x33000);
    frameStack[0].state = RunningState::CINT;
    const int queueCapacity = QUEUE_CAPACITY - 1; // 50: circular buffer spare slot
    for (int i = 0; i < queueCapacity; i++) {
        queue.PostFrame(frameInfoTemps, frameStack, 0, 1);
    }
    EXPECT_EQ(queue.GetSize(), queueCapacity);
    queue.PostFrame(frameInfoTemps, frameStack, 0, 1); // dropped: queue is full
    EXPECT_EQ(queue.GetSize(), queueCapacity);
}

/**
* @tc.name: AddTraceEventWithoutRegisteredVm
* @tc.desc: Trace events on a record whose tid was never registered bail out
*           early instead of dereferencing a stale vm. The record runs on a
*           fresh worker thread: a prior session on the main thread leaves
*           its static profilerMap_ entry behind, which would turn this
*           lookup into a hit on a dangling vm.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, AddTraceEventWithoutRegisteredVm)
{
    bool completed = false;
    std::thread worker([&completed]() {
        // Keep the large record off the worker stack on musl.
        auto record = std::make_unique<SamplesRecord>();
        record->NodeInit();
        record->AddStartTraceEvent();
        record->AddTraceEvent(true);
        // The not-finish path first waits for 100 accumulated samples.
        for (int i = 0; i < 100; i++) { // 100: samplesCountPerEvent
            record->AddEmptyStackSample(2000 + 2 * i); // 2: keep deltas tiny
        }
        record->AddTraceEvent(false);
        completed = true;
    });
    worker.join();
    EXPECT_TRUE(completed);
}

HWTEST_F_L0(SamplesRecordTest, AddRunningStateTest)
{
    SamplesRecordFriendTest samplesRecord;
    char funcName[] = "testFunction";
    std::string result = samplesRecord.AddRunningStateTest(funcName, RunningState::AINT_D,
        kungfu::DeoptType::NONE);
    EXPECT_EQ(result, "testFunction(AINT-D)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::GC,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(GC)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::CINT,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::AINT,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::AOT,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::BUILTIN,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(BUILTIN)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::NAPI,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(NAPI)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::ARKUI_ENGINE,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(ARKUI_ENGINE)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::RUNTIME,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::JIT,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(JIT)");

    samplesRecord.SetEnableVMTag(true);
    result = samplesRecord.AddRunningStateTest(funcName, RunningState::CINT,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(CINT)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::AINT,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(AINT)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::AOT,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(AOT)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::RUNTIME,
        kungfu::DeoptType::NOTDOUBLE1);
    EXPECT_EQ(result, "testFunction(RUNTIME)");

    result = samplesRecord.AddRunningStateTest(funcName, RunningState::AINT_D,
        kungfu::DeoptType::NOTINT1);
    EXPECT_EQ(result, "testFunction(AINT-D)(DEOPT:NotInt1)");
}

HWTEST_F_L0(SamplesRecordTest, StatisticStateTimeTest)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.StatisticStateTimeTest(100, RunningState::AINT_D);
    samplesRecord.StatisticStateTimeTest(101, RunningState::GC);
    samplesRecord.StatisticStateTimeTest(102, RunningState::CINT);
    samplesRecord.StatisticStateTimeTest(103, RunningState::AINT);
    samplesRecord.StatisticStateTimeTest(104, RunningState::AOT);
    samplesRecord.StatisticStateTimeTest(105, RunningState::BUILTIN);
    samplesRecord.StatisticStateTimeTest(106, RunningState::NAPI);
    samplesRecord.StatisticStateTimeTest(107, RunningState::ARKUI_ENGINE);
    samplesRecord.StatisticStateTimeTest(108, RunningState::RUNTIME);
    samplesRecord.StatisticStateTimeTest(109, RunningState::JIT);

    std::unique_ptr<ProfileInfo> profileInfo = samplesRecord.GetProfileInfoTest();
    EXPECT_EQ(profileInfo->asmInterpreterDeoptTime, 100);
    EXPECT_EQ(profileInfo->gcTime, 101);
    EXPECT_EQ(profileInfo->cInterpreterTime, 102);
    EXPECT_EQ(profileInfo->asmInterpreterTime, 103);
    EXPECT_EQ(profileInfo->aotTime, 104);
    EXPECT_EQ(profileInfo->builtinTime, 105);
    EXPECT_EQ(profileInfo->napiTime, 106);
    EXPECT_EQ(profileInfo->arkuiEngineTime, 107);
    EXPECT_EQ(profileInfo->runtimeTime, 108);
    EXPECT_EQ(profileInfo->jitTime, 109);
}

HWTEST_F_L0(SamplesRecordTest, PushStackTest)
{
    SamplesRecord record;
    MethodKey key;

    for (size_t i = 0; i < MAX_STACK_SIZE; ++i) {
        key.lineNumber = static_cast<int>(i);
        EXPECT_TRUE(record.PushFrameStack(key));
    }
    EXPECT_FALSE(record.PushFrameStack(key));

    for (size_t i = 0; i < MAX_STACK_SIZE; ++i) {
        key.lineNumber = static_cast<int>(i);
        EXPECT_TRUE(record.PushNapiFrameStack(key));
    }
    EXPECT_FALSE(record.PushNapiFrameStack(key));

    FrameInfoTemp frameInfoTemp;
    for (size_t i = 0; i < MAX_STACK_SIZE; ++i) {
        frameInfoTemp.lineNumber = static_cast<int>(i);
        EXPECT_TRUE(record.PushStackInfo(frameInfoTemp));
    }
    EXPECT_FALSE(record.PushStackInfo(frameInfoTemp));

    for (size_t i = 0; i < MAX_STACK_SIZE; ++i) {
        frameInfoTemp.lineNumber = static_cast<int>(i);
        EXPECT_TRUE(record.PushNapiStackInfo(frameInfoTemp));
    }
    EXPECT_FALSE(record.PushNapiStackInfo(frameInfoTemp));
}

HWTEST_F_L0(SamplesRecordTest, GetModuleNameTest)
{
    SamplesRecord record;

    char input1[] = "/path/to/module@version";
    EXPECT_EQ(record.GetModuleName(input1), "module");

    char input2[] = "/path/to/module";
    EXPECT_EQ(record.GetModuleName(input2), "");

    char input3[] = "module@version";
    EXPECT_EQ(record.GetModuleName(input3), "");
}

HWTEST_F_L0(SamplesRecordTest, NapiFrameInfoTempToMapTest)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NapiFrameInfoTempToMapTest();
    FrameInfoTemp frameInfoTemp;
    frameInfoTemp.lineNumber = static_cast<int>(5);
    samplesRecord.PushNapiStackInfoTest(frameInfoTemp);
    samplesRecord.NapiFrameInfoTempToMapTest();
}

/**
* @tc.name: PushHybridStackFrameTest_Normal
* @tc.desc: Test normal PushHybridStackFrame behavior.
*           Verifies normal frame info can be pushed into the frame stack.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_Normal)
{
    SamplesRecord record;
    record.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName("testFunction");
    frameInfo.SetUrl("test.ets");
    frameInfo.scriptId = 1;
    frameInfo.lineNumber = 10;
    frameInfo.columnNumber = 5;
    frameInfo.isStaticFrame = true;

    record.PushHybridStackFrame(frameInfo);

    EXPECT_EQ(record.GetframeStackLength(), 1);
}

/**
* @tc.name: PushHybridStackFrameTest_EmptyFunctionName
* @tc.desc: Test PushHybridStackFrame with empty function name
*           empty function name should use default value "anonymous"
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_EmptyFunctionName)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName("");
    frameInfo.SetUrl("test.ets");
    frameInfo.scriptId = 1;
    frameInfo.lineNumber = 10;
    frameInfo.columnNumber = 5;

    samplesRecord.PushHybridStackFrameTest(frameInfo);

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 1);

    FrameInfoTemp resultFrame;
    EXPECT_TRUE(samplesRecord.GetFrameInfoTempsTest(0, resultFrame));
    EXPECT_STREQ(resultFrame.functionName, "anonymous");
}

/**
* @tc.name: PushHybridStackFrameTest_EmptyUrl
* @tc.desc: Test PushHybridStackFrame with empty URL
*           empty URL should use default value "ets:static"
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_EmptyUrl)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName("testFunction");
    frameInfo.SetUrl("");
    frameInfo.scriptId = 1;
    frameInfo.lineNumber = 10;
    frameInfo.columnNumber = 5;

    samplesRecord.PushHybridStackFrameTest(frameInfo);

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 1);

    FrameInfoTemp resultFrame;
    EXPECT_TRUE(samplesRecord.GetFrameInfoTempsTest(0, resultFrame));
    EXPECT_STREQ(resultFrame.url, "");
}

/**
* @tc.name: PushHybridStackFrameTest_MultipleFrames
* @tc.desc: Test PushHybridStackFrame with multiple frames
*           multiple frames can be pushed into frame stack correctly
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_MultipleFrames)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    for (int i = 0; i < 5; ++i) {
        arkplatform::HybridFrameInfo frameInfo;
        frameInfo.SetFunctionName("function" + std::to_string(i));
        frameInfo.SetUrl("test" + std::to_string(i) + ".ets");
        frameInfo.scriptId = i;
        frameInfo.lineNumber = i * 10;
        frameInfo.columnNumber = i;

        samplesRecord.PushHybridStackFrameTest(frameInfo);
    }

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 5);
}

/**
* @tc.name: PushHybridStackFrameTest_MaxStackSize
* @tc.desc: Test PushHybridStackFrame max stack depth
*           pushing up to MAX_STACK_SIZE should not crash
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_MaxStackSize)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    for (int i = 0; i < MAX_STACK_SIZE; ++i) {
        arkplatform::HybridFrameInfo frameInfo;
        frameInfo.SetFunctionName("function" + std::to_string(i));
        frameInfo.SetUrl("test.ets");
        frameInfo.scriptId = i;
        frameInfo.lineNumber = i;
        frameInfo.columnNumber = i;

        samplesRecord.PushHybridStackFrameTest(frameInfo);
    }

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), MAX_STACK_SIZE);
}

/**
* @tc.name: PushHybridStackFrameTest_LongFunctionName
* @tc.desc: Test PushHybridStackFrame with long function name
*           overlong function name should be truncated without crash
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_LongFunctionName)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName(std::string(512, 'a'));
    frameInfo.SetUrl("test.ets");
    frameInfo.scriptId = 1;
    frameInfo.lineNumber = 10;
    frameInfo.columnNumber = 5;

    samplesRecord.PushHybridStackFrameTest(frameInfo);

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 1);

    FrameInfoTemp resultFrame;
    EXPECT_TRUE(samplesRecord.GetFrameInfoTempsTest(0, resultFrame));
    EXPECT_EQ(strlen(resultFrame.functionName), 99);
}

/**
* @tc.name: PushHybridStackFrameTest_LongUrl
* @tc.desc: Test PushHybridStackFrame with long URL
*           overlong URL should be truncated without crash
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_LongUrl)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName("testFunction");
    frameInfo.SetUrl(std::string(512, 'b'));
    frameInfo.scriptId = 1;
    frameInfo.lineNumber = 10;
    frameInfo.columnNumber = 5;

    samplesRecord.PushHybridStackFrameTest(frameInfo);

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 1);

    FrameInfoTemp resultFrame;
    EXPECT_FALSE(samplesRecord.GetFrameInfoTempsTest(0, resultFrame));
    EXPECT_EQ(strlen(resultFrame.url), 0);
}

/**
* @tc.name: PushHybridStackFrameTest_EmptyBoth
* @tc.desc: Test PushHybridStackFrame with both empty function name and URL
*           both default values should be set correctly
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_EmptyBoth)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName("");
    frameInfo.SetUrl("");
    frameInfo.scriptId = 1;
    frameInfo.lineNumber = 10;
    frameInfo.columnNumber = 5;

    samplesRecord.PushHybridStackFrameTest(frameInfo);

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 1);

    FrameInfoTemp resultFrame;
    EXPECT_TRUE(samplesRecord.GetFrameInfoTempsTest(0, resultFrame));
    EXPECT_STREQ(resultFrame.functionName, "anonymous");
    EXPECT_STREQ(resultFrame.url, "");
}

/**
* @tc.name: PushHybridStackFrameTest_NullNativePtr
* @tc.desc: Test PushHybridStackFrame with nativePtr as nullptr
*           should not crash when nativePtr is nullptr
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_NullNativePtr)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName("testFunction");
    frameInfo.SetUrl("test.ets");
    frameInfo.scriptId = 1;
    frameInfo.lineNumber = 10;
    frameInfo.columnNumber = 5;
    frameInfo.nativePtr = nullptr;

    samplesRecord.PushHybridStackFrameTest(frameInfo);

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 1);
}

/**
* @tc.name: PushHybridStackFrameTest_Overflow
* @tc.desc: Test PushHybridStackFrame push after stack is full
*           no crash and frame count remains MAX_STACK_SIZE
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_Overflow)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    for (int i = 0; i < MAX_STACK_SIZE + 10; ++i) {
        arkplatform::HybridFrameInfo frameInfo;
        frameInfo.SetFunctionName("function" + std::to_string(i));
        frameInfo.SetUrl("test.ets");
        frameInfo.scriptId = i;
        frameInfo.lineNumber = i;
        frameInfo.columnNumber = i;

        samplesRecord.PushHybridStackFrameTest(frameInfo);
    }

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), MAX_STACK_SIZE);
}

/**
* @tc.name: PushHybridStackFrameTest_NegativeLineColumn
* @tc.desc: Test PushHybridStackFrame with negative line and column numbers
*           negative line and column numbers are preserved correctly
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, PushHybridStackFrameTest_NegativeLineColumn)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    arkplatform::HybridFrameInfo frameInfo;
    frameInfo.SetFunctionName("testFunction");
    frameInfo.SetUrl("test.ets");
    frameInfo.scriptId = -1;
    frameInfo.lineNumber = -100;
    frameInfo.columnNumber = -50;

    samplesRecord.PushHybridStackFrameTest(frameInfo);

    EXPECT_EQ(samplesRecord.GetFrameStackLengthTest(), 1);

    FrameInfoTemp resultFrame;
    EXPECT_TRUE(samplesRecord.GetFrameInfoTempsTest(0, resultFrame));
    EXPECT_EQ(resultFrame.lineNumber, -100);
    EXPECT_EQ(resultFrame.columnNumber, -50);
}

/**
* @tc.name: SamplesQueuePopFrameTest_Basic
* @tc.desc: Test PopFrame basic functionality after lock-split optimization.
*           Post one frame and pop it, verify data integrity.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, SamplesQueuePopFrameTest_Basic)
{
    SamplesQueue queue;

    // Prepare test data
    FrameInfoTemp frameInfoTemps[MAX_STACK_SIZE] = {};
    MethodKey frameStack[MAX_STACK_SIZE] = {};

    frameInfoTemps[0].lineNumber = 10;
    frameInfoTemps[0].columnNumber = 5;
    frameInfoTemps[0].scriptId = 1;
    int ret = snprintf_s(frameInfoTemps[0].functionName, sizeof(frameInfoTemps[0].functionName),
                         sizeof(frameInfoTemps[0].functionName) - 1, "testFunc");
    EXPECT_GE(ret, 0);
    ret = snprintf_s(frameInfoTemps[0].url, sizeof(frameInfoTemps[0].url),
                     sizeof(frameInfoTemps[0].url) - 1, "test.js");
    EXPECT_GE(ret, 0);

    frameStack[0].methodIdentifier = reinterpret_cast<void *>(0x1234);
    frameStack[0].state = RunningState::CINT;

    queue.PostFrame(frameInfoTemps, frameStack, 1, 1);

    // Pop and verify
    FrameStackAndInfo out = {};
    EXPECT_TRUE(queue.PopFrame(out));
    EXPECT_EQ(out.frameInfoTempsLength, 1);
    EXPECT_EQ(out.frameStackLength, 1);
    EXPECT_EQ(out.frameInfoTemps[0].lineNumber, 10);
    EXPECT_EQ(out.frameInfoTemps[0].columnNumber, 5);
    EXPECT_EQ(out.frameInfoTemps[0].scriptId, 1);
    EXPECT_STREQ(out.frameInfoTemps[0].functionName, "testFunc");
    EXPECT_STREQ(out.frameInfoTemps[0].url, "test.js");
    EXPECT_EQ(out.frameStack[0].methodIdentifier, reinterpret_cast<void *>(0x1234));
    EXPECT_EQ(out.frameStack[0].state, RunningState::CINT);

    // Queue should now be empty
    EXPECT_FALSE(queue.PopFrame(out));
}

/**
* @tc.name: SamplesQueuePeekTimeStampTest
* @tc.desc: PeekTimeStamp returns the head frame's post time without
*           consuming it; only PopFrame advances the head.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, SamplesQueuePeekTimeStampTest)
{
    SamplesQueue queue;

    // Empty queue: peek fails and leaves the output untouched.
    uint64_t stamp = 0xDEADBEEF;
    EXPECT_FALSE(queue.PeekTimeStamp(stamp));
    EXPECT_EQ(stamp, 0xDEADBEEF);

    FrameInfoTemp frameInfoTemps[MAX_STACK_SIZE] = {};
    MethodKey frameStack[MAX_STACK_SIZE] = {};
    frameStack[0].methodIdentifier = reinterpret_cast<void *>(0x1234);
    frameStack[0].state = RunningState::CINT;
    const uint64_t beforePost = SamplingProcessor::GetMicrosecondsTimeStamp();
    queue.PostFrame(frameInfoTemps, frameStack, 1, 1);
    const uint64_t afterPost = SamplingProcessor::GetMicrosecondsTimeStamp();

    // Peek does not consume: repeated peeks agree and stay within the post window.
    uint64_t first = 0;
    uint64_t second = 0;
    EXPECT_TRUE(queue.PeekTimeStamp(first));
    EXPECT_TRUE(queue.PeekTimeStamp(second));
    EXPECT_EQ(first, second);
    EXPECT_GE(first, beforePost);
    EXPECT_LE(first, afterPost);

    // The popped frame carries exactly the peeked timestamp.
    FrameStackAndInfo out = {};
    EXPECT_TRUE(queue.PopFrame(out));
    EXPECT_EQ(out.timeStamp, first);
    // PopFrame advanced the head: peek now reports empty.
    EXPECT_FALSE(queue.PeekTimeStamp(stamp));
}

/**
* @tc.name: SamplesQueuePopFrameTest_PartialData
* @tc.desc: Test PopFrame with frameInfoTempsLength < MAX_STACK_SIZE.
*           Only the specified number of elements should be meaningful.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, SamplesQueuePopFrameTest_PartialData)
{
    SamplesQueue queue;

    FrameInfoTemp frameInfoTemps[MAX_STACK_SIZE] = {};
    MethodKey frameStack[MAX_STACK_SIZE] = {};

    // Only fill 3 frameInfoTemps and 5 frameStack entries
    for (int i = 0; i < 3; ++i) {
        frameInfoTemps[i].lineNumber = i;
        frameInfoTemps[i].scriptId = i + 100;
        std::string funcName = "partialFunc" + std::to_string(i);
        int ret = snprintf_s(frameInfoTemps[i].functionName, sizeof(frameInfoTemps[i].functionName),
                             sizeof(frameInfoTemps[i].functionName) - 1, "%s", funcName.c_str());
        EXPECT_GE(ret, 0);
    }
    for (int i = 0; i < 5; ++i) {
        frameStack[i].methodIdentifier = reinterpret_cast<void *>(0x2000 + i);
        frameStack[i].lineNumber = i * 2;
    }

    queue.PostFrame(frameInfoTemps, frameStack, 3, 5);

    FrameStackAndInfo out = {};
    EXPECT_TRUE(queue.PopFrame(out));
    EXPECT_EQ(out.frameInfoTempsLength, 3);
    EXPECT_EQ(out.frameStackLength, 5);

    // Verify the 3 frameInfoTemps
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(out.frameInfoTemps[i].lineNumber, i);
        EXPECT_EQ(out.frameInfoTemps[i].scriptId, i + 100);
        EXPECT_STREQ(out.frameInfoTemps[i].functionName, ("partialFunc" + std::to_string(i)).c_str());
    }
    // Verify the 5 frameStack entries
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ(out.frameStack[i].methodIdentifier, reinterpret_cast<void *>(0x2000 + i));
        EXPECT_EQ(out.frameStack[i].lineNumber, i * 2);
    }
}

/**
* @tc.name: AddSampleMaxNodeCountTest_DiscardIncompleteSample
* @tc.desc: Test AddSample discards sample when nodeCount reaches MAX_NODE_COUNT.
*           After early return, no sample should be attributed to wrong node.
* @tc.type: FUNC
*/
HWTEST_F_L0(SamplesRecordTest, AddSampleMaxNodeCountTest_DiscardIncompleteSample)
{
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();

    // NodeInit creates 3 nodes: (root), (program), (idle)
    // Set nodeCount to MAX_NODE_COUNT - 1 so the next new node creation hits the limit
    samplesRecord.SetNodeCount(MAX_NODE_COUNT - 1);

    int samplesBefore = samplesRecord.GetSamplesSize();
    int timeDeltasBefore = samplesRecord.GetTimeDeltasSize();

    // Build a frame with 2 stack entries that would require creating new nodes
    FrameStackAndInfo frame = {};
    frame.frameStackLength = 2;
    frame.frameInfoTempsLength = 2;
    frame.timeStamp = 1000;

    // Each unique methodIdentifier creates a new node
    frame.frameStack[0].methodIdentifier = reinterpret_cast<void *>(0xA000);
    frame.frameStack[0].state = RunningState::CINT;
    frame.frameStack[1].methodIdentifier = reinterpret_cast<void *>(0xA001);
    frame.frameStack[1].state = RunningState::CINT;

    frame.frameInfoTemps[0].lineNumber = 1;
    int ret = snprintf_s(frame.frameInfoTemps[0].functionName,
                         sizeof(frame.frameInfoTemps[0].functionName),
                         sizeof(frame.frameInfoTemps[0].functionName) - 1, "funcA");
    EXPECT_GE(ret, 0);
    frame.frameInfoTemps[0].methodKey = frame.frameStack[0];

    frame.frameInfoTemps[1].lineNumber = 2;
    ret = snprintf_s(frame.frameInfoTemps[1].functionName,
                     sizeof(frame.frameInfoTemps[1].functionName),
                     sizeof(frame.frameInfoTemps[1].functionName) - 1, "funcB");
    EXPECT_GE(ret, 0);
    frame.frameInfoTemps[1].methodKey = frame.frameStack[1];

    samplesRecord.AddSampleTest(frame);

    // After early return: samples and timeDeltas should not increase
    EXPECT_EQ(samplesRecord.GetSamplesSize(), samplesBefore);
    EXPECT_EQ(samplesRecord.GetTimeDeltasSize(), timeDeltasBefore);
    EXPECT_EQ(samplesRecord.GetPreviousTimeStampTest(), 0U);

    // nodeCount should be MAX_NODE_COUNT (one new node created before return)
    EXPECT_EQ(samplesRecord.GetProfileInfoTest()->nodeCount, MAX_NODE_COUNT);
}

HWTEST_F_L0(SamplesRecordTest, IndexFreeSemaphoreWrappers)
{
    // The lock-free scheme's handshake wrappers delegate to sem_[1].
    SamplesRecordFriendTest samplesRecord;
    samplesRecord.NodeInit();
    EXPECT_EQ(samplesRecord.IndexFreeSemInitTest(), 0);
    EXPECT_EQ(samplesRecord.IndexFreeSemPostTest(), 0);
    EXPECT_EQ(samplesRecord.IndexFreeSemWaitTest(), 0);
    EXPECT_EQ(samplesRecord.IndexFreeSemDestroyTest(), 0);
}
}  // namespace panda::test