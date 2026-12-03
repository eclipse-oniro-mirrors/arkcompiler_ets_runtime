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
 * Exactly three "Safepoint poll" comments are expected, because:
 *
 * 1. nestedLoop contains exactly two bytecode loops, hence exactly two loop
 *    backedges: the inner j-loop (its latch jumps back to the inner header) and
 *    the outer i-loop (its latch jumps back to the outer header). The method has
 *    no other loop, so there is no other backedge to poll.
 * 2. Every backedge emitted as a JumpLoop gets exactly one
 *    LoopSafepointPollVertex: FinishLoopBackedge inserts the poll once per
 *    backedge on both construction arms (the plain arm and the
 *    optimistic/conservative peeled-loop arm). The only arm that inserts nothing
 *    is the peeled-iteration arm, which ends in a plain jump and represents the
 *    extra peeled copy of the body, not a repeated backedge - so a peeled loop
 *    still contributes exactly one poll, from its real backedge.
 * 3. Each poll vertex is lowered exactly once into a DeferredSafepointPoll block,
 *    and that block records the "Safepoint poll" comment exactly once when the
 *    deferred section is emitted. The comment is a codegen artifact: it does not
 *    repeat per loop iteration, per executed call or per runtime suspension.
 *
 * Two backedges plus the MethodSafepointPollVertex at function entry -> three
 * poll vertices -> three deferred blocks -> exactly 3 comments. The outer loop
 * is not innermost and can never be peeled, so the test always exercises the
 * plain JumpLoop arm; the inner loop may or may not be peeled, and peeling can
 * only remove a peeled-iteration arm, never add a poll.
 */

//! COMPILE_COUNT_GE *nestedLoop* 1
//! EXEC_COUNT_GE *nestedLoop* 1
//! PARAMS --compiler-jit-hotness-threshold=1000000

//! METHOD nestedLoop
//! HAS LoopSafepointPoll
//! CODEGEN_COUNT Safepoint poll 3      # 1 for method entry + 2 for loop back-edges

// @ts-nocheck
declare function print(value: any): void;

function nestedLoop(n) {
    let s = 0;
    for (let i = 0; i < n; i++) {
        for (let j = 0; j < n; j++) {
            s = (s + j) & 0xFFFF;
        }
    }
    return s;
}

for (let k = 0; k < 32; k++) {
    nestedLoop(4);
}
ArkTools.arkSteedCompileSync(nestedLoop);
ArkTools.waitJitCompileFinish(nestedLoop);
print(nestedLoop(4) === nestedLoop(4) ? "PASS" : "FAIL");
