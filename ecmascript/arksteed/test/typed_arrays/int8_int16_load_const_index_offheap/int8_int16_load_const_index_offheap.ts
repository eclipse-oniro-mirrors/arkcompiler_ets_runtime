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
//! EXEC_COUNT_GE *constInt8Far 2
//! EXEC_COUNT_GE *constInt16Far 2
//! EXEC_COUNT_GE *constInt8BeyondImmediate 2
//! EXEC_COUNT_GE *constInt16BeyondImmediate 2
//! DEOPT_COUNT * 0
declare function print(arg: any): void;

// Constant index on large (off-heap) Int8Array/Int16Array, whose data pointer is
// the buffer pointer plus the byte offset. The immediate range of the arm64
// LDRSB/LDRSH encoding covers byte offsets up to 4095 (scaled by the element
// size), so index 4095 is the last immediate form for both element types and
// index 5000 falls back to the register-offset form on every platform.

//! METHOD constInt8Far
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 3
function constInt8Far(a) {
    return a[1000] + a[4095] * 3 + a[4094];
}

//! METHOD constInt16Far
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 3
function constInt16Far(a) {
    return a[2047] + a[4095] * 3 + a[1];
}

//! METHOD constInt8BeyondImmediate
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 1
function constInt8BeyondImmediate(a) {
    return a[5000];
}

//! METHOD constInt16BeyondImmediate
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 1
function constInt16BeyondImmediate(a) {
    return a[5000];
}

const i8 = new Int8Array(8192);
const i16 = new Int16Array(8192);
i8[1000] = -1; i8[4094] = 127; i8[4095] = -128; i8[5000] = 42;
i16[1] = -32768; i16[2047] = 32767; i16[4095] = -1; i16[5000] = -42;

for (let n = 0; n < 1000; n++) {
    constInt8Far(i8);
    constInt16Far(i16);
    constInt8BeyondImmediate(i8);
    constInt16BeyondImmediate(i16);
}
ArkTools.arkSteedCompileSync(constInt8Far);
ArkTools.arkSteedCompileSync(constInt16Far);
ArkTools.arkSteedCompileSync(constInt8BeyondImmediate);
ArkTools.arkSteedCompileSync(constInt16BeyondImmediate);

function row() {
    print(constInt8Far(i8) + ":" + constInt16Far(i16) + ":" + constInt8BeyondImmediate(i8) + ":" +
          constInt16BeyondImmediate(i16));
}

row();
i8[4095] = 127; i16[2047] = -32768; i8[5000] = -128; i16[5000] = 32767;
row();
