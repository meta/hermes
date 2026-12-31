# HBC opcodes: a short `JmpTypeOfIs`, fewer width pairs, a second level

An opcode of HBC is one byte. 221 of the 256 values are used, and work that
needs more is planned (integer instructions). This design makes room, and fixes
one instruction that is encoded larger than it has to be. It is three commits:

1. `JmpTypeOfIs` gets a short form with a one-byte offset, like the other jumps.
2. Seven rarely used instructions keep only the form with the 32-bit operand.
3. Rare instructions move to a second level: a prefix byte, then a second
   opcode byte.

Line numbers are at `a27819bf1518`. Paths are relative to `xplat/static_h`.

Decisions of the owner (2026-12-30):
- No jump is removed, also not the ones that never appear in optimized code.
- The order is the one above.

| | Used first-level values | Free | Second level |
|---|---|---|---|
| Today | 221 | 35 | none |
| After commit 1 | 222 | 34 | none |
| After commit 2 | 215 | 41 | none |
| After commit 3 | 198, with the prefix | 58 | 18 used, 238 free |

## Measurements

Static counts are instructions in the bytecode of three applications:

- **A**, a React Native application of about 3,200 modules, with the default
  Babel preset.
- **B**, the same application with almost no Babel transforms, compiled with
  `-Xasync-generators -Xes6-block-scoping`, so it has native classes, private
  names, generators and `let`.
- **F**, a large production application that is not public.

| | A | B | F |
|---|---|---|---|
| Instructions, `-O` | 1,072,618 | 1,000,983 | 2,930,858 |
| Instructions, `-Od` | 1,232,654 | 1,151,774 | 3,789,231 |

`hermesc -Od` compiles with DirectBCGen (`lib/CompilerDriver/CompilerDriver.cpp:2174`).
The applications ship the `-O` output. DirectBCGen compiles `eval` and
`new Function` at run time, so its counts matter here for speed and not for size.

Executed instructions are counted with `HERMESVM_PROFILER_OPCODE` in 45 runs:

- with `-O` and `-Od`: startup of A and B, twelve Octane programs (box2d, crypto,
  deltablue, earley-boyer, gbemu, navier-stokes, pdfjs, raytrace, regexp, richards,
  splay, typescript), MiniReact, many-subclasses (32 runs)
- with `-O`: three versions of widgets, raytracer, nbody, string-switch,
  map-objects, getNodeById, setInsert, stringify-number, typed-array-sort (11)
- with `-O -typed`: richards and nbody (2)

## Commit 1: a short `JmpTypeOfIs`

`JmpTypeOfIs` has only an `Addr32` offset
(`include/hermes/BCGen/HBC/BytecodeList.def:983`). Every other jump is a pair of
a short and a long form, and `DEFINE_JUMP_LONG_VARIANT` (`:950-969`) tells the
rest of the code which form belongs to which.

It is one of the most frequent jumps: 13,780 in A, 14,006 in B, 41,220 in F. In
A and B, 93% of them have a target within a signed byte, so each of those wastes
3 bytes. A prototype saved 38,146 bytes in A (of 8.87 MB) and 38,823 in B (of
8.31 MB).

**Change.** `JmpTypeOfIs` becomes `Addr8, Reg8, UInt16`, the new
`JmpTypeOfIsLong` is `Addr32, Reg8, UInt16`, and the two are declared with
`DEFINE_JUMP_LONG_VARIANT`. `DEFINE_JUMP_3` does not fit, because its third
operand is a `Reg8`.

- `ISel` emits the long form and registers the relocation as before
  (`lib/BCGen/HBC/ISel.cpp:1788`). `resolveRelocations` shrinks every jump that
  `hasShortJumpVariant` accepts (`:368-380`), and `shrinkJump` removes three
  bytes of the first operand and changes the opcode
  (`lib/BCGen/HBC/BytecodeGenerator.cpp:167`). Both work because the offset is
  the first operand. Nothing else is needed there.
- DirectBCGen emits the short form for a backward jump that is in range, and the
  long one otherwise. The offset of a forward jump is patched later, always with
  four bytes. `emitJmpTypeOfIsTo`
  (`lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp:4255`) becomes like
  `emitJmpBuiltinIsNotTo` (`:4275`): a range check for a known target, and the
  long form for an unknown one.
