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

//! COMPILE_COUNT_GE merge_live_values_1 1
//! EXEC_COUNT_GE *merge_live_values_1 1
//! DEOPT_COUNT *Deoptimize* 0

//! METHOD merge_live_values_1
//! COUNT_GE Phi 5                  # For b, c, d, e, g respectively

// 'a' is computed before the branch and stays live across the join, where the
// values assigned in both arms are merged.
function merge_live_values_1(flag: boolean, n: number, base: number): number
{
    let a: number = n * 3 + 1;
    let b = 0;
    let c = 0;
    let d = 0;
    let e = 0;
    let g = 0;
    if (flag) {
        b = n + 4;
        c = n * 2 + 5;
        d = n * 3 + 6;
        e = n * 4 + 7;
        g = b + c + d + e;
    } else {
        b = n + 5;
        c = n * 2 + 6;
        d = n * 3 + 7;
        e = n * 4 + 8;
        g = b + c + d + e + 1;
    }
    return a + b + c + d + e + g + base;
}

ArkTools.arkSteedCompileSync(merge_live_values_1);

print(merge_live_values_1(false, 0, 7));
print(merge_live_values_1(true, 1, 7));
print(merge_live_values_1(false, 2, 7));
