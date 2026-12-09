/*
 * Copyright (c) 2023 Shenzhen Kaihong Digital Industry Development Co., Ltd.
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
 * @tc.name:regexpflagd
 * @tc.desc:test Regexp d flag
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
var regexpNames = /姓氏：(?<first>.+)，名字：(?<last>.+)/gmd;
var users = `姓氏：李，名字：雷\n姓氏：韩，名字：梅梅`;
var result = regexpNames.exec(users);
assert_true(regexpNames.hasIndices);
assert_equal(regexpNames.flags, "dgm");
assert_equal(result.indices[0].join(","), "0,9");
assert_equal(result.indices[1].join(","), "3,4");
assert_equal(result.indices[2].join(","), "8,9");
assert_equal(result.indices.groups.first.join(","), "3,4");
assert_equal(result.indices.groups.last.join(","), "8,9");
assert_equal(result.groups.first, "李");
assert_equal(result.groups.last, "雷");

result = regexpNames.exec(users);
assert_equal(result.indices[0].join(","), "10,20");
assert_equal(result.indices[1].join(","), "13,14");
assert_equal(result.indices[2].join(","), "18,20");
assert_equal(result.indices.groups.first.join(","), "13,14");
assert_equal(result.indices.groups.last.join(","), "18,20");
assert_equal(result.groups.first, "韩");
assert_equal(result.groups.last, "梅梅");

var result2 = "bπb".match(/(π)/du).indices;
assert_equal(result2[0].join(","), "1,2");
assert_equal(result2[1].join(","), "1,2");
assert_equal(result2.groups, undefined);

var regexpFlags = new RegExp("", "dgimsuy").flags;
assert_equal(regexpFlags, "dgimsuy");
test_end();
