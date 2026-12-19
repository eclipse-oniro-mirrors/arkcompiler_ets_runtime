/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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
#include <utility>
#include <vector>

#include "ecmascript/builtins/builtins_relative_time_format.h"

#include "ecmascript/global_env.h"
#include "ecmascript/js_relative_time_format.h"
#include "ecmascript/tests/test_helper.h"

using namespace panda::ecmascript;
using namespace panda::ecmascript::builtins;

namespace panda::test {
class BuiltinsRelativeTimeFormatTest : public BaseTestWithScope<true> {
};

// new RelativeTimeFormat(newTarget is undefined)
HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, RelativeTimeFormatConstructor)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> newTarget(env->GetRelativeTimeFormatFunction());

    JSHandle<JSTaggedValue> localesString(factory->NewFromASCII("en"));
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*newTarget), 8);
    ecmaRuntimeCallInfo->SetFunction(newTarget.GetTaggedValue());
    ecmaRuntimeCallInfo->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetCallArg(0, localesString.GetTaggedValue());
    // option tag is default value
    ecmaRuntimeCallInfo->SetCallArg(1, JSTaggedValue::Undefined());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsRelativeTimeFormat::RelativeTimeFormatConstructor(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);

    EXPECT_TRUE(result.IsJSRelativeTimeFormat());
}

static JSTaggedValue JSRelativeTimeFormatCreateWithLocaleTest(JSThread *thread, JSHandle<JSTaggedValue> &locale,
                                                              JSHandle<JSTaggedValue> &numericValue)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> newTarget(env->GetRelativeTimeFormatFunction());
    JSHandle<JSTaggedValue> objFun = env->GetObjectFunction();
    JSHandle<JSObject> optionsObj = factory->NewJSObjectByConstructor(JSHandle<JSFunction>(objFun), objFun);

    JSHandle<JSTaggedValue> typeKey = thread->GlobalConstants()->GetHandledNumericString();
    JSObject::SetProperty(thread, optionsObj, typeKey, numericValue);

    JSHandle<JSTaggedValue> localesString = locale;
    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue(*newTarget), 8);
    ecmaRuntimeCallInfo->SetFunction(newTarget.GetTaggedValue());
    ecmaRuntimeCallInfo->SetThis(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetCallArg(0, localesString.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(1, optionsObj.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsRelativeTimeFormat::RelativeTimeFormatConstructor(ecmaRuntimeCallInfo);
    EXPECT_TRUE(result.IsJSRelativeTimeFormat());
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

JSTaggedValue FormatCommon(JSThread *thread, JSHandle<JSRelativeTimeFormat> &jsPluralRules,
                           JSHandle<JSTaggedValue> &numberValue, JSHandle<JSTaggedValue> &unitValue)
{
    auto ecmaRuntimeCallInfo =
        TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 8);  // 8: arg max len
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(jsPluralRules.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, numberValue.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(1, unitValue.GetTaggedValue());

    auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsRelativeTimeFormat::Format(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

// format(1, auto)
HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, Format_001)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("auto")); // the default value
    JSHandle<JSRelativeTimeFormat> jsPluralRules =
        JSHandle<JSRelativeTimeFormat>(thread, JSRelativeTimeFormatCreateWithLocaleTest(
                                        thread, locale, numericValue));
    JSHandle<JSTaggedValue> unitValue(factory->NewFromASCII("day"));
    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(1));
    auto result = FormatCommon(thread, jsPluralRules, numberValue, unitValue);

    JSHandle<EcmaString> handleEcmaStr(thread, result);
    EXPECT_STREQ("tomorrow", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

// format(0, auto)
HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, Format_002)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("auto"));
    JSHandle<JSRelativeTimeFormat> jsPluralRules =
        JSHandle<JSRelativeTimeFormat>(thread, JSRelativeTimeFormatCreateWithLocaleTest(
                                        thread, locale, numericValue));
    JSHandle<JSTaggedValue> unitValue(factory->NewFromASCII("day"));
    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(0));
    auto result = FormatCommon(thread, jsPluralRules, numberValue, unitValue);

    JSHandle<EcmaString> handleEcmaStr(thread, result);
    EXPECT_STREQ("today", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

// format(-1, auto)
HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, Format_003)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("auto")); // the default value
    JSHandle<JSRelativeTimeFormat> jsPluralRules =
        JSHandle<JSRelativeTimeFormat>(thread, JSRelativeTimeFormatCreateWithLocaleTest(
                                        thread, locale, numericValue));
    JSHandle<JSTaggedValue> unitValue(factory->NewFromASCII("day"));
    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(-1));

    auto result = FormatCommon(thread, jsPluralRules, numberValue, unitValue);

    JSHandle<EcmaString> handleEcmaStr(thread, result);
    EXPECT_STREQ("yesterday", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

// format(-1, always)
HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, Format_004)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("always")); // the default value
    JSHandle<JSRelativeTimeFormat> jsPluralRules =
        JSHandle<JSRelativeTimeFormat>(thread, JSRelativeTimeFormatCreateWithLocaleTest(
                                        thread, locale, numericValue));
    JSHandle<JSTaggedValue> unitValue(factory->NewFromASCII("day"));
    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(-1));

    auto result = FormatCommon(thread, jsPluralRules, numberValue, unitValue);

    JSHandle<EcmaString> handleEcmaStr(thread, result);
    EXPECT_STREQ("1 day ago", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

// format(1, always)
HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, Format_005)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("always")); // the default value
    JSHandle<JSRelativeTimeFormat> jsPluralRules =
        JSHandle<JSRelativeTimeFormat>(thread, JSRelativeTimeFormatCreateWithLocaleTest(
                                        thread, locale, numericValue));
    JSHandle<JSTaggedValue> unitValue(factory->NewFromASCII("day"));
    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(1));
    auto result = FormatCommon(thread, jsPluralRules, numberValue, unitValue);

    JSHandle<EcmaString> handleEcmaStr(thread, result);
    EXPECT_STREQ("in 1 day", EcmaStringAccessor(handleEcmaStr).ToCString(thread).c_str());
}

HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, FormatToParts)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> lengthKey = thread->GlobalConstants()->GetHandledLengthString();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("always"));
    JSHandle<JSRelativeTimeFormat> jsPluralRules =
        JSHandle<JSRelativeTimeFormat>(thread, JSRelativeTimeFormatCreateWithLocaleTest(
                                        thread, locale, numericValue));
    JSHandle<JSTaggedValue> unitValue(factory->NewFromASCII("seconds"));
    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(10));

    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 8);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(jsPluralRules.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(0, numberValue.GetTaggedValue());
    ecmaRuntimeCallInfo->SetCallArg(1, unitValue.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsRelativeTimeFormat::FormatToParts(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);

    JSHandle<JSArray> resultArr(thread, result);
    EXPECT_EQ(JSObject::GetProperty(thread, JSHandle<JSObject>(resultArr), lengthKey).GetValue()->GetInt(), 3);
}

HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, ResolvedOptions)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    auto globalConst = thread->GlobalConstants();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("de-DE"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("auto"));
    JSHandle<JSRelativeTimeFormat> jsPluralRules =
        JSHandle<JSRelativeTimeFormat>(thread, JSRelativeTimeFormatCreateWithLocaleTest(
                                        thread, locale, numericValue));

    auto ecmaRuntimeCallInfo = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 4);
    ecmaRuntimeCallInfo->SetFunction(JSTaggedValue::Undefined());
    ecmaRuntimeCallInfo->SetThis(jsPluralRules.GetTaggedValue());

    [[maybe_unused]] auto prev = TestHelper::SetupFrame(thread, ecmaRuntimeCallInfo);
    JSTaggedValue result = BuiltinsRelativeTimeFormat::ResolvedOptions(ecmaRuntimeCallInfo);
    TestHelper::TearDownFrame(thread, prev);

    JSHandle<JSTaggedValue> resultObj =
        JSHandle<JSTaggedValue>(thread, JSTaggedValue(static_cast<JSTaggedType>(result.GetRawData())));
    // judge whether the properties of the object are the same as those of jsrelativetimeformat tag
    JSHandle<JSTaggedValue> localeKey = globalConst->GetHandledLocaleString();
    EXPECT_EQ(JSTaggedValue::SameValue(thread,
        JSObject::GetProperty(thread, resultObj, localeKey).GetValue(), locale), true);
    JSHandle<JSTaggedValue> styleKey = globalConst->GetHandledStyleString();
    JSHandle<JSTaggedValue> styleValue(factory->NewFromASCII("long"));
    EXPECT_EQ(JSTaggedValue::SameValue(thread,
        JSObject::GetProperty(thread, resultObj, styleKey).GetValue(), styleValue), true);
    JSHandle<JSTaggedValue> numberingSystemKey = globalConst->GetHandledNumberingSystemString();
    JSHandle<JSTaggedValue> numberingSystemValue(factory->NewFromASCII("latn"));
    EXPECT_EQ(JSTaggedValue::SameValue(thread,
        JSObject::GetProperty(thread, resultObj, numberingSystemKey).GetValue(), numberingSystemValue), true);
}

