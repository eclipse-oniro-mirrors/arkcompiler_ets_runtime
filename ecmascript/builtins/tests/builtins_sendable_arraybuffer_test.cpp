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

#include <vector>

#include "builtin_test_util.h"
#include "ecmascript/builtins/builtins_sendable_arraybuffer.h"

#include "ecmascript/ecma_runtime_call_info.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_dataview.h"
#include "ecmascript/js_object-inl.h"

#include "ecmascript/shared_objects/js_sendable_arraybuffer.h"

using namespace panda::ecmascript;
using namespace panda::ecmascript::builtins;

namespace panda::test {
class BuiltinsSendableArrayBufferTest : public BaseTestWithScope<false> {
};


void SendableArrayBufferSliceTest(JSThread *thread, JSTaggedValue start, JSTaggedValue end, JSTaggedValue res)
{
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 10);
    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 8);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(arrBuf.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, start);
    ecmaRuntimeCallInfo->SetCallArg(1, end);

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result1 = BuiltinsSendableArrayBuffer::Slice(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);
    JSHandle<JSSendableArrayBuffer> arrBuf1(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(result1.GetRawData())));
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(arrBuf1.GetTaggedValue());
    prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result2 = BuiltinsSendableArrayBuffer::GetByteLength(ecmaRuntimeCallInfo1);

    ASSERT_EQ(result2.GetRawData(), res.GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// new SendableArrayBuffer(8)
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, Constructor1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> arrayBuffer(thread, env->GetSBuiltininArrayBufferFunction().GetTaggedValue());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, arrayBuffer.GetTaggedValue(), 6);
    ecmaRuntimeCallInfo->SetFunction(arrayBuffer.GetTaggedValue());
    ecmaRuntimeCallInfo->SetThis(globalObject.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, JSTaggedValue(static_cast<int32_t>(8)));

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::ArrayBufferConstructor(ecmaRuntimeCallInfo);
    ASSERT_TRUE(result.IsECMAObject());
    TestHelper::TearDownFrame(thread, prev);
}

// Constructor: Throw TypeError
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, Constructor2)
{
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::ArrayBufferConstructor(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue::Exception().GetRawData());
}

// (new SendableArrayBuffer(5)).byteLength
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, byteLength1)
{
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 5);
    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(arrBuf.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::GetByteLength(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(5).GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// Species
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, species1)
{
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 5);
    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(arrBuf.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::Species(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), arrBuf.GetTaggedValue().GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// (new SendableArrayBuffer(10)).slice(1, 5).bytelength
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, slice1)
{
    SendableArrayBufferSliceTest(
        thread, JSTaggedValue(static_cast<int32_t>(1)), JSTaggedValue(static_cast<int32_t>(5)), JSTaggedValue(4));
}

// (new SendableArrayBuffer(10)).slice(-1, undefine).bytelength
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, slice2)
{
    SendableArrayBufferSliceTest(
        thread, JSTaggedValue(static_cast<int32_t>(-1)), JSTaggedValue::Undefined(), JSTaggedValue(1));
}

// (new SendableArrayBuffer(10)).slice(1, -2).bytelength
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, slice3)
{
    SendableArrayBufferSliceTest(
        thread, JSTaggedValue(static_cast<int32_t>(1)), JSTaggedValue(static_cast<int32_t>(-2)), JSTaggedValue(7));
}

