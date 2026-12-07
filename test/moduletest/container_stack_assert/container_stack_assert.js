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
 * @tc.name:container_stack_assert
 * @tc.desc:test ArkPrivate Stack API coverage
 * @tc.type: FUNC
 */

const Stack = ArkPrivate.Load(ArkPrivate.Stack);
let s = new Stack();
assert_true(s.isEmpty());
assert_equal(s.length, 0);
assert_true(s.peek() === undefined);
assert_true(s.pop() === undefined);

s.push(1);
s.push(3);
s.push(2);
assert_equal(s.length, 3);
assert_true(!s.isEmpty());
assert_equal(s[0], 1);
assert_equal(s[1], 3);
assert_equal(s[2], 2);
assert_equal(s.peek(), 2);
assert_equal(s.locate(3), 1);
assert_equal(s.locate(99), -1);
assert_equal(s.pop(), 2);
assert_equal(s.length, 2);
assert_equal(s.peek(), 3);
assert_equal(s.pop(), 3);
assert_equal(s.pop(), 1);
assert_true(s.isEmpty());
assert_equal(s.length, 0);
assert_true(s.pop() === undefined);

let fs = new Stack();
for (let i = 0; i < 5; i++) {
    fs.push(i);
}
let fsum = 0;
fs.forEach((x) => { fsum += x; });
assert_equal(fsum, 10);

let iter = fs[Symbol.iterator]();
assert_equal(iter.next().value, 0);
let ofCount = 0;
for (const x of fs) {
    ofCount++;
}
assert_equal(ofCount, 5);
test_end();
