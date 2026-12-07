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

const months = ['March', 'Jan', 'Feb', 'Dec'];
months.sort();
assert_equal(months.join(","), "Dec,Feb,Jan,March");

const array1 = [1, 30, 4, 21, 100000];
array1.sort();
assert_equal(array1.join(","), "1,100000,21,30,4");
const numberArray1 = new Array(40, 1, 5, 200);
    let res1 = numberArray1.sort();
assert_equal(res1.join(","), "1,200,40,5");

const stringArray = ["Blue", "Humpback", "Beluga"];
const numberArray = [40, 1, 5, 200];
const numericStringArray = ["80", "9", "700"];
const mixedNumericArray = ["80", "9", "700", 40, 1, 5, 200];

function compareNumbers(a, b) {
  return a - b;
}

stringArray.join(); // 'Blue,Humpback,Beluga'
stringArray.sort(); // ['Beluga', 'Blue', 'Humpback']
assert_equal(stringArray.join(","), "Beluga,Blue,Humpback")

numberArray.join(); // '40,1,5,200'
numberArray.sort(); // [1, 200, 40, 5]
numberArray.sort(compareNumbers); // [1, 5, 40, 200]
assert_equal(numberArray.join(","), "1,5,40,200")

numericStringArray.join(); // '80,9,700'
numericStringArray.sort(); // ['700', '80', '9']
numericStringArray.sort(compareNumbers); // ['9', '80', '700']
assert_equal(numericStringArray.join(","), "9,80,700")

mixedNumericArray.join(); // '80,9,700,40,1,5,200'
mixedNumericArray.sort(); // [1, 200, 40, 5, '700', '80', '9']
mixedNumericArray.sort(compareNumbers); // [1, 5, '9', 40, '80', 200, '700']
assert_equal(mixedNumericArray.join(","), "1,5,9,40,80,200,700")

assert_equal(["a", "c", , "b"].sort().join(","), "a,b,c,"); // ['a', 'b', 'c', empty]
assert_equal([, undefined, "a", "b"].sort().join(","), "a,b,,"); // ["a", "b", undefined, empty]

var items = ["réservé", "premier", "cliché", "communiqué", "café", "adieu"];
items.sort(function (a, b) {
  return a.localeCompare(b);
});
assert_equal(items.join(","), "adieu,café,cliché,communiqué,premier,réservé");

const numbers1 = [3, 1, 4, 1, 5];
const sorted1 = numbers1.sort((a, b) => a - b);
sorted1[0] = 10;
assert_equal(numbers1[0], 10); // 10

const numbers = [3, 1, 4, 1, 5];
const sorted = [...numbers].sort((a, b) => a - b);
sorted[0] = 10;
assert_equal(numbers[0], 3); // 3

const arr1 = [3, 1, 4, 1, 5, 9];
const compareFn = (a, b) => (a > b ? 1 : 0);
arr1.sort(compareFn);
assert_equal(arr1.join(","), "3,1,4,1,5,9");

const arr = [3, 1, 4, 1, 5, 9];
const compareFn1 = (a, b) => (a > b ? -1 : 0);
arr.sort(compareFn1);
assert_equal(arr.join(","), "9,5,4,3,1,1"); 

assert_equal(["a", "c", , "b"].sort().join(","), "a,b,c,"); // ['a', 'b', 'c', empty]
assert_equal([, undefined, "a", "b"].sort().join(","), "a,b,,"); // ["a", "b", undefined, empty]
test_end();
