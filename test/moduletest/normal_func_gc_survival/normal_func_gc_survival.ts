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
 * @tc.name:normal_func_gc_survival
 * @tc.desc: sendable IC handlers/hclasses survive multiple full GCs (AC-4.1)
 * @tc.type: FUNC
 */

// @ts-nocheck

class SPoint {
    x: number = 1;
    constructor() { "use sendable"; }
}

let sp = new SPoint();
let sarr = new SendableArray(1, 2, 3);

// Scenario 1: not-found IC reaches steady state, then survives full GCs
function loadNotFound(obj) {
    let r;
    for (let i = 0; i < 2000; ++i) { r = obj.nosuch; }
    return r;
}
assert_equal(loadNotFound(sp), undefined);
assert_equal(ArkTools.getICState(loadNotFound, 1, 0), "mono");
ArkTools.forceFullGC();
ArkTools.forceFullGC();
ArkTools.forceFullGC();
ArkTools.forceFullGC();
ArkTools.forceFullGC();
assert_equal(loadNotFound(sp), undefined);
assert_equal(ArkTools.getICState(loadNotFound, 1, 0), "mono");

// Scenario 2: prototype IC (getter on proto) survives full GCs
class SG {
    x: number = 7;
    constructor() { "use sendable"; }
    get gx(): number { return this.x; }
}
let sg = new SG();
function loadGetter(obj) {
    let r;
    for (let i = 0; i < 2000; ++i) { r = obj.gx; }
    return r;
}
assert_equal(loadGetter(sg), 7);
assert_equal(ArkTools.getICState(loadGetter, 1, 0), "mono");
for (let i = 0; i < 5; ++i) { ArkTools.forceFullGC(); }
assert_equal(loadGetter(sg), 7);
assert_equal(ArkTools.getICState(loadGetter, 1, 0), "mono");

// Scenario 3: JSSharedArray element load/store IC survives full GCs
function loadElem(arr) {
    let r;
    for (let i = 0; i < 2000; ++i) { r = arr[0]; }
    return r;
}
function storeElem(arr, v) {
    for (let i = 0; i < 2000; ++i) { arr[0] = v; }
}
storeElem(sarr, 9);
assert_equal(loadElem(sarr), 9);
assert_equal(ArkTools.getICState(loadElem, 1, 2), "mono");
assert_equal(ArkTools.getICState(storeElem, 1, 3), "mono");
for (let i = 0; i < 5; ++i) { ArkTools.forceFullGC(); }
storeElem(sarr, 11);
assert_equal(loadElem(sarr), 11);
assert_equal(ArkTools.getICState(loadElem, 1, 2), "mono");
assert_equal(ArkTools.getICState(storeElem, 1, 3), "mono");

// Cross-check semantics after GC: not-found still undefined, store contract still on
try {
    sarr[1] = {};
    assert_unreachable();
} catch (e) {
    assert_true(e instanceof TypeError);
}
assert_true(sarr[5] === undefined);

test_end();
