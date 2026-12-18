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

#include "ecmascript/ecma_string.h"
#include "ecmascript/ecma_vm.h"
#include "ecmascript/js_thread.h"
#include "ecmascript/jit/jit.h"
#include "ecmascript/object_factory.h"
#include "ecmascript/stubs/runtime_stubs.h"
#include "ecmascript/tests/test_helper.h"

namespace panda::test {

using namespace panda::ecmascript;

class ArkSteedThrowTest : public BaseTestWithScope<false> {};

static void CheckException(JSThread *thread, JSType type, const char *expectedMessage = nullptr)
{
    ASSERT_TRUE(thread->HasPendingException());
    JSTaggedValue exception = thread->GetException();
    ASSERT_TRUE(exception.IsJSError());
    EXPECT_EQ(exception.GetTaggedObject()->GetClass()->GetObjectType(), type);
    EXPECT_EQ(thread->GetLastException(), exception);

    if (expectedMessage != nullptr) {
        ObjectFactory *factory = thread->GetEcmaVM()->GetFactory();
        JSHandle<JSTaggedValue> error(thread, exception);
        auto message =
            JSTaggedValue::GetProperty(thread, error, JSHandle<JSTaggedValue>(factory->NewFromASCII("message")))
                .GetValue();
        ASSERT_TRUE(message->IsString());
        EXPECT_EQ(EcmaStringAccessor(JSHandle<EcmaString>::Cast(message)).ToStdString(thread), expectedMessage);
    }
    thread->ClearException();
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowWithoutLazyDeoptUpdatesExceptionState)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> errorObj = factory->GetJSError(ErrorType::TYPE_ERROR, "test error");
    JSTaggedValue exceptionValue = errorObj.GetTaggedValue();
    JSTaggedType argv[] = {exceptionValue.GetRawData()};

    auto result = RuntimeStubs::ThrowWithoutLazyDeopt(thread->GetGlueAddr(), 1, reinterpret_cast<uintptr_t>(argv));

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    EXPECT_EQ(thread->GetException(), exceptionValue);
    EXPECT_EQ(thread->GetLastException(), exceptionValue);
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
}

HWTEST_F_L0(ArkSteedThrowTest, SetExceptionSkipsLazyDeoptWhenDisabled)
{
    auto &options = instance->GetJSOptions();
    bool oldValue = options.IsEnableJitLazyDeopt();
    options.SetEnableJitLazyDeopt(false);
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> errorObj = factory->GetJSError(ErrorType::TYPE_ERROR, "test error");

    thread->SetException(errorObj.GetTaggedValue());
    options.SetEnableJitLazyDeopt(oldValue);

    CheckException(thread, JSType::JS_TYPE_ERROR, "test error");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowConstAssignmentWithoutLazyDeoptSetsException)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<EcmaString> name = factory->NewFromASCII("value");
    JSTaggedType argv[] = {name.GetTaggedValue().GetRawData()};

    auto result =
        RuntimeStubs::ThrowConstAssignmentWithoutLazyDeopt(thread->GetGlueAddr(), 1, reinterpret_cast<uintptr_t>(argv));

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "Assignment to const variable value");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowThrowNotExistsWithoutLazyDeoptSetsException)
{
    auto result = RuntimeStubs::ThrowThrowNotExistsWithoutLazyDeopt(thread->GetGlueAddr(), 0, 0);

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "Throw method is not defined");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowPatternNonCoercibleWithoutLazyDeoptSetsException)
{
    auto result = RuntimeStubs::ThrowPatternNonCoercibleWithoutLazyDeopt(thread->GetGlueAddr(), 0, 0);

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "objectnotcoercible");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowDeleteSuperPropertyWithoutLazyDeoptSetsException)
{
    auto result = RuntimeStubs::ThrowDeleteSuperPropertyWithoutLazyDeopt(thread->GetGlueAddr(), 0, 0);

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_REFERENCE_ERROR, "Can not delete super property");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowUndefinedIfHoleWithoutLazyDeoptSetsException)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<EcmaString> name = factory->NewFromASCII("value");
    JSTaggedType argv[] = {name.GetTaggedValue().GetRawData()};

    auto result =
        RuntimeStubs::ThrowUndefinedIfHoleWithoutLazyDeopt(thread->GetGlueAddr(), 1, reinterpret_cast<uintptr_t>(argv));

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_REFERENCE_ERROR, "value is not initialized");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowIfNotObjectWithoutLazyDeoptSetsException)
{
    auto result = RuntimeStubs::ThrowIfNotObjectWithoutLazyDeopt(thread->GetGlueAddr(), 0, 0);

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "Inner return result is not object");
}