- The interpreter (`lib/VM/Interpreter.cpp:3298`) and
  `lib/VM/JIT/JitCompiler.cpp:1044` handle both forms. The JIT back ends
  do not change: `jmpTypeOfIs` takes a label.
- `Debugger::findJumpTarget` has a special case for `JmpTypeOfIs`
  (`lib/VM/Debugger/Debugger.cpp:80`). `DEFINE_JUMP_LONG_VARIANT` covers both
  forms now, so the special case goes away.

## Commit 2: seven width pairs become one instruction

These instructions exist in two forms that differ only in the width of an
index. The short form saves 2 or 3 bytes per use, and it is used so rarely that
the saving is not worth an opcode:

| Kept name, now with a `UInt32` | Removed form | Short uses in A, B, F (`-O`) |
|---|---|---|
| `CreateBaseClass` | `CreateBaseClassLongIndex` | 0, 230, 0 |
| `CreateDerivedClass` | `CreateDerivedClassLongIndex` | 0, 372, 0 |
| `CreateGenerator` | `CreateGeneratorLongIndex` | 145, 142, 146 |
| `LoadConstBigInt` | `LoadConstBigIntLongIndex` | 2, 2, 0 |
| `DefineOwnByIndex` | `DefineOwnByIndexL` | 12, 11, 29 |
| `TryPutByIdLoose` | `TryPutByIdLooseLong` | 0, 0, 0 |
| `TryPutByIdStrict` | `TryPutByIdStrictLong` | 0, 0, 0 |

The cost is 330 bytes in A, 1,525 in B and 379 in F.

**Change.** The name without a suffix stays, and gets the operands of the long
form. The code that chooses a form goes away:

- `ISel.cpp`, for example `:1096-1101` and `:1138-1142`. `:1189` emits the long
  `DefineOwnByIndexL` directly.
- `DirectFuncEmitter.{h,cpp}` and `DirectFuncEmitter-expr.cpp`, for example
  `emitCreateGenerator` (`DirectFuncEmitter.h:2116-2130`). Four helpers of the
  short forms have a narrow parameter, which would truncate a large index without
  an error: `emitLoadConstBigInt` (`:2062`), `emitTryPutByIdLoose` and
  `emitTryPutByIdStrict` (`:2531`, `:2540`), and `emitDefineOwnByIndex`
  (`:2597`). They get a `uint32_t` together with the operand width.
- One of the two handlers in the interpreter, in `Interpreter::caseCreateClass`
  (`lib/VM/Interpreter-slowpaths.cpp:85-99`) and in `JitCompiler.cpp`.
- The metadata of the removed names in `BytecodeList.def`
  (`OPERAND_FUNCTION_ID` and so on).

The two forms of `CreateGenerator` are not quite the same in the interpreter. The
definition allows `undefined` as the environment
(`BytecodeList.def:899-903`). The short handler checks for it and the long one
does not (`Interpreter.cpp:1702-1728`). The handler that stays has the check.

The two `TryPutById` instructions still have the first three operands of
`PutByIdLoose`, which the shared code after the label `putById` relies on
(`Interpreter.cpp:2077-2082`). It does not read the fourth one, because every
handler loads it into `idVal` first. So the two `ASSERT_EQUAL_LAYOUT4` with
`PutByIdLoose` (`BytecodeList.def:1022-1023`) become `ASSERT_EQUAL_LAYOUT3`,
and the two for the removed names (`:1026-1027`) go away.

## Commit 3: a second level of opcodes

### Encoding

An instruction of the second level, an *extended instruction*, starts with a
prefix byte. The second byte says which instruction it is, and the operands
follow, packed as they are today:

```
first level:   [opcode] [operands...]
second level:  [ExtPrefix] [index] [operands...]
```

An extended instruction is one byte longer, and the interpreter takes more time to
reach its implementation, about 25 machine instructions.

Offsets of jumps, exception ranges and debug locations stay relative to the
first byte of the instruction, which is the prefix.

### Numbering

Code that is not a decoder should not have to know that there are two levels. So
`OpCode` keeps one value per instruction, dense, in the order of
`BytecodeList.def`:

