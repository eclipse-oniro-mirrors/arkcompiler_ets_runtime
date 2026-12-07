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
 * @tc.name:asyncgenerator
 * @tc.desc:test asyncgenerator function
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
async function* asyncGen() {}
const asyncIt = asyncGen();
function trigger(cb) {
  function recursion() {
    try {
      return recursion();
    
      assert_unreachable();
    } catch (err) {
      assert_true(err instanceof RangeError);
      return cb();
    }
  }
  return recursion();
}

trigger(() => asyncIt.return(1));
test_end();
