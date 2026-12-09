/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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
 * @tc.name:exp
 * @tc.desc:test exp
 * @tc.type: FUNC
 * @tc.require: IssueIB212T
 */
assert_equal(1**"2", 1);
assert_true(Number.isNaN(1**"NaN"));
assert_true(Number.isNaN(1**"null"));
assert_true(Number.isNaN(1**"undefined"));
assert_true(Number.isNaN(1**"Infinity"));

assert_equal(1**2, 1);
assert_true(Number.isNaN(1**NaN));
assert_equal(1**null, 1);
assert_true(Number.isNaN(1**undefined));
assert_true(Number.isNaN(1**Infinity));

assert_equal(2**"2", 4);
assert_true(Number.isNaN(2**"NaN"));
assert_true(Number.isNaN(2**"null"));
assert_true(Number.isNaN(2**"undefined"));
assert_equal(2**"Infinity", Infinity);

assert_equal(2**2, 4);
assert_true(Number.isNaN(2**NaN));
assert_equal(2**null, 1);
assert_true(Number.isNaN(2**undefined));
assert_equal(2**Infinity, Infinity);

assert_equal(0**"2", 0);
assert_true(Number.isNaN(0**"NaN"));
assert_true(Number.isNaN(0**"null"));
assert_true(Number.isNaN(0**"undefined"));
assert_equal(0**"Infinity", 0);

assert_equal(0**2, 0);
assert_true(Number.isNaN(0**NaN));
assert_equal(0**null, 1);
assert_true(Number.isNaN(0**undefined));
assert_equal(0**Infinity, 0);
test_end();
