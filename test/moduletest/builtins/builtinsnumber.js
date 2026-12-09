/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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
 * @tc.name:builtins
 * @tc.desc:test builtins
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
let result = Number.parseInt("16947500000");
trace("builtins number start");
trace("parseInt result = " + result);
trace(1 / 0.75 * 0.6);
trace(1 / (-1 * 0));

trace("builtins number parsefloat");
trace(Number.parseFloat())
trace(Number.parseFloat(123))
trace(Number.parseFloat(new Number(-0.12)))
trace(Number.parseFloat("10.123"))
trace(Number.parseFloat("-0"))
trace(Number.parseFloat("0"))
trace(Number.parseFloat("-1000, 0"))
trace(Number.parseFloat("-1000"))
trace(Number.parseFloat("-0.12"))
trace(Number.parseFloat("  01 ", "1"))
trace(Number.parseFloat("123456e10"))
trace(Number.parseFloat("123456e10"))
trace(Number.parseFloat("1.0"))
trace(Number.parseFloat("1e0"))
trace(Number.parseFloat("10.0e-0"))
trace(Number.parseFloat("10.0e0"))
trace(Number.parseFloat("100.0E1"))
trace(Number.parseFloat("5e-324"))

trace("builtins global parsefloat");
trace(parseFloat())
trace(parseFloat(123))
trace(parseFloat(new Number(-0.12)))
trace(parseFloat("10.123"))
trace(parseFloat("-0"))
trace(parseFloat("0"))
trace(parseFloat("-1000, 0"))
trace(parseFloat("-1000"))
trace(parseFloat("-0.12"))
trace(parseFloat("  01 ", "1"))
trace(parseFloat("123456e10"))
trace(parseFloat("123456e10"))
trace(parseFloat("5e-324"))

trace("builtins number parseint");
trace(Number.parseInt())
trace(Number.parseInt(undefined))
trace(Number.parseInt(null))
trace(Number.parseInt(123))
trace(Number.parseInt(new Number(-2)))
trace(Number.parseInt("10.123"))
trace(Number.parseInt("-0"))
trace(Number.parseInt("0"))
trace(Number.parseInt("-1000, 0"))
trace(Number.parseInt("-1000"))
trace(Number.parseInt("  01 ", "1"))
trace(Number.parseInt("123456e10"))
trace(Number.parseInt("1.0"))
trace(Number.parseInt("1e0"))
trace(Number.parseInt("10.0e-0"))
trace(Number.parseInt("10.0e0"))
trace(Number.parseInt("100.0E1"))
trace(Number.parseInt("100", 2))
trace(Number.parseInt("100", 4))
trace(Number.parseInt("100", 8))
trace(Number.parseInt("100", 10))
trace(Number.parseInt("100", 16))

trace("builtins global parseint");
trace(parseInt())
trace(parseInt(undefined))
trace(parseInt(null))
trace(parseInt(123))
trace(parseInt(new Number(-2)))
trace(parseInt("10.123"))
trace(parseInt("-0"))
trace(parseInt("0"))
trace(parseInt("-1000, 0"))
trace(parseInt("-1000"))
trace(parseInt("  01 ", "1"))
trace(parseInt("123456e10"))
trace(parseInt("1.0"))
trace(parseInt("1e0"))
trace(parseInt("10.0e-0"))
trace(parseInt("10.0e0"))
trace(parseInt("100.0E1"))
trace(parseInt("100", 2))
trace(parseInt("100", 4))
trace(parseInt("100", 8))
trace(parseInt("100", 10))
trace(parseInt("100", 16))

trace("builtins number isnan");
trace(Number.isNaN());
trace(Number.isNaN(undefined));
trace(Number.isNaN(null));
trace(Number.isNaN(NaN));
trace(Number.isNaN(0));
trace(Number.isNaN(1));
trace(Number.isNaN(-123));
trace(Number.isNaN(1.23));
trace(Number.isNaN(-1.23e10));
trace(Number.isNaN(NaN, 1));
trace(Number.isNaN(NaN + 1));
trace(Number.isNaN(0/0));
trace(Number.isNaN(Infinity));

trace("builtins global isnan");
trace(isNaN());
trace(isNaN(undefined));
trace(isNaN(null));
trace(isNaN(NaN));
trace(isNaN(0));
trace(isNaN(1));
trace(isNaN(-123));
trace(isNaN(1.23));
trace(isNaN(-1.23e10));
trace(isNaN(NaN, 1));
trace(isNaN(NaN + 1));
trace(isNaN(0/0));
trace(isNaN(Infinity));

