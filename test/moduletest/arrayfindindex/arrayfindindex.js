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
 * @tc.name:arrayfindIndex
 * @tc.desc:test Array.findIndex
 * @tc.type: FUNC
 * @tc.require: issueI8D8UH
 */

(function(){
    var a = [0, 1,,3];
    var index = a.findIndex(function(val){
        return val === undefined;
    });
    assert_equal(index, 2);
})();

(function () {
    var array1 = [,];

    function findIndex() {
      return array1.findIndex(v => v > 0);
    }
    array1.__proto__.push(6);
    assert_equal(findIndex(), 0);
})();

{
    class C1 {
        [28262n] = 28262n;
    }
    const v2 = new C1();
    const v3 = [-4.869758437495864e+307,1000000000000.0];
    function f4(a5, a6) {
        for (const v7 in v2) {
        }
        a6();
        return a6;
    }
    try { v3.findIndex(f4);assert_unreachable(); } catch (err) { assert_equal(err.toString(), "TypeError: 0 is not callable") };
}

const findIndexTestCases = [
    () => {
        let log = [];
        const result = [1, 2, 3, 4].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x === 3;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 2');
    },

    () => {
        let log = [];
        const result = [1, 2, 3, 4].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x === 5;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]},{"value":4,"index":3,"array":[1,2,3,4]}] Result: -1');
    },

    () => {
        let log = [];
        const result = [].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 0;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [] Result: -1');
    },

    () => {
        let log = [];
        const result = [false, 0, ''].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return !x;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":false,"index":0,"array":[false,0,""]}] Result: 0');
    },

    () => {
        let log = [];
        const result = [1, 2, 3, 4].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x > 2;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 2');
    },

    () => {
        let log = [];
        const result = [null, 1, 2].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x !== null && x !== undefined;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":null,"index":0,"array":[null,1,2]},{"value":1,"index":1,"array":[null,1,2]}] Result: 1');
    },

    () => {
        let log = [];
        let arr = [1, 2, 3];
        const result = arr.findIndex((x, i, arrRef) => {
            log.push({ value: x, index: i, array: [...arrRef] });
            if (i === 1) arrRef.push(4);
            return x === 3;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 2');
    },

    () => {
        let log = [];
        const result = [NaN, 1, 2].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return !isNaN(x);
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":null,"index":0,"array":[null,1,2]},{"value":1,"index":1,"array":[null,1,2]}] Result: 1');
    },

    () => {
        let log = [];
        const result = [1, 2, 3].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return false;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,2,3]}] Result: -1');
    },

    () => {
        let log = [];
        const result = [1, 2, 3].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return true;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]}] Result: 0');
    },

    () => {
        let log = [];
        const context = { value: 3 };
        const result = [1, 2, 3, 4].findIndex(function(x, i, arr) {
            log.push({ value: x, index: i, array: [...arr] });
            return x === this.value;
        }, context);
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,4]},{"value":2,"index":1,"array":[1,2,3,4]},{"value":3,"index":2,"array":[1,2,3,4]}] Result: 2');
    },

    () => {
        let log = [];
        const result = [{ id: 1 }, { id: 2 }].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x.id === 2;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":{"id":1},"index":0,"array":[{"id":1},{"id":2}]},{"value":{"id":2},"index":1,"array":[{"id":1},{"id":2}]}] Result: 1');
    },

    () => {
        let log = [];
        let obj = { x: 1 };
        const result = [obj, obj].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            x.x++;
            return x.x > 1;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":{"x":2},"index":0,"array":[{"x":2},{"x":2}]}] Result: 0');
    },

    () => {
        let log = [];
        const result = [].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x === 1;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [] Result: -1');
    },


    () => {
        let log = [];
        let arr = [1, 2, 3];
        const result = arr.findIndex((x, i, arrRef) => {
            log.push({ value: x, index: i, array: [...arrRef] });
            if (i === 1) arrRef.splice(1, 1, 4);
            return x === 4;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3]},{"value":2,"index":1,"array":[1,2,3]},{"value":3,"index":2,"array":[1,4,3]}] Result: -1');
    },

    () => {
        let log = [];
        const result = [[1], [2], [3]].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x[0] === 2;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":[1],"index":0,"array":[[1],[2],[3]]},{"value":[2],"index":1,"array":[[1],[2],[3]]}] Result: 1');
    },

    () => {
        let log = [];
        const result = [1, 2, 3, -1, 5].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x < 0;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":1,"index":0,"array":[1,2,3,-1,5]},{"value":2,"index":1,"array":[1,2,3,-1,5]},{"value":3,"index":2,"array":[1,2,3,-1,5]},{"value":-1,"index":3,"array":[1,2,3,-1,5]}] Result: 3');
    },

    () => {
        let log = [];
        const result = ['apple', 'banana', 'cherry'].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x === 'banana';
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":"apple","index":0,"array":["apple","banana","cherry"]},{"value":"banana","index":1,"array":["apple","banana","cherry"]}] Result: 1');
    },

    () => {
        let log = [];
        const result = [{ name: 'Alice' }, { name: 'Bob' }].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x.name === 'Bob';
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":{"name":"Alice"},"index":0,"array":[{"name":"Alice"},{"name":"Bob"}]},{"value":{"name":"Bob"},"index":1,"array":[{"name":"Alice"},{"name":"Bob"}]}] Result: 1');
    },

    () => {
        let log = [];
        const result = [{ age: 30 }, { age: 25 }, { age: 30 }].findIndex((x, i, arr) => {
            log.push({ value: x, index: i, array: [...arr] });
            return x.age === 30;
        });
       assert_equal(`Log: ${JSON.stringify(log)} Result: ${JSON.stringify(result)}`, 'Log: [{"value":{"age":30},"index":0,"array":[{"age":30},{"age":25},{"age":30}]}] Result: 0');
    },

    () => {
        let arr = new Array(0, 1, 2);
        let count = 0;
        const result = arr.findIndex((e, idx) => {
            if (idx == 0) {
                arr.push(3);
            }
            count++;
            return e === 3;
        });
        assert_equal(`Count: ${count} Result: ${result}`, 'Count: 3 Result: -1');
    },
];

findIndexTestCases.forEach((test, i) => {
    test();
});
test_end();
