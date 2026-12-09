/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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
 * @tc.name:importJson
 * @tc.desc:test import Json
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
import data from "./1.json"
import "./override_2_json"
import compareEsm from "./2.json"
import { fun } from "./cjsImportJson";
import {a} from './moduleCircularCheck';
import {chinese} from './中文路径';
import lazy data4 from "./4.json"

assert_equal(data.name, "esmJsonFile");
assert_equal(compareEsm.name, "override cjsJsonFile");
fun();
assert_equal(a, "moduleCircularCheck");
assert_equal(chinese, "中文路径");
assert_equal(data4.name, "lazyJsonFile");
test_end();