```
Unreachable = 0, ..., last first-level instruction,
ExtPrefix,
first extended instruction, ..., last extended instruction,
_last
```

- A first-level instruction is encoded as its value.
- An extended instruction is encoded as `ExtPrefix`, then its value minus
  `ExtPrefix` minus 1.
- `ExtPrefix` is not an instruction. It has a value so that the first byte of any
  instruction is a valid `OpCode`, different from all instructions.

A first byte above `ExtPrefix` is as invalid as a byte without an instruction is
today. Bytecode is not validated at run time, before or after this change.
`getOpCode()` asserts that both bytes are in range. The validation in builds with
`HERMES_SLOW_DEBUG` (`lib/VM/CodeBlock.cpp:97-155`) also asserts that a prefix is
not the last byte.

`OpCode` becomes a `uint16_t`, because the two levels together can hold more
than 256 instructions. Some code depends on its size, or narrows it, and still
compiles:

- `sizeof(OpCode)` is used as the size of the opcode in the bytecode in
  `BytecodeDisassembler.cpp:595` and `:1125`, and in
  `tools/hbcdump/HBCParser.cpp:167`. The first will use the new
  `getOpCodeSize(OpCode)`, and the other two the operands of the instruction's
  struct.
- Casts to `uint8_t`: the hash function in `tools/hbcdump/ProfileAnalyzer.cpp:23`,
  `listOpCodes` (`BytecodeDisassembler.cpp:1358`), `BytecodeHasher` (`:613`), an
  assertion in `recordSpecDebugLoc` (`DirectFuncEmitter.h:1976`), and
  `nextInstCall` (`Interpreter.cpp:389-415`). The last one is right, because
  calls stay in the first level.
- `unittests/BCGen/DirectInfraTest.cpp:1575-1591` searches for an opcode byte by
  byte and does not look at instruction boundaries. It will walk the
  instructions.

The casts can't fail in a test while there are fewer than 256 instructions. So
the test suite also runs once with 60 dummy instructions at the start of the
second level, which gives every extended instruction a value above 255.

`Runtime.h:77` declares `OpCode` without its values, so the declaration changes
too.

### `BytecodeList.def`

`DEFINE_EXT_PREFIX(ExtPrefix)` stands between the two levels. All instructions after
it are extended, with the same `DEFINE_OPCODE_n` as the others, so moving an
instruction to the other level is moving its lines. `isExtOpCode(OpCode)` compares
with `ExtPrefix` and is a constant expression, so the structs and the generated
emitters use it to choose the encoding.

- By default `DEFINE_EXT_PREFIX` expands to nothing. Tables indexed by `OpCode` have
  to define it, or they are one entry short: `enum OpCode`, `meta[]`
  (`lib/Inst/InstDecode.cpp:22`), `opCodeStrings[]`
  (`lib/Inst/InstDecode2.cpp`), and the dispatch table of the interpreter. A
  `static_assert` next to each checks its size. `enum Operator` gets its
  values from `OpCode`. `getInstMetaData` and `getInstSize` assert that they are not
  called for `ExtPrefix`.
- `static_assert`s in `Inst.h` check that `ExtPrefix` fits in a byte, that there are
  at most 256 extended instructions, and that jumps, switches, calls, `Ret`,
  `Debugger` and `MovLong` are in the first level. DirectBCGen patches the first
  operand of `MovLong` when it knows the size of the frame.

### Reading an instruction

`Inst::opCode` goes away, and so does the member `opCode` of the struct of each
instruction. In their place are

- `uint8_t opCodeByte`, the first byte, in `Inst`.
- `OpCodeBytes<isExtOpCode(OpCode::Foo)>` in the struct of `Foo`: one byte, or two
  for an extended instruction.
- `OpCode Inst::getOpCode() const`, which reads the second byte if the first one
  is the prefix.

So `ip->iFoo.op1`, `sizeof(FooInst)` and `NEXTINST(Foo)` are right for both levels
without a change to their users.

Removing the old name makes every reader of the member a compile error, so each
has to choose. All of them take `getOpCode()` except these:

- The interpreter dispatches on `opCodeByte`. `nextInstCall` and the checks for a
  breakpoint in calls and `Ret` (`Interpreter.cpp:421,1276,1433,1470`) also use
  it, because they run on every call and only look for first-level instructions.
