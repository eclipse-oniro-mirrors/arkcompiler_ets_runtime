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

/*
 * @tc.name:sendablearray
 * @tc.desc:test sendablearray
 * @tc.type: FUNC
 * @tc.require: issueI8QUU0
 */

// @ts-nocheck
declare function print(str: any): string;

class SuperClass {
    public num: number = 0;
    constructor(num: number) {
        "use sendable"
        this.num = num;
    }
}

class SubClass extends SuperClass {
    public strProp: string = "";
    constructor(num: number) {
        "use sendable"
        super(num);
        this.strProp = "" + num;
    }
}

class SubSharedClass extends SendableArray {
  constructor() {
    'use sendable';
    super();
  }
}

class SuperUnSharedClass {
    public num: number = 0;
    constructor(num: number) {
        this.num = num;
    }
}

class SubNormalArray extends Array {
    constructor() {
        super();
    }
}

SendableArray.from<string>(['a', 'r', 'k']);

function at() {
    trace("Start Test at")
    const array1 = new SendableArray<number>(5, 12, 8, 130, 44);
    let index = 2;
    trace(`An index of ${index} returns ${array1.at(index)}`); // An index of 2 returns 8

    index = -2;
    trace(`An index of ${index} returns ${array1.at(index)}`); // An index of -2 returns 130

    index = 200;
    trace(`An index of ${index} returns ${array1.at(index)}`); // An index of 200 returns undefined

    trace(`An index of null returns ${array1.at(null)}`); // An index of null returns 5

    trace(`An index of undefined returns ${array1.at(undefined)}`); // An index of undefined returns 5

    trace(`An index of undefined returns ${array1.at(true)}`); // An index of true returns 12

    trace(`An index of undefined returns ${array1.at(false)}`); // An index of false returns 5

    index = 2871622679;
    trace(`An index of 2871622679 returns ${array1.at(index)}`); // An index of 2871622679 returns undefined
}

function entries() {
    trace("Start Test entries")
    const array1 = new SendableArray<string>('a', 'b', 'c');
    const iterator = array1.entries();
    for (const [key, value] of iterator) {
        trace("" + key + "," + value); // 0 a, 1 b, 2 c
    }
}

function keys() {
    trace("Start Test keys")
    const array1 = new SendableArray<string>('a', 'b', 'c');
    const iterator = array1.keys();
    for (const key of iterator) {
        trace("" + key); // 0, 1, 2
    }
}

function values() {
    trace("Start Test values")
    const array1 = new SendableArray<string>('a', 'b', 'c');
    const iterator = array1.values();
    for (const value of iterator) {
        trace("" + value); // a, b, c
    }
}

function find() {
    trace("Start Test find")
    const array1 = new SendableArray<number>(5, 12, 8, 130, 44);

    const found = array1.find((element: number) => element > 10);
    trace("" + found); // 12

    const array2 = new SendableArray<SuperClass>(
      new SubClass(5),
      new SubClass(32),
      new SubClass(8),
      new SubClass(130),
      new SubClass(44),
    );
    const result: SubClass | undefined = array2.find<SubClass>(
      (value: SuperClass, index: number, obj: SendableArray<SuperClass>) => value instanceof SubClass,
    );
    trace((new SubClass(5)).strProp); // 5
}

function includes() {
    trace("Start Test includes")
    const array1 = new SendableArray<number>(1, 2, 3);
    trace("" + array1.includes(2)); // true

    const pets = new SendableArray<string>('cat', 'dog', 'bat');
    trace("" + pets.includes('cat')); // true

    trace("" + pets.includes('at')); // false
}

