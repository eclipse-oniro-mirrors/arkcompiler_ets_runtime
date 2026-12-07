/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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
 * @tc.name:globalrecord
 * @tc.desc:test global record
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
"use strict"

class View{}
let a = "a";
const b = "b";

assert_equal(View.name, "View");

class myString extends String{}
var view = new myString("extends String");
assert_equal(view.toString(), "extends String");

assert_equal(a, "a");
a = "aa";
assert_equal(a, "aa");

assert_equal(b, "b");
try {
    b = "bb";

    assert_unreachable();
} catch (error) {
    assert_equal("const can not be modified", "const can not be modified");
}
assert_equal(b, "b");
test_end();
