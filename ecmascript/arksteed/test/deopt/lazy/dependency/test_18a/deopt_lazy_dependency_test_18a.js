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

//! PARAMS --compiler-jit-hotness-threshold=60000 --gc-long-paused-time=0
//! METHOD Test
//! HAS CallKnownJSFunction
//! HAS DeoptIfHClassMismatch
//! COMPILE_COUNT_GE Test 1
//! EXEC_COUNT_GE *Test 1
//! DEOPT_COUNT Lazy Deoptimize* 1
//! GC_COUNT_GE *Trigger by JS* 4

// Every tagged value that is live at a lazy-deopt point is held in a spill slot: the
// deoptimizer restores it from there, and GC keeps it up to date there. The objects
// below are allocated right before the calls. Collect and Invalidate both request a
// full collection, which relocates them while the frame of Test is on the stack, and
// Invalidate also changes the prototype chain Test depends on, so Test is lazily
// deoptimized when the call returns.

class Base {}
class Derived extends Base {}

Base.prototype.x = 7;

let obj = new Derived();
let kept = [];

function Collect()
{
    ArkTools.forceFullGC();
    return 0;
}

function Invalidate(o, flag)
{
    if (flag) {
        ArkTools.forceFullGC();
        Derived.prototype.x = 13;
    }
    return 4;
}

function Test(o, flag, n)
{
    let before = o.x;
    let object = { tag: n };
    let array = [n, n + 1];
    let text = `tagged-${n}`;
    let box = { value: n + 0.5 };
    let boxed = box.value;
    kept[0] = object;
    kept[1] = array;
    kept[2] = text;
    kept[3] = box;
    // A collection while this frame is on the stack, before the deopt point.
    let c = Collect();
    let r = Invalidate(o, flag);
    let after = o.x;
    print(`${"Values:"} ${before} ${c} ${r} ${after} ${object === kept[0]} ${object.tag} ${array === kept[1]} ${array[0]} ${array[1]} ${array.length} ${text === kept[2]} ${text} ${text.length} ${box === kept[3]} ${box.value} ${boxed}`);
}

print(`${"Before 1st call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
Test(obj, false, 3);
print(`${"After 1st call: isCompiled:"} ${ArkTools.arkSteedIsCompiled(Test)}`);
print("----------------");

ArkTools.arkSteedCompileSync(Collect);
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
