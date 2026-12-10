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
//! EXEC_COUNT_GE *constInt8 3
//! EXEC_COUNT_GE *constInt16 3
//! EXEC_COUNT_GE *constInt8At5 3
//! EXEC_COUNT_GE *constInt16At0 3
//! EXEC_COUNT_GE *constInt16Negative 3
//! DEOPT_COUNT * 0
declare function print(arg: any): void;

// Constant index on small (on-heap) Int8Array/Int16Array. A constant index that
// scales into the 12-bit immediate range is kept out of a register (UseAny) and
// loads at data + offset: the immediate-offset LDRSB/LDRSH encoding on arm64.
// The elements are still runtime memory: every row below mutates them first.

//! METHOD constInt8
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 4
function constInt8(a) {
    return a[0] + a[1] * 256 + a[3] * 3 + a[7];
}

//! METHOD constInt16
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 3
function constInt16(a) {
    return a[2] + a[5] * 7 + a[6];
}

//! METHOD constInt8At5
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 1
function constInt8At5(a) {
    return a[5];
}

//! METHOD constInt16At0
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 1
function constInt16At0(a) {
    return a[0];
}

//! METHOD constInt16Negative
//! HAS TypedArrayIntLoadElement
function constInt16Negative(a) {
    return a[4] < 0;
}

const i8 = new Int8Array([-128, -1, 0, 1, 127, -3, 42, 100]);
const i16 = new Int16Array([-32768, -1, 0, 1, 32767, -300, 12345, -12345]);

for (let n = 0; n < 1000; n++) {
    constInt8(i8);
    constInt16(i16);
    constInt8At5(i8);
    constInt16At0(i16);
    constInt16Negative(i16);
}
ArkTools.arkSteedCompileSync(constInt8);
ArkTools.arkSteedCompileSync(constInt16);
ArkTools.arkSteedCompileSync(constInt8At5);
ArkTools.arkSteedCompileSync(constInt16At0);
ArkTools.arkSteedCompileSync(constInt16Negative);

function row() {
    print(constInt8(i8) + ":" + constInt16(i16) + ":" + constInt8At5(i8) + ":" +
          constInt16At0(i16) + ":" + constInt16Negative(i16));
}

row();
i8[0] = 127; i8[1] = 127; i8[3] = -128; i8[7] = -128;
i16[2] = -32768; i16[5] = 32767; i16[6] = -32768;
row();
i8[5] = 127; i16[0] = 32767; i16[4] = -32768;
row();
