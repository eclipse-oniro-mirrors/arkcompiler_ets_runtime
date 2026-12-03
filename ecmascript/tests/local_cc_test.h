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

#ifndef ECMASCRIPT_TESTS_LOCAL_CC_TEST_H
#define ECMASCRIPT_TESTS_LOCAL_CC_TEST_H

#include "ecmascript/tests/test_helper.h"

namespace panda::test {
class LocalCCTest : public BaseTestWithScope<false> {
public:
    void SetUp() override;

    class IgnoreGCScope {
    public:
        explicit IgnoreGCScope(ecmascript::Heap *heap);
        ~IgnoreGCScope();

    private:
        ecmascript::Heap *heap_ {nullptr};
    };

    JSHandle<ecmascript::TaggedArray> AllocateWithoutGC(size_t size);
    ecmascript::Heap *heap_ {nullptr};
};
}  // namespace panda::test

#endif  // ECMASCRIPT_TESTS_LOCAL_CC_TEST_H
