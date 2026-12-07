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

/*
 * @tc.name:async
 * @tc.desc:test async function
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G issueI8FBM3
 */
var array = [,];
function map() {
    return array.map(x => x + 1);
}
array.__proto__.push(5);
var narr = map();
assert_equal(JSON.stringify(Object.getOwnPropertyDescriptor(narr, 0)), "{\"value\":6,\"writable\":true,\"enumerable\":true,\"configurable\":true}");
assert_equal(narr[0] + " " + 6, "6 6");

let arr=new Array(10);
map=arr.map(()=>{});
assert_equal(map.at(9), undefined);

// Species constructor is used to create []
// So not should use ElementAccessor::Set (elements.length == 0)
var instance = [];
var Ctor = function() {
  return instance;
};
var a = [1, 2, 3, 4, 5];
a.constructor = {};
a.constructor[Symbol.species] = Ctor;
var result = a.map(function() {});
assert_true(result == instance);
{
  const v1 = new BigInt64Array();
  const v2 = [65537,-1,4096,-9007199254740990,-268435456,6,-29705,128,-6];
  function f3() {
      v2["pop"]();
      return f3;
  }
  let a = v2.map(f3());
  assert_equal(a.length, 8)
}

{
  const v0 = [0,1,2,3,4,5,6,7,8,9,10];
  const mapEd = v0.map(() =>{
    Object.defineProperty(Array.prototype, '8',{value: 42, writable :false });
    return 8;
  })
  assert_equal(v0.join(","), "0,1,2,3,4,5,6,7,8,9,10")
}

{
  const arr1 = [1, 2, 3, '4', 5];
  const result1 = arr1.map(item => typeof item === 'string' ? parseInt(item) : item * 2);
  assert_equal(result1.join(","), "2,4,6,4,10"); // [2, 4, 6, 4, 10]

  const arr2 = [1, 2, 3];
  const result2 = arr2.map(num => Array(num).fill(num));
  assert_equal(result2.join(","), "1,2,2,3,3,3"); // [[1], [2, 2], [3, 3, 3]]

  const arr3 = [1, 2, 3, 4];
  const result3 = arr3.map(num => {
    if (num === 3) return undefined;
    return num;
  }).filter(item => item !== undefined);
  assert_equal(result3.join(","), "1,2,4"); // [1, 2, 4]

  const arr4 = [1, 2, 3, 4, 5];
  const result4 = arr4.map((num, index, array) => {
    if (index === 2) array.push(6);
    return num * 2;
  });
  assert_equal(result4.join(","), "2,4,6,8,10"); // [2, 4, 6, 8, 10]
}

{
  const arr = [, , , , , 1, 1, 1, 1, 1];
  function Species() {
    while (arr.length > 5) arr.pop();
    return [];
  }
  arr.constructor = { [Symbol.species]: Species };
  arr.map(x => x);
  assert_equal(arr.length, 5);
}
test_end();
