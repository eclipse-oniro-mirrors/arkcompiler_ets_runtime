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

//! METHOD closureIter
//! HAS JumpLoop

// Closures created in loops plus for-of/for-in iteration with early break. The
// iterator protocol adds exception edges, not edges into a loop body from
// outside it, so the method must keep compiling.
function closureIter(n: number): number {
    let s: number = 0;
    let fns: (() => number)[] = [];
    for (let i = 0; i < n; i++) {
        fns.push(function (): number { return i * 2; });
    }
    for (let j = 0; j < fns.length; j++) {
        s += fns[j]();
    }
    let arr: number[][] = [];
    for (let i = 0; i < n; i++) {
        arr.push([i, i * 2]);
    }
    for (const [a, b] of arr) {
        s += a + b;
        if (s > 100) { break; }
    }
    let obj = { x: 1, y: 2, z: 3 };
    for (const k in obj) {
        s += obj[k as keyof typeof obj];
    }
    let m = new Map<string, number>();
    for (let i = 0; i < n; i++) {
        m.set("k" + i, i);
    }
    for (const [key, v] of m) {
        s += v;
        if (v > n / 2) { break; }
    }
    return s;
}

ArkTools.arkSteedCompileSync(closureIter);
print(ArkTools.arkSteedIsCompiled(closureIter));
print(closureIter(4));
print(closureIter(10));
print(closureIter(30));
