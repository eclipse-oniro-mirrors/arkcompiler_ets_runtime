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
 * @tc.name:sendabletypedarray
 * @tc.desc:test sendabletypedarray
 * @tc.type: FUNC
 * @tc.require: issue#I9EBOZ
 */

// @ts-nocheck
declare function print(str: any): string;

trace("================Test Basic properties================");
[
  SendableInt8Array,
  SendableInt16Array,
  SendableInt32Array,
  SendableFloat32Array,
  SendableFloat64Array,
  SendableBigInt64Array,
  SendableUint8Array,
  SendableUint16Array,
  SendableUint8ClampedArray,
  SendableUint32Array,
  SendableBigUint64Array,
].forEach((ctor: Function) => {
  let array;
  if (ctor == SendableBigInt64Array || ctor == SendableBigUint64Array) {
    array = new ctor([1n, 2n, 3n, 4n]);
  } else {
    array = new ctor([1, 2, 3, 4]);
  }
  trace('length: ' + array.length + ', byteLength: ' + array.byteLength);
  trace('BYTES_PER_ELEMENT: ' + ctor.BYTES_PER_ELEMENT + ', ' + array.BYTES_PER_ELEMENT);
});

trace("================Test Constructor================");
// Without New
try {
  let uint32 = SendableUint32Array([1, 2, 3, 4, 5]);
} catch (e) {
  trace(e);
}

// From a length
let uint32 = new SendableUint32Array(2);
uint32[0] = 100;
trace(uint32); // [100, 0]

// From an non-sendable array
uint32 = new SendableUint32Array([11, 22]);
trace(uint32); // [11, 22]
uint32 = new SendableUint32Array(new Array(11, 22));
trace(uint32); // [11, 22]

// From an sendable array
uint32 = new SendableUint32Array(new SendableArray(11, 22, 33));
trace(uint32); // [11, 22, 33]

// From another non-sendable TypedArray
let uint8 = new SendableUint8Array(new Uint8Array([11, 22, 33]));
trace(uint8);  // [11, 22, 33]
uint8 = new SendableUint8Array(new Uint32Array([1024, 11, 22]));
trace(uint8); // [0, 22, 33]

// From another sendable TypedArray
uint8 = new SendableUint8Array(new SendableUint8Array([11, 22, 33]));
trace(uint8); // [11, 22, 33]
uint8 = new SendableUint8Array(new SendableUint32Array([1024, 11, 22]));
trace(uint8); // [0, 11, 22]

// From an non-sendable ArrayBuffer
try {
  const buffer = new ArrayBuffer(64);
  const float64 = new SendableFloat64Array(buffer, 8, 4);
} catch (e) {
  trace('From an non-sendable ArrayBuffer: ' + e + ', errCode: ' + e.code);
}

// From an sendable ArrayBuffer
try {
  const buffer = new SendableArrayBuffer(64);
  const float64 = new SendableFloat64Array(buffer, 8, 4);
  float64.fill(0.1);
  trace(float64);
} catch (e) {
  trace("error: " + e);
}
try {
  let arrBuf = new SendableArrayBuffer(16);
  let sliced = new SendableInt16Array(arrBuf.slice(4, 10));
  trace(sliced);
} catch (e) {
  trace(e);
}
try {
  let arrBuf = new SendableArrayBuffer(16);
  let sliced = new SendableInt16Array(arrBuf.slice(4, 7));
  trace(sliced);
} catch (e) {
  trace(e);
}
try {
  let arrBuf = new SendableArrayBuffer(16);
  let sliced = new SendableInt32Array(arrBuf.slice(4, 11));
  trace(sliced);
} catch (e) {
  trace(e);
}
try {
  let arrBuf = new SendableArrayBuffer(16);
  let sliced = new SendableFloat64Array(arrBuf.slice(4, 11));
  trace(sliced);
} catch (e) {
  trace(e);
}
// From an arrayLike
class SendableObject {
  constructor() {
    'use sendable';
  }
};
let sObj = new SendableObject();
let obj = new Object();
uint32 = new SendableUint32Array({ [0]: sObj, [1]: obj, [2]: 300, [3]: 4000, length: 4 });
trace("From an arrayLike: " + uint32.length + ", array: [" + uint32 + "]");

