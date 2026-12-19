/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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

#include <array>
#include <string>
#include <vector>


#include "ecmascript/base/number_helper.h"
#include "ecmascript/js_hclass.h"
#include "ecmascript/ecma_runtime_call_info.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_bigint.h"
#include "ecmascript/js_tagged_value_wrapper-inl.h"
#include "ecmascript/js_thread.h"
#include "ecmascript/module/js_module_namespace.h"
#include "ecmascript/module/js_module_source_text.h"
#include "ecmascript/object_factory.h"
#include "ecmascript/js_array.h"
#include "ecmascript/shared_objects/js_shared_array.h"
#include "ecmascript/tests/test_helper.h"
#include "ecmascript/builtins/builtins_ark_tools.h"
#include "ecmascript/base/builtins_base.h"
#include "ecmascript/ecma_string.h"
#include "ecmascript/js_arraybuffer.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_handle.h"
#include "ecmascript/js_object-inl.h"
#include "ecmascript/js_tagged_value-inl.h"
#include "ecmascript/builtins/builtins_async_from_sync_iterator.h"
#include "ecmascript/base/builtins_base.h"
#include "ecmascript/js_async_from_sync_iterator.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_handle.h"
#include "ecmascript/js_iterator.h"
#include "ecmascript/js_object-inl.h"
#include "ecmascript/js_promise.h"
#include "ecmascript/builtins/builtins_cjs_module.h"
#include "ecmascript/js_tagged_value.h"
#include "ecmascript/builtins/builtins_gc.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_handle.h"
#include "ecmascript/js_object-inl.h"
#include "ecmascript/js_tagged_value-inl.h"
#include "ecmascript/mem/heap.h"
#include "ecmascript/runtime.h"
#include "ecmascript/builtins/builtins_lazy_callback.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_handle.h"
#include "ecmascript/js_object-inl.h"
#include "ecmascript/tagged_dictionary.h"
#define private public // NOLINT
#include "ecmascript/builtins/builtins_global.h"
#undef private

using namespace panda::ecmascript;
using namespace panda::ecmascript::builtins;
using BuiltinsBase = panda::ecmascript::base::BuiltinsBase;

namespace panda::test {
class BuiltinsGlobalTest : public BaseTestWithScope<false> {
public:
    static JSHandle<JSObject> NewJSObject(JSThread *thread, ObjectFactory *factory, JSHandle<GlobalEnv> globalEnv)
    {
    JSFunction *jsFunc = globalEnv->GetObjectFunction().GetObject<JSFunction>();
    JSHandle<JSTaggedValue> jsFunc1(thread, jsFunc);
    JSHandle<JSObject> jsObj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(jsFunc1), jsFunc1);
    return jsObj;
    }
};

HWTEST_F_L0(BuiltinsGlobalTest, DecodeURIComponent)
{
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetCallArg(0, JSTaggedValue(123));

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsGlobal::DecodeURIComponent(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);
    EXPECT_TRUE(result.IsString());
    JSHandle<EcmaString> ecmaStrHandle(thread, result);
    EXPECT_STREQ("123", EcmaStringAccessor(ecmaStrHandle).ToCString(thread).c_str());
}

HWTEST_F_L0(BuiltinsGlobalTest, EncodeURIComponent)
{
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetCallArg(0, JSTaggedValue(123));

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsGlobal::EncodeURIComponent(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);
    EXPECT_TRUE(result.IsString());
    JSHandle<EcmaString> ecmaStrHandle(thread, result);
    EXPECT_STREQ("123", EcmaStringAccessor(ecmaStrHandle).ToCString(thread).c_str());
}

HWTEST_F_L0(BuiltinsGlobalTest, PrintEntrypointAndPrintString)
{
    // msg == nullptr
    JSTaggedValue result = BuiltinsGlobal::PrintEntrypoint(nullptr);
    EXPECT_EQ(result, JSTaggedValue::Undefined());
}

HWTEST_F_L0(BuiltinsGlobalTest, CallJsProxy)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    auto ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> env = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> emptyObj(thread, NewJSObject(thread, factory, env).GetTaggedValue());
    JSHandle<JSProxy> proxy = factory->NewJSProxy(emptyObj, emptyObj);
    proxy->SetCallable(false);
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo->SetFunction(proxy.GetTaggedValue());
    ecmaRuntimeCallInfo->SetThis(JSTaggedValue::Undefined());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsGlobal::CallJsProxy(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);
    EXPECT_TRUE(thread->HasPendingException());
    EXPECT_EQ(result, JSTaggedValue::Undefined());
    thread->ClearException();
}

HWTEST_F_L0(BuiltinsGlobalTest, Escape)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<EcmaString> str1 = factory->NewFromASCII("?!=()#%&");
    auto ecmaRuntimeCallInfo1 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6); // NOLINT, 6 means 3 paras
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetCallArg(0, str1.GetTaggedValue());

    [[maybe_unused]] auto prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result1 = BuiltinsGlobal::Escape(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_TRUE(result1.IsString());
    JSHandle<EcmaString> ecmaStrHandle1(thread, result1);
    EXPECT_STREQ("%3F%21%3D%28%29%23%25%26", EcmaStringAccessor(ecmaStrHandle1).ToCString(thread).c_str()); // NOLINT

    JSHandle<EcmaString> str2 = factory->NewFromASCII("%u%u0%u9%ua%uF%u00%u09%u0f%u0F%u000%u00a%u00F");
    auto ecmaRuntimeCallInfo2 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6); // NOLINT
    ecmaRuntimeCallInfo2->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo2->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo2->SetCallArg(0, str2.GetTaggedValue()); // NOLINT

    [[maybe_unused]] auto prev2 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo2);
    JSTaggedValue result2 = BuiltinsGlobal::Escape(ecmaRuntimeCallInfo2);
    TestHelper::TearDownFrame(thread, prev2);
    EXPECT_TRUE(result2.IsString());
    JSHandle<EcmaString> ecmaStrHandle2(thread, result2);
    EXPECT_STREQ("%25u%25u0%25u9%25ua%25uF%25u00%25u09%25u0f%25u0F%25u000%25u00a%25u00F", // NOLINT special value
        EcmaStringAccessor(ecmaStrHandle2).ToCString(thread).c_str());

    JSHandle<EcmaString> str3 = factory->NewFromASCII("Hello World!");
    std::vector<JSTaggedValue> args{str3.GetTaggedValue()};
    auto ecmaRuntimeCallInfo3 = TestHelper::CreateEcmaRuntimeCallInfo(thread, args, 6);

    [[maybe_unused]] auto prev3 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo3);
    JSTaggedValue result3 = BuiltinsGlobal::Escape(ecmaRuntimeCallInfo3);
    TestHelper::TearDownFrame(thread, prev3);
    EXPECT_TRUE(result3.IsString());
    JSHandle<EcmaString> ecmaStrHandle3(thread, result3);
    EXPECT_STREQ("Hello%20World%21", EcmaStringAccessor(ecmaStrHandle3).ToCString(thread).c_str());
}

HWTEST_F_L0(BuiltinsGlobalTest, Unescape)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<EcmaString> str1 = factory->NewFromASCII("");
    auto ecmaRuntimeCallInfo1 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6); // NOLINT
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetCallArg(0, str1.GetTaggedValue());

    [[maybe_unused]] auto prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result1 = BuiltinsGlobal::Unescape(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_TRUE(result1.IsString());
    JSHandle<EcmaString> ecmaStrHandle1(thread, result1);
    EXPECT_STREQ("", EcmaStringAccessor(ecmaStrHandle1).ToCString(thread).c_str());

    JSHandle<EcmaString> str2 = factory->NewFromASCII("%u%u0%u9%ua%uF%u00%u09%u0f%u0F%u000%u00a%u00F");
    auto ecmaRuntimeCallInfo2 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6); // NOLINT
    ecmaRuntimeCallInfo2->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo2->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo2->SetCallArg(0, str2.GetTaggedValue()); // NOLINT

    [[maybe_unused]] auto prev2 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo2);
    JSTaggedValue result2 = BuiltinsGlobal::Unescape(ecmaRuntimeCallInfo2);
    TestHelper::TearDownFrame(thread, prev2);
    EXPECT_TRUE(result2.IsString());
    JSHandle<EcmaString> ecmaStrHandle2(thread, result2);
    EXPECT_STREQ("%u%u0%u9%ua%uF%u00%u09%u0f%u0F%u000%u00a%u00F",
        EcmaStringAccessor(ecmaStrHandle2).ToCString(thread).c_str());

    JSHandle<EcmaString> str3 = factory->NewFromASCII("Hello%20World%21");
    std::vector<JSTaggedValue> args{str3.GetTaggedValue()};
    auto ecmaRuntimeCallInfo3 = TestHelper::CreateEcmaRuntimeCallInfo(thread, args, 6);

    [[maybe_unused]] auto prev3 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo3);
    JSTaggedValue result3 = BuiltinsGlobal::Escape(ecmaRuntimeCallInfo3);
    TestHelper::TearDownFrame(thread, prev3);
    EXPECT_TRUE(result3.IsString());
    JSHandle<EcmaString> ecmaStrHandle3(thread, result3);
    EXPECT_STREQ("Hello%2520World%2521", EcmaStringAccessor(ecmaStrHandle3).ToCString(thread).c_str());
}

HWTEST_F_L0(BuiltinsGlobalTest, isSendable_0)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<EcmaString> str1 = factory->NewFromASCII("?!=()#%&");
    auto ecmaRuntimeCallInfo1 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetCallArg(0, str1.GetTaggedValue());

    [[maybe_unused]] auto prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);

    auto ecmaRuntimeCallInfo2 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo2->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo2->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo2->SetCallArg(0, JSTaggedValue(1));

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo2);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo2);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);

    auto ecmaRuntimeCallInfo3 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo3->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo3->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo3->SetCallArg(0, JSTaggedValue(1.5));

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo3);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo3);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);
}