HWTEST_F_L0(ArkSteedThrowTest, IndependentThrowPreservesPendingException)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> errorObj = factory->GetJSError(ErrorType::TYPE_ERROR, "original error");
    JSTaggedValue exceptionValue = errorObj.GetTaggedValue();
    thread->SetExceptionWithoutLazyDeopt(exceptionValue);

    RuntimeStubs::ThrowIfNotObjectWithoutLazyDeopt(thread->GetGlueAddr(), 0, 0);

    EXPECT_EQ(thread->GetException(), exceptionValue);
    EXPECT_EQ(thread->GetLastException(), exceptionValue);
    thread->ClearException();
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowNotCallableExceptionWithoutLazyDeoptHandlesOptionalValue)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<EcmaString> name = factory->NewFromASCII("target");
    JSTaggedType argv[] = {name.GetTaggedValue().GetRawData(), JSTaggedValue(42).GetRawData()};

    auto result = RuntimeStubs::ThrowNotCallableExceptionWithoutLazyDeopt(thread->GetGlueAddr(), 1,
                                                                          reinterpret_cast<uintptr_t>(argv));
    EXPECT_EQ(result, JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "target is not callable");

    argv[0] = name.GetTaggedValue().GetRawData();
    result = RuntimeStubs::ThrowNotCallableExceptionWithoutLazyDeopt(thread->GetGlueAddr(), 2,
                                                                     reinterpret_cast<uintptr_t>(argv));
    EXPECT_EQ(result, JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "target is not callable, target is 42");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowNotCallableExceptionHandlesOptionalValue)
{
    auto &options = instance->GetJSOptions();
    bool oldValue = options.IsEnableJitLazyDeopt();
    options.SetEnableJitLazyDeopt(false);
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<EcmaString> name = factory->NewFromASCII("target");
    JSTaggedType argv[] = {name.GetTaggedValue().GetRawData(), JSTaggedValue(42).GetRawData()};

    auto result = RuntimeStubs::ThrowNotCallableException(thread->GetGlueAddr(), 1, reinterpret_cast<uintptr_t>(argv));
    EXPECT_EQ(result, JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "target is not callable");

    argv[0] = name.GetTaggedValue().GetRawData();
    result = RuntimeStubs::ThrowNotCallableException(thread->GetGlueAddr(), 2, reinterpret_cast<uintptr_t>(argv));
    options.SetEnableJitLazyDeopt(oldValue);
    EXPECT_EQ(result, JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "target is not callable, target is 42");
}

HWTEST_F_L0(ArkSteedThrowTest, SetExceptionWithoutLazyDeoptIgnoresLazyDeoptOption)
{
    auto &options = instance->GetJSOptions();
    bool oldValue = options.IsEnableJitLazyDeopt();
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> errorObj = factory->GetJSError(ErrorType::TYPE_ERROR, "test error");

    for (int lazyDeopt = 0; lazyDeopt <= 1; ++lazyDeopt) {
        options.SetEnableJitLazyDeopt(lazyDeopt != 0);
        thread->SetExceptionWithoutLazyDeopt(errorObj.GetTaggedValue());
        CheckException(thread, JSType::JS_TYPE_ERROR, "test error");
    }
    options.SetEnableJitLazyDeopt(oldValue);
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowPatternNonCoercibleUsesLazyDeoptModeByDefault)
{
    auto &options = instance->GetJSOptions();
    bool oldValue = options.IsEnableJitLazyDeopt();
    options.SetEnableJitLazyDeopt(false);

    auto result = RuntimeStubs::ThrowPatternNonCoercible(thread->GetGlueAddr(), 0, 0);
    options.SetEnableJitLazyDeopt(oldValue);

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "objectnotcoercible");
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowNotExistsPreservesPendingException)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> originalError = factory->GetJSError(ErrorType::TYPE_ERROR, "original error");
    thread->SetExceptionWithoutLazyDeopt(originalError.GetTaggedValue());

    auto result = RuntimeStubs::ThrowThrowNotExistsWithoutLazyDeopt(thread->GetGlueAddr(), 0, 0);

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "original error");
}

