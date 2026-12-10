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

// @ts-nocheck
//! PARAMS --compiler-jit-hotness-threshold=10000
//! EXEC_COUNT_GE *loadInt8Dynamic 8
//! EXEC_COUNT_GE *loadInt16Dynamic 8
//! EXEC_COUNT_GE *pairInt8Dynamic 7
//! EXEC_COUNT_GE *pairInt16Dynamic 7
//! EXEC_COUNT_GE *signInt8Dynamic 8
//! EXEC_COUNT_GE *signInt16Dynamic 8
//! DEOPT_COUNT * 0
declare function print(arg: any): void;

// Dynamic index on small (on-heap) Int8Array/Int16Array: the element address is
// data + index << shift, i.e. the register-offset LDRSB/LDRSH form on arm64
// (MOVSBL/MOVSWL on x64). Every element must be sign-extended to a Number.

//! METHOD loadInt8Dynamic
//! HAS TypedArrayIntLoadElement
function loadInt8Dynamic(a, i) {
    return a[i];
}

//! METHOD loadInt16Dynamic
//! HAS TypedArrayIntLoadElement
function loadInt16Dynamic(a, i) {
    return a[i];
}

//! METHOD pairInt8Dynamic
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 2
function pairInt8Dynamic(a, i) {
    // Adjacent elements: a wrong extension of a[i] shifts the whole pair.
    return a[i] * 256 + a[i + 1];
}

//! METHOD pairInt16Dynamic
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 2
function pairInt16Dynamic(a, i) {
    return a[i] * 256 + a[i + 1];
}

//! METHOD signInt8Dynamic
//! HAS TypedArrayIntLoadElement
function signInt8Dynamic(a, i) {
    return a[i] < 0 ? -1 : (a[i] > 0 ? 1 : 0);
}

//! METHOD signInt16Dynamic
//! HAS TypedArrayIntLoadElement
function signInt16Dynamic(a, i) {
    return a[i] < 0 ? -1 : (a[i] > 0 ? 1 : 0);
}

const i8 = new Int8Array([-128, -1, 0, 1, 127, -3, 42, 100]);
const i16 = new Int16Array([-32768, -1, 0, 1, 32767, -300, 12345, -12345]);

for (let n = 0; n < 1000; n++) {
    const i = n & 7;
    loadInt8Dynamic(i8, i);
    loadInt16Dynamic(i16, i);
    pairInt8Dynamic(i8, i & 6);
    pairInt16Dynamic(i16, i & 6);
    signInt8Dynamic(i8, i);
    signInt16Dynamic(i16, i);
}
ArkTools.arkSteedCompileSync(loadInt8Dynamic);
ArkTools.arkSteedCompileSync(loadInt16Dynamic);
ArkTools.arkSteedCompileSync(pairInt8Dynamic);
ArkTools.arkSteedCompileSync(pairInt16Dynamic);
ArkTools.arkSteedCompileSync(signInt8Dynamic);
ArkTools.arkSteedCompileSync(signInt16Dynamic);

for (let i = 0; i < 8; i++) {
    print(i + ":" + loadInt8Dynamic(i8, i) + ":" + loadInt16Dynamic(i16, i) + ":" +
          signInt8Dynamic(i8, i) + ":" + signInt16Dynamic(i16, i));
}
for (let i = 0; i < 7; i++) {
    print(i + ":" + pairInt8Dynamic(i8, i) + ":" + pairInt16Dynamic(i16, i));
}
