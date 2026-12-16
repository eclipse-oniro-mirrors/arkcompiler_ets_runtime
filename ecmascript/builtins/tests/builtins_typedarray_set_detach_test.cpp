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

#include "ecmascript/builtins/builtins_typedarray.h"

#include "ecmascript/base/builtins_base.h"
#include "ecmascript/builtins/builtins_arraybuffer.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_arraybuffer.h"
#include "ecmascript/js_bigint.h"
#include "ecmascript/js_object-inl.h"
#include "ecmascript/js_typed_array.h"
#include "ecmascript/object_factory.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda::ecmascript;
using namespace panda::ecmascript::builtins;

namespace panda::test {
using NativeFunction = JSTaggedValue (*)(EcmaRuntimeCallInfo *);

constexpr uint32_t SINGLE_ELEMENT_COUNT = 1;
constexpr uint32_t CONSTRUCTOR_CALL_INFO_SIZE = 6;
constexpr uint32_t SET_CALL_INFO_SIZE = 8;
constexpr uint32_t FIRST_ARGUMENT_INDEX = 0;
constexpr uint32_t SECOND_ARGUMENT_INDEX = 1;
constexpr uint32_t ELEMENT_INDEX = 0;
constexpr int32_t CONVERTED_NUMBER_VALUE = 7;
constexpr int32_t NORMAL_NUMBER_VALUE = 5;
constexpr int64_t CONVERTED_BIGINT_VALUE = 7;

class BuiltinsTypedArraySetDetachTest : public BaseTestWithScope<false> {
};

static JSHandle<JSTypedArray> CreateTypedArray(JSThread *thread, JSTaggedValue constructorValue,
                                               NativeFunction constructorFunction)
{
    JSHandle<JSFunction> constructor(thread, constructorValue);
    JSHandle<JSObject> globalObject(thread, thread->GetEcmaVM()->GetGlobalEnv()->GetGlobalObject());
    auto callInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, constructorValue, CONSTRUCTOR_CALL_INFO_SIZE);
    callInfo->SetFunction(constructorValue);
    callInfo->SetThis(globalObject.GetTaggedValue());
    callInfo->SetCallArg(FIRST_ARGUMENT_INDEX, JSTaggedValue(SINGLE_ELEMENT_COUNT));
    auto prev = TestHelper::SetupFrame(thread, callInfo);
    JSTaggedValue result = constructorFunction(callInfo);
    TestHelper::TearDownFrame(thread, prev);
    JSHandle<JSTypedArray> typedArray(thread, result);
    JSTypedArray::GetOffHeapBuffer(thread, typedArray);
    return typedArray;
}

static JSHandle<JSTypedArray> CreateUint8Array(JSThread *thread)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    return CreateTypedArray(thread, env->GetUint8ArrayFunction().GetTaggedValue(),
                            BuiltinsTypedArray::Uint8ArrayConstructor);
}

static JSHandle<JSTypedArray> CreateBigInt64Array(JSThread *thread)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    return CreateTypedArray(thread, env->GetBigInt64ArrayFunction().GetTaggedValue(),
                            BuiltinsTypedArray::BigInt64ArrayConstructor);
}

static JSHandle<JSTaggedValue> CreateObject(JSThread *thread)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunction(thread, env->GetObjectFunction().GetTaggedValue());
    return JSHandle<JSTaggedValue>(factory->NewJSObjectByConstructor(
        JSHandle<JSFunction>::Cast(objectFunction), objectFunction));
}

static void SetProperty(JSThread *thread, const JSHandle<JSTaggedValue> &object, const char *name,
                        const JSHandle<JSTaggedValue> &value)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> key(factory->NewFromASCII(name));
    JSObject::SetProperty(thread, object, key, value);
}

static JSHandle<JSTaggedValue> GetReceiverBuffer(EcmaRuntimeCallInfo *argv)
{
    JSThread *thread = argv->GetThread();
    JSHandle<JSTaggedValue> receiver = base::BuiltinsBase::GetThis(argv);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("buffer"));
    return JSObject::GetProperty(thread, receiver, key).GetValue();
}

static JSTaggedValue DetachBufferNumberValueOf(EcmaRuntimeCallInfo *argv)
{
    JSHandle<JSTaggedValue> buffer = GetReceiverBuffer(argv);
    JSHandle<JSArrayBuffer>::Cast(buffer)->Detach(argv->GetThread());
    return JSTaggedValue(CONVERTED_NUMBER_VALUE);
}

static JSTaggedValue DetachBufferBigIntValueOf(EcmaRuntimeCallInfo *argv)
{
    JSHandle<JSTaggedValue> buffer = GetReceiverBuffer(argv);
    JSThread *thread = argv->GetThread();
    JSHandle<JSArrayBuffer>::Cast(buffer)->Detach(thread);
    return BigInt::Int64ToBigInt(thread, CONVERTED_BIGINT_VALUE).GetTaggedValue();
}

