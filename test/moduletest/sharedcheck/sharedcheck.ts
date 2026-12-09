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
 * @tc.name:sharedcheck
 * @tc.desc:test sharedcheck
 * @tc.type: FUNC
 * @tc.require: issueI8QUU0
 */

// @ts-nocheck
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
 * @tc.name:sharedcheck
 * @tc.desc:test sharedcheck
 * @tc.type: FUNC
 * @tc.require: issueI8QUU0
 */

// @ts-nocheck
declare function print(str: any): string;

class SimpleStringSendable {
  propString: string = "I'm simple sendable's propString";
  constructor() {
    "use sendable"
    trace(this.propString)
  }
}

class SimpleNumberSendable {
  propNumber: number = 2023;
  constructor() {
    "use sendable"
    trace("I'm constructor for SimpleNumberSendable")
  }
}

class SimpleSendableClass {
  propNumber: number = 2023;
  constructor() {
    "use sendable"
  }
}

class SuperClass {
  propString: string = "I'm propString"
  propNumber: number = 5
  propBool: boolean = false
  propBigInt1: bigint = BigInt(12345678910)
  propBigInt2: bigint = BigInt(987654321)
  propStringOrNull: string | null = "I'm propStringOrNull"
  propStringOrUndefined: string | undefined = "I'm propStringOrUndefined"
  propNumberOrNull: number | null = 1
  propNumberOrUndefined: number | undefined = 1
  propBoolOrNull: boolean | null = true
  propBoolOrUndefined: boolean | undefined = true
  propBigIntOrNull: bigint | null = BigInt(12345678910)
  propBigIntOrUndefined: bigint | undefined = BigInt(12345678910)
  propSenableOrNull: SimpleStringSendable | null
  propSenableOrUndefined: SimpleStringSendable | undefined
  static staticPropString: string = "I'm staticPropString";
  publicPropString: string = "I'm privatePropString";
  propNumberToString: string = "I'm prop NumberToString";
  propSendableObj: SimpleSendableClass | null;

  get accessorPrivatePropString() {
    return this.publicPropString;
  }

  set accessorPrivatePropString(prop: string) {
    this.publicPropString = prop;
  }

  set accessorNumberToString(prop: string) {
    this.propNumberToString = String(prop);
  }

  set accessorGenerateSendable(prop: Array<number>) {
    let obj = new SimpleSendableClass();
    obj.propNumber = prop.pop();
    this.propSendableObj = obj;
  }

  constructor() {
    "use sendable"
    trace(this.propString)
  }
}

class SubClass extends SuperClass {
  static staticSubClassPropString: string = "I'm staticSubClassPropString";
  static staticFunc() {
    trace("Hi static func");
  }
  static staticFunc1() {
    trace("Hi static func1");
  }

  func() {
    trace("Hi func");
    this.publicFunc();
  }

  publicFunc() {
    trace("Hi public func");
  }

  subClassPropString: string = "I'm subClassPropString"
  subClassPropSendable: SimpleStringSendable
  constructor() {
    "use sendable"
    super()
  }
}

function testDelete(testObj: SubClass) {
  trace("Start testDelete");
  try {
    delete testObj.propNumber;
    trace("Success delete propNumber")
  } catch (error) {
    trace("Fail to delete propNumber. err: " + error)
  }
}

function testExtend(testObj: SubClass) {
  trace("Start testExtend");
  try {
    Object.defineProperty(testObj, "tmpProp", {value: 321, writable: true });
    trace("Success to extend prop with defineProperty")
  } catch (error) {
    trace("Fail to extend prop with defineProperty. err: " + error);
  }

  try {
    Object.defineProperty(testObj, "prop1", { writable: true });
    trace("Success extend prop1 with defineProperty")
  } catch (error) {
    trace("Fail to extend prop1 with defineProperty. err: " + error)
  }

  try {
    Object.defineProperties(testObj, { prop2: { writable: true } });
    trace("Success extend prop2 with defineProperties")
  } catch (error) {
    trace("Fail to extend prop2 with defineProperties. err: " + error)
  }

  try {
    testObj.prop3 = {};
    trace("Success extend prop3 with stobjbyname")
  } catch (error) {
    trace("Fail to extend prop3 with stobjbyname. err: " + error)
  }
}

