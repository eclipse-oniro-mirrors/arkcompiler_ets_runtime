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

//! METHOD exceptionFlow
//! HAS JumpLoop

// break/continue/return out of try-finally and loops confined to catch blocks
// keep every block inside the loop reachable from its header. Such methods must
// remain compilable, with results identical to the interpreter.
function exceptionFlow(n: number): number {
    let s: number = 0;
    for (let i = 0; i < n; i++) {
        try {
            try {
                if (i % 5 === 0) { throw new Error("x"); }
                s += i;
            } finally {
                s += 1;
                if (i % 11 === 0) { continue; }
            }
        } catch (e) {
            s += 100;
        } finally {
            if (i === n - 1) { s += 1000; }
        }
        if (i % 13 === 0) { break; }
    }
    try {
        for (let j = 0; j < n; j++) {
            if (j === 2) { throw new Error("y"); }
            s += j;
        }
    } catch (e) {
        let k: number = 0;
        while (k < n) {
            s += 2;
            k++;
        }
    } finally {
        s += 7;
    }
    return s;
}

ArkTools.arkSteedCompileSync(exceptionFlow);
print(ArkTools.arkSteedIsCompiled(exceptionFlow));
print(exceptionFlow(4));
print(exceptionFlow(9));
print(exceptionFlow(20));
