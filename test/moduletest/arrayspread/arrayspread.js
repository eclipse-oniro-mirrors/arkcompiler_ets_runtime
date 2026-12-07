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
 * @tc.name:async
 * @tc.desc:test array spread
 * @tc.type: FUNC
 * @tc.require: issues/I8J3HT
 */

var a = [, 2];
assert_equal("" + ([...a]), ",2");
assert_true([...a].hasOwnProperty(0));
function foo0() { return arguments.hasOwnProperty(0); }
assert_true(foo0(...a));
a.__proto__.push(2);
assert_equal("" + ([...a]), "2,2");
a.__proto__.pop()

//  ========================normal tests========================
trace("\n=== Basic Spread Tests ===");
var arr1 = [1, 2, 3];
assert_equal("" + ([...arr1]), "1,2,3");
assert_equal("" + ([...arr1].length), "3");
assert_equal("" + ([...arr1][0]), "1");
assert_equal("" + ([...arr1][2]), "3");

// Spread with empty array
trace("\n=== Empty Array Spread ===");
var empty = [];
assert_equal("" + ([...empty]), "");
assert_equal("" + ([...empty].length), "0");
let spreadEmptyArr = [1, ...new Array(3), 1];
assert_equal("" + (JSON.stringify(spreadEmptyArr)), "[1,null,null,null,1]");

// Spread with single element
trace("\n=== Single Element Spread ===");
var single = [42];
assert_equal("" + ([...single]), "42");
assert_equal("" + ([...single][0]), "42");

// Spread with undefined and null
trace("\n=== Undefined and Null Spread ===");
var withUndefined = [1, undefined, 3];
assert_equal("" + ([...withUndefined]), "1,,3");
assert_equal("" + ([...withUndefined].length), "3");
assert_equal("" + ([...withUndefined][1]), "undefined");

var withNull = [1, null, 3];
assert_equal("" + ([...withNull]), "1,,3");
assert_equal("" + ([...withNull][1]), "null");

// Spread with mixed types
trace("\n=== Mixed Types Spread ===");
var mixed = [1, 'string', true, null, undefined, 3.14];
assert_equal("" + ([...mixed]), "1,string,true,,,3.14");
assert_equal("" + ([...mixed].length), "6");
assert_equal("" + ([...mixed][1]), "string");
assert_true([...mixed][2]);
assert_equal("" + ([...mixed][4]), "undefined");

// Nested array spread
trace("\n=== Nested Array Spread ===");
var nested = [[1, 2], [3, 4]];
assert_equal("" + ([...nested]), "1,2,3,4");
assert_equal("" + ([...nested][0]), "1,2");
assert_equal("" + ([...nested][1]), "3,4");

var flat = [1, 2, 3];
var nested2 = [0, ...flat, 4];
assert_equal("" + (nested2), "0,1,2,3,4");
assert_equal("" + (nested2.length), "5");
assert_equal("" + (nested2[0]), "0");
assert_equal("" + (nested2[3]), "3");

// Multiple spread in one array
trace("\n=== Multiple Spread ===");
var arr2 = [5, 6];
var arr3 = [7, 8];
var combined = [...arr1, ...arr2, ...arr3];
assert_equal("" + (combined), "1,2,3,5,6,7,8");
assert_equal("" + (combined.length), "7");
assert_equal("" + (combined[4]), "6");
assert_equal("" + (combined[6]), "8");

// Spread with literals
trace("\n=== Spread with Literals ===");
var withLiterals = [0, ...arr1, 4, 5];
assert_equal("" + (withLiterals), "0,1,2,3,4,5");
assert_equal("" + (withLiterals.length), "6");

// Spread string
trace("\n=== String Spread ===");
var str = "hello";
assert_equal("" + ([...str]), "h,e,l,l,o");
assert_equal("" + ([...str].length), "5");
assert_equal("" + ([...str][0]), "h");
assert_equal("" + ([...str][4]), "o");

var emptyStr = "";
assert_equal("" + ([...emptyStr]), "");
assert_equal("" + ([...emptyStr].length), "0");

