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

#ifndef ECMASCRIPT_ARKSTEED_BAILOUT_H
#define ECMASCRIPT_ARKSTEED_BAILOUT_H

#include <cstdint>

namespace panda::ecmascript::arksteed {

/*
 * Status returned by compilation passes that can abandon a compile
 * ("bail-out policy"): flattened (obfuscated) bytecode breaks invariants the
 * graph builder relies on. The compile is aborted, the function stays
 * interpreted, and further tier-up is disabled.
 */
enum class ArkSteedCompileStatusCode : uint8_t {
    OK = 0,
    // Historical name for the success/no-bailout value.
    NONE = OK,
    // A loop-body block has a predecessor outside the loop.
    LOOP_STRUCTURE_VIOLATION = 1,
    // A live-in frame-state slot has no written value (hole).
    FRAME_STATE_HOLE = 2,
    // A NULL reached deopt metadata consumers past the known detectors.
    DEOPT_NULL_VALUE = 3,
    // The pass failed without a special bail-out reason.
    FAILED = 4,
};

using ArkSteedBailoutReason = ArkSteedCompileStatusCode;

constexpr const char *ArkSteedCompileStatusCodeString(ArkSteedCompileStatusCode status)
{
    switch (status) {
        case ArkSteedCompileStatusCode::OK:
            return "none";
        case ArkSteedCompileStatusCode::LOOP_STRUCTURE_VIOLATION:
            return "loop-structure-violation";
        case ArkSteedCompileStatusCode::FRAME_STATE_HOLE:
            return "frame-state-hole";
        case ArkSteedCompileStatusCode::DEOPT_NULL_VALUE:
            return "deopt-null-value";
        case ArkSteedCompileStatusCode::FAILED:
            return "failed";
        default:
            return "<invalid>";
    }
}

constexpr const char *ArkSteedBailoutReasonString(ArkSteedBailoutReason reason)
{
    return ArkSteedCompileStatusCodeString(reason);
}

}  // namespace panda::ecmascript::arksteed

#endif  // ECMASCRIPT_ARKSTEED_BAILOUT_H