function containsAll() {
    trace("Start Test containsAll")

    trace("=== Common usage case ===");
    const array1 = new SendableArray<number>(1, 2, 3);
    const normalArray1 = new Array<number>(1, 3);
    trace("" + array1.containsAll([1, 3]));
    trace("" + array1.containsAll(normalArray1));
    trace("" + array1.containsAll(new SendableArray<number>(1, 3)));

    const normalArray2 = new Array<number>(1, 3, 5);
    trace("" + array1.containsAll([6]));
    trace("" + array1.containsAll(normalArray2));
    trace("" + array1.containsAll(new SendableArray<number>(1, 2, 3, 4)));
    const normalArray3 = new Array([1, 3]); // [[1, 3]]
    trace("" + array1.containsAll(normalArray3));

    trace("" + array1.containsAll([1, 2, 3]));
    trace("" + array1.containsAll(new SendableArray<number>(1, 2, 3)));
    trace("" + array1.containsAll([3, 1]));
    trace("" + array1.containsAll(new SendableArray<number>(3, 1)));

    trace("=== empty elements case ===");
    trace("" + array1.containsAll(new SendableArray<number>()));
    trace("" + array1.containsAll([]));

    trace("=== empty receiver case ===");
    const emptyArray = new SendableArray<number>();
    trace("" + emptyArray.containsAll([1]));
    trace("" + emptyArray.containsAll(new SendableArray<number>(1)));
    trace("" + emptyArray.containsAll([]));
    trace("" + emptyArray.containsAll(new SendableArray<number>()));
    trace("" + emptyArray.containsAll(new Array<number>(1)));
    trace("" + emptyArray.containsAll(new Array<number>(10)));

    trace("=== repeating elements case ===");
    trace("" + array1.containsAll([3, 3, 2, 2]));
    trace("" + array1.containsAll(new SendableArray<number>(3, 3, 2, 2)));

    trace("=== NAN/+0/-0 case ===");
    const sameValueZeroArray1 = new SendableArray<number>(NaN, +0);
    trace("" + sameValueZeroArray1.containsAll([NaN, -0]));
    trace("" + sameValueZeroArray1.containsAll(new SendableArray<number>(NaN, -0)));
    trace("" + sameValueZeroArray1.containsAll([0]));
    trace("" + sameValueZeroArray1.containsAll(new SendableArray<number>(0)));
    const sameValueZeroArray2 = new SendableArray<number>(-0);
    trace("" + sameValueZeroArray2.containsAll([+0]));
    trace("" + sameValueZeroArray2.containsAll(new SendableArray<number>(+0)));
    trace("" + sameValueZeroArray2.containsAll([NaN]));
    trace("" + sameValueZeroArray2.containsAll(new SendableArray<number>(NaN)));
    const sameValueZeroArray3 = new SendableArray<number>(0);
    trace("" + sameValueZeroArray3.containsAll([-0]));
    trace("" + sameValueZeroArray3.containsAll(new SendableArray<number>(-0)));
    trace("" + sameValueZeroArray3.containsAll([+0]));
    trace("" + sameValueZeroArray3.containsAll(new SendableArray<number>(+0)));

    trace("=== string case ===");
    const numberArray = new SendableArray<number | string>(1);
    trace("" + numberArray.containsAll(["1"]));
    trace("" + numberArray.containsAll(new SendableArray<number>("1")));

    trace("=== prototype modify case ===");
    const undefinedArray = new SendableArray<undefined>(undefined);
    trace("" + undefinedArray.containsAll(new Array<undefined>(1)));
    trace("" + undefinedArray.containsAll(new SendableArray<undefined>(undefined)));
    trace("" + array1.containsAll(new SendableArray<number>(undefined)));
    trace("" + array1.containsAll(new Array<number>(1)));
    Array.prototype[10] = 10; // proto change, 10 do not contain in array1
    Array.prototype[0] = 30; // proto change, 30 do not contain in array1
    try {
        trace("" + array1.containsAll(new Array<number>(1))); // [hole]
    } finally {
        delete Array.prototype[10];
        delete Array.prototype[0];
    }

    trace("=== accessor elements case ===");
    const getterArray = new Array<number>(1);
    Object.defineProperty(getterArray, 0, {
        get() {
            return 2;
        }
    });
    trace("" + array1.containsAll(getterArray));
    const getterArray2 = new Array<number>(0);
    Object.defineProperty(getterArray2, 0, {
        get() {
            return 2;
        }
    }); // [2]
    trace("" + array1.containsAll(getterArray2));
    Object.defineProperty(getterArray2, 1, {
        get() {
            return 3;
        }
    }); // [2, 3]
    trace("" + array1.containsAll(getterArray2));
    Object.defineProperty(getterArray2, 3, {
        get() {
            return 1;
        }
    }); // [2, 3, , 1]
    trace("" + array1.containsAll(getterArray2));

    trace("=== sparseArray case ===");
    let sparseArray = new Array(2);
    sparseArray[0] = 1;
    trace("" + array1.containsAll(sparseArray));
    sparseArray = new Array(0x4000);
    sparseArray[1050] = 3;
    sparseArray[2050] = 3;
    sparseArray[3050] = 1;
    trace("" + array1.containsAll(sparseArray));
    const arrayWithUndefined = new SendableArray<number | undefined>(1, 3, undefined);
    trace("" + arrayWithUndefined.containsAll(sparseArray));
    sparseArray = new Array(2);
    trace("" + arrayWithUndefined.containsAll(sparseArray));
    sparseArray = new Array(3);
    sparseArray[1] = 1;
    trace("" + arrayWithUndefined.containsAll(sparseArray));

    trace("=== undefined/null case ===");
    const nullAndUndefinedArray = new SendableArray<null | undefined>(null, undefined);
    const onlyNullArray = new SendableArray<null | undefined>(null);
    const onlyUndefinedArray = new SendableArray<null | undefined>(undefined);
    trace("" + nullAndUndefinedArray.containsAll([null]) + "," + nullAndUndefinedArray.containsAll([undefined]));
    trace("" + nullAndUndefinedArray.containsAll(new SendableArray<null>(null)) +
        "," + nullAndUndefinedArray.containsAll(new SendableArray<null>(undefined)));
    trace("" + onlyNullArray.containsAll([undefined]) + "," + onlyUndefinedArray.containsAll([null]));
    trace("" + onlyNullArray.containsAll(new SendableArray<null>(undefined)) +
        "," + onlyUndefinedArray.containsAll(new SendableArray<null>(null)));

    trace("=== obj case ===");
    const obj1 = new SuperClass(1);
    const obj2 = new SuperClass(1);
    const objArray = new SendableArray<SuperClass>(obj1);
    trace("" + objArray.containsAll([obj1]));
    trace("" + objArray.containsAll(new SendableArray<SuperClass>(obj1)));
    trace("" + objArray.containsAll([obj2]));
    trace("" + objArray.containsAll(new SendableArray<SuperClass>(obj2)));
    const unshared = new SuperUnSharedClass(1);
    trace("" + objArray.containsAll([unshared]));

    trace("=== inherit case start ===");
    const subSharedReceiver = new SubSharedClass();
    subSharedReceiver.push(1);
    subSharedReceiver.push(2);
    subSharedReceiver.push(3);
    const subSharedElements = new SubSharedClass();
    subSharedElements.push(1);
    subSharedElements.push(3);
    const subNormalArray = new SubNormalArray();
    subNormalArray.push(1);
    subNormalArray.push(3);
    trace("" + subSharedReceiver.containsAll([1, 3]));
    trace("" + subSharedReceiver.containsAll(new SendableArray<number>(1, 3)));
    trace("" + subSharedReceiver.containsAll(subNormalArray));
    trace("" + subSharedReceiver.containsAll(subSharedElements));
    trace("" + array1.containsAll(subSharedElements));
    trace("" + array1.containsAll(subNormalArray));

    trace("=== immutableArray case ===");
    const immutableArray = new SendableArray<number>(1, 2);
    const before = "" + immutableArray;
    const result = immutableArray.containsAll([2]);
    trace("" + result + "," + (immutableArray.length === 2) + "," + (before === "" + immutableArray));
    const elementsArray = [2];
    const elementsBefore = "" + elementsArray;
    const elementsResult = immutableArray.containsAll(elementsArray);
    trace("" + elementsResult + "," + (elementsArray.length === 1) + "," + (elementsBefore === "" + elementsArray));
    const elementsSharedArray = new SendableArray<number>(2);
    const elementsSharedBefore = "" + elementsSharedArray;
    const sharedElementsResult = immutableArray.containsAll(elementsSharedArray);
    trace("" + sharedElementsResult + "," + (elementsSharedArray.length === 1) +
        "," + (elementsSharedBefore === "" + elementsSharedArray));

    trace("=== receiver self test ===");
    trace("" + array1.containsAll(array1));
    trace("" + subSharedReceiver.containsAll(subSharedReceiver));

    trace("=== concurrent case ===");
    const containsAllConcurrentArray = new SendableArray<number>(1, 2);
    try {
        trace("" + containsAllConcurrentArray.retainAll((_value: number) => {
            containsAllConcurrentArray.containsAll(containsAllConcurrentArray);
            return true;
        }));
    } catch (err) {
        trace("containsAll self concurrent failed. err: " + err + ", code: " + err.code);
    }
    const containsAllConcurrentArray2 = new SendableArray<number>(1, 2);
    try {
        containsAllConcurrentArray2.forEach((_value: number, _index: number, array: SendableArray<number>) => {
            trace(array.containsAll(containsAllConcurrentArray2));
        });
    } catch (err) {
        trace("containsAll self concurrent failed. err: " + err + ", code: " + err.code +
            ", array: " + containsAllConcurrentArray2);
    }

    trace("=== exception case ===");
    try {
        trace("" + array1.containsAll({0: 1, length: 1}));
    } catch (err) {
        trace("containsAll arrayLike failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll());
    } catch (err) {
        trace("containsAll undefined failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll(undefined));
    } catch (err) {
        trace("containsAll undefined failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll(null));
    } catch (err) {
        trace("containsAll null failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll(new Uint8Array([1, 2])));
    } catch (err) {
        trace("containsAll typedArray failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll(new Set([1])));
    } catch (err) {
        trace("containsAll set failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll(new SendableSet([1])));
    } catch (err) {
        trace("containsAll sendableSet failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll({}));
    } catch (err) {
        trace("containsAll object failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll(1));
    } catch (err) {
        trace("containsAll primitive failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.containsAll(new Map([[1, 'one']]).entries()));
    } catch (err) {
        trace("containsAll iterator failed. err: " + err + ", code: " + err.code);
    }

    const unboundContainsAll = array1.containsAll;
    const boundContainsAll = unboundContainsAll.bind(new SuperUnSharedClass(1));
    try {
        trace("" + boundContainsAll([1]));
    } catch (err) {
        trace("containsAll bind failed. err: " + err + ", code: " + err.code);
    }
}

function retainAll() {
    trace("Start Test retainAll");

    trace("=== retainAll common usage case ===");
    const array1 = new SendableArray<number>(1, 2, 3);
    trace("" + array1.retainAll([1, 2, 3]) + "," + array1);
    trace("" + array1.retainAll(new SendableArray<number>(1, 2, 3)) + "," + array1);
    const partialArray1 = new SendableArray<number>(1, 2, 3, 4);
    trace("" + partialArray1.retainAll([1, 3]) + "," + partialArray1);
    const partialArray2 = new SendableArray<number>(3, 1, 2);
    trace("" + partialArray2.retainAll(new SendableArray<number>(1, 3)) + "," + partialArray2);
    const clearArray1 = new SendableArray<number>(1, 2);
    trace("" + clearArray1.retainAll([6]) + "," + clearArray1.length + "," + clearArray1);
    const clearArray2 = new SendableArray<number>(1, 2);
    trace("" + clearArray2.retainAll(new SendableArray<number>(6)) + "," + clearArray2.length + "," + clearArray2);

    trace("=== retainAll empty case ===");
    const emptyElementsArray1 = new SendableArray<number>(1, 2);
    trace("" + emptyElementsArray1.retainAll([]) + "," + emptyElementsArray1.length + "," + emptyElementsArray1);
    const emptyElementsArray2 = new SendableArray<number>(1, 2);
    trace("" + emptyElementsArray2.retainAll(new SendableArray<number>()) +
        "," + emptyElementsArray2.length + "," + emptyElementsArray2);
    const emptyElementsArray3 = new SendableArray<number>(1, 2);
    trace("" + emptyElementsArray3.retainAll(new Array<number>(10)) +
        "," + emptyElementsArray3.length + "," + emptyElementsArray3);
    const emptyReceiver = new SendableArray<number>();
    trace("" + emptyReceiver.retainAll([1]) + "," + emptyReceiver.length + "," + emptyReceiver);
    trace("" + emptyReceiver.retainAll(new SendableArray<number>(1)) + "," +
        emptyReceiver.length + "," + emptyReceiver);
    trace("" + emptyReceiver.retainAll([]) + "," + emptyReceiver.length + "," + emptyReceiver);
    trace("" + emptyReceiver.retainAll(new SendableArray<number>()) + "," +
        emptyReceiver.length + "," + emptyReceiver);
    trace("" + emptyReceiver.retainAll(new Array<number>()) + "," + emptyReceiver.length + "," + emptyReceiver);
    trace("" + emptyReceiver.retainAll(new Array<number>(10)) + "," + emptyReceiver.length + "," + emptyReceiver);

    trace("=== retainAll repeating elements case ===");
    const repeatedElementsArray = new SendableArray<number>(1);
    trace("" + repeatedElementsArray.retainAll([1, 1]) + "," + repeatedElementsArray);
    const repeatedReceiverArray = new SendableArray<number>(1, 1, 2, 3);
    trace("" + repeatedReceiverArray.retainAll(new SendableArray<number>(1, 3, 3)) + "," + repeatedReceiverArray);

    trace("=== retainAll SameValueZero case ===");
    const sameValueZeroArray1 = new SendableArray<number>(NaN, 1);
    trace("" + sameValueZeroArray1.retainAll([NaN]) + "," + sameValueZeroArray1);
    const sameValueZeroArray2 = new SendableArray<number>(+0, 1);
    trace("" + sameValueZeroArray2.retainAll(new SendableArray<number>(-0)) + "," + sameValueZeroArray2);
    const sameValueZeroArray3 = new SendableArray<number>(-0, 1);
    trace("" + sameValueZeroArray3.retainAll([+0]) + "," + sameValueZeroArray3);
    const sameValueZeroArray4 = new SendableArray<number>(0, 1);
    trace("" + sameValueZeroArray4.retainAll(new SendableArray<number>(-0)) + "," + sameValueZeroArray4);
    const sameValueZeroArray5 = new SendableArray<number>(0, -0);
    trace("" + sameValueZeroArray5.retainAll(new SendableArray<number>(+0)) + "," + sameValueZeroArray5);

    trace("=== retainAll undefined/null case ===");
    const nullAndUndefinedArray1 = new SendableArray<null | undefined>(null, undefined);
    trace("" + nullAndUndefinedArray1.retainAll([undefined]) + "," + nullAndUndefinedArray1.length +
        "," + (nullAndUndefinedArray1[0] === undefined));
    const nullAndUndefinedArray2 = new SendableArray<null | undefined>(null, undefined);
    trace("" + nullAndUndefinedArray2.retainAll(new SendableArray<null | undefined>(null)) +
        "," + nullAndUndefinedArray2.length + "," + (nullAndUndefinedArray2[0] === null));

    trace("=== retainAll sparseArray case ===");
    const undefinedArray = new SendableArray<undefined>(undefined);
    trace("" + undefinedArray.retainAll(new Array<undefined>(1)) + "," + undefinedArray.length +
        "," + undefinedArray);
    const numberArray = new SendableArray<number>(1);
    trace("" + numberArray.retainAll(new Array<number>(1)) + "," + numberArray.length + "," + numberArray);
    const noProtoArray = new SendableArray<number>(1);
    Array.prototype[0] = 1;
    try {
        trace("" + noProtoArray.retainAll(new Array<number>(1)) + "," + noProtoArray.length + "," + noProtoArray);
    } finally {
        delete Array.prototype[0];
    }
    const sparseReceiver = new SendableArray<number | undefined>(1, 3, undefined);
    const sparseElements = new Array(3);
    sparseElements[1] = 3;
    trace("" + sparseReceiver.retainAll(sparseElements) + "," + sparseReceiver.length + "," + sparseReceiver);
    const getterElements = new Array<number>(1);
    Object.defineProperty(getterElements, 0, {
        get() {
            return 2;
        }
    });
    Object.defineProperty(getterElements, 10, {
        get() {
            return 11;
        }
    });
    const getterReceiver = new SendableArray<number>(1, 2, 3);
    trace("" + getterReceiver.retainAll(getterElements) + "," + getterReceiver.length + "," + getterReceiver);
    const getterEmptyElements = new Array<number>(0);
    Object.defineProperty(getterEmptyElements, 2, {
        get() {
            return 3;
        }
    }); // [, , 3]
    const getterReceiver2 = new SendableArray<number>(1, 2, 3);
    trace("" + getterReceiver2.retainAll(getterEmptyElements) + "," + getterReceiver2.length + "," + getterReceiver2);
    let sparseArray = new Array(0x4000);
    sparseArray[1050] = 3;
    sparseArray[2050] = 3;
    sparseArray[3050] = 1;
    const sparseReceiver2 = new SendableArray<number>(1, 2, 3);
    trace("" + sparseReceiver2.retainAll(sparseArray) + "," + sparseReceiver2.length + "," + sparseReceiver2);

    trace("=== retainAll obj case ===");
    const obj1 = new SuperClass(1);
    const obj2 = new SuperClass(1);
    const objArray1 = new SendableArray<SuperClass>(obj1);
    trace("" + objArray1.retainAll([obj1]) + "," + objArray1.length + "," + objArray1[0].num);
    const objArray2 = new SendableArray<SuperClass>(obj1);
    trace("" + objArray2.retainAll(new SendableArray<SuperClass>(obj2)) + "," + objArray2.length + "," + objArray2);
    const unshared = new SuperUnSharedClass(1);
    const objArray3 = new SendableArray<number>(1, 2);
    trace("" + objArray3.retainAll([unshared]) + "," + objArray3.length + "," + objArray3);

    trace("=== retainAll inherit case ===");
    const subSharedReceiver = new SubSharedClass();
    subSharedReceiver.push(1);
    subSharedReceiver.push(2);
    subSharedReceiver.push(3);
    const subSharedElements = new SubSharedClass();
    subSharedElements.push(1);
    subSharedElements.push(3);
    const subNormalElements = new SubNormalArray();
    subNormalElements.push(1);
    subNormalElements.push(3);
    trace("" + subSharedReceiver.retainAll(subNormalElements) + "," + subSharedReceiver);
    const subSharedReceiver2 = new SubSharedClass();
    subSharedReceiver2.push(1);
    subSharedReceiver2.push(2);
    subSharedReceiver2.push(3);
    trace("" + subSharedReceiver2.retainAll(subSharedElements) + "," + subSharedReceiver2);
    let sharedReceiver1 = new SendableArray<number>(1, 2, 3);
    trace("" + sharedReceiver1.retainAll(subNormalElements) + "," + sharedReceiver1);
    let sharedReceiver2 = new SendableArray<number>(1, 2, 3);
    trace("" + sharedReceiver2.retainAll(subSharedElements) + "," + sharedReceiver2);

    trace("=== retainAll immutable elements case ===");
    const immutableReceiver = new SendableArray<number>(1, 2);
    const normalElements = [2];
    const normalElementsBefore = "" + normalElements;
    trace("" + immutableReceiver.retainAll(normalElements) + "," + immutableReceiver +
        "," + (normalElements.length === 1) + "," + (normalElementsBefore === "" + normalElements));
    const sharedElements = new SendableArray<number>(2);
    const sharedElementsBefore = "" + sharedElements;
    trace("" + immutableReceiver.retainAll(sharedElements) + "," + immutableReceiver +
        "," + (sharedElements.length === 1) + "," + (sharedElementsBefore === "" + sharedElements));

    trace("=== retainAll predicate case ===");
    const predicateArray0 = new SendableArray<number>(1, 2, 3);
    const predicateResult0 = predicateArray0.retainAll((value: number) => {
        return false;
    });
    trace("" + predicateResult0 + "," + predicateArray0);
    const predicateArray1 = new SendableArray<number>(1, 2, 3);
    let predicateCalls = "";
    const predicateResult1 = predicateArray1.retainAll((value: number) => {
        predicateCalls += value + ";";
        return value >= 2;
    });
    trace("" + predicateResult1 + "," + predicateArray1 + "," + predicateCalls);
    const predicateArray1SingleArg = new SendableArray<number>(1, 2);
    let predicateSingleArgCalls = "";
    const predicateSingleArgResult = predicateArray1SingleArg.retainAll(function (value: number): boolean {
        predicateSingleArgCalls += arguments.length + ":" + value + ";";
        return true;
    });
    trace("" + predicateSingleArgResult + "," + predicateArray1SingleArg + "," + predicateSingleArgCalls);
    const predicateArray2 = new SendableArray<number>(1, 2);
    trace("" + predicateArray2.retainAll((value: number) => value > 0) + "," + predicateArray2);
    const predicateArray3 = new SendableArray<number>(1, 2);
    trace("" + predicateArray3.retainAll((value: number) => value > 3) + "," + predicateArray3.length +
        "," + predicateArray3);
    const predicateArray4 = new SendableArray<number>(1, 1, 2);
    trace("" + predicateArray4.retainAll((value: number) => value === 1) + "," + predicateArray4);
    const predicateArray5 = new SendableArray<number>(1, 2, 3);
    trace("" + predicateArray5.retainAll((value: number) => value === 2 ? "keep" : "") + "," + predicateArray5);
    const predicateArray6 = new SendableArray<number>(1, 2, 3);
    trace("" + predicateArray6.retainAll((value: number) => value === 2 ? 1 : 0) + "," + predicateArray6);
    const predicateArray7 = new SendableArray<number>(1, 2, 3);
    trace("" + predicateArray7.retainAll((value: number) => value === 2 ? {} : null) + "," + predicateArray7);
    const emptyPredicateArray = new SendableArray<number>();
    let emptyPredicateCalls = 0;
    trace("" + emptyPredicateArray.retainAll(() => {
        emptyPredicateCalls++;
        return true;
    }) + "," + emptyPredicateArray.length + "," + emptyPredicateCalls);
    const subPredicateReceiver = new SubSharedClass();
    subPredicateReceiver.push(1);
    subPredicateReceiver.push(2);
    subPredicateReceiver.push(3);
    trace("" + subPredicateReceiver.retainAll((value: number) => value !== 2) + "," + subPredicateReceiver);
    const predicateThrowArray = new SendableArray<number>(1, 2, 3);
    try {
        trace("" + predicateThrowArray.retainAll((value: number) => {
            if (value === 3) {
                throw "retainAll predicate error";
            }
            return value > 1;
        }));
    } catch (err) {
        trace("retainAll predicate throw failed. err: " + err + ", code: " + err.code +
            ", array: " + predicateThrowArray);
    }
    const predicateConcurrentArray = new SendableArray<number>(1, 2);
    try {
        trace("" + predicateConcurrentArray.retainAll((value: number) => {
            predicateConcurrentArray.includes(value);
            return true;
        }));
    } catch (err) {
        trace("retainAll predicate concurrent failed. err: " + err + ", code: " + err.code +
            ", array: " + predicateConcurrentArray);
    }
    trace("=== retainAll predicate repeat case ===");
    const repeatArray0 = new SendableArray<number>(1, 2, -3, 1);
    const repeatResult0 = repeatArray0.retainAll((value: number) => {
        return value > 0;
    });
    trace("" + repeatResult0 + "," + repeatArray0);

    trace("=== retainAll predicate receiver empty case ===");
    const emptyPredicateArray1 = new SendableArray<number>();
    let emptyPredicateCallCount = 0;
    const emptyPredicateResult1 = emptyPredicateArray1.retainAll((value: number) => {
        emptyPredicateCallCount++;
        return true;
    });
    trace("" + emptyPredicateResult1 + "," + emptyPredicateArray1 + "," + emptyPredicateCallCount);

    trace("=== retainAll receiver self test ===");
    const selfArray = new SendableArray<number>(1, 2);
    trace("" + selfArray.retainAll(selfArray) + "," + selfArray);
    const subSharedReceiver3 = new SubSharedClass();
    subSharedReceiver3.push(1);
    subSharedReceiver3.push(2);
    subSharedReceiver3.push(3);
    trace("" + subSharedReceiver3.retainAll(subSharedReceiver3) + "," + subSharedReceiver3);
    const retainAllConcurrentArray = new SendableArray<number>(1, 2);
    try {
        retainAllConcurrentArray.forEach((_value: number, _index: number, array: SendableArray<number>) => {
            array.retainAll(array);
        });
    } catch (err) {
        trace("retainAll self concurrent failed. err: " + err + ", code: " + err.code +
            ", array: " + retainAllConcurrentArray);
    }

    trace("=== retainAll exception case ===");
    try {
        trace("" + array1.retainAll({0: 1, length: 1}));
    } catch (err) {
        trace("retainAll arrayLike failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll());
    } catch (err) {
        trace("retainAll undefined failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll(undefined));
    } catch (err) {
        trace("retainAll undefined failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll(null));
    } catch (err) {
        trace("retainAll null failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll(new Uint8Array([1, 2])));
    } catch (err) {
        trace("retainAll typedArray failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll(new Set([1])));
    } catch (err) {
        trace("retainAll set failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll(new SendableSet([1])));
    } catch (err) {
        trace("retainAll sendableSet failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll({}));
    } catch (err) {
        trace("retainAll object failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll(1));
    } catch (err) {
        trace("retainAll primitive failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace("" + array1.retainAll(new Map([[1, 'one']]).entries()));
    } catch (err) {
        trace("retainAll iterator failed. err: " + err + ", code: " + err.code);
    }

    const unboundRetainAll = array1.retainAll;
    const boundRetainAll = unboundRetainAll.bind(new SuperUnSharedClass(1));
    try {
        trace("" + boundRetainAll([1]));
    } catch (err) {
        trace("retainAll bind failed. err: " + err + ", code: " + err.code);
    }
    try {
        trace("" + boundRetainAll((value: number) => value > 0));
    } catch (err) {
        trace("retainAll bind failed. err: " + err + ", code: " + err.code);
    }

    const throwErrorElements = new Array<number>(5);
    throwErrorElements[0] = 1;
    // throwErrorElements[1] is a hole.
    throwErrorElements[2] = 3;
    throwErrorElements[3] = 4;
    Object.defineProperty(throwErrorElements, 4, {
        get() {
            throw "getter error";
        }
    });
    const elementsThrowArray = new SendableArray<number>(1, 2, 3);
    try {
        trace("" + elementsThrowArray.retainAll(throwErrorElements) + "," +
            elementsThrowArray.length + "," + elementsThrowArray);
    } catch (err) {
        trace("retainAll element throw failed. err: " + err + ", code: " + err.code +
            ", array: " + elementsThrowArray);
    }

    const throwAfterCompactElements = new Array<number>(3);
    throwAfterCompactElements[0] = 1;
    let throwAfterCompactGetterCount = 0;
    Object.defineProperty(throwAfterCompactElements, 1, {
        get() {
            throwAfterCompactGetterCount++;
            if (throwAfterCompactGetterCount >= 2) {
                throw "getter error after compact";
            }
            return 9;
        }
    });
    throwAfterCompactElements[2] = 4;
    const throwAfterCompactArray = new SendableArray<number>(2, 1, 3);
    try {
        trace("" + throwAfterCompactArray.retainAll(throwAfterCompactElements) + "," +
            throwAfterCompactArray.length + "," + throwAfterCompactArray);
    } catch (err) {
        trace("retainAll element throw after compact failed. err: " + err + ", code: " + err.code +
            ", array: " + throwAfterCompactArray);
    }
}

function index() {
    trace("Start Test index")
    const array1 = new SendableArray<number>(5, 12, 8, 130, 44);
    const isLargeNumber = (element: number) => element > 13;
    trace("" + array1.findIndex(isLargeNumber)); // 3

}

class IndexClass {
    idx: number;
    constructor() {
        this.idx = 1;
    }
}

function fill() {
    trace("Start Test fill")
    const array1 = new SendableArray<number>(1, 2, 3, 4);
    array1.fill(0, 2, 4);
    trace(array1); // [1, 2, 0, 0]

    array1.fill(5, 1);
    trace(array1); // [1, 5, 5, 5]

    array1.fill(6);
    trace(array1) // [6, 6, 6, 6]

    array1.fill(1, true);
    trace(array1) // [6, 1, 1, 1]

    array1.fill(2, null);
    trace(array1) // [2, 2, 2, 2]

    array1.fill(3, undefined);
    trace(array1) // [3, 3, 3, 3]

    array1.fill(4, 1.5, 3.5);
    trace(array1) // [3, 4, 4, 4]

    array1.fill(5, "1.0", "3.5");
    trace(array1) // [3, 5, 5, 5]

    let superCs = new SuperClass();
    array1.fill(7, superCs, 4);
    trace(array1) // [7, 7, 7, 7]

    let idxCs = new IndexClass();
    array1.fill(8, idxCs, 4);
    trace(array1) // [8, 8, 8, 8]

    array1.fill(10, null, -1);
    trace(array1) // [10, 10, 10, 8]

    array1.fill(11, -3, -1);
    trace(array1) // [10, 11, 11, 11]

    array1.fill(11, -3, -0.1);
    trace(array1) // [10, 11, 11, 11]

    array1.fill(12, 3, 1);
    trace(array1) // [10, 11, 11, 11]
}

// remove
function pop() {
    trace("Start Test pop")
    const sharedArray = new SendableArray<number>(5, 12, 8, 130, 44, 10, 20, 30, 100, 50, 80, 90, 150, 200);
    let sharedArray2 = sharedArray.concat(sharedArray).concat(sharedArray).concat(sharedArray).concat(sharedArray);
    trace(sharedArray2.length);
    let len = sharedArray2.length;
    for (let idx = 0; idx < 10; ++idx) {
        sharedArray2.pop();
        trace(sharedArray2)
    }
    trace(sharedArray2.length);
}

// update
function randomUpdate() {
    trace("Start Test randomUpdate")
    const sharedArray = new SendableArray<number>(5, 12, 8, 130, 44);
    sharedArray[1] = 30
    trace(sharedArray[1]);
    try {
        sharedArray[null] = 30
    } catch (err) {
        trace("add element by index access failed. err: " + err + ", code: " + err.code);
    }

    try {
        sharedArray[undefined] = 30
    } catch (err) {
        trace("add element by index access failed. err: " + err + ", code: " + err.code);
    }

    try {
        sharedArray[2871622679] = 30
    } catch (err) {
        trace("add element by index access failed. err: " + err + ", code: " + err.code);
    }
}

//  get
function randomGet() {
    trace("Start Test randomGet")
    const sharedArray = new SendableArray<number>(5, 12, 8, 130, 44);
    sharedArray.at(0)
    trace(sharedArray);
}

// add
function randomAdd() {
    trace("Start Test randomAdd")
    const sharedArray = new SendableArray<number>(5, 12, 8);
    try {
        sharedArray[4000] = 7;
    } catch (err) {
        trace("add element by index access failed. err: " + err + ", code: " + err.code);
    }
}

function create(): void {
    trace("Start Test create")
    let arkTSTest: SendableArray<number> = new SendableArray<number>(5);
    let arkTSTest1: SendableArray<number> = new SendableArray<number>(1, 3, 5);
}

function from(): void {
    trace("Start Test from")
    trace(SendableArray.from<string>(['A', 'B', 'C']));
    try {
        trace(SendableArray.from<string>(['E', , 'M', 'P', 'T', 'Y']));
    } catch (err) {
        trace("Create from empty element list failed. err: " + err + ", code: " + err.code);
    }
    const source = new SendableArray<undefined>(undefined, undefined, 1);
    try {
        trace('Create from sendable undefined element list success. arr: ' + SendableArray.from<string>(source));
    } catch (err) {
        trace("Create from sendable undefined element list failed. err: " + err + ", code: " + err.code);
    }
    // trigger string cache
    SendableArray.from("hello");
    trace(SendableArray.from("hello"));
    try {
        trace(SendableArray.from.call({}, [1,2,3]))
    } catch (err) {
        trace("Create from sendable list failed without constructor functions. err: " + err + ", code: " + err.code);
    }
  
    let sArr = SendableArray.from<string>(['A', 'B', 'C'], (str: string) => 'S' + str);
    trace(sArr);
    let sArr1 = SendableArray.from<string>(sArr, (str: string) => 'S' + str);
    trace(sArr1);
  
    try {
        let sArr2 = SendableArray.from<string>(sArr, (str: string) =>{
            return new SuperUnSharedClass(1);
        });
        trace(sArr2);
    } catch (err) {
        trace("Create from sendable array. err: " + err + ", code: " + err.code);
    }
  
    try {
        let sArr2 = SendableArray.from<SuperClass>(sArr, (str: string) =>{
            return new SuperClass(1);
        });
        sArr2.forEach((element: SubClass) => trace(element.num)); // 5, 8, 44
    } catch (err) {
        trace("Create from sendable array. err: " + err + ", code: " + err.code);
    }
  
    let normalArr = new Array<number>(3,2,1,5);
    let sArr3 = SendableArray.from<number>(normalArr, (num: number) =>{
        normalArr.pop();
        return num += 1;
    });
    trace(sArr3)

    let normalArr1 = new Array<number>(3,2,1,5);
    let sArr4 = SendableArray.from<number>(normalArr1, (num: number) =>{
        if (num < 3) {
          normalArr1.push(num + 1);
        }  
  
        return num += 1;
    });
    trace(sArr4)

    let normalArr2 = new Array<string>("abcd","bcde","cdef","cfgh");
    let sArr5 = SendableArray.from<number>(normalArr2, (str: string) =>{
        if (str.length <= 4) {
            normalArr2.push(str + "cde");
        }  
  
        return str + "cde";
    });
    trace(sArr5)

    let obj = {
        0:1,
        1:3,
        2:5,
        length:3
    };
    let sArr6 = SendableArray.from<number>(obj, (value: number) =>{
        if (value < 4) {
            obj[obj.length] = value + 10;
            obj.length += 1;
        }  
  
        return value;
    });
    trace(sArr6)
}

function fromTemplate(): void {
  trace('Start Test fromTemplate');
  let artTSTest1: SendableArray<string> = SendableArray.from<Number, string>([1, 2, 3], (x: number) => '' + x);
  trace('artTSTest1: ' + artTSTest1);
  let arkTSTest2: SendableArray<string> = SendableArray.from<Number, string>([1, 2, 3], (item: number) => '' + item); // ["1", "Key", "3"]
  trace('arkTSTest2: ' + arkTSTest2);
}

// Regression test of issue 14366: SharedArray.from no longer rejects TypedArray /
// SharedTypedArray input with "Parameter error.TypedArray not support yet.".
// Such input goes through the standard iterator path. Every iterated element is a
// primitive number (bigint for BigInt64Array/BigUint64Array), which satisfies the
// sendable constraint, so the elements can be stored into shared collections.
function checkFromTypedArray(result: any, expected: any): void {
    assert_equal(result.length, expected.length);
    const expectedType: string = typeof expected[0];
    for (let i: number = 0; i < expected.length; i++) {
        assert_equal(result[i], expected[i]);
        assert_true(typeof result[i] === expectedType);
    }
    // Pushing into a SendableArray enforces the per-element sendable check at runtime.
    // This must succeed for every element produced by SharedArray.from.
    const shared: SendableArray<number> = new SendableArray<number>();
    for (const element of result) {
        assert_true(typeof element === expectedType);
        shared.push(element);
    }
    assert_equal(shared.length, expected.length);
}

function fromTypedArray(): void {
    // Typed arrays without mapFn: used to throw "TypedArray not support yet" before the fix.
    const cases: any[][] = [
        [Int8Array, [1, -2, 3]], [Uint8Array, [0, 128, 255]],
        [Uint8ClampedArray, [0, 42, 255]], [Int16Array, [1, -32768, 32767]],
        [Uint16Array, [0, 65535]], [Int32Array, [1, -2147483648, 2147483647]],
        [Uint32Array, [0, 4294967295]], [Float32Array, [1.5, -2.25, 3.125]],
        [Float64Array, [1.5, -2.25, 3.125]], [BigInt64Array, [1n, -2n, 3n]],
        [BigUint64Array, [0n, 18446744073709551615n]],
        [SendableInt8Array, [1, -2, 3]], [SendableUint8Array, [0, 128, 255]],
        [SendableUint8ClampedArray, [0, 42, 255]], [SendableInt16Array, [1, -32768, 32767]],
        [SendableUint16Array, [0, 65535]], [SendableInt32Array, [1, -2147483648, 2147483647]],
        [SendableUint32Array, [0, 4294967295]], [SendableFloat32Array, [1.5, -2.25, 3.125]],
        [SendableFloat64Array, [1.5, -2.25, 3.125]], [SendableBigInt64Array, [1n, -2n, 3n]],
        [SendableBigUint64Array, [0n, 1n]]
    ];
    cases.forEach((c: any[]) => checkFromTypedArray(SendableArray.from(new c[0](c[1])), c[1]));
    // A view with byteOffset iterates only its own elements; an empty typed array yields length 0.
    checkFromTypedArray(SendableArray.from(new Int32Array([1, 2, 3, 4]).subarray(1, 3)), [2, 3]);
    assert_equal(SendableArray.from(new Float64Array(0)).length, 0);
    // mapFn: mapped values and (value, index) parameters.
    checkFromTypedArray(SendableArray.from(new Int32Array([1, 2, 3]), (x: number) => x * 2), [2, 4, 6]);
    checkFromTypedArray(SendableArray.from(new Uint8Array([10, 20, 30]), (x: number, i: number) => i), [0, 1, 2]);
    // A non-sendable mapFn result is still rejected.
    try {
        SendableArray.from(new Int8Array([1, 2]), (x: number) => new SuperUnSharedClass(1));
        assert_unreachable();
    } catch (err) {
        assert_equal(err.code, 401);
    }
    // A custom Symbol.iterator is adopted instead of a buffer read.
    const custom: Int8Array = new Int8Array([1, 2, 3]);
    custom[Symbol.iterator] = function (): any {
        let produced: number = 0;
        return { next: function (): any { produced++; return { done: produced > 2, value: produced * 10 }; } };
    };
    checkFromTypedArray(SendableArray.from(custom), [10, 20]);
    // Live reads: a mutation of the shared source during conversion is visible to later reads.
    const mutated: SendableInt32Array = new SendableInt32Array([1, 2, 3, 4]);
    const live: SendableArray<number> = SendableArray.from<number>(mutated, (x: number): number => {
        if (x === 1) { mutated[3] = 999; }
        return x;
    });
    checkFromTypedArray(live, [1, 2, 3, 999]);
    // The produced array is a shared object and nests into other shared collections.
    const nested: SendableArray<number> = new SendableArray<number>(SendableArray.from(new Uint8Array([5, 6])));
    assert_equal(nested.length, 1);
}

function length(): void {
    trace("Start Test length")
    let array: SendableArray<number> = new SendableArray<number>(1, 3, 5);
    trace("Array length: " + array.length);
    array.length = 50;
    trace("Array length after changed: " + array.length);
}

function push(): void {
    trace("Start Test push")
    let array: SendableArray<number> = new SendableArray<number>(1, 3, 5);
    array.push(2, 4, 6);
    trace("Elements pushed: " + array);
    let array1 = new SendableArray<number>();
    array1.push(1);
    array1.push(2);
    array1.push(3);
    array1.push(7, 8, 9);
    trace("Elements pushed: " + array1);
}

function concat(): void {
    trace("Start Test concat")
    let array: SendableArray<number> = new SendableArray<number>(1, 3, 5);
    let arkTSToAppend: SendableArray<number> = new SendableArray<number>(2, 4, 6);
    let arkTSToAppend1: SendableArray<number> = new SendableArray<number>(100, 101, 102);

    trace(array.concat(arkTSToAppend)); // [1, 3, 5, 2, 4, 6]
    trace(array.concat(arkTSToAppend, arkTSToAppend1));
    trace(array.concat(200));
    trace(array.concat(201, 202));
    let arr: SendableArray<number> = array.concat(null);
    trace(arr);
    trace(arr[3]);
    trace(arr.length);
    let arr1: SendableArray<number> = array.concat(undefined);
    trace(arr1);
    trace(arr1[3]);
    trace(arr1.length);

    let nsArr = [1, , 4];
    let arr2: SendableArray<number> = array.concat(1, nsArr[1], 5);
    trace(arr2);
    trace(arr2.length);

    let arr3: SendableArray<number> = array.concat(1, arr1, 5, nsArr[1]);
    trace(arr3);
    trace(arr3.length);
}

function join(): void {
    trace("Start Test join")
    const elements = new SendableArray<string>('Fire', 'Air', 'Water');
    trace(elements.join());
    trace(elements.join(''));
    trace(elements.join('-'));
    trace(elements.join(null));
    trace(elements.join(undefined));

    const elements1 = new SendableArray<string>("123", "3445", "789");
    const elements2 = new SendableArray<SendableArray>();
    elements2.push(elements1);
    elements2.push(elements2);
  
    trace(elements2.join());
}

function shift() {
    trace("Start Test shift")
    const array1 = new SendableArray<number>(2, 4, 6);
    trace(array1.shift());
    trace(array1.length);

    const emptyArray = new SendableArray<number>();
    trace(emptyArray.shift());

    const array2 = new SendableArray<number>(2, 4, 6, 100, 50, 60, 70);
    let array3 = array2.concat(array2).concat(array2).concat(array2).concat(array2).concat(array2).concat(array2);
    trace(array3);
    trace(array3.length);
    let len = array3.length;
    for (let idx = 0; idx < 10; ++idx) {
        array3.shift();
        trace(array3);
    }
    trace(array3.length)
}

function unshift() {
    trace("Start Test unshift")
    const array = SendableArray.from<number>([1, 2, 3]);
    trace(array);
    trace(array.length);
    trace(array.unshift(4, 5));
    trace(array);
    trace(array.length);

    let arr2 = array.concat(array).concat(array).concat(array).concat(array).concat(array).concat(array);
    trace(arr2);
    trace(arr2.length);
    let arr3 = arr2.concat(arr2);
    trace(arr3);
    trace(arr3.length);
    trace(arr2.unshift(arr3));
    trace(arr2);
    trace(arr2.length);
    
}

function slice() {
    trace("Start Test slice")
    const animals = new SendableArray<string>('ant', 'bison', 'camel', 'duck', 'elephant');
    trace(animals.slice());
    trace(animals.slice(2));
    trace(animals.slice(2, 4));
    try {
        let a1 = animals.slice(1.5, 4);
        trace("slice(1.5, 4) element success");
        trace(a1);
    } catch (err) {
        trace("slice element failed. err: " + err + ", code: " + err.code);
    }

    try {
        let a2 = animals.slice(8, 4);
        trace("slice(8, 4) element success");
    } catch (err) {
        trace("slice element failed. err: " + err + ", code: " + err.code);
    }

    try {
        let a3 = animals.slice(8, 100);
        trace("slice(8, 100) element success");
    } catch (err) {
        trace("slice element failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace(animals.slice(null));
    } catch (err) {
        trace("slice element failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace(animals.slice(undefined));
    } catch (err) {
        trace("slice element failed. err: " + err + ", code: " + err.code);
    }
}

function sort() {
    trace("Start Test sort")
    const months = new SendableArray<string>('March', 'Jan', 'Feb', 'Dec');
    trace(months.sort());

    const array1 = [1, 30, 4, 21, 10000];
    trace(array1.sort());

    array1.sort((a: number, b: number) => a - b);
}

function indexOf() {
    trace("Start Test indexOf")
    const beasts = new SendableArray<string>('ant', 'bison', 'camel', 'duck', 'bison');
    trace(beasts.indexOf('bison')); // Expected: 1
    trace(beasts.indexOf('bison', 2)) // Expected: 4
    trace(beasts.indexOf('giraffe')) // Expected： -1
}

function forEach() {
  trace('Start Test forEach');
  const array = new SendableArray<string>('a', 'b', 'c');
  array.forEach((element: string) => trace(element)); // a <br/> b <br/>  c

  array.forEach((element: string, index: number, array: SendableArray<string>) =>
    trace(`a[${index}] = ${element}, ${array[index]}`),
  );
}

function map() {
    trace("Start Test map")
    const array = new SendableArray<number>(1, 4, 9, 16);
    trace(array.map<string>((x: number) => x + x));
}

function filter() {
    trace("Start Test filter")
    const words = new SendableArray<string>('spray', 'elite', 'exuberant', 'destruction', 'present');
    trace(words.filter((word: string) => word.length > 6))
    const array2 = new SendableArray<SuperClass>(
      new SubClass(5),
      new SuperClass(12),
      new SubClass(8),
      new SuperClass(130),
      new SubClass(44),
    );
    const result = array2.filter<SubClass>((value: SuperClass, index: number, obj: Array<SuperClass>) => value instanceof SubClass);
    result.forEach((element: SubClass) => trace(element.num)); // 5, 8, 44

    const words1 = new SendableArray<string>('spray', 'elite', 'exuberant', 'destruction', 'present');
    let words2 = words1.concat(words).concat(words).concat(words).concat(words).concat(words).concat(words).concat(words);
    trace(words2)
    trace(words2.filter((word: string) => word.length > 10))
}

function reduce() {
    trace("Start Test reduce")
    const array = new SendableArray<number>(1, 2, 3, 4);
    trace(array.reduce((acc: number, currValue: number) => acc + currValue)); // 10

    trace(array.reduce((acc: number, currValue: number) => acc + currValue, 10)); // 20

    trace(array.reduce<string>((acc: number, currValue: number) => "" + acc + " " + currValue, "10")); // 10, 1, 2, 3, 4
}

function f0() {
    const o1 = {
    };

    return o1;
}

const v2 = f0();
class C3 {
    constructor(a5,a6) {
        const v9 = new SendableArray();
        v9.splice(0,0, v2);
    }
}

function splice() {
    trace("Start Test splice")
    const array = new SendableArray<string>('Jan', 'March', 'April', 'June');
    trace(array.splice());
    trace(array);
    array.splice(1, 0, 'Feb', 'Oct');
    trace(array); // "Jan", "Feb", "Oct", "March", "April", "June"
    const removeArray = array.splice(4, 2, 'May');
    trace(array); // "Jan", "Feb", "Oct", "March", "May"
    trace(removeArray); // "April", "June"
    const removeArray1 = array.splice(2, 3);
    trace(array); // "Jan", "Feb"
    trace(removeArray1); // "Oct", "March", "May"

    const array2 = new SendableArray<SubClass>(
        new SubClass(5),
        new SubClass(32),
        new SubClass(8),
        new SubClass(130),
        new SubClass(44),
    );

    try {
        array2.splice(0, 0, new SuperUnSharedClass(48));
        trace("Add one element by splice api.");
    } catch (err) {
        trace("Add one element by splice api failed. err: " + err + ", code: " + err.code);
    }

    try {
        new C3();
        trace("Add one element by splice api.");
    } catch (err) {
        trace("Add one element by splice api failed. err: " + err + ", code: " + err.code);
    }
}

function staticCreate() {
    trace("Start Test staticCreate")
    const array = SendableArray.create<number>(10, 5);
    trace(array);
    try {
        const array = SendableArray.create<number>(5);
        trace("Create with without initialValue success.");
    } catch (err) {
        trace("Create with without initialValue failed. err: " + err + ", code: " + err.code);
    }
    try {
        const array = SendableArray.create<number>(-1, 5);
        trace("Create with negative length success.");
    } catch (err) {
        trace("Create with negative length failed. err: " + err + ", code: " + err.code);
    }
    try {
        const array = SendableArray.create<number>(13107200, 1); // 13107200: 12.5MB
        trace("Create huge sendableArrayWith initialValue success.");
    } catch (err) {
        trace("Create huge sendableArrayWith initialValue failed. err: " + err + ", code: " + err.code);
    }
    try {
        const array = SendableArray.create<number>(0x100000000, 5);
        trace("Create with exceed max length success.");
    } catch (err) {
        trace("Create with exceed max length failed. err: " + err + ", code: " + err.code);
    }
}

function readonlyLength() {
    trace("Start Test readonlyLength")
    const array = SendableArray.create<number>(10, 5);
    trace(array.length);
    array.length = 0;
    trace(array.length);
}

function shrinkTo() {
    trace("Start Test shrinkTo")
    const array = new SendableArray<number>(5, 5, 5, 5, 5, 5, 5, 5, 5, 5);
    trace(array.length);
    array.shrinkTo(array.length);
    trace("Shrink to array.length: " + array);
    array.shrinkTo(array.length + 1);
    trace("Shrink to array.length + 1: " + array);
    try {
        array.shrinkTo(-1);
        trace("Shrink to -1 success");
    } catch (err) {
        trace("Shrink to -1 fail. err: " + err + ", code: " + err.code);
    }
    try {
        array.shrinkTo(0x100000000);
        trace("Shrink to invalid 0x100000000 success");
    } catch (err) {
        trace("Shrink to invalid 0x100000000 fail. err: " + err + ", code: " + err.code);
    }    
    array.shrinkTo(1);
    trace(array.length);
    trace(array);

}

function extendTo() {
    trace("Start Test growTo")
    const array = SendableArray.create<number>(5, 5);
    trace(array.length);
    array.extendTo(array.length, 0);
    trace("ExtendTo to array.length: " + array);
    array.extendTo(array.length - 1, 0);
    trace("ExtendTo to array.length - 1: " + array);
    array.extendTo(0, 0);
    trace("ExtendTo to 0: " + array);
    try {
        array.extendTo(-1, 0);
        trace("ExtendTo to -1 success.");
    } catch (err) {
        trace("ExtendTo to -1 fail. err: " + err + ", code: " + err.code);
    }
    try {
        array.extendTo(0x100000000, 0);
        trace("ExtendTo to invalid 0x100000000 success.");
    } catch (err) {
        trace("ExtendTo to invalid 0x100000000 fail. err: " + err + ", code: " + err.code);
    }
    try {
        array.extendTo(8);
        trace("ExtendTo to 8 without initValue success.");
    } catch (err) {
        trace("ExtendTo to 8 without initValue fail. err: " + err + ", code: " + err.code);
    }
    array.extendTo(8, 11);
    trace(array.length);
    trace(array);
}

function indexAccess() {
    trace("Start Test indexAccess")
    const array = new SendableArray<number>(1, 3, 5, 7);
    trace("element1: " + array[1]);
    array[1] = 10
    trace("element1 assigned to 10: " + array[1]);
    try {
        array[10]
        trace("Index access read out of range success.");
    } catch (err) {
        trace("Index access read out of range failed. err: " + err + ", code: " + err.code);
    }
    try {
        array[100] = 10
        trace("Index access write out of range success.");
    } catch (err) {
        trace("Index access write out of range failed. err: " + err + ", code: " + err.code);
    }
    try {
        array.forEach((key: number, _: number, array: SendableArray) => {
          array[key + array.length];
        });
    } catch (err) {
        trace("read element while iterate array fail. err: " + err + ", errCode: " + err.code);
    }
    try {
        array.forEach((key: number, _: number, array: SendableArray) => {
          array[key + array.length] = 100;
        });
    } catch (err) {
        trace("write element while iterate array fail. err: " + err + ", errCode: " + err.code);
    }
}

function indexStringAccess() {
    trace("Start Test indexStringAccess")
    const array = new SendableArray<number>(1, 3, 5, 7);
    trace("String index element1: " + array["" + 1]);
    array["" + 1] = 10
    trace("String index element1 assigned to 10: " + array["" + 1]);
    try {
        array["" + 10]
        trace("String Index access read out of range success.");
    } catch (err) {
        trace("String Index access read out of range failed. err: " + err + ", code: " + err.code);
    }
    try {
        array["" + 100] = 10
        trace("String Index access write out of range success.");
    } catch (err) {
        trace("String Index access write out of range failed. err: " + err + ", code: " + err.code);
    }
    try {
        array.forEach((key: number, _: number, array: SendableArray) => {
          array['' + key + array.length];
        });
    } catch (err) {
        trace("String index read element while iterate array fail. err: " + err + ", errCode: " + err.code);
    }
    try {
        array.forEach((key: number, _: number, array: SendableArray) => {
          array['' + key + array.length] = 100;
        });
    } catch (err) {
        trace("String index write element while iterate array fail. err: " + err + ", errCode: " + err.code);
    }
}

function testForIC(index: number) {
    const array = new SendableArray<number>(1, 3, 5, 7);
    try {
        const element = array[index < 80 ? 1 : 10];
        if (index == 1) {
            trace("[IC] Index access read in range success. array: " + element);
        }
    } catch (err) {
        if (index == 99) {
            trace("[IC] Index access read out of range failed. err: " + err + ", code: " + err.code);
        }
    }
    try {
        array[index < 80 ? 1 : 100] = 10
        if (index == 1) {
            trace("[IC] Index access write in range success.");
        }
    } catch (err) {
        if (index == 99) {
            trace("[IC] Index access write out of range failed. err: " + err + ", code: " + err.code);
        }
    }
    try {
        array.length = index < 80 ? 1 : 100;
        if (index == 1) {
            trace("[IC] assign readonly length no error.");
        }
    } catch (err) {
        if (index == 99) {
            trace("[IC] assign readonly length fail. err: " + err + ", code: " + err.code);
        }
    }
}

function testStringForIC(index: number) {
    const array = new SendableArray<number>(1, 3, 5, 7);
    try {
        const element = array["" + index < 80 ? 1 : 10];
        if (index == 1) {
            trace("[IC] String Index access read in range success. array: " + element);
        }
    } catch (err) {
        if (index == 99) {
            trace("[IC] String Index access read out of range failed. err: " + err + ", code: " + err.code);
        }
    }
    try {
        array["" + (index < 80 ? 1 : 100)] = 10
        if (index == 1) {
            trace("[IC] String Index access write in range success.");
        }
    } catch (err) {
        if (index == 99) {
            trace("[IC] String Index access write out of range failed. err: " + err + ", code: " + err.code);
        }
    }
}

function frozenTest(array: SendableArray) {
  try {
    array.notExistProp = 1;
  } catch (err) {
    trace('Add prop to array failed. err: ' + err);
  }
  try {
    Object.defineProperty(array, 'defineNotExistProp', { value: 321, writable: false });
  } catch (err) {
    trace('defineNotExistProp to array failed. err: ' + err);
  }
  try {
    array.at = 1;
  } catch (err) {
    trace('Update function [at] failed. err: ' + err);
  }
  try {
    Object.defineProperty(array, 'at', { value: 321, writable: false });
  } catch (err) {
    trace('Update function [at] by defineProperty failed. err: ' + err);
  }
  array.push(111);
}

function arrayFrozenTest() {
    trace("Start Test arrayFrozenTest")
    let arr1 = new SendableArray<string>('ARK');
    trace("arrayFrozenTest [new] single string. arr: " + arr1);
    frozenTest(arr1);
    arr1 = new SendableArray<string>('A', 'R', 'K');
    trace("arrayFrozenTest [new]. arr: " + arr1);
    frozenTest(arr1);
    arr1 = SendableArray.from<string>(['A', 'R', 'K']);
    trace("arrayFrozenTest static [from]. arr: " + arr1);
    frozenTest(arr1);
    arr1 = SendableArray.create<string>(3, 'A');
    trace("arrayFrozenTest static [create]. arr: " + arr1);
    frozenTest(arr1);
}

function sharedArrayFrozenTest() {
    trace("Start Test sharedArrayFrozenTest")
    let arr1 = new SubSharedClass();
    arr1.push("A");
    arr1.push("R");
    arr1.push("K");
    trace("sharedArrayFrozenTest [new]. arr: " + arr1);
    frozenTest(arr1);
}

function increaseArray() {
    trace("Start Test extendSharedTest")
    let sub = new SubSharedClass();
    for (let idx: number = 0; idx < 1200; idx++) {
        sub.push(idx + 10);
    }
    trace("Push: " + sub);
}

function arrayFromSet(){
  trace('Start Test arrayFromSet');
  const set = new Set(['foo', 'bar', 'baz', 'foo']);
  const sharedSet = new SendableSet(['foo', 'bar', 'baz', 'foo']);
  trace('Create from normal set: ' + SendableArray.from(set));
  trace('Create from shared set: ' + SendableArray.from(set));
}

function arrayFromNormalMap() {
    trace("Start Test arrayFromNormalMap")
    const map = new Map([
        [1, 2],
        [2, 4],
        [4, 8],
      ]);
      Array.from(map);
      // [[1, 2], [2, 4], [4, 8]]
      
      const mapper = new Map([
        ["1", "a"],
        ["2", "b"],
      ]);
      Array.from(mapper.values());
      // ['a', 'b'];
      
      Array.from(mapper.keys());
      // ['1', '2'];
}

function arrayFromSendableMap() {
  trace('Start test arrayFromSendableMap');
  const map = new SendableMap([
    [1, 2],
    [2, 4],
    [4, 8],
  ]);
  try {
    trace('create from sharedMap: ' + SendableArray.from(map));
  } catch (err) {
    trace('create from sharedMap with non-sendable array failed. err: ' + err + ', code: ' + err.code);
  }
  // [[1, 2], [2, 4], [4, 8]]

  const mapper = new SendableMap([SendableArray.from(['1', 'a']), SendableArray.from(['2', 'b'])]);
  trace('create from sharedMapper.values(): ' + SendableArray.from(mapper.values()));
  // ['a', 'b'];

  trace('create from sharedMapper.values(): ' + SendableArray.from(mapper.keys()));
  // ['1', '2'];
}

function arrayFromNotArray() {
    trace("Start test arrayFromNotArray")
    function NotArray(len: number) {
        trace("NotArray called with length " + len);
    }

    try {
        trace('Create array from notArray: ' + SendableArray.from.call(NotArray, new Set(['foo', 'bar', 'baz'])));
    } catch (err) {
        trace("Create array from notArray failed. err: " + err + ", code: " + err.code);
    }
}

function derivedSlice() {
    trace("Start Test derivedSlice")
    let animals = new SubSharedClass();
    animals.push('ant');
    animals.push('bison');
    animals.push('camel');
    animals.push('duck');
    animals.push('elephant');
    trace("instanceOf slice result: " + (animals.slice() instanceof SubSharedClass));
}

function derivedSort() {
    trace("Start Test derivedSort")
    let months = new SubSharedClass();
    months.push('March')
    months.push('Jan')
    months.push('Feb')
    months.push('Dec')

    const sortedMonth = months.sort();
    trace("instanceOf derived sort result: " + (sortedMonth instanceof SubSharedClass));
}

function derivedForEach() {
  trace('Start Test derivedForEach');
  let array = new SubSharedClass();
  array.push('March');
  array.push('Jan');
  array.push('Feb');
  array.push('Dec');
  array.forEach((element: string, index: number, array: SendableArray<string>) =>
    trace(`a[${index}] = ${element}, ${array instanceof SubSharedClass}`),
  );
}

function derivedMap() {
    trace("Start derivedMap")
    let array = new SubSharedClass();
    array.push(1);
    array.push(4);
    array.push(9);
    array.push(16);
    trace("instanceOf derived map result: " + (array.map<string>((x: number) => x + x + "") instanceof SubSharedClass));
}

function derivedFill() {
    trace("Start Test derivedFill")
    let array = new SubSharedClass();
    array.push(1);
    array.push(2);
    array.push(3);
    array.push(4);
    const filledArray = array.fill(0, 2, 4);
    trace(array); // [1, 2, 0, 0]
    trace("instanceOf derived fill result: " + (filledArray instanceof SubSharedClass));
}

function readOutOfRange() {
    trace("Start Test array read out of range")
    const array = new SendableArray<number>(1, 3, 5, 7);
    trace("array[0]: " + array[0]);
    try {
        let value = array[9];
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array['0'];
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array[0.0];
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array[1.5]
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array[undefined]
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array[null]
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array[Symbol.toStringTag]
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array[false]
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }

    try {
        let value = array[true]
        trace("read out of range success " + value);
    } catch (err) {
        trace("read out of range failed. err: " + err + ", code: " + err.code);
    }
}

function forOf() {
    trace("Start Test array for of")
    const array = new SendableArray<number>(1, 3, 5, 7);
    for(const num of array){
        trace(num);
    }
}

function sharedArrayConstructorTest(){
    let from_arr  = [1,2,3];
    let s_arr = new SendableArray<number>(...from_arr); // output [1,2,3]
    trace(("SendableArray ...from_arr: " + s_arr));
    let s_arr1 = new SendableArray<number>(0, ...from_arr); // output [1,2,3]
    trace(("SendableArray ...from_arr1: " + s_arr1));
    try {
        trace("Create from SendableArray with non-sendable array error: " + new SendableArray(from_arr));
    } catch (err) {
        trace("Create from SendableArray with non-sendable array error failed. err: " + err + ", code: " + err.code);
    }
}

function fromArrayConstructorTest(): void {
    trace("Start Test fromArrayConstructorTest")
    const array1 = new SendableArray<string>('a', 'b', 'c');
    const iterator = array1.values();
    trace(SendableArray.from<string>(iterator));
}

function DefinePropertyTest() {
    trace("Start Test DefinePropertyTest")
    let array = new SendableArray<string>('ARK');
    try {
        Object.defineProperty(array, '0', {writable: true, configurable: true, enumerable: true, value: "321"});
        trace('defineProperty to array success');
    } catch (err) {
        trace('defineProperty to array failed. err: ' + err);
    }

    try {
        Object.defineProperty(array, '1200', {writable: true, configurable: true, enumerable: true, value: "321"});
        trace('defineProperty to array success');
    } catch (err) {
        trace('defineProperty to array failed. err: ' + err);
    }

    try {
        Object.defineProperty(array, 0, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace('defineProperty to array success');
    } catch (err) {
        trace('defineProperty to array failed. err: ' + err);
    }

    try {
        Object.defineProperty(array, 1200, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace('defineProperty to array success');
    } catch (err) {
        trace('defineProperty to array failed. err: ' + err);
    }

    try {
        Object.defineProperty(array, 2871622679, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace('defineProperty to array success');
    } catch (err) {
        trace('defineProperty to array failed. err: ' + err);
    }
    try {
        Object.defineProperty(array, 0.0, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace('defineProperty to array success ' + array[0.0]);
    } catch (err) {
        trace("defineProperty to array failed. err: " + err + ", code: " + err.code);
    }

    try {
        Object.defineProperty(array, 1.5, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace('defineProperty to array success ' + array[1.5]);
    } catch (err) {
        trace("defineProperty to array failed. err: " + err + ", code: " + err.code);
    }

    try {
        Object.defineProperty(array, undefined, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace("defineProperty to array success " + array[undefined]);
    } catch (err) {
        trace("defineProperty to array failed. err: " + err + ", code: " + err.code);
    }

    try {
        Object.defineProperty(array, null, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace("defineProperty to array success " + array[null]);
    } catch (err) {
        trace("defineProperty to array failed. err: " + err + ", code: " + err.code);
    }

    try {
        Object.defineProperty(array, Symbol.toStringTag, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace("defineProperty to array success " + array[Symbol.toStringTag]);
    } catch (err) {
        trace("defineProperty to array failed. err: " + err + ", code: " + err.code);
    }

    try {
        Object.defineProperty(array, true, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace("defineProperty to array success " + array[null]);
    } catch (err) {
        trace("defineProperty to array failed. err: " + err + ", code: " + err.code);
    }

    try {
        Object.defineProperty(array, false, {writable: true, configurable: true, enumerable: true, value: "321"});
        trace("defineProperty to array success " + array[Symbol.toStringTag]);
    } catch (err) {
        trace("defineProperty to array failed. err: " + err + ", code: " + err.code);
    }
}

function isEven(num) {
    return num % 2 === 0;
}

function SomeTest(): void {
    trace("Start Test SomeTest")
    const numbers = new SendableArray<number>(1, 2, 3, 4, 5);

    const hasEvenNumber = numbers.some(isEven); // 1: Whether there are even numbers in the array
    trace(hasEvenNumber); // should be true

    const hasNegativeNumber = numbers.some(num => num < 0); // 2:  Whether there are negative numbers in the array
    trace(hasNegativeNumber); // should be false

    let nsArr = [1, , 3];
    const numbers1 = new SendableArray<number>(nsArr[1], 2, 3, 4, 5);
    trace(numbers1.some(num => num < 0)); // should be false
    trace(numbers1.some(num => num < 0 || num === undefined)); // should be true
    trace(numbers1.some(num => num)); // should be true

    const numbers2 = new SendableArray<number>(null, undefined, 3, 4, 5);
    trace(numbers2.some(num => num < 0)); // should be false
    trace(numbers2.some(num => num < 0 || num === undefined)); // should be true
    trace(numbers2.some(num => num)); // should be true
}

function EveryTest(): void {
    trace("Start Test EveryTest")
    const numbers = new SendableArray<number>(1, 2, 3, 4, 5);

    const allPositive = numbers.every((num) => num > 0); // Check that all elements in the array are greater than 0
    trace(allPositive); // should be true

    const allEven = numbers.every((num) => num % 2 === 0); // Check if all the elements in the array are even
    trace(allEven); // should be false

    let nsArr = [1, , 3, 5];
    const numbers1 = new SendableArray<number>(nsArr[0], nsArr[1], undefined, 4, 5);
    const allPositive1 = numbers1.every((num) => num > 0);
    trace(allPositive1); // should be false

    const allPositive2 = numbers1.every((num) => num > 0 || num == undefined);
    trace(allPositive2); // should be true
}

function isArrayTest() {
  // print true
  trace("Start Test isArrayTest")
  trace(SendableArray.isArray(new SendableArray()));
  trace(SendableArray.isArray(new SendableArray('a', 'b', 'c', 'd')));
  trace(SendableArray.isArray(new SendableArray(3)));
  trace(SendableArray.isArray(SendableArray.prototype));

  // print false
  trace(SendableArray.isArray([]));
  trace(SendableArray.isArray([1]));
  trace(SendableArray.isArray());
  trace(SendableArray.isArray({}));
  trace(SendableArray.isArray(null));
  trace(SendableArray.isArray(undefined));
  trace(SendableArray.isArray(17));
  trace(SendableArray.isArray('SendableArray'));
  trace(SendableArray.isArray(true));
  trace(SendableArray.isArray(false));
  trace(SendableArray.isArray(new SendableUint8Array(32)));
}

function lastIndexOfTest() {
  trace("Start Test lastIndexOf")
  let arr = SendableArray.from([1, 2, 3, 4, 2, 5]);
  trace(arr.lastIndexOf(2));

  trace(arr.lastIndexOf(1));
  trace(arr.lastIndexOf(5));
  trace(arr.lastIndexOf(6));

  let emptyArr = SendableArray.from([]);
  trace(emptyArr.lastIndexOf(1));

  let arrWithNaN = SendableArray.from([1, 2, NaN, 4, NaN]);
  trace(arrWithNaN.lastIndexOf(NaN));

  let arrWithUndefined = SendableArray.from([1, 2, undefined, 4]);
  trace(arrWithUndefined.lastIndexOf(undefined));
}

function ofTest() {
    trace("Start Test ofTest")
    let arr = SendableArray.of(1, 2, 3, 4, 2, 5);
    trace(arr);

    arr = SendableArray.of();
    trace(arr);
  
    arr = SendableArray.of.call({}, 1,2,3,4,5);
    trace(arr);

    try {
        arr = SendableArray.of([1,2,3,4,5]);
    } catch (err) {
        trace("Create SendableArray failed. err: " + err + ", code: " + err.code);
    }

    try {
        arr = SendableArray.of.call(Array, 1,2,3,4,5);
    } catch (err) {
        trace("Create SendableArray failed. err: " + err + ", code: " + err.code);
    }
}

function copyWithinTest() {
    trace("Start Test copyWithin")
    let arr = new SendableArray(1, 2, 3, 4, 2, 5);
    trace(arr);

    try {
        arr.copyWithin();
    } catch (err) {
        trace("copyWithin SendableArray failed. err: " + err + ", code: " + err.code);
    }

    arr.copyWithin(1);
    trace(arr);
  
    arr.copyWithin(2, 3);
    trace(arr);

    arr.copyWithin(3, -4, -2);
    trace(arr);

    arr.copyWithin(2, -3, -4);
    trace(arr);

    arr.copyWithin(4, 2, 1);
    trace(arr);
}

function findLast() {
    trace("Start Test findLast")
    const array1 = new SendableArray<number>(5, 12, 8, 130, 44);

    const found = array1.findLast((element: number) => element > 100);
    trace("" + found); // 130

    const found2 = array1.findLast((element: number) => element > 200);
    trace("" + found2); // undefined

    try {
        const found3 = array1.findLast(130);
        trace("" + found3);
    } catch (err) {
        trace("findLast failed. err: " + err + ", code: " + err.code);
    }

    const array2 = new SendableArray<SuperClass>(
      new SubClass(5),
      new SubClass(32),
      new SubClass(8),
      new SubClass(130),
      new SubClass(44),
    );
    const result: SubClass | undefined = array2.findLast<SubClass>(
      (value: SuperClass, index: number, obj: SendableArray<SuperClass>) => value instanceof SubClass,
    );
    trace(result.strProp); // 44
}

function findLastIndex() {
    trace("Start Test findLastIndex")
    const array1 = new SendableArray<number>(5, 12, 8, 130, 44);

    try {
        const found3 = array1.findLastIndex(130);
        trace("" + found3);
    } catch (err) {
        trace("findLastIndex failed. err: " + err + ", code: " + err.code);
    }

    const found = array1.findLastIndex((element: number) => element > 100);
    trace("find index1: " + found); // 3

    const found2 = array1.findLastIndex((element: number) => element > 200);
    trace("find index2: " + found2); // -1

    const array2 = new SendableArray<SuperClass>(
      new SubClass(5),
      new SubClass(32),
      new SubClass(8),
      new SubClass(130),
      new SubClass(44),
    );
    const result: SubClass | undefined = array2.findLastIndex<SubClass>(
      (value: SuperClass, index: number, obj: SendableArray<SuperClass>) => value instanceof SubClass,
    );
    trace(result); // index is 4
}

function reduceRight() {
    trace("Start Test reduceRight")
    const array = new SendableArray<number>(1, 2, 3, 4);
    trace(array.reduceRight((acc: number, currValue: number) => acc + currValue)); // 10

    trace(array.reduceRight((acc: number, currValue: number) => acc + currValue, 10)); // 20

    trace(array.reduceRight<string>((acc: number, currValue: number) => "" + acc + " " + currValue, "10")); // 10, 4, 3, 2, 1

    const array1 = new SendableArray<number>(1, 2, 3, 4);
    trace(array1.reduceRight((acc: number, currValue: number) => acc + currValue, undefined));

    const array2 = new SendableArray<number>();
    trace(array2.reduceRight((acc: number, currValue: number) => acc + currValue, 1));
    trace(array2.reduceRight((acc: number, currValue: number) => acc + currValue, undefined));

    try {
       trace(array2.reduceRight((acc: number, currValue: number) => acc + currValue));
    } catch (err) {
       trace("reduceRight failed. err: " + err + ", code: " + err.code);
    }

    try {
        trace(array2.reduceRight(1, 1));
    } catch (err) {
        trace("reduceRight failed. err: " + err + ", code: " + err.code);
    }
}

function reverse() {
    trace("Start Test reverse")
    const array1 = new SendableArray<number>(1, 2, 3, 4);
    trace(array1.reverse());
	trace(array1);

	const array2 = new SendableArray<number>("one", "two", "three");
    trace(array2.reverse());
	trace(array2);
}

function toStringTest() {
    trace("Start Test toString")
    const array1 = new SendableArray<number>(1, 2, 3, 4);
    trace(array1.toString());

	const array2 = new SendableArray<string>("one", "two", "three");
    trace(array2.toString());

	const array3 = new SendableArray<number>(null, undefined, 3, 4, 5);
	trace(array3.toString());
}

function toLocaleStringTest() {
    trace("Start Test toLocaleString")
    const array1 = new SendableArray<number>(1, 2, 3, 4);
    trace(array1.toLocaleString());

	const array2 = new SendableArray<string>("one", "two", "three");
    trace(array2.toLocaleString());

	const array3 = new SendableArray<number>(null, undefined, 3, 4, 5);
	trace(array3.toLocaleString());

    const array4 = new SendableArray(1000, 2000, 3000, 4000, 5000);
    trace(array4.toLocaleString('de-DE'));
    trace(array4.toLocaleString('fr-FR'));

    const array5 = new SendableArray<number>(123456.789, 2000.00);
    trace(array5.toLocaleString('en-US', {style: 'currency', currency: 'USD'}));
    trace(array5.toLocaleString('de-DE', {style: 'currency', currency: 'USD'}));

    let array6 = new SendableArray<number>(123456.789, 2000.00);
    let array7 = new SendableArray<number>(3, 4, 5);
    array6.push(array7);
    trace(array6.toLocaleString('de-DE', {style: 'currency', currency: 'USD'}));
}

class SubSendableArray<T> extends SendableArray<T> {
    desc: string = "I'am SubSendableSet";
    constructor(entries: T[]) {
        'use sendable';
        super(...entries);
    }
}

function subSendableArrayTest() {
    trace("Start Test subSendableArrayTest")

    try {
        const tmpArr = new SubSendableArray<number>(5, 12, 8, 130, 44);
        trace("create SubSendableArray success " + tmpArr.length);
    } catch (err) {
        trace("create SubSendableArray failed. err: " + err + ", code: " + err.code);
    }

    const array1 = new SubSendableArray<number>([5, 12, 8, 130, 44]);
    let index = 1;
    trace(`An index of ${index} returns ${array1.at(index)}`);

    index = 2871622679;
    trace(`An index of 2871622679 returns ${array1.at(index)}`);

    trace("" + array1.includes(2));
    const found = array1.find((element: number) => element > 10);

    trace("" + found);
    let iterator = array1.values();
    for (const value of iterator) {
        trace("" + value);
    }

    iterator = array1.keys();
    for (const key of iterator) {
        trace("" + key);
    }

    try {
        trace("" + array1.findIndex(array1.length - 1));
    } catch (err) {
        trace("findIndex failed. err: " + err + ", code: " + err.code);
    }

    array1.fill(0, 2, 4);
    trace(array1);

    array1.pop();
    trace(array1.length);

    array1.push(10);

    trace(array1.join());

    try {
        let a1 = array1.slice(1.5, 4);
        trace("slice(1.5, 4) element success");
        trace(a1);
    } catch (err) {
        trace("slice element failed. err: " + err + ", code: " + err.code);
    }
}

 function allApiTest() {
    let array = new SendableArray<number>(1, 2, 3, 4);
    array.__proto__["slice"]();
    trace(array.__proto__["at"](1));
    const iterator = array.__proto__["entries"]();
    for (const [key, value] of iterator) {
        trace("" + key + "," + value);
    }
    trace(array.__proto__["fill"](1));
    trace(array.__proto__["filter"]((element: number) => element > 10));
    trace(array.__proto__["find"]((element: number) => element > 10));
    trace(array.__proto__["findIndex"]((element: number) => element > 13));
    trace(array.__proto__["forEach"]((element: number) => print(element)));
    trace(array.__proto__["includes"](1));
    trace(array.__proto__["containsAll"]([]));
    trace(array.__proto__["retainAll"]([]));
    trace(array.__proto__["retainAll"]((element: number) => element > 10));
    trace(array.__proto__["indexOf"](1));
    trace(array.__proto__["join"]());
    trace(array.__proto__["keys"]());
    trace(array.__proto__["map"]<string>((x: number) => x + x));
    trace(array.__proto__["pop"]());
    try {
        array.__proto__["reduce"]((acc: number, currValue: number) => acc + currValue);
    } catch {
        trace("__proto__ call reduce error");
    }
    try {
        array.__proto__["shift"]();
    } catch {
        trace("__proto__ call shift error");
    }
    trace(array.__proto__["sort"]());
    trace(array.__proto__["toString"]());
    trace(array.__proto__["toLocaleString"]());
    trace(array.__proto__["unshift"]());
    trace(array.__proto__["values"]());
    trace(array.__proto__["shrinkTo"](2));
    try {
        array.__proto__["extendTo"](6, 0);
    } catch {
        trace("__proto__ call extendTo error")
    }

    try {
        array.__proto__["splice"](1, 0, 5, 7);
    } catch {
        trace("__proto__ call splice error")
    }
    trace(array.__proto__["every"]((element: number) => element > 10));
    trace(array.__proto__["some"]((element: number) => element > 10));
    trace(array.__proto__["lastIndexOf"]((element: number) => element > 10));
    trace(array.__proto__["copyWithin"](1));
    trace(array.__proto__["reduceRight"]((acc: number, currValue: number) => acc + currValue, undefined));
    trace(array.__proto__["reverse"]());
    trace(array.__proto__["findLast"]((element: number) => element > 10));
    trace(array.__proto__["findLastIndex"]((element: number) => element > 10));
    trace(array.__proto__["concat"](array));
    trace(array.__proto__["push"](1));
}

at()

entries()

keys()

values()

find();

includes();

containsAll();
retainAll();

index();

fill();

pop();

randomUpdate();

randomGet();

randomAdd();
create();
from();
fromTypedArray();
fromTemplate();
length();
push();
concat();
join()
shift()
unshift()
slice()
sort()
indexOf()
forEach()
map()
filter()
reduce()
splice()
staticCreate()
readonlyLength()
shrinkTo()
extendTo()
indexAccess()
indexStringAccess()
trace("Start Test testForIC")
for (let index: number = 0; index < 100; index++) {
    testForIC(index)
}

trace("Start Test testStringForIC")
for (let index: number = 0; index < 100; index++) {
    testStringForIC(index)
}

arrayFrozenTest()
sharedArrayFrozenTest()
arrayFromSet()
arrayFromNormalMap()
arrayFromSendableMap();
arrayFromNotArray();

derivedSlice();
derivedSort();
derivedForEach();
derivedMap()
derivedFill()
readOutOfRange()
forOf();
sharedArrayConstructorTest()
fromArrayConstructorTest()
DefinePropertyTest()

SomeTest()
EveryTest()
isArrayTest();
lastIndexOfTest();
ofTest();
copyWithinTest();

findLast();
findLastIndex();
reduceRight();
reverse();

toStringTest();
toLocaleStringTest();
subSendableArrayTest();
allApiTest();
assert_trace([
  "Start Test at",
  "An index of 2 returns 8",
  "An index of -2 returns 130",
  "An index of 200 returns undefined",
  "An index of null returns 5",
  "An index of undefined returns 5",
  "An index of undefined returns 12",
  "An index of undefined returns 5",
  "An index of 2871622679 returns undefined",
  "Start Test entries",
  "0,a",
  "1,b",
  "2,c",
  "Start Test keys",
  "0",
  "1",
  "2",
  "Start Test values",
  "a",
  "b",
  "c",
  "Start Test find",
  "12",
  "5",
  "Start Test includes",
  "true",
  "true",
  "false",
  "Start Test containsAll",
  "=== Common usage case ===",
  "true",
  "true",
  "true",
  "false",
  "false",
  "false",
  "false",
  "true",
  "true",
  "true",
  "true",
  "=== empty elements case ===",
  "true",
  "true",
  "=== empty receiver case ===",
  "false",
  "false",
  "true",
  "true",
  "true",
  "true",
  "=== repeating elements case ===",
  "true",
  "true",
  "=== NAN/+0/-0 case ===",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "false",
  "false",
  "true",
  "true",
  "true",
  "true",
  "=== string case ===",
  "false",
  "false",
  "=== prototype modify case ===",
  "true",
  "true",
  "false",
  "true",
  "true",
  "=== accessor elements case ===",
  "true",
  "true",
  "true",
  "true",
  "=== sparseArray case ===",
  "true",
  "true",
  "true",
  "true",
  "true",
  "=== undefined/null case ===",
  "true,true",
  "true,true",
  "false,false",
  "false,false",
  "=== obj case ===",
  "true",
  "true",
  "false",
  "false",
  "false",
  "=== inherit case start ===",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "=== immutableArray case ===",
  "true,true,true",
  "true,true,true",
  "true,true,true",
  "=== receiver self test ===",
  "true",
  "true",
  "=== concurrent case ===",
  "containsAll self concurrent failed. err: BusinessError: Concurrent modification exception, code: 10200201",
  "true",
  "true",
  "=== exception case ===",
  "containsAll arrayLike failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll undefined failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll undefined failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll null failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll typedArray failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll set failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll sendableSet failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll object failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll primitive failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll iterator failed. err: BusinessError: Parameter error.Only accept Array or SendableArray., code: 401",
  "containsAll bind failed. err: BusinessError: The containsAll method cannot be bound., code: 10200011",
  "Start Test retainAll",
  "=== retainAll common usage case ===",
  "false,1,2,3",
  "false,1,2,3",
  "true,1,3",
  "true,3,1",
  "true,0,",
  "true,0,",
  "=== retainAll empty case ===",
  "true,0,",
  "true,0,",
  "true,0,",
  "false,0,",
  "false,0,",
  "false,0,",
  "false,0,",
  "false,0,",
  "false,0,",
  "=== retainAll repeating elements case ===",
  "false,1",
  "true,1,1,3",
  "=== retainAll SameValueZero case ===",
  "true,NaN",
  "true,0",
  "true,0",
  "true,0",
  "false,0,0",
  "=== retainAll undefined/null case ===",
  "true,1,true",
  "true,1,true",
  "=== retainAll sparseArray case ===",
  "true,0,",
  "true,0,",
  "true,0,",
  "true,1,3",
  "true,1,2",
  "true,1,3",
  "true,2,1,3",
  "=== retainAll obj case ===",
  "false,1,1",
  "true,0,",
  "true,0,",
  "=== retainAll inherit case ===",
  "true,1,3",
  "true,1,3",
  "true,1,3",
  "true,1,3",
  "=== retainAll immutable elements case ===",
  "true,2,true,true",
  "false,2,true,true",
  "=== retainAll predicate case ===",
  "true,",
  "true,2,3,1;2;3;",
  "false,1,2,1:1;1:2;",
  "false,1,2",
  "true,0,",
  "true,1,1",
  "true,2",
  "true,2",
  "true,2",
  "false,0,0",
  "true,1,3",
  "retainAll predicate throw failed. err: retainAll predicate error, code: undefined, array: 2,2,3",
  "retainAll predicate concurrent failed. err: BusinessError: Concurrent modification exception, code: 10200201, array: 1,2",
  "=== retainAll predicate repeat case ===",
  "true,1,2,1",
  "=== retainAll predicate receiver empty case ===",
  "false,,0",
  "=== retainAll receiver self test ===",
  "false,1,2",
  "false,1,2,3",
  "retainAll self concurrent failed. err: BusinessError: Concurrent modification exception, code: 10200201, array: 1,2",
  "=== retainAll exception case ===",
  "retainAll arrayLike failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll undefined failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll undefined failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll null failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll typedArray failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll set failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll sendableSet failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll object failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll primitive failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll iterator failed. err: BusinessError: Parameter error.Only accept Array, SendableArray or callable., code: 401",
  "retainAll bind failed. err: BusinessError: The retainAll method cannot be bound., code: 10200011",
  "retainAll bind failed. err: BusinessError: The retainAll method cannot be bound., code: 10200011",
  "retainAll element throw failed. err: getter error, code: undefined, array: 1,2,3",
  "retainAll element throw after compact failed. err: getter error after compact, code: undefined, array: 1,1,3",
  "Start Test index",
  "3",
  "Start Test fill",
  "1,2,0,0",
  "1,5,5,5",
  "6,6,6,6",
  "6,1,1,1",
  "2,2,2,2",
  "3,3,3,3",
  "3,4,4,3",
  "3,5,5,3",
  "7,7,7,7",
  "8,8,8,8",
  "10,10,10,8",
  "10,11,11,8",
  "10,11,11,8",
  "10,11,11,8",
  "Start Test pop",
  "70",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44",
  "5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130,44,10,20,30,100,50,80,90,150,200,5,12,8,130",
  "60",
  "Start Test randomUpdate",
  "30",
  "add element by index access failed. err: TypeError: Cannot add property \"null\" in prevent extensions, code: undefined",
  "add element by index access failed. err: TypeError: Cannot add property \"undefined\" in prevent extensions, code: undefined",
  "add element by index access failed. err: BusinessError: The value of index is out of range., code: 10200001",
  "Start Test randomGet",
  "5,12,8,130,44",
  "Start Test randomAdd",
  "add element by index access failed. err: BusinessError: The value of index is out of range., code: 10200001",
  "Start Test create",
  "Start Test from",
  "A,B,C",
  "E,,M,P,T,Y",
  "Create from sendable undefined element list success. arr: ,,1",
  "h,e,l,l,o",
  "1,2,3",
  "SA,SB,SC",
  "SSA,SSB,SSC",
  "Create from sendable array. err: BusinessError: Parameter error.Only accept sendable value., code: 401",
  "1",
  "1",
  "1",
  "4,3",
  "4,3,2,6,4,3,4",
  "abcdcde,bcdecde,cdefcde,cfghcde,abcdcdecde,bcdecdecde,cdefcdecde,cfghcdecde",
  "1,3,5",
  "Start Test fromTemplate",
  "artTSTest1: 1,2,3",
  "arkTSTest2: 1,2,3",
  "Start Test length",
  "Array length: 3",
  "Array length after changed: 3",
  "Start Test push",
  "Elements pushed: 1,3,5,2,4,6",
  "Elements pushed: 1,2,3,7,8,9",
  "Start Test concat",
  "1,3,5,2,4,6",
  "1,3,5,2,4,6,100,101,102",
  "1,3,5,200",
  "1,3,5,201,202",
  "1,3,5,",
  "null",
  "4",
  "1,3,5,",
  "undefined",
  "4",
  "1,3,5,1,,5",
  "6",
  "1,3,5,1,1,3,5,,5,",
  "10",
  "Start Test join",
  "Fire,Air,Water",
  "FireAirWater",
  "Fire-Air-Water",
  "FirenullAirnullWater",
  "Fire,Air,Water",
  "123,3445,789,",
  "Start Test shift",
  "2",
  "2",
  "undefined",
  "2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "49",
  "4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70,2,4,6,100,50,60,70",
  "39",
  "Start Test unshift",
  "1,2,3",
  "3",
  "5",
  "4,5,1,2,3",
  "5",
  "4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3",
  "35",
  "4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3",
  "70",
  "36",
  "4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3,4,5,1,2,3",
  "36",
  "Start Test slice",
  "ant,bison,camel,duck,elephant",
  "camel,duck,elephant",
  "camel,duck",
  "slice(1.5, 4) element success",
  "bison,camel,duck",
  "slice(8, 4) element success",
  "slice(8, 100) element success",
  "ant,bison,camel,duck,elephant",
  "ant,bison,camel,duck,elephant",
  "Start Test sort",
  "Dec,Feb,Jan,March",
  "1,10000,21,30,4",
  "Start Test indexOf",
  "1",
  "4",
  "-1",
  "Start Test forEach",
  "a",
  "b",
  "c",
  "a[0] = a, a",
  "a[1] = b, b",
  "a[2] = c, c",
  "Start Test map",
  "2,8,18,32",
  "Start Test filter",
  "exuberant,destruction,present",
  "5",
  "8",
  "44",
  "spray,elite,exuberant,destruction,present,spray,elite,exuberant,destruction,present,spray,elite,exuberant,destruction,present,spray,elite,exuberant,destruction,present,spray,elite,exuberant,destruction,present,spray,elite,exuberant,destruction,present,spray,elite,exuberant,destruction,present,spray,elite,exuberant,destruction,present",
  "destruction,destruction,destruction,destruction,destruction,destruction,destruction,destruction",
  "Start Test reduce",
  "10",
  "20",
  "10 1 2 3 4",
  "Start Test splice",
  "",
  "Jan,March,April,June",
  "Jan,Feb,Oct,March,April,June",
  "Jan,Feb,Oct,March,May",
  "April,June",
  "Jan,Feb",
  "Oct,March,May",
  "Add one element by splice api failed. err: BusinessError: Parameter error.Only accept sendable value., code: 401",
  "Add one element by splice api failed. err: BusinessError: Parameter error.Only accept sendable value., code: 401",
  "Start Test staticCreate",
  "5,5,5,5,5,5,5,5,5,5",
  "Create with without initialValue failed. err: BusinessError: Parameter error.Not enough parameters., code: 401",
  "Create with negative length failed. err: BusinessError: Parameter error.Invalid array length., code: 401",
  "Create huge sendableArrayWith initialValue success.",
  "Create with exceed max length failed. err: BusinessError: Parameter error.Invalid array length., code: 401",
  "Start Test readonlyLength",
  "10",
  "10",
  "Start Test shrinkTo",
  "10",
  "Shrink to array.length: 5,5,5,5,5,5,5,5,5,5",
  "Shrink to array.length + 1: 5,5,5,5,5,5,5,5,5,5",
  "Shrink to -1 fail. err: BusinessError: Parameter error.Invalid array length., code: 401",
  "Shrink to invalid 0x100000000 fail. err: BusinessError: Parameter error.Invalid array length., code: 401",
  "1",
  "5",
  "Start Test growTo",
  "5",
  "ExtendTo to array.length: 5,5,5,5,5",
  "ExtendTo to array.length - 1: 5,5,5,5,5",
  "ExtendTo to 0: 5,5,5,5,5",
  "ExtendTo to -1 fail. err: BusinessError: Parameter error.Invalid array length., code: 401",
  "ExtendTo to invalid 0x100000000 fail. err: BusinessError: Parameter error.Invalid array length., code: 401",
  "ExtendTo to 8 without initValue fail. err: BusinessError: Parameter error.Not enough parameters., code: 401",
  "8",
  "5,5,5,5,5,11,11,11",
  "Start Test indexAccess",
  "element1: 3",
  "element1 assigned to 10: 10",
  "Index access read out of range success.",
  "Index access write out of range failed. err: BusinessError: The value of index is out of range., code: 10200001",
  "write element while iterate array fail. err: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Start Test indexStringAccess",
  "String index element1: 3",
  "String index element1 assigned to 10: 10",
  "String Index access read out of range success.",
  "String Index access write out of range failed. err: BusinessError: The value of index is out of range., code: 10200001",
  "String index write element while iterate array fail. err: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Start Test testForIC",
  "[IC] Index access read in range success. array: 3",
  "[IC] Index access write in range success.",
  "[IC] assign readonly length no error.",
  "[IC] Index access write out of range failed. err: BusinessError: The value of index is out of range., code: 10200001",
  "Start Test testStringForIC",
  "[IC] String Index access read in range success. array: 3",
  "[IC] String Index access write in range success.",
  "[IC] String Index access write out of range failed. err: BusinessError: The value of index is out of range., code: 10200001",
  "Start Test arrayFrozenTest",
  "arrayFrozenTest [new] single string. arr: ARK",
  "Add prop to array failed. err: TypeError: Cannot add property \"notExistProp\" in prevent extensions",
  "defineNotExistProp to array failed. err: TypeError: Cannot define property",
  "Update function [at] failed. err: TypeError: Cannot assign to read only property",
  "Update function [at] by defineProperty failed. err: TypeError: Cannot define property",
  "arrayFrozenTest [new]. arr: A,R,K",
  "Add prop to array failed. err: TypeError: Cannot add property \"notExistProp\" in prevent extensions",
  "defineNotExistProp to array failed. err: TypeError: Cannot define property",
  "Update function [at] failed. err: TypeError: Cannot assign to read only property",
  "Update function [at] by defineProperty failed. err: TypeError: Cannot define property",
  "arrayFrozenTest static [from]. arr: A,R,K",
  "Add prop to array failed. err: TypeError: Cannot add property \"notExistProp\" in prevent extensions",
  "defineNotExistProp to array failed. err: TypeError: Cannot define property",
  "Update function [at] failed. err: TypeError: Cannot assign to read only property",
  "Update function [at] by defineProperty failed. err: TypeError: Cannot define property",
  "arrayFrozenTest static [create]. arr: A,A,A",
  "Add prop to array failed. err: TypeError: Cannot add property \"notExistProp\" in prevent extensions",
  "defineNotExistProp to array failed. err: TypeError: Cannot define property",
  "Update function [at] failed. err: TypeError: Cannot assign to read only property",
  "Update function [at] by defineProperty failed. err: TypeError: Cannot define property",
  "Start Test sharedArrayFrozenTest",
  "sharedArrayFrozenTest [new]. arr: A,R,K",
  "Add prop to array failed. err: TypeError: Cannot add property \"notExistProp\" in prevent extensions",
  "defineNotExistProp to array failed. err: TypeError: Cannot define property",
  "Update function [at] failed. err: TypeError: Cannot assign to read only property",
  "Update function [at] by defineProperty failed. err: TypeError: Cannot define property",
  "Start Test arrayFromSet",
  "Create from normal set: foo,bar,baz",
  "Create from shared set: foo,bar,baz",
  "Start Test arrayFromNormalMap",
  "Start test arrayFromSendableMap",
  "create from sharedMap with non-sendable array failed. err: BusinessError: Parameter error.Only accept sendable value., code: 401",
  "create from sharedMapper.values(): a,b",
  "create from sharedMapper.values(): 1,2",
  "Start test arrayFromNotArray",
  "NotArray called with length undefined",
  "Create array from notArray failed. err: TypeError: Failed to construct the array., code: undefined",
  "Start Test derivedSlice",
  "instanceOf slice result: true",
  "Start Test derivedSort",
  "instanceOf derived sort result: true",
  "Start Test derivedForEach",
  "a[0] = March, true",
  "a[1] = Jan, true",
  "a[2] = Feb, true",
  "a[3] = Dec, true",
  "Start derivedMap",
  "instanceOf derived map result: true",
  "Start Test derivedFill",
  "1,2,0,0",
  "instanceOf derived fill result: true",
  "Start Test array read out of range",
  "array[0]: 1",
  "read out of range success undefined",
  "read out of range success 1",
  "read out of range success 1",
  "read out of range success undefined",
  "read out of range success undefined",
  "read out of range success undefined",
  "read out of range success undefined",
  "read out of range success undefined",
  "read out of range success undefined",
  "Start Test array for of",
  "1",
  "3",
  "5",
  "7",
  "SendableArray ...from_arr: 1,2,3",
  "SendableArray ...from_arr1: 0,1,2,3",
  "Create from SendableArray with non-sendable array error failed. err: BusinessError: Parameter error.Only accept sendable value., code: 401",
  "Start Test fromArrayConstructorTest",
  "a,b,c",
  "Start Test DefinePropertyTest",
  "defineProperty to array success",
  "defineProperty to array failed. err: BusinessError: Key out of length.",
  "defineProperty to array success",
  "defineProperty to array failed. err: BusinessError: Key out of length.",
  "defineProperty to array failed. err: BusinessError: Key out of length.",
  "defineProperty to array success 321",
  "defineProperty to array failed. err: TypeError: Cannot define property, code: undefined",
  "defineProperty to array failed. err: TypeError: Cannot define property, code: undefined",
  "defineProperty to array failed. err: TypeError: Cannot define property, code: undefined",
  "defineProperty to array failed. err: TypeError: Cannot define property, code: undefined",
  "defineProperty to array failed. err: TypeError: Cannot define property, code: undefined",
  "defineProperty to array failed. err: TypeError: Cannot define property, code: undefined",
  "Start Test SomeTest",
  "true",
  "false",
  "false",
  "true",
  "true",
  "false",
  "true",
  "true",
  "Start Test EveryTest",
  "true",
  "false",
  "false",
  "true",
  "Start Test isArrayTest",
  "true",
  "true",
  "true",
  "true",
  "false",
  "false",
  "false",
  "false",
  "false",
  "false",
  "false",
  "false",
  "false",
  "false",
  "false",
  "Start Test lastIndexOf",
  "4",
  "0",
  "5",
  "-1",
  "-1",
  "-1",
  "2",
  "Start Test ofTest",
  "1,2,3,4,2,5",
  "",
  "1,2,3,4,5",
  "Create SendableArray failed. err: BusinessError: Parameter error.Only accept sendable value., code: 401",
  "Create SendableArray failed. err: TypeError: Failed to create Object., code: undefined",
  "Start Test copyWithin",
  "1,2,3,4,2,5",
  "copyWithin SendableArray failed. err: BusinessError: Target index cannot be undefined., code: 10200011",
  "1,1,2,3,4,2",
  "1,1,3,4,2,2",
  "1,1,3,3,4,2",
  "1,1,3,3,4,2",
  "1,1,3,3,4,2",
  "Start Test findLast",
  "130",
  "undefined",
  "findLast failed. err: TypeError: the predicate is not callable., code: undefined",
  "44",
  "Start Test findLastIndex",
  "findLastIndex failed. err: TypeError: the predicate is not callable., code: undefined",
  "find index1: 3",
  "find index2: -1",
  "4",
  "Start Test reduceRight",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "Start Test reverse",
  "4,3,2,1",
  "4,3,2,1",
  "three,two,one",
  "three,two,one",
  "Start Test toString",
  "1,2,3,4",
  "one,two,three",
  ",,3,4,5",
  "Start Test toLocaleString",
  "1,2,3,4",
  "one,two,three",
  ",,3,4,5",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "$123,456.79,$2,000.00",
  "123.456,79\u00a0$,2.000,00\u00a0$",
  "123.456,79\u00a0$,2.000,00\u00a0$,3,00\u00a0$,4,00\u00a0$,5,00\u00a0$",
  "Start Test subSendableArrayTest",
  "create SubSendableArray failed. err: TypeError: Callable is false, code: undefined",
  "An index of 1 returns 12",
  "An index of 2871622679 returns undefined",
  "false",
  "12",
  "5",
  "12",
  "8",
  "130",
  "44",
  "0",
  "1",
  "2",
  "3",
  "4",
  "findIndex failed. err: TypeError: the predicate is not callable., code: undefined",
  "5,12,0,0,44",
  "4",
  "5,12,0,0,10",
  "slice element failed. err: TypeError: Callable is false, code: undefined",
  "undefined",
  "",
  "",
  "undefined",
  "-1",
  "undefined",
  "false",
  "true",
  "false",
  "false",
  "-1",
  "",
  "[object Array Iterator]",
  "",
  "undefined",
  "__proto__ call reduce error",
  "",
  "",
  "",
  "0",
  "[object SharedArray Iterator]",
  "undefined",
  "__proto__ call extendTo error",
  "__proto__ call splice error",
  "true",
  "false",
  "-1",
  "",
  "undefined",
  "",
  "undefined",
  "-1",
  "1,2,3,4",
  "1",
]);
test_end();
