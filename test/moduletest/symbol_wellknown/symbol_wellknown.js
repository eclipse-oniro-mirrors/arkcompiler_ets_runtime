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
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * @tc.name:symbol_wellknown
 * @tc.desc:fill coverage gap for symbol_wellknown (assert-style)
 * @tc.type: FUNC
 */
// Coverage gap: Symbol.keyFor / Symbol.description / well-known symbols.
var s1 = Symbol.for("foo");
assert_equal(Symbol.keyFor(s1), "foo");
var s2 = Symbol("bar");
assert_equal(Symbol.keyFor(s2), undefined);
assert_equal(s2.description, "bar");
var s3 = Symbol();
assert_equal(s3.description, undefined);
assert_equal(typeof Symbol.iterator, "symbol");
assert_equal(typeof Symbol.asyncIterator, "symbol");
assert_equal(typeof Symbol.hasInstance, "symbol");
assert_equal(typeof Symbol.isConcatSpreadable, "symbol");
assert_equal(typeof Symbol.toPrimitive, "symbol");
assert_equal(typeof Symbol.toStringTag, "symbol");
assert_equal(typeof Symbol.unscopables, "symbol");
assert_equal(typeof Symbol.species, "symbol");
assert_equal(typeof Symbol.match, "symbol");
assert_equal(typeof Symbol.replace, "symbol");
assert_equal(typeof Symbol.search, "symbol");
assert_equal(typeof Symbol.split, "symbol");
assert_equal(typeof Symbol.matchAll, "symbol");
test_end();
