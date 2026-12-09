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
 * @tc.name:container_bitvector_assert
 * @tc.desc:test ArkPrivate BitVector API coverage
 * @tc.type: FUNC
 */

const BitVector = ArkPrivate.Load(ArkPrivate.BitVector);

let bv = new BitVector(10);
assert_equal(bv.length, 10);
assert_equal(bv.size, 10);
assert_equal(bv[0], 0);
assert_equal(bv[9], 0);

bv[0] = 1;
bv[3] = 1;
assert_equal(bv[0], 1);
assert_equal(bv[1], 0);
assert_equal(bv[3], 1);
assert_equal(bv.getBitCountByRange(1, 0, 10), 2);

let p = new BitVector(0);
assert_equal(p.length, 0);
assert_true(p.push(1));
assert_equal(p.length, 1);
assert_true(p.push(0));
assert_equal(p.length, 2);
assert_equal(p[0], 1);
assert_equal(p[1], 0);
assert_equal(p.pop(), 0);
assert_equal(p.length, 1);
assert_equal(p.pop(), 1);
assert_equal(p.length, 0);

let s = new BitVector(8);
s.setAllBits(1);
assert_equal(s.getBitCountByRange(1, 0, 8), 8);
s.setAllBits(0);
assert_equal(s.getBitCountByRange(0, 0, 8), 8);
assert_equal(s.getBitCountByRange(1, 0, 8), 0);

let v = new BitVector(64);
for (let i = 0; i < 64; i++) {
    v[i] = (i >= 32) ? 1 : 0;
}
assert_equal(v.length, 64);
assert_equal(v.getBitCountByRange(1, 0, 64), 32);
assert_equal(v.getBitCountByRange(0, 0, 64), 32);
assert_equal(v.getIndexOf(1, 0, 64), 32);
assert_equal(v.getIndexOf(0, 0, 64), 0);
assert_equal(v.getLastIndexOf(1, 0, 64), 63);
assert_equal(v.getLastIndexOf(0, 0, 64), 31);
assert_true(v.has(0, 0, 31));
assert_true(!v.has(1, 0, 31));
assert_true(v.has(1, 32, 63));
assert_true(!v.has(0, 32, 63));

v.setBitsByRange(1, 0, 32);
assert_equal(v.getBitCountByRange(1, 0, 64), 64);
v.setBitsByRange(0, 0, 64);
assert_equal(v.getBitCountByRange(0, 0, 64), 64);

let g = new BitVector(64);
for (let i = 0; i < 64; i++) {
    g[i] = (i >= 32) ? 1 : 0;
}
let hi = g.getBitsByRange(32, 64);
assert_equal(hi.length, 32);
assert_equal(hi[0], 1);
assert_equal(hi.getBitCountByRange(1, 0, 32), 32);
let lo = g.getBitsByRange(0, 32);
assert_equal(lo.length, 32);
assert_equal(lo[0], 0);
assert_equal(lo.getBitCountByRange(0, 0, 32), 32);

let f = new BitVector(4);
f.flipBitByIndex(1);
assert_equal(f[1], 1);
f.flipBitByIndex(1);
assert_equal(f[1], 0);
assert_equal(f.getBitCountByRange(1, 0, 4), 0);
f.flipBitsByRange(0, 4);
assert_equal(f.getBitCountByRange(1, 0, 4), 4);
f.flipBitsByRange(0, 2);
assert_equal(f[0], 0);
assert_equal(f[1], 0);
assert_equal(f[2], 1);
assert_equal(f[3], 1);

let r = new BitVector(4);
r.setAllBits(1);
r.resize(2);
assert_equal(r.length, 2);
assert_equal(r.getBitCountByRange(1, 0, 2), 2);
r.resize(6);
assert_equal(r.length, 6);
assert_equal(r[4], 0);
assert_equal(r[5], 0);
assert_equal(r.getBitCountByRange(1, 0, 6), 2);

let it = new BitVector(8);
it.setAllBits(1);
let sum = 0;
let cnt = 0;
for (const b of it) {
    sum += b;
    cnt++;
}
assert_equal(cnt, 8);
assert_equal(sum, 8);
test_end();
