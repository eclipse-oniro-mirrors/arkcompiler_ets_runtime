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

#include "ecmascript/base/json_helper.h"
#include "ecmascript/base/json_stringifier.h"
#include "ecmascript/js_api/js_api_hashmap.h"
#include "ecmascript/js_api/js_api_hashset.h"
#include "ecmascript/js_array.h"
#include "ecmascript/js_bigint.h"
#include "ecmascript/js_map.h"
#include "ecmascript/js_set.h"
#include "ecmascript/linked_hash_table.h"
#include "ecmascript/object_factory.h"
#include "ecmascript/tests/test_helper.h"
#include "ecmascript/shared_objects/js_shared_map.h"
#include "ecmascript/shared_objects/js_shared_set.h"
#include "ecmascript/tests/ecma_test_common.h"

#include <string>
#if ENABLE_LATEST_OPTIMIZATION
#include "ecmascript/base/json_stringifier_optimized.cpp"
#endif

using namespace panda::ecmascript;
using namespace panda::ecmascript::base;

namespace panda::test {
class JsonStringifierTest : public BaseTestWithScope<false> {
public:
    using TransformType = base::JsonHelper::TransformType;
};

static JSTaggedValue CreateBaseJSObject(JSThread *thread, const CString keyCStr)
{
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    ObjectFactory *factory = ecmaVM->GetFactory();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());

    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);

    JSHandle<JSTaggedValue> handleKey1(factory->NewFromASCII(&keyCStr[0]));
    JSHandle<JSTaggedValue> handleValue1(thread, JSTaggedValue(1)); // 1 : test case
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), handleKey1, handleValue1);

    CString str2 = "x";
    JSHandle<JSTaggedValue> handleKey2(factory->NewFromASCII(str2));
    JSHandle<JSTaggedValue> handleValue2(thread, JSTaggedValue(3.6)); // 3.6 : test case
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), handleKey2, handleValue2);

    CString str3 = "y";
    JSHandle<JSTaggedValue> handleKey3(factory->NewFromASCII(str3));
    JSHandle<JSTaggedValue> handleValue3(factory->NewFromASCII("abc"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), handleKey3, handleValue3);

    return jsObject.GetTaggedValue();
}

static JSHandle<JSSharedMap> CreateSharedMap(JSThread *thread)
{
    auto globalEnv = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> proto = globalEnv->GetSharedMapPrototype();
    auto emptySLayout = thread->GlobalConstants()->GetHandledEmptySLayoutInfo();
    auto vm = thread->GetEcmaVM();
    ObjectFactory *factory = vm->GetFactory();
    JSHandle<JSHClass> mapClass = factory->NewSEcmaHClass(JSSharedMap::SIZE, 0,
                                                          JSType::JS_SHARED_MAP, proto,
                                                          emptySLayout);
    JSHandle<JSObject> obj = factory->NewSharedOldSpaceJSObjectWithInit(mapClass);
    JSHandle<JSSharedMap> jsMap = JSHandle<JSSharedMap>::Cast(obj);
    JSHandle<LinkedHashMap> linkedMap(
        LinkedHashMap::Create(thread, LinkedHashMap::MIN_CAPACITY, MemSpaceKind::SHARED));
    jsMap->SetLinkedMap(thread, linkedMap);
    jsMap->SetModRecord(0);
    return jsMap;
}

static JSHandle<JSSharedSet> CreateJSSharedSet(JSThread *thread)
{
    auto globalEnv = thread->GetEcmaVM()->GetGlobalEnv();
    auto vm = thread->GetEcmaVM();
    ObjectFactory *factory = vm->GetFactory();
    JSHandle<JSTaggedValue> proto = globalEnv->GetSFunctionPrototype();
    auto emptySLayout = thread->GlobalConstants()->GetHandledEmptySLayoutInfo();
    JSHandle<JSHClass> setClass = factory->NewSEcmaHClass(JSSharedSet::SIZE, 0,
        JSType::JS_SHARED_SET, proto, emptySLayout);
    JSHandle<JSSharedSet> jsSet = JSHandle<JSSharedSet>::Cast(factory->NewSharedOldSpaceJSObjectWithInit(setClass));
    JSHandle<LinkedHashSet> linkedSet(
        LinkedHashSet::Create(thread, LinkedHashSet::MIN_CAPACITY, MemSpaceKind::SHARED));
    jsSet->SetLinkedSet(thread, linkedSet);
    jsSet->SetModRecord(0);
    return jsSet;
}

static JSHandle<JSMap> CreateJSMap(JSThread *thread)
{
    auto globalEnv = thread->GetEcmaVM()->GetGlobalEnv();
    auto vm = thread->GetEcmaVM();
    ObjectFactory *factory = vm->GetFactory();
    JSHandle<JSTaggedValue> constructor = globalEnv->GetBuiltinsMapFunction();
    JSHandle<JSMap> map =
        JSHandle<JSMap>::Cast(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(constructor), constructor));
    JSHandle<LinkedHashMap> linkedMap = LinkedHashMap::Create(thread);
    map->SetLinkedMap(thread, linkedMap);
    return JSHandle<JSMap>(thread, *map);
}

static JSHandle<JSSet> CreateJSSet(JSThread *thread)
{
    auto globalEnv = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> proto = globalEnv->GetFunctionPrototype();
    auto vm = thread->GetEcmaVM();
    ObjectFactory *factory = vm->GetFactory();
    JSHandle<JSHClass> hclass = factory->NewEcmaHClass(JSSet::SIZE, JSType::JS_SET, proto);
    JSHandle<JSObject> jsSetObject =  factory->NewJSObjectWithInit(hclass);
    JSHandle<JSSet> jsSet = JSHandle<JSSet>::Cast(jsSetObject);
    JSHandle<LinkedHashSet> linkedSet(LinkedHashSet::Create(thread));
    jsSet->SetLinkedSet(thread, linkedSet);
    return jsSet;
}

static JSAPIHashMap *CreateHashMap(JSThread *thread)
{
    return EcmaContainerCommon::CreateHashMap(thread);
}

static JSAPIHashSet *CreateHashSet(JSThread *thread)
{
    return EcmaContainerCommon::CreateHashSet(thread);
}

static JSTaggedValue TestForStringfy1([[maybe_unused]] EcmaRuntimeCallInfo *argv)
{
    // false: test case
    return JSTaggedValue(JSTaggedValue::False());
}

static JSTaggedValue TestForStringfy2([[maybe_unused]] EcmaRuntimeCallInfo *argv)
{
    // 10.12: test case
    return JSTaggedValue(10.12);
}

