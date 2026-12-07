/*
 * Copyright (c) 2023 Shenzhen Kaihong Digital Industry Development Co., Ltd.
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
 * @tc.name:property detector
 * @tc.desc:test property detector
 * @tc.type: FUNC
 * @tc.require: issueI83B0E
 */

assert_true(ArkTools.isRegExpFlagsDetectorValid())
Object.defineProperty(RegExp.prototype, 'flags', {
  get: function () {
    return undefined;
  }
});
assert_true(!(ArkTools.isRegExpFlagsDetectorValid()))

let str = '这是一段原始文本,"3c这要替换4d"!';
let regexp = /([0-9])([a-z])/g
let newStr1 = str.replace(regexp, "$1" );
assert_equal(newStr1, "这是一段原始文本,\"3这要替换4\"!")
assert_true(ArkTools.isRegExpReplaceDetectorValid())

let p = RegExp.prototype
let unused = p[Symbol.replace]
assert_true(ArkTools.isRegExpReplaceDetectorValid())

p["replace"] = function () {return "abc"}
assert_true(ArkTools.isRegExpReplaceDetectorValid())

regexp.__proto__ = {}
let newStr2 = str.replace(regexp, "$2" );
assert_equal(newStr2, "这是一段原始文本,\"3c这要替换4d\"!")
assert_true(!(ArkTools.isRegExpReplaceDetectorValid()))

// resume regexp.__proto__
regexp.__proto__ = p
p[Symbol.replace] = function () {return "aaa"}
let newStr3 = str.replace(regexp, "$3" );
assert_equal(newStr3, "aaa")
assert_true(!(ArkTools.isRegExpReplaceDetectorValid()))

p[Symbol.replace] = function () {return 4}
let newStr4 = str.replace( /([0-9])([a-z])/g,"$4" );
assert_equal(newStr4, 4)
assert_true(!(ArkTools.isRegExpReplaceDetectorValid()))

assert_true(ArkTools.isNumberStringNotRegexpLikeDetectorValid());
String.prototype[Symbol.matchAll] = function () {return "aaa"}
assert_true(!(ArkTools.isNumberStringNotRegexpLikeDetectorValid()));

for (let i = 0; i < 15; i++) {
  let __proto__ = ['a', 'b'];
  0x3fffffff.__proto__.__proto__ = [1, 2, 3];
  __proto__.var06 = 1;
}
assert_equal("RegisterOnProtoChain success", "RegisterOnProtoChain success");
test_end();
