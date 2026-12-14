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

//! PARAMS --compiler-enable-jit-lazy-deopt=true --compiler-arksteed-enable-inline=false
//! METHOD coldCatch
//! COMPILE_COUNT_GE *coldCatch* 1
//! CODEGEN_COUNT *RTStub_ThrowWithoutLazyDeopt* 0
//! DEOPT_COUNT Eager deopt disables* 1

declare function print(value: number): void;

declare class ArkTools {
    static arkSteedCompileSync<T extends Function>(func: T): T;
}

const exception = {marker: 1};

function coldCatch(shouldThrow: boolean): number {
    let result = 0;
    try {
        if (shouldThrow) {
            throw exception;
        }
    } catch (e) {
        if (e === exception) {
            result = 1;
        }
    }
    return result;
}

print(coldCatch(false));
ArkTools.arkSteedCompileSync(coldCatch);
print(coldCatch(false));
print(coldCatch(true));
