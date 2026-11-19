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

// check_array embeds Array.prototype and guards its identity. Rebinding an unrelated
// constructor must not affect this site.
//! METHOD      check_array
//! HAS         LoadFunctionPrototype
//! HAS         HasInPrototypeChain
//! HAS_NOT     DeoptIfHClassMismatch
//! HAS         CallCommonStub InstanceofJit
//! EXEC_COUNT  *check_array 3

// Reassigning PrototypeRebindTarget.prototype is detected by the runtime prototype
// identity guard. The interpreter evaluates the new prototype and resamples feedback.
//! METHOD      check_rebind_runtime
//! HAS         LoadFunctionPrototype
//! HAS         HasInPrototypeChain
//! HAS         CallCommonStub InstanceofJit
//! DEOPT_COUNT_GE *Deoptimize* 1

// A site first compiled after the rebind still uses the constant-target form.
//! METHOD      check_rebind_after
//! HAS         LoadFunctionPrototype
//! HAS         HasInPrototypeChain
//! HAS         CallCommonStub InstanceofJit
//! EXEC_COUNT  *check_rebind_after 1

// check_poly guards the sampled target and its actual prototype. A later target
// identity mismatch still eagerly deopts.
//! METHOD      check_poly
//! HAS         LoadFunctionPrototype
//! HAS         HasInPrototypeChain
//! HAS         CallCommonStub InstanceofJit
//! HAS_NOT     DeoptIfHClassMismatch
//! EXEC_COUNT  *check_poly 2

// Once a different target is observed before compilation, the slot is Hole and
// later compilation uses the generic path instead of a constant-target guard.
//! METHOD      check_poly_generic
//! HAS_NOT     HasInPrototypeChain
//! COUNT_LE    CallCommonStub InstanceofJit 1
//! HAS_NOT     DeoptIfHClassMismatch
//! EXEC_COUNT  *check_poly_generic 1

class OtherConstructor {
    x: number;
    constructor(x: number) { this.x = x; }
}

class CustomHasInstanceTarget {}
Object.defineProperty(CustomHasInstanceTarget, Symbol.hasInstance, {
    value: function (v: Object): boolean { return true; }
});

// Plain function (class constructors have a non-writable "prototype").
function PrototypeRebindTarget(this: any, x: number) {
    this.x = x;
}

function check_array(v: Object): number {
    return v instanceof Array ? 1 : 0;
}

function check_rebind_runtime(o: Object): number {
    return o instanceof PrototypeRebindTarget ? o.x : 0;
}

function check_rebind_after(o: Object): number {
    return o instanceof PrototypeRebindTarget ? o.x : 0;
}

function check_poly(o: Object, t: Object): number {
    return o instanceof t ? 1 : 0;
}

function check_poly_generic(o: Object, t: Object): number {
    return o instanceof t ? 1 : 0;
}

// A legal target is compiled first. An invalid target causes an identity mismatch,
// eagerly deopts to the interpreter, and still throws instead of reusing the constant target.
//! METHOD      check_invalid_target
//! HAS         HasInPrototypeChain
//! HAS         CallCommonStub InstanceofJit
//! EXEC_COUNT  *check_invalid_target 2

function check_invalid_target(o: Object, badTarget: any): number {
    let target: any = PrototypeRebindTarget;
    if (badTarget !== null) {
        target = badTarget;
    }
    try {
        return o instanceof target ? 1 : 0;
    } catch (e) {
        return 2;
    }
}

// Invalid targets are sampled before the semantic type check, so they poison
// the feedback slot before this site is compiled.
//! METHOD      check_invalid_then_compile
//! HAS_NOT     HasInPrototypeChain

function check_invalid_then_compile(o: Object, badTarget: any): number {
    let target: any = PrototypeRebindTarget;
    if (badTarget !== null) {
        target = badTarget;
    }
    try {
        return o instanceof target ? 1 : 0;
    } catch (e) {
        return 2;
    }
}

// Target mismatch eagerly deopts to the interpreter, whose common-stub execution
// resamples feedback. After the later rebind, the second compilation is generic;
// its two executions still count as JIT entries.
//! METHOD      check_commonstub_reprofile
//! COUNT       HasInPrototypeChain 1
//! COUNT       CallCommonStub InstanceofJit 2
//! COMPILE_COUNT check_commonstub_reprofile 2
//! EXEC_COUNT  *check_commonstub_reprofile 4

function CommonStubReprofileA(this: any) {}
function CommonStubReprofileB(this: any) {}

function check_commonstub_reprofile(o: Object, target: any): number {
    return o instanceof target ? 1 : 0;
}

