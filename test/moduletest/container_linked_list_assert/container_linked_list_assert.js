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
 * @tc.name:container_linked_list_assert
 * @tc.desc:test ArkPrivate LinkedList API coverage
 * @tc.type: FUNC
 */

const LinkedList = ArkPrivate.Load(ArkPrivate.LinkedList);
let ll = new LinkedList();
assert_true(ll.length === 0);
assert_equal(ll.length, 0);

assert_true(ll.add(1));
ll.add(3);
ll.add(2);
assert_equal(ll.length, 3);
assert_true(ll.length !== 0);
assert_equal(ll[0], 1);
assert_equal(ll[1], 3);
assert_equal(ll[2], 2);
assert_equal(ll.get(1), 3);
assert_true(ll.has(2));
assert_true(!ll.has(99));
assert_equal(ll.getIndexOf(3), 1);
assert_equal(ll.getIndexOf(99), -1);
assert_equal(ll.getLastIndexOf(2), 2);
assert_equal(ll.getFirst(), 1);
assert_equal(ll.getLast(), 2);
assert_true(ll.get(999) === undefined);

ll.insert(1, 9);
assert_equal(ll.length, 4);
assert_equal(ll[1], 9);
ll.set(1, 8);
assert_equal(ll.get(1), 8);
ll[1] = 7;
assert_equal(ll[1], 7);

ll.removeByIndex(1);
assert_equal(ll.length, 3);
assert_equal(ll[0], 1);
assert_equal(ll[1], 3);
assert_equal(ll[2], 2);
assert_true(ll.remove(3));
assert_true(!ll.remove(99));
assert_equal(ll.length, 2);

ll.addFirst(0);
assert_equal(ll.getFirst(), 0);
assert_equal(ll.removeFirst(), 0);
ll.add(5);
assert_equal(ll.getLast(), 5);
assert_equal(ll.removeLast(), 5);

let rl = new LinkedList();
rl.add(2);
rl.add(1);
rl.add(2);
rl.add(3);
rl.add(2);
assert_true(rl.removeFirstFound(2));
assert_equal(rl.getIndexOf(2), 1);
assert_true(rl.removeLastFound(2));
assert_equal(rl.getLastIndexOf(2), 1);
let t1 = false;
try { rl.removeFirstFound(99); } catch (e) { t1 = true; }
assert_true(t1);
let t2 = false;
try { rl.removeLastFound(99); } catch (e) { t2 = true; }
assert_true(t2);

let cl = ll.clone();
assert_equal(cl.length, 2);
cl.add(9);
assert_equal(ll.length, 2);

let ctl = new LinkedList();
ctl.add(10);
ctl.add(20);
ctl.add(30);
assert_equal(ctl.convertToArray().join(","), "10,20,30");

let fl = new LinkedList();
fl.add(0);
fl.add(1);
fl.add(2);
fl.add(3);
fl.add(4);
let fsum = 0;
fl.forEach((x) => { fsum += x; });
assert_equal(fsum, 10);

ll.clear();
assert_equal(ll.length, 0);
assert_true(ll.length === 0);
test_end();
