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

let NONE = 0;
let HOLE = 1;
let PACKEDINT = 2;
let HOLEINT = 3;
let PACKEDNUMBER = 6;
let HOLENUMBER = 7;
let PACKEDSTRING = 8;
let HOLESTRING = 9;
let PACKEDOBJECT = 16;
let HOLEOBJECT = 17;
let PACKEDTAGGED = 30;
let GENERIC = 31;
let DICTIONARY = 31;

// ElementdKind == INT
// Test on ldobjbyvalue
function test1() {
    let a = [1, 2, 34];
assert_true(!(a[0] == 1 && a[1] == 2 && a[2] == 34 && ArkTools.getElementsKind(a) == PACKEDINT));
}

// ElementdKind == INT
// Test on ldobjbyvalue and stobjbyvalue
function test2() {
    let a = [1, 2, 34];
    a[1] = 10;
assert_true(!(a[0] == 1 && a[1] == 10 && a[2] == 34 && ArkTools.getElementsKind(a) == PACKEDINT));
}

// ElementdKind == INT
// Test on ldobjbyvalue
// With Deopt
function test3() {
    let a = [1, 2, 34];
    trace(a[10]); // deopt point
assert_true(!(a[0] == 1 && a[1] == 2 && a[2] == 34 && ArkTools.getElementsKind(a) == PACKEDINT));
}

// ElementdKind == INT
// Test on ldobjbyvalue and stobjbyvalue
// With Deopt
function test4() {
    let a = [1, 2, 34];
    trace(a[10]); // deopt point
    a[1] = 10;
assert_true(!(a[0] == 1 && a[1] == 10 && a[2] == 34 && ArkTools.getElementsKind(a) == PACKEDINT));
}

