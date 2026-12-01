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

#include "ecmascript/ecma_vm.h"
#include "ecmascript/js_thread.h"
#include "ecmascript/object_factory.h"
#include "ecmascript/stubs/runtime_stubs.h"
#include "ecmascript/tests/test_helper.h"

namespace panda::test {

using namespace panda::ecmascript;

class ArkSteedThrowTest : public BaseTestWithScope<false> {
};

HWTEST_F_L0(ArkSteedThrowTest, ThrowWithoutLazyDeoptUpdatesExceptionState)
{
    ObjectFactory *factory = instance->GetFactory();
    JSHandle<JSObject> errorObj = factory->GetJSError(ErrorType::TYPE_ERROR, "test error");
    JSTaggedValue exceptionValue = errorObj.GetTaggedValue();
    JSTaggedType argv[] = {exceptionValue.GetRawData()};

    auto result = RuntimeStubs::ThrowWithoutLazyDeopt(
        thread->GetGlueAddr(), 1, reinterpret_cast<uintptr_t>(argv));

    EXPECT_EQ(result, JSTaggedValue::Hole().GetRawData());
    EXPECT_EQ(thread->GetException(), exceptionValue);
    EXPECT_EQ(thread->GetLastException(), exceptionValue);
    EXPECT_TRUE(thread->HasPendingException());
    thread->ClearException();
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
}