// From an iterable
const iterable = (function* () {
  yield* [1, 2, 3];
})();
let float64FromIterable = new SendableFloat64Array(iterable);
trace("From an iterable: " + float64FromIterable.length + ", array: [" + float64FromIterable + "]");
trace("================Test At================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  if (testTypedArrayAt1(ctor)) {
    trace(ctor.name + ' test success');
  } else {
    trace(ctor.name + ' test failed');
  }
});

[SendableBigInt64Array, SendableBigUint64Array].forEach((ctor: Function) => {
  if (testTypedArrayAt2(ctor)) {
    trace(ctor.name + ' test success');
  } else {
    trace(ctor.name + ' test failed');
  }
});

function testTypedArrayAt1(ctor) {
  let result = []
  let obj = new ctor(5);
  obj[0] = 10;
  obj[1] = 11;
  obj[2] = 12;
  obj[3] = 13;
  obj[4] = 14;
  result.push(obj.at(-1) == 14);
  result.push(obj.at(1.5) == 11);
  result.push(obj.at(-3) == 12);
  result.push(obj.at("3") == 13)
  result.push(obj.at(-6) == undefined);
  result.push(obj.at(5) == undefined);
  result.push(obj.at({}) == 10);
  for (let i = 0; i < result.length; i++) {
    if (!result[i]) {
      return false;
    }
  }
  return true;
}

function testTypedArrayAt2(ctor) {
  let result = []
  let obj = new ctor(5);
  obj[0] = 10n;
  obj[1] = 11n;
  obj[2] = 12n;
  obj[3] = 13n;
  obj[4] = 9017199254740995n;
  result.push(obj.at(-1) == 9017199254740995n);
  result.push(obj.at(1.5) == 11n);
  result.push(obj.at(-3) == 12n);
  result.push(obj.at("3") == 13n)
  result.push(obj.at(-6) == undefined);
  result.push(obj.at(5) == undefined);
  result.push(obj.at({}) == 10n);
  for (let i = 0; i < result.length; i++) {
    if (!result[i]) {
      return false;
    }
  }
  return true;
}

let uintc8 = new SendableUint8ClampedArray(2);
uintc8[0] = 42;
uintc8[1] = 1337;
trace(uintc8[0]); // 42
trace(uintc8[1]); // 255 (clamped)

trace("================Test Join================");
let constructors = [
  [SendableUint8Array, [0, 1]],
  [SendableInt8Array, [0, 1]],
  [SendableUint16Array, [0, 1]],
  [SendableInt16Array, [0, 1]],
  [SendableUint32Array, [0, 1]],
  [SendableInt32Array, [0, 1]],
  [SendableFloat32Array, [0, 1]],
  [SendableFloat64Array, [0, 1]],
  [SendableUint8ClampedArray, [0, 1]],
  [SendableBigInt64Array, [0n, 1n]],
  [SendableBigUint64Array, [0n, 1n]],
];

let typedArray;
const separator = {
  toString() {
    ArkTools.arrayBufferDetach(typedArray.buffer);
    return '*';
  }
};

constructors.forEach(([constructor, arr]) => {
  typedArray = new constructor(arr);
  trace(typedArray.join() == '0,1');
  trace(typedArray.join('-') == '0-1');
  trace(typedArray.join(separator) == '*'); // detach array buffer
});

try {
  let typedArray2 = new SendableInt8Array(65537);
  typedArray2.join(typedArray2);
} catch(e) {
  trace(e);
}

trace("================Test Subarray================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  let obj = new ctor([10, 11, 12, 13, 14]);
  let result = obj.subarray();
  trace(result);
  result = obj.subarray(1);
  trace(result);
  result = obj.subarray(0, 5);
  trace(result);
  result = obj.subarray(2, 10);
  trace(result);
  result = obj.subarray(-1, 1);
  trace(result.length);
  result = obj.subarray(2, -10);
  trace(result.length);
});

trace("================Test Includes================");
[
  [SendableUint8Array, [1, 2, 3]],
  [SendableInt8Array, [1, 2, 3]],
  [SendableUint16Array, [1, 2, 3]],
  [SendableInt16Array, [1, 2, 3]],
  [SendableUint32Array, [1, 2, 3]],
  [SendableInt32Array, [1, 2, 3]],
  [SendableFloat32Array, [1, 2, 3]],
  [SendableFloat64Array, [1, 2, 3]],
  [SendableUint8ClampedArray, [1, 2, 3]],
  [SendableBigInt64Array, [1n, 2n, 3n]],
  [SendableBigUint64Array, [1n, 2n, 3n]],
].forEach(([constructor, arr]) => {
  typedArray = new constructor(arr);
  if (typedArray instanceof SendableBigInt64Array || typedArray instanceof SendableBigUint64Array) {
    trace(typedArray.includes(2n));
    trace(typedArray.includes(4n));
    trace(typedArray.includes(3n, 3));
  } else {
    trace(typedArray.includes(2));
    trace(typedArray.includes(4));
    trace(typedArray.includes(3, 3));
  }
});

