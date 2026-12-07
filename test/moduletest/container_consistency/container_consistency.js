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

// Compare only C interpreter container indexed access with existing ASM behavior.
// Shared native forEach behavior must remain unchanged.
function create(name) {
    const Constructor = ArkPrivate.Load(ArkPrivate[name]);
    const object = name === "BitVector" || name === "FastBuffer" ? new Constructor(2) : new Constructor();
    if (name === "PlainArray") object.add(0, 42);
    else if (name === "Stack") object.push(42);
    else if (name === "Deque") object.insertEnd(42);
    else if (name !== "BitVector" && name !== "FastBuffer") object.add(42);
    return object;
}

// Constant and dynamic numeric keys must read and update existing slots.
for (const name of ["ArrayList", "Vector", "List", "LinkedList", "PlainArray", "Queue", "Deque", "Stack",
    "BitVector", "FastBuffer"]) {
    const object = create(name);
    object[0] = 1;
    assert_equal(object[0], 1);
    for (const key of [0, 0.0]) {
        object[key] = 0;
        assert_equal(object[key], 0);
        object[key] = 1;
        assert_equal(object[0], 1);
    }

    // ASM distinguishes dynamic string keys from numeric indexed access.
    const stringKey = "0";
    const stringValue = ["ArrayList", "Vector", "Queue", "Deque", "Stack"].includes(name) ? 1 : undefined;
    assert_equal(object[stringKey], stringValue);
    let stringWriteError;
    try {
        object[stringKey] = 0;
        assert_unreachable();
    } catch (exception) {
        stringWriteError = exception;
    }
    assert_equal(stringWriteError.name, "TypeError");
    assert_equal(object[0], 1);

    // Out-of-range writes must follow ASM's property slow path and must not grow the container.
    const index = 100;
    object[index] = 77;
    let threw = false;
    try {
        object[index];
    } catch (exception) {
        threw = true;
    }
    assert_equal(threw, true);
    assert_equal(object[0], 1);
}

// Dynamic INT32_MAX keys use the property slow path in both interpreters.
// Keep an Int-tagged key: the existing Vector native path requires GetInt().
const maxIndex = (Math.pow(2, 31) - 1) | 0;
for (const name of ["ArrayList", "Vector"]) {
    const object = create(name);
    let error;
    try {
        object[maxIndex];
        assert_unreachable();
    } catch (exception) {
        error = exception;
    }
    assert_equal(error.name, name === "ArrayList" ? "BusinessError" : "RangeError");
}

// Object.assign shares native property helpers and must keep their existing behavior.
for (const name of ["ArrayList", "Vector", "List", "LinkedList", "PlainArray", "Queue", "Deque", "Stack"]) {
    const object = create(name);
    assert_equal(Object.assign(object, {"0": 17}) === object, true);
    assert_equal(object[0], 17);
    if (["ArrayList", "Vector", "Queue", "Deque", "Stack"].includes(name)) {
        const copy = Object.assign({}, object);
        assert_equal(copy[0], 17);
    }
}
// Range calls bypass the ASM fast builtin and must keep the original native behavior.
for (const name of ["Stack", "PlainArray"]) {
    for (const invoke of [
        (object, callback) => object.forEach(callback, undefined, 0, 0),
        (object, callback) => object.forEach.apply(object, [callback, undefined, 0, 0]),
        (object, callback) => Reflect.apply(object.forEach, object, [callback, undefined, 0, 0])
    ]) {
        const object = create(name);
        if (name === "Stack") object.push(43);
        else object.add(1, 43);
        const visited = [];
        invoke(object, (value) => {
            visited.push(value);
            if (visited.length === 1) {
                if (name === "Stack") object.push(44);
                else object.add(2, 44);
            }
        });
        assert_equal(visited, [42, 43]);
    }
}
// Match FastBuffer.swap16/32/64: C multiplication previously produced Double-tagged indices.
function reverseBufferBytes(buffer, width) {
    for (let group = 0; group < buffer.length / width; group++) {
        const start = width * group;
        const end = start + width - 1;
        for (let offset = 0; offset < width / 2; offset++) {
            const value = buffer[start + offset];
            buffer[start + offset] = buffer[end - offset];
            buffer[end - offset] = value;
        }
    }
}
const BufferConstructor = ArkPrivate.Load(ArkPrivate.FastBuffer);
for (const width of [2, 4, 8]) {
    const buffer = new BufferConstructor(8);
    for (let index = 0; index < buffer.length; index++) buffer[index] = index + 1;
    reverseBufferBytes(buffer, width);
    for (let index = 0; index < buffer.length; index++) {
        const expected = Math.floor(index / width) * width + width - (index % width);
        assert_equal(buffer[index], expected);
    }
    // Exercise the same operations after the C interpreter has allocated IC feedback.
    for (let repeat = 0; repeat < 1000; repeat++) reverseBufferBytes(buffer, width);
    for (let index = 0; index < buffer.length; index++) {
        const expected = Math.floor(index / width) * width + width - (index % width);
        assert_equal(buffer[index], expected);
    }
}
test_end();
