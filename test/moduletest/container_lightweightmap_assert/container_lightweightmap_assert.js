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
 * @tc.name:container_lightweightmap_assert
 * @tc.desc:test ArkPrivate LightWeightMap API coverage
 * @tc.type: FUNC
 */

const LightWeightMap = ArkPrivate.Load(ArkPrivate.LightWeightMap);
let m = new LightWeightMap();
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

assert_equal(m.getIndexOfKey("a"), 0);
assert_equal(m.getIndexOfKey("c"), 2);
assert_equal(m.getIndexOfKey("x"), -1);
assert_equal(m.getIndexOfValue("bb"), 1);
assert_equal(m.getKeyAt(0), "a");
assert_equal(m.getKeyAt(2), "c");
assert_equal(m.getValueAt(0), "aa");
assert_equal(m.getValueAt(2), "cc");

assert_true(m.setValueAt(1, "bbb"));
assert_equal(m.getValueAt(1), "bbb");

let kit = m.keys();
assert_equal(kit.next().value, "a");
assert_equal(kit.next().value, "b");
assert_equal(kit.next().value, "c");
assert_equal(kit.next().value, undefined);

let vit = m.values();
assert_equal(vit.next().value, "aa");
assert_equal(vit.next().value, "bbb");
assert_equal(vit.next().value, "cc");
assert_equal(vit.next().value, undefined);

let eit = m.entries();
assert_equal(eit.next().value[0], "a");
assert_equal(eit.next().value[1], "bbb");
assert_true(eit.next().value !== undefined);
assert_equal(eit.next().value, undefined);

let ofArr = [];
for (const item of m) { ofArr.push(item[0]); }
assert_equal(ofArr.join(","), "a,b,c");

let feKeys = [];
let feVals = [];
m.forEach((value, key) => { feKeys.push(key); feVals.push(value); });
assert_equal(feKeys.join(","), "a,b,c");
assert_equal(feVals.join(","), "aa,bbb,cc");

let d = new LightWeightMap();
d.setAll(m);
assert_equal(d.length, 3);
assert_true(d.hasAll(m));
assert_equal(d.get("b"), "bbb");

assert_equal(m.remove("a"), "aa");
assert_equal(m.length, 2);
assert_true(!m.hasKey("a"));

assert_true(m.removeAt(m.getIndexOfKey("b")));
assert_equal(m.length, 1);
assert_equal(m.toString(), "c:cc");

m.increaseCapacityTo(20);
assert_equal(m.length, 1);

m.clear();
assert_equal(m.length, 0);
assert_true(m.isEmpty());
test_end();