trace("================Test Sort================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  let array = new ctor([1, 21, 11, 31]);
  array.sort();
  trace(array); // [1, 11, 21, 31]

  array = new ctor([1, 21, 11, 31]);
  array.sort((a: number, b: number) => {
    return b - a;
  });
  trace(array); // [31, 21, 11, 1]
});

trace("================Test Reverse================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  let array = new ctor([1, 21, 11, 31]);
  array.reverse();
  trace(array);

  let array1 = new ctor(["one", "two", "three"]);
  array1.reverse();
  trace(array1);
});

trace("================Test Some================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const negatives = new ctor([-10, 20, -30, 40, -50]);
  const positives = new ctor([10, 20, 30, 40, 50]);
  trace(negatives.some((element: number) => {
      return element < 0;
    }));
  trace(positives.some((element: number) => {
      return element < 0;
    }));
});

trace("================Test Every================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const negatives = new ctor([-10, -20, -30, -40, -50]);
  trace(negatives.every((element: number) => {
      return element < 0;
    }));
});

trace("================Test Slice================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  let array = new ctor([10, 20, 30, 40, 50]);
  let sliced = array.slice();
  trace(sliced); // [10, 20, 30, 40, 50]
  sliced = array.slice(1);
  trace(sliced); // [20, 30, 40, 50]
  sliced = array.slice(0, 5);
  trace(sliced); // [10, 20, 30, 40, 50]
  sliced = array.slice(2, 10);
  trace(sliced); // [30, 40, 50]
  sliced = array.slice(-1, 1);
  trace(sliced.length); // 0
  sliced = array.slice(2, -10);
  trace(sliced.length); // 0
});

trace("================Test IndexOf================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([10, 20, 30, 40, 50]);
  trace(array.indexOf(50)); // 4
  trace(array.indexOf(20, 3)); // -1
  trace(array.indexOf(51)); // -1
});

trace("================Test LastIndexOf================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([10, 20, 30, 40, 50]);
  trace(array.lastIndexOf(50)); // 4
  trace(array.lastIndexOf(30, 1)); // -1
  trace(array.lastIndexOf(51)); // -1
});

  const array1 = new SendableFloat64Array([1.1, 20, 3.3, +51.2, -16.5]);
  trace(array1.lastIndexOf(51.2)); // 3
  trace(array1.lastIndexOf(3.3, 3)); // 2
  trace(array1.lastIndexOf(51.2, 1)); // -1

  const array2 = new SendableFloat32Array([1.1, 20, 3.3, +51.2, -16.5]);
  trace(array2.lastIndexOf(51.2)); // 3
  trace(array2.lastIndexOf(3.3, 3)); // 2
  trace(array2.lastIndexOf(51.2, 3)); // -1


trace("================Test ReduceRight================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([1, 2, 3, 4]);
  trace(array.reduceRight((acc: number, currValue: number) => acc + currValue)); // 10
  trace(array.reduceRight((acc: number, currValue: number) => acc + currValue, 10)); // 20
  trace(array.reduceRight<string>((acc: number, currValue: number) => "" + acc + " " + currValue, "10")); // 10, 4, 3, 2, 1

  const array1 = new ctor([1, 2, 3, 4]);
  trace(array1.reduceRight((acc: number, currValue: number) => acc + currValue, undefined));

  const array2 = new ctor();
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
});

trace("================Test ToString================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([10, 20, 30, 40, 50]);
  trace(array.toString());
});

trace("================Test ToLocaleString================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([10, 20, 30, 40, 50]);
  trace(array.toLocaleString());
});
[
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array4 = new SendableInt32Array([1000, 2000, 3000, 4000, 5000]);
  trace(array4.toLocaleString('de-DE'));
  trace(array4.toLocaleString('fr-FR'));
});
[
  SendableFloat64Array,
  SendableFloat32Array,
].forEach((ctor: Function) => {
  const array5 = new SendableFloat32Array([123456.789, 2000.00]);
  trace(array5.toLocaleString('en-US', {style: 'currency', currency: 'USD'}));
  trace(array5.toLocaleString('de-DE', {style: 'currency', currency: 'USD'}));
});

