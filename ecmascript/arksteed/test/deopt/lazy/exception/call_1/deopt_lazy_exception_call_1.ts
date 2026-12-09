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

//! PARAMS --compiler-jit-hotness-threshold=60000 --compiler-enable-jit-lazy-deopt=true --compiler-arksteed-enable-inline=false
//! DEOPT_COUNT Deoptimize*caller* 1
//! DEOPT_COUNT Eager deopt disables* 0
//! METHOD callee
//! CODEGEN_COUNT *RTStub_ThrowWithoutLazyDeopt* 1

declare function print(value: number): void;

declare class ArkTools {
  static arkSteedCompileSync<T extends Function>(func: T): T;
}

function callee(shouldThrow: boolean): number {
  if (shouldThrow) {
    throw new Error("first compiled exception");
  }
  return 41;
}

function caller(shouldThrow: boolean): number {
  try {
    return callee(shouldThrow) + 1;
  } catch (e) {
    return (e as Error).message === "first compiled exception" ? 99 : -1;
  }
}

const REP = 60000;
for (let i = 0; i < REP; i++) {
  caller(false);  // Keep caller's catch cold.
}

try {
  callee(true);  // Profile callee's throw path without executing caller's catch.
} catch (e) {}

print(caller(false));

ArkTools.arkSteedCompileSync(callee);
ArkTools.arkSteedCompileSync(caller);

print(caller(true));