HWTEST_F_L0(BuiltinsGlobalTest, isSendable_1)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    auto ecmaRuntimeCallInfo5 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo5->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo5->SetThis(JSTaggedValue::Undefined());
    JSFunction *jsFunc = thread->GetEcmaVM()->GetGlobalEnv()->GetObjectFunction().GetObject<JSFunction>();
    JSHandle<JSTaggedValue> jsFunc1(thread, jsFunc);
    JSHandle<JSObject> jsObj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(jsFunc1), jsFunc1);
    ecmaRuntimeCallInfo5->SetCallArg(0, jsObj.GetTaggedValue());

    [[maybe_unused]] auto prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo5);
    auto result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo5);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::False(), result);

    auto ecmaRuntimeCallInfo6 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo6->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo6->SetThis(JSTaggedValue::Undefined());
    JSHandle<JSObject>  sharedArrayFunc(thread->GetEcmaVM()->GetGlobalEnv()->GetSharedArrayFunction());
    ecmaRuntimeCallInfo6->SetCallArg(0, sharedArrayFunc.GetTaggedValue());

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo6);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo6);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);

    auto ecmaRuntimeCallInfo8 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo8->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo8->SetThis(JSTaggedValue::Undefined());
    JSArray *arr = JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(0)).GetTaggedValue().GetTaggedObject());
    EXPECT_TRUE(arr != nullptr);
    JSHandle<JSObject> arrObj(thread, arr);
    ecmaRuntimeCallInfo8->SetCallArg(0, arrObj.GetTaggedValue());

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo8);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo8);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::False(), result);
}

HWTEST_F_L0(BuiltinsGlobalTest, isSendable_2)
{
    auto ecmaRuntimeCallInfo4 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo4->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo4->SetThis(JSTaggedValue::Undefined());
    JSFunction *jsFunc = thread->GetEcmaVM()->GetGlobalEnv()->GetObjectFunction().GetObject<JSFunction>();
    JSHandle<JSTaggedValue> jsFunc1(thread, jsFunc);
    ecmaRuntimeCallInfo4->SetCallArg(0, jsFunc1.GetTaggedValue());

    [[maybe_unused]] auto prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo4);
    auto result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo4);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::False(), result);

    auto ecmaRuntimeCallInfo7 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo7->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo7->SetThis(JSTaggedValue::Undefined());
    JSHandle<JSObject>  sharedArrayFunc(thread->GetEcmaVM()->GetGlobalEnv()->GetSharedArrayFunction());
    JSSharedArray *arr = JSSharedArray::Cast(JSSharedArray::ArrayCreate(thread, JSTaggedNumber(0))->GetTaggedObject());
    EXPECT_TRUE(arr != nullptr);
    JSHandle<JSObject> sharedObj(thread, arr);
    ecmaRuntimeCallInfo7->SetCallArg(0, sharedObj.GetTaggedValue());

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo7);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo7);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);

    auto ecmaRuntimeCallInfo9 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 8);
    ecmaRuntimeCallInfo9->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo9->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo9->SetCallArg(0, sharedObj.GetTaggedValue());
    ecmaRuntimeCallInfo9->SetCallArg(1, sharedObj.GetTaggedValue());

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo9);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo9);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::False(), result);
}

HWTEST_F_L0(BuiltinsGlobalTest, isSendable_3)
{
    auto ecmaRuntimeCallInfo4 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo4->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo4->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo4->SetCallArg(0, JSTaggedValue::Undefined());

    [[maybe_unused]] auto prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo4);
    auto result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo4);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);

    auto ecmaRuntimeCallInfo5 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo5->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo5->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo5->SetCallArg(0, JSTaggedValue::True());

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo5);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo5);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);

    auto ecmaRuntimeCallInfo6 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 8);
    ecmaRuntimeCallInfo6->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo6->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo6->SetCallArg(0, JSTaggedValue::Exception());

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo6);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo6);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::False(), result);

    auto ecmaRuntimeCallInfo9 =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo9->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo9->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo9->SetCallArg(0, JSTaggedValue::Null());

    prev1 = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo9);
    result = BuiltinsGlobal::IsSendable(ecmaRuntimeCallInfo9);
    TestHelper::TearDownFrame(thread, prev1);
    EXPECT_EQ(JSTaggedValue::True(), result);
}

namespace {
using GlobalBuiltin = JSTaggedValue (*)(EcmaRuntimeCallInfo *);

JSTaggedValue CallGlobalFunction(JSThread *thread, GlobalBuiltin fn, const std::vector<JSTaggedValue> &args)
{
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(),
        static_cast<uint32_t>((args.size() + 2) * 2));
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(JSTaggedValue::Undefined());
    for (size_t i = 0; i < args.size(); i++) {
        info->SetCallArg(static_cast<uint32_t>(i), args[i]);
    }
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = fn(info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

JSTaggedValue CreateGlobalString(JSThread *thread, const std::u16string &value)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    if (value.empty()) {
        return factory->NewFromASCII("").GetTaggedValue();
    }
    const uint16_t *data = reinterpret_cast<const uint16_t *>(value.data());
    return factory->NewFromUtf16Literal(data, value.size()).GetTaggedValue();
}

void ExpectGlobalString(JSThread *thread, JSTaggedValue value, const std::u16string &expected)
{
    ASSERT_TRUE(value.IsString());
    JSHandle<EcmaString> str(thread, value);
    auto accessor = EcmaStringAccessor(str);
    ASSERT_EQ(accessor.GetLength(), expected.size());
    for (uint32_t i = 0; i < expected.size(); i++) {
        EXPECT_EQ(accessor.Get(thread, i), expected[i]);
    }
}

void ExpectGlobalException(JSThread *thread, JSTaggedValue result)
{
    EXPECT_TRUE(result.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}
}  // namespace

HWTEST_F_L0(BuiltinsGlobalTest, NotSupportEvalAndPrintEntrypointBranches)
{
    JSTaggedValue result = CallGlobalFunction(thread, BuiltinsGlobal::NotSupportEval, {JSTaggedValue(1)});
    ExpectGlobalException(thread, result);

    result = CallGlobalFunction(thread, BuiltinsGlobal::PrintEntrypoint, {});
    EXPECT_EQ(result, JSTaggedValue::Undefined());
    result = CallGlobalFunction(thread, BuiltinsGlobal::PrintEntrypoint,
        {CreateGlobalString(thread, u"hello"), JSTaggedValue(2)});
    EXPECT_EQ(result, JSTaggedValue::Undefined());
    result = CallGlobalFunction(thread, BuiltinsGlobal::PrintEntrypoint,
        {JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())});
    ExpectGlobalException(thread, result);
}

HWTEST_F_L0(BuiltinsGlobalTest, IsFiniteAndIsNaNBranches)
{
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsFinite, {JSTaggedValue(12)}), JSTaggedValue::True());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsFinite,
        {JSTaggedValue(base::POSITIVE_INFINITY)}), JSTaggedValue::False());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsFinite,
        {JSTaggedValue(base::NAN_VALUE)}), JSTaggedValue::False());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsFinite,
        {CreateGlobalString(thread, u"42")}), JSTaggedValue::True());
    JSTaggedValue symbol = JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol());
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::IsFinite, {symbol}));

    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsNaN,
        {JSTaggedValue(base::NAN_VALUE)}), JSTaggedValue::True());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsNaN, {JSTaggedValue(1)}), JSTaggedValue::False());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsNaN,
        {CreateGlobalString(thread, u"abc")}), JSTaggedValue::True());
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::IsNaN, {symbol}));
    EXPECT_FALSE(thread->HasPendingException());
}

HWTEST_F_L0(BuiltinsGlobalTest, DecodeAndEncodeURIBranches)
{
    JSTaggedValue result = CallGlobalFunction(thread, BuiltinsGlobal::DecodeURI,
        {CreateGlobalString(thread, u"A%20B%2F")});
    ExpectGlobalString(thread, result, u"A B%2F");
    result = CallGlobalFunction(thread, BuiltinsGlobal::DecodeURIComponent,
        {CreateGlobalString(thread, u"A%20B%2F")});
    ExpectGlobalString(thread, result, u"A B/");
    result = CallGlobalFunction(thread, BuiltinsGlobal::DecodeURI,
        {CreateGlobalString(thread, u"%E2%82%AC%F0%9F%98%80")});
    ExpectGlobalString(thread, result, u"\u20AC\U0001F600");
    result = CallGlobalFunction(thread, BuiltinsGlobal::DecodeURI,
        {CreateGlobalString(thread, u"")});
    ExpectGlobalString(thread, result, u"");
    std::u16string nulString(1, static_cast<char16_t>(0));
    result = CallGlobalFunction(thread, BuiltinsGlobal::DecodeURI,
        {CreateGlobalString(thread, nulString)});
    ExpectGlobalString(thread, result, nulString);

    result = CallGlobalFunction(thread, BuiltinsGlobal::EncodeURI,
        {CreateGlobalString(thread, u"a b/")});
    ExpectGlobalString(thread, result, u"a%20b/");
    result = CallGlobalFunction(thread, BuiltinsGlobal::EncodeURIComponent,
        {CreateGlobalString(thread, u"a b/")});
    ExpectGlobalString(thread, result, u"a%20b%2F");
    result = CallGlobalFunction(thread, BuiltinsGlobal::EncodeURI,
        {CreateGlobalString(thread, u"\u00E9\u20AC")});
    ExpectGlobalString(thread, result, u"%C3%A9%E2%82%AC");
    result = CallGlobalFunction(thread, BuiltinsGlobal::EncodeURI,
        {CreateGlobalString(thread, u"\U0001F600")});
    ExpectGlobalString(thread, result, u"%F0%9F%98%80");
}

