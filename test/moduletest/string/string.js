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
 * @tc.name:String
 * @tc.desc:test String
 * @tc.type: FUNC
 * @tc.require: issueI5NO8G
 */
trace("string".length);
trace("string"[3]);
trace("string".at(-1));

let tmp = '今天吃什么:告诉了会晤今天吃什么促“让今天吃什么下来好起来”今天吃今天吃什么于6月1日于北京今天吃什么面。大杂烩中国都五年来首位访华\
的今天吃什么王刚说,你吵的菜今天吃什么了赞不绝口,但是今天吃什么吃,他接到一个快递单号为#nsExpress3SF#123456789的包裹';
let flag = tmp;
let str1 = tmp.substring(0, 111) + ',,,,,,,,,,,,,,,,,,,,,,,' + tmp.substring(111 + 23);
let str2 = tmp.substring(0, 111) + 'nsExpress3SF#123456789的' + tmp.substring(111 + 23,111 + 24) + '需';
let str3 = tmp.substring(0, 111) + 'nsExpress3SF#123456789的' + tmp.substring(111 + 23);
trace((flag === str1).toString());
trace((flag === str2).toString());
trace((flag === str3).toString());

let utf81 = '12312463347659634287446568765344234356798653455678899865746435323456709876543679334675235523463756875153764736256\
235252537585734523759078945623465357867096834523523765868';
let utf82 = utf81.substring(0, 169) + '8';
let utf83 = utf81.substring(0, 169) + '0';
trace((utf81 === utf82).toString());
trace((utf81 === utf83).toString());

function foo(a) {
    return a;
}
try {
    for (let i = 0; i < 26; i++) {
        foo += foo;
    }
} catch (e) {
    trace(e.message);
}
let string1 = "fdjDJSAjkdfalDDGETG";
let string2 = string1.substring(1);
trace(str1.charAt());
trace(str2.charCodeAt());
trace(str1.substr(2, 4));
trace(string2.toLowerCase(2, 4));


let tmp1 = '今天吃什么:哈哈哈会晤美国phonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatform国务卿促“让今天吃什么下来好起来”今天吃今天吃什么于6月1日于北京今天吃什么面。大杂烩中国都五年来首位访华\
的今天吃什么王刚说,你吵的菜今天吃什么了赞不绝口,但是今天吃什么吃,他接到一个快递单号为#nsExpress3SF#123456789的包裹';
let flag1 = tmp1;
let str = tmp1.substring(13, 143);
let str4 = tmp1.substring(13, 26);
let str5 = "phonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatform";
let str6 = "phonePlatform";
var obj = {phonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatformphonePlatform: "wode",
phonePlatform: "wode1"};

trace(obj[str]);
trace(obj[str4]);
trace((str === str5).toString());
trace((str4 == str6).toString());

var s0 = String.fromCharCode();
var s1 = String.fromCharCode(65);
var s2 = String.fromCharCode(65, 66.678);
var s3 = String.fromCharCode(0x12014);
var s4 = String.fromCharCode(true);
trace(s0);
trace(s1);
trace(s2);
trace(s3);
trace(s4);

let name1 = 'testfiles就发(2).png';
let filename1 = name1.substring(0, 14);
let kk1 = filename1.toLowerCase();
trace(kk1);

let name2 = 'testfileswodetwwwpng';
let filename2 = name2.substring(0, 14);
let kk2 = filename2.toLowerCase();
trace(kk2);

var strA = name2 + name1;
for (let i = 0; i < 100; i++) {
strA.toLocaleString();
}
trace("true");

var a = "";
var b = a.split("");
var c = a.split("1");
trace(b.length);
trace(c.length);
var a1 = "123_352_42342_483297538927943872943_12i2";
var a2 = "12哈哈3尼352尼42好呀342_4832975389279你们43872943尼12i2";
var a3 = a2.substring(1);
var b1 = a1.split();
var c1 = a1.split("");
var d1 = a1.split(" ");
var e1 = a1.split("_");
var f1 = a1.split("_", 2);
var g1 = a2.split("尼", 3);
var r1 = a3.split("尼", 44);
var k1 = a3.split("尼", 0);
var k2 = a3.split("4", 5);
trace(b1);
trace(c1);
trace(d1);
trace(e1);
trace(f1);
trace(g1);
trace(r1);
trace(k1.length);
trace(k2);
try {
    var sym = Symbol();
    a2.split(sym, 0);
} catch (e) {
    trace(e.message);
}

var test1 = "fun123ctionManualChapter123Tip1_352_42342_483297538927943872943_12i2哈哈哈";
var test2 = test1.split("_");
var test3 = test2[0];
var test4 = "1111fun123ctionManualChapter123Tip1"
let pos = test4.indexOf(test3);
trace(pos);

