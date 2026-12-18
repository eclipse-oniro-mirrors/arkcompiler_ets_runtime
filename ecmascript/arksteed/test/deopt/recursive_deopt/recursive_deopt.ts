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

// A recursive ArkSteed function eagerly deoptimizes in its innermost frame
// while its caller frames are still live on the stack.
//
// Deoptimizier::IsRecursiveCall() only knows the OPTIMIZED/FASTJIT frame kinds,
// so a STEED_FUNCTION_FRAME is not recognized as the same function and the
// deopt clears the JSFunction's MachineCode while outer Steed frames are still
// executing it. The chain of the case is deterministic:
//   1. `dependent` is compiled with a PROTOTYPE_CHECK dependency on the
//      DepLeaf/DepMid/DepRoot prototype chain, so invalidating that chain
//      really enters DependentInfos::TriggerLazyDeoptimization() and
//      Deoptimizier::PrepareForLazyDeopt().
//   2. `rec` is compiled, then called with x = "12": the innermost rec(0)
//      frame fails the boolean-specialized `+x` guard and eagerly deoptimizes
//      while rec(1)..rec(3) Steed frames are still on the stack.
//   3. Still inside the same top-level call, rec(1) evaluates
//      `holder.p == 5` with an operand whose valueOf() adds a property to
//      DepLeaf.prototype, invalidating the dependency recorded in step 1 while
//      rec(1)..rec(3) are suspended inside compiled code.
//   4. The eager deopt must not drop the machine code of the frames that are
//      still running, and every lazily deoptimized frame resumes at its own
//      call site: the values below are the interpreter results.

class DepRoot {}
class DepMid extends DepRoot {}
class DepLeaf extends DepMid {}
DepRoot.prototype.x = 17;
const dep = new DepLeaf();

// Compiled with a prototype-chain dependency; deoptimized lazily (not eagerly)
// by the invalidation triggered below.
function dependent(o: any): any {
    return o.x;
}

// `probe` is the operand of the abstract-equality comparison performed by the
// still-live outer `rec` frame; its valueOf() invalidates the dependency above.
let armed = false;
const probe: any = {
    valueOf(): number {
        if (armed) {
            armed = false;
            DepLeaf.prototype.z = 1;
        }
        return 5;
    },
};
const holder: any = {
    p: "x"
};
let result = 0;

function rec(n: number, x: any): number {
    if (n === 0) {
        // Boolean-specialized: a non-boolean `x` leaves the generated code
        // through an eager deopt in the innermost recursive frame.
        return (+x) | 0;
    }
    const r = rec(n - 1, x);
    if (n === 1) {
        const s = holder.p;
        if (s == 5) {
            result = r + 1;
            return result;
        }
        return r;
    }
    return r + n;
}

for (let i = 0; i < 30; i++) {
    dependent(dep);
    rec(2, i % 2 === 0);
}
ArkTools.arkSteedCompileSync(dependent);
ArkTools.arkSteedCompileSync(rec);
print("dependent compiled: " + ArkTools.arkSteedIsCompiled(dependent));
print("rec compiled: " + ArkTools.arkSteedIsCompiled(rec));
print("compiled int call: " + rec(3, true));

// Both deopt flavors happen inside this single call: rec(0) eagerly
// deoptimizes on +x, then the outer rec frames are deoptimized lazily by the
// dependency invalidation performed by probe.valueOf().
holder.p = probe;
armed = true;
print("recursive deopt call: " + rec(3, "12"));
print("dependency invalidated: " + !ArkTools.arkSteedIsCompiled(dependent));
print("rec uncompiled after deopt: " + !ArkTools.arkSteedIsCompiled(rec));

// The function now runs in the interpreter; semantics must be unchanged.
print("interpreter call: " + rec(3, true));
print("result: " + result);
print("OK");