// slice :this is not obj
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, slice4)
{
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(JSTaggedValue::Undefined());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::Slice(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue::Exception().GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// slice :this is not sendable array
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, slice5)
{
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsArrayBuffer(thread, 10);
    JSHandle<JSArrayBuffer> arrBuf(
        thread, JSArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));

    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(arrBuf.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::Slice(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue::Exception().GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// slice :this is detach sendable array
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, slice6)
{
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 10);
    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));
    arrBuf->SetArrayBufferData(thread, JSTaggedValue::Null());

    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(arrBuf.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::Slice(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue::Exception().GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// IsView(new SharedTypedArray())
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, IsView1)
{
    ASSERT_NE(thread, nullptr);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    [[maybe_unused]] JSHandle<TaggedArray> array(factory->NewSTaggedArray(3));
    array->Set(thread, 0, JSTaggedValue(2));
    array->Set(thread, 1, JSTaggedValue(3));
    array->Set(thread, 2, JSTaggedValue(4));

    [[maybe_unused]] JSHandle<JSTaggedValue> obj =
        JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateSharedTypedArray(thread, array));
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(obj.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, obj.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::IsView(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(true).GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// IsView: Arg is not EcmaObj
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, IsView2)
{
    ASSERT_NE(thread, nullptr);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    [[maybe_unused]] JSHandle<TaggedArray> array(factory->NewSTaggedArray(3));
    array->Set(thread, 0, JSTaggedValue(2));
    array->Set(thread, 1, JSTaggedValue(3));
    array->Set(thread, 2, JSTaggedValue(4));

    [[maybe_unused]] JSHandle<JSTaggedValue> obj =
        JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateSharedTypedArray(thread, array));
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(obj.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, JSTaggedValue::Undefined());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::IsView(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(false).GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// IsView: arg is not dataView or SharedTypedArray
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, IsView3)
{
    ASSERT_NE(thread, nullptr);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    [[maybe_unused]] JSHandle<TaggedArray> array(factory->NewSTaggedArray(3));
    array->Set(thread, 0, JSTaggedValue(2));
    array->Set(thread, 1, JSTaggedValue(3));
    array->Set(thread, 2, JSTaggedValue(4));

    [[maybe_unused]] JSHandle<JSTaggedValue> obj =
        JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateSharedTypedArray(thread, array));
    [[maybe_unused]] JSHandle<JSTaggedValue> obj1 =
        JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 3));
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(obj.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, obj1.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::IsView(ecmaRuntimeCallInfo);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(false).GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

// IsDetachBuffer: is byteArray
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, IsDetachBuffer1)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ByteArray> byteArray = factory->NewByteArray(5, 8);
    bool result = BuiltinsSendableArrayBuffer::IsDetachedBuffer(thread, byteArray.GetTaggedValue());
    ASSERT_EQ(JSTaggedValue(result).GetRawData(), JSTaggedValue(false).GetRawData());
}

// IsDetachBuffer: dataSlot is null
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, IsDetachBuffer2)
{
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 5);
    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));
    arrBuf->SetArrayBufferData(thread, JSTaggedValue::Null());
    bool result = BuiltinsSendableArrayBuffer::IsDetachedBuffer(thread, tagged);
    ASSERT_EQ(JSTaggedValue(result).GetRawData(), JSTaggedValue(true).GetRawData());
}

// IsDetachBuffer: dataSlot is not null
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, IsDetachBuffer3)
{
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 5);
    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));
    arrBuf->SetArrayBufferData(thread, JSTaggedValue(1));
    bool result = BuiltinsSendableArrayBuffer::IsDetachedBuffer(thread, tagged);
    ASSERT_EQ(JSTaggedValue(result).GetRawData(), JSTaggedValue(false).GetRawData());
}

// AllocateSendableArrayBuffer: bytelength is greater than INT_MAX
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, AllocateSendableArrayBuffer1)
{
    uint64_t byteLength = static_cast<uint64_t>(INT_MAX) + 1;

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> arrayBuffer(thread, env->GetSBuiltininArrayBufferFunction().GetTaggedValue());
    JSTaggedValue result = BuiltinsSendableArrayBuffer::AllocateSendableArrayBuffer(
        thread, JSHandle<JSTaggedValue>(arrayBuffer), byteLength);
    ASSERT_EQ(JSTaggedValue(result).GetRawData(), JSTaggedValue::Exception().GetRawData());
}

