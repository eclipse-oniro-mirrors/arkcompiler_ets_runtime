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
 * @tc.name:sendablemap
 * @tc.desc:test sendablemap
 * @tc.type: FUNC
 * @tc.require: issue#I93TZC
 */

// @ts-nocheck
declare function print(str: any): string;

function FillMap(map: SendableMap): void {
  for (let i = 0; i < 5; i++) {
    map.set(i, 'value' + i);
  }
}
let sharedMap: SendableMap = new SendableMap<number, string>();

// Basic tests
trace("===Basic test begin===")
FillMap(sharedMap);
trace("map size is " + sharedMap.size);
trace(SendableMap[Symbol.species] == SendableMap);
trace(SendableMap.name == 'SendableMap');
trace(SendableMap[Symbol.species] == Map);

const keyIter = sharedMap.keys();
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

const valueIter = sharedMap.values();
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

sharedMap.forEach((value: string, key: number, map: SendableMap) => {
  trace('map key[forEach]:' + 'key:' + key + ', value:' + value);
});

trace(sharedMap[Symbol.toStringTag] == 'SendableMap');
for (let iter of sharedMap[Symbol.iterator]()) {
  trace("map key[Symbol.iterator]:" + iter);
}
for (let [key, value] of sharedMap.entries()) {
  trace("map entries:[" + key +", " + value + "]");
}
trace(sharedMap[Symbol.iterator] == sharedMap.entries);
trace(sharedMap[Symbol.iterator] == sharedMap.keys);
trace(sharedMap[Symbol.iterator] == sharedMap.values);

trace(sharedMap.has(4));
sharedMap.set(4, "value4");
trace(sharedMap.size == 5);
trace(sharedMap.has(10));
sharedMap.set(10, "value10");
trace(sharedMap.get(10) == "value10");
trace(sharedMap.size == 6);
trace(sharedMap.has(10));
sharedMap.delete(10);
trace(sharedMap.has(10));
trace(sharedMap.size == 5);
sharedMap.clear();
trace(sharedMap.size == 0);
trace("===Basic test end===");

// No expected Concurrent modification exception while iterating using iterators
trace("===Concurrent modification during iteration Test(iterator) begin===")
sharedMap.clear();
FillMap(sharedMap);
trace("map size is " + sharedMap.size);

const iterator = sharedMap.entries();
for (const [key, _] of iterator) {
  trace("map key[for-of]: " + key);
}
try {
  const iterator = sharedMap.entries();
  for (const [key, _] of iterator) {
    if (key == 1) {
      sharedMap.set(key + 5, "value" + key + 5);
    }
  }
  trace("Set Scenario[for-of] updated size: " + sharedMap.size);
} catch (e) {
  trace("Set Scenario[for-of]: " + e);
}
try {
  const iterator = sharedMap.entries();
  for (const [key, _] of iterator) {
    if (key % 2 == 0) {
      sharedMap.delete(key);
    }
  }
  trace("Delete Scenario[for-of] updated size: " + sharedMap.size);
} catch (e) {
  trace("Delete Scenario[for-of]: " + e);
}
try {
  const iterator = sharedMap.entries();
  for (const [key, _] of iterator) {
    sharedMap.clear();
  }
  trace("Clear Scenario[for-of] updated size: " + sharedMap.size);
} catch (e) {
  trace("Clear Scenario[for-of]: " + e);
}

sharedMap.clear();
FillMap(sharedMap);
trace("map size is " + sharedMap.size);
try {
  const iterator = sharedMap.entries();
  sharedMap.set(6, "value6");
  iterator.next();
  trace("Set Scenario[next()] updated size: " + sharedMap.size);
} catch (e) {
  trace("Set Scenario[next()]: " + e);
}
try {
  const iterator = sharedMap.entries();
  sharedMap.delete(6);
  iterator.next();
  trace("Delete Scenario[next()] updated size: " + sharedMap.size);
} catch (e) {
  trace("Delete Scenario[next()]: " + e);
}
try {
  const iterator = sharedMap.entries();
  sharedMap.clear();
  iterator.next();
  trace("Clear Scenario[next()] updated size: " + sharedMap.size);
} catch (e) {
  trace("Clear Scenario[next()]: " + e);
}
trace("===Concurrent modification during iteration Test(iterator) end===")

