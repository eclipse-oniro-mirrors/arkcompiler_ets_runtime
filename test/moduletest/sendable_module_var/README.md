# sendable_module_var

Consolidated test directory for sendable-functions module-variables access
(PR #15347: per-VM `evaluatedSharedModules_` lock-free cache). Merges the
functionality and toolchain of the former `evaluatedshared_lockfree` /
`sendable_module_var_opt` / `sendable_module_var_perf` /
`sendable_module_var_hostperf` / `sendable_module_var_demo` directories.

## File layout

| File | Role |
|---|---|
| `sendable_module_var.ts` | moduletest functional entry (assert-style: expected values are asserted in-test; registered in `assert_test_list`) |
| `cases.ts` | full scenario-function set + `checkSemantics` (V1~V5), shared by the functional and bench entries |
| `shared_target.ts` | `"use shared"` target module (const/let/string/function/legal closure/class static + instance) |
| `normal_target.ts` | isomorphic normal-module control (with exported function + in-module mutable state) |
| `sendable_module_var.txt` | `is_merge_abc` merge list (the trailing `;true` on the `shared_target.ts` line marks it as shared) |
| `sendable_module_var_bench.ts` | timing stress entry (emits Date.now durations; not part of moduletest) |
| `run_ab.sh` | host A/B interleaved-sampling runner (`LABEL_A/LABEL_B` customizable, e.g. p0 vs p0d) |
| `run_opt_compare.sh` | abc-level comparison (opcode matrix / constant-propagation gap / hot-path backedge check) |

## Coverage matrix (bytecode verified with ark_disasm)

| Group | Scenario | Bytecode | Covered by P0 |
|---|---|---|---|
| T1~T6 | sendable reads/calls on a SHARED module (const/let/string/function/class static/instance method) | `callruntime.ldsendableexternalmodulevar` | yes (cache hit, 0 locks and 0 allocations) |
| T7/T8 | normal function reads/calls on a SHARED module | `ldexternalmodulevar` -> `UpdateSharedModule` stub | yes (stub cache) |
| T9 | sendable nested closure reading a module const (legal closure form) | Same as T1 | yes |
| T10 | sendable calling a normal-module function (function binding + mutable state) | Same as T1 (normal-module target) | no (control path, semantic check) |
| C1~C3 | sendable accessing a normal module / same module | `ldsendableexternalmodulevar` / `ldsendablelocalmodulevar` | no (control) |
| C4 | pure arithmetic baseline | no module variable | no (control) |
| SEMANTICS | V1 first-access slow path / V2 repeated cache hit / V3 sendable access / V4 normal access (stub) / V5 binding isolation | see `cases.ts` comments | yes |

> Boundary: a `"use shared"` module may only export sendable/shared values
> (runtime reports `Export non-shared object from shared-module`), so
> "sendable calling a plain function exported by a shared module" is not
> expressible; sendable nested functions **lexically capturing outer
> variables** is unsupported(the former perf case `makeClosure` was measured
> returning wrong values and was replaced by the legal T9 form).

## Running

```bash
# moduletest (from the OpenHarmony source root)
./build.sh --product-name rk3568 --build-target sendable_module_varAssertAction

# bench timing + A/B (needs two host VM sets; build steps in the run_ab.sh header)
cd arkcompiler/ets_runtime/test/moduletest/sendable_module_var
./run_ab.sh <vm_base_dir> <vm_p0_dir> 10

# abc-level comparison
./run_opt_compare.sh <es2abc> <ark_disasm>
```

## Interpreting the A/B results (x64 host, 10 interleaved rounds x 5e6 accesses/scenario)

- **T7/T8 (stub path) gain the most**: ~1.2x (the `UpdateSharedModule` cache removes the locked shared-table lookup);
- **T1~T6/T9 (sendable path) single VM without contention**: 1.0~1.1x; the bulk
  of the gain is in multi-VM lock contention(C++ microbenchmark model:
  1 thread ~2.7x -> 8 threads ~14x on 4 cores; the design doc lists 71x at 8 cores);
- **C group must stay flat** (~1.0x, no regression);
- `SEMANTICS` / `TOTAL checksum` output must be identical across the two VM sets.