// AllocateSendableArrayBuffer
HWTEST_F_L0(BuiltinsSendableArrayBufferTest, AllocateSendableArrayBuffer2)
{
    uint32_t byteLength = 8;
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> arrayBuffer(thread, env->GetSBuiltininArrayBufferFunction().GetTaggedValue());
    JSTaggedValue result = BuiltinsSendableArrayBuffer::AllocateSendableArrayBuffer(
        thread, JSHandle<JSTaggedValue>(arrayBuffer), byteLength);
    ASSERT_TRUE(result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSendableArrayBufferTest, CloneArrayBuffer1)
{
    uint32_t srcByteOffset = 0;
    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 5);
    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(tagged.GetRawData())));
    arrBuf->SetArrayBufferData(thread, JSTaggedValue::Null());
    JSHandle<JSTaggedValue> constructor(thread, JSTaggedValue::Undefined());
    JSTaggedValue result = BuiltinsSendableArrayBuffer::CloneArrayBuffer(
        thread, JSHandle<JSTaggedValue>(thread, tagged), srcByteOffset, constructor);
    ASSERT_EQ(JSTaggedValue(result).GetRawData(), JSTaggedValue::Exception().GetRawData());
}

HWTEST_F_L0(BuiltinsSendableArrayBufferTest, CloneArrayBuffer2)
{
    uint32_t srcByteOffset = 0;

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> arrayBuffer(thread, env->GetSBuiltininArrayBufferFunction().GetTaggedValue());

    JSHandle<ByteArray> byteArray = factory->NewByteArray(5, 8);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::CloneArrayBuffer(
        thread, JSHandle<JSTaggedValue>(byteArray), srcByteOffset, JSHandle<JSTaggedValue>(arrayBuffer));

    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(result.GetRawData())));
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(arrBuf.GetTaggedValue());
    auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result1 = BuiltinsSendableArrayBuffer::GetByteLength(ecmaRuntimeCallInfo1);

    ASSERT_EQ(result1.GetRawData(), JSTaggedValue(40).GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

HWTEST_F_L0(BuiltinsSendableArrayBufferTest, CloneArrayBuffer3)
{
    uint32_t srcByteOffset = 0;

    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSTaggedValue tagged = BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 6);
    JSHandle<JSFunction> arrayBuffer(thread, env->GetSBuiltininArrayBufferFunction().GetTaggedValue());
    JSTaggedValue result = BuiltinsSendableArrayBuffer::CloneArrayBuffer(
        thread, JSHandle<JSTaggedValue>(thread, tagged), srcByteOffset, JSHandle<JSTaggedValue>(arrayBuffer));

    JSHandle<JSSendableArrayBuffer> arrBuf(
        thread, JSSendableArrayBuffer::Cast(reinterpret_cast<TaggedObject *>(result.GetRawData())));
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(arrBuf.GetTaggedValue());
    auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result1 = BuiltinsSendableArrayBuffer::GetByteLength(ecmaRuntimeCallInfo1);

    ASSERT_EQ(result1.GetRawData(), JSTaggedValue(6).GetRawData());
    TestHelper::TearDownFrame(thread, prev);
}

