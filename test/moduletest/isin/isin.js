/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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
 * @tc.name: isin
 * @tc.desc: test isin. Test whether the return value of IsIn is exception while input para is not a ECMA obj.
 * @tc.type: FUNC
 */
{
    try {
        1 in 0;
        let tmpArr = [0];
    
        assert_unreachable();
    } catch (e) {
        assert_true(e instanceof TypeError);
    }
}

{
    const v5 = [-3];
    const a8 = new Uint8Array(2);
    v5.__proto__ = a8;
    assert_true(!(-3 in v5));
}

{
    const obj = { a: 1 };
    assert_true('a' in obj);
    assert_true(!('b' in obj));
}

{
    const arr = ['x'];
    assert_true(0 in arr);
    assert_true(!(1 in arr));
    arr[100] = 'y';
    assert_true(100 in arr);
    assert_true('length' in arr);
}

{
    const base = { foo: 1 };
    const derived = Object.create(base);
    assert_true('foo' in derived);
    derived.foo = 2;
    assert_true('foo' in derived);
}

{
    try {
        'x' in undefined;
    
        assert_unreachable();
    } catch (e) {
        assert_true(e instanceof TypeError);
    }

    try {
        'y' in null;
    
        assert_unreachable();
    } catch (e) {
        assert_true(e instanceof TypeError);
    }
}

{
    const sym = Symbol('s');
    const obj = { [sym]: 42 };
    assert_true(sym in obj);
    assert_true(!('s' in obj));
}

{
    const target = {};
    const proxy = new Proxy(target, {
        has(target, prop) {
            return prop === 'custom';
        }
    });
    assert_true('custom' in proxy);
    assert_true(!('another' in proxy));
}

{
    try {
        'x' in 42;
    
        assert_unreachable();
    } catch (e) {
        assert_true(e instanceof TypeError);
    }

    try {
        'length' in 'abc';
    
        assert_unreachable();
    } catch (e) {
        assert_true(e instanceof TypeError);
    }
}

// --- Section 1: Linear search path (1~9 properties) ---
// Test objects with 1 to 9 properties to exercise the linear search unrolled loop
{
    // 1 property
    let obj1 = { p0: 0 };
    assert_true('p0' in obj1);
    assert_true(!('missing' in obj1));
}

{
    // 2 properties
    let obj2 = { p0: 0, p1: 1 };
    assert_true('p0' in obj2);
    assert_true('p1' in obj2);
    assert_true(!('p2' in obj2));
    assert_true(!('missing' in obj2));
}

{
    // 3 properties
    let obj3 = { p0: 0, p1: 1, p2: 2 };
    assert_true('p0' in obj3);
    assert_true('p1' in obj3);
    assert_true('p2' in obj3);
    assert_true(!('p3' in obj3));
    assert_true(!('xyz' in obj3));
}

{
    // 4 properties
    let obj4 = { p0: 0, p1: 1, p2: 2, p3: 3 };
    assert_true('p0' in obj4);
    assert_true('p1' in obj4);
    assert_true('p2' in obj4);
    assert_true('p3' in obj4);
    assert_true(!('p4' in obj4));
}

{
    // 5 properties
    let obj5 = { p0: 0, p1: 1, p2: 2, p3: 3, p4: 4 };
    assert_true('p0' in obj5);
    assert_true('p2' in obj5);
    assert_true('p4' in obj5);
    assert_true(!('p5' in obj5));
    assert_true(!('notExist' in obj5));
}

{
    // 6 properties
    let obj6 = { p0: 0, p1: 1, p2: 2, p3: 3, p4: 4, p5: 5 };
    assert_true('p0' in obj6);
    assert_true('p3' in obj6);
    assert_true('p5' in obj6);
    assert_true(!('p6' in obj6));
}

{
    // 7 properties
    let obj7 = { p0: 0, p1: 1, p2: 2, p3: 3, p4: 4, p5: 5, p6: 6 };
    assert_true('p0' in obj7);
    assert_true('p6' in obj7);
    assert_true(!('p7' in obj7));
}

