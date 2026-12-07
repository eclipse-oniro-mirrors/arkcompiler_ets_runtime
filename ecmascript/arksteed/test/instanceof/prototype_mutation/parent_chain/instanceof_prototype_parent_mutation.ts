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

//! METHOD      check_parent_mutation
//! HAS         LoadFunctionPrototype
//! HAS         HasInPrototypeChain
//! HAS         CallCommonStub InstanceofJit

function ParentMutationTarget(this: any) {}

function check_parent_mutation(o: Object): number {
    return o instanceof ParentMutationTarget ? 1 : 0;
}

const oldInstance = new ParentMutationTarget();
for (let i = 0; i < 50; i++) {
    check_parent_mutation(oldInstance);
}
ArkTools.arkSteedCompileSync(check_parent_mutation);
print("initial=" + check_parent_mutation(oldInstance));

ParentMutationTarget.prototype.__proto__ = { a: 2 };
print("after=" + check_parent_mutation(oldInstance));

ParentMutationTarget.prototype.__proto__.a = 3;
print("afterParentProperty=" + check_parent_mutation(oldInstance));

ArkTools.arkSteedCompileSync(check_parent_mutation);
print("afterCompile=" + check_parent_mutation(oldInstance));
