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
//! EXEC_COUNT_GE *boundaryInt8 2
//! EXEC_COUNT_GE *boundaryInt16 2
//! EXEC_COUNT_GE *signedVsUnsigned8 2
//! EXEC_COUNT_GE *signedVsUnsigned16 2
//! DEOPT_COUNT * 0
declare function print(arg: any): void;

// Sign extension of the extreme Int8/Int16 values, and the signed/unsigned
// contrast on identical bytes: a load that forgot the sign extension (an
// unsigned LDRB/LDRH instead of LDRSB/LDRSH) would report 128 instead of -128.

//! METHOD boundaryInt8
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 2
function boundaryInt8(a) {
    const lo = a[0];
    const hi = a[1];
    return lo + "," + hi + "," + (lo - 1) + "," + (hi + 1);
}

//! METHOD boundaryInt16
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 2
function boundaryInt16(a) {
    const lo = a[0];
    const hi = a[1];
    return lo + "," + hi + "," + (lo - 1) + "," + (hi + 1);
}

//! METHOD signedVsUnsigned8
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 2
function signedVsUnsigned8(s, u) {
    return s[0] + ":" + u[0];
}

//! METHOD signedVsUnsigned16
//! HAS TypedArrayIntLoadElement
//! COUNT TypedArrayIntLoadElement 2
function signedVsUnsigned16(s, u) {
    return s[0] + ":" + u[0];
}

const i8 = new Int8Array([-128, 127]);
const i16 = new Int16Array([-32768, 32767]);
const s8 = new Int8Array([-1]);
const u8 = new Uint8Array([255]);
const s16 = new Int16Array([-1]);
const u16 = new Uint16Array([65535]);

for (let n = 0; n < 1000; n++) {
    boundaryInt8(i8);
    boundaryInt16(i16);
    signedVsUnsigned8(s8, u8);
    signedVsUnsigned16(s16, u16);
}
ArkTools.arkSteedCompileSync(boundaryInt8);
ArkTools.arkSteedCompileSync(boundaryInt16);
ArkTools.arkSteedCompileSync(signedVsUnsigned8);
ArkTools.arkSteedCompileSync(signedVsUnsigned16);

function row() {
    print(boundaryInt8(i8));
    print(boundaryInt16(i16));
    print(signedVsUnsigned8(s8, u8));
    print(signedVsUnsigned16(s16, u16));
}

row();
i8[0] = 127; i8[1] = -128; i16[0] = 32767; i16[1] = -32768;
row();
