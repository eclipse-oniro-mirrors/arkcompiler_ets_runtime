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
//! COMPILE_COUNT *outerSteed* 3
//! COMPILE_COUNT *compiledCalleeCatches 1

// An exception that is caught below a compiled caller must not deopt that caller.
//
// `outerSteedThrow` and `outerSteedCall` are compiled while their `catch` blocks have
// never run, so the call inside each `try` is an exception-lazy-deopt site: if an
// exception ever propagates out of that call, the compiled frame has to be deoptimized
// for the interpreter to run the handler.
//
// Here the exception never leaves the callee: the callee handles it and returns
// normally. The compiled caller then continues on its normal return path and must
// keep running its compiled code. Three shapes are covered:
//   * `throw` inside the interpreted callee itself;
//   * a `throw` one level deeper that returns to the interpreted callee as a pending exception;
//   * a compiled callee whose catch block already ran before compilation, so it owns
//     a compiled catch and handles the exception without any deopt of its own caller.

function thrower() {
    throw new Error("handled internally");
}

function calleeCatchesOwnThrow(flag) {
    if (flag) {
        try {
            throw new Error("handled internally");
        } catch (e) {
            return 42;
        }
    }
    return 1;
}

function calleeCatchesCalleeThrow(flag) {
    if (flag) {
        try {
            thrower();
        } catch (e) {
            return 42;
        }
    }
    return 1;
}

function compiledCalleeCatches() {
    try {
        thrower();
    } catch (e) {
        return 42;
    }
}

function outerSteedThrow(flag) {
    try {
        return calleeCatchesOwnThrow(flag) + 100;
    } catch (e) {
        return -1;
    }
}

function outerSteedCall(flag) {
    try {
        return calleeCatchesCalleeThrow(flag) + 100;
    } catch (e) {
        return -1;
    }
}

function outerSteedCompiledCallee() {
    try {
        return compiledCalleeCatches() + 100;
    } catch (e) {
        return -1;
    }
}

// Warm up: the two interpreted callees take their non-throwing path, and the compiled
// callee runs its catch block so that it is compiled into the code of the callee.
for (let i = 0; i < 60; i++) {
    outerSteedThrow(false);
    outerSteedCall(false);
    outerSteedCompiledCallee();
}
ArkTools.arkSteedCompileSync(outerSteedThrow);
ArkTools.arkSteedCompileSync(outerSteedCall);
ArkTools.arkSteedCompileSync(compiledCalleeCatches);
ArkTools.arkSteedCompileSync(outerSteedCompiledCallee);

print("throw: compiled before = " + ArkTools.arkSteedIsCompiled(outerSteedThrow));
print("call: compiled before = " + ArkTools.arkSteedIsCompiled(outerSteedCall));
print("compiled callee: compiled before = " + ArkTools.arkSteedIsCompiled(compiledCalleeCatches) + ", " +
      ArkTools.arkSteedIsCompiled(outerSteedCompiledCallee));

const resultThrow = outerSteedThrow(true);
print("throw: result = " + resultThrow + ", compiled after = " + ArkTools.arkSteedIsCompiled(outerSteedThrow));

const resultCall = outerSteedCall(true);
print("call: result = " + resultCall + ", compiled after = " + ArkTools.arkSteedIsCompiled(outerSteedCall));

const resultCompiledCallee = outerSteedCompiledCallee();
print("compiled callee: result = " + resultCompiledCallee + ", compiled after = " +
      ArkTools.arkSteedIsCompiled(compiledCalleeCatches) + ", " +
      ArkTools.arkSteedIsCompiled(outerSteedCompiledCallee));

if (resultThrow !== 142 || resultCall !== 142 || resultCompiledCallee !== 142) {
    throw new Error("wrong result: " + resultThrow + ", " + resultCall + ", " + resultCompiledCallee);
}
