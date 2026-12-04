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

/*
 * A callee containing a loop is only inlined when
 * --compiler-arksteed-inline-loop-callee is enabled. The inlined body becomes
 * blocks of the caller's graph, and its loop backedge goes through the same
 * JumpLoop construction as a top-level loop, so it must carry a LoopSafepointPoll
 * that codegen registers in the caller's safepoint table. The poll check is
 * emitted inside the EagerInline region; the cold block lives in the caller's
 * deferred section, hence exactly one "Safepoint poll" comment for outerPoll.
 */

//! COMPILE_COUNT_GE *outerPoll* 1
//! EXEC_COUNT_GE *outerPoll* 1
//! PARAMS --compiler-arksteed-enable-inline=true --compiler-arksteed-inline-loop-callee=true --compiler-jit-hotness-threshold=1000000

//! METHOD outerPoll
//! HAS LoopSafepointPoll
//! CODEGEN_COUNT EagerInline begin * 1
//! CODEGEN_COUNT Safepoint poll 2      # 1 for method entry + 1 for loop back-edge

// @ts-nocheck
declare function print(value: any): void;

function innerPoll(n) {
    let s = 0;
    for (let i = 0; i < n; i++) {
        s = (s + i) & 0xFFFF;
    }
    return s;
}

function outerPoll(n) {
    return innerPoll(n) + 1;
}

for (let i = 0; i < 64; i++) {
    outerPoll(i);
}
ArkTools.arkSteedCompileSync(outerPoll);
ArkTools.waitJitCompileFinish(outerPoll);
print(outerPoll(10) === innerPoll(10) + 1 ? "PASS" : "FAIL");
