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

//! PARAMS --compiler-enable-jitfort=false
//! COMPILE_COUNT *hotAdd 1

// A JIT-compiled function is marked by a Full GC while JitFort is disabled
// (--compiler-enable-jitfort=false). Without JitFort the instructions of a
// MachineCode object live inside the object itself, so MachineCode::GetText()
// returns that inline address and GC marking must not treat it as a JitFort
// buffer (JitFort::AddrToFortRegionIdx would abort on it).
//
// A Full GC with this live machine code must complete and the function must
// keep running with the same results.

function hotAdd(a: number, b: number): number {
    let s = 0;
    for (let i = 0; i < 64; i++) {
        s = (s + a * i + b) | 0;
    }
    return s;
}

for (let i = 0; i < 20; i++) {
    hotAdd(i, i + 1);
}
ArkTools.arkSteedCompileSync(hotAdd);
print("compiled: " + ArkTools.arkSteedIsCompiled(hotAdd));

// Execute the compiled function once before the collection.
hotAdd(10, 20);

// The result computed by the interpreter for the same inputs, independent of the compiled code.
let expected = 0;
for (let i = 0; i < 64; i++) {
    expected = (expected + 30 * i + 40) | 0;
}

// Marking the live machine code object with JitFort disabled used to crash here.
ArkTools.forceFullGC();
const actual = hotAdd(30, 40);
print("after full gc: " + (actual === expected));
if (actual !== expected) {
    throw new Error("hotAdd changed across full GC: " + actual + " != " + expected);
}
