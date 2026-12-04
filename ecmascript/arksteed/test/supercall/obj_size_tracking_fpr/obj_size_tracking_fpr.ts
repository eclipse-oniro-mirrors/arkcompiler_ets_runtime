/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

//! COMPILE_COUNT_GE *GA* 1
//! EXEC_COUNT_GE *GA* 1
//! DEOPT_COUNT *Deoptimize* 0
//! PARAMS --compiler-jit-hotness-threshold=1000000

//! METHOD GA
//! HAS ObjSizeTrackingStep
//! CODEGEN_COUNT ObjSizeTrackingStep counter decrement 1

// @ts-nocheck
declare function print(value: any): void;

class Base {
    constructor(a, b) {
        this.a = a;
        this.b = b;
    }
}

class GA extends Base {
    constructor(a, b) {
        const scale = a * 0.5 + b;
        super(a, b);
        this.scaled = scale * 2;
        this.total = a + b;
    }
}

// Five constructions keep the slack-tracking counter alive across compilation
// (it retires after seven) and give the double profile the feedback it needs.
for (let i = 0; i < 5; i++) {
    new GA(i + 0.5, i + 1.5);
}
ArkTools.arkSteedCompileSync(GA);
ArkTools.waitJitCompileFinish(GA);

let ok = true;
for (let i = 5; i < 40; i++) {
    const o = new GA(i + 0.5, i + 1.5);
    ok = ok && o.a === i + 0.5 && o.b === i + 1.5 &&
        o.scaled === (i + 0.5) * 0.5 * 2 + (i + 1.5) * 2 && o.total === i + 0.5 + i + 1.5;
}
print(ok ? "PASS" : "FAIL");