// Spread with array-like objects (arguments)
trace("\n=== Array-like Spread ===");
function testArgs() {
    assert_equal("" + ([...arguments]), "1,2,3,4");
    assert_equal("" + ([...arguments].length), "4");
}
testArgs(1, 2, 3, 4);

// Spread in function calls
trace("\n=== Spread in Function Calls ===");
function sum(a, b, c) {
    return a + b + c;
}
var nums = [1, 2, 3];
assert_equal("" + (sum(...nums)), "6");
assert_equal("" + (sum(...[10, 20, 30])), "60");

function max() {
    var maxVal = arguments[0];
    for (var i = 1; i < arguments.length; i++) {
        if (arguments[i] > maxVal) {
            maxVal = arguments[i];
        }
    }
    return maxVal;
}
assert_equal("" + (max(...[1, 5, 3, 9, 2])), "9");
assert_equal("" + (max(...[100, 50, 75])), "100");

// Spread with Math methods
trace("\n=== Spread with Math ===");
assert_equal("" + (Math.max(...[1, 5, 3, 9, 2])), "9");
assert_equal("" + (Math.min(...[1, 5, 3, 9, 2])), "1");

// Spread creating new array vs reference
trace("\n=== Spread Creates New Array ===");
var original = [1, 2, 3];
var copied = [...original];
assert_equal("" + (copied), "1,2,3");
copied[0] = 99;
assert_equal("" + (original), "1,2,3");
assert_equal("" + (copied), "99,2,3");

// Spread with holes
trace("\n=== Spread with Holes ===");
var withHoles = [1, , , 4];
assert_equal("" + ([...withHoles]), "1,,,4");
assert_equal("" + ([...withHoles].length), "4");
assert_true([...withHoles].hasOwnProperty(1));
assert_true([...withHoles].hasOwnProperty(2));

// Spread with push
trace("\n=== Spread with Push ===");
var base = [1, 2];
var toAdd = [3, 4];
base.push(...toAdd);
assert_equal("" + (base), "1,2,3,4");
assert_equal("" + (base.length), "4");

// Spread with unshift
trace("\n=== Spread with Unshift ===");
var base2 = [3, 4];
var toAdd2 = [1, 2];
base2.unshift(...toAdd2);
assert_equal("" + (base2), "1,2,3,4");
assert_equal("" + (base2.length), "4");

// Spread large arrays
trace("\n=== Large Array Spread ===");
var large = [];
for (var i = 0; i < 100; i++) {
    large.push(i);
}
var spreadLarge = [...large];
assert_equal("" + (spreadLarge.length), "100");
assert_equal("" + (spreadLarge[0]), "0");
assert_equal("" + (spreadLarge[50]), "50");
assert_equal("" + (spreadLarge[99]), "99");

// Spread with array methods
trace("\n=== Spread with Array Methods ===");
var mapArr = [1, 2, 3, 4];
var doubled = [...mapArr].map(x => x * 2);
assert_equal("" + (doubled), "2,4,6,8");
assert_equal("" + (doubled.length), "4");

var filtered = [...mapArr].filter(x => x > 2);
assert_equal("" + (filtered), "3,4");
assert_equal("" + (filtered.length), "2");

// Spread in array destructuring
trace("\n=== Spread in Destructuring ===");
var source = [1, 2, 3, 4, 5];
var [first, second, ...rest] = source;
assert_equal("" + (first), "1");
assert_equal("" + (second), "2");
assert_equal("" + (rest), "3,4,5");
assert_equal("" + (rest.length), "3");

// Spread with concat-like behavior
trace("\n=== Spread Concat ===");
var part1 = [1, 2];
var part2 = [3, 4];
var part3 = [5, 6];
var concatSpread = [...part1, ...part2, ...part3];
assert_equal("" + (concatSpread), "1,2,3,4,5,6");
assert_equal("" + (concatSpread.length), "6");

// Spread with boolean values
trace("\n=== Boolean Spread ===");
var boolArr = [true, false, true];
assert_equal("" + ([...boolArr]), "true,false,true");
assert_true([...boolArr][0]);
assert_true(!([...boolArr][1]));

// Spread with negative numbers
trace("\n=== Negative Numbers Spread ===");
var negArr = [-1, -2, -3];
assert_equal("" + ([...negArr]), "-1,-2,-3");
assert_equal("" + ([...negArr][0]), "-1");