{
    // 8 properties
    let obj8 = { p0: 0, p1: 1, p2: 2, p3: 3, p4: 4, p5: 5, p6: 6, p7: 7 };
    assert_true('p0' in obj8);
    assert_true('p4' in obj8);
    assert_true('p7' in obj8);
    assert_true(!('p8' in obj8));
}

{
    // 9 properties (boundary of linear search)
    let obj9 = { p0: 0, p1: 1, p2: 2, p3: 3, p4: 4, p5: 5, p6: 6, p7: 7, p8: 8 };
    assert_true('p0' in obj9);
    assert_true('p4' in obj9);
    assert_true('p8' in obj9);
    assert_true(!('p9' in obj9));
    assert_true(!('notHere' in obj9));
}

// --- Section 2: Binary search path (>9 properties) ---
{
    // 10 properties (just above linear threshold)
    let obj10 = { a0: 0, a1: 1, a2: 2, a3: 3, a4: 4, a5: 5, a6: 6, a7: 7, a8: 8, a9: 9 };
    assert_true('a0' in obj10);
    assert_true('a5' in obj10);
    assert_true('a9' in obj10);
    assert_true(!('a10' in obj10));
    assert_true(!('missing' in obj10));
}

{
    // 15 properties
    let obj15 = {};
    for (let i = 0; i < 15; i++) {
        obj15['prop' + i] = i;
    }
    for (let i = 0; i < 15; i++) {
        assert_true(('prop' + i) in obj15);
    }
    assert_true(!('prop15' in obj15));
    assert_true(!('prop16' in obj15));
    assert_true(!('nonExistent' in obj15));
}

{
    // 20 properties
    let obj20 = {};
    for (let i = 0; i < 20; i++) {
        obj20['key' + i] = i * 10;
    }
    for (let i = 0; i < 20; i++) {
        assert_true(('key' + i) in obj20);
    }
    assert_true(!('key20' in obj20));
    assert_true(!('key99' in obj20));
}

{
    // 30 properties - larger object
    let obj30 = {};
    for (let i = 0; i < 30; i++) {
        obj30['field_' + i] = 'value' + i;
    }
    // Check first, middle, last
    assert_true('field_0' in obj30);
    assert_true('field_14' in obj30);
    assert_true('field_29' in obj30);
    assert_true(!('field_30' in obj30));
    assert_true(!('field_100' in obj30));
}

{
    // 50 properties - stress test binary search
    let obj50 = {};
    for (let i = 0; i < 50; i++) {
        obj50['x' + i] = i;
    }
    for (let i = 0; i < 50; i++) {
        assert_true(('x' + i) in obj50);
    }
    for (let i = 50; i < 60; i++) {
        assert_true(!(('x' + i) in obj50));
    }
}

// --- Section 3: Cache hit path - repeated lookups on the same object ---
// After the first lookup the result should be cached, second lookup hits cache
{
    let cached = { alpha: 1, beta: 2, gamma: 3, delta: 4, epsilon: 5 };
    // First lookup - cache miss, populates cache
    assert_true('alpha' in cached);
    assert_true('beta' in cached);
    assert_true(!('missing1' in cached));
    // Second lookup - should hit cache
    assert_true('alpha' in cached);
    assert_true('beta' in cached);
    assert_true(!('missing1' in cached));
    // Third lookup - still cached
    assert_true('gamma' in cached);
    assert_true('gamma' in cached);
    assert_true('delta' in cached);
    assert_true('delta' in cached);
}

{
    // Cache with >9 props (binary search path caching)
    let bigCached = {};
    for (let i = 0; i < 20; i++) {
        bigCached['c' + i] = i;
    }
    // First pass - populates cache
    for (let i = 0; i < 20; i++) {
        assert_true(('c' + i) in bigCached);
    }
    assert_true(!('c20' in bigCached));
    assert_true(!('cNone' in bigCached));
    // Second pass - hits cache
    for (let i = 0; i < 20; i++) {
        assert_true(('c' + i) in bigCached);
    }
    assert_true(!('c20' in bigCached));
    assert_true(!('cNone' in bigCached));
}

