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
 * @tc.name:throwerror
 * @tc.desc:test throwerror
 * @tc.type: FUNC
 */
function f1(a2, a3) {
    g = 256;
}
try {
    ([1,2]).filter(f1);

    assert_unreachable();
} catch (error) {
    assert_true(error instanceof ReferenceError);
}

function f0(a1) {
    return a1 in "valueOf";
}
const v4 = [4294967297];
try {
    ([1,2]).reduce(f0, v4);

    assert_unreachable();
} catch (error) {
    assert_true(error instanceof TypeError);
}

function f2(a1) {
    return f2;
}
class C2 extends f2 {
}
C2.__proto__ = [8069];
try {
    new C2();

    assert_unreachable();
} catch (error) {
    assert_true(error instanceof TypeError);
}

class C3 {
    #a = "2F";
}
try {
    C3(..."g2");

    assert_unreachable();
} catch (error) {
    assert_true(error instanceof TypeError);
}

try {
    const v40 = [1, -3.0];
    v40[1] = v40;
    v40.flat(536870887);

    assert_unreachable();
} catch (e) {
    assert_true(e instanceof RangeError);
}

function checkError(action, type, message) {
    try {
        action();
    } catch (error) {
        assert_true(error instanceof type);
        assert_equal(error.message, message);
        return;
    }
    assert_unreachable();
}

for (const Type of [BigInt64Array, BigUint64Array]) {
    checkError(() => new Type(new ArrayBuffer(7)), RangeError,
        `The byte length of ${Type.name} should be a multiple of 8`);
}

function duplicateExecutor(resolve) {
    function CustomPromise(executor) {
        const noop = () => {};
        executor(resolve, noop);
        executor(noop, noop);
    }
    Promise.resolve.call(CustomPromise, 1);
}
checkError(() => duplicateExecutor(() => {}), TypeError, "Executor: resolve should be undefined!");
checkError(() => duplicateExecutor(undefined), TypeError, "Executor: reject should be undefined!");

for (const Type of [Uint8Array, SendableUint8Array]) {
    const target = new Type(1);
    checkError(() => target.set([1], Infinity), RangeError,
        "The targetOffset is infinity, which is greater than targetLength.");
}

test_end();