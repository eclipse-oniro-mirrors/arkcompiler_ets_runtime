/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

//! PARAMS --ark-properties=0x8105c --enable-heap-verify=true
//! METHOD copyReferences
//! HAS StoreArraySpreadFast
//! HAS F64Mul
//! EXEC_COUNT_GE *copyReferences* 1
//! DEOPT_COUNT * 0

function copyReferences(src, factor) {
    const product = factor * 1.5;
    const dst = [...src];
    if (product + 0.25 !== 4) {
        return undefined;
    }
    return dst;
}

const obj = {};
const src = ["shared string", 7, obj];
for (let i = 0; i < 8; i++) {
    copyReferences(src, i + 0.5);
}
ArkTools.arkSteedCompileSync(copyReferences);
ArkTools.waitJitCompileFinish(copyReferences);
const dst = copyReferences(src, 2.5);
if (ArkTools.GC !== undefined) {
    ArkTools.GC.startGC("young", undefined, true);
} else {
    ArkTools.gc();
}
print(ArkTools.arkSteedIsCompiled(copyReferences));
print(dst !== src && dst.length === 3 && dst[0] === src[0] && dst[1] === 7 && dst[2] === obj);
