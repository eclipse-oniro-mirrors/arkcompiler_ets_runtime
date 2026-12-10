#!/bin/bash
# Copyright (c) 2026 Huawei Device Co., Ltd.
# Licensed under the Apache License, Version 2.0 (the "License");
# ...
 
# Sendable functions module-var access -- abc-level optimization comparison (layer-1 probe / opcode-matrix)
# Dependencies: es2abc / ark_disasm (SDK or source-built artifacts)
# Usage: ./run_opt_compare.sh <es2abc_path> <ark_disasm_path> [src_dir]
 
set -e
ES2ABC=${1:-es2abc}
DIS=${2:-ark_disasm}
SRC=${3:-$(dirname "$0")}
OUT=$(mktemp -d)
 
echo "== [1] opcode matrix (opt-level=0) =="
"$ES2ABC" --module --merge-abc --extension=ts --opt-level=0 \
    --output="$OUT/base.abc" "$SRC" >/dev/null 2>&1
"$DIS" "$OUT/base.abc" "$OUT/base.pa" >/dev/null 2>&1
echo "sendable-form: $(grep -c 'callruntime.ldsendableexternalmodulevar' "$OUT/base.pa")"
echo "normal-form:   $(grep -c 'ldexternalmodulevar' "$OUT/base.pa" | head -1)"
echo "export-store:  $(grep -c 'stmodulevar' "$OUT/base.pa")"
 
echo "== [2] const-propagation gap (opt-level=2 + branch-elimination) =="
# requireGlobalOptimization = optLevel>0 && branchElimination && mergeAbc
#   (ets_frontend/es2panda/aot/options.cpp)
"$ES2ABC" --module --merge-abc --extension=ts --opt-level=2 --branch-elimination \
    --output="$OUT/opt2.abc" "$SRC" >/dev/null 2>&1
"$DIS" "$OUT/opt2.abc" "$OUT/opt2.pa" >/dev/null 2>&1
echo "sendable-form remaining: $(grep -c 'callruntime.ldsendableexternalmodulevar' "$OUT/opt2.pa")"
echo "normal-form remaining:   $(grep -c 'ldexternalmodulevar' "$OUT/opt2.pa")"
echo "(expected: both remain -- cross-record constant propagation is a common gap;" \
    "layer 1 needs an extended cross-record constant table)"
 
echo "== [3] loop-inline check (hot path in backedge) =="
grep -B3 'ldsendableexternalmodulevar' "$OUT/base.pa" | grep -c 'jump_label' || true
echo "artifacts: $OUT"