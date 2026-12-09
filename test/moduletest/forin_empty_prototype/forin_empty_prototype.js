/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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
 * @tc.name:forin_empty_prototype
 * @tc.desc:test forin_empty_prototype
 * @tc.type: FUNC
 * @tc.require: issueI84DMO
 */

// no elements
let fast = {"a":1}
fast.b = "a"
let keys1 = [];
for (let i in fast) {
    keys1.push(i);
}
assert_equal(keys1.join(","), "a,b");

// use enum cache
let keys2 = [];
for (let i in fast) {
    keys2.push(i);
}
assert_equal(keys2.join(","), "a,b");

fast.c = 1
// invalidate enum cache
let keys3 = [];
for (let i in fast) {
    keys3.push(i);
}
assert_equal(keys3.join(","), "a,b,c");

// has elements
let slow = {"s":222}
slow[2] = "aa"
slow[4] = 1
let keys4 = [];
for (let i in slow) {
    keys4.push(i);
}
assert_equal(keys4.join(","), "2,4,s");
test_end();
