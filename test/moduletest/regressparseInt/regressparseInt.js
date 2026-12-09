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
assert_true(-0 == parseInt("-0"))

assert_true(isNaN(parseInt('0x  ')));

assert_true(isNaN(parseInt('0x  ', 16)));

let result = null;
let str = { toString: function() { result = "InvalidString"; throw null; } };
let radix = { valueOf: function() { result = "InvalidRadix"; throw null; } };
try { parseInt(str, radix); } catch (e) {}
assert_equal(result, "InvalidString");

assert_equal(parseInt('4',16), 4)
assert_equal(parseInt('a',16), 10)
assert_equal(parseInt('a',26), 10)
assert_equal(parseInt('a',36), 10)
assert_true(Number.isNaN(parseInt('a')))
assert_equal(parseInt('0xa'), 10)
assert_equal(parseInt('123'), 123)
assert_equal(parseInt('0x123'), 291)
test_end();
