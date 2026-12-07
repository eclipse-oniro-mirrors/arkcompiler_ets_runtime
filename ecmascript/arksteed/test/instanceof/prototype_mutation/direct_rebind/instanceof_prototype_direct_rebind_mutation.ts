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

// The direct-prototype plan guards the target identity and the actual prototype
// obtained from the three-state slot.
//! METHOD      check_direct_rebind_mutation
//! HAS         LoadFunctionPrototype
//! HAS         DeoptIfReferenceNotEqual
//! HAS         HasInPrototypeChain
//! HAS         CallCommonStub InstanceofJit

function DirectRebindMutationTarget(this: any) {}

class DirectRebindMutationObject {}

function check_direct_rebind_mutation(o: Object): number {
    return o instanceof DirectRebindMutationTarget ? 1 : 0;
}

const directRebindObject = new DirectRebindMutationObject();
for (let i = 0; i < 50; i++) {
    check_direct_rebind_mutation(directRebindObject);
}
ArkTools.arkSteedCompileSync(check_direct_rebind_mutation);
print("directInitial=" + check_direct_rebind_mutation(directRebindObject));

DirectRebindMutationTarget.prototype = DirectRebindMutationObject.prototype;
print("directAfterReplace=" + check_direct_rebind_mutation(directRebindObject));

ArkTools.arkSteedCompileSync(check_direct_rebind_mutation);
print("directAfterCompile=" + check_direct_rebind_mutation(directRebindObject));
