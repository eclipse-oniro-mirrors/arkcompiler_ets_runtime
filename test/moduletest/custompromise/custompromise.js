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
 * See the License for the specific language governing permissions.
 * limitations under the License.
 */

/*
 * @tc.name:custompromise
 * @tc.desc:test custompromise
 * @tc.type: FUNC
 * @tc.require: issue11740
 */
var thenOverrideCalled = false;
var catchOverrideCalled = false;
var finallyOverrideCalled = false;

class MyPromise extends Promise {
  constructor(executor) {
    super(executor);
  }
  then(onfulfilled, onRejected) {
    thenOverrideCalled = true;
    return super.then(onfulfilled, onRejected);
  }
  catch(onRejected) {
    catchOverrideCalled = true;
    return super.catch(onRejected);
  }
  finally(onFinally) {
    finallyOverrideCalled = true;
    return super.finally(onFinally);
  }
}

new MyPromise((resolve) => {
  resolve();
}).then(() => {
  assert_true(thenOverrideCalled);
  assert_true(true);
});


new MyPromise((resolve, reject) => {
  reject();
}).then(() => {}, () => {
  assert_true(true);
  throw new Error("then throw");
}).catch((e) => {
  assert_true(catchOverrideCalled);
  assert_true(e instanceof Error);
  assert_equal(e.message, "then throw");
}).finally(() => {
  assert_true(finallyOverrideCalled);
  assert_true(true);
})

test_end();
