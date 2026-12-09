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
 * @tc.name:Symbol
 * @tc.desc:test Symbol
 * @tc.type: FUNC
 * @tc.require: issueI7EPY3
 */

const p = Symbol.prototype;
try {
    p.toString();

    assert_unreachable();
} catch (e) {
    assert_equal("test Symbol.prototype.toString successful !!!", "test Symbol.prototype.toString successful !!!");
}

try {
    p.valueOf();

    assert_unreachable();
} catch (e) {
    assert_equal("test Symbol.prototype.valueOf successful !!!", "test Symbol.prototype.valueOf successful !!!");
}
assert_equal(JSON.stringify(Array.prototype[Symbol.unscopables]), "{\"at\":true,\"copyWithin\":true,\"entries\":true,\"fill\":true,\"find\":true,\"findIndex\":true,\"findLast\":true,\"findLastIndex\":true,\"flat\":true,\"flatMap\":true,\"includes\":true,\"keys\":true,\"values\":true,\"toReversed\":true,\"toSorted\":true,\"toSpliced\":true}");

assert_equal(Symbol('foo').toString(), "Symbol(foo)");

assert_equal(Symbol.for("foo").toString(), "Symbol(foo)");

{
    let syArr = [];
    for (let i = 0; i < 100; i++) {
        syArr.push(Symbol());
    }
    let hashSet = new Set();
    for (let i = 0; i < 100; i++) {
        hashSet.add(ArkTools.hashCode(syArr[i]));
    }
    assert_equal(hashSet.size, 100)
}

{
    try {
        (0)[Symbol.replace] = 1;
    
        assert_unreachable();
    } catch (e) {
        assert_equal(e.name, "TypeError");
        assert_equal(e.message, "Receiver is not a JSObject");
    }
}
test_end();
