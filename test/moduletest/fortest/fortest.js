/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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
 * @tc.name:fortest
 * @tc.desc:test for
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
let a = '*'
let s = ''

let starOut = []
for (let i = 0; i < 10; i++) {
    s += a
    starOut.push(s)
}
assert_equal(starOut.join("\n"), "*\n**\n***\n****\n*****\n******\n*******\n********\n*********\n**********");

let i = 10
let countOut = []
while (i > 0) {
    countOut.push(i);
    i--;
}
assert_equal(countOut.join("\n"), "10\n9\n8\n7\n6\n5\n4\n3\n2\n1");

function F0() {
}
const v5 = new F0();
for (let index = 0; index < 32; index++) {
    function F17() {
        this.__proto__ = v5;
    }
    const v28 = new F17();
    const v29 = "p" + index;
    v5[v29] = index;
}
let propOut = []
for (let k in v5) {
    propOut.push(k + " " + v5[k]);
}
assert_equal(propOut.join("\n"), "p0 0\np1 1\np2 2\np3 3\np4 4\np5 5\np6 6\np7 7\np8 8\np9 9\np10 10\np11 11\np12 12\np13 13\np14 14\np15 15\np16 16\np17 17\np18 18\np19 19\np20 20\np21 21\np22 22\np23 23\np24 24\np25 25\np26 26\np27 27\np28 28\np29 29\np30 30\np31 31");

function f0(v1, v2) {
    try {
        v1();
    
        assert_unreachable();
    } catch (v5) {
        assert_equal(v5.toString(), v2);
    }
}

try {
    var v0 = function () { }.bind();
} catch (e) {
}

try {
    Object.defineProperty(v0, "prototype", {
        get() {
            throw Error("OK");
        }
    });
} catch (e) {
}

try {
[Array, Date, Boolean, Number, String, RegExp, Error, Uint8Array, ArrayBuffer, Map, WeakMap, Set, WeakSet].
  forEach(function (v6) {
    f0(() => {
      Reflect.construct(v6, [], v0);
    }, `Error: OK`);
  });
} catch (e) {
}
test_end();
