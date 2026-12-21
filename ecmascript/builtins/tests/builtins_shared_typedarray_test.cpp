/*
 * Copyright (c) 2021-2024 Huawei Device Co., Ltd.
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
#include <string>
#include <vector>

#include "ecmascript/builtins/builtins_shared_typedarray.h"

#include "ecmascript/builtins/builtins_typedarray.h"
#include "ecmascript/ecma_runtime_call_info.h"
#include "ecmascript/ecma_string-inl.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_arraybuffer.h"
#include "ecmascript/js_handle.h"
#include "ecmascript/js_tagged_value_wrapper.h"
#include "ecmascript/ecma_string.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_array.h"
#include "ecmascript/js_array_iterator.h"

#include "ecmascript/js_handle.h"
#include "ecmascript/js_hclass.h"
#include "ecmascript/js_object-inl.h"
#include "ecmascript/js_tagged_value_wrapper-inl.h"
#include "ecmascript/js_tagged_value_wrapper.h"
#include "ecmascript/js_thread.h"

#include "ecmascript/object_factory.h"
#include "ecmascript/object_operator.h"
#include "ecmascript/shared_objects/js_sendable_arraybuffer.h"
#include "ecmascript/tests/test_helper.h"
#include "builtin_test_util.h"

using namespace panda::ecmascript;
using namespace panda::ecmascript::builtins;

namespace panda::test {

class BuiltinsSharedTypedArrayTest : public BaseTestWithScope<false> {
    public:
    class TestClass : public base::BuiltinsBase {
    public:

        static JSTaggedValue TestReduceRightFunc(EcmaRuntimeCallInfo *argv)
        {
            int accumulator = GetCallArg(argv, 0)->GetInt();
            accumulator = accumulator + GetCallArg(argv, 1)->GetInt();
            return BuiltinsBase::GetTaggedInt(accumulator);
        }
    };
};

JSHandle<JSFunction> GetSharedTypedArrayFunctionByType(JSThread *thread, DataViewType type)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    switch (type) {
        case DataViewType::INT8:
            return JSHandle<JSFunction>(env->GetSharedInt8ArrayFunction());
        case DataViewType::UINT8:
            return JSHandle<JSFunction>(env->GetSharedUint8ArrayFunction());
        case DataViewType::UINT8_CLAMPED:
            return JSHandle<JSFunction>(env->GetSharedUint8ClampedArrayFunction());
        case DataViewType::INT16:
            return JSHandle<JSFunction>(env->GetSharedInt16ArrayFunction());
        case DataViewType::UINT16:
            return JSHandle<JSFunction>(env->GetSharedUint16ArrayFunction());
        case DataViewType::INT32:
            return JSHandle<JSFunction>(env->GetSharedInt32ArrayFunction());
        case DataViewType::UINT32:
            return JSHandle<JSFunction>(env->GetSharedUint32ArrayFunction());
        case DataViewType::FLOAT32:
            return JSHandle<JSFunction>(env->GetSharedFloat32ArrayFunction());
        case DataViewType::FLOAT64:
            return JSHandle<JSFunction>(env->GetSharedFloat64ArrayFunction());
        case DataViewType::BIGINT64:
            return JSHandle<JSFunction>(env->GetSharedBigInt64ArrayFunction());
        case DataViewType::BIGUINT64:
            return JSHandle<JSFunction>(env->GetSharedBigUint64ArrayFunction());
        default:
            UNREACHABLE();
    }
}

JSTaggedValue CreateSharedTypedArrayWithLength(JSThread *thread, DataViewType type, uint32_t length)
{
    JSHandle<JSFunction> typedArrayFunc = GetSharedTypedArrayFunctionByType(thread, type);
    JSHandle<JSObject> globalObject(thread, thread->GetEcmaVM()->GetGlobalEnv()->GetGlobalObject());
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, typedArrayFunc.GetTaggedValue(), 6);
    ecmaRuntimeCallInfo->SetFunction(typedArrayFunc.GetTaggedValue());
    ecmaRuntimeCallInfo->SetThis(globalObject.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, JSTaggedValue(length));

    auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = JSTaggedValue::Undefined();
    switch (type) {
        case DataViewType::INT8:
            result = BuiltinsSharedTypedArray::Int8ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::UINT8:
            result = BuiltinsSharedTypedArray::Uint8ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::UINT8_CLAMPED:
            result = BuiltinsSharedTypedArray::Uint8ClampedArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::INT16:
            result = BuiltinsSharedTypedArray::Int16ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::UINT16:
            result = BuiltinsSharedTypedArray::Uint16ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::INT32:
            result = BuiltinsSharedTypedArray::Int32ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::UINT32:
            result = BuiltinsSharedTypedArray::Uint32ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::FLOAT32:
            result = BuiltinsSharedTypedArray::Float32ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::FLOAT64:
            result = BuiltinsSharedTypedArray::Float64ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::BIGINT64:
            result = BuiltinsSharedTypedArray::BigInt64ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        case DataViewType::BIGUINT64:
            result = BuiltinsSharedTypedArray::BigUint64ArrayConstructor(ecmaRuntimeCallInfo);
            break;
        default:
            UNREACHABLE();
    }
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, TypedArrayBaseConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*typed_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::TypedArrayBaseConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ToStringTagByContentType_Test1)
{
    std::array<DataViewType, 11> types = {
        DataViewType::INT8, DataViewType::UINT8, DataViewType::UINT8_CLAMPED, DataViewType::INT16,
        DataViewType::UINT16, DataViewType::INT32, DataViewType::UINT32, DataViewType::FLOAT32,
        DataViewType::FLOAT64, DataViewType::BIGINT64, DataViewType::BIGUINT64
    };

    for (auto type : types) {
        JSTaggedValue typedArray = CreateSharedTypedArrayWithLength(thread, type, 2);
        ASSERT_TRUE(typedArray.IsSharedTypedArray());
        EXPECT_EQ(JSSharedTypedArray::Cast(typedArray.GetTaggedObject())->GetContentType(), type);

        auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
        argv->SetFunction(JSTaggedValue::Undefined());
        argv->SetThis(typedArray);

        auto prev = TestHelper::SetupFrame(thread, argv);
        JSTaggedValue result = BuiltinsSharedTypedArray::ToStringTag(argv);
        TestHelper::TearDownFrame(thread, prev);

        ASSERT_TRUE(result.IsString());
        EXPECT_TRUE(JSTaggedValue::SameValue(thread, JSHandle<JSTaggedValue>(thread, result),
            JSHandle<JSTaggedValue>(thread, thread->GetEcmaVM()->GetSharedTypedArrayName(static_cast<uint8_t>(type)))));
    }
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Int8ArrayConstructor1_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> int8_array(env->GetInt8ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*int8_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*int8_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Int8ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}


// Scenario2: Test when argv is not nullptr then Uint8ArrayConstructor returns not nullptr.
HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Uint8ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> uint8_array(env->GetUint8ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*uint8_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*uint8_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Uint8ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Uint8ClampedArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> int8c_array(env->GetUint8ClampedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*int8c_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*int8c_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Uint8ClampedArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Int16ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> int16_array(env->GetInt16ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*int16_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*int16_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Int16ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Uint16ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> uint16_array(env->GetUint16ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*uint16_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*uint16_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Uint16ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Int32ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> int32_array(env->GetInt32ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*int32_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*int32_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Int32ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Uint32ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> uint32_array(env->GetUint32ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*uint32_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*uint32_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Uint32ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Float32ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> float32_array(env->GetFloat32ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*float32_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*float32_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Float32ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Float64ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> float64_array(env->GetFloat64ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*float64_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*float64_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Float64ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, BigInt64ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> bigint64_array(env->GetBigInt64ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*bigint64_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*bigint64_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::BigInt64ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, BigUint64ArrayConstructor_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> biguint64_array(env->GetBigUint64ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*biguint64_array), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue(*biguint64_array));
    ecmaRuntimeCallInfo1->SetThis(JSTaggedValue(*globalObject));
    ecmaRuntimeCallInfo1->SetCallArg(0, jsarray.GetTaggedValue());
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::BigUint64ArrayConstructor(ecmaRuntimeCallInfo1);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Of_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Of(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Of_Test2)
{
    auto ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> env = ecmaVM->GetGlobalEnv();
    JSHandle<JSFunction> array(env->GetSharedInt8ArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());

    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, array.GetTaggedValue(), 10);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(array.GetTaggedValue());
    ecmaRuntimeCallInfo1->SetCallArg(0, JSTaggedValue(static_cast<int32_t>(1)));
    ecmaRuntimeCallInfo1->SetCallArg(1, JSTaggedValue(static_cast<int32_t>(2)));
    ecmaRuntimeCallInfo1->SetCallArg(2, JSTaggedValue(static_cast<int32_t>(3)));

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::Of(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev);

    EXPECT_TRUE(result.IsJSSharedInt8Array());
    JSHandle<JSTaggedValue> resultArr = JSHandle<JSTaggedValue>(thread, result);
    EXPECT_EQ(JSSharedTypedArray::GetProperty(thread, resultArr, 0).GetValue()->GetInt(), 1);
    EXPECT_EQ(JSSharedTypedArray::GetProperty(thread, resultArr, 1).GetValue()->GetInt(), 2);
    EXPECT_EQ(JSSharedTypedArray::GetProperty(thread, resultArr, 2).GetValue()->GetInt(), 3);
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Species_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Species(argv);
    ASSERT_TRUE(result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, GetBuffer_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::GetBuffer(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, GetByteLength_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::GetByteLength(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, GetByteOffset_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::GetByteOffset(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, CopyWithin_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::CopyWithin(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Entries_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Entries(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Every_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Every(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Fill_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Fill(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Filter_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Filter(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Find_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Find(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, FindIndex_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::FindIndex(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ForEach_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::ForEach(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, IndexOf_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::IndexOf(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, LastIndexOf_One)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));

    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);

    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::LastIndexOf(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, LastIndexOf_Two)
{
    auto ecmaVM = thread->GetEcmaVM();
    ObjectFactory *factory = ecmaVM->GetFactory();

    JSHandle<TaggedArray> array(factory->NewSTaggedArray(3));
    array->Set(thread, 0, JSTaggedValue(1));
    array->Set(thread, 1, JSTaggedValue(2));
    array->Set(thread, 2, JSTaggedValue(3));

    JSHandle<JSTaggedValue> obj = JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateSharedTypedArray(thread, array));

    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(obj.GetTaggedValue());
    ecmaRuntimeCallInfo1->SetCallArg(0, JSTaggedValue(2));
    // find valid index 1
    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::LastIndexOf(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(1).GetRawData());

    // find invalid index -1
    ecmaRuntimeCallInfo1->SetCallArg(0, JSTaggedValue(5));
    prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    result = BuiltinsSharedTypedArray::LastIndexOf(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(-1).GetRawData());

    auto ecmaRuntimeCallInfo2 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 8);
    ecmaRuntimeCallInfo2->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo2->SetThis(obj.GetTaggedValue());
    // find valid index
    ecmaRuntimeCallInfo2->SetCallArg(0, JSTaggedValue(1));
    ecmaRuntimeCallInfo2->SetCallArg(1, JSTaggedValue(2));
    prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo2);
    result = BuiltinsSharedTypedArray::LastIndexOf(ecmaRuntimeCallInfo2);
    TestHelper::TearDownFrame(thread, prev);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(0).GetRawData());

    // find valid index
    ecmaRuntimeCallInfo2->SetCallArg(0, JSTaggedValue(3));
    ecmaRuntimeCallInfo2->SetCallArg(1, JSTaggedValue(1));
    prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo2);
    result = BuiltinsSharedTypedArray::LastIndexOf(ecmaRuntimeCallInfo2);
    TestHelper::TearDownFrame(thread, prev);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(-1).GetRawData());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Join_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Join(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Keys_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Keys(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, GetLength_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::GetLength(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Map_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Map(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Reduce_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Reduce(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ReduceRight_One)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));

    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);

    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::ReduceRight(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ReduceRight_Two)
{
    auto ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> env = ecmaVM->GetGlobalEnv();
    ObjectFactory *factory = ecmaVM->GetFactory();

    JSHandle<TaggedArray> array(factory->NewSTaggedArray(3));
    array->Set(thread, 0, JSTaggedValue(1));
    array->Set(thread, 1, JSTaggedValue(2));
    array->Set(thread, 2, JSTaggedValue(3));

    JSHandle<JSTaggedValue> obj = JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateSharedTypedArray(thread, array));

    JSHandle<JSFunction> func = factory->NewJSFunction(env, reinterpret_cast<void *>(TestClass::TestReduceRightFunc));

    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 8);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(obj.GetTaggedValue());
    ecmaRuntimeCallInfo1->SetCallArg(0, func.GetTaggedValue());
    // set initial value to 10
    ecmaRuntimeCallInfo1->SetCallArg(1, JSTaggedValue(static_cast<int32_t>(10)));

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::ReduceRight(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(16).GetRawData());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ReduceRight_Three)
{
    auto ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> env = ecmaVM->GetGlobalEnv();
    ObjectFactory *factory = ecmaVM->GetFactory();

    JSHandle<TaggedArray> array(factory->NewSTaggedArray(3));
    array->Set(thread, 0, JSTaggedValue(1));
    array->Set(thread, 1, JSTaggedValue(2));
    array->Set(thread, 2, JSTaggedValue(3));

    JSHandle<JSTaggedValue> obj = JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateSharedTypedArray(thread, array));

    JSHandle<JSFunction> func = factory->NewJSFunction(env, reinterpret_cast<void *>(TestClass::TestReduceRightFunc));
    // no initial value
    auto ecmaRuntimeCallInfo1 = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    ecmaRuntimeCallInfo1->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo1->SetThis(obj.GetTaggedValue());
    ecmaRuntimeCallInfo1->SetCallArg(0, func.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo1);
    JSTaggedValue result = BuiltinsSharedTypedArray::ReduceRight(ecmaRuntimeCallInfo1);
    TestHelper::TearDownFrame(thread, prev);
    ASSERT_EQ(result.GetRawData(), JSTaggedValue(6).GetRawData());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Reverse_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Reverse(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Set_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Set(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Slice_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Slice(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Some_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Some(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Sort_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Sort(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Subarray_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Subarray(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ToString_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::ToLocaleString(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ToString_Test2)
{
    auto ecmaVM = thread->GetEcmaVM();
    ObjectFactory *factory = ecmaVM->GetFactory();

    JSHandle<TaggedArray> array(factory->NewSTaggedArray(3));
    array->Set(thread, 0, JSTaggedValue(1));
    array->Set(thread, 1, JSTaggedValue(2));
    array->Set(thread, 2, JSTaggedValue(3));

    JSHandle<JSTaggedValue> obj = JSHandle<JSTaggedValue>(thread, BuiltTestUtil::CreateSharedTypedArray(thread, array));

    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(obj.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsSharedTypedArray::ToString(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);
    JSHandle<EcmaString> resultHandle(thread, reinterpret_cast<EcmaString *>(result.GetRawData()));

    JSHandle<EcmaString> str = thread->GetEcmaVM()->GetFactory()->NewFromASCII("1,2,3");
    ASSERT_EQ(EcmaStringAccessor::Compare(instance, resultHandle, str), 0);
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Values_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Values(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ToStringTag_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::ToStringTag(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, At_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::At(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, Includes_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::Includes(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, From_Test1)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> array(factory->NewTaggedArray(2));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(thread, JSTaggedValue(2));
    
    array->Set(thread, 0, val0);
    array->Set(thread, 1, val1);
    
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, array));
    JSHandle<JSFunction> typed_array(env->GetTypedArrayFunction());
    JSHandle<JSObject> globalObject(thread, env->GetGlobalObject());
    auto argv = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*typed_array), 6);
    argv->SetFunction(JSTaggedValue(*typed_array));
    argv->SetThis(JSTaggedValue(*globalObject));
    argv->SetCallArg(0, jsarray.GetTaggedValue());
    JSTaggedValue result = BuiltinsSharedTypedArray::From(argv);
    ASSERT_TRUE(!result.IsECMAObject());
}

namespace {
using SharedTypedArrayBuiltin = JSTaggedValue (*)(EcmaRuntimeCallInfo *);

JSTaggedValue CallSharedBuiltin(JSThread *thread, SharedTypedArrayBuiltin fn,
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

static JSTaggedValue DispatchSharedConstructor(DataViewType type, EcmaRuntimeCallInfo *info)
{
    switch (type) {
        case DataViewType::INT8:
            return BuiltinsSharedTypedArray::Int8ArrayConstructor(info);
        case DataViewType::UINT8:
            return BuiltinsSharedTypedArray::Uint8ArrayConstructor(info);
        case DataViewType::UINT8_CLAMPED:
            return BuiltinsSharedTypedArray::Uint8ClampedArrayConstructor(info);
        case DataViewType::INT16:
            return BuiltinsSharedTypedArray::Int16ArrayConstructor(info);
        case DataViewType::UINT16:
            return BuiltinsSharedTypedArray::Uint16ArrayConstructor(info);
        case DataViewType::INT32:
            return BuiltinsSharedTypedArray::Int32ArrayConstructor(info);
        case DataViewType::UINT32:
            return BuiltinsSharedTypedArray::Uint32ArrayConstructor(info);
        case DataViewType::FLOAT32:
            return BuiltinsSharedTypedArray::Float32ArrayConstructor(info);
        case DataViewType::FLOAT64:
            return BuiltinsSharedTypedArray::Float64ArrayConstructor(info);
        case DataViewType::BIGINT64:
            return BuiltinsSharedTypedArray::BigInt64ArrayConstructor(info);
        case DataViewType::BIGUINT64:
            return BuiltinsSharedTypedArray::BigUint64ArrayConstructor(info);
        default:
            UNREACHABLE();
    }
}

JSTaggedValue CallSharedConstructor(JSThread *thread, DataViewType type,
                                    const std::vector<JSTaggedValue> &args)
{
    JSHandle<JSFunction> constructor = GetSharedTypedArrayFunctionByType(thread, type);
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, constructor.GetTaggedValue(),
        static_cast<uint32_t>((args.size() + 2) * 2));
    info->SetFunction(constructor.GetTaggedValue());
    info->SetThis(JSTaggedValue::Undefined());
    for (size_t i = 0; i < args.size(); i++) {
        info->SetCallArg(static_cast<uint32_t>(i), args[i]);
    }
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = DispatchSharedConstructor(type, info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

void ExpectSharedException(JSThread *thread, JSTaggedValue result)
{
    EXPECT_TRUE(result.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

JSTaggedValue CreateSharedArrayFromValues(JSThread *thread, DataViewType type,
                                          const std::vector<JSTaggedValue> &values)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> elements(factory->NewSTaggedArray(values.size()));
    for (size_t i = 0; i < values.size(); i++) {
        elements->Set(thread, static_cast<uint32_t>(i), values[i]);
    }
    JSHandle<JSTaggedValue> sharedArray(JSSharedArray::CreateArrayFromList(thread, elements));
    return CallSharedConstructor(thread, type, {sharedArray.GetTaggedValue()});
}

JSTaggedValue CreateSharedArrayFromBuffer(JSThread *thread, DataViewType type,
                                          uint32_t byteLength, uint32_t offset, uint32_t length)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSSendableArrayBuffer> buffer = factory->NewJSSendableArrayBuffer(byteLength);
    return CallSharedConstructor(thread, type,
        {buffer.GetTaggedValue(), JSTaggedValue(static_cast<int32_t>(offset)),
        JSTaggedValue(static_cast<int32_t>(length))});
}

JSTaggedValue CreateNormalInt32TypedArray(JSThread *thread, const std::vector<JSTaggedValue> &values)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> elements(factory->NewTaggedArray(values.size()));
    for (size_t i = 0; i < values.size(); i++) {
        elements->Set(thread, static_cast<uint32_t>(i), values[i]);
    }
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, elements));
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> constructor(env->GetInt32ArrayFunction());
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, constructor.GetTaggedValue(), 6);
    info->SetFunction(constructor.GetTaggedValue());
    info->SetThis(JSTaggedValue::Undefined());
    info->SetCallArg(0, jsarray.GetTaggedValue());
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = BuiltinsTypedArray::Int32ArrayConstructor(info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

int32_t GetSharedIntElement(JSThread *thread, const JSHandle<JSTaggedValue> &array, uint32_t index)
{
    return JSSharedTypedArray::GetProperty(thread, array, index).GetValue()->GetInt();
}

JSTaggedValue CreateSharedString(JSThread *thread, const std::u16string &value)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    if (value.empty()) {
        return factory->NewFromASCII("").GetTaggedValue();
    }
    return factory->NewFromUtf16Literal(reinterpret_cast<const uint16_t *>(value.data()),
        value.size()).GetTaggedValue();
}

void ExpectSharedString(JSThread *thread, JSTaggedValue value, const std::u16string &expected)
{
    ASSERT_TRUE(value.IsString());
    JSHandle<EcmaString> str(thread, value);
    auto accessor = EcmaStringAccessor(str);
    ASSERT_EQ(accessor.GetLength(), expected.size());
    for (uint32_t i = 0; i < expected.size(); i++) {
        EXPECT_EQ(accessor.Get(thread, i), expected[i]);
    }
}

constexpr int32_t SHARED_CALLBACK_DOUBLE_FACTOR = 2;

JSTaggedValue SharedCallbackDouble(EcmaRuntimeCallInfo *argv)
{
    int32_t value = base::BuiltinsBase::GetCallArg(argv, 0)->GetInt();
    return base::BuiltinsBase::GetTaggedInt(value * SHARED_CALLBACK_DOUBLE_FACTOR);
}

JSTaggedValue SharedCallbackSum(EcmaRuntimeCallInfo *argv)
{
    int32_t accumulator = base::BuiltinsBase::GetCallArg(argv, 0)->GetInt();
    int32_t value = base::BuiltinsBase::GetCallArg(argv, 1)->GetInt();
    return base::BuiltinsBase::GetTaggedInt(accumulator + value);
}

constexpr int32_t SHARED_CALLBACK_EVEN_DIVISOR = 2;

JSTaggedValue SharedCallbackEven(EcmaRuntimeCallInfo *argv)
{
    int32_t value = base::BuiltinsBase::GetCallArg(argv, 0)->GetInt();
    return JSTaggedValue((value % SHARED_CALLBACK_EVEN_DIVISOR) == 0);
}

constexpr int32_t SHARED_CALLBACK_GREATER_THAN_THRESHOLD = 2;

JSTaggedValue SharedCallbackGreaterThanTwo(EcmaRuntimeCallInfo *argv)
{
    int32_t value = base::BuiltinsBase::GetCallArg(argv, 0)->GetInt();
    return JSTaggedValue(value > SHARED_CALLBACK_GREATER_THAN_THRESHOLD);
}

JSTaggedValue SharedCallbackPositive(EcmaRuntimeCallInfo *argv)
{
    int32_t value = base::BuiltinsBase::GetCallArg(argv, 0)->GetInt();
    return JSTaggedValue(value > 0);
}

JSTaggedValue SharedCallbackNoop(EcmaRuntimeCallInfo *argv)
{
    (void)argv;
    return JSTaggedValue::Undefined();
}

JSTaggedValue SharedCallbackCompare(EcmaRuntimeCallInfo *argv)
{
    int32_t left = base::BuiltinsBase::GetCallArg(argv, 0)->GetInt();
    int32_t right = base::BuiltinsBase::GetCallArg(argv, 1)->GetInt();
    return base::BuiltinsBase::GetTaggedInt(left - right);
}

JSHandle<JSFunction> MakeSharedCallback(JSThread *thread, void *func)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    return thread->GetEcmaVM()->GetFactory()->NewJSFunction(env, func);
}
}  // namespace

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ConstructorAndFromValidBranches)
{
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    info->SetFunction(JSTaggedValue::Undefined());
    info->SetThis(JSTaggedValue::Undefined());
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = BuiltinsSharedTypedArray::Int32ArrayConstructor(info);
    TestHelper::TearDownFrame(thread, prev);
    ExpectSharedException(thread, result);

    JSHandle<JSTaggedValue> zeroArray(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {JSTaggedValue::Undefined()}));
    ASSERT_TRUE(zeroArray->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(zeroArray->GetTaggedObject())->GetArrayLength(), 0U);

    JSHandle<JSTaggedValue> fromArray(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3)}));
    ASSERT_TRUE(fromArray->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(fromArray->GetTaggedObject())->GetArrayLength(), 3U);
    EXPECT_EQ(GetSharedIntElement(thread, fromArray, 0), 1);
    EXPECT_EQ(GetSharedIntElement(thread, fromArray, 2), 3);

    JSHandle<JSTaggedValue> fromBuffer(thread, CreateSharedArrayFromBuffer(thread, DataViewType::INT32, 16, 4, 2));
    ASSERT_TRUE(fromBuffer->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(fromBuffer->GetTaggedObject())->GetArrayLength(), 2U);
    EXPECT_EQ(JSSharedTypedArray::Cast(fromBuffer->GetTaggedObject())->GetByteOffset(), 4U);
    EXPECT_EQ(JSSharedTypedArray::Cast(fromBuffer->GetTaggedObject())->GetByteLength(), 8U);
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ConstructorInvalidAndFromBranches)
{
    ExpectSharedException(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {BuiltTestUtil::CreateBuiltinsArrayBuffer(thread, 16)}));
    ExpectSharedException(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {BuiltTestUtil::CreateBuiltinsSharedArrayBuffer(thread, 16)}));

    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSSendableArrayBuffer> sendable = factory->NewJSSendableArrayBuffer(16);
    ExpectSharedException(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {sendable.GetTaggedValue(), JSTaggedValue(1), JSTaggedValue(2)}));
    ExpectSharedException(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {sendable.GetTaggedValue(), JSTaggedValue(4), JSTaggedValue(5)}));
    JSHandle<JSTaggedValue> sameTypeSource(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(5), JSTaggedValue(6)}));
    JSHandle<JSTaggedValue> sameTypeCopy(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {sameTypeSource.GetTaggedValue()}));
    ASSERT_TRUE(sameTypeCopy->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, sameTypeCopy, 1), 6);
    JSHandle<JSTaggedValue> differentTypeCopy(thread, CallSharedConstructor(thread, DataViewType::FLOAT64,
        {sameTypeSource.GetTaggedValue()}));
    ASSERT_TRUE(differentTypeCopy->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(differentTypeCopy->GetTaggedObject())->GetArrayLength(), 2U);

    JSHandle<JSTaggedValue> normalSource(thread,
        CreateNormalInt32TypedArray(thread, {JSTaggedValue(7), JSTaggedValue(8)}));
    JSHandle<JSTaggedValue> fromNormal(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {normalSource.GetTaggedValue()}));
    ASSERT_TRUE(fromNormal->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, fromNormal, 0), 7);
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, FromValidAndInvalidBranches)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSFunction> sharedCtor = GetSharedTypedArrayFunctionByType(thread, DataViewType::INT32);
    JSHandle<TaggedArray> elements(factory->NewTaggedArray(3));
    elements->Set(thread, 0, JSTaggedValue(4));
    elements->Set(thread, 1, JSTaggedValue(5));
    elements->Set(thread, 2, JSTaggedValue(6));
    JSHandle<JSTaggedValue> jsarray(JSArray::CreateArrayFromList(thread, elements));
    JSHandle<JSTaggedValue> fromResult(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::From,
        sharedCtor.GetTaggedValue(), {jsarray.GetTaggedValue()}));
    ASSERT_TRUE(fromResult->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, fromResult, 2), 6);

    JSHandle<JSTaggedValue> sharedString(thread, CreateSharedString(thread, u"ab"));
    JSHandle<JSTaggedValue> fromString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::From,
        sharedCtor.GetTaggedValue(), {sharedString.GetTaggedValue()}));
    ASSERT_TRUE(fromString->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(fromString->GetTaggedObject())->GetArrayLength(), 2U);

    JSHandle<JSFunction> doubleFunc = MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackDouble));
    JSHandle<TaggedArray> mappedElements(factory->NewTaggedArray(2));
    mappedElements->Set(thread, 0, JSTaggedValue(1));
    mappedElements->Set(thread, 1, JSTaggedValue(2));
    JSHandle<JSTaggedValue> mappedArray(JSArray::CreateArrayFromList(thread, mappedElements));
    JSHandle<JSTaggedValue> mappedResult(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::From,
        sharedCtor.GetTaggedValue(), {mappedArray.GetTaggedValue(), doubleFunc.GetTaggedValue()}));
    ASSERT_TRUE(mappedResult->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, mappedResult, 0), 2);
    EXPECT_EQ(GetSharedIntElement(thread, mappedResult, 1), 4);

    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::From,
        sharedCtor.GetTaggedValue(), {jsarray.GetTaggedValue(), JSTaggedValue(1)}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::From,
        sharedCtor.GetTaggedValue(), {JSTaggedValue::Null()}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, GettersIteratorsAndAtBranches)
{
    JSHandle<JSTaggedValue> array(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    ASSERT_TRUE(array->IsSharedTypedArray());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::GetByteLength,
        array.GetTaggedValue(), {}).GetNumber(), 12);
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::GetByteOffset,
        array.GetTaggedValue(), {}).GetNumber(), 0);
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::GetLength,
        array.GetTaggedValue(), {}).GetNumber(), 3);
    JSTaggedValue bufferValue = CallSharedBuiltin(thread, BuiltinsSharedTypedArray::GetBuffer,
        array.GetTaggedValue(), {});
    ASSERT_TRUE(bufferValue.IsSendableArrayBuffer());
    JSHandle<JSSendableArrayBuffer> offHeapBuffer(thread, JSSendableArrayBuffer::Cast(bufferValue.GetTaggedObject()));
    EXPECT_EQ(offHeapBuffer->GetArrayBufferByteLength(), 12U);

    JSHandle<JSTaggedValue> offsetArray(thread, CreateSharedArrayFromBuffer(thread, DataViewType::INT32, 16, 4, 2));
    ASSERT_TRUE(offsetArray->IsSharedTypedArray());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::GetByteOffset,
        offsetArray.GetTaggedValue(), {}).GetNumber(), 4);
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::GetByteLength,
        offsetArray.GetTaggedValue(), {}).GetNumber(), 8);
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::GetLength,
        offsetArray.GetTaggedValue(), {}).GetNumber(), 2);

    for (SharedTypedArrayBuiltin getter : {BuiltinsSharedTypedArray::GetBuffer,
        BuiltinsSharedTypedArray::GetByteLength, BuiltinsSharedTypedArray::GetByteOffset,
        BuiltinsSharedTypedArray::GetLength, BuiltinsSharedTypedArray::Subarray}) {
        ExpectSharedException(thread, CallSharedBuiltin(thread, getter, JSTaggedValue::Undefined(), {}));
    }

    EXPECT_TRUE(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Entries, array.GetTaggedValue(), {})
        .IsJSSharedArrayIterator());
    EXPECT_TRUE(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Keys, array.GetTaggedValue(), {})
        .IsJSSharedArrayIterator());
    EXPECT_TRUE(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Values, array.GetTaggedValue(), {})
        .IsJSSharedArrayIterator());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::ToStringTag,
        JSTaggedValue::Undefined(), {}), JSTaggedValue::Undefined());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::At, array.GetTaggedValue(),
        {JSTaggedValue(0)}), JSTaggedValue(2));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::At, array.GetTaggedValue(),
        {JSTaggedValue(-1)}), JSTaggedValue(4));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::At, array.GetTaggedValue(),
        {JSTaggedValue(3)}), JSTaggedValue::Undefined());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::At, array.GetTaggedValue(),
        {JSTaggedValue(-4)}), JSTaggedValue::Undefined());
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::At, array.GetTaggedValue(),
        {JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, SubarrayBranches)
{
    JSHandle<JSTaggedValue> fourValues(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    JSHandle<JSTaggedValue> subarray(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Subarray,
        fourValues.GetTaggedValue(), {}));
    ASSERT_TRUE(subarray->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(subarray->GetTaggedObject())->GetArrayLength(), 4U);
    JSHandle<JSTaggedValue> subarrayMiddle(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Subarray,
        fourValues.GetTaggedValue(), {JSTaggedValue(1), JSTaggedValue(-1)}));
    ASSERT_TRUE(subarrayMiddle->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(subarrayMiddle->GetTaggedObject())->GetArrayLength(), 2U);
    EXPECT_EQ(JSSharedTypedArray::Cast(subarrayMiddle->GetTaggedObject())->GetByteOffset(), 4U);
    EXPECT_EQ(GetSharedIntElement(thread, subarrayMiddle, 0), 2);
    EXPECT_EQ(GetSharedIntElement(thread, subarrayMiddle, 1), 3);
    JSHandle<JSTaggedValue> subarrayTail(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Subarray,
        fourValues.GetTaggedValue(), {JSTaggedValue(-2)}));
    ASSERT_TRUE(subarrayTail->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, subarrayTail, 0), 3);
    JSHandle<JSTaggedValue> subarrayClamped(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Subarray,
        fourValues.GetTaggedValue(), {JSTaggedValue(-10), JSTaggedValue(10)}));
    ASSERT_TRUE(subarrayClamped->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(subarrayClamped->GetTaggedObject())->GetArrayLength(), 4U);
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Subarray,
        fourValues.GetTaggedValue(), {JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Subarray,
        fourValues.GetTaggedValue(),
        {JSTaggedValue(0), JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ArrayDelegatingSearchAndCallbackBranches)
{
    JSHandle<JSFunction> greaterTwoFunc =
        MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackGreaterThanTwo));
    JSHandle<JSFunction> positiveFunc = MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackPositive));
    JSHandle<JSFunction> noopFunc = MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackNoop));
    JSHandle<JSTaggedValue> array(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    ASSERT_TRUE(array->IsSharedTypedArray());

    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Includes, array.GetTaggedValue(),
        {JSTaggedValue(2)}), JSTaggedValue::True());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Includes, array.GetTaggedValue(),
        {JSTaggedValue(9)}), JSTaggedValue::False());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::IndexOf, array.GetTaggedValue(),
        {JSTaggedValue(3)}), JSTaggedValue(2));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::LastIndexOf, array.GetTaggedValue(),
        {JSTaggedValue(1)}), JSTaggedValue(0));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Find, array.GetTaggedValue(),
        {greaterTwoFunc.GetTaggedValue()}), JSTaggedValue(3));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::FindIndex, array.GetTaggedValue(),
        {greaterTwoFunc.GetTaggedValue()}).GetNumber(), 2);
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Every, array.GetTaggedValue(),
        {positiveFunc.GetTaggedValue()}), JSTaggedValue::True());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Every, array.GetTaggedValue(),
        {greaterTwoFunc.GetTaggedValue()}), JSTaggedValue::False());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Some, array.GetTaggedValue(),
        {greaterTwoFunc.GetTaggedValue()}), JSTaggedValue::True());
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Some,
        array.GetTaggedValue(), {JSTaggedValue(1)}));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::ForEach, array.GetTaggedValue(),
        {noopFunc.GetTaggedValue()}), JSTaggedValue::Undefined());
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::ForEach,
        array.GetTaggedValue(), {JSTaggedValue(1)}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ArrayDelegatingFilterMapAndReduceBranches)
{
    JSHandle<JSFunction> doubleFunc = MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackDouble));
    JSHandle<JSFunction> sumFunc = MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackSum));
    JSHandle<JSFunction> evenFunc = MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackEven));
    JSHandle<JSTaggedValue> array(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    ASSERT_TRUE(array->IsSharedTypedArray());

    JSHandle<JSTaggedValue> filtered(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Filter,
        array.GetTaggedValue(), {evenFunc.GetTaggedValue()}));
    ASSERT_TRUE(filtered->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(filtered->GetTaggedObject())->GetArrayLength(), 2U);
    EXPECT_EQ(GetSharedIntElement(thread, filtered, 0), 2);
    EXPECT_EQ(GetSharedIntElement(thread, filtered, 1), 4);
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Filter,
        array.GetTaggedValue(), {JSTaggedValue(1)}));

    JSHandle<JSTaggedValue> mapped(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Map,
        array.GetTaggedValue(), {doubleFunc.GetTaggedValue()}));
    ASSERT_TRUE(mapped->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(mapped->GetTaggedObject())->GetArrayLength(), 4U);
    EXPECT_EQ(GetSharedIntElement(thread, mapped, 3), 8);
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Map,
        array.GetTaggedValue(), {JSTaggedValue(1)}));

    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Reduce, array.GetTaggedValue(),
        {sumFunc.GetTaggedValue(), JSTaggedValue(10)}), JSTaggedValue(20));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Reduce, array.GetTaggedValue(),
        {sumFunc.GetTaggedValue()}), JSTaggedValue(10));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ArrayDelegatingSortAndCopyBranches)
{
    JSHandle<JSFunction> compareFunc = MakeSharedCallback(thread, reinterpret_cast<void *>(SharedCallbackCompare));
    JSHandle<JSTaggedValue> sortArray(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(3), JSTaggedValue(1), JSTaggedValue(2)}));
    JSHandle<JSTaggedValue> sorted(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Sort,
        sortArray.GetTaggedValue(), {}));
    ASSERT_TRUE(sorted->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, sorted, 0), 1);
    EXPECT_EQ(GetSharedIntElement(thread, sorted, 1), 2);
    EXPECT_EQ(GetSharedIntElement(thread, sorted, 2), 3);

    JSHandle<JSTaggedValue> sortArray2(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(3), JSTaggedValue(1), JSTaggedValue(2)}));
    JSHandle<JSTaggedValue> sorted2(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Sort,
        sortArray2.GetTaggedValue(), {compareFunc.GetTaggedValue()}));
    ASSERT_TRUE(sorted2->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, sorted2, 0), 1);
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Sort,
        sortArray2.GetTaggedValue(), {JSTaggedValue(1)}));

    JSHandle<JSTaggedValue> copyArray(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    JSHandle<JSTaggedValue> copied(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::CopyWithin,
        copyArray.GetTaggedValue(), {JSTaggedValue(0), JSTaggedValue(2)}));
    ASSERT_TRUE(copied->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, copied, 0), 3);
    EXPECT_EQ(GetSharedIntElement(thread, copied, 1), 4);
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, ArrayDelegatingFillAndLocaleBranches)
{
    JSHandle<JSTaggedValue> fillArray(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    JSHandle<JSTaggedValue> filled(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Fill,
        fillArray.GetTaggedValue(), {JSTaggedValue(7), JSTaggedValue(1), JSTaggedValue(3)}));
    ASSERT_TRUE(filled->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, filled, 0), 1);
    EXPECT_EQ(GetSharedIntElement(thread, filled, 1), 7);
    EXPECT_EQ(GetSharedIntElement(thread, filled, 2), 7);
    EXPECT_EQ(GetSharedIntElement(thread, filled, 3), 4);

    JSHandle<JSTaggedValue> reverseArray(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    JSHandle<JSTaggedValue> reversed(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Reverse,
        reverseArray.GetTaggedValue(), {}));
    ASSERT_TRUE(reversed->IsSharedTypedArray());
    EXPECT_EQ(GetSharedIntElement(thread, reversed, 0), 4);
    EXPECT_EQ(GetSharedIntElement(thread, reversed, 3), 1);
    JSHandle<JSTaggedValue> emptyLocale(thread,
        CallSharedConstructor(thread, DataViewType::INT32, {JSTaggedValue(0)}));
    ASSERT_TRUE(emptyLocale->IsSharedTypedArray());
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::ToLocaleString,
        emptyLocale.GetTaggedValue(), {}), u"");
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::ToLocaleString,
        JSTaggedValue::Undefined(), {}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, JoinBranches)
{
    JSHandle<JSTaggedValue> array(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3)}));
    ASSERT_TRUE(array->IsSharedTypedArray());
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        array.GetTaggedValue(), {}), u"1,2,3");
    JSHandle<JSTaggedValue> dash(thread, CreateSharedString(thread, u"-"));
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        array.GetTaggedValue(), {dash.GetTaggedValue()}), u"1-2-3");
    JSHandle<JSTaggedValue> emptySep(thread, CreateSharedString(thread, u""));
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        array.GetTaggedValue(), {emptySep.GetTaggedValue()}), u"123");
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        array.GetTaggedValue(), {JSTaggedValue(1)}), u"11213");
    JSHandle<JSTaggedValue> doubleColon(thread, CreateSharedString(thread, u"::"));
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        array.GetTaggedValue(), {doubleColon.GetTaggedValue()}), u"1::2::3");
    JSHandle<JSTaggedValue> chineseSep(thread, CreateSharedString(thread, u"\u4E2D"));
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        array.GetTaggedValue(), {chineseSep.GetTaggedValue()}), u"1\u4E2D2\u4E2D3");

    JSHandle<JSTaggedValue> empty(thread, CallSharedConstructor(thread, DataViewType::INT32, {JSTaggedValue(0)}));
    ASSERT_TRUE(empty->IsSharedTypedArray());
    ExpectSharedString(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        empty.GetTaggedValue(), {}), u"");
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Join,
        array.GetTaggedValue(), {JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, SetBranches)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> objectFunc(env->GetObjectFunction());
    auto createTarget = [this]() {
        return JSHandle<JSTaggedValue>(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
            {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    };
    JSHandle<JSTaggedValue> target = createTarget();
    JSHandle<TaggedArray> jsArrayElements(factory->NewTaggedArray(2));
    jsArrayElements->Set(thread, 0, JSTaggedValue(7));
    jsArrayElements->Set(thread, 1, JSTaggedValue(8));
    JSHandle<JSTaggedValue> jsArray(JSArray::CreateArrayFromList(thread, jsArrayElements));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {jsArray.GetTaggedValue(), JSTaggedValue(0)}), JSTaggedValue::Undefined());
    EXPECT_EQ(GetSharedIntElement(thread, target, 0), 7);
    EXPECT_EQ(GetSharedIntElement(thread, target, 1), 8);

    target = createTarget();
    JSHandle<JSObject> arrayLike = factory->NewJSObjectByConstructor(
        objectFunc, JSHandle<JSTaggedValue>::Cast(objectFunc));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>::Cast(arrayLike),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("0")), JSHandle<JSTaggedValue>(thread, JSTaggedValue(5)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>::Cast(arrayLike),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("1")), JSHandle<JSTaggedValue>(thread, JSTaggedValue(6)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>::Cast(arrayLike),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("length")), JSHandle<JSTaggedValue>(thread, JSTaggedValue(2)));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {arrayLike.GetTaggedValue(), JSTaggedValue(0)}), JSTaggedValue::Undefined());
    EXPECT_EQ(GetSharedIntElement(thread, target, 0), 5);
    EXPECT_EQ(GetSharedIntElement(thread, target, 1), 6);

    target = createTarget();
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {JSTaggedValue::Undefined(), JSTaggedValue(-1)}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {JSTaggedValue::Undefined(), JSTaggedValue(-1.5)}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {JSTaggedValue::Undefined(), JSTaggedValue(base::POSITIVE_INFINITY)}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {JSTaggedValue::Undefined(), JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}));
    JSHandle<JSObject> longArrayLike = factory->NewJSObjectByConstructor(
        objectFunc, JSHandle<JSTaggedValue>::Cast(objectFunc));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>::Cast(longArrayLike),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("length")), JSHandle<JSTaggedValue>(thread, JSTaggedValue(5)));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {longArrayLike.GetTaggedValue(), JSTaggedValue(0)}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, SetSourceTypeBranches)
{
    JSHandle<JSTaggedValue> sameTypeSource(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(9), JSTaggedValue(8)}));
    JSHandle<JSTaggedValue> target(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {sameTypeSource.GetTaggedValue(), JSTaggedValue(0)}), JSTaggedValue::Undefined());
    EXPECT_EQ(GetSharedIntElement(thread, target, 0), 9);
    EXPECT_EQ(GetSharedIntElement(thread, target, 1), 8);

    JSHandle<JSTaggedValue> floatSource(thread, CreateSharedArrayFromValues(thread, DataViewType::FLOAT64,
        {JSTaggedValue(1.5), JSTaggedValue(2.5)}));
    target = JSHandle<JSTaggedValue>(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {floatSource.GetTaggedValue(), JSTaggedValue(0)}), JSTaggedValue::Undefined());
    EXPECT_EQ(GetSharedIntElement(thread, target, 0), 1);
    EXPECT_EQ(GetSharedIntElement(thread, target, 1), 2);

    JSHandle<JSTaggedValue> normalSource(thread,
        CreateNormalInt32TypedArray(thread, {JSTaggedValue(4), JSTaggedValue(5)}));
    target = JSHandle<JSTaggedValue>(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {normalSource.GetTaggedValue(), JSTaggedValue(0)}), JSTaggedValue::Undefined());
    EXPECT_EQ(GetSharedIntElement(thread, target, 0), 4);
    EXPECT_EQ(GetSharedIntElement(thread, target, 1), 5);
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, SetBufferAndDetachedSourceBranches)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSSendableArrayBuffer> sendable = factory->NewJSSendableArrayBuffer(16);
    JSHandle<JSTaggedValue> bufferTarget(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {sendable.GetTaggedValue(), JSTaggedValue(0), JSTaggedValue(4)}));
    ASSERT_TRUE(bufferTarget->IsSharedTypedArray());
    JSHandle<TaggedArray> jsArrayElements(factory->NewTaggedArray(2));
    jsArrayElements->Set(thread, 0, JSTaggedValue(7));
    jsArrayElements->Set(thread, 1, JSTaggedValue(8));
    JSHandle<JSTaggedValue> jsArray(JSArray::CreateArrayFromList(thread, jsArrayElements));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, bufferTarget.GetTaggedValue(),
        {jsArray.GetTaggedValue(), JSTaggedValue(0)}), JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> smallSource(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(3), JSTaggedValue(4)}));
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, bufferTarget.GetTaggedValue(),
        {smallSource.GetTaggedValue(), JSTaggedValue(2)}), JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> overlappingSource(thread, CallSharedConstructor(thread, DataViewType::INT32,
        {sendable.GetTaggedValue(), JSTaggedValue(8), JSTaggedValue(2)}));
    ASSERT_TRUE(overlappingSource->IsSharedTypedArray());
    EXPECT_EQ(CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, bufferTarget.GetTaggedValue(),
        {overlappingSource.GetTaggedValue(), JSTaggedValue(0)}), JSTaggedValue::Undefined());
    EXPECT_EQ(GetSharedIntElement(thread, bufferTarget, 0), 3);
    EXPECT_EQ(GetSharedIntElement(thread, bufferTarget, 1), 4);

    JSHandle<JSTaggedValue> bigIntSource(thread,
        CallSharedConstructor(thread, DataViewType::BIGINT64, {JSTaggedValue(1)}));
    JSHandle<JSTaggedValue> target(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {bigIntSource.GetTaggedValue(), JSTaggedValue(0)}));

    JSHandle<JSArrayBuffer> normalBuffer = factory->NewJSArrayBuffer(8);
    JSHandle<JSFunction> int32Ctor(env->GetInt32ArrayFunction());
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, int32Ctor.GetTaggedValue(), 6);
    info->SetFunction(int32Ctor.GetTaggedValue());
    info->SetThis(JSTaggedValue::Undefined());
    info->SetCallArg(0, normalBuffer.GetTaggedValue());
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue normalDetached = BuiltinsTypedArray::Int32ArrayConstructor(info);
    TestHelper::TearDownFrame(thread, prev);
    ASSERT_TRUE(normalDetached.IsTypedArray());
    JSHandle<JSTaggedValue> normalDetachedHandle(thread, normalDetached);
    normalBuffer->Detach(thread);
    target = JSHandle<JSTaggedValue>(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Set, target.GetTaggedValue(),
        {normalDetachedHandle.GetTaggedValue(), JSTaggedValue(0)}));
}

HWTEST_F_L0(BuiltinsSharedTypedArrayTest, SliceBranches)
{
    JSHandle<JSTaggedValue> array(thread, CreateSharedArrayFromValues(thread, DataViewType::INT32,
        {JSTaggedValue(1), JSTaggedValue(2), JSTaggedValue(3), JSTaggedValue(4)}));
    ASSERT_TRUE(array->IsSharedTypedArray());
    JSHandle<JSTaggedValue> sliced(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Slice,
        array.GetTaggedValue(), {}));
    ASSERT_TRUE(sliced->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(sliced->GetTaggedObject())->GetArrayLength(), 4U);
    EXPECT_EQ(GetSharedIntElement(thread, sliced, 0), 1);
    EXPECT_EQ(GetSharedIntElement(thread, sliced, 3), 4);

    JSHandle<JSTaggedValue> slicedMiddle(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Slice,
        array.GetTaggedValue(), {JSTaggedValue(1), JSTaggedValue(3)}));
    ASSERT_TRUE(slicedMiddle->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(slicedMiddle->GetTaggedObject())->GetArrayLength(), 2U);
    EXPECT_EQ(GetSharedIntElement(thread, slicedMiddle, 0), 2);
    EXPECT_EQ(GetSharedIntElement(thread, slicedMiddle, 1), 3);

    JSHandle<JSTaggedValue> slicedNegative(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Slice,
        array.GetTaggedValue(), {JSTaggedValue(-2), JSTaggedValue::Undefined()}));
    ASSERT_TRUE(slicedNegative->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(slicedNegative->GetTaggedObject())->GetArrayLength(), 2U);
    JSHandle<JSTaggedValue> slicedEmpty(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Slice,
        array.GetTaggedValue(), {JSTaggedValue(5), JSTaggedValue::Undefined()}));
    ASSERT_TRUE(slicedEmpty->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(slicedEmpty->GetTaggedObject())->GetArrayLength(), 0U);
    JSHandle<JSTaggedValue> slicedClampedEnd(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Slice,
        array.GetTaggedValue(), {JSTaggedValue(1), JSTaggedValue(100)}));
    ASSERT_TRUE(slicedClampedEnd->IsSharedTypedArray());
    EXPECT_EQ(JSSharedTypedArray::Cast(slicedClampedEnd->GetTaggedObject())->GetArrayLength(), 3U);

    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Slice,
        array.GetTaggedValue(), {JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}));
    ExpectSharedException(thread, CallSharedBuiltin(thread, BuiltinsSharedTypedArray::Slice,
        array.GetTaggedValue(), {JSTaggedValue(0), JSTaggedValue(thread->GlobalConstants()->GetIteratorSymbol())}));
}
} // namespace panda::test