HWTEST_F_L0(BuiltinsGlobalTest, DecodeAndEncodeURIInvalidBranches)
{
    std::u16string loneLow(1, static_cast<char16_t>(0xDC00));
    std::u16string loneHigh(1, static_cast<char16_t>(0xD800));
    std::u16string highThenAscii = loneHigh;
    highThenAscii.push_back(u'A');
    const std::array<std::u16string, 3> invalidEncode = {loneLow, loneHigh, highThenAscii};
    for (const auto &input : invalidEncode) {
        ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::EncodeURI,
            {CreateGlobalString(thread, input)}));
    }
    const std::array<std::u16string, 9> invalidDecode = {u"%", u"%2", u"%ZZ", u"%80", u"%FF",
        u"%C2%20", u"%C2%41", u"%ED%A0%80", u"%F0%9F%98"};
    for (const auto &input : invalidDecode) {
        ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::DecodeURI,
            {CreateGlobalString(thread, input)}));
    }
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::DecodeURIComponent,
        {CreateGlobalString(thread, u"%ZZ")}));
    JSTaggedValue symbol = JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol());
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::DecodeURI, {symbol}));
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::EncodeURI, {symbol}));
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::DecodeURIComponent, {symbol}));
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::EncodeURIComponent, {symbol}));
}

HWTEST_F_L0(BuiltinsGlobalTest, EscapeAndUnescapeUnicodeBranches)
{
    JSTaggedValue result = CallGlobalFunction(thread, BuiltinsGlobal::Escape,
        {CreateGlobalString(thread, u"\u00E9\u4E2D")});
    ExpectGlobalString(thread, result, u"%E9%u4E2D");
    result = CallGlobalFunction(thread, BuiltinsGlobal::Escape,
        {CreateGlobalString(thread, u"A_Z~")});
    ExpectGlobalString(thread, result, u"A_Z%7E");
    JSTaggedValue symbol = JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol());
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::Escape, {symbol}));

    result = CallGlobalFunction(thread, BuiltinsGlobal::Unescape,
        {CreateGlobalString(thread, u"%41%u4E2D%uD83D%uDE00")});
    ExpectGlobalString(thread, result, u"A\u4E2D\U0001F600");
    result = CallGlobalFunction(thread, BuiltinsGlobal::Unescape,
        {CreateGlobalString(thread, u"%G1%u12%u")});
    ExpectGlobalString(thread, result, u"%G1%u12%u");
    result = CallGlobalFunction(thread, BuiltinsGlobal::Unescape,
        {CreateGlobalString(thread, u"plain")});
    ExpectGlobalString(thread, result, u"plain");
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::Unescape, {symbol}));
}

HWTEST_F_L0(BuiltinsGlobalTest, ModuleAndNativeExtensionBranches)
{
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::MarkModuleCollectable, {}), JSTaggedValue::False());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::MarkModuleCollectable,
        {JSTaggedValue::Undefined()}), JSTaggedValue::False());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::MarkModuleCollectable,
        {JSTaggedValue::Undefined(), JSTaggedValue::Undefined()}), JSTaggedValue::False());
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<SourceTextModule> module = factory->NewSourceTextModule();
    JSHandle<ModuleNamespace> nameSpace = factory->NewModuleNamespace();
    nameSpace->SetModule(thread, module.GetTaggedValue());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::MarkModuleCollectable,
        {nameSpace.GetTaggedValue()}), JSTaggedValue::True());
    EXPECT_FALSE(thread->HasPendingException());

    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::LoadNativeModule, {}));
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::LoadNativeModule,
        {JSTaggedValue::Undefined(), JSTaggedValue::Undefined()}));
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::LoadNativeModule,
        {JSTaggedValue::Undefined()}));
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::LoadNativeModule,
        {JSTaggedValue(1)}));

    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::GetCurrentModuleName, {}));
    ExpectGlobalException(thread, CallGlobalFunction(thread, BuiltinsGlobal::GetCurrentBundleName, {}));

    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsSendable, {}), JSTaggedValue::False());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsSendable,
        {BigInt::Int64ToBigInt(thread, 1).GetTaggedValue()}), JSTaggedValue::True());
    EXPECT_EQ(CallGlobalFunction(thread, BuiltinsGlobal::IsSendable,
        {JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}), JSTaggedValue::False());
    EXPECT_FALSE(thread->HasPendingException());
}

HWTEST_F_L0(BuiltinsGlobalTest, PrivateStringHelperHexAndPad)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<EcmaString> hex1(factory->NewFromASCII("aF"));
    EXPECT_EQ(BuiltinsGlobal::GetValueFromHexString(thread, hex1), 0xAF);
    JSHandle<EcmaString> hex2(factory->NewFromASCII("1"));
    EXPECT_EQ(BuiltinsGlobal::GetValueFromHexString(thread, hex2), 1);
    JSHandle<EcmaString> hex4(factory->NewFromASCII("FFFF"));
    EXPECT_EQ(BuiltinsGlobal::GetValueFromHexString(thread, hex4), 0xFFFF);

    JSHandle<EcmaString> src(factory->NewFromASCII("abc"));
    JSHandle<EcmaString> fill(factory->NewFromASCII("xy"));
    JSHandle<EcmaString> emptyFill(factory->GetEmptyString());
    auto checkPad = [this, &src](uint32_t maxLen, const JSHandle<EcmaString> &fillStr,
                        Placement placement, const char *expected) {
        EcmaString *padded = BuiltinsGlobal::StringPad(thread, src, maxLen, fillStr, placement);
        JSHandle<EcmaString> paddedHandle(thread, padded);
        EXPECT_STREQ(EcmaStringAccessor(paddedHandle).ToCString(thread).c_str(), expected);
    };
    checkPad(2, fill, Placement::START, "abc");
    checkPad(5, emptyFill, Placement::START, "abc");
    checkPad(7, fill, Placement::START, "xyxyabc");
    checkPad(7, fill, Placement::END, "abcxyxy");
}

HWTEST_F_L0(BuiltinsGlobalTest, PrivateStringHelperCodePoints)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    EXPECT_EQ(BuiltinsGlobal::UTF16SurrogatePairToCodePoint(0xD83D, 0xDE00), 0xF600);

    auto toCodePoints = [this, factory](const std::u16string &input) {
        JSHandle<EcmaString> str = factory->NewFromUtf16(
            reinterpret_cast<const uint16_t *>(input.data()), static_cast<uint32_t>(input.size()));
        EcmaString *out = BuiltinsGlobal::StringToCodePoints(thread, str);
        JSHandle<EcmaString> outHandle(thread, out);
        return EcmaStringAccessor(outHandle).ToU16String(thread);
    };
    EXPECT_EQ(toCodePoints(u"ABC"), u"ABC");
    std::u16string pair;
    pair.push_back(static_cast<char16_t>(0xD83D));
    pair.push_back(static_cast<char16_t>(0xDE00));
    EXPECT_EQ(toCodePoints(pair), pair);
    std::u16string lowThenAscii;
    lowThenAscii.push_back(static_cast<char16_t>(0xDC00));
    lowThenAscii.push_back(u'A');
    EXPECT_EQ(toCodePoints(lowThenAscii), lowThenAscii);
    std::u16string loneHigh(1, static_cast<char16_t>(0xD800));
    EXPECT_EQ(toCodePoints(loneHigh), loneHigh);
    std::u16string loneLow(1, static_cast<char16_t>(0xDC00));
    EXPECT_EQ(toCodePoints(loneLow), loneLow);
    std::u16string highThenAscii;
    highThenAscii.push_back(static_cast<char16_t>(0xD800));
    highThenAscii.push_back(u'A');
    EXPECT_EQ(toCodePoints(highThenAscii), highThenAscii);

    BuiltinsGlobal::PrintString(thread, nullptr);
    JSHandle<EcmaString> printable(factory->NewFromASCII("x"));
    BuiltinsGlobal::PrintString(thread, *printable);
}

static JSTaggedValue ArkToolsCallTarget(EcmaRuntimeCallInfo *argv)
{
    if (argv->GetArgsNumber() == 0) {
        return JSTaggedValue(0);
    }
    return BuiltinsBase::GetCallArg(argv, 0).GetTaggedValue();
}

static JSTaggedValue ArkToolsAccessorGetter(EcmaRuntimeCallInfo *argv)
{
    [[maybe_unused]] JSThread *thread = argv->GetThread();
    return JSTaggedValue::Undefined();
}

class BuiltinsArkToolsTest : public BaseTestWithScope<false> {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        options.SetEnableForceGC(false);
        options.SetOpenArkTools(true);
        options.SetEnableElementsKind(true);
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        thread = instance->GetJSThread();
        instance->GetJSOptions().SetEnableForceGC(false);
        instance->GetJSOptions().SetOpenArkTools(true);
        instance->SetEnableForceGC(false);
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
        JSNApi::InitHybridVMEnv(instance);
    }
};

static JSHandle<JSObject> NewArkObject(JSThread *thread)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc = env->GetObjectFunction();
    return factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);
}

static JSHandle<JSFunction> NewArkFunction(JSThread *thread, const void *nativeFunc = nullptr)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    return thread->GetEcmaVM()->GetFactory()->NewJSFunction(env, nativeFunc);
}

constexpr uint32_t DEFAULT_ARGV_LENGTH = 4;
constexpr uint32_t ARGV_SLOT_COUNT = 2;

