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
//mjsunit/regress/regress-3135.js
// Properties are serialized once.
assert_equal(JSON.stringify({ x : 1 }, ["x", 1, "x", 1]), "{\"x\":1}");
assert_equal(JSON.stringify({ 1 : 1 }, ["x", 1, "x", 1]), "{\"1\":1}");
assert_equal(JSON.stringify({ 1 : 1 }, ["1", 1, "1", 1]), "{\"1\":1}");
assert_equal(JSON.stringify({ 1 : 1 }, [1, "1", 1, "1"]), "{\"1\":1}");
// Properties are visited at most once.
var fired = 0;
var getter_obj = { get x() { fired++; return 2; } };
assert_equal(JSON.stringify(getter_obj, ["x", "y", "x"]), "{\"x\":2}");
assert_true(1 == fired);
// Order of the replacer array is followed.
assert_equal(JSON.stringify({ x : 3, y : 4}, ["y", "x"]), "{\"y\":4,\"x\":3}");
assert_equal(JSON.stringify({ x : 3, y : 4, 1 : 2 }, ["y", 1, "x"]), "{\"y\":4,\"1\":2,\"x\":3}");
// With a replacer array the value of the property is retrieved using [[Get]]
// ignoring own and enumerability.
var a = { x : 8 };
assert_equal(JSON.stringify(a, ["__proto__", "x", "__proto__"]), "{\"__proto__\":{\"__proto__\":null},\"x\":8}");
a.__proto__ = { x : 7 };
assert_equal(JSON.stringify(a, ["__proto__", "x"]), "{\"__proto__\":{\"__proto__\":{\"__proto__\":null},\"x\":7},\"x\":8}");
var b = { __proto__: { x: 9 } };
assert_equal(JSON.stringify(b), "{}");
assert_equal(JSON.stringify(b, ["x"]), "{\"x\":9}");
var c = {x: 10};
Object.defineProperty(c, 'x', { enumerable: false });
assert_equal(JSON.stringify(c), "{}");
assert_equal(JSON.stringify(c, ["x"]), "{\"x\":10}");
// Arrays are not affected by the replacer array.
assert_equal(JSON.stringify([9, 8, 7], [1, 1]), "[9,8,7]");
var mixed_arr = [11,12,13];
mixed_arr.x = 10;
assert_equal(JSON.stringify(mixed_arr, [1, 0, 1]), "[11,12,13]");
// Array elements of objects are affected.
var mixed_obj = { x : 3 };
mixed_obj[0] = 6;
mixed_obj[1] = 5;
assert_equal(JSON.stringify(mixed_obj, [1, 0, 1]), "{\"1\":5,\"0\":6}");
// Nested object.
assert_equal(JSON.stringify({ x: 1, y:2, z: {x:3, b:4}}, ["z","x"]), "{\"z\":{\"x\":3},\"x\":1}");
// Objects in the replacer array are ignored.
assert_equal(JSON.stringify({ x : 1, "1": 1 }, [{}]), "{}");
assert_equal(JSON.stringify({ x : 1, "1": 1 }, [true, undefined, null]), "{}");
assert_equal(JSON.stringify({ x : 1, "1": 1 }, [{ toString: function() { return "x";} }]), "{}");
assert_equal(JSON.stringify({ x : 1, "1": 1 }, [{ valueOf: function() { return 1;} }]), "{}");
// Make sure that property names that clash with the names of Object.prototype
// still works.
assert_equal(JSON.stringify({ toString: 42 }, ["toString"]), "{\"toString\":42}");
// Number wrappers and String wrappers should be unwrapped.
assert_equal(JSON.stringify({ 1: 1, s: "s" },[new Number(1), new String("s")]), "{\"1\":1,\"s\":\"s\"}");
// bigint/regress-minuszero.js
assert_true(BigInt("-0 ") == -0);
assert_true("-0 " == 0n);
assert_true(BigInt("-0") == -0);
assert_true(-0n == -0);
assert_true(-0n == 0n);

