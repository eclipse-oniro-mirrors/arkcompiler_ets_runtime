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

let global = null

function test(a: number) {
    // object with cycle reference
    let o = {x: a + 3, y: null, z: null}
    let p = {x: o, y: a + 2}
    let q = {x: p, y: a + 1}
    o.y = q
    let r = {x: a + 2, y: a};
    let s = {x: r, y: a + 1};
    o.z = s
    print("o.x:" + o.x + " p.y:" + p.y + " q.y:" + q.y + " r.x:" + r.x + " r.y:" + r.y + " s.y:" + s.y);
    let str = "hello"
    global = s; // escape
    isNaN(str)
    return o.x + q.y + p.y + r.x + s.y
}

print(ArkTools.isAOTCompiled(test))
print(test(2))