namespace {
using RTFBuiltin = JSTaggedValue (*)(EcmaRuntimeCallInfo *);

JSTaggedValue CallRTFFunction(JSThread *thread, RTFBuiltin fn, JSTaggedValue thisValue,
                              const std::vector<JSTaggedValue> &args)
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

void ExpectRTFException(JSThread *thread, JSTaggedValue result)
{
    EXPECT_TRUE(result.IsException());
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

JSTaggedValue CreateRTFFromOptions(JSThread *thread, JSHandle<JSTaggedValue> &locale,
                                   const JSHandle<JSObject> &options)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> newTarget(env->GetRelativeTimeFormatFunction());
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, newTarget.GetTaggedValue(), 8);
    info->SetFunction(newTarget.GetTaggedValue());
    info->SetThis(JSTaggedValue::Undefined());
    info->SetCallArg(0, locale.GetTaggedValue());
    info->SetCallArg(1, options.GetTaggedValue());
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = BuiltinsRelativeTimeFormat::RelativeTimeFormatConstructor(info);
    TestHelper::TearDownFrame(thread, prev);
    return result;
}

JSHandle<JSObject> CreateRTFOptionsObject(JSThread *thread)
{
    auto *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> objectFunc(env->GetObjectFunction());
    return factory->NewJSObjectByConstructor(objectFunc, JSHandle<JSTaggedValue>::Cast(objectFunc));
}
}  // namespace

HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, ConstructorErrorBranches)
{
    JSHandle<GlobalEnv> env = thread->GetEcmaVM()->GetGlobalEnv();
    JSHandle<JSFunction> newTarget(env->GetRelativeTimeFormatFunction());
    auto *info = TestHelper::CreateEcmaRuntimeCallInfo(thread, JSTaggedValue::Undefined(), 6);
    info->SetFunction(newTarget.GetTaggedValue());
    info->SetThis(JSTaggedValue::Undefined());
    auto *prev = TestHelper::SetupFrame(thread, info);
    JSTaggedValue result = BuiltinsRelativeTimeFormat::RelativeTimeFormatConstructor(info);
    TestHelper::TearDownFrame(thread, prev);
    ExpectRTFException(thread, result);

    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<TaggedArray> invalidLocalesArray(factory->NewTaggedArray(1));
    invalidLocalesArray->Set(thread, 0, JSTaggedValue(1));
    JSHandle<JSTaggedValue> invalidLocales(JSArray::CreateArrayFromList(thread, invalidLocalesArray));
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSObject> options = CreateRTFOptionsObject(thread);
    JSObject::SetProperty(thread, options, thread->GlobalConstants()->GetHandledNumericString(),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("bad")));
    result = CreateRTFFromOptions(thread, invalidLocales, options);
    ExpectRTFException(thread, result);

    JSHandle<JSObject> numericOptions = CreateRTFOptionsObject(thread);
    JSObject::SetProperty(thread, numericOptions, thread->GlobalConstants()->GetHandledNumericString(),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("bad")));
    result = CreateRTFFromOptions(thread, locale, numericOptions);
    ExpectRTFException(thread, result);

    JSHandle<JSObject> styleOptions = CreateRTFOptionsObject(thread);
    JSObject::SetProperty(thread, styleOptions, thread->GlobalConstants()->GetHandledStyleString(),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("bad")));
    result = CreateRTFFromOptions(thread, locale, styleOptions);
    ExpectRTFException(thread, result);
}

HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, SupportedLocalesOfBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSTaggedValue result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::SupportedLocalesOf,
        JSTaggedValue::Undefined(), {locale.GetTaggedValue()});
    EXPECT_TRUE(result.IsJSArray());
    EXPECT_FALSE(thread->HasPendingException());

    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::SupportedLocalesOf,
        JSTaggedValue::Undefined(), {JSTaggedValue::Undefined()});
    EXPECT_TRUE(result.IsJSArray());

    JSHandle<JSObject> options = CreateRTFOptionsObject(thread);
    JSObject::SetProperty(thread, options, thread->GlobalConstants()->GetHandledLocaleMatcherString(),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("lookup")));
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::SupportedLocalesOf,
        JSTaggedValue::Undefined(), {locale.GetTaggedValue(), options.GetTaggedValue()});
    EXPECT_TRUE(result.IsJSArray());

    JSHandle<TaggedArray> invalidLocalesArray(factory->NewTaggedArray(1));
    invalidLocalesArray->Set(thread, 0, JSTaggedValue(1));
    JSHandle<JSTaggedValue> invalidLocales(JSArray::CreateArrayFromList(thread, invalidLocalesArray));
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::SupportedLocalesOf,
        JSTaggedValue::Undefined(), {invalidLocales.GetTaggedValue()});
    ExpectRTFException(thread, result);

    JSHandle<JSObject> badOptions = CreateRTFOptionsObject(thread);
    JSObject::SetProperty(thread, badOptions, thread->GlobalConstants()->GetHandledLocaleMatcherString(),
        JSHandle<JSTaggedValue>(factory->NewFromASCII("bad")));
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::SupportedLocalesOf,
        JSTaggedValue::Undefined(), {locale.GetTaggedValue(), badOptions.GetTaggedValue()});
    ExpectRTFException(thread, result);
}

HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, FormatAndResolvedOptionsErrorBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    JSHandle<JSTaggedValue> numericValue(factory->NewFromASCII("auto"));
    JSHandle<JSTaggedValue> jsPluralRules(thread,
        JSRelativeTimeFormatCreateWithLocaleTest(thread, locale, numericValue));
    JSHandle<JSTaggedValue> unitValue(factory->NewFromASCII("day"));
    JSHandle<JSTaggedValue> numberValue(thread, JSTaggedValue(1));
    JSHandle<JSTaggedValue> symbol(thread, thread->GlobalConstants()->GetIteratorSymbol());

    JSTaggedValue result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::Format,
        JSTaggedValue::Undefined(), {numberValue.GetTaggedValue(), unitValue.GetTaggedValue()});
    ExpectRTFException(thread, result);
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::FormatToParts,
        JSTaggedValue::Undefined(), {numberValue.GetTaggedValue(), unitValue.GetTaggedValue()});
    ExpectRTFException(thread, result);
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::ResolvedOptions,
        JSTaggedValue::Undefined(), {});
    ExpectRTFException(thread, result);

    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::Format,
        jsPluralRules.GetTaggedValue(), {symbol.GetTaggedValue(), unitValue.GetTaggedValue()});
    ExpectRTFException(thread, result);
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::Format,
        jsPluralRules.GetTaggedValue(), {numberValue.GetTaggedValue(), symbol.GetTaggedValue()});
    ExpectRTFException(thread, result);
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::FormatToParts,
        jsPluralRules.GetTaggedValue(), {symbol.GetTaggedValue(), unitValue.GetTaggedValue()});
    ExpectRTFException(thread, result);
    result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::FormatToParts,
        jsPluralRules.GetTaggedValue(), {numberValue.GetTaggedValue(), symbol.GetTaggedValue()});
    ExpectRTFException(thread, result);
}

HWTEST_F_L0(BuiltinsRelativeTimeFormatTest, ResolvedOptionsStyleAndNumericBranches)
{
    ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
    JSHandle<JSTaggedValue> locale(factory->NewFromASCII("en"));
    const std::array<std::pair<const char *, const char *>, 2> cases = {{
        {"short", "always"}, {"narrow", "auto"}}};
    for (const auto &item : cases) {
        JSHandle<JSObject> options = CreateRTFOptionsObject(thread);
        JSObject::SetProperty(thread, options, thread->GlobalConstants()->GetHandledStyleString(),
            JSHandle<JSTaggedValue>(factory->NewFromASCII(item.first)));
        JSObject::SetProperty(thread, options, thread->GlobalConstants()->GetHandledNumericString(),
            JSHandle<JSTaggedValue>(factory->NewFromASCII(item.second)));
        JSTaggedValue rtf = CreateRTFFromOptions(thread, locale, options);
        ASSERT_TRUE(rtf.IsJSRelativeTimeFormat());
        JSTaggedValue result = CallRTFFunction(thread, BuiltinsRelativeTimeFormat::ResolvedOptions,
            rtf, {});
        ASSERT_TRUE(result.IsECMAObject());
        JSHandle<JSTaggedValue> resultObj(thread, result);
        JSHandle<JSTaggedValue> styleKey = thread->GlobalConstants()->GetHandledStyleString();
        JSHandle<JSTaggedValue> expectedStyle(factory->NewFromASCII(item.first));
        EXPECT_TRUE(JSTaggedValue::SameValue(thread,
            JSObject::GetProperty(thread, resultObj, styleKey).GetValue(), expectedStyle));
        JSHandle<JSTaggedValue> numericKey = thread->GlobalConstants()->GetHandledNumericString();
        JSHandle<JSTaggedValue> expectedNumeric(factory->NewFromASCII(item.second));
        EXPECT_TRUE(JSTaggedValue::SameValue(thread,
            JSObject::GetProperty(thread, resultObj, numericKey).GetValue(), expectedNumeric));
    }
}
} // namespace panda::test