trace("================Test Of================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  let array = ctor.of(1, 2, 3);
  trace((array instanceof ctor) + ', array: [' + array + ']');

  let array1 = ctor.of("1", "2", "3", "4");
  trace((array1 instanceof ctor) + ', array: [' + array1 + ']');
});

trace("================Test FindIndex================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([10, -20, 30, -40, 50]);
  trace(array.findIndex((element: number) => {
      return element < 0;
    }));
});

trace("================Test Find================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([10, -20, 30, -40, 50]);
  trace(array.find((element: number) => {
      return element < 0;
    }));
});

trace("================Test Fill================");
[SendableFloat64Array, SendableInt32Array, SendableInt16Array, SendableInt8Array, SendableUint8ClampedArray].forEach(
  (ctor: Function) => {
    trace(new ctor([1, 2, 3]).fill(4)); // [4, 4, 4]
    trace(new ctor([1, 2, 3]).fill(4, 1)); // [1, 4, 4]
    trace(new ctor([1, 2, 3]).fill(4, 1, 2)); // [1, 4, 3]
    trace(new ctor([1, 2, 3]).fill(4, 1, 1)); // [1, 2, 3]
    trace(new ctor([1, 2, 3]).fill(4, -3, -2)); // [4, 2, 3]
  },
);

trace("================Test Filter================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([-10, 20, -30, 40, -50]);
  let filterd = array.filter((element: number) => {
    return element < 0;
  });
  trace((filterd instanceof ctor) + ', filterd: [' + filterd + ']');
});

trace("================Test CopyWith================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  let array = new ctor([1, 2, 3, 4, 5, 6, 7, 8]);
  let copied = array.copyWithin(3, 1, 3);
  trace((copied instanceof ctor) + ', copied: [' + copied + ']'); // [1, 2, 3, 2, 3, 6, 7, 8]
  array = new ctor([1, 2, 3, 4, 5, 6, 7, 8]);
  copied = array.copyWithin(3, 1);
  trace(copied); // [1, 2, 3, 2, 3, 4, 5, 6]
});

trace("================Test Map================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  let array = new ctor([25, 36, 49]);
  const mapped = array.map(Math.sqrt);
  trace((mapped instanceof ctor) + ', mapped: [' + mapped + ']'); // [5, 6, 7]
});

trace("================Test Keys/Values/Entries================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  const array = new ctor([10, 20, 30]);
  let keys = array.keys();
  let values = array.values();
  let entries = array.entries();
  for (let i = 0; i < array.length; i++) {
    trace('key: ' + keys.next().value + ', value: ' + values.next().value + ', entries: ' + entries.next().value);
  }
});

trace("================Test ForEach================");
new SendableUint32Array([0, 1, 2, 3]).forEach((element: number, index: number, array: SendableUint32Array) => {
  trace(`array[${index}] = ${element}`);
});

try {
  new SendableUint32Array([0, 1, 2, 3]).forEach((element: number, index: number, array: SendableUint32Array) => {
    trace(array.slice(1, 3));
  });
} catch (e) {
  trace("ForEach: " + e + ", errCode: " + e.code);
}

try {
  new SendableUint32Array([0, 1, 2, 3]).forEach((element: number, index: number, array: SendableUint32Array) => {
    array.sort();
  });
} catch (e) {
  trace("ForEach: " + e + ", errCode: " + e.code);
}

trace("================Test From================");
[SendableFloat64Array, SendableInt32Array, SendableInt16Array, SendableInt8Array].forEach((ctor: Function) => {
  // From an iterable object (Set)
  let array = ctor.from(new Set([1, 2, 3]));
  trace((array instanceof ctor) + ', array: [' + array + ']');
  // From a string
  array = ctor.from('123');
  trace(array);
  // Use with arrow function and map
  array = ctor.from([1, 2, 3], (x) => x + x);
  trace(array);
  // Generate a sequence of numbers
  Uint8Array.from({ length: 5 }, (v, k) => k);
  trace(array);
});

