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
 * @tc.name:builtins_array_assert
 * @tc.desc:test ECMAScript Array builtins assert coverage
 * @tc.type: FUNC
 */

assert_equal(Array.of(1, 2, 3).join(","), "1,2,3");
assert_equal(Array.of().length, 0);
assert_equal(Array.of(9).join(","), "9");

assert_true(Array.isArray([1, 2]));
assert_true(Array.isArray(new Array(2)));
assert_true(!Array.isArray("ab"));
assert_true(!Array.isArray({}));
assert_true(!Array.isArray(null));

let atArr = [10, 20, 30];
assert_equal(atArr.at(0), 10);
assert_equal(atArr.at(-1), 30);
assert_equal(atArr.at(3), undefined);

let cw = [1, 2, 3, 4, 5];
cw.copyWithin(0, 3);
assert_equal(cw.join(","), "4,5,3,4,5");
let cw2 = [1, 2, 3, 4, 5];
cw2.copyWithin(1, 0, 2);
assert_equal(cw2.join(","), "1,1,2,4,5");

let enIter = ["a", "b"].entries();
let enFirst = enIter.next();
assert_equal(enFirst.value.join(","), "0,a");
assert_true(!enFirst.done);
let enSecond = enIter.next();
assert_equal(enSecond.value.join(","), "1,b");
assert_true(!enSecond.done);
assert_true(enIter.next().done);

let kIter = ["x", "y", "z"].keys();
assert_equal(kIter.next().value, 0);
assert_equal(kIter.next().value, 1);
assert_equal(kIter.next().value, 2);
assert_true(kIter.next().done);

let li = [1, 2, 3, 2, 1];
assert_equal(li.lastIndexOf(2), 3);
assert_equal(li.lastIndexOf(1), 4);
assert_equal(li.lastIndexOf(9), -1);
assert_equal(li.lastIndexOf(2, 2), 1);

assert_equal([1, 2, 3, 4].reduceRight((a, b) => a + b), 10);
assert_equal([1, 2, 3, 4].reduceRight((a, b) => a + b, 100), 110);
assert_equal(["a", "b"].reduceRight((a, b) => a + b), "ba");

assert_equal(["a", "b"].toLocaleString(), "a,b");

let tsd = [3, 1, 2];
assert_equal(tsd.toSorted().join(","), "1,2,3");
assert_equal(tsd.join(","), "3,1,2");
assert_equal([10, 2, 1].toSorted((a, b) => a - b).join(","), "1,2,10");

assert_true(Array.prototype[Symbol.iterator] === Array.prototype.values);
let siIter = [5, 6, 7][Symbol.iterator]();
assert_equal(siIter.next().value, 5);
assert_equal(siIter.next().value, 6);
assert_equal(siIter.next().value, 7);
assert_true(siIter.next().done);

test_end();