Object.defineProperty(Array.prototype, "1", {
    value:37,
    writable:false,
});
var test5 = "123_wode2222222222222222_fast_哈哈哈";
var test6 = "123_wode2222222222222222_fast_hhh";
var test7 = test5.split("_");
var test8 = test6.split("_");
trace(test7);
trace(test8);

var test9 = "abc"
var test10 = new Number(4);
test10[Symbol.split] = RegExp.prototype[Symbol.split];
trace(test9.split(test10));
var test11 = test1.substring(0, 31);
var test12 = "1111fun123ctionManualChapter123Tip12222"
var test13 = test12.split(test11);
var test14 = test12.lastIndexOf(test11);
trace(test13);
trace(test14);

let s = "abaddbdc"
s.split("")
let split = s.split("")
split[0] = "0"
trace(split)
trace(s.split(""))
s.split("b")
split = s.split("b")
split[2] = 1
trace(split)
trace(s.split("b"))
s = "d的發的給的点点滴滴多"
s.split("的")
split = s.split("的")
split[2] = 1
trace(split)
trace(s.split("的"))

let newStr = new String("adcdcdccda")
newStr.split("d")
split = newStr.split("d")
split[0] = "0"
trace(split)
trace(newStr.split("d"))

var Tag = {
    t82 : "82"
}
var tag1 = "823".substring(0, 2)
var val = "val";
var m = new Map();
m.set(tag1, val);
m.forEach((a, b)=>{
  trace("Tag.t82 == b : " + " " + (Tag.t82 == b));
})

try {
  "123".padEnd(Math.pow(2, 40))
} catch (e) {
    trace(e)
}

trace("abc".startsWith("a", Infinity))
trace("abc".startsWith("a", -Infinity))
trace("abc".endsWith("c", Infinity))

const strings = [
    "ab\uD800",
    "ab\uD800c",
    "\uDFFFab",
    "c\uDFFFab",
    "abc",
    "ab\uD83D\uDE04c",
];

for (const str of strings) {
    trace(str.isWellFormed());
}

const strings2 = [
    "ab\uD800",
    "ab\uD800c",
    "\uDFFFab",
    "c\uDFFFab",
    "abc",
    "ab\uD83D\uDE04c",
];

for (const str of strings2) {
    trace(str.toWellFormed());
}

const text_str = "So we beat on, boats against the current, borne back ceaselessly into the past."
const search_str1 = "So we"
const search_str2 = "borne back"
trace(text_str.startsWith(search_str1));
trace(text_str.startsWith(search_str1, 10));
trace(text_str.startsWith(search_str2, 42));
trace(text_str.startsWith(search_str1, text_str.length - 1));
const text_str2 = "So we beat on, boats against the current," + " borne back ceaselessly into the past."
trace(text_str2.startsWith(search_str1));
trace(text_str2.startsWith(search_str1, 10));
trace(text_str2.startsWith(search_str2, 42));
trace(text_str2.startsWith(search_str1, text_str.length - 1));

const str7 = "测试"
const iter = str7[Symbol.iterator]();
trace(iter.next().value);
trace(iter.next().value);
trace(iter.next().done);
trace(iter.next().value);

const str_endsWith1 = 'this is a test for string endsWith!';
trace(str_endsWith1.endsWith('string', '25'));    // true
trace(str_endsWith1.endsWith('string', 25));      // true
trace(str_endsWith1.endsWith('endsWith!', 25));   // false
trace(str_endsWith1.endsWith('endsWith!'));       // true
trace(str_endsWith1.endsWith('endsWith!', -1));   // false
trace(str_endsWith1.endsWith('endsWith!', 100));  // true
trace(str_endsWith1.endsWith('string', 25.3));    // true

let arr = Array(14);
let tree_str = arr + 512;
tree_str.substring(0,arr.length);
trace("sub_string test success!");

const v0 = [3.0,-1.5053];
const v4 = v0.join();
trace(v4.startsWith(v4,v0))
let strFromCodePoint = String.fromCodePoint(49,50,51,0)
trace(strFromCodePoint);

{
    const v1 = [5.101952721978723,-1.2836190437943387,-1.1815850946332814e+308,2.220446049250313e-16,-680.5741773264597,0.8970365641701358,NaN];
    function f2(a3, a4, a5) {
        return BigInt64Array.bind();
    }

    const o8 = {
        "get": f2,
    };
    const v10 = new Proxy(v1, o8);
    try {
        ("n").search(v10)
    } catch (err) {
        trace(err);
    }
}

