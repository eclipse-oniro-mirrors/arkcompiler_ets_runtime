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

/*
 * @tc.name:sendableclassuseimport
 * @tc.desc:test sendableclassuseimport
 * @tc.type: FUNC
 * @tc.require: issue#I91CQ6
 */

// @ts-nocheck
declare function trace(str: any): string;

import lazy {Test1, foo2} from "./func"
import {strA, strB} from "./string"
import {SendableUseLocalModuleValue, sendableFuncUseLocalModuleValue} from './sendableUseLocalModuleValue'

class SendableClassA {
    static staticField: string = strA;
    constructor() {
        "use sendable";
    }

    testZeroLevelContext() {
        trace(SendableClassA.staticField);
    }

    testOneLevelContext() {
        let x: number = 0;
        (()=>{
            ;
            trace(SendableClassA.staticField + strB);
        })();
    }
    testImportFunction() {
        let x: number = 0;
        (()=>{
            ;
            let tA = new Test1(strA);
            trace(tA.foo());
        })();
    }
}

let sObj = new SendableClassA;
sObj.testZeroLevelContext();
sObj.testOneLevelContext();
sObj.testImportFunction();

class SendableClassB extends SendableClassA {
    classBStr:string;
    constructor(classBStr:string) {
        "use sendable";
        super();
        this.classBStr = classBStr;
    }

    testImportFunction() {
        ;
        let tB = new Test1(strB);
        let foo2Str = foo2(tB, "foo2")
        trace(this.classBStr + foo2Str);
    }
}

let sObjb = new SendableClassB("ClassB: ");
sObjb.testImportFunction()

new SendableUseLocalModuleValue().start();
sendableFuncUseLocalModuleValue();
assert_trace([
  "SendableLocalClass, SendableUseLocalModuleValue::static block",
  "sendableLocalFunc, SendableUseLocalModuleValue::static block",
  "LocalClass, SendableUseLocalModuleValue::static block",
  "localFunc, SendableUseLocalModuleValue::static block",
  "SendableLocalClass, InStaticSendableClass::foo",
  "sendableLocalFunc, InStaticSendableClass::foo",
  "LocalClass, InStaticSendableClass::foo",
  "localFunc, InStaticSendableClass::foo",
  "SendableLocalClass, InStaticClass::foo",
  "sendableLocalFunc, InStaticClass::foo",
  "LocalClass, InStaticClass::foo",
  "localFunc, InStaticClass::foo",
  "(This is strA!)",
  "(This is strA!)(This is strB!)",
  "foo():(This is strA!)",
  "ClassB: foo():(This is strB!)foo2",
  "SendableLocalClass, SendableUseLocalModuleValue::start",
  "sendableLocalFunc, SendableUseLocalModuleValue::start",
  "LocalClass, SendableUseLocalModuleValue::start",
  "localFunc, SendableUseLocalModuleValue::start",
  "SendableLocalClass, SendableFuncUseLocalModuleValue",
  "sendableLocalFunc, SendableFuncUseLocalModuleValue",
  "LocalClass, SendableFuncUseLocalModuleValue",
  "localFunc, SendableFuncUseLocalModuleValue",
]);
test_end();
