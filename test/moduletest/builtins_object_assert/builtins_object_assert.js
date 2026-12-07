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

/*
 * @tc.name:builtins_object_assert
 * @tc.desc:test ECMAScript 2021 Object/Reflect/Proxy builtins coverage gaps
 * @tc.type: FUNC
 */

let obj = { a: 1, b: 2 };
const sym = Symbol("s");
obj[sym] = 99;

assert_true(Object.is(NaN, NaN));
assert_true(!Object.is(0, -0));
assert_true(Object.is(obj, obj));
assert_true(!Object.is(obj, {}));
assert_equal(Object.assign({}, { x: 1 }, { y: 2 }).x, 1);
assert_equal(Object.assign({}, { x: 1 }, { y: 2 }).y, 2);

let proto = { inherited: true };
let child = Object.create(proto);
assert_true(proto.isPrototypeOf(child));
assert_true(Object.prototype.isPrototypeOf(child));
assert_true(!child.isPrototypeOf(proto));
assert_true(Object.prototype.isPrototypeOf(Object));
assert_true(Function.prototype.isPrototypeOf(Object));
assert_true(!Object.isPrototypeOf({}));
let objAsProto = Object.create(Object);
assert_true(Object.isPrototypeOf(objAsProto));

assert_true(obj.propertyIsEnumerable("a"));
assert_true(!obj.propertyIsEnumerable("toString"));
assert_true(obj.propertyIsEnumerable(sym));
assert_true(Object.prototype.propertyIsEnumerable.call(obj, "a"));
assert_true(!Object.prototype.propertyIsEnumerable.call(obj, "nope"));

let plain = { n: 5 };
assert_true(plain.valueOf() === plain);
assert_true(Object.prototype.valueOf.call(obj) === obj);
assert_equal(plain.toString(), "[object Object]");
assert_equal(plain.toLocaleString(), "[object Object]");
assert_equal(Object.prototype.toString.call(null), "[object Null]");
assert_equal(Object.prototype.toString.call(undefined), "[object Undefined]");
assert_equal(Object.prototype.toString.call(7), "[object Number]");
assert_equal(Object.prototype.toString.call("hi"), "[object String]");
assert_equal(Object.prototype.toString.call(true), "[object Boolean]");
assert_equal(Object.prototype.toString.call(sym), "[object Symbol]");

assert_true(Object.getPrototypeOf(child) === proto);
assert_true(Object.getPrototypeOf({}) === Object.prototype);
assert_true(Object.getPrototypeOf([]) === Array.prototype);
let setProto = {};
Object.setPrototypeOf(setProto, proto);
assert_true(Object.getPrototypeOf(setProto) === proto);

assert_true(Object.hasOwn(obj, "a"));
assert_true(!Object.hasOwn(obj, "nope"));
assert_true(!Object.hasOwn(child, "inherited"));
assert_true(Object.hasOwn(obj, sym));
assert_equal(Object.getOwnPropertyNames(obj).sort().join(","), "a,b");
assert_true(Object.getOwnPropertySymbols(obj)[0] === sym);

assert_true(Object.isFrozen(Object.freeze({ p: 1 })));
assert_true(Object.isSealed(Object.freeze({ p: 1 })));
assert_true(!Object.isExtensible(Object.freeze({ p: 1 })));
assert_true(Object.isSealed(Object.seal({ q: 2 })));
assert_true(!Object.isFrozen(Object.seal({ q: 2 })));
let nonExt = {};
Object.preventExtensions(nonExt);
assert_true(!Object.isExtensible(nonExt));
assert_true(Object.isExtensible({}));

assert_true(Reflect.has(obj, "a"));
assert_true(!Reflect.has(obj, "z"));
assert_true(Reflect.has(child, "inherited"));
assert_true(Reflect.has(obj, sym));
assert_equal(Reflect.get(obj, "a"), 1);
assert_true(Reflect.get(child, "inherited"));
assert_equal(Reflect.get(obj, sym), 99);
assert_true(Reflect.set(obj, "b", 20));
assert_equal(obj.b, 20);
assert_true(Reflect.defineProperty(obj, "c", { value: 3, writable: true, enumerable: true, configurable: true }));
assert_equal(obj.c, 3);
assert_true(Reflect.deleteProperty(obj, "c"));
assert_true(!Reflect.has(obj, "c"));
assert_equal(Reflect.ownKeys(obj).filter(k => typeof k === "string").sort().join(","), "a,b");
assert_true(Reflect.getPrototypeOf(child) === proto);
assert_true(Reflect.setPrototypeOf(setProto, null));
assert_equal(Reflect.getPrototypeOf(setProto), null);
let d = Reflect.getOwnPropertyDescriptor(obj, "a");
assert_equal(d.value, 1);
assert_true(d.writable);
assert_true(d.enumerable);
assert_true(d.configurable);
assert_true(Reflect.isExtensible(obj));
Reflect.preventExtensions(obj);
assert_true(!Reflect.isExtensible(obj));
assert_equal(Reflect.apply(Math.max, null, [3, 9, 1]), 9);
function Box(v) { this.v = v; }
let built = Reflect.construct(Box, [42]);
assert_equal(built.v, 42);
assert_true(built instanceof Box);

let handler = { get(t, k) { return k === "magic" ? 7 : t[k]; } };
let px = new Proxy({ a: 1 }, handler);
assert_equal(px.a, 1);
assert_equal(px.magic, 7);
let rev = Proxy.revocable({ v: 5 }, {});
assert_equal(rev.proxy.v, 5);
rev.revoke();
try {
    rev.proxy.v;

    assert_unreachable();
} catch (e) {
    assert_true(e instanceof TypeError);
}

assert_true(child.__proto__ === proto);
test_end();
