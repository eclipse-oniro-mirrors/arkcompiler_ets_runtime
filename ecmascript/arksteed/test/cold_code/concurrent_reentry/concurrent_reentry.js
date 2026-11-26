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

//! PARAMS --compiler-jit-coldcode-age-threshold=2 --compiler-jit-hotness-threshold=60000 --compiler-jit-ic-feedback-threshold=60000

//! COMPILE_COUNT_GE *reheated 1

function reheated(value) { return value + 1; }
function idle(value) { return value - 1; }
for (let i = 0; i < 32; ++i) {
    reheated(i);
    idle(i);
}
const timer = new Int32Array(new SharedArrayBuffer(4));
let ranInstalled = false;
let observed = 0;
function reenter() {
    ranInstalled = ArkTools.arkSteedIsCompiled(reheated);
    observed = reheated(8);
}
ArkTools.arkSteedCompileSync(reheated);
ArkTools.arkSteedCompileSync(idle);
// At the first age observation the code remains below the threshold, even if
// collection finishes before the callback. Verify the compiled reentry here.
// Establish the first marking timestamp before measuring cold time.
ArkTools.GC.startGC("old", undefined, true);
Atomics.wait(timer, 0, 0, 1200);
ArkTools.GC.startGC("old", reenter, true);
print(ranInstalled && observed === 9);
// Observe the reset age once, then allow it to reach the cold threshold.
Atomics.wait(timer, 0, 0, 3200);
ArkTools.GC.startGC("old", undefined, true);
Atomics.wait(timer, 0, 0, 3200);
observed = 0;
ArkTools.GC.startGC("old", reenter, true);
// A safepoint may finish collection before callback entry. Both the retained
// compiled entry and interpreter fallback must return the same result.
if (observed !== 9) throw new Error("Incorrect reentry result after cold marking");
print(reheated(41));
print(idle(41));
ArkTools.arkSteedCompileSync(reheated);
print(ArkTools.arkSteedIsCompiled(reheated));