// startsWith 边界值测试
const textStr = "abcd"
const matchStr = "abcd"
const offset = 0

// case offset = 0, match true
class C3 {
    constructor() {
        let bb = textStr.startsWith(matchStr, offset);
        trace(bb); // true
    }
}

new C3();

// case offset = 1, match false
const offset1 = 1

class C4 {
    constructor() {
        let flag = textStr.startsWith(matchStr, offset1);
        trace(flag); // false
    }
}

new C4();

trace("abcd汉字".startsWith("abcd"));

{
    class C2 {
        constructor(a4) {
            a4(-3, parseFloat, ..."isFrozen");
        }
    }    

    try {
        new C2(new C2);
    } catch (err) {
        trace(err);
    }
}
let greeting = "          Hello World!          ";
let fooStr = "foo     ";
let barStr = "     bar";
let chinese = "          我，是一个中文句子    我前面有一些空格，我中间有一些空格。     我后面也有一些空格。          ";
// test for trimStart()
trace(greeting.trimStart());
trace(fooStr.trimStart());
trace(barStr.trimStart());
trace(chinese.trimStart());
// test for trimEnd()
trace(greeting.trimEnd());
trace(fooStr.trimEnd());
trace(barStr.trimEnd());
trace(chinese.trimEnd());
// test for trimLeft()
trace(greeting.trimLeft());
trace(fooStr.trimLeft());
trace(barStr.trimLeft());
trace(chinese.trimLeft());
// test for trimRight()
trace(greeting.trimRight());
trace(fooStr.trimRight());
trace(barStr.trimRight());
trace(chinese.trimRight());

// Test case for padStart()
let start_str = "abc";
trace(start_str.padStart(10, "123"));
trace(start_str.padStart(5.666, "123"));
trace(start_str.padStart(NaN, "123"));
trace(start_str.padStart(-Infinity, "123"));
trace(start_str.padStart(0, "123"));
trace(start_str.padStart(10, ""));

// test for padEnd()
trace("abc".padEnd(5, 'abc'));
trace('abc'.padEnd(undefined, 'def'));
trace('abc'.padEnd(null, 'def'));
trace('abc'.padEnd(NaN, 'def'));
trace('abc'.padEnd(-Infinity, 'def'));
trace('abc'.padEnd(0, 'def'));
trace('abc'.padEnd(-1, 'def'));
trace('abc'.padEnd(5, ''))

let arr1 = [0,0,0,0,0];
trace(arr1.toString("a"));
{
    function f(n) { return "cba".endsWith("a", n); }
    trace(f());
    trace(f(4294967296));
}

[
  ['a', 'b', 'c'],
  'abc',
  new Uint8Array([8, 9, 10])
].forEach((v) => {
    // Test the limit value.
    trace(v.at(-Infinity) == undefined);
});

const arr_at = new Uint8Array([8, 9, 10]);
ArkTools.arrayBufferDetach(arr_at.buffer);
try {
    arr_at.at(0);
} catch (e) {
    trace(e instanceof TypeError)
}

trace('trimStart' == String.prototype.trimLeft.name);
trace('trimEnd' == String.prototype.trimRight.name);

{
    const abc_str = "abc";
    const negativeHeapNumber = -1 * 2**32;
    const positiveHeapNumber = 2**32;
    trace(abc_str.substring(positiveHeapNumber))
    trace(abc_str.substring(negativeHeapNumber, positiveHeapNumber))
    trace(abc_str.substring(-abc_str.length, positiveHeapNumber))
    trace(abc_str.substring(0, positiveHeapNumber))
    trace(abc_str.substring(-2, positiveHeapNumber))
    trace(abc_str.substring(-1, positiveHeapNumber))
}

{
    const localestr = "island"
    trace(localestr.toLocaleUpperCase());
    trace(localestr.toLocaleUpperCase('TR'));
}

// Test empty string search an empty string(Array.tostring).
let indexOf = String.prototype.indexOf;
trace(0 == "".indexOf([]));

Object.defineProperty(RegExp,"name",{value:1});
RegExp.toString();
trace("native Func toString test Success!")


trace("================Test unroll char copy================");
let srcutf8 = "1234567812345678123456781234567812345678123456781234567812345678";  // bytes == 64
let srcutf16 = "一二三四五六七八一二三四五六七八一二三四五六七八一二三四五六七八"; // bytes == 64