// Expected Concurrent modification exception while iterating using forEach
trace("===Concurrent modification during iteration Test(forEach) begin===")
sharedMap.clear();
FillMap(sharedMap);
trace("map size is " + sharedMap.size);
sharedMap.forEach((_: string, key: number, map: SendableMap) => {
  trace('map key[forEach]: ' + key);
});
try {
  sharedMap.forEach((_: string, key: number, map: SendableMap) => {
    map.set(key + 5, 'value' + key + 5);
  });
} catch (e) {
  trace("Set Scenario[forEach]: " + e + ", errCode: " + e.code);
}
try {
  sharedMap.forEach((_: string, key: number, map: SendableMap) => {
    if (key % 2 == 0) {
      map.delete(key);
    }
  });
} catch (e) {
  trace("Delete Scenario[forEach]: " + e + ", errCode: " + e.code);
}
try {
  sharedMap.forEach((_: string, key: number, map: SendableMap) => {
    map.clear();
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
  sharedMap = new SendableMap([
    ['str', 1],
    [sObj, undefined],
    [true, null],
  ]);
  trace("sharedMap set[shared] element success");
} catch (e) {
  trace("sharedMap set[unshared]: " + e + ", errCode: " + e.code);
}

try {
  let obj = {}
  sharedMap = new SendableMap([
    ['str', 1],
    [obj, 2],
  ]);
} catch (e) {
  trace("sharedMap set[unshared]: " + e + ", errCode: " + e.code);
}

try {
  let sym = Symbol("testSymbol")
  sharedMap = new SendableMap([
    ['str', 1],
    [sym, 2],
  ]);
} catch (e) {
  trace("sharedMap set[unshared]: " + e + ", errCode: " + e.code);
}
trace("===Type check end===");

function TestSendableMapContainsValueInterface(): void {
  trace("Start Test SendableMap containsValue");

  trace("=== containsValue common usage case ===");
  let containsValueMap = new SendableMap([
    ['one', 1],
    ['nan', NaN],
    ['zero', +0],
    ['undefined', undefined],
  ]);
  trace("containsValue 1: " + containsValueMap.containsValue(1));
  trace("containsValue missing: " + containsValueMap.containsValue(2));
  trace("containsValue size unchanged: " + containsValueMap.size);
  for (const [key, value] of containsValueMap.entries()) {
    trace("containsValue entries:[" + key + ", " + value + "]");
  }

  trace("=== containsValue empty case ===");
  let emptyMap = new SendableMap();
  trace("containsValue empty: " + emptyMap.containsValue(1));

  trace("=== containsValue SameValueZero case ===");
  trace("containsValue NaN: " + containsValueMap.containsValue(NaN));
  trace("containsValue +0: " + containsValueMap.containsValue(+0));
  trace("containsValue -0: " + containsValueMap.containsValue(-0));

  trace("=== containsValue undefined/null case ===");
  trace("containsValue undefined: " + containsValueMap.containsValue(undefined));
  trace("containsValue null: " + containsValueMap.containsValue(null));
  let containsNullMap = new SendableMap([
    ['null', null],
  ]);
  trace("containsValue null hit: " + containsNullMap.containsValue(null));

  trace("=== containsValue duplicate value case ===");
  let containsDuplicateValueMap = new SendableMap([
    [1, 'same'],
    [2, 'same'],
  ]);
  trace("containsValue duplicate value: " + containsDuplicateValueMap.containsValue('same'));
  containsDuplicateValueMap.delete(1);
  trace("containsValue duplicate kept after delete: " + containsDuplicateValueMap.containsValue('same'));

  trace("=== containsValue deleted entry case ===");
  let containsDeletedSlotMap = new SendableMap([
    [1, 'deleted'],
    [2, 'kept'],
  ]);
  containsDeletedSlotMap.delete(1);
  trace("containsValue deleted slot: " + containsDeletedSlotMap.containsValue('deleted'));
  trace("containsValue kept after delete: " + containsDeletedSlotMap.containsValue('kept'));

  trace("=== containsValue object case ===");
  trace("containsValue unshared object: " + containsValueMap.containsValue({}));
  let sharedValue = new SObject();
  let containsObjectMap = new SendableMap([
    ['object', sharedValue],
  ]);
  trace("containsValue same sendable object: " + containsObjectMap.containsValue(sharedValue));
  trace("containsValue other sendable object: " + containsObjectMap.containsValue(new SObject()));

  trace("=== containsValue exception case ===");
  try {
    SendableMap.prototype.containsValue.call({});
  } catch (e) {
    trace("containsValue bind error: " + e + ", errCode: " + e.code);
  }
  const unboundContainsValue = containsValueMap.containsValue;
  const boundContainsValue = unboundContainsValue.bind({});
  try {
      trace("" + boundContainsValue(1));
  } catch (err) {
      trace("containsValue bind error: " + err + ", errCode: " + err.code);
  }

  trace("=== containsValue concurrent case ===");
  let concurrentApiMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  try {
    concurrentApiMap.forEach((value: string, key: number, map: SendableMap) => {
      trace("containsValue Scenario[forEach]: " + map.containsValue(value));
    });
  } catch (e) {
    trace("containsValue Scenario[forEach]: " + e + ", errCode: " + e.code);
  }
}

function TestSendableMapPutInterface(): void {
  trace("Start Test SendableMap put");

  trace("=== put common usage case ===");
  let putMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  trace("put missing old undefined: " + (putMap.put(3, 'three') === undefined));
  trace("put missing value: " + putMap.get(3));
  trace("put missing size: " + putMap.size);
  trace("put existing old: " + putMap.put(1, 'ONE'));
  trace("put existing value: " + putMap.get(1));
  trace("put existing size: " + putMap.size);
  for (const [key, value] of putMap.entries()) {
    trace("put entries:[" + key + ", " + value + "]");
  }

  trace("=== put SameValueZero case ===");
  let putSameValueZeroMap = new SendableMap();
  trace("put NaN first undefined: " + (putSameValueZeroMap.put(NaN, 'first') === undefined));
  trace("put NaN second old: " + putSameValueZeroMap.put(NaN, 'second'));
  trace("put NaN size: " + putSameValueZeroMap.size);
  trace("put NaN value: " + putSameValueZeroMap.get(NaN));
  trace("put +0 first undefined: " + (putSameValueZeroMap.put(+0, 'zero') === undefined));
  trace("put -0 old: " + putSameValueZeroMap.put(-0, 'minus zero'));
  trace("put zero size: " + putSameValueZeroMap.size);
  trace("put zero value: " + putSameValueZeroMap.get(+0));
  trace("put zero normal zero: " + putSameValueZeroMap.put(0, 'normal zero'));
  trace("put zero value: " + putSameValueZeroMap.get(0));

  trace("=== put undefined case ===");
  let putUndefinedMap = new SendableMap([
    ['a', undefined],
  ]);
  trace("put undefined existed: " + putUndefinedMap.has('a'));
  trace("put undefined old: " + (putUndefinedMap.put('a', 'A') === undefined));
  trace("put undefined value: " + putUndefinedMap.get('a'));

  trace("=== put exception case ===");
  try {
    new SendableMap().put({}, 'value');
  } catch (e) {
    trace("put non-sendable key: " + e + ", errCode: " + e.code);
  }
  try {
    new SendableMap().put('key', {});
  } catch (e) {
    trace("put non-sendable value: " + e + ", errCode: " + e.code);
  }
  try {
    SendableMap.prototype.put.call({}, 'key', 'value');
  } catch (e) {
    trace("put bind error: " + e + ", errCode: " + e.code);
  }
  const unboundPut = putMap.put;
  const boundPut = unboundPut.bind({});
  try {
      trace("" + boundPut('key','value'));
  } catch (err) {
      trace("put bind error: " + err + ", errCode: " + err.code);
  }

  trace("=== put concurrent case ===");
  let concurrentApiMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  try {
    concurrentApiMap.forEach((_: string, key: number, map: SendableMap) => {
      map.put(3, 'three');
    });
  } catch (e) {
    trace("Put Scenario[forEach]: " + e + ", errCode: " + e.code);
  }
}

class PutAllSubSendableMap<K, V> extends SendableMap {
  constructor(entries?: [K, V][] | null) {
    'use sendable';
    super(entries);
  }
}

class PutAllSubBuiltinMap<K, V> extends Map {
  constructor(entries?: [K, V][] | null) {
    super(entries);
  }
}

function TestSendableMapPutAllInterface(): void {
  trace("Start Test SendableMap putAll");

  trace("=== putAll common usage case ===");
  let putAllMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  let fromSendableMap = new SendableMap([
    [3, 'three'],
    [4, 'four'],
    [1, 'ONE'],
  ]);
  trace("putAll SendableMap return undefined: " + (putAllMap.putAll(fromSendableMap) === undefined));
  trace("putAll SendableMap size: " + putAllMap.size);
  for (const [key, value] of putAllMap.entries()) {
    trace("putAll SendableMap entries:[" + key + ", " + value + "]");
  }

  let fromBuiltinMap = new Map([
    [5, 'five'],
    [2, 'TWO'],
  ]);
  trace("putAll BuiltinMap return undefined: " + (putAllMap.putAll(fromBuiltinMap) === undefined));
  trace("putAll BuiltinMap size: " + putAllMap.size);
  for (const [key, value] of putAllMap.entries()) {
    trace("putAll BuiltinMap entries:[" + key + ", " + value + "]");
  }

  trace("=== putAll source immutable case ===");
  let immutableSendableSource = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  let immutableSendableReceiver = new SendableMap([
    [0, 'zero'],
  ]);
  immutableSendableReceiver.putAll(immutableSendableSource);
  trace("putAll SendableMap source size: " + immutableSendableSource.size);
  for (const [key, value] of immutableSendableSource.entries()) {
    trace("putAll SendableMap source entries:[" + key + ", " + value + "]");
  }
  let immutableBuiltinSource = new Map([
    [1, 'one'],
    [2, 'two'],
  ]);
  let immutableBuiltinReceiver = new SendableMap([
    [0, 'zero'],
  ]);
  immutableBuiltinReceiver.putAll(immutableBuiltinSource);
  trace("putAll BuiltinMap source size: " + immutableBuiltinSource.size);
  for (const [key, value] of immutableBuiltinSource.entries()) {
    trace("putAll BuiltinMap source entries:[" + key + ", " + value + "]");
  }

  trace("=== putAll empty and self case ===");
  let emptyCaseMap = new SendableMap([
    [1, 'one'],
  ]);
  emptyCaseMap.putAll(new SendableMap());
  emptyCaseMap.putAll(new Map());
  trace("putAll empty size: " + emptyCaseMap.size);
  trace("putAll self return undefined: " + (emptyCaseMap.putAll(emptyCaseMap) === undefined));
  trace("putAll self size: " + emptyCaseMap.size);
  for (const [key, value] of emptyCaseMap.entries()) {
    trace("putAll self entries:[" + key + ", " + value + "]");
  }

  trace("=== putAll SameValueZero case ===");
  let putAllSameValueZeroMap = new SendableMap([
    [NaN, 'nan'],
    [+0, 'zero'],
  ]);
  putAllSameValueZeroMap.putAll(new Map([
    [NaN, 'NAN'],
    [-0, 'minus zero'],
  ]));
  trace("putAll NaN value: " + putAllSameValueZeroMap.get(NaN));
  trace("putAll zero value: " + putAllSameValueZeroMap.get(+0));
  trace("putAll SameValueZero size: " + putAllSameValueZeroMap.size);

  trace("=== putAll undefined/null case ===");
  let putAllUndefinedNullMap = new SendableMap();
  putAllUndefinedNullMap.putAll(new Map([
    [undefined, 'undefined key'],
    [null, 'null key'],
    ['undefined value', undefined],
    ['null value', null],
  ]));
  trace("putAll undefined key: " + putAllUndefinedNullMap.get(undefined));
  trace("putAll null key: " + putAllUndefinedNullMap.get(null));
  trace("putAll undefined value: " + (putAllUndefinedNullMap.get('undefined value') === undefined));
  trace("putAll null value: " + (putAllUndefinedNullMap.get('null value') === null));
  trace("putAll undefined/null size: " + putAllUndefinedNullMap.size);

  trace("=== putAll deleted source entry case ===");
  let sourceWithDeletedEntry = new SendableMap([
    [1, 'deleted'],
    [2, 'two'],
    [3, 'three'],
  ]);
  sourceWithDeletedEntry.delete(1);
  sourceWithDeletedEntry.put(4, 'four');
  let putAllDeletedEntryMap = new SendableMap();
  putAllDeletedEntryMap.putAll(sourceWithDeletedEntry);
  for (const [key, value] of putAllDeletedEntryMap.entries()) {
    trace("putAll deleted source entries:[" + key + ", " + value + "]");
  }
  let builtinSourceWithDeletedEntry = new Map([
    [1, 'deleted'],
    [2, 'two'],
    [3, 'three'],
  ]);
  builtinSourceWithDeletedEntry.delete(1);
  builtinSourceWithDeletedEntry.delete(3);
  builtinSourceWithDeletedEntry.set(4, 'four');
  let putAllBuiltinDeletedEntryMap = new SendableMap();
  putAllBuiltinDeletedEntryMap.putAll(builtinSourceWithDeletedEntry);
  for (const [key, value] of putAllBuiltinDeletedEntryMap.entries()) {
    trace("putAll deleted BuiltinMap source entries:[" + key + ", " + value + "]");
  }

  trace("=== putAll subclass case ===");
  let subPutAllReceiver = new PutAllSubSendableMap([
    [1, 'one'],
  ]);
  subPutAllReceiver.putAll(new PutAllSubSendableMap([
    [2, 'two'],
  ]));
  subPutAllReceiver.putAll(new PutAllSubBuiltinMap([
    [3, 'three'],
  ]));
  trace("putAll subclass size: " + subPutAllReceiver.size);
  for (const [key, value] of subPutAllReceiver.entries()) {
    trace("putAll subclass entries:[" + key + ", " + value + "]");
  }
  trace("putAll subclass self return undefined: " + (subPutAllReceiver.putAll(subPutAllReceiver) === undefined));
  trace("putAll subclass self size: " + subPutAllReceiver.size);
  for (const [key, value] of subPutAllReceiver.entries()) {
    trace("putAll subclass self entries:[" + key + ", " + value + "]");
  }
  let subPutAllReceiver2 = new PutAllSubSendableMap([
    [1, 'one'],
  ]);
  subPutAllReceiver2.putAll(new SendableMap([
    [2, 'two'],
  ]));
  subPutAllReceiver2.putAll(new Map([
    [3, 'three'],
  ]));
  trace("putAll subclass size: " + subPutAllReceiver2.size);
  for (const [key, value] of subPutAllReceiver2.entries()) {
    trace("putAll subclass entries:[" + key + ", " + value + "]");
  }
  let putAllReceiver = new SendableMap([
    [1, 'one'],
  ]);
  putAllReceiver.putAll(new PutAllSubSendableMap([
    [2, 'two'],
  ]));
  putAllReceiver.putAll(new PutAllSubBuiltinMap([
    [3, 'three'],
  ]));
  trace("putAll subclass size: " + putAllReceiver.size);
  for (const [key, value] of putAllReceiver.entries()) {
    trace("putAll subclass entries:[" + key + ", " + value + "]");
  }

  trace("=== putAll exception case ===");
  let putAllPartialKeyMap = new SendableMap([
    ['origin', 'origin'],
  ]);
  try {
    putAllPartialKeyMap.putAll(new Map([
      ['ok', 'ok'],
      [{}, 'bad'],
      ['after', 'after'],
    ]));
  } catch (e) {
    trace("putAll non-sendable key: " + e + ", errCode: " + e.code);
  }
  trace("putAll partial key size: " + putAllPartialKeyMap.size);
  for (const [key, value] of putAllPartialKeyMap.entries()) {
    trace("putAll partial key entries:[" + key + ", " + value + "]");
  }

  let putAllPartialValueMap = new SendableMap([
    ['origin', 'origin'],
  ]);
  try {
    putAllPartialValueMap.putAll(new Map([
      ['ok', 'ok'],
      ['bad', {}],
      ['after', 'after'],
    ]));
  } catch (e) {
    trace("putAll non-sendable value: " + e + ", errCode: " + e.code);
  }
  trace("putAll partial value size: " + putAllPartialValueMap.size);
  for (const [key, value] of putAllPartialValueMap.entries()) {
    trace("putAll partial value entries:[" + key + ", " + value + "]");
  }

  let invalidPutAllInputs = [
    ['undefined', undefined],
    ['null', null],
    ['array', [[1, 'one']]],
    ['arrayLike', { 0: [1, 'one'], length: 1 }],
    ['plain object', { 1: 'one' }],
    ['custom iterable', { [Symbol.iterator]: function() { return new Map([[1, 'one']]).entries(); } }],
    ['MapIterator', new Map([[1, 'one']]).entries()],
    ['SendableMapIterator', new SendableMap([[1, 'one']]).entries()],
    ['WeakMap', new WeakMap([[{}, 'value']])],
    ['primitive', 1],
  ];
  try {
    new SendableMap().putAll();
  } catch (e) {
    trace("putAll invalid missing: " + e);
  }
  for (const [label, input] of invalidPutAllInputs) {
    try {
      new SendableMap().putAll(input);
    } catch (e) {
      trace("putAll invalid " + label + ": " + e);
    }
  }

  let invalidReceiverEntriesMap = new SendableMap([
    [1, 'one'],
  ]);
  try {
    invalidReceiverEntriesMap.putAll(invalidReceiverEntriesMap.entries());
  } catch (e) {
    trace("putAll invalid receiver.entries: " + e);
  }

  try {
    SendableMap.prototype.putAll.call({}, new Map([
      [1, 'one'],
    ]));
  } catch (e) {
    trace("putAll bind error: " + e + ", errCode: " + e.code);
  }
  const unboundPutAll = putAllMap.putAll;
  const boundPutAll = unboundPutAll.bind({});
  try {
      trace("" + boundPutAll(new Map([
        [1, 'one'],
      ])));
  } catch (err) {
      trace("putAll bind error: " + err + ", errCode: " + err.code);
  }
  let prototypeCallMap = new SendableMap([
    [1, 'one'],
  ]);
  trace("putAll prototype call return undefined: " +
    (SendableMap.prototype.putAll.call(prototypeCallMap, new Map([[2, 'two']])) === undefined));
  trace("putAll prototype call size: " + prototypeCallMap.size);

  trace("=== putAll concurrent case ===");
  let concurrentApiMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  try {
    concurrentApiMap.forEach((_: string, key: number, map: SendableMap) => {
      map.putAll(new Map([
        [3, 'three'],
      ]));
    });
  } catch (e) {
    trace("PutAll Scenario[forEach]: " + e + ", errCode: " + e.code);
  }
  let concurrentApiSelfMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  try {
    concurrentApiSelfMap.forEach((_value: string, _key: number, map: SendableMap) => {
      map.putAll(concurrentApiSelfMap);
    });
  } catch (e) {
    trace("PutAll Scenario[forEach self]: " + e + ", errCode: " + e.code);
  }
}

function TestSendableMapRemoveInterface(): void {
  trace("Start Test SendableMap remove");

  trace("=== remove common usage case ===");
  let removeMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
    ['undefined', undefined],
  ]);
  trace("remove existing old: " + removeMap.remove(1));
  trace("remove existing has: " + removeMap.has(1));
  trace("remove existing size: " + removeMap.size);
  trace("remove missing undefined: " + (removeMap.remove(99) === undefined));
  trace("remove missing size: " + removeMap.size);
  for (const [key, value] of removeMap.entries()) {
    trace("remove missing entries:[" + key + ", " + value + "]");
  }

  trace("=== remove undefined case ===");
  trace("remove undefined existed: " + removeMap.has('undefined'));
  trace("remove undefined old: " + (removeMap.remove('undefined') === undefined));
  trace("remove undefined has: " + removeMap.has('undefined'));

  trace("=== remove SameValueZero case ===");
  let removeSameValueZeroMap = new SendableMap([
    [NaN, 'nan'],
    [+0, 'zero'],
  ]);
  trace("remove NaN old: " + removeSameValueZeroMap.remove(NaN));
  trace("remove NaN has: " + removeSameValueZeroMap.has(NaN));
  trace("remove -0 old: " + removeSameValueZeroMap.remove(-0));
  trace("remove zero has: " + removeSameValueZeroMap.has(+0));

  trace("=== remove object case ===");
  let key1 = new SObject();
  let key2 = new SObject();
  let removeObjectMap = new SendableMap([
    [key1, 'value'],
  ]);
  trace("remove other sendable object: " + (removeObjectMap.remove(key2) === undefined));
  trace("remove same sendable object: " + removeObjectMap.remove(key1));

  trace("=== remove exception case ===");
  try {
    SendableMap.prototype.remove.call({}, 'key');
  } catch (e) {
    trace("remove bind error: " + e + ", errCode: " + e.code);
  }
  const unboundRemove = removeMap.remove;
  const boundRemove = unboundRemove.bind({});
  try {
      trace("" + boundRemove(1));
  } catch (err) {
      trace("remove bind error: " + err + ", errCode: " + err.code);
  }

  trace("=== remove concurrent case ===");
  let concurrentApiMap = new SendableMap([
    [1, 'one'],
    [2, 'two'],
  ]);
  try {
    concurrentApiMap.forEach((_: string, key: number, map: SendableMap) => {
      map.remove(key);
    });
  } catch (e) {
    trace("Remove Scenario[forEach]: " + e + ", errCode: " + e.code);
  }
}

