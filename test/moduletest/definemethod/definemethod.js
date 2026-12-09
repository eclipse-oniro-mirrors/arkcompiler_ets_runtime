/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

// static_initializer
class A {
	static a = 1;
}
assert_equal(A.a, 1);

// instance_initializer
class B {
    b = "b"
}
let b = new B()
assert_equal(b.b, "b");

// getter, setter, static
class C {
    get getv() {
        return this.elt;
    }

    set setv(num) {
        this.elt = num;
    }

    static sgetv() {
        return this.elt;
    }

    static ssetv(num) {
        this.elt = num;
    }

    elt = 1;
}
let c = new C;
c.setv = 0x5aa5;
assert_equal(c.getv, 23205);
C.ssetv(0xa55a);
assert_equal(C.sgetv(), 42330);

// #~D^1>#
var empty = Object.create(null);
empty.x = "c";
var D, value;
for (D = class { get ['x' in empty]() {return 'via get';}};;) {
    value = D.prototype.false;
    break;
}

for (D = class { set ['x' in empty](param) {value = param;}};;) {
    D.prototype.false = 'via set';
    break;
}
assert_equal(D.prototype.false, "via set");

// #~E>@1~@2>#instance_initializer
class E {
    #outer = 'test';
  
    B_withoutPrivateField = class {
      method(o) {
        return o.#outer;
      }
    }
  
    B_withPrivateField = class {
      #inner = 42;
      method(o) {
        return this.#inner;
      }
    }
}
let e = new(E);
let e1 = new(e.B_withoutPrivateField);
let e2 = new(e.B_withPrivateField);
assert_equal(e1.method(e), "test");
assert_equal(e2.method(e2), 42);

class Model {
    *genMethod() {}
    async *asyncGenMethod() {}
    get id(){
        return "id";
    }
    set id(id) {
        this.id = "new id"
    }
    async asyncFunction() {}
    *genMethod1() {}
    async *asyncGenMethod1() {}
}
let m = new Model();

assert_true(ArkTools.isAsyncFunction(m.asyncFunction))
assert_equal(m.genMethod.constructor.name, "GeneratorFunction")
assert_equal(m.asyncGenMethod.constructor.name, "AsyncGeneratorFunction")
assert_equal(m.genMethod1.constructor.name, "GeneratorFunction")
assert_equal(m.asyncGenMethod1.constructor.name, "AsyncGeneratorFunction")
test_end();
