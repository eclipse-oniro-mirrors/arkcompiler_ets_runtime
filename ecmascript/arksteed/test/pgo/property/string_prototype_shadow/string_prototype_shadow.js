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

//! PARAMS --compiler-jit-hotness-threshold=60000
//! METHOD readStale
//! HAS CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readStale* 1
//! METHOD readLive
//! HAS CheckedTaggedString
//! HAS_NOT CallCommonStub GetPropertyByName
//! EXEC_COUNT_GE *readLive* 1
//! DEOPT_COUNT_GE Lazy Deoptimize* 1

function readStale(s) {
    return s.hasOwnProperty;
}

function readLive(s) {
    return s.isPrototypeOf;
}

const proto = String.prototype;
try {
    // Shadow the cached holder before compilation.
    for (let i = 0; i < 100; i++) {
        readStale("warm");
    }
    proto.hasOwnProperty = function shadowBefore() {};
    ArkTools.arkSteedCompileSync(readStale);
    print(readStale("abc") === proto.hasOwnProperty);

    // Shadow a different property after its optimized load has run.
    for (let i = 0; i < 100; i++) {
        readLive("warm");
    }
    ArkTools.arkSteedCompileSync(readLive);
    print(readLive("abc") === Object.prototype.isPrototypeOf);
    proto.isPrototypeOf = function shadowAfter() {};
    print(ArkTools.arkSteedIsCompiled(readStale));
    print(ArkTools.arkSteedIsCompiled(readLive));
    print(readLive("abc") === proto.isPrototypeOf);
} finally {
    delete proto.isPrototypeOf;
    delete proto.hasOwnProperty;
}
