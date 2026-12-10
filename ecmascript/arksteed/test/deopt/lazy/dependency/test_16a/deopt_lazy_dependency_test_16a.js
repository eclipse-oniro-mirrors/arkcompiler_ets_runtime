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

//! PARAMS --compiler-jit-hotness-threshold=60000
//! METHOD Test
//! HAS I32MulWithOverflow
//! HAS I32AddWithOverflow
//! HAS CallKnownJSFunction
//! HAS DeoptIfHClassMismatch
//! COMPILE_COUNT_GE Test 1
//! EXEC_COUNT_GE *Test 1
//! DEOPT_COUNT Lazy Deoptimize* 1

// Number values computed before a call stay live across it. The lazy-deopt frame
// of the call refers to them through spill slots, which are written once at their
// definition. Invalidate changes the prototype chain Test depends on, so Test is
// lazily deoptimized when the call returns and the values are restored from those
// slots.

class Base {}
class Derived extends Base {}

Base.prototype.x = 7;

let obj = new Derived();

function Invalidate(o, flag)
{
    if (flag) {
        Derived.prototype.x = 13;
    }
    return 4;
}

function Test(o, flag, n)
{
    let before = o.x;
    let s = n * 7 + 1;
    let t = n * 9 + 2;
    let u = n * 11 + 3;
    let f = n * 1.5 + 0.25;
    let r = Invalidate(o, flag);
    let after = o.x;
    print(`${"Values:"} ${before} ${s} ${t} ${u} ${f} ${r} ${after} ${s + t + u + f + r + before + after}`);
}

print(`${"Before 1st call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
Test(obj, false, 3);
print(`${"After 1st call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
print("----------------");

ArkTools.arkSteedCompileSync(Invalidate);
ArkTools.arkSteedCompileSync(Test);
print(`${"Before 2nd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
Test(obj, false, 3);
print(`${"After 2nd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
print("----------------");

print(`${"Before 3rd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
Test(obj, true, 3);
print(`${"After 3rd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
print("----------------");
