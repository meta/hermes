/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -hermes-parser -dump-ir %s -O0 | %FileCheckOrRegen %s --match-full-lines
// RUN: %hermesc -hermes-parser -dump-ir %s -O

// This is an example of a JSON file from json.org:
// http://json.org/example.html
var json = {
    "glossary": {
        "title": "example glossary",
    "GlossDiv": {
            "title": "S",
      "GlossList": {
                "GlossEntry": {
                    "ID": "SGML",
          "SortAs": "SGML",
          "GlossTerm": "Standard Generalized Markup Language",
          "Acronym": "SGML",
          "Abbrev": "ISO 8879:1986",
          "GlossDef": {
                        "para": "A meta-markup language, used to create markup languages such as DocBook.",
            "GlossSeeAlso": ["GML", "XML"]
                    },
          "GlossSee": "markup"
                }
            }
        }
    }
};

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "json": string
// CHECK-NEXT:  %2 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %2: any
// CHECK-NEXT:  %4 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:  %5 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:       DefineOwnPropertyInst "example glossary": string, %5: object, "title": string, true: boolean
// CHECK-NEXT:  %7 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:       DefineOwnPropertyInst "S": string, %7: object, "title": string, true: boolean
// CHECK-NEXT:  %9 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:  %10 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:        DefineOwnPropertyInst "SGML": string, %10: object, "ID": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst "SGML": string, %10: object, "SortAs": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst "Standard Generalized Markup Language": string, %10: object, "GlossTerm": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst "SGML": string, %10: object, "Acronym": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst "ISO 8879:1986": string, %10: object, "Abbrev": string, true: boolean
// CHECK-NEXT:  %16 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:        DefineOwnPropertyInst "A meta-markup language, used to create markup languages such as DocBook.": string, %16: object, "para": string, true: boolean
// CHECK-NEXT:  %18 = AllocArrayInst (:object) 2: uint31, "GML": string, "XML": string
// CHECK-NEXT:        DefineOwnPropertyInst %18: object, %16: object, "GlossSeeAlso": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst %16: object, %10: object, "GlossDef": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst "markup": string, %10: object, "GlossSee": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst %10: object, %9: object, "GlossEntry": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst %9: object, %7: object, "GlossList": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst %7: object, %5: object, "GlossDiv": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst %5: object, %4: object, "glossary": string, true: boolean
// CHECK-NEXT:        StorePropertyLooseInst %4: object, globalObject: object, "json": string
// CHECK-NEXT:  %27 = LoadStackInst (:any) %2: any
// CHECK-NEXT:        ReturnInst %27: any
// CHECK-NEXT:function_end
