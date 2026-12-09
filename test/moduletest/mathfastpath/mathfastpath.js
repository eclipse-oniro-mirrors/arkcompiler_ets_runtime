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
 * @tc.name:mathfastpath
 * @tc.desc:test Math builtins numeric fast paths preserve baseline semantics
 * @tc.type: FUNC
 * @tc.require:
 */

function show(name, v) {
    var s;
    if (typeof v === "number") {
        if (v === 0) s = (1 / v === -Infinity) ? "-0" : "+0";
        else s = v + "";
    } else s = v + "";
    return name + " = " + s;
}
var fns = ["abs", "ceil", "floor", "round", "sin", "cos", "sqrt"];
var vals = [0, -0, 1, -1, 0.5, -0.5, 0.4999999999999999, -0.4999999999999999,
    1.5, -1.5, 2.5, -2.5, 0.75, -0.75, NaN, Infinity, -Infinity,
    2147483647, -2147483648, 2147483648, -2147483649,
    9007199254740991, -9007199254740991, 4503599627370495.5,
    1e-323, -1e-323, 1.7976931348623157e308, -1.7976931348623157e308];
var loopResults = [];
for (var f of fns) {
    for (var v of vals) {
        var out = Math[f](v);
        if ((f === "sin" || f === "cos") && typeof out === "number" && isFinite(out) && out !== 0) {
            out = Number(out.toFixed(10));
        }
        loopResults.push(show("Math." + f + "(" + (Object.is(v, -0) ? "-0" : v) + ")", out));
    }
}
assert_equal(loopResults.join(","), "Math.abs(0) = +0,Math.abs(-0) = +0,Math.abs(1) = 1,Math.abs(-1) = 1,Math.abs(0.5) = 0.5,Math.abs(-0.5) = 0.5,Math.abs(0.4999999999999999) = 0.4999999999999999,Math.abs(-0.4999999999999999) = 0.4999999999999999,Math.abs(1.5) = 1.5,Math.abs(-1.5) = 1.5,Math.abs(2.5) = 2.5,Math.abs(-2.5) = 2.5,Math.abs(0.75) = 0.75,Math.abs(-0.75) = 0.75,Math.abs(NaN) = NaN,Math.abs(Infinity) = Infinity,Math.abs(-Infinity) = Infinity,Math.abs(2147483647) = 2147483647,Math.abs(-2147483648) = 2147483648,Math.abs(2147483648) = 2147483648,Math.abs(-2147483649) = 2147483649,Math.abs(9007199254740991) = 9007199254740991,Math.abs(-9007199254740991) = 9007199254740991,Math.abs(4503599627370495.5) = 4503599627370495.5,Math.abs(1e-323) = 1e-323,Math.abs(-1e-323) = 1e-323,Math.abs(1.7976931348623157e+308) = 1.7976931348623157e+308,Math.abs(-1.7976931348623157e+308) = 1.7976931348623157e+308,Math.ceil(0) = +0,Math.ceil(-0) = -0,Math.ceil(1) = 1,Math.ceil(-1) = -1,Math.ceil(0.5) = 1,Math.ceil(-0.5) = -0,Math.ceil(0.4999999999999999) = 1,Math.ceil(-0.4999999999999999) = -0,Math.ceil(1.5) = 2,Math.ceil(-1.5) = -1,Math.ceil(2.5) = 3,Math.ceil(-2.5) = -2,Math.ceil(0.75) = 1,Math.ceil(-0.75) = -0,Math.ceil(NaN) = NaN,Math.ceil(Infinity) = Infinity,Math.ceil(-Infinity) = -Infinity,Math.ceil(2147483647) = 2147483647,Math.ceil(-2147483648) = -2147483648,Math.ceil(2147483648) = 2147483648,Math.ceil(-2147483649) = -2147483649,Math.ceil(9007199254740991) = 9007199254740991,Math.ceil(-9007199254740991) = -9007199254740991,Math.ceil(4503599627370495.5) = 4503599627370496,Math.ceil(1e-323) = 1,Math.ceil(-1e-323) = -0,Math.ceil(1.7976931348623157e+308) = 1.7976931348623157e+308,Math.ceil(-1.7976931348623157e+308) = -1.7976931348623157e+308,Math.floor(0) = +0,Math.floor(-0) = -0,Math.floor(1) = 1,Math.floor(-1) = -1,Math.floor(0.5) = +0,Math.floor(-0.5) = -1,Math.floor(0.4999999999999999) = +0,Math.floor(-0.4999999999999999) = -1,Math.floor(1.5) = 1,Math.floor(-1.5) = -2,Math.floor(2.5) = 2,Math.floor(-2.5) = -3,Math.floor(0.75) = +0,Math.floor(-0.75) = -1,Math.floor(NaN) = NaN,Math.floor(Infinity) = Infinity,Math.floor(-Infinity) = -Infinity,Math.floor(2147483647) = 2147483647,Math.floor(-2147483648) = -2147483648,Math.floor(2147483648) = 2147483648,Math.floor(-2147483649) = -2147483649,Math.floor(9007199254740991) = 9007199254740991,Math.floor(-9007199254740991) = -9007199254740991,Math.floor(4503599627370495.5) = 4503599627370495,Math.floor(1e-323) = +0,Math.floor(-1e-323) = -1,Math.floor(1.7976931348623157e+308) = 1.7976931348623157e+308,Math.floor(-1.7976931348623157e+308) = -1.7976931348623157e+308,Math.round(0) = +0,Math.round(-0) = -0,Math.round(1) = 1,Math.round(-1) = -1,Math.round(0.5) = 1,Math.round(-0.5) = -0,Math.round(0.4999999999999999) = +0,Math.round(-0.4999999999999999) = -0,Math.round(1.5) = 2,Math.round(-1.5) = -1,Math.round(2.5) = 3,Math.round(-2.5) = -2,Math.round(0.75) = 1,Math.round(-0.75) = -1,Math.round(NaN) = NaN,Math.round(Infinity) = Infinity,Math.round(-Infinity) = -Infinity,Math.round(2147483647) = 2147483647,Math.round(-2147483648) = -2147483648,Math.round(2147483648) = 2147483648,Math.round(-2147483649) = -2147483649,Math.round(9007199254740991) = 9007199254740991,Math.round(-9007199254740991) = -9007199254740991,Math.round(4503599627370495.5) = 4503599627370496,Math.round(1e-323) = +0,Math.round(-1e-323) = -0,Math.round(1.7976931348623157e+308) = 1.7976931348623157e+308,Math.round(-1.7976931348623157e+308) = -1.7976931348623157e+308,Math.sin(0) = +0,Math.sin(-0) = -0,Math.sin(1) = 0.8414709848,Math.sin(-1) = -0.8414709848,Math.sin(0.5) = 0.4794255386,Math.sin(-0.5) = -0.4794255386,Math.sin(0.4999999999999999) = 0.4794255386,Math.sin(-0.4999999999999999) = -0.4794255386,Math.sin(1.5) = 0.9974949866,Math.sin(-1.5) = -0.9974949866,Math.sin(2.5) = 0.5984721441,Math.sin(-2.5) = -0.5984721441,Math.sin(0.75) = 0.68163876,Math.sin(-0.75) = -0.68163876,Math.sin(NaN) = NaN,Math.sin(Infinity) = NaN,Math.sin(-Infinity) = NaN,Math.sin(2147483647) = -0.7249165551,Math.sin(-2147483648) = 0.9713101758,Math.sin(2147483648) = -0.9713101758,Math.sin(-2147483649) = 0.3246857002,Math.sin(9007199254740991) = -0.0139493246,Math.sin(-9007199254740991) = 0.0139493246,Math.sin(4503599627370495.5) = 0.9999756756,Math.sin(1e-323) = +0,Math.sin(-1e-323) = -0,Math.sin(1.7976931348623157e+308) = 0.0049619548,Math.sin(-1.7976931348623157e+308) = -0.0049619548,Math.cos(0) = 1,Math.cos(-0) = 1,Math.cos(1) = 0.5403023059,Math.cos(-1) = 0.5403023059,Math.cos(0.5) = 0.8775825619,Math.cos(-0.5) = 0.8775825619,Math.cos(0.4999999999999999) = 0.8775825619,Math.cos(-0.4999999999999999) = 0.8775825619,Math.cos(1.5) = 0.0707372017,Math.cos(-1.5) = 0.0707372017,Math.cos(2.5) = -0.8011436155,Math.cos(-2.5) = -0.8011436155,Math.cos(0.75) = 0.7316888689,Math.cos(-0.75) = 0.7316888689,Math.cos(NaN) = NaN,Math.cos(Infinity) = NaN,Math.cos(-Infinity) = NaN,Math.cos(2147483647) = -0.6888366919,Math.cos(-2147483648) = 0.2378161946,Math.cos(2147483648) = 0.2378161946,Math.cos(-2147483649) = 0.9458219685,Math.cos(9007199254740991) = -0.9999027034,Math.cos(-9007199254740991) = -0.9999027034,Math.cos(4503599627370495.5) = -0.006974832,Math.cos(1e-323) = 1,Math.cos(-1e-323) = 1,Math.cos(1.7976931348623157e+308) = -0.9999876894,Math.cos(-1.7976931348623157e+308) = -0.9999876894,Math.sqrt(0) = +0,Math.sqrt(-0) = -0,Math.sqrt(1) = 1,Math.sqrt(-1) = NaN,Math.sqrt(0.5) = 0.7071067811865476,Math.sqrt(-0.5) = NaN,Math.sqrt(0.4999999999999999) = 0.7071067811865475,Math.sqrt(-0.4999999999999999) = NaN,Math.sqrt(1.5) = 1.224744871391589,Math.sqrt(-1.5) = NaN,Math.sqrt(2.5) = 1.5811388300841898,Math.sqrt(-2.5) = NaN,Math.sqrt(0.75) = 0.8660254037844386,Math.sqrt(-0.75) = NaN,Math.sqrt(NaN) = NaN,Math.sqrt(Infinity) = Infinity,Math.sqrt(-Infinity) = NaN,Math.sqrt(2147483647) = 46340.950001051984,Math.sqrt(-2147483648) = NaN,Math.sqrt(2147483648) = 46340.95001184158,Math.sqrt(-2147483649) = NaN,Math.sqrt(9007199254740991) = 94906265.62425154,Math.sqrt(-9007199254740991) = NaN,Math.sqrt(4503599627370495.5) = 67108863.99999999,Math.sqrt(1e-323) = 3.1434555694052576e-162,Math.sqrt(-1e-323) = NaN,Math.sqrt(1.7976931348623157e+308) = 1.3407807929942596e+154,Math.sqrt(-1.7976931348623157e+308) = NaN");
assert_equal(show("Math.abs('-7')", Math.abs("-7")), "Math.abs('-7') = 7");
assert_equal(show("Math.ceil('3.2')", Math.ceil("3.2")), "Math.ceil('3.2') = 4");
assert_equal(show("Math.floor(null)", Math.floor(null)), "Math.floor(null) = +0");
assert_equal(show("Math.round(true)", Math.round(true)), "Math.round(true) = 1");
assert_equal(show("Math.round(undefined)", Math.round(undefined)), "Math.round(undefined) = NaN");
assert_equal(show("Math.sqrt('')", Math.sqrt("")), "Math.sqrt('') = +0");
assert_equal(show("Math.abs([])", Math.abs([])), "Math.abs([]) = +0");
assert_equal(show("Math.abs([-3])", Math.abs([-3])), "Math.abs([-3]) = 3");
var effects = [];
var coercer = { valueOf: function () { effects.push("valueOf"); return -2.5; } };
assert_equal(show("Math.round(coercer)", Math.round(coercer)), "Math.round(coercer) = -2");
assert_equal(effects.join(","), "valueOf");
try {
    Math.ceil({ valueOf: function () { throw new TypeError("coerce boom"); } });

    assert_unreachable();
} catch (e) {
    assert_equal(e.name + " " + e.message, "TypeError coerce boom");
}
assert_equal(show("Math.abs()", Math.abs()), "Math.abs() = NaN");
assert_equal(show("Math.round()", Math.round()), "Math.round() = NaN");
var r1 = Math.random(), r2 = Math.random();
assert_true(r1 >= 0 && r1 < 1 && r2 >= 0 && r2 < 1);
test_end();
