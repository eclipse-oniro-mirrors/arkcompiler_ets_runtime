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

//! METHOD loopControlFlow
//! HAS JumpLoop

// Labeled break/continue, do-while and switch-continue are reducible loop
// shapes. The preprocessor's forward-reachability gate must accept them, so
// the method stays compilable and no bail-out is reported.
function loopControlFlow(n: number): number {
    let s: number = 0;
    outer:
    for (let i = 0; i < n; i++) {
        for (let j = 0; j < n; j++) {
            if (j === 3) { continue outer; }
            if (j === 5) { break outer; }
            s += i * j;
        }
    }
    let k: number = 0;
    do {
        s += k;
        k++;
    } while (k < n);
    for (let i = 0; i < n; i++) {
        switch (i % 4) {
            case 0: s += 1; continue;
            case 1: s += 2; break;
            default: s += i;
        }
        s += 3;
    }
    return s;
}

ArkTools.arkSteedCompileSync(loopControlFlow);
print(ArkTools.arkSteedIsCompiled(loopControlFlow));
print(loopControlFlow(3));
print(loopControlFlow(6));
print(loopControlFlow(10));
