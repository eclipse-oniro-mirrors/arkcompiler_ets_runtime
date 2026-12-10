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
 * @tc.name:sendable_module_var_bench
 * @tc.desc:host A/B perf harness for sendable module-var access (P0 before/after)
 * @tc.type: FUNC
 */
 
// @ts-nocheck
 
/*
 * Timing stress entry (Not a moduletest case; output contains Date.now()
 * durations and interleaved-sampled across two host VM builds by run_ab.sh).
 * Cold-path FIRST and steady-state BENCH are measured separately;
 * T group = P0 targets, C group = control (expected unchanged).
 */
 
import {
    sendableReadSharedConst, sendableReadSharedLet, sendableCallSharedFn,
    sendableSharedStrLen, sendableSharedClassStatic, sendableSharedInstanceCall,
    normalReadSharedConst, normalCallSharedFn, sendableClosureReadShared,
    sendableLazySharedFn, normalCrossRead,
    sendableReadNormalConst, sendableCallNormalFn,
    sendableCallSameModule, pureArith, checkSemantics
} from './cases';
import { SBox } from './shared_target';
 
declare function print(str: any): string;
 
const OUTER: number = 50000;    // steady-state outer iterations: OUTER*INNER = 5e6 accesses/scenario
const WARMUP: number = 50;
 
function now(): number {
    try {
        return Date.now();
    } catch (err) {
        return 0;
    }
}
 
function bench(name: string, fn: (x: number) => number, arg: number): number {
    let checksum: number = 0;
    for (let w: number = 0; w < WARMUP; w++) {
        checksum += fn(arg);
    }
    let t0: number = now();
    for (let i: number = 0; i < OUTER; i++) {
        checksum += fn(arg);
    }
    let ms: number = now() - t0;
    print("BENCH " + name + " " + ms + " ms checksum=" + (checksum % 1000003));
    return checksum;
}
 
function firstCall(name: string, fn: (x: number) => number, arg: number): number {
    let t0: number = now();
    let r: number = fn(arg);
    let ms: number = now() - t0;
    print("FIRST " + name + " " + ms + " ms ret=" + r);
    return r;
}
 
function main(): void {
    print("== sendable_module_var_bench ==");
    print("SEMANTICS " + (checkSemantics() ? "PASS" : "FAIL"));
 
    // cold path: first access of each shape (first binding dispatch / cache backfill; baseline is the first locked slow path)
    firstCall("F_shared_const        ", sendableReadSharedConst, 1);
    firstCall("F_shared_fn           ", sendableCallSharedFn, 1);
    firstCall("F_normal_read_shared  ", normalReadSharedConst, 1);
 
    // steady-state hot path (the main optimization target)
    let all: number = 0;
    let box: SBox = new SBox(9);
    let instanceFn: (x: number) => number = (x: number): number => sendableSharedInstanceCall(box, x);
    all += bench("T1_shared_const       ", sendableReadSharedConst, 1);
    all += bench("T2_shared_let         ", sendableReadSharedLet, 2);
    all += bench("T3_shared_fn          ", sendableCallSharedFn, 3);
    all += bench("T4_shared_strlen      ", sendableSharedStrLen, 4);
    all += bench("T5_shared_class_static", sendableSharedClassStatic, 5);
    all += bench("T6_shared_instance_fn ", instanceFn, 6);
    all += bench("T7_normal_read_shared ", normalReadSharedConst, 7);
    all += bench("T8_normal_call_shared ", normalCallSharedFn, 8);
    all += bench("T9_closure_shared     ", sendableClosureReadShared, 9);
    all += bench("T11_lazy_shared_fn    ", sendableLazySharedFn, 14);
    all += bench("T12_cross_module_read ", normalCrossRead, 15);
    // control group
    all += bench("C1_local_const        ", sendableReadNormalConst, 10);
    all += bench("C2_local_fn           ", sendableCallNormalFn, 11);
    all += bench("C3_same_module_fn     ", sendableCallSameModule, 12);
    all += bench("C4_pure_arith         ", pureArith, 13);
    print("TOTAL checksum=" + (all % 1000003));
    print("== sendable_module_var_bench done ==");
}
 
main();