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

//! METHOD throwInPeeledCopy
//! HAS Throw
//! COUNT JumpLoop 1
// Only the first loop has a live backedge. The second loop exits on a
// read of the block-scoped binding before its declaration.
function throwInPeeledCopy(n) {
    let k = 0;
    while (k < n) {
        k = k + 1;
    }
    let s = 0;
    while (s < n) {
        s = s + y;
        let y = 1;
    }
    return s + k;
}

function checkException() {
    try {
        throwInPeeledCopy(1);
        print("missing exception");
    } catch (error) {
        print(error.name);
    }
}

checkException();
ArkTools.arkSteedCompileSync(throwInPeeledCopy);
print(throwInPeeledCopy(0));
checkException();
