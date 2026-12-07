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
 * @tc.name:container_plainarray_assert
 * @tc.desc:test ArkPrivate PlainArray API coverage
 * @tc.type: FUNC
 */

const PlainArray = ArkPrivate.Load(ArkPrivate.PlainArray);
let pa = new PlainArray();
assert_true(pa.isEmpty());
assert_equal(pa.length, 0);

pa.add(1, "a");
pa.add(2, "b");
pa.add(3, "c");
assert_equal(pa.length, 3);
assert_true(!pa.isEmpty());
assert_equal(pa.get(2), "b");
assert_equal(pa.getValueAt(0), "a");
assert_equal(pa.getValueAt(1), "b");
assert_equal(pa.getValueAt(2), "c");
assert_true(pa.has(2));
assert_true(!pa.has(99));
assert_equal(pa.getIndexOfKey(2), 1);
assert_equal(pa.getIndexOfValue("c"), 2);
assert_equal(pa.getKeyAt(1), 2);
assert_equal(pa.getValueAt(2), "c");

pa.setValueAt(1, "B");
assert_equal(pa.getValueAt(1), "B");
assert_equal(pa.get(2), "B");

assert_equal(pa.remove(2), "B");
assert_equal(pa.length, 2);
assert_true(pa.remove(99) === undefined);

let ra = new PlainArray();
ra.add(1, "a");
ra.add(2, "b");
ra.add(3, "c");
assert_equal(ra.removeAt(1), "b");
assert_equal(ra.length, 2);
assert_equal(ra.getValueAt(1), "c");
assert_true(ra.removeAt(99) === undefined);

let rr = new PlainArray();
rr.add(1, "a");
rr.add(2, "b");
assert_equal(rr.removeRangeFrom(1, 3), 1);
assert_equal(rr.length, 1);
assert_equal(rr.getValueAt(0), "a");

let pa2 = new PlainArray();
pa2.add(10, "x");
pa2.add(20, "y");
let cl = pa2.clone();
assert_equal(cl.length, 2);
cl.add(30, "z");
assert_equal(pa2.length, 2);
assert_equal(pa2.toString(), "10:x,20:y");

let fp = new PlainArray();
fp.add(0, "p");
fp.add(1, "q");
fp.add(2, "r");
let concat = "";
fp.forEach((val) => { concat += val; });
assert_equal(concat, "pqr");

pa.clear();
assert_equal(pa.length, 0);
assert_true(pa.isEmpty());
test_end();