static JSTaggedValue InvokeArkTools(JSThread *thread, EcmaEntrypoint entry,
    const std::vector<JSTaggedValue> &args, uint32_t maxArgLen = 0)
{
    if (maxArgLen == 0) {
        maxArgLen = args.empty() ? DEFAULT_ARGV_LENGTH :
            static_cast<uint32_t>(ARGV_SLOT_COUNT * (args.size() + ARGV_SLOT_COUNT));
    }
    auto info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), maxArgLen);
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(JSTaggedValue::Undefined());
    for (size_t i = 0; i < args.size(); i++) {
        info->SetCallArg(i, args[i]);
    }
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = entry(info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

static void ExpectArkToolsException(JSThread *thread, JSTaggedValue result)
{
    EXPECT_EQ(result.GetRawData(), JSTaggedValue::Exception().GetRawData());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

HWTEST_F_L0(BuiltinsArkToolsTest, ObjectAndHClassHelpers)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSArray> array = factory->NewJSArray();
    JSHandle<JSTaggedValue> strHandle = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("ark-tools"));
    JSHandle<JSTaggedValue> objVal(obj);

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::ObjectDump,
        {strHandle.GetTaggedValue(), objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::CompareHClass,
        {objVal.GetTaggedValue(), objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());

    result = InvokeArkTools(thread, BuiltinsArkTools::CompareHClass,
        {objVal.GetTaggedValue(), array.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::DumpHClass, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::GetInlinedPropertiesCount, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsNumber());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsTSHClass, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::GetHClass, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsHeapObject());

    result = InvokeArkTools(thread, BuiltinsArkTools::GetElementsKind, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsNumber());
}

HWTEST_F_L0(BuiltinsArkToolsTest, LexicalEnvAndGlobalEnvChecks)
{
    JSHandle<JSFunction> func = NewArkFunction(thread);
    JSHandle<JSTaggedValue> funcVal(func);
    JSHandle<JSTaggedValue> nonFunction(thread, JSTaggedValue(1));
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::GetLexicalEnv, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsNull());

    result = InvokeArkTools(thread, BuiltinsArkTools::GetLexicalEnv, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsNull());

    result = InvokeArkTools(thread, BuiltinsArkTools::GetLexicalEnv, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(!thread->HasPendingException());

    result = InvokeArkTools(thread, BuiltinsArkTools::CurrentEnvIsGlobal, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::CurrentEnvIsGlobal, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());
}

HWTEST_F_L0(BuiltinsArkToolsTest, FunctionChecksAndProfileInfo)
{
    JSHandle<JSFunction> func = NewArkFunction(thread);
    JSHandle<JSFunction> func2 = NewArkFunction(thread);
    JSHandle<JSTaggedValue> funcVal(func);
    JSHandle<JSTaggedValue> func2Val(func2);
    JSHandle<JSTaggedValue> nonFunction(thread, JSTaggedValue(1));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::RemoveAOTFlag, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::RemoveAOTFlag, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsAOTCompiled, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsFastCall, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsSameProfileTypeInfo,
        {funcVal.GetTaggedValue(), func2Val.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsProfileTypeInfoValid, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::GetICState,
        {funcVal.GetTaggedValue(), JSTaggedValue(0), JSTaggedValue(0)});
    ASSERT_TRUE(result.IsString());
    JSHandle<EcmaString> stateString(thread, result);
    EXPECT_STREQ("No ProfileTypeInfo", EcmaStringAccessor(stateString).ToCString(thread).c_str());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsAOTDeoptimized, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::CheckDeoptStatus,
        {funcVal.GetTaggedValue(), JSTaggedValue::False()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::CheckDeoptStatus,
        {funcVal.GetTaggedValue(), JSTaggedValue::True()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::CheckDeoptStatus,
        {funcVal.GetTaggedValue(), JSTaggedValue(1)});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::FunctionGetInferredName, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsString());

    result = InvokeArkTools(thread, BuiltinsArkTools::FunctionGetInferredName, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsString());

    result = InvokeArkTools(thread, BuiltinsArkTools::EnsureFeedbackVectorForFunction,
        {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::WaitJitCompileFinish, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::JitCompileSync, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::JitCompileAsync, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());
}

HWTEST_F_L0(BuiltinsArkToolsTest, StringArrayAndObjectTypeChecks)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    JSHandle<JSTaggedValue> arrayVal(thread, factory->NewJSArray().GetTaggedValue());
    JSHandle<JSTaggedValue> stringVal(factory->NewFromASCII("hello"));
    JSHandle<JSTaggedValue> intVal(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> key = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("x"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(7));
    JSObject::SetProperty(thread, objVal, key, value);

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::IsSlicedString, {stringVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsSlicedString, {intVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsTreeString, {stringVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsStableJsArray, {arrayVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsStableJsArray, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsStableHClass, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsAsyncFunction, {intVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::HasConstructor, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsNotHoleProperty,
        {objVal.GetTaggedValue(), key.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    JSHandle<JSTaggedValue> missingKey = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("missing"));
    result = InvokeArkTools(thread, BuiltinsArkTools::IsNotHoleProperty,
        {objVal.GetTaggedValue(), missingKey.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsPrototype, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsOnHeap, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    result = InvokeArkTools(thread, BuiltinsArkTools::IsJSReceiver, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsJSReceiver, {intVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::InLargeObjectSpace, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());
    result = InvokeArkTools(thread, BuiltinsArkTools::InYoungSpace, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());
    result = InvokeArkTools(thread, BuiltinsArkTools::InOldSpace, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());
}

HWTEST_F_L0(BuiltinsArkToolsTest, LazyDeoptAndHintGCBranches)
{
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    JSHandle<JSTaggedValue> intVal(thread, JSTaggedValue(1));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::ForceLazyDeopt,
        {intVal.GetTaggedValue(), JSTaggedValue(0), JSTaggedValue::False()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::ForceLazyDeopt,
        {objVal.GetTaggedValue(), JSTaggedValue(0), JSTaggedValue::True()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::HintGC, {JSTaggedValue(3)});
    ExpectArkToolsException(thread, result);

    result = InvokeArkTools(thread, BuiltinsArkTools::HintGC, {JSTaggedValue(-1)});
    ExpectArkToolsException(thread, result);

    result = InvokeArkTools(thread, BuiltinsArkTools::HintGC, {JSTaggedValue(1)});
    EXPECT_TRUE(result.IsBoolean());
    result = InvokeArkTools(thread, BuiltinsArkTools::HintGC, {});
    EXPECT_TRUE(result.IsBoolean());
}

HWTEST_F_L0(BuiltinsArkToolsTest, DetectorChecks)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSTaggedValue> nonString(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> unknown = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("Other"));
    JSHandle<JSTaggedValue> mapStr = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("Map"));
    JSHandle<JSTaggedValue> setStr = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("Set"));
    JSHandle<JSTaggedValue> stringStr = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("String"));
    JSHandle<JSTaggedValue> arrayStr = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("Array"));
    JSHandle<JSTaggedValue> typedArrayStr = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("TypedArray"));

    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsRegExpReplaceDetectorValid, {}).IsBoolean());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsRegExpFlagsDetectorValid, {}).IsBoolean());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsNumberStringNotRegexpLikeDetectorValid, {}).IsBoolean());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsStringWrapperToPrimitiveDetectorValid, {}).IsBoolean());

    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsSymbolIteratorDetectorValid,
        {nonString.GetTaggedValue()}).IsUndefined());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsSymbolIteratorDetectorValid,
        {unknown.GetTaggedValue()}).IsUndefined());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsSymbolIteratorDetectorValid,
        {mapStr.GetTaggedValue()}).IsBoolean());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsSymbolIteratorDetectorValid,
        {setStr.GetTaggedValue()}).IsBoolean());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsSymbolIteratorDetectorValid,
        {stringStr.GetTaggedValue()}).IsBoolean());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsSymbolIteratorDetectorValid,
        {arrayStr.GetTaggedValue()}).IsBoolean());
    EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::IsSymbolIteratorDetectorValid,
        {typedArrayStr.GetTaggedValue()}).IsBoolean());
}