HWTEST_F_L0(ArkSteedThrowTest, SharedThrowHelperPreservesPendingException)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> originalError = factory->GetJSError(ErrorType::TYPE_ERROR, "original error");
    thread->SetExceptionWithoutLazyDeopt(originalError.GetTaggedValue());

    auto result = RuntimeStubs::ThrowPatternNonCoercibleWithoutLazyDeopt(thread->GetGlueAddr(), 0, 0);

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "original error");
}

using ThrowSuperStub = JSTaggedType (*)(uintptr_t, uint32_t, uintptr_t);
constexpr uint32_t SUPER_CHECK_ARGC = 2;
constexpr int CALL_SUPER_BEFORE_THIS_CHECK = 0;
constexpr int FORBIDDEN_SUPER_REBIND_THIS_CHECK = 1;
constexpr int UNKNOWN_SUPER_CALL_CHECK = 2;

static void CheckSuperNotCorrectCallBranches(JSThread *thread, ThrowSuperStub stub)
{
    auto call = [thread, stub](int index, JSTaggedValue thisValue) {
        JSTaggedType argv[] = {JSTaggedValue(index).GetRawData(), thisValue.GetRawData()};
        return stub(thread->GetGlueAddr(), SUPER_CHECK_ARGC, reinterpret_cast<uintptr_t>(argv));
    };

    EXPECT_EQ(call(CALL_SUPER_BEFORE_THIS_CHECK, JSTaggedValue::Undefined()), JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_REFERENCE_ERROR);

    EXPECT_EQ(call(CALL_SUPER_BEFORE_THIS_CHECK, JSTaggedValue::Hole()), JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_REFERENCE_ERROR);

    EXPECT_EQ(call(CALL_SUPER_BEFORE_THIS_CHECK, JSTaggedValue(1)), JSTaggedValue::True().GetRawData());
    EXPECT_FALSE(thread->HasPendingException());

    EXPECT_EQ(call(FORBIDDEN_SUPER_REBIND_THIS_CHECK, JSTaggedValue(1)), JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_REFERENCE_ERROR);

    EXPECT_EQ(call(FORBIDDEN_SUPER_REBIND_THIS_CHECK, JSTaggedValue::Undefined()), JSTaggedValue::True().GetRawData());
    EXPECT_FALSE(thread->HasPendingException());

    EXPECT_EQ(call(FORBIDDEN_SUPER_REBIND_THIS_CHECK, JSTaggedValue::Hole()), JSTaggedValue::True().GetRawData());
    EXPECT_FALSE(thread->HasPendingException());

    EXPECT_EQ(call(UNKNOWN_SUPER_CALL_CHECK, JSTaggedValue(1)), JSTaggedValue::True().GetRawData());
    EXPECT_FALSE(thread->HasPendingException());
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowIfSuperNotCorrectCallWithoutLazyDeoptCoversAllBranches)
{
    CheckSuperNotCorrectCallBranches(thread, RuntimeStubs::ThrowIfSuperNotCorrectCallWithoutLazyDeopt);
}

HWTEST_F_L0(ArkSteedThrowTest, ThrowIfSuperNotCorrectCallUsesLazyDeoptModeByDefault)
{
    auto &options = instance->GetJSOptions();
    bool oldValue = options.IsEnableJitLazyDeopt();
    options.SetEnableJitLazyDeopt(false);

    CheckSuperNotCorrectCallBranches(thread, RuntimeStubs::ThrowIfSuperNotCorrectCall);
    options.SetEnableJitLazyDeopt(oldValue);
}

#ifdef NDEBUG
HWTEST_F_L0(ArkSteedThrowTest, ThrowReferenceErrorPreservesPendingException)
{
    auto &options = instance->GetJSOptions();
    bool oldValue = options.IsEnableJitLazyDeopt();
    options.SetEnableJitLazyDeopt(false);
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> originalError = factory->GetJSError(ErrorType::TYPE_ERROR, "original error");
    JSHandle<EcmaString> name = factory->NewFromASCII("value");
    thread->SetExceptionWithoutLazyDeopt(originalError.GetTaggedValue());
    JSTaggedType argv[] = {name.GetTaggedValue().GetRawData()};

    auto result = RuntimeStubs::ThrowReferenceError(thread->GetGlueAddr(), 1, reinterpret_cast<uintptr_t>(argv));
    options.SetEnableJitLazyDeopt(oldValue);

    EXPECT_EQ(result, JSTaggedValue::Exception().GetRawData());
    CheckException(thread, JSType::JS_TYPE_ERROR, "original error");
}
#endif
}  // namespace panda::test