// Spread with zero
trace("\n=== Zero Spread ===");
var zeroArr = [0, 0, 0];
assert_equal("" + ([...zeroArr]), "0,0,0");
assert_equal("" + ([...zeroArr][0]), "0");

// Spread with floating point
trace("\n=== Float Spread ===");
var floatArr = [1.1, 2.2, 3.3];
assert_equal("" + ([...floatArr]), "1.1,2.2,3.3");
assert_equal("" + ([...floatArr][0]), "1.1");

// Spread with objects (if supported)
trace("\n=== Object Spread ===");
var objArr = [{a: 1}, {b: 2}];
assert_equal("" + ([...objArr]), "[object Object],[object Object]");
assert_equal("" + ([...objArr][0]), "[object Object]");

// Spread with regex
trace("\n=== Regex Spread ===");
var regexArr = [/test/g, /pattern/i];
assert_equal("" + ([...regexArr]), "/test/g,/pattern/i");
assert_equal("" + ([...regexArr][0]), "/test/g");

// Spread empty multiple times
trace("\n=== Multiple Empty Spread ===");
var empty1 = [];
var empty2 = [];
var emptyCombined = [...empty1, ...empty2];
assert_equal("" + (emptyCombined), "");
assert_equal("" + (emptyCombined.length), "0");

// Spread with array containing arrays
trace("\n=== Array of Arrays Spread ===");
var arrayOfArrays = [[1], [2], [3]];
assert_equal("" + ([...arrayOfArrays]), "1,2,3");
assert_equal("" + ([...arrayOfArrays][0]), "1");
assert_equal("" + ([...arrayOfArrays][0][0]), "1");

// Spread preserving non-enumerable properties test
trace("\n=== Spread Properties ===");
var arrWithProps = [1, 2, 3];
arrWithProps.custom = 'property';
var spreadArr = [...arrWithProps];
assert_equal("" + (spreadArr), "1,2,3");
assert_equal("" + (spreadArr.custom), "undefined");

// Spread with very long string
trace("\n=== Long String Spread ===");
var longStr = "abcdefghijklmnopqrstuvwxyz";
assert_equal("" + ([...longStr]), "a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p,q,r,s,t,u,v,w,x,y,z");
assert_equal("" + ([...longStr].length), "26");

// Spread with NaN and Infinity
trace("\n=== Special Numbers Spread ===");
var specialNums = [NaN, Infinity, -Infinity, 0];
assert_equal("" + ([...specialNums]), "NaN,Infinity,-Infinity,0");
assert_true(!([...specialNums][0] === NaN));
assert_equal("" + ([...specialNums][1]), "Infinity");

// Spread duplicate values
trace("\n=== Duplicate Values Spread ===");
var dupArr = [1, 2, 2, 3, 3, 3];
assert_equal("" + ([...dupArr]), "1,2,2,3,3,3");
assert_equal("" + ([...dupArr].length), "6");

// Spread modifying original shouldn't affect spread result
trace("\n=== Spread Independence ===");
var originalArr = [1, 2, 3];
var spreadResult = [...originalArr];
originalArr.push(4);
assert_equal("" + (originalArr), "1,2,3,4");
assert_equal("" + (spreadResult), "1,2,3");

// Spread in array constructor context
trace("\n=== Spread in Array Context ===");
var baseArr = [1, 2];
var extended = [0, ...baseArr, 3, 4];
assert_equal("" + (extended), "0,1,2,3,4");
assert_equal("" + (extended.length), "5");

// Spread with undefined elements
trace("\n=== Explicit Undefined Spread ===");
var undefExplicit = [undefined, undefined];
assert_equal("" + ([...undefExplicit]), ",");
assert_equal("" + ([...undefExplicit].length), "2");
assert_equal("" + ([...undefExplicit][0]), "undefined");

// Spread with array containing only one undefined
trace("\n=== Single Undefined Spread ===");
var singleUndef = [undefined];
assert_equal("" + ([...singleUndef]), "");
assert_equal("" + ([...singleUndef].length), "1");

