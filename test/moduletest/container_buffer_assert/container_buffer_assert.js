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
 * @tc.name:container_buffer_assert
 * @tc.desc:test ArkPrivate Buffer (FastBuffer) API coverage
 * @tc.type: FUNC
 */

const FastBuffer = ArkPrivate.Load(ArkPrivate.FastBuffer);

let buf = new FastBuffer(5);
assert_equal(buf.length, 5);
buf[0] = 0x41;
buf[1] = 0x42;
assert_equal(buf[0], 0x41);
assert_equal(buf[1], 0x42);

let f1 = new FastBuffer(5);
f1.fill("A");
assert_equal(f1.toString(), "AAAAA");
f1.fill("B", 1, 3);
assert_equal(f1.toString(), "ABBAA");
let f2 = new FastBuffer(5);
f2.fill(123);
assert_equal(f2.readInt8(0), 123);

let c1 = new FastBuffer("12345");
let c2 = new FastBuffer("ABCDE");
c1.copy(c2, 1, 1, 3);
assert_equal(c2.toString(), "A23DE");

let b1 = new FastBuffer("ABC");
let b2 = new FastBuffer("ABD");
assert_equal(b1.compare(b2), -1);
assert_equal(b1.compare(b1), 0);
assert_equal(b2.compare(b1), 1);
assert_true(new FastBuffer("ABC").equals(new FastBuffer("ABC")));
assert_true(!new FastBuffer("ABC").equals(new FastBuffer("ABD")));

let inc = new FastBuffer("Hello World");
assert_equal(inc.indexOf("World"), 6);
assert_equal(new FastBuffer("Hello World, World").lastIndexOf("World"), 13);
assert_true(inc.includes("ell"));
assert_true(!inc.includes("zzz"));

let h = new FastBuffer([0x48, 0x65, 0x6c, 0x6c, 0x6f]);
assert_equal(h.toString(), "Hello");
assert_equal(new FastBuffer("A").toString('base64'), "QQ==");
assert_equal(new FastBuffer("A").toString('hex'), "41");

let w = new FastBuffer(12);
w.write("hello world!");
assert_equal(w.toString(), "hello world!");

let arr = [1, 2, 3, 4, 5];
let fa = new FastBuffer(arr);
let ok = true;
for (let i = 0; i < arr.length; i++) {
    if (fa[i] !== arr[i]) {
        ok = false;
    }
}
assert_true(ok);

let u8 = new Uint8Array([1, 2, 3, 4, 5]);
let fu = new FastBuffer(u8);
ok = true;
for (let i = 0; i < u8.length; i++) {
    if (fu[i] !== u8[i]) {
        ok = false;
    }
}
assert_true(ok);

let k = new FastBuffer("AB");
assert_equal(Array.from(k.keys()).join(','), "0,1");
assert_equal(Array.from(k.values()).join(','), "65,66");

let u = new FastBuffer(1);
u.writeUInt8(0xAB, 0);
assert_equal(u.toString('hex'), "ab");
assert_equal(u.readUInt8(0), 0xAB);

let u16 = new FastBuffer(2);
u16.writeUInt16BE(0xABCD, 0);
assert_equal(u16.toString('hex'), "abcd");
assert_equal(u16.readUInt16BE(0), 0xABCD);

let i32 = new FastBuffer(4);
i32.writeInt32BE(0x7FFFFFFF, 0);
assert_equal(i32.readInt32BE(0), 2147483647);

let fl = new FastBuffer(4);
fl.writeFloatBE(123.456, 0);
assert_equal(fl.toString('hex'), "42f6e979");
assert_true(Math.abs(fl.readFloatBE(0) - 123.456) < 1e-3);

let db = new FastBuffer(8);
db.writeDoubleBE(123.456, 0);
assert_equal(db.toString('hex'), "405edd2f1a9fbe77");
assert_true(Math.abs(db.readDoubleBE(0) - 123.456) < 1e-6);

assert_equal(JSON.stringify(new FastBuffer("abcd")), '{"0":97,"1":98,"2":99,"3":100}');
test_end();
