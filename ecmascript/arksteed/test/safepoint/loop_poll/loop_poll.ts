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

//! COMPILE_COUNT_GE *loopSafepointPoll* 1
//! EXEC_COUNT_GE *loopSafepointPoll* 1
//! DEOPT_COUNT *Deoptimize* 0
//! PARAMS --compiler-jit-hotness-threshold=60000

//! METHOD loopSafepointPoll
//! HAS JumpLoop
//! CODEGEN_COUNT Safepoint poll 2      # 1 for method entry + 1 for loop back-edge

// @ts-nocheck
declare function print(value: any): void;

function loopSafepointPoll(seed: number): number {
    let acc = seed;
    for (let i = 0; i < 4096; i++) {
        acc = (acc + i) & 0xFFFF;
    }
    return acc;
}

for (let warmup = 0; warmup < 20; warmup++) {
    loopSafepointPoll(warmup);
}
ArkTools.arkSteedCompileSync(loopSafepointPoll);
ArkTools.waitJitCompileFinish(loopSafepointPoll);
print(ArkTools.arkSteedIsCompiled(loopSafepointPoll));
print(loopSafepointPoll(1));
print(loopSafepointPoll(2));
print(loopSafepointPoll(1) === loopSafepointPoll(1));
