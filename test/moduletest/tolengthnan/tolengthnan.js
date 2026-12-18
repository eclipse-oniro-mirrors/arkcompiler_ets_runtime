/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

// Regression for StubBuilder::ToLength NaN normalization. The AsmAction variant
// runs the asm interpreter, exercising the ArrayIteratorProtoNext builtin stub
// and the Array.from array-like path. Before the fix, ToLength(undefined/NaN)
// returned NaN, GetInt32OfTNumber(NaN) became INT32_MIN and the unsigned
// index<length check wrongly reported done:false (printed "false" below).

// NaN / undefined / non-positive length normalize to 0 -> immediately done.
print(Array.prototype[Symbol.iterator].call(true).next().done);
print(Array.prototype.values.call({}).next().done);
print(Array.prototype.values.call({ length: NaN }).next().done);
print(Array.prototype.values.call({ length: undefined }).next().done);
print(Array.prototype.values.call({ length: -0 }).next().done);
print(Array.prototype.values.call({ length: -1 }).next().done);
print(Array.prototype.values.call({ length: 0 }).next().done);

// Finite positive length keeps iterating.
print(Array.prototype.values.call({ length: 2 }).next().done);
print(Array.prototype.values.call({ length: 2.9 }).next().done);
print(Array.prototype.values.call({ 0: "a", length: 1 }).next().value);

// Array.from array-like path also relies on ToLength.
print(Array.from({}).length);
print(Array.from({ length: NaN }).length);
print(Array.from({ length: undefined }).length);
print(Array.from({ length: -3 }).length);
print(Array.from({ length: 2.9, 0: "a", 1: "b" }).length);

test_end();
