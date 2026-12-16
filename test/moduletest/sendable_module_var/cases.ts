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
 * Full scenario-function set (shared by the functional entry and the bench
 * entry; no top-level execution in this file).
 *
 * Consolidated from evaluatedshared_lockfree (V1~V5), sendable_module_var_opt
 * (3 scenarios), sendable_module_var_perf (S1~S5), sendable_module_var_hostperf
 * (8 scenarios) and sendable_module_var_demo (12 scenarios); a deduplicated
 * coverage superset.
 *
 * Scenario -> bytecode/path mapping (verified with ark_disasm):
 *   T1~T6  sendable function accessing a SHARED module (const/let/string/
 *          function/class static/instance method)
 *          -> callruntime.ldsendableexternalmodulevar (after P0: per-VM
 *             evaluatedSharedModules_ cache hit, 0 locks 0 allocations)
 *   T7/T8  normal function accessing a SHARED module -> ldexternalmodulevar ->
 *          FastLoadExternalmodulevar -> UpdateSharedModule stub (after P0: stub cache)
 *   T9     sendable nested closure reading a module const(legal closure form)
 *   T10    sendable function calling a normal-module function + reading its
 *          exported function binding (function / mutable state)
 *   C1/C2  sendable function accessing a normal module (control, path unchanged)
 *   C3     same-module ldsendablelocalmodulevar (control)
 *   C4     pure arithmetic baseline (control)
 */
 
import { S_CONST, S_STR, S_LET, sFn, SBox, makeHotTarget } from './shared_target';
import { N_CONST, N_STR, N_LET, nFn, nSendableFn, readNormalBase, bumpCounter, crossRead } from './normal_target';
import lazy { sFn as lazySharedFn } from './shared_target';
 
const INNER: number = 100;
 
// ---- T group: P0 optimization targets ----
 
export function sendableReadSharedConst(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += S_CONST + i;
    }
    return acc + n;
}
 
export function sendableReadSharedLet(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += S_LET + i;
    }
    return acc + n;
}
 
export function sendableCallSharedFn(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += sFn(i & 7);
    }
    return acc + n;
}
 
export function sendableSharedStrLen(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += S_STR.length + i;
    }
    return acc + n;
}
 
export function sendableSharedClassStatic(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += SBox.BASE + i;
    }
    return acc + n;
}
 
export function sendableSharedInstanceCall(box: SBox, n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += box.get() + i;
    }
    return acc + n;
}
 
export function normalReadSharedConst(n: number): number {
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += S_CONST + i;
    }
    return acc + n;
}
 
export function normalCallSharedFn(n: number): number {
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += sFn(i & 7);
    }
    return acc + n;
}
 
// T9: read a shared-module const inside a sendable nested closure (cross-lexical-level + module var)
export function sendableClosureReadShared(n: number): number {
    "use sendable"
    function inner(y: number): number {
        "use sendable"
        let acc: number = 0;
        for (let i: number = 0; i < INNER; i++) {
            acc += S_CONST + i;
        }
        return acc + y;
    }
    return inner(n);
}
 
// T10: sendable function calling normal-module functions (exported fn binding + in-module mutable state)
export function sendableCallNormalFns(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += readNormalBase() + bumpCounter() + i;
    }
    return acc + n;
}
 
// T11: shared-module function behind a lazy import (ldlazysendablemodulevar:
// first access triggers LazyExecuteModule, repeat accesses takes the
// GetResolvedModule EVALUATED short-circuit)
export function sendableLazySharedFn(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += lazySharedFn(i & 7);
    }
    return acc + n;
}
 
// T12: read a shared-module export from normal-module context (cross-record
// resolution, the ResolveSharedImportedModuleWithMerge cache entry)
export function normalCrossRead(n: number): number {
    return crossRead() + n;
}
 
// ---- C group: control (P0 leaves their paths unchanged) ----
 
export function sendableReadNormalConst(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += N_CONST + i;
    }
    return acc + n;
}
 
export function sendableCallNormalFn(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += nSendableFn(i & 7);
    }
    return acc + n;
}
 
export function localSendableCallee(a: number): number {
    "use sendable"
    return a * 5 + 3;
}
 
export function sendableCallSameModule(n: number): number {
    "use sendable"
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += localSendableCallee(i & 7);
    }
    return acc + n;
}
 
export function pureArith(n: number): number {
    let acc: number = 0;
    for (let i: number = 0; i < INNER; i++) {
        acc += (i & 7) * 5 + 3 + i;
    }
    return acc + n;
}
 
// ---- semantic checks (V1~V5 consolidated) ----
 
export function checkSemantics(): boolean {
    "use sendable"
    let ok: boolean = true;
    // V1 first access (slow path: evaluation/locate/cache-backfill) equals V2 repeat access (lock-free cache hit)
    let first: number = sendableReadSharedConst(0);
    ok = ok && first === 100 * S_CONST + 4950;
    for (let r: number = 0; r < 1000; r++) {
        if (sendableReadSharedConst(0) !== first) {
            ok = false;
            break;
        }
    }
    ok = ok && sendableReadSharedLet(2) === sendableReadSharedLet(2);
    ok = ok && sendableCallSharedFn(3) === sendableCallSharedFn(3);
    // V3 sendable function and V4 normal function read identical exports of the same shared instance
    ok = ok && sendableReadSharedConst(0) === normalReadSharedConst(0);
    // V5 distinct bindings must not cross-talk (const/let/string, shared/normal modules)
    ok = ok && S_CONST !== S_LET;
    ok = ok && N_STR !== S_STR;
    // class binding: static property and instance method
    let box: SBox = new SBox(1);
    ok = ok && box.get() === 1 + SBox.BASE;
    // legal closure form: hot target returned by the shared module reads module vars
    let f = makeHotTarget();
    ok = ok && f(10) === 10 + S_CONST;
    return ok;
}