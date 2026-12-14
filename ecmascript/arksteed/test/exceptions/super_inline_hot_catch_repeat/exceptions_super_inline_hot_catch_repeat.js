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

// The first index=1 check accepts the initial super(). The second must throw a
// ReferenceError because this is already bound. A pre-executed catch keeps the
// handler compiled, and the object created by the first super() survives.
//! METHOD RepeatSuper
//! BYTECODE_COUNT throw.ifsupernotcorrectcall 0x1 2
//! HAS_NOT CallRuntime ThrowIfSuperNotCorrectCall
//! COUNT_GE BranchIfReferenceEqual 4
//! CODEGEN_COUNT *RTStub_ThrowIfSuperNotCorrectCallWithoutLazyDeopt* 4
//! COMPILE_COUNT_GE *RepeatSuper* 1
//! EXEC_COUNT *RepeatSuper* 1
//! DEOPT_COUNT *Deoptimize* 0

class Base {
    constructor(x) {
        this.x = x;
    }
}

var caught = 0;
var lastError = "";

class RepeatSuper extends Base {
    constructor(x) {
        try {
            super(x);
            super(x + 1);
        } catch (e) {
            lastError = e.name;
            caught++;
        }
    }
}

new RepeatSuper(1);
ArkTools.arkSteedCompileSync(RepeatSuper);
var d = new RepeatSuper(5);
print(`caught = ${caught}, error = ${lastError}, d.x = ${d.x}`);