trace("================Test Set================");
let uint8Arr;
let uint16Arr;
let uint32Arr;
// Sendable array
uint8Arr = new SendableUint8Array(8);
uint8Arr.set(new SendableArray(1, 2, 3, 4, 5), 3);
trace(uint8Arr);
// Non-sendable array
uint8Arr = new SendableUint8Array(8);
uint8Arr.set([1, 2, 3], 3);
trace(uint8Arr);
// Sendable same type
uint8Arr = new SendableUint8Array(8);
uint8Arr.set(new SendableUint8Array([1, 2, 3, 4, 5, 6]), 2);
trace(uint8Arr);
// Non-sendable same type
uint8Arr = new SendableUint8Array(8);
uint8Arr.set(new Uint8Array([1, 2, 3, 4, 5, 6]), 2);
trace(uint8Arr);
// Sendable diff type
uint8Arr = new SendableUint8Array(8);
uint32Arr = new SendableUint32Array([1024, 1, 2])
uint8Arr.set(uint32Arr, 3);
trace(uint8Arr);
// Non-sendable diff type
uint8Arr = new SendableUint8Array(8);
uint32Arr = new Uint32Array([1024, 1, 2])
uint8Arr.set(uint32Arr, 3);
trace(uint8Arr);
// Set self
let uint8c = new Uint8ClampedArray(11);
uint8c.set(uint8c);
trace(uint8c);
uint8Arr = new Uint8Array(11);
uint8Arr.fill(1);
uint8Arr.set(uint8Arr);
trace(uint8Arr);
uint16Arr = new Uint16Array(11);
uint16Arr.fill(513);
uint16Arr.set(uint16Arr);
trace(uint16Arr);
uint32Arr = new Uint32Array(11);
uint32Arr.fill(65536);
uint32Arr.set(uint32Arr);
trace(uint32Arr);

trace("================Test Freeze================");
try {
  let uint16 = new SendableUint16Array([1, 2, 3]);
  Object.freeze(uint16);
} catch (e) {
  trace("Object.freeze error: " + e);
}
try {
  let uint16 = new SendableUint16Array();
  Object.freeze(uint16);
  trace("Object.freeze freeze empty array success");
} catch (e) {
  trace("Object.freeze error: " + e);
}
try {
  Object.defineProperty(SendableBigInt64Array.prototype, 'constructor', {
    get: function () {
      calls++;
    },
  });
} catch(e) {
  trace("Object.defineProperty error: " + e);
}
try {
  let uint8 = new SendableUint8Array([1, 2, 3, 4]);
  uint8.nonExistProp = "nonExistProp";
} catch(e) {
  trace("Add nonExistProp error: " + e);
}
try {
  let uint8 = new SendableUint8Array([1, 2, 3, 4]);
  uint8["nonExistProp"] = "nonExistProp";
} catch(e) {
  trace("Add nonExistProp error: " + e);
}

trace("================Test Inheritance================");
class SubUint32Array extends SendableUint32Array {
  constructor(params: any) {
    'use sendable';
    super(params);
  }
}

let subUint32Array = new SubUint32Array([1, 4, 3, 2, 5]);
trace("array: [" + subUint32Array + "]" + ", sorted: [" + subUint32Array.sort() + "]");
trace("length: " + subUint32Array.length + ", byteLength: " + subUint32Array.byteLength);
trace("BYTES_PER_ELEMENT: " + subUint32Array.BYTES_PER_ELEMENT + ", " + SubUint32Array.BYTES_PER_ELEMENT);

class SubSubUint32Array extends SubUint32Array {
  constructor(params: any) {
    "use sendable";
    super(params)
  }
}
let subSubUint32Array = new SubSubUint32Array([1, 4, 3, 2, 5]);
trace("array: [" + subSubUint32Array + "]" + ", sorted: [" + subSubUint32Array.sort() + "]");
trace("length: " + subSubUint32Array.length + ", byteLength: " + subSubUint32Array.byteLength);
trace("BYTES_PER_ELEMENT: " + subSubUint32Array.BYTES_PER_ELEMENT + ", " + SubSubUint32Array.BYTES_PER_ELEMENT);

trace("================Test IC================");
[
  SendableFloat64Array,
  SendableFloat32Array,
  SendableInt32Array,
  SendableInt16Array,
  SendableInt8Array,
  SendableUint32Array,
  SendableUint16Array,
  SendableUint8Array,
  SendableUint8ClampedArray,
].forEach((ctor: Function) => {
  if (testTypedArrayIC(ctor)) {
    trace(ctor.name + ' test IC success');
  } else {
    trace(ctor.name + ' test IC failed');
  }
});
function testTypedArrayIC(ctor: Function) {
  let result = []
  let obj = new ctor(100);
  for (var i = 0; i < 100; i++) {
    obj[i] = i;
  }
  for (var i = 0; i < 100; i++) {
    result.push(obj[i] == i);
  }
  for (var i = 0; i < 100; i++) {
    result.push(obj.at(i) == i);
  }
  for (let i = 0; i < result.length; i++) {
    if (!result[i]) {
      return false;
    }
  }
  return true;
}

