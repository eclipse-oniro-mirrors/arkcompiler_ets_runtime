/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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
 * @tc.name:promise
 * @tc.desc:test Promise
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
var p = new Promise((resolve, reject) => {
    resolve(1479);
})
var p1 = Promise.reject(1357);
var p2 = Promise.resolve(2468);
var p3 = Promise.race([p1, p2]);
p3.then(
    () => {
        assert_unreachable();
    },
    (value) => {
        assert_equal(value, 1357);
    }
)

p3.catch((value) => {
    assert_equal(value, 1357);
})

var p4 = Promise.all([p, p2]);
p4.then((value) => {
    assert_equal(value.join(","), "1479,2468");
})

const original = Promise.resolve(33);
const cast = Promise.resolve(original);
cast.then((value) => {
    assert_equal(value, 33);
});
assert_true(original === cast);

async function checkResolved(promise, expected) {
    const result = await promise;
    assert_equal(result, expected);
}

async function checkRejected(promise, expectedError) {
    try {
        await promise;
        assert_unreachable();
    } catch (error) {
        assert_equal(error, expectedError);
    }
}

async function runTests() {
    const original = Promise.resolve("original");
    await checkResolved(Promise.resolve(original), "original");

    const rejected = Promise.reject("error");
    await checkRejected(Promise.resolve(rejected), "error");

    const thenable = {
        then: function(resolve) {
            resolve("thenable");
        }
    };
    await checkResolved(Promise.resolve(thenable), "thenable");

    const result = Promise.resolve(10)
        .then(x => x * 2)
        .then(x => x + 5);
    await checkResolved(result, 25);
}
runTests();

const asyncAdd = (a, b) =>
    new Promise(resolve => setTimeout(() => resolve(a + b), 10));
Promise.resolve(10)
    .then(x => asyncAdd(x, 5))
    .then(x => asyncAdd(x, 3))
    .then(r5 => assert_equal(r5, 18));

test_end();
