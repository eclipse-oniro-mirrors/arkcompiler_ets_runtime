/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

trace('======== Testing fromIndex ========');
{
    const arr = [-10, 42, 42, 42, 42, -20];
    const numberIndices = [
          4,  4.1,  4.5,  4.9,                      // All truncated to  4
         -0, -0.1, -0.5, -0.9, -1 + Number.EPSILON, // All truncated to  0
         -1, -1.1, -1.5, -1.9, -2 + Number.EPSILON, // All truncated to -1
        1/0, -1/0,  0/0,  NaN, // +inf, -inf, NaN, NaN
    ];
    const objN = { valueOf() { return 2; } };
    const objS = { valueOf() { return "3.456" } };
    const objB = { valueOf() { return 4n; } };
    const objNN = { valueOf() { return objN; } };
    const nonNumberIndices = [
        null, undefined,
        "1", "1.234", "2.0?", "~3.0~",
        new Number(2),
        objN,
        new String("3.123"),
        objS,
        objNN,
    ];
    const erroneousIndices = [
        4n, objB,
    ];

    for (const fnName of ['indexOf', 'lastIndexOf', 'includes']) {
        trace(`---- Testing Array.prototype.${fnName} ----`);
        const fn = Array.prototype[fnName];
        trace(`Result with numberIndices: ${numberIndices.map((i) => fn.call(arr, 42, i))}`);
        trace(`Result with nonNumberIndices: ${nonNumberIndices.map((i) => fn.call(arr, 42, i))}`);
        for (const i of erroneousIndices) {
            try {
                const result = fn.call(arr, 42, i);
                trace(`Unexpected result: ${result} (Expects: TypeError)`);
            } catch (e) {
                if (e instanceof TypeError) {
                    trace(`OK: TypeError raised for ${typeof i} index`);
                } else {
                    trace(`ERROR: Unexpected type of exception raised`);
                    throw e;
                }
            }
        }
    }
}

trace('======== Testing comparison ========');
{
    const obj = { x: 1, y: 2 };
    const objN = { valueOf() { return 0; } };
    const arr = [
        1, 1.0, -1.0, // 1
        0, 0.0, -0.0, // 0
        1/0, -1/0,    // inf
        0/0,  NaN,    // NaN
        true, false, null,      // Special values
        /* hole */,
        "1", "0", "1.0", "0.0", // string
        1n, 0n,                 // bigint
        obj, objN,              // object
        new Number(0),          // Boxing number
        new String("1"),        // Boxing string
    ];
    const targets = [
        1, 1.0, -1.0, // 1
        0, 0.0, -0.0, // 0
        1/0, -1/0,    // inf
        0/0,  NaN,    // NaN
        true, false, null, undefined, // Special values
        "1", "0", "1.0", "0.0", // string
        1n, 0n,                 // bigint
        obj, objN,              // object
        Math.sqrt(-1),  // Another NaN
        { x: 1, y: 2 }, // Another object
        { valueOf() { return 0; } }, // Another object
        new Number(0),      // Boxing number
        new String("1"),    // Boxing string
    ];
    for (let i = 0; i < targets.length; i++) {
        const x = targets[i];
        const res1 = arr.indexOf(x);
        const res2 = arr.lastIndexOf(x);
        const res3 = arr.includes(x);
        trace(`[${i}] Target = ${x} (${typeof x}): indexOf => ${res1} lastIndexOf => ${res2} includes => ${res3}`);
    }
    // Fills the hole with undefined
    arr[12] = undefined;
    {
        const res1 = arr.indexOf(undefined);
        const res2 = arr.lastIndexOf(undefined);
        const res3 = arr.includes(undefined);
        trace(`Index = undefined: indexOf => ${res1} lastIndexOf => ${res2} includes => ${res3}`);
    }
}

let makeElementSeed = 0;
function makeElement(type) {
    makeElementSeed += 1;
    if (type === 'int') {
        return (makeElementSeed * 5 + 1) % 11;
    } else if (type === 'double') {
        return (makeElementSeed * 0.625 + 1) % 1.375;
    } else if (type === 'string') {
        return ((makeElementSeed * 5 + 1) % 11).toString();
    } else if (type === 'bigint') {
        return BigInt((makeElementSeed * 5 + 1) % 11);
    } else {
        return { value: (makeElementSeed * 5 + 1) % 11 };
    }
}

