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

const someTestCases = [
    () => {
        let log = [];
        const result = [1, 2, 3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 2;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [1, 2, 3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 3;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 0;
        });
        assert_equal(JSON.stringify(log), '[]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [false, 0, ''].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x;
        });
        assert_equal(JSON.stringify(log), '[{"value":false,"index":0,"array":[false,0,""]},{"value":0,"index":1,"array":[false,0,""]},{"value":"","index":2,"array":[false,0,""]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [1, 2, 3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 1;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [NaN, 2, 3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return isNaN(x);
        });
        assert_equal(JSON.stringify(log), '[{"value":null,"index":0,"array":[null,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        let arr = [1, 2, 3];
        const result = arr.some((x, i, arrRef) => {
            log.push({ value: x, index: i, array: [...arrRef] });
            if (i === 1) arrRef.push(4);
            return x === 4;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3,4]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [{ id: 1 }, { id: 2 }].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x.id === 2;
        });
        assert_equal(JSON.stringify(log), '[{"value":{"id":1},"index":0,"array":[{"id":1},{"id":2}]},{"value":{"id":2},"index":1,"array":[{"id":1},{"id":2}]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const context = { value: 2 };
        const result = [1, 2, 3].some(function(x, i, arr) {
            log.push({ value: x, index: i, array: [...arr] });
            return x === this.value;
        }, context);
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [1, 2, 3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return false;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3]}]');
        assert_true(!result);
    },

    () => {
        let log = [];
        const result = [1, 2, 3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return true;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [null, undefined, 0].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x == null;
        });
        assert_equal(JSON.stringify(log), '[{"value":null,"index":0,"array":[null,null,0]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        let arr = [1, 2, 3];
        const result = arr.some((x, i, arrRef) => {
            log.push({ value: x, index: i, array: [...arrRef] });
            arrRef[i] = x + 1; // 修改当前元素
            return x === 2;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[2,2,3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [[1], [2], [3]].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x[0] === 2;
        });
        assert_equal(JSON.stringify(log), '[{"value":[1],"index":0,"array":[[1],[2],[3]]},{"value":[2],"index":1,"array":[[1],[2],[3]]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [1, 2, 3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return i === 1;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]}]');
        assert_true(result);
        assert_equal(log.length, 2);
    },

    () => {
        let log = [];
        const result = [1, 2, -3].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x < 0;
        });
        assert_equal(JSON.stringify(log), '[{"value":1,"index":0,"array":[1,2,-3]},{"value":2,"index":1,"array":[1,2,-3]},{"value":-3,"index":2,"array":[1,2,-3]}]');
        assert_true(result);
    },

    () => {
        let log = [];
        const result = [].some((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return typeof x === "object";
        });
        assert_equal(JSON.stringify(log), '[]');
        assert_true(!result);
    },

    () => {
        let arr = new Array(1, 2, 3);
        const result = arr.some((e, idx) => {
            if (idx == 0) {
                arr.pop();
            }
            if (idx == 1) {
                arr.push(50);
            }
            return e > 10;
        });
        assert_true(result);
    },

    () => {
        let arr = [];
        arr[0] = {}
        arr[2] = 0
        arr.some((elem) => {
            elem[0] = 0;
            arr.pop();
            return false;
        })
    },
];

someTestCases.forEach((test) => {
    test();
});
test_end();