// --- Section 4: NOT_FOUND caching for non-shared objects ---
// Repeated NOT_FOUND lookups should be cached for normal (non-shared) objects
{
    let normalObj = { a: 1, b: 2, c: 3 };
    // First NOT_FOUND - cache miss
    assert_true(!('z' in normalObj));
    // Second NOT_FOUND - should hit cache
    assert_true(!('z' in normalObj));
    // Different missing keys
    assert_true(!('y' in normalObj));
    assert_true(!('y' in normalObj));
    assert_true(!('x' in normalObj));
    assert_true(!('x' in normalObj));
}

{
    // NOT_FOUND caching with large object (binary search path)
    let largeObj = {};
    for (let i = 0; i < 25; i++) {
        largeObj['exist' + i] = i;
    }
    // NOT_FOUND lookups
    assert_true(!('noSuchKey' in largeObj));
    assert_true(!('noSuchKey' in largeObj));
    assert_true(!('anotherMissing' in largeObj));
    assert_true(!('anotherMissing' in largeObj));
    // Existing keys still work after NOT_FOUND
    assert_true('exist0' in largeObj);
    assert_true('exist12' in largeObj);
    assert_true('exist24' in largeObj);
}

// --- Section 5: Multiple objects sharing same HClass (same shape) ---
// Properties cache is keyed by HClass, so objects with same shape share cache
{
    function makeObj(val) {
        let o = {};
        o.aa = val;
        o.bb = val + 1;
        o.cc = val + 2;
        return o;
    }
    let o1 = makeObj(10);
    let o2 = makeObj(20);
    let o3 = makeObj(30);
    // All share the same HClass
    assert_true('aa' in o1);
    assert_true('aa' in o2);
    assert_true('aa' in o3);
    assert_true('bb' in o1);
    assert_true('cc' in o2);
    assert_true(!('dd' in o1));
    assert_true(!('dd' in o2));
    assert_true(!('dd' in o3));
}

{
    // Same shape with >9 properties
    function makeLargeObj(prefix) {
        let o = {};
        for (let i = 0; i < 12; i++) {
            o['prop' + i] = prefix + i;
        }
        return o;
    }
    let la = makeLargeObj('a');
    let lb = makeLargeObj('b');
    for (let i = 0; i < 12; i++) {
        assert_true(('prop' + i) in la);
        assert_true(('prop' + i) in lb);
    }
    assert_true(!('prop12' in la));
    assert_true(!('prop12' in lb));
}

// --- Section 6: Property addition after cache population (cache invalidation) ---
{
    let evolving = { m0: 0, m1: 1, m2: 2 };
    // Populate cache
    assert_true('m0' in evolving);
    assert_true(!('m3' in evolving));
    // Add new property - HClass transition, old cache entry stale
    evolving.m3 = 3;
    assert_true('m3' in evolving);
    assert_true('m0' in evolving);
    assert_true(!('m4' in evolving));
    // Add more
    evolving.m4 = 4;
    evolving.m5 = 5;
    assert_true('m4' in evolving);
    assert_true('m5' in evolving);
    assert_true(!('m6' in evolving));
}

{
    // Evolving past linear search threshold
    let growing = {};
    for (let i = 0; i < 8; i++) {
        growing['g' + i] = i;
    }
    // In linear search range
    assert_true('g0' in growing);
    assert_true('g7' in growing);
    assert_true(!('g8' in growing));
    // Grow past threshold
    growing.g8 = 8;
    growing.g9 = 9;
    growing.g10 = 10;
    // Now in binary search range
    assert_true('g0' in growing);
    assert_true('g8' in growing);
    assert_true('g10' in growing);
    assert_true(!('g11' in growing));
}

// --- Section 7: Property deletion and lookup ---
{
    let del = { d0: 0, d1: 1, d2: 2, d3: 3, d4: 4 };
    assert_true('d2' in del);
    delete del.d2;
    assert_true(!('d2' in del));
    assert_true('d0' in del);
    assert_true('d4' in del);
}

