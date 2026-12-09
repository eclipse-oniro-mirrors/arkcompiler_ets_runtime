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
 * @tc.name:builtins_number_math_assert
 * @tc.desc:fill assert-style coverage gaps for Number / Math / BigInt / Boolean builtins
 * @tc.type: FUNC
 */

assert_true(Number.isFinite(1));
assert_true(!Number.isFinite(Infinity));
assert_true(!Number.isFinite(NaN));
assert_true(Number.isInteger(3));
assert_true(!Number.isInteger(3.14));
assert_true(Number.isNaN(NaN));
assert_true(!Number.isNaN(1));
assert_true(Number.isSafeInteger(Number.MAX_SAFE_INTEGER));
assert_true(!Number.isSafeInteger(Number.MAX_SAFE_INTEGER + 1));
assert_true(!Number.isSafeInteger(3.14));
assert_equal(Number.parseInt("42"), 42);
assert_equal(Number.parseInt("0xff"), 255);
assert_equal(Number.parseFloat("3.14"), 3.14);
assert_true(Number.isNaN(Number.parseFloat("abc")));

assert_equal(Number.MAX_SAFE_INTEGER, 9007199254740991);
assert_equal(Number.MIN_SAFE_INTEGER, -9007199254740991);
assert_equal(Number.MAX_VALUE, 1.7976931348623157e+308);
assert_equal(Number.MIN_VALUE, 5e-324);
assert_equal(Number.EPSILON, 2.220446049250313e-16);
assert_true(Number.isNaN(Number.NaN));
assert_equal(Number.NEGATIVE_INFINITY, -Infinity);
assert_equal(Number.POSITIVE_INFINITY, Infinity);

assert_equal((1.1).toFixed(0), "1");
assert_equal((1.999).toFixed(2), "2.00");
assert_equal((1.23456).toFixed(2), "1.23");
assert_equal((123.456).toPrecision(2), "1.2e+2");
assert_equal((3.14159).toExponential(2), "3.14e+0");
assert_equal((42).toString(), "42");
assert_equal((255).toString(16), "ff");
assert_equal((1.5).valueOf(), 1.5);

assert_equal(Math.abs(-5), 5);
assert_equal(Math.ceil(1.1), 2);
assert_equal(Math.floor(1.9), 1);
assert_equal(Math.round(2.5), 3);
assert_equal(Math.round(2.4), 2);
assert_equal(Math.trunc(1.9), 1);
assert_equal(Math.trunc(-1.9), -1);
assert_equal(Math.sqrt(16), 4);
assert_true(Number.isNaN(Math.sqrt(-1)));
assert_equal(Math.exp(0), 1);
assert_true(Math.abs(Math.exp(1) - Math.E) < 1e-15);
assert_equal(Math.log(1), 0);
assert_true(Math.abs(Math.log(Math.E) - 1) < 1e-15);
assert_equal(Math.log2(8), 3);
assert_equal(Math.log10(1000), 3);
assert_equal(Math.pow(2, 10), 1024);
assert_equal(Math.max(1, 2, 3), 3);
assert_equal(Math.min(1, 2, 3), 1);
assert_equal(Math.max(), -Infinity);
assert_equal(Math.min(), Infinity);
assert_true(Math.random() >= 0 && Math.random() < 1);
assert_equal(Math.sin(0), 0);
assert_equal(Math.cos(0), 1);
assert_equal(Math.tan(0), 0);
assert_true(Math.abs(Math.hypot(3, 4) - 5) < 1e-15);

assert_equal(BigInt(123), 123n);
assert_equal(BigInt("456"), 456n);
assert_equal(BigInt.asIntN(8, 127n), 127n);
assert_equal(BigInt.asIntN(8, 128n), -128n);
assert_equal(BigInt.asUintN(8, -1n), 255n);
assert_equal(BigInt.asUintN(8, 256n), 0n);
assert_equal((255n).toString(), "255");
assert_equal((255n).toString(16), "ff");
assert_equal(BigInt(123).valueOf(), 123n);

assert_equal(true.toString(), "true");
assert_equal(false.toString(), "false");
assert_true((new Boolean(true)).valueOf());
assert_true(!(new Boolean(false)).valueOf());
test_end();
