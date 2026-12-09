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
 * @tc.name:sendablefunc
 * @tc.desc:test sendablefunc
 * @tc.type: FUNC
 * @tc.require: issueI8R6LC
 */

// @ts-nocheck
declare function print(str: any): string;

function fooTop()
{
    'use sendable'
}

class C {
    constructor() {
        'use sendable'
    }
    PrintStr() {
    }
}
function foo(a : number) {
    'use sendable'
    assert_equal("sendable func foo :" + a, "sendable func foo :1");
    fooTop();
    let c = new C();
    c.PrintStr();
}

function bar()
{
    'use sendable'
}

class A {
    constructor() {
        'use sendable'
    }
    fooA() {
        foo(1);
    }
}

type FuncType = () => void
class B {
    callback: FuncType;
    constructor(f : FuncType) {
        'use sendable'
        this.callback = f;
    }
}
let a = new A()
a.fooA()
let b = new B(bar)
b.callback();

function sendData() {
    'use sendable'
}

async function fooAsyncTop()
{
    'use sendable'
}

async function fooAsync(a : number) {
    'use sendable'
    assert_equal("sendable async func foo :" + a, "sendable async func foo :2");
    fooAsyncTop();
    let c = new C();
    c.PrintStr();
    await sendData();
}

async function barAsync()
{
    'use sendable'
}
  
class D {
    constructor() {
        'use sendable'
    }
    fooD() {
        fooAsync(2);
    }
}
  
type FuncAsyncType = () => Promise<void>

class E {
    callback: FuncAsyncType;
    constructor(f : FuncAsyncType) {
        'use sendable'
        this.callback = f;
    }
}
let d = new D()
d.fooD()
let e = new E(barAsync)
e.callback();
assert_equal(fooAsyncTop.name, "fooAsyncTop");
assert_equal(fooTop.name, "fooTop");
assert_equal(fooTop.length, 0);
assert_equal(fooTop.prototype.toString(), "[object Object]");
test_end();