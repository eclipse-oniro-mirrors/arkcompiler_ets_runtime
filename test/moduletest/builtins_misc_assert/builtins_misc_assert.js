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
 * @tc.name:builtins_misc_assert
 * @tc.desc:fill coverage gaps for ECMAScript builtins (Date/RegExp/Error/ArrayBuffer/DataView/Atomics)
 * @tc.type: FUNC
 */

let d = new Date(Date.UTC(2021, 5, 15, 10, 20, 30, 123));
assert_equal(d.getTime(), Date.UTC(2021, 5, 15, 10, 20, 30, 123));
assert_equal(d.toISOString(), "2021-06-15T10:20:30.123Z");
assert_equal(d.toJSON(), "2021-06-15T10:20:30.123Z");
assert_equal(d.valueOf(), d.getTime());
assert_equal(d.getMilliseconds(), 123);
assert_equal(d.getSeconds(), 30);
assert_equal(d.getMinutes(), 20);
assert_equal(d.getDay(), 2);
assert_equal(d.getFullYear(), 2021);
assert_equal(d.getMonth(), 5);
assert_equal(d.getDate(), 15);
assert_equal(d.getTimezoneOffset(), -480);
assert_true(d.toDateString().indexOf("2021") >= 0);
assert_true(typeof d.toTimeString() === "string");

let t0 = Date.now();
assert_true(typeof t0 === "number");
assert_true(t0 > 0);
assert_true(new Date().getTime() >= t0);

let ds = new Date(Date.UTC(2000, 0, 1));
assert_equal(ds.setTime(0), 0);
assert_equal(ds.getTime(), 0);
assert_equal(ds.toISOString(), "1970-01-01T00:00:00.000Z");
ds.setFullYear(2030);
assert_equal(ds.getFullYear(), 2030);
ds.setMonth(11);
assert_equal(ds.getMonth(), 11);
ds.setDate(25);
assert_equal(ds.getDate(), 25);

let re = new RegExp("ab", "g");
assert_equal(re.toString(), "/ab/g");
assert_equal(re[Symbol.match]("ababab").length, 3);
assert_equal(re[Symbol.search]("xab"), 1);

[Error, TypeError, RangeError, ReferenceError, SyntaxError, EvalError, URIError].forEach(function (ctor) {
    let e = new ctor("boom");
    assert_equal(e.name, ctor.name);
    assert_equal(e.message, "boom");
    assert_equal(e.toString(), ctor.name + ": boom");
    assert_true(typeof e.stack === "string" || typeof e.stack === "undefined");
    assert_true(e instanceof ctor);
    assert_true(e instanceof Error);
});

let ab = new ArrayBuffer(8);
assert_equal(ab.byteLength, 8);
assert_true(!ArrayBuffer.isView(ab));
assert_true(ArrayBuffer.isView(new Uint8Array(ab)));
assert_true(!ArrayBuffer.isView([1, 2, 3]));
let ab2 = ab.slice(0, 4);
assert_equal(ab2.byteLength, 4);
assert_equal(ab.byteLength, 8);
assert_true(ab2 !== ab);

let sab = new SharedArrayBuffer(16);
assert_equal(sab.byteLength, 16);
let sab2 = sab.slice(0, 4);
assert_equal(sab2.byteLength, 4);
assert_true(sab2 instanceof SharedArrayBuffer);

let dv = new DataView(new ArrayBuffer(16));
dv.setBigInt64(0, 123456789n, true);
assert_equal(dv.getBigInt64(0, true), 123456789n);
dv.setBigInt64(0, -42n, true);
assert_equal(dv.getBigInt64(0, true), -42n);
dv.setBigUint64(0, 18446744073709551615n, true);
assert_equal(dv.getBigUint64(0, true), 18446744073709551615n);
assert_equal(dv.getBigInt64(0, true), -1n);

let i32 = new Int32Array(new SharedArrayBuffer(32));
Atomics.store(i32, 0, 5);
assert_equal(Atomics.add(i32, 0, 3), 5);
assert_equal(Atomics.load(i32, 0), 8);
Atomics.store(i32, 1, 0b1111);
assert_equal(Atomics.and(i32, 1, 0b1100), 0b1111);
assert_equal(Atomics.load(i32, 1), 0b1100);
Atomics.store(i32, 2, 0b1100);
assert_equal(Atomics.or(i32, 2, 0b0011), 0b1100);
assert_equal(Atomics.load(i32, 2), 0b1111);
Atomics.store(i32, 3, 8);
assert_equal(Atomics.compareExchange(i32, 3, 8, 100), 8);
assert_equal(Atomics.load(i32, 3), 100);
assert_equal(Atomics.compareExchange(i32, 3, 8, 200), 100);
assert_equal(Atomics.load(i32, 3), 100);
assert_equal(Atomics.notify(i32, 0, 1), 0);
test_end();