namespace {
using SendableArrayBufferBuiltin = JSTaggedValue (*)(EcmaRuntimeCallInfo *);

JSTaggedValue CallSendableArrayBufferFunction(JSThread *thread, SendableArrayBufferBuiltin fn,
                                              JSTaggedValue thisValue, const std::vector<JSTaggedValue> &args)
{
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(),
        static_cast<uint32_t>((args.size() + 2) * 2));
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(thisValue);
    for (size_t i = 0; i < args.size(); i++) {
        info->SetCallArg(static_cast<uint32_t>(i), args[i]);
    }
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = fn(info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

void ExpectSendableException(JSThread *thread, JSTaggedValue result)
{
    EXPECT_TRUE(result.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

uint32_t GetSendableByteLength(JSThread *thread, JSTaggedValue value)
{
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(value);
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = BuiltinsSendableArrayBuffer::GetByteLength(info);
    TestHelper::TearDownFrame(thread, prev);
    EXPECT_FALSE(thread->HasPendingException());
    return static_cast<uint32_t>(result.GetNumber());
}

JSTaggedValue CreateSendableBuffer(JSThread *thread, uint32_t length)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    return factory->NewJSSendableArrayBuffer(length).GetTaggedValue();
}
}  // namespace

HWTEST_F_L0(BuiltinsSendableArrayBufferTest, SliceClampsAndEmptyRanges)
{
    SendableArrayBufferSliceTest(thread, JSTaggedValue(100), JSTaggedValue(200), JSTaggedValue(0));
    SendableArrayBufferSliceTest(thread, JSTaggedValue(-100), JSTaggedValue(-50), JSTaggedValue(0));
    SendableArrayBufferSliceTest(thread, JSTaggedValue(5), JSTaggedValue(5), JSTaggedValue(0));
    SendableArrayBufferSliceTest(thread, JSTaggedValue(0), JSTaggedValue(-1), JSTaggedValue(9));
    SendableArrayBufferSliceTest(thread, JSTaggedValue(-20), JSTaggedValue(3), JSTaggedValue(3));
    SendableArrayBufferSliceTest(thread, JSTaggedValue(3), JSTaggedValue(100), JSTaggedValue(7));
    SendableArrayBufferSliceTest(thread, JSTaggedValue::Undefined(), JSTaggedValue::Undefined(),
        JSTaggedValue(10));
}

HWTEST_F_L0(BuiltinsSendableArrayBufferTest, SliceConversionAndThisErrors)
{
    JSHandle<JSTaggedValue> tagged(thread, BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 10));
    JSTaggedValue symbol = JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol());
    ExpectSendableException(thread, CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::Slice,
        tagged.GetTaggedValue(), {symbol, JSTaggedValue::Undefined()}));
    ExpectSendableException(thread, CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::Slice,
        tagged.GetTaggedValue(), {JSTaggedValue(0), symbol}));

    ExpectSendableException(thread, CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::GetByteLength,
        JSTaggedValue::Undefined(), {}));
    JSHandle<JSTaggedValue> normalBuffer(thread, BuiltTestUtil::CreateBuiltinsArrayBuffer(thread, 4));
    ExpectSendableException(thread, CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::GetByteLength,
        normalBuffer.GetTaggedValue(), {}));
    JSHandle<JSTaggedValue> detachedTagged(thread, BuiltTestUtil::CreateBuiltinsSendableArrayBuffer(thread, 4));
    JSHandle<JSSendableArrayBuffer> detached(thread,
        JSSendableArrayBuffer::Cast(detachedTagged->GetTaggedObject()));
    detached->SetArrayBufferData(thread, JSTaggedValue::Null());
    ExpectSendableException(thread, CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::GetByteLength,
        detachedTagged.GetTaggedValue(), {}));
}

