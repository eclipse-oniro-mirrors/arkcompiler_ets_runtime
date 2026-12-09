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

// 1. sendable can only inherit from sendable
try {
  class SendableParent {
    constructor() {
      'use sendable';
    }
  }
  class SendableChild extends SendableParent {
    constructor() {
      'use sendable';
      super();
    }
  }
  trace('sendable inherit from sendable succeed.');
} catch (err) {
  trace('sendable inherit from sendable failed. err: ' + err + ', code: ' + err.code);
}
try {
  class Parent {
    constructor() {}
  }
  class SendableChild extends Parent {
    constructor() {
      'use sendable';
      super();
    }
  }
  trace('sendable inherit from sendable succeed.');
} catch (err) {
  trace('sendable inherit from non-sendable failed. err: ' + err + ', code: ' + err.code);
}
try {
  class A {
    constructor() {
      'use sendable';
    }
  }
  class B extends A {
    constructor() {
      'use sendable';
      super();
    }
  }
  let b = new B();
  b.__proto__ = new A();
  trace('sendable change proto succeed.');
} catch (err) {
  trace('sendable change proto failed. err: ' + err + ', code: ' + err.code);
}

// 2. non-sendable can not inherit from sendable
try {
  class Parent {
    constructor() {}
  }
  class Child extends Parent {
    constructor() {
      super();
    }
  }
  trace('non-sendable inherit from non-sendable succeed.');
} catch (err) {
  trace('non-sendable inherit from non-sendable failed. err: ' + err + ', code: ' + err.code);
}
try {
  class SendableParent {
    constructor() {
      'use sendable';
    }
  }
  class Child extends SendableParent {
    constructor() {
      super();
    }
  }
  trace('non-sendable inherit from sendable succeed.');
} catch (err) {
  trace('non-sendable inherit from sendable failed. err: ' + err + ', code: ' + err.code);
}

// 3. non-sendable can not implement sendable

// 4. sendable can only contain sendable
try {
  class A {
    constructor() {
      'use sendable';
    }
  }
  class B {
    a: A | null = null;
    constructor(a: A) {
      'use sendable';
      this.a = a;
    }
  }
  let b = new B(new A());
  trace('sendable contain sendable succeed.');
} catch (err) {
  trace('sendable contain sendable failed. err: ' + err + ', code: ' + err.code);
}
try {
  class A {
    constructor() {}
  }
  class B {
    a: A | null = null;
    constructor(a: A) {
      'use sendable';
      this.a = a;
    }
  }
  let b = new B(new A());
  trace('sendable contain non-sendable succeed.');
} catch (err) {
  trace('sendable contain non-sendable failed. err: ' + err + ', code: ' + err.code);
}
try {
  class A {
    constructor() {}
  }
  class B {
    static a: A | null = new A();
    constructor() {
      'use sendable';
    }
  }
  trace('sendable contain static non-sendable succeed.');
} catch (err) {
  trace('sendable contain static non-sendable failed. err: ' + err + ', code: ' + err.code);
}
try {
  class B {
    static b: B;
    constructor() {
      'use sendable';
    }
  }
  trace('sendable contain undefined succeed.');
} catch (err) {
  trace('sendable contain undefined failed. err: ' + err + ', code: ' + err.code);
}

// 5. template type of collections must be sendable

// 6. sendable can not use ! assertion

// 7. sendable can not use computeed property names

// 8. sendable can not use variables in current context
try {
  class B {
    constructor() {
      'use sendable';
    }
  }
  function bar(): B {
    return new B();
  }
  class C {
    constructor() {
      'use sendable';
    }
    v: B = new B();
    u: B = bar();
    foo() {
      return new B();
    }
  }
  trace('sendable contain lexenv succeed.');
} catch (err) {
  trace('sendable contain lexenv failed. err: ' + err + ', code: ' + err.code);
}

// 9. sendable can not use decorator except @sendable
try {
  class A {
    constructor() {
      'use sendable';
      'use concurrent';
    }
  }
  class B {
    constructor() {
      'use sendable';
    }
    foo() {
      'use concurrent';
    }
  }
  trace('sendable with concurrent decorator succeed.');
} catch (err) {
  trace('sendable with concurrent decorator failed. err: ' + err + ', code: ' + err.code);
}

// 10. sendable can not be initial with object or array

// 11. non-sendable can not be `as` sendable

