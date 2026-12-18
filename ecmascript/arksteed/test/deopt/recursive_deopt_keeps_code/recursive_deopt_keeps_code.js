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

//! PARAMS --compiler-jit-hotness-threshold=100
//! COMPILE_COUNT *rec 1
//! DEOPT_COUNT_GE Deoptimize* 1

// An eager deopt of an inner frame of a recursive compiled function must not drop the
// compiled code of that function.
//
// `rec` is compiled and then called with a string, which makes the innermost frame
// (n === 0) fail its integer assumption on `x + 1` and deopt. The frames of the same
// compiled `rec` above it are still executing its code, so this deopt is a recursive
// one: the compiled code has to stay alive until those outer frames return.
//
// The value of `x + 1` is discarded, so the outer frames keep seeing integers and do
// not deopt themselves.

function rec(n, x) {
    if (n === 0) {
        return ((x + 1), 0);
    }
    return rec(n - 1, x) + n;
}

for (let i = 0; i < 60; i++) {
    rec(3, 1);
}
ArkTools.arkSteedCompileSync(rec);
print("compiled before: " + ArkTools.arkSteedIsCompiled(rec));

print("deopt call: " + rec(3, "s"));
print("sum: " + rec(3, 1));
