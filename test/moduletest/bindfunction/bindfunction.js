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
 * @tc.name:bindfunction
 * @tc.desc:test bind function
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
const module = {
    x: 42,
    getX: function() {
        return this.x;
    }
};

const unboundGetX = module.getX;

const boundGetX = unboundGetX.bind(module);
assert_equal(boundGetX(), 42); // expected output: 42

function list() {
    return Array.prototype.slice.call(arguments);
}

function addArguments(arg1, arg2) {
    return arg1 + arg2;
}

const list1 = list(1, 2, 3); // [1, 2, 3]
assert_equal(list1.join(","), "1,2,3");

const result1 = addArguments(1, 2); // 3
assert_equal(result1, 3);

// Create a function with a preset leading argument
const leadingThirtysevenList = list.bind(null, 37);

// Create a function with a preset first argument.
const addThirtySeven = addArguments.bind(null, 37);

const list2 = leadingThirtysevenList(); // [37]
assert_equal(list2.join(","), "37");

const list3 = leadingThirtysevenList(1, 2, 3); // [37, 1, 2, 3]
assert_equal(list3.join(","), "37,1,2,3");

const result2 = addThirtySeven(5); // 37 + 5 = 42
assert_equal(result2, 42);

const result3 = addThirtySeven(5, 10); // 37 + 5 = 42, (the second argument is ignored)
assert_equal(result3, 42);

// TestCase: builtins bind function.
function foo(a, b) {
    return a + b;
}

var bfoo = foo.bind(undefined, 1);
bfoo(2);

var array = [1];
array.forEach(bfoo);

const v6 = []
const v21 = Float32Array.bind(v6, 1, 2);
assert_equal(v21.toString(), "function () { [native code] }")

// TestCase: bind proxy
const proxy = new Proxy(Array.prototype.includes, {});
const bind_proxy = proxy.bind();
assert_equal(bind_proxy.length, 1)

const arr = []
const f = ArrayBuffer.bind();
new f(...arr);
new f(1);

function f1(...args){
    assert_equal(args.join(","), "0,1,2,3,4,5,6,7,8,9,")
    assert_equal(args.length, 11)
}
let fn=f1.bind(undefined,0,1,2,3,4,5,6,7,8,9);
fn(arr)

BigInt64Array.bind(BigInt64Array,BigInt64Array,BigInt64Array)
const t9 = ("round").normalize.bind();

try {
    new t9()

    assert_unreachable();
} catch(err) {
    assert_equal(err.toString(), "TypeError: Constructor is false");
}

function testFunc(...args) {
    assert_equal(this, 0);
    assert_equal(args.join(","), "1,2,3,4,5");
    assert_equal(args.length, 5);
}
let testFuncBound = testFunc.bind(0, 1, 2);
testFuncBound(3, 4, 5);
assert_equal(testFuncBound.name, "bound testFunc");
Object.defineProperty(testFunc, "name", {value: "testFuncChanged"});
testFuncBound = testFunc.bind();
assert_equal(testFuncBound.name, "bound testFuncChanged");

function func() {}
var fb = func.bind({});
Object.defineProperty(func, 'name', {value: 1});
assert_true('bound func' == fb.name);

// test dictionary
function testDict(a) {
    assert_equal(a, 123);
}
testDict[10000] = 0;
testDict.bind({})(123);

{
    let v1 = {};
    let v2 = new Proxy({}, v1);
    v2.get = function(v6) {};
    let v3 = function(v7) { "use strict" };
    let v4 = new Proxy(v3, v2);
    let v5 = Symbol();
    try {
        v2 = Function.prototype.bind.call(v4, v5, "foo");
    } catch(e) {}
    assert_equal(v2.name, "bound ");
}
test_end();