let arr = [1, 2, 3];
for (let i = 0; i < 50; i++) {
    check_array(arr);
    check_rebind_runtime(new PrototypeRebindTarget(i));
    check_poly(new PrototypeRebindTarget(i), PrototypeRebindTarget);
    check_poly_generic(new PrototypeRebindTarget(i), PrototypeRebindTarget);
}
// A different constructor marks the slot Hole before compilation.
for (let i = 0; i < 50; i++) {
    check_poly_generic(new OtherConstructor(i), OtherConstructor);
}

ArkTools.arkSteedCompileSync(check_array);
ArkTools.arkSteedCompileSync(check_rebind_runtime);
ArkTools.arkSteedCompileSync(check_poly);
ArkTools.arkSteedCompileSync(check_poly_generic);
const boundOtherConstructor = OtherConstructor.bind(null);

// Rebinding deoptimizes dependents without poisoning unrelated or future sites.
print("arrayHit=" + check_array(arr));
print("arrayMiss=" + check_array({}));
print("rebindBefore=" + check_rebind_runtime(new PrototypeRebindTarget(7)));

// Execute all constant-target and mismatch paths before the prototype rebind.
const polyResult = check_poly(new PrototypeRebindTarget(1), PrototypeRebindTarget);
const polyOtherResult = check_poly(new OtherConstructor(2), OtherConstructor);
const polyCustomResult = check_poly(new CustomHasInstanceTarget(), CustomHasInstanceTarget);
const polyBoundResult = check_poly(new OtherConstructor(4), boundOtherConstructor);

PrototypeRebindTarget.prototype = { x: 1 };

print("rebindAfter=" + check_rebind_runtime(new PrototypeRebindTarget(9)));
print("rebindOld=" + check_rebind_runtime(new OtherConstructor(3)));
print("poly=" + polyResult);
print("polyOther=" + polyOtherResult);
print("polyCustom=" + polyCustomResult);
print("polyBound=" + polyBoundResult);
print("polyGeneric=" + check_poly_generic(new OtherConstructor(5), OtherConstructor));
print("arrayAfter=" + check_array(arr));

for (let i = 0; i < 50; i++) {
    check_rebind_after(new PrototypeRebindTarget(i));
}
ArkTools.arkSteedCompileSync(check_rebind_after);
print("rebindAfterCompile=" + check_rebind_after(new PrototypeRebindTarget(10)));

for (let i = 0; i < 50; i++) {
    check_invalid_target(new PrototypeRebindTarget(i), null);
    check_invalid_then_compile(new PrototypeRebindTarget(i), null);
}

ArkTools.arkSteedCompileSync(check_invalid_target);
print("invalidBefore=" + check_invalid_target(new PrototypeRebindTarget(11), null));
print("invalidUndefined=" + check_invalid_target(new PrototypeRebindTarget(12), undefined));
print("invalidPrimitive=" + check_invalid_target(new PrototypeRebindTarget(13), 1));
print("invalidAfter=" + check_invalid_target(new PrototypeRebindTarget(14), null));

print("poisonUndefined=" + check_invalid_then_compile(new PrototypeRebindTarget(15), undefined));
print("poisonPrimitive=" + check_invalid_then_compile(new PrototypeRebindTarget(16), 1));
for (let i = 0; i < 50; i++) {
    check_invalid_then_compile(new PrototypeRebindTarget(i), null);
}
ArkTools.arkSteedCompileSync(check_invalid_then_compile);
print("poisonAfterCompile=" + check_invalid_then_compile(new PrototypeRebindTarget(17), null));

const commonstubOldInstance = new CommonStubReprofileA();
for (let i = 0; i < 50; i++) {
    check_commonstub_reprofile(commonstubOldInstance, CommonStubReprofileA);
}
ArkTools.arkSteedCompileSync(check_commonstub_reprofile);
print("commonstubInitial=" + check_commonstub_reprofile(commonstubOldInstance, CommonStubReprofileA));
print("commonstubMismatch=" + check_commonstub_reprofile(commonstubOldInstance, CommonStubReprofileB));

CommonStubReprofileA.prototype = {};
print("commonstubAfterRebind=" + check_commonstub_reprofile(commonstubOldInstance, CommonStubReprofileA));
ArkTools.arkSteedCompileSync(check_commonstub_reprofile);
print("commonstubOldAfterCompile=" + check_commonstub_reprofile(commonstubOldInstance, CommonStubReprofileA));
print("commonstubNewAfterCompile=" + check_commonstub_reprofile(new CommonStubReprofileA(), CommonStubReprofileA));