/**
 * @tc.name: Stringify_001
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the ECMAObject,the second parameter is JSFunction,the third parameter
 *           is Undefined.if the second parameter is JSFunction,the return value is the parameter stringification
 *           after through "call" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_001)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();

    JSHandle<JSTaggedValue> handleObj = JSHandle<JSTaggedValue>(thread, CreateBaseJSObject(thread, "z"));
    JSHandle<JSFunction> handleFunc1 = factory->NewJSFunction(env, reinterpret_cast<void *>(TestForStringfy1));
    JSHandle<JSFunction> handleFunc2 = factory->NewJSFunction(env, reinterpret_cast<void *>(TestForStringfy2));
    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer1(thread, handleFunc1.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer2(thread, handleFunc2.GetTaggedValue());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());

    JsonStringifier stringifier1(thread);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleValue, handleReplacer1, handleGap);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("false", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());

    JsonStringifier stringifier2(thread);
    JSHandle<JSTaggedValue> resultString2 = stringifier2.Stringify(handleValue, handleReplacer2, handleGap);
    EXPECT_TRUE(resultString2->IsString());
    JSHandle<EcmaString> handleEcmaStr2(resultString2);
    EXPECT_STREQ("10.12", EcmaStringAccessor(handleEcmaStr2).ToCString(thread).c_str());
}

/**
 * @tc.name: Stringify_002
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the ECMAObject,the second parameter is Undefined,the third parameter
 *           is Number.This situation will stringize parameters through "SerializeJSONObject" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_002)
{
    JsonStringifier stringifier(thread);

    JSHandle<JSTaggedValue> handleObj = JSHandle<JSTaggedValue>(thread, CreateBaseJSObject(thread, "z"));
    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue(static_cast<int32_t>(10)));

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\n          \"z\": 1,\n          \"x\": 3.6,\n          \"y\": \"abc\"\n}",
                                                     EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

/**
 * @tc.name: Stringify_003
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the ECMAObject,the second parameter is Undefined,the third parameter
 *           is String,This situation will stringize parameters through "SerializeJSONObject" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_003)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);

    JSHandle<JSTaggedValue> handleObj = JSHandle<JSTaggedValue>(thread, CreateBaseJSObject(thread, "z"));
    JSHandle<JSTaggedValue> handleMsg(factory->NewFromASCII("tttt"));
    JSHandle<EcmaString> handleStr(JSTaggedValue::ToString(thread, handleMsg));

    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, handleStr.GetTaggedValue());

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> resultStr =
        factory->NewFromASCII("{\ntttt\"z\": 1,\ntttt\"x\": 3.6,\ntttt\"y\": \"abc\"\n}");
    EXPECT_EQ(EcmaStringAccessor::Compare(instance, resultStr, JSHandle<EcmaString>(resultString)), 0);
}

/**
 * @tc.name: Stringify_004
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the ECMAObject,the second parameter is JSArray,the third parameter
 *           is String.This situation will stringize parameters through "SerializeJSONObject" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_004)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);

    JSHandle<JSTaggedValue> handleObj1 = JSHandle<JSTaggedValue>(thread, CreateBaseJSObject(thread, "z"));

    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(0)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj2(thread, handleArr);
    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(factory->NewFromASCII("z"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj2), handleKey0, handleValue0);

    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> handleValue1(factory->NewFromASCII("x"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj2), handleKey1, handleValue1);

    JSHandle<JSTaggedValue> handleMsg(factory->NewFromASCII("tttt"));
    JSHandle<EcmaString> handleStr(JSTaggedValue::ToString(thread, handleMsg));

    JSHandle<JSTaggedValue> handleValue(thread, handleObj1.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, handleObj2.GetTaggedValue());
    JSHandle<JSTaggedValue> handleGap(thread, handleStr.GetTaggedValue());

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\ntttt\"z\": 1,\ntttt\"x\": 3.6\n}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

/**
 * @tc.name: Stringify_005
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the ECMAObject,the second parameter is Undefined,the third parameter
 *           is Undefined.This situation will stringize the first parameter through "SerializeJSONObject" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_005)
{
    JsonStringifier stringifier(thread);
    JSHandle<JSTaggedValue> handleObj = JSHandle<JSTaggedValue>(thread, CreateBaseJSObject(thread, "z"));

    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\"z\":1,\"x\":3.6,\"y\":\"abc\"}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

/**
 * @tc.name: Stringify_006
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the JSArray,the second parameter is Undefined,the third parameter
 *           is String,This situation will stringize parameters through "SerializeJSArray" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_006)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);

    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(0)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);

    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(factory->NewFromASCII("json"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey0, handleValue0);

    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    PropertyDescriptor handleDesc(thread, JSHandle<JSTaggedValue>(thread, JSTaggedValue(100)), true, true, true);
    JSArray::DefineOwnProperty(thread, handleObj, handleKey1, handleDesc);

    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(factory->NewFromASCII("abc"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);

    JSHandle<JSTaggedValue> handleMsg(factory->NewFromASCII("tttt"));
    JSHandle<EcmaString> handleStr(JSTaggedValue::ToString(thread, handleMsg));

    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, handleStr.GetTaggedValue());

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[\ntttt\"json\",\ntttt100,\ntttt\"abc\"\n]",
                 EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

/**
 * @tc.name: Stringify_007
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the JSObject,the second parameter is Undefined,the third parameter
 *           is Undefined.This situation will stringize the first parameter through "SerializeJSArray" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_007)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);

    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(0)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);

    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    PropertyDescriptor handleDesc0(thread, JSHandle<JSTaggedValue>(thread, JSTaggedValue(1)), true, true, true);
    JSArray::DefineOwnProperty(thread, handleObj, handleKey0, handleDesc0);

    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    PropertyDescriptor handleDesc1(thread, JSHandle<JSTaggedValue>(thread, JSTaggedValue(3.6)), true, true, true);
    JSArray::DefineOwnProperty(thread, handleObj, handleKey1, handleDesc1);

    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(factory->NewFromASCII("abc"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);

    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[1,3.6,\"abc\"]", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

/**
 * @tc.name: Stringify_008
 * @tc.desc: Check whether the result returned through "Stringify" function is within expectations
 *           the first parameter of the JSObject,the second parameter is Undefined,the third parameter
 *           is Undefined.This situation will stringize the first parameter through "SerializePrimitiveRef"
 *           function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(JsonStringifierTest, Stringify_008)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);

    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    JSHandle<JSTaggedValue> handleStr(factory->NewFromASCII("\"\\\b\f\n\r\t"));
    JSHandle<JSPrimitiveRef> handlePrimitiveRef = factory->NewJSString(handleStr, undefined);
    JSHandle<JSObject> handleObj(thread, handlePrimitiveRef.GetTaggedValue());

    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("\"\\\"\\\\\\b\\f\\n\\r\\t\"", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

static void* Detach(void *param1, void *param2, void *hint, void *detachData)
{
    GTEST_LOG_(INFO) << "detach is running";
    if (param1 == nullptr && param2 == nullptr) {
        GTEST_LOG_(INFO) << "detach: two params is nullptr";
    }
    if (hint == nullptr && detachData) {
        GTEST_LOG_(INFO) << "detach: hint is nullptr";
    }
    return nullptr;
}

static void* Attach([[maybe_unused]] void *enginePointer, [[maybe_unused]] void *buffer, [[maybe_unused]] void *hint,
                    [[maybe_unused]] void *attachData)
{
    GTEST_LOG_(INFO) << "attach is running";
    return nullptr;
}

static panda::JSNApi::NativeBindingInfo* CreateNativeBindingInfo(void* attach, void* detach)
{
    GTEST_LOG_(INFO) << "CreateNativeBindingInfo";
    auto info = panda::JSNApi::NativeBindingInfo::CreateNewInstance();
    info->attachFunc = attach;
    info->detachFunc = detach;
    return info;
}

HWTEST_F_L0(JsonStringifierTest, Stringify_009)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);

    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);

    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    auto info = CreateNativeBindingInfo(reinterpret_cast<void*>(Attach), reinterpret_cast<void*>(Detach));
    JSHandle<JSTaggedValue> value1(factory->NewJSNativePointer(reinterpret_cast<void*>(info)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);

    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("key2"));
    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("abc"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key2, value2);

    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());

    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\"key1\":{},\"key2\":\"abc\"}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_010)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSSharedMap> sharedMap = CreateSharedMap(thread);
    JSHandle<JSTaggedValue> handleMap = JSHandle<JSTaggedValue>(sharedMap);
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleMap, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());

    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSSharedMap> sharedMap1 = CreateSharedMap(thread);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSSharedMap::Set(thread, sharedMap1, key1, value1);

    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("key2"));
    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSSharedMap::Set(thread, sharedMap1, key2, value2);

    JSHandle<JSTaggedValue> handleMap1 = JSHandle<JSTaggedValue>(sharedMap1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleMap1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleMap1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("{\"key1\":\"abc\",\"key2\":\"val\"}", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_011)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSMap> jsMap = CreateJSMap(thread);
    JSHandle<JSTaggedValue> handleMap = JSHandle<JSTaggedValue>(jsMap);
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleMap, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());

    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSMap> jsMap1 = CreateJSMap(thread);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSMap::Set(thread, jsMap1, key1, value1);

    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("key2"));
    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSMap::Set(thread, jsMap1, key2, value2);

    JSHandle<JSTaggedValue> handleMap1 = JSHandle<JSTaggedValue>(jsMap1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleMap1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleMap1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("{\"key1\":\"abc\",\"key2\":\"val\"}", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_012)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSSharedSet> sharedSet = CreateJSSharedSet(thread);
    JSHandle<JSTaggedValue> handleSet = JSHandle<JSTaggedValue>(sharedSet);
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleSet, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[]", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());

    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSSharedSet> sharedSet1 = CreateJSSharedSet(thread);
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSSharedSet::Add(thread, sharedSet1, value1);

    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSSharedSet::Add(thread, sharedSet1, value2);

    JSHandle<JSTaggedValue> handleSet1 = JSHandle<JSTaggedValue>(sharedSet1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleSet1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleSet1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("[\"abc\",\"val\"]", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_013)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSSet> jsSet = CreateJSSet(thread);
    JSHandle<JSTaggedValue> handleSet = JSHandle<JSTaggedValue>(jsSet);
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleSet, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[]", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());

    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSSet> jsSet1 = CreateJSSet(thread);
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSSet::Add(thread, jsSet1, value1);

    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSSet::Add(thread, jsSet1, value2);

    JSHandle<JSTaggedValue> handleSet1 = JSHandle<JSTaggedValue>(jsSet1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleSet1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleSet1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("[\"abc\",\"val\"]", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_014)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSAPIHashMap> hashMap(thread, CreateHashMap(thread));
    JSHandle<JSTaggedValue> handleMap = JSHandle<JSTaggedValue>(hashMap);
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleMap, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());

    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSAPIHashMap> hashMap1(thread, CreateHashMap(thread));
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSAPIHashMap::Set(thread, hashMap1, key1, value1);

    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("key2"));
    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSAPIHashMap::Set(thread, hashMap1, key2, value2);

    JSHandle<JSTaggedValue> handleMap1 = JSHandle<JSTaggedValue>(hashMap1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleMap1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleMap1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STRNE("{}", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_015)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSAPIHashSet> hashSet(thread, CreateHashSet(thread));
    JSHandle<JSTaggedValue> handleSet = JSHandle<JSTaggedValue>(hashSet);
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleSet, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[]", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());

    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSAPIHashSet> hashSet1(thread, CreateHashSet(thread));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSAPIHashSet::Add(thread, hashSet1, value1);

    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSAPIHashSet::Add(thread, hashSet1, value2);

    JSHandle<JSTaggedValue> handleSet1 = JSHandle<JSTaggedValue>(hashSet1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleSet1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleSet1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STRNE("[]", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_016)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSSharedMap> sharedMap1 = CreateSharedMap(thread);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSSharedMap::Set(thread, sharedMap1, key1, value1);
    JSSharedMap::Clear(thread, sharedMap1);

    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("key2"));
    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSSharedMap::Set(thread, sharedMap1, key2, value2);
    JSSharedMap::Set(thread, sharedMap1, key1, value1);

    JSHandle<JSTaggedValue> handleMap1 = JSHandle<JSTaggedValue>(sharedMap1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleMap1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier.Stringify(handleMap1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("{\"key2\":\"val\",\"key1\":\"abc\"}", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_017)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSSharedSet> sharedSet1 = CreateJSSharedSet(thread);
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSSharedSet::Add(thread, sharedSet1, value1);
    JSSharedSet::Clear(thread, sharedSet1);

    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSSharedSet::Add(thread, sharedSet1, value2);
    JSSharedSet::Add(thread, sharedSet1, value1);

    JSHandle<JSTaggedValue> handleSet1 = JSHandle<JSTaggedValue>(sharedSet1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleSet1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier.Stringify(handleSet1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("[\"val\",\"abc\"]", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_018)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSSharedMap> sharedMap1 = CreateSharedMap(thread);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSSharedMap::Set(thread, sharedMap1, key1, value1);

    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("key2"));
    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSHandle<JSTaggedValue> undefined(thread, JSTaggedValue::Undefined());
    JSSharedMap::Set(thread, sharedMap1, key2, undefined);
    JSSharedMap::Set(thread, sharedMap1, undefined, value2);
    
    JSHandle<JSTaggedValue> handleMap1 = JSHandle<JSTaggedValue>(sharedMap1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleMap1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier.Stringify(handleMap1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("{\"key1\":\"abc\",\"undefined\":\"val\"}",
                 EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_019)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSSharedSet> sharedSet1 = CreateJSSharedSet(thread);
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSSharedSet::Add(thread, sharedSet1, value1);

    JSHandle<JSTaggedValue> value2(factory->NewFromASCII("val"));
    JSSharedSet::Add(thread, sharedSet1, value2);

    JSHandle<JSTaggedValue> undefined(thread, JSTaggedValue::Undefined());
    JSSharedSet::Add(thread, sharedSet1, undefined);

    JSHandle<JSTaggedValue> handleSet1 = JSHandle<JSTaggedValue>(sharedSet1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleSet1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier.Stringify(handleSet1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("[\"abc\",\"val\",null]", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_020)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSAPIHashMap> hashMap1(thread, CreateHashMap(thread));
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("abc"));
    JSAPIHashMap::Set(thread, hashMap1, key1, value1);

    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("key2"));
    JSHandle<JSTaggedValue> value2(thread, JSTaggedValue::Undefined());
    JSAPIHashMap::Set(thread, hashMap1, key2, value2);
    
    JSHandle<JSTaggedValue> handleMap1 = JSHandle<JSTaggedValue>(hashMap1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleMap1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleMap1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("{\"key1\":\"abc\"}", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_021)
{
    JsonStringifier stringifier1(thread, TransformType::SENDABLE);
    JSHandle<JSAPIHashSet> hashSet1(thread, CreateHashSet(thread));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue::Undefined());
    JSAPIHashSet::Add(thread, hashSet1, value1);
    
    JSHandle<JSTaggedValue> handleSet1 = JSHandle<JSTaggedValue>(hashSet1);
    JSHandle<JSTaggedValue> handleReplacer1(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap1(thread, JSTaggedValue::Undefined());
    EXPECT_TRUE(*handleSet1 != nullptr);
    JSHandle<JSTaggedValue> resultString1 = stringifier1.Stringify(handleSet1, handleReplacer1, handleGap1);
    EXPECT_TRUE(resultString1->IsString());
    JSHandle<EcmaString> handleEcmaStr1(resultString1);
    EXPECT_STREQ("[null]", EcmaStringAccessor(handleEcmaStr1).ToCString(thread).c_str());
}

#if ENABLE_LATEST_OPTIMIZATION
HWTEST_F_L0(JsonStringifierTest, AppendSpecialDouble_01)
{
    struct TestCase {
        double value;
        const char* expected;
    };
    TestCase testCases[] = {
        { 0.0, "0" },
        { NAN, "NaN" },
        { INFINITY, "Infinity" },
        { -INFINITY, "-Infinity" },
    };
    for (const auto& testCase : testCases) {
        JsonStringifier::FastStringBuilder<uint8_t> str;
        bool appendSpecial = JsonStringifier::AppendSpecialDoubleToFastStringBuilder(str, testCase.value);
        ASSERT_TRUE(appendSpecial);
        std::string result(reinterpret_cast<const char*>(str.GetBuffer()), str.GetLength());
        EXPECT_STREQ(testCase.expected, result.c_str());
    }
}

HWTEST_F_L0(JsonStringifierTest, AppendDoubleToString_01)
{
    struct TestCase {
        double value;
        const char* expected;
    };
    TestCase testCases[] = {
        { 123000.0, "123000" },
        { -456000.0, "-456000" },
        { 1234.5678, "1234.5678" },
        { -8765.4321, "-8765.4321" },
        { 0.00123, "0.00123" },
        { -0.0456, "-0.0456" },
        { 1.2345e24, "1.2345e+24" },
        { -6.789e22, "-6.789e+22" },
        { 0.00000000123, "1.23e-9" },
        { -0.0000000456, "-4.56e-8" }
    };
    for (const auto& testCase : testCases) {
        JsonStringifier::FastStringBuilder<uint8_t> str;
        JsonStringifier::AppendDoubleToFastStringBuilder(str, testCase.value);
        std::string result(reinterpret_cast<const char*>(str.GetBuffer()), str.GetLength());
        EXPECT_STREQ(testCase.expected, result.c_str());
    }
}

HWTEST_F_L0(JsonStringifierTest, ConvertToCStringAndAppend_01)
{
    struct TestCase {
        JSTaggedValue value;
        const char* expected;
    };
    TestCase testCases[] = {
        { JSTaggedValue(NAN), "NaN" },
        { JSTaggedValue(INFINITY), "Infinity" },
        { JSTaggedValue(42), "42" },
        { JSTaggedValue(-3.14), "-3.14" }
    };
    for (const auto& testCase : testCases) {
        JsonStringifier::FastStringBuilder<uint8_t> str;
        if (testCase.value.IsInt()) {
            JsonStringifier::AppendIntToFastStringBuilder(str, testCase.value.GetInt());
        } else {
            JsonStringifier::AppendDoubleToFastStringBuilder(str, testCase.value.GetDouble());
        }
        std::string result(reinterpret_cast<const char*>(str.GetBuffer()), str.GetLength());
        EXPECT_STREQ(testCase.expected, result.c_str());
    }
}

HWTEST_F_L0(JsonStringifierTest, SerializeFastArrayPrimitive_01)
{
    JsonStringifier stringifier(thread);
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(0)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    JSHandle<JSTaggedValue> handleValue(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[]", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, SerializeFastArrayPrimitive_02)
{
    JsonStringifier stringifier(thread);
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(5)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    for (uint32_t i = 0; i < 5; i++) {
        JSHandle<JSTaggedValue> handleKey(thread, JSTaggedValue(i));
        JSHandle<JSTaggedValue> handleValue(thread, JSTaggedValue(static_cast<int32_t>(i * 10)));
        JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey, handleValue);
    }
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[0,10,20,30,40]", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, SerializeFastArrayPrimitive_03)
{
    JsonStringifier stringifier(thread);
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(4)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(thread, JSTaggedValue::Null());
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey0, handleValue0);
    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> handleValue1(thread, JSTaggedValue::True());
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey1, handleValue1);
    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(thread, JSTaggedValue::False());
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);
    JSHandle<JSTaggedValue> handleKey3(thread, JSTaggedValue(3));
    JSHandle<JSTaggedValue> handleValue3(thread, JSTaggedValue(static_cast<int32_t>(42)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey3, handleValue3);
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("[null,true,false,42]", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, SerializeFastArrayPrimitive_04)
{
    JsonStringifier stringifier(thread);
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(3)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(thread, JSTaggedValue(3.14159));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey0, handleValue0);
    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> handleValue1(thread, JSTaggedValue(-2.71828));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey1, handleValue1);
    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(thread, JSTaggedValue(static_cast<int32_t>(100)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("3.14159") != CString::npos);
    EXPECT_TRUE(result.find("-2.71828") != CString::npos);
    EXPECT_TRUE(result.find("100") != CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, HasSymbolProperties_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("normalKey"));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\"normalKey\":1}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, MayHaveInterestingProperties_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("a"));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("b"));
    JSHandle<JSTaggedValue> value2(thread, JSTaggedValue(2));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key2, value2);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\"a\":1,\"b\":2}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, MayHaveInterestingProperties_02)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> proto(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> protoKey(factory->NewFromASCII("protoProp"));
    JSHandle<JSTaggedValue> protoValue(thread, JSTaggedValue(100));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(proto), protoKey, protoValue);
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> protoHandle(thread, proto.GetTaggedValue());
    JSObject::SetPrototype(thread, jsObject, protoHandle);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("ownProp"));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\"ownProp\":1}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, LargeArrayFastPath_01)
{
    JsonStringifier stringifier(thread);
    constexpr uint32_t arraySize = 1000;
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(arraySize)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    for (uint32_t i = 0; i < arraySize; i++) {
        JSHandle<JSTaggedValue> handleKey(thread, JSTaggedValue(i));
        JSHandle<JSTaggedValue> handleValue(thread, JSTaggedValue(static_cast<int32_t>(i)));
        JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey, handleValue);
    }
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("0") != CString::npos);
    EXPECT_TRUE(result.find("999") != CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, MixedArrayValues_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(6)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(thread, JSTaggedValue::Null());
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey0, handleValue0);
    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> handleValue1(factory->NewFromASCII("string"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey1, handleValue1);
    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(thread, JSTaggedValue(static_cast<int32_t>(42)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);
    JSHandle<JSTaggedValue> handleKey3(thread, JSTaggedValue(3));
    JSHandle<JSTaggedValue> handleValue3(thread, JSTaggedValue(3.14));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey3, handleValue3);
    JSHandle<JSTaggedValue> handleKey4(thread, JSTaggedValue(4));
    JSHandle<JSTaggedValue> handleValue4(thread, JSTaggedValue::True());
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey4, handleValue4);
    JSHandle<JSTaggedValue> handleKey5(thread, JSTaggedValue(5));
    JSHandle<JSTaggedValue> handleValue5(thread, JSTaggedValue::Undefined());
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey5, handleValue5);
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("null") != CString::npos);
    EXPECT_TRUE(result.find("\"string\"") != CString::npos);
    EXPECT_TRUE(result.find("42") != CString::npos);
    EXPECT_TRUE(result.find("3.14") != CString::npos);
    EXPECT_TRUE(result.find("true") != CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, StringEscapeSIMD_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    constexpr size_t longStrLen = 100;
    CString longStr;
    for (size_t i = 0; i < longStrLen; i++) {
        longStr += "a";
    }
    JSHandle<JSTaggedValue> handleStr(factory->NewFromASCII(longStr.c_str()));
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<EcmaString> ecmaStr(handleStr);
    JsonStringifier::FastStringBuilder<uint8_t> builder;
    JsonHelper::AppendValueToQuotedString(
        common::Span<const uint8_t>(reinterpret_cast<const uint8_t*>(longStr.c_str()), longStr.length()), builder);
    std::string result(reinterpret_cast<const char*>(builder.GetBuffer()), builder.GetLength());
    EXPECT_EQ(result.length(), longStrLen + 2);
}

HWTEST_F_L0(JsonStringifierTest, StringEscapeSIMD_02)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    constexpr size_t longStrLen = 100;
    CString longStr;
    for (size_t i = 0; i < longStrLen; i++) {
        if (i == 50) {
            longStr += "\"";
        } else {
            longStr += "a";
        }
    }
    JSHandle<JSTaggedValue> handleStr(factory->NewFromASCII(longStr.c_str()));
    JsonStringifier::FastStringBuilder<uint8_t> builder;
    JsonHelper::AppendValueToQuotedString(
        common::Span<const uint8_t>(reinterpret_cast<const uint8_t*>(longStr.c_str()), longStr.length()), builder);
    std::string result(reinterpret_cast<const char*>(builder.GetBuffer()), builder.GetLength());
    EXPECT_TRUE(result.find("\\\"") != std::string::npos);
}

HWTEST_F_L0(JsonStringifierTest, StringEscapeSIMD_03)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    constexpr size_t longStrLen = 100;
    CString longStr;
    for (size_t i = 0; i < longStrLen; i++) {
        if (i % 10 == 0) {
            longStr += "\n";
        } else {
            longStr += "a";
        }
    }
    JSHandle<JSTaggedValue> handleStr(factory->NewFromASCII(longStr.c_str()));
    JsonStringifier::FastStringBuilder<uint8_t> builder;
    JsonHelper::AppendValueToQuotedString(
        common::Span<const uint8_t>(reinterpret_cast<const uint8_t*>(longStr.c_str()), longStr.length()), builder);
    std::string result(reinterpret_cast<const char*>(builder.GetBuffer()), builder.GetLength());
    EXPECT_TRUE(result.find("\\n") != std::string::npos);
}

HWTEST_F_L0(JsonStringifierTest, ArrayWithHoles_01)
{
    JsonStringifier stringifier(thread);
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(10)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(thread, JSTaggedValue(static_cast<int32_t>(1)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey0, handleValue0);
    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(thread, JSTaggedValue(static_cast<int32_t>(3)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);
    JSHandle<JSTaggedValue> handleKey4(thread, JSTaggedValue(4));
    JSHandle<JSTaggedValue> handleValue4(thread, JSTaggedValue(static_cast<int32_t>(5)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey4, handleValue4);
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("null") != CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, MultipleStringifySameObject_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("a"));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("b"));
    JSHandle<JSTaggedValue> value2(thread, JSTaggedValue(2));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key2, value2);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    for (int i = 0; i < 5; i++) {
        JsonStringifier str(thread);
        JSHandle<JSTaggedValue> resultString = str.Stringify(handleValue, handleReplacer, handleGap);
        EXPECT_TRUE(resultString->IsString());
        JSHandle<EcmaString> handleEcmaStr(resultString);
        EXPECT_STREQ("{\"a\":1,\"b\":2}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
    }
}

HWTEST_F_L0(JsonStringifierTest, ObjectWithDeletedProperty_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("a"));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("b"));
    JSHandle<JSTaggedValue> value2(thread, JSTaggedValue(2));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key2, value2);
    JSHandle<JSTaggedValue> key3(factory->NewFromASCII("c"));
    JSHandle<JSTaggedValue> value3(thread, JSTaggedValue(3));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key3, value3);
    JSObject::DeleteProperty(thread, jsObject, key2);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("\"b\"") == CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, ObjectWithAccessor_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("normal"));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\"normal\":1}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, JSHClassFlags_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    EXPECT_TRUE(*jsObject != nullptr);
    JSHandle<JSHClass> hclass(thread, jsObject->GetJSHClass());
    EXPECT_TRUE(hclass->MayHaveInterestingProperties());
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("test"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key, value);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
}

HWTEST_F_L0(JsonStringifierTest, DoubleInfinity_01)
{
    JsonStringifier stringifier(thread);
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(3)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(thread, JSTaggedValue(std::numeric_limits<double>::infinity()));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey0, handleValue0);
    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> handleValue1(thread, JSTaggedValue(-std::numeric_limits<double>::infinity()));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey1, handleValue1);
    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(thread, JSTaggedValue(std::nan("")));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("null") != CString::npos);
}
HWTEST_F_L0(JsonStringifierTest, ShouldSerializeKey_NoSymbol_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("name"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("test"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    JSHandle<JSTaggedValue> key2(factory->NewFromASCII("age"));
    JSHandle<JSTaggedValue> value2(thread, JSTaggedValue(static_cast<int32_t>(25)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key2, value2);
    
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("\"name\"") != CString::npos);
    EXPECT_TRUE(result.find("\"age\"") != CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, ShouldSerializeKey_WithSymbol_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("name"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("test"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    
    JSHandle<JSTaggedValue> hiddenName(factory->NewFromASCII("hidden"));
    JSHandle<JSTaggedValue> symbolKey(factory->NewPublicSymbol(hiddenName));
    JSHandle<JSTaggedValue> symbolValue(factory->NewFromASCII("symbolData"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), symbolKey, symbolValue);
    
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("\"name\"") != CString::npos);
    EXPECT_TRUE(result.find("hidden") == CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, ShouldSerializeKey_EnumerableCheck_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("enumerable"));
    JSHandle<JSTaggedValue> value1(factory->NewFromASCII("visible"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key1, value1);
    
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{\"enumerable\":\"visible\"}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, ShouldSerializeKey_MixedTypes_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    
    for (int i = 0; i < 20; i++) {
        std::string keyStr = "key" + std::to_string(i);
        JSHandle<JSTaggedValue> key(factory->NewFromASCII(keyStr.c_str()));
        JSHandle<JSTaggedValue> value(thread, JSTaggedValue(static_cast<int32_t>(i * 5)));
        JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), key, value);
    }
    
    JSHandle<JSTaggedValue> symName(factory->NewFromASCII("sym"));
    JSHandle<JSTaggedValue> symbolKey(factory->NewPublicSymbol(symName));
    JSHandle<JSTaggedValue> symbolValue(thread, JSTaggedValue(999));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(jsObject), symbolKey, symbolValue);
    
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("\"key0\":0") != CString::npos);
    EXPECT_TRUE(result.find("\"key19\":95") != CString::npos);
    EXPECT_TRUE(result.find("sym") == CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, ShouldSerializeKey_EmptyObject_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("{}", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, ShouldSerializeKey_NestedObject_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    
    JSHandle<JSObject> innerObj(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> innerKey1(factory->NewFromASCII("innerKey"));
    JSHandle<JSTaggedValue> innerValue1(factory->NewFromASCII("innerValue"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(innerObj), innerKey1, innerValue1);
    
    JSHandle<JSObject> outerObj(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> outerKey(factory->NewFromASCII("nested"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(outerObj), outerKey, JSHandle<JSTaggedValue>(innerObj));
    
    JSHandle<JSTaggedValue> handleValue(thread, outerObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("\"nested\"") != CString::npos);
    EXPECT_TRUE(result.find("\"innerKey\"") != CString::npos);
}

HWTEST_F_L0(JsonStringifierTest, ShouldSerializeKey_ArrayWithObject_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    
    JSArray *handleArr =
        JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(3)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> handleObj(thread, handleArr);
    
    JSHandle<JSTaggedValue> handleKey0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> handleValue0(thread, JSTaggedValue(static_cast<int32_t>(1)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey0, handleValue0);
    
    JSHandle<JSObject> elemObj(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> elemKey(factory->NewFromASCII("elem"));
    JSHandle<JSTaggedValue> elemValue(factory->NewFromASCII("objValue"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(elemObj), elemKey, elemValue);
    
    JSHandle<JSTaggedValue> handleKey1(thread, JSTaggedValue(1));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey1, JSHandle<JSTaggedValue>(elemObj));
    
    JSHandle<JSTaggedValue> handleKey2(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> handleValue2(thread, JSTaggedValue(static_cast<int32_t>(3)));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(handleObj), handleKey2, handleValue2);
    
    JSHandle<JSTaggedValue> handleValueArr(thread, handleObj.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValueArr, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    CString result = EcmaStringAccessor(handleEcmaStr).ToCString(thread);
    EXPECT_TRUE(result.find("1") != CString::npos);
    EXPECT_TRUE(result.find("\"elem\"") != CString::npos);
    EXPECT_TRUE(result.find("3") != CString::npos);
}

static JSTaggedValue ToJSONReturnNull([[maybe_unused]] EcmaRuntimeCallInfo *argv)
{
    return JSTaggedValue(JSTaggedValue::Null());
}

HWTEST_F_L0(JsonStringifierTest, MayHaveInterestingProperties_MarkerNotExist_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JsonStringifier stringifier(thread);
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> proto(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSFunction> toJsonFunc = factory->NewJSFunction(globalEnv, reinterpret_cast<void *>(ToJSONReturnNull));
    JSHandle<JSTaggedValue> toJsonKey(factory->NewFromASCII("toJSON"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(proto), toJsonKey,
                          JSHandle<JSTaggedValue>(toJsonFunc));
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> protoHandle(thread, proto.GetTaggedValue());
    JSObject::SetPrototype(thread, jsObject, protoHandle);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> resultString = stringifier.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(resultString->IsString());
    JSHandle<EcmaString> handleEcmaStr(resultString);
    EXPECT_STREQ("null", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, MayHaveInterestingProperties_ProtoChange_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> proto(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> protoHandle(thread, proto.GetTaggedValue());
    JSObject::SetPrototype(thread, jsObject, protoHandle);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JsonStringifier stringifier1(thread);
    JSHandle<JSTaggedValue> result1 = stringifier1.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(result1->IsString());
    EXPECT_STREQ("{}", EcmaStringAccessor(JSHandle<EcmaString>(result1)).ToCString(thread).c_str());
    JSHandle<JSFunction> toJsonFunc = factory->NewJSFunction(globalEnv, reinterpret_cast<void *>(ToJSONReturnNull));
    JSHandle<JSTaggedValue> toJsonKey(factory->NewFromASCII("toJSON"));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(proto), toJsonKey,
                          JSHandle<JSTaggedValue>(toJsonFunc));
    JsonStringifier stringifier2(thread);
    JSHandle<JSTaggedValue> result2 = stringifier2.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(result2->IsString());
    EXPECT_STREQ("null", EcmaStringAccessor(JSHandle<EcmaString>(result2)).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, MayHaveInterestingProperties_MarkerNotChanged_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSObject> proto(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSObject> jsObject(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc));
    JSHandle<JSTaggedValue> protoHandle(thread, proto.GetTaggedValue());
    JSObject::SetPrototype(thread, jsObject, protoHandle);
    JSHandle<JSTaggedValue> handleValue(thread, jsObject.GetTaggedValue());
    JSHandle<JSTaggedValue> handleReplacer(thread, JSTaggedValue::Undefined());
    JSHandle<JSTaggedValue> handleGap(thread, JSTaggedValue::Undefined());
    JsonStringifier stringifier1(thread);
    JSHandle<JSTaggedValue> result1 = stringifier1.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(result1->IsString());
    EXPECT_STREQ("{}", EcmaStringAccessor(JSHandle<EcmaString>(result1)).ToCString(thread).c_str());
    JsonStringifier stringifier2(thread);
    JSHandle<JSTaggedValue> result2 = stringifier2.Stringify(handleValue, handleReplacer, handleGap);
    EXPECT_TRUE(result2->IsString());
    EXPECT_STREQ("{}", EcmaStringAccessor(JSHandle<EcmaString>(result2)).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_ReplacerArrayDedupPrimitives_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> handleObj = JSHandle<JSTaggedValue>(thread, CreateBaseJSObject(thread, "z"));
    JSHandle<JSTaggedValue> twoKey(factory->NewFromASCII("2"));
    JSObject::SetProperty(thread, handleObj, twoKey, JSHandle<JSTaggedValue>(thread, JSTaggedValue(5)));

    JSArray *arr = JSArray::Cast(JSArray::ArrayCreate(thread, JSTaggedNumber(6)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> replacerObj(thread, arr);
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    JSHandle<JSTaggedValue> zKey(factory->NewFromASCII("z"));
    JSHandle<JSTaggedValue> xKey(factory->NewFromASCII("x"));
    JSHandle<JSTaggedValue> num1(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> num2(thread, JSTaggedValue(2));
    JSHandle<JSPrimitiveRef> boxedX = factory->NewJSString(xKey, undefined);
    JSHandle<JSPrimitiveRef> boxedNum = factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_NUMBER, num2);
    JSHandle<JSTaggedValue> boxedXVal(thread, boxedX.GetTaggedValue());
    JSHandle<JSTaggedValue> boxedNumVal(thread, boxedNum.GetTaggedValue());

    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(replacerObj),
                          JSHandle<JSTaggedValue>(thread, JSTaggedValue(0)), zKey);
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(replacerObj),
                          JSHandle<JSTaggedValue>(thread, JSTaggedValue(1)), zKey);
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(replacerObj),
                          JSHandle<JSTaggedValue>(thread, JSTaggedValue(2)), num1);
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(replacerObj),
                          JSHandle<JSTaggedValue>(thread, JSTaggedValue(3)), boxedXVal);
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(replacerObj),
                          JSHandle<JSTaggedValue>(thread, JSTaggedValue(4)), boxedNumVal);
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(replacerObj),
                          JSHandle<JSTaggedValue>(thread, JSTaggedValue(5)),
                          JSHandle<JSTaggedValue>(thread, JSTaggedValue::True()));

    JSHandle<JSTaggedValue> handleReplacer(thread, replacerObj.GetTaggedValue());
    JsonStringifier stringifier(thread);
    JSHandle<JSTaggedValue> result = stringifier.Stringify(handleObj, handleReplacer, undefined);
    ASSERT_TRUE(result->IsString());
    EXPECT_STREQ("{\"z\":1,\"x\":3.6,\"2\":5}",
                 EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_BoxedGap_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> handleObj = JSHandle<JSTaggedValue>(thread, CreateBaseJSObject(thread, "z"));
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();

    // Boxed number gap is clamped to 10 spaces.
    JSHandle<JSTaggedValue> numVal(thread, JSTaggedValue(50));
    JSHandle<JSPrimitiveRef> boxedNum = factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_NUMBER, numVal);
    JSHandle<JSTaggedValue> gapNum(thread, boxedNum.GetTaggedValue());
    JsonStringifier stringifier1(thread);
    JSHandle<JSTaggedValue> result1 = stringifier1.Stringify(handleObj, undefined, gapNum);
    ASSERT_TRUE(result1->IsString());
    EXPECT_STREQ("{\n          \"z\": 1,\n          \"x\": 3.6,\n          \"y\": \"abc\"\n}",
                 EcmaStringAccessor(JSHandle<EcmaString>(result1)).ToCString(thread).c_str());

    // Boxed UTF16 string gap switches output encoding to two bytes.
    JSHandle<EcmaString> gapStr = factory->NewFromUtf16(u"中国");
    JSHandle<JSTaggedValue> gapStrVal(thread, gapStr.GetTaggedValue());
    JSHandle<JSPrimitiveRef> boxedStr = factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_STRING, gapStrVal);
    JSHandle<JSTaggedValue> gapString(thread, boxedStr.GetTaggedValue());
    JsonStringifier stringifier2(thread);
    JSHandle<JSTaggedValue> result2 = stringifier2.Stringify(handleObj, undefined, gapString);
    ASSERT_TRUE(result2->IsString());
    std::u16string expected = u"{\n中国\"z\": 1,\n中国\"x\": 3.6,\n中国\"y\": \"abc\"\n}";
    JSHandle<EcmaString> expectedStr = factory->NewFromUtf16(
        reinterpret_cast<const uint16_t *>(expected.data()), static_cast<uint32_t>(expected.size()));
    EXPECT_EQ(EcmaStringAccessor::Compare(instance, expectedStr, JSHandle<EcmaString>(result2)), 0);
}

HWTEST_F_L0(JsonStringifierTest, Stringify_Utf16StringEscaping_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    const uint16_t raw[] = {u'A', 0x4E2D, 0xD83D, 0xDE00, 0xD800, u'\n'};
    JSHandle<EcmaString> rawStr = factory->NewFromUtf16(raw, static_cast<uint32_t>(sizeof(raw) / sizeof(raw[0])));
    JSHandle<JSTaggedValue> value(thread, rawStr.GetTaggedValue());
    JsonStringifier stringifier(thread);
    JSHandle<JSTaggedValue> result = stringifier.Stringify(value, undefined, undefined);
    ASSERT_TRUE(result->IsString());

    std::u16string expected;
    expected.push_back(u'"');
    expected.push_back(u'A');
    expected.push_back(0x4E2D);
    expected.push_back(0xD83D);
    expected.push_back(0xDE00);
    expected += u"\\ud800";
    expected += u"\\n";
    expected.push_back(u'"');
    JSHandle<EcmaString> expectedStr = factory->NewFromUtf16(
        reinterpret_cast<const uint16_t *>(expected.data()), static_cast<uint32_t>(expected.size()));
    EXPECT_EQ(EcmaStringAccessor::Compare(instance, expectedStr, JSHandle<EcmaString>(result)), 0);
}

HWTEST_F_L0(JsonStringifierTest, Stringify_BigIntAndPrimitiveRefs_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    JSHandle<BigInt> bigint = BigInt::Int64ToBigInt(thread, -1234567890123LL);
    JSHandle<JSTaggedValue> bigintVal(thread, bigint.GetTaggedValue());
    {
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(bigintVal, undefined, undefined);
        EXPECT_TRUE(result->IsException());
        EXPECT_TRUE(thread->HasPendingException());
        thread->ClearExceptionAndExtraErrorMessage();
    }
    {
        JsonStringifier stringifier(thread, TransformType::BIGINT);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(bigintVal, undefined, undefined);
        ASSERT_TRUE(result->IsString());
        EXPECT_STREQ("-1234567890123",
                     EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread).c_str());
    }
    {
        JSHandle<JSTaggedValue> infVal(thread, JSTaggedValue(std::numeric_limits<double>::infinity()));
        JSHandle<JSPrimitiveRef> boxedInf = factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_NUMBER, infVal);
        JSHandle<JSTaggedValue> boxedInfVal(thread, boxedInf.GetTaggedValue());
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(boxedInfVal, undefined, undefined);
        ASSERT_TRUE(result->IsString());
        EXPECT_STREQ("null", EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread).c_str());
    }
    {
        JSHandle<JSTaggedValue> boolVal(thread, JSTaggedValue::True());
        JSHandle<JSPrimitiveRef> boxedBool = factory->NewJSPrimitiveRef(PrimitiveType::PRIMITIVE_BOOLEAN, boolVal);
        JSHandle<JSTaggedValue> boxedBoolVal(thread, boxedBool.GetTaggedValue());
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(boxedBoolVal, undefined, undefined);
        ASSERT_TRUE(result->IsString());
        EXPECT_STREQ("true", EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread).c_str());
    }
}

HWTEST_F_L0(JsonStringifierTest, Stringify_CircularStructure_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    {
        JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);
        JSHandle<JSTaggedValue> key(factory->NewFromASCII("self"));
        JSObject::SetProperty(thread, obj, key, JSHandle<JSTaggedValue>(obj));
        JSHandle<JSTaggedValue> value(thread, obj.GetTaggedValue());
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(value, undefined, undefined);
        EXPECT_TRUE(result->IsException());
        EXPECT_TRUE(thread->HasPendingException());
        thread->ClearExceptionAndExtraErrorMessage();
    }
    {
        JSArray *arr = JSArray::Cast(
            JSArray::ArrayCreate(thread, JSTaggedNumber(1)).GetTaggedValue().GetTaggedObject());
        JSHandle<JSObject> arrObj(thread, arr);
        JSHandle<JSTaggedValue> key0(thread, JSTaggedValue(0));
        JSObject::SetProperty(thread, arrObj, key0, JSHandle<JSTaggedValue>(arrObj));
        JSHandle<JSTaggedValue> value(thread, arrObj.GetTaggedValue());
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(value, undefined, undefined);
        EXPECT_TRUE(result->IsException());
        EXPECT_TRUE(thread->HasPendingException());
        thread->ClearExceptionAndExtraErrorMessage();
    }
}

HWTEST_F_L0(JsonStringifierTest, Stringify_MapKeysAndDeleted_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();
    JsonStringifier stringifier(thread, TransformType::SENDABLE);
    JSHandle<JSMap> map = CreateJSMap(thread);
    JSHandle<JSTaggedValue> numKey(thread, JSTaggedValue(42));
    JSHandle<JSTaggedValue> numVal(factory->NewFromASCII("v"));
    JSMap::Set(thread, map, numKey, numVal);
    JSHandle<JSTaggedValue> delKey(factory->NewFromASCII("del"));
    JSHandle<JSTaggedValue> delVal(factory->NewFromASCII("x"));
    JSMap::Set(thread, map, delKey, delVal);
    JSMap::Delete(thread, map, delKey);
    JSHandle<JSTaggedValue> undefKey(factory->NewFromASCII("u"));
    JSHandle<JSTaggedValue> undefVal(thread, JSTaggedValue::Undefined());
    JSMap::Set(thread, map, undefKey, undefVal);

    JSHandle<JSTaggedValue> value(map);
    JSHandle<JSTaggedValue> result = stringifier.Stringify(value, undefined, undefined);
    ASSERT_TRUE(result->IsString());
    EXPECT_STREQ("{\"42\":\"v\"}",
                 EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread).c_str());
}

HWTEST_F_L0(JsonStringifierTest, Stringify_ElementsAndKeysWithGap_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();

    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);
    JSHandle<JSTaggedValue> key0(factory->NewFromASCII("0"));
    JSHandle<JSTaggedValue> value0(thread, JSTaggedValue(11));
    JSObject::SetProperty(thread, obj, key0, value0);
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("1"));
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(22));
    JSObject::SetProperty(thread, obj, key1, value1);
    JSHandle<JSTaggedValue> keyA(factory->NewFromASCII("alpha"));
    JSHandle<JSTaggedValue> valueA(factory->NewFromASCII("beta"));
    JSObject::SetProperty(thread, obj, keyA, valueA);

    JSHandle<JSTaggedValue> objValue(thread, obj.GetTaggedValue());
    JSHandle<JSTaggedValue> gap(factory->NewFromASCII("  "));
    {
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(objValue, undefined, gap);
        ASSERT_TRUE(result->IsString());
        CString cstr = EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread);
        EXPECT_TRUE(cstr.find("alpha") != CString::npos);
        EXPECT_TRUE(cstr.find("\n") != CString::npos);
    }
    {
        JSArray *arr = JSArray::Cast(
            JSArray::ArrayCreate(thread, JSTaggedNumber(2)).GetTaggedValue().GetTaggedObject());
        JSHandle<JSObject> replacer(thread, arr);
        JSObject::SetProperty(thread, replacer, JSHandle<JSTaggedValue>(thread, JSTaggedValue(0)), keyA);
        JSHandle<JSTaggedValue> keyB(factory->NewFromASCII("missing"));
        JSObject::SetProperty(thread, replacer, JSHandle<JSTaggedValue>(thread, JSTaggedValue(1)), keyB);
        JSHandle<JSTaggedValue> replacerValue(thread, replacer.GetTaggedValue());
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(objValue, replacerValue, gap);
        ASSERT_TRUE(result->IsString());
        CString cstr = EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread);
        EXPECT_TRUE(cstr.find("alpha") != CString::npos);
    }
}

HWTEST_F_L0(JsonStringifierTest, Stringify_Proxy_01)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    EcmaVM *ecmaVM = thread->GetEcmaVM();
    JSHandle<GlobalEnv> globalEnv = ecmaVM->GetGlobalEnv();
    JSHandle<JSTaggedValue> objectFunc(globalEnv->GetObjectFunction());
    JSHandle<JSTaggedValue> undefined = thread->GlobalConstants()->GetHandledUndefined();

    JSArray *rawTarget = JSArray::Cast(
        JSArray::ArrayCreate(thread, JSTaggedNumber(2)).GetTaggedValue().GetTaggedObject());
    JSHandle<JSObject> target(thread, rawTarget);
    JSHandle<JSTaggedValue> key0(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> val0(thread, JSTaggedValue(3));
    JSObject::SetProperty(thread, target, key0, val0);
    JSHandle<JSTaggedValue> key1(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> val1(factory->NewFromASCII("x"));
    JSObject::SetProperty(thread, target, key1, val1);
    JSHandle<JSObject> handler = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objectFunc), objectFunc);

    JSHandle<JSTaggedValue> targetValue(thread, target.GetTaggedValue());
    JSHandle<JSTaggedValue> handlerValue(thread, handler.GetTaggedValue());
    JSHandle<JSProxy> proxy = factory->NewJSProxy(targetValue, handlerValue);
    JSHandle<JSTaggedValue> proxyValue(thread, proxy.GetTaggedValue());
    JSHandle<JSTaggedValue> gap(factory->NewFromASCII(" "));
    for (int mode = 0; mode < 2; mode++) {
        JsonStringifier stringifier(thread);
        JSHandle<JSTaggedValue> result = stringifier.Stringify(proxyValue, undefined,
            mode == 0 ? undefined : gap);
        ASSERT_TRUE(result->IsString());
        CString cstr = EcmaStringAccessor(JSHandle<EcmaString>(result)).ToCString(thread);
        EXPECT_TRUE(cstr.find("3") != CString::npos);
        EXPECT_TRUE(cstr.find("x") != CString::npos);
    }
}
#endif
}  // namespace panda::test
