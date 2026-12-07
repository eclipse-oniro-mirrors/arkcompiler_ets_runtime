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

{
    trace("====Test 0: start====");
    function Print(obj) {
        for (let i in obj) {
            trace(i);
        }
        trace("");
    }
    class A{

    };
    class B extends A{

    };
    let b = new B();
    b.x = 1;
    b.y = 1;

    Print(b);
    Print(b);

    A.prototype.z = 1;
    // This used to enable proto changemarker.
    for (let i = 0 ; i < 50; i++) {
        b.z;
    }
    Print(b);
    Print(b);

    trace("=====Test 0: end=====");
}

{
    function Print(obj) {
        for (let i in obj) {
            trace(i);
        }
        trace("");
    }
    class A{

    };
    class B extends A{

    };
    B.prototype.u = 1;
    B.prototype.v = 1;
    A.prototype.o = 1;
    let b1 = new B();
    let b2 = new B();
    let b3 = new B();
    
    trace("====Test 1: start====");
    Print(b1);
    b2.p = 1;
    Print(b2);
    b3[1] = 1;
    b3[2] = 1;
    Print(b3);
    trace("=====Test 1: end=====");
    
    
    B.prototype.z = 1;
    // This used to enable proto changemarker.
    for (let i = 0 ; i < 50; i++) {
        b1.z;
    }

    trace("====Test 2: start====");
    Print(b1);
    delete B.prototype.u;
    Print(b1);
    Print(b2);
    Print(b3);
    for (let i in b1) {
        delete A.prototype.o;
        trace(i);
    }
    trace("");
    trace("=====Test 2: end=====");

    trace("====Test 3: start====");
    Print(b1);
    Print(b2);
    Print(b3);
    Print(b1);
    Print(b2);
    Print(b3);
    trace("=====Test 3: end=====");

    trace("====Test 4: start====");
    Print(b1);
    Print(b2);
    Print(b3);
    Print(b1);
    Print(b2);
    Print(b3);
    trace("=====Test 4: end=====");


    A.prototype[6] = 1;
    trace("====Test 5: start====");
    Print(b1);
    Print(b2);
    Print(b3);
    trace("=====Test 5: end=====");

    B.prototype[5] = 1;
    trace("====Test 6: start====");
    Print(b1);
    Print(b2);
    Print(b3);
    trace("=====Test 6: end=====");
}

{
    trace("====Test 7: start====");
    class A{

    }
    class B extends A{

    }
    class C extends B{

    }
    let c = new C();
    c.x = 1;
    for (let i in c) {
        trace(i);
    }
    A.prototype.y = 1;
    for (let i in c) {
        trace(i);
    }
    trace("=====Test 7: end=====");
}

{
    trace("====Test 8: start====");
    class A{
    }
    let a = new A();
    for (let i = 0; i < 2; i++) {
        for (let j in a) {
            trace(j);
        }
    }
    a.x = 1;
    delete a.x;
    for (let i = 0; i < 2; i++) {
        for (let j in a) {
            trace(j);
        }
    }
    trace("=====Test 8: end=====");
}
{
    trace("====Test 9: start====");
    class A{
    }
    let a = new A();
    a.x = 1;
    a.y = 2;
    a.__proto__ = 1;
    for (let i = 0; i < 2; i++) {
        for (let j in a) {
            trace(j);
        }
    }
    a.z = 3;
    a.__proto__ = "test";
    for (let i = 0; i < 2; i++) {
        for (let j in a) {
            trace(j);
        }
    }
    trace("=====Test 9: end=====");
}

{
    trace("====Test 10: start====");
    class A {}
    class B extends A {}
    let b = new B();
    b.x = 1;
    b.y = 2;
    A.prototype.z = 1;
    for (let i = 0; i < 2; i++) {
        for (let j in b) {
            trace(j);
            if (i == 1) {
              delete A.prototype.z;
            }
        }
    }
    trace("=====Test 10: end=====");
}
assert_trace([
  "====Test 0: start====",
  "x",
  "y",
  "",
  "x",
  "y",
  "",
  "x",
  "y",
  "z",
  "",
  "x",
  "y",
  "z",
  "",
  "=====Test 0: end=====",
  "====Test 1: start====",
  "u",
  "v",
  "o",
  "",
  "p",
  "u",
  "v",
  "o",
  "",
  "1",
  "2",
  "u",
  "v",
  "o",
  "",
  "=====Test 1: end=====",
  "====Test 2: start====",
  "u",
  "v",
  "z",
  "o",
  "",
  "v",
  "z",
  "o",
  "",
  "p",
  "v",
  "z",
  "o",
  "",
  "1",
  "2",
  "v",
  "z",
  "o",
  "",
  "v",
  "z",
  "",
  "=====Test 2: end=====",
  "====Test 3: start====",
  "v",
  "z",
  "",
  "p",
  "v",
  "z",
  "",
  "1",
  "2",
  "v",
  "z",
  "",
  "v",
  "z",
  "",
  "p",
  "v",
  "z",
  "",
  "1",
  "2",
  "v",
  "z",
  "",
  "=====Test 3: end=====",
  "====Test 4: start====",
  "v",
  "z",
  "",
  "p",
  "v",
  "z",
  "",
  "1",
  "2",
  "v",
  "z",
  "",
  "v",
  "z",
  "",
  "p",
  "v",
  "z",
  "",
  "1",
  "2",
  "v",
  "z",
  "",
  "=====Test 4: end=====",
  "====Test 5: start====",
  "v",
  "z",
  "6",
  "",
  "p",
  "v",
  "z",
  "6",
  "",
  "1",
  "2",
  "v",
  "z",
  "6",
  "",
  "=====Test 5: end=====",
  "====Test 6: start====",
  "5",
  "v",
  "z",
  "6",
  "",
  "p",
  "5",
  "v",
  "z",
  "6",
  "",
  "1",
  "2",
  "5",
  "v",
  "z",
  "6",
  "",
  "=====Test 6: end=====",
  "====Test 7: start====",
  "x",
  "x",
  "y",
  "=====Test 7: end=====",
  "====Test 8: start====",
  "=====Test 8: end=====",
  "====Test 9: start====",
  "x",
  "y",
  "x",
  "y",
  "x",
  "y",
  "z",
  "x",
  "y",
  "z",
  "=====Test 9: end=====",
  "====Test 10: start====",
  "x",
  "y",
  "z",
  "x",
  "y",
  "=====Test 10: end=====",
]);;
test_end();
