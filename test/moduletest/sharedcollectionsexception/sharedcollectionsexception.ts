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
 * @tc.name:sharedcollectionsexception
 * @tc.desc:test sharedcollectionsexception
 * @tc.type: FUNC
 * @tc.require: issueI8QUU0
 */

// @ts-nocheck
declare function print(str: any): string;

class NormalClass {
    public num: number = 0;
    constructor(num: number) {
        this.num = num;
    }
}

function bindErrorTest() {
    trace("Start bindErrorTest");
    const array1 = new SendableArray<number>(5, 12, 8, 130, 44);
    const normal = new NormalClass(10);
    const unbouondAt = array1.at;
    const boundAt = unbouondAt.bind(normal);
    try {
        boundAt(2);
        trace("call boundAt success.");
    } catch (err) {
        trace("call boundAt fail. err: " + err + ", errCode: " + err.code);
    }

    const unboundConcat = array1.concat;
    const boundConcat = unboundConcat.bind(normal);
    try {
        boundConcat();
        trace("Call boundConcat succeed.");
    } catch (err) {
        trace("Call boundConcat fail. err: " + err + ", errCode: " + err.code);
    }

    const unboundEntries = array1.entries;
    const boundEntries = unboundEntries.bind(normal);
    try {
        boundEntries();
        trace("Call boundEntries succeed.");
    } catch (err) {
        trace("Call boundEntries failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundFill = array1.fill;
    const boundFill = unboundFill.bind(normal);
    try {
        boundFill();
        trace("Call boundFill succeed.");
    } catch (err) {
        trace("Call boundFill failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundFilter = array1.filter;
    const boundFilter = unboundFilter.bind(normal);
    try {
        boundFilter();
        trace("Call boundFilter succeed.");
    } catch (err) {
        trace("Call boundFilter failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundFind = array1.find;
    const boundFind = unboundFind.bind(normal);
    try {
        boundFind();
        trace("Call boundFind succeed.");
    } catch (err) {
        trace("Call boundFind failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundFindIndex = array1.findIndex;
    const boundFindIndex = unboundFindIndex.bind(normal);
    try {
        boundFindIndex();
        trace("Call boundFindIndex succeed.");
    } catch (err) {
        trace("Call boundFindIndex failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundForEach = array1.forEach;
    const boundForEach = unboundForEach.bind(normal);
    try {
        boundForEach();
        trace("Call boundForEach succeed.");
    } catch (err) {
        trace("Call boundForEach failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundIndexOf = array1.indexOf;
    const boundIndexOf = unboundIndexOf.bind(normal);
    try {
        boundIndexOf();
        trace("Call boundIndexOf succeed.");
    } catch (err) {
        trace("Call boundIndexOf failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundJoin = array1.join;
    const boundJoin = unboundJoin.bind(normal);
    try {
        boundJoin();
        trace("Call boundJoin succeed.");
    } catch (err) {
        trace("Call boundJoin failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundKeys = array1.keys;
    const boundKeys = unboundKeys.bind(normal);
    try {
        boundKeys();
        trace("Call boundKeys succeed.");
    } catch (err) {
        trace("Call boundKeys failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundMap = array1.map;
    const boundMap = unboundMap.bind(normal);
    try {
        boundMap();
        trace("Call boundMap succeed.");
    } catch (err) {
        trace("Call boundMap failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundPop = array1.pop;
    const boundPop = unboundPop.bind(normal);
    try {
        boundPop();
        trace("Call boundPop succeed.");
    } catch (err) {
        trace("Call boundPop failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundPush = array1.push;
    const boundPush = unboundPush.bind(normal);
    try {
        boundPush();
        trace("Call boundPush succeed.");
    } catch (err) {
        trace("Call boundPush failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundReduce = array1.reduce;
    const boundReduce = unboundReduce.bind(normal);
    try {
        boundReduce();
        trace("Call boundReduce succeed.");
    } catch (err) {
        trace("Call boundReduce failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundShift = array1.shift;
    const boundShift = unboundShift.bind(normal);
    try {
        boundShift();
        trace("Call boundShift succeed.");
    } catch (err) {
        trace("Call boundShift failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundSlice = array1.slice;
    const boundSlice = unboundSlice.bind(normal);
    try {
        boundSlice();
        trace("Call boundSlice succeed.");
    } catch (err) {
        trace("Call boundSlice failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundSort = array1.sort;
    const boundSort = unboundSort.bind(normal);
    try {
        boundSort();
        trace("Call boundSort succeed.");
    } catch (err) {
        trace("Call boundSort failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundToString = array1.toString;
    const boundToString = unboundToString.bind(normal);
    try {
        boundToString();
        trace("Call boundToString succeed.");
    } catch (err) {
        trace("Call boundToString failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundUnshift = array1.unshift;
    const boundUnshift = unboundUnshift.bind(normal);
    try {
        boundUnshift();
        trace("Call boundUnshift succeed.");
    } catch (err) {
        trace("Call boundUnshift failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundValues = array1.values;
    const boundValues = unboundValues.bind(normal);
    try {
        boundValues();
        trace("Call boundValues succeed.");
    } catch (err) {
        trace("Call boundValues failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundIncludes = array1.includes;
    const boundIncludes = unboundIncludes.bind(normal);
    try {
        boundIncludes();
        trace("Call boundIncludes succeed.");
    } catch (err) {
        trace("Call boundIncludes failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundShrinkTo = array1.shrinkTo;
    const boundShrinkTo = unboundShrinkTo.bind(normal);
    try {
        boundShrinkTo();
        trace("Call boundShrinkTo succeed.");
    } catch (err) {
        trace("Call boundShrinkTo failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundExtendTo = array1.extendTo;
    const boundExtendTo = unboundExtendTo.bind(normal);
    try {
        boundExtendTo();
        trace("Call boundExtendTo succeed.");
    } catch (err) {
        trace("Call boundExtendTo failed. err: " + err + ", errCode: " + err.code);
    }
}

// SendableMap ut
function bindErrorTestMap() {
    trace("Start map bindErrorTest");
    const map0 = new SendableMap<string>([['key', 'value']]);
    const normal = new NormalClass(10);

    const unboundClear = map0.clear;
    const boundClear = unboundClear.bind(normal);
    try {
        boundClear();
        trace("Call boundClear succeed.");
    } catch (err) {
        trace("Call boundClear failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundDelete = map0.delete;
    const boundDelete = unboundDelete.bind(normal);
    try {
        boundDelete();
        trace("Call boundDelete succeed.");
    } catch (err) {
        trace("Call boundDelete failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundEntries = map0.entries;
    const boundEntries = unboundEntries.bind(normal);
    try {
        boundEntries();
        trace("Call boundEntries succeed.");
    } catch (err) {
        trace("Call boundEntries failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundForEach = map0.forEach;
    const boundForEach = unboundForEach.bind(normal);
    try {
        boundForEach();
        trace("Call boundForEach succeed.");
    } catch (err) {
        trace("Call boundForEach failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundGet = map0.get;
    const boundGet = unboundGet.bind(normal);
    try {
        boundGet();
        trace("Call boundGet succeed.");
    } catch (err) {
        trace("Call boundGet failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundHas = map0.has;
    const boundHas = unboundHas.bind(normal);
    try {
        boundHas();
        trace("Call boundHas succeed.");
    } catch (err) {
        trace("Call boundHas failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundKeys = map0.keys;
    const boundKeys = unboundKeys.bind(normal);
    try {
        boundKeys();
        trace("Call boundKeys succeed.");
    } catch (err) {
        trace("Call boundKeys failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundSet = map0.set;
    const boundSet = unboundSet.bind(normal);
    try {
        boundSet();
        trace("Call boundSet succeed.");
    } catch (err) {
        trace("Call boundSet failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundValues = map0.values;
    const boundValues = unboundValues.bind(normal);
    try {
        boundValues();
        trace("Call boundValues succeed.");
    } catch (err) {
        trace("Call boundValues failed. err: " + err + ", errCode: " + err.code);
    }
}

// SendableSet ut
function bindErrorTestSet() {
    trace("Start set bindErrorTest");
    const set0 = new SendableSet<number>([0, 1, 2]);
    const normal = new NormalClass(10);

    const unboundAdd = set0.add;
    const boundAdd = unboundAdd.bind(normal);
    try {
        boundAdd();
        trace("Call boundAdd succeed.");
    } catch (err) {
        trace("Call boundAdd failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundClear = set0.clear;
    const boundClear = unboundClear.bind(normal);
    try {
        boundClear();
        trace("Call boundClear succeed.");
    } catch (err) {
        trace("Call boundClear failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundDelete = set0.delete;
    const boundDelete = unboundDelete.bind(normal);
    try {
        boundDelete();
        trace("Call boundDelete succeed.");
    } catch (err) {
        trace("Call boundDelete failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundEntries = set0.entries;
    const boundEntries = unboundEntries.bind(normal);
    try {
        boundEntries();
        trace("Call boundEntries succeed.");
    } catch (err) {
        trace("Call boundEntries failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundForEach = set0.forEach;
    const boundForEach = unboundForEach.bind(normal);
    try {
        boundForEach();
        trace("Call boundForEach succeed.");
    } catch (err) {
        trace("Call boundForEach failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundHas = set0.has;
    const boundHas = unboundHas.bind(normal);
    try {
        boundHas();
        trace("Call boundHas succeed.");
    } catch (err) {
        trace("Call boundHas failed. err: " + err + ", errCode: " + err.code);
    }

    const unboundValues = set0.values;
    const boundValues = unboundValues.bind(normal);
    try {
        boundValues();
        trace("Call boundValues succeed.");
    } catch (err) {
        trace("Call boundValues failed. err: " + err + ", errCode: " + err.code);
    }
}

// for SendableArray
function createErrorTest(): void {
    trace("Start createErrorTest");
    try {
        const arr = new SendableArray<string>(-1);
        trace("Init with small first element: -1 success.");
    } catch (err) {
        trace("Init with small first element: -1, err: " + err + ", errCode: " + err.code);
    }

    try {
        const arr = new SendableArray<string>(0xffff);
        trace("Init with big first element: 0xffff success.");
    } catch (err) {
        trace("Init with big first element: 0xffff, err: " + err + ", errCode: " + err.code);
    }

    try {
        const arr = new SendableArray<string>(0xffffffffff);
        trace("Init exceed max length success.");
    } catch (err) {
        trace("Init exceed max length: err: " + err + ", errCode: " + err.code);
    }

    try {
        const arr = new SendableArray<NormalClass>(new NormalClass(1), new NormalClass(2));
        trace("Create with non-sendable element success.");
    } catch (err) {
        trace("Create with non-sendable element fail. err: " + err + ", errCode: " + err.code);
    }
}

function fromErrorTest(): void {
    trace("Start fromErrorTest");
    try {
        SendableArray.from<NormalClass>(Array.from([new NormalClass(1), new NormalClass(2)]));
        trace("Create from non-sendable iterator success.");
    } catch (err) {
        trace("Create from non-sendable iterator fail. err: " + err + ", errCode: " + err.code);
    }

    try {
        SendableArray.from<NormalClass>([new NormalClass(1), new NormalClass(2)]);
        trace("Create from non-sendable element success.");
    } catch (err) {
        trace("Create from non-sendable element fail. err: " + err + ", errCode: " + err.code);
    }
    try {
        SendableArray.from<number, NormalClass>([1, 2, 3], (x: number) => new NormalClass(x));
        trace("Create from mapper: non-sendable element success.");
    } catch (err) {
        trace("Create from mapper: non-sendable element fail. err: " + err + ", errCode: " + err.code);
    }
}

function staticCreateErrorTest(): void {
    trace("Start staticCreateErrorTest");
    try {
        SendableArray.create<NormalClass>(4, new NormalClass(1), new NormalClass(2));
        trace("Static create with non-sendable initialValue success.");
    } catch (err) {
        trace("Static create from non-sendable initialValue fail. err: " + err + ", errCode: " + err.code);
    }
}

function atErrorTest() {
    trace("Start atErrorTest");
    const array1 = new SendableArray<number>(5, 12, 8, 130, 44);
    try {
        trace("at invalid index success: " + array1.at("hi"));
    } catch (err) {
        trace("at invalid index: err: " + err + ", errCode: " + err.code);
    }
}

function concatErrorTest(): void {
    trace("Start concatErrorTest");
    let array: SendableArray<number> = new SendableArray<number>(1, 3, 5);
    let normalArray = new Array<NormalClass>(new NormalClass(2), new NormalClass(4), new NormalClass(6));

    try {
        array.concat(normalArray);
        trace("concat with non-sendable array success.");
    } catch (err) {
        trace("concat with non-sendable array fail.err: " + err + ", errCode: " + err.code);
    }

    try {
        array.concat(new NormalClass(2));
        trace("concat with non-sendable element success.");
    } catch (err) {
        trace("concat with non-sendable element fail. err: " + err + ", errCode: " + err.code);
    }
}

function directCallConstructor() {
    trace("Start directCallConstructor");

    try {
        SendableArray<number>();
        trace('direct call SendableArray ctor with empty success.');
    } catch (err) {
        trace('direct call SendableArray ctor with empty fail. err: ' + err + ', errCode: ' + err.code);
    }

    try {
        SendableArray<number>(5);
        trace('direct call SendableArray ctor with length.');
    } catch (err) {
        trace('direct call SendableArray ctor with length fail. err: ' + err + ', errCode: ' + err.code);
    }

    try {
        SendableArray<number>(5, 10);
        trace('direct call SendableArray ctor with elements.');
    } catch (err) {
        trace('direct call SendableArray ctor with elements fail. err: ' + err + ', errCode: ' + err.code);
    }
}

function directCallConstructorMap() {
    trace("Start map directCallConstructor");

    try {
        SendableMap<number, number>();
        trace('direct call SendableMap ctor with empty success.');
    } catch (err) {
        trace('direct call SendableMap ctor with empty fail. err: ' + err + ', errCode: ' + err.code);
    }

    try {
        SendableMap<number, number>(5);
        trace('direct call SendableMap ctor with length.');
    } catch (err) {
        trace('direct call SendableMap ctor with length fail. err: ' + err + ', errCode: ' + err.code);
    }

    try {
        SendableMap<number, number>([[5, 10]]);
        trace('direct call SendableMap ctor with elements.');
    } catch (err) {
        trace('direct call SendableMap ctor with elements fail. err: ' + err + ', errCode: ' + err.code);
    }
}

function directCallConstructorSet() {
    trace("Start set directCallConstructor");

    try {
        SendableSet<number>();
        trace('direct call SendableSet ctor with empty success.');
    } catch (err) {
        trace('direct call SendableSet ctor with empty fail. err: ' + err + ', errCode: ' + err.code);
    }

    try {
        SendableSet<number>(5);
        trace('direct call SendableSet ctor with length.');
    } catch (err) {
        trace('direct call SendableSet ctor with length fail. err: ' + err + ', errCode: ' + err.code);
    }

    try {
        SendableSet<number>(5, 10);
        trace('direct call SendableSet ctor with elements.');
    } catch (err) {
        trace('direct call SendableSet ctor with elements fail. err: ' + err + ', errCode: ' + err.code);
    }
}

function fillErrorTest() {
    trace("Start Test fillErrorTest")
    const array1 = new SendableArray<number>(1, 2, 3, 4);
    try {
        array1.fill(new NormalClass(2), 2, 4);
        trace("fill array with non-sendable object and position success.");
    } catch (err) {
        trace("fill array with non-sendable object and position fail. err: " + err + ", errCode: " + err.code);
    }

    try {
        array1.fill(new NormalClass(3), 1);
        trace("fill array with non-sendable object and start position success.");
    } catch (err) {
        trace("fill array with non-sendable object and start position fail. err: " + err + ", errCode: " + err.code);
    }
    try {
        array1.fill(new NormalClass(4));
        trace("fill array with non-sendable object success.");
    } catch (err) {
        trace("fill array with non-sendable object fail. err: " + err + ", errCode: " + err.code);
    }
}

function mapErrorTest() {
    trace("Start mapErrorTest")
    const array = new SendableArray<number>(1, 4, 9, 16);
    try {
        array.map<NormalClass>((x: number) => new NormalClass(x));
        trace("map array with non-sendable success.");
    } catch (err) {
        trace("map array with non-sendable fail. err: " + err + ", errCode: " + err.code);
    }
}

function pushErrorTest() {
    trace("Start pushErrorTest")
    let array: SendableArray<number> = new SendableArray<number>(1, 3, 5);
    try {
        array.push(new NormalClass(5));
        trace("push array with non-sendable element success.");
    } catch (err) {
        trace("push array with non-sendable element fail. err: " + err + ", errCode: " + err.code);
    }
}

function unshiftErrorTest() {
    trace("Start Test unshiftErrorTest")
    const array = new SendableArray<number>(1, 2, 3);
    try {
        array.unshift(new NormalClass(4), new NormalClass(5));
        trace("unshift array with non-sendable element success.");
    } catch (err) {
        trace("unshift array with non-sendable element fail. err: " + err + ", errCode: " + err.code);
    }
}

function extendToErrorTest() {
    trace("Start Test extendToErrorTest")
    const array = new SendableArray<number>(1, 2, 3);
    try {
        array.extendTo(5, new NormalClass(4));
        trace("extendTo array with non-sendable element success.");
    } catch (err) {
        trace("extendTo array with non-sendable element fail. err: " + err + ", errCode: " + err.code);
    }
}

function concurrencyErrorTest() {
    const array1 = new SendableArray<number>(1, 2, 3);
    try {
        array1.forEach((key: number, _: number, array: SendableArray) => {
          array.push(5);
        });
      } catch (err) {
        trace("add element while iterate array fail. err: " + err + ", errCode: " + err.code);
      }
      try {
        array1.forEach((key: number, _: number, array: SendableArray) => {
          if (key % 2 == 0) {
            array.pop();
          }
        });
      } catch (err) {
        trace("pop element while iterate array fail. err: " + err + ", errCode: " + err.code);
      }
      try {
        array1.forEach((key: number, _: number, array: SendableArray) => {
          array.shrinkTo(0);
        });
      } catch (err) {
        trace("shrink while iterate array fail. err: " + err + ", errCode: " + err.code);
      }
      try {
        array1.forEach((key: number, _: number, array: SendableArray) => {
          array.extendTo(array1.length + 1, 100);
        });
      } catch (err) {
        trace("extend while iterate array fail. err: " + err + ", errCode: " + err.code);
      }
}

// common bindTest
bindErrorTest();
trace('Start Test SendableMap');
bindErrorTestMap();

trace('Start Test SendableSet');
bindErrorTestSet();

trace('Start Test SendableArray');
createErrorTest();
fromErrorTest();
atErrorTest();
concatErrorTest();
fillErrorTest()
mapErrorTest()
pushErrorTest()
unshiftErrorTest()
staticCreateErrorTest();
extendToErrorTest();
directCallConstructor();
directCallConstructorMap();
directCallConstructorSet();
concurrencyErrorTest();
assert_trace([
  "Start bindErrorTest",
  "call boundAt fail. err: BusinessError: The at method cannot be bound., errCode: 10200011",
  "Call boundConcat fail. err: BusinessError: The concat method cannot be bound., errCode: 10200011",
  "Call boundEntries failed. err: BusinessError: The entries method cannot be bound., errCode: 10200011",
  "Call boundFill failed. err: BusinessError: The fill method cannot be bound., errCode: 10200011",
  "Call boundFilter failed. err: BusinessError: The filter method cannot be bound., errCode: 10200011",
  "Call boundFind failed. err: BusinessError: The find method cannot be bound., errCode: 10200011",
  "Call boundFindIndex failed. err: BusinessError: The findIndex method cannot be bound., errCode: 10200011",
  "Call boundForEach failed. err: BusinessError: The forEach method cannot be bound., errCode: 10200011",
  "Call boundIndexOf failed. err: BusinessError: The indexOf method cannot be bound., errCode: 10200011",
  "Call boundJoin failed. err: BusinessError: The join method cannot be bound., errCode: 10200011",
  "Call boundKeys failed. err: BusinessError: The keys method cannot be bound., errCode: 10200011",
  "Call boundMap failed. err: BusinessError: The map method cannot be bound., errCode: 10200011",
  "Call boundPop failed. err: BusinessError: The pop method cannot be bound., errCode: 10200011",
  "Call boundPush failed. err: BusinessError: The push method cannot be bound., errCode: 10200011",
  "Call boundReduce failed. err: BusinessError: The reduce method cannot be bound., errCode: 10200011",
  "Call boundShift failed. err: BusinessError: The shift method cannot be bound., errCode: 10200011",
  "Call boundSlice failed. err: BusinessError: The slice method cannot be bound., errCode: 10200011",
  "Call boundSort failed. err: BusinessError: The sort method cannot be bound., errCode: 10200011",
  "Call boundToString failed. err: BusinessError: The toString method cannot be bound., errCode: 10200011",
  "Call boundUnshift failed. err: BusinessError: The unshift method cannot be bound., errCode: 10200011",
  "Call boundValues failed. err: BusinessError: The values method cannot be bound., errCode: 10200011",
  "Call boundIncludes failed. err: BusinessError: The includes method cannot be bound., errCode: 10200011",
  "Call boundShrinkTo failed. err: BusinessError: Parameter error.Not enough parameter., errCode: 401",
  "Call boundExtendTo failed. err: BusinessError: Parameter error.Not enough parameters., errCode: 401",
  "Start Test SendableMap",
  "Start map bindErrorTest",
  "Call boundClear failed. err: BusinessError: The clear method cannot be bound., errCode: 10200011",
  "Call boundDelete failed. err: BusinessError: The delete method cannot be bound., errCode: 10200011",
  "Call boundEntries failed. err: BusinessError: The entries method cannot be bound., errCode: 10200011",
  "Call boundForEach failed. err: BusinessError: The forEach method cannot be bound., errCode: 10200011",
  "Call boundGet failed. err: BusinessError: The get method cannot be bound., errCode: 10200011",
  "Call boundHas failed. err: BusinessError: The has method cannot be bound., errCode: 10200011",
  "Call boundKeys failed. err: BusinessError: The keys method cannot be bound., errCode: 10200011",
  "Call boundSet failed. err: BusinessError: The set method cannot be bound., errCode: 10200011",
  "Call boundValues failed. err: BusinessError: The values method cannot be bound., errCode: 10200011",
  "Start Test SendableSet",
  "Start set bindErrorTest",
  "Call boundAdd failed. err: BusinessError: The add method cannot be bound., errCode: 10200011",
  "Call boundClear failed. err: BusinessError: The clear method cannot be bound., errCode: 10200011",
  "Call boundDelete failed. err: BusinessError: The delete method cannot be bound., errCode: 10200011",
  "Call boundEntries failed. err: BusinessError: The entries method cannot be bound., errCode: 10200011",
  "Call boundForEach failed. err: BusinessError: The forEach method cannot be bound., errCode: 10200011",
  "Call boundHas failed. err: BusinessError: The has method cannot be bound., errCode: 10200011",
  "Call boundValues failed. err: BusinessError: The values method cannot be bound., errCode: 10200011",
  "Start Test SendableArray",
  "Start createErrorTest",
  "Init with small first element: -1 success.",
  "Init with big first element: 0xffff success.",
  "Init exceed max length success.",
  "Create with non-sendable element fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start fromErrorTest",
  "Create from non-sendable iterator fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Create from non-sendable element fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Create from mapper: non-sendable element fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start atErrorTest",
  "at invalid index success: 5",
  "Start concatErrorTest",
  "concat with non-sendable array fail.err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "concat with non-sendable element fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start Test fillErrorTest",
  "fill array with non-sendable object and position fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "fill array with non-sendable object and start position fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "fill array with non-sendable object fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start mapErrorTest",
  "map array with non-sendable fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start pushErrorTest",
  "push array with non-sendable element fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start Test unshiftErrorTest",
  "unshift array with non-sendable element fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start staticCreateErrorTest",
  "Static create from non-sendable initialValue fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start Test extendToErrorTest",
  "extendTo array with non-sendable element fail. err: BusinessError: Parameter error.Only accept sendable value., errCode: 401",
  "Start directCallConstructor",
  "direct call SendableArray ctor with empty fail. err: BusinessError: The ArkTS Array's constructor cannot be directly invoked., errCode: 10200012",
  "direct call SendableArray ctor with length fail. err: BusinessError: The ArkTS Array's constructor cannot be directly invoked., errCode: 10200012",
  "direct call SendableArray ctor with elements fail. err: BusinessError: The ArkTS Array's constructor cannot be directly invoked., errCode: 10200012",
  "Start map directCallConstructor",
  "direct call SendableMap ctor with empty fail. err: BusinessError: The ArkTS Map's constructor cannot be directly invoked., errCode: 10200012",
  "direct call SendableMap ctor with length fail. err: BusinessError: The ArkTS Map's constructor cannot be directly invoked., errCode: 10200012",
  "direct call SendableMap ctor with elements fail. err: BusinessError: The ArkTS Map's constructor cannot be directly invoked., errCode: 10200012",
  "Start set directCallConstructor",
  "direct call SendableSet ctor with empty fail. err: BusinessError: The ArkTS Set's constructor cannot be directly invoked., errCode: 10200012",
  "direct call SendableSet ctor with length fail. err: BusinessError: The ArkTS Set's constructor cannot be directly invoked., errCode: 10200012",
  "direct call SendableSet ctor with elements fail. err: BusinessError: The ArkTS Set's constructor cannot be directly invoked., errCode: 10200012",
  "add element while iterate array fail. err: BusinessError: Concurrent modification exception, errCode: 10200201",
  "pop element while iterate array fail. err: BusinessError: Concurrent modification exception, errCode: 10200201",
  "shrink while iterate array fail. err: BusinessError: Concurrent modification exception, errCode: 10200201",
  "extend while iterate array fail. err: BusinessError: Concurrent modification exception, errCode: 10200201",
]);
test_end();