// 12. the rest
try {
  class A {
    constructor() {
      'use sendable';
    }
  }
  let a = new A();
  a.age = 0;
  trace('sendable add property succeed.');
} catch (err) {
  trace('sendable add property failed. err: ' + err + ', code: ' + err.code);
}
try {
  class A {
    age: number;
    constructor() {
      'use sendable';
    }
  }
  let a = new A();
  a.age = '0';
  trace('sendable change property succeed.');
} catch (err) {
  trace('sendable change property failed. err: ' + err + ', code: ' + err.code);
}
try {
  class A {
    age: number;
    constructor() {
      'use sendable';
      this.age = 0;
    }
  }
  let a = new A();
  delete a.age;
  trace('sendable delete property succeed.');
} catch (err) {
  trace('sendable delete property failed. err: ' + err + ', code: ' + err.code);
}
//sendable can not change attr.
class Test {
  v: number = 123
  constructor() {
    'use sendable'
  }
}

let test = new Test()
try {
  Object.defineProperty(test, 'v', {
    value: 42,
    writable: false,
  });
} catch (e) {
  trace("sendable can not change attr. err: " + e);
}

const idSymbol = Symbol('id');
let userString = '{"name":"lifei", "age":20, "1":"huawei"}'
class User {
    constructor() {
        "use sendable";
    }
    name: string = '';
    age: number = 0;
}
let user = new User();
let array = new SendableArray<string>('ARK');
try {
    user[idSymbol] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property in prevent extensions
}

try {
    user[1] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property "1" in prevent extensions
}

try {
    user["1"] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property "1" in prevent extensions
}

try {
    user[undefined] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property "undefined" in prevent extensions
}

try {
    user[null] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property "null" in prevent extensions
}

try {
    user["address"] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property "address" in prevent extensions
}

try {
    Object.assign(user, {[idSymbol]: ""});
} catch (err) {
    trace(err); // TypeError: Cannot add property in prevent extensions
}

try {
    Object.assign(user, {"address": ""});
} catch (err) {
    trace(err); // TypeError: Cannot add property "address" in prevent extensions
}

try {
    Object.assign(user, {1: ""});
} catch (err) {
    trace(err); // TypeError: Cannot add property "1" in prevent extensions
}

try {
    Object.assign(user, {"1": ""});
} catch (err) {
    trace(err); // TypeError: Cannot add property "1" in prevent extensions
}

try {
    array[idSymbol] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property in prevent extensions
}

try {
    array["address"] = "";
} catch (err) {
    trace(err); // TypeError: Cannot add property "address" in prevent extensions
}
assert_trace([
  "sendable inherit from sendable succeed.",
  "sendable inherit from non-sendable failed. err: TypeError: Class not derived from a sendable object, code: undefined",
  "sendable change proto failed. err: TypeError: Cannot set proto with sendable object, code: undefined",
  "non-sendable inherit from non-sendable succeed.",
  "non-sendable inherit from sendable failed. err: TypeError: The subclass of sendable class must be a sendable class, code: undefined",
  "sendable contain sendable succeed.",
  "sendable contain non-sendable failed. err: TypeError: Cannot set sendable property with mismatched type, code: undefined",
  "sendable contain static non-sendable failed. err: TypeError: Cannot set sendable property with mismatched type, code: undefined",
  "sendable contain undefined succeed.",
  "sendable contain lexenv succeed.",
  "sendable with concurrent decorator succeed.",
  "sendable add property failed. err: TypeError: Cannot add property \"age\" in prevent extensions, code: undefined",
  "sendable change property failed. err: TypeError: Cannot set sendable property with mismatched type, code: undefined",
  "sendable delete property failed. err: TypeError: Cannot delete property, code: undefined",
  "sendable can not change attr. err: TypeError: shared obj does not support changing or deleting attributes",
  "TypeError: Cannot add property in prevent extensions",
  "TypeError: Cannot add property \"1\" in prevent extensions",
  "TypeError: Cannot add property \"1\" in prevent extensions",
  "TypeError: Cannot add property \"undefined\" in prevent extensions",
  "TypeError: Cannot add property \"null\" in prevent extensions",
  "TypeError: Cannot add property \"address\" in prevent extensions",
  "TypeError: Cannot add property in prevent extensions",
  "TypeError: Cannot add property \"address\" in prevent extensions",
  "TypeError: Cannot add property \"1\" in prevent extensions",
  "TypeError: Cannot add property \"1\" in prevent extensions",
  "TypeError: Cannot add property in prevent extensions",
  "TypeError: Cannot add property \"address\" in prevent extensions",
]);
test_end();
