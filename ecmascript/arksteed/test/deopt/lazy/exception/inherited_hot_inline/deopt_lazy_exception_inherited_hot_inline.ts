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

//! PARAMS --compiler-jit-hotness-threshold=60000 --compiler-enable-jit-lazy-deopt=true --compiler-arksteed-enable-inline=true --compiler-min-inline-call-frequency=0.5 --compiler-max-inline-bytecodes=128 --compiler-arksteed-max-cumulative-inline-bytecode-size=256 --compiler-arksteed-max-graph-nodes-before-inline=1000

//! METHOD inheritedHotCaller
//! BYTECODE_COUNT callarg1 * 1
//! HAS_NOT CallKnownJSFunction
//! HAS_NOT Call
//! COUNT Throw 1
//! CODEGEN_COUNT EagerInline begin inheritedHotInlinee 2
//! CODEGEN_COUNT EagerInline end inheritedHotInlinee 2
//! CODEGEN_COUNT *RTStub_ThrowWithoutLazyDeopt* 1
//! COMPILE_COUNT_GE *inheritedHotCaller* 1
//! EXEC_COUNT_GE *inheritedHotCaller* 1
//! DEOPT_COUNT *Deoptimize* 0

declare function print(value: number): void;
declare class ArkTools {
    static arkSteedCompileSync<T extends Function>(func: T): T;
}

const exception = {marker: 1};
let caught = 0;
let caughtException: any = undefined;

function inheritedHotInlinee(shouldThrow: boolean): number {
    if (shouldThrow) {
        throw exception;
    }
    return 7;
}

function inheritedHotCaller(shouldThrow: boolean): number {
    try {
        return inheritedHotInlinee(shouldThrow);
    } catch (e) {
        caughtException = e;
        ++caught;
        return 11;
    }
}

for (let i = 0; i < 60000; ++i) {
    inheritedHotCaller(false);
}
print(inheritedHotCaller(true));
inheritedHotCaller(true);
print(caught);
ArkTools.arkSteedCompileSync(inheritedHotCaller);
print(inheritedHotCaller(false));
print(inheritedHotCaller(true));
print(caught);
print(caughtException === exception ? 1 : 0);
