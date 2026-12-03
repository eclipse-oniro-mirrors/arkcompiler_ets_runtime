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

function cold(x) { return x + 7; }
function used(x) { return x - 5; }

for (let i = 0; i < 32; ++i) {
    cold(i);
    used(i);
}
ArkTools.arkSteedCompileSync(cold);
ArkTools.arkSteedCompileSync(used);
print(ArkTools.arkSteedIsCompiled(cold) && ArkTools.arkSteedIsCompiled(used));

Atomics.wait(timer, 0, 0, 1200);
ArkTools.GC.startGC("young", undefined, true);
print(ArkTools.arkSteedIsCompiled(cold));
Atomics.wait(timer, 0, 0, 3200);
print(used(12));
ArkTools.GC.startGC("young", undefined, true);
print(ArkTools.arkSteedIsCompiled(cold));
print(ArkTools.arkSteedIsCompiled(used));
print(cold(3));
ArkTools.arkSteedCompileSync(cold);
print(ArkTools.arkSteedIsCompiled(cold));
print(cold(4));
ArkTools.GC.startGC("young", undefined, true);
ArkTools.GC.startGC("old", undefined, true);
ArkTools.GC.startGC("full", undefined, true);
print(cold(5));
print(ArkTools.arkSteedIsCompiled(cold));
