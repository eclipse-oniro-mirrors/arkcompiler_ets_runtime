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
 * Normal target module (per-VM resolvedModules_ fast-table hit, lock-free) --
 * the control group carrier.
 * Export shapes are strictly isomorphic to shared_target.ts so the workloads
 * stay aligned; additionally carries mutable in-module state (bumpCounter)
 * to cover the "exported function + in-module mutable state" shape, and
 * imports the shared module back (covering the ResolveSharedImportedModuleWithMerge
 * cache entry).
 */
 
import { S_CONST } from './shared_target';
 
export const N_CONST: number = 2424;
export const N_STR: string = "normal_target_module";
export let N_LET: number = 44;
 
let innerCounter: number = 0;
 
// Shared-module export read from a normal-module context (cross-record resolution path)
export function crossRead(): number {
    return S_CONST + N_CONST;
}
 
export function nFn(a: number): number {
    return a * 2 + N_CONST;
}
 
export function nSendableFn(a: number): number {
    "use sendable"
    return a * 3 + 1;
}
 
export function readNormalBase(): number {
    return N_CONST;
}
 
export function bumpCounter(): number {
    innerCounter++;
    return innerCounter;
}
 
export class NBox {
    static BASE: number = 200;
}