trace("================Test ArrayBuffer================");
let sArrayBuffer : SendableArrayBuffer = new SendableArrayBuffer(16);
trace("SendableArrayBuffer length: " + sArrayBuffer.byteLength);
let int32View: SendableInt32Array = new SendableInt32Array(sArrayBuffer);
int32View[1] = 42;
let sliced = new SendableInt32Array(sArrayBuffer.slice(4, 12));
trace("SendableArrayBuffer sliced[0]: " + sliced[0]);

trace(SendableArrayBuffer[Symbol.species] == SendableArrayBuffer);
trace(SendableArrayBuffer.name == "SendableArrayBuffer");
trace(sArrayBuffer[Symbol.toStringTag] == "SendableArrayBuffer");

let isview = SendableArrayBuffer.isView(new SendableInt32Array());
trace('SendableArrayBuffer SendableInt32Array isView: ' + isview);
isview = SendableArrayBuffer.isView(new Int8Array(10));
trace("SendableArrayBuffer Int8Array isView: " + isview);

class SubSendableArrayBuffer extends SendableArrayBuffer {
  constructor(params: any) {
    "use sendable";
    super(params);
  }
}
let subSArrayBuffer = new SubSendableArrayBuffer(20);
trace("SubSendableArrayBuffer length: " + subSArrayBuffer.byteLength);
let int32View1: SendableInt32Array = new SendableInt32Array(subSArrayBuffer);
int32View1[2] = 5;
let slicedSub = new SendableInt32Array(subSArrayBuffer.slice(8, 16));
trace("SubSendableArrayBuffer slicedSub[0]: " + slicedSub[0]);
let isviewSub = SubSendableArrayBuffer.isView(new SendableInt32Array());
trace('SubSendableArrayBuffer SendableInt32Array isView: ' + isviewSub);
isviewSub = SendableArrayBuffer.isView(new Int8Array(10));
trace("SendableArrayBuffer Int8Array isView: " + isviewSub);

function testReflectApply() {
  try {
    const v1 = new Uint8ClampedArray(Uint8ClampedArray, Uint8ClampedArray, Uint8ClampedArray);
    const v5 = new SendableUint16Array(1727);
    new SendableUint32Array(v5);
    const v8 = [v1];
    Reflect.apply(v1.slice, v5, v8);
    trace("Reflect.apply slice success");
  } catch(e) {
    trace("Reflect.apply slice error: " + e);
  }
}

// Regression of issue 14336: set() registers a source-side READ scope for a shared
// source. A getter that runs inside the outer set() (which holds the WRITE scope on
// its receiver) can observe it: copying the WRITE-held receiver as the source is
// rejected with 10200201 instead of silently reading torn data.
function testSetSourceReadScope() {
  const held = new SendableUint8Array(8);
  held.fill(1);
  const dst = new SendableUint8Array(8);

  let conflictCode = 0;
  const probe = {
    length: 1,
    get 0() {
      try {
        dst.set(held); // held is WRITE-held by the outer set -> READ registration denied
      } catch (e) {
        conflictCode = e.code;
      }
      return 0;
    }
  };
  held.set(probe);
  assert_equal(conflictCode, 10200201);
}

testSetSourceReadScope()