- The crash trace stores `opCodeByte`, so that a build with it does no more work
  per instruction than today. The type in `Record` and in both versions of
  `recordInst` becomes `uint8_t` (`include/hermes/VM/Runtime.h:173-198,239`). The
  record also has the offset of the instruction in the bytecode file, and that
  file is needed anyway to make sense of a trace. It gives the second byte.
- The debugger, see below.

### Writing an instruction

One function in `Inst.h`, `encodeOpCode`, writes an opcode to a buffer and returns
its length. `BytecodeInstructionGenerator::emitOpcode` and `listOpCodes` use it.

DirectBCGen does not always go through `emitOpcode`: 17 generic emitters write the
low byte of `spec`, which `packOpSpec` makes from the opcode and other properties
(`DirectFuncEmitter.h:1963-1980`), as the opcode into a buffer. `packOpSpec` calls
`encodeOpCode`, puts the last byte of the opcode there, and sets a flag if the
prefix comes before it. The callers evaluate this at compile time. The emitters
start with `startInst(spec)`, which records the debug location and then emits the
prefix if the flag is set. In this order the location is that of the first byte of
the instruction, which is what the debugger and exceptions look up. The rest of
an emitter does not change. A version in which each emitter wrote an opcode of a
variable size to its buffer executed 0.14% more instructions in a compilation.

`emitStoreToEnvSized`, `emitMov` and the emitters of jumps only write first-level
instructions, and assert that.

Jumps are patched at the location of the instruction plus 1
(`ISel.cpp:375-389`, `DirectFuncEmitter.cpp:5107`), and the switches at larger
constants (`ISel.cpp:404,414`, `DirectFuncEmitter.cpp:2935-2976`). These
instructions stay in the first level.

### Interpreter

The interpreter loop has one handler for all extended instructions:

```cpp
CASE(ExtPrefix) {
  CAPTURE_IP(nextIP = executeExtInst(runtime, curCodeBlock, frameRegs, ip));
  if (LLVM_UNLIKELY(!nextIP))
    goto exception;
  ip = nextIP;
  DISPATCH;
}
```

`Interpreter::executeExtInst` is in `Interpreter-slowpaths.cpp`. It switches on the
second byte and calls a function for the instruction, which returns the next
instruction, or null for an exception. The cases are generated from
`BytecodeList.def` with `SECOND_LEVEL_OPCODES_ONLY`, so an instruction without a
function does not build. This is possible because extended instructions are never
jumps, calls or returns.

The obvious alternative is a handler in the loop for each of them, reached with a
second indirect jump. That needs fewer machine instructions for the extended
instruction, but it was slower for all others. Clang then keeps the address of the
dispatch table and other values of the loop in registers that a call does not
preserve, and every handler with a call gets about 6 more instructions to save and
restore them. With the code out of the loop, the other handlers do not change.

A first-level dispatch indexes the dispatch table (`lib/VM/Interpreter.cpp:735`) with
the first byte, as today. The table only has the first level and the prefix.
`FIRST_LEVEL_OPCODES_ONLY` leaves out the rest of `BytecodeList.def`. Without indirect
threading (MSVC and 32-bit CPUs, `BUCK:1203-1250`), `ExtPrefix` is a case of the
switch like the others.

The opcode profiler counts `getOpCode()` (`include/hermes/VM/Profiler.h:56`). Its
arrays (`Runtime.h:1062,1065`), which have 256 entries, get `OpCode::_last`
entries, and in a build with the profiler `Runtime.h` includes `Inst.h`.

**Handlers that use the struct of another instruction.** Some handlers read an
operand through the struct of a different instruction. That is only right if both
are in the same level, because the operands of an extended instruction are one byte
further. A script listed every use of an instruction's struct (`OnREG`, `iFoo`,
`NEXTINST`) in `Interpreter.cpp`, `Interpreter-slowpaths.cpp` and
`JitHandlers.cpp` that is not in the handler of that instruction. These involve a
rare instruction:

