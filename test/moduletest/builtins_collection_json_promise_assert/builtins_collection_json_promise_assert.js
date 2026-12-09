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
 * @tc.name:builtins_collection_json_promise_assert
 * @tc.desc:test coverage gaps for Map/Set/WeakMap/WeakSet/JSON/Promise builtins
 * @tc.type: FUNC
 */

let m = new Map([["a", 1], ["b", 2]]);
assert_equal(m.size, 2);
assert_equal(m.get("a"), 1);
assert_true(m.has("b"));
assert_equal(Object.prototype.toString.call(m), "[object Map]");
assert_true(Map.prototype[Symbol.iterator] === Map.prototype.entries);
let mPairs = [];
m.forEach((v, k) => { mPairs.push(k + ":" + v); });
assert_equal(mPairs.join(","), "a:1,b:2");
m.delete("a");
assert_equal(m.size, 1);
assert_true(!m.has("a"));
m.clear();
assert_equal(m.size, 0);

let s = new Set([1, 2, 3, 2]);
assert_equal(s.size, 3);
assert_true(s.has(1));
assert_true(!s.has(9));
assert_equal(Object.prototype.toString.call(s), "[object Set]");
assert_true(Set.prototype.keys === Set.prototype.values);
assert_true(Set.prototype[Symbol.iterator] === Set.prototype.values);
let sValues = [];
s.forEach((v) => { sValues.push(v); });
assert_equal(sValues.join(","), "1,2,3");
s.delete(2);
assert_equal(s.size, 2);
assert_true(!s.has(2));
s.clear();
assert_equal(s.size, 0);

let kObj = {};
let wm = new WeakMap();
assert_equal(Object.prototype.toString.call(wm), "[object WeakMap]");
assert_true(wm.set(kObj, 99) === wm);
assert_equal(wm.get(kObj), 99);
assert_true(wm.has(kObj));
assert_true(wm.delete(kObj));
assert_true(!wm.has(kObj));
assert_equal(wm.get(kObj), undefined);
assert_true(!wm.delete(kObj));
let wm2 = new WeakMap([[kObj, 5]]);
assert_equal(wm2.get(kObj), 5);

let vObj = {};
let ws = new WeakSet();
assert_equal(Object.prototype.toString.call(ws), "[object WeakSet]");
assert_true(ws.add(vObj) === ws);
assert_true(ws.has(vObj));
assert_true(ws.delete(vObj));
assert_true(!ws.has(vObj));
assert_true(!ws.delete(vObj));
let ws2 = new WeakSet([vObj]);
assert_true(ws2.has(vObj));

let rt = JSON.parse(JSON.stringify({ x: 1, list: [2, 3] }));
assert_equal(rt.x, 1);
assert_equal(rt.list.join(","), "2,3");
assert_equal(JSON.stringify(42), "42");
assert_equal(JSON.parse('"ok"'), "ok");

assert_equal(Object.prototype.toString.call(Promise.resolve(1)), "[object Promise]");
assert_true(Promise.resolve(1) instanceof Promise);
let inner = Promise.resolve(7);
assert_true(Promise.resolve(inner) === inner);
let executorRan = false;
let ctor = new Promise((resolve) => { executorRan = true; resolve(0); });
assert_true(executorRan);
assert_true(ctor instanceof Promise);
assert_true(Promise.resolve(1).then((v) => v) instanceof Promise);
assert_true(Promise.resolve(1).catch((e) => e) instanceof Promise);
assert_true(Promise.resolve(1).finally(() => {}) instanceof Promise);
assert_true(Promise.all([Promise.resolve(1)]) instanceof Promise);
assert_true(Promise.allSettled([Promise.resolve(1)]) instanceof Promise);
assert_true(Promise.race([Promise.resolve(1)]) instanceof Promise);
assert_true(Promise.any([Promise.resolve(1)]) instanceof Promise);
assert_true(Promise.reject(2).catch((e) => e) instanceof Promise);

test_end();