{
    let delLarge = {};
    for (let i = 0; i < 15; i++) {
        delLarge['dl' + i] = i;
    }
    assert_true('dl7' in delLarge);
    assert_true('dl14' in delLarge);
    delete delLarge.dl7;
    assert_true(!('dl7' in delLarge));
    assert_true('dl0' in delLarge);
    assert_true('dl14' in delLarge);
}

// --- Section 8: Prototype chain lookup ---
{
    let proto = { inherited: 'yes', shared: true };
    let child = Object.create(proto);
    child.own = 42;
    assert_true('own' in child);
    assert_true('inherited' in child);
    assert_true('shared' in child);
    assert_true(!('missing' in child));
    // Shadow a prototype property
    child.inherited = 'overridden';
    assert_true('inherited' in child);
}

{
    // Deep prototype chain
    let p1 = { level1: 1 };
    let p2 = Object.create(p1);
    p2.level2 = 2;
    let p3 = Object.create(p2);
    p3.level3 = 3;
    let p4 = Object.create(p3);
    p4.level4 = 4;

    assert_true('level4' in p4);
    assert_true('level3' in p4);
    assert_true('level2' in p4);
    assert_true('level1' in p4);
    assert_true(!('level0' in p4));
}

{
    // Prototype with many properties
    let bigProto = {};
    for (let i = 0; i < 15; i++) {
        bigProto['bp' + i] = i;
    }
    let heir = Object.create(bigProto);
    heir.own1 = 'a';
    heir.own2 = 'b';
    for (let i = 0; i < 15; i++) {
        assert_true(('bp' + i) in heir);
    }
    assert_true('own1' in heir);
    assert_true('own2' in heir);
    assert_true(!('bp15' in heir));
}

// --- Section 9: Symbol property lookups ---
{
    let s1 = Symbol('sym1');
    let s2 = Symbol('sym2');
    let s3 = Symbol('sym3');
    let symObj = { [s1]: 1, [s2]: 2, [s3]: 3, normal: 4 };
    assert_true(s1 in symObj);
    assert_true(s2 in symObj);
    assert_true(s3 in symObj);
    assert_true('normal' in symObj);
    assert_true(!(Symbol('other') in symObj));
    assert_true(!('sym1' in symObj));
}

{
    // Symbol properties with many string properties
    let mixSym = Symbol('mix');
    let mixObj = {};
    for (let i = 0; i < 12; i++) {
        mixObj['str' + i] = i;
    }
    mixObj[mixSym] = 'symbolVal';
    assert_true(mixSym in mixObj);
    for (let i = 0; i < 12; i++) {
        assert_true(('str' + i) in mixObj);
    }
    assert_true(!('str12' in mixObj));
}

// --- Section 10: Array index properties ---
{
    let arr = [10, 20, 30, 40, 50];
    assert_true(0 in arr);
    assert_true(4 in arr);
    assert_true(!(5 in arr));
    assert_true('length' in arr);
    assert_true('0' in arr);
    assert_true('4' in arr);
    assert_true(!('5' in arr));
}

{
    // Sparse array
    let sparse = [];
    sparse[0] = 'a';
    sparse[100] = 'b';
    sparse[9999] = 'c';
    assert_true(0 in sparse);
    assert_true(!(1 in sparse));
    assert_true(!(50 in sparse));
    assert_true(100 in sparse);
    assert_true(9999 in sparse);
    assert_true(!(10000 in sparse));
}

// --- Section 11: TypedArray and special objects ---
{
    let buf = new ArrayBuffer(16);
    let i32 = new Int32Array(buf);
    assert_true(0 in i32);
    assert_true(3 in i32);
    assert_true(!(4 in i32));
    assert_true('length' in i32);
    assert_true('byteLength' in i32);
}

{
    let f32 = new Float64Array(5);
    assert_true(0 in f32);
    assert_true(4 in f32);
    assert_true(!(5 in f32));
}

{
    let u8 = new Uint8Array(10);
    for (let i = 0; i < 10; i++) {
        assert_true(i in u8);
    }
    assert_true(!(10 in u8));
    assert_true(!(11 in u8));
}

