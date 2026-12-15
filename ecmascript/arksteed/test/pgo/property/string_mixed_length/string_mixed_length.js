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

//! PARAMS --compiler-jit-hotness-threshold=60000 --compiler-arksteed-enable-inline=false
//! METHOD readMixedLength
//! HAS BranchIfHClassIn
//! HAS I32BitwiseBinary
//! HAS DeoptIfPrototypeChanged
//! HAS_NOT CheckedTaggedString
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readMixedLength* 5
//! DEOPT_COUNT *Deoptimize* 0

function readMixedLength(receiver) {
    return receiver.length;
}

const text = "abc";
const array = [1, 2, 3];
const object = {length: 9};
const typed = new Uint16Array(7);

// Warm the same IC slot with all four shapes, starting with a string.
for (let i = 0; i < 100; i++) {
    readMixedLength(text);
    readMixedLength(array);
    readMixedLength(object);
    readMixedLength(typed);
}
ArkTools.arkSteedCompileSync(readMixedLength);

print(readMixedLength(text));
print(readMixedLength(array));
print(readMixedLength(object));
print(readMixedLength(typed));
object.length = 12;
print(readMixedLength(object));
