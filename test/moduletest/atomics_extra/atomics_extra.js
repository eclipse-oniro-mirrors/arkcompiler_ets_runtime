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
 * @tc.name:atomics_extra
 * @tc.desc:fill coverage gap for atomics_extra (assert-style)
 * @tc.type: FUNC
 */
// Coverage gap: Atomics.exchange/isLockFree/load/store/sub/xor.
var buf = new SharedArrayBuffer(32);
var i32 = new Int32Array(buf);
Atomics.store(i32, 0, 5);
assert_equal(Atomics.load(i32, 0), 5);
assert_equal(Atomics.exchange(i32, 0, 99), 5);
assert_equal(Atomics.load(i32, 0), 99);
Atomics.store(i32, 1, 10);
assert_equal(Atomics.sub(i32, 1, 3), 10);
assert_equal(Atomics.load(i32, 1), 7);
Atomics.store(i32, 2, 12);
assert_equal(Atomics.xor(i32, 2, 0xf), 12);
assert_equal(Atomics.load(i32, 2), 3);
assert_equal(Atomics.xor(i32, 2, 0xf), 3);
assert_equal(Atomics.load(i32, 2), 12);
assert_equal(typeof Atomics.isLockFree(1), "boolean");
assert_equal(typeof Atomics.isLockFree(4), "boolean");
assert_equal(typeof Atomics.isLockFree(5), "boolean");
test_end();
