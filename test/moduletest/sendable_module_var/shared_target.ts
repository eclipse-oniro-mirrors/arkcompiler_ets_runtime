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
 * Shared target module ("use shared" -> SHARED_MODULE, single process-wide
 * instance in the shared heap).
 *
 * Export binding shapes covered (each maps to a distinct separate NameDictionary slot):
 *   - const number slot (S_CONST) / const string slot (S_STR) / let number slot (S_LET)
 *   - sendable function slot (sFn)
 *   - sendable class slot (SBox, static property + instance method)
 *
 * Runtime path (the P0 optimization target): after the first evaluation the
 * module is removed from this VM's resolvedModules_ by
 * TransferFromLocalToSharedModuleMapAndGetInsertedSModule -> RemoveModuleNameFromList;
 * before the optimization every module-var access cost
 * SharedModuleManager::mutex_ x4 + stateVisit.mutex + a NewJSPromise allocation;
 * after P0 the per-VM evaluatedSharedModules_ lock-free cache reads the
 * export slot directly.
 *
 * Note: a "use shared" module may only export sendable/shared values
 * (runtime check "Export non-shared object from shared-module").
 */
 
"use shared"
 
export const S_CONST: number = 4242;
export const S_STR: string = "shared_target_module";
export let S_LET: number = 77;
 
export function sFn(a: number): number {
    "use sendable"
    return a * 2 + S_CONST;
}
 
// legal sendable closure form: nested sendable function reading module vars (no lexical capture of params).
export function makeHotTarget(): (x: number) => number {
    "use sendable"
    function inner(x: number): number {
        "use sendable"
        return x + S_CONST;
    }
    return inner;
}
 
export class SBox {
    static BASE: number = 100;
    value: number;
    constructor(v: number) {
        "use sendable"
        this.value = v;
    }
    get(): number {
        "use sendable"
        return this.value + SBox.BASE;
    }
}