// --- Section 12: Built-in object properties ---
{
    assert_true('length' in []);
    try {
        'length' in '';  // string primitive is not object
    
        assert_unreachable();
    } catch (e) {
        assert_true(e instanceof TypeError);
    }
    assert_true('prototype' in Function);
    assert_true('length' in Function);
    assert_true('constructor' in {});
    assert_true('toString' in {});
    assert_true('hasOwnProperty' in {});
    assert_true('valueOf' in {});
}

{
    let map = new Map();
    assert_true('size' in map);
    assert_true('get' in map);
    assert_true('set' in map);
    assert_true('has' in map);
    assert_true('delete' in map);
    assert_true(!('nonExistent' in map));
}

{
    let set = new Set();
    assert_true('size' in set);
    assert_true('add' in set);
    assert_true('has' in set);
    assert_true('delete' in set);
    assert_true(!('nonExistent' in set));
}

// --- Section 13: Proxy with has trap ---
{
    let target13 = { a: 1, b: 2, c: 3 };
    let hasCalls = 0;
    let proxy13 = new Proxy(target13, {
        has(t, p) {
            hasCalls++;
            return Reflect.has(t, p);
        }
    });
    assert_true('a' in proxy13);
    assert_true('b' in proxy13);
    assert_true(!('d' in proxy13));
    assert_equal(hasCalls, 3);
}

{
    // Proxy always returns true
    let alwaysTrue = new Proxy({}, {
        has() { return true; }
    });
    assert_true('anything' in alwaysTrue);
    assert_true('literally_anything' in alwaysTrue);
    assert_true(Symbol() in alwaysTrue);
}

{
    // Proxy always returns false (when property is configurable)
    let alwaysFalse = new Proxy({ x: 1 }, {
        has() { return false; }
    });
    assert_true(!('x' in alwaysFalse));
    assert_true(!('y' in alwaysFalse));
}

// --- Section 14: Many lookups in a loop to stress cache ---
{
    let stressObj = {};
    for (let i = 0; i < 20; i++) {
        stressObj['s' + i] = i;
    }
    // Repeat lookups many times to thoroughly exercise cache
    for (let round = 0; round < 10; round++) {
        for (let i = 0; i < 20; i++) {
            assert_true(('s' + i) in stressObj);
        }
        for (let i = 20; i < 25; i++) {
            assert_true(!(('s' + i) in stressObj));
        }
    }
}

{
    // Alternating found/not-found to test cache eviction
    let altObj = { a: 1, b: 2, c: 3, d: 4, e: 5 };
    for (let round = 0; round < 20; round++) {
        assert_true('a' in altObj);
        assert_true(!('z' in altObj));
        assert_true('b' in altObj);
        assert_true(!('y' in altObj));
        assert_true('c' in altObj);
        assert_true(!('x' in altObj));
    }
}

// --- Section 15: Objects created with different patterns ---
{
    // Object.create with property descriptors
    let desc = Object.create(null, {
        foo: { value: 1, enumerable: true, configurable: true, writable: true },
        bar: { value: 2, enumerable: true, configurable: true, writable: true },
        baz: { value: 3, enumerable: true, configurable: true, writable: true }
    });
    assert_true('foo' in desc);
    assert_true('bar' in desc);
    assert_true('baz' in desc);
    assert_true(!('toString' in desc)); // no prototype
    assert_true(!('missing' in desc));
}

{
    // Object with null prototype and many properties
    let nullProto = Object.create(null);
    for (let i = 0; i < 15; i++) {
        nullProto['np' + i] = i;
    }
    for (let i = 0; i < 15; i++) {
        assert_true(('np' + i) in nullProto);
    }
    assert_true(!('toString' in nullProto));
    assert_true(!('constructor' in nullProto));
    assert_true(!('np15' in nullProto));
}

// --- Section 16: Getter/setter properties ---
{
    let getsetObj = {
        get gp() { return 42; },
        set sp(v) {},
        normal: 1
    };
    assert_true('gp' in getsetObj);
    assert_true('sp' in getsetObj);
    assert_true('normal' in getsetObj);
    assert_true(!('other' in getsetObj));
}

