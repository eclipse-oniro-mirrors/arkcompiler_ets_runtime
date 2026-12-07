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
 * @tc.name:normal_func_sharedarray_store
 * @tc.desc: JSSharedArray element store IC in normal functions (US-3, store half)
 * @tc.type: FUNC
 */

// @ts-nocheck

class SBox {
    n: number = 0;
    constructor() { "use sendable"; }
}

let sarr = new SendableArray(1, 2, 3);
let sbox = new SBox();

// AC-3.2 (same-thread half): in-bounds store installs element IC.
// Site is stobjbyvalue slot 1 (calibrated, es2abc 2026-09-18), ICKind 3 = StoreIC.
function storeElem(arr, v) {
    for (let i = 0; i < 2000; ++i) { arr[0] = v; }
}
storeElem(sarr, 9);
assert_true(sarr[0] === 9);
assert_equal(ArkTools.getICState(storeElem, 1, 3), "mono");

// AC-3.4: out-of-bounds store throws via slow path (no auto-grow). The existing error
// is a ContainerError BusinessError (RANGE_ERROR class, name "BusinessError", message
// "The value of index is out of range."), not a RangeError instance — asserted as-is.
try {
    sarr[5] = 1;
    assert_unreachable();
} catch (e) {
    assert_true(e instanceof Error);
    assert_equal(e.name, "BusinessError");
    assert_true(e.message.indexOf("out of range") >= 0);
}

// AC-3.5: value contract on the IC hit path — warm with a legal value, then store
// a local object: the hit path deopts and the slow path throws the contract error
function storeValue(arr, v) {
    for (let i = 0; i < 2000; ++i) { arr[1] = v; }
}
storeValue(sarr, 1);
try {
    storeValue(sarr, {});
    assert_unreachable();
} catch (e) {
    assert_true(e instanceof TypeError);
}

// AC-3.2 (shared object value half): a sendable instance satisfies the value
// contract. Note the site already went Mega at the TypeError above, so this
// store takes the generic slow path (which accepts it: elements use the NONE
// field type and the instance is JSShared) — the answer is what is asserted.
storeValue(sarr, sbox);
assert_true(sarr[1] === sbox);

// AC-1.3 (conflict-complete form): warm the site into element MONO (also crosses the
// PTI creation threshold), then a not-found named miss at the same by-value site
// resolves the layout conflict to Mega while both access kinds stay correct
function accessByKey(o, k) {
    return o[k];
}
for (let i = 0; i < 100; ++i) { accessByKey(sarr, 0); }
assert_equal(accessByKey(sarr, 0), 9);
assert_equal(accessByKey(sarr, "nosuch"), undefined);
assert_equal(accessByKey(sarr, 0), 9);
// Site is ldobjbyvalue slot 0 (no-loop function shape, es2abc 2026-09-18), ICKind 2 = LoadIC
assert_equal(ArkTools.getICState(accessByKey, 0, 2), "mega");

// F1 regression (review-2): capacity-slack window. push grows the elements capacity
// with slack (highGrowth 2x) while length only covers written slots; a store into a
// grown-but-unused Hole slot (index >= length, index < capacity) must throw the
// out-of-range BusinessError via the locked slow path — the IC hit path must deopt
// on the Hole slot instead of silently writing a phantom element beyond length.
let grown = new SendableArray(1, 2, 3);
grown.push(4); // length 4; capacity grown with slack, slots [4, capacity) stay Hole
function storeWin(arr, idx, v) {
    for (let i = 0; i < 2000; ++i) { arr[idx] = v; }
}
storeWin(grown, 0, 42); // distill the site mono (same loop shape as storeElem → slot 1)
assert_equal(ArkTools.getICState(storeWin, 1, 3), "mono");
try {
    storeWin(grown, 5, 7); // 5 ∈ [length=4, capacity): Hole slot → must throw
    assert_unreachable();
} catch (e) {
    assert_true(e instanceof Error);
    assert_equal(e.name, "BusinessError");
    assert_true(e.message.indexOf("out of range") >= 0);
}
assert_equal(ArkTools.getICState(storeWin, 1, 3), "mega");
assert_true(grown.length === 4);
assert_true(grown[5] === undefined);
assert_true(grown[0] === 42);

test_end();