// Spread after modifications
trace("\n=== Spread After Modification ===");
var modArr = [1];
modArr.push(2);
modArr.push(3);
assert_equal("" + ([...modArr]), "1,2,3");
assert_equal("" + ([...modArr].length), "3");

// Spread with sparse array
trace("\n=== Sparse Array Spread ===");
var sparse = new Array(5);
sparse[0] = 1;
sparse[4] = 5;
assert_equal("" + ([...sparse]), "1,,,,5");
assert_equal("" + ([...sparse].length), "5");
assert_true([...sparse].hasOwnProperty(1));
assert_true([...sparse].hasOwnProperty(2));

// Spread in return statement
trace("\n=== Spread in Return ===");
function returnSpread() {
    var arr = [1, 2, 3];
    return [...arr];
}
assert_equal("" + (returnSpread()), "1,2,3");

// Spread with different number types
trace("\n=== Different Number Types ===");
var numTypes = [1, 1.5, -10, 0, 0.0, -0];
assert_equal("" + ([...numTypes]), "1,1.5,-10,0,0,0");
assert_equal("" + ([...numTypes].length), "6");

// Spread with array containing whitespace string
trace("\n=== Whitespace String Spread ===");
var wsArr = [' ', '\t', '\n'];
assert_equal("" + ([...wsArr]), " ,\t,\n");
assert_equal("" + ([...wsArr].length), "3");
assert_equal("" + ([...wsArr][0]), " ");

// Spread concatenation behavior
trace("\n=== Spread Concatenation ===");
var a1 = [1, 2];
var a2 = [3, 4];
var a3 = [...a1, ...a2];
assert_equal("" + (a3), "1,2,3,4");
assert_true(a3[0] === 1);
assert_true(a3[3] === 4);

// Spread order preservation
trace("\n=== Order Preservation ===");
var ordered = [5, 4, 3, 2, 1];
assert_equal("" + ([...ordered]), "5,4,3,2,1");
assert_equal("" + ([...ordered][0]), "5");
assert_equal("" + ([...ordered][4]), "1");

// Spread with array containing boolean and null
trace("\n=== Boolean Null Spread ===");
var bnArr = [true, false, null, undefined];
assert_equal("" + ([...bnArr]), "true,false,,");
assert_equal("" + ([...bnArr].length), "4");
assert_equal("" + ([...bnArr][2]), "null");

// Spread with trailing comma
trace("\n=== Trailing Comma Spread ===");
var trailing = [1, 2, 3,];
assert_equal("" + ([...trailing]), "1,2,3");
assert_equal("" + ([...trailing].length), "3");

// Spread with array methods chain
trace("\n=== Spread with Methods Chain ===");
var chainArr = [1, 2, 3, 4, 5];
var result1 = [...chainArr].map(x => x * 2).filter(x => x > 4);
assert_equal("" + (result1), "6,8,10");
assert_equal("" + (result1.length), "3");

// Spread in conditional context
trace("\n=== Conditional Spread ===");
var cond = true;
var arrA = [1, 2];
var arrB = [3, 4];
var conditional = cond ? [...arrA] : [...arrB];
assert_equal("" + (conditional), "1,2");
assert_equal("" + (conditional.length), "2");

// Spread with array iteration
trace("\n=== Spread Iteration ===");
var iterArr = [10, 20, 30];
var spreadIter = [...iterArr];
for (var i = 0; i < spreadIter.length; i++) {
    if (i === 0 || i === spreadIter.length - 1) {
        trace(spreadIter[i]);
    }
}

// Spread with slice-like behavior
trace("\n=== Spread Slice ===");
var fullArr = [1, 2, 3, 4, 5];
var firstTwo = [...fullArr.slice(0, 2)];
var lastTwo = [...fullArr.slice(3)];
assert_equal("" + (firstTwo), "1,2");
assert_equal("" + (lastTwo), "4,5");

// Spread type coercion
trace("\n=== Type Coercion Spread ===");
var strNum = "123";
var numSpread = [...strNum];
assert_equal("" + (numSpread), "1,2,3");
assert_equal("" + (typeof numSpread[0]), "string");

// Spread with array containing expressions
trace("\n=== Expression Spread ===");
var x = 10;
var y = 20;
var exprArr = [x + y, x * y, x - y];
assert_equal("" + ([...exprArr]), "30,200,-10");
assert_equal("" + ([...exprArr][0]), "30");