static JSHandle<JSTaggedValue> CreateDetachValue(JSThread *thread, const JSHandle<JSTypedArray> &typedArray,
                                                 NativeFunction valueOfFunction)
{
    JSHandle<JSTaggedValue> value = CreateObject(thread);
    JSHandle<JSTaggedValue> buffer(thread, typedArray->GetViewedArrayBufferOrByteArray(thread));
    SetProperty(thread, value, "buffer", buffer);
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> valueOf(factory->NewJSFunction(
        env, reinterpret_cast<void *>(valueOfFunction)));
    JSHandle<JSFunction>::Cast(valueOf)->GetClass()->SetCallable(true);
    SetProperty(thread, value, "valueOf", valueOf);
    return value;
}

static JSTaggedValue CallSet(JSThread *thread, const JSHandle<JSTypedArray> &typedArray,
                             const JSHandle<JSTaggedValue> &source)
{
    auto callInfo = TestHelper::CreateEcmaRuntimeCallInfo(
        thread, JSTaggedValue::Undefined(), SET_CALL_INFO_SIZE);
    callInfo->SetFunction(JSTaggedValue::Undefined());
    callInfo->SetThis(typedArray.GetTaggedValue());
    callInfo->SetCallArg(FIRST_ARGUMENT_INDEX, source.GetTaggedValue());
    callInfo->SetCallArg(SECOND_ARGUMENT_INDEX, JSTaggedValue(ELEMENT_INDEX));
    auto prev = TestHelper::SetupFrame(thread, callInfo);
    JSTaggedValue result = BuiltinsTypedArray::Set(callInfo);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

static JSHandle<JSTaggedValue> CreateArrayLikeSource(JSThread *thread, const JSHandle<JSTaggedValue> &value)
{
    JSHandle<JSTaggedValue> source = CreateObject(thread);
    JSHandle<JSTaggedValue> length(thread, JSTaggedValue(SINGLE_ELEMENT_COUNT));
    SetProperty(thread, source, "length", length);
    SetProperty(thread, source, "0", value);
    return source;
}

static void ExpectTypeError(JSThread *thread, JSTaggedValue result)
{
    EXPECT_TRUE(result.IsException());
    ASSERT_TRUE(thread->HasPendingException());
    JSType type = thread->GetException().GetTaggedObject()->GetClass()->GetObjectType();
    EXPECT_EQ(type, JSType::JS_TYPE_ERROR);
    thread->ClearException();
}

static void ExpectSetSucceeded(JSThread *thread, JSTaggedValue result)
{
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_FALSE(thread->HasPendingException());
}

static JSTaggedValue ReadElement(JSThread *thread, const JSHandle<JSTypedArray> &typedArray, DataViewType type)
{
    JSTaggedValue buffer = typedArray->GetViewedArrayBufferOrByteArray(thread);
    return BuiltinsArrayBuffer::GetValueFromBuffer(thread, buffer, ELEMENT_INDEX, type, true);
}

HWTEST_F_L0(BuiltinsTypedArraySetDetachTest, SetThrowsTypeErrorWhenNumberValueOfDetachesBuffer)
{
    JSHandle<JSTypedArray> typedArray = CreateUint8Array(thread);
    JSHandle<JSTaggedValue> value = CreateDetachValue(thread, typedArray, DetachBufferNumberValueOf);
    JSHandle<JSTaggedValue> source = CreateArrayLikeSource(thread, value);

    JSTaggedValue result = CallSet(thread, typedArray, source);

    ExpectTypeError(thread, result);
}

HWTEST_F_L0(BuiltinsTypedArraySetDetachTest, SetThrowsTypeErrorWhenBigIntValueOfDetachesBuffer)
{
    JSHandle<JSTypedArray> typedArray = CreateBigInt64Array(thread);
    JSHandle<JSTaggedValue> value = CreateDetachValue(thread, typedArray, DetachBufferBigIntValueOf);
    JSHandle<JSTaggedValue> source = CreateArrayLikeSource(thread, value);

    JSTaggedValue result = CallSet(thread, typedArray, source);

    ExpectTypeError(thread, result);
}

HWTEST_F_L0(BuiltinsTypedArraySetDetachTest, SetWithoutDetachWritesNumberElement)
{
    JSHandle<JSTypedArray> typedArray = CreateUint8Array(thread);
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(NORMAL_NUMBER_VALUE));
    JSHandle<JSTaggedValue> source = CreateArrayLikeSource(thread, value);

    JSTaggedValue result = CallSet(thread, typedArray, source);

    ExpectSetSucceeded(thread, result);
    JSTaggedValue stored = ReadElement(thread, typedArray, DataViewType::UINT8);
    EXPECT_EQ(stored.GetInt(), NORMAL_NUMBER_VALUE);
}

HWTEST_F_L0(BuiltinsTypedArraySetDetachTest, SetWithoutDetachWritesBigIntElement)
{
    JSHandle<JSTypedArray> typedArray = CreateBigInt64Array(thread);
    JSHandle<JSTaggedValue> value(thread, BigInt::Int64ToBigInt(thread, CONVERTED_BIGINT_VALUE).GetTaggedValue());
    JSHandle<JSTaggedValue> source = CreateArrayLikeSource(thread, value);

    JSTaggedValue result = CallSet(thread, typedArray, source);

    ExpectSetSucceeded(thread, result);
    JSHandle<BigInt> stored(thread, ReadElement(thread, typedArray, DataViewType::BIGINT64));
    EXPECT_EQ(stored->ToInt64(), CONVERTED_BIGINT_VALUE);
}
}  // namespace panda::test
