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
 * @tc.name:forin_delete_property
 * @tc.desc:test forin_delete_property
 * @tc.type: FUNC
 * @tc.require: issueI84DMO
 */

// fast path
let fast = {"a":1}
fast.b = "a"
let keys1 = [];
for (let i in fast) {
    keys1.push(i)
    delete fast.a
}
assert_equal(keys1.join(","), "a,b")
// slow path
let parent = {
    "c": undefined,
    "a": 1,
    "b": undefined,
    1: 2
}
let own = {
    "a": 1,
    "b": 1,
}
own.__proto__ = parent

let keys2 = [];
for (let i in own) {
    delete own.a
    keys2.push(i)
    delete parent.c
}
assert_equal(keys2.join(","), "a,b,1")
let keys3 = [];
for (let i in own) {
    keys3.push(i)
}
assert_equal(keys3.join(","), "b,1,a")
test_end();
