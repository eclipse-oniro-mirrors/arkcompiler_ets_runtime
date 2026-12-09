/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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


// This test need set ECMASCRIPT_ENABLE_ELEMENTSKIND_ALWAY_GENERIC to 1
// update build.gn to enable elements_kind_generic test, and disable elements_kind test


let GENERIC = 31;



function test1() {
    let a = [1, 2, 34];
assert_true(a[0] == 1 && a[1] == 2 && a[2] == 34 && ArkTools.getElementsKind(a) == GENERIC);
}



function test2() {
    let a = [1, 2, 34];
    a[1] = 10;
assert_true(a[0] == 1 && a[1] == 10 && a[2] == 34 && ArkTools.getElementsKind(a) == GENERIC);
}




function test3() {
    let a = [1, 2, 34];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == 1 && a[1] == 2 && a[2] == 34 && ArkTools.getElementsKind(a) == GENERIC);
}




function test4() {
    let a = [1, 2, 34];
    assert_equal("" + (a[10]), "undefined");
    a[1] = 10;
assert_true(a[0] == 1 && a[1] == 10 && a[2] == 34 && ArkTools.getElementsKind(a) == GENERIC);
}



function test5() {
    let a = [1.5, 3.5, 6.7];
assert_true(a[0] == 1.5 && a[1] == 3.5 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}



function test6() {
    let a = [1.5, 3.5, 6.7];
    a[1] = 8.8;
assert_true(a[0] == 1.5 && a[1] == 8.8 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}




function test7() {
    let a = [1.5, 3.5, 6.7];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == 1.5 && a[1] == 3.5 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}




function test8() {
    let a = [1.5, 3.5, 6.7];
    assert_equal("" + (a[10]), "undefined");
    a[1] = 8.8;
assert_true(a[0] == 1.5 && a[1] == 8.8 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}



function test9() {
    let a = [1.5, 3, 6.7];
assert_true(a[0] == 1.5 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}



function test10() {
    let a = [1.5, 3, 6.7];
    a[0] = 2;
assert_true(a[0] == 2 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}




function test11() {
    let a = [1.5, 3, 6.7];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == 1.5 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}




function test12() {
    let a = [1.5, 3, 6.7];
    assert_equal("" + (a[10]), "undefined");
    a[0] = 2;
assert_true(a[0] == 2 && a[1] == 3 && a[2] == 6.7 && ArkTools.getElementsKind(a) == GENERIC);
}



function test13() {
    let a = ["o", "p", "q"];
assert_true(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}



function test14() {
    let a = ["o", "p", "q"];
    a[0] = "x";
assert_true(a[0] == "x" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}




function test15() {
    let a = ["o", "p", "q"];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}




function test16() {
    let a = ["o", "p", "q"];
    assert_equal("" + (a[10]), "undefined");
    a[0] = "x";
assert_true(a[0] == "x" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}



function test17() {
    let a = [1, , 5];
assert_true(a[0] == 1 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == GENERIC);
}



function test18() {
    let a = [1.5, , 5.6];
assert_true(a[0] == 1.5 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == GENERIC);
}




function test19() {
    let a = [1, , 5];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == 1 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == GENERIC);
}




function test20() {
    let a = [1.5, , 5.6];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == 1.5 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == GENERIC);
}



function test21() {
    let a = [1, , 5];
    a[0] = 2;
assert_true(a[0] == 2 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == GENERIC);
}



function test22() {
    let a = [1.5, , 5.6];
    a[0] = 2.2;
assert_true(a[0] == 2.2 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == GENERIC);
}




function test23() {
    let a = [1, , 5];
    assert_equal("" + (a[10]), "undefined");
    a[0] = 2;
assert_true(a[0] == 2 && a[1] == undefined && a[2] == 5 && ArkTools.getElementsKind(a) == GENERIC);
}




function test24() {
    let a = [1.5, , 5.6];
    assert_equal("" + (a[10]), "undefined");
    a[0] = 2.2;
assert_true(a[0] == 2.2 && a[1] == undefined && a[2] == 5.6 && ArkTools.getElementsKind(a) == GENERIC);
}



function test25() {
    let a = [1, , 5];
    if (a[1] != undefined) {
        trace("test25 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    if (a[1] != 2) {
        trace("test25 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == 1 && a[1] == 2 && a[2] == 5 && ArkTools.getElementsKind(a) == GENERIC);
}



function test26() {
    let a = [1.5, , 5.6];
    if (a[1] != undefined) {
        trace("test26 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2.2;
    if (a[1] != 2.2) {
        trace("test26 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == 1.5 && a[1] == 2.2 && a[2] == 5.6 && ArkTools.getElementsKind(a) == GENERIC);
}




function test27() {
    let a = [1, , 5];
    if (a[1] != undefined) {
        trace("test27 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    assert_equal("" + (a[10]), "undefined");
    if (a[1] != 2) {
        trace("test27 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == 1 && a[1] == 2 && a[2] == 5 && ArkTools.getElementsKind(a) == GENERIC);
}




function test28() {
    let a = [1.5, , 5.6];
    if (a[1] != undefined) {
        trace("test28 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2.2;
    assert_equal("" + (a[10]), "undefined");
    if (a[1] != 2.2) {
        trace("test28 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == 1.5 && a[1] == 2.2 && a[2] == 5.6 && ArkTools.getElementsKind(a) == GENERIC);
}



function test29() {
    let a = [1, , 5.1];
assert_true(a[0] == 1 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == GENERIC);
}



function test30() {
    let a = ["o", , "q"];
assert_true(a[0] == "o" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}




function test31() {
    let a = [1, , 5.1];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == 1 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == GENERIC);
}




function test32() {
    let a = ["o", , "q"];
    assert_equal("" + (a[10]), "undefined");
assert_true(a[0] == "o" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}



function test33() {
    let a = [1, , 5.1];
    a[0] = 2;
assert_true(a[0] == 2 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == GENERIC);
}



function test34() {
    let a = ["o", , "q"];
    a[0] = "x";
assert_true(a[0] == "x" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}




function test35() {
    let a = [1, , 5.1];
    assert_equal("" + (a[10]), "undefined");
    a[0] = 2;
assert_true(a[0] == 2 && a[1] == undefined && a[2] == 5.1 && ArkTools.getElementsKind(a) == GENERIC);
}




function test36() {
    let a = ["o", , "q"];
    assert_equal("" + (a[10]), "undefined");
    a[0] = "x";
assert_true(a[0] == "x" && a[1] == undefined && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}



function test37() {
    let a = [1, , 5.6];
    if (a[1] != undefined) {
        trace("test37 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    if (a[1] != 2) {
        trace("test37 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == 1 && a[1] == 2 && a[2] == 5.6 && ArkTools.getElementsKind(a) == GENERIC);
}



function test38() {
    let a = ["o", , "q"];
    if (a[1] != undefined) {
        trace("test38 - failed: a[1] should be undefined");
        return;
    }
    a[1] = "p";
    if (a[1] != "p") {
        trace("test38 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}




function test39() {
    let a = [1, , 5.1];
    if (a[1] != undefined) {
        trace("test39 - failed: a[1] should be undefined");
        return;
    }
    a[1] = 2;
    assert_equal("" + (a[10]), "undefined");
    if (a[1] != 2) {
        trace("test39 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == 1 && a[1] == 2 && a[2] == 5.1 && ArkTools.getElementsKind(a) == GENERIC);
}




function test40() {
    let a = ["o", , "q"];
    if (a[1] != undefined) {
        trace("test40 - failed: a[1] should be undefined");
        return;
    }
    a[1] = "p";
    assert_equal("" + (a[10]), "undefined");
    if (a[1] != "p") {
        trace("test40 - failed: store value to GENERIC spot failed");
    }
assert_true(a[0] == "o" && a[1] == "p" && a[2] == "q" && ArkTools.getElementsKind(a) == GENERIC);
}



function test41() {
    let a = [1, 2, 3];
    if (a[0] != 1 || a[1] != 2 || a[2] != 3) {
        trace("test41 - failed");
    }
    a[1] = 2.5;
assert_true(a[0] == 1 && a[1] == 2.5 && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}


function test42() {
    let a = [1, 2, 3];
    a[1] = 2.5;
assert_true(a[0] == 1 && a[1] == 2.5 && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test43() {
    let a = [1, 2, 3];
    a[0] = 4;
    a[1] = 2.5;
assert_true(a[0] == 4 && a[1] == 2.5 && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test44() {
    let a = [1, 2, 3];
    if (a[0] != 1 || a[1] != 2 || a[2] != 3) {
        trace("test44 - failed");
    }
    a[1] = "1";
assert_true(a[0] == 1 && a[1] == "1" && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}


function test45() {
    let a = [1, 2.2, 3];
    if (a[0] != 1 || a[1] != 2.2 || a[2] != 3) {
        trace("test45 - failed");
    }
    a[1] = 2;
assert_true(a[0] == 1 && a[1] == 2 && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}


function test46() {
    let a = [1, 2.2, 3];
    if (a[0] != 1 || a[1] != 2.2 || a[2] != 3) {
        trace("test46 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}


function test47() {
    let a = [1, 2, 3];
    if (a[0] != 1 || a[1] != 2 || a[2] != 3) {
        trace("test47 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test48() {
    let a = [1, "2"];
    if (a[0] != 1 || a[1] != "2") {
        trace("test48 - failed");
    }
    a[1] = 2;
assert_true(a[0] == 1 && a[1] == 2 && ArkTools.getElementsKind(a) == GENERIC);
}


function test49() {
    let a = [1, "2"];
    if (a[0] != 1 || a[1] != "2") {
        trace("test49 - failed");
    }
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == "2" && ArkTools.getElementsKind(a) == GENERIC);
}



function test50() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test50 - failed");
    }
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test51() {
    let a = [1, , 3] 
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test52() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test52 - failed");
    }
    a[0] = 2.2;
assert_true(a[0] == 2.2 && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test53() {
    let a = [1, , 3] 
    a[0] = 2.2;
assert_true(a[0] == 2.2 && a[1] == undefined && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test54() {
    let a = [1.1, , 3.3] 
    if (a[0] != 1.1 || a[1] != undefined || a[2] != 3.3) {
        trace("test54 - failed");
    }
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test55() {
    let a = [1.1, , 3.3] 
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test56() {
    let a = [1, , 3.3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3.3) {
        trace("test56 - failed");
    }
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}



function test57() {
    let a = [1, , 3.3] 
    a[0] = "1";
assert_true(a[0] == "1" && a[1] == undefined && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test58() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test58 - failed");
    }
    a[1] = 2.2;
assert_true(a[0] == 1 && a[1] == 2.2 && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test59() {
    let a = [1, , 3] 
    a[1] = 2.2;
assert_true(a[0] == 1 && a[1] == 2.2 && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test60() {
    let a = [1, , 3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3) {
        trace("test60 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test61() {
    let a = [1, , 3] 
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test62() {
    let a = [1.1, , 3.3] 
    if (a[0] != 1.1 || a[1] != undefined || a[2] != 3.3) {
        trace("test62 - failed");
    }
    a[1] = 2;
assert_true(a[0] == 1.1 && a[1] == 2 && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test63() {
    let a = [1.1, , 3.3] 
    a[1] = 2;
assert_true(a[0] == 1.1 && a[1] == 2 && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test64() {
    let a = [1.1, , 3.3] 
    if (a[0] != 1.1 || a[1] != undefined || a[2] != 3.3) {
        trace("test64 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1.1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test65() {
    let a = [1.1, , 3.3] 
    a[1] = "2";
assert_true(a[0] == 1.1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test66() {
    let a = [1, , 3.3] 
    if (a[0] != 1 || a[1] != undefined || a[2] != 3.3) {
        trace("test66 - failed");
    }
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test67() {
    let a = [1, , 3.3] 
    a[1] = "2";
assert_true(a[0] == 1 && a[1] == "2" && a[2] == 3.3 && ArkTools.getElementsKind(a) == GENERIC);
}




function test68() {
    let a = [1, , "3"];
    if (a[0] != 1 || a[1] != undefined || a[2] != "3") {
        trace("test68 - failed");
    }
    a[0] = "1";
    a[1] = "2";
assert_true(a[0] == "1" && a[1] == "2" && a[2] == "3" && ArkTools.getElementsKind(a) == GENERIC);
}




function test69() {
    let a = [1, , "3"]; 
    a[0] = "1";
    a[1] = "2";
assert_true(a[0] == "1" && a[1] == "2" && a[2] == "3" && ArkTools.getElementsKind(a) == GENERIC);
}



function test70() {
    let a = [1, 2, 3];
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}



function test71() {
    let a = [1.1, 2.2, 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1.1,2.2,3.3";
assert_true(result == expected);
}



function test72() {
    let a = [1, 2.2, 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1,2.2,3.3";
assert_true(result == expected);
}



function test73() {
    let a = [1, , 3];
    let result = "Output: " + a;
    let expected = "Output: 1,,3";
assert_true(result == expected);
}



function test74() {
    let a = [1.1, , 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1.1,,3.3";
assert_true(result == expected);
}



function test75() {
    let a = [1, , 3.3];
    let result = "Output: " + a;
    let expected = "Output: 1,,3.3";
assert_true(result == expected);
}



function test76() {
    let a = [1, 2, 3];
    a[1] = 2.2;
    let result = "Output: " + a;
    let expected = "Output: 1,2.2,3";
assert_true(result == expected);
}



function test77() {
    let a = [1, 2, 3];
    a[1] = "2";
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}



function test78() {
    let a = [1.1, 2.2, 3.3];
    a[1] = "2.2";
    let result = "Output: " + a;
    let expected = "Output: 1.1,2.2,3.3";
assert_true(result == expected);
}



function test79() {
    let a = [1, 2.2, 3.3];
    a[1] = "2";
    let result = "Output: " + a;
    let expected = "Output: 1,2,3.3";
assert_true(result == expected);
}



function test80() {
    let a = [1, , 3];
    a[1] = 2;
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}



function test81() {
    let a = [1, , 3.3];
    a[1] = 2.2;
    let result = "Output: " + a;
    let expected = "Output: 1,2.2,3.3";
assert_true(result == expected);
}



function test82() {
    let a = ["1", "2", "3"];
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}



function test83() {
    let a = ["1", , "3"];
    a[1] = "2";
    let result = "Output: " + a;
    let expected = "Output: 1,2,3";
assert_true(result == expected);
}


function test84() {
    let a = new Array(5);
assert_true(ArkTools.getElementsKind(a) == GENERIC);
}

function test85() {
    let a = new Array(1, 2, 3);
assert_true(ArkTools.getElementsKind(a) == GENERIC);
}

function test86() {
    let a = new Array(1, 1.5, 3);
assert_true(ArkTools.getElementsKind(a) == GENERIC);
}

function test87() {
    let a = new Array("1", 1.5, 3);
assert_true(ArkTools.getElementsKind(a) == GENERIC);
}

function test88() {
    let a = new Array("1", "2", "3");
assert_true(ArkTools.getElementsKind(a) == GENERIC);
}

function test89() {
    let a = Array.of(1, 2, 3);
assert_true(a.length == 3 && ArkTools.getElementsKind(a) == GENERIC);
}

function test90() {
    let a = Array.of(3);
assert_true(a.length == 1 && ArkTools.getElementsKind(a) == GENERIC);
}



function test91() {
    let result = 0;
    function NotArray(len) {
      result = len;
    }

    let a = Array.of.call(NotArray, 1, 2, 3);
assert_true(result == 3 && a.length == 3 && ArkTools.getElementsKind(a) == GENERIC);
}


function test92() {
    const num1 = [1, 2, 3];
    const num2 = [4, 5, 6];

    const a = num1.concat(num2);
assert_true(a.length == 6 && ArkTools.getElementsKind(a) == GENERIC);
}

function test93() {
    const num1 = [1, 2, 3];
    const num2 = [4.4, 5.5, 6.6];

    const a = num1.concat(num2);
assert_true(a.length == 6 && ArkTools.getElementsKind(a) == GENERIC);
}

function test94() {
    let a = [1, , 3].concat([4, 5]); 
assert_true(a.length == 5 && ArkTools.getElementsKind(a) == GENERIC);
}

function test95() {
    let a = [1, , 3].concat([4, 5]); 
assert_true(a.length == 5 && ArkTools.getElementsKind(a) == GENERIC);
}

function test96() {
    const obj1 = { 0: 1, 1: 2, 2: 3, length: 3 };
    const obj2 = { 0: 1, 1: 2, 2: 3, length: 3, [Symbol.isConcatSpreadable]: true };
    let a = [0].concat(obj1, obj2);
assert_true(a.length == 5 && ArkTools.getElementsKind(a) == GENERIC);
}


function test97() {
    let a = [1, 2, 3, 4, 5].copyWithin(0, 3); 
assert_true(a.length == 5 && ArkTools.getElementsKind(a) == GENERIC);
}

function test98() {
    let a = [1, , 3].copyWithin(2, 1, 2); 
assert_true(a.length == 3 && ArkTools.getElementsKind(a) == GENERIC);
}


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


function test100() {
    const isBelowThreshold = (currentValue) => currentValue < 40;
    const array1 = [1, 30, 39, 29, 10, 13];
    
assert_true(array1.every(isBelowThreshold));
}


function test101() {
    const array1 = [1, 2, 3, 4];
    
    array1.fill(0, 2, 4);
    
    if (array1.length == 4 && ArkTools.getElementsKind(array1) == GENERIC){
        trace("test101 - success");
    } else {
        trace("test101 - failed");
    }
}

function test102() {
    const array1 = [1, 2, 3, 4];
    
    array1.fill(5.5, 1);
    
    if (array1.length == 4 && ArkTools.getElementsKind(array1) == GENERIC){
        trace("test102 - success");
    } else {
        trace("test102 - failed");
    }
}

function test103() {
    const array1 = [1, 2, 3, 4];
    array1.fill("6");
    
    if (array1.length == 4 && ArkTools.getElementsKind(array1) == GENERIC){
        trace("test103 - success");
    } else {
        trace("test103 - failed");
    }
}


function test104() {
    const words = ['spray', 'elite', 'exuberant', 'destruction', 'present'];
    const result = words.filter((word) => word.length > 6);
    
    if (result.length == 3 && ArkTools.getElementsKind(result) == GENERIC){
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
      3: "a", 
    };
    let result = Array.prototype.filter.call(arrayLike, (x) => x <= "b");
    
    if (result.length == 2 && ArkTools.getElementsKind(result) == GENERIC){
        trace("test105 - success");
    } else {
        trace("test105 - failed");
    }
}

function test106() {
    let result = [1, , undefined].filter((x) => x === undefined); 
    if (result.length == 1 && ArkTools.getElementsKind(result) == GENERIC){
        trace("test106 - success");
    } else {
        trace("test106 - failed");
    }
}


function test107() {
    const array1 = [5, 12, 8, 130, 44];
    const found = array1.find((element) => element > 10);
    
assert_true(found == 12);
}


function test108() {
    const array1 = [5, 12, 8, 130, 44];
    const isLargeNumber = (element) => element > 13;
    let result = array1.findIndex(isLargeNumber);
    
assert_true(result == 3);
}


function test109() {
    const array1 = [5, 12, 50, 130, 44];
    const found = array1.findLast((element) => element > 45);
    
assert_true(found == 130);
}


function test110() {
    const array1 = [5, 12, 50, 130, 44];
    const isLargeNumber = (element) => element > 45;
    let result = array1.findLastIndex(isLargeNumber);
    
    
assert_true(result == 3);
}


function test111() {
    const arr1 = [0, 1, 2, [3, 4]];
    let result = arr1.flat();
    

assert_true(result.length == 5 && ArkTools.getElementsKind(result) == GENERIC);
}

function test112() {
    const arr2 = [0, 1, [2, [3, [4, 5]]]];
    let result = arr2.flat();
    

assert_true(result.length == 4 && ArkTools.getElementsKind(result) == GENERIC);
}

function test113() {
    const arr2 = [0, 1, [2, [3, [4, 5]]]];
    let result = arr2.flat(2);
    

assert_true(result.length == 5 && ArkTools.getElementsKind(result) == GENERIC);
}

function test114() {
    const arr2 = [0, 1, [2, [3, [4, 5]]]];
    let result = arr2.flat(Infinity);
    

assert_true(result.length == 6 && ArkTools.getElementsKind(result) == GENERIC);
}


function test115() {
    const arr1 = [1, 2, 1];
    const result = arr1.flatMap((num) => (num === 2 ? [2, 2] : 1));
    
assert_true(result.length == 4 && ArkTools.getElementsKind(result) == GENERIC);
}

function test116() {
    const arr1 = [1, 2, 1];
    const result = arr1.flatMap((num) => (num === 2 ? 2.2 : 1));
    
assert_true(result.length == 3 && ArkTools.getElementsKind(result) == GENERIC);
}


function test117() {
    const array1 = [1, 2, 3];
    let result = 0;
    array1.forEach((element) => { result += element; });
assert_true(result == 6);
}


function test118() {
    const array1 = [1, 2, 3];
    let result = true;
    
    if (!array1.includes(2) && ArkTools.getElementsKind(array1) == GENERIC) {
        result = false;
    }

    const pets = ['cat', 'dog', 'bat'];
    
    if (!pets.includes('cat')) {
        result = false;
    }
    
    if (pets.includes('at')) {
        result = false;
    }

assert_true(result);
}


function test119() {
    const beasts = ['ant', 'bison', 'camel', 'duck', 'bison'];
    let result = true;
    let index1 = beasts.indexOf('bison');
    
    if (index1 != 1) {
        result = false;
    }

    
    let index2 = beasts.indexOf('bison', 2);
    
    if (index2 != 4) {
        result = false;
    }

    let index3 = beasts.indexOf('giraffe');
    
    if (index3 != -1) {
        result = false;
    }
assert_true(result);
}


function test120() {
    const animals = ['Dodo', 'Tiger', 'Penguin', 'Dodo'];
    let result = true;
    let index1 = animals.lastIndexOf('Dodo');
    
    if (index1 != 3) {
        result = false;
    }

    let index2 = animals.lastIndexOf('Tiger');
    
    if (index2 != 1) {
        result = false;
    }
assert_true(result);
}


function test121() {
    const elements = ['Fire', 'Air', 'Water'];
    let result = true;
    let joined1 = elements.join();
    
    if (joined1 != "Fire,Air,Water") {
        result = false;
    }

    let joined2 = elements.join('');
    
    if (joined2 != "FireAirWater") {
        result = false;
    }

    let joined3 = elements.join('-');
    
    if (joined3 != "Fire-Air-Water") {
        result = false;
    }
assert_true(result);
}


function test122() {
    const array1 = [1, 4, 9, 16];

    
    const map1 = array1.map((x) => x * 2);
    

assert_true(map1.length == 4 && ArkTools.getElementsKind(map1) == GENERIC);
}

function test123() {
    const array1 = [1, 4, 9, 16];

    
    const map1 = array1.map((x) => x * 1.1);
    

assert_true(map1.length == 4 && ArkTools.getElementsKind(map1) == GENERIC);
}


function test124() {
    const plants = ['broccoli', 'cauliflower', 'cabbage', 'kale', 'tomato'];

    let popResult = plants.pop();
    
assert_true(popResult == "tomato" && ArkTools.getElementsKind(plants) == GENERIC);
}

function test125() {
    const a = [1, 2, 3, 4, 5.5];
    let popResult = a.pop();
    
assert_true(popResult == 5.5 && ArkTools.getElementsKind(a) == GENERIC);
}


function test126() {
    let a = [6, 5, 4, 3, 2, 1];
    let b = a.toSorted();
    if (b.length == 6 && ArkTools.getElementsKind(b) == GENERIC) {
        trace("test126 - success");
    } else {
        trace("test126 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(b));
    }
}


function test127() {
    let a = [0, 1, 2];
    a.unshift(-1);
    if (a.length == 4 && ArkTools.getElementsKind(a) == GENERIC) {
        trace("test127 - success");
    } else {
        trace("test127 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(a));
    }
}

function test128() {
    let a = [0, 1, 2];
    a.unshift(-2, -1);
    if (a.length == 5 && ArkTools.getElementsKind(a) == GENERIC) {
        trace("test128 - success");
    } else {
        trace("test128 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(a));
    }
}

function test129() {
    
    let a = [0, 1, 2, 3, 4, 5, 6];
    let b = a.toSpliced(2, 2, 3, 3);
    if (b.length == 7 && ArkTools.getElementsKind(b) == GENERIC) {
        trace("test129 - success");
    } else {
        trace("test129 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test130() {
    
    let a = [0, 1, 2, , 4, 5, 6];
    let b = a.toSpliced(2, 1, 3);
    if (b.length == 7 && ArkTools.getElementsKind(b) == GENERIC) {
        trace("test130 - success");
    } else {
        trace("test130 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test131() {
    
    let a = [0, 1, 2, 3, 4, 5, 6];
    let b = a.toSpliced(2, 1, 3.1);
    if (b.length == 7 && ArkTools.getElementsKind(b) == GENERIC) {
        trace("test131 - success");
    } else {
        trace("test131 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test132() {
    
    let a = [0, 1, 2, 4, 5, 6];
    let b = a.toReversed();
    if (b.length == 6 && ArkTools.getElementsKind(b) == GENERIC) {
        trace("test132 - success");
    } else {
        trace("test132 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test133() {
    
    let a = [0, 1, 2, , 4, 5, 6];
    let b = a.toReversed();
    if (b.length == 7 && ArkTools.getElementsKind(b) == GENERIC) {
        trace("test133 - success");
    } else {
        trace("test133 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test134() {
    
    let a = [0, 1, 2, ,4, 5, 6];
    if (a.length == 7 && a.at(2) == 2 && a.at(3) == undefined) {
        trace("test134 - success");
    } else {
        trace("test134 - failed, a.At(2): " + a[2] + " , but get: a.At(3): " + a[3]);
    }
}

function test135() {
    
    let a = [0, 1, 2, ,4, 5, 6];
    let b = a.with(3, 6);
    if (b.length == 7 && b[3] == 6 && ArkTools.getElementsKind(b) == GENERIC) {
        trace("test135 - success");
    } else {
        trace("test135 - failed, expected: " + GENERIC + " , but get: " + ArkTools.getElementsKind(b));
    }
}

function test136() {
    let a = [1, 2, 3, 4, 5];
    a.push(5.5);
assert_true(a.length == 6 && a[5] == 5.5 && ArkTools.getElementsKind(a) == GENERIC);
}

function test137() {
    let a = [1, 2, 3, 4, 5];
    a.push(undefined);
assert_true(a.length == 6 && a[5] == undefined && ArkTools.getElementsKind(a) == GENERIC);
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
assert_true(a.length == 5 && ArkTools.getElementsKind(a) == GENERIC);
}

function test141() {
    let a = [1, 2, , 4, 5];
    a.reverse();
assert_true(a.length == 5 && ArkTools.getElementsKind(a) == GENERIC);
}

function test142() {
    
    let a = [0.1, 1, 2, 3, 4, 5, 6];
    let result = a.shift();
assert_true(a.length == 6 && result == 0.1 && ArkTools.getElementsKind(a) == GENERIC);
}

function test143() {
    
    let a = [0, 1, 2, , 4, 5, 6];
    let result = a.shift();
assert_true(a.length == 6 && result == 0 && ArkTools.getElementsKind(a) == GENERIC);
}

function test144() {
    
    let a = [0, 1, 2, , 4, 5, 6];
    let b = a.slice();
assert_true(b.length == 7 && ArkTools.getElementsKind(b) == GENERIC);
}

function test145() {
    let a = [1, , 4, 21, 100000];
    a.sort();
assert_true(a[0] == 1 && a[1] == 100000 && a.length == 5 && ArkTools.getElementsKind(a) == GENERIC);
}

function test146() {
    
    let a = [0, 1, 2, 3, 4, 5, 6];
    a.splice(2, 2, 3, 3);
assert_true(a.length == 7 && ArkTools.getElementsKind(a) == GENERIC);
}

function test147() {
    
    let a = [0, 1, 2, , 4, 5, 6];
    a.splice(2, 1, 3);
assert_true(a.length == 7 && ArkTools.getElementsKind(a) == GENERIC);
}


test1();
test2();
test3();
test4();


test5();
test6();
test7();
test8();


test9();
test10();
test11();
test12();


test13();
test14();
test15();
test16();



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


test41();
test42();
test43();
test44();
test45();
test46();
test47();
test48();
test49();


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



test84();
test85();
test86();
test87();
test88();


test89();
test90();
test91();


test92();
test93();
test94();
test95();
test96();


test97();
test98();


test99();


test100();


test101();
test102();
test103();


test104();
test105();
test106();





test107();
test108();
test109();
test110();


test111();
test112();
test113();
test114();


test115();
test116();


test117();


test118();


test119();


test120();


test121();


test122();
test123();


test124();
test125();


test126();


test127();
test128();


test129();
test130();
test131();


test132();
test133();


test134();


test135();


test136();
test137();



test138();
test139();


test140();
test141();


test142();
test143();


test144(); 


test145();


test146();
test147();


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
assert_trace([
  "test101 - success",
  "test102 - success",
  "test103 - success",
  "test104 - success",
  "test105 - success",
  "test106 - success",
  "test126 - success",
  "test127 - success",
  "test128 - success",
  "test129 - success",
  "test130 - success",
  "test131 - success",
  "test132 - success",
  "test133 - success",
  "test134 - success",
  "test135 - success",
  "16",
  "0",
  "32",
  "16",
  "48",
  "32",
  "31",
  "31",
]);;
test_end();
