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
 * @tc.name:container_hashset_assert
 * @tc.desc:test ArkPrivate HashSet API coverage
 * @tc.type: FUNC
 */

const HashSet = ArkPrivate.Load(ArkPrivate.HashSet);
let s = new HashSet();
assert_true(s.isEmpty());
assert_equal(s.length, 0);

s.add("aa");
s.add("bb");
s.add("cc");
assert_equal(s.length, 3);
assert_true(!s.isEmpty());
assert_true(s.has("aa"));
assert_true(s.has("cc"));
assert_true(!s.has("zz"));

let vit = s.values();
assert_equal(vit.next().value, "aa");
assert_equal(vit.next().value, "bb");
assert_equal(vit.next().value, "cc");
assert_equal(vit.next().value, undefined);

let eit = s.entries();
let e1 = eit.next().value;
assert_equal(e1[0], e1[1]);
let e2 = eit.next().value;
assert_equal(e2[0], "bb");
assert_true(eit.next().value !== undefined);
assert_equal(eit.next().value, undefined);

let ofArr = [];
for (const item of s) { ofArr.push(item); }
assert_equal(ofArr.join(","), "aa,bb,cc");

let feArr = [];
s.forEach((value, key) => { feArr.push(value); });
assert_equal(feArr.join(","), "aa,bb,cc");

assert_true(s.remove("bb"));
assert_equal(s.length, 2);
assert_true(!s.has("bb"));
assert_true(!s.remove("nope"));

s.clear();
assert_equal(s.length, 0);
assert_true(s.isEmpty());
test_end();
