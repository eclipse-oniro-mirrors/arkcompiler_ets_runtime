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
 * @tc.name:module
 * @tc.desc:test module
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
import { Car } from './B.js';   // Test direct Export & use after import
import { Star } from './C.js';  // Test indirect Export & use after import
import * as ns from './A.js';
import { D as ClassD, PI, VERSION, counter, message, increment, multiply, getMessage, config, utils } from './D.js';
import {tmp, f} from './exportas.js'
let A = Car;

var myCar = {
     name: "HWCar_Test",
     type: "HW_Test",
     price: "CNY:XXW_Test"
 }

var infoA = A.carInfo.apply(myCar);

let C = Star;

 var myStar = {
     name: "Polaris_Test",
     type: "fixedStar_Test",
     color: "Yellow_Test"
 }

var infoC = Star.starColor.apply(myStar);

assert_equal(infoA, "HWCar_Test:HW_Test:CNY:XXW_Test");
assert_equal(infoC, "Polaris_Test:fixedStar_Test:Yellow_Test");

class Test {
    constructor(a) {
        this.a = a
    }
}

var test = new Test(ns.a)
assert_equal(test.a, "123")
var classTestD = new ClassD()
assert_equal(classTestD.d, "123")
assert_equal("export as ... case test : " + tmp, "export as ... case test : get fun");
f();

// Test extended D module exports
assert_equal("D.PI: " + PI, "D.PI: 3.14159");
assert_equal("D.VERSION: " + VERSION, "D.VERSION: 1.0.0");
assert_equal("D.message: " + message, "D.message: Hello from D");
assert_equal("D.counter initial: " + counter, "D.counter initial: 0");
assert_equal("D.increment(): " + increment(), "D.increment(): 1");
assert_equal("D.increment(): " + increment(), "D.increment(): 2");
assert_equal("D.multiply(2,3,4): " + multiply(2, 3, 4), "D.multiply(2,3,4): 24");
assert_equal("D.getMessage(): " + getMessage(), "D.getMessage(): Hello from D - v1.0.0");
assert_equal("D.config.name: " + config.name, "D.config.name: ModuleD");
assert_equal("D.config.value: " + config.value, "D.config.value: 42");
assert_equal("D.utils.square(5): " + utils.square(5), "D.utils.square(5): 25");
assert_equal("D.utils.cube(3): " + utils.cube(3), "D.utils.cube(3): 27");

const {add} = await import('./exportas');
const sum = add(1, 2);
assert_equal(sum, 3);
test_end();