HWTEST_F_L0(BuiltinsArkToolsTest, HashCodeAndSymbolAndPropertyHelpers)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    JSHandle<JSTaggedValue> key = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("k"));
    JSHandle<JSTaggedValue> val(thread, JSTaggedValue(123));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::HashCode, {key.GetTaggedValue()});
    EXPECT_TRUE(result.IsNumber());

    result = InvokeArkTools(thread, BuiltinsArkTools::CreatePrivateSymbol, {key.GetTaggedValue()});
    EXPECT_TRUE(result.IsSymbol());

    result = InvokeArkTools(thread, BuiltinsArkTools::CreateDataProperty,
        {objVal.GetTaggedValue(), key.GetTaggedValue(), val.GetTaggedValue()});
    EXPECT_EQ(result.GetRawData(), val.GetTaggedValue().GetRawData());

    result = InvokeArkTools(thread, BuiltinsArkTools::SetKeyedProperty,
        {objVal.GetTaggedValue(), key.GetTaggedValue(), val.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    JSHandle<JSTaggedValue> boolKey(thread, JSTaggedValue::True());
    result = InvokeArkTools(thread, BuiltinsArkTools::HasOwnConstDataProperty,
        {objVal.GetTaggedValue(), boolKey.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    JSHandle<JSTaggedValue> intVal(thread, JSTaggedValue(1));
    result = InvokeArkTools(thread, BuiltinsArkTools::HasOwnConstDataProperty,
        {intVal.GetTaggedValue(), key.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    JSHandle<JSTaggedValue> missingKey = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("missing"));
    result = InvokeArkTools(thread, BuiltinsArkTools::HasOwnConstDataProperty,
        {objVal.GetTaggedValue(), missingKey.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::HasOwnConstDataProperty,
        {objVal.GetTaggedValue(), key.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());

    JSHandle<JSTaggedValue> accessorKey = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("acc"));
    JSHandle<JSFunction> getter = NewArkFunction(thread, reinterpret_cast<void *>(ArkToolsAccessorGetter));
    PropertyDescriptor desc(thread);
    desc.SetGetter(JSHandle<JSTaggedValue>::Cast(getter));
    EXPECT_TRUE(JSObject::DefineOwnProperty(thread, obj, accessorKey, desc));
    result = InvokeArkTools(thread, BuiltinsArkTools::HasOwnConstDataProperty,
        {objVal.GetTaggedValue(), accessorKey.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
}

HWTEST_F_L0(BuiltinsArkToolsTest, StringHelpersAndConstants)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSTaggedValue> strA = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("a"));
    JSHandle<JSTaggedValue> strB = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("b"));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::StringLessThan,
        {strA.GetTaggedValue(), strB.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());
    result = InvokeArkTools(thread, BuiltinsArkTools::StringLessThan,
        {strB.GetTaggedValue(), strA.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::StringMaxLength, {});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeArkTools(thread, BuiltinsArkTools::ArrayBufferMaxByteLength, {});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeArkTools(thread, BuiltinsArkTools::TypedArrayMaxLength, {});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeArkTools(thread, BuiltinsArkTools::MaxSmi, {});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeArkTools(thread, BuiltinsArkTools::Is64Bit, {});
    EXPECT_EQ(result.ToBoolean(), sizeof(void *) == 8);
    result = InvokeArkTools(thread, BuiltinsArkTools::AllocateHeapNumber, {});
    EXPECT_TRUE(result.IsNumber());

    JSHandle<JSTaggedValue> str = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("abc"));
    result = InvokeArkTools(thread, BuiltinsArkTools::ConstructConsString,
        {str.GetTaggedValue(), str.GetTaggedValue()});
    EXPECT_TRUE(result.IsString());

    result = InvokeArkTools(thread, BuiltinsArkTools::InternalizeString, {str.GetTaggedValue()});
    EXPECT_TRUE(result.IsString());
}

HWTEST_F_L0(BuiltinsArkToolsTest, ApiVersionRuntimeAndMisc)
{
    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::GetAPIVersion, {});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeArkTools(thread, BuiltinsArkTools::SetAPIVersion, {JSTaggedValue(42)});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::GetAPIVersion, {});
    EXPECT_EQ(result.GetInt(), 42);
    result = InvokeArkTools(thread, BuiltinsArkTools::SetAPIVersion,
        {JSHandle<JSTaggedValue>::Cast(instance->GetFactory()->NewFromASCII("not-int")).GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::GetAPIVersion, {});
    EXPECT_EQ(result.GetInt(), 42);

    result = InvokeArkTools(thread, BuiltinsArkTools::TimeInUs, {});
    EXPECT_TRUE(result.IsNumber());

    result = InvokeArkTools(thread, BuiltinsArkTools::SupportStacklessCoroutine, {});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::GetRegExpCacheCount, {});
    EXPECT_TRUE(result.IsNumber());

    result = InvokeArkTools(thread, BuiltinsArkTools::HiddenStackSourceFile, {});
    EXPECT_TRUE(result.IsTrue());

    result = InvokeArkTools(thread, BuiltinsArkTools::ExcutePendingJob, {});
    EXPECT_TRUE(result.IsTrue());

    result = InvokeArkTools(thread, BuiltinsArkTools::PerformMicrotaskCheckpoint, {});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::StartRuntimeStat, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::StopRuntimeStat, {});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::EnableProcDumpInSharedOOM, {JSTaggedValue::True()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::EnableProcDumpInSharedOOM, {JSTaggedValue::False()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::SetHotReloadPatchMain, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::SetNoHotReloadPatchMain, {});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::CreateNapiObject, {});
    EXPECT_TRUE(result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsArkToolsTest, DoesNotSupportAndUnimplementedBuiltins)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSTaggedValue> str = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("stats"));
    JSHandle<JSTaggedValue> nonFunction(thread, JSTaggedValue(1));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::PrintTypedOpProfiler, {str.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::ClearTypedOpProfiler, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::PrepareFunctionForOptimization, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::OptimizeFunctionOnNextCall, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::OptimizeMaglevOnNextCall, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::DeoptimizeFunction, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::OptimizeOsr, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::NeverOptimizeFunction, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::DisableOptimizationFinalization, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::DeoptimizeNow, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::WaitForBackgroundOptimization, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::PGOAssertType, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::FinalizeOptimization, {});
    EXPECT_TRUE(result.IsUndefined());
}

HWTEST_F_L0(BuiltinsArkToolsTest, UnimplementedDebugAndGCBuiltins)
{
    JSHandle<JSTaggedValue> nonFunction(thread, JSTaggedValue(1));
    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::DebugGetLoadedScriptIds, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::HandleDebuggerStatement, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::SetAllocationTimeout, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::SystemBreak, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::ScheduleBreak, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::DebugPrint, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::GetOptimizationStatus, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::DisassembleFunction, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::CompleteInobjectSlackTracking, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::DebugPushPromise, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::SetForceSlowPath, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::OptimizeObjectForAddingMultipleProperties,
        {nonFunction.GetTaggedValue(), nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsBeingInterpreted, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::ClearFunctionFeedback, {nonFunction.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::GetHoleNaNUpper, {});
    ExpectArkToolsException(thread, result);
    result = InvokeArkTools(thread, BuiltinsArkTools::GetHoleNaNLower, {});
    ExpectArkToolsException(thread, result);
    result = InvokeArkTools(thread, BuiltinsArkTools::TryMigrateInstance, {nonFunction.GetTaggedValue()});
    ExpectArkToolsException(thread, result);
    result = InvokeArkTools(thread, BuiltinsArkTools::GetUndetectable, {});
    EXPECT_TRUE(result.IsUndefined());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsDictPropertyConstTrackingEnabled, {});
    EXPECT_TRUE(result.IsFalse());
}

HWTEST_F_L0(BuiltinsArkToolsTest, GcErrorsAndExternalString)
{
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    ObjectFactory *factory = instance->GetFactory();

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::Gc, {objVal.GetTaggedValue()});
    ExpectArkToolsException(thread, result);

    JSHandle<JSTaggedValue> str = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("hello"));

    result = InvokeArkTools(thread, BuiltinsArkTools::CreateCachedExternalString, {str.GetTaggedValue()});
    EXPECT_TRUE(result.IsString());

    result = InvokeArkTools(thread, BuiltinsArkTools::CreateCachedExternalString,
        {str.GetTaggedValue(), JSTaggedValue::True()});
    EXPECT_TRUE(result.IsString());

    result = InvokeArkTools(thread, BuiltinsArkTools::CreateCachedExternalString,
        {str.GetTaggedValue(), JSTaggedValue::False()});
    EXPECT_TRUE(result.IsString());
}

HWTEST_F_L0(BuiltinsArkToolsTest, ElementsAndFastPropertiesHelpers)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    JSHandle<JSTaggedValue> propKey = JSHandle<JSTaggedValue>::Cast(factory->NewFromUtf8ReadOnly("prop"));
    JSObject::SetProperty(thread, objVal, propKey, JSHandle<JSTaggedValue>(thread, JSTaggedValue(1)));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::HasFastProperties, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());

    result = InvokeArkTools(thread, BuiltinsArkTools::ToFastProperties, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsECMAObject());

    [[maybe_unused]] JSHandle<NameDictionary> dict = JSObject::TransitionToDictionary(thread, obj);
    EXPECT_TRUE(obj->GetJSHClass()->IsDictionaryMode());

    result = InvokeArkTools(thread, BuiltinsArkTools::HasFastProperties, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::ToFastProperties, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsECMAObject());

    JSHandle<JSArray> array = factory->NewJSArray();
    JSHandle<JSTaggedValue> arrayVal(array);
    result = InvokeArkTools(thread, BuiltinsArkTools::HasDictionaryElements, {arrayVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());

    result = InvokeArkTools(thread, BuiltinsArkTools::NormalizeElements, {arrayVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsECMAObject());

    result = InvokeArkTools(thread, BuiltinsArkTools::HasDictionaryElements, {arrayVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());
}

HWTEST_F_L0(BuiltinsArkToolsTest, ElementsKindPredicates)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    JSHandle<JSArray> intArray = factory->NewJSArray();
    JSHandle<JSTaggedValue> indexKey(thread, JSTaggedValue(0));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(intArray), indexKey, JSHandle<JSTaggedValue>(thread,
        JSTaggedValue(1)));

    if (instance->IsEnableElementsKind()) {
        EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::HasHoleyElements,
            {intArray.GetTaggedValue()}).IsBoolean());
        EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::HasSmiElements,
            {intArray.GetTaggedValue()}).IsBoolean());
        EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::HasDoubleElements,
            {intArray.GetTaggedValue()}).IsBoolean());
        EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::HasObjectElements,
            {intArray.GetTaggedValue()}).IsBoolean());
        EXPECT_TRUE(InvokeArkTools(thread, BuiltinsArkTools::HasObjectElements,
            {objVal.GetTaggedValue()}).IsBoolean());
    }
}

