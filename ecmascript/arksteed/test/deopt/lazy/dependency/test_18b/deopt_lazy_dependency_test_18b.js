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

// Same collections and invalidation as lazy_deopt_18a, observing the restored
// tagged values inside Test right after the lazy-deopt resume point.

function Test(index, o, flag, n)
{
    print(`${`Before call #${index}: isCompiled:`} ${ArkTools.arkSteedIsCompiled(Test)}`);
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
    let c = Collect();
    let r = Invalidate(o, flag);
    print(`${"After resume:"} ${before} ${c} ${r} ${o.x} ${object === kept[0]} ${object.tag} ${array === kept[1]} ${array[0]} ${array[1]} ${text === kept[2]} ${text} ${box === kept[3]} ${box.value} ${boxed}`);
    print(`${`After call #${index}: isCompiled:`} ${ArkTools.arkSteedIsCompiled(Test)}`);
    print("----------------");
}

class Base {}
class Derived extends Base {}

Base.prototype.x = 7;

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

let obj = new Derived();
let kept = [];
Test(1, obj, false, 3);

ArkTools.arkSteedCompileSync(Collect);
ArkTools.arkSteedCompileSync(Invalidate);
ArkTools.arkSteedCompileSync(Test);
Test(2, obj, false, 3);
Test(3, obj, true, 3);