HWTEST_F_L0(BuiltinsSendableArrayBufferTest, ConstructorIndexAndIsViewBranches)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> arrayBuffer(thread, env->GetSBuiltininArrayBufferFunction().GetTaggedValue());
    JSTaggedValue result = CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::ArrayBufferConstructor,
        JSTaggedValue::Undefined(), {JSTaggedValue(8)});
    ExpectSendableException(thread, result);

    auto callConstructor = [this, &arrayBuffer](JSTaggedValue arg) {
        auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, arrayBuffer.GetTaggedValue(), 6);
        info->SetFunction(arrayBuffer.GetTaggedValue());
        info->SetThis(JSTaggedValue::Undefined());
        info->SetCallArg(0, arg);
        auto *prev = TestHelper::SetupFrame(thread, info);
        JSTaggedValue value = BuiltinsSendableArrayBuffer::ArrayBufferConstructor(info);
        TestHelper::TearDownFrame(thread, prev);
        return value;
    };
    ExpectSendableException(thread, callConstructor(
        JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())));
    ExpectSendableException(thread, callConstructor(JSTaggedValue(static_cast<int32_t>(-1))));
    ExpectSendableException(thread, callConstructor(
        JSTaggedValue(static_cast<double>(INT_MAX) + 1.0)));
    JSTaggedValue zeroLength = callConstructor(JSTaggedValue::Undefined());
    EXPECT_TRUE(zeroLength.IsSendableArrayBuffer());
    EXPECT_EQ(GetSendableByteLength(thread, zeroLength), 0U);

    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSTaggedValue abTag = BuiltTestUtil::CreateBuiltinsArrayBuffer(thread, 8);
    JSHandle<JSArrayBuffer> ab(thread, JSArrayBuffer::Cast(abTag.GetTaggedObject()));
    JSHandle<JSDataView> view = factory->NewJSDataView(ab, 0, 8);
    EXPECT_EQ(CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::IsView,
        JSTaggedValue::Undefined(), {view.GetTaggedValue()}), JSTaggedValue::True());
    JSHandle<JSFunction> objectFunc(env->GetObjectFunction());
    JSHandle<JSObject> plainObject = factory->NewJSObjectByConstructor(
        objectFunc, JSHandle<JSTaggedValue>::Cast(objectFunc));
    EXPECT_EQ(CallSendableArrayBufferFunction(thread, BuiltinsSendableArrayBuffer::IsView,
        JSTaggedValue::Undefined(), {plainObject.GetTaggedValue()}), JSTaggedValue::False());
}

HWTEST_F_L0(BuiltinsSendableArrayBufferTest, CloneAndDataPointBranches)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> constructor(env->GetSBuiltininArrayBufferFunction());
    JSHandle<JSTaggedValue> undefined(thread, JSTaggedValue::Undefined());

    JSHandle<ByteArray> byteArray = factory->NewByteArray(5, 8);
    JSHandle<JSTaggedValue> fromByteArray(thread, BuiltinsSendableArrayBuffer::CloneArrayBuffer(
        thread, JSHandle<JSTaggedValue>(byteArray), 2, constructor));
    EXPECT_EQ(GetSendableByteLength(thread, fromByteArray.GetTaggedValue()), 24U);
    EXPECT_NE(BuiltinsSendableArrayBuffer::GetDataPointFromBuffer(thread, byteArray.GetTaggedValue(), 1), nullptr);

    JSHandle<JSTaggedValue> emptyBuffer(thread, CreateSendableBuffer(thread, 0));
    JSHandle<JSTaggedValue> emptyClone(thread, BuiltinsSendableArrayBuffer::CloneArrayBuffer(
        thread, emptyBuffer, 0, constructor));
    EXPECT_EQ(GetSendableByteLength(thread, emptyClone.GetTaggedValue()), 0U);
    EXPECT_EQ(BuiltinsSendableArrayBuffer::GetDataPointFromBuffer(thread, emptyBuffer.GetTaggedValue(), 0), nullptr);

    JSHandle<JSTaggedValue> fourBuffer(thread, CreateSendableBuffer(thread, 4));
    JSHandle<JSTaggedValue> zeroClone(thread, BuiltinsSendableArrayBuffer::CloneArrayBuffer(
        thread, fourBuffer, 4, constructor));
    EXPECT_EQ(GetSendableByteLength(thread, zeroClone.GetTaggedValue()), 0U);

    JSHandle<JSTaggedValue> defaultClone(thread, BuiltinsSendableArrayBuffer::CloneArrayBuffer(
        thread, fourBuffer, 0, undefined));
    EXPECT_EQ(GetSendableByteLength(thread, defaultClone.GetTaggedValue()), 4U);
    EXPECT_FALSE(thread->HasPendingException());
}
}  // namespace panda::test
