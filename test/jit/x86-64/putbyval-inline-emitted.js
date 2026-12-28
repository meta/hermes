/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline %s > %t.int
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s > %t.jit && diff %t.int %t.jit
// RUN: %hermes -fno-inline -Xjit=force -Xdump-jitcode=3 %s | %FileCheck --check-prefixes=SPEC,SPEC-%hv-mode %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc
// (Under HERMESVM_SANITIZE_HANDLES the runtime boxes every number, so the
// encoder declines the inline-number case with a bare jump and the encode
// sequence pinned below is not emitted; see putbyid-inline-emitted.js.)
// Under MallocGC the PutByVal fast-array store tier is barrier-gated and
// Config.h compiles it out entirely, so none of the pinned inline
// instructions are emitted; pre-existing, unrelated to GetByVal (loads
// have no write barrier and are never gated).

// That the PutByVal inline fast array store is EMITTED, and what it consists
// of. putbyval-inline.js is the file that runs it against a collecting heap;
// this one only looks at the instructions, which is why it is small.
//
// The tier exists in every heap-value mode, and so does this file: what is
// the same in all three is pinned under SPEC, and what differs under
// SPEC-HV64, SPEC-HV32 or SPEC-BOXED, of which exactly one is active in a
// given build (test/lit.cfg's %hv-mode). Three things differ here, all of
// them consequences of the width of a heap value slot: the element address
// is scaled by four rather than eight under compressed pointers; the hole
// test compares a whole encoded SmallHermesValue there instead of reading a
// HermesValue's ETag; and the cell header packs its size into 24 bits rather
// than 32, so the kind has to be masked off the jumbo-cell gate's load. The
// two boxed modes also encode the value, inside the barrier predicate, and
// box a double that needs it; the encode's dispatch is pinned in full by
// putbyid-inline-emitted.js, which shares this predicate, and its position
// and the box arm are pinned here too.
//
// -Xjit=force is enough here, unlike putbyid-inline-emitted.js: this tier
// reads no property cache, so it does not need the function to have run
// interpreted first.

function store(arr, i, v) {
  arr[i] = v;
}

var a = [0, 1, 2, 3];
for (var i = 0; i < 20; ++i)
  store(a, 1, i);
print(a[1]);
// CHECK: 19