trace('======== Testing with non-generic ElementsKind ========');
{
    const intArr = [];
    for (let i = 0; i < 11; i++) {
        intArr[i] = makeElement('int');
    }
    const doubleArr = [];
    for (let i = 0; i < 11; i++) {
        doubleArr[i] = makeElement('double');
    }
    const strArr = [];
    for (let i = 0; i < 11; i++) {
        strArr[i] = makeElement('string');
    }
    const bigintArr = [];
    for (let i = 0; i < 11; i++) {
        bigintArr[i] = makeElement('bigint');
    }

    const targets = [
        1, 1.0, 1.125, '1', 1n
    ];
    const allCases = [
        ['intArr', intArr],
        ['doubleArr', doubleArr],
        ['strArr', strArr],
        ['bigintArr', bigintArr],
    ];
    for (const [name, arr] of allCases) {
        trace(`ElementsKind of ${name} = ${ArkTools.getElementsKind(arr)}`);
        for (let i = 0; i < targets.length; i++) {
            const x = targets[i];
            const res1 = arr.indexOf(x);
            const res2 = arr.lastIndexOf(x);
            const res3 = arr.includes(x);
            trace("" + `[${name}] Target = ${x} (${typeof x}):` + " " + `indexOf => ${res1} lastIndexOf => ${res2} includes => ${res3}`);
        }
    }
}

