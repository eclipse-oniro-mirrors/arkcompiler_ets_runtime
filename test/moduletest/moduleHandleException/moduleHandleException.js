/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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
 * @tc.name:moduleHandleException
 * @tc.desc:moduleHandleException
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */

import('./B.js').then((m) => {
    m.b;
}).catch((e) => {
    assert_equal("first, " + e.toString(), "first, ReferenceError: b is not initialized");
})

// test same file
import('./B.js').then((m) => {
    m.b;
}).catch((e) => {
    assert_equal("same file, " + e.toString(), "same file, ReferenceError: b is not initialized");
})

// test child file
import('./A.js').then((m) => {
    m.a;
}).catch((e) => {
    assert_equal("child file, " + e.toString(), "child file, ReferenceError: b is not initialized");
})

// test parent file
import('./C.js').then((m) => {
    m.a;
}).catch((e) => {
    assert_equal("parent file, " + e.toString(), "parent file, ReferenceError: b is not initialized");
})

// test other file
import('./E.js').then((m) => {
    m.d;
}).catch((e) => {
    assert_equal("other file, " + e.toString(), "other file, ReferenceError: b is not initialized");
})

// shared module first
import('./importShared1.js').then((m) => {
    m.importShared1;
}).catch((e) => {
})

// shared module get stored error
import('./importShared2.js').then((m) => {
    m.fooA();
}).catch((e) => {
    print("shared module, " + e.toString());
})

// shared module get child error
import('./importSharedChild.js').then((m) => {
    m.fooA();
}).catch((e) => {
    print("shared module child, " + e.toString());
})

// multi level
import('./multiLevel1.js').then((m) => {
    m.mulA();
}).catch((e) => {
    assert_equal("multi level, " + e.toString(), "multi level, ReferenceError: b is not initialized");
})
test_end();