TestSendableMapContainsValueInterface();
TestSendableMapPutInterface();
TestSendableMapPutAllInterface();
TestSendableMapRemoveInterface();

trace("===Class inheritance test begin ===");
class SubSendableMap<K, V> extends SendableMap {
  desc: string = "I'am SubSendableMap";
  constructor(entries?: [K, V][] | null) {
    'use sendable';
    super(entries);
  }
}

let subSendableMap = new SubSendableMap<number, string>();
subSendableMap.set(1, 'one');
trace(subSendableMap.has(1));
trace(subSendableMap.size);
trace(subSendableMap.containsValue('one'));
trace(subSendableMap.put(1, 'ONE'));
trace(subSendableMap.get(1));
trace(subSendableMap.remove(1));
trace(subSendableMap.has(1));

try {
  subSendableMap['extension'] = 'value';
} catch(e) {
  trace("add extension(.): " + e);
}
try {
  subSendableMap.extension = 'value';
} catch(e) {
  trace("add extension([]): " + e);
}

try {
  let obj = {};
  subSendableMap = new SubSendableMap<string, Object>([['object', obj]]);
  trace(subSendableMap.size);
} catch (e) {
  trace('SubSendableMap set[unshared]: ' + e + ', errCode: ' + e.code);
}

subSendableMap = new SubSendableMap<number, string>([
  [1, 'one'],
  [2, 'two'],
  [3, 'three'],
]);
trace(subSendableMap.size);
for (const [key, value] of subSendableMap.entries()) {
  trace('SubSendableMap [key, value][for-of]: ' + '[' + key + ', ' + value + ']');
}

