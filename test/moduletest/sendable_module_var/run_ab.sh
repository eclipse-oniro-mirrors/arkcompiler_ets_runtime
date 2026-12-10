#!/bin/bash
# Copyright (c) 2026 Huawei Device Co., Ltd.
# Licensed under the Apache License, Version 2.0 (the "License");
# ...
 
# sendable_module_var -- host A/B comparison runner (before/after the P0 optimization)
#
# Usage: ./run_ab.sh <vm_base_dir> <vm_p0_dir> [rounds]
#   <vm_dir> is a directory containing ark_js_vm + libark_jsruntime.so (+ dependent .so files)
#   LABEL_A/LABEL_B environment variables customize output labels (default: base/p0)
#
# How to build each VM (from the OpenHarmony source root, after checking out the corresponding ets_runtime revision);
#   ./build.sh --product-name rk3568 --build-target ark_js_host_linux_tools_packages
#   mkdir <vm_dir> && cp out/rk3568/clang_x64/arkcompiler/ets_runtime/{ark_js_vm,libark_jsruntime.so} <vm_dir>/
#   cp out/rk3568/clang_x64/thirdparty/icu/libhmicui18n.so out/rk3568/clang_x64/thirdparty/icu/libhmicuuc.so \
#      out/rk3568/clang_x64/thirdparty/zlib/libshared_libz.so <vm_dir>/
#   base = PR baseline (master 5d253ed7e); p0 = sendable-module-var-lockfree-p0 (774375e37)
 
set -u
BASE_DIR=${1:?usage: run_ab.sh <vm_base_dir> <vm_p0_dir> [rounds]}
P0_DIR=${2:?usage: run_ab.sh <vm_base_dir> <vm_p0_dir> [rounds]}
ROUNDS=${3:-10}
LABEL_A=${LABEL_A:-base}
LABEL_B=${LABEL_B:-p0}
SRC=$(cd "$(dirname "$0")" && pwd)
WORK=${AB_WORK:-/tmp/opencode/sendable_module_var_ab}
ES2ABC=${ES2ABC:-$SRC/../../../../../out/rk3568/clang_x64/arkcompiler/ets_frontend/es2abc}
ABC="$WORK/sendable_module_var_bench.abc"
RAW="$WORK/raw_ab.txt"
 
mkdir -p "$WORK"
NEWEST_SRC=$(ls -t "$SRC"/*.ts | head -1)
if [ ! -f "$ABC" ] || [ "$NEWEST_SRC" -nt "$ABC" ]; then
    rm -f "$ABC"
    timeout 120 "$ES2ABC" --module --merge-abc --extension=ts --opt-level=0 \
        --output="$ABC" "$SRC" || { echo "es2abc failed"; exit 1; }
fi
 
run_once() {
    local vm_dir=$1
    (cd "$vm_dir" && timeout 180 taskset -c 0-3 env LD_LIBRARY_PATH=. \
        ./ark_js_vm --entry-point=sendable_module_var_bench "$ABC")
}
 
rm -f "$RAW"
for round in $(seq 1 "$ROUNDS"); do
    for v in "$LABEL_A" "$LABEL_B"; do
        dir=$BASE_DIR; [ "$v" = "$LABEL_B" ] && dir=$P0_DIR
        run_once "$dir" 2>/dev/null | grep -E '^(BENCH|FIRST)' \
            | awk -v v="$v" -v r="$round" '{print $1, v, r, $2, $3}' >> "$RAW"
    done
done
 
python3 - "$RAW" "$ROUNDS" "$LABEL_A" "$LABEL_B" <<'EOF'
import sys, statistics, collections
raw, rounds, la, lb = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
bench = collections.defaultdict(lambda: collections.defaultdict(list))
first = collections.defaultdict(lambda: collections.defaultdict(list))
for line in open(raw):
    kind, v, r, scn, ms = line.split()
    (bench if kind == 'BENCH' else first)[scn][v].append(float(ms))
order = ['T1_shared_const', 'T2_shared_let', 'T3_shared_fn', 'T4_shared_strlen',
         'T5_shared_class_static', 'T6_shared_instance_fn', 'T7_normal_read_shared',
         'T8_normal_call_shared', 'T9_closure_shared', 'T11_lazy_shared_fn',
         'T12_cross_module_read',
         'C1_local_const', 'C2_local_fn', 'C3_same_module_fn', 'C4_pure_arith']
print(f"== steady-state (BENCH) median/min ms, {rounds} interleaved rounds, taskset 0-3 ==")
print(f"{'scenario':<22} {'a_med':>7} {'b_med':>7} {'med_x':>6} {'a_min':>7} {'b_min':>7} {'min_x':>6}")
for scn in order:
    a, b = bench[scn][la], bench[scn][lb]
    if not a or not b:
        print(f"{scn:<22} MISSING DATA"); continue
    print(f"{scn:<22} {statistics.median(a):7.1f} {statistics.median(b):7.1f} "
          f"{statistics.median(a)/statistics.median(b):6.2f} "
          f"{min(a):7.1f} {min(b):7.1f} {min(a)/min(b):6.2f}")
for grp, names in ((f'T(P0 target) ', [s for s in order if s.startswith('T')]),
                   (f'C(control)   ', [s for s in order if s.startswith('C')])):
    a = [x for s in names for x in bench[s][la]]
    b = [x for s in names for x in bench[s][lb]]
    if a and b:
        print(f"pooled {grp}: a_med={statistics.median(a):.1f} b_med={statistics.median(b):.1f} "
              f"speedup={statistics.median(a)/statistics.median(b):.2f}x")
if first:
    print("== cold path (FIRST) median ms ==")
    for scn in sorted(first):
        a, b = first[scn][la], first[scn][lb]
        if a and b:
            print(f"{scn:<22} {statistics.median(a):7.1f} {statistics.median(b):7.1f}")
EOF
 
echo "== semantic / checksum consistency =="
run_once "$BASE_DIR" | grep -E 'SEMANTICS|TOTAL' | sed "s/^/[$LABEL_A] /"
run_once "$P0_DIR"   | grep -E 'SEMANTICS|TOTAL' | sed "s/^/[$LABEL_B] /"