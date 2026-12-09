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
 * @tc.name:datecase
 * @tc.desc:test date
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
var d1 = new Date("2023-02-19T11:13:48.132Z");
var d2 = new Date("Thu Nov 19 2020 20:18:18 GMT");
var d3 = new Date("Thu, 21 Nov 2023 13:23:26 GMT");
var d4 = new Date("2021-12-25 03:25:45.476Z");
var d5 = new Date("January 13,2016 22:19:35 GMT");

assert_true(d1.getTime() == 1676805228132);
assert_true(d1.getFullYear() == 2023);
assert_true(d1.getMonth() == 1);
assert_true(d1.getDate() == 19);

assert_true(d2.getTime() == 1605817098000);
assert_true(d2.getFullYear() == 2020);
assert_true(d3.getMonth() == 10);

assert_true(d3.getTime() == 1700573006000);
assert_true(d3.getFullYear() == 2023);
assert_true(d3.getMonth() == 10);
assert_true(d3.getDate() == 21);

assert_true(d4.getTime() == 1640402745476);
assert_true(d4.getFullYear() == 2021);
assert_true(d4.getMonth() == 11);
assert_true(d4.getDate() == 25);

assert_true(d5.getTime() == 1452723575000);
assert_true(d5.getFullYear() == 2016);
assert_true(d5.getMonth() == 0);

let d6 = new Date("Wed, 26-Jun-19 GMT")
assert_equal(d6.getTime(), 1561507200000)
let d7 = new Date("Wed, 26-Jun-2019 GMT")
assert_equal(d7.getTime(), 1561507200000)
let date8=new Date('Jun,19 12:03:45 GMT')
assert_equal(date8.getTime(), 992952225000)

let d9 = new Date('06/15/2023 02:30:45 AM')
assert_equal(d9.toString(), "Thu Jun 15 2023 02:30:45 GMT+0800")
let d10 = new Date('06/15/2023 15:30:45 AM')
assert_equal(d10.toString(), "Thu Jun 15 2023 15:30:45 GMT+0800")
let d11 = new Date('2023-05-20 03:45:30 PM')
assert_equal(d11.toString(), "Sat May 20 2023 15:45:30 GMT+0800")
let d12 = new Date('2023-05-20 15:45:30 PM')
assert_equal(d12.toString(), "Sat May 20 2023 15:45:30 GMT+0800")
let d13 = new Date('2023-05-20 PM 03:45:30')
assert_equal(d13.toString(), "Invalid Date")
let d14 = new Date('2023-05-20 03:45:PM30')
assert_equal(d14.toString(), "Invalid Date")
let d15 = new Date('PM 2023-05-20 03:45:30')
assert_equal(d15.toString(), "Sat May 20 2023 03:45:30 GMT+0800")
let d16 = new Date('PM2023-05-20 03:45:30')
assert_equal(d16.toString(), "Sat May 20 2023 03:45:30 GMT+0800")

assert_equal(new Date("1986-05-04 01:00").getTime(), 515523600000);
{
    let d1 = new Date(1949, 4, 1);
    let d2 = new Date(1947, 9, 31, 16);
    assert_equal(d1.getFullYear() + " " + d1.getMonth() + " " + d1.getDate() + " " + d1.getHours(), "1949 4 1 1");
    assert_equal(d2.getFullYear() + " " + d2.getMonth() + " " + d2.getDate() + " " + d2.getHours(), "1947 9 31 16");
}
assert_equal(new Date(1900, 0, 1).toString(), "Mon Jan 01 1900 00:00:00 GMT+0805");
assert_equal(new Date(-250, 1000, 10000).toString(), "Sat Sep 15 -0140 00:00:00 GMT+0805");
assert_equal(new Date(1942, 0, 31).toString(), "Sat Jan 31 1942 01:00:00 GMT+0900");
{
    let d1 = new Date('2019-03-09T07:20:20.666Z')
    assert_equal(d1.toString(), "Sat Mar 09 2019 15:20:20 GMT+0800")
    assert_equal(d1.getHours(), 15)
}

{
    let d0 = new Date("1970-01-01T00:00:00.000Z");
    let d1 = d0;
    d1.setMilliseconds(1773056119150);
    assert_equal(d1.toString(), "Mon Mar 09 2026 19:35:19 GMT+0800");
    let d2 = d0;
    d2.setSeconds(1773056119150);
    assert_equal(d2.toString(), "Thu Feb 06 58212 16:14:10 GMT+0800");
    let d3 = d0;
    d3.setMinutes(77305611915);
    assert_equal(d3.toString(), "Mon Feb 20 205195 09:15:10 GMT+0800");
    let d4 = d0;
    d4.setHours(3730561191);
    assert_equal(d4.toString(), "Invalid Date");
}
test_end();
