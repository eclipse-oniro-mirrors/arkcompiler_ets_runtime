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

//! METHOD activeThrow
//! CODEGEN_COUNT *RTStub_ThrowWithoutLazyDeopt* 1
//! COMPILE_COUNT_GE *activeThrow* 1
//! DEOPT_COUNT *Deoptimize* 0

declare function print(value: number): void;

declare class ArkTools {
    static arkSteedCompileSync<T extends Function>(func: T): T;
}

const exception = {marker: 1};
let total = 0;

function activeThrow(): number {
    let localCount = 0;
    try {
        throw exception;
    } catch (e) {
        if (e === exception) {
            ++localCount;
            ++total;
        }
    }
    return localCount;
}

print(activeThrow());
ArkTools.arkSteedCompileSync(activeThrow);
print(activeThrow());
print(activeThrow());
print(total);
