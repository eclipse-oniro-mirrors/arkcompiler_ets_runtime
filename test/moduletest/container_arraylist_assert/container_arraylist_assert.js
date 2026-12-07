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
 * @tc.name:container_arraylist_assert
 * @tc.desc:test ArkPrivate ArrayList API coverage
 * @tc.type: FUNC
 */

const ArrayList = ArkPrivate.Load(ArkPrivate.ArrayList);
let a = new ArrayList();
assert_true(a.isEmpty());
assert_equal(a.length, 0);

a.add(1);
a.add(2);
a.add(3);
assert_equal(a.length, 3);
assert_true(!a.isEmpty());
assert_equal(a[0], 1);
assert_equal(a[1], 2);
assert_equal(a[2], 3);
assert_true(a.has(2));
assert_true(!a.has(99));
assert_equal(a.getIndexOf(2), 1);
assert_equal(a.getIndexOf(99), -1);
assert_equal(a.getLastIndexOf(2), 1);

a.insert(9, 1);
assert_equal(a.length, 4);
assert_equal(a[1], 9);
assert_equal(a[3], 3);

a[1] = 8;
assert_equal(a[1], 8);
assert_equal(a.getIndexOf(8), 1);

a.removeByIndex(1);
assert_equal(a.length, 3);
assert_equal(a[0], 1);
assert_equal(a[1], 2);
assert_equal(a[2], 3);

a.remove(2);
assert_equal(a.length, 2);
assert_equal(a[0], 1);
assert_equal(a[1], 3);
assert_true(!a.has(2));

let sum = 0;
a.forEach((v) => { sum += v; });
assert_equal(sum, 4);

assert_equal(a.convertToArray().join(","), "1,3");

let b = a.clone();
assert_equal(b.length, 2);
assert_equal(b[0], 1);
b.add(5);
assert_equal(a.length, 2);
assert_equal(b.length, 3);

let s = new ArrayList();
s.add(3);
s.add(1);
s.add(2);
s.sort((x, y) => x - y);
assert_equal(s[0], 1);
assert_equal(s[1], 2);
assert_equal(s[2], 3);

s.replaceAllElements((v) => v * 10);
assert_equal(s[0], 10);
assert_equal(s[1], 20);
assert_equal(s[2], 30);

let sub = s.subArrayList(0, 2);
assert_equal(sub.length, 2);
assert_equal(sub[0], 10);
assert_equal(sub[1], 20);

assert_true(a.getCapacity() >= a.length);
a.increaseCapacityTo(100);
assert_true(a.getCapacity() >= 100);
a.trimToCurrentLength();
assert_true(a.getCapacity() >= a.length);

a.clear();
assert_equal(a.length, 0);
assert_true(a.isEmpty());
test_end();
