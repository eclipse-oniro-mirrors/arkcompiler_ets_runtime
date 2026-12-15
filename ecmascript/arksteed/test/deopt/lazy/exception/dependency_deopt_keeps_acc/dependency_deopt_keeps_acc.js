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
//! ES2ABC_FLAGS --opt-level 0
//! COMPILE_COUNT *storeInTry 1
//! DEOPT_COUNT Lazy* 1

// A dependency lazy deopt at a call site that needs both the dependency (D)
// and the never-executed exception (E) lazy-deopt frame state.
//
// `storeInTry` first loads `d.p`, which records a stable-prototype dependency,
// and then performs `o.x = val + k` through a setter inside a `try` whose catch
// never ran at compile time. The setter invalidates Sub.prototype while the
// compiled store is executing, so the store call site takes a dependency
// lazy deopt.
//
// `stobjbyname` has no ACC_WRITE flag, and the deoptimizer only overwrites ACC
// with the raw accumulator when the resume bytecode has ACC_WRITE. Whether the
// resumed code still needs the incoming ACC depends on the bytecode shape:
//   * optimized (default): the value is spilled before the store and reloaded
//     with `lda <vreg>` afterwards, so a missing ACC in the payload is hidden;
//   * unoptimized (`--opt-level 0`, what a debug build ships): the store is
//     followed by `sta <vreg>`, which reads the assignment result straight
//     from ACC. Without ACC in the D+E payload the function returns undefined.

class Base {}
class Sub extends Base {}

Base.prototype.p = 10;
const dep = new Sub();

let armed = false;
const target = {
    _v: 0,
    set x(v) {
        this._v = v;
        if (armed) {
            armed = false;
            // Invalidate the prototype-chain dependency recorded by `d.p`.
            Sub.prototype.p = 20;
        }
    }
};

function storeInTry(o, d, val) {
    const k = d.p;
    try {
        // stobjbyname has no ACC_WRITE: the value stays in ACC for the return.
        return (o.x = val + k);
    } catch (e) {
        return -1;
    }
}

for (let i = 0; i < 60; i++) {
    storeInTry(target, dep, i);
}
ArkTools.arkSteedCompileSync(storeInTry);
print("compiled: " + ArkTools.arkSteedIsCompiled(storeInTry));

armed = true;
const ret = storeInTry(target, dep, 100);
print("ret = " + ret + ", expected = 110");

if (ret !== 110) {
    throw new Error("ACC lost after dependency lazy deopt: ret=" + ret);
}
