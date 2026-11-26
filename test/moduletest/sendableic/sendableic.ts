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
 * @tc.name:sendableic
 * @tc.desc:Test Sendable function IC state transitions (UNINIT->MONO->POLY->MEGA),
 *           dedup, and CheckPolyHClass hit/miss.
 * @tc.type: FUNC
 */

// @ts-nocheck
declare function print(str: any): string;

// UNINIT -> MONO: first call, single shape
class ShapeA {
    x: number = 10;
    constructor() { "use sendable" }
}

function readX(obj: any) {
    "use sendable"
    return obj.x;
}

let a1 = new ShapeA();
print(readX(a1));          // 10  UNINIT->MONO
print(readX(a1));          // 10  MONO hit (CheckPolyHClass)

// MONO -> POLY: second distinct shape
class ShapeB {
    x: number = 20;
    y: number = 99;
    constructor() { "use sendable" }
}

let b1 = new ShapeB();
print(readX(b1));          // 20  MONO->POLY (AddWithoutKeyPoly CAS)

// POLY add entry: third distinct shape
class ShapeC {
    x: number = 30;
    z: number = 88;
    constructor() { "use sendable" }
}

let c1 = new ShapeC();
print(readX(c1));          // 30  POLY add entry

// POLY add entry: fourth distinct shape (CACHE_MAX_LEN reached)
class ShapeD {
    x: number = 40;
    w: number = 77;
    constructor() { "use sendable" }
}

let d1 = new ShapeD();
print(readX(d1));          // 40  POLY add (length 8 = CACHE_MAX_LEN)

// POLY -> MEGA: fifth distinct shape exceeds CACHE_MAX_LEN
class ShapeE {
    x: number = 50;
    v: number = 66;
    constructor() { "use sendable" }
}

let e1 = new ShapeE();
print(readX(e1));          // 50  POLY->MEGA (SetAsMega, skip MegaICCache)

// MEGA state: full prototype chain lookup
print(readX(a1));          // 10  MEGA hit
print(readX(b1));          // 20  MEGA hit

// Dedup: restart IC, add same shape twice
function readXDup(obj: any) {
    "use sendable"
    return obj.x;
}

let a2 = new ShapeA();
print(readXDup(a2));       // 10  UNINIT->MONO
let b2 = new ShapeB();
print(readXDup(b2));       // 20  MONO->POLY
let a3 = new ShapeA();
print(readXDup(a3));       // 10  dedup hit (same HClass, no new entry)

// StoreIC: exercise store-side IC for Sendable functions
function setX(obj: any, val: number) {
    "use sendable"
    obj.x = val;
}

let sa = new ShapeA();
setX(sa, 111);
print(sa.x);               // 111 StoreIC UNINIT->MONO

let sb = new ShapeB();
setX(sb, 222);
print(sb.x);               // 222 StoreIC MONO->POLY

setX(sa, 333);
print(sa.x);               // 333 StoreIC dedup hit

// ElementIC: exercise element access IC for Sendable functions
function readElem(arr: any, idx: number) {
    "use sendable"
    return arr[idx];
}

let sarr = new SendableInt32Array(4);
sarr[0] = 7;
sarr[1] = 8;
print(readElem(sarr, 0));  // 7   ElementIC UNINIT->MONO (CAS + companion Hole)
print(readElem(sarr, 1));  // 8   ElementIC MONO hit

// ElementIC MONO->POLY: a second shared element shape must upgrade through
// the CAS path; the companion Hole keeps the poly hit branch reachable.
let sarr2 = new SendableFloat64Array(4);
sarr2[0] = 1.5;
sarr2[1] = 2.5;
print(readElem(sarr2, 0)); // 1.5 ElementIC MONO->POLY
print(readElem(sarr2, 1)); // 2.5 ElementIC poly hit
print(readElem(sarr, 0));  // 7   ElementIC poly hit (first shape)

// keyed (by-value) access is never cached on shared PTIs —
// values must stay correct via the slow path (AC-4.4).
function readKeyed(obj: any, key: string) {
    "use sendable"
    return obj[key];
}

let gk = new ShapeA();
print(readKeyed(gk, "x"));  // 10  keyed access, slow path
print(readKeyed(gk, "x"));  // 10  still correct (never cached)

// primitive receivers carry local-heap hclasses (JSPrimitiveRef
// wrappers) — the gate must skip caching; values stay correct (AC-4.2).
function numFixed(n: number) {
    "use sendable"
    return n.toFixed(1);
}

print(numFixed(3.14));      // 3.1
print(numFixed(2.0));       // 2.0

// string element access — the receiver's own hclass is the
// globally-shared read-only string class, and the distilled handler is a bare
// int (StringElement), so the ownership gate lets it cache; hits stay correct
// for any string (local or shared) on any Worker.
function readStrChar(s: string) {
    "use sendable"
    return s[0];
}

print(readStrChar("ArkTS")); // A
print(readStrChar("abc"));   // a

// Same mechanism as readStrChar: the int StringLength handler keyed by the
// string's globally-shared hclass passes the gate — the site caches and hits.
function readStrLength(s: string) {
    "use sendable"
    return s.length;
}

print(readStrLength("ArkTS")); // 5
print(readStrLength("abc"));   // 3

// proto method IC — a Sendable class instance's method called inside a
// Sendable function. The method-name load is a proto-FOUND IC site; the distiller
// routes it to a shared-heap PrototypeHandler so the ownership gate accepts it.
class ShapeP {
    n: number = 5;
    constructor() { "use sendable" }
    getN(): number { return 100; }
}

function callProto(obj: any) {
    "use sendable"
    return obj.getN();
}

let pp = new ShapeP();
print(callProto(pp));      // 100  proto method load (shared PrototypeHandler)
print(callProto(pp));      // 100  proto IC hit

print("sendableic over");