// Spread with empty-like values
trace("\n=== Empty-like Spread ===");
var emptyLike = [0, "", false, null, undefined];
assert_equal("" + ([...emptyLike]), "0,,false,,");
assert_equal("" + ([...emptyLike].length), "5");

// Spread cloning depth
trace("\n=== Shallow Clone ===");
var originalDeep = [[1], [2], [3]];
var cloned = [...originalDeep];
cloned[0][0] = 99;
assert_equal("" + (originalDeep[0][0]), "99");
assert_equal("" + (cloned[0][0]), "99");

// Spread with array length property
trace("\n=== Spread Length ===");
var lenTest = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10];
trace([...lenTest].length);
trace("" + [...lenTest + " " + 11].length);

// Spread in various positions
trace("\n=== Spread Positions ===");
var start = [1, 2];
var middle = [3, 4];
var end = [5, 6];
var allPositions = [...start, ...middle, ...end];
assert_equal("" + (allPositions), "1,2,3,4,5,6");
assert_equal("" + (allPositions.length), "6");

// Spread with array containing only one element repeated
trace("\n=== Repeated Element Spread ===");
var repeated = [1, 1, 1, 1];
assert_equal("" + ([...repeated]), "1,1,1,1");
assert_equal("" + ([...repeated].length), "4");

// Spread with reversed array
trace("\n=== Reversed Spread ===");
var normal = [1, 2, 3];
var reversed = normal.reverse();
assert_equal("" + ([...reversed]), "3,2,1");

// Spread with sorted array
trace("\n=== Sorted Spread ===");
var unsorted = [3, 1, 2];
unsorted.sort();
assert_equal("" + ([...unsorted]), "1,2,3");

// Spread with join behavior
trace("\n=== Spread Join ===");
var toJoin = ['a', 'b', 'c'];
var spreadJoin = [...toJoin].join('-');
assert_equal("" + (spreadJoin), "a-b-c");

// Spread with indexed access
trace("\n=== Indexed Access ===");
var idxArr = [100, 200, 300];
var spreadIdx = [...idxArr];
assert_equal("" + (spreadIdx[0]), "100");
assert_equal("" + (spreadIdx[1]), "200");
assert_equal("" + (spreadIdx[2]), "300");

// Spread with array containing truthy/falsy values
trace("\n=== Truthy/Falsy Spread ===");
var tfArr = [1, 0, "hello", "", {}, []];
assert_equal("" + ([...tfArr]), "1,0,hello,,[object Object],");
assert_equal("" + ([...tfArr].length), "6");

// Spread prototype chain
trace("\n=== Prototype Chain Spread ===");
var protoArr = [1, 2, 3];
Array.prototype.customProp = 'custom';
var spreadProto = [...protoArr];
assert_true(!(spreadProto.hasOwnProperty('customProp')));

// Spread with constructor
trace("\n=== Constructor Spread ===");
var arr = [1, 2, 3];
assert_true(arr.constructor === Array);
assert_true([...arr].constructor === Array);

// Spread with toString
trace("\n=== Spread ToString ===");
var toStrArr = [1, 2, 3];
assert_equal("" + ([...toStrArr].toString()), "1,2,3");

// Spread with valueOf
trace("\n=== Spread ValueOf ===");
var valArr = [1, 2, 3];
assert_equal("" + ([...valArr].valueOf()), "1,2,3");

// Spread with isArray
trace("\n=== IsArray Spread ===");
var isArrTest = [1, 2, 3];
assert_true(Array.isArray([...isArrTest]));

// Spread with instanceof
trace("\n=== Instanceof Spread ===");
var instArr = [1, 2, 3];
assert_true([...instArr] instanceof Array);

// Spread final tests
trace("\n=== Final Spread Tests ===");
var finalArr = [1, 2, 3];
var finalSpread = [...finalArr, 4, 5, 6];
assert_equal("" + (finalSpread), "1,2,3,4,5,6");
assert_equal("" + (finalSpread.length), "6");
assert_equal("" + (finalSpread[finalSpread.length - 1]), "6");

