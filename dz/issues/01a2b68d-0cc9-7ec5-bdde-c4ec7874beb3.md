---
id: 01a2b68d-0cc9-7ec5-bdde-c4ec7874beb3
title: "JIT: drop the class flags check before a store to a typed array"
type: task
status: closed
resolution: fixed
component: vm
assignee: null
created: 2026-12-27T08:10:26.890Z
creator: Tzvetan Mikov <tmikov@fb.com>
---

Before a store to a typed array, the JIT tests that the class has indexed
storage and is not frozen, sparse, or one with index-like properties
(`classFlagsFastArrayMask` in the typed array tier of PutByVal,
lib/VM/JIT/x86-64/JitEmitter-property.cpp and arm64). The test cannot fail for
an array with elements any more: a typed array refuses all numeric keys that are
not valid indices, so it never has index-like properties, and `Object.freeze`
throws if it has elements. For one without elements, the bounds check declines.

Remove the load of the class and its flags, the mask and the comparison: 5 to 7
instructions for each store. The tests `putbyval-inline-emitted*.js` match them,
and `taval-guards.js` covers the behavior. Check that `Object.preventExtensions`
and `Object.seal` need nothing either.

## Log

- 2026-12-27T08:10:26.890Z  Tzvetan Mikov <tmikov@fb.com>  created
- 2026-12-27T11:04:31.976Z  Tzvetan Mikov <tmikov@fb.com>  status: open -> closed (fixed)
    Fixed by "[SH] JIT: Don't check the class flags before a store to a typed array".
