/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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
 * @tc.name:container
 * @tc.desc:test container
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
import {arraylistRes} from './container_arraylist'
import {bufferRes} from './container_buffer'
import {dequeRes} from './container_deque'
import {hashmapRes} from './container_hashmap'
import {hashsetRes} from './container_hashset'
import {lightweightmapRes} from './container_lightweightmap'
import {lightweightsetRes} from './container_lightweightset'
import {linked_listRes} from './container_linked_list'
import {listRes} from './container_list'
import {plainarrayRes} from './container_plainarray'
import {queueRes} from './container_queue'
import {stackRes} from './container_stack'
import {treemapRes} from './container_treemap'
import {treesetRes} from './container_treeset'
import {vectorRes} from './container_vector'
trace(arraylistRes);
trace(bufferRes);
trace(dequeRes);
trace(hashmapRes);
trace(hashsetRes);
trace(lightweightmapRes);
trace(lightweightsetRes);
trace(linked_listRes);
trace(listRes);
trace(plainarrayRes);
trace(queueRes);
trace(stackRes);
trace(treemapRes);
trace(treesetRes);
trace(vectorRes);
var string = "container test end"
trace(string);

assert_trace([
  "true",
  "BusinessError: Container is empty",
  "BusinessError: Container is empty",
  "BusinessError: The forEach method cannot be bound",
  "{}",
  "BusinessError: Container is empty",
  "0",
  "BusinessError: The forEach method cannot be bound",
  "BusinessError: The forEach method cannot be bound",
  "BusinessError: The forEach method cannot be bound",
  "BusinessError: Container is empty",
  "0",
  "BusinessError: The forEach method cannot be bound",
  "BusinessError: Container is empty",
  "0",
  "6",
  "BusinessError: Container is empty",
  "BusinessError: Container is empty",
  "BusinessError: The forEach method cannot be bound",
  "BusinessError: Container is empty",
  "BusinessError: Container is empty",
  "100",
  "TreeSet is not defined",
  "226,195,156,20",
  "Test ArrayList",
  "Test Buffer done",
  "Test Deque done",
  "Test hashmap done",
  "Test hashset done",
  "Test LightWeightMap done",
  "Test LightWeightSet done",
  "Test LinkedList done",
  "Test List done",
  "Test PlainArray done",
  "Test Queue done",
  "Test Stack done",
  "Test TreeMap done",
  "Test TreeSet done",
  "Test Vector done",
  "container test end",
]);
test_end();