HWTEST_F_L0(BuiltinsArkToolsTest, MapHeapObjectAndCallHelpers)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSObject> obj2 = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    JSHandle<JSTaggedValue> obj2Val(obj2);
    JSHandle<JSTaggedValue> doubleVal1(thread, JSTaggedValue(1.5));
    JSHandle<JSTaggedValue> doubleVal2(thread, JSTaggedValue(2.5));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::HaveSameMap,
        {objVal.GetTaggedValue(), objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());
    result = InvokeArkTools(thread, BuiltinsArkTools::HaveSameMap,
        {objVal.GetTaggedValue(), obj2Val.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsSameHeapObject,
        {objVal.GetTaggedValue(), objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsSameHeapObject,
        {objVal.GetTaggedValue(), obj2Val.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsSameHeapObject,
        {doubleVal1.GetTaggedValue(), doubleVal2.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsSmi, {JSTaggedValue(1)});
    EXPECT_TRUE(result.IsTrue());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsSmi, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsArray, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());
    result = InvokeArkTools(thread, BuiltinsArkTools::IsArray, {factory->NewJSArray().GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());

    JSHandle<JSTaggedValue> key = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("p"));
    result = InvokeArkTools(thread, BuiltinsArkTools::IsNotHoleProperty,
        {objVal.GetTaggedValue(), key.GetTaggedValue()});
    EXPECT_TRUE(result.IsBoolean());
}

HWTEST_F_L0(BuiltinsArkToolsTest, HeapObjectAndCallHelperBranches)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> obj = NewArkObject(thread);
    JSHandle<JSTaggedValue> objVal(obj);
    JSHandle<JSArrayBuffer> arrBuf = factory->NewJSArrayBuffer(8);
    EXPECT_FALSE(arrBuf->IsDetach(thread));
    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::ArrayBufferDetach, {arrBuf.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_TRUE(arrBuf->IsDetach(thread));
    result = InvokeArkTools(thread, BuiltinsArkTools::HeapObjectVerify, {JSTaggedValue(1)});
    EXPECT_TRUE(result.IsTrue());
    result = InvokeArkTools(thread, BuiltinsArkTools::HeapObjectVerify, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsTrue());

    JSHandle<JSFunction> callee = NewArkFunction(thread, reinterpret_cast<void *>(ArkToolsCallTarget));
    JSHandle<JSTaggedValue> calleeVal(callee);
    JSHandle<JSTaggedValue> receiver = JSHandle<JSTaggedValue>::Cast(objVal);
    result = InvokeArkTools(thread, BuiltinsArkTools::Call,
        {calleeVal.GetTaggedValue(), receiver.GetTaggedValue(), JSTaggedValue(99)});
    EXPECT_EQ(result.GetRawData(), JSTaggedValue(99).GetRawData());
    result = InvokeArkTools(thread, BuiltinsArkTools::Call,
        {calleeVal.GetTaggedValue(), receiver.GetTaggedValue()});
    EXPECT_EQ(result.GetRawData(), JSTaggedValue(0).GetRawData());
}

HWTEST_F_L0(BuiltinsArkToolsTest, EnqueueMicrotaskAndNormalizeElements)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSFunction> func = NewArkFunction(thread, reinterpret_cast<void *>(ArkToolsCallTarget));
    JSHandle<JSTaggedValue> funcVal(func);
    JSHandle<JSTaggedValue> intVal(thread, JSTaggedValue(1));

    JSTaggedValue result = InvokeArkTools(thread, BuiltinsArkTools::EnqueueMicrotask, {funcVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeArkTools(thread, BuiltinsArkTools::RemoveAOTFlag, {intVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsUndefined());

    JSHandle<JSObject> fastObj = NewArkObject(thread);
    JSHandle<JSTaggedValue> key = JSHandle<JSTaggedValue>::Cast(factory->NewFromASCII("a"));
    JSObject::SetProperty(thread, fastObj, key, intVal);
    result = InvokeArkTools(thread, BuiltinsArkTools::ToFastProperties, {fastObj.GetTaggedValue()});
    EXPECT_TRUE(result.IsECMAObject());
    [[maybe_unused]] JSHandle<NameDictionary> dict = JSObject::TransitionToDictionary(thread, fastObj);
    result = InvokeArkTools(thread, BuiltinsArkTools::HasFastProperties, {fastObj.GetTaggedValue()});
    EXPECT_TRUE(result.IsFalse());
}


constexpr int32_t DEFAULT_ASYNC_RESULT_VALUE = 7;
constexpr int32_t NON_OBJECT_ASYNC_RESULT_VALUE = 123;

static JSHandle<JSObject> CreateAsyncIterResult(JSThread *thread, JSTaggedValue value, bool done)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc = env->GetObjectFunction();
    JSHandle<JSObject> result = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);
    JSHandle<JSTaggedValue> valueKey = thread->GlobalConstants()->GetHandledValueString();
    JSHandle<JSTaggedValue> doneKey = thread->GlobalConstants()->GetHandledDoneString();
    JSHandle<JSTaggedValue> valueHandle(thread, value);
    JSHandle<JSTaggedValue> doneHandle(thread, JSTaggedValue(done));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(result), valueKey, valueHandle);
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(result), doneKey, doneHandle);
    return result;
}

static JSTaggedValue AsyncFromSyncObjectResult(EcmaRuntimeCallInfo *argv)
{
    JSThread *thread = argv->GetThread();
    JSTaggedValue value(DEFAULT_ASYNC_RESULT_VALUE);
    if (argv->GetArgsNumber() > 0) {
        value = BuiltinsBase::GetCallArg(argv, 0).GetTaggedValue();
    }
    return CreateAsyncIterResult(thread, value, false).GetTaggedValue();
}

static JSTaggedValue AsyncFromSyncNonObjectResult([[maybe_unused]] EcmaRuntimeCallInfo *argv)
{
    return JSTaggedValue(NON_OBJECT_ASYNC_RESULT_VALUE);
}

class BuiltinsAsyncFromSyncIteratorTest : public BaseTestWithScope<false> {
protected:
    JSHandle<JSTaggedValue> CreateAsyncIterator(const void *nextFunc,
        const void *throwFunc = nullptr, const void *returnFunc = nullptr,
        bool setUndefinedThrow = false, bool setUndefinedReturn = false)
    {
        ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
        JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
        JSHandle<JSTaggedValue> objectFunc = env->GetObjectFunction();
        JSHandle<JSObject> syncIterator =
            factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);

        JSHandle<JSTaggedValue> nextKey = thread->GlobalConstants()->GetHandledNextString();
        JSHandle<JSFunction> nextMethod = factory->NewJSFunction(env, nextFunc);
        JSHandle<JSTaggedValue> nextVal(nextMethod);
        JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(syncIterator), nextKey, nextVal);

        if (throwFunc != nullptr) {
            JSHandle<JSTaggedValue> throwKey = thread->GlobalConstants()->GetHandledThrowString();
            JSHandle<JSFunction> throwMethod = factory->NewJSFunction(env, throwFunc);
            JSHandle<JSTaggedValue> throwVal(throwMethod);
            JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(syncIterator), throwKey, throwVal);
        } else if (setUndefinedThrow) {
            JSHandle<JSTaggedValue> throwKey = thread->GlobalConstants()->GetHandledThrowString();
            JSHandle<JSTaggedValue> undefinedVal(thread, JSTaggedValue::Undefined());
            JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(syncIterator), throwKey, undefinedVal);
        }

        if (returnFunc != nullptr) {
            JSHandle<JSTaggedValue> returnKey = thread->GlobalConstants()->GetHandledReturnString();
            JSHandle<JSFunction> returnMethod = factory->NewJSFunction(env, returnFunc);
            JSHandle<JSTaggedValue> returnVal(returnMethod);
            JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(syncIterator), returnKey, returnVal);
        } else if (setUndefinedReturn) {
            JSHandle<JSTaggedValue> returnKey = thread->GlobalConstants()->GetHandledReturnString();
            JSHandle<JSTaggedValue> undefinedVal(thread, JSTaggedValue::Undefined());
            JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(syncIterator), returnKey, undefinedVal);
        }

        JSHandle<AsyncIteratorRecord> record = factory->NewAsyncIteratorRecord(
            JSHandle<JSTaggedValue>(syncIterator), nextVal, false);
        JSHandle<JSFunction> iterFunc(env->GetAsyncFromSyncIterator());
        JSHandle<JSAsyncFromSyncIterator> asyncIterator(factory->NewJSObjectByConstructor(iterFunc));
        asyncIterator->SetSyncIteratorRecord(thread, record);
        return JSHandle<JSTaggedValue>(asyncIterator);
    }
};

