/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

class LogEntry {
    value;
    index;
    array;
}
const testCases = [
    () => {
        let log = [];
        const result = [1, 2, 3, 4].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]},{"value":4,"index":3,"array":[1,2,3,4]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [1, 2, -3, 4].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,-3,4]},{"value":2,"index":1,"array":[1,2,-3,4]},{"value":-3,"index":2,"array":[1,2,-3,4]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [10].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":10,"index":0,"array":[10]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [, , 3, , 5].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x !== undefined;
        });
        assert_equal(JSON.stringify(log), '[{"value":3,"index":2,"array":[null,null,3,null,5]},{"value":5,"index":4,"array":[null,null,3,null,5]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [1, undefined, 3].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,null,3]},{"index":1,"array":[1,null,3]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [null, 1, 2].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x !== null;
        });
        assert_equal(JSON.stringify(log), '[{"value":null,"index":0,"array":[null,1,2]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [NaN, 1, 2].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return !isNaN(x);
        });
        assert_equal(JSON.stringify(log), '[{"value":null,"index":0,"array":[null,1,2]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        let arr = [1, 2];
        const result = arr.every((x, i, arrRef) => {
            log.push({ value: x, index: i, array: [...arrRef] });
            if (i === 1) arrRef.push(3);
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2]},{"value":2,"index":1,"array":[1,2]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        let arr = [1, 2, 3];
        const result = arr.every((x, i, arrRef) => {
            log.push({ value: x, index: i, array: [...arrRef] });
            if (i === 1) arrRef.pop();
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [false, 0, ''].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return !x;
        });
        assert_equal(JSON.stringify(log), '[{"value":false,"index":0,"array":[false,0,""]},{"value":0,"index":1,"array":[false,0,""]},{"value":"","index":2,"array":[false,0,""]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [1, 2, 3].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return true;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [1, 2, 3].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return false;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [[1, 2], [3, 4]].every((subArray, i, arr) => {
            log.push({ value: subArray, index: i, array: [...arr] });
            return subArray.every(x => x > 0);
        });
        assert_equal(JSON.stringify(log), '[{"value":[1,2],"index":0,"array":[[1,2],[3,4]]},{"value":[3,4],"index":1,"array":[[1,2],[3,4]]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        let obj = { x: 1 };
        const result = [obj, obj].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            x.x++;
            return x.x > 1;
        });
        assert_equal(JSON.stringify(log), '[{"value":{"x":3},"index":0,"array":[{"x":3},{"x":3}]},{"value":{"x":3},"index":1,"array":[{"x":3},{"x":3}]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const context = { limit: 5 };
        const result = [1, 2, 3].every(function (x, i, arr) {
            log.push({ value: x, index: i, array: [...arr] });
            return x < this.limit;
        }, context);
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        try {
            [1, 2, 3].every((x, i, arr) => {
                log.push({ value: x, index: i, array: [...arr] });
                if (x === 2) throw new Error('Test Error');
                return x > 0;
            });
        
            assert_unreachable();
        } catch (e) {
            assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]}]');
            assert_equal(e.message, "Test Error");
        }
    },

    () => {
        let log = [];
        const result = [{ id: 1 }, { id: 2 }].every((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x.id > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":{"id":1},"index":0,"array":[{"id":1},{"id":2}]},{"value":{"id":2},"index":1,"array":[{"id":1},{"id":2}]}]');
        assert_true(result);
    },

    // Callback modifies the array during traversal (removing elements then add)
    () => {
        let log = [];
        let arr = [1, 2, 3, 4];
        const result = arr.every((x, i, arrRef) => {
            log.push({ value: x, index: i, array: [...arrRef] });
            if (i === 1) arrRef.pop(); // Remove the last element
            if (i === 2) arrRef.push(5); // Add the last element
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3]},{"value":5,"index":3,"array":[1,2,3,5]}]');
        assert_true(result);
    },

    () => {
        let arr = new Array(10000);
        arr.fill(1);
        const res = arr.every((e, idx) => {
            if (idx == 1) {
                for (let j = 0; j < 9990; ++j) {
                    arr.pop();
                }
            }
            if (idx == 2) {
                arr.push(100);
            }
            return e < 50;
        }, 0);
        assert_true(!res);
    },

    () => {
        let arr = [];
        arr[0] = {}
        arr[2] = 0
        arr.every((elem) => {
            elem[0] = 0;
            arr.pop();
            return true;
        })
    },
];

testCases.forEach((test) => {
    test();
});
test_end();
