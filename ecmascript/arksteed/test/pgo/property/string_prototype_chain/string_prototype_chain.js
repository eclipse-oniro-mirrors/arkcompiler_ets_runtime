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

//! PARAMS --compiler-jit-hotness-threshold=60000
//! METHOD readInherited
//! HAS CheckedTaggedString
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readInherited* 1
//! METHOD readCustom
//! HAS CheckedTaggedString
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readCustom* 1
//! DEOPT_COUNT Deoptimize* 0

function readInherited(s) {
    return s.hasOwnProperty;
}

function readCustom(s) {
    return s.customMethod;
}

const original = Object.getPrototypeOf(String.prototype);
const holder = {customMethod() {}};
const middle = Object.create(holder);
try {
    Object.setPrototypeOf(String.prototype, middle);
    for (let i = 0; i < 100; i++) {
        readInherited("warm");
        readCustom("warm");
    }
    ArkTools.arkSteedCompileSync(readInherited);
    ArkTools.arkSteedCompileSync(readCustom);
    print(readInherited("abc") === Object.prototype.hasOwnProperty);
    print(readCustom("abc") === holder.customMethod);
    // Restoring the original prototype can invalidate both compiled loads.
    print(ArkTools.arkSteedIsCompiled(readInherited));
    print(ArkTools.arkSteedIsCompiled(readCustom));
} finally {
    Object.setPrototypeOf(String.prototype, original);
}
