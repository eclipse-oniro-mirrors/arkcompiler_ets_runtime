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

#include "ecmascript/arksteed/arksteed_bailout.h"

#include "gtest/gtest.h"

namespace panda::ecmascript::arksteed {

TEST(ArkSteedBailoutReasonTest, StringNamesMatchLoggedReasons)
{
    EXPECT_STREQ(ArkSteedBailoutReasonString(ArkSteedBailoutReason::NONE), "none");
    EXPECT_STREQ(ArkSteedBailoutReasonString(ArkSteedBailoutReason::LOOP_STRUCTURE_VIOLATION),
                 "loop-structure-violation");
    EXPECT_STREQ(ArkSteedBailoutReasonString(ArkSteedBailoutReason::FRAME_STATE_HOLE), "frame-state-hole");
    EXPECT_STREQ(ArkSteedBailoutReasonString(ArkSteedBailoutReason::DEOPT_NULL_VALUE), "deopt-null-value");
    EXPECT_STREQ(ArkSteedCompileStatusCodeString(ArkSteedCompileStatusCode::FAILED), "failed");
    EXPECT_STREQ(ArkSteedBailoutReasonString(static_cast<ArkSteedBailoutReason>(0xff)), "<invalid>");
}

}  // namespace panda::ecmascript::arksteed
