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

//! METHOD consume
//! BYTECODE_COUNT throw.ifnotobject 2
//! COUNT BranchIfTaggedHeapObject 1
//! COUNT BranchIfInt64Compare 2
//! COUNT Throw 3
//! CODEGEN_COUNT *RTStub_ThrowIfNotObjectWithoutLazyDeopt* 3
//! COMPILE_COUNT_GE *consume* 1
//! EXEC_COUNT *consume* 4
//! DEOPT_COUNT *Deoptimize* 0

declare function print(arg: string): void;

declare class ArkTools {
    static arkSteedCompileSync<T extends Function>(func: T): T;
}

let nextResult: any = 7;
function nextA(): any {
    return nextResult;
}
function nextB(): any {
    return nextResult;
}
let selectedNext: any = nextA;
const iterable = {
    [Symbol.iterator](): any {
        return {next: selectedNext};
    }
};

function consume(): string {
    try {
        for (const value of iterable) {
            return "iterated";
        }
        return "done";
    } catch (e) {
        return e.name;
    }
}

// Two targets keep the warmed next() call polymorphic, while the thrown values
// and the catch still exercise the same path used after compilation.
print("warmA: " + consume());
selectedNext = nextB;
print("warmB: " + consume());
nextResult = {done: true, value: 0};
print("warmObject: " + consume());
ArkTools.arkSteedCompileSync(consume);

nextResult = 7;
print("number: " + consume());
nextResult = "not an iterator result";
print("string: " + consume());
nextResult = 7n;
print("bigint: " + consume());
nextResult = {done: true, value: 0};
print("object: " + consume());
