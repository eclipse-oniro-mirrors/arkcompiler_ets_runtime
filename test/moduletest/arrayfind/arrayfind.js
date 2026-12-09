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


const array1 = [5, 12, 8, 130, 44];
const found = array1.find((element) => element > 10);
assert_equal(found, 12);

const arrayLike = {
	  length: 3,
	  0: 2,
	  1: 7.3,
	  2: 4,
};
assert_equal(Array.prototype.find.call(arrayLike, (x) => !Number.isInteger(x)), 7.3);

const array = [0, 1, , , , 5, 6];

let findLog1 = [];
array.find((value, index) => {
    findLog1.push(`${index},${value}`);
});
assert_equal(findLog1.join(","), "0,0,1,1,2,undefined,3,undefined,4,undefined,5,5,6,6");

let findLog2 = [];
array.find((value, index) => {
    if (index === 0) {
        findLog2.push(`array[5]${array[5]}`);
        delete array[5];
    }
    findLog2.push(`${index},${value}`);
});
assert_equal(findLog2.join(","), "array[5]5,0,0,1,1,2,undefined,3,undefined,4,undefined,5,undefined,6,6");

function isPrime(element, index, array) {
	  let start = 2;
	  while (start <= Math.sqrt(element)) {
		              if (element % start++ < 1) {
				                  return false;
				              }
		    }
	  return element > 1;
}

assert_equal([4, 6, 8, 12].find(isPrime), undefined);
assert_equal([4, 5, 8, 12].find(isPrime), 5);
//
const numbers = [3, -1, 1, 4, 1, 5, 9, 2, 6];
const firstTrough = numbers
  .filter((num) => num > 0)
  .find((num, idx, arr) => {
    if (idx > 0 && num >= arr[idx - 1]) return false;
    if (idx < arr.length - 1 && num >= arr[idx + 1]) return false;
    return true;
  });
assert_equal(firstTrough, 1);

const words = ["spray", "limit", "limits"];
const deleteWords = words.find((word, index, arr) => {
  arr.length=4
  word="asd"
  return word == "asd"
});
assert_equal(deleteWords, "spray");
assert_equal(words.length, 4);

const findTestCases = [
    () => {
        let log = [];
        const result = [1, 2, 3, 4].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return x === 3;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 3');
    },

    () => {
        let log = [];
        const result = [1, 2, 3, 4].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return x === 5;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]},{"value":4,"index":3,"array":[1,2,3,4]}] Result: undefined');
    },

    () => {
        let log = [];
        const result = [].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return x > 0;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [] Result: undefined');
    },

    () => {
        let log = [];
        const result = [false, 0, ''].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return !x;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":false,"index":0,"array":[false,0,""]}] Result: false');
    },

    () => {
        let log = [];
        const result = [1, 2, 3, 4].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return x > 2;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 3');
    },

    () => {
        let log = [];
        const result = [null, 1, 2].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return x !== null && x !== undefined;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":null,"index":0,"array":[null,1,2]},{"value":1,"index":1,"array":[null,1,2]}] Result: 1');
    },

    () => {
        let log = [];
        let arr = [1, 2, 3];
        const result = arr.find((x, i, arrRef) => {
            log.push({value: x, index: i, array: [...arrRef]});
            if (i === 1) arrRef.push(4);
            return x === 3;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 3');
    },

    () => {
        let log = [];
        const result = [NaN, 1, 2].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return !isNaN(x);
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":null,"index":0,"array":[null,1,2]},{"value":1,"index":1,"array":[null,1,2]}] Result: 1');
    },

    () => {
        let log = [];
        const result = [1, 2, 3].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return false;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3]}] Result: undefined');
    },

    () => {
        let log = [];
        const result = [1, 2, 3].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return true;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]}] Result: 1');
    },

    () => {
        let log = [];
        const context = {value: 3};
        const result = [1, 2, 3, 4].find(function (x, i, arr) {
            log.push({value: x, index: i, array: [...arr]});
            return x === this.value;
        }, context);
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 3');
    },

    () => {
        let log = [];
        const result = [{id: 1}, {id: 2}].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return x.id === 2;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":{"id":1},"index":0,"array":[{"id":1},{"id":2}]},{"value":{"id":2},"index":1,"array":[{"id":1},{"id":2}]}] Result: {"id":2}');
    },

    () => {
        let log = [];
        let obj = {x: 1};
        const result = [obj, obj].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            x.x++;
            return x.x > 1;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":{"x":2},"index":0,"array":[{"x":2},{"x":2}]}] Result: {"x":2}');
    },

    () => {
        let log = [];
        const result = [].find((x, i, arr) => {
            log.push({value: x, index: i, array: [...arr]});
            return x === 1;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [] Result: undefined');
    },

    () => {
        let log = [];
        let arr = [1, 2, 3];
        const result = arr.find((x, i, arrRef) => {
            log.push({value: x, index: i, array: [...arrRef]});
            if (i === 1) arrRef.splice(1, 1, 4);
            return x === 4;
        });
        assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,4,3]}] Result: undefined');
    },

    () => {
        let arr = new Array(1, 2, 3);
        let count = 0;
        const result = arr.find((e, idx) => {
            if (idx == 0) {
                arr.pop();
            }
            count++;
            return e === undefined;
        });
        assert_equal(`Count: ${count} Result: ${JSON.stringify(result)}`, 'Count: 3 Result: undefined');
    },
];

findTestCases.forEach((test, i) => {
    test();
});
test_end();
