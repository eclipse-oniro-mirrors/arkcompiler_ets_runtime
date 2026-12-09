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
var clampedArray = new Uint8ClampedArray(10);

function test() {
  clampedArray[0] = 0.499;
  assert_true(0 == clampedArray[0]);
  clampedArray[0] = 0.5;
  assert_true(0 == clampedArray[0]);
  clampedArray[0] = 0.501;
  assert_true(1 == clampedArray[0]);
  clampedArray[0] = 1.499;
  assert_true(1 == clampedArray[0]);
  clampedArray[0] = 1.5;
  assert_true(2 == clampedArray[0]);
  clampedArray[0] = 1.501;
  assert_true(2 == clampedArray[0]);
  clampedArray[0] = 2.5;
  assert_true(2 == clampedArray[0]);
  clampedArray[0] = 3.5;
  assert_true(4 == clampedArray[0]);
  clampedArray[0] = 252.5;
  assert_true(252 == clampedArray[0]);
  clampedArray[0] = 253.5;
  assert_true(254 == clampedArray[0]);
  clampedArray[0] = 254.5;
  assert_true(254 == clampedArray[0]);
  clampedArray[0] = 256.5;
  assert_true(255 == clampedArray[0]);
  clampedArray[0] = -0.5;
  assert_true(0 == clampedArray[0]);
  clampedArray[0] = -1.5;
  assert_true(0 == clampedArray[0]);
  clampedArray[0] = 1000000000000;
  assert_true(255 == clampedArray[0]);
  clampedArray[0] = -1000000000000;
  assert_true(0 == clampedArray[0]);
};
ArkTools.prepareFunctionForOptimization(test);
test();
test();
ArkTools.optimizeFunctionOnNextCall(test);
test();
test_end();
