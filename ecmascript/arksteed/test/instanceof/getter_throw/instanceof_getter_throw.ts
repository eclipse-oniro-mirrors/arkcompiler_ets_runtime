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
//! COMPILE_MODE script

// A getter exception must be propagated unchanged through both initial IC
// population and later generic execution, not replaced by a TypeError.
//! METHOD      check
//! HAS         CallCommonStub InstanceofJit
//! EXEC_COUNT_GE *check 1

class GetterError extends Error {}

var target = {};
Object.defineProperty(target, Symbol.hasInstance, {
    get: function (): never {
        throw new GetterError();
    }
});

function check(): string {
    try {
        0 instanceof target;
        return "no-throw";
    } catch (e) {
        return e instanceof GetterError ? "ok" : "type=" + e.name;
    }
}

function checkDirect(): string {
    try {
        target[Symbol.hasInstance];
        return "no-throw";
    } catch (e) {
        return e instanceof GetterError ? "ok" : "type=" + e.name;
    }
}

print("direct=" + checkDirect());
print("first=" + check());
for (let i = 0; i < 50; i++) {
    check();
}
ArkTools.arkSteedCompileSync(check);
print("compiled=" + check());
