/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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
 * @tc.name:objectkeys
 * @tc.desc:test object keys
 * @tc.type: FUNC
 */

(function() {
    const a = {};
    Object.defineProperty(a, 'x', {
        value: 1,
        enumerable: false
    });
    let k = Object.keys(a);
    assert_equal(k.length, 0);
    a.y = 2;
    k = Object.keys(a);
    assert_equal(k.join(","), "y");
})();
  
(function() {
    const a = {x:1, y:2};
    let k = Object.keys(a);
    assert_equal(k[0], "x");
    assert_equal(k[1], "y");
})();

let obj = {
    a: "something",
    10: 42,
    10: 34,
    c: "string",
    d: undefined,
    d: "str",
}
assert_equal(Object.keys(obj), ["10","a","c","d"]);

(function() {
    let obj = {
        '0': { x: 12, y: 24 },
        '1000000': { x: 1, y: 2 }
    };
    assert_equal(Object.keys(obj), ["0","1000000"]);
    assert_equal(Object.keys(obj[0]), ["x","y"]);
    assert_equal(Object.keys(obj[1000000]), ["x","y"]);

    var o = {
        1: 1,
        2.: 2,
        3.0: 3,
        4e0: 4,
        5E0: 5,
        6e-0: 6,
        7E-0: 7,
        0x8: 8,
        0X9: 9,
    };
    let o1 = {1024: true};
    let o2 = {1024: 1024};
    assert_equal(Object.keys(o), ["1","2","3","4","5","6","7","8","9"]);
    assert_equal(Object.keys(o1), ["1024"]);
    assert_equal(Object.keys(o2), ["1024"]);
})();

const firstname = Symbol("firstname");
var object = { wode:1, wode1:2, wode2:3, wod38:4, wode4:5, wodejn5:6, wode6:7, wode7:8, wewnde8:9, wode9:10, wode10:11, wfde11:12, w32de12:13, u231mk3:14, [firstname]:"symmmm"};
assert_equal(object[firstname], "symmmm");
assert_equal(object.u231mk3, 14);
assert_equal(object.wodejn5, 6);
assert_equal(object.wewnde8, 9);
assert_equal(object.wode10, 11);
assert_equal(object.u231mk3, 14);
assert_equal(object[firstname], "symmmm");
assert_equal(object.hhh, undefined);
assert_equal(object.hhh, undefined);
Object.defineProperty(object, "deffff", {
    value: object.wode4,
    writable:false,
    enumerable:true
})
assert_equal(object.deffff, 5);
object.fff = "haode";
assert_equal(object.fff, "haode");
test_end();