assert_true(BigInt("-0 ") > -1);
assert_true("-0 " > -1n);
assert_true(BigInt("-0") > -1);
assert_true(-0n > -1);

assert_equal(BigInt("-0 ") & 1n, 0n);
assert_equal(BigInt("-0") & 1n, 0n);
assert_equal(-0n & 1n, 0n);
var zero = BigInt("-0 ");
assert_true(++zero == 1n);
zero = BigInt("-0");
assert_true(++zero  == 1n);
zero = -0n;
assert_true(++zero  == 1n);
// mjsunit/regress/regress-5974.js
(function() {
    var a = Array(...Array(5)).map(() => 1);
    assert_equal(a.join(","), "1,1,1,1,1");
})();
//mjsunit/regress/regress-416.js
assert_true(isNaN(new Date(1e81).getTime()));
assert_true(isNaN(new Date(1e81).getTime()));
assert_true(isNaN(new Date(-1e81).getTime()));
assert_true(isNaN(new Date(1e81, "").getTime()));
assert_true(isNaN(new Date(-1e81, "").getTime()));
assert_true(isNaN(new Date(Number.NaN).getTime()));
assert_true(isNaN(new Date(Number.NaN, "").getTime()));

function assertArrayEquals(expected, found) {
    if (expected.length != found.length) {
        return false
    } else{
        for (var i = 0; i < expected.length; ++i) {
            if (expected[i] != found[i]) {
                return false
            }
        }
        return true
    }
};

// regress/regress-crbug-658691.js
function f(a, b, c) {
    "use strict";
    return Reflect.set({});
  }
  
  // The {g} function is compiled using Ignition.
  // 1) The call to {f} requires arguments adaptation.
  // 2) The call to {f} is not in tail position.
  ;
  ArkTools.prepareFunctionForOptimization(f);
  function g() {
    return f() + '-no-tail';
  }
  
  assert_equal(g(), "true-no-tail");
  ArkTools.optimizeFunctionOnNextCall(f);
  // regress/regress-4654.js
  assert_equal(g(), "true-no-tail");
  assert_true('hello\u0000foobar' == 'hello\u0000foobar'.normalize('NFC'));

// regress/regress-6223.js
var ab = new Int8Array(20).map((v, i) => i).buffer;
var ta = new Int8Array(ab, 0, 10);
var seen_length = -1;
ta.constructor = {
  [Symbol.species]: function(len) {
    seen_length = len;
    return new Int8Array(ab, 1, len);
  }
};

assert_true(-1 == seen_length);
assert_true(assertArrayEquals([0,1,2,3,4,5,6,7,8,9], ta));
var tb = ta.slice();
assert_true(10 == seen_length);
assert_true(assertArrayEquals([0,0,0,0,0,0,0,0,0,0], ta));
assert_true(assertArrayEquals([0,0,0,0,0,0,0,0,0,0], tb));
// regress/regress-crbug-1404820.js
(function array_iterator() {
    let array_iterator_prototype = [].values().__proto__;
    let iter;
    array_iterator_prototype.return = function(value) {
      iter = this;
      return {value: value, done: true};
    };
  
    let array = [["good1"], ["good2"], "bad", "next", 5, 6, 7, 8];
  
    // Aborted iteration in a builtin.
    try {
      new WeakSet(array);
    } catch (e) {}
    // iter points at "bad" item, so next() must return "next" value.
    assert_true(iter.next().value == "next");
  })();

// mjsunit/regress/regress-857.js
assert_true(1283326536000 == Date.parse("2010-08-31T22:35:36-09:00"));
assert_true(1283261736000 == Date.parse("2010-08-31T22:35:36+09:00"));
assert_true(1283326536000 == Date.parse("2010-08-31T22:35:36.0-09:00"));
assert_true(1283261736000 == Date.parse("2010-08-31T22:35:36.0+09:00"));
// colon-less time expressions in time zone offsets are not conformant
// with ES5 15.9.1.15 but are nonetheless supported in V8
assert_true(1283326536000 == Date.parse("2010-08-31T22:35:36-0900"));
assert_true(1283261736000 == Date.parse("2010-08-31T22:35:36+0900"));

