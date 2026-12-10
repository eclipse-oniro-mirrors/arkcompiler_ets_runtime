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
//! HAS DoubleToInt32
//! HAS CallKnownJSFunction
//! HAS DeoptIfHClassMismatch
//! COMPILE_COUNT_GE Test 1
//! EXEC_COUNT_GE *Test 1
//! DEOPT_COUNT Lazy Deoptimize* 1

// A value produced through deferred code is spilled like any other. When the
// conversion below is out of range at run time, DoubleToInt32 takes a slow path that
// is emitted as deferred code and returns to the main path right after the vertex,
// where the definition-site store of the result is emitted. The lazy-deopt frame of
// the call refers to these values through their spill slots. Invalidate changes the
// prototype chain Test depends on, so Test is lazily deoptimized when the call
// returns.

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
    // n * 1e300 is outside the int64 range: the conversion takes the deferred slow path.
    let truncated = (n * 1e300) | 0;
    let huge = n * 1e300;
    let object = { tag: truncated };
    let r = Invalidate(o, flag);
    let after = o.x;
    print(`${"Values:"} ${before} ${truncated} ${huge} ${object.tag} ${r} ${after} ${truncated + object.tag + r + before + after}`);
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
