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

const array1 = ['one', 'two', 'three'];
assert_equal(array1.join(","), "one,two,three");

const reversed1 = array1.reverse();
assert_equal(reversed1.join(","), "three,two,one");

// Careful: reverse is destructive -- it changes the original array.
assert_equal(array1.join(","), "three,two,one");

assert_equal([1, , 3].reverse().join(","), "3,,1");
assert_equal([1, , 3, 4].reverse().join(","), "4,3,,1");

const numbers = [3, 2, 4, 1, 5];
const reverted = [...numbers].reverse();
reverted[0] = 5;
assert_equal(numbers[0], 3);

const numbers1 = [3, 2, 4, 1, 5];
const reversed = numbers1.reverse();
reversed[0] = 5;
assert_equal(numbers1[0], 5);

var array2 = new Uint8Array([1, 2, 3, 4]);
Object.defineProperty(array2, "length", { value: 2 });
Array.prototype.reverse.call(array2);
assert_equal(array2.join(","), "2,1,3,4");
try {
    var array3 = new Uint8Array([1, 2, 3, 4]);
    Object.defineProperty(array3, "length", { value: 5 });
    Array.prototype.reverse.call(array3);

    assert_unreachable();
} catch (error) {
    assert_equal(error.name, "TypeError");
    assert_equal(error.message, "Cannot delete property");
}

let obj = { length: 20, 0: "foo", 19: "bar", 5: "foobar"};
Array.prototype.reverse.call(obj);
assert_equal(obj[0], "bar");
assert_equal(obj[14], "foobar");
assert_equal(obj[19], "foo");

const arr = [];
arr[1] = 1;
arr[5] = 5;
arr[9] = undefined;
arr.length = 10;
arr.reverse();
assert_equal(arr.join(","), ",,,,5,,,,1,");
test_end();