trace("\n=== Primitive Spread Tests ===");
// string spread with array
try {
    let arr = ["Hello", " ", "World", "!"];
    "ArkTS ".concat(...arr);
    trace("success");
} catch (e) {
    trace("" + "Error:" + " " + e);
}

// number spread with array
try {
    let number = 123;
    number.toFixed(...[2]);
    trace("success");
} catch (e) {
    trace("" + "Error:" + " " + e);
}

// bigint spread with array
try {
    let bigInt = 1234n;
    bigInt.toString(...[]);
    trace("success");
} catch (e) {
    trace("" + "Error:" + " " + e);
}

// boolean spread with array
try {
    let bool = true;
    bool.toString(...[]);
    trace("success");
} catch (e) {
    trace("" + "Error:" + " " + e);
}

// symbol spread with array
try {
    let symbol = Symbol("test");
    symbol.toString(...[]);
    trace("success");
} catch (e) {
    trace("" + "Error:" + " " + e);
}
assert_trace([
  "\n=== Basic Spread Tests ===",
  "\n=== Empty Array Spread ===",
  "\n=== Single Element Spread ===",
  "\n=== Undefined and Null Spread ===",
  "\n=== Mixed Types Spread ===",
  "\n=== Nested Array Spread ===",
  "\n=== Multiple Spread ===",
  "\n=== Spread with Literals ===",
  "\n=== String Spread ===",
  "\n=== Array-like Spread ===",
  "\n=== Spread in Function Calls ===",
  "\n=== Spread with Math ===",
  "\n=== Spread Creates New Array ===",
  "\n=== Spread with Holes ===",
  "\n=== Spread with Push ===",
  "\n=== Spread with Unshift ===",
  "\n=== Large Array Spread ===",
  "\n=== Spread with Array Methods ===",
  "\n=== Spread in Destructuring ===",
  "\n=== Spread Concat ===",
  "\n=== Boolean Spread ===",
  "\n=== Negative Numbers Spread ===",
  "\n=== Zero Spread ===",
  "\n=== Float Spread ===",
  "\n=== Object Spread ===",
  "\n=== Regex Spread ===",
  "\n=== Multiple Empty Spread ===",
  "\n=== Array of Arrays Spread ===",
  "\n=== Spread Properties ===",
  "\n=== Long String Spread ===",
  "\n=== Special Numbers Spread ===",
  "\n=== Duplicate Values Spread ===",
  "\n=== Spread Independence ===",
  "\n=== Spread in Array Context ===",
  "\n=== Explicit Undefined Spread ===",
  "\n=== Single Undefined Spread ===",
  "\n=== Spread After Modification ===",
  "\n=== Sparse Array Spread ===",
  "\n=== Spread in Return ===",
  "\n=== Different Number Types ===",
  "\n=== Whitespace String Spread ===",
  "\n=== Spread Concatenation ===",
  "\n=== Order Preservation ===",
  "\n=== Boolean Null Spread ===",
  "\n=== Trailing Comma Spread ===",
  "\n=== Spread with Methods Chain ===",
  "\n=== Conditional Spread ===",
  "\n=== Spread Iteration ===",
  "10",
  "30",
  "\n=== Spread Slice ===",
  "\n=== Type Coercion Spread ===",
  "\n=== Expression Spread ===",
  "\n=== Empty-like Spread ===",
  "\n=== Shallow Clone ===",
  "\n=== Spread Length ===",
  "10",
  "23",
  "\n=== Spread Positions ===",
  "\n=== Repeated Element Spread ===",
  "\n=== Reversed Spread ===",
  "\n=== Sorted Spread ===",
  "\n=== Spread Join ===",
  "\n=== Indexed Access ===",
  "\n=== Truthy/Falsy Spread ===",
  "\n=== Prototype Chain Spread ===",
  "\n=== Constructor Spread ===",
  "\n=== Spread ToString ===",
  "\n=== Spread ValueOf ===",
  "\n=== IsArray Spread ===",
  "\n=== Instanceof Spread ===",
  "\n=== Final Spread Tests ===",
  "\n=== Primitive Spread Tests ===",
  "success",
  "success",
  "success",
  "success",
  "success",
]);;
test_end();
