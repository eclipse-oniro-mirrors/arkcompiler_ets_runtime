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

#include "ecmascript/ic/ic_info.h"
#include "ecmascript/ic/ic_handler.h"
#include "ecmascript/ic/napi_ic_runtime.h"
#include "ecmascript/ic/profile_type_info.h"
#include "ecmascript/global_env.h"
#include "ecmascript/js_array.h"
#include "ecmascript/js_object.h"
#include "ecmascript/js_tagged_value_wrapper.h"
#include "ecmascript/object_operator.h"
#include "ecmascript/tests/test_helper.h"

#include "ecmascript/base/typed_array_helper-inl.h"
#include "ecmascript/ecma_macros.h"
#include "ecmascript/ic/mega_ic_cache.h"
#include "ecmascript/ic/property_box.h"
#include "ecmascript/interpreter/slow_runtime_stub.h"
#include "ecmascript/js_function.h"
#include "ecmascript/js_primitive_ref.h"
#include "ecmascript/js_proxy.h"
#include "ecmascript/js_typed_array.h"
#include "ecmascript/shared_objects/js_shared_array.h"
#include "ecmascript/shared_objects/js_shared_map.h"
#include "ecmascript/shared_objects/js_shared_set.h"
using namespace panda::ecmascript;

namespace panda::test {
class ProfileTypeInfoTest : public testing::Test {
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
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
    }

    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

/**
 * @tc.name: ICKindToString
 * @tc.desc: Convert its name into a string according to different types of IC.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, ICKindToString)
{
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedLoadIC)).c_str(), "NamedLoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::LoadIC)).c_str(), "LoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedGlobalLoadIC)).c_str(), "NamedGlobalLoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::GlobalLoadIC)).c_str(), "GlobalLoadIC");
}

/**
 * @tc.name: GetICState
 * @tc.desc: Define a TaggedArray object with a length of six. Set different values and convert it into a
 *           profiletypeinfo object.Then define different profiletypeaccessor objects according to each
 *           element in the array, and get the IC state through the "GetICState" function.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, GetICState)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> newValue(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> newArray(factory->NewTaggedArray(2)); // 2 : test case
    JSHandle<JSTaggedValue> newBox(factory->NewPropertyBox(newValue));

    uint32_t arrayLength = 11;
    JSHandle<JSTaggedValue> HandleKey0(factory->NewFromASCII("key0"));
    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(arrayLength);
    handleProfileTypeInfo->SetICSlot(thread, 1, JSTaggedValue::Hole());
    handleProfileTypeInfo->SetICSlot(thread, 2, JSTaggedValue::Hole());
    handleProfileTypeInfo->SetICSlot(thread, 3, newArray.GetTaggedValue());
    handleProfileTypeInfo->SetICSlot(thread, 4, newArray.GetTaggedValue());
    handleProfileTypeInfo->SetICSlot(thread, 5, newBox.GetTaggedValue());
    handleProfileTypeInfo->SetICSlot(thread, 6, newArray.GetTaggedValue());
    handleProfileTypeInfo->SetICSlot(thread, 7, JSTaggedValue::Hole());
    handleProfileTypeInfo->SetICSlot(thread, 8, JSTaggedValue::Undefined());
    handleProfileTypeInfo->SetICSlot(thread, 9, JSTaggedValue::Hole());
    handleProfileTypeInfo->SetICSlot(thread, 10, HandleKey0.GetTaggedValue());

    EXPECT_TRUE(*handleProfileTypeInfo != nullptr);
    ProfileTypeInfoNexus nexus0(thread, handleProfileTypeInfo, 0, ICKind::StoreIC);
    ProfileTypeInfoNexus nexus1(thread, handleProfileTypeInfo, 1, ICKind::GlobalLoadIC);
    ProfileTypeInfoNexus nexus2(thread, handleProfileTypeInfo, 3, ICKind::NamedLoadIC);
    ProfileTypeInfoNexus nexus3(thread, handleProfileTypeInfo, 4, ICKind::LoadIC);
    ProfileTypeInfoNexus nexus4(thread, handleProfileTypeInfo, 5, ICKind::NamedGlobalLoadIC);
    ProfileTypeInfoNexus nexus5(thread, handleProfileTypeInfo, 6, ICKind::GlobalStoreIC);
    ProfileTypeInfoNexus nexus6(thread, handleProfileTypeInfo, 7, ICKind::GlobalLoadIC);
    ProfileTypeInfoNexus nexus7(thread, handleProfileTypeInfo, 9, ICKind::LoadIC);

    EXPECT_EQ(nexus0.GetICState(), ProfileTypeInfoNexus::ICState::UNINIT);
    EXPECT_EQ(nexus1.GetICState(), ProfileTypeInfoNexus::ICState::MEGA);
    EXPECT_EQ(nexus2.GetICState(), ProfileTypeInfoNexus::ICState::POLY);
    EXPECT_EQ(nexus3.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
    EXPECT_EQ(nexus4.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
    EXPECT_EQ(nexus5.GetICState(), ProfileTypeInfoNexus::ICState::MONO);
    EXPECT_EQ(nexus6.GetICState(), ProfileTypeInfoNexus::ICState::MEGA);
    EXPECT_EQ(nexus7.GetICState(), ProfileTypeInfoNexus::ICState::IC_MEGA);
}

/**
 * @tc.name: AddHandlerWithoutKey
 * @tc.desc: Define a TaggedArray object with a length of two.Set values and convert it into a profiletypeinfo
 *           object.Then define profiletypeaccessor objects according to element in the array,profiletypeaccessor
 *           object call "AddHandlerWithoutKey" function to add Handler,This function cannot pass the key value.
 *           When different profiletypeaccessor objects call the AddHandlerWithoutKey function,the handlers stored
 *           in the array are different.Check whether the data stored in the array is the same as expected.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, AddHandlerWithoutKey)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> handleObj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);

    JSHandle<JSTaggedValue> objClassVal(thread, handleObj->GetJSHClass());
    JSHandle<JSTaggedValue> HandlerValue(thread, JSTaggedValue(2));

    JSHandle<TaggedArray> handleTaggedArray = factory->NewTaggedArray(2);
    handleTaggedArray->Set(thread, 0, JSTaggedValue(1));
    handleTaggedArray->Set(thread, 1, JSTaggedValue(2));

    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(4);
    handleProfileTypeInfo->SetICSlot(thread, 2, JSTaggedValue::Hole());

    uint32_t slotId = 0; // test profileData is Undefined
    ProfileTypeInfoNexus handleIcAccessor0(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor0.AddHandlerWithoutKey(objClassVal, HandlerValue);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId).IsWeak());
    EXPECT_EQ(handleProfileTypeInfo->GetICSlot(thread, slotId + 1).GetInt(), 2);

    slotId = 1; // test POLY
    handleProfileTypeInfo->SetICSlot(thread, slotId, handleTaggedArray.GetTaggedValue()); // Reset Value
    ProfileTypeInfoNexus handleIcAccessor1(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor1.AddHandlerWithoutKey(objClassVal, HandlerValue);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId).IsTaggedArray());
    JSHandle<TaggedArray> resultArr1(thread, handleProfileTypeInfo->GetICSlot(thread, slotId));
    EXPECT_EQ(resultArr1->GetLength(), 4U); // 4 = 2 + 2
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId + 1).IsHole());

    slotId = 2; // test MONO to POLY
    handleProfileTypeInfo->SetICSlot(thread, slotId, HandlerValue.GetTaggedValue()); // Reset Value
    ProfileTypeInfoNexus handleIcAccessor2(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor2.AddHandlerWithoutKey(objClassVal, HandlerValue);
    JSHandle<TaggedArray> resultArr2(thread, handleProfileTypeInfo->GetICSlot(thread, slotId));
    EXPECT_EQ(resultArr2->GetLength(), 4U); // POLY_DEFAULT_LEN
    EXPECT_EQ(resultArr2->Get(thread, 0).GetInt(), 2);
    EXPECT_TRUE(resultArr2->Get(thread, 1).IsUndefined());
    EXPECT_TRUE(resultArr2->Get(thread, 2).IsWeak());
    EXPECT_EQ(resultArr2->Get(thread, 3).GetInt(), 2);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId + 1).IsHole());
}

/**
 * @tc.name: AddElementHandler
 * @tc.desc: Define a TaggedArray object with a length of four.Set values and convert it into a profiletypeinfo
 *           object.Then define profiletypeaccessor objects according to element in the array,profiletypeaccessor
 *           object call "AddElementHandler" function to add Handler,This function pass the class value/key value.
 *           When different profiletypeaccessor objects call the AddHandlerWithoutKey function,the handlers stored
 *           in the array are different.Check whether the data stored in the array is the same as expected.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, AddElementHandler)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> handleObj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);

    JSHandle<JSTaggedValue> objClassVal(thread, handleObj->GetJSHClass());
    JSHandle<JSTaggedValue> HandlerValue(thread, JSTaggedValue(3));

    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(4);

    uint32_t slotId = 0;
    ProfileTypeInfoNexus handleIcAccessor0(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor0.AddElementHandler(objClassVal, HandlerValue);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, 0).IsWeak());
    EXPECT_EQ(handleProfileTypeInfo->GetICSlot(thread, 1).GetInt(), 3);
}

/**
 * @tc.name: AddHandlerWithKey
 * @tc.desc: Define a TaggedArray object with a length of two.Set values and convert it into a profiletypeinfo
 *           object.Then define profiletypeaccessor objects according to element in the array,profiletypeaccessor
 *           object call "AddHandlerWithKey" function to add Handler,This function pass the key value/class value
 *           and handler value.When different profiletypeaccessor objects call the AddHandlerWithoutKey function,
 *           the handlers stored in the array are different.Check whether the data stored in the array is the same
 *           as expected.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, AddHandlerWithKey)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> handleObj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);

    JSHandle<JSTaggedValue> objClassVal(thread, handleObj->GetJSHClass());
    JSHandle<JSTaggedValue> HandlerValue(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> HandleKey0(factory->NewFromASCII("key0"));
    JSHandle<JSTaggedValue> HandleKey1(factory->NewFromASCII("key1"));

    JSHandle<TaggedArray> handleTaggedArray = factory->NewTaggedArray(2);
    handleTaggedArray->Set(thread, 0, JSTaggedValue(1));
    handleTaggedArray->Set(thread, 1, JSTaggedValue(2));

    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(4);
    handleProfileTypeInfo->SetICSlot(thread, 2, handleTaggedArray.GetTaggedValue());
    handleProfileTypeInfo->SetICSlot(thread, 3, handleTaggedArray.GetTaggedValue());

    uint32_t slotId = 0; // test profileData is Undefined
    ProfileTypeInfoNexus handleIcAccessor0(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor0.AddHandlerWithKey(HandleKey1, objClassVal, HandlerValue);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, 0).IsString());
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, 1).IsTaggedArray());

    slotId = 1; // test profileData is equal the key
    handleProfileTypeInfo->SetICSlot(thread, slotId, HandleKey1.GetTaggedValue()); // Reset Value
    ProfileTypeInfoNexus handleIcAccessor1(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor1.AddHandlerWithKey(HandleKey1, objClassVal, HandlerValue);
    JSHandle<TaggedArray> resultArr1(thread, handleProfileTypeInfo->GetICSlot(thread, slotId + 1));
    EXPECT_EQ(resultArr1->GetLength(), 4U); // 4 = 2 + 2

    slotId = 2; // test profileData is not equal the key
    ProfileTypeInfoNexus handleIcAccessor2(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor2.AddHandlerWithKey(HandleKey0, objClassVal, HandlerValue);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId).IsHole());
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId + 1).IsHole());
}

/**
 * @tc.name: AddGlobalHandlerKey
 * @tc.desc: Define a TaggedArray object with a length of two.Set values and convert it into a profiletypeinfo
 *           object.Then define profiletypeaccessor objects according to element in the array,different
 *           IcAccessor objects call the "AddGlobalHandlerKey" function,the data stored in the array in
 *           the object is different.This function pass the key value/handler value,Check whether the data stored
 *           in the array is the same as expected.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, AddGlobalHandlerKey)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> HandlerValue(thread, JSTaggedValue(222));
    JSHandle<TaggedArray> handleTaggedArray = factory->NewTaggedArray(2);
    handleTaggedArray->Set(thread, 0, JSTaggedValue(111));
    handleTaggedArray->Set(thread, 1, JSTaggedValue(333));
    JSHandle<JSTaggedValue> arrayKey(factory->NewFromASCII("array"));

    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(2);
    handleProfileTypeInfo->SetICSlot(thread, 1, handleTaggedArray.GetTaggedValue());

    uint32_t slotId = 0;
    ProfileTypeInfoNexus handleIcAccessor0(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor0.AddGlobalHandlerKey(arrayKey, HandlerValue);
    JSHandle<TaggedArray> resultArr1(thread, handleProfileTypeInfo->GetICSlot(thread, slotId));
    EXPECT_EQ(resultArr1->GetLength(), 2U);
    EXPECT_TRUE(resultArr1->Get(thread, 0).IsWeak());
    EXPECT_EQ(resultArr1->Get(thread, 1).GetInt(), 222);

    slotId = 1;
    ProfileTypeInfoNexus handleIcAccessor1(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleIcAccessor1.AddGlobalHandlerKey(arrayKey, HandlerValue);
    JSHandle<TaggedArray> resultArr2(thread, handleProfileTypeInfo->GetICSlot(thread, slotId));
    EXPECT_EQ(resultArr2->GetLength(), 4U);
    EXPECT_TRUE(resultArr2->Get(thread, 0).IsWeak());
    EXPECT_EQ(resultArr2->Get(thread, 1).GetInt(), 222);
    EXPECT_EQ(resultArr2->Get(thread, 2).GetInt(), 111);
    EXPECT_EQ(resultArr2->Get(thread, 3).GetInt(), 333);
}

/**
 * @tc.name: AddGlobalRecordHandler
 * @tc.desc: Define a TaggedArray object with a length of two.Set no values and convert it into a profiletypeinfo
 *           object.Then define profiletypeaccessor objects according to element in the array,different
 *           IcAccessor objects call the "AddGlobalRecordHandler" function,the data stored in the array in
 *           the object is the same.This function pass the handler value,Check whether the data stored
 *           in the array is the same as expected.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, AddGlobalRecordHandler)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> HandlerValue1(thread, JSTaggedValue(232));
    JSHandle<JSTaggedValue> HandlerValue2(thread, JSTaggedValue(5));

    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(2);
    uint32_t slotId = 0;
    ProfileTypeInfoNexus handleProfileTypeInfoNexus(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleProfileTypeInfoNexus.AddGlobalRecordHandler(HandlerValue1);
    EXPECT_EQ(handleProfileTypeInfo->GetICSlot(thread, slotId).GetInt(), 232);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId + 1).IsUndefined());

    handleProfileTypeInfoNexus.AddGlobalRecordHandler(HandlerValue2);
    EXPECT_EQ(handleProfileTypeInfo->GetICSlot(thread, slotId).GetInt(), 5);
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, slotId + 1).IsUndefined());
}

/**
 * @tc.name: SetAsMega
 * @tc.desc: The function of the "SetAsMega" function is to set the element of the array in the handleProfileTypeInfo
 *           object as hole,so call the "SetAsMega" function to check whether the element of the array is hole.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, SetAsMega)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    uint32_t arrayLength = 2;
    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(arrayLength);
    handleProfileTypeInfo->SetICSlot(thread, 0, JSTaggedValue(111));
    handleProfileTypeInfo->SetICSlot(thread, 1, JSTaggedValue(222));

    EXPECT_TRUE(*handleProfileTypeInfo != nullptr);
    uint32_t slotId = 0;
    ProfileTypeInfoNexus handleProfileTypeInfoNexus(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    handleProfileTypeInfoNexus.SetAsMega();

    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(handleProfileTypeInfo->GetICSlot(thread, 1).IsHole());
}

/**
 * @tc.name: GetWeakRef
 * @tc.desc: The function of this function is to create and get the weakref for The elements in the array of the defined
 *           handleProfileTypeInfo object.call the "GetWeakRef" function is to check whether the elements in the array
 *           have weak data.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, GetWeakRef)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> handleObj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSTaggedValue weakRefValue(handleObj.GetTaggedValue());

    uint32_t arrayLength = 2;
    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(arrayLength);
    EXPECT_TRUE(*handleProfileTypeInfo != nullptr);

    uint32_t slotId = 0;
    ProfileTypeInfoNexus handleProfileTypeInfoNexus(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    EXPECT_TRUE(handleProfileTypeInfoNexus.GetWeakRef(weakRefValue).IsWeak());
}

/**
 * @tc.name: GetRefFromWeak
 * @tc.desc: The function of this function is to get the weakref.The elements in the array of the defined
 *           handleProfileTypeInfo object call the "CreateWeakRef" function to create the data of the weakref.
 *           call the "GetRefFromWeak" function is to check whether the elements in the array have data of calling
 *           "CreateWeakRef".
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, GetRefFromWeak)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();

    JSHandle<JSObject> handleProfileTypeValue = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSTaggedValue handleProfileType(handleProfileTypeValue.GetTaggedValue());
    handleProfileType.CreateWeakRef();

    uint32_t arrayLength = 2;
    JSHandle<ProfileTypeInfo> handleProfileTypeInfo = factory->NewProfileTypeInfo(arrayLength);
    EXPECT_TRUE(*handleProfileTypeInfo != nullptr);

    uint32_t slotId = 0;
    ProfileTypeInfoNexus handleProfileTypeInfoNexus(thread, handleProfileTypeInfo, slotId, ICKind::StoreIC);
    EXPECT_EQ(handleProfileTypeInfoNexus.GetRefFromWeak(handleProfileType).GetTaggedObject(),
                                                                           handleProfileType.GetTaggedWeakRef());
}

/**
 * @tc.name: ICKindUtilityFunctions
 * @tc.desc: Verify every ICKind classifier function returns correct results for all ICKind values.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, ICKindUtilityFunctions)
{
    // IsNamedGlobalIC: true for NamedGlobal{Load,Store,TryLoad,TryStore}IC
    EXPECT_TRUE(IsNamedGlobalIC(ICKind::NamedGlobalLoadIC));
    EXPECT_TRUE(IsNamedGlobalIC(ICKind::NamedGlobalStoreIC));
    EXPECT_TRUE(IsNamedGlobalIC(ICKind::NamedGlobalTryLoadIC));
    EXPECT_TRUE(IsNamedGlobalIC(ICKind::NamedGlobalTryStoreIC));
    EXPECT_FALSE(IsNamedGlobalIC(ICKind::NamedLoadIC));
    EXPECT_FALSE(IsNamedGlobalIC(ICKind::LoadIC));
    EXPECT_FALSE(IsNamedGlobalIC(ICKind::GlobalLoadIC));

    // IsValueGlobalIC: true only for Global{Load,Store}IC
    EXPECT_TRUE(IsValueGlobalIC(ICKind::GlobalLoadIC));
    EXPECT_TRUE(IsValueGlobalIC(ICKind::GlobalStoreIC));
    EXPECT_FALSE(IsValueGlobalIC(ICKind::LoadIC));
    EXPECT_FALSE(IsValueGlobalIC(ICKind::NamedGlobalLoadIC));

    // IsValueNormalIC: true only for Load/StoreIC
    EXPECT_TRUE(IsValueNormalIC(ICKind::LoadIC));
    EXPECT_TRUE(IsValueNormalIC(ICKind::StoreIC));
    EXPECT_FALSE(IsValueNormalIC(ICKind::NamedLoadIC));
    EXPECT_FALSE(IsValueNormalIC(ICKind::GlobalLoadIC));

    // IsValueIC: union of ValueNormal and ValueGlobal
    EXPECT_TRUE(IsValueIC(ICKind::LoadIC));
    EXPECT_TRUE(IsValueIC(ICKind::StoreIC));
    EXPECT_TRUE(IsValueIC(ICKind::GlobalLoadIC));
    EXPECT_TRUE(IsValueIC(ICKind::GlobalStoreIC));
    EXPECT_FALSE(IsValueIC(ICKind::NamedLoadIC));
    EXPECT_FALSE(IsValueIC(ICKind::NamedGlobalLoadIC));

    // IsNamedNormalIC: true only for Named{Load,Store}IC
    EXPECT_TRUE(IsNamedNormalIC(ICKind::NamedLoadIC));
    EXPECT_TRUE(IsNamedNormalIC(ICKind::NamedStoreIC));
    EXPECT_FALSE(IsNamedNormalIC(ICKind::LoadIC));
    EXPECT_FALSE(IsNamedNormalIC(ICKind::NamedGlobalLoadIC));

    // IsNamedIC: union of NamedNormal and NamedGlobal
    EXPECT_TRUE(IsNamedIC(ICKind::NamedLoadIC));
    EXPECT_TRUE(IsNamedIC(ICKind::NamedStoreIC));
    EXPECT_TRUE(IsNamedIC(ICKind::NamedGlobalLoadIC));
    EXPECT_TRUE(IsNamedIC(ICKind::NamedGlobalStoreIC));
    EXPECT_TRUE(IsNamedIC(ICKind::NamedGlobalTryLoadIC));
    EXPECT_TRUE(IsNamedIC(ICKind::NamedGlobalTryStoreIC));
    EXPECT_FALSE(IsNamedIC(ICKind::LoadIC));
    EXPECT_FALSE(IsNamedIC(ICKind::GlobalLoadIC));

    // IsGlobalLoadIC: NamedGlobalLoadIC, GlobalLoadIC, NamedGlobalTryLoadIC
    EXPECT_TRUE(IsGlobalLoadIC(ICKind::NamedGlobalLoadIC));
    EXPECT_TRUE(IsGlobalLoadIC(ICKind::GlobalLoadIC));
    EXPECT_TRUE(IsGlobalLoadIC(ICKind::NamedGlobalTryLoadIC));
    EXPECT_FALSE(IsGlobalLoadIC(ICKind::NamedGlobalStoreIC));
    EXPECT_FALSE(IsGlobalLoadIC(ICKind::LoadIC));
    EXPECT_FALSE(IsGlobalLoadIC(ICKind::GlobalStoreIC));

    // IsGlobalStoreIC: NamedGlobalStoreIC, GlobalStoreIC, NamedGlobalTryStoreIC
    EXPECT_TRUE(IsGlobalStoreIC(ICKind::NamedGlobalStoreIC));
    EXPECT_TRUE(IsGlobalStoreIC(ICKind::GlobalStoreIC));
    EXPECT_TRUE(IsGlobalStoreIC(ICKind::NamedGlobalTryStoreIC));
    EXPECT_FALSE(IsGlobalStoreIC(ICKind::NamedGlobalLoadIC));
    EXPECT_FALSE(IsGlobalStoreIC(ICKind::LoadIC));
    EXPECT_FALSE(IsGlobalStoreIC(ICKind::GlobalLoadIC));

    // IsGlobalIC: union of ValueGlobal and NamedGlobal
    EXPECT_TRUE(IsGlobalIC(ICKind::GlobalLoadIC));
    EXPECT_TRUE(IsGlobalIC(ICKind::GlobalStoreIC));
    EXPECT_TRUE(IsGlobalIC(ICKind::NamedGlobalLoadIC));
    EXPECT_TRUE(IsGlobalIC(ICKind::NamedGlobalStoreIC));
    EXPECT_TRUE(IsGlobalIC(ICKind::NamedGlobalTryLoadIC));
    EXPECT_TRUE(IsGlobalIC(ICKind::NamedGlobalTryStoreIC));
    EXPECT_FALSE(IsGlobalIC(ICKind::LoadIC));
    EXPECT_FALSE(IsGlobalIC(ICKind::StoreIC));
    EXPECT_FALSE(IsGlobalIC(ICKind::NamedLoadIC));
    EXPECT_FALSE(IsGlobalIC(ICKind::NamedStoreIC));
}

/**
 * @tc.name: ICKindToStringComplete
 * @tc.desc: Verify ICKindToString covers all ICKind enum values (extending the existing test).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, ICKindToStringComplete)
{
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedLoadIC)).c_str(), "NamedLoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedStoreIC)).c_str(), "NamedStoreIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::LoadIC)).c_str(), "LoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::StoreIC)).c_str(), "StoreIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedGlobalLoadIC)).c_str(), "NamedGlobalLoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedGlobalStoreIC)).c_str(), "NamedGlobalStoreIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedGlobalTryLoadIC)).c_str(), "NamedGlobalTryLoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::NamedGlobalTryStoreIC)).c_str(), "NamedGlobalTryStoreIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::GlobalLoadIC)).c_str(), "GlobalLoadIC");
    EXPECT_STREQ(CString(ICKindToString(ICKind::GlobalStoreIC)).c_str(), "GlobalStoreIC");
}

/**
 * @tc.name: ICInfoSafeCast
 * @tc.desc: Verify ICInfo::SafeCast returns empty handle for non-ICInfo heap objects
 *           and valid handle for real ICInfo objects.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, ICInfoSafeCast)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();

    // Valid ICInfo should cast successfully
    JSHandle<ICInfo> icInfo = factory->NewICInfo(2);
    JSHandle<JSTaggedValue> icInfoVal(icInfo);
    JSHandle<ICInfo> castResult = ICInfo::SafeCast(icInfoVal);
    EXPECT_FALSE(castResult.IsEmpty());

    // Non-ICInfo heap object (a plain TaggedArray) should fail SafeCast
    JSHandle<TaggedArray> plainArray = factory->NewTaggedArray(2);
    JSHandle<JSTaggedValue> plainVal(plainArray);
    JSHandle<ICInfo> failedCast = ICInfo::SafeCast(plainVal);
    EXPECT_TRUE(failedCast.IsEmpty());

    // Non-heap value (integer) should fail SafeCast
    JSHandle<JSTaggedValue> intVal(thread, JSTaggedValue(42));
    JSHandle<ICInfo> intCast = ICInfo::SafeCast(intVal);
    EXPECT_TRUE(intCast.IsEmpty());
}

/**
 * @tc.name: ICInfoSlotOperations
 * @tc.desc: Verify ICInfo slot get/set operations and SetMultiIcSlotLocked.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, ICInfoSlotOperations)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ICInfo> icInfo = factory->NewICInfo(2);

    // Initial slots should be undefined
    EXPECT_TRUE(icInfo->GetICSlot(thread, 0).IsUndefined());
    EXPECT_TRUE(icInfo->GetICSlot(thread, 1).IsUndefined());
    EXPECT_EQ(icInfo->GetICSlotLength(), 2U);

    // Set individual slots
    icInfo->SetICSlot(thread, 0, JSTaggedValue(100));
    icInfo->SetICSlot(thread, 1, JSTaggedValue(200));
    EXPECT_EQ(icInfo->GetICSlot(thread, 0).GetInt(), 100);
    EXPECT_EQ(icInfo->GetICSlot(thread, 1).GetInt(), 200);

    // SetMultiIcSlotLocked atomically sets both slots
    icInfo->SetMultiIcSlotLocked(thread, 0, JSTaggedValue::Hole(), 1, JSTaggedValue::Hole());
    EXPECT_TRUE(icInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(icInfo->GetICSlot(thread, 1).IsHole());
}

/**
 * @tc.name: IcAccessorWithICInfo
 * @tc.desc: Verify IcAccessor works correctly with the ICInfo constructor (not ProfileTypeInfo).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorWithICInfo)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ICInfo> icInfo = factory->NewICInfo(2);

    // UNINIT state
    IcAccessor accessor(thread, icInfo, 0, ICKind::LoadIC);
    EXPECT_EQ(accessor.GetICState(), IcAccessor::ICState::UNINIT);
    EXPECT_EQ(accessor.GetKind(), ICKind::LoadIC);
    EXPECT_EQ(accessor.GetSlotId(), 0U);

    // SetAsMega with non-global IC should set both slots to Hole
    accessor.SetAsMega();
    EXPECT_TRUE(icInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(icInfo->GetICSlot(thread, 1).IsHole());
    EXPECT_EQ(accessor.GetICState(), IcAccessor::ICState::MEGA);
}

/**
 * @tc.name: IcAccessorSetAsMegaGlobalIC
 * @tc.desc: Verify SetAsMega behavior differs for global IC kinds (single-slot).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorSetAsMegaGlobalIC)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    uint32_t arrayLength = 4;
    JSHandle<ProfileTypeInfo> profileInfo = factory->NewProfileTypeInfo(arrayLength);
    profileInfo->SetICSlot(thread, 0, JSTaggedValue(111));
    profileInfo->SetICSlot(thread, 1, JSTaggedValue(222));
    profileInfo->SetICSlot(thread, 2, JSTaggedValue(333));
    profileInfo->SetICSlot(thread, 3, JSTaggedValue(444));

    // Global IC: SetAsMega should only set the single slot to Hole
    ProfileTypeInfoNexus globalAccessor(thread, profileInfo, 0, ICKind::GlobalLoadIC);
    globalAccessor.SetAsMega();
    EXPECT_TRUE(profileInfo->GetICSlot(thread, 0).IsHole());
    // Slot 1 is independent — should remain unchanged
    EXPECT_EQ(profileInfo->GetICSlot(thread, 1).GetInt(), 222);

    // GlobalStoreIC
    ProfileTypeInfoNexus storeAccessor(thread, profileInfo, 2, ICKind::GlobalStoreIC);
    storeAccessor.SetAsMega();
    EXPECT_TRUE(profileInfo->GetICSlot(thread, 2).IsHole());
    EXPECT_EQ(profileInfo->GetICSlot(thread, 3).GetInt(), 444);
}

/**
 * @tc.name: IcAccessorICStateToString
 * @tc.desc: Verify ICStateToString covers all IC state enum values.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorICStateToString)
{
    EXPECT_STREQ(IcAccessor::ICStateToString(IcAccessor::ICState::UNINIT).c_str(), "uninit");
    EXPECT_STREQ(IcAccessor::ICStateToString(IcAccessor::ICState::MONO).c_str(), "mono");
    EXPECT_STREQ(IcAccessor::ICStateToString(IcAccessor::ICState::POLY).c_str(), "poly");
    EXPECT_STREQ(IcAccessor::ICStateToString(IcAccessor::ICState::MEGA).c_str(), "mega");
    EXPECT_STREQ(IcAccessor::ICStateToString(IcAccessor::ICState::IC_MEGA).c_str(), "ic_mega");
}

/**
 * @tc.name: IcAccessorSetAsMegaIfUndefined
 * @tc.desc: Verify SetAsMegaIfUndefined only transitions Undefined slots to MEGA.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorSetAsMegaIfUndefined)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ICInfo> icInfo = factory->NewICInfo(2);

    // Slots start as Undefined, so SetAsMegaIfUndefined should set them to Hole
    IcAccessor accessor(thread, icInfo, 0, ICKind::StoreIC);
    accessor.SetAsMegaIfUndefined();
    EXPECT_TRUE(icInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(icInfo->GetICSlot(thread, 1).IsHole());

    // Reset to non-Undefined (Hole = MEGA state)
    // SetAsMegaIfUndefined on non-Undefined should be a no-op
    JSHandle<ICInfo> icInfo2 = factory->NewICInfo(2);
    icInfo2->SetICSlot(thread, 0, JSTaggedValue(42));
    IcAccessor accessor2(thread, icInfo2, 0, ICKind::StoreIC);
    accessor2.SetAsMegaIfUndefined();
    // Should NOT have changed — slot 0 was not Undefined
    EXPECT_EQ(icInfo2->GetICSlot(thread, 0).GetInt(), 42);
}

static JSHandle<NapiICInfo> CreateTestNapiICInfo(JSThread *thread)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ICInfo> icInfo = factory->NewICInfo(NapiICInfo::LENGTH);
    JSHandle<JSTaggedValue> icInfoValue(icInfo);
    return NapiICInfo::SafeCast(icInfoValue);
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorAddElementHandlerBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSHandle<JSTaggedValue> hclassVal(thread, obj->GetJSHClass());
    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(7));

    JSHandle<ICInfo> icInfo = factory->NewICInfo(4);
    IcAccessor accessor0(thread, icInfo, 0, ICKind::StoreIC);
    accessor0.AddElementHandler(hclassVal, handler);
    EXPECT_TRUE(icInfo->GetICSlot(thread, 0).IsWeak());
    EXPECT_EQ(icInfo->GetICSlot(thread, 1).GetInt(), 7);

    JSHandle<JSTaggedValue> stringKey(factory->NewFromASCII("elementKey"));
    icInfo->SetICSlot(thread, 2, stringKey.GetTaggedValue());
    IcAccessor accessor2(thread, icInfo, 2, ICKind::StoreIC);
    accessor2.AddElementHandler(hclassVal, handler);
    EXPECT_TRUE(icInfo->GetICSlot(thread, 2).IsWeak());
    EXPECT_EQ(icInfo->GetICSlot(thread, 3).GetInt(), 7);

    JSHandle<JSTaggedValue> symbolKey(factory->NewJSSymbol());
    JSHandle<ICInfo> symbolIcInfo = factory->NewICInfo(2);
    symbolIcInfo->SetICSlot(thread, 0, symbolKey.GetTaggedValue());
    IcAccessor symbolAccessor(thread, symbolIcInfo, 0, ICKind::StoreIC);
    symbolAccessor.AddElementHandler(hclassVal, handler);
    EXPECT_TRUE(symbolIcInfo->GetICSlot(thread, 0).IsWeak());
    EXPECT_EQ(symbolIcInfo->GetICSlot(thread, 1).GetInt(), 7);

    JSHandle<ICInfo> monoToPoly = factory->NewICInfo(2);
    monoToPoly->SetICSlot(thread, 0, accessor0.GetWeakRef(hclassVal.GetTaggedValue()));
    monoToPoly->SetICSlot(thread, 1, JSTaggedValue(1));
    IcAccessor monoAccessor(thread, monoToPoly, 0, ICKind::StoreIC);
    monoAccessor.AddElementHandler(hclassVal, handler);
    EXPECT_TRUE(monoToPoly->GetICSlot(thread, 0).IsTaggedArray());
    EXPECT_TRUE(monoToPoly->GetICSlot(thread, 1).IsHole());
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorAddHandlerWithoutKeyBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSHandle<JSTaggedValue> hclassVal(thread, obj->GetJSHClass());
    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(9));
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("key"));

    JSHandle<ICInfo> namedGlobal = factory->NewICInfo(2);
    IcAccessor namedGlobalAccessor(thread, namedGlobal, 0, ICKind::NamedGlobalLoadIC);
    namedGlobalAccessor.AddHandlerWithoutKey(hclassVal, handler);
    EXPECT_EQ(namedGlobal->GetICSlot(thread, 0).GetInt(), 9);
    EXPECT_TRUE(namedGlobal->GetICSlot(thread, 1).IsUndefined());

    JSHandle<ICInfo> mono = factory->NewICInfo(2);
    IcAccessor monoAccessor(thread, mono, 0, ICKind::LoadIC);
    monoAccessor.AddHandlerWithoutKey(hclassVal, handler, key, MegaICCache::Load);
    EXPECT_TRUE(mono->GetICSlot(thread, 0).IsWeak());
    EXPECT_EQ(mono->GetICSlot(thread, 1).GetInt(), 9);

    JSHandle<TaggedArray> arr2 = factory->NewTaggedArray(2);
    arr2->Set(thread, 0, monoAccessor.GetWeakRef(hclassVal.GetTaggedValue()));
    arr2->Set(thread, 1, JSTaggedValue(1));
    JSHandle<ICInfo> poly = factory->NewICInfo(2);
    poly->SetICSlot(thread, 0, arr2.GetTaggedValue());
    poly->SetICSlot(thread, 1, JSTaggedValue::Hole());
    IcAccessor polyAccessor(thread, poly, 0, ICKind::LoadIC);
    polyAccessor.AddHandlerWithoutKey(hclassVal, handler, key, MegaICCache::Load);
    ASSERT_TRUE(poly->GetICSlot(thread, 0).IsTaggedArray());
    JSHandle<TaggedArray> resultArr(thread, poly->GetICSlot(thread, 0));
    EXPECT_EQ(resultArr->GetLength(), 4U);
    EXPECT_TRUE(resultArr->Get(thread, 2).IsWeak());
    EXPECT_EQ(resultArr->Get(thread, 3).GetInt(), 9);
    for (uint32_t length : {6U, 8U}) {
        polyAccessor.AddHandlerWithoutKey(hclassVal, handler, key, MegaICCache::Load);
        resultArr = JSHandle<TaggedArray>(thread, poly->GetICSlot(thread, 0));
        EXPECT_EQ(resultArr->GetLength(), length);
    }
    polyAccessor.AddHandlerWithoutKey(hclassVal, handler, key, MegaICCache::Load);
    EXPECT_TRUE(poly->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(poly->GetICSlot(thread, 1).IsHole());
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorAddHandlerWithoutKeyTrimAndConvert)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSHandle<JSTaggedValue> hclassVal(thread, obj->GetJSHClass());
    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(9));
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("key"));
    JSHandle<ICInfo> mono = factory->NewICInfo(2);
    IcAccessor monoAccessor(thread, mono, 0, ICKind::LoadIC);
    monoAccessor.AddHandlerWithoutKey(hclassVal, handler, key, MegaICCache::Load);

    JSHandle<TaggedArray> arrWithUndefined = factory->NewTaggedArray(4);
    arrWithUndefined->Set(thread, 0, JSTaggedValue::Undefined());
    arrWithUndefined->Set(thread, 1, JSTaggedValue(1));
    arrWithUndefined->Set(thread, 2, monoAccessor.GetWeakRef(hclassVal.GetTaggedValue()));
    arrWithUndefined->Set(thread, 3, JSTaggedValue(3));
    JSHandle<ICInfo> polyTrim = factory->NewICInfo(2);
    polyTrim->SetICSlot(thread, 0, arrWithUndefined.GetTaggedValue());
    polyTrim->SetICSlot(thread, 1, JSTaggedValue::Hole());
    IcAccessor trimAccessor(thread, polyTrim, 0, ICKind::LoadIC);
    trimAccessor.AddHandlerWithoutKey(hclassVal, handler, key, MegaICCache::Load);
    ASSERT_TRUE(polyTrim->GetICSlot(thread, 0).IsTaggedArray());
    JSHandle<TaggedArray> trimmedArr(thread, polyTrim->GetICSlot(thread, 0));
    EXPECT_EQ(trimmedArr->GetLength(), 4U);

    JSHandle<ICInfo> monoToPoly = factory->NewICInfo(2);
    monoToPoly->SetICSlot(thread, 0, monoAccessor.GetWeakRef(hclassVal.GetTaggedValue()));
    monoToPoly->SetICSlot(thread, 1, JSTaggedValue(5));
    IcAccessor convertAccessor(thread, monoToPoly, 0, ICKind::LoadIC);
    convertAccessor.AddHandlerWithoutKey(hclassVal, handler, key, MegaICCache::Load);
    ASSERT_TRUE(monoToPoly->GetICSlot(thread, 0).IsTaggedArray());
    JSHandle<TaggedArray> convertedArr(thread, monoToPoly->GetICSlot(thread, 0));
    EXPECT_EQ(convertedArr->GetLength(), 4U);
    EXPECT_TRUE(monoToPoly->GetICSlot(thread, 1).IsHole());
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorAddHandlerWithKeyBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSHandle<JSTaggedValue> hclassVal(thread, obj->GetJSHClass());
    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(11));
    JSHandle<JSTaggedValue> key0(factory->NewFromASCII("key0"));
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));

    JSHandle<ICInfo> globalInfo = factory->NewICInfo(2);
    IcAccessor globalAccessor(thread, globalInfo, 0, ICKind::GlobalLoadIC);
    globalAccessor.AddHandlerWithKey(key0, hclassVal, handler);
    ASSERT_TRUE(globalInfo->GetICSlot(thread, 0).IsTaggedArray());
    JSHandle<TaggedArray> globalArr(thread, globalInfo->GetICSlot(thread, 0));
    EXPECT_EQ(globalArr->GetLength(), 2U);
    EXPECT_TRUE(globalArr->Get(thread, 0).IsWeak());
    EXPECT_EQ(globalArr->Get(thread, 1).GetInt(), 11);

    globalAccessor.AddHandlerWithKey(key1, hclassVal, handler);
    globalArr = JSHandle<TaggedArray>(thread, globalInfo->GetICSlot(thread, 0));
    EXPECT_EQ(globalArr->GetLength(), 4U);
    EXPECT_EQ(globalArr->Get(thread, 3).GetInt(), 11);

    JSHandle<TaggedArray> fullArr = factory->NewTaggedArray(8);
    JSHandle<ICInfo> globalFullInfo = factory->NewICInfo(2);
    globalFullInfo->SetICSlot(thread, 0, fullArr.GetTaggedValue());
    IcAccessor globalFullAccessor(thread, globalFullInfo, 0, ICKind::GlobalLoadIC);
    globalFullAccessor.AddHandlerWithKey(key0, hclassVal, handler);
    EXPECT_TRUE(globalFullInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<ICInfo> monoInfo = factory->NewICInfo(2);
    IcAccessor monoAccessor(thread, monoInfo, 0, ICKind::LoadIC);
    monoAccessor.AddHandlerWithKey(key0, hclassVal, handler);
    EXPECT_TRUE(monoInfo->GetICSlot(thread, 0).IsString());
    ASSERT_TRUE(monoInfo->GetICSlot(thread, 1).IsTaggedArray());
    JSHandle<TaggedArray> monoArr(thread, monoInfo->GetICSlot(thread, 1));
    EXPECT_EQ(monoArr->GetLength(), 2U);
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorAddHandlerWithKeyMismatchBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSHandle<JSTaggedValue> hclassVal(thread, obj->GetJSHClass());
    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(11));
    JSHandle<JSTaggedValue> key0(factory->NewFromASCII("key0"));
    JSHandle<JSTaggedValue> key1(factory->NewFromASCII("key1"));
    JSHandle<ICInfo> monoInfo = factory->NewICInfo(2);
    IcAccessor monoAccessor(thread, monoInfo, 0, ICKind::LoadIC);
    monoAccessor.AddHandlerWithKey(key0, hclassVal, handler);
    JSHandle<TaggedArray> monoArr(thread, monoInfo->GetICSlot(thread, 1));

    JSHandle<ICInfo> mismatchInfo = factory->NewICInfo(2);
    mismatchInfo->SetICSlot(thread, 0, key0.GetTaggedValue());
    mismatchInfo->SetICSlot(thread, 1, monoArr.GetTaggedValue());
    IcAccessor mismatchAccessor(thread, mismatchInfo, 0, ICKind::LoadIC);
    mismatchAccessor.AddHandlerWithKey(key1, hclassVal, handler);
    EXPECT_TRUE(mismatchInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(mismatchInfo->GetICSlot(thread, 1).IsHole());

    JSHandle<ICInfo> sameKeyInfo = factory->NewICInfo(2);
    sameKeyInfo->SetICSlot(thread, 0, key0.GetTaggedValue());
    sameKeyInfo->SetICSlot(thread, 1, monoArr.GetTaggedValue());
    IcAccessor sameKeyAccessor(thread, sameKeyInfo, 0, ICKind::LoadIC);
    sameKeyAccessor.AddHandlerWithKey(key0, hclassVal, handler);
    ASSERT_TRUE(sameKeyInfo->GetICSlot(thread, 1).IsTaggedArray());
    JSHandle<TaggedArray> monoToPolyArr(thread, sameKeyInfo->GetICSlot(thread, 1));
    EXPECT_EQ(monoToPolyArr->GetLength(), 4U);
    EXPECT_TRUE(monoToPolyArr->Get(thread, 2).IsWeak());
    EXPECT_EQ(monoToPolyArr->Get(thread, 3).GetInt(), 11);
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorAddHandlerWithKeyPolyBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSHandle<JSTaggedValue> hclassVal(thread, obj->GetJSHClass());
    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(11));
    JSHandle<JSTaggedValue> key0(factory->NewFromASCII("key0"));
    JSHandle<ICInfo> monoInfo = factory->NewICInfo(2);
    IcAccessor monoAccessor(thread, monoInfo, 0, ICKind::LoadIC);
    monoAccessor.AddHandlerWithKey(key0, hclassVal, handler);

    JSHandle<TaggedArray> polyArr = factory->NewTaggedArray(4);
    polyArr->Set(thread, 0, monoAccessor.GetWeakRef(hclassVal.GetTaggedValue()));
    polyArr->Set(thread, 1, JSTaggedValue(1));
    polyArr->Set(thread, 2, monoAccessor.GetWeakRef(hclassVal.GetTaggedValue()));
    polyArr->Set(thread, 3, JSTaggedValue(2));
    JSHandle<ICInfo> polyInfo = factory->NewICInfo(2);
    polyInfo->SetICSlot(thread, 0, key0.GetTaggedValue());
    polyInfo->SetICSlot(thread, 1, polyArr.GetTaggedValue());
    IcAccessor polyAccessor(thread, polyInfo, 0, ICKind::LoadIC);
    polyAccessor.AddHandlerWithKey(key0, hclassVal, handler);
    ASSERT_TRUE(polyInfo->GetICSlot(thread, 1).IsTaggedArray());
    JSHandle<TaggedArray> newPolyArr(thread, polyInfo->GetICSlot(thread, 1));
    EXPECT_EQ(newPolyArr->GetLength(), 6U);
    EXPECT_TRUE(newPolyArr->Get(thread, 0).IsWeak());
    EXPECT_EQ(newPolyArr->Get(thread, 1).GetInt(), 11);
    EXPECT_EQ(newPolyArr->Get(thread, 3).GetInt(), 1);

    JSHandle<TaggedArray> fullPolyArr = factory->NewTaggedArray(8);
    JSHandle<ICInfo> polyFullInfo = factory->NewICInfo(2);
    polyFullInfo->SetICSlot(thread, 0, key0.GetTaggedValue());
    polyFullInfo->SetICSlot(thread, 1, fullPolyArr.GetTaggedValue());
    IcAccessor polyFullAccessor(thread, polyFullInfo, 0, ICKind::LoadIC);
    polyFullAccessor.AddHandlerWithKey(key0, hclassVal, handler);
    EXPECT_TRUE(polyFullInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(polyFullInfo->GetICSlot(thread, 1).IsHole());
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorMegaAndGlobalBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("megaKey"));
    JSHandle<JSTaggedValue> handler(thread, JSTaggedValue(88));

    JSHandle<ICInfo> globalInfo = factory->NewICInfo(2);
    globalInfo->SetICSlot(thread, 0, JSTaggedValue(111));
    globalInfo->SetICSlot(thread, 1, JSTaggedValue(222));
    IcAccessor globalAccessor(thread, globalInfo, 0, ICKind::GlobalStoreIC);
    globalAccessor.SetAsMega();
    EXPECT_TRUE(globalInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_EQ(globalInfo->GetICSlot(thread, 1).GetInt(), 222);
    EXPECT_EQ(globalAccessor.GetMegaState(), IcAccessor::ICState::MEGA);

    JSHandle<ICInfo> traceValueInfo = factory->NewICInfo(2);
    IcAccessor traceValueAccessor(thread, traceValueInfo, 0, ICKind::LoadIC);
    traceValueAccessor.SetAsMegaForTrace(JSTaggedValue(5));
    EXPECT_TRUE(traceValueInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_EQ(traceValueInfo->GetICSlot(thread, 1).GetInt(), 5);
    EXPECT_EQ(traceValueAccessor.GetMegaState(), IcAccessor::ICState::MEGA);
    EXPECT_EQ(traceValueAccessor.GetICState(), IcAccessor::ICState::MEGA);

    JSHandle<ICInfo> traceStringInfo = factory->NewICInfo(2);
    IcAccessor traceStringAccessor(thread, traceStringInfo, 0, ICKind::LoadIC);
    traceStringAccessor.SetAsMegaForTrace(key.GetTaggedValue());
    EXPECT_TRUE(traceStringInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_EQ(traceStringInfo->GetICSlot(thread, 1), key.GetTaggedValue());
    EXPECT_EQ(traceStringAccessor.GetMegaState(), IcAccessor::ICState::IC_MEGA);
    EXPECT_EQ(traceStringAccessor.GetICState(), IcAccessor::ICState::IC_MEGA);

    JSHandle<ICInfo> globalTraceInfo = factory->NewICInfo(2);
    globalTraceInfo->SetICSlot(thread, 0, JSTaggedValue(1));
    globalTraceInfo->SetICSlot(thread, 1, JSTaggedValue(2));
    IcAccessor globalTraceAccessor(thread, globalTraceInfo, 0, ICKind::GlobalLoadIC);
    globalTraceAccessor.SetAsMegaForTrace(JSTaggedValue(9));
    EXPECT_TRUE(globalTraceInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_EQ(globalTraceInfo->GetICSlot(thread, 1).GetInt(), 2);

    JSHandle<ICInfo> slowInfo = factory->NewICInfo(2);
    ObjectOperator op(thread, key, OperatorType::OWN);
    IcAccessor slowAccessor(thread, slowInfo, 0, ICKind::LoadIC);
    slowAccessor.SetAsMegaForTraceSlowMode(op);
    EXPECT_TRUE(slowInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<ICInfo> recordInfo = factory->NewICInfo(2);
    IcAccessor recordAccessor(thread, recordInfo, 0, ICKind::NamedGlobalLoadIC);
    recordAccessor.AddGlobalRecordHandler(handler);
    EXPECT_EQ(recordInfo->GetICSlot(thread, 0).GetInt(), 88);
    EXPECT_TRUE(recordInfo->GetICSlot(thread, 1).IsUndefined());
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorGetICStateBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> obj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);
    JSHandle<JSTaggedValue> hclassVal(thread, obj->GetJSHClass());
    JSTaggedValue weakHClass(hclassVal.GetTaggedValue().CreateAndGetWeakRef());
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("stateKey"));
    JSHandle<TaggedArray> arr2 = factory->NewTaggedArray(2);
    JSHandle<TaggedArray> arr4 = factory->NewTaggedArray(4);
    JSHandle<JSTaggedValue> box(factory->NewPropertyBox(key));

    JSHandle<ICInfo> uninitInfo = factory->NewICInfo(2);
    IcAccessor uninitAccessor(thread, uninitInfo, 0, ICKind::LoadIC);
    EXPECT_EQ(uninitAccessor.GetICState(), IcAccessor::ICState::UNINIT);

    JSHandle<ICInfo> namedLoadInfo = factory->NewICInfo(2);
    namedLoadInfo->SetICSlot(thread, 0, weakHClass);
    IcAccessor namedLoadAccessor(thread, namedLoadInfo, 0, ICKind::NamedLoadIC);
    EXPECT_EQ(namedLoadAccessor.GetICState(), IcAccessor::ICState::MONO);
    namedLoadInfo->SetICSlot(thread, 0, arr2.GetTaggedValue());
    IcAccessor namedStoreAccessor(thread, namedLoadInfo, 0, ICKind::NamedStoreIC);
    EXPECT_EQ(namedStoreAccessor.GetICState(), IcAccessor::ICState::POLY);

    JSHandle<ICInfo> valueMonoInfo = factory->NewICInfo(2);
    valueMonoInfo->SetICSlot(thread, 0, weakHClass);
    IcAccessor valueMonoAccessor(thread, valueMonoInfo, 0, ICKind::LoadIC);
    EXPECT_EQ(valueMonoAccessor.GetICState(), IcAccessor::ICState::MONO);
    valueMonoInfo->SetICSlot(thread, 0, arr2.GetTaggedValue());
    IcAccessor valueArrayMonoAccessor(thread, valueMonoInfo, 0, ICKind::StoreIC);
    EXPECT_EQ(valueArrayMonoAccessor.GetICState(), IcAccessor::ICState::MONO);
    valueMonoInfo->SetICSlot(thread, 0, arr4.GetTaggedValue());
    IcAccessor valueArrayPolyAccessor(thread, valueMonoInfo, 0, ICKind::LoadIC);
    EXPECT_EQ(valueArrayPolyAccessor.GetICState(), IcAccessor::ICState::POLY);

    JSHandle<ICInfo> keyMonoInfo = factory->NewICInfo(2);
    keyMonoInfo->SetICSlot(thread, 0, key.GetTaggedValue());
    keyMonoInfo->SetICSlot(thread, 1, arr2.GetTaggedValue());
    IcAccessor keyMonoAccessor(thread, keyMonoInfo, 0, ICKind::LoadIC);
    EXPECT_EQ(keyMonoAccessor.GetICState(), IcAccessor::ICState::MONO);
    keyMonoInfo->SetICSlot(thread, 1, arr4.GetTaggedValue());
    IcAccessor keyPolyAccessor(thread, keyMonoInfo, 0, ICKind::StoreIC);
    EXPECT_EQ(keyPolyAccessor.GetICState(), IcAccessor::ICState::POLY);
}

HWTEST_F_L0(ProfileTypeInfoTest, IcAccessorGetICStateGlobalBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("stateKey"));
    JSHandle<TaggedArray> arr2 = factory->NewTaggedArray(2);
    JSHandle<TaggedArray> arr4 = factory->NewTaggedArray(4);
    JSHandle<JSTaggedValue> box(factory->NewPropertyBox(key));

    ICKind namedGlobalKinds[] = {
        ICKind::NamedGlobalLoadIC,
        ICKind::NamedGlobalStoreIC,
        ICKind::NamedGlobalTryLoadIC,
        ICKind::NamedGlobalTryStoreIC
    };
    for (ICKind kind : namedGlobalKinds) {
        JSHandle<ICInfo> info = factory->NewICInfo(2);
        info->SetICSlot(thread, 0, box.GetTaggedValue());
        IcAccessor accessor(thread, info, 0, kind);
        EXPECT_EQ(accessor.GetICState(), IcAccessor::ICState::MONO);
    }

    JSHandle<ICInfo> globalMonoInfo = factory->NewICInfo(2);
    globalMonoInfo->SetICSlot(thread, 0, arr2.GetTaggedValue());
    IcAccessor globalLoadAccessor(thread, globalMonoInfo, 0, ICKind::GlobalLoadIC);
    EXPECT_EQ(globalLoadAccessor.GetICState(), IcAccessor::ICState::MONO);
    globalMonoInfo->SetICSlot(thread, 0, arr4.GetTaggedValue());
    IcAccessor globalStoreAccessor(thread, globalMonoInfo, 0, ICKind::GlobalStoreIC);
    EXPECT_EQ(globalStoreAccessor.GetICState(), IcAccessor::ICState::POLY);
}

HWTEST_F_L0(ProfileTypeInfoTest, NapiICInfoCastAndStateHelpers)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<ICInfo> validInfo = factory->NewICInfo(NapiICInfo::LENGTH);
    JSHandle<JSTaggedValue> validValue(validInfo);
    EXPECT_FALSE(NapiICInfo::SafeCast(validValue).IsEmpty());

    JSHandle<ICInfo> wrongLengthInfo = factory->NewICInfo(2);
    JSHandle<JSTaggedValue> wrongLengthValue(wrongLengthInfo);
    EXPECT_TRUE(NapiICInfo::SafeCast(wrongLengthValue).IsEmpty());

    JSHandle<TaggedArray> plainArray = factory->NewTaggedArray(NapiICInfo::LENGTH);
    JSHandle<JSTaggedValue> plainValue(plainArray);
    EXPECT_TRUE(NapiICInfo::SafeCast(plainValue).IsEmpty());

    JSHandle<JSTaggedValue> intValue(thread, JSTaggedValue(42));
    EXPECT_TRUE(NapiICInfo::SafeCast(intValue).IsEmpty());

    JSHandle<NapiICInfo> napiInfo = CreateTestNapiICInfo(thread);
    EXPECT_TRUE(napiInfo->CanLoadIC(thread));
    EXPECT_TRUE(napiInfo->CanStoreIC(thread));
}

HWTEST_F_L0(ProfileTypeInfoTest, NapiICInfoLoadHitsMissesAndKeyIC)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFunc = env->GetObjectFunction();
    JSHandle<JSTaggedValue> obj(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFunc), objFunc));
    JSHandle<JSTaggedValue> keyA(factory->NewFromASCII("napiKeyA"));
    JSHandle<JSTaggedValue> keyB(factory->NewFromASCII("napiKeyB"));
    JSObject::SetProperty(thread, obj, keyA, JSHandle<JSTaggedValue>(thread, JSTaggedValue(11)));
    JSObject::SetProperty(thread, obj, keyB, JSHandle<JSTaggedValue>(thread, JSTaggedValue(22)));

    JSHandle<NapiICInfo> uninitInfo = CreateTestNapiICInfo(thread);
    JSTaggedValue uninitFast = NapiICInfo::TryLoadKeyIC(
        thread, uninitInfo, obj.GetTaggedValue(), keyA.GetTaggedValue());
    EXPECT_TRUE(uninitFast.IsHole());

    JSHandle<EcmaString> rawKey = factory->NewFromASCIISkippingStringTable("napiKeyA");
    JSMutableHandle<JSTaggedValue> keyHandle(thread, rawKey.GetTaggedValue());
    EXPECT_FALSE(EcmaStringAccessor(JSHandle<EcmaString>::Cast(keyHandle)).IsInternString());

    JSHandle<NapiICInfo> icInfo = CreateTestNapiICInfo(thread);
    bool hit = false;
    JSTaggedValue result = NapiICInfo::TryLoadICOrMiss(thread, icInfo, obj, keyHandle, &hit);
    EXPECT_EQ(result.GetInt(), 11);
    EXPECT_FALSE(hit);
    EXPECT_TRUE(EcmaStringAccessor(JSHandle<EcmaString>::Cast(keyHandle)).IsInternString());
    EXPECT_TRUE(icInfo->CanLoadIC(thread));
    EXPECT_FALSE(icInfo->CanStoreIC(thread));

    hit = false;
    result = NapiICInfo::TryLoadICOrMiss(thread, icInfo, obj, keyHandle, &hit);
    EXPECT_EQ(result.GetInt(), 11);
    EXPECT_TRUE(hit);
    result = NapiICInfo::TryLoadICOrMiss(thread, icInfo, obj, keyHandle, nullptr);
    EXPECT_EQ(result.GetInt(), 11);

    JSTaggedValue fastHit = NapiICInfo::TryLoadKeyIC(
        thread, icInfo, obj.GetTaggedValue(), keyHandle.GetTaggedValue());
    EXPECT_EQ(fastHit.GetInt(), 11);
    JSTaggedValue fastMiss = NapiICInfo::TryLoadKeyIC(
        thread, icInfo, obj.GetTaggedValue(), keyB.GetTaggedValue());
    EXPECT_TRUE(fastMiss.IsHole());
}

HWTEST_F_L0(ProfileTypeInfoTest, NapiICInfoLoadKeyMissAndSymbolBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFunc = env->GetObjectFunction();
    JSHandle<JSTaggedValue> obj(factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFunc), objFunc));
    JSHandle<JSTaggedValue> keyA(factory->NewFromASCII("napiKeyA"));
    JSHandle<JSTaggedValue> keyB(factory->NewFromASCII("napiKeyB"));
    JSObject::SetProperty(thread, obj, keyA, JSHandle<JSTaggedValue>(thread, JSTaggedValue(11)));
    JSObject::SetProperty(thread, obj, keyB, JSHandle<JSTaggedValue>(thread, JSTaggedValue(22)));
    JSHandle<NapiICInfo> icInfo = CreateTestNapiICInfo(thread);
    JSMutableHandle<JSTaggedValue> keyAHandle(thread, keyA.GetTaggedValue());
    bool hit = false;
    NapiICInfo::TryLoadICOrMiss(thread, icInfo, obj, keyAHandle, &hit);
    JSMutableHandle<JSTaggedValue> keyBHandle(thread, keyB.GetTaggedValue());
    hit = false;
    JSTaggedValue result = NapiICInfo::TryLoadICOrMiss(thread, icInfo, obj, keyBHandle, &hit);
    EXPECT_EQ(result.GetInt(), 22);
    EXPECT_FALSE(hit);
    EXPECT_EQ(icInfo->GetICSlot(thread, 0), keyB.GetTaggedValue());

    JSHandle<NapiICInfo> freshInfo = CreateTestNapiICInfo(thread);
    hit = false;
    result = NapiICInfo::TryLoadICOrMiss(thread, freshInfo, obj, keyAHandle, &hit);
    EXPECT_EQ(result.GetInt(), 11);
    EXPECT_FALSE(hit);

    JSHandle<JSTaggedValue> symbolKey(factory->NewJSSymbol());
    JSObject::SetProperty(thread, obj, symbolKey, JSHandle<JSTaggedValue>(thread, JSTaggedValue(77)));
    JSHandle<NapiICInfo> symbolInfo = CreateTestNapiICInfo(thread);
    JSMutableHandle<JSTaggedValue> symbolKeyHandle(thread, symbolKey.GetTaggedValue());
    result = NapiICInfo::TryLoadICOrMiss(thread, symbolInfo, obj, symbolKeyHandle, nullptr);
    EXPECT_EQ(result.GetInt(), 77);
    JSTaggedValue symbolFast = NapiICInfo::TryLoadKeyIC(
        thread, symbolInfo, obj.GetTaggedValue(), symbolKey.GetTaggedValue());
    EXPECT_EQ(symbolFast.GetInt(), 77);
}

HWTEST_F_L0(ProfileTypeInfoTest, NapiICInfoStoreHitsMissesAndReset)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSTaggedValue> obj(factory->NewJSObjectByConstructor(
        JSHandle<JSFunction>(objFun), objFun));
    JSHandle<JSTaggedValue> keyA(factory->NewFromASCII("napiStoreKeyA"));
    JSHandle<JSTaggedValue> keyB(factory->NewFromASCII("napiStoreKeyB"));
    JSHandle<JSTaggedValue> initValue(thread, JSTaggedValue(33));
    JSObject::SetProperty(thread, obj, keyA, initValue);
    JSObject::SetProperty(thread, obj, keyB, initValue);

    JSHandle<EcmaString> rawKey = factory->NewFromASCIISkippingStringTable("napiStoreKeyA");
    JSMutableHandle<JSTaggedValue> keyHandle(thread, rawKey.GetTaggedValue());
    JSHandle<JSTaggedValue> value1(thread, JSTaggedValue(44));
    JSHandle<JSTaggedValue> value2(thread, JSTaggedValue(55));

    JSHandle<NapiICInfo> icInfo = CreateTestNapiICInfo(thread);
    bool hit = false;
    JSTaggedValue result = NapiICInfo::TryStoreICOrMiss(thread, icInfo, obj, keyHandle, value1, &hit);
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_FALSE(hit);
    EXPECT_TRUE(EcmaStringAccessor(JSHandle<EcmaString>::Cast(keyHandle)).IsInternString());
    EXPECT_FALSE(icInfo->CanLoadIC(thread));
    EXPECT_TRUE(icInfo->CanStoreIC(thread));
    EXPECT_EQ(JSObject::GetProperty(thread, obj, keyA).GetValue()->GetInt(), 44);

    hit = false;
    result = NapiICInfo::TryStoreICOrMiss(thread, icInfo, obj, keyHandle, value2, &hit);
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_TRUE(hit);
    EXPECT_EQ(JSObject::GetProperty(thread, obj, keyA).GetValue()->GetInt(), 55);
    result = NapiICInfo::TryStoreICOrMiss(thread, icInfo, obj, keyHandle, value1, nullptr);
    EXPECT_TRUE(result.IsUndefined());

    JSMutableHandle<JSTaggedValue> keyBHandle(thread, keyB.GetTaggedValue());
    hit = false;
    result = NapiICInfo::TryStoreICOrMiss(thread, icInfo, obj, keyBHandle, value1, &hit);
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_FALSE(hit);
    EXPECT_EQ(JSObject::GetProperty(thread, obj, keyB).GetValue()->GetInt(), 44);
    EXPECT_EQ(icInfo->GetICSlot(thread, 0), keyB.GetTaggedValue());
    EXPECT_TRUE(icInfo->CanStoreIC(thread));
    EXPECT_FALSE(icInfo->CanLoadIC(thread));

    JSHandle<NapiICInfo> freshInfo = CreateTestNapiICInfo(thread);
    JSMutableHandle<JSTaggedValue> keyAHandle(thread, keyA.GetTaggedValue());
    hit = false;
    result = NapiICInfo::TryStoreICOrMiss(thread, freshInfo, obj, keyAHandle, value2, &hit);
    EXPECT_TRUE(result.IsUndefined());
    EXPECT_FALSE(hit);
    EXPECT_EQ(JSObject::GetProperty(thread, obj, keyA).GetValue()->GetInt(), 55);
}

HWTEST_F_L0(ProfileTypeInfoTest, NapiICInfoExceptionPaths)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSTaggedValue> obj(factory->NewJSObjectByConstructor(
        JSHandle<JSFunction>(objFun), objFun));
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("napiExceptionKey"));
    JSObject::SetProperty(thread, obj, key, JSHandle<JSTaggedValue>(thread, JSTaggedValue(1)));

    JSHandle<JSTaggedValue> nullValue(thread, JSTaggedValue::Null());
    JSMutableHandle<JSTaggedValue> keyHandle(thread, key.GetTaggedValue());
    JSHandle<NapiICInfo> info = CreateTestNapiICInfo(thread);
    bool hit = false;
    JSTaggedValue result = NapiICInfo::TryLoadICOrMiss(thread, info, nullValue, keyHandle, &hit);
    EXPECT_FALSE(hit);
    EXPECT_TRUE(result.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();

    JSHandle<NapiICInfo> storeInfo = CreateTestNapiICInfo(thread);
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(2));
    hit = false;
    result = NapiICInfo::TryStoreICOrMiss(thread, storeInfo, nullValue, keyHandle, value, &hit);
    EXPECT_FALSE(hit);
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
    EXPECT_TRUE(storeInfo->GetICSlot(thread, 0).IsHole());
}


class NapiICRuntimeTest : public BaseTestWithScope<false> {
};

class NapiICDisabledTest : public BaseTestWithOutScope {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        options.SetEnableForceGC(true);
        options.SetEnableIC(false);
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        instance->SetEnableForceGC(true);
        thread = instance->GetJSThread();
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
    }

    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

class NapiICMegaTest : public BaseTestWithOutScope {
public:
    void SetUp() override
    {
        JSRuntimeOptions options;
        options.SetEnableForceGC(true);
        options.SetEnableJIT(true);
        options.SetEnableMegaIC(true);
        instance = JSNApi::CreateEcmaVM(options);
        ASSERT_TRUE(instance != nullptr) << "Cannot create EcmaVM";
        instance->SetEnableForceGC(true);
        thread = instance->GetJSThread();
        thread->ManagedCodeBegin();
        scope = new EcmaHandleScope(thread);
    }

    void TearDown() override
    {
        TestHelper::DestroyEcmaVMWithScope(instance, scope);
    }

    EcmaVM *instance {nullptr};
    EcmaHandleScope *scope {nullptr};
    JSThread *thread {nullptr};
};

static JSHandle<JSTaggedValue> NewPlainObject(JSThread *thread)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    return JSHandle<JSTaggedValue>(
        factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun));
}

static JSHandle<ICInfo> NewRuntimeICInfo(JSThread *thread, uint32_t length = 2)
{
    return thread->GetEcmaVM()->GetFactory()->NewICInfo(length);
}

static void SetObjectProperty(JSThread *thread, JSHandle<JSTaggedValue> obj,
                              JSHandle<JSTaggedValue> key, JSTaggedValue value)
{
    JSHandle<JSTaggedValue> valueHandle(thread, value);
    JSObject::SetProperty(thread, obj, key, valueHandle);
}

static JSHandle<JSTypedArray> NewInt8TypedArray(JSThread *thread, uint32_t length)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> func = env->GetInt8ArrayFunction();
    JSHandle<JSTypedArray> typedArray = JSHandle<JSTypedArray>::Cast(
        factory->NewJSObjectByConstructor(JSHandle<JSFunction>::Cast(func), func));
    JSHandle<JSTaggedValue> buffer = JSHandle<JSTaggedValue>::Cast(factory->NewJSArrayBuffer(length));
    typedArray->SetViewedArrayBufferOrByteArray(thread, buffer);
    typedArray->SetArrayLength(length);
    return typedArray;
}

static JSHandle<JSHClass> NewSharedHClassWithProto(JSThread *thread, JSType type, uint32_t size)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSHClass> protoHClass = factory->NewSEcmaHClass(JSObject::SIZE, JSType::JS_SHARED_OBJECT, 0);
    JSHandle<JSObject> protoObj = factory->NewSharedOldSpaceJSObject(protoHClass);
    JSHandle<JSHClass> hclass = factory->NewSEcmaHClass(size, type, 0);
    JSHClass::SetPrototype(thread, hclass, protoObj.GetTaggedValue());
    return hclass;
}

constexpr int32_t NAPI_PRIVATE_GETTER_VALUE = 77;
constexpr int32_t NAPI_PRIVATE_SETTER_VALUE = 123;
constexpr int32_t NAPI_ACCESSOR_GETTER_VALUE = 88;

static JSTaggedValue NapiPrivateGetterFunc([[maybe_unused]] EcmaRuntimeCallInfo *argv)
{
    return JSTaggedValue(NAPI_PRIVATE_GETTER_VALUE);
}

static JSTaggedValue NapiPrivateSetterFunc(EcmaRuntimeCallInfo *argv)
{
    JSThread *thread = argv->GetThread();
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSObject> thisObj = JSHandle<JSObject>::Cast(argv->GetThis());
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("setterResult"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(NAPI_PRIVATE_SETTER_VALUE));
    JSObject::SetProperty(thread, JSHandle<JSTaggedValue>(thisObj), key, value);
    return JSTaggedValue::True();
}

static JSTaggedValue NapiAccessorGetterFunc([[maybe_unused]] EcmaRuntimeCallInfo *argv)
{
    return JSTaggedValue(NAPI_ACCESSOR_GETTER_VALUE);
}

static JSTaggedValue NapiThrowingGetterFunc(EcmaRuntimeCallInfo *argv)
{
    THROW_TYPE_ERROR_AND_RETURN(argv->GetThread(), "getter throws", JSTaggedValue::Exception());
}

static JSTaggedValue NapiThrowingSetterFunc(EcmaRuntimeCallInfo *argv)
{
    THROW_TYPE_ERROR_AND_RETURN(argv->GetThread(), "setter throws", JSTaggedValue::Exception());
}

static ObjectOperator MakeFoundOp(JSThread *thread, const char *keyStr)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> key(factory->NewFromASCII(keyStr));
    ObjectOperator op(thread, key, OperatorType::OWN);
    op.SetFastMode(true);
    op.SetIndex(0);
    return op;
}

HWTEST_F_L0(NapiICRuntimeTest, GetHandlerGlobalAndElementBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("globalKey"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
    SetObjectProperty(thread, obj, key, value.GetTaggedValue());
    JSHandle<JSHClass> hclass(thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass());

    JSHandle<ICInfo> icInfo = NewRuntimeICInfo(thread);
    NapiICRuntime runtime(thread, icInfo, 0, ICKind::NamedGlobalLoadIC);
    JSHandle<JSTaggedValue> handlerValue;

    ObjectOperator elementOp(thread, obj, static_cast<uint32_t>(0), OperatorType::OWN);
    EXPECT_TRUE(elementOp.IsElement());
    EXPECT_FALSE(runtime.GetHandler(elementOp, hclass, handlerValue));

    JSHandle<JSTaggedValue> missingKey(factory->NewFromASCII("missingGlobalKey"));
    ObjectOperator missingOp(thread, obj, missingKey, OperatorType::OWN);
    EXPECT_FALSE(missingOp.IsFound());
    EXPECT_FALSE(runtime.GetHandler(missingOp, hclass, handlerValue));

    ObjectOperator protoFlagOp(thread, obj, key, OperatorType::OWN);
    EXPECT_TRUE(protoFlagOp.IsFound());
    protoFlagOp.SetFastMode(true);
    protoFlagOp.SetIsOnPrototype(true);
    EXPECT_FALSE(runtime.GetHandler(protoFlagOp, hclass, handlerValue));

    ObjectOperator successOp(thread, obj, key, OperatorType::OWN);
    successOp.SetFastMode(true);
    EXPECT_TRUE(runtime.GetHandler(successOp, hclass, handlerValue));
    EXPECT_FALSE(handlerValue.IsEmpty());

    JSHandle<ICInfo> elementIcInfo = NewRuntimeICInfo(thread);
    NapiICRuntime elementRuntime(thread, elementIcInfo, 0, ICKind::LoadIC);
    ObjectOperator missingElementOp(thread, obj, static_cast<uint32_t>(5), OperatorType::OWN);
    EXPECT_TRUE(missingElementOp.IsElement());
    EXPECT_FALSE(missingElementOp.IsFound());
    JSHandle<JSTaggedValue> elementHandler;
    EXPECT_FALSE(elementRuntime.GetHandler(missingElementOp, hclass, elementHandler));

    JSHandle<JSTaggedValue> elementKey(thread, JSTaggedValue(0));
    JSHandle<JSTaggedValue> elementValue(thread, JSTaggedValue(123));
    JSObject::SetProperty(thread, obj, elementKey, elementValue);
    ObjectOperator foundElementOp(thread, obj, static_cast<uint32_t>(0), OperatorType::OWN);
    EXPECT_TRUE(foundElementOp.IsFound());
    EXPECT_TRUE(elementRuntime.GetHandler(foundElementOp, hclass, elementHandler));
    EXPECT_FALSE(elementHandler.IsEmpty());
}

HWTEST_F_L0(NapiICRuntimeTest, GetHandlerNotFoundAndPrototypeBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSHClass> hclass(thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass());
    JSHandle<JSTaggedValue> missingKey(factory->NewFromASCII("missingProtoKey"));
    ObjectOperator missingOp(thread, obj, missingKey, OperatorType::OWN);
    JSHandle<ICInfo> icInfo = NewRuntimeICInfo(thread);
    NapiICRuntime runtime(thread, icInfo, 0, ICKind::LoadIC);
    JSHandle<JSTaggedValue> handlerValue;
    EXPECT_TRUE(runtime.GetHandler(missingOp, hclass, handlerValue));
    EXPECT_TRUE(handlerValue->IsPrototypeHandler());

    JSHandle<JSObject> nullHandle(thread, JSTaggedValue::Null());
    JSHandle<JSObject> nullProtoObj = JSObject::ObjectCreate(thread, nullHandle);
    JSHandle<JSTaggedValue> nullProtoValue(nullProtoObj);
    JSHandle<JSHClass> nullProtoHclass(thread, nullProtoObj->GetJSHClass());
    ObjectOperator nullProtoOp(thread, nullProtoValue, missingKey, OperatorType::OWN);
    JSHandle<JSTaggedValue> nullProtoHandler;
    EXPECT_TRUE(runtime.GetHandler(nullProtoOp, nullProtoHclass, nullProtoHandler));
    EXPECT_TRUE(HandlerBase::IsNonExist(nullProtoHandler->GetInt()));

    JSHandle<JSHClass> sharedHclass = NewSharedHClassWithProto(thread, JSType::JS_SHARED_OBJECT, JSObject::SIZE);
    EXPECT_FALSE(runtime.GetHandler(missingOp, sharedHclass, handlerValue));
    JSHandle<JSTaggedValue> globalObj = env->GetJSGlobalObject();
    JSHandle<JSHClass> globalHclass(thread, globalObj->GetTaggedObject()->GetClass());
    EXPECT_FALSE(runtime.GetHandler(missingOp, globalHclass, handlerValue));

    JSHandle<JSTaggedValue> dictObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> dictKey(factory->NewFromASCII("dictProp"));
    JSHandle<JSTaggedValue> dictValue(thread, JSTaggedValue(1));
    SetObjectProperty(thread, dictObj, dictKey, dictValue.GetTaggedValue());
    JSObject::TransitionToDictionary(thread, JSHandle<JSObject>::Cast(dictObj));
    JSHandle<JSHClass> dictHclass(thread, JSObject::Cast(dictObj->GetTaggedObject())->GetJSHClass());
    EXPECT_TRUE(dictHclass->IsDictionaryMode());
    EXPECT_FALSE(runtime.GetHandler(missingOp, dictHclass, handlerValue));
}

HWTEST_F_L0(NapiICRuntimeTest, GetHandlerOwnAndPrototypeBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSHClass> hclass(thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass());
    JSHandle<JSTaggedValue> dictValue(thread, JSTaggedValue(1));
    JSHandle<ICInfo> icInfo = NewRuntimeICInfo(thread);
    NapiICRuntime runtime(thread, icInfo, 0, ICKind::LoadIC);

    JSHandle<JSTaggedValue> ownKey(factory->NewFromASCII("ownProp"));
    SetObjectProperty(thread, obj, ownKey, dictValue.GetTaggedValue());
    ObjectOperator ownOp(thread, obj, ownKey, OperatorType::OWN);
    ownOp.SetFastMode(true);
    JSHandle<JSTaggedValue> ownHandler;
    EXPECT_TRUE(runtime.GetHandler(ownOp, hclass, ownHandler));
    EXPECT_FALSE(ownHandler->IsPrototypeHandler());

    JSHandle<JSTaggedValue> protoObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> protoKey(factory->NewFromASCII("protoProp"));
    SetObjectProperty(thread, protoObj, protoKey, dictValue.GetTaggedValue());
    JSHandle<JSObject> receiver = JSObject::ObjectCreate(thread, JSHandle<JSObject>::Cast(protoObj));
    JSHandle<JSTaggedValue> receiverValue(receiver);
    ObjectOperator protoOp(thread, receiverValue, protoKey, OperatorType::PROTOTYPE_CHAIN);
    EXPECT_TRUE(protoOp.IsFound());
    EXPECT_TRUE(protoOp.IsOnPrototype());
    protoOp.SetFastMode(true);
    JSHandle<JSHClass> receiverHclass(thread, receiver->GetJSHClass());
    JSHandle<JSTaggedValue> protoHandler;
    EXPECT_TRUE(runtime.GetHandler(protoOp, receiverHclass, protoHandler));
    EXPECT_TRUE(protoHandler->IsPrototypeHandler());

    ObjectOperator sharedProtoOp = MakeFoundOp(thread, "sharedProtoKey");
    sharedProtoOp.SetIsOnPrototype(true);
    JSHandle<JSTaggedValue> sharedProtoHandler;
    JSHandle<JSHClass> sharedObjectHclass =
        NewSharedHClassWithProto(thread, JSType::JS_SHARED_OBJECT, JSObject::SIZE);
    EXPECT_FALSE(runtime.GetHandler(sharedProtoOp, sharedObjectHclass, sharedProtoHandler));

    JSType sharedTypes[] = {JSType::JS_SHARED_ARRAY, JSType::JS_SHARED_MAP, JSType::JS_SHARED_SET};
    uint32_t sharedSizes[] = {JSSharedArray::SIZE, JSSharedMap::SIZE, JSSharedSet::SIZE};
    for (size_t i = 0; i < 3; i++) {
        JSHandle<JSHClass> sharedProtoHclass = NewSharedHClassWithProto(thread, sharedTypes[i], sharedSizes[i]);
        JSHandle<JSTaggedValue> collectedHandler;
        EXPECT_TRUE(runtime.GetHandler(sharedProtoOp, sharedProtoHclass, collectedHandler));
        EXPECT_TRUE(collectedHandler->IsPrototypeHandler());
    }
}

HWTEST_F_L0(NapiICRuntimeTest, UpdateLoadHandlerPrimitiveBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> propKey(factory->NewFromASCII("updateLoadKey"));
    JSHandle<JSTaggedValue> propValue(thread, JSTaggedValue(1));
    SetObjectProperty(thread, obj, propKey, propValue.GetTaggedValue());

    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(12));
    JSHandle<JSTaggedValue> numberKey(factory->NewFromASCII("toString"));
    JSHandle<ICInfo> numberInfo = NewRuntimeICInfo(thread);
    NapiICRuntime numberRuntime(thread, numberInfo, 0, ICKind::LoadIC);
    ObjectOperator numberOp(thread, numberValue, numberKey, OperatorType::PROTOTYPE_CHAIN);
    numberRuntime.UpdateLoadHandler(numberOp, numberKey, numberValue);
    EXPECT_TRUE(numberInfo->GetICSlot(thread, 0).IsString());
    EXPECT_TRUE(numberInfo->GetICSlot(thread, 1).IsTaggedArray());

    JSHandle<JSTaggedValue> stringValue(factory->NewFromASCII("hello"));
    JSHandle<JSTaggedValue> lengthKey(factory->NewFromASCII("length"));
    JSHandle<ICInfo> stringInfo = NewRuntimeICInfo(thread);
    NapiICRuntime stringRuntime(thread, stringInfo, 0, ICKind::LoadIC);
    ObjectOperator stringOp(thread, stringValue, lengthKey, OperatorType::OWN);
    stringRuntime.UpdateLoadHandler(stringOp, lengthKey, stringValue);
    EXPECT_TRUE(stringInfo->GetICSlot(thread, 0).IsString());
    EXPECT_TRUE(stringInfo->GetICSlot(thread, 1).IsTaggedArray());

    JSHandle<JSTaggedValue> boolValue(thread, JSTaggedValue::True());
    JSHandle<JSTaggedValue> boolKey(factory->NewFromASCII("toString"));
    JSHandle<ICInfo> boolInfo = NewRuntimeICInfo(thread);
    NapiICRuntime boolRuntime(thread, boolInfo, 0, ICKind::LoadIC);
    ObjectOperator boolOp(thread, boolValue, boolKey, OperatorType::PROTOTYPE_CHAIN);
    boolRuntime.UpdateLoadHandler(boolOp, boolKey, boolValue);
    EXPECT_TRUE(boolInfo->GetICSlot(thread, 0).IsString());

    JSHandle<ICInfo> failInfo = NewRuntimeICInfo(thread);
    NapiICRuntime failRuntime(thread, failInfo, 0, ICKind::GlobalLoadIC);
    ObjectOperator elementOp(thread, obj, static_cast<uint32_t>(0), OperatorType::OWN);
    failRuntime.UpdateLoadHandler(elementOp, propKey, obj);
    EXPECT_TRUE(failInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(failInfo->GetICSlot(thread, 1).IsUndefined());
}

HWTEST_F_L0(NapiICRuntimeTest, UpdateLoadHandlerElementAndMegaBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> propKey(factory->NewFromASCII("updateLoadKey"));
    JSHandle<JSTaggedValue> propValue(thread, JSTaggedValue(1));
    SetObjectProperty(thread, obj, propKey, propValue.GetTaggedValue());
    ObjectOperator ownOp(thread, obj, propKey, OperatorType::OWN);
    ownOp.SetFastMode(true);

    JSHandle<ICInfo> megaReturnInfo = NewRuntimeICInfo(thread);
    megaReturnInfo->SetICSlot(thread, 0, JSTaggedValue::Hole());
    megaReturnInfo->SetICSlot(thread, 1, JSTaggedValue::Hole());
    NapiICRuntime megaReturnRuntime(thread, megaReturnInfo, 0, ICKind::LoadIC);
    megaReturnRuntime.UpdateLoadHandler(ownOp, propKey, obj);
    EXPECT_TRUE(megaReturnInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(megaReturnInfo->GetICSlot(thread, 1).IsHole());

    JSHandle<ICInfo> namedInfo = NewRuntimeICInfo(thread);
    NapiICRuntime namedRuntime(thread, namedInfo, 0, ICKind::NamedLoadIC);
    namedRuntime.UpdateLoadHandler(ownOp, propKey, obj);
    EXPECT_TRUE(namedInfo->GetICSlot(thread, 0).IsWeak());

    JSHandle<JSTaggedValue> elementKey(thread, JSTaggedValue(0));
    SetObjectProperty(thread, obj, elementKey, propValue.GetTaggedValue());
    JSHandle<ICInfo> elementInfo = NewRuntimeICInfo(thread);
    NapiICRuntime elementRuntime(thread, elementInfo, 0, ICKind::LoadIC);
    ObjectOperator foundElementOp(thread, obj, static_cast<uint32_t>(0), OperatorType::OWN);
    elementRuntime.UpdateLoadHandler(foundElementOp, elementKey, obj);
    EXPECT_TRUE(elementInfo->GetICSlot(thread, 0).IsWeak());
    EXPECT_TRUE(HandlerBase::IsNormalElement(elementInfo->GetICSlot(thread, 1).GetInt()));
}

HWTEST_F_L0(NapiICRuntimeTest, UpdateLoadStringAndTypedArrayHandlers)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> stringValue(factory->NewFromASCII("hello"));
    JSHandle<ICInfo> stringInfo = NewRuntimeICInfo(thread);
    NapiICRuntime stringRuntime(thread, stringInfo, 0, ICKind::LoadIC);
    stringRuntime.UpdateLoadStringHandler(stringValue);
    EXPECT_TRUE(stringInfo->GetICSlot(thread, 0).IsWeak());
    EXPECT_TRUE(HandlerBase::IsStringElement(stringInfo->GetICSlot(thread, 1).GetInt()));

    JSHandle<ICInfo> megaStringInfo = NewRuntimeICInfo(thread);
    megaStringInfo->SetICSlot(thread, 0, JSTaggedValue::Hole());
    megaStringInfo->SetICSlot(thread, 1, JSTaggedValue::Hole());
    NapiICRuntime megaStringRuntime(thread, megaStringInfo, 0, ICKind::LoadIC);
    megaStringRuntime.UpdateLoadStringHandler(stringValue);
    EXPECT_TRUE(megaStringInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(megaStringInfo->GetICSlot(thread, 1).IsHole());

    JSHandle<JSTypedArray> typedArray = NewInt8TypedArray(thread, 4);
    JSHandle<JSTaggedValue> typedArrayValue = JSHandle<JSTaggedValue>::Cast(typedArray);
    JSHandle<ICInfo> typedArrayInfo = NewRuntimeICInfo(thread);
    NapiICRuntime typedArrayRuntime(thread, typedArrayInfo, 0, ICKind::LoadIC);
    typedArrayRuntime.UpdateTypedArrayHandler(typedArrayValue);
    EXPECT_TRUE(typedArrayInfo->GetICSlot(thread, 0).IsWeak());
    EXPECT_TRUE(HandlerBase::IsTypedArrayElement(typedArrayInfo->GetICSlot(thread, 1).GetInt()));

    JSHandle<ICInfo> megaTypedArrayInfo = NewRuntimeICInfo(thread);
    megaTypedArrayInfo->SetICSlot(thread, 0, JSTaggedValue::Hole());
    megaTypedArrayInfo->SetICSlot(thread, 1, JSTaggedValue::Hole());
    NapiICRuntime megaTypedArrayRuntime(thread, megaTypedArrayInfo, 0, ICKind::LoadIC);
    megaTypedArrayRuntime.UpdateTypedArrayHandler(typedArrayValue);
    EXPECT_TRUE(megaTypedArrayInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(megaTypedArrayInfo->GetICSlot(thread, 1).IsHole());
}

HWTEST_F_L0(NapiICRuntimeTest, UpdateStoreHandlerBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("storePropKey"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
    SetObjectProperty(thread, obj, key, value.GetTaggedValue());
    JSHandle<JSTaggedValue> receiverHClass(thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass());
    JSHandle<JSTaggedValue> transitionKey(factory->NewFromASCII("storeTransitionKey"));

    JSHandle<ICInfo> transitionInfo = NewRuntimeICInfo(thread);
    NapiICRuntime transitionRuntime(thread, transitionInfo, 0, ICKind::NamedStoreIC);
    transitionRuntime.UpdateReceiverHClass(receiverHClass);
    ObjectOperator transitionOp(thread, obj, transitionKey, OperatorType::OWN);
    transitionOp.SetFastMode(true);
    transitionOp.SetIndex(0);
    transitionOp.SetIsTransition(true);
    transitionRuntime.UpdateStoreHandler(transitionOp, transitionKey, obj);
    EXPECT_TRUE(transitionInfo->GetICSlot(thread, 0).IsWeak());
    EXPECT_TRUE(transitionInfo->GetICSlot(thread, 1).IsTransitionHandler());

    JSHandle<ICInfo> transitionProtoInfo = NewRuntimeICInfo(thread);
    NapiICRuntime transitionProtoRuntime(thread, transitionProtoInfo, 0, ICKind::NamedStoreIC);
    transitionProtoRuntime.UpdateReceiverHClass(receiverHClass);
    ObjectOperator transitionProtoOp(thread, obj, transitionKey, OperatorType::OWN);
    transitionProtoOp.SetFastMode(true);
    transitionProtoOp.SetIndex(0);
    transitionProtoOp.SetIsTransition(true);
    transitionProtoOp.SetIsOnPrototype(true);
    transitionProtoRuntime.UpdateStoreHandler(transitionProtoOp, transitionKey, obj);
    EXPECT_TRUE(transitionProtoInfo->GetICSlot(thread, 1).IsTransWithProtoHandler());

    JSHandle<ICInfo> protoInfo = NewRuntimeICInfo(thread);
    NapiICRuntime protoRuntime(thread, protoInfo, 0, ICKind::NamedStoreIC);
    protoRuntime.UpdateReceiverHClass(receiverHClass);
    ObjectOperator protoOp(thread, obj, key, OperatorType::OWN);
    protoOp.SetFastMode(true);
    protoOp.SetIndex(0);
    protoOp.SetIsOnPrototype(true);
    protoRuntime.UpdateStoreHandler(protoOp, key, obj);
    EXPECT_TRUE(protoInfo->GetICSlot(thread, 1).IsPrototypeHandler());

    JSHandle<ICInfo> globalProtoInfo = NewRuntimeICInfo(thread);
    NapiICRuntime globalProtoRuntime(thread, globalProtoInfo, 0, ICKind::GlobalStoreIC);
    globalProtoRuntime.UpdateReceiverHClass(receiverHClass);
    globalProtoRuntime.UpdateStoreHandler(protoOp, key, obj);
    EXPECT_TRUE(globalProtoInfo->GetICSlot(thread, 0).IsUndefined());
    EXPECT_TRUE(globalProtoInfo->GetICSlot(thread, 1).IsUndefined());
}

HWTEST_F_L0(NapiICRuntimeTest, UpdateStoreHandlerNormalBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("storePropKey"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
    SetObjectProperty(thread, obj, key, value.GetTaggedValue());
    JSHandle<JSTaggedValue> receiverHClass(thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass());
    JSHandle<ICInfo> normalInfo = NewRuntimeICInfo(thread);
    NapiICRuntime normalRuntime(thread, normalInfo, 0, ICKind::NamedStoreIC);
    normalRuntime.UpdateReceiverHClass(receiverHClass);
    ObjectOperator normalOp(thread, obj, key, OperatorType::OWN);
    normalOp.SetFastMode(true);
    normalRuntime.UpdateStoreHandler(normalOp, key, obj);
    EXPECT_TRUE(normalInfo->GetICSlot(thread, 0).IsWeak());
}

HWTEST_F_L0(NapiICRuntimeTest, UpdateStoreHandlerElementBranches)
{
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> receiverHClass(thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass());
    JSHandle<JSTaggedValue> elementKey(thread, JSTaggedValue(0));
    SetObjectProperty(thread, obj, elementKey, value.GetTaggedValue());

    ObjectOperator elementOp(thread, obj, static_cast<uint32_t>(0), OperatorType::OWN);
    elementOp.SetFastMode(true);
    JSHandle<ICInfo> elementInfo = NewRuntimeICInfo(thread);
    NapiICRuntime elementRuntime(thread, elementInfo, 0, ICKind::StoreIC);
    elementRuntime.UpdateReceiverHClass(receiverHClass);
    elementRuntime.UpdateStoreHandler(elementOp, elementKey, obj);
    EXPECT_TRUE(elementInfo->GetICSlot(thread, 0).IsWeak());

    JSHandle<ICInfo> globalElementInfo = NewRuntimeICInfo(thread);
    NapiICRuntime globalElementRuntime(thread, globalElementInfo, 0, ICKind::GlobalStoreIC);
    globalElementRuntime.UpdateReceiverHClass(receiverHClass);
    globalElementRuntime.UpdateStoreHandler(elementOp, elementKey, obj);
    EXPECT_TRUE(globalElementInfo->GetICSlot(thread, 0).IsUndefined());
    EXPECT_TRUE(globalElementInfo->GetICSlot(thread, 1).IsUndefined());
}

HWTEST_F_L0(NapiICRuntimeTest, LoadValueMissBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> nullValue(thread, JSTaggedValue::Null());
    JSHandle<JSTaggedValue> anyKey(factory->NewFromASCII("anyKey"));
    JSHandle<ICInfo> nullInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime nullRuntime(thread, nullInfo, 0, ICKind::LoadIC);
    JSTaggedValue nullResult = nullRuntime.LoadValueMiss(nullValue, anyKey);
    EXPECT_TRUE(nullResult.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();

    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(42));
    JSHandle<JSTaggedValue> toStringKey(factory->NewFromASCII("toString"));
    JSHandle<ICInfo> numberInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime numberRuntime(thread, numberInfo, 0, ICKind::LoadIC);
    JSTaggedValue numberResult = numberRuntime.LoadValueMiss(numberValue, toStringKey);
    EXPECT_FALSE(numberResult.IsException());
    EXPECT_FALSE(numberResult.IsUndefined());
    EXPECT_TRUE(numberInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> target = NewPlainObject(thread);
    JSHandle<JSTaggedValue> proxyKey(factory->NewFromASCII("proxyKey"));
    JSHandle<JSTaggedValue> proxyValue(thread, JSTaggedValue(88));
    SetObjectProperty(thread, target, proxyKey, proxyValue.GetTaggedValue());
    JSHandle<JSTaggedValue> proxyHandler = NewPlainObject(thread);
    JSHandle<JSProxy> proxy = factory->NewJSProxy(target, proxyHandler);
    JSHandle<JSTaggedValue> proxyValueHandle(proxy);
    JSHandle<ICInfo> proxyInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime proxyRuntime(thread, proxyInfo, 0, ICKind::LoadIC);
    JSTaggedValue proxyResult = proxyRuntime.LoadValueMiss(proxyValueHandle, proxyKey);
    EXPECT_EQ(proxyResult.GetInt(), 88);
    EXPECT_TRUE(proxyInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> stringValue(factory->NewFromASCII("hello"));
    JSHandle<JSTaggedValue> lengthKey(factory->NewFromASCII("length"));
    JSHandle<ICInfo> stringInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime stringRuntime(thread, stringInfo, 0, ICKind::LoadIC);
    JSTaggedValue stringResult = stringRuntime.LoadValueMiss(stringValue, lengthKey);
    EXPECT_EQ(stringResult.GetInt(), 5);
    EXPECT_TRUE(stringInfo->GetICSlot(thread, 0).IsWeak());
}

HWTEST_F_L0(NapiICRuntimeTest, LoadValueMissAccessorAndTypedArrayBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> accessorObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> accessorKey(factory->NewFromASCII("accGetKey"));
    JSHandle<JSFunction> getter = factory->NewJSFunction(env, reinterpret_cast<void *>(NapiAccessorGetterFunc));
    PropertyDescriptor getterDesc(thread);
    getterDesc.SetGetter(JSHandle<JSTaggedValue>::Cast(getter));
    ASSERT_TRUE(JSObject::DefineOwnProperty(thread, JSHandle<JSObject>::Cast(accessorObj), accessorKey, getterDesc));
    JSHandle<ICInfo> accessorInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime accessorRuntime(thread, accessorInfo, 0, ICKind::LoadIC);
    JSTaggedValue accessorResult = accessorRuntime.LoadValueMiss(accessorObj, accessorKey);
    EXPECT_EQ(accessorResult.GetInt(), 88);

    JSHandle<JSTypedArray> typedArray = NewInt8TypedArray(thread, 4);
    JSHandle<JSTaggedValue> typedArrayValue = JSHandle<JSTaggedValue>::Cast(typedArray);
    JSTypedArray::FastSetPropertyByIndex(
        thread, typedArrayValue.GetTaggedValue(), 0, JSTaggedValue(65), JSType::JS_INT8_ARRAY);
    JSHandle<JSTaggedValue> indexKey(factory->NewFromASCII("0"));
    JSHandle<ICInfo> typedArrayInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime typedArrayRuntime(thread, typedArrayInfo, 0, ICKind::LoadIC);
    JSTaggedValue typedArrayResult = typedArrayRuntime.LoadValueMiss(typedArrayValue, indexKey);
    EXPECT_EQ(typedArrayResult.GetInt(), 65);
    EXPECT_TRUE(typedArrayInfo->GetICSlot(thread, 0).IsWeak());

    JSHandle<JSTaggedValue> invalidIndexKey(factory->NewFromASCII("10"));
    JSHandle<ICInfo> invalidIndexInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime invalidIndexRuntime(thread, invalidIndexInfo, 0, ICKind::LoadIC);
    JSTaggedValue invalidIndexResult = invalidIndexRuntime.LoadValueMiss(typedArrayValue, invalidIndexKey);
    EXPECT_TRUE(invalidIndexResult.IsUndefined());
    EXPECT_TRUE(invalidIndexInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> typedArrayLengthKey(factory->NewFromASCII("length"));
    JSHandle<ICInfo> typedArrayLengthInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime typedArrayLengthRuntime(thread, typedArrayLengthInfo, 0, ICKind::LoadIC);
    JSTaggedValue typedArrayLengthResult = typedArrayLengthRuntime.LoadValueMiss(
        typedArrayValue, typedArrayLengthKey);
    EXPECT_EQ(typedArrayLengthResult.GetInt(), 4);
}

HWTEST_F_L0(NapiICRuntimeTest, LoadValueMissSharedAndDictBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> sharedArray = JSSharedArray::ArrayCreate(thread, JSTaggedNumber(2));
    JSHandle<JSTaggedValue> sharedLengthKey(factory->NewFromASCII("length"));
    JSHandle<ICInfo> sharedInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime sharedRuntime(thread, sharedInfo, 0, ICKind::LoadIC);
    JSTaggedValue sharedResult = sharedRuntime.LoadValueMiss(sharedArray, sharedLengthKey);
    EXPECT_EQ(sharedResult.GetInt(), 2);
    EXPECT_TRUE(sharedInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> dictObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> dictKey(factory->NewFromASCII("dictLoadKey"));
    JSHandle<JSTaggedValue> dictValue(thread, JSTaggedValue(99));
    SetObjectProperty(thread, dictObj, dictKey, dictValue.GetTaggedValue());
    JSObject::TransitionToDictionary(thread, JSHandle<JSObject>::Cast(dictObj));
    JSHandle<ICInfo> dictInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime dictRuntime(thread, dictInfo, 0, ICKind::LoadIC);
    JSTaggedValue dictResult = dictRuntime.LoadValueMiss(dictObj, dictKey);
    EXPECT_EQ(dictResult.GetInt(), 99);
    EXPECT_TRUE(dictInfo->GetICSlot(thread, 0).IsHole());
}

HWTEST_F_L0(NapiICRuntimeTest, LoadMissBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> target = NewPlainObject(thread);
    JSHandle<JSTaggedValue> ordinaryKey(factory->NewFromASCII("ordKey"));
    JSHandle<JSTaggedValue> ordinaryValue(thread, JSTaggedValue(66));
    SetObjectProperty(thread, target, ordinaryKey, ordinaryValue.GetTaggedValue());
    JSHandle<JSTaggedValue> proxyHandler = NewPlainObject(thread);
    JSHandle<JSProxy> proxy = factory->NewJSProxy(target, proxyHandler);
    JSHandle<JSTaggedValue> proxyValue(proxy);
    JSHandle<ICInfo> ordinaryInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime ordinaryRuntime(thread, ordinaryInfo, 0, ICKind::LoadIC);
    JSTaggedValue ordinaryResult = ordinaryRuntime.LoadMiss(proxyValue, ordinaryKey);
    EXPECT_EQ(ordinaryResult.GetInt(), 66);
    EXPECT_TRUE(ordinaryInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> receiver = NewPlainObject(thread);
    JSHandle<JSTaggedValue> globalKey(factory->NewFromASCII("napiGlobalLoadKey"));
    SlowRuntimeStub::StGlobalRecord(thread, globalKey.GetTaggedValue(), JSTaggedValue(123), false);
    JSHandle<ICInfo> globalInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime globalRuntime(thread, globalInfo, 0, ICKind::NamedGlobalLoadIC);
    JSTaggedValue globalResult = globalRuntime.LoadMiss(receiver, globalKey);
    EXPECT_EQ(globalResult.GetInt(), 123);
    EXPECT_TRUE(globalInfo->GetICSlot(thread, 0).IsPropertyBox());

    JSHandle<ICInfo> globalMegaInfo = NewRuntimeICInfo(thread);
    globalMegaInfo->SetICSlot(thread, 0, JSTaggedValue::Hole());
    globalMegaInfo->SetICSlot(thread, 1, JSTaggedValue::Hole());
    NapiLoadICRuntime globalMegaRuntime(thread, globalMegaInfo, 0, ICKind::NamedGlobalLoadIC);
    JSTaggedValue globalMegaResult = globalMegaRuntime.LoadMiss(receiver, globalKey);
    EXPECT_EQ(globalMegaResult.GetInt(), 123);
    EXPECT_TRUE(globalMegaInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> missingGlobalKey(factory->NewFromASCII("napiMissingGlobalKey"));
    JSHandle<ICInfo> tryInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime tryRuntime(thread, tryInfo, 0, ICKind::NamedGlobalTryLoadIC);
    JSTaggedValue tryResult = tryRuntime.LoadMiss(receiver, missingGlobalKey);
    EXPECT_TRUE(tryResult.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

HWTEST_F_L0(NapiICRuntimeTest, LoadMissFunctionAndAccessorBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> receiver = NewPlainObject(thread);
    JSHandle<JSFunction> privateGetter = factory->NewJSFunction(
        env, reinterpret_cast<void *>(NapiPrivateGetterFunc));
    JSHandle<JSTaggedValue> functionKey(privateGetter);
    JSHandle<ICInfo> privateGetterInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime privateGetterRuntime(thread, privateGetterInfo, 0, ICKind::LoadIC);
    JSTaggedValue privateGetterResult = privateGetterRuntime.LoadMiss(receiver, functionKey);
    EXPECT_EQ(privateGetterResult.GetInt(), 77);

    JSHandle<JSTaggedValue> accessorObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> accessorKey(factory->NewFromASCII("loadAccKey"));
    JSHandle<JSFunction> getter = factory->NewJSFunction(
        env, reinterpret_cast<void *>(NapiAccessorGetterFunc));
    PropertyDescriptor getterDesc(thread);
    getterDesc.SetGetter(JSHandle<JSTaggedValue>::Cast(getter));
    ASSERT_TRUE(JSObject::DefineOwnProperty(thread, JSHandle<JSObject>::Cast(accessorObj), accessorKey, getterDesc));
    JSHandle<ICInfo> accessorInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime accessorRuntime(thread, accessorInfo, 0, ICKind::LoadIC);
    JSTaggedValue accessorResult = accessorRuntime.LoadMiss(accessorObj, accessorKey);
    EXPECT_EQ(accessorResult.GetInt(), 88);

    JSHandle<JSTaggedValue> throwingObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> throwingKey(factory->NewFromASCII("throwingLoadKey"));
    JSHandle<JSFunction> throwingGetter = factory->NewJSFunction(
        env, reinterpret_cast<void *>(NapiThrowingGetterFunc));
    PropertyDescriptor throwingDesc(thread);
    throwingDesc.SetGetter(JSHandle<JSTaggedValue>::Cast(throwingGetter));
    ASSERT_TRUE(JSObject::DefineOwnProperty(
        thread, JSHandle<JSObject>::Cast(throwingObj), throwingKey, throwingDesc));
    JSHandle<ICInfo> throwingInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime throwingRuntime(thread, throwingInfo, 0, ICKind::LoadIC);
    JSTaggedValue throwingResult = throwingRuntime.LoadMiss(throwingObj, throwingKey);
    EXPECT_TRUE(throwingResult.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

HWTEST_F_L0(NapiICRuntimeTest, LoadMissDictionaryAndNumberBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> dictObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> dictKey(factory->NewFromASCII("dictLoadMissKey"));
    JSHandle<JSTaggedValue> dictValue(thread, JSTaggedValue(99));
    SetObjectProperty(thread, dictObj, dictKey, dictValue.GetTaggedValue());
    JSObject::TransitionToDictionary(thread, JSHandle<JSObject>::Cast(dictObj));
    JSHandle<ICInfo> dictInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime dictRuntime(thread, dictInfo, 0, ICKind::LoadIC);
    JSTaggedValue dictResult = dictRuntime.LoadMiss(dictObj, dictKey);
    EXPECT_EQ(dictResult.GetInt(), 99);
    EXPECT_TRUE(dictInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(5));
    JSHandle<JSTaggedValue> numberKey(factory->NewFromASCII("toFixed"));
    JSHandle<ICInfo> numberInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime numberRuntime(thread, numberInfo, 0, ICKind::LoadIC);
    JSTaggedValue numberResult = numberRuntime.LoadMiss(numberValue, numberKey);
    EXPECT_FALSE(numberResult.IsException());
    EXPECT_TRUE(numberInfo->GetICSlot(thread, 0).IsString());
}

HWTEST_F_L0(NapiICRuntimeTest, StoreMissBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> target = NewPlainObject(thread);
    JSHandle<JSTaggedValue> proxyKey(factory->NewFromASCII("proxySetKey"));
    JSHandle<JSTaggedValue> initialValue(thread, JSTaggedValue(1));
    SetObjectProperty(thread, target, proxyKey, initialValue.GetTaggedValue());
    JSHandle<JSTaggedValue> proxyHandler = NewPlainObject(thread);
    JSHandle<JSProxy> proxy = factory->NewJSProxy(target, proxyHandler);
    JSHandle<JSTaggedValue> proxyValue(proxy);
    JSHandle<JSTaggedValue> newValue(thread, JSTaggedValue(2));
    JSHandle<ICInfo> proxyInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime proxyRuntime(thread, proxyInfo, 0, ICKind::StoreIC);
    JSTaggedValue proxyResult = proxyRuntime.StoreMiss(proxyValue, proxyKey, newValue);
    EXPECT_TRUE(proxyResult.IsUndefined());
    EXPECT_TRUE(proxyInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_EQ(JSObject::GetProperty(thread, proxyValue, proxyKey).GetValue()->GetInt(), 2);

    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(7));
    JSHandle<ICInfo> numberInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime numberRuntime(thread, numberInfo, 0, ICKind::StoreIC);
    numberRuntime.StoreMiss(numberValue, proxyKey, newValue);
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
    EXPECT_TRUE(numberInfo->GetICSlot(thread, 0).IsHole());
}

HWTEST_F_L0(NapiICRuntimeTest, StoreMissGlobalBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> receiver = NewPlainObject(thread);
    JSHandle<JSTaggedValue> newValue(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> globalKey(factory->NewFromASCII("napiGlobalStoreKey"));
    SlowRuntimeStub::StGlobalRecord(thread, globalKey.GetTaggedValue(), JSTaggedValue(1), false);
    JSHandle<ICInfo> globalInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime globalRuntime(thread, globalInfo, 0, ICKind::NamedGlobalStoreIC);
    JSTaggedValue globalResult = globalRuntime.StoreMiss(receiver, globalKey, newValue);
    EXPECT_TRUE(globalResult.IsUndefined());
    EXPECT_TRUE(globalInfo->GetICSlot(thread, 0).IsPropertyBox());
    JSTaggedValue recordBox = SlowRuntimeStub::LdGlobalRecord(thread, globalKey.GetTaggedValue());
    ASSERT_TRUE(recordBox.IsPropertyBox());
    EXPECT_EQ(PropertyBox::Cast(recordBox.GetTaggedObject())->GetValue(thread).GetInt(), 2);

    JSHandle<JSTaggedValue> value3(thread, JSTaggedValue(3));
    JSHandle<ICInfo> globalMegaInfo = NewRuntimeICInfo(thread);
    globalMegaInfo->SetICSlot(thread, 0, JSTaggedValue::Hole());
    globalMegaInfo->SetICSlot(thread, 1, JSTaggedValue::Hole());
    NapiStoreICRuntime globalMegaRuntime(thread, globalMegaInfo, 0, ICKind::NamedGlobalStoreIC);
    JSTaggedValue globalMegaResult = globalMegaRuntime.StoreMiss(receiver, globalKey, value3);
    EXPECT_TRUE(globalMegaResult.IsUndefined());
    EXPECT_TRUE(globalMegaInfo->GetICSlot(thread, 0).IsHole());
    recordBox = SlowRuntimeStub::LdGlobalRecord(thread, globalKey.GetTaggedValue());
    EXPECT_EQ(PropertyBox::Cast(recordBox.GetTaggedObject())->GetValue(thread).GetInt(), 3);

    JSHandle<JSTaggedValue> missingGlobalKey(factory->NewFromASCII("napiMissingGlobalStoreKey"));
    JSHandle<ICInfo> tryStoreInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime tryStoreRuntime(thread, tryStoreInfo, 0, ICKind::NamedGlobalTryStoreIC);
    tryStoreRuntime.StoreMiss(receiver, missingGlobalKey, newValue);
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();

    JSHandle<JSTaggedValue> namedGlobalObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> newGlobalKey(factory->NewFromASCII("napiNewNamedGlobalKey"));
    JSHandle<ICInfo> namedGlobalStoreInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime namedGlobalStoreRuntime(
        thread, namedGlobalStoreInfo, 0, ICKind::NamedGlobalStoreIC);
    JSTaggedValue namedGlobalStoreResult = namedGlobalStoreRuntime.StoreMiss(
        namedGlobalObj, newGlobalKey, newValue);
    EXPECT_TRUE(namedGlobalStoreResult.IsUndefined());
    EXPECT_EQ(JSObject::GetProperty(thread, namedGlobalObj, newGlobalKey).GetValue()->GetInt(), 2);
}

HWTEST_F_L0(NapiICRuntimeTest, StoreMissOwnAndByNameBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> newValue(thread, JSTaggedValue(2));
    JSHandle<JSTaggedValue> ownObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> ownKey(factory->NewFromASCII("ownStoreKey"));
    JSHandle<ICInfo> ownInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime ownRuntime(thread, ownInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue ownResult = ownRuntime.StoreMiss(ownObj, ownKey, newValue, true, false);
    EXPECT_TRUE(ownResult.IsUndefined());
    EXPECT_EQ(JSObject::GetProperty(thread, ownObj, ownKey).GetValue()->GetInt(), 2);
    EXPECT_TRUE(ownInfo->GetICSlot(thread, 0).IsWeak());

    JSHandle<JSTaggedValue> byNameObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> byNameKey(factory->NewFromASCII("byNameStoreKey"));
    JSHandle<ICInfo> byNameInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime byNameRuntime(thread, byNameInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue byNameResult = byNameRuntime.StoreMiss(byNameObj, byNameKey, newValue, true, true);
    EXPECT_TRUE(byNameResult.IsUndefined());
    EXPECT_EQ(JSObject::GetProperty(thread, byNameObj, byNameKey).GetValue()->GetInt(), 2);
}

HWTEST_F_L0(NapiICRuntimeTest, StoreMissClassProtoAndSharedBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> newValue(thread, JSTaggedValue(2));
    JSHandle<JSHClass> classProtoHclass = factory->NewEcmaHClass(JSObject::SIZE, JSType::JS_OBJECT);
    classProtoHclass->SetClassPrototype(true);
    JSHandle<JSObject> classProtoRaw = factory->NewJSObject(classProtoHclass);
    JSHandle<JSTaggedValue> classProtoObj = JSHandle<JSTaggedValue>::Cast(classProtoRaw);
    JSHandle<JSTaggedValue> classProtoKey(factory->NewFromASCII("classProtoKey"));
    JSHandle<JSTaggedValue> value4(thread, JSTaggedValue(4));
    JSHandle<ICInfo> classProtoInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime classProtoRuntime(thread, classProtoInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue classProtoResult = classProtoRuntime.StoreMiss(
        classProtoObj, classProtoKey, value4, true, false);
    EXPECT_TRUE(classProtoResult.IsUndefined());
    PropertyDescriptor classProtoDesc(thread);
    EXPECT_TRUE(JSObject::GetOwnProperty(
        thread, JSHandle<JSObject>::Cast(classProtoObj), classProtoKey, classProtoDesc));
    EXPECT_FALSE(classProtoDesc.IsEnumerable());
    EXPECT_EQ(classProtoDesc.GetValue()->GetInt(), 4);

    JSHandle<JSTaggedValue> sharedArray = JSSharedArray::ArrayCreate(thread, JSTaggedNumber(2));
    JSHandle<JSTaggedValue> sharedIndexKey(thread, JSTaggedValue(0));
    PropertyDescriptor sharedIndexDesc(
        thread, JSHandle<JSTaggedValue>(thread, JSTaggedValue(1)), true, true, true);
    ASSERT_TRUE(JSSharedArray::DefineOwnProperty(
        thread, JSHandle<JSObject>::Cast(sharedArray), sharedIndexKey, sharedIndexDesc));
    JSHandle<JSTaggedValue> sharedKey(factory->NewFromASCII("0"));
    JSHandle<ICInfo> sharedInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime sharedRuntime(thread, sharedInfo, 0, ICKind::StoreIC);
    JSTaggedValue sharedResult = sharedRuntime.StoreMiss(sharedArray, sharedKey, newValue);
    EXPECT_TRUE(sharedResult.IsUndefined());
    EXPECT_TRUE(sharedInfo->GetICSlot(thread, 0).IsHole());
}

HWTEST_F_L0(NapiICRuntimeTest, StoreMissSetterAndAccessorBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> newValue(thread, JSTaggedValue(2));
    JSHandle<JSFunction> privateSetter = factory->NewJSFunction(
        env, reinterpret_cast<void *>(NapiPrivateSetterFunc));
    JSHandle<JSTaggedValue> functionKey(privateSetter);
    JSHandle<JSTaggedValue> setterObj = NewPlainObject(thread);
    JSHandle<ICInfo> privateSetterInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime privateSetterRuntime(thread, privateSetterInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue privateSetterResult = privateSetterRuntime.StoreMiss(setterObj, functionKey, newValue);
    EXPECT_TRUE(privateSetterResult.IsTrue());
    JSHandle<JSTaggedValue> setterResultKey(factory->NewFromASCII("setterResult"));
    EXPECT_EQ(JSObject::GetProperty(thread, setterObj, setterResultKey).GetValue()->GetInt(),
        NAPI_PRIVATE_SETTER_VALUE);

    JSHandle<JSTaggedValue> accessorObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> accessorKey(factory->NewFromASCII("storeAccKey"));
    JSHandle<JSFunction> setter = factory->NewJSFunction(env, reinterpret_cast<void *>(NapiPrivateSetterFunc));
    PropertyDescriptor setterDesc(thread);
    setterDesc.SetSetter(JSHandle<JSTaggedValue>::Cast(setter));
    ASSERT_TRUE(JSObject::DefineOwnProperty(
        thread, JSHandle<JSObject>::Cast(accessorObj), accessorKey, setterDesc));
    JSHandle<ICInfo> accessorInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime accessorRuntime(thread, accessorInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue accessorResult = accessorRuntime.StoreMiss(accessorObj, accessorKey, newValue);
    EXPECT_TRUE(accessorResult.IsUndefined());
    EXPECT_EQ(JSObject::GetProperty(thread, accessorObj, setterResultKey).GetValue()->GetInt(),
        NAPI_PRIVATE_SETTER_VALUE);
    EXPECT_TRUE(accessorInfo->GetICSlot(thread, 0).IsWeak());

    JSHandle<JSTaggedValue> throwingObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> throwingKey(factory->NewFromASCII("throwingSetKey"));
    JSHandle<JSFunction> throwingSetter = factory->NewJSFunction(
        env, reinterpret_cast<void *>(NapiThrowingSetterFunc));
    PropertyDescriptor throwingDesc(thread);
    throwingDesc.SetSetter(JSHandle<JSTaggedValue>::Cast(throwingSetter));
    ASSERT_TRUE(JSObject::DefineOwnProperty(
        thread, JSHandle<JSObject>::Cast(throwingObj), throwingKey, throwingDesc));
    JSHandle<ICInfo> throwingInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime throwingRuntime(thread, throwingInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue throwingResult = throwingRuntime.StoreMiss(throwingObj, throwingKey, newValue);
    EXPECT_TRUE(throwingResult.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
    EXPECT_TRUE(throwingInfo->GetICSlot(thread, 0).IsHole());
}

HWTEST_F_L0(NapiICRuntimeTest, StoreTypedArrayValueMissBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTypedArray> typedArray = NewInt8TypedArray(thread, 4);
    JSHandle<JSTaggedValue> typedArrayValue = JSHandle<JSTaggedValue>::Cast(typedArray);

    JSHandle<JSTaggedValue> indexKey(factory->NewFromASCII("0"));
    JSHandle<JSTaggedValue> value65(thread, JSTaggedValue(65));
    JSHandle<ICInfo> validInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime validRuntime(thread, validInfo, 0, ICKind::StoreIC);
    JSTaggedValue validResult = validRuntime.StoreMiss(typedArrayValue, indexKey, value65);
    EXPECT_FALSE(validResult.IsException());
    EXPECT_TRUE(validInfo->GetICSlot(thread, 0).IsWeak());
    JSTaggedValue stored = JSTypedArray::FastGetPropertyByIndex(
        thread, typedArrayValue.GetTaggedValue(), 0, JSType::JS_INT8_ARRAY);
    EXPECT_EQ(stored.GetInt(), 65);

    JSHandle<JSTaggedValue> invalidIndexKey(factory->NewFromASCII("10"));
    JSHandle<ICInfo> invalidInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime invalidRuntime(thread, invalidInfo, 0, ICKind::StoreIC);
    invalidRuntime.StoreMiss(typedArrayValue, invalidIndexKey, value65);
    EXPECT_TRUE(invalidInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> objectValue = NewPlainObject(thread);
    JSHandle<JSTaggedValue> indexOneKey(factory->NewFromASCII("1"));
    JSHandle<ICInfo> objectValueInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime objectValueRuntime(thread, objectValueInfo, 0, ICKind::StoreIC);
    objectValueRuntime.StoreMiss(typedArrayValue, indexOneKey, objectValue);
    EXPECT_TRUE(objectValueInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> extraKey(factory->NewFromASCII("typedArrayExtraKey"));
    JSHandle<JSTaggedValue> value5(thread, JSTaggedValue(5));
    JSHandle<ICInfo> extraInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime extraRuntime(thread, extraInfo, 0, ICKind::StoreIC);
    JSTaggedValue extraResult = extraRuntime.StoreMiss(typedArrayValue, extraKey, value5);
    EXPECT_TRUE(extraResult.IsUndefined());
    EXPECT_EQ(JSObject::GetProperty(thread, typedArrayValue, extraKey).GetValue()->GetInt(), 5);
}

HWTEST_F_L0(NapiICDisabledTest, DisabledICFallbackBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("disabledICKey"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(7));
    SetObjectProperty(thread, obj, key, value.GetTaggedValue());

    JSHandle<ICInfo> loadValueInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime loadValueRuntime(thread, loadValueInfo, 0, ICKind::LoadIC);
    JSTaggedValue loadValueResult = loadValueRuntime.LoadValueMiss(obj, key);
    EXPECT_EQ(loadValueResult.GetInt(), 7);
    EXPECT_TRUE(loadValueInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<ICInfo> loadMissInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime loadMissRuntime(thread, loadMissInfo, 0, ICKind::LoadIC);
    JSTaggedValue loadMissResult = loadMissRuntime.LoadMiss(obj, key);
    EXPECT_EQ(loadMissResult.GetInt(), 7);
    EXPECT_TRUE(loadMissInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTypedArray> typedArray = NewInt8TypedArray(thread, 4);
    JSHandle<JSTaggedValue> typedArrayValue = JSHandle<JSTaggedValue>::Cast(typedArray);
    JSTypedArray::FastSetPropertyByIndex(
        thread, typedArrayValue.GetTaggedValue(), 0, JSTaggedValue(66), JSType::JS_INT8_ARRAY);
    JSHandle<JSTaggedValue> indexKey(factory->NewFromASCII("0"));
    JSHandle<ICInfo> typedArrayLoadInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime typedArrayLoadRuntime(thread, typedArrayLoadInfo, 0, ICKind::LoadIC);
    JSTaggedValue typedArrayLoadResult = typedArrayLoadRuntime.LoadValueMiss(typedArrayValue, indexKey);
    EXPECT_EQ(typedArrayLoadResult.GetInt(), 66);
    EXPECT_TRUE(typedArrayLoadInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> lengthKey(factory->NewFromASCII("length"));
    JSHandle<ICInfo> typedArrayLengthInfo = NewRuntimeICInfo(thread);
    NapiLoadICRuntime typedArrayLengthRuntime(thread, typedArrayLengthInfo, 0, ICKind::LoadIC);
    JSTaggedValue typedArrayLengthResult = typedArrayLengthRuntime.LoadValueMiss(typedArrayValue, lengthKey);
    EXPECT_EQ(typedArrayLengthResult.GetInt(), 4);
    EXPECT_TRUE(typedArrayLengthInfo->GetICSlot(thread, 0).IsHole());
}

HWTEST_F_L0(NapiICDisabledTest, DisabledICStoreFallbackBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(7));
    JSHandle<JSTaggedValue> storeObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> storeKey(factory->NewFromASCII("disabledStoreKey"));
    JSHandle<ICInfo> storeInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime storeRuntime(thread, storeInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue storeResult = storeRuntime.StoreMiss(storeObj, storeKey, value);
    EXPECT_TRUE(storeResult.IsUndefined());
    EXPECT_EQ(JSObject::GetProperty(thread, storeObj, storeKey).GetValue()->GetInt(), 7);
    EXPECT_TRUE(storeInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTaggedValue> accessorObj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> accessorKey(factory->NewFromASCII("disabledAccKey"));
    JSHandle<JSFunction> setter = factory->NewJSFunction(env, reinterpret_cast<void *>(NapiPrivateSetterFunc));
    PropertyDescriptor setterDesc(thread);
    setterDesc.SetSetter(JSHandle<JSTaggedValue>::Cast(setter));
    ASSERT_TRUE(JSObject::DefineOwnProperty(
        thread, JSHandle<JSObject>::Cast(accessorObj), accessorKey, setterDesc));
    JSHandle<ICInfo> accessorInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime accessorRuntime(thread, accessorInfo, 0, ICKind::NamedStoreIC);
    JSTaggedValue accessorResult = accessorRuntime.StoreMiss(accessorObj, accessorKey, value);
    EXPECT_TRUE(accessorResult.IsUndefined());
    JSHandle<JSTaggedValue> setterResultKey(factory->NewFromASCII("setterResult"));
    EXPECT_EQ(JSObject::GetProperty(thread, accessorObj, setterResultKey).GetValue()->GetInt(),
        NAPI_PRIVATE_SETTER_VALUE);
    EXPECT_TRUE(accessorInfo->GetICSlot(thread, 0).IsHole());

    JSHandle<JSTypedArray> typedArray = NewInt8TypedArray(thread, 4);
    JSHandle<JSTaggedValue> typedArrayValue = JSHandle<JSTaggedValue>::Cast(typedArray);
    JSHandle<JSTaggedValue> indexKey(factory->NewFromASCII("0"));
    JSHandle<JSTaggedValue> value9(thread, JSTaggedValue(9));
    JSHandle<ICInfo> typedArrayStoreInfo = NewRuntimeICInfo(thread);
    NapiStoreICRuntime typedArrayStoreRuntime(thread, typedArrayStoreInfo, 0, ICKind::StoreIC);
    JSTaggedValue typedArrayStoreResult = typedArrayStoreRuntime.StoreMiss(
        typedArrayValue, indexKey, value9);
    EXPECT_FALSE(typedArrayStoreResult.IsException());
    EXPECT_TRUE(typedArrayStoreInfo->GetICSlot(thread, 0).IsHole());
    JSTaggedValue storedValue = JSTypedArray::FastGetPropertyByIndex(
        thread, typedArrayValue.GetTaggedValue(), 0, JSType::JS_INT8_ARRAY);
    EXPECT_EQ(storedValue.GetInt(), 9);
}

HWTEST_F_L0(NapiICMegaTest, MegaICCacheLoadAndStoreBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> obj = NewPlainObject(thread);
    JSHandle<JSTaggedValue> key(factory->NewFromASCII("megaCacheKey"));
    JSHandle<JSTaggedValue> value(thread, JSTaggedValue(1));
    SetObjectProperty(thread, obj, key, value.GetTaggedValue());
    JSHandle<JSTaggedValue> receiverHClass(thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass());
    ObjectOperator ownOp(thread, obj, key, OperatorType::OWN);
    ownOp.SetFastMode(true);

    JSHandle<ICInfo> loadInfo = NewRuntimeICInfo(thread);
    loadInfo->SetICSlot(thread, 0, JSTaggedValue::Hole());
    loadInfo->SetICSlot(thread, 1, key.GetTaggedValue());
    NapiICRuntime loadRuntime(thread, loadInfo, 0, ICKind::LoadIC);
    loadRuntime.UpdateLoadHandler(ownOp, key, obj);
    EXPECT_TRUE(loadInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(loadInfo->GetICSlot(thread, 1).IsString());
    MegaICCache *loadCache = thread->GetLoadMegaICCache();
    ASSERT_NE(loadCache, nullptr);
    JSTaggedValue cachedLoad = loadCache->Get(
        thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass(), key.GetTaggedValue());
    EXPECT_FALSE(cachedLoad.IsHole());

    JSHandle<ICInfo> storeInfo = NewRuntimeICInfo(thread);
    storeInfo->SetICSlot(thread, 0, JSTaggedValue::Hole());
    storeInfo->SetICSlot(thread, 1, key.GetTaggedValue());
    NapiICRuntime storeRuntime(thread, storeInfo, 0, ICKind::NamedStoreIC);
    storeRuntime.UpdateReceiverHClass(receiverHClass);
    storeRuntime.UpdateStoreHandler(ownOp, key, obj);
    EXPECT_TRUE(storeInfo->GetICSlot(thread, 0).IsHole());
    EXPECT_TRUE(storeInfo->GetICSlot(thread, 1).IsString());
    MegaICCache *storeCache = thread->GetStoreMegaICCache();
    ASSERT_NE(storeCache, nullptr);
    JSTaggedValue cachedStore = storeCache->Get(
        thread, JSObject::Cast(obj->GetTaggedObject())->GetJSHClass(), key.GetTaggedValue());
    EXPECT_FALSE(cachedStore.IsHole());
}

} // namespace panda::test
