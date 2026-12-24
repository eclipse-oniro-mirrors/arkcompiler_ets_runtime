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
 * @tc.name: regexpcacheondemand
 * @tc.desc: the regexp result cache stores only the captures of its own match. Verify the cached
 *           result stays complete after the global result table has been grown by a regexp with
 *           many captures, across cache hits, GC eviction and re-caching.
 * @tc.type: FUNC
 */

// 1. A failed first match caches a table holding no capture. Capture 0's pair must still be kept:
//    the RegExpMatch fast path reads GetEndOfCaptureIndex(0) before checking for a null result.
//    GC installs that cached table as the global result, so the next match reads capture 0 from it.
const missRegexp = /(zz)(yy)/;
assert_equal(missRegexp.exec("ab"), null);
assert_equal(missRegexp.exec("ab"), null);
ArkTools.forceFullGC();
ArkTools.forceFullGC();
ArkTools.forceFullGC();
assert_equal("ab".match(/(a)(b)/)[1], "a");
assert_equal("ab".search(/(a)(b)/), 0);
ArkTools.forceFullGC();

// 2. A regexp with many captures grows the global result table, which is never shrunk afterwards.
const GROUPS = 100;
let bigPattern = "";
let bigInput = "";
for (let i = 0; i < GROUPS; i++) {
    bigPattern += "(a)";
    bigInput += "a";
}
const bigRegexp = new RegExp(bigPattern);

function checkBig() {
    const m = bigRegexp.exec(bigInput);
    assert_equal(m.length, GROUPS + 1); // 1 : the whole match
    assert_equal(m[0], bigInput);
    assert_equal(m[1], "a");
    assert_equal(m[GROUPS], "a");
    assert_equal(m.index, 0);
    assert_equal(bigInput.replace(bigRegexp, "x"), "x");
}
checkBig();

// 3. A later regexp with two captures caches only its own three captures. Every consumer of the
//    cached table must still see a complete result.
const smallRegexp = /(a)(b)/;

function checkSmall() {
    const m = smallRegexp.exec("ab");
    assert_equal(m.length, 3); // 3 : the whole match plus two groups
    assert_equal(m[0], "ab");
    assert_equal(m[1], "a");
    assert_equal(m[2], "b");
    assert_equal(m.index, 0);
    assert_equal("ab".replace(smallRegexp, "[$1|$2]"), "[a|b]");
    assert_equal(JSON.stringify("ab".split(smallRegexp)), JSON.stringify(["", "a", "b", ""]));
    assert_equal(smallRegexp.test("ab"), true);
    assert_equal("ab".search(smallRegexp), 0);
    assert_equal(JSON.stringify([...("ab".matchAll(/(a)(b)/g))].map(x => x[0])), JSON.stringify(["ab"]));
}
checkSmall();
checkSmall(); // cache hit
ArkTools.forceFullGC();
ArkTools.forceFullGC();
checkSmall(); // re-cached after GC eviction
checkBig();

// 4. Named groups, global and sticky flags still work once the table has been grown.
const namedRegexp = /(?<first>\w+)-(?<last>\w+)/;
function checkNamed() {
    const m = namedRegexp.exec("ada-lovelace");
    assert_equal(m.groups.first, "ada");
    assert_equal(m.groups.last, "lovelace");
    assert_equal("ada-lovelace".replace(namedRegexp, "$<last>/$<first>"), "lovelace/ada");
}
checkNamed();
checkNamed();

function checkFlags() {
    const globalRegexp = /(\d)(\d)/g;
    const text = "12 34 56";
    let count = 0;
    let m;
    while ((m = globalRegexp.exec(text)) !== null) {
        assert_equal(m[1] + m[2], text.substr(m.index, 2));
        count++;
    }
    assert_equal(count, 3); // 3 : three matches
    assert_equal(globalRegexp.lastIndex, 0);

    const stickyRegexp = /(\d)/y;
    stickyRegexp.lastIndex = 1;
    assert_equal(stickyRegexp.exec(text)[1], "2");
    assert_equal(stickyRegexp.lastIndex, 2); // 2 : advanced by one
    assert_equal(stickyRegexp.exec(text), null);
}
checkFlags();
checkFlags();

// 5. Many distinct small regexps cached after the growth, each must return its own captures.
function checkMany() {
    for (let i = 0; i < 50; i++) {
        const text = "x" + i + "y";
        const regexp = new RegExp("(x" + i + ")(y)");
        const m = regexp.exec(text);
        assert_equal(m.length, 3);
        assert_equal(m[0], text);
        assert_equal(m[1], "x" + i);
        assert_equal(m[2], "y");
        assert_equal(m.index, 0);
        assert_equal(text.replace(regexp, "[$1|$2]"), "[x" + i + "|y]");
        assert_equal(JSON.stringify(text.split(regexp)), JSON.stringify(["", "x" + i, "y", ""]));
    }
}
checkMany();
ArkTools.forceFullGC();
ArkTools.forceFullGC();
checkMany();

// 6. The grown regexp still works after all of the above, and so do the small ones.
checkBig();
checkSmall();
checkNamed();
checkFlags();
ArkTools.forceFullGC();
checkBig();
checkSmall();

print("regexp cache on demand OK");

test_end();