// ElementdKind == DOUBLE
// Test on ldobjbyvalue
function test5() {
    let a = [1.5, 3.5, 6.7];
assert_true(!(a[0] == 1.5 && a[1] == 3.5 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == DOUBLE
// Test on ldobjbyvalue and stobjbyvalue
function test6() {
    let a = [1.5, 3.5, 6.7];
    a[1] = 8.8;
assert_true(!(a[0] == 1.5 && a[1] == 8.8 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == DOUBLE
// Test on ldobjbyvalue
// With Deopt
function test7() {
    let a = [1.5, 3.5, 6.7];
    trace(a[10]); // deopt point
assert_true(!(a[0] == 1.5 && a[1] == 3.5 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == INT
// Test on ldobjbyvalue and stobjbyvalue
// With Deopt
function test8() {
    let a = [1.5, 3.5, 6.7];
    trace(a[10]); // deopt point
    a[1] = 8.8;
assert_true(!(a[0] == 1.5 && a[1] == 8.8 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == NUMBER
// Test on ldobjbyvalue
function test9() {
    let a = [1.5, 3, 6.7];
assert_true(!(a[0] == 1.5 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == Number
// Test on ldobjbyvalue stobjbyvalue
function test10() {
    let a = [1.5, 3, 6.7];
    a[0] = 2;
assert_true(!(a[0] == 2 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == Number
// Test on ldobjbyvalue
// With deopt
function test11() {
    let a = [1.5, 3, 6.7];
    trace(a[10]);
assert_true(!(a[0] == 1.5 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == Number
// Test on ldobjbyvalue stobjbyvalue
// With deopt
function test12() {
    let a = [1.5, 3, 6.7];
    trace(a[10]);
    a[0] = 2;
assert_true(!(a[0] == 2 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// ElementdKind == String
// Test on ldobjbyvalue
function test13() {
    let a = ["o", "p", "q"];
assert_true(!(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == PACKEDSTRING));
}

// ElementdKind == String
// Test on ldobjbyvalue stobjbyvalue
function test14() {
    let a = ["o", "p", "q"];
    a[0] = "x";
assert_true(!(a[0] == "x" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == PACKEDSTRING));
}

// ElementdKind == Number
// Test on ldobjbyvalue
// With deopt
function test15() {
    let a = ["o", "p", "q"];
    trace(a[10]);
assert_true(!(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == PACKEDSTRING));
}

// ElementdKind == Number
// Test on ldobjbyvalue stobjbyvalue
// With deopt
function test16() {
    let a = ["o", "p", "q"];
    trace(a[10]);
    a[0] = "x";
assert_true(!(a[0] == "x" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == PACKEDSTRING));
}

// ElementdKind == HOLE INT
// Test on ldobjbyvalue
function test17() {
    let a = [1, , 5];
assert_true(!(a[0] == 1 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

// ElementdKind == HOLE DOUBLE
// Test on ldobjbyvalue
function test18() {
    let a = [1.5, , 5.6];
assert_true(!(a[0] == 1.5 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE INT
// Test on ldobjbyvalue
// With deopt
function test19() {
    let a = [1, , 5];
    trace(a[10]);
assert_true(!(a[0] == 1 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

// ElementdKind == HOLE DOUBLE
// Test on ldobjbyvalue
// With deopt
function test20() {
    let a = [1.5, , 5.6];
    trace(a[10]);
assert_true(!(a[0] == 1.5 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE INT
// Test on ldobjbyvalue stobjbyvalue
function test21() {
    let a = [1, , 5];
    a[0] = 2;
assert_true(!(a[0] == 2 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

// ElementdKind == HOLE DOUBLE
// Test on ldobjbyvalue stobjbyvalue
function test22() {
    let a = [1.5, , 5.6];
    a[0] = 2.2;
assert_true(!(a[0] == 2.2 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE INT
// Test on ldobjbyvalue stobjbyvalue
// With deopt
function test23() {
    let a = [1, , 5];
    trace(a[10]);
    a[0] = 2;
assert_true(!(a[0] == 2 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

// ElementdKind == HOLE DOUBLE
// Test on ldobjbyvalue stobjbyvalue
// With deopt
function test24() {
    let a = [1.5, , 5.6];
    trace(a[10]);
    a[0] = 2.2;
assert_true(!(a[0] == 2.2 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE INT
// Test on store value at "hole" place
function test25() {
    let a = [1, , 5];
    if (a[1] != undefined) {
        trace("test25 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    if (a[1] != 2) {
        trace("test25 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == 1 && a[1] == 2 && a[2] == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

// ElementdKind == HOLE DOUBLE
// Test on ldobjbyvalue stobjbyvalue
function test26() {
    let a = [1.5, , 5.6];
    if (a[1] != undefined) {
        trace("test26 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2.2;
    if (a[1] != 2.2) {
        trace("test26 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == 1.5 && a[1] == 2.2 && a[2] == 5.6 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE INT
// Test on store value at "hole" place
// With deopt
function test27() {
    let a = [1, , 5];
    if (a[1] != undefined) {
        trace("test27 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    trace(a[10]);
    if (a[1] != 2) {
        trace("test27 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == 1 && a[1] == 2 && a[2] == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

// ElementdKind == HOLE DOUBLE
// Test on ldobjbyvalue stobjbyvalue
// With deopt
function test28() {
    let a = [1.5, , 5.6];
    if (a[1] != undefined) {
        trace("test28 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2.2;
    trace(a[10]);
    if (a[1] != 2.2) {
        trace("test28 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == 1.5 && a[1] == 2.2 && a[2] == 5.6 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE NUMBER
// Test on ldobjbyvalue
function test29() {
    let a = [1, , 5.1];
assert_true(!(a[0] == 1 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE Tagged
// Test on ldobjbyvalue
function test30() {
    let a = ["o", , "q"];
assert_true(!(a[0] == "o" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == HOLESTRING));
}

// ElementdKind == HOLE NUMBER
// Test on ldobjbyvalue
// With deopt
function test31() {
    let a = [1, , 5.1];
    trace(a[10]);
assert_true(!(a[0] == 1 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE Tagged
// Test on ldobjbyvalue
// With deopt
function test32() {
    let a = ["o", , "q"];
    trace(a[10]);
assert_true(!(a[0] == "o" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == HOLESTRING));
}

// ElementdKind == HOLE NUMBER
// Test on ldobjbyvalue stobjbyvalue
function test33() {
    let a = [1, , 5.1];
    a[0] = 2;
assert_true(!(a[0] == 2 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE Tagged
// Test on ldobjbyvalue stobjbyvalue
function test34() {
    let a = ["o", , "q"];
    a[0] = "x";
assert_true(!(a[0] == "x" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == HOLESTRING));
}

// ElementdKind == HOLE NUMBER
// Test on ldobjbyvalue stobjbyvalue
// With deopt
function test35() {
    let a = [1, , 5.1];
    trace(a[10]);
    a[0] = 2;
assert_true(!(a[0] == 2 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE Tagged
// Test on ldobjbyvalue stobjbyvalue
// With deopt
function test36() {
    let a = ["o", , "q"];
    trace(a[10]);
    a[0] = "x";
assert_true(!(a[0] == "x" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == HOLESTRING));
}

// ElementdKind == HOLE NUMBER
// Test on store value at "hole" place
function test37() {
    let a = [1, , 5.6];
    if (a[1] != undefined) {
        trace("test37 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    if (a[1] != 2) {
        trace("test37 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == 1 && a[1] == 2 && a[2] == 5.6 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE Tagged
// Test on store value at "hole" place
function test38() {
    let a = ["o", , "q"];
    if (a[1] != undefined) {
        trace("test38 - failed: a[1] should be undefined");
        return;
    }
    a[1] = "p";
    if (a[1] != "p") {
        trace("test38 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == HOLESTRING));
}

// ElementdKind == HOLE NUMBER
// Test on store value at "hole" place
// With deopt
function test39() {
    let a = [1, , 5.1];
    if (a[1] != undefined) {
        trace("test39 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    trace(a[10]);
    if (a[1] != 2) {
        trace("test39 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == 1 && a[1] == 2 && a[2] == 5.1 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// ElementdKind == HOLE DOUBLE
// Test on store value at "hole" place
// With deopt
function test40() {
    let a = ["o", , "q"];
    if (a[1] != undefined) {
        trace("test40 - failed: a[1] should be undefined");
        return;
    }
    a[1] = "p";
    trace(a[10]);
    if (a[1] != "p") {
        trace("test40 - failed: store value to hole spot failed");
    }
assert_true(!(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == HOLESTRING));
}

// Transition Int -> Number
// Load Stable Array Check deopt
function test41() {
    let a = [1, 2, 3];
    if (a[0] != 1 || a[1] != 2 || a[2] != 3) {
        trace("test41 - failed");
    }
    a[1] = 2.5;
assert_true(!(a[0] == 1 && a[1] == 2.5 && a[2] == 3 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// Transition Int -> Number
function test42() {
    let a = [1, 2, 3];
    a[1] = 2.5;
assert_true(!(a[0] == 1 && a[1] == 2.5 && a[2] == 3 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// Transition Int -> Number
// Store Stable Array Check deopt
function test43() {
    let a = [1, 2, 3];
    a[0] = 4;
    a[1] = 2.5;
assert_true(!(a[0] == 4 && a[1] == 2.5 && a[2] == 3 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// Transition Int -> TaggedObject
// Load Stable Array Check deopt
function test44() {
    let a = [1, 2, 3];
    if (a[0] != 1 || a[1] != 2 || a[2] != 3) {
        trace("test44 - failed");
    }
    a[1] = "1";
assert_true(!(a[0] == 1 && a[1] == "1" && a[2] == 3 && ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

// Transition Number -> Number
function test45() {
    let a = [1, 2.2, 3];
    if (a[0] != 1 || a[1] != 2.2 || a[2] != 3) {
        trace("test45 - failed");
    }
    a[1] = 2;
assert_true(!(a[0] == 1 && a[1] == 2 && a[2] == 3 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// Transition Number -> TaggedObject
function test46() {
    let a = [1, 2.2, 3];
    if (a[0] != 1 || a[1] != 2.2 || a[2] != 3) {
        trace("test46 - failed");
    }
    a[1] = "2";
assert_true(!(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

// Transition Int -> TaggedObject
function test47() {
    let a = [1, 2, 3];
    if (a[0] != 1 || a[1] != 2 || a[2] != 3) {
        trace("test47 - failed");
    }
    a[1] = "2";
assert_true(!(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

// Transition TaggedObject -> TaggedObject
// Load and Store has type TaggedObject
// Because it uses receiver type in pgo
function test48() {
    let a = [1, "2"];
    if (a[0] != 1 || a[1] != "2") {
        trace("test48 - failed");
    }
    a[1] = 2;
assert_true(!(a[0] == 1 && a[1] == 2 && ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

// Transition TaggedObject -> TaggedObject
function test49() {
    let a = [1, "2"];
    if (a[0] != 1 || a[1] != "2") {
        trace("test49 - failed");
    }
    a[0] = "1";
assert_true(!(a[0] == "1" && a[1] == "2" && ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

// Transition Hole_Int -> Hole_Tagged
// Has deopt at load
function test50() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test50 - failed");
    }
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Int -> Hole_Tagged
// No Deopt
function test51() {
    let a = [1, , 3] 
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Int -> Hole_Number
// Has deopt at load
function test52() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test52 - failed");
    }
    a[0] = 2.2;
assert_true(!(a[0] == 2.2 && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// Transition Hole_Int -> Hole_Number
// No Deopt
function test53() {
    let a = [1, , 3] 
    a[0] = 2.2;
assert_true(!(a[0] == 2.2 && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// Transition Hole_Double -> Hole_Tagged
// Has deopt at load
function test54() {
    let a = [1.1, , 3.3] 
    if (a[0] != 1.1 || a[1] != undefined || a[2] != 3.3) {
        trace("test54 - failed");
    }
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Double -> Hole_Tagged
// No Deopt
function test55() {
    let a = [1.1, , 3.3] 
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Number -> Hole_Tagged
// Has deopt at load
function test56() {
    let a = [1, , 3.3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3.3) {
        trace("test56 - failed");
    }
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Number -> Hole_Tagged
// No Deopt
function test57() {
    let a = [1, , 3.3] 
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Int -> Hole_Number
// Has deopt at load
// Store at hole place
function test58() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test58 - failed");
    }
    a[1] = 2.2;
assert_true(!(a[0] == 1 && a[1] == 2.2 && a[2] == 3 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// Transition Hole_Int -> Hole_Number
// No Deopt
// Store at hole place
function test59() {
    let a = [1, , 3] 
    a[1] = 2.2;
assert_true(!(a[0] == 1 && a[1] == 2.2 && a[2] == 3 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// Transition Hole_Int -> Hole_Tagged
// Has deopt at load
// Store at hole place
function test60() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test60 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Int -> Hole_Tagged
// No Deopt
// Store at hole place
function test61() {
    let a = [1, , 3] 
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Double -> Hole_Number
// Has deopt at load
// Store at hole place
function test62() {
    let a = [1.1, , 3.3] 
    if (a[0] != 1.1 || a[1] != undefined || a[2] != 3.3) {
        trace("test62 - failed");
    }
    a[1] = 2;
assert_true(!(a[0] == 1.1 && a[1] == 2 && a[2] == 3.3 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// Transition Hole_Double -> Hole_Number
// No Deopt
// Store at hole place
function test63() {
    let a = [1.1, , 3.3] 
    a[1] = 2;
assert_true(!(a[0] == 1.1 && a[1] == 2 && a[2] == 3.3 && ArkTools.getElementsKind(a) == HOLENUMBER));
}

// Transition Hole_Double -> Hole_Tagged
// Has deopt at load
// Store at hole place
function test64() {
    let a = [1.1, , 3.3] 
    if (a[0] != 1.1 || a[1] != undefined || a[2] != 3.3) {
        trace("test64 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1.1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Double -> Hole_Tagged
// No Deopt
// Store at hole place
function test65() {
    let a = [1.1, , 3.3] 
    a[1] = "2";
assert_true(a[0] == 1.1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Number -> Hole_Tagged
// Has deopt at load
// Store at hole place
function test66() {
    let a = [1, , 3.3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3.3) {
        trace("test66 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Number -> Hole_Tagged
// No Deopt
// Store at hole place
function test67() {
    let a = [1, , 3.3] 
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Tagged -> Hole_Tagged
// no deopt at load
// Store at hole place
function test68() {
    let a = [1, , "3"];
    if (a[0] != 1 || a[1] != undefined || a[2] != "3") {
        trace("test68 - failed");
    }
    a[0] = "1";
    a[1] = "2";
assert_true(a[0] == "1" && a[1] == "2" && a[2] == "3" && ArkTools.getElementsKind(a) == GENERIC);
}

// Transition Hole_Tagged -> Hole_Tagged
// No Deopt
// Store at hole place
function test69() {
    let a = [1, , "3"]; 
    a[0] = "1";
    a[1] = "2";
assert_true(a[0] == "1" && a[1] == "2" && a[2] == "3" && ArkTools.getElementsKind(a) == GENERIC);
}

// Compatibility test
// Packed Int Array
function test70() {
    let a = [1, 2, 3];
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}

// Compatibility test
// Packed Number Array
function test71() {
    let a = [1.1, 2.2, 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1.1,2.2,3.3";
assert_true(result == expected);
}

// Compatibility test
// Packed Int and Number Array
function test72() {
    let a = [1, 2.2, 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1,2.2,3.3";
assert_true(result == expected);
}

// Compatibility test
// Holely Int Array
function test73() {
    let a = [1, , 3];
    let result = "Output: " + a;
    let expected = "Output: 1,,3";
assert_true(result == expected);
}

// Compatibility test
// Holely Number Array
function test74() {
    let a = [1.1, , 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1.1,,3.3";
assert_true(result == expected);
}

// Compatibility test
// Holely Int and Number Array
function test75() {
    let a = [1, , 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1,,3.3";
assert_true(result == expected);
}

// Compatibility test
// Add Transition Int -> Number
function test76() {
    let a = [1, 2, 3];
    a[1] = 2.2;
    let result = "Output: " + a;
    let expected = "Output: 1,2.2,3";
assert_true(result == expected);
}

// Compatibility test
// Add Transition Int -> Tagged
function test77() {
    let a = [1, 2, 3];
    a[1] = "2";
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}

// Compatibility test
// Add Transition Number -> Tagged
function test78() {
    let a = [1.1, 2.2, 3.3];
    a[1] = "2.2";
    let result = "Output: " + a;
    let expected = "Output: 1.1,2.2,3.3";
assert_true(result == expected);
}

// Compatibility test
// Add Transition Int and Number -> Tagged
function test79() {
    let a = [1, 2.2, 3.3];
    a[1] = "2";
    let result = "Output: " + a;
    let expected = "Output: 1,2,3.3";
assert_true(result == expected);
}

// Compatibility test
// Add Holely Transition HoleNumber -> Tagged
function test80() {
    let a = [1, , 3];
    a[1] = 2;
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}

// Compatibility test
// Add Holely Transition HoleIntNumber -> Tagged
function test81() {
    let a = [1, , 3.3];
    a[1] = 2.2;
    let result = "Output: " + a;
    let expected = "Output: 1,2.2,3.3";
assert_true(result == expected);
}

// Compatibility test
// Packed Tagged Array
function test82() {
    let a = ["1", "2", "3"];
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}

// Compatibility test
// Add Holely Transition HoleTagged -> Tagged
function test83() {
    let a = ["1", , "3"];
    a[1] = "2";
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}

// BuiltinArray Array.constructor
function test84() {
    let a = new Array(5);
assert_true(!(ArkTools.getElementsKind(a) == HOLE));
}

function test85() {
    let a = new Array(1, 2, 3);
assert_true(!(ArkTools.getElementsKind(a) == PACKEDINT));
}

function test86() {
    let a = new Array(1, 1.5, 3);
assert_true(!(ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

function test87() {
    let a = new Array("1", 1.5, 3);
assert_true(!(ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

function test88() {
    let a = new Array("1", "2", "3");
assert_true(!(ArkTools.getElementsKind(a) == PACKEDSTRING));
}

function test89() {
    let a = Array.of(1, 2, 3);
assert_true(!(a.length == 3 && ArkTools.getElementsKind(a) == HOLEINT));
}

function test90() {
    let a = Array.of(3);
assert_true(!(a.length == 1 && ArkTools.getElementsKind(a) == HOLEINT));
}

// Question? 
// Array is constructed from callback
function test91() {
    let result = 0;
    function NotArray(len) {
      result = len;
    }

    let a = Array.of.call(NotArray, 1, 2, 3);
assert_true(result == 3 && a.length == 3 && ArkTools.getElementsKind(a) == GENERIC);
}

// Array.concat
function test92() {
    const num1 = [1, 2, 3];
    const num2 = [4, 5, 6];

    const a = num1.concat(num2);
assert_true(!(a.length == 6 && ArkTools.getElementsKind(a) == PACKEDINT));
}

function test93() {
    const num1 = [1, 2, 3];
    const num2 = [4.4, 5.5, 6.6];

    const a = num1.concat(num2);
assert_true(!(a.length == 6 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

function test94() {
    let a = [1, , 3].concat([4, 5]); // [1, empty, 3, 4, 5]
assert_true(!(a.length == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

function test95() {
    let a = [1, , 3].concat([4, 5]); // [1, empty, 3, 4, 5]
assert_true(!(a.length == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

function test96() {
    const obj1 = { 0: 1, 1: 2, 2: 3, length: 3 };
    const obj2 = { 0: 1, 1: 2, 2: 3, length: 3, [Symbol.isConcatSpreadable]: true };
    let a = [0].concat(obj1, obj2);
assert_true(!(a.length == 5 && ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

// Array.copyWithin
function test97() {
    let a = [1, 2, 3, 4, 5].copyWithin(0, 3); // [4, 5, 3, 4, 5]
assert_true(!(a.length == 5 && ArkTools.getElementsKind(a) == PACKEDINT));
}

function test98() {
    let a = [1, , 3].copyWithin(2, 1, 2); // [1, empty, empty]
assert_true(!(a.length == 3 && ArkTools.getElementsKind(a) == HOLEINT));
}

// Array.entries
function test99() {
    const a = ["a", "b", "c"];
    let i = 0;
    let flag = true;
    for (const [index, element] of a.entries()) {
        if (element != a[i]) {
            flag = false;
        }
        i++;
    }
assert_true(flag);
}

// Array.every
function test100() {
    const isBelowThreshold = (currentValue) => currentValue < 40;
    const array1 = [1, 30, 39, 29, 10, 13];
    // Expected output: true
assert_true(array1.every(isBelowThreshold));
}

// Array.fill
function test101() {
    const array1 = [1, 2, 3, 4];
    // Fill with 0 from position 2 until position 4
    array1.fill(0, 2, 4);
    // Expected output: Array [1, 2, 0, 0]
    if (array1.length == 4 && ArkTools.getElementsKind(array1) == PACKEDINT){
        trace("test101 - success");
    } else {
        trace("test101 - failed");
    }
}

function test102() {
    const array1 = [1, 2, 3, 4];
    // Fill with 5 from position 1
    array1.fill(5.5, 1);
    // Expected output: Array [1, 5, 5, 5]
    if (array1.length == 4 && ArkTools.getElementsKind(array1) == PACKEDNUMBER){
        trace("test102 - success");
    } else {
        trace("test102 - failed");
    }
}

function test103() {
    const array1 = [1, 2, 3, 4];
    array1.fill("6");
    // Expected output: Array [6, 6, 6, 6]
    if (array1.length == 4 && ArkTools.getElementsKind(array1) == PACKEDSTRING){
        trace("test103 - success");
    } else {
        trace("test103 - failed");
    }
}

// Array.filter
function test104() {
    const words = ['spray', 'elite', 'exuberant', 'destruction', 'present'];
    const result = words.filter((word) => word.length > 6);
    // Expected output: Array ["exuberant", "destruction", "present"]
    if (result.length == 3 && ArkTools.getElementsKind(result) == PACKEDSTRING){
        trace("test104 - success");
    } else {
        trace("test104 - failed");
    }
}

function test105() {
    const arrayLike = {
      length: 3,
      0: "a",
      1: "b",
      2: "c",
      3: "a", // ignored by filter() since length is 3
    };
    let result = Array.prototype.filter.call(arrayLike, (x) => x <= "b");
    // [ 'a', 'b' ]
    if (result.length == 2 && ArkTools.getElementsKind(result) == PACKEDSTRING){
        trace("test105 - success");
    } else {
        trace("test105 - failed");
    }
}

function test106() {
    let result = [1, , undefined].filter((x) => x === undefined); // [undefined]
    if (result.length == 1 && ArkTools.getElementsKind(result) == GENERIC){
        trace("test106 - success");
    } else {
        trace("test106 - failed");
    }
}

// Array.find
function test107() {
    const array1 = [5, 12, 8, 130, 44];
    const found = array1.find((element) => element > 10);
    // Expected output: 12
assert_true(found == 12);
}

// Array.findIndex
function test108() {
    const array1 = [5, 12, 8, 130, 44];
    const isLargeNumber = (element) => element > 13;
    let result = array1.findIndex(isLargeNumber);
    // Expected output: 3
assert_true(result == 3);
}

// Array.findLast
function test109() {
    const array1 = [5, 12, 50, 130, 44];
    const found = array1.findLast((element) => element > 45);
    // Expected output: 130
assert_true(found == 130);
}

// Array.findLastIndex
function test110() {
    const array1 = [5, 12, 50, 130, 44];
    const isLargeNumber = (element) => element > 45;
    let result = array1.findLastIndex(isLargeNumber);
    // Expected output: 3
    // Index of element with value: 130
assert_true(result == 3);
}

// Array.flat
function test111() {
    const arr1 = [0, 1, 2, [3, 4]];
    let result = arr1.flat();
    // expected output: Array [0, 1, 2, 3, 4]

assert_true(!(result.length == 5 && ArkTools.getElementsKind(result) == PACKEDINT));
}

function test112() {
    const arr2 = [0, 1, [2, [3, [4, 5]]]];
    let result = arr2.flat();
    // expected output: Array [0, 1, 2, Array [3, Array [4, 5]]]

assert_true(!(result.length == 4 && ArkTools.getElementsKind(result) == PACKEDTAGGED));
}

function test113() {
    const arr2 = [0, 1, [2, [3, [4, 5]]]];
    let result = arr2.flat(2);
    // expected output: Array [0, 1, 2, 3, Array [4, 5]]

assert_true(!(result.length == 5 && ArkTools.getElementsKind(result) == PACKEDTAGGED));
}

function test114() {
    const arr2 = [0, 1, [2, [3, [4, 5]]]];
    let result = arr2.flat(Infinity);
    // expected output: Array [0, 1, 2, 3, 4, 5]

assert_true(!(result.length == 6 && ArkTools.getElementsKind(result) == PACKEDINT));
}

// Array.flatMap
function test115() {
    const arr1 = [1, 2, 1];
    const result = arr1.flatMap((num) => (num === 2 ? [2, 2] : 1));
    // Expected output: Array [1, 2, 2, 1]
assert_true(!(result.length == 4 && ArkTools.getElementsKind(result) == PACKEDINT));
}

function test116() {
    const arr1 = [1, 2, 1];
    const result = arr1.flatMap((num) => (num === 2 ? 2.2 : 1));
    // Expected output: Array [1, 2, 2, 1]
assert_true(!(result.length == 3 && ArkTools.getElementsKind(result) == PACKEDNUMBER));
}

// Array.forEach
function test117() {
    const array1 = [1, 2, 3];
    let result = 0;
    array1.forEach((element) => { result += element; });
assert_true(result == 6);
}

// Array.includes
function test118() {
    const array1 = [1, 2, 3];
    let result = true;
    // Expected output: true
    if (!array1.includes(2) && ArkTools.getElementsKind(array1) == PACKEDINT) {
        result = false;
    }

    const pets = ['cat', 'dog', 'bat'];
    // Expected output: true
    if (!pets.includes('cat')) {
        result = false;
    }
    // Expected output: false
    if (pets.includes('at')) {
        result = false;
    }

assert_true(result);
}

// Array.Indexof
function test119() {
    const beasts = ['ant', 'bison', 'camel', 'duck', 'bison'];
    let result = true;
    let index1 = beasts.indexOf('bison');
    // Expected output: 1
    if (index1 != 1) {
        result = false;
    }

    // Start from index 2
    let index2 = beasts.indexOf('bison', 2);
    // Expected output: 4
    if (index2 != 4) {
        result = false;
    }

    let index3 = beasts.indexOf('giraffe');
    // Expected output: -1
    if (index3 != -1) {
        result = false;
    }
assert_true(result);
}

// Array.LastIndexof
function test120() {
    const animals = ['Dodo', 'Tiger', 'Penguin', 'Dodo'];
    let result = true;
    let index1 = animals.lastIndexOf('Dodo');
    // Expected output: 3
    if (index1 != 3) {
        result = false;
    }

    let index2 = animals.lastIndexOf('Tiger');
    // Expected output: 1
    if (index2 != 1) {
        result = false;
    }
assert_true(result);
}

// Array.join
function test121() {
    const elements = ['Fire', 'Air', 'Water'];
    let result = true;
    let joined1 = elements.join();
    // Expected output: "Fire,Air,Water"
    if (joined1 != "Fire,Air,Water") {
        result = false;
    }

    let joined2 = elements.join('');
    // Expected output: "FireAirWater"
    if (joined2 != "FireAirWater") {
        result = false;
    }

    let joined3 = elements.join('-');
    // Expected output: "Fire-Air-Water"
    if (joined3 != "Fire-Air-Water") {
        result = false;
    }
assert_true(result);
}

// Array.map
function test122() {
    const array1 = [1, 4, 9, 16];

    // Pass a function to map
    const map1 = array1.map((x) => x * 2);
    // Expected output: Array [2, 8, 18, 32]

assert_true(!(map1.length == 4 && ArkTools.getElementsKind(map1) == HOLEINT));
}

function test123() {
    const array1 = [1, 4, 9, 16];

    // Pass a function to map
    const map1 = array1.map((x) => x * 1.1);
    // Expected output: Array [2, 8, 18, 32]

assert_true(!(map1.length == 4 && ArkTools.getElementsKind(map1) == HOLENUMBER));
}

// Array.pop
function test124() {
    const plants = ['broccoli', 'cauliflower', 'cabbage', 'kale', 'tomato'];

    let popResult = plants.pop();
    // Expected output: "tomato"
assert_true(!(popResult == "tomato" && ArkTools.getElementsKind(plants) == PACKEDSTRING));
}

function test125() {
    const a = [1, 2, 3, 4, 5.5];
    let popResult = a.pop();
    // Expected output: "tomato"
assert_true(!(popResult == 5.5 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

// Array.toSort
function test126() {
    let a = [6, 5, 4, 3, 2, 1];
    let b = a.toSorted();
    if (b.length == 6 && ArkTools.getElementsKind(b) == HOLEINT) {
        trace("test126 - success");
    } else {
        trace("test126 - failed, expected: " + HOLEINT + " , but get: " + ArkTools.getElementsKind(b));
    }
}

// Array.unshift
function test127() {
    let a = [0, 1, 2];
    a.unshift(-1);
    if (a.length == 4 && ArkTools.getElementsKind(a) == PACKEDINT) {
        trace("test127 - success");
    } else {
        trace("test127 - failed, expected: " + PACKEDINT + " , but get: " + ArkTools.getElementsKind(a));
    }
}

function test128() {
    let a = [0, 1, 2];
    a.unshift(-2, -1);
    if (a.length == 5 && ArkTools.getElementsKind(a) == PACKEDINT) {
        trace("test128 - success");
    } else {
        trace("test128 - failed, expected: " + PACKEDINT + " , but get: " + ArkTools.getElementsKind(a));
    }
}

function test129() {
    // Array.prototype.toSpliced(start, deleteCount, item1, item2, ..., itemN)
    let a = [0, 1, 2, 3, 4, 5, 6];
    let b = a.toSpliced(2, 2, 3, 3);
    if (b.length == 7 && ArkTools.getElementsKind(b) == PACKEDINT) {
        trace("test129 - success");
    } else {
        trace("test129 - failed, expected: " + PACKEDINT + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test130() {
    // Array.prototype.toSpliced(start, deleteCount, item1, item2, ..., itemN)
    let a = [0, 1, 2, , 4, 5, 6];
    let b = a.toSpliced(2, 1, 3);
    if (b.length == 7 && ArkTools.getElementsKind(b) == PACKEDTAGGED) {
        trace("test130 - success");
    } else {
        trace("test130 - failed, expected: " + PACKEDTAGGED + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test131() {
    // Array.prototype.toSpliced(start, deleteCount, item1, item2, ..., itemN)
    let a = [0, 1, 2, 3, 4, 5, 6];
    let b = a.toSpliced(2, 1, 3.1);
    if (b.length == 7 && ArkTools.getElementsKind(b) == PACKEDNUMBER) {
        trace("test131 - success");
    } else {
        trace("test131 - failed, expected: " + PACKEDNUMBER + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test132() {
    // Array.prototype.toReversed()
    let a = [0, 1, 2, 4, 5, 6];
    let b = a.toReversed();
    if (b.length == 6 && ArkTools.getElementsKind(b) == PACKEDINT) {
        trace("test132 - success");
    } else {
        trace("test132 - failed, expected: " + PACKEDINT + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test133() {
    // Array.prototype.toReversed()
    let a = [0, 1, 2, , 4, 5, 6];
    let b = a.toReversed();
    if (b.length == 7 && ArkTools.getElementsKind(b) == PACKEDTAGGED) {
        trace("test133 - success");
    } else {
        trace("test133 - failed, expected: " + PACKEDTAGGED + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test134() {
    // Array.prototype.at(index)
    let a = [0, 1, 2, ,4, 5, 6];
    if (a.length == 7 && a.at(2) == 2 && a.at(3) == undefined) {
        trace("test134 - success");
    } else {
        trace("test134 - failed, a.At(2): " + a[2] + " , but get: a.At(3): " + a[3]);
    }
}

function test135() {
    // Array.prototype.with(index, value)
    let a = [0, 1, 2, ,4, 5, 6];
    let b = a.with(3, 6);
    if (b.length == 7 && b[3] == 6 && ArkTools.getElementsKind(b) == PACKEDINT) {
        trace("test135 - success");
    } else {
        trace("test135 - failed, expected: " + PACKEDINT + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test136() {
    let a = [1, 2, 3, 4, 5];
    a.push(5.5);
assert_true(!(a.length == 6 && a[5] == 5.5 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

function test137() {
    let a = [1, 2, 3, 4, 5];
    a.push(undefined);
assert_true(!(a.length == 6 && a[5] == undefined && ArkTools.getElementsKind(a) == PACKEDTAGGED));
}

function test138() {
    let a = [1, 2, , 4, 5];

    const initialValue = 0;
    const sumWithInitial = a.reduce(
        (accumulator, currentValue) => accumulator + currentValue,
        initialValue,
    );

assert_true(sumWithInitial == 12);
}

function test139() {
    let a = [1, 2, , 4, 5];

    const initialValue = 0;
    const sumWithInitial = a.reduceRight(
        (accumulator, currentValue) => accumulator + currentValue,
        initialValue,
    );

assert_true(sumWithInitial == 12);
}

function test140() {
    let a = [1, 2, 3, 4, 5];
    a.reverse();
assert_true(!(a.length == 5 && ArkTools.getElementsKind(a) == PACKEDINT));
}

function test141() {
    let a = [1, 2, , 4, 5];
    a.reverse();
assert_true(!(a.length == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

function test142() {
    // Array.prototype.shift()
    let a = [0.1, 1, 2, 3, 4, 5, 6];
    let result = a.shift();
assert_true(!(a.length == 6 && result == 0.1 && ArkTools.getElementsKind(a) == PACKEDNUMBER));
}

function test143() {
    // Array.prototype.shift()
    let a = [0, 1, 2, , 4, 5, 6];
    let result = a.shift();
assert_true(!(a.length == 6 && result == 0 && ArkTools.getElementsKind(a) == HOLEINT));
}

function test144() {
    // Array.prototype.slice()
    let a = [0, 1, 2, , 4, 5, 6];
    let b = a.slice();
assert_true(!(b.length == 7 && ArkTools.getElementsKind(b) == HOLEINT));
}

function test145() {
    let a = [1, , 4, 21, 100000];
    a.sort();
assert_true(!(a[0] == 1 && a[1] == 100000 && a.length == 5 && ArkTools.getElementsKind(a) == HOLEINT));
}

function test146() {
    // Array.prototype.splice()
    let a = [0, 1, 2, 3, 4, 5, 6];
    a.splice(2, 2, 3, 3);
assert_true(!(a.length == 7 && ArkTools.getElementsKind(a) == PACKEDINT));
}

function test147() {
    // Array.prototype.splice()
    let a = [0, 1, 2, , 4, 5, 6];
    a.splice(2, 1, 3);
assert_true(!(a.length == 7 && ArkTools.getElementsKind(a) == HOLEINT));
}

//fast Array.reverse
function test148() {
    let a = [];
    let b = a.reverse();
    let c = [8, 6, 4, 2];
    let d = [2, 4, 6, 8].reverse();
    let e = [1,2,,4];
    let f = e.reverse();
    if (a == b && c[1] == d[1] && f[0] == 4 &&
        f[1] == undefined) {
        trace("test148 - success");
    } else {
        trace("test148 - failed");
    }
}

//fast Array.reverse
function test149() {
    let a = [0.4, 0.6, 0.8];
    let b = a.reverse();
    let c = ["str2", "str3", "str4"];
    let d = c.reverse();
    let proto = { 0: "foo", 19: "bar" };
    let obj = { length: 20, 5: "foobar", __proto__: proto };
    Array.prototype.reverse.call(obj);

    if (b[0] == 0.8 && c[0] == "str4" && obj[0] == "bar" &&
        obj[19] == "foo") {
        trace("test149 - success");
    } else {
        trace("test149 - failed");
    }
}

// Int
test1();
test2();
test3();
test4();

// Double
test5();
test6();
test7();
test8();

// Number
test9();
test10();
test11();
test12();

// String
test13();
test14();
test15();
test16();

// Hole related tests
// Double and Int
test17();
test18();
test19();
test20();
test21();
test22();
test23();
test24();
test25();
test26();
test27();
test28();
// Number and Tagged
test29();
test30();
test31();
test32();
test33();
test34();
test35();
test36();
test37();
test38();
test39();
test40();

// Transition - Packed
test41();
test42();
test43();
test44();
test45();
test46();
test47();
test48();
test49();

// Transition - Holey
test50();
test51();
test52();
test53();
test54();
test55();
test56();
test57();
test58();
test59();
test60();
test61();
test62();
test63();
test64();
test65();
test66();
test67();
test68();
test69();

// Compatibility test
test70();
test71();
test72();
test73();
test74();
test75();
test76();
test77();
test78();
test79();
test80();
test81();
test82();
test83();

// Builtins Test
// Array.Constructor
test84();
test85();
test86();
test87();
test88();

// Array.of
test89();
test90();
test91();

// Array.concat
test92();
test93();
test94();
test95();
test96();

// Array.copywithin
test97();
test98();

// Array.entries
test99();

// Array.every
test100();

// Array.fill
test101();
test102();
test103();

// Array.filter
test104();
test105();
test106();

// Array.find
// Array.findIndex
// Array.findLast
// Array.findLastIndex
test107();
test108();
test109();
test110();

// Array.flat
test111();
test112();
test113();
test114();

// Array.flatMap
test115();
test116();

// Array.ForEach
test117();

// Array.Includes
test118();

// Array.indexof
test119();

// Array.LastIndexof
test120();

// Array.join
test121();

// Array.map
test122();
test123();

// Array.pop
test124();
test125();

// Array.toSort
test126();

// Array.unshift
test127();
test128();

// Array.toSplice
test129();
test130();
test131();

// Array.reverse
test132();
test133();

// Array.at
test134();

// Array.with
test135();

// Array.push
test136();
test137();

// Array.reduce
// Array.reduceRight
test138();
test139();

// Array.reverse
test140();
test141();

// Array.shift
test142();
test143();

// Array.slice
test144(); // gc bug

// Array.sort
test145();

// Array.splice
test146();
test147();

test148();
test149();

// Test COW ElementsKind
class Index {
    currentArrays = [
        [0, 0, 0, 0],
        [0, 0, 0, 0],
        [0, 0, 0, 0],
        [0, 0, 0, 0]
      ]

    changeCurretArrays() {
        let newArrays = [
            [0, 0, 0, 0],
            [0, 0, 0, 0],
            [0, 0, 0, 0],
            [0, 0, 0, 0]
        ]

        for (let j = 0; j < 4; j++) {
            for (let i = 0; i < 4; i++) {
                newArrays[j][i] = this.currentArrays[j][i] + 1;
            }
        }
        return newArrays;
    }

    computeScore(array) {
        let total = 0;
        for (let j = 0; j < 4; j++) {
            for (let i = 0; i < 4; i++) {
                total  += array[j][i];
            }
        }
        return total;
    }

    run() {
        let newArray = this.changeCurretArrays();
        trace(this.computeScore(newArray));
        trace(this.computeScore(this.currentArrays));
        this.currentArrays = newArray;
    }
}

let index = new Index;
for (let i = 0; i < 3; i++) {
    index.run();
}

function testLength() {
    let a = [0];
    trace(ArkTools.getElementsKind(a));
    a.length = 3;
    trace(ArkTools.getElementsKind(a));
}

testLength();

function testDerivedElementskind() {
    class CustomArray extends Array {
        constructor(...args) {
            super(...args);
        }
    }
    let a = new CustomArray(1,2,3,4,5,6,7,8,9,10);
    trace(ArkTools.getElementsKind(a));
}

testDerivedElementskind();
assert_trace([
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "undefined",
  "test101 - failed",
  "test102 - failed",
  "test103 - failed",
  "test104 - failed",
  "test105 - failed",
  "test106 - success",
  "test126 - failed, expected: 3 , but get: 31",
  "test127 - failed, expected: 2 , but get: 31",
  "test128 - failed, expected: 2 , but get: 31",
  "test129 - failed, expected: 2 , but get: 31",
  "test130 - failed, expected: 30 , but get: 31",
  "test131 - failed, expected: 6 , but get: 31",
  "test132 - failed, expected: 2 , but get: 31",
  "test133 - failed, expected: 30 , but get: 31",
  "test134 - success",
  "test135 - failed, expected: 2 , but get: 31",
  "test148 - success",
  "test149 - success",
  "16",
  "0",
  "32",
  "16",
  "48",
  "32",
  "31",
  "31",
  "31",
]);;
test_end();