try {
  subSendableMap.forEach((value: string, key: number, map: SubSendableMap) => {
    if (key % 2 == 0) {
      map.delete(key);
    }
  });
} catch (e) {
  trace('SubSendableMap Delete Scenario[forEach]: ' + e + ', errCode: ' + e.code);
}

class SubSubSendableMap<K, V> extends SubSendableMap {
  constructor(entries?: [K, V][] | null) {
    'use sendable';
    super(entries);
  }
}

let subSubSendableMap = new SubSubSendableMap<number, string>();
subSubSendableMap.set(1, 'one');
trace(subSubSendableMap.has(1));
trace(subSubSendableMap.size);
trace(subSubSendableMap.containsValue('one'));
trace(subSubSendableMap.put(1, 'ONE'));
trace(subSubSendableMap.get(1));
trace(subSubSendableMap.remove(1));
trace(subSubSendableMap.has(1));

try {
  let obj = {};
  subSubSendableMap = new SubSubSendableMap<string, Object>([['object', obj]]);
  trace(subSubSendableMap.size);
} catch (e) {
  trace('SubSubSendableMap set[unshared]: ' + e + ', errCode: ' + e.code);
}

subSubSendableMap = new SubSubSendableMap<number, string>([
  [1, 'one'],
  [2, 'two'],
  [3, 'three'],
]);
trace(subSendableMap.size);
for (const [key, value] of subSendableMap.entries()) {
  trace('SubSubSendableMap [key, value][for-of]: ' + '[' + key + ', ' + value + ']');
}

