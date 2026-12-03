/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

//! METHOD main
//! HAS CallCommonStub DefineArrowFuncForJit
//! HAS CallCommonStub DefineBaseConstructorForJit
//! HAS CallCommonStub Definefunc
//! EXEC_COUNT_GE *main 1
function main() {
  let g;
  g = function () {
  }
  let captured = 40;
  const arrow = (value: number) => captured + value;
  captured = 41;
  let arrowOk = typeof arrow === "function" && arrow(1) === 42 &&
      arrow.length === 1 && arrow.name === "arrow";
  g = function () {
    "use sendable"
  }
  g = async function () {
  }
  g = function P(value: number) {
    this.var = value;
  }
  let instance = new g(1);
  let constructorOk = instance.var === 1 && g.length === 1 && g.name === "P" &&
      Object.getPrototypeOf(instance) === g.prototype;
  g = function* () {
  }
  return arrowOk && constructorOk;
}

for (let i = 0; i < 20; i++) {
  main();
}
ArkTools.arkSteedCompileSync(main);
print(main());
