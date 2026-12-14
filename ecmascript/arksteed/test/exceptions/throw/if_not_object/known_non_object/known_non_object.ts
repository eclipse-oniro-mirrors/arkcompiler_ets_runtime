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

//! PARAMS --compiler-arksteed-enable-inline=true
//! METHOD knownNonObject
//! BYTECODE_COUNT throw.ifnotobject 2
//! HAS Throw
//! HAS_NOT BranchIfTaggedHeapObject
//! HAS_NOT BranchIfInt64Compare
//! CODEGEN_COUNT *RTStub_ThrowIfNotObjectWithoutLazyDeopt* 1
//! COMPILE_COUNT_GE *knownNonObject* 1
//! EXEC_COUNT *knownNonObject* 1
//! DEOPT_COUNT *Deoptimize* 0

declare function print(arg: string): void;

declare class ArkTools {
    static arkSteedCompileSync<T extends Function>(func: T): T;
}

class KnownNumberIterator {
    next(): number {
        return 7;
    }
}

class KnownNumberIterable {
    [Symbol.iterator](): KnownNumberIterator {
        return new KnownNumberIterator();
    }
}

function knownNonObject(): string {
    try {
        for (const value of new KnownNumberIterable()) {
            return "unexpected";
        }
    } catch (e) {
        return e.name;
    }
    return "no iteration";
}

// Warm the iterator call and the catch before compilation. Inlining next()
// makes its number result a known non-JS_RECEIVER, so no dynamic check remains.
print(knownNonObject());
ArkTools.arkSteedCompileSync(knownNonObject);
print(knownNonObject());
