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
//! METHOD readIndexOf
//! HAS CheckedTaggedString
//! HAS LoadTaggedField
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readIndexOf* 1
//! METHOD readTrim
//! HAS CheckedTaggedString
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readTrim* 1
//! METHOD findText
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *findText* 1
//! DEOPT_COUNT *Deoptimize* 0

function readIndexOf(s) {
    return s.indexOf;
}

function readTrim(s) {
    return s.trim;
}

function findText(s) {
    return s.indexOf("bc");
}

for (let i = 0; i < 100; i++) {
    readIndexOf("warm");
    readTrim("warm");
    findText("abc");
}
ArkTools.arkSteedCompileSync(readIndexOf);
ArkTools.arkSteedCompileSync(readTrim);
ArkTools.arkSteedCompileSync(findText);
print(readIndexOf("hello") === String.prototype.indexOf);
print(readTrim("") === String.prototype.trim);
print(findText("aabc"));
print(findText("xyz"));