| Handler | Reads or writes through | Resolution |
|---|---|---|
| `TryPutById*`, label `putById` (`Interpreter.cpp:2079-2082`), `doPutByIdSlowPath_RJS` | `PutByIdLoose` | stay in the first level |
| `LoadThisNS`, label `coerceThisSlowPath` (`:1192`) | `CoerceThisNS` | stay |
| `DefineOwnByIdLong`, `defineOwnByIdSlowPath` (`Interpreter-slowpaths.cpp:233-234`) | `DefineOwnById` | stay |
| `CallBuiltinLong`, `implCallBuiltin` (`:1023`, `:1047`) | `CallBuiltin` | stay |
| `GetBuiltinClosure` (`Interpreter.cpp:1399`) | `CallBuiltin` | by mistake, use the right name |
| `GetByValWithReceiver` (`Interpreter-slowpaths.cpp:788`) | `GetByIdWithReceiverLong` | by mistake, use the right name |
| `PutByValWithReceiver` when its first operand is not an object (`:879-881`) | `PutByValLoose` | by mistake, use the right name |
| `CreateDerivedClass`, `caseCreateClass` (`:114-132`) | `CreateBaseClass` | both move |
| `ReifyArgumentsStrict` (`Interpreter.cpp:2646-2666`) | `ReifyArgumentsLoose` | both move |

`ASSERT_EQUAL_LAYOUT` exists to declare such sharing. Two changes make it do that
for all of the above:

- `ASSERT_LAYOUT` (`lib/VM/InstLayout.inc:64`) also requires that both
  instructions are in the same level.
- The pairs that share on purpose and have no declaration get one: `LoadThisNS`
  and `CoerceThisNS`, `DefineOwnById` and `DefineOwnByIdLong`, `CallBuiltin` and
  `CallBuiltinLong`, `CreateBaseClass` and `CreateDerivedClass`.

For a use by mistake, in new code for example, there is a check at run time. In
builds with asserts, `O1REG(name)` to `O6REG(name)` check that the instruction at
`ip` is in the same level as `name`. There is no check if the instruction has a
breakpoint, which hides its first byte: the debugger can set one while the
instruction calls JavaScript, for example a getter. The check does not see an operand
that is not a register, such as the one of `GetBuiltinClosure`. The tests have to
cover those by their results.

### JIT

`Compiler::dispatch` (`JitCompiler.cpp:220`) switches on `getOpCode()`. The
emitters take a pointer to the instruction's struct and do not change.
`discoverBasicBlocks` uses `decodeInstruction`, which switches on `getOpCode()`.

The JIT stores `emittingIP` as the current instruction pointer before calls into the
runtime (`lib/VM/JIT/arm64/JitEmitter.cpp:593-599`), and `caseCreateClass` decodes
the instruction there. As in the interpreter, a saved instruction pointer always
points to the first byte, so to the prefix of an extended instruction. Nothing
points to the second byte.

### Debugger

A breakpoint replaces the first byte of an instruction with `Debugger` and saves
the byte (`lib/VM/CodeBlock.cpp:437-468`). For an extended instruction that is
the prefix, and the second byte stays in the bytecode. `getRealOpCode`
(`Debugger.cpp:115-127`) today treats the saved byte as an `Inst`. It will take
the first byte from the breakpoint or the bytecode, and if that is the prefix,
the second byte from the bytecode.

`breakAtPossibleNextInstructions` computes the size of the instruction from
`getRealOpCode` (`:90-91`), so stepping lands after the operands.

`Debugger` itself must stay in the first level: it has to fit in the first byte
of any instruction.

### Tools and other readers

- `listOpCodes` (`BytecodeDisassembler.cpp:1350-1370`) builds a function with
  every opcode. It loops over the values and pushes each as a byte. It has to
  skip `ExtPrefix` and write two bytes for an extended instruction.
- `BytecodeHasher` keeps the opcode in a `uint8_t` to classify operands (`:613`).
  It becomes an `OpCode`. The hash itself already takes the whole value.
- `LiteralBufferBuilder.cpp:305`, `BytecodeFormConverter.cpp:83,102`,
  `CodeBlock.cpp:100` and `hbc-attribute.cpp:362` only need `getOpCode()`.
- Programs outside this repository that parse `hbcdump -objdump-disassemble`
  see an instruction whose bytes start with the prefix. One that takes the first
  byte as the opcode has to be changed.

### Which instructions move