try {
  subSubSendableMap.forEach((value: string, key: number, map: SubSubSendableMap) => {
    if (key % 2 == 0) {
      map.delete(key);
    }
  });
} catch (e) {
  trace('SubSubSendableMap Delete Scenario[forEach]: ' + e + ', errCode: ' + e.code);
}

trace("=== An iterable object to convert to an ArkTS Map begin===")
sharedMap.clear();
FillMap(sharedMap);
trace("map size is " + sharedMap.size);
try {
  const iterator = sharedMap.entries();
  let sharedMap1: SendableMap = new SendableMap(iterator);
  sharedMap1.forEach((value: string, key: number, map: SendableMap) => {
    trace("map key[forEach]:" + "key:" + key + ", value:" + value);
  });
} catch (e) {
  trace("SendableMapConstructor Scenario[next()]: " + e);
}

trace("===Class inheritance test end ===");
assert_trace([
  "===Basic test begin===",
  "map size is 5",
  "true",
  "true",
  "false",
  "keys next:0, done: false",
  "keys next:1, done: false",
  "keys next:2, done: false",
  "keys next:3, done: false",
  "keys next:4, done: false",
  "keys next:undefined, done: true",
  "values next:value0, done: false",
  "values next:value1, done: false",
  "values next:value2, done: false",
  "values next:value3, done: false",
  "values next:value4, done: false",
  "values next:undefined, done: true",
  "map key[forEach]:key:0, value:value0",
  "map key[forEach]:key:1, value:value1",
  "map key[forEach]:key:2, value:value2",
  "map key[forEach]:key:3, value:value3",
  "map key[forEach]:key:4, value:value4",
  "true",
  "map key[Symbol.iterator]:0,value0",
  "map key[Symbol.iterator]:1,value1",
  "map key[Symbol.iterator]:2,value2",
  "map key[Symbol.iterator]:3,value3",
  "map key[Symbol.iterator]:4,value4",
  "map entries:[0, value0]",
  "map entries:[1, value1]",
  "map entries:[2, value2]",
  "map entries:[3, value3]",
  "map entries:[4, value4]",
  "true",
  "false",
  "false",
  "true",
  "true",
  "false",
  "true",
  "true",
  "true",
  "false",
  "true",
  "true",
  "===Basic test end===",
  "===Concurrent modification during iteration Test(iterator) begin===",
  "map size is 5",
  "map key[for-of]: 0",
  "map key[for-of]: 1",
  "map key[for-of]: 2",
  "map key[for-of]: 3",
  "map key[for-of]: 4",
  "Set Scenario[for-of] updated size: 6",
  "Delete Scenario[for-of] updated size: 2",
  "Clear Scenario[for-of] updated size: 0",
  "map size is 5",
  "Set Scenario[next()] updated size: 6",
  "Delete Scenario[next()] updated size: 5",
  "Clear Scenario[next()] updated size: 0",
  "===Concurrent modification during iteration Test(iterator) end===",
  "===Concurrent modification during iteration Test(forEach) begin===",
  "map size is 5",
  "map key[forEach]: 0",
  "map key[forEach]: 1",
  "map key[forEach]: 2",
  "map key[forEach]: 3",
  "map key[forEach]: 4",
  "Set Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Delete Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Clear Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "===Concurrent modification during iteration Test(forEach) end===",
  "===Type check begin===",
  "sharedMap set[shared] element success",
  "sharedMap set[unshared]: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "sharedMap set[unshared]: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "===Type check end===",
  "Start Test SendableMap containsValue",
  "=== containsValue common usage case ===",
  "containsValue 1: true",
  "containsValue missing: false",
  "containsValue size unchanged: 4",
  "containsValue entries:[one, 1]",
  "containsValue entries:[nan, NaN]",
  "containsValue entries:[zero, 0]",
  "containsValue entries:[undefined, undefined]",
  "=== containsValue empty case ===",
  "containsValue empty: false",
  "=== containsValue SameValueZero case ===",
  "containsValue NaN: true",
  "containsValue +0: true",
  "containsValue -0: true",
  "=== containsValue undefined/null case ===",
  "containsValue undefined: true",
  "containsValue null: false",
  "containsValue null hit: true",
  "=== containsValue duplicate value case ===",
  "containsValue duplicate value: true",
  "containsValue duplicate kept after delete: true",
  "=== containsValue deleted entry case ===",
  "containsValue deleted slot: false",
  "containsValue kept after delete: true",
  "=== containsValue object case ===",
  "containsValue unshared object: false",
  "containsValue same sendable object: true",
  "containsValue other sendable object: false",
  "=== containsValue exception case ===",
  "containsValue bind error: BusinessError: The containsValue method cannot be bound., errCode: 10200011",
  "containsValue bind error: BusinessError: The containsValue method cannot be bound., errCode: 10200011",
  "=== containsValue concurrent case ===",
  "containsValue Scenario[forEach]: true",
  "containsValue Scenario[forEach]: true",
  "Start Test SendableMap put",
  "=== put common usage case ===",
  "put missing old undefined: true",
  "put missing value: three",
  "put missing size: 3",
  "put existing old: one",
  "put existing value: ONE",
  "put existing size: 3",
  "put entries:[1, ONE]",
  "put entries:[2, two]",
  "put entries:[3, three]",
  "=== put SameValueZero case ===",
  "put NaN first undefined: true",
  "put NaN second old: first",
  "put NaN size: 1",
  "put NaN value: second",
  "put +0 first undefined: true",
  "put -0 old: zero",
  "put zero size: 2",
  "put zero value: minus zero",
  "put zero normal zero: minus zero",
  "put zero value: normal zero",
  "=== put undefined case ===",
  "put undefined existed: true",
  "put undefined old: true",
  "put undefined value: A",
  "=== put exception case ===",
  "put non-sendable key: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "put non-sendable value: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "put bind error: BusinessError: The put method cannot be bound., errCode: 10200011",
  "put bind error: BusinessError: The put method cannot be bound., errCode: 10200011",
  "=== put concurrent case ===",
  "Put Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Start Test SendableMap putAll",
  "=== putAll common usage case ===",
  "putAll SendableMap return undefined: true",
  "putAll SendableMap size: 4",
  "putAll SendableMap entries:[1, ONE]",
  "putAll SendableMap entries:[2, two]",
  "putAll SendableMap entries:[3, three]",
  "putAll SendableMap entries:[4, four]",
  "putAll BuiltinMap return undefined: true",
  "putAll BuiltinMap size: 5",
  "putAll BuiltinMap entries:[1, ONE]",
  "putAll BuiltinMap entries:[2, TWO]",
  "putAll BuiltinMap entries:[3, three]",
  "putAll BuiltinMap entries:[4, four]",
  "putAll BuiltinMap entries:[5, five]",
  "=== putAll source immutable case ===",
  "putAll SendableMap source size: 2",
  "putAll SendableMap source entries:[1, one]",
  "putAll SendableMap source entries:[2, two]",
  "putAll BuiltinMap source size: 2",
  "putAll BuiltinMap source entries:[1, one]",
  "putAll BuiltinMap source entries:[2, two]",
  "=== putAll empty and self case ===",
  "putAll empty size: 1",
  "putAll self return undefined: true",
  "putAll self size: 1",
  "putAll self entries:[1, one]",
  "=== putAll SameValueZero case ===",
  "putAll NaN value: NAN",
  "putAll zero value: minus zero",
  "putAll SameValueZero size: 2",
  "=== putAll undefined/null case ===",
  "putAll undefined key: undefined key",
  "putAll null key: null key",
  "putAll undefined value: true",
  "putAll null value: true",
  "putAll undefined/null size: 4",
  "=== putAll deleted source entry case ===",
  "putAll deleted source entries:[2, two]",
  "putAll deleted source entries:[3, three]",
  "putAll deleted source entries:[4, four]",
  "putAll deleted BuiltinMap source entries:[2, two]",
  "putAll deleted BuiltinMap source entries:[4, four]",
  "=== putAll subclass case ===",
  "putAll subclass size: 3",
  "putAll subclass entries:[1, one]",
  "putAll subclass entries:[2, two]",
  "putAll subclass entries:[3, three]",
  "putAll subclass self return undefined: true",
  "putAll subclass self size: 3",
  "putAll subclass self entries:[1, one]",
  "putAll subclass self entries:[2, two]",
  "putAll subclass self entries:[3, three]",
  "putAll subclass size: 3",
  "putAll subclass entries:[1, one]",
  "putAll subclass entries:[2, two]",
  "putAll subclass entries:[3, three]",
  "putAll subclass size: 3",
  "putAll subclass entries:[1, one]",
  "putAll subclass entries:[2, two]",
  "putAll subclass entries:[3, three]",
  "=== putAll exception case ===",
  "putAll non-sendable key: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "putAll partial key size: 2",
  "putAll partial key entries:[origin, origin]",
  "putAll partial key entries:[ok, ok]",
  "putAll non-sendable value: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "putAll partial value size: 2",
  "putAll partial value entries:[origin, origin]",
  "putAll partial value entries:[ok, ok]",
  "putAll invalid missing: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid undefined: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid null: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid array: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid arrayLike: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid plain object: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid custom iterable: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid MapIterator: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid SendableMapIterator: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid WeakMap: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid primitive: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll invalid receiver.entries: BusinessError: Parameter error.Only accept Map or SendableMap.",
  "putAll bind error: BusinessError: The putAll method cannot be bound., errCode: 10200011",
  "putAll bind error: BusinessError: The putAll method cannot be bound., errCode: 10200011",
  "putAll prototype call return undefined: true",
  "putAll prototype call size: 2",
  "=== putAll concurrent case ===",
  "PutAll Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "PutAll Scenario[forEach self]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "Start Test SendableMap remove",
  "=== remove common usage case ===",
  "remove existing old: one",
  "remove existing has: false",
  "remove existing size: 2",
  "remove missing undefined: true",
  "remove missing size: 2",
  "remove missing entries:[2, two]",
  "remove missing entries:[undefined, undefined]",
  "=== remove undefined case ===",
  "remove undefined existed: true",
  "remove undefined old: true",
  "remove undefined has: false",
  "=== remove SameValueZero case ===",
  "remove NaN old: nan",
  "remove NaN has: false",
  "remove -0 old: zero",
  "remove zero has: false",
  "=== remove object case ===",
  "remove other sendable object: true",
  "remove same sendable object: value",
  "=== remove exception case ===",
  "remove bind error: BusinessError: The remove method cannot be bound., errCode: 10200011",
  "remove bind error: BusinessError: The remove method cannot be bound., errCode: 10200011",
  "=== remove concurrent case ===",
  "Remove Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "===Class inheritance test begin ===",
  "true",
  "1",
  "true",
  "one",
  "ONE",
  "ONE",
  "false",
  "add extension(.): TypeError: Cannot add property \"extension\" in prevent extensions",
  "add extension([]): TypeError: Cannot add property \"extension\" in prevent extensions",
  "SubSendableMap set[unshared]: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "3",
  "SubSendableMap [key, value][for-of]: [1, one]",
  "SubSendableMap [key, value][for-of]: [2, two]",
  "SubSendableMap [key, value][for-of]: [3, three]",
  "SubSendableMap Delete Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "true",
  "1",
  "true",
  "one",
  "ONE",
  "ONE",
  "false",
  "SubSubSendableMap set[unshared]: BusinessError: Parameter error. Only accept sendable value., errCode: 401",
  "3",
  "SubSubSendableMap [key, value][for-of]: [1, one]",
  "SubSubSendableMap [key, value][for-of]: [2, two]",
  "SubSubSendableMap [key, value][for-of]: [3, three]",
  "SubSubSendableMap Delete Scenario[forEach]: BusinessError: Concurrent modification exception, errCode: 10200201",
  "=== An iterable object to convert to an ArkTS Map begin===",
  "map size is 5",
  "map key[forEach]:key:0, value:value0",
  "map key[forEach]:key:1, value:value1",
  "map key[forEach]:key:2, value:value2",
  "map key[forEach]:key:3, value:value3",
  "map key[forEach]:key:4, value:value4",
  "===Class inheritance test end ===",
]);
test_end();