trace(srcutf8.slice(0, 0)); // bytes == 0
trace(srcutf8.slice(64, 64)); // bytes == 0
trace(srcutf8.slice(0, 6)); // bytes < 8
trace(srcutf8.slice(0, 8)); // bytes == 8
trace(srcutf8.slice(0, 14)); // bytes < 16
trace(srcutf8.slice(0, 16)); // bytes == 16
trace(srcutf8.slice(0, 21)); // bytes > 16 && bytes % 16 != 0
trace(srcutf8.slice(0, 24)); // bytes == 3 * 8
trace(srcutf8.slice(0, 26)); // bytes > 16 && bytes % 16 > 8 && bytes % 8 > 0
trace(srcutf8.slice(0, 32)); // bytes == 2 * 16
trace(srcutf8.slice(0, 50)); // bytes > 16 && bytes % 16 != 0
trace(srcutf8.slice(0, 56)); // bytes == 7 * 8
trace(srcutf8.slice(0, 64)); // bytes == 4 * 16

trace(srcutf16.slice(0, 0)); // bytes == 0
trace(srcutf16.slice(32, 32)); // bytes == 0
trace(srcutf16.slice(0, 3)); // bytes < 8
trace(srcutf16.slice(0, 4)); // bytes == 8
trace(srcutf16.slice(0, 7)); // bytes < 16
trace(srcutf16.slice(0, 8)); // bytes == 16
trace(srcutf16.slice(0, 10)); // bytes > 16 && bytes % 16 != 0
trace(srcutf16.slice(0, 12)); // bytes == 3 * 8
trace(srcutf16.slice(0, 13)); // bytes > 16 && bytes % 16 > 8 && bytes % 8 > 0
trace(srcutf16.slice(0, 16)); // bytes == 2 * 16
trace(srcutf16.slice(0, 25)); // bytes > 16 && bytes % 16 != 0
trace(srcutf16.slice(0, 28)); // bytes == 7 * 8
trace(srcutf16.slice(0, 32)); // bytes == 4 * 16

var str11;
var result11;
var re11 = /[Cz]/;
var re12 = /([Cz])/;

function createHaystack() {
    let s = "abCdefgz";
    for (let i = 0; i < 3; i++) s += s;
    return s;
}

function SimpleSplit2() {
  result11 = str11.split(re11);
  if (result11.length != 17) {
      trace("fail!");
  }
}

function Function1Replace(re) {
  result11 = re[Symbol.replace](str11, String);
  if (result11 != "abCdefgzabCdefgzabCdefgzabCdefgzabCdefgzabCdefgzabCdefgzabCdefgz") {
      trace("fail!");
  }
}

str11 = createHaystack();

function SimpleMatch1() {
  result11 = str11.match(re11);
  if (result11[0] != 'C') {
      trace("fail!");
  }
}

for (let i = 0; i < 10; i++) {
    SimpleMatch1();
}

for (let i = 0; i < 10; i++) {
    SimpleSplit2();
}

for (let i = 0; i < 100; i++) {
    Function1Replace(re12);
}

{
    trace("");
    let str = "abcde";
    trace(str.lastIndexOf(""))
    trace(str.indexOf(""))
}

try {
    let concatStr = 'c';
    for (let i = 0; i < (0x3fffff0);i++) {
        concatStr += "AAAAA" + concatStr + "BBBBBBBB";
    }
} catch(e) {
    trace(e);
}