The first level has room after commit 2, so an instruction moves only if it
clearly costs nothing. All of these have to hold:

1. It is at most 0.1% of the instructions in each of A, B and F with `-O`.
2. It is at most 0.1% of the executed instructions in each of the 45 runs.
3. It is not a jump, a switch, a call (native ones included), `Ret`, `Debugger`,
   `MovLong` or `Unreachable`, which must have the value 0.
4. It is not an operation that programs outside this collection can have in an
   inner loop and that is not much more expensive than reaching an extended
   instruction. This keeps `Imul`, `ToUint32`, `BitNot`, the comparisons,
   `ThrowIfEmpty`, the access to environments and `arguments[i]`,
   `AsyncBreakCheck`, `super.x` (`GetByIdWithReceiverLong`, which has an inline
   cache), and everything with private names except creating them. No program in
   the collection uses private names in a loop. `PrivateIsIn` is part of every call
   of a private method, and `AddOwnPrivateBySym` of creating every object with a
   private field.
5. It is not the 32-bit form of a frequent instruction (`GetByIdLong`,
   `CreateClosureLongIndex`). In a program with enough strings or functions
   these are frequent.
6. It is not an instruction of typed code, `GetOwnBySlotIdxLong` and
   `PutOwnBySlotIdxLong` included. Two typed programs are too few to say that
   something is rare.
7. It does not share operands with a first-level instruction on purpose, see the
   table above.

18 instructions remain. The counts are uses in the `-O` bytecode, and the largest
share of the executed instructions in any run:

| Instruction | A | B | F | Executed |
|---|---|---|---|---|
| `CreateBaseClass` | 0 | 230 | 0 | 0.0096% |
| `CreateDerivedClass` | 0 | 372 | 0 | 0.0179% |
| `CreateGenerator` | 145 | 142 | 146 | < 0.0001% |
| `CreatePrivateName` | 0 | 134 | 0 | 0.0054% |
| `DeclareGlobalVar` | 4 | 4 | 0 | 0.0002% |
| `DefineOwnByIndex` | 12 | 11 | 1,287 | 0.0008% |
| `DefineOwnGetterSetterByVal` | 195 | 569 | 163 | 0.0185% |
| `DelByVal` | 226 | 230 | 170 | 0.0030% |
| `DirectEval` | 1 | 2 | 2 | 0 |
| `GetBuiltinClosure` | 9 | 122 | 2 | < 0.0001% |
| `GetByValWithReceiver` | 0 | 1 | 0 | 0 |
| `LoadConstBigInt` | 2 | 2 | 0 | 0 |
| `LoadParamLong` | 0 | 0 | 0 | 0 |
| `ProfilePoint` | 0 | 0 | 0 | 0 |
| `PutByValWithReceiver` | 0 | 0 | 0 | 0 |
| `ReifyArgumentsLoose` | 508 | 222 | 21 | 0.0841% (box2d) |
| `ReifyArgumentsStrict` | 115 | 65 | 1,705 | 0.0001% |
| `ToPropertyKey` | 0 | 121 | 0 | 0.0042% |
| Total, 1 byte each | 1,217 | 2,227 | 3,496 | |

The rules exclude some instructions that look rare in the applications alone.
`ThrowIfThisInitialized`, `LoadParentNoTraps` and `CreateThisForSuper` are 0.6%
to 0.7% each of what the widgets benchmark executes, because it creates objects
of derived classes. `GetPNameList` is 0.22% in the raytracer.

## Tests

Each test must fail for the reason given. That is checked by making the named
change to the code and running the test.