static JSTaggedValue InvokeAsyncFromSync(JSThread *thread, EcmaEntrypoint entry,
    JSTaggedValue thisVal, bool hasArg, JSTaggedValue arg)
{
    auto info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), hasArg ? 6 : 4);
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(thisVal);
    if (hasArg) {
        info->SetCallArg(0, arg);
    }
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = entry(info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

static void ExpectAsyncTypeError(JSThread *thread, JSTaggedValue result)
{
    EXPECT_EQ(result.GetRawData(), JSTaggedValue::Exception().GetRawData());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, NextInvalidThis)
{
    JSTaggedValue undefined = JSTaggedValue::Undefined();
    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Next, undefined, false,
        JSTaggedValue::Undefined());
    ExpectAsyncTypeError(thread, result);

    JSHandle<JSTaggedValue> thisObj(thread, JSTaggedValue(1));
    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Next, thisObj.GetTaggedValue(), false,
        JSTaggedValue::Undefined());
    ExpectAsyncTypeError(thread, result);
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, NextNullAndPresentValue)
{
    JSHandle<JSTaggedValue> asyncIterator = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult));

    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Next,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue::Null());
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());

    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Next,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue(9));
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, ThrowMissingAndUndefinedMethod)
{
    JSHandle<JSTaggedValue> missingThrow = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult));
    JSHandle<JSTaggedValue> undefinedThrow = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult), nullptr, nullptr, true, false);

    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Throw,
        missingThrow.GetTaggedValue(), true, JSTaggedValue::Null());
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());

    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Throw,
        undefinedThrow.GetTaggedValue(), true, JSTaggedValue(5));
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, ThrowNonObjectResult)
{
    JSHandle<JSTaggedValue> asyncIterator = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult),
        reinterpret_cast<void *>(AsyncFromSyncNonObjectResult));

    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Throw,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue::Null());
    EXPECT_TRUE(result.IsJSPromise());

    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Throw,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue(5));
    EXPECT_TRUE(result.IsJSPromise());
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, ThrowObjectResult)
{
    JSHandle<JSTaggedValue> asyncIterator = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult),
        reinterpret_cast<void *>(AsyncFromSyncObjectResult));

    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Throw,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue::Null());
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());

    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Throw,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue(11));
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, ReturnInvalidThis)
{
    JSTaggedValue undefined = JSTaggedValue::Undefined();
    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return, undefined, false,
        JSTaggedValue::Undefined());
    ExpectAsyncTypeError(thread, result);

    JSHandle<JSTaggedValue> thisObj(thread, JSTaggedValue(1));
    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return, thisObj.GetTaggedValue(), false,
        JSTaggedValue::Undefined());
    ExpectAsyncTypeError(thread, result);
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, ReturnMissingAndUndefinedMethod)
{
    JSHandle<JSTaggedValue> missingReturn = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult));
    JSHandle<JSTaggedValue> undefinedReturn = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult), nullptr, nullptr, false, true);

    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return,
        missingReturn.GetTaggedValue(), true, JSTaggedValue::Null());
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());

    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return,
        undefinedReturn.GetTaggedValue(), true, JSTaggedValue(5));
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, ReturnNonObjectResult)
{
    JSHandle<JSTaggedValue> asyncIterator = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult), nullptr,
        reinterpret_cast<void *>(AsyncFromSyncNonObjectResult));

    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue::Null());
    EXPECT_TRUE(result.IsJSPromise());

    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue(5));
    EXPECT_TRUE(result.IsJSPromise());
}

HWTEST_F_L0(BuiltinsAsyncFromSyncIteratorTest, ReturnObjectResult)
{
    JSHandle<JSTaggedValue> asyncIterator = CreateAsyncIterator(
        reinterpret_cast<void *>(AsyncFromSyncObjectResult), nullptr,
        reinterpret_cast<void *>(AsyncFromSyncObjectResult));

    JSTaggedValue result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue::Null());
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());

    result = InvokeAsyncFromSync(thread, BuiltinsAsyncFromSyncIterator::Return,
        asyncIterator.GetTaggedValue(), true, JSTaggedValue(11));
    EXPECT_FALSE(thread->HasPendingException());
    EXPECT_TRUE(result.IsJSPromise());
}

class BuiltinsCjsModuleTest : public BaseTestWithScope<false> {
};

HWTEST_F_L0(BuiltinsCjsModuleTest, CjsModuleConstructorReturnsUndefined)
{
    auto info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(JSTaggedValue::Undefined());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = BuiltinsCjsModule::CjsModuleConstructor(info);
    TestHelper::TearDownFrame(thread, prev);
    EXPECT_TRUE(result.IsUndefined());
}

HWTEST_F_L0(BuiltinsCjsModuleTest, HelperBuiltinsReturnHole)
{
    auto compilerInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    compilerInfo->SetFunction(JSTaggedValue::Undefined());
    compilerInfo->SetThis(JSTaggedValue::Undefined());
    [[maybe_unused]] auto compilerPrev = TestHelper::SetupFrame(thread, compilerInfo);
    JSTaggedValue result = BuiltinsCjsModule::Compiler(compilerInfo);
    TestHelper::TearDownFrame(thread, compilerPrev);
    EXPECT_TRUE(result.IsHole());

    auto loadInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    loadInfo->SetFunction(JSTaggedValue::Undefined());
    loadInfo->SetThis(JSTaggedValue::Undefined());
    [[maybe_unused]] auto loadPrev = TestHelper::SetupFrame(thread, loadInfo);
    result = BuiltinsCjsModule::Load(loadInfo);
    TestHelper::TearDownFrame(thread, loadPrev);
    EXPECT_TRUE(result.IsHole());

    auto requireInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    requireInfo->SetFunction(JSTaggedValue::Undefined());
    requireInfo->SetThis(JSTaggedValue::Undefined());
    [[maybe_unused]] auto requirePrev = TestHelper::SetupFrame(thread, requireInfo);
    result = BuiltinsCjsModule::Require(requireInfo);
    TestHelper::TearDownFrame(thread, requirePrev);
    EXPECT_TRUE(result.IsHole());

    auto exportsInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    exportsInfo->SetFunction(JSTaggedValue::Undefined());
    exportsInfo->SetThis(JSTaggedValue::Undefined());
    [[maybe_unused]] auto exportsPrev = TestHelper::SetupFrame(thread, exportsInfo);
    result = BuiltinsCjsModule::GetExportsForCircularRequire(exportsInfo);
    TestHelper::TearDownFrame(thread, exportsPrev);
    EXPECT_TRUE(result.IsHole());

    auto updateInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    updateInfo->SetFunction(JSTaggedValue::Undefined());
    updateInfo->SetThis(JSTaggedValue::Undefined());
    [[maybe_unused]] auto updatePrev = TestHelper::SetupFrame(thread, updateInfo);
    result = BuiltinsCjsModule::UpdateChildren(updateInfo);
    TestHelper::TearDownFrame(thread, updatePrev);
    EXPECT_TRUE(result.IsHole());
}

class BuiltinsGcTest : public BaseTestWithScope<false> {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        options.SetEnableForceGC(false);
        options.SetOpenArkTools(true);
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        thread = instance->GetJSThread();
        instance->GetJSOptions().SetEnableForceGC(false);
        instance->GetJSOptions().SetOpenArkTools(true);
        instance->SetEnableForceGC(false);
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
        JSNApi::InitHybridVMEnv(instance);
    }
};

static JSTaggedValue MakeGcString(JSThread *thread, const char *str)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> value(thread, factory->NewFromUtf8(str).GetTaggedValue());
    return value.GetTaggedValue();
}

constexpr uint32_t GC_DEFAULT_ARGV_LENGTH = 4;
constexpr uint32_t GC_ARGV_SLOT_COUNT = 2;

static JSTaggedValue InvokeBuiltinsGc(JSThread *thread, EcmaEntrypoint entry,
    const std::vector<JSTaggedValue> &args, uint32_t maxArgLen = 0)
{
    if (maxArgLen == 0) {
        maxArgLen = args.empty() ? GC_DEFAULT_ARGV_LENGTH :
            static_cast<uint32_t>(GC_ARGV_SLOT_COUNT * (args.size() + GC_ARGV_SLOT_COUNT));
    }
    auto info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), maxArgLen);
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(JSTaggedValue::Undefined());
    for (size_t i = 0; i < args.size(); i++) {
        info->SetCallArg(i, args[i]);
    }
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = entry(info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

static void ExpectGcException(JSThread *thread, JSTaggedValue result)
{
    EXPECT_EQ(result.GetRawData(), JSTaggedValue::Exception().GetRawData());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

HWTEST_F_L0(BuiltinsGcTest, StringToGcTypeAllBranches)
{
    using panda::ecmascript::builtins::BuiltinsGc;

    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "young")), YOUNG_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "old")), OLD_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "full")), FULL_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "app_spawn_full")), APPSPAWN_FULL_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "shared")), SHARED_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "shared_partial")), SHARED_PARTIAL_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "shared_full")), SHARED_FULL_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "app_spawn_shared_full")),
        APPSPAWN_SHARED_FULL_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "cms_gc")), CMS_GC);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "local_cc")), LOCAL_CC);
    if (Runtime::GetInstance()->IsHybridVm()) {
        EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "unified")), UNIFIED_GC);
    } else {
        EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "unified")), GC_TYPE_LAST);
    }
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, MakeGcString(thread, "invalid")), GC_TYPE_LAST);
    EXPECT_EQ(BuiltinsGc::StringToGcType(thread, JSTaggedValue(123)), GC_TYPE_LAST);
}

HWTEST_F_L0(BuiltinsGcTest, HeapSizeAndObjectQueries)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<GlobalEnv> env = instance->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);
    JSHandle<JSTaggedValue> objVal(obj);

    JSTaggedValue result = InvokeBuiltinsGc(thread, BuiltinsGc::GetFreeHeapSize, {});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeBuiltinsGc(thread, BuiltinsGc::GetReservedHeapSize, {});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeBuiltinsGc(thread, BuiltinsGc::GetUsedHeapSize, {});
    EXPECT_TRUE(result.IsNumber());

    result = InvokeBuiltinsGc(thread, BuiltinsGc::GetObjectAddress, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsNumber());
    result = InvokeBuiltinsGc(thread, BuiltinsGc::GetObjectSpaceType, {objVal.GetTaggedValue()});
    EXPECT_TRUE(result.IsNumber());
}

