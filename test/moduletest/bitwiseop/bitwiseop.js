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
 * @tc.name:bitwiseop
 * @tc.desc:test bitwise operation
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
assert_equal(13 & 3, 1)
assert_equal(13 | 3, 15)
assert_equal(13 ^ 3, 14)
assert_equal(13 << 3, 104)
assert_equal(13 >> 3, 1)
assert_equal(13 >>> 3, 1)
assert_equal(0 | -1, -1)
assert_equal(1 & -1, 1)
assert_equal(0 ^ -1, -1)
assert_equal(-1 >>> 0, 4294967295)
assert_equal(~13, -14)
test_end();
