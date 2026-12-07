/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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
 * @tc.name:builtins
 * @tc.desc:test builtins
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
var arrayLong = {"1" : "fds", "wode" : "fff"};
Object.defineProperty(arrayLong, "2", {
    configurable:true,
    enumerable:true,
    value:"ggg",
    writable:true
})
let keys1 = [];
for (const key in arrayLong) {
    keys1.push(key);
    delete arrayLong[2];
}
assert_equal(keys1.join(","), "1,wode");

Object.defineProperty(arrayLong, "3", {
    configurable:true,
    enumerable:true,
    value:"ggg",
    writable:true
})
let keys2 = [];
for (const key in arrayLong) {
    keys2.push(key);
    Object.defineProperty(arrayLong, "3", {
        configurable:true,
        enumerable:false,
        value:"fff",
        writable:true
    })
}
assert_equal(keys2.join(","), "1,3,wode");

Object.defineProperty(arrayLong, "4", {
    configurable:true,
    enumerable:false,
    value:"ggg",
    writable:true
})
let keys3 = [];
for (const key in arrayLong) {
    keys3.push(key);
    Object.defineProperty(arrayLong, "4", {
        configurable:true,
        enumerable:true,
        value:"fff",
        writable:true
    })
    arrayLong.sss = "fds";
}
assert_equal(keys3.join(","), "1,wode");

const targetObj = {
    _secret: 'easily scared',
    eyeCount: 4
};

Object.defineProperty(targetObj, "wode", {
    configurable:true,
    enumerable:false,
    value:"ggg",
    writable:true
})

const proxy_has = new Proxy(targetObj, {
    has: (target, key) => {
        print("key==",key)
        if (key.includes('_')) {
            return false;
        }
        return key in target;
    }
})

let keys4 = [];
for (const key in proxy_has) {
    keys4.push(key);
    delete proxy_has.eyeCount;
}
assert_equal(keys4.join(","), "_secret");

var view = new Int16Array(3);
view[1] = 23;
view[2] = 45;
view[3] = 67;
view.hhh = "wode";
let keys5a = [];
for (const key in view) {
    keys5a.push(key);
}
assert_equal(keys5a.join(","), "0,1,2,hhh");
let keys5b = [];
for (const key in view) {
    keys5b.push(key);
    delete view.hhh;
}
assert_equal(keys5b.join(","), "0,1,2");

try {
    const obj = {};
    obj.getOwnPropertyDescriptor = {};
    const proxy = new Proxy(new Array(100), obj);
    for (const i in proxy) {}

    assert_unreachable();
} catch (err) {
    assert_true(err instanceof TypeError);
}

// PoC testcase
try {
    class C {

    }
    C.getPrototypeOf = 3014;
    const proxy = new Proxy([7], C);
    for (const v in proxy) {
    
    }

    assert_unreachable();
} catch (err) {
    assert_true(err instanceof TypeError);
}

// decrease array length test
let res = [];
const arr = [1, 2, 3, 4]
let count = 0;
for (let idx in arr) {
    if (idx === '1') {
        arr.length = 2;
        for (let idx in arr) {}
    }
    res.push(arr[idx]);
    count++;
}
assert_equal(res.join(","), "1,2");
assert_equal(count, 2);

let res2 = [];
const arr2 = [1, 2, 3, 4]
let count2 = 0;
for (let idx in arr2) {
    if (idx === '1') {
        arr2.pop();
        for (let idx in arr) {}
    }
    res2.push(arr2[idx]);
    count2++;
}
assert_equal(res2.join(","), "1,2,3");
assert_equal(count2, 3);

// EnumCacheAll not Valid
let makeKey = function () {};
let scratch = [];
let host = Number.prototype;
let targets = [RegExp, []];

for (let i in targets) {
    let candidate = targets[i];
    host.__proto__ = candidate;
    host.__proto__ = scratch;
    Object.defineProperty(candidate, makeKey(), {});
    for (let k in scratch) {}
}

// Redefine testcast
Object.prototype.prop0 = 0;
let obj = {prop1:1,prop2:2};
Object.defineProperty(obj,
    'prop0', { enumerable: false, configurable: true, value: 0 });
let keys11 = [];
for (var p in obj) {
    keys11.push(p);
}
assert_equal(keys11.join(","), "prop1,prop2");
test_end();
