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

//! PARAMS --compiler-jit-hotness-threshold=60000 --compiler-enable-jit-lazy-deopt=false
//! METHOD readMethod
//! HAS CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readMethod* 1
//! DEOPT_COUNT *Deoptimize* 0

function readMethod(s) {
    return s.substring;
}

const saved = Object.getOwnPropertyDescriptor(String.prototype, "substring");
for (let i = 0; i < 100; i++) {
    readMethod("warm");
}
ArkTools.arkSteedCompileSync(readMethod);
print(readMethod("abc") === saved.value);
try {
    Object.defineProperty(String.prototype, "substring", {
        configurable: true,
        get() { return 42; }
    });
    print(readMethod("abc"));
} finally {
    Object.defineProperty(String.prototype, "substring", saved);
}
