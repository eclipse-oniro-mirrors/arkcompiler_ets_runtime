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
 * @tc.name:builtins_string_assert
 * @tc.desc:test ECMAScript String builtins assert coverage
 * @tc.type: FUNC
 */

assert_equal(String.raw`a\nb`, "a\\nb");
assert_equal(String.fromCodePoint(65, 66), "AB");
assert_equal(String.fromCodePoint(0x1F600).length, 2);
assert_equal("abc".at(0), "a");
assert_equal("abc".at(-1), "c");
assert_equal("abc".at(5), undefined);
assert_equal("abc".at(-4), undefined);
assert_equal("abc".charCodeAt(0), 97);
assert_true(Number.isNaN("abc".charCodeAt(5)));
assert_true("abc".includes("b"));
assert_true(!"abc".includes("z"));
assert_true(!"abc".includes("a", 1));
assert_equal("ababa".indexOf("a"), 0);
assert_equal("ababa".indexOf("a", 1), 2);
assert_equal("ababa".indexOf("z"), -1);
assert_equal("ababa".indexOf("a", -1), 0);
assert_equal("ababa".lastIndexOf("a"), 4);
assert_equal("ababa".lastIndexOf("a", 2), 2);
assert_equal("ababa".lastIndexOf("a", -1), 0);
assert_true("abc".endsWith("c"));
assert_true(!"abc".endsWith("b"));
assert_true("abc".endsWith("bc", 3));
assert_true("abc".startsWith("a"));
assert_true(!"abc".startsWith("b"));
assert_true("abc".startsWith("b", 1));
assert_true("abc".isWellFormed());
assert_true(!"a\uD800".isWellFormed());
assert_equal("abc".toWellFormed(), "abc");
assert_equal("a\uD800".toWellFormed(), "a\uFFFD");
assert_equal("abc".padStart(5), "  abc");
assert_equal("abc".padStart(5, "0"), "00abc");
assert_equal("abc".padStart(7, "xy"), "xyxyabc");
assert_equal("abc".padStart(2), "abc");
assert_equal("abc".padEnd(5), "abc  ");
assert_equal("abc".padEnd(5, "0"), "abc00");
assert_equal("abc".padEnd(7, "xy"), "abcxyxy");
assert_equal("  hi  ".trim(), "hi");
assert_equal("  hi  ".trimStart(), "hi  ");
assert_equal("  hi  ".trimEnd(), "  hi");
assert_equal("  hi  ".trimLeft(), "hi  ");
assert_equal("  hi  ".trimRight(), "  hi");
assert_equal("abc".toUpperCase(), "ABC");
assert_equal("aBc".toUpperCase(), "ABC");
assert_equal("abc".toLocaleUpperCase(), "ABC");
assert_equal("ab".repeat(2), "abab");
assert_equal("ab".repeat(0), "");
let repeatThrew = false;
try { "ab".repeat(-1); } catch (e) { repeatThrew = true; }
assert_true(repeatThrew);
assert_equal("abc".search("b"), 1);
assert_equal("abc".search("z"), -1);
assert_equal("a1b2".search(/\d/), 1);
assert_equal("a1b2".match(/\d/)[0], "1");
assert_equal("a1b2".match(/\d/g).length, 2);
assert_true("abc".match(/\d/g) === null);
assert_equal("abcdef".substring(1, 4), "bcd");
assert_equal("abcdef".substring(3), "def");
assert_equal("abcdef".substring(4, 1), "bcd");
assert_equal("abc".toString(), "abc");
assert_true("abc".valueOf() === "abc");
let it = "ab"[Symbol.iterator]();
assert_equal(it.next().value, "a");
assert_equal(it.next().value, "b");
assert_true(it.next().done);
test_end();