{
    let defined = {};
    Object.defineProperty(defined, 'hidden', {
        value: 42,
        enumerable: false,
        configurable: true
    });
    Object.defineProperty(defined, 'visible', {
        value: 100,
        enumerable: true,
        configurable: true
    });
    assert_true('hidden' in defined);
    assert_true('visible' in defined);
    assert_true(!('other' in defined));
}

// --- Section 17: Class instances ---
{
    class MyClass {
        constructor() {
            this.instanceProp = 1;
            this.anotherProp = 2;
        }
        methodA() {}
        methodB() {}
    }
    let inst = new MyClass();
    assert_true('instanceProp' in inst);
    assert_true('anotherProp' in inst);
    assert_true('methodA' in inst);
    assert_true('methodB' in inst);
    assert_true('constructor' in inst);
    assert_true(!('nonExistent' in inst));
}

{
    // Subclass
    class Base {
        constructor() {
            this.baseProp = 1;
        }
        baseMethod() {}
    }
    class Derived extends Base {
        constructor() {
            super();
            this.derivedProp = 2;
        }
        derivedMethod() {}
    }
    let d = new Derived();
    assert_true('baseProp' in d);
    assert_true('derivedProp' in d);
    assert_true('baseMethod' in d);
    assert_true('derivedMethod' in d);
    assert_true(!('nonExistent' in d));
}

{
    // Class with many instance properties
    class BigClass {
        constructor() {
            for (let i = 0; i < 15; i++) {
                this['field' + i] = i;
            }
        }
    }
    let big = new BigClass();
    for (let i = 0; i < 15; i++) {
        assert_true(('field' + i) in big);
    }
    assert_true(!('field15' in big));
}

// --- Section 18: Well-known symbols ---
{
    let iterObj = { [Symbol.iterator]: function*() { yield 1; } };
    assert_true(Symbol.iterator in iterObj);
    assert_true(!(Symbol.toPrimitive in iterObj));
    assert_true(!(Symbol.hasInstance in iterObj));
}

{
    let toPrimObj = { [Symbol.toPrimitive]: () => 0 };
    assert_true(Symbol.toPrimitive in toPrimObj);
    assert_true(!(Symbol.iterator in toPrimObj));
}

// --- Section 19: Error types for non-objects ---
{
    let nonObjects = [42, 3.14, true, false, 'string', Symbol('s'), BigInt(123)];
    for (let val of nonObjects) {
        try {
            'prop' in val;
        
            assert_unreachable();
        } catch (e) {
            assert_true(e instanceof TypeError);
        }
    }
}

// --- Section 20: Frozen and sealed objects ---
{
    let frozen = Object.freeze({ f1: 1, f2: 2, f3: 3 });
    assert_true('f1' in frozen);
    assert_true('f2' in frozen);
    assert_true('f3' in frozen);
    assert_true(!('f4' in frozen));
    // Repeated lookups on frozen
    assert_true('f1' in frozen);
    assert_true(!('f4' in frozen));
}

{
    let sealed = Object.seal({ s1: 1, s2: 2 });
    assert_true('s1' in sealed);
    assert_true('s2' in sealed);
    assert_true(!('s3' in sealed));
}

{
    // Frozen large object
    let frozenLarge = {};
    for (let i = 0; i < 20; i++) {
        frozenLarge['fz' + i] = i;
    }
    Object.freeze(frozenLarge);
    for (let i = 0; i < 20; i++) {
        assert_true(('fz' + i) in frozenLarge);
    }
    assert_true(!('fz20' in frozenLarge));
}

// --- Section 21: Computed property names ---
{
    function makeKey(n) { return 'computed_' + n; }
    let compObj = {};
    for (let i = 0; i < 10; i++) {
        compObj[makeKey(i)] = i;
    }
    for (let i = 0; i < 10; i++) {
        assert_true(makeKey(i) in compObj);
    }
    assert_true(!(makeKey(10) in compObj));
    assert_true(!(makeKey(99) in compObj));
}

