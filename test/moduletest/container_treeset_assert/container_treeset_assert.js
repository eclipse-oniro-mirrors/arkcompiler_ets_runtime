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
 * @tc.name:container_treeset_assert
 * @tc.desc:test ArkPrivate TreeSet API coverage
 * @tc.type: FUNC
 */

const TreeSet = ArkPrivate.Load(ArkPrivate.TreeSet);
let s = new TreeSet();
assert_true(s.isEmpty());
assert_equal(s.length, 0);

s.add("b");
s.add("a");
s.add("c");
assert_equal(s.length, 3);
assert_true(!s.isEmpty());
assert_true(s.has("a"));
assert_true(s.has("c"));
assert_true(!s.has("zz"));

assert_equal(s.getFirstValue(), "a");
assert_equal(s.getLastValue(), "c");
assert_equal(s.getLowerValue("b"), "a");
assert_equal(s.getLowerValue("a"), undefined);
assert_equal(s.getHigherValue("b"), "c");
assert_equal(s.getHigherValue("c"), undefined);

let vit = s.values();
assert_equal(vit.next().value, "a");
assert_equal(vit.next().value, "b");
assert_equal(vit.next().value, "c");
assert_equal(vit.next().value, undefined);

let eit = s.entries();
let e1 = eit.next().value;
assert_equal(e1[0], e1[1]);
assert_true(eit.next().value !== undefined);
assert_true(eit.next().value !== undefined);
assert_equal(eit.next().value, undefined);

let ofArr = [];
for (const item of s) { ofArr.push(item); }
assert_equal(ofArr.join(","), "a,b,c");

let feArr = [];
s.forEach((value, key) => { feArr.push(value); });
assert_equal(feArr.join(","), "a,b,c");

assert_equal(s.popFirst(), "a");
assert_equal(s.length, 2);
assert_true(!s.has("a"));

assert_equal(s.popLast(), "c");
assert_equal(s.length, 1);
assert_true(!s.has("c"));

assert_true(s.remove("b"));
assert_equal(s.length, 0);
assert_true(!s.remove("nope"));

s.clear();
assert_equal(s.length, 0);
assert_true(s.isEmpty());

let desc = new TreeSet((x, y) => x > y);
desc.add("a");
desc.add("b");
desc.add("c");
assert_equal(desc.getFirstValue(), "c");
assert_equal(desc.getLastValue(), "a");
test_end();