testReflectApply()
assert_trace([
  "================Test Basic properties================",
  "length: 4, byteLength: 4",
  "BYTES_PER_ELEMENT: 1, 1",
  "length: 4, byteLength: 8",
  "BYTES_PER_ELEMENT: 2, 2",
  "length: 4, byteLength: 16",
  "BYTES_PER_ELEMENT: 4, 4",
  "length: 4, byteLength: 16",
  "BYTES_PER_ELEMENT: 4, 4",
  "length: 4, byteLength: 32",
  "BYTES_PER_ELEMENT: 8, 8",
  "length: 4, byteLength: 32",
  "BYTES_PER_ELEMENT: 8, 8",
  "length: 4, byteLength: 4",
  "BYTES_PER_ELEMENT: 1, 1",
  "length: 4, byteLength: 8",
  "BYTES_PER_ELEMENT: 2, 2",
  "length: 4, byteLength: 4",
  "BYTES_PER_ELEMENT: 1, 1",
  "length: 4, byteLength: 16",
  "BYTES_PER_ELEMENT: 4, 4",
  "length: 4, byteLength: 32",
  "BYTES_PER_ELEMENT: 8, 8",
  "================Test Constructor================",
  "BusinessError: The ArkTS TypedArray's constructor cannot be directly invoked.",
  "100,0",
  "11,22",
  "11,22",
  "11,22,33",
  "11,22,33",
  "0,11,22",
  "11,22,33",
  "0,11,22",
  "From an non-sendable ArrayBuffer: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "0.1,0.1,0.1,0.1",
  "0,0,0",
  "RangeError: The byte length of Int16Array should be a multiple of 2",
  "RangeError: The byte length of Int32Array should be a multiple of 4",
  "RangeError: The byte length of Float64Array should be a multiple of 8",
  "From an arrayLike: 4, array: [0,0,300,4000]",
  "From an iterable: 3, array: [1,2,3]",
  "================Test At================",
  "SendableFloat64Array test success",
  "SendableFloat32Array test success",
  "SendableInt32Array test success",
  "SendableInt16Array test success",
  "SendableInt8Array test success",
  "SendableUint32Array test success",
  "SendableUint16Array test success",
  "SendableUint8Array test success",
  "SendableUint8ClampedArray test success",
  "SendableBigInt64Array test success",
  "SendableBigUint64Array test success",
  "42",
  "255",
  "================Test Join================",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "RangeError: Invalid string length",
  "================Test Subarray================",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "10,11,12,13,14",
  "11,12,13,14",
  "10,11,12,13,14",
  "12,13,14",
  "0",
  "0",
  "================Test Includes================",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "true",
  "false",
  "false",
  "================Test Sort================",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "1,11,21,31",
  "31,21,11,1",
  "================Test Reverse================",
  "31,11,21,1",
  "NaN,NaN,NaN",
  "31,11,21,1",
  "NaN,NaN,NaN",
  "31,11,21,1",
  "0,0,0",
  "31,11,21,1",
  "0,0,0",
  "31,11,21,1",
  "0,0,0",
  "31,11,21,1",
  "0,0,0",
  "31,11,21,1",
  "0,0,0",
  "31,11,21,1",
  "0,0,0",
  "31,11,21,1",
  "0,0,0",
  "================Test Some================",
  "true",
  "false",
  "true",
  "false",
  "true",
  "false",
  "true",
  "false",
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
  "================Test Every================",
  "true",
  "true",
  "true",
  "true",
  "true",
  "false",
  "false",
  "false",
  "false",
  "================Test Slice================",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "10,20,30,40,50",
  "20,30,40,50",
  "10,20,30,40,50",
  "30,40,50",
  "0",
  "0",
  "================Test IndexOf================",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "================Test LastIndexOf================",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "4",
  "-1",
  "-1",
  "3",
  "2",
  "-1",
  "-1",
  "-1",
  "-1",
  "================Test ReduceRight================",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "10",
  "20",
  "10 4 3 2 1",
  "NaN",
  "1",
  "undefined",
  "reduceRight failed. err: TypeError: out of range., code: undefined",
  "reduceRight failed. err: TypeError: the callbackfun is not callable., code: undefined",
  "================Test ToString================",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "================Test ToLocaleString================",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "10,20,30,40,50",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "1.000,2.000,3.000,4.000,5.000",
  "1\u202f000,2\u202f000,3\u202f000,4\u202f000,5\u202f000",
  "$123,456.79,$2,000.00",
  "123.456,79\u00a0$,2.000,00\u00a0$",
  "$123,456.79,$2,000.00",
  "123.456,79\u00a0$,2.000,00\u00a0$",
  "================Test Of================",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "true, array: [1,2,3]",
  "true, array: [1,2,3,4]",
  "================Test FindIndex================",
  "1",
  "1",
  "1",
  "1",
  "1",
  "-1",
  "-1",
  "-1",
  "-1",
  "================Test Find================",
  "-20",
  "-20",
  "-20",
  "-20",
  "-20",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "================Test Fill================",
  "4,4,4",
  "1,4,4",
  "1,4,3",
  "1,2,3",
  "4,2,3",
  "4,4,4",
  "1,4,4",
  "1,4,3",
  "1,2,3",
  "4,2,3",
  "4,4,4",
  "1,4,4",
  "1,4,3",
  "1,2,3",
  "4,2,3",
  "4,4,4",
  "1,4,4",
  "1,4,3",
  "1,2,3",
  "4,2,3",
  "4,4,4",
  "1,4,4",
  "1,4,3",
  "1,2,3",
  "4,2,3",
  "================Test Filter================",
  "true, filterd: [-10,-30,-50]",
  "true, filterd: [-10,-30,-50]",
  "true, filterd: [-10,-30,-50]",
  "true, filterd: [-10,-30,-50]",
  "true, filterd: [-10,-30,-50]",
  "true, filterd: []",
  "true, filterd: []",
  "true, filterd: []",
  "true, filterd: []",
  "================Test CopyWith================",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "true, copied: [1,2,3,2,3,6,7,8]",
  "1,2,3,2,3,4,5,6",
  "================Test Map================",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "true, mapped: [5,6,7]",
  "================Test Keys/Values/Entries================",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "key: 0, value: 10, entries: 0,10",
  "key: 1, value: 20, entries: 1,20",
  "key: 2, value: 30, entries: 2,30",
  "================Test ForEach================",
  "array[0] = 0",
  "array[1] = 1",
  "array[2] = 2",
  "array[3] = 3",
  "1,2",
  "1,2",
  "1,2",
  "1,2",
  "ForEach: BusinessError: Concurrent modification exception, errCode: 10200201",
  "================Test From================",
  "true, array: [1,2,3]",
  "1,2,3",
  "2,4,6",
  "2,4,6",
  "true, array: [1,2,3]",
  "1,2,3",
  "2,4,6",
  "2,4,6",
  "true, array: [1,2,3]",
  "1,2,3",
  "2,4,6",
  "2,4,6",
  "true, array: [1,2,3]",
  "1,2,3",
  "2,4,6",
  "2,4,6",
  "================Test Set================",
  "0,0,0,1,2,3,4,5",
  "0,0,0,1,2,3,0,0",
  "0,0,1,2,3,4,5,6",
  "0,0,1,2,3,4,5,6",
  "0,0,0,0,1,2,0,0",
  "0,0,0,0,1,2,0,0",
  "0,0,0,0,0,0,0,0,0,0,0",
  "1,1,1,1,1,1,1,1,1,1,1",
  "513,513,513,513,513,513,513,513,513,513,513",
  "65536,65536,65536,65536,65536,65536,65536,65536,65536,65536,65536",
  "================Test Freeze================",
  "Object.freeze error: TypeError: Cannot define property",
  "Object.freeze freeze empty array success",
  "Object.defineProperty error: TypeError: Cannot define property",
  "Add nonExistProp error: TypeError: Cannot add property \"nonExistProp\" in prevent extensions",
  "Add nonExistProp error: TypeError: Cannot add property \"nonExistProp\" in prevent extensions",
  "================Test Inheritance================",
  "array: [1,4,3,2,5], sorted: [1,2,3,4,5]",
  "length: 5, byteLength: 20",
  "BYTES_PER_ELEMENT: 4, 4",
  "array: [1,4,3,2,5], sorted: [1,2,3,4,5]",
  "length: 5, byteLength: 20",
  "BYTES_PER_ELEMENT: 4, 4",
  "================Test IC================",
  "SendableFloat64Array test IC success",
  "SendableFloat32Array test IC success",
  "SendableInt32Array test IC success",
  "SendableInt16Array test IC success",
  "SendableInt8Array test IC success",
  "SendableUint32Array test IC success",
  "SendableUint16Array test IC success",
  "SendableUint8Array test IC success",
  "SendableUint8ClampedArray test IC success",
  "================Test ArrayBuffer================",
  "SendableArrayBuffer length: 16",
  "SendableArrayBuffer sliced[0]: 42",
  "true",
  "true",
  "true",
  "SendableArrayBuffer SendableInt32Array isView: true",
  "SendableArrayBuffer Int8Array isView: false",
  "SubSendableArrayBuffer length: 20",
  "SubSendableArrayBuffer slicedSub[0]: 5",
  "SubSendableArrayBuffer SendableInt32Array isView: true",
  "SendableArrayBuffer Int8Array isView: false",
  "Reflect.apply slice success",
]);
test_end();
