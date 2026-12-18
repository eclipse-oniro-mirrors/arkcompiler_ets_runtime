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
 * @tc.name: tolengthcallsites
 * @tc.desc: test the two IR call sites of StubBuilder::ToLength.
 *           1. BuiltinsArrayStubBuilder::ArrayIteratorNext array-like branch:
 *              Array.prototype.{values,keys,entries}.call(arrayLike).next()
 *           2. NewObjectStubBuilder::CreateListFromArrayLike:
 *              Function.prototype.apply(thisArg, arrayLike) slow path
 *           This case runs under both the C++ interpreter and the asm
 *           interpreter (AsmAction), so the expected output must be the same
 *           for both. ToLength(NaN) must normalize to +0: the iterator is
 *           immediately done and apply receives zero arguments.
 * @tc.type: FUNC
 */

// Call site 1: iterators over an array-like object.
function iterDone(kind, obj)
{
    return Array.prototype[kind].call(obj).next().done;
}

// Bounded full iteration, at most 64 steps, used only for small lengths.
function iterAll(kind, obj)
{
    let iter = Array.prototype[kind].call(obj);
    let out = [];
    for (let i = 0; i < 64; i++) {
        let r = iter.next();
        if (r.done) {
            break;
        }
        out.push(String(r.value));
    }
    return out.join(',');
}

print('iter values NaN done=' + iterDone('values', { length: NaN, 0: 'a' }));
print('iter keys NaN done=' + iterDone('keys', { length: NaN, 0: 'a' }));
print('iter entries NaN done=' + iterDone('entries', { length: NaN, 0: 'a' }));
print('iter values missing done=' + iterDone('values', { 0: 'a' }));
print('iter values undefined done=' + iterDone('values', { length: undefined, 0: 'a' }));
print('iter values null done=' + iterDone('values', { length: null, 0: 'a' }));
print('iter values -0 done=' + iterDone('values', { length: -0, 0: 'a' }));
print('iter values -1 done=' + iterDone('values', { length: -1, 0: 'a' }));
print('iter values 0.5 done=' + iterDone('values', { length: 0.5, 0: 'a' }));
print('iter values valueOfNaN done=' +
    iterDone('values', { length: { valueOf: function () { return NaN; } }, 0: 'a' }));
print('iter values this42 done=' + iterDone('values', 42));
print('iter values thisTrue done=' + iterDone('values', true));
print('iter values thisEmptyString done=' + iterDone('values', ''));
print('iter values Infinity firstDone=' + iterDone('values', { length: Infinity, 0: 'a' }));
print('iter values 2.9 all=' + iterAll('values', { length: 2.9, 0: 'a', 1: 'b', 2: 'c' }));
print('iter entries 2 all=' + iterAll('entries', { length: 2, 0: 'a', 1: 'b' }));
print('iter values string all=' + iterAll('values', 'abc'));
print('iter values typed all=' + iterAll('values', new Uint8Array([7, 8, 9])));

let getterCount = 0;
Array.prototype.values.call({ get length() { getterCount++; return NaN; } }).next();
print('iter getter count=' + getterCount);

// Call site 2: Function.prototype.apply -> CreateListFromArrayLike.
function applyArgc(arrayLike)
{
    return (function () { return arguments.length; }).apply(null, arrayLike);
}

function applyList(arrayLike)
{
    return (function () {
        let out = [];
        for (let i = 0; i < arguments.length; i++) {
            out.push(String(arguments[i]));
        }
        return out.join(',');
    }).apply(null, arrayLike);
}

print('apply NaN argc=' + applyArgc({ length: NaN, 0: 'a', 1: 'b' }));
print('apply undefined argc=' + applyArgc({ length: undefined, 0: 'a' }));
print('apply null argc=' + applyArgc({ length: null, 0: 'a' }));
print('apply -1 argc=' + applyArgc({ length: -1, 0: 'a' }));
print('apply 0.5 argc=' + applyArgc({ length: 0.5, 0: 'a' }));
print('apply -Infinity argc=' + applyArgc({ length: -Infinity, 0: 'a' }));
print('apply valueOfNaN argc=' +
    applyArgc({ length: { valueOf: function () { return NaN; } }, 0: 'a' }));
print('apply 2.9 list=' + applyList({ length: 2.9, 0: 'a', 1: 'b', 2: 'c' }));
print('apply "3" list=' + applyList({ length: '3', 0: 'a', 1: 'b', 2: 'c' }));
print('apply true list=' + applyList({ length: true, 0: 'a' }));
print('apply fast list=' + applyList([1, 2, 3]));
print('apply typed list=' + applyList(new Uint8Array([7, 8])));
print('apply arguments list=' + applyList((function () { return arguments; })(9, 8, 7)));

let applyGetterCount = 0;
applyArgc({ get length() { applyGetterCount++; return NaN; } });
print('apply getter count=' + applyGetterCount);
let applyValueOfCount = 0;
applyArgc({ length: { valueOf: function () { applyValueOfCount++; return NaN; } } });
print('apply valueOf count=' + applyValueOfCount);

test_end();
