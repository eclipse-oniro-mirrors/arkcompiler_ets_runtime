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

// Same deferred slow path and invalidation as lazy_deopt_19a, observing the restored
// values inside Test right after the lazy-deopt resume point.

function Test(index, o, flag, n)
{
    print(`${`Before call #${index}: isCompiled:`} ${ArkTools.arkSteedIsCompiled(Test)}`);
    let before = o.x;
    // n * 1e300 is outside the int64 range: the conversion takes the deferred slow path.
    let truncated = (n * 1e300) | 0;
    let huge = n * 1e300;
    let object = { tag: truncated };
    let r = Invalidate(o, flag);
    print(`${"After resume:"} ${before} ${truncated} ${huge} ${object.tag} ${r} ${o.x}`);
    print(`${`After call #${index}: isCompiled:`} ${ArkTools.arkSteedIsCompiled(Test)}`);
    print("----------------");
}

class Base {}
class Derived extends Base {}

Base.prototype.x = 7;

function Invalidate(o, flag)
{
    if (flag) {
        Derived.prototype.x = 13;
    }
    return 4;
}

let obj = new Derived();
Test(1, obj, false, 3);

ArkTools.arkSteedCompileSync(Invalidate);
ArkTools.arkSteedCompileSync(Test);
Test(2, obj, false, 3);
Test(3, obj, true, 3);
