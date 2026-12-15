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

//! PARAMS --compiler-jit-hotness-threshold=60000 --enable-heap-verify=true
//! COMPILE_COUNT *withStr 1

// The deopt literal table of a compiled function is filled when the code is installed, with one
// raw store per entry. Its entries are heap constants that appear in deopt frame states; for
// ArkSteed code these are constant-pool strings such as `k` below, which is live at the deopt
// point of `x + 1`.
//
// The table is written through the standard write barrier, which registers the reference for the
// GC and keeps a running concurrent marking informed. This case checks the functional contract
// of that path: the table is written (it is non-empty here), collections run afterwards with heap
// verification enabled, and the deopt then rebuilds `k` from the table.
//
// The young-generation and shared-heap registrations of the barrier are not covered: constant-pool
// strings are allocated outside the young generation, and no other heap constant of ArkSteed
// code reaches the table.

function withStr(x) {
    const k = "a constant string kept live across the deopt point";
    const n = x + 1;
    return k.length + n;
}

for (let i = 0; i < 60; i++) {
    withStr(i);
}
ArkTools.arkSteedCompileSync(withStr);
print("compiled: " + ArkTools.arkSteedIsCompiled(withStr));

// Collections run with the installed table in place.
ArkTools.hintGC(0);
ArkTools.hintGC(0);
print("after gc: " + withStr(5));

// A string argument breaks the integer assumption of `x + 1`: the eager deopt rebuilds the frame
// with `k` taken from the literal table.
const result = withStr("s");
print("deopt: " + result + ", compiled after: " + ArkTools.arkSteedIsCompiled(withStr));

if (result !== "a constant string kept live across the deopt point".length + "s1") {
    throw new Error("wrong value after deopt: " + result);
}
