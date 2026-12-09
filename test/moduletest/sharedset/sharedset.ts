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
 * @tc.name:sendableset
 * @tc.desc:test sendableset
 * @tc.type: FUNC
 * @tc.require: issue#I93TZC
 */

// @ts-nocheck
declare function print(str: any): string;

function FillSet(set: SendableSet): void {
  for (let i = 0; i < 5; i++) {
    set.add(i);
  }
}
let sharedSet: SendableSet = new SendableSet<number>();

// Basic tests
trace("===Basic test begin===")
FillSet(sharedSet);
trace("set size is " + sharedSet.size);
trace(SendableSet[Symbol.species] == SendableSet);
trace(SendableSet.name == 'SendableSet');
trace(SendableSet[Symbol.species] == Set);

const keyIter = sharedSet.keys();
let nextEntry = keyIter.next();
trace("keys next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = keyIter.next();
trace("keys next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = keyIter.next();
trace("keys next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = keyIter.next();
trace("keys next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = keyIter.next();
trace("keys next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = keyIter.next();
trace("keys next:" + nextEntry.value + ", done: " + nextEntry.done);

const valueIter = sharedSet.keys();
nextEntry = valueIter.next();
trace("values next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = valueIter.next();
trace("values next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = valueIter.next();
trace("values next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = valueIter.next();
trace("values next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = valueIter.next();
trace("values next:" + nextEntry.value + ", done: " + nextEntry.done);
nextEntry = valueIter.next();
trace("values next:" + nextEntry.value + ", done: " + nextEntry.done);

sharedSet.forEach((key: number, value: number, set: SendableSet) => {
  trace('set key[forEach]:' + 'key:' + key + ', value:' + value);
});

trace(sharedSet[Symbol.toStringTag] == 'SendableSet');
for (let iter of sharedSet[Symbol.iterator]()) {
  trace("set key[Symbol.iterator]:" + iter);
}
trace(sharedSet[Symbol.iterator] == sharedSet.values);
trace(sharedSet[Symbol.iterator] == sharedSet.keys);

trace(sharedSet.has(4));
sharedSet.add(4);
trace(sharedSet.size == 5);
trace(sharedSet.has(10));
sharedSet.add(10);
trace(sharedSet.size == 6);
trace(sharedSet.has(10));
sharedSet.delete(10);
trace(sharedSet.has(10));
trace(sharedSet.size == 5);
sharedSet.clear();
trace(sharedSet.size == 0);
try {
  sharedSet["extension"] = "value";
} catch(e) {
  trace("add extension(.): " + e);
}
try {
  sharedSet.extension = "value";
} catch(e) {
  trace("add extension([]): " + e);
}

trace("===Basic test end===");

// No Expected Concurrent modification exception while iterating using iterators
trace("===Concurrent modification during iteration Test(iterator) begin===")
sharedSet.clear();
FillSet(sharedSet);
trace("set size is " + sharedSet.size);

const iterator = sharedSet.entries();
for (const [key, _] of iterator) {
  trace("set key[for-of]: " + key);
}
try {
  const iterator = sharedSet.entries();
  for (const [key, _] of iterator) {
    if (key == 1) {
      sharedSet.add(key + 5);
    }
  }
  trace("Add Scenario[for-of] updated size: " + sharedSet.size);
} catch (e) {
  trace("Add Scenario[for-of]: " + e);
}
try {
  const iterator = sharedSet.entries();
  for (const [key, _] of iterator) {
    if (key % 2 == 0) {
      sharedSet.delete(key);
    }
  }
  trace("Delete Scenario[for-of] updated size: " + sharedSet.size);
} catch (e) {
  trace("Delete Scenario[for-of]: " + e);
}
try {
  const iterator = sharedSet.entries();
  for (const [key, _] of iterator) {
    sharedSet.clear();
  }
  trace("Clear Scenario[for-of] updated size: " + sharedSet.size);
} catch (e) {
  trace("Clear Scenario[for-of]: " + e);
}

sharedSet.clear();
FillSet(sharedSet);
trace("set size is " + sharedSet.size);
try {
  const iterator = sharedSet.entries();
  sharedSet.add(6);
  iterator.next();
  trace("Add Scenario[next()] updated size: " + sharedSet.size);
} catch (e) {
  trace("Add Scenario[next()]: " + e);
}
try {
  const iterator = sharedSet.entries();
  sharedSet.delete(6);
  iterator.next();
  trace("Delete Scenario[next()] updated size: " + sharedSet.size);
} catch (e) {
  trace("Delete Scenario[next()]: " + e);
}
try {
  const iterator = sharedSet.entries();
  sharedSet.clear();
  iterator.next();
  trace("Clear Scenario[next()] updated size: " + sharedSet.size);
} catch (e) {
  trace("Clear Scenario[next()]: " + e);
}
trace("===Concurrent modification during iteration Test(iterator) end===")

// Expected Concurrent modification exception while iterating using forEach
trace("===Concurrent modification during iteration Test(forEach) begin===")
sharedSet.clear();
FillSet(sharedSet);
trace("set size is " + sharedSet.size);
sharedSet.forEach((key: number, _: number, set: SendableSet) => {
  trace('set key[forEach]: ' + key);
});
try {
  sharedSet.forEach((key: number, _: number, set: SendableSet) => {
    set.add(key + 5);
  });
} catch (e) {
  trace("Add Scenario[forEach]: " + e + ", errCode: " + e.code);
}
try {
  sharedSet.forEach((key: number, _: number, set: SendableSet) => {
    if (key % 2 == 0) {
      set.delete(key);
    }
  });
} catch (e) {
  trace("Delete Scenario[forEach]: " + e + ", errCode: " + e.code);
}
try {
  sharedSet.forEach((key: number, _: number, set: SendableSet) => {
    set.clear();
  });
} catch (e) {
  trace("Clear Scenario[forEach]: " + e + ", errCode: " + e.code);
}
trace("===Concurrent modification during iteration Test(forEach) end===");

trace("===Type check begin===");
class SObject {
  constructor() {
    "use sendable"
  }
};

try {
  let sObj = new SObject();
  sharedSet = new SendableSet(['str', 1, sObj, undefined, true, null]);
  trace("sharedSet add[shared] element success");
} catch (e) {
  trace("sharedSet add[unshared]: " + e + ", errCode: " + e.code);
}

try {
  let obj = {}
  sharedSet = new SendableSet([obj]);
} catch (e) {
  trace("sharedSet add[unshared]: " + e + ", errCode: " + e.code);
}

try {
  let sym = Symbol("testSymbol")
  sharedSet = new SendableSet([sym, 2]);
} catch (e) {
  trace("sharedSet add[unshared]: " + e + ", errCode: " + e.code);
}

trace("=== An iterable object to convert to an ArkTS Set  begin===")
sharedSet.clear();
FillSet(sharedSet);
try {
  
  const iterator = sharedSet.entries();
  let sharedSet1: SendableSet = new SendableSet<>(iterator);
  sharedSet1.forEach((key: number, _: number, set: SendableSet) => {
    trace("set key[forEach]: " + key);
  })
} catch (e) {
  trace("SendableSetConstructor Scenario[next()]: " + e);
}

trace("===Type check end===");
assert_trace([
  "===Basic test begin===",
  "set size is 5",
  "true",
  "true",
  "false",
  "keys next:0, done: false",
  "keys next:1, done: false",
  "keys next:2, done: false",
  "keys next:3, done: false",
  "keys next:4, done: false",
  "keys next:undefined, done: true",
  "values next:0, done: false",
  "values next:1, done: false",
  "values next:2, done: false",
  "values next:3, done: false",
  "values next:4, done: false",
  "values next:undefined, done: true",
  "set key[forEach]:key:0, value:0",
  "set key[forEach]:key:1, value:1",
  "set key[forEach]:key:2, value:2",
  "set key[forEach]:key:3, value:3",
  "set key[forEach]:key:4, value:4",
  "true",
  "set key[Symbol.iterator]:0",
  "set key[Symbol.iterator]:1",
  "set key[Symbol.iterator]:2",
  "set key[Symbol.iterator]:3",
  "set key[Symbol.iterator]:4",
  "true",
  "true",
  "true",
  "true",
  "false",
  "true",
  "true",
  "false",
  "true",
  "true",
  "add extension(.): TypeError: Cannot add property \"extension\" in prevent extensions",
  "add extension([]): TypeError: Cannot add property \"extension\" in prevent extensions",
  "===Basic test end===",
  "===Concurrent modification during iteration Test(iterator) begin===",
  "set size is 5",
  "set key[for-of]: 0",
  "set key[for-of]: 1",
  "set key[for-of]: 2",
  "set key[for-of]: 3",
  "set key[for-of]: 4",
  "Add Scenario[for-of] updated size: 6",
  "Delete Scenario[for-of] updated size: 2",
  "Clear Scenario[for-of] updated size: 0",
  "set size is 5",
  "Add Scenario[next()] updated size: 6",
  "Delete Scenario[next()] updated size: 5",
  "Clear Scenario[next()] updated size: 0",
  "===Concurrent modification during iteration Test(iterator) end===",
  "===Concurrent modification during iteration Test(forEach) begin===",
  "set size is 5",
  "set key[forEach]: 0",
  "set key[forEach]: 1",
  "set key[forEach]: 2",
  "set key[forEach]: 3",
  "set key[forEach]: 4",
  "Add Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Delete Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Clear Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "===Concurrent modification during iteration Test(forEach) end===",
  "===Type check begin===",
  "sharedSet add[shared] element success",
  "sharedSet add[unshared]: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "sharedSet add[unshared]: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "=== An iterable object to convert to an ArkTS Set  begin===",
  "set key[forEach]: 0",
  "set key[forEach]: 1",
  "set key[forEach]: 2",
  "set key[forEach]: 3",
  "set key[forEach]: 4",
  "===Type check end===",
]);
test_end();
