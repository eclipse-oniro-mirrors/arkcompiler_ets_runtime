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
 * @tc.name:container_deque_assert
 * @tc.desc:test ArkPrivate Deque API coverage
 * @tc.type: FUNC
 */

const Deque = ArkPrivate.Load(ArkPrivate.Deque);
let d = new Deque();
assert_true(d.length === 0);
assert_equal(d.length, 0);

d.insertEnd(1);
d.insertEnd(2);
d.insertEnd(3);
d.insertFront(0);
assert_equal(d.length, 4);
assert_true(d.length !== 0);
assert_equal(d[0], 0);
assert_equal(d[1], 1);
assert_equal(d[2], 2);
assert_equal(d[3], 3);
assert_equal(d.getFirst(), 0);
assert_equal(d.getLast(), 3);
assert_true(d.has(2));
assert_true(!d.has(99));

assert_equal(d.popFirst(), 0);
assert_equal(d.popLast(), 3);
assert_equal(d.length, 2);
assert_equal(d[0], 1);
assert_equal(d[1], 2);
assert_equal(d.getFirst(), 1);
assert_equal(d.getLast(), 2);

assert_equal(d.popFirst(), 1);
assert_equal(d.popLast(), 2);
assert_true(d.length === 0);
assert_equal(d.length, 0);

let fd = new Deque();
for (let i = 0; i < 5; i++) {
    fd.insertEnd(i);
}
let fsum = 0;
fd.forEach((x) => { fsum += x; });
assert_equal(fsum, 10);

let iter = fd[Symbol.iterator]();
assert_equal(iter.next().value, 0);
let ofCount = 0;
for (const x of fd) {
    ofCount++;
}
assert_equal(ofCount, 5);
test_end();