trace('======== Regression test ========');
{
    const arr = [0, -0];
    const res1 = arr.indexOf(NaN);
    const res2 = arr.lastIndexOf(NaN);
    const res3 = arr.includes(NaN);
    trace(`NaN with [0, -0]: indexOf => ${res1}, lastIndexOf => ${res2}, includes => ${res3}`);
}
{
    const arr = [0, -0, 0n, "NaN", {}];
    const res1 = arr.indexOf(NaN);
    const res2 = arr.lastIndexOf(NaN);
    const res3 = arr.includes(NaN);
    trace(`NaN with [0, -0, 0n, "NaN", {}]: indexOf => ${res1}, lastIndexOf => ${res2}, includes => ${res3}`);
}
assert_trace([
  "======== Testing fromIndex ========",
  "---- Testing Array.prototype.indexOf ----",
  "Result with numberIndices: 4,4,4,4,1,1,1,1,1,-1,-1,-1,-1,-1,-1,1,1,1",
  "Result with nonNumberIndices: 1,1,1,1,1,1,2,2,3,3,1",
  "OK: TypeError raised for bigint index",
  "OK: TypeError raised for object index",
  "---- Testing Array.prototype.lastIndexOf ----",
  "Result with numberIndices: 4,4,4,4,-1,-1,-1,-1,-1,4,4,4,4,4,4,-1,-1,-1",
  "Result with nonNumberIndices: -1,-1,1,1,-1,-1,2,2,3,3,-1",
  "OK: TypeError raised for bigint index",
  "OK: TypeError raised for object index",
  "---- Testing Array.prototype.includes ----",
  "Result with numberIndices: true,true,true,true,true,true,true,true,true,false,false,false,false,false,false,true,true,true",
  "Result with nonNumberIndices: true,true,true,true,true,true,true,true,true,true,true",
  "OK: TypeError raised for bigint index",
  "OK: TypeError raised for object index",
  "======== Testing comparison ========",
  "[0] Target = 1 (number): indexOf => 0 lastIndexOf => 1 includes => true",
  "[1] Target = 1 (number): indexOf => 0 lastIndexOf => 1 includes => true",
  "[2] Target = -1 (number): indexOf => 2 lastIndexOf => 2 includes => true",
  "[3] Target = 0 (number): indexOf => 3 lastIndexOf => 5 includes => true",
  "[4] Target = 0 (number): indexOf => 3 lastIndexOf => 5 includes => true",
  "[5] Target = 0 (number): indexOf => 3 lastIndexOf => 5 includes => true",
  "[6] Target = Infinity (number): indexOf => 6 lastIndexOf => 6 includes => true",
  "[7] Target = -Infinity (number): indexOf => 7 lastIndexOf => 7 includes => true",
  "[8] Target = NaN (number): indexOf => -1 lastIndexOf => -1 includes => true",
  "[9] Target = NaN (number): indexOf => -1 lastIndexOf => -1 includes => true",
  "[10] Target = true (boolean): indexOf => 10 lastIndexOf => 10 includes => true",
  "[11] Target = false (boolean): indexOf => 11 lastIndexOf => 11 includes => true",
  "[12] Target = null (object): indexOf => 12 lastIndexOf => 12 includes => true",
  "[13] Target = undefined (undefined): indexOf => -1 lastIndexOf => -1 includes => true",
  "[14] Target = 1 (string): indexOf => 14 lastIndexOf => 14 includes => true",
  "[15] Target = 0 (string): indexOf => 15 lastIndexOf => 15 includes => true",
  "[16] Target = 1.0 (string): indexOf => 16 lastIndexOf => 16 includes => true",
  "[17] Target = 0.0 (string): indexOf => 17 lastIndexOf => 17 includes => true",
  "[18] Target = 1 (bigint): indexOf => 18 lastIndexOf => 18 includes => true",
  "[19] Target = 0 (bigint): indexOf => 19 lastIndexOf => 19 includes => true",
  "[20] Target = [object Object] (object): indexOf => 20 lastIndexOf => 20 includes => true",
  "[21] Target = 0 (object): indexOf => 21 lastIndexOf => 21 includes => true",
  "[22] Target = NaN (number): indexOf => -1 lastIndexOf => -1 includes => true",
  "[23] Target = [object Object] (object): indexOf => -1 lastIndexOf => -1 includes => false",
  "[24] Target = 0 (object): indexOf => -1 lastIndexOf => -1 includes => false",
  "[25] Target = 0 (object): indexOf => -1 lastIndexOf => -1 includes => false",
  "[26] Target = 1 (object): indexOf => -1 lastIndexOf => -1 includes => false",
  "Index = undefined: indexOf => 12 lastIndexOf => 12 includes => true",
  "======== Testing with non-generic ElementsKind ========",
  "ElementsKind of intArr = 31",
  "[intArr] Target = 1 (number): indexOf => 10 lastIndexOf => 10 includes => true",
  "[intArr] Target = 1 (number): indexOf => 10 lastIndexOf => 10 includes => true",
  "[intArr] Target = 1.125 (number): indexOf => -1 lastIndexOf => -1 includes => false",
  "[intArr] Target = 1 (string): indexOf => -1 lastIndexOf => -1 includes => false",
  "[intArr] Target = 1 (bigint): indexOf => -1 lastIndexOf => -1 includes => false",
  "ElementsKind of doubleArr = 31",
  "[doubleArr] Target = 1 (number): indexOf => 10 lastIndexOf => 10 includes => true",
  "[doubleArr] Target = 1 (number): indexOf => 10 lastIndexOf => 10 includes => true",
  "[doubleArr] Target = 1.125 (number): indexOf => 8 lastIndexOf => 8 includes => true",
  "[doubleArr] Target = 1 (string): indexOf => -1 lastIndexOf => -1 includes => false",
  "[doubleArr] Target = 1 (bigint): indexOf => -1 lastIndexOf => -1 includes => false",
  "ElementsKind of strArr = 31",
  "[strArr] Target = 1 (number): indexOf => -1 lastIndexOf => -1 includes => false",
  "[strArr] Target = 1 (number): indexOf => -1 lastIndexOf => -1 includes => false",
  "[strArr] Target = 1.125 (number): indexOf => -1 lastIndexOf => -1 includes => false",
  "[strArr] Target = 1 (string): indexOf => 10 lastIndexOf => 10 includes => true",
  "[strArr] Target = 1 (bigint): indexOf => -1 lastIndexOf => -1 includes => false",
  "ElementsKind of bigintArr = 31",
  "[bigintArr] Target = 1 (number): indexOf => -1 lastIndexOf => -1 includes => false",
  "[bigintArr] Target = 1 (number): indexOf => -1 lastIndexOf => -1 includes => false",
  "[bigintArr] Target = 1.125 (number): indexOf => -1 lastIndexOf => -1 includes => false",
  "[bigintArr] Target = 1 (string): indexOf => -1 lastIndexOf => -1 includes => false",
  "[bigintArr] Target = 1 (bigint): indexOf => 10 lastIndexOf => 10 includes => true",
  "======== Regression test ========",
  "NaN with [0, -0]: indexOf => -1, lastIndexOf => -1, includes => false",
  "NaN with [0, -0, 0n, \"NaN\", {}]: indexOf => -1, lastIndexOf => -1, includes => false",
]);;
test_end();