// SPEC-LABEL:store:
// SPEC: // Inline fast array store
//
// The shape guards, in the order putByValWithReceiver_RJS makes them. In
// every mode the object check is the tier's first exit, so it is where the
// helper label gets its name: the value is no longer encoded ahead of the
// guards, but inside the barrier predicate below.
// The target must be an object ...
// SPEC: sar {{.*}}, 0x30
// SPEC: cmp {{.*}}, 0xFFFFFFFFFFFFFFFF
// SPEC-HV64: jne [[SLOW:L[0-9]+]]
// SPEC-HV32: jne [[SLOW:L[0-9]+]]
// SPEC-BOXED: jne [[SLOW:L[0-9]+]]
// ... of cell kind JSArray exactly ...
// SPEC: cmp byte ptr {{.*}}, {{0x[0-9A-F]+}}
// SPEC: jne [[SLOW]]
// ... whose hidden class has indexedStorage set and hasIndexLikeProperties,
// sparseIndexed and frozen clear ...
// Under HV32, the load of the class pointer is as wide as that of the flags, so
// match it first.
// SPEC-HV32: mov {{.*}}, dword ptr {{.*}}
// SPEC: mov {{.*}}, dword ptr {{.*}}
// SPEC-NEXT: and {{.*}}, 0x20C4
// SPEC: cmp {{.*}}, 0x2000
// SPEC: jne [[SLOW]]
// ... a key that converts to a uint32 and back unchanged ...
// SPEC: vcvttsd2si
// SPEC: vcvtsi2sd
// SPEC: vucomisd
// SPEC: jne [[SLOW]]
// SPEC: jp [[SLOW]]
// ... which is not 0xFFFFFFFF ...
// SPEC: cmp {{.*}}, 0xFFFFFFFF
// SPEC: je [[SLOW]]
// ... and lies in [beginIndex_, beginIndex_ + elemCount_) ...
// SPEC: sub {{.*}}, dword ptr {{.*}}
// SPEC: cmp {{.*}}, dword ptr {{.*}}
// SPEC: jae [[SLOW]]
// ... in a storage cell that is not a jumbo cell: its allocated size,
// biased by one so that the "size too large to record" encoding of 0 is
// rejected too, must be below RuntimeOffsets::kMaxInlineStorage. Under
// compressed pointers the header is four bytes wide and the kind shares it
// with the size, so the kind is masked off first.
// SPEC-HV32: and {{.*}}, 0xFFFFFF
// SPEC: sub {{.*}}, 1
// SPEC: cmp {{.*}}, 0x3EBDFF
// SPEC: ja [[SLOW]]
// The element address: the index scaled by the width of one slot. Only the
// scale is pinned; the displacement is where ArrayStorageSmall's elements
// begin, and a GCCell carries two debug-only fields that move it.
// SPEC-HV64: lea {{.*}}, [{{.*}}*8+{{[0-9]+}}]
// SPEC-HV32: lea {{.*}}, [{{.*}}*4+{{[0-9]+}}]
// SPEC-BOXED: lea {{.*}}, [{{.*}}*8+{{[0-9]+}}]
// ... at an address that does not currently hold a hole. Where a slot is
// eight bytes an inline value holds the HermesValue's bits unshifted, so
// this is HermesValue's own ETag test; where it is four they have been
// shifted down, and the encoded empty value is compared whole instead.
// SPEC-HV64: cmp {{.*}}, 0xFFFFFFFFFFFFFFF2
// SPEC-HV32: cmp {{.*}}, 0xFFF90000
// SPEC-BOXED: cmp {{.*}}, 0xFFFFFFFFFFFFFFF2
// SPEC: je [[SLOW]]
//
// Then the shared barrier predicate, whose own shape is pinned by
// putbyid-inline-emitted.js.
// SPEC: // Inline store with barrier predicate
// SPEC: and {{.*}}, 0xFFFFFFFFFFC00000
// Under boxed doubles a young target jumps to the join, where the value is
// encoded once every declining check has run; a double with no inline
// encoding goes to the box arm rather than to the helper.
// SPEC-HV32: je [[JOIN:L[0-9]+]]{{$}}
// SPEC-HV32: {{^}}[[JOIN]]:
// SPEC-HV32-NEXT: // Encode the value as a SmallHermesValue
// SPEC-HV32: shl {{.*}}, 0x1D
// SPEC-HV32-NEXT: jnz [[BOX:L[0-9]+]]{{$}}
// SPEC-BOXED: je [[JOIN:L[0-9]+]]{{$}}
// SPEC-BOXED: {{^}}[[JOIN]]:
// SPEC-BOXED-NEXT: // Encode the value as a SmallHermesValue
// SPEC-BOXED: shl {{.*}}, 0x3D
// SPEC-BOXED-NEXT: jnz [[BOX:L[0-9]+]]{{$}}
// SPEC-HV64: mov qword ptr {{.*}}
// SPEC-HV32: mov dword ptr {{.*}}
// SPEC-BOXED: mov qword ptr {{.*}}
// The inline value's path ends in a jump to the card block it shares with
// the box arm, which follows at once (there is no counting block without
// -Xjit-emit-counters). The box arm bump-allocates the BoxedDouble -- a full
// young generation goes to the helper -- writes the double into it, tags
// the (under HV32, compressed) pointer, stores it, and dirties an old
// target's card unconditionally: a box is always young.
// SPEC-HV32: jmp [[DIRTY:L[0-9]+]]{{$}}
// SPEC-HV32-NEXT: {{^}}[[BOX]]:
// SPEC-HV32-NEXT: // Box the double in the young generation
// SPEC-HV32-NEXT: mov [[CELL:r[0-9a-z]+]], qword ptr [r15+{{[0-9]+}}]
// SPEC-HV32: ja [[SLOW]]{{$}}
// SPEC-HV32: mov qword ptr {{\[}}[[CELL]]+{{[0-9]+}}], {{r[0-9a-z]+}}
// SPEC-HV32-NEXT: sub [[CELL]], r15
// SPEC-HV32-NEXT: or [[CELL]], 4
// SPEC-HV32-NEXT: mov dword ptr {{.*}}, {{.*}}
// SPEC-HV32: and {{.*}}, 0xFFFFFFFFFFC00000
// SPEC-HV32-NEXT: cmp {{.*}}, qword ptr [r15+{{[0-9]+}}]
// SPEC-HV32-NEXT: je [[DONE:L[0-9]+]]{{$}}
// SPEC-HV32-NEXT: {{^}}[[DIRTY]]:
// SPEC-BOXED: jmp [[DIRTY:L[0-9]+]]{{$}}
// SPEC-BOXED-NEXT: {{^}}[[BOX]]:
// SPEC-BOXED-NEXT: // Box the double in the young generation
// SPEC-BOXED-NEXT: mov [[CELL:r[0-9a-z]+]], qword ptr [r15+{{[0-9]+}}]
// SPEC-BOXED: ja [[SLOW]]{{$}}
// SPEC-BOXED: mov qword ptr {{\[}}[[CELL]]+{{[0-9]+}}], {{r[0-9a-z]+}}
// SPEC-BOXED-NEXT: or [[CELL]], 4
// SPEC-BOXED-NEXT: mov qword ptr {{.*}}, [[CELL]]
// SPEC-BOXED: and {{.*}}, 0xFFFFFFFFFFC00000
// SPEC-BOXED-NEXT: cmp {{.*}}, qword ptr [r15+{{[0-9]+}}]
// SPEC-BOXED-NEXT: je [[DONE:L[0-9]+]]{{$}}
// SPEC-BOXED-NEXT: {{^}}[[DIRTY]]:
// SPEC: mov byte ptr {{.*}}, 1
// SPEC-HV32-NEXT: {{^}}[[DONE]]:
// SPEC-BOXED-NEXT: {{^}}[[DONE]]:
//
// And the helper call the guards fall back to: an indirect call through
// the site's mutable helper slot (spec: "Slow-path demotion: the pointer
// flip"), which currently holds the recording helper that forwards to
// _sh_ljs_put_by_val_loose_rjs after recording this site's observed
// shape.
// SPEC: [[SLOW]]:
// SPEC: // call _jit_put_by_val_loose [indirect]
// SPEC: mov r11, {{.*}}
// SPEC: call qword ptr [r11]
