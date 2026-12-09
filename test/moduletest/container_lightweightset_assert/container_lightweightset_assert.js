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
 * @tc.name:container_lightweightset_assert
 * @tc.desc:test ArkPrivate LightWeightSet API coverage
 * @tc.type: FUNC
 */

const LightWeightSet = ArkPrivate.Load(ArkPrivate.LightWeightSet);
let s = new LightWeightSet();
assert_true(s.isEmpty());
assert_equal(s.length, 0);

s.add(1);
s.add(2);
s.add(3);
assert_equal(s.length, 3);
assert_true(!s.isEmpty());
assert_true(s.has(1));
assert_true(s.has(3));
assert_true(!s.has(9));

let vit = s.values();
assert_equal(vit.next().value, 1);
assert_equal(vit.next().value, 2);
assert_equal(vit.next().value, 3);
assert_equal(vit.next().value, undefined);

let eit = s.entries();
let e1 = eit.next().value;
assert_equal(e1[0], e1[1]);
assert_true(eit.next().value !== undefined);
assert_true(eit.next().value !== undefined);
assert_equal(eit.next().value, undefined);

let ofArr = [];
for (const item of s) { ofArr.push(item); }
assert_equal(ofArr.join(","), "1,2,3");

let feArr = [];
s.forEach((value, key) => { feArr.push(value); });
assert_equal(feArr.join(","), "1,2,3");

assert_equal(s.getIndexOf(2), 1);
assert_true(s.getIndexOf(9) < 0);
assert_equal(s.getValueAt(0), 1);
assert_equal(s.getValueAt(2), 3);

let d = new LightWeightSet();
d.add(4);
d.add(5);
assert_true(d.addAll(s));
assert_equal(d.length, 5);
assert_true(d.hasAll(s));
assert_true(!d.equal(["a", "b"]));

assert_equal(d.remove(1), 1);
assert_equal(d.length, 4);
assert_true(!d.has(1));

assert_true(d.removeAt(d.getIndexOf(2)));
assert_equal(d.length, 3);
assert_true(!d.has(2));

let arr = d.toArray();
assert_equal(arr.length, 3);
assert_equal(d.toString(), "3,4,5");

d.increaseCapacityTo(20);
assert_equal(d.length, 3);

d.clear();
assert_equal(d.length, 0);
assert_true(d.isEmpty());
test_end();