assert_trace([
  "6",
  "i",
  "g",
  "false",
  "false",
  "true",
  "true",
  "false",
  "Invalid string length",
  "\u4eca",
  "20170",
  "\u5403\u4ec0\u4e48:",
  "djdjsajkdfalddgetg",
  "wode",
  "wode1",
  "true",
  "true",
  "",
  "A",
  "AB",
  "\u2014",
  "\u0001",
  "testfiles\u5c31\u53d1(2)",
  "testfileswodet",
  "true",
  "0",
  "1",
  "123_352_42342_483297538927943872943_12i2",
  "1,2,3,_,3,5,2,_,4,2,3,4,2,_,4,8,3,2,9,7,5,3,8,9,2,7,9,4,3,8,7,2,9,4,3,_,1,2,i,2",
  "123_352_42342_483297538927943872943_12i2",
  "123,352,42342,483297538927943872943,12i2",
  "123,352",
  "12\u54c8\u54c83,352,42\u597d\u5440342_4832975389279\u4f60\u4eec43872943",
  "2\u54c8\u54c83,352,42\u597d\u5440342_4832975389279\u4f60\u4eec43872943,12i2",
  "0",
  "2\u54c8\u54c83\u5c3c352\u5c3c,2\u597d\u54403,2_,832975389279\u4f60\u4eec,38729",
  "Cannot convert a illegal value to a String",
  "4",
  "123,wode2222222222222222,fast,\u54c8\u54c8\u54c8",
  "123,wode2222222222222222,fast,hhh",
  "abc",
  "1111,2222",
  "4",
  "0,b,a,d,d,b,d,c",
  "a,b,a,d,d,b,d,c",
  "a,add,1",
  "a,add,dc",
  "d,\u767c,1,\u70b9\u70b9\u6ef4\u6ef4\u591a",
  "d,\u767c,\u7d66,\u70b9\u70b9\u6ef4\u6ef4\u591a",
  "0,c,c,cc,a",
  "a,c,c,cc,a",
  "Tag.t82 == b :  true",
  "RangeError: Invalid string length",
  "false",
  "true",
  "true",
  "false",
  "false",
  "false",
  "false",
  "true",
  "true",
  "ab\ufffd",
  "ab\ufffdc",
  "\ufffdab",
  "c\ufffdab",
  "abc",
  "ab\ud83d\ude04c",
  "true",
  "false",
  "true",
  "false",
  "true",
  "false",
  "true",
  "false",
  "\u6d4b",
  "\u8bd5",
  "true",
  "undefined",
  "true",
  "true",
  "false",
  "true",
  "false",
  "true",
  "true",
  "sub_string test success!",
  "true",
  "123",
  "TypeError: The NewTarget is undefined.",
  "true",
  "false",
  "true",
  "TypeError: cannot Callspread",
  "Hello World!          ",
  "foo     ",
  "bar",
  "\u6211\uff0c\u662f\u4e00\u4e2a\u4e2d\u6587\u53e5\u5b50    \u6211\u524d\u9762\u6709\u4e00\u4e9b\u7a7a\u683c\uff0c\u6211\u4e2d\u95f4\u6709\u4e00\u4e9b\u7a7a\u683c\u3002     \u6211\u540e\u9762\u4e5f\u6709\u4e00\u4e9b\u7a7a\u683c\u3002          ",
  "          Hello World!",
  "foo",
  "     bar",
  "          \u6211\uff0c\u662f\u4e00\u4e2a\u4e2d\u6587\u53e5\u5b50    \u6211\u524d\u9762\u6709\u4e00\u4e9b\u7a7a\u683c\uff0c\u6211\u4e2d\u95f4\u6709\u4e00\u4e9b\u7a7a\u683c\u3002     \u6211\u540e\u9762\u4e5f\u6709\u4e00\u4e9b\u7a7a\u683c\u3002",
  "Hello World!          ",
  "foo     ",
  "bar",
  "\u6211\uff0c\u662f\u4e00\u4e2a\u4e2d\u6587\u53e5\u5b50    \u6211\u524d\u9762\u6709\u4e00\u4e9b\u7a7a\u683c\uff0c\u6211\u4e2d\u95f4\u6709\u4e00\u4e9b\u7a7a\u683c\u3002     \u6211\u540e\u9762\u4e5f\u6709\u4e00\u4e9b\u7a7a\u683c\u3002          ",
  "          Hello World!",
  "foo",
  "     bar",
  "          \u6211\uff0c\u662f\u4e00\u4e2a\u4e2d\u6587\u53e5\u5b50    \u6211\u524d\u9762\u6709\u4e00\u4e9b\u7a7a\u683c\uff0c\u6211\u4e2d\u95f4\u6709\u4e00\u4e9b\u7a7a\u683c\u3002     \u6211\u540e\u9762\u4e5f\u6709\u4e00\u4e9b\u7a7a\u683c\u3002",
  "1231231abc",
  "12abc",
  "abc",
  "abc",
  "abc",
  "abc",
  "abcab",
  "abc",
  "abc",
  "abc",
  "abc",
  "abc",
  "abc",
  "abc",
  "0,0,0,0,0",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "true",
  "",
  "abc",
  "abc",
  "abc",
  "abc",
  "abc",
  "ISLAND",
  "\u0130SLAND",
  "true",
  "native Func toString test Success!",
  "================Test unroll char copy================",
  "",
  "",
  "123456",
  "12345678",
  "12345678123456",
  "1234567812345678",
  "123456781234567812345",
  "123456781234567812345678",
  "12345678123456781234567812",
  "12345678123456781234567812345678",
  "12345678123456781234567812345678123456781234567812",
  "12345678123456781234567812345678123456781234567812345678",
  "1234567812345678123456781234567812345678123456781234567812345678",
  "",
  "",
  "\u4e00\u4e8c\u4e09",
  "\u4e00\u4e8c\u4e09\u56db",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db",
  "\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b\u4e00\u4e8c\u4e09\u56db\u4e94\u516d\u4e03\u516b",
  "",
  "5",
  "0",
  "RangeError: Invalid string length",
]);
test_end();