//mjsunit/compiler/regress-5538.js
// callback parseInt for ark optimize
function callbackParseInt(x, y=-1) {
  x = x | 0;
  if (y == -1) {
    return Number.parseInt(x + 1);
  } else {
    return Number.parseInt(x + 1, y);
  }
}

// ArkTools.optimize
function arkOptimize(foo) {
  ArkTools.prepareFunctionForOptimization(foo);
  assert_true(1 == foo(0));
  assert_true(2 == foo(1));
  ArkTools.optimizeFunctionOnNextCall(foo);
  assert_true(Math.pow(2, 31) == foo(Math.pow(2, 31) - 1));
}

// case1: parseInt(x + 1)
(function() {
  function foo(x) {
    return callbackParseInt(x);
  }
  arkOptimize(foo);
})();

// case2: parseInt(x + 1, 0)
(function() {
  function callbackfunc2(x) {
    return callbackParseInt(x, 0);
  }
  arkOptimize(callbackfunc2);
})();

// case3: parseInt(x + 1, 10)
(function() {
  function callbackfunc3(x) {
    return callbackParseInt(x, 10);
  }
  arkOptimize(callbackfunc3);
})();

// case4: parseInt(x + 1, undefined)
(function() {
  function callbackfunc4(x) {
    return callbackParseInt(x, undefined);
  }
  arkOptimize(callbackfunc4);
})();

  // mjsunit/regress/regress-12256.js
  const datesList = [{ year: '2021', month: '10', day: '22', hour: '10', minute: '12', second: '32' },
  { year: '2021', month: '8', day: '3', hour: '9', minute: '9', second: '6' }];
  const { year, month, day, hour, minute, second } = datesList[0];
  const s0 = `${year}-${month}-${day} ${hour}:${minute}:${second}Z`;
  for (let i = 1; i < 10; i++) {
    const s1 = `${'0'.repeat(i) + year}-${month}-${day} ${hour}:${minute}:${second}Z`;
    assert_true(new Date(s0).getTime() ==  new Date(s1).getTime());
  }

  // mjsunit/regress/regress-crbug-1262007.js
  function foo(...args) {
    class C {}
    C(...args);
  }
  Object.getPrototypeOf([])[Symbol.iterator] = () => {};
  ArkTools.prepareFunctionForOptimization(foo);
  try {
    foo()
  
    assert_unreachable();
  } catch(e) {
    assert_true(e instanceof TypeError)
  }

// PoC
let buffer = new ArrayBuffer(4);
let int32View = new Int32Array(buffer);
int32View[0] = -1;
let floatView = new Float32Array(buffer);
function func0() {
    let tmp = floatView[0];
    if (tmp) { }
}
for (let i = 0; i < 100; ++i) {
    func0();
}

// PoC
var arr = [1, 2]
var obj = Object.create(arr);
Reflect.set(obj, "length", 1062630713);
Reflect.set(obj, "length", 1062630713, obj);

// PoC
var v0 = this;
Reflect.defineProperty(v0, 'ok1', {
    set: function (v15) { }
});
function func1() {
    v0.ok1 = 'Hello'
}
for (var v1 = 0; v1 < 1e3; ++v1) {
    func1();
}
Reflect.defineProperty(v0, 'ok1', {
    set: function (v15) { }
});

// mjsunit/regress/regress-121407.js
var a = [0, 1, 2, 3];
a[2000000] = 2000000;
a.length = 2000;
for (var i = 0; i <= 256; i++) {
  a[i] = new Object();
}

a = [0.5, 1.5, 2.5, 3.5, 4.5, 5.5];
a[2000000] = 2000000;
a.length = 2000;
for (var i = 0; i <= 256; i++) {
  a[i] = new Object();
}
test_end();
