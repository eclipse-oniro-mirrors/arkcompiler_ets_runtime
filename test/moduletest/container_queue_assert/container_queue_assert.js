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
 * @tc.name:container_queue_assert
 * @tc.desc:test ArkPrivate Queue API coverage
 * @tc.type: FUNC
 */

const Queue = ArkPrivate.Load(ArkPrivate.Queue);
let q = new Queue();
assert_equal(q.length, 0);
assert_true(q.getFirst() === undefined);
assert_true(q.pop() === undefined);

assert_true(q.add(1));
q.add(2);
q.add(3);
assert_equal(q.length, 3);
assert_equal(q[0], 1);
assert_equal(q[1], 2);
assert_equal(q[2], 3);
assert_equal(q.getFirst(), 1);
assert_equal(q.pop(), 1);
assert_equal(q.length, 2);
assert_equal(q.getFirst(), 2);
assert_equal(q[0], 2);
assert_equal(q[1], 3);
assert_equal(q.pop(), 2);
assert_equal(q.pop(), 3);
assert_equal(q.length, 0);
assert_true(q.pop() === undefined);

let fq = new Queue();
for (let i = 0; i < 5; i++) {
    fq.add(i);
}
let fsum = 0;
fq.forEach((x) => { fsum += x; });
assert_equal(fsum, 10);

let iter = fq[Symbol.iterator]();
assert_equal(iter.next().value, 0);
let ofCount = 0;
for (const x of fq) {
    ofCount++;
}
assert_equal(ofCount, 5);
test_end();
