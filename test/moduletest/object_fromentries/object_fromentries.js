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
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * @tc.name:object_fromentries
 * @tc.desc:fill coverage gap for object_fromentries (assert-style)
 * @tc.type: FUNC
 */
// Coverage gap: Object.fromEntries not exercised elsewhere.
assert_equal(Object.keys(Object.fromEntries([])).length, 0);
assert_equal(JSON.stringify(Object.fromEntries([["a", 1], ["b", 2]])), "{\"a\":1,\"b\":2}");
assert_equal(Object.fromEntries([["a", 1], ["b", 2]]).a, 1);
assert_equal(Object.fromEntries([["a", 1], ["b", 2]]).b, 2);
assert_equal(Object.fromEntries(new Map([["x", 10], ["y", 20]])).x, 10);
assert_equal(Object.keys(Object.fromEntries([["a", 1], ["b", 2]])).length, 2);
assert_equal(JSON.stringify(Object.fromEntries(Object.entries({p: 1, q: 2}))), "{\"p\":1,\"q\":2}");
test_end();
