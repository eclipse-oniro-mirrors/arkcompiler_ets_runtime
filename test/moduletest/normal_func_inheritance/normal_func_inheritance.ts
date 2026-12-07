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

/*
 * @tc.name:normal_func_inheritance
 * @tc.desc: sendable inheritance chains through every IC kind enabled by this feature:
 *           proto method load (holder = parent prototype), proto getter, not-found
 *           (NON_EXIST), own/inherited field store (S_FIELD + SSharedBit) and
 *           mixed parent/child receiver sites (mono -> poly).
 * @tc.type: FUNC
 */

// @ts-nocheck

// Two-level sendable inheritance chain.
class Parent {
    pf: number = 0;
    constructor() { "use sendable"; }
    pmethod(): number { return 42; }
    get pget(): number { return 7; }
    set pset(v: number) { this.pf = v; }
}

class Child extends Parent {
    cf: number = 0;
    constructor() { "use sendable"; super(); }
    cmethod(): number { return 43; }
}

// Three-level chain: the method lives two links up the prototype chain.
class GrandChild extends Child {
    gf: number = 0;
    constructor() { "use sendable"; super(); }
}

let parent = new Parent();
let child = new Child();
let grand = new GrandChild();

// AC-I1: proto method load through inheritance - the holder is Parent.prototype,
// the receiver is a Child instance. Distills a proto handler whose cell stays
// Undefined for shared receivers.
function loadInheritedMethod(o) {
    let r;
    for (let i = 0; i < 2000; ++i) { r = o.pmethod; }
    return r;
}
assert_true(loadInheritedMethod(child) !== undefined);
assert_equal(ArkTools.getICState(loadInheritedMethod, 1, 0), "mono");

// AC-I2: the same method is callable and this-binding works through the hit path.
assert_equal(child.pmethod(), 42);

// AC-I3: proto method two links up (GrandChild -> Child -> Parent).
assert_equal(grand.pmethod(), 42);

// AC-I4: proto getter through inheritance (accessor on Parent.prototype).
function loadInheritedGetter(o) {
    let r;
    for (let i = 0; i < 2000; ++i) { r = o.pget; }
    return r;
}
assert_equal(loadInheritedGetter(child), 7);
assert_equal(ArkTools.getICState(loadInheritedGetter, 1, 0), "mono");

// AC-I5: proto setter through inheritance writes the parent-declared instance field.
for (let i = 0; i < 2000; ++i) { child.pset = 5; }
assert_equal(child.pf, 5);

// AC-I6: not-found on a shared instance distills NON_EXIST (sealed chain, stable answer).
function loadMissingOnChild(o) {
    let r;
    for (let i = 0; i < 2000; ++i) { r = o.nosuch; }
    return r;
}
assert_equal(loadMissingOnChild(child), undefined);
assert_equal(ArkTools.getICState(loadMissingOnChild, 1, 0), "mono");

// AC-I7: own field store/load on the child (S_FIELD + SSharedBit hit chain).
function storeChildField(o, v) {
    for (let i = 0; i < 2000; ++i) { o.cf = v; }
    return o.cf;
}
assert_equal(storeChildField(child, 11), 11);

// AC-I8: parent-declared field through the child instance (layout inherited from
// Parent's hclass; the child's own hclass mono match covers it).
function storeInheritedField(o, v) {
    for (let i = 0; i < 2000; ++i) { o.pf = v; }
    return o.pf;
}
assert_equal(storeInheritedField(child, 33), 33);

// AC-I9: mixed receivers at one site - Child and Parent have different hclasses,
// the site goes mono -> poly; both answers stay correct.
function loadMixedProto(o) {
    let r;
    for (let i = 0; i < 2000; ++i) { r = o.pmethod; }
    return r;
}
assert_true(loadMixedProto(parent) !== undefined);
assert_true(loadMixedProto(child) !== undefined);
assert_equal(ArkTools.getICState(loadMixedProto, 1, 0), "poly");

// AC-I10: grandchild own field + inherited method in the same loop body - two sites
// live at once, both hit.
let sink = 0;
for (let i = 0; i < 2000; ++i) { grand.gf = i; sink = grand.pmethod(); }
assert_true(grand.gf === 1999);
assert_true(sink === 42);

test_end();
