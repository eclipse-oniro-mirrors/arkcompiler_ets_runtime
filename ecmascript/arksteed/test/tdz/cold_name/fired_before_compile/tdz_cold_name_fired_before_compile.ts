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

// The interpreter fires this dynamic TDZ read once before compilation to
// materialize the name. JIT compilation must keep the hole branch as a real
// Throw instead of an unfired-throw Deopt. Both the compiled throwing call and
// the compiled call after initialization then run without deoptimization.
//! METHOD readEarly
//! BYTECODE_COUNT throw.undefinedifholewithname *early* 1
//! HAS HeapConstant
//! HAS BranchIfReferenceEqual
//! HAS Throw
//! HAS_NOT CallCommonStub GetStringFromConstPool
//! HAS_NOT Deopt
//! CODEGEN_COUNT *RTStub_ThrowUndefinedIfHoleWithoutLazyDeopt* 1
//! COMPILE_COUNT_GE *readEarly* 1
//! EXEC_COUNT *readEarly* 2
//! DEOPT_COUNT *Deoptimize* 0

declare function print(arg: string): void;

declare class ArkTools {
    static arkSteedCompileSync<T extends Function>(func: T): T;
}

function readEarly(): number {
    return early;
}

try {
    print("unexpected " + readEarly());
} catch (e) {
    print(e.name);
}

ArkTools.arkSteedCompileSync(readEarly);

try {
    print("unexpected " + readEarly());
} catch (e) {
    print(e.message);
}

let early = 9;
print(readEarly());
