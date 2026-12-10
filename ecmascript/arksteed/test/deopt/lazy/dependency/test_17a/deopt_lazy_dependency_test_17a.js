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
//! HAS I32AddWithOverflow
//! HAS CallKnownJSFunction
//! HAS DeoptIfHClassMismatch
//! COMPILE_COUNT_GE Test 1
//! EXEC_COUNT_GE *Test 1
//! DEOPT_COUNT Lazy Deoptimize* 1

// Values carried through a loop are merged by phis at the loop header and stay live
// across the call after the loop: two untagged ones and one tagged one. The
// lazy-deopt frame of the call refers to them through spill slots, which are written
// once at their definition (after the phi merge). Invalidate changes the prototype
// chain Test depends on, so Test is lazily deoptimized when the call returns.

class Base {}
class Derived extends Base {}

Base.prototype.x = 7;

function Node(value, next)
{
    this.value = value;
    this.next = next;
}

let tail = new Node(105, undefined);
let list = new Node(100, new Node(101, new Node(102, new Node(103, new Node(104, tail)))));
let obj = new Derived();

function Invalidate(o, flag)
{
    if (flag) {
        Derived.prototype.x = 9;
    }
    return 1;
}

function Test(o, flag)
{
    let before = o.x;
    let s = 0;
    let t = 0;
    let item = list;
    for (let i = 0; i < 5; i++) {
        s = s + i;
        t = t + i * 3;
        item = item.next;
    }
    let r = Invalidate(o, flag);
    let after = o.x;
    print(`${"Values:"} ${before} ${s} ${t} ${r} ${item.value} ${item === tail} ${after} ${s + t + r + item.value + before + after}`);
}

print(`${"Before 1st call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
Test(obj, false);
print(`${"After 1st call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
print("----------------");

ArkTools.arkSteedCompileSync(Invalidate);
ArkTools.arkSteedCompileSync(Test);
print(`${"Before 2nd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
Test(obj, false);
print(`${"After 2nd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
print("----------------");

print(`${"Before 3rd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
Test(obj, true);
print(`${"After 3rd call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
print("----------------");
