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

// A read before a same-function let declaration carries a constant hole, so
// the WithName check is ALWAYS_THROWS rather than a dynamic branch. Fire it in
// the interpreter first to make the name available to the compiler, then check
// that the compiled entry directly executes the no-lazy-deopt throw stub.
//! METHOD readLocalEarly
//! BYTECODE_COUNT throw.undefinedifholewithname *localEarly* 1
//! HAS HeapConstant
//! HAS Throw
//! HAS_NOT BranchIfReferenceEqual
//! HAS_NOT Deopt
//! HAS_NOT CallCommonStub GetStringFromConstPool
//! CODEGEN_COUNT *RTStub_ThrowUndefinedIfHoleWithoutLazyDeopt* 1
//! COMPILE_COUNT_GE *readLocalEarly* 1
//! EXEC_COUNT *readLocalEarly* 1
//! DEOPT_COUNT *Deoptimize* 0

declare function print(arg: string): void;

declare class ArkTools {
    static arkSteedCompileSync<T extends Function>(func: T): T;
}

function readLocalEarly(): number {
    return localEarly;
    let localEarly = 11;
}

try {
    readLocalEarly();
} catch (e) {
    print(e.message);
}

ArkTools.arkSteedCompileSync(readLocalEarly);

try {
    readLocalEarly();
} catch (e) {
    print(e.message);
}
