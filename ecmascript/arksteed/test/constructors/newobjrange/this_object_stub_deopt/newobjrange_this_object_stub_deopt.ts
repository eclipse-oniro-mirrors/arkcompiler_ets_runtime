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

// The ArkSteed graph builder splits a `newobjrange` bytecode into two calls:
//   * the `this` allocation half -> CommonStubCallWithLazyDeopt of
//     CommonStubID::NewThisObjectChecked (dynamic construct site) or of
//     CommonStubID::FastNewThisObject (known construct plan without an initial
//     HClass); and
//   * the constructor-body half -> CallNewObjRangeBase/Derived, the only half
//     that carries DeoptContinuationKind::BASE_CTOR/DERIVED_CTOR.
// Only the constructor-body half knows how to resume the interpreter, so a
// lazy deopt reported on the allocation half must not make the interpreter
// skip the body: `new TargetCtor(x)` has to run the body exactly once on the
// freshly allocated `this`, with the body-written field and the assigned
// prototype present in the result.

declare function print(arg: any): string;
declare const ArkTools: any;

let dynamicBodyRuns = 0;
let knownBodyRuns = 0;

function DummyA(): void {
    this.a = 1;
}

function DummyB(): void {
    this.b = 2;
}

function TargetCtor(x: number): void {
    dynamicBodyRuns++;
    this.initialized = x;
}

// probeStore is the receiver of the compiled named store; probeProto later becomes TargetCtor.prototype.
let probeStore: any = {k: 1};
let probeProto: any = {k: 2};

function hotNewDynamic(C: any, obj: any, v: number): any {
    obj.k = v;
    return new C(v);
}

// Warm up with two different base constructors: the `newobjrange` feedback
// becomes polymorphic, so the dynamic (NewThisObjectChecked) strategy is built
// and FastNewThisObject takes RTSTUB(NewThisObject), because TargetCtor's
// PROTO_OR_DYNCLASS field holds the probeProto object, not a JSHClass.
for (let i = 0; i < 60; i++) {
    hotNewDynamic(i % 2 === 0 ? DummyA : DummyB, probeStore, i);
}
ArkTools.arkSteedCompileSync(hotNewDynamic);
print("dynamic compiled: " + ArkTools.arkSteedIsCompiled(hotNewDynamic));

// Make probeProto the prototype after the caller was compiled.
TargetCtor.prototype = probeProto;

const dynamicResult = hotNewDynamic(TargetCtor, probeStore, 999);
print("dynamic bodyRuns: " + dynamicBodyRuns);
print("dynamic initialized: " + dynamicResult.initialized);
print("dynamic proto ok: " + (Object.getPrototypeOf(dynamicResult) === probeProto));

function Ctor2(x: number): void {
    knownBodyRuns++;
    this.p = x;
}

function hotNewKnown(v: number): any {
    return new Ctor2(v);
}

// One construction leaves Ctor2's initial HClass with object-size tracking in
// progress, so the known construct plan keeps GetHClass() == nullptr and
// BuildNewObjBaseCall emits the dependency-safe FastNewThisObject common stub
// instead of a direct allocation.
const knownWarm = hotNewKnown(1);
ArkTools.arkSteedCompileSync(hotNewKnown);
print("known compiled: " + ArkTools.arkSteedIsCompiled(hotNewKnown));

const knownResult = hotNewKnown(7);
print("known bodyRuns: " + knownBodyRuns);
print("known p: " + knownResult.p);
print("known proto ok: " + (Object.getPrototypeOf(knownResult) === Ctor2.prototype));
print("known warm p: " + knownWarm.p);
