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
 * @tc.name:container_list_assert
 * @tc.desc:test ArkPrivate List API coverage
 * @tc.type: FUNC
 */

const List = ArkPrivate.Load(ArkPrivate.List);
let l = new List();
assert_true(l.isEmpty());
assert_equal(l.length, 0);

assert_true(l.add(1));
l.add(3);
l.add(2);
assert_equal(l.length, 3);
assert_true(!l.isEmpty());
assert_equal(l[0], 1);
assert_equal(l[1], 3);
assert_equal(l[2], 2);
assert_equal(l.get(1), 3);
assert_true(l.has(2));
assert_true(!l.has(99));
assert_equal(l.getIndexOf(3), 1);
assert_equal(l.getIndexOf(99), -1);
assert_equal(l.getLastIndexOf(2), 2);
assert_equal(l.getFirst(), 1);
assert_equal(l.getLast(), 2);
assert_true(l.get(999) === undefined);

l.insert(9, 1);
assert_equal(l.length, 4);
assert_equal(l[1], 9);
l.set(1, 8);
assert_equal(l.get(1), 8);
l[1] = 7;
assert_equal(l[1], 7);

l.removeByIndex(1);
assert_equal(l.length, 3);
assert_equal(l[0], 1);
assert_equal(l[1], 3);
assert_equal(l[2], 2);
assert_true(l.remove(3));
assert_true(!l.remove(99));
assert_equal(l.length, 2);

let sub = l.getSubList(0, 1);
assert_equal(sub.length, 1);
assert_equal(sub[0], 1);

let a = new List();
a.add(1);
a.add(2);
let b = new List();
b.add(1);
b.add(2);
assert_true(a.equal(b));
b.add(3);
assert_true(!a.equal(b));

let sl = new List();
sl.add(3);
sl.add(1);
sl.add(2);
sl.sort((x, y) => x - y);
assert_equal(sl[0], 1);
assert_equal(sl[1], 2);
assert_equal(sl[2], 3);
sl.replaceAllElements((x) => x * 10);
assert_equal(sl.convertToArray().join(","), "10,20,30");

let fl = new List();
fl.add(0);
fl.add(1);
fl.add(2);
fl.add(3);
fl.add(4);
let fsum = 0;
fl.forEach((x) => { fsum += x; });
assert_equal(fsum, 10);

l.clear();
assert_equal(l.length, 0);
assert_true(l.isEmpty());
test_end();
