/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

//! PARAMS --compiler-jit-hotness-threshold=60000

//! METHOD      check_rebind_mutation
//! HAS         LoadFunctionPrototype
//! HAS         HasInPrototypeChain
//! HAS         CallCommonStub InstanceofJit

function RebindMutationTarget(this: any) {}

function check_rebind_mutation(o: Object): number {
    return o instanceof RebindMutationTarget ? 1 : 0;
}

const oldInstance = new RebindMutationTarget();
for (let i = 0; i < 50; i++) {
    check_rebind_mutation(oldInstance);
}
ArkTools.arkSteedCompileSync(check_rebind_mutation);
print("initial=" + check_rebind_mutation(oldInstance));

RebindMutationTarget.prototype = {};
print("oldAfterReplace=" + check_rebind_mutation(oldInstance));

ArkTools.arkSteedCompileSync(check_rebind_mutation);
print("oldAfterCompile=" + check_rebind_mutation(oldInstance));
print("newAfterCompile=" + check_rebind_mutation(new RebindMutationTarget()));