| Test | Commit | Fails if |
|---|---|---|
| `lit`, `-O`: bytecode of a `typeof` branch with a near and a far target | 1 | the short form is not used, or is used for the far target |
| `lit`, `-Od`: bytecode of a near backward, a far backward and a forward jump | 1 | `emitJmpTypeOfIsTo` has no range check, or uses the short form for a jump that is patched later |
| `lit`: results of taken and not taken jumps, forward and backward, both forms, `-O` and `-Od`, in the interpreter and with `-Xjit=force -Xjit-crash-on-error`, which fails if a function is not compiled | 1 | an offset is read with the wrong width or without its sign |
| `DebuggerTest`, the `JmpTypeOfIs` step tests, with a taken jump, for a near and a far target. The function has the expected form and not the other one | 1 | `findJumpTarget` misses a form: the step then does not stop at the target |
| Existing tests of the seven instructions, with new expectations | 2 | an emitter and a handler disagree on the width |
| `lit`, `-O` and `-Od`, interpreter and JIT: an object literal with the indices 300, 70000 and 3000000000 and values that are not constant. The bytecode has three `DefineOwnByIndex` with these indices, and the result is right | 2 | an emitter or a handler truncates the index or treats it as signed |
| `lit`, `-Od -eager`, interpreter and JIT: a generated program with more than 65,536 functions, BigInts and identifiers | 2 | a handler of one of the other instructions truncates the index. This leaves out `TryPutByIdLoose`, which the compilers never emit |
| Unit test: emit every instruction with distinct operand values, decode it, compare opcode, operands and size | 3 | the generator, the structs and `decodeInstruction` disagree |
| `lit`: `-objdump-disassemble` of extended instructions with operands that are not 0, their bytes and the address of the next instruction, and `-list-opcodes` | 3 | the operand walk starts at the wrong byte, or `listOpCodes` loses its position |
| `BytecodeFormConverterTest` with several `DeclareGlobalVar`, looking at the operands in delta form | 3 | the converter does not recognize an extended instruction |
| `lit`, debugger: breakpoint on an extended instruction, step over it, and the same when it throws and the function catches it | 3 | `getRealOpCode` ignores the second byte, or the size is one byte short |
| `lit`, debugger: an extended instruction calls a function that stops. Set a breakpoint on the instruction, step out | 3 | the assertion about levels does not expect the breakpoint, or `breakpointCaller` uses the wrong size |
| `lit`: results of all extended instructions, `-O` and `-Od`, interpreter and JIT. `super[k]` and `super[k] = v` also in an object whose prototype is `null`. An exception thrown by an extended instruction and caught in the same function. The JIT runs use `-Xjit=force -Xjit-crash-on-error`, and the dump shows that each function was compiled | 3 | a handler reads an operand where a first-level instruction has it, or an emitter writes the opcode as one byte |

For the last one, the opcode profiler shows that all of them except `ProfilePoint`
are executed. `ProfilePoint` only does something in a build with
`HERMESVM_PROFILER_BB`. It is checked once by hand there, with `hbcdump` reading the
profile.

## Verification

For each commit:

- `check-hermes` in the ASan build, and in a build with the debugger, memory
  instrumentation and the JIT.
- For commits 1 and 3, `check-hermes` with `HERMESVM_INDIRECT_THREADING=OFF`,
  with and without the debugger.
- For commit 3, `check-hermes` with the 60 dummy instructions, and a build with
  `HERMESVM_CRASH_TRACE`, `HERMESVM_PROFILER_OPCODE` and `HERMESVM_PROFILER_BB`.
- lit and unit tests on arm64, and the unit tests built for Apple platforms and
  with MSVC.
- The output of all programs in `test/hermes` with the old and the new build,
  interpreter and JIT.
- Release builds of the commit and its parent: instructions executed (callgrind)
  and time for Octane and startup of A and B, and the size of A, B and F. The
  hot handlers must not change in commit 3, since the dispatch of a first-level
  instruction is the same code.

`BYTECODE_VERSION` does not change, as for other changes of the instruction set on
this branch. It is raised when a release is cut (decision of the owner). Until then,
bytecode of this branch only works with a VM of the same revision, which is so
today.

## Alternatives

**A prefix that widens the operands**, like `Wide` in other engines. It would
replace all `Long` forms that have a short one, 48 opcodes. But 32-bit indices and
long jumps are frequent in large programs: F has 156,620 `NewObjectWithBufferLong`
and 79,109 `LoadConstStringLongIndex`. Each would be a byte larger and take a
second dispatch, and all of them need a second handler anyway.

**Merging the loose and strict variants** and reading the mode from the function.
This does not work, because a function can be inlined into one with the other
mode (`lib/Optimizer/Scalar/Inlining.cpp:182`).

**Moving more instructions.** `IteratorClose` and `CreateTopLevelEnvironment`
would each cost about 2 KB in A and B. There is no need for that with 58 values
free.
