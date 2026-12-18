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

//! PARAMS --compiler-jit-hotness-threshold=60000 --compiler-enable-jit-lazy-deopt=true
//! COMPILE_COUNT_GE testUint8ArrayFromArray 1
//! EXEC_COUNT *testUint8ArrayFromArray 1
//! COMPILE_COUNT_GE testArrayEightArgs 1
//! EXEC_COUNT *testArrayEightArgs 1
//! COMPILE_COUNT_GE testArrayNineArgs 1
//! EXEC_COUNT *testArrayNineArgs 1
//! COMPILE_COUNT_GE testErrorConstruct 1
//! EXEC_COUNT *testErrorConstruct 1
//! COMPILE_COUNT_GE testMultiAritySharedSlots 1
//! EXEC_COUNT *testMultiAritySharedSlots 1
//! COMPILE_COUNT_GE testColdCatchLazyDeopt 1
//! EXEC_COUNT *testColdCatchLazyDeopt 2
//! DEOPT_COUNT Deoptimize*testColdCatchLazyDeopt* 1
//! DEOPT_COUNT Eager deopt disables* 0
//! METHOD testUint8ArrayFromArray
//! COUNT CallKnownBuiltin 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = fast-stub-with-argv* 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = native-cpp* 0
//! METHOD testArrayEightArgs
//! COUNT CallKnownBuiltin 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = fast-stub-with-argv* 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = native-cpp* 0
//! METHOD testArrayNineArgs
//! COUNT CallKnownBuiltin 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = fast-stub-with-argv* 0
//! CODEGEN_COUNT *CallKnownBuiltin*entry = native-cpp* 1
//! METHOD testErrorConstruct
//! COUNT CallKnownBuiltin 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = fast-stub-with-argv* 0
//! CODEGEN_COUNT *CallKnownBuiltin*entry = native-cpp* 1
//! METHOD testMultiAritySharedSlots
//! COUNT CallKnownBuiltin 4
//! CODEGEN_COUNT *CallKnownBuiltin*entry = fast-stub-with-argv* 3
//! CODEGEN_COUNT *CallKnownBuiltin*entry = native-cpp* 1
//! METHOD testColdCatchLazyDeopt
//! COUNT CallKnownBuiltin 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = fast-stub-with-argv* 1
//! CODEGEN_COUNT *CallKnownBuiltin*entry = native-cpp* 0

declare const ArkTools: {
    arkSteedCompileSync(fn: Function): void;
};

function testUint8ArrayFromArray(src: number[]) {
    return new Uint8Array(src);
}

function testArrayEightArgs(
    a: unknown,
    b: unknown,
    c: unknown,
    d: unknown,
    e: unknown,
    f: unknown,
    g: unknown,
    h: unknown,
) {
    return new Array(a, b, c, d, e, f, g, h);
}

function testArrayNineArgs(
    a: number,
    b: number,
    c: number,
    d: number,
    e: number,
    f: number,
    g: number,
    h: number,
    i: number,
) {
    return new Array(a, b, c, d, e, f, g, h, i);
}

function testErrorConstruct(msg: string) {
    return new Error(msg);
}

function testMultiAritySharedSlots(o1: { tag: string }, o2: { tag: string }) {
    const a8 = new Array(o1, o2, o1, Array, undefined, 6, "seven", o2);
    const u1 = new Uint8Array([3, 7, 11]);
    const u0 = new Uint8Array();
    const a9 = new Array(o1, o2, 3, 4, 5, 6, 7, 8, o1);
    return { a8, u1, u0, a9 };
}

function testColdCatchLazyDeopt(len: number, keep: { id: number }) {
    try {
        const arr = new Uint8Array(len);
        return arr.length + keep.id;
    } catch (e) {
        const recovered = new Uint8Array([5, 9]);
        return (e instanceof RangeError ? 1000 : 0) + keep.id + recovered[0] + recovered[1];
    }
}

const objA = { tag: "A" };
const objB = { tag: "B" };
const keepObj = { id: 42 };

// Warmup: collect monomorphic feedback (keep testColdCatchLazyDeopt catch path cold).
testUint8ArrayFromArray([1, 2, 3, 4]);
testArrayEightArgs(objA, objB, objA, Array, undefined, 6, 7, 8);
testArrayNineArgs(1, 2, 3, 4, 5, 6, 7, 8, 9);
testErrorConstruct("warmup");
testMultiAritySharedSlots(objA, objB);
testColdCatchLazyDeopt(4, keepObj);

ArkTools.arkSteedCompileSync(testUint8ArrayFromArray);
ArkTools.arkSteedCompileSync(testArrayEightArgs);
ArkTools.arkSteedCompileSync(testArrayNineArgs);
ArkTools.arkSteedCompileSync(testErrorConstruct);
ArkTools.arkSteedCompileSync(testMultiAritySharedSlots);
ArkTools.arkSteedCompileSync(testColdCatchLazyDeopt);

const u8 = testUint8ArrayFromArray([10, 20, 30, 255]);
print(u8 instanceof Uint8Array && u8.length === 4 && u8[0] === 10 && u8[3] === 255);

const a8 = testArrayEightArgs(objA, objB, objA, Array, undefined, 6, "seven", objB);
print(
    a8.length === 8 &&
    a8[0] === objA &&
    a8[1] === objB &&
    a8[2] === objA &&
    a8[3] === Array &&
    a8[4] === undefined &&
    a8[5] === 6 &&
    a8[6] === "seven" &&
    a8[7] === objB,
);

const a9 = testArrayNineArgs(1, 2, 3, 4, 5, 6, 7, 8, 9);
print(a9.length === 9 && a9[0] === 1 && a9[8] === 9);

const err = testErrorConstruct("boom");
print(err instanceof Error && err.message === "boom");

const multi = testMultiAritySharedSlots(objA, objB);
print(
    multi.a8.length === 8 &&
    multi.a8[0] === objA &&
    multi.a8[1] === objB &&
    multi.a8[2] === objA &&
    multi.a8[3] === Array &&
    multi.a8[4] === undefined &&
    multi.a8[7] === objB &&
    multi.u1.length === 3 &&
    multi.u1[0] === 3 &&
    multi.u1[2] === 11 &&
    multi.u0.length === 0 &&
    multi.a9.length === 9 &&
    multi.a9[0] === objA &&
    multi.a9[8] === objA,
);

// Normal JIT call followed by first-ever exception hitting cold catch (Lazy Deopt).
print(testColdCatchLazyDeopt(6, keepObj) === 48);
print(testColdCatchLazyDeopt(-1, keepObj) === 1056);
print(testColdCatchLazyDeopt(3, keepObj) === 45);