trace("builtins number isfinite");
trace(Number.isFinite());
trace(Number.isFinite(undefined));
trace(Number.isFinite(null));
trace(Number.isFinite(NaN));
trace(Number.isFinite(Infinity));
trace(Number.isFinite(-Infinity));
trace(Number.isFinite(0.0));
trace(Number.isFinite(-0.0));
trace(Number.isFinite(123));
trace(Number.isFinite(1.23));

trace("builtins global isfinite");
trace(isFinite());
trace(isFinite(undefined));
trace(isFinite(null));
trace(isFinite(NaN));
trace(isFinite(Infinity));
trace(isFinite(-Infinity));
trace(isFinite(0.0));
trace(isFinite(-0.0));
trace(isFinite(123));
trace(isFinite(1.23));

trace("builtins number isinteger");
trace(Number.isInteger());
trace(Number.isInteger(undefined));
trace(Number.isInteger(null));
trace(Number.isInteger(NaN));
trace(Number.isInteger(Infinity));
trace(Number.isInteger(0));
trace(Number.isInteger(-0));
trace(Number.isInteger(-0.0));
trace(Number.isInteger(123));
trace(Number.isInteger(-123));
trace(Number.isInteger(1.23));
trace(Number.isInteger(-1.23));
trace(Number.isInteger("2"));
trace(Number.isInteger(9007199254740991));
trace(Number.isInteger(9007199254740991.0));
trace(Number.isInteger(9007199254740991.1));
trace(Number.isInteger(9007199254740991.5));
trace(Number.isInteger(9007199254740992.0));
trace(Number.isInteger(-9007199254740991));
trace(Number.isInteger(-9007199254740991.0));
trace(Number.isInteger(-9007199254740991.1));
trace(Number.isInteger(-9007199254740991.5));
trace(Number.isInteger(-9007199254740992.0));
trace(Number.isInteger(1.0e22));
trace(Number.isInteger(-1.0e22));

trace("builtins number issafeinteger");
trace(Number.isSafeInteger());
trace(Number.isSafeInteger(undefined));
trace(Number.isSafeInteger(null));
trace(Number.isSafeInteger(NaN));
trace(Number.isSafeInteger(Infinity));
trace(Number.isSafeInteger(0));
trace(Number.isSafeInteger(-0));
trace(Number.isSafeInteger(-0.0));
trace(Number.isSafeInteger(123));
trace(Number.isSafeInteger(-123));
trace(Number.isSafeInteger(1.23));
trace(Number.isSafeInteger(-1.23));
trace(Number.isSafeInteger("2"));
trace(Number.isSafeInteger(9007199254740991));
trace(Number.isSafeInteger(9007199254740991.0));
trace(Number.isSafeInteger(9007199254740991.1));
trace(Number.isSafeInteger(9007199254740991.5));
trace(Number.isSafeInteger(9007199254740992.0));
trace(Number.isSafeInteger(-9007199254740991));
trace(Number.isSafeInteger(-9007199254740991.0));
trace(Number.isSafeInteger(-9007199254740991.1));
trace(Number.isSafeInteger(-9007199254740991.5));
trace(Number.isSafeInteger(-9007199254740992.0));
trace(Number.isSafeInteger(1.0e22));
trace(Number.isSafeInteger(-1.0e22));

trace("builtins number tostring");
trace((10 ** 21.5).toString())
trace((10 ** 21.5).toString())
let n1 = new Number(0)
trace(n1.toString())
trace(n1.toString())
n1 = new Number(-0)
trace(n1.toString())
trace(n1.toString())
n1 = new Number(-1)
trace(n1.toString())
trace(n1.toString())
n1 = new Number(-1000000000)
trace(n1.toString())
trace(n1.toString())
n1 = new Number(-1000000000.1233444)
trace(n1.toString())
trace(n1.toString())
let n2 = new Number(10000.1234)
trace(n2.toString())
trace(n2.toString())
n2 = new Number(1000)
trace(n2.toString())
trace(n2.toString())
n2 = new Number(10000123456)
trace(n2.toString())
trace(n2.toString())
n2 = new Number(0.000000000010000123456)
trace(n2.toString())
trace(n2.toString())
n2 = new Number(0.000000000010000123456e10)
trace(n2.toString())
trace(n2.toString())
n2 = new Number(123456e10)
trace(n2.toString())
trace(n2.toString())

// math.atanh
try {
    const bigIntTest = -2147483647n;
    const test = Math.atanh(bigIntTest);
} catch(e) {
    trace(e);
};

var s = (2.2250738585072e-308).toString(36)
trace(s)

trace(Number.parseInt("4294967294"))
trace(Number.parseInt("2147483648"))

trace(Number.parseFloat("10000000000000000000000.0"));


trace("builtins number end");
test_end();
