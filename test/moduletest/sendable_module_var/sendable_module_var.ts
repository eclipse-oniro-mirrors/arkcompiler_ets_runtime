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

/*
 * @tc.name:sendable_module_var
 * @tc.desc:functional regression for sendable/shared/normal module-var access (P0 lock-free cache)
 * @tc.type: FUNC
 */

// @ts-nocheck

/*
 * Functional regression entry (an assert-style moduletest case: each scenario asserts its
 * value and first/repeat consistency in-test; registered in assert_test_list).
 * Consolidates the functional coverage of the former evaluatedshared_lockfree /
 * sendable_module_var_opt / sendable_module_var_perf /
 * sendable_module_var_hostperf / sendable_module_var_demo directories:
 *   - SEMANTICS: V1 first-access slow path / V2 repeat-access cache hit /
 *     V3 sendable access / V4 normal-function access (stub path) /
 *     V5 binding isolation (see cases.ts checkSemantics)
 *   - T1~T10: P0 target scenarios (value + expected literal + first/repeat consistency)
 *   - C1~C4: control group (paths unchanged)
 * Timing A/B stress lives in sendable_module_var_bench.ts (used by run_ab.sh,
 * not part of moduletest).
 */

import {
    sendableReadSharedConst, sendableReadSharedLet, sendableCallSharedFn,
    sendableSharedStrLen, sendableSharedClassStatic, sendableSharedInstanceCall,
    normalReadSharedConst, normalCallSharedFn, sendableClosureReadShared,
    sendableCallNormalFns, sendableLazySharedFn, normalCrossRead,
    sendableReadNormalConst, sendableCallNormalFn,
    sendableCallSameModule, pureArith, checkSemantics
} from './cases';
import { SBox } from './shared_target';

function check(name: string, fn: (x: number) => number, arg: number, expect: number): number {
    let first: number = fn(arg);
    let repeatConsistent: boolean = fn(arg) === first; // first access (slow path) vs repeated access (cache hit)
    assert_equal(name + " = " + first + " repeat=" + repeatConsistent, name + " = " + expect + " repeat=true");
    return first;
}

function main(): void {
    assert_equal("SEMANTICS " + (checkSemantics() ? "PASS" : "FAIL"), "SEMANTICS PASS");

    let all: number = 0;
    // T group: P0 optimization targets (INNER=100, sum of 0..99 = 4950)
    all += check("T1 shared_const        ", sendableReadSharedConst, 1, 429151);   // 100 * 4242 + 4950 + 1
    all += check("T2 shared_let          ", sendableReadSharedLet, 2, 12652);      // 100 * 77 + 4950 + 2
    all += check("T3 shared_fn           ", sendableCallSharedFn, 3, 424887);      // 100 * 4242 + 2 * 342 + 3
    all += check("T4 shared_strlen       ", sendableSharedStrLen, 4, 6954);        // 100 * 20 + 4950 + 4
    all += check("T5 shared_class_static ", sendableSharedClassStatic, 5, 14955);  // 100 * 100 + 4950 + 5
    let box: SBox = new SBox(9);
    let boxFirst: number = sendableSharedInstanceCall(box, 6);
    let boxRepeatConsistent: boolean = sendableSharedInstanceCall(box, 6) === boxFirst;
    assert_equal("T6 shared_instance_fn  = " + boxFirst + " repeat=" + boxRepeatConsistent,
                 "T6 shared_instance_fn  = 15856 repeat=true");   // 100 * 109 + 4950 + 6
    all += boxFirst;
    all += check("T7 normal_read_shared  ", normalReadSharedConst, 7, 429157);    // 100 * 4242 + 4950 + 7
    all += check("T8 normal_call_shared  ", normalCallSharedFn, 8, 424892);       // 100 * 4242 + 2 * 342 + 8
    all += check("T9 closure_read_shared ", sendableClosureReadShared, 9, 429159);  // 100 * 4242 + 4950 + 9
    // T10 carries in-module mutable state (counter) and asserted once only
    // (value increases on repeat calls, as expected)
    let t10: number = sendableCallNormalFns(10);
    // expected: 100 * 2424 + 5050 + 4950 + 10
    assert_equal("T10 normal_fns_state   = " + t10, "T10 normal_fns_state   = 252410");
    all += t10;
    // T11 lazy shared function / T12 cross-module shared read
    all += check("T11 lazy_shared_fn     ", sendableLazySharedFn, 20, 424904);     // 100 * 4242 + 2 * 342 + 20
    all += check("T12 cross_module_read  ", normalCrossRead, 21, 6687);            // 4242 + 2424 + 21
    // C group: control group
    all += check("C1 local_const         ", sendableReadNormalConst, 11, 247361);  // 100 * 2424 + 4950 + 11
    all += check("C2 local_fn            ", sendableCallNormalFn, 12, 1138);       // 100 * 1 + 3 * 342 + 12
    all += check("C3 same_module_fn      ", sendableCallSameModule, 13, 2023);     // 100 * 3 + 5 * 342 + 13
    all += check("C4 pure_arith          ", pureArith, 14, 6974);                  // 5 * 342 + 3 * 100 + 4950 + 14
    // Cross-form consistency + total checksum (deterministic)
    assert_equal("cross-form shared equal = " + (sendableReadSharedConst(1) === normalReadSharedConst(1)),
                 "cross-form shared equal = true");
    assert_equal("TOTAL checksum=" + (all % 1000003), "TOTAL checksum=129151");
    test_end();
}

main();
