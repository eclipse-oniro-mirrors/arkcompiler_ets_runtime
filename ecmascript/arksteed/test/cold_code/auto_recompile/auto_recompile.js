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

//! PARAMS --compiler-jit-coldcode-age-threshold=2 --compiler-jit-hotness-threshold=32 --compiler-jit-ic-feedback-threshold=32

function increment(x) { return x + 1; }
const timer = new Int32Array(new SharedArrayBuffer(4));
// Keep the driver at script level so a compiled caller cannot inline increment.
let sum = 0;
for (let i = 0; i < 4000; ++i) sum += increment(i & 31);
print(sum);
ArkTools.waitJitCompileFinish(increment);
print(ArkTools.arkSteedIsCompiled(increment));
// Allow a complete elapsed second before the first age observation.
// Establish the first marking timestamp before measuring cold time.
ArkTools.GC.startGC("old", undefined, true);
Atomics.wait(timer, 0, 0, 1200);
ArkTools.GC.startGC("old", undefined, true);
Atomics.wait(timer, 0, 0, 3200);
ArkTools.GC.startGC("old", undefined, true);
print(ArkTools.arkSteedIsCompiled(increment));
print(increment(41));
sum = 0;
for (let i = 0; i < 4000; ++i) sum += increment(i & 31);
print(sum);
ArkTools.waitAllJitCompileFinish();
print(ArkTools.arkSteedIsCompiled(increment));