HWTEST_F_L0(BuiltinsGcTest, RegisterNativeAllocationAndFree)
{
    Heap *heap = const_cast<Heap *>(instance->GetHeap());
    size_t baseSize = heap->GetNativeBindingSize();

    JSTaggedValue result = InvokeBuiltinsGc(thread, BuiltinsGc::RegisterNativeAllocation,
        {JSTaggedValue(-1)});
    ExpectGcException(thread, result);
    EXPECT_EQ(heap->GetNativeBindingSize(), baseSize);

    result = InvokeBuiltinsGc(thread, BuiltinsGc::RegisterNativeAllocation, {JSTaggedValue(0)});
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_EQ(heap->GetNativeBindingSize(), baseSize);

    result = InvokeBuiltinsGc(thread, BuiltinsGc::RegisterNativeAllocation, {JSTaggedValue(64)});
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_EQ(heap->GetNativeBindingSize(), baseSize + 64);

    result = InvokeBuiltinsGc(thread, BuiltinsGc::RegisterNativeFree, {JSTaggedValue(-1)});
    ExpectGcException(thread, result);
    EXPECT_EQ(heap->GetNativeBindingSize(), baseSize + 64);

    result = InvokeBuiltinsGc(thread, BuiltinsGc::RegisterNativeFree, {JSTaggedValue(16)});
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_EQ(heap->GetNativeBindingSize(), baseSize + 48);

    result = InvokeBuiltinsGc(thread, BuiltinsGc::RegisterNativeFree, {JSTaggedValue(48)});
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_EQ(heap->GetNativeBindingSize(), baseSize);
}

HWTEST_F_L0(BuiltinsGcTest, WaitForFinishGCBranches)
{
    JSTaggedValue result = InvokeBuiltinsGc(thread, BuiltinsGc::WaitForFinishGC,
        {JSTaggedValue(0)});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeBuiltinsGc(thread, BuiltinsGc::WaitForFinishGC, {JSTaggedValue(-1)});
    EXPECT_TRUE(result.IsUndefined());

    result = InvokeBuiltinsGc(thread, BuiltinsGc::WaitForFinishGC, {JSTaggedValue(1)});
    EXPECT_TRUE(result.IsUndefined());
}

HWTEST_F_L0(BuiltinsGcTest, StartGCInvalidCauseAndNormalPaths)
{
    JSTaggedValue invalidCause = MakeGcString(thread, "invalid");

    JSTaggedValue result = InvokeBuiltinsGc(thread, BuiltinsGc::StartGC,
        {invalidCause, JSTaggedValue::Undefined(), JSTaggedValue::False()}, 10);
    ExpectGcException(thread, result);

    JSTaggedValue youngCause = MakeGcString(thread, "young");
    result = InvokeBuiltinsGc(thread, BuiltinsGc::StartGC,
        {youngCause, JSTaggedValue::Undefined(), JSTaggedValue::False()}, 10);
    EXPECT_TRUE(result.IsInt());
    EXPECT_EQ(result.GetInt(), 0);

    JSTaggedValue oldCause = MakeGcString(thread, "old");
    result = InvokeBuiltinsGc(thread, BuiltinsGc::StartGC,
        {oldCause, JSTaggedValue::Undefined(), JSTaggedValue::True()}, 10);
    EXPECT_TRUE(result.IsInt());
    EXPECT_EQ(result.GetInt(), 0);
}

HWTEST_F_L0(BuiltinsGcTest, AllocateArrayObjectBranches)
{
    JSTaggedValue badArg = MakeGcString(thread, "not-a-number");
    JSTaggedValue result = InvokeBuiltinsGc(thread, BuiltinsGc::AllocateArrayObject,
        {badArg});
    ExpectGcException(thread, result);

    result = InvokeBuiltinsGc(thread, BuiltinsGc::AllocateArrayObject,
        {JSTaggedValue(-1)});
    ExpectGcException(thread, result);

    result = InvokeBuiltinsGc(thread, BuiltinsGc::AllocateArrayObject,
        {JSTaggedValue(0)});
    ASSERT_TRUE(result.IsJSArray());
    {
        JSHandle<JSArray> array(thread, result);
        EXPECT_EQ(array->GetArrayLength(), 0U);
    }

    result = InvokeBuiltinsGc(thread, BuiltinsGc::AllocateArrayObject,
        {JSTaggedValue(64.0)});
    ASSERT_TRUE(result.IsJSArray());
    {
        JSHandle<JSArray> array(thread, result);
        EXPECT_TRUE(array->GetArrayLength() > 0U);
    }

    result = InvokeBuiltinsGc(thread, BuiltinsGc::AllocateArrayObject,
        {JSTaggedValue(64)});
    ASSERT_TRUE(result.IsJSArray());
    {
        JSHandle<JSArray> array(thread, result);
        EXPECT_TRUE(array->GetArrayLength() > 0U);
    }
}

static JSTaggedValue LazyCallbackGetter([[maybe_unused]] EcmaRuntimeCallInfo *argv)
{
    return JSTaggedValue::Undefined();
}

class BuiltinsLazyCallbackTest : public BaseTestWithScope<false> {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        options.SetEnableForceGC(false);
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        thread = instance->GetJSThread();
        instance->GetJSOptions().SetEnableForceGC(false);
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
        JSNApi::InitHybridVMEnv(instance);
    }

protected:
    static JSHandle<JSObject> NewLazyObject(JSThread *thread)
    {
        ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
        JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
        JSHandle<JSTaggedValue> objectFunc = env->GetObjectFunction();
        return factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);
    }

    static void SetDataProperty(JSThread *thread, const JSHandle<JSObject> &obj, const char *name)
    {
        ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
        JSHandle<JSTaggedValue> key = JSHandle<JSTaggedValue>::Cast(factory->NewFromUtf8ReadOnly(name));
        JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
        JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(obj), key, value);
    }

    static void SetAccessorProperty(JSThread *thread, const JSHandle<JSObject> &obj, const char *name)
    {
        ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
        JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
        JSHandle<JSTaggedValue> key = JSHandle<JSTaggedValue>::Cast(factory->NewFromUtf8ReadOnly(name));
        JSHandle<JSFunction> getter = factory->NewJSFunction(env, reinterpret_cast<void *>(LazyCallbackGetter));
        PropertyDescriptor desc(thread);
        desc.SetGetter(JSHandle<JSTaggedValue>::Cast(getter));
        EXPECT_TRUE(JSObject::DefineOwnProperty(thread, obj, key, desc));
    }

    static void ExpectNormalProperty(JSThread *thread, const JSHandle<JSObject> &obj, const char *name)
    {
        ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
        JSHandle<JSTaggedValue> key = JSHandle<JSTaggedValue>::Cast(factory->NewFromUtf8ReadOnly(name));
        PropertyDescriptor desc(thread);
        bool success = JSObject::GetOwnProperty(thread, obj, key, desc);
        EXPECT_TRUE(success);
        EXPECT_FALSE(desc.IsAccessorDescriptor());
    }

    static void MakeDictionaryMode(JSThread *thread, const JSHandle<JSObject> &obj)
    {
        [[maybe_unused]] JSHandle<NameDictionary> dict = JSObject::TransitionToDictionary(thread, obj);
        EXPECT_TRUE(obj->GetJSHClass()->IsDictionaryMode());
    }
};

HWTEST_F_L0(BuiltinsLazyCallbackTest, DateCallbackFastMode)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetAccessorProperty(thread, obj, "Date");
    JSTaggedValue result = BuiltinsLazyCallback::Date(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
    ExpectNormalProperty(thread, obj, "Date");
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, SetCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "Set");
    JSTaggedValue result = BuiltinsLazyCallback::Set(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, MapCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "Map");
    JSTaggedValue result = BuiltinsLazyCallback::Map(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, WeakMapCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "WeakMap");
    JSTaggedValue result = BuiltinsLazyCallback::WeakMap(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, WeakSetCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "WeakSet");
    JSTaggedValue result = BuiltinsLazyCallback::WeakSet(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, WeakRefCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "WeakRef");
    JSTaggedValue result = BuiltinsLazyCallback::WeakRef(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, FinalizationRegistryCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "FinalizationRegistry");
    JSTaggedValue result = BuiltinsLazyCallback::FinalizationRegistry(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, TypedArrayCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "TypedArray");
    JSTaggedValue result = BuiltinsLazyCallback::TypedArray(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, TypedArraySubclassCallbacks)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    EXPECT_TRUE(BuiltinsLazyCallback::Int8Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Uint8Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Uint8ClampedArray(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Int16Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Uint16Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Int32Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Uint32Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Float32Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Float64Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::BigInt64Array(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::BigUint64Array(thread, obj).IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, ArrayBufferCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "ArrayBuffer");
    JSTaggedValue result = BuiltinsLazyCallback::ArrayBuffer(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, DataViewCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "DataView");
    JSTaggedValue result = BuiltinsLazyCallback::DataView(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, SharedArrayBufferCallback)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "SharedArrayBuffer");
    JSTaggedValue result = BuiltinsLazyCallback::SharedArrayBuffer(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, ResetLazyInternalAttrDictionaryModeProperty)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetAccessorProperty(thread, obj, "Date");
    MakeDictionaryMode(thread, obj);
    JSTaggedValue result = BuiltinsLazyCallback::Date(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
    ExpectNormalProperty(thread, obj, "Date");
}

HWTEST_F_L0(BuiltinsLazyCallbackTest, ResetLazyInternalAttrDictionaryModeMissingProperty)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    SetDataProperty(thread, obj, "other");
    MakeDictionaryMode(thread, obj);
    JSTaggedValue result = BuiltinsLazyCallback::Date(thread, obj);
    EXPECT_TRUE(result.IsJSFunction());
}

#ifdef ARK_SUPPORT_INTL
HWTEST_F_L0(BuiltinsLazyCallbackTest, IntlCallbacks)
{
    JSHandle<JSObject> obj = NewLazyObject(thread);
    EXPECT_TRUE(BuiltinsLazyCallback::Locale(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::DateTimeFormat(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::NumberFormat(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::RelativeTimeFormat(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Collator(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::PluralRules(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::DisplayNames(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Segmenter(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::Segments(thread, obj).IsJSFunction());
    EXPECT_TRUE(BuiltinsLazyCallback::ListFormat(thread, obj).IsJSFunction());
}
#endif

}  // namespace panda::test
