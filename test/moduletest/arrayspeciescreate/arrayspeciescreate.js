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

class CustomArray extends Array {}

// define Symbol.species, then the ArraySpeciesCreate for Array will use CustomArray
Object.defineProperty(Array, Symbol.species, {value: CustomArray})

function testSpeciesEffect(custom) {
    // Array.prototype.concat
    let result = custom.concat([4, 5]);
    assert_true(result instanceof CustomArray);

    // Array.prototype.map
    result = custom.map(x => x * 2);
    assert_true(result instanceof CustomArray);

    // Array.prototype.filter
    result = custom.filter(x => x > 1);
    assert_true(result instanceof CustomArray);

    // Array.prototype.slice
    result = custom.slice(1);
    assert_true(result instanceof CustomArray);

    // Array.prototype.flatMap
    result = custom.flatMap(x => [x, x * 2]);
    assert_true(result instanceof CustomArray);

    // Array.prototype.flat
    result = custom.flat();
    assert_true(result instanceof CustomArray);

    // Array.prototype.splice
    result = custom.splice(1,2,3);
    assert_true(result instanceof CustomArray);

    // Array.prototype.toReversed
    result = custom.toReversed();
    assert_true(result instanceof Array);

    // Array.prototype.toSorted
    result = custom.toSorted();
    assert_true(result instanceof Array);

    // Array.prototype.toSpliced
    result = custom.toSpliced(0,1);
    assert_true(result instanceof Array);

    // Array.prototype.with
    result = custom.with(0,1);
    assert_true(result instanceof Array);
}

// test unstable array
let unstableArray = new Array(2000);
testSpeciesEffect(unstableArray)

// test stable array
let stableArray = new Array(1, 2, 3);
testSpeciesEffect(stableArray)
test_end();
