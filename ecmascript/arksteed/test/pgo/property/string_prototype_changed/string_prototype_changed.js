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
//! METHOD readTrim
//! HAS CheckedTaggedString
//! HAS LoadTaggedField
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readTrim* 1
//! DEOPT_COUNT_GE Lazy Deoptimize* 1

function readTrim(s) {
    return s.trim;
}

const saved = Object.getOwnPropertyDescriptor(String.prototype, "trim");
for (let i = 0; i < 100; i++) {
    readTrim("warm");
}
ArkTools.arkSteedCompileSync(readTrim);
print(readTrim("abc") === saved.value);
try {
    // Replacing a method can leave its field at the same offset.
    const replacement = function () { return 71; };
    String.prototype.trim = replacement;
    print(readTrim("abc") === replacement);
    Object.defineProperty(String.prototype, "trim", {
        configurable: true,
        get() { return 19; }
    });
    print(readTrim("abc"));
    print(ArkTools.arkSteedIsCompiled(readTrim));
    delete String.prototype.trim;
    print(readTrim("abc") === undefined);
} finally {
    Object.defineProperty(String.prototype, "trim", saved);
}
