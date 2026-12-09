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
 * @tc.name:container_hashmap_assert
 * @tc.desc:test ArkPrivate HashMap API coverage
 * @tc.type: FUNC
 */

const HashMap = ArkPrivate.Load(ArkPrivate.HashMap);
let m = new HashMap();
assert_true(m.isEmpty());
assert_equal(m.length, 0);

m.set("a", "aa");
m.set("b", "bb");
m.set("c", "cc");
assert_equal(m.length, 3);
assert_true(!m.isEmpty());
assert_equal(m.get("a"), "aa");
assert_equal(m.get("c"), "cc");
assert_equal(m.get("x"), undefined);

assert_true(m.hasKey("a"));
assert_true(!m.hasKey("x"));
assert_true(m.hasValue("bb"));
assert_true(!m.hasValue("zz"));

m.set("a", "aaa");
assert_equal(m.get("a"), "aaa");

let kit = m.keys();
assert_equal(kit.next().value, "a");
assert_equal(kit.next().value, "b");
assert_equal(kit.next().value, "c");
assert_equal(kit.next().value, undefined);

let vit = m.values();
assert_equal(vit.next().value, "aaa");
assert_equal(vit.next().value, "bb");
assert_equal(vit.next().value, "cc");
assert_equal(vit.next().value, undefined);

let eit = m.entries();
assert_equal(eit.next().value[0], "a");
assert_equal(eit.next().value[1], "bb");
assert_true(eit.next().value !== undefined);
assert_equal(eit.next().value, undefined);

let ofArr = [];
for (const item of m) { ofArr.push(item[1]); }
assert_equal(ofArr.join(","), "aaa,bb,cc");

let feKeys = [];
let feVals = [];
m.forEach((value, key) => { feKeys.push(key); feVals.push(value); });
assert_equal(feKeys.join(","), "a,b,c");
assert_equal(feVals.join(","), "aaa,bb,cc");

let d = new HashMap();
d.setAll(m);
assert_equal(d.length, 3);
assert_equal(d.get("b"), "bb");

assert_equal(m.remove("b"), "bb");
assert_equal(m.length, 2);
assert_true(!m.hasKey("b"));

assert_true(m.replace("a", "aaaa"));
assert_equal(m.get("a"), "aaaa");
assert_true(!m.replace("nope", "x"));

m.clear();
assert_equal(m.length, 0);
assert_true(m.isEmpty());
test_end();