// --- Section 22: Mixed numeric and string keys ---
{
    let mixed = {};
    mixed[0] = 'zero';
    mixed[1] = 'one';
    mixed['2'] = 'two';
    mixed.three = 3;
    mixed[''] = 'empty';
    assert_true(0 in mixed);
    assert_true(1 in mixed);
    assert_true('2' in mixed);
    assert_true(2 in mixed);
    assert_true('three' in mixed);
    assert_true('' in mixed);
    assert_true(!(3 in mixed));
    assert_true(!('four' in mixed));
}

// --- Section 23: Multiple distinct HClass shapes stress cache ---
{
    // Create objects with different shapes to stress cache eviction
    let shapes = [];
    for (let i = 0; i < 20; i++) {
        let o = {};
        for (let j = 0; j <= i; j++) {
            o['shape' + i + '_key' + j] = j;
        }
        shapes.push(o);
    }
    // Lookup on all shapes
    for (let i = 0; i < 20; i++) {
        for (let j = 0; j <= i; j++) {
            assert_true(('shape' + i + '_key' + j) in shapes[i]);
        }
        assert_true(!(('shape' + i + '_key' + (i + 1)) in shapes[i]));
    }
}

// --- Section 24: Arguments object ---
{
    function checkArgs() {
        assert_true(0 in arguments);
        assert_true(1 in arguments);
        assert_true(2 in arguments);
        assert_true(!(3 in arguments));
        assert_true('length' in arguments);
        assert_true('callee' in arguments);
    }
    checkArgs('a', 'b', 'c');
}

// --- Section 25: String wrapper object ---
{
    let strObj = new String('hello');
    assert_true(0 in strObj);
    assert_true(4 in strObj);
    assert_true(!(5 in strObj));
    assert_true('length' in strObj);
}

// --- Section 26: Date, RegExp, Error objects ---
{
    let d = new Date();
    assert_true('getTime' in d);
    assert_true('toISOString' in d);
    assert_true(!('nonExistent' in d));
}

{
    let r = /test/g;
    assert_true('source' in r);
    assert_true('flags' in r);
    assert_true('test' in r);
    assert_true('exec' in r);
    assert_true(!('nonExistent' in r));
}

{
    let e = new Error('test');
    assert_true('message' in e);
    assert_true('stack' in e);
    assert_true(!('nonExistent' in e));
}

// --- Section 27: WeakMap/WeakSet (no 'in', but check properties) ---
{
    let wm = new WeakMap();
    assert_true('get' in wm);
    assert_true('set' in wm);
    assert_true('has' in wm);
    assert_true('delete' in wm);
    assert_true(!('size' in wm));
}

{
    let ws = new WeakSet();
    assert_true('add' in ws);
    assert_true('has' in ws);
    assert_true('delete' in ws);
    assert_true(!('size' in ws));
}

// --- Section 28: DataView ---
{
    let dv = new DataView(new ArrayBuffer(8));
    assert_true('getInt8' in dv);
    assert_true('setInt8' in dv);
    assert_true('getFloat64' in dv);
    assert_true('byteLength' in dv);
    assert_true(!('nonExistent' in dv));
}

// --- Section 29: Function properties ---
{
    function testFunc(a, b, c) {}
    assert_true('length' in testFunc);
    assert_true('name' in testFunc);
    assert_true('prototype' in testFunc);
    assert_true('call' in testFunc);
    assert_true('apply' in testFunc);
    assert_true('bind' in testFunc);
    assert_true(!('nonExistent' in testFunc));
}

{
    // Arrow function (no prototype)
    let arrow = (a, b) => a + b;
    assert_true('length' in arrow);
    assert_true('name' in arrow);
    assert_true(!('nonExistent' in arrow));
}

// --- Section 30: Rapid shape transitions with in operator ---
{
    let rapid = {};
    for (let i = 0; i < 30; i++) {
        let key = 'r' + i;
        assert_true(!(key in rapid));
        rapid[key] = i;
        assert_true(key in rapid);
    }
    // Verify all exist after additions
    for (let i = 0; i < 30; i++) {
        assert_true(('r' + i) in rapid);
    }
    assert_true(!('r30' in rapid));
}

test_end();