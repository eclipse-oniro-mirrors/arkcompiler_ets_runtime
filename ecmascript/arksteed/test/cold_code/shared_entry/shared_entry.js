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

const timer = new Int32Array(new SharedArrayBuffer(4));

function makeAdder(step) {
    return function add(value) { return value + step; };
}
for (let i = 0; i < 32; ++i) makeAdder(i)(1);
const original = makeAdder(3);
for (let i = 0; i < 32; ++i) original(i);
ArkTools.arkSteedCompileSync(original);
const alias = makeAdder(9);
print(ArkTools.arkSteedIsCompiled(original));
print(ArkTools.arkSteedIsCompiled(alias));
print(alias(1));
// Establish the first marking timestamp before measuring cold time.
ArkTools.GC.startGC("old", undefined, true);
Atomics.wait(timer, 0, 0, 1200);
ArkTools.GC.startGC("old", undefined, true);
function waitForCold() {
    Atomics.wait(timer, 0, 0, 3200);
}
waitForCold();
print(original(4));
ArkTools.GC.startGC("old", undefined, true);
print(ArkTools.arkSteedIsCompiled(alias));
waitForCold();
ArkTools.GC.startGC("old", undefined, true);
print(ArkTools.arkSteedIsCompiled(original));
print(ArkTools.arkSteedIsCompiled(alias));
print(original(2) + alias(2));
