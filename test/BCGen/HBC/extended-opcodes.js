/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -fno-inline %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -fno-inline -target=HBC -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s

// Execute every instruction in the second level of opcodes (after ExtPrefix in
// BytecodeList.def), except for ProfilePoint, and check the results. An
// instruction that reads an operand at the wrong offset gets the number of the
// instruction or another operand. Direct/extended-opcodes.js and the tests
// extended-opcodes.js and direct-extended-opcodes.js in test/jit use this file
// too.

function message(f, ...args) {
  try {
    return f(...args);
  } catch (e) {
    return e.name + ": " + e.message;
  }
}

print("extended opcodes");
// CHECK-LABEL: extended opcodes

// CHKBC-LABEL: Function<global>(
// CHKBC: DeclareGlobalVar "global1"
var global1;
print(Object.getOwnPropertyDescriptor(globalThis, "global1").configurable);
// CHECK-NEXT: false

function defineOwnByIndex(x, y) {
  return {300: x, 70000: y};
}
// CHKBC-LABEL: Function<defineOwnByIndex>(
// CHKBC: DefineOwnByIndex
print(JSON.stringify(defineOwnByIndex(1, 2)));
// CHECK-NEXT: {"300":1,"70000":2}

function getterSetter(k) {
  return {
    get [k]() {
      return "get " + k;
    },
  };
}
// CHKBC-LABEL: Function<getterSetter>(
// CHKBC: DefineOwnGetterSetterByVal
print(getterSetter("p").p, Object.keys(getterSetter("p")));
// CHECK-NEXT: get p p

function del(o, k) {
  "use strict";
  var res;
  try {
    res = delete o[k];
  } catch (e) {
    res = e.name;
  }
  return res;
}
// CHKBC-LABEL: Function<del>(
// CHKBC: DelByVal
print(del({a: 1}, "a"), del(Object.freeze({a: 1}), "a"));
// CHECK-NEXT: true TypeError

function directEval(x, code) {
  return eval(code);
}
// CHKBC-LABEL: Function<directEval>(
// CHKBC: DirectEval
print(directEval(7, "'eval ' + 6"));
// CHECK-NEXT: eval 6

function bigint() {
  return [123456789012345678901234567890n, -1n];
}
// CHKBC-LABEL: Function<bigint>(
// CHKBC: LoadConstBigInt
print(String(bigint()));
// CHECK-NEXT: 123456789012345678901234567890,-1

function reifyLoose(x) {
  return arguments;
}
// CHKBC-LABEL: Function<reifyLoose>(
// CHKBC: ReifyArgumentsLoose
print(reifyLoose(5, 6).length, typeof reifyLoose().callee);
// CHECK-NEXT: 2 function

function reifyStrict(x) {
  "use strict";
  return arguments;
}
// CHKBC-LABEL: Function<reifyStrict>(
// CHKBC: ReifyArgumentsStrict
print(reifyStrict(5, 6).length, message(() => reifyStrict().callee));
// CHECK-NEXT: 2 TypeError: {{.*}}

function* generator(x) {
  yield x;
  yield x + 1;
}
// CHKBC-LABEL: Function<generator>(
// CHKBC: CreateGenerator
print([...generator(1)]);
// CHECK-NEXT: 1,2

async function asyncFunction(x) {
  print("async", x);
}
// CHKBC-LABEL: Function<asyncFunction>(
// CHKBC: GetBuiltinClosure
asyncFunction(8);
// CHECK-NEXT: async 8

function manyParams(
    a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17,
    a18, a19, a20, a21, a22, a23, a24, a25, a26, a27, a28, a29, a30, a31, a32,
    a33, a34, a35, a36, a37, a38, a39, a40, a41, a42, a43, a44, a45, a46, a47,
    a48, a49, a50, a51, a52, a53, a54, a55, a56, a57, a58, a59, a60, a61, a62,
    a63, a64, a65, a66, a67, a68, a69, a70, a71, a72, a73, a74, a75, a76, a77,
    a78, a79, a80, a81, a82, a83, a84, a85, a86, a87, a88, a89, a90, a91, a92,
    a93, a94, a95, a96, a97, a98, a99, a100, a101, a102, a103, a104, a105, a106,
    a107, a108, a109, a110, a111, a112, a113, a114, a115, a116, a117, a118,
    a119, a120, a121, a122, a123, a124, a125, a126, a127, a128, a129, a130,
    a131, a132, a133, a134, a135, a136, a137, a138, a139, a140, a141, a142,
    a143, a144, a145, a146, a147, a148, a149, a150, a151, a152, a153, a154,
    a155, a156, a157, a158, a159, a160, a161, a162, a163, a164, a165, a166,
    a167, a168, a169, a170, a171, a172, a173, a174, a175, a176, a177, a178,
    a179, a180, a181, a182, a183, a184, a185, a186, a187, a188, a189, a190,
    a191, a192, a193, a194, a195, a196, a197, a198, a199, a200, a201, a202,
    a203, a204, a205, a206, a207, a208, a209, a210, a211, a212, a213, a214,
    a215, a216, a217, a218, a219, a220, a221, a222, a223, a224, a225, a226,
    a227, a228, a229, a230, a231, a232, a233, a234, a235, a236, a237, a238,
    a239, a240, a241, a242, a243, a244, a245, a246, a247, a248, a249, a250,
    a251, a252, a253, a254, a255, a256, a257, a258, a259, a260, a261, a262,
    a263, a264, a265, a266, a267, a268, a269, a270, a271, a272, a273, a274,
    a275, a276, a277, a278, a279, a280, a281, a282, a283, a284, a285, a286,
    a287, a288, a289, a290, a291, a292, a293, a294, a295, a296, a297, a298,
    a299, a300) {
  return a299 + a300;
}
// CHKBC-LABEL: Function<manyParams>(
// CHKBC: LoadParamLong
print(manyParams.apply(null, Array.from({length: 300}, (_, i) => i + 1)));
// CHECK-NEXT: 599

function classes(k, v) {
  class Base {
    #priv = v;
    [k] = "field " + v;
    getPriv() {
      return this.#priv;
    }
    get name1() {
      return "getter of " + this.id;
    }
    set name1(x) {
      this.log = x;
    }
  }
  class Derived extends Base {
    id = "derived";
    byVal(key) {
      return super[key];
    }
    put(key, x) {
      super[key] = x;
    }
  }
  return new Derived();
}
// CHKBC-LABEL: Function<classes>(
// CHKBC: CreatePrivateName
// CHKBC: CreateBaseClass {{.*}}, Constructor<Base>
// CHKBC: ToPropertyKey
// CHKBC: CreateDerivedClass {{.*}}, Constructor<Derived>
// CHKBC-LABEL: Function<byVal>(
// CHKBC: GetByValWithReceiver
// CHKBC-LABEL: Function<put>(
// CHKBC: PutByValWithReceiver
var obj = classes("f", 9);
print(obj.getPriv(), obj.f, "|", obj.byVal("name1"));
// CHECK-NEXT: 9 field 9 | getter of derived
obj.put("name1", "put");
print(obj.log);
// CHECK-NEXT: put

// The base of the access to super is not an object.
Object.setPrototypeOf(Object.getPrototypeOf(obj), null);
print(message(() => obj.byVal("name2")));
// CHECK-NEXT: TypeError: Cannot convert null value to object
print(message(() => obj.put("name3", 1)));
// CHECK-NEXT: TypeError: Cannot set property 'name3' of null
