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
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * @tc.name:math_extra
 * @tc.desc:fill coverage gap for math_extra (assert-style)
 * @tc.type: FUNC
 */
// Coverage gap: Math methods not exercised by any other moduletest.
assert_equal(Math.acos(1), 0);
assert_equal(Math.acosh(1), 0);
assert_equal(Math.asin(0), 0);
assert_equal(Math.asinh(0), 0);
assert_equal(Math.atan(0), 0);
assert_equal(Math.atanh(0), 0);
assert_equal(Math.atan2(0, 1), 0);
assert_true(Math.abs(Math.atan2(1, 0) - Math.PI / 2) < 1e-15);
assert_equal(Math.cbrt(0), 0);
assert_equal(Math.cbrt(1), 1);
assert_equal(Math.cbrt(8), 2);
assert_equal(Math.cbrt(-8), -2);
assert_equal(Math.clz32(0), 32);
assert_equal(Math.clz32(1), 31);
assert_equal(Math.clz32(-1), 0);
assert_equal(Math.cosh(0), 1);
assert_equal(Math.expm1(0), 0);
assert_true(Math.abs(Math.expm1(1) - (Math.E - 1)) < 1e-15);
assert_equal(Math.fround(0), 0);
assert_equal(Math.fround(1.5), 1.5);
assert_equal(Math.fround(-1.5), -1.5);
assert_equal(Math.imul(0, 0), 0);
assert_equal(Math.imul(2, 3), 6);
assert_equal(Math.imul(-1, 1), -1);
assert_equal(Math.imul(0xffffffff, 5), -5);
assert_equal(Math.log1p(0), 0);
assert_true(Math.abs(Math.log1p(1) - Math.LN2) < 1e-15);
assert_equal(Math.sign(0), 0);
assert_equal(Math.sign(2), 1);
assert_equal(Math.sign(-3), -1);
assert_true(isNaN(Math.sign(NaN)));
assert_equal(Math.sinh(0), 0);
assert_equal(Math.tanh(0), 0);
test_end();
