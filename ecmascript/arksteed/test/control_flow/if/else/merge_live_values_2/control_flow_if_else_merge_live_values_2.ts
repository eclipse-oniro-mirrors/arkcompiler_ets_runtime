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

//! COMPILE_COUNT_GE merge_live_values_2 1
//! EXEC_COUNT_GE *merge_live_values_2 1
//! DEOPT_COUNT *Deoptimize* 0

//! METHOD merge_live_values_2
//! COUNT_GE Phi 5              # For r, x0, x3, x5, x7 respectively

// Ten values computed before the branch stay live across the join. The many
// temporaries of the first arm exert register pressure, so the values are evicted
// to their spill slots inside the arm and the join is reconciled through reloads
// from those slots.
function merge_live_values_2(flag: boolean, n: number, base: number): number
{
    let x0: number = n + 1;
    let x1: number = n + 2;
    let x2: number = n + 3;
    let x3: number = n + 4;
    let x4: number = n + 5;
    let x5: number = n + 6;
    let x6: number = n + 7;
    let x7: number = n + 8;
    let x8: number = n + 9;
    let x9: number = n + 10;
    let r = 0;
    if (flag) {
        let a0: number = x0 * 2 + n;
        let a1: number = x1 * 3 + n;
        let a2: number = x2 * 4 + n;
        let a3: number = x3 * 5 + n;
        let a4: number = x4 * 6 + n;
        let a5: number = x5 * 7 + n;
        let a6: number = x6 * 8 + n;
        let a7: number = x7 * 9 + n;
        let a8: number = x8 * 10 + n;
        let a9: number = x9 * 11 + n;
        r = a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9;
        x0 = x0 + r;
        x3 = x3 - r;
        x7 = x7 + a0;
    } else {
        r = x0 + x1 + x9;
        x5 = x5 + r;
    }
    return x0 + x1 + x2 + x3 + x4 + x5 + x6 + x7 + x8 + x9 + r + base;
}

ArkTools.arkSteedCompileSync(merge_live_values_2);

print(merge_live_values_2(false, 0, 7));
print(merge_live_values_2(true, 1, 7));
print(merge_live_values_2(false, 2, 7));
print(merge_live_values_2(true, 2, 7));