function testUpdateInstanceFunction(testObj: SubClass) {
  trace("Start testUpdateInstanceFunction");
  try {
    testObj.func = function () { }
    trace("Success replace instance's func");
  } catch (error) {
    trace("Fail to replace instance's func. err: " + error);
  }
}

function testUpdatePrototype(testObj: SubClass) {
  trace("Start testUpdatePrototype");
  try {
    SuperClass.prototype.staticSubClassPropString = 1;
    trace("Success update prototype")
  } catch (error) {
    trace("Fail to update prototype. err: " + error)
  }

  try {
    SubClass.prototype.tmpProp = 123;
    trace("Success to extend prop to constructor's prototype.");
  } catch (error) {
    trace("Fail to extend prop to constructor's prototype. err: " + error);
  }

  let superClass = new SuperClass()
  try {
    testObj.__proto__.constructor = superClass.__proto__.constructor;
    trace("Success to change constructor of instance's prototype.");
  } catch (error) {
    trace("Fail to change constructor of instance's prototype. err: " + error);
  }

  try {
    testObj.__proto__ = superClass.__proto__;
    trace("Success to replace instance's prototype.");
  } catch (error) {
    trace("Fail to replace instance's prototype. err: " + error);
  }

  try {
    Object.defineProperty(testObj.__proto__, "abc", { value: 123 });
    trace("Success to extend instance's prototype.");
  } catch (error) {
    trace("Fail to extend instance's prototype. err: " + error);
  }
}

