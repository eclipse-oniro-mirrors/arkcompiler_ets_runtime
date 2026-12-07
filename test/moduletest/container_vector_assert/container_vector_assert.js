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
 * @tc.name:container_vector_assert
 * @tc.desc:test ArkPrivate Vector API coverage
 * @tc.type: FUNC
 */

const Vector = ArkPrivate.Load(ArkPrivate.Vector);
let v = new Vector();
assert_true(v.isEmpty());
assert_equal(v.length, 0);

assert_true(v.add(1));
v.add(3);
v.add(2);
assert_equal(v.length, 3);
assert_true(!v.isEmpty());
assert_equal(v[0], 1);
assert_equal(v[1], 3);
assert_equal(v[2], 2);
assert_equal(v.get(1), 3);
assert_true(v.has(2));
assert_true(!v.has(99));
assert_equal(v.getIndexOf(3), 1);
assert_equal(v.getIndexOf(99), -1);
assert_equal(v.getLastIndexOf(2), 2);
assert_equal(v.getIndexFrom(3, 1), 1);
assert_equal(v.getLastIndexFrom(2, 2), 2);
assert_equal(v.getFirstElement(), 1);
assert_equal(v.getLastElement(), 2);

v.insert(9, 1);
assert_equal(v.length, 4);
assert_equal(v[1], 9);
assert_equal(v[3], 2);
v.set(1, 8);
assert_equal(v.get(1), 8);
v[1] = 7;
assert_equal(v[1], 7);

v.removeByIndex(1);
assert_equal(v.length, 3);
assert_equal(v[0], 1);
assert_equal(v[1], 3);
assert_equal(v[2], 2);
assert_true(v.remove(3));
assert_true(!v.remove(99));
assert_equal(v.length, 2);

let sub = v.subVector(0, 1);
assert_equal(sub.length, 1);
assert_equal(sub[0], 1);
v.removeByRange(0, 1);
assert_equal(v.length, 1);
assert_equal(v[0], 2);

let sum = 0;
v.forEach((val) => { sum += val; });
assert_equal(sum, 2);
assert_equal(v.convertToArray().join(","), "2");

let c = v.clone();
assert_equal(c.length, 1);
c.add(5);
assert_equal(v.length, 1);
assert_equal(c.length, 2);

v.clear();
assert_true(v.isEmpty());
assert_equal(v.length, 0);

let s = new Vector();
s.add(3);
s.add(1);
s.add(2);
s.sort((a, b) => a - b);
assert_equal(s[0], 1);
assert_equal(s[1], 2);
assert_equal(s[2], 3);
assert_equal(s.toString(), "1,2,3");

s.replaceAllElements((val) => val * 10);
assert_equal(s[0], 10);
assert_equal(s[1], 20);
assert_equal(s[2], 30);

assert_true(s.getCapacity() >= s.length);
s.increaseCapacityTo(50);
assert_true(s.getCapacity() >= 50);
s.trimToCurrentLength();
assert_true(s.getCapacity() >= s.length);

let dst = new Array(3);
s.copyToArray(dst);
assert_equal(dst[0], 10);
test_end();