function testUpdateInstancePropsToNull(testObj: SubClass) {
  trace("Start testUpdateInstancePropsToNull");
  try {
    testObj.propString = null
    trace("Success update propString to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propString to null with stobjbyname. err: " + error)
  }

  try {
    testObj.subClassPropSendable = null
    trace("Success update subClassPropSendable to null with stobjbyname")
  } catch (error) {
    trace("Fail to update subClassPropSendable to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propNumber = null
    trace("Success update propNumber to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propNumber to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propBool = null
    trace("Success update propBool to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propBool to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propBigInt1 = null
    trace("Success update propBigInt1 to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propBigInt1 to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propBigInt2 = null
    trace("Success update propBigInt2 to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propBigInt2 to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propStringOrNull = null
    trace("Success update propStringOrNull to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propStringOrNull to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propNumberOrNull = null
    trace("Success update propNumberOrNull to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propNumberOrNull to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propBoolOrNull = null
    trace("Success update propBoolOrNull to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propBoolOrNull to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propBigIntOrNull = null
    trace("Success update propBigIntOrNull to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propBigIntOrNull to null with stobjbyname. err: " + error)
  }

  try {
    testObj.propSenableOrNull = null
    trace("Success update propSenableOrNull to null with stobjbyname")
  } catch (error) {
    trace("Fail to update propSenableOrNull to null with stobjbyname. err: " + error)
  }
}

function testUpdateInstancePropsToUndefined(testObj: SubClass) {
  trace("Start testUpdateInstancePropsToUndefined");
  try {
    testObj.propString = undefined
    trace("Success update propString to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propString to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.subClassPropSendable = undefined
    trace("Success update subClassPropSendable to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update subClassPropSendable to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propNumber = undefined
    trace("Success update propNumber to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propNumber to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propBool = undefined
    trace("Success update propBool to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propBool to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propBigInt1 = undefined
    trace("Success update propBigInt1 to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propBigInt1 to undefined with stobjbyname. err: " + error)
  }
  
  try {
    testObj.propBigInt2 = undefined
    trace("Success update propBigInt2 to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propBigInt2 to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propStringOrUndefined = undefined
    trace("Success update propStringOrUndefined to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propStringOrUndefined to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propNumberOrUndefined = undefined
    trace("Success update propNumberOrUndefined to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propNumberOrUndefined to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propBoolOrUndefined = undefined
    trace("Success update propBoolOrUndefined to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propBoolOrUndefined to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propBigIntOrUndefined = undefined
    trace("Success update propBigIntOrUndefined to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propBigIntOrUndefined to undefined with stobjbyname. err: " + error)
  }

  try {
    testObj.propSenableOrUndefined = undefined
    trace("Success update propSenableOrUndefined to undefined with stobjbyname")
  } catch (error) {
    trace("Fail to update propSenableOrUndefined to undefined with stobjbyname. err: " + error)
  }
}

function testUpdateInstanceProps(testObj: SubClass) {
  testUpdateInstancePropsToNull(testObj);
  testUpdateInstancePropsToUndefined(testObj);
  try {
    Object.defineProperties(testObj, { subClassPropString: { value: "hello", writable: true } });
    trace("Success update subClassPropString with defineProperties")
  } catch (error) {
    trace("Fail to update subClassPropString with defineProperties. err: " + error)
  }

  try {
    Object.defineProperty(testObj, "propNumber", { value: 100, configurable: false });
    trace("Success update propNumber with defineProperty")
  } catch (error) {
    trace("Fail to update propNumber with defineProperty. err: " + error)
  }

  try {
    testObj.subClassPropString = 33;
    trace("Success update subClassPropString with stobjbyname")
  } catch (error) {
    trace("Fail to update subClassPropString with stobjbyname. err: " + error)
  }
}

function testUpdateInstanceAccessor(testObj: SubClass) {
  trace("Start testUpdateInstanceAccessor");
  try {
    Object.defineProperty(testObj, "accessorPrivatePropString",
      {
        get accessorPrivatePropString() { trace("Replaced get accessor") },
        set accessorPrivatePropString(prop: string) { trace("Replaced set accessor") }
      })
    trace("Success replace accessor");
  } catch (error) {
    trace("Fail to replace accessor. err: " + error);
  }

  try {
    testObj.accessorPrivatePropString = "123"
    trace("Success set prop through accessor with matched type");
  } catch (error) {
    trace("Fail to set prop through accessor with matched type. err: " + error);
  }

  try {
    testObj.accessorPrivatePropString = 123
    trace("Success set prop through accessor with mismatched type");
  } catch (error) {
    trace("Fail to set prop through accessor with mismatched type. err: " + error);
  }
}

function testUpdateConstructor() {
  trace("Start testUpdateConstructor");
  try {
    SubClass.staticFunc = function () { };
    trace("Success to modify constructor's method.");
  } catch (error) {
    trace("Fail to modify constructor's method. err: " + error);
  }

  try {
    SubClass.staticSubClassPropString = "modify static";
    trace("Success to modify property to constructor's property.");
  } catch (error) {
    trace("Fail to modify property to constructor's property. err: " + error);
  }
}

function testObjectProtoFunc(testObj: SubClass) {
  trace("Start testObjectProtoFunc");
  testObjectAssign(testObj);
  testObjectCreate(testObj);
  testObjectSetPrototypeOf(testObj);
  testObjectAttributesAndExtensible(testObj);
}

function testObjectCreate(testObj: SubClass)
{
  trace("Start testObjectCreate");
  try {
    let sendableSimple: SimpleStringSendable = Object.create(SimpleStringSendable);
    trace("Success to call Object.create");
  } catch (error) {
    trace("Fail to call Object.create. err: " + error);
  }
}

function testObjectSetPrototypeOf(testObj: SubClass)
{
  trace("Start testObjectSetPrototypeOf");
  try {
    Object.setPrototypeOf(testObj, new Object)
    trace("Success to call Object.setPrototypeOf")
  } catch (error) {
    trace("Fail to call Object.setPrototypeOf. err: " + error)
  }
}

function testObjectAttributesAndExtensible(testObj: SubClass)
{
  trace("Start testObjectAttributesAndExtensible");
  try {
    Object.defineProperty(testObj, "propNumber", { configurable: true });
    trace("Success to update propNumber to configurable with defineProperty")
  } catch (error) {
    trace("Fail to update propNumber to configurable with defineProperty. err: " + error)
  }
  trace("isFrozen: " + Object.isFrozen(testObj))
  try {
    Object.freeze(testObj);
    trace("Success to call Object.freeze")
  } catch (error) {
    trace("Fail to call Object.freeze. err: " + error)
  }
  trace("isFrozen: " + Object.isFrozen(testObj))
  trace("isSealed: " + Object.isSealed(testObj))
  try {
    Object.seal(testObj);
    trace("Success to call Object.seal in sealed state")
  } catch (error) {
    trace("Fail to call Object.seal in sealed state. err: " + error)
  }
  trace("isExtensible: " + Object.isExtensible(testObj))
  try {
    Object.preventExtensions(testObj);
    trace("Success to call Object.preventExtensions in preventExtensions state.")
  } catch (error) {
    trace("Fail to to call Object.preventExtensions in preventExtensions state. err: " + error)
  }
}

function testObjectAssign(testObj: SubClass)
{
  trace("Start testObjectAssign");
  try {
    Object.assign(testObj, new Object({ a: 1, b: "abc" }));
    trace("Success to call Object.assign to extend target");
  } catch (error) {
    trace("Fail to call Object.assign to extend target. err: " + error);
  }

  try {
    Object.assign(testObj, new Object({ propString: 0 }));
    trace("Success to call Object.assign to update propString with mismatched type");
  } catch (error) {
    trace("Fail to call Object.assign to update propString with mismatched type. err: " + error);
  }

  try {
    Object.assign(testObj, new Object({ propString: "abc" }));
    trace("Success to call Object.assign to update propString");
  } catch (error) {
    trace("Fail to call Object.assign to update propString. err: " + error);
  }
}

function testKeywords(testObj: SubClass)
{
  trace("Start testKeywords");
  trace("typeof sendable object: " + (typeof testObj))
  trace("typeof sendable function: " + (typeof testObj.func))
  trace("sendable instanceof Object: " + (testObj instanceof Object))
  trace("sendable instanceof SubClass: " + (testObj instanceof SubClass))
  trace("sendable instanceof SuperClass: " + (testObj instanceof SuperClass))
}

function testUpdate(testObj: SubClass) {
  testUpdateInstanceProps(testObj);
  testUpdateInstanceAccessor(testObj);
  testUpdateInstanceFunction(testObj);
  testUpdatePrototype(testObj);
  testUpdateConstructor();
}

function testUpdateWithType(testObj: SubClass) {
  trace("Start testUpdateWithType");
  try {
    testObj.propString = 1;
    trace("Success update string to int with stobjbynamme.")
  } catch (error) {
    trace("Fail to update string to int with stobjbynamme. err: " + error);
  }

  try {
    testObj.propBigInt1 = 1;
    trace("Success update bigInt to int with stobjbynamme.")
  } catch (error) {
    trace("Fail to update bigInt to int with stobjbynamme. err: " + error);
  }

  try {
    testObj.propBigInt2 = BigInt(123456789);
    trace("Success update bigInt to bigInt with stobjbynamme.")
  } catch (error) {
    trace("Fail to update bigInt to int with stobjbynamme. err: " + error);
  }

  try {
    Object.defineProperty(testObj, "subClassPropSendable", { value: 123, writable: true });
    trace("Success update subClassPropSendable to number with defineProperty.")
  } catch (error) {
    trace("Fail to update subClassPropSendable to number with defineProperty. err: " + error);
  }

  try {
    Object.defineProperty(testObj, "subClassPropSendable", { value: new SimpleNumberSendable(), writable: true });
    trace("Success update subClassPropSendable to numberSendable with defineProperty.")
  } catch (error) {
    trace("Fail to update subClassPropSendable to numberSendable with defineProperty. err: " + error);
  }
}

function testNormInherit() {
  trace("Start testNormInherit");
  try {
    class NormalClass extends SimpleStringSendable {
      constructor() {
        super()
      }
    }
    trace("Success to define normal class inherit from sendable class")
  } catch (error) {
    trace("Fail to define normal class inherit from sendable class, err: " + error)
  }
}

function testICCheckingForUpdateInstanceProps(testObj: SubClass) {
  let loopIndex: number = 0;
  try {
    for (loopIndex = 0; loopIndex < 2000; loopIndex++) {
      testObj.subClassPropString = loopIndex < 1000 ? "hello" : 1;
    }
    trace("[IC] Success update subClassPropString with mismatch type")
  } catch (error) {
    trace("[IC] Fail to update subClassPropString with mismatch type. err: " + error + ", loopIndex: " + loopIndex)
  }

  try {
    for (loopIndex = 0; loopIndex < 2000; loopIndex++) {
      testObj.propNumber = loopIndex < 1000 ? 100 : "Hi";
    }
    trace("[IC] Success update propNumber with mismatch type")
  } catch (error) {
    trace("[IC] Fail to update propNumber with mismatch type. err: " + error + ", loopIndex: " + loopIndex);
  }

  try {
    for (loopIndex = 0; loopIndex < 2000; loopIndex++) {
      testObj.subClassPropString = loopIndex < 1000 ? 33 : "Hi";
    }
    trace("[IC] Success update subClassPropString with mismatch type")
  } catch (error) {
    trace("[IC] Fail to update subClassPropString with mismatch type. err: " + error + ", loopIndex: " + loopIndex);
  }

  try {
    let simpleSendable = new SimpleStringSendable();
    for (loopIndex = 0; loopIndex < 2000; loopIndex++) {
      testObj.subClassPropSendable = loopIndex < 1000 ? simpleSendable : 1;
    }
    trace("[IC] Success to update subClassPropSendable with mismatch type.");
  } catch (error) {
    trace("[IC] Fail to update subClassPropSendable with mismatch type. err: " + error + ", loopIndex: " + loopIndex);
  }

  try {
    for (loopIndex = 0; loopIndex < 2000; loopIndex++) {
      SubClass.staticSubClassPropString = loopIndex < 1000 ? "modify static" : 1;
    }
    trace("[IC] Success to modify constructor's property with mismatch type.");
  } catch (error) {
    trace("[IC] Fail to modify constructor's property with mismatch type. err: " + error + ", loopIndex: " + loopIndex);
  }
}

function testHotFunction(testObj: SubClass, loopIndex: number) {
  testObj.accessorPrivatePropString = loopIndex < 1000 ? "123" : 1;
}

function testHotFunctionConvertWithAccessor(testObj: SubClass, loopIndex: number) {
  let array = new Array<number>();
  array.push(loopIndex);
  testObj.accessorNumberToString = loopIndex;
  testObj.accessorGenerateSendable = array;
}

function testICCheckingUpdateInstanceAccessor(testObj: SubClass) {
  let loopIndex: number = 0;
  try {
    for (loopIndex = 0; loopIndex < 2000; loopIndex++) {
        testHotFunction(testObj, loopIndex);
    }
    trace("[IC] Success set prop through accessor with matched type");
  } catch (error) {
    trace("[IC] Fail to set prop through accessor with matched type. err: " + error);
  }
}

function testICCheckingConvertWithAccessor(testObj: SubClass) {
  let loopIndex: number = 0;
  try {
    for (loopIndex = 0; loopIndex < 2000; loopIndex++) {
      testHotFunctionConvertWithAccessor(testObj, loopIndex);
    }
    trace("[IC] Success set prop through accessor with matched type");
  } catch (error) {
    trace("[IC] Fail to set prop through accessor with matched type. err: " + error);
  }
}

function testICChecking(testObj: SubClass)
{
  trace("Start testICChecking");
  testICCheckingForUpdateInstanceProps(testObj);
  testICCheckingUpdateInstanceAccessor(testObj);
  testICCheckingConvertWithAccessor(testObj);
}

function testSetMismatchedType(testObj: SubClass)
{
  trace("Start testSetMismatchedType");
  try {
    testObj.propStringOrUndefined = 11;
    trace("Success update propStringOrUndefined to number with stobjbyname");
  } catch (error) {
    trace("Fail to update propStringOrUndefined to number with stobjbyname. err: " + error);
  }

  try {
    testObj.propNumberOrUndefined = "l'm string";
    trace("Success update propNumberOrUndefined to string with stobjbyname");
  } catch (error) {
    trace("Fail to update propNumberOrUndefined to string with stobjbyname. err: " + error);
  }

  try {
    testObj.propBoolOrUndefined = 11;
    trace("Success update propBoolOrUndefined to number with stobjbyname");
  } catch (error) {
    trace("Fail to update propBoolOrUndefined to number with stobjbyname. err: " + error);
  }

  try {
    testObj.propBigIntOrUndefined = "l'm string";
    trace("Success update propBigIntOrUndefined to string with stobjbyname");
  } catch (error) {
    trace("Fail to update propBigIntOrUndefined to string with stobjbyname. err: " + error);
  }

  try {
    testObj.propSenableOrUndefined = 11;
    trace("Success update propSenableOrUndefined to number with stobjbyname");
  } catch (error) {
    trace("Fail to update propSenableOrUndefined to number with stobjbyname. err: " + error);
  }
}

function testSharedObjectFreeze(testObj: SubClass)
{
  trace("Start testSharedObjectFreeze");
  trace("isFrozen: " + Object.isFrozen(testObj));
  Object.freeze(testObj);
  trace("isFrozen: " + Object.isFrozen(testObj));
  try {
    testObj.subClassPropString = "I'm string";
  } catch (error) {
    trace("Fail to set properties after frozen. err: " + error);
  }
}

function testSharedFunctionFreeze(testClass)
{
  trace("Start testSharedFunctionFreeze");
  trace("isFrozen: " + Object.isFrozen(testClass));
  Object.freeze(testClass);
  trace("isFrozen: " + Object.isFrozen(testClass));
  try {
    testClass.staticSubClassPropString = "I'm string";
  } catch (error) {
    trace("Fail to set properties after frozen. err: " + error);
  }
}

let b = new SubClass();
let c = new SubClass();
b.subClassPropSendable = new SimpleStringSendable();
b.propSenableOrNull = new SimpleStringSendable();
b.propSenableOrUndefined = new SimpleStringSendable();
testUpdate(b);
testDelete(b);
testExtend(b);
testObjectProtoFunc(c);
testUpdateWithType(b);
testKeywords(b);
testNormInherit();
testICChecking(b);
testSetMismatchedType(b);
testSharedObjectFreeze(b);
testSharedFunctionFreeze(SubClass);
assert_trace([
  "I'm propString",
  "I'm propString",
  "I'm simple sendable's propString",
  "I'm simple sendable's propString",
  "I'm simple sendable's propString",
  "Start testUpdateInstancePropsToNull",
  "Success update propString to null with stobjbyname",
  "Success update subClassPropSendable to null with stobjbyname",
  "Fail to update propNumber to null with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update propBool to null with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update propBigInt1 to null with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update propBigInt2 to null with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Success update propStringOrNull to null with stobjbyname",
  "Success update propNumberOrNull to null with stobjbyname",
  "Success update propBoolOrNull to null with stobjbyname",
  "Success update propBigIntOrNull to null with stobjbyname",
  "Success update propSenableOrNull to null with stobjbyname",
  "Start testUpdateInstancePropsToUndefined",
  "Success update propString to undefined with stobjbyname",
  "Success update subClassPropSendable to undefined with stobjbyname",
  "Success update propNumber to undefined with stobjbyname",
  "Success update propBool to undefined with stobjbyname",
  "Success update propBigInt1 to undefined with stobjbyname",
  "Success update propBigInt2 to undefined with stobjbyname",
  "Success update propStringOrUndefined to undefined with stobjbyname",
  "Success update propNumberOrUndefined to undefined with stobjbyname",
  "Success update propBoolOrUndefined to undefined with stobjbyname",
  "Success update propBigIntOrUndefined to undefined with stobjbyname",
  "Success update propSenableOrUndefined to undefined with stobjbyname",
  "Success update subClassPropString with defineProperties",
  "Success update propNumber with defineProperty",
  "Fail to update subClassPropString with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Start testUpdateInstanceAccessor",
  "Fail to replace accessor. err: TypeError: Cannot define property",
  "Success set prop through accessor with matched type",
  "Fail to set prop through accessor with mismatched type. err: TypeError: Cannot set sendable property with mismatched type",
  "Start testUpdateInstanceFunction",
  "Fail to replace instance's func. err: TypeError: Cannot assign to read only property",
  "Start testUpdatePrototype",
  "Fail to update prototype. err: TypeError: Cannot add property \"staticSubClassPropString\" in prevent extensions",
  "Fail to extend prop to constructor's prototype. err: TypeError: Cannot add property \"tmpProp\" in prevent extensions",
  "I'm propString",
  "Fail to change constructor of instance's prototype. err: TypeError: Cannot assign to read only property",
  "Fail to replace instance's prototype. err: TypeError: Cannot set proto with sendable object",
  "Fail to extend instance's prototype. err: TypeError: Cannot define property",
  "Start testUpdateConstructor",
  "Fail to modify constructor's method. err: TypeError: Cannot assign to read only property",
  "Success to modify property to constructor's property.",
  "Start testDelete",
  "Fail to delete propNumber. err: TypeError: Cannot delete property",
  "Start testExtend",
  "Fail to extend prop with defineProperty. err: TypeError: Cannot define property",
  "Fail to extend prop1 with defineProperty. err: TypeError: Cannot define property",
  "Fail to extend prop2 with defineProperties. err: TypeError: Cannot define property",
  "Fail to extend prop3 with stobjbyname. err: TypeError: Cannot add property \"prop3\" in prevent extensions",
  "Start testObjectProtoFunc",
  "Start testObjectAssign",
  "Fail to call Object.assign to extend target. err: TypeError: Cannot add property \"a\" in prevent extensions",
  "Fail to call Object.assign to update propString with mismatched type. err: TypeError: Cannot set sendable property with mismatched type",
  "Success to call Object.assign to update propString",
  "Start testObjectCreate",
  "Fail to call Object.create. err: TypeError: Cannot create object with sendable proto",
  "Start testObjectSetPrototypeOf",
  "Fail to call Object.setPrototypeOf. err: TypeError: Cannot set proto with sendable object",
  "Start testObjectAttributesAndExtensible",
  "Fail to update propNumber to configurable with defineProperty. err: TypeError: Cannot define property",
  "isFrozen: false",
  "Success to call Object.freeze",
  "isFrozen: true",
  "isSealed: true",
  "Success to call Object.seal in sealed state",
  "isExtensible: false",
  "Success to call Object.preventExtensions in preventExtensions state.",
  "Start testUpdateWithType",
  "Fail to update string to int with stobjbynamme. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update bigInt to int with stobjbynamme. err: TypeError: Cannot set sendable property with mismatched type",
  "Success update bigInt to bigInt with stobjbynamme.",
  "Fail to update subClassPropSendable to number with defineProperty. err: TypeError: Cannot set sendable property with mismatched type",
  "I'm constructor for SimpleNumberSendable",
  "Success update subClassPropSendable to numberSendable with defineProperty.",
  "Start testKeywords",
  "typeof sendable object: object",
  "typeof sendable function: function",
  "sendable instanceof Object: false",
  "sendable instanceof SubClass: true",
  "sendable instanceof SuperClass: true",
  "Start testNormInherit",
  "Fail to define normal class inherit from sendable class, err: TypeError: The subclass of sendable class must be a sendable class",
  "Start testICChecking",
  "[IC] Fail to update subClassPropString with mismatch type. err: TypeError: Cannot set sendable property with mismatched type, loopIndex: 1000",
  "[IC] Fail to update propNumber with mismatch type. err: TypeError: Cannot set sendable property with mismatched type, loopIndex: 1000",
  "[IC] Fail to update subClassPropString with mismatch type. err: TypeError: Cannot set sendable property with mismatched type, loopIndex: 0",
  "I'm simple sendable's propString",
  "[IC] Fail to update subClassPropSendable with mismatch type. err: TypeError: Cannot set sendable property with mismatched type, loopIndex: 1000",
  "[IC] Fail to modify constructor's property with mismatch type. err: TypeError: Cannot set sendable property with mismatched type, loopIndex: 1000",
  "[IC] Fail to set prop through accessor with matched type. err: TypeError: Cannot set sendable property with mismatched type",
  "[IC] Success set prop through accessor with matched type",
  "Start testSetMismatchedType",
  "Fail to update propStringOrUndefined to number with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update propNumberOrUndefined to string with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update propBoolOrUndefined to number with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update propBigIntOrUndefined to string with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Fail to update propSenableOrUndefined to number with stobjbyname. err: TypeError: Cannot set sendable property with mismatched type",
  "Start testSharedObjectFreeze",
  "isFrozen: false",
  "isFrozen: true",
  "Fail to set properties after frozen. err: TypeError: Cannot assign to read only property",
  "Start testSharedFunctionFreeze",
  "isFrozen: false",
  "isFrozen: true",
  "Fail to set properties after frozen. err: TypeError: Cannot assign to read only property",
]);
test_end();
