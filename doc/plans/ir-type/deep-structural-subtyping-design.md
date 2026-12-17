# Deep structural subtyping — design

Status: design for owner review, 2026-11-17, revised the same day with the
owner's rulings on the first draft's conflicts and on 2026-12-15 after an
external review; the owner confirmed three of that review's points the
same day (marked "Owner-confirmed" in DS4 and DS10), and added two DS4
decisions while it was being built (contextual typing, TypedLib
`forEach`). Step 3 of the agreed order: (1) typed-mode bugs, (2)
typed FunctionCode (`typed-functioncode-design.md`), (3) deep structural
subtyping (D10 in `phase3-5-design.md`). Decisions marked "owner" were
settled by the owner (tmikov). Everything else follows from them and from
the code, or is called out as the builder's choice. Code references are to
this commit's parent, `d882b0fe0a98`. Built on 2026-12-15 and 2026-12-16
from `deep-structural-subtyping-plan.md`; the rulings made during the
build are recorded in the decisions. Text added by `[SH]: Document deep
structural subtyping` cites code at that commit.

## Intent

Give the IR's structural kinds (`Function`, `ExactObject`, `Tuple`,
`Array`) a subtype relation that is set inclusion and agrees with Flow's
cast-free assignability, and give class constructor values a nominal kind
of their own.

Why now:
- **The shallow relation needs workarounds.** Functions and exact objects
  are related only by id (D4, `TypeContext::isLeafSubtypeById`,
  `lib/IR/TypeContext.cpp:677-681`). When Flow accepts a flow between two
  of them, IRGen has nothing to express it with, so `narrowToFlowType`
  emits a trusted narrow (`lib/IRGen/ESTreeIRGen-expr.cpp:34-49`, from
  D130913112), and `intersectTy` approximates the meet of the pair (D9).
- **Precise runtime checks need it.** D10: a precise check must accept
  every value Flow accepts, and the optimizer's `isSubsetOf` must imply
  the check passes. This work makes the relation ready; it adds no
  runtime check.

## Goals

- Lowering is monotone: every cast-free Flow flow is an IR subset, so the
  trusted narrow on store can go, with no exception.
- The IR relation equals Flow's cast-free relation on lowered pairs,
  except on the recorded merges (DS3), where the IR may be looser.
- The relation is a partial order on equivalence classes (DS11),
  terminates on recursive types, and costs no measurable compile time
  (DS10).
- D9's approximation applies only to pairs that really overlap without a
  subtype relation.

## Non-goals

- Runtime checks, runtime type descriptors, and the strategy for values
  without descriptors (all D10 step 3, DS14). Casts to refined kinds keep
  checking object-ness only (D2).
- Publishing inferred return types to callers (option (d) of "Decided:
  inference does not replace the signature" in
  `typed-functioncode-design.md`).
- `Promise<T>` and generator types (dz `01a1cb5b-f083`), literal IR types,
  indexer types (D7), tuple variance (a Flow TODO,
  `lib/Sema/FlowChecker.cpp:3331`).
- Changing `areDisjoint` (D5 stays).

## Anti-goals

- **A non-monotone lowering.** If Flow accepts a flow without a cast and
  the lowered types are not subsets, IRGen has no instruction for the
  store once the narrow is gone (`ESTreeIRGen-expr.cpp:50-53`). Monotone
  lowering is what makes the narrow removable.
- **An unrecorded merge.** Lowering may map distinct Flow types to one IR
  type only when they denote the same set of runtime values, or when the
  IR deliberately does not distinguish them and the merge is recorded in
  DS3. A merge that loses a distinction the optimizer or a future runtime
  check needs is not allowed: the IR gains that distinction instead.
- **A recorded merge that outlives the checks it affects.** Where a merge
  makes the IR looser than Flow, that is not a soundness bug under set
  semantics (an IR type is a set of values), but each merge must be
  removed before a precise runtime check that depends on the distinction
  exists. DS3 names, for each merge, what it blocks.
- **An IR answer stricter than Flow's.** It is never unsound, but it costs
  casts, fails the differential test, and breaks monotonicity.
- **A second relation.** The optimizer, the verifier and the future
  runtime check use one relation (D10, "One relation, two places").

## Constraints

- **The algebra runs on reserved, unfilled entries.** Lowering of a
  recursive type reserves an entry, builds unions with its id, and fills
  it later (`beginStructuralLowering`,
  `lib/IRGen/ESTreeIRGen-typed-class.cpp:733-751`; the union arm of
  `flowTypeToIRType`, `:901-909`). The reserve factories promise that the
  algebra reads only the kind and the id of such an entry
  (`include/hermes/IR/TypeContext.h:775-781`, `:795-801`, `:839-847`,
  `:879-886`), and `ReservedUnfilledEntriesInAlgebra`
  (`unittests/IR/TypeContextTest.cpp:1707`) tests it. A deep relation
  reads payloads, so it must handle unfilled entries explicitly (DS10).
  Nothing marks an entry as unfilled today: a reserved `Function` looks
  like `() => notype` (`TypeContext.cpp:477-490`).
- **The algebra is `const`.** `isSubsetOf`, `isLeafSubtypeById` and
  `intersectLeafTy` are `const` (`TypeContext.h:1008, 1173, 1262`). A memo
  in `TypeContext` is therefore `mutable` state.
- **Reserved entries are never interned** (`TypeContext.h:776-777` and the
  other reserve comments). Two recursive types with the same IR structure
  can have different ids (DS9).
- **Exact-object fields share their element type with class fields**
  (`ExactObjectField`, `TypeContext.h:650-653`, used by `getClassFields`,
  `:764`). Class fields have no variance.
- **Lowering lives in `ESTreeIRGen`.** `flowTypeToIRType` and its helpers
  are members (`lib/IRGen/ESTreeIRGen.h:962-1005`) and their caches are
  `ESTreeIRGen` fields (`:637-656`). `canAFlowIntoB` is a `FlowChecker`
  member (`lib/Sema/FlowChecker.h:833-882`). A unit test can construct
  neither without a module and an AST (DS15).
- **Unit tests include public headers** (`hermes/...`); `HermesIRTests`
  links `hermesFrontend` (`unittests/IR/CMakeLists.txt:19-24`), which
  contains IRGen and links Sema (`lib/CMakeLists.txt:41-61`). CMake lists
  sources explicitly (`lib/CMakeLists.txt:41-49`,
  `lib/Sema/CMakeLists.txt:6-20`, `unittests/IR/CMakeLists.txt:6-17`);
  BUCK globs them (`BUCK:622-640`, `:1692-1693`).

## How Flow decides today

Every rule below is read from `FlowChecker::canAFlowIntoB`
(`lib/Sema/FlowChecker.cpp:3174-3588`). The IR rules mirror it. Bare line
numbers in this section are in `FlowChecker.cpp`.

- **Fast paths** (`:3182-3194`): identical `TypeInfo` flows; anything
  flows into `any` and `mixed`; `any` flows into anything with a cast;
  `empty` flows into anything.
- **Cycles** (`:3196-3215`): only nested relations (mode `Forbidden`)
  enter `CanFlowState::active` (`FlowChecker.h:825-829`); revisiting an
  active pair answers "flows, no cast". The outermost relation (mode
  `Allowed`, `FlowChecker.h:848-854`) may need a cast; nested positions
  reject any result that needs one.
- **Unions** (`:3217-3251`): a union flows iff every arm does; a value
  flows into a union iff it flows into some arm, or the union has an `any`
  or `mixed` arm.
- **Tuples** (`:3322-3338`): same length, elements `equals`.
- **Exact objects** (`:3340-3420`): with no indexer on either side, same
  field count, same names in order, and per field `valueFlows`
  (`:3347-3366`): a read-only or write-only source flows only into the
  same variance; an invariant destination needs `equals`; a read-only one
  needs a cast-free flow source→destination; a write-only one needs a
  cast-free flow destination→source.
- **Classes** (`:3309-3320`): nominal, along the superclass chain.
  `Array<T>` is a class specialization; specializations are cached by
  their type arguments under `equals` (`FlowChecker.h:40-53, 184-186`),
  so `Array<S>` flows into `Array<T>` iff `S` equals `T`.
- **Class constructors** (`:3278-3287`): compared as their classes.
- **Functions** (`:3422-3588`), in order:
  - equal async and generator flags (`:3433-3436`), same function kind
    (`:3438-3440`); untyped functions flow into each other
    (`:3442-3448`), native ones need the same signature (`:3450-3458`);
  - `this`: if `A` has one and `B` has none, no; if both have one, `B`'s
    must flow into `A`'s without a cast; if `A` has none, nothing is
    checked (`:3463-3477`);
  - fewer non-rest parameters in `A` than in `B`: needs a cast, and with
    a rest in `A` each extra parameter of `B` must flow into `A`'s rest
    element (`:3502-3519`); more: the first extra one must be optional,
    needs a cast, and with a rest in `B` its element must flow into each
    extra parameter (`:3520-3545`);
  - the common parameters are contravariant and cast-free; optional
    flags are not compared (`:3547-3554`);
  - rest present on one side only: needs a cast; on both: the elements
    are contravariant (`:3556-3570`); a rest type that is not an array
    makes the pair unrelated (`restElemOrNull`, `:3492-3500`);
  - the return type is covariant and cast-free (`:3573-3578`).
- **Literals** (`:3296-3304`): a literal flows into its base kind and into
  an equal literal.

`equals` is Flow's structural equality, co-inductive on cycles
(`TypeInfo::equals`, `lib/Sema/FlowContext.cpp:338-351`). It compares
function flags, `this`, each parameter's type, optional and rest flags,
and the return type (`:824-846`), and object fields with their variance
(`:760-786`). Nominal types compare by identity
(`include/hermes/Sema/FlowContext.h:168-170`).

## Decisions

### DS1. Set semantics and monotone lowering (owner)

**Decision.**
- An IR type denotes a set of runtime values; IR subtyping is set
  inclusion.
- Lowering Flow→IR is monotone: if Flow lets `A` flow into `B` without a
  cast, then `lower(A) ⊆ lower(B)`.
- Lowering may merge distinct Flow types only when they denote the same
  set, or when the IR deliberately does not distinguish them and the
  merge is recorded (DS3). Where a merge would lose a distinction the
  optimizer or a future runtime check needs, the IR gains that
  distinction (as for class constructors, DS8).
- The IR relation equals Flow's cast-free relation on lowered pairs except
  on recorded merges, where the IR may be looser. Each such merge is
  removed before a precise runtime check that depends on it exists.

**Rationale.** "Exactly Flow's relation" cannot hold where lowering is
lossy, and some of Flow's distinctions are not distinctions between value
sets (`any` and `mixed` differ only in Flow's cast rules). Set inclusion
is the relation the optimizer needs; monotonicity is the property the
narrow removal needs; recording each looser merge, with what it blocks,
keeps D10's "one relation" honest for the future runtime checks.

### DS2. The relation (owner)

**Decision.** On lowered types, `lower(A) <: lower(B)` iff
`canAFlowIntoB(A, B).canFlowWithoutCast()` (`FlowChecker.h:803-805`),
except on recorded merges (DS3). Pairs that Flow accepts only with a
checked cast are not IR subtypes. They keep their `CheckedTypeCastInst`.

**Arity changes are such pairs.** Flow lets a function type flow into one
with more parameters, drop optional parameters, or gain or lose a rest
parameter, but only with a cast (`FlowChecker.cpp:3502-3570`). D92861947
made them need a cast because they are unsound as a chain:

```js
type F2 = (x: number, y?: string) => void;
type F1 = (x: number) => void;
type F3 = (x: number, y?: number) => void;
```

`F2` flows into `F1` (drop the optional `y`) and `F1` into `F3` (add an
optional `y`). If both were subtypes, transitivity would make `F2 <: F3`,
and an `F2` closure would be called with a number for its string
parameter. Flow rejects `F2` into `F3` directly. A subtype relation must
be transitive (`SubsetIsPartialOrder`,
`unittests/IR/TypeContextTest.cpp:2752-2777`), so the cast-needing flows
cannot be subtypes.

**What happens to those casts today.** Flow wraps the expression in an
`ImplicitCheckedCastNode` (`FlowChecker::implicitCheckedCast`,
`FlowChecker.cpp:3678-3688`), and IRGen emits a `CheckedTypeCastInst` to
the lowered target type (`ESTreeIRGen-expr.cpp:245-250`). SH checks every
refined kind as an object (`lib/BCGen/SH/SH.cpp:2440-2451`); HBC lowers
the cast to `checkedTypeCast` with a typeof mask in which every object
kind is "object or function"
(`lib/BCGen/HBC/Passes/PeepholeLowering.cpp:20-43, 108-120`). Such casts,
like unchecked casts from `any`, are unimplemented functionality until the
runtime type system exists, not bugs.

### DS3. Merges and their verdicts (owner)

Every place where lowering maps distinct Flow types to one IR type, with
the owner's verdict. "Same set": the IR is right, nothing to remove.
"Recorded": the IR is deliberately looser; the merge must go before the
named runtime checks.

- **`any` and `mixed` → `any`** (`ESTreeIRGen-typed-class.cpp:897-900`).
  Same set: they differ only in Flow's static cast rules (`any` flows into
  anything with a cast, `mixed` does not flow at all,
  `FlowChecker.cpp:3185-3191`). The differential oracle maps `mixed` to
  `any` before asking Flow (DS16).
- **Union absorption.** IR unions drop an arm that is a subtype of
  another (`TypeContext.cpp:1221-1239`), so `Dog | Animal` is `Animal`.
  Flow's unions absorb only literals (`FlowContext.h:425-430`), and Flow's
  invariance is syntactic `equals` (`FlowChecker.cpp:3355-3357`, `:3332`),
  so Flow rejects `{x: Dog | Animal}` into `{x: Animal}` in both
  directions. Same set: the IR is right and Flow's syntactic comparison is
  stricter. The oracle accounts for it (DS16).
- **Omittable parameters flagged optional** (DS4). A canonical IR
  signature flags a parameter optional iff it is omittable, so
  `(x: T | void) => R` and `(x?: T | void) => R`, which Flow's `equals`
  tells apart (`FlowContext.cpp:836-837`), lower to one canonical
  signature (one id when interned; a reserved recursive one may have
  several, DS9). Same set, by DS4's semantics: both accept exactly the
  same calls. The oracle accounts for it (DS16).
- **Separately specialized recursive arrays.** Same set: Flow's
  specializations of recursive type arguments are not canonical, so
  `Array<{next: A}>` and `Array<{next: B}>`, with `A` and `B` the same
  recursive type built twice, are unrelated classes in Flow but equivalent
  arrays in the IR (DS7, DS9), and both denote the same set of runtime
  values, since an array carries no element type; the oracle unifies such
  specializations (DS16). Class constructors keyed by such arrays follow
  the instance merge: they are distinct closures at runtime, but one type
  for both is sound, because equivalence never folds `===` to true; only
  disjointness folds it (to false), and two constructors keyed by arrays
  are never disjoint (DS8).
- **Literals → base kind** (`ESTreeIRGen-typed-class.cpp:883-892`).
  Recorded: literal IR types are out of scope. Blocks precise checks that
  distinguish literal types.
- **`CPtr` and native functions → `number`**
  (`ESTreeIRGen-typed-class.cpp:889-892, 910-911`).
  Recorded: `CPtr` values are numbers at runtime. Blocks precise checks
  that distinguish them from numbers.
- **Exact objects with an indexer → `object`** (D7,
  `ESTreeIRGen-typed-class.cpp:848-849`).
  Recorded, out of scope. Blocks precise checks of indexer types; goes
  away with D7's dictionary kind.
- **Async and generator return annotations → `object`** (FC2,
  `ESTreeIRGen-typed-class.cpp:776-781`). Recorded; DS13.
- **Signatures whose rest parameter is not an array.** A rest parameter
  gets rest type `any` when it is a pattern (with only a warning,
  `FlowChecker.cpp:2795-2801`) or an identifier with neither an
  annotation nor an array constraint from the context (`:2773-2793`,
  through `constrainParam`, `:2695-2705`; no warning). A rest annotation
  that is not `Array<T>` is an error (`:2778-2782`). Flow relates such a
  signature without a cast only to itself, through the identity fast path
  (`:3182-3183`), and to `any`, `mixed` and unions with such an arm
  (`:3187-3188`, `:3233-3234`). Against another function type it cannot
  flow without a cast: a rest on one side only, or different non-rest
  counts, needs a cast or is rejected (`:3502-3545`, `:3556-3560`); with
  rests on both sides at equal counts, if the earlier checks pass,
  `restElemOrNull` fails for the non-array (`:3492-3500`, `:3561-3566`).
  The IR interns the lowered signature (`FunctionInternKey`,
  `TypeContext.h:404-455`), so the Flow copies of a non-recursive one are
  one IR type, related to itself; a recursive one, reserved, may have
  several ids (DS9), which the IR leaves unrelated, since DS5 rule 4
  relates a signature with a non-array rest only to its own id: stricter
  than equivalence, so sound. Recorded. Blocks precise checks of such
  signatures.
- **`empty` → `NoType`, a lowering change** (today `any`,
  `ESTreeIRGen-typed-class.cpp:897-900`).
  `NoType` is the IR's empty set; a separate kind would be a second name
  for the same set. With `any`, lowering is not monotone (`empty` flows
  into everything, `FlowChecker.cpp:3193-3194`; `any` is a subset of
  almost nothing). Where `empty` comes from: only
  `shadowClassTypeParams` (`FlowChecker.cpp:1571-1583`), which binds a
  class's type parameters to `empty` inside static members, and every use
  of such a parameter is an error that yields `any`
  (`FlowChecker.cpp:3031-3036`, `FlowChecker-scopetypes.cpp:598-603`).
  An `empty` annotation is rejected ("ft: unimplemented type annotation",
  `FlowChecker.cpp:2946-2950`). So no program that compiles lowers
  `empty` today. The builder still checks the consequences of a `NoType`
  in a signature:
  - TypeInference resets a parameter that is still `NoType` after
    inference to its pre-pass type, asserts that all call sites are known,
    and marks the function `unreachable`
    (`resetReturnAndParamNoTypesToPrePass`,
    `lib/Optimizer/Scalar/TypeInference.cpp:1162-1178`). A parameter whose
    signature type is `NoType` would hit that assertion in a function
    with unknown callers.
  - A return type that is still `NoType` is reset and the function marked
    `noReturn` (`:1180-1191`), which is right for a function that returns
    `empty`.
  - `getDefaultInitValue` gives `undefined` for `empty`
    (`ESTreeIRGen-typed-class.cpp:660-663`), which is not within
    `NoType`: a variable or field of type `empty` would fail the strict
    store check (`lib/IR/IRVerifier.cpp:990-1000`).
  - A `this` of type `empty` would lower to `NoType`, which DS5 rule 2
    and the verifier (`IRVerifier.cpp:405-411`) read as no `this`.

  Each needs a guard or a proof that it cannot happen; with no producer
  today, a lowering unit test (DS16) is the evidence.

  **When `empty` annotations land (ruling, 2026-12-15).** Every site
  where IRGen gives a value the lowering of its Flow type would then build
  a `NoType` instruction that has an output, which the verifier rejects
  (`IRVerifier.cpp:654-655`):
  - call results, typed by the lowered return type
    (`ESTreeIRGen-expr.cpp:1100-1103`, `:1325`);
  - the `CheckedTypeCastInst` of `narrowToFlowType`, to the lowered Flow
    type (`ESTreeIRGen-expr.cpp:27, 62`), which the value of every
    expression goes through (`genExpression`, `:84-86`), variable loads
    included;
  - the `LoadParamInst` of an `empty` parameter, which has the type of
    its `JSDynamicParam`, the lowered Flow type
    (`ESTreeIRGen-func.cpp:1224-1230`, `Instrs.h:4838-4841`);
  - member loads typed by the lowered field type: the `PrLoadInst` of an
    exact-object field (`ESTreeIRGen-expr.cpp:1523-1527`), the
    `ThrowIfInst` that `emitTypedFieldLoad` puts on a class field load
    (`NoType` takes its IDZ path, `TypeContext.cpp:1239-1245`), whose
    result is the field type (`ESTreeIRGen-expr.cpp:1779-1794`,
    `IRBuilder.cpp:850`), and `LoadPropertyInst`
    (`ESTreeIRGen-expr.cpp:1395`).

  Before such annotations are accepted, each site must treat a `NoType`
  result as unreachable, for example by emitting the instruction with an
  `any` result and an `UnreachableInst` after it (for a call, marking it
  `noReturn` is the other choice the ruling names). Nothing implements this
  now: no program lowers `empty` (above).

### DS4. Optional and omittable parameters; fix Flow's hole (owner)

**Semantics (owner).**
- `x?: T` means a caller may leave the argument out. The parameter's type
  is `T`; it does not include `undefined`. Inside the body `x` has type
  `T | void`; that is how the function tells whether the argument was
  passed, and it is not part of the signature. So `f1(x?: number)` rejects
  `f1(undefined)`; that is correct, not a bug.
- A parameter is **omittable** iff it is optional or `void` flows into its
  type. This is Flow's existing call-site predicate `paramOmittable`
  (`FlowChecker-expr.cpp:4149-4152`): `f2(x: number | void)` may be called
  as `f2()`. The call-site rules do not change.

**The hole.** At equal arity Flow compares only parameter types
(`FlowChecker.cpp:3547-3554`), ignoring the optional flags. So
`(x: number) => number` flows, without a cast, into
`(x?: number) => number`, whose callers may leave the argument out. A
shermes build from 2026-11-12 compiled such a program and failed a
checked cast at run time instead of reporting a type error.

**The rule (Flow).** Function `A` flows into function type `B` only if,
at each fixed parameter position `i` both have (the common-parameter loop,
`FlowChecker.cpp:3547-3554`):
1. `p_i(B)` flows into `p_i(A)` without a cast (unchanged; bare types, no
   `| void` is added);
2. new: if `p_i(B)` is omittable, `p_i(A)` must be omittable. If not, the
   flow is rejected outright, like a type mismatch, not a checked cast.

The "drop an extra parameter" arity branch (`if (!extraParam.optional)`,
`FlowChecker.cpp:3520-3529`) uses the same omittable predicate, so Flow
has one notion of omittable, and applies it to every parameter it drops,
positions `bNonRest` to `aNonRest - 1` of `A`: if one is not omittable,
the flow is rejected. Today the branch checks only the first dropped
parameter. That is not enough: the "optional params must be last" check
covers identifiers only (`FlowChecker.cpp:2719-2723`), so a required
destructuring parameter may follow an optional or defaulted one
(`:2718-2753`, `:2802-2809`); and a parameter omittable through `void`
sets no flag, so `(x: number | void, y: number)` is accepted too. With
the first dropped parameter alone, `m(x: number | void, y: number)` would
be a valid override of `m()`: `canAOverrideB` accepts results that need a
cast (`.canFlow`, `FlowChecker.h:890-899`) and an override emits no cast,
so a call through the base would reach the override without `y`.
(`m(x: number = 1, {v}: {v: number})` overriding `m()` passes today.)
When every dropped parameter is omittable, the branch still needs a
checked cast, as today, and its rest-element checks stay. The other arity
and rest rules are unchanged; those pairs still need a cast.
**Owner-confirmed (2026-12-15):** requiring every dropped parameter to be
omittable also rejects `m(x: number = 1, {v}: {v: number})` as an override
of `m()`, which Flow accepts today; kept, because it closes the override
hole.

Expected results, each a Sema test:

| A (source)                | B (target)               | result         |
|---------------------------|--------------------------|----------------|
| `(x: number) => R`        | `(x?: number) => R`      | rejected (closes the hole; was cast-free) |
| `(x?: number) => R`       | `(x: number) => R`       | ok, no cast    |
| `(x: number \| void) => R` | `(x?: number) => R`     | ok, no cast    |
| `(x?: number) => R`       | `(x: number \| void) => R` | rejected (`void` does not flow into `number`) |
| `(x?: number \| void) => R` | `(x: number \| void) => R` | ok both ways |

The old hole repro (`const g: (x?: number) => number = f` with
`f(x: number)`) becomes a compile error; existing tests that relied on it
are updated. Call sites are unchanged: `f1()` is accepted, `f1(undefined)`
rejected, `f2()` accepted. The drop-a-parameter branch gets its own Sema
tests: `(x: number | void, y: number) => R` into `() => R` is rejected
(`y` is dropped and not omittable), `(x: number | void, y?: string) => R`
into `() => R` needs a cast; as overrides of `m(): R`,
`m(x: number | void, y: number)` and `m(x: number = 1, {v}: {v: number})`
are rejected and `m(x: number | void, y?: string)` is accepted.

**Consequence: an optional parameter that callers cannot omit.** Rule 2
compares positions, while a call may leave out only a suffix of omittable
parameters (`FlowChecker-expr.cpp:4164-4185`). The two differ only for an
optional or defaulted parameter followed by a required destructuring
parameter, as in `b(x: number = 1, {v}: {v: number})` or
`b(x?: number, {v}: {v: number})`: `x` is optional, but a call must pass
it to reach the second argument. (A `p_i(B)` omittable through `void`
already forces `p_i(A)` to accept `void` under rule 1, and a required
identifier cannot follow an optional parameter.) So
`a(x: number, {v}: {v: number})`, which flows into `b`'s type today, is
rejected: stricter than necessary, sound, and the IR agrees (DS5 rule 3;
`b`'s `x` is flagged optional). Comparing suffixes instead would change
what the IR flag means as well, and `b`'s `x`, whose parameter value is
typed `number | undefined` (`ESTreeIRGen-func.cpp:1224-1226`), is
admitted by the verifier only for an optional signature parameter
(`IRVerifier.cpp:414-424`). A Sema test pins the rejection (`let g = b;
g = a;`). Relaxing it is a separate decision. **Owner-confirmed
(2026-12-15):** rejecting `a`'s type flowing into `b`'s, which Flow
accepts today, is kept as deliberate, sound strictness.

**Builder's choice:** a shared helper for the omittable predicate, so the
call-site check and `canAFlowIntoB` cannot drift apart.

**Contextual typing inherits the flag (owner, 2026-12-15).** An
unannotated parameter that takes its type from the expected (contextual)
function type also takes that parameter's optional flag
(`parseFunctionType`, `FlowChecker.cpp:2718-2731`, which today copies only
the type). So `(x) => …` checked against `(x?: number) => void` is typed
`(x?: number) => …`, and inside the body `x` has the optional parameter's
body type, `number | void`, as for a declared `x?: number` (the body type
follows the flag, `:1971-1975`). Without it, the rule above rejects the
idiomatic unannotated callback: its parameter would get the context's type
but stay required. Only unannotated parameters inherit: an annotated
`x: number` stays required and is rejected against `x?: number`.
Defaulted parameters are optional already and keep their behavior. The IR
follows from the Flow type: the lowered signature flags the parameter
optional, and IRGen types its value `T | undefined`
(`ESTreeIRGen-func.cpp:1224-1226`).

**Builder's choice:** only identifiers inherit. An unannotated
destructuring parameter keeps its flag (required), so it is rejected
against an optional context parameter: destructuring `undefined` throws.

**TypedLib `forEach` (owner, 2026-12-15).** `Map.forEach` and
`Set.forEach` declare their callbacks as
`(v: V, k?: K, m?: Map<K, V>) => any` and `(v: T, k?: T, s?: Set<T>) => any`
(`lib/TypedLib/03-map.js:55`, `04-set.js:49`), although both always pass
all three arguments. Under the rule above that rejects every callback that
requires the key, such as `(value: Component[], key: number) => …` in
`benchmarks/widgets/simple-classes/widgets.js:226` and
`test/hermes/flow/widgets.js:230`. The callback parameters become
required: `(v: V, k: K, m: Map<K, V>) => any` and
`(v: T, k: T, s: Set<T>) => any`. A callback with fewer parameters
(`v => …`) still flows, with a checked cast (the arity rule).

**Canonical IR signatures.** In an IR signature a parameter is optional
iff it is omittable. Building a signature sets the optional flag on a
required parameter whose type includes `undefined`. The type stays as
written: `undefined` is not stripped, because `(x?: number)` and
`(x: number | undefined)` are different types. Every producer does it: the
Flow-to-IR lowering (`lowerTypedFunction`,
`ESTreeIRGen-typed-class.cpp:770-805`), the FC9 inner-generator signature
(`LowerGeneratorFunction.cpp:202-210`) and the FC10 synthesized signatures
(`ESTreeIRGen-typed-class.cpp:355`, `ESTreeIRGen-func.cpp:240, 1357`).

**Builder's choice:** do it once in the `TypeContext` signature factories
(`createFunction`, `fillFunction`, `TypeContext.cpp:492, 518`) if that works
for recursive and reserved types. It should: whether a type includes
`undefined` is decided by its arms, and a reserved entry is a refined kind,
never `undefined`. A verifier or `TypeContext` assert checks that no
signature has a required parameter whose type includes `undefined`.

**Assumption, recorded.** Leaving out the argument of an omittable
parameter that is not flagged optional in the source (its type includes
`undefined`) means passing `undefined`. A future typed calling convention
must keep that, by having the caller or the callee supply `undefined`.

### DS5. Functions (owner)

**Decision.** `Function(A) <: Function(B)` iff all of:
1. equal `isAsync` and equal `isGenerator`;
2. `this`: if `A` has a `this` type and `B` has none, no; if both have
   one, `this(B) <: this(A)`; if `A` has none, no condition. (An absent
   `this` is `NoType`, `TypeContext.h:862-863`,
   `ESTreeIRGen-typed-class.cpp:782-783`.)
3. the same number of non-rest parameters, and for each `i`:
   `p_i(B) <: p_i(A)` on the bare parameter types, and `opt_i(B)` implies
   `opt_i(A)` (DS4; signatures are canonical, so the flag means
   omittable);
4. a rest type on both or on neither; on both, the rest types are arrays
   and `elem(rest(B)) <: elem(rest(A))`; if either rest type is not an
   array, no (same id aside, DS3);
5. `return(A) <: return(B)`.

Every component relation is this same relation. `untypedFunction` stays
unrelated to every `Function` (FC6), as in Flow
(`FlowChecker.cpp:3438-3440`).

**Derivation.** Rules 3 and 4 are Flow's rule minus everything that sets
`needCheckedCast`: when the non-rest counts differ, or one side has a rest
parameter, Flow rejects or needs a cast (`FlowChecker.cpp:3502-3570`), and
neither is a subtype. The checks inside those branches only decide between
"reject" and "cast", the same answer here. Rule 3's flag condition is DS4's
new Flow rule on canonical signatures.

**The IR rest type is the array, not its element.** `lowerTypedFunction`
stores the lowered type of the rest parameter
(`ESTreeIRGen-typed-class.cpp:786-791`), e.g. `array(number)`, printed as
`...array(number)` (`TypeContext.h:1066-1068`). (The original design meant
the element type, `ir-type-system-v2-design.md:283-285`.) Rule 4 takes the
element of `array(T)`.

### DS6. Exact objects: field variance in the IR (owner; reverses D8)

**Decision.**
- **Representation.** An IR exact-object field records its variance:
  invariant, read-only (`+x`) or write-only (`-x`). The variance is part
  of the intern key, so `{x: number}`, `{+x: number}` and `{-x: number}`
  are three ids. Lowering copies Flow's `FieldVariance`
  (`FlowContext.h:576-600`). The printer marks it:
  `exactObject(+x: number)`, `exactObject(-x: number)`.
- **Relation.** `ExactObject(A) <: ExactObject(B)` iff they have the same
  number of fields, the same names in the same order, and for each field:
  - a read-only or write-only source field matches only a destination
    field of the same variance;
  - invariant destination: the field types are equivalent (DS9);
  - read-only destination: `type(A) <: type(B)`;
  - write-only destination: `type(B) <: type(A)`.
- **No width subtyping**, as in Flow (`FlowChecker.cpp:3402-3410`).
- **D7 unchanged** (DS3).

**Builder's choice:** how variance is stored. `ExactObjectField` is
shared with class fields (`TypeContext.h:650-653`), which are always
invariant: either add a variance member that classes leave invariant, or
give exact objects their own field record. `ExactObjectInternKey`
(`TypeContext.h:359-402`) gains the variance either way.

**What D8's constraint becomes.** With variance in the type, the type of
an invariant or read-only field is an upper bound on what the field holds;
a write-only field's is not. Code that bounds a field's value by the
field's type must therefore leave write-only fields out. One consumer does
so today: IRGen sets the `nonPointer` flag of a `PrStoreInst`, "both the
old and new value are non-pointers" (`Instrs.h:5638-5639`), from the type
of the field stored to (`ESTreeIRGen-expr.cpp:1921-1924`). A write-only
field's type bounds the new value but not the old one: through
`{-x: number}` over a `{x: number | string}` object, the old value can be
a string. So the flag is false for a write-only field. Nothing reads the
flag yet; dz `01a27f63-dd95` records the SH store helpers that should.
IRGen types member loads from the Flow type
(`ESTreeIRGen-expr.cpp:1523-1527`), and Flow forbids reading a
write-only field. This work adds no other consumer.

### DS7. Tuples, arrays and classes (owner for tuples and arrays)

**Decision.**
- `Tuple(A) <: Tuple(B)` iff same length and each element pair is
  equivalent (DS9).
- `Array(S) <: Array(T)` iff `S` and `T` are equivalent (DS9): arrays are
  generic class specializations, nominal per type argument
  (`FlowChecker.h:40-53`).
- `ClassInstance` stays nominal (D4, D6), plus what monotonicity
  requires: a class whose superclass chain reaches an `Array<T>`
  specialization is a subtype of every `array(T')` with `T'` equivalent
  to `T` (DS9).

**Why the class addition.** `class Foo extends Array<number> {}` is
supported (instances are fast arrays, `FlowContext.h:1535-1543`), and Flow
lets a `Foo` flow into `number[]` (`FlowChecker.cpp:3309-3320`). The IR
reserves `Foo` with the lowered superclass `array(number)`
(`ESTreeIRGen-typed-class.cpp:936-947`), but `isSubclass` stops at the
first non-class entry (`TypeContext.cpp:651-657`), and a class is never a
subtype of an array (`:677-681`). Today the narrow on store covers the
pair (they are not disjoint, `:706-709`).

### DS8. A nominal kind for class constructor values (owner)

**Decision.** A new refined kind, `classConstructor(C)`: the constructor
closure of class `C`, the value one applies `new` to. (The name is the
builder's choice if another fits the existing naming better.)
- **Algebra.** It is a subtype of `object` and an object kind for D2.
  `classConstructor(B) <: classConstructor(A)` iff `B`'s instance type is
  a subclass of `A`'s, transitively, along the chain of DS7: covariant in
  the class, as Flow compares class constructors
  (`FlowChecker.cpp:3278-3287`). As a set, `classConstructor(K)` holds
  the constructors of `K` and of `K`'s subclasses. Disjointness and
  intersection follow `ClassInstance` today: two class constructors of
  unrelated classes are disjoint (as two unrelated classes are,
  `TypeContext.cpp:697-699`), and their intersection is `NoType`.
  Unrelatedness must be established; for two `ClassInstance` keys it is
  the superclass chain, known from the reservation. Two cases differ:
  - **Two `Array<T>` keys always overlap** (ruling, 2026-12-15; rationale
    corrected 2026-12-16). `classConstructor(array(S))` and
    `classConstructor(array(T))` are never disjoint, whatever `S` and `T`,
    and their intersection is D9's first operand. Their subtyping is
    unchanged. The rule is conservative. Each `Array<T>` specialization
    does have a constructor closure of its own (TypedLib emits one per
    specialization: `%Array`, `%"Array 1#"`, …). But separately
    specialized `Array<T>` classes can have equivalent element types,
    which the IR treats as equivalent arrays (DS7, DS9; e.g. the recursive
    `Array<{next: A}>` and `Array<{next: B}>`), so the IR cannot reliably
    tell their constructors apart. Treating them as overlapping is always
    sound.
  - **A class whose chain ends at `array(S)` against an `array(T)` key**
    (`class Foo extends Array<number>` against `Array<string>`): `Foo` is
    not a subclass of `Array<string>`, so the pair is disjoint once
    `array(S)` and `array(T)` are established as unrelated, which takes
    the element types. An answer by id on an unfilled entry (DS10) does
    not establish it; until it is established the pair may overlap and
    its intersection is D9's first operand.

  Against any other refined kind (`classInstance`, `function`,
  `untypedFunction`, the structural kinds) it is neither a subtype nor
  disjoint (D5), and the intersection is D9's first operand. It is
  unrelated to every `Function(S)`, as in Flow
  (`FlowChecker.cpp:3278-3281, 3289-3292`).
- **Interning.** One entry per class, keyed by the lowered instance type
  (the `ClassInstance`, created or reserved; D6). An `Array<T>`
  specialization's instance type is `array(T)`
  (`ESTreeIRGen-typed-class.cpp:923-924`), so the key is the lowered
  instance type, whatever its kind.
- **Lowering.** Flow's `ClassConstructor` lowers to
  `classConstructor(C)`, with or without an explicit constructor. Today it
  lowers to the constructor's signature, or to `object` without one
  (`ESTreeIRGen-typed-class.cpp:964-974`).
- **Closures.** The closure of a typed class's constructor gets
  `classConstructor(C)` instead of the derived `Function(S)`:
  - the explicit constructor (`genFunctionExpression`,
    `ESTreeIRGen-typed-class.cpp:158-163`) and the implicit one
    (`genTypedImplicitConstructor`, `:166`, its `CreateFunctionInst` at
    `:527`), stored into the class variable at `:168`;
  - the constructor of a typed class expression, which the legacy class
    lowering compiles and whose closure is the `CreateClassInst`
    (`ESTreeIRGen-legacy-class.cpp:455-456`; Flow gives the expression a
    `ClassConstructor` type, `FlowChecker.cpp:1353-1354, 1368`). Its explicit
    constructor has typed code; its implicit one
    (`genLegacyImplicitConstructor`,
    `ESTreeIRGen-legacy-class.cpp:875-884`) has untyped code
    (`IR.cpp:224`) and no signature, and its `CreateClassInst` gets
    `classConstructor(C)` all the same. The mark (below) comes from the
    class expression's Flow type and is set on the constructor `Function`
    before the `CreateClassInst` is built.

  So a class expression that Flow types as a `ClassConstructor` gets
  `classConstructor(C)` on its `CreateClassInst`, with an explicit or an
  implicit constructor, while its code keeps its FC1 typing
  (`functionCode(S)`, or FC6's `functionCode(untyped)`). A class that the
  legacy lowering compiles without such a Flow type is not marked: its
  closure type stays derived from its code (FC1, FC6). Those are every
  class declaration and class expression compiled without `-typed`, for
  which the driver gives IRGen no Flow types
  (`tools/shermes/shermes.cpp:971`,
  `lib/CompilerDriver/CompilerDriver.cpp:2099`), and in typed mode a class
  declaration whose declaration has no `ClassConstructor` type, which
  `genClassDeclaration` sends to the legacy lowering
  (`ESTreeIRGen-typed-class.cpp:72-81`). The checker gives that type to
  every class declaration it checks (`FlowChecker.cpp:1390-1404`) and to
  every class expression it accepts (`:1346-1368`), so in typed mode the
  legacy lowering compiles no class without it.
- **Amends FC1 for constructors.** The code value keeps its type
  (`functionCode(S)`, or `functionCode(untyped)` for a legacy implicit
  constructor); only the closure type differs. Today the closure type is
  derived from the code type alone (`Function::getFunctionType` and
  `findFunctionType`, `lib/IR/IR.cpp:254-270`), and both closure
  instructions and TypeInference use it (`Instrs.h:1121, 1154`;
  `TypeInference.cpp:725-737`). IRGen marks the constructor `Function` of
  typed class `C` right after creating it, before any closure, and creates
  `classConstructor(C)` then; `getFunctionType` and `findFunctionType`
  return it for a marked function. `findFunctionType` must still create no
  type (the verifier relies on it). **Builder's choice:** a `Function`
  member or a side table. The mark is added to the function's IR hash next
  to its code type (`lib/IR/IRHash.cpp:251-252`).
- **FC5 rule.** Every closure of a marked function is within
  `classConstructor(C)`, whatever its code type; for other functions the
  rule is unchanged. The check stays in `visitBaseCreateCallableInst`
  (`IRVerifier.cpp:1072-1085`), which reads `findFunctionType`.
- **Follow-on types.** A static method's `this` is the class constructor
  type in Flow (`FlowChecker.cpp:962-975`), so it lowers to
  `classConstructor(C)`. The static initializer's signature takes the
  closure's type (`consFunction->getType()`,
  `ESTreeIRGen-typed-class.cpp:245-246`), so it follows. FC10's remark
  that a constructor without an explicit signature lowers to `object`
  (`typed-functioncode-design.md:396-398`) no longer holds.

**Rationale.** A constructor's `this` is not chosen by the caller. Its
Flow signature has its class as `this` (`FlowChecker.cpp:843-849`), and
lowering a constructor value to that signature makes DS5 relate
constructors contravariantly in the class (`this(B) <: this(A)` is
required for `B`'s constructor to be a subtype of `A`'s), the opposite of
Flow. Lowering would not be monotone, and removing the narrow would break

```js
function main(): void {
  class A { constructor(x: number) {} }
  class B extends A { constructor(x: number) { super(x); } }
  let c = A;
  c = B;
}
```

which Flow accepts (the local `c`'s type is inferred from its
initializer, `FlowChecker.cpp:2426-2434, 2458-2464`; a global property's
would be `any`, `:2449-2457`; the checker has no annotation syntax for a
class-constructor type, `:2886-2950`).

**Typed `new` does not read the constructor value's IR type.**
`genNewExpr` takes the class from the callee's Flow type, allocates with
it and calls its constructor function as the known target
(`ESTreeIRGen-expr.cpp:3366-3438`: lookup `:3382-3388`, allocation
`:3393-3416`, call `:3423-3437`); the closure is only the callee and
`new.target` operand. (The same code shows a separate, older problem: for
`new c(1)` with `c = B` as above, the allocation is `A`'s, so `B`'s
constructor runs on an `A` object at `-O0` and never runs at `-O`, where
the call is resolved to `A`'s constructor. dz `01a27833-c96c` records it,
reproduced on 2026-11-17; out of scope here.)

**Consumer audit.** One more refined kind, the same audit as each Phase
3–5 kind: it falls inside the refined range (`TypeContext.h:56-63`) used
by `isRefinedKind`; SH lists the refined kinds it checks as objects
(`SH.cpp:2440-2451`), the only switch on refined kinds outside
`TypeContext.cpp`; HBC goes through `canBeObject`
(`PeepholeLowering.cpp:37-41`); the verifier, InstSimplify, the Auditor,
IREval and TypeInference use subset queries.

### DS9. Equivalence instead of unique ids (owner)

**Decision.** Ids are representations of types, and several ids can denote
the same set. Every type operation respects that; the lowering is not made
canonical in this work.
- **Equivalence.** `A ≡ B` iff `A <: B` and `B <: A`. On ids the subtype
  relation is a preorder; on equivalence classes it is the partial order
  (DS11). No global representative is computed: where an operation must
  choose among equivalent operands or arms, it keeps the smallest id, the
  **representative** of those at hand.
- **Union normalization** keeps one arm per maximal class: an arm is
  dropped if another arm contains it strictly, or is equivalent to it and
  has a smaller id. The changes:
  - the cross-input pass of `createUnionImpl` (`TypeContext.cpp:1221-1239`)
    and the all-pairs pass of `createUnionFromLeafArms` (`:1344-1358`).
    Today both drop an arm that is a subtype of another, so of two
    equivalent arms both would go;
  - `createUnionImpl` assumes that the arms within each input are already
    normalized (`:1221-1222`). A union built before a fill may not be
    (DS10): for `U = L1 | L2` with `L1 ≡ L2` after the fill,
    `unionTy(U, number)` would build a new union that keeps both. It
    normalizes across all the arms of an input that may be stale
    (builder's choice how to tell; all inputs is correct too). As built,
    a union entry is marked stale when an answer its normalization used
    was answered by id on an unfilled entry
    (`TypeEntry::union_.mayBeStale`), and the mark is cleared when the
    same arms are normalized again with resolved answers. The arms of a
    union that is not stale are pairwise unrelated for good, so
    `createUnionImpl` compares them only with the other input's arms
    (`createUnionFromGroupedArms`). Normalizing across all the arms of
    every input, as first built, made a lowered union of `n` arms cost
    about `n³/3` checks (DS10, **Union width**);
  - `unionTy`'s shortcuts (`:1291-1294`) return the smaller id when each
    operand is a subset of the other. Today they return `b`, so the result
    depends on the argument order. As first built, the shortcut for one
    operand that is a subset of the other still returned the other one when
    it held an arm equivalent to an arm of the subset by a larger id, so
    the type of a phi depended on the order of its operands (`null|RB` for
    one where `null|RA` was declared; the Codex code review). Now the
    shortcut returns an operand only if it is the union of the two
    (`absorbsSubset`), and otherwise the union is built and keeps the
    smaller id. Nor does it return a stale union as it is, since that
    union's arms may have become related after it was built (DS10): with
    `U = A | B` built while the arrays `A` and `B` were unfilled and a fill
    that made them equivalent, `unionTy(A, U)` returned `U` and
    `unionTy(U, A)` returned `A` (the Codex re-read,
    `DeepSubtypeTest.UnionTyStaleUnionOrderIndependent`). So
    `unionTy(a, b)` is the union `unionOf` builds from the same operands,
    in either order (`DeepSubtypeTest.UnionTyOrderIndependent`), except at
    its identity and `NoType` shortcuts, which return their operand as it
    is, even a stale union: `unionTy(U, U)` and `unionTy(U, NoType)` are
    `U`, where `unionOf({U, U})` and `unionOf({U})` normalize it to `A`, an
    equivalent id; neither result depends on the order of the operands. Of
    two equivalent unions whose arms have different representatives it
    keeps the smallest id of each class, which can be neither operand.

  Each extra test costs one more memoized query.
- **Intersection.** `intersectLeafTy` (`TypeContext.cpp:1298-1307`)
  returns the smaller id of equivalent leaves. `intersectTy`'s union path
  (`:1452-1457`) tests a subset in both directions before the arm-by-arm
  meet: a mutual subset gives the smaller id, a one-way subset the subset
  operand. Today it tests only `b <: a`: with `L1 ≡ L2` and `L1` the
  smaller id, `intersectTy(L2, L1 | number)` meets arm by arm and returns
  `L1`, while the reverse call returns `L2`. So for operands related in
  either direction the result does not depend on the argument order, and
  TypeInference's change detection settles. (For overlapping leaves that
  are not related, D9 still returns the first operand, DS12.)
- **`isProperSubsetOf`** (`TypeContext.cpp:983-985`) becomes one-way
  subtyping, `a <: b` and not `b <: a`. Today it is `a != b && a <: b`,
  true in both directions for equivalent ids.
- **Invariant positions** (invariant exact-object fields, tuple elements,
  array elements) compare with `≡`: a mutable slot must hold exactly the
  same set of values. `≡` differs from Flow's `equals` only where DS1 and
  DS3 already let the IR be looser: the recorded merges, union absorption,
  and DS4's canonical optional flags. There is no separate structural
  equality and no second recursive algorithm.
- **`TypeContext::equivalent(a, b)`** is the API for code that means "the
  same type". Today `lib/` compares two non-constant types with `==` or
  `!=` only in ways that are safe as they are: change detection
  (`TypeInference.cpp:405, 443, 1022, 1068, 1093, 1105, 1118`,
  `InstSimplify.cpp:1091`); guards before an update
  (`TypeInference.cpp:1115, 1226`); asserts that hold by construction (a
  load's type is its variable's or stack slot's type,
  `IRVerifier.cpp:1011-1014, 1028-1031`; `LowerGeneratorFunction.cpp:300`);
  a fast path before `isSubsetOf` (`ESTreeIRGen-expr.cpp:31`); and
  comparisons of known primitive types (`InstSimplify.cpp:460, 486`).

**Why ids are not unique.**
- **Recursive types that differ only by a merge.** Reserved entries are
  never interned (`TypeContext.h:776-777`), and the lowering maps are
  keyed by Flow equality (`FlowTypeStructuralInfo`,
  `ESTreeIRGen-typed-class.cpp:722-731`), so two recursive types that Flow
  tells apart but that lower to the same IR structure get two entries.
  The common case is a recursive union whose variants differ only in a
  literal tag:

  ```js
  type Expr = {op: "neg", arg: Expr} | {op: "not", arg: Expr}
            | {op: "num", val: number};
  ```

  Literals lower to `string` (DS3), so the first two variants are the same
  IR structure under two reserved ids. With today's normalization deep
  subtyping would drop both, and `Expr` would keep only its third
  variant. Rarer sources: recursive types that differ only by `any`
  versus `mixed`, `CPtr`, async return types (DS13) or the omittable flag.
- **Unions built while an entry is unfilled** (DS10).
- **Not lowering order.** dz `01a1c623-7eed` asked whether it is one;
  `[SH]: Test lowering order of recursive types` found that it is not
  (below).

**dz `01a1c623-7eed` (owner; resolved).** The issue asked whether two
Flow-equal recursive types can get different ids depending on lowering
order. Reading the code: the in-progress and finished maps are both keyed
by Flow equality (`lib/IRGen/FlowTypeLowering.cpp:77-112`), so a type equal
to one being lowered shares its reserved entry, and one equal to a
finished type reuses its id. Implementation step 4 wrote the test the
issue asks for, `FlowLoweringTest.RecursiveDedupIsOrderIndependent`
(`unittests/IR/FlowLoweringTest.cpp:215-282`, in `[SH]: Test lowering
order of recursive types`): `type F = (x: number) => F` built twice, a
mutually recursive pair Flow-equal to it, and `(x: F2) => F1`, lowered in
each order and inside one tuple, always share one id. It found no order
dependence, so nothing was fixed, and the issue is closed as wontfix.
Under this decision an order dependence would not have been a soundness
problem; a fix would only have kept ids stable.

**Canonical ids are a follow-up (owner).** Canonical ids by construction
(lower each recursive cluster into a scratch graph, merge equivalent nodes,
intern by canonical form) are right in principle. They are not needed for
soundness once the operations respect `≡`; duplicate ids then cost only
printing differences and missed `==` fast paths. Building them needs the
subtyping engine on scratch graphs, because equivalence decides which
union arms survive. Filed as dz `01a27822-f6b9`, to be done when
runtime type descriptors (D10 step 3) want descriptor identity, when
literal IR types remove the main source of duplicates, or when a consumer
needs `==` to mean type equality.

**Alternatives rejected.**
- **Fix union normalization only:** necessary, but intersection and
  invariant positions would still assume unique ids.
- **Key the lowering cache by Flow equality modulo the merges:** repeats
  every lowering merge in a second place, and still misses unions built
  before a fill.
- **Lower recursive structural types to `object`:** not monotone. With a
  read-only field, `A = {+next: A | null}` flows into `{+next: mixed}` in
  Flow, but `object` is not a subset of `{+next: any}`.
- **Merge ids when a query finds them equivalent (union-find):** finds only
  the equivalences some query touches, types built over merged ids need
  rebuilding, and every accessor pays an indirection.

### DS10. Recursive types, the memo and compile time (owner)

**Decision (owner).**
- The relation uses the co-inductive algorithm of Flow's `CanFlowState`:
  a set of active `(relation, A, B)` triples; revisiting an active triple
  answers "holds".
- `TypeContext` memoizes the results of finished top-level queries. A
  result computed under a pending assumption (an active triple of an
  enclosing query) is never cached.
- Before the deep walk, a cheap pre-filter rejects pairs that cannot be
  related: two leaves of the same structural kind with a different arity
  or field count (where it applies: **Pre-filter**, below).
- **Budget:** no measurable compile-time regression, under 1% on Octane
  (`benchmarks/octane`) and the typed benchmarks
  (`benchmarks/nbody/fully-typed`, `benchmarks/raytracer/typed`,
  `benchmarks/octane/richards-typed`), and time linear in the input on a
  recursive-type stress test (what linear means: **Work bound**, below).

**Unfilled entries (derived from the constraints).** A comparison that
needs the payload of a reserved entry that is not filled yet (two
structural entries of the same kind, `Array`, `Function`, `Tuple` or
`ExactObject`, or the array step of DS7's class-to-array rule):
- answers by id: holds iff the ids are the same. For subset queries and
  union normalization that is stricter, so sound;
- is unresolved: neither it nor any query that depends on it is memoized,
  and it never establishes that two types are unrelated for a
  disjointness rule (DS8's constructor of a class extending an
  `Array<T>` against a constructor keyed by another array).

Everything an entry has from its reservation stays exact: identity,
`NoType`, "every refined kind is a subset of `object`", the D5 kind-level
disjointness rules, and the superclass chain of a reserved
`ClassInstance`, set at reservation (`reserveClassInstance`,
`TypeContext.cpp:295-305`), so `Derived <: Base` holds while `Derived`'s
fields are still being lowered. `areDisjoint` consults the relation only
to find overlap (`TypeContext.cpp:694-696`); the structural pairs that an
answer by id can affect are never disjoint (D5, `:706-709`), and the
class-pair rule reads only the chain (`:697-699`). So an answer by id
never makes two types disjoint.

**Builder's choice:** a flag in `TypeEntry` or a side set of reserved ids.

**Consequence: unions built before a fill may not be normalized.**
Example (Flow): `type U = {+n: U} | {+n: mixed}`. While lowering the first
arm `A`, the inner `U` is built from the reserved `A` and `{+n: any}` and
keeps both arms; at the top, after `A` is filled, `A <: {+n: any}` and the
union is `{+n: any}`. Both are sound and denote the same set; they are
equivalent, and DS9's operations treat them so (a union built later from
the inner one normalizes across all its arms, DS9). The statement in
`ReservedUnfilledEntriesInAlgebra` that a union built before the fill
"is still the canonical union of the same arms"
(`TypeContextTest.cpp:1753-1754`) holds for its own arms (numbers
and strings against an array) but not in general; the test and the
reserve comments in `TypeContext.h` change accordingly.

**Reuse within a query (derived).** Flow's active set pops a triple when
it finishes (`FlowChecker.cpp:3205-3215`), so without reuse a query
evaluates a triple once per path to it: `A_i = {+x: A_{i-1}, +y: A_{i-1}}`
against a compatible `B_i` takes time exponential in `i`, and so does the
same chain closed into a cycle. Within one top-level query the engine
therefore keeps a query-local table of finished sub-results, each with
its dependencies: the active triples whose "holds" assumption it used,
directly or through entries it reused.
- A triple that finishes false is final: assumptions only answer "holds"
  and every rule is monotone (conjunctions and disjunctions of
  sub-results), so the result stays false without them. Every entry that
  depends on that triple is discarded (the representation below may
  discard more): its assumption was wrong.
- A triple that finishes true depends on its children's dependencies,
  minus itself. With none left it is final; otherwise it is provisional,
  and a later hit returns it and adds its dependencies to the caller's.
  When a triple it depends on finishes true, that dependency is replaced
  by the finished triple's own (none, if it is final).
- An entry that read an unfilled payload is unresolved (above).
- The table is dropped when the query ends. Only the top-level result goes
  to the `TypeContext` memo, and only if it is resolved, so no result
  computed under a pending assumption is cached across queries.

**Owner-confirmed (2026-12-15):** reuse of finished sub-results within a
query, with only finished top-level results cached across queries.

**Termination.** A triple is active at most once at a time, so the stack
holds at most one entry per triple of existing ids, and every query ends.

**Depth (Codex code review).** One query can have as many triples active at
once as it reaches pair states. Two read-only cycles of coprime lengths `n`
and `n + 1`, `type A_i = {+tag: "a_i", +next: A_(i+1)}` and the same for
`B`, unioned in `function id(x: A0 | B0): A0 | B0`, make union
normalization relate `A0` and `B0` in both directions, and each query keeps
all `n·(n + 1)` pairs active. As first built, the engine decided a pair by
recursion through its rule and the union rules, so that query overflowed
the C++ stack, at `n ≈ 220` in a Release `hermesc -dump-ir` and at
`n = 160` in an ASan Debug build, for a program Flow accepts (Flow never
asks that question). Now a query keeps its triples on a work stack of its
own (`SubtypeQuery`, `lib/IR/TypeContextSubtype.cpp`): a frame per pair
being decided, whose rule takes one step, and asks at most one question, at
a time; and a frame for the union rules of a question with a union in it,
`TypeContext::ArmWalk`, which `isSubsetOf` drives too, so the two still
share those rules. Inlined into `isSubsetOf`, the walk costs fewer
instructions than the templated loops it replaces; out of line,
`raytracer.js` cost 0.8% more to compile. A question that a shortcut
answers (the shallow rules, an unfilled entry, the memo, an earlier result,
an active triple, the pre-filter) is answered on the spot; any other pushes
the frame that decides it, which pops when it is decided and gives its
answer to the frame below. The semantics are those of the recursive form: a
cross-check of the two engines over every deep query of the unit tests, the
lit tests, the typed benchmarks and the review's probes (about 20,000
queries) found the same pairs decided in the same order, with the same
discovery indices, answers, provisional results and resolved flags. The
depth now costs heap memory, a frame of 80 bytes and an entry of the active
map per active triple: `n = 300`, 180,600 walks, takes 0.2 s in an ASan
Debug build (`DeepSubtypeWorkBoundTest.DeepCoprimeCycles`), and a Release
`hermesc` compiles the program above at `n = 500`, 501,000 walks, in 0.3 s,
where the recursive engine crashed from `n = 220`. There is no depth limit:
a limit would leave a deep but valid store or verifier question unresolved
and need semantics for it (ruling). Flow's own relation recurses without a
bound and overflows on the same shape when the flow is asked of it directly
(dz `01a2817a-8109`).

**Work bound.** A query evaluates each triple it reaches once, unless a
refuted assumption discards it: a failing union alternative can, and the
next alternative may evaluate it again. Without such discards the
evaluations are linear in the pair states the query reaches plus the edges
between them. An edge that reaches a triple seen before costs a constant:
within a query the pre-filter, which compares field names, runs only on a
pair that the memo, the query's results, which include the pairs it
rejected, and the active triples do not answer (it ran before them as first
built, so an object with `n` fields leading back to its own pair state cost
`n²` name comparisons; the wide object of
`DeepSubtypeWorkBoundTest.WorkBound`). The dependency bookkeeping must stay
within that bound. Kept as explicit sets, it does not: a chain of `n` pairs
whose last pair refers back to every ancestor makes the sets `n - 1`,
`n - 2`, ... long. Tarjan's representation of strongly connected components
does: an entry records the smallest discovery index of the triples it
depends on, a hit lowers the caller's index to it, and provisional entries
wait on a stack. A triple whose index is still its own when it finishes is
the root of its component: if true, the entries pushed since it started
become final; if false, they are discarded. A triple that finishes false
and is not a root also discards the entries pushed since it started (some
may not depend on it; discarding them is sound and costs only
re-evaluation). Each entry is pushed and popped once.

Pair states can outnumber the input: two single-field cycles of coprime
lengths `n` and `m` reach `n·m` pairs. The budget's linear stress test is
stated in that measure: a deep unrolling of one recursive type, many
signatures over shared types, the `A_i` chain and its cyclic closure each
reach a number of pair states linear in their size, and time must grow
linearly; coprime cycles are measured against `n·m`; union-heavy
recursive types are measured too. **Owner-confirmed (2026-12-15):**
"linear" is measured in pair states.

**How the budget is measured (ruling, 2026-12-16).** CPU time on the
build host moves by several percent from run to run (`task-clock` medians
from -3.8% to +2.4% in both directions in `[SH]: Deep subtyping for
functions and arrays`), which cannot resolve 1%. So the budget is measured
in instructions (`instructions:u` of a Release `hermesc`, medians of 11
interleaved rounds, run-to-run under 0.01%), with wall-clock medians as
secondary evidence. Against the tree before this work the worst input is
`nbody.js`, +0.63%, and every input is under 1% (`[SH]: Remove the
trusted narrow on store`, Test Plan); the typed raytracer is
`raytracer.js` alone, since the three-file program no longer type-checks
(dz `01a27b2d-d376`). The stress test asserts linearity on walk counts,
which are exact: `walks(2n) <= 2.2 * walks(n)` for each linear shape
(`DeepSubtypeWorkBoundTest.WorkBound`,
`unittests/IR/DeepSubtypeTest.cpp:918-964`). Walks do not see the cost of
the dependency bookkeeping, so a disabled test run in a Release build
requires the time per walk to stay flat: at most 1.25 times from
`n = 1000` to `n = 2000` (`DISABLED_WorkBoundTiming`, `:1002-1060`).

**Union width (final review).** Union normalization compares arms, so
its cost grows with the square of a union's width, and it must not grow
faster or be paid again at every use. As first built it did both:
`createUnionImpl` normalized across all the arms of its operands, and
`FlowTypeLowering` built a Flow union arm by arm at each use, about `n³/3`
checks per lowering; a 201-arm `U | null` used in 100 functions took
221.9 s to compile in an ASan Debug build, against 2.8 s for Flow alone.
Now `FlowTypeLowering::lowerUnionType` lowers all the arms and builds the
union in one normalization (`TypeContext::unionOf`), and caches it by
Flow equality unless the normalization read an unfilled payload; and
`createUnionImpl` and `subtractTy` compare the arms of a union that is
not stale only with the other operands' arms (DS9). Building a union of
`n` arms costs at most `n²` leaf checks of the normalization, in one call
or arm by arm, and as many visits of candidate arms: the arms are kept in
group order, so an arm's own group is skipped without a visit (the Codex
code review found that every candidate still visited every arm to test
its group, about `n³/3` visits arm by arm;
`DeepSubtypeWorkBoundTest.UnionWidth`). Arm by arm, `unionTy`'s subset
checks before the normalization add about half again: the new arm against
each of the `k` arms so far. The case above takes 3.8 s.
The budget measurement includes that input (`hermesc -typed -O` on a
200-arm union of exact objects, `U | null`, used in 100 functions):
2.41·10⁹ instructions against 6.98·10⁹ before this work (−65.5%),
with Octane and the typed benchmarks still under 1% (worst
`raytracer.js`, +0.65%).

**Pre-filter.** It applies only between two leaves of the same structural
kind, after the union rules and after the cross-kind rules (every refined
kind is a subset of `object`; a class whose chain reaches `array(T)`, DS7;
class constructors, DS8). It rejects on that kind's cheap mismatches: for
functions, the non-rest parameter count, rest presence and the async and
generator flags; for exact objects, the field count and names; for tuples,
the length. Two leaves of different kinds that no cross-kind rule relates
are unrelated without a walk. At the top of a query the pre-filter comes
before the memo, so rejections are never memoized. Within a query it comes
after the lookups, and the query records a rejection in its table as a
final false, which depends on no other pair: a rejected pair asked again
costs a lookup. As first built, a rejection was not recorded, so `n` fields
that each asked one rejected pair cost `n²` name comparisons (the Codex
re-read; `DeepSubtypeWorkBoundTest.WorkBound`). Rejections stay out of the
memo, which holds the answers of top-level queries: `deepLeafSubtype`
applies the pre-filter to a top-level pair before it reads the memo, so a
memoized rejection would serve only later queries that ask the pair inside,
each of which pays one pass at most.
**Owner-confirmed (2026-12-15):** the pre-filter applies only between
leaves of the same kind.

**Builder's choices:** the memo's data structure and size policy (results
between filled entries never change: entries are append-only and filled
once); the query-local table; how the engine is split into functions.

### DS11. A partial order on equivalence classes (owner)

**Decision.** On ids the subtype relation is a preorder; on equivalence
classes (DS9) it is a partial order. `TypeAlgebraTotalityTest`'s
antisymmetry law (`TypeContextTest.cpp:2762-2766`) becomes: mutual subsets
are `equivalent`, and their union and intersection are the smaller id.
(As built, the mutual subsets among the samples are leaves. Of two
equivalent unions whose arms have different representatives, the union
keeps the smallest id of each class, DS9, and the intersection is the
smaller id.)
`UnionContainsOperandsAndCommutes` (`:2661-2670`) holds again for
equivalent ids, and `IntersectionIsExactExceptD9` (`:2708-2739`), which
expects the first operand when it is a subset of the second, expects the
smaller id for mutual subsets.

For functions alone, DS4 and DS5 make mutual subtypes the same canonical
signature: they need equivalent component types and equal flags. When the
components are the same ids, an interned signature is then one id (a
reserved recursive one may have several, DS9). With `T` not containing
`void`, `(x?: T) => R` and `(x: T | void) => R` are no longer mutual
subtypes (the first is not a subtype of the second: `void` does not flow
into `T`), and `(x: T | undefined) => R` lowers to the same id as
`(x?: T | undefined) => R`. Distinct equivalent ids come only from the
sources DS9 lists.

### DS12. Consumers in this step (owner)

- **`isSubsetOf`** uses the deep relation through the existing hook,
  `isLeafSubtypeById` (`TypeContext.cpp:661-684`, branch `:677-681`).
  Its callers do not change.
- **Union and intersection normalization follow** from it: they call the
  hook (`TypeContext.cpp:1225, 1304-1306, 1351`), and they respect
  equivalence (DS9).
- **The narrow on store is removed.** The branch of `narrowToFlowType`
  that emits `UnionNarrowTrustedInst` for "structurally compatible"
  refined types (`ESTreeIRGen-expr.cpp:34-49`) goes, with no exception.
  By DS1 every pair that Flow accepts without a cast is a subset (class
  constructors by DS8, classes extending `Array<T>` by DS7), so it needs
  no narrow.
  - The branch also handled pairs that Flow accepts only with a checked
    cast, at stores that have no `ImplicitCheckedCast`: for-of targets and
    destructuring targets (identifier and member leaves, in nested
    patterns too, and destructuring defaults). Examples: an arity or rest
    change (DS2), and a nullable `?S` flowing into a supertype of `S`,
    which `tryNarrowType` accepts with a cast. Such pairs are neither a
    subset nor a superset of their target, so they relied on the narrow.
  - They get the checked cast that an assignment gets, at every store.
    IRGen passes the Flow type of the stored value to the store. When
    Flow's relation (`FlowRelation::canAFlowIntoB`) does not accept the
    flow without a cast, IRGen emits a `CheckedTypeCastInst` to the
    lowered target type, unless the value's IR type is already a subset of
    it (a recorded merge, DS3). A destructuring default that needs a cast gets
    an `ImplicitCheckedCast`, as a default in a declaration pattern
    already does.
  - A value with a default may be `undefined` (an indexer's value type, a
    `T | void` field, an optional parameter); merged with the default
    unnarrowed, it could be neither a subset nor a superset of a target
    that Flow accepts without a cast. IRGen narrows a typed value by
    `undefined` on its `!== undefined` edge, which that test justifies, and
    leaves an `any` value alone (`emitOptionalInitialization`,
    `lib/IRGen/ESTreeIRGen.cpp:1463-1517`). A typed parameter with a
    default thus has the declared type after the merge and is trusted like
    one without a default (ruling, 2026-12-16): a wrong-typed argument from
    untyped code is the unimplemented case of values without descriptors
    (DS14, D10 step 3), not a bug. IRGen does not narrow a value that can
    only be `undefined`, such as a `void` field, which has no defined part:
    that edge is never taken, so the merge keeps the value as it is and
    includes `undefined` (`undefined|number` for `({x: h = 1} = src)` with
    `src: {x: void}` and `h: number | void`), and Flow accepts such a
    default only into a target that includes `void`.
  - Static and instance field initializers store their value through the
    same field-type check as member and variable stores (ruling,
    2026-12-16): `genFieldInitFunction` passes it to `narrowToFlowType`
    with the field's declared type (`ESTreeIRGen-func.cpp:1441-1445`).
    Before, it stored the value unchecked, so a pair the IR relation did
    not yet relate failed IR verification in a static initializer
    (`[SH]: Remove the trusted narrow on store`). The check changes no IR
    for an accepted program: every expression is already narrowed to its
    own Flow type (`genExpression`), and the checker casts an initializer
    that needs a cast (`ImplicitCheckedCast`), so with a monotone lowering
    the value is within the field's type. It reports a pair that the IR
    relation fails to relate as the internal error, as other stores do,
    instead of emitting invalid IR; `test/shermes/class-field-init-store.js`
    covers covariant stores at both kinds of initializer (Codex code
    review).
  - The internal error remains for a value that is neither a subset nor
    a superset of its target when Flow accepts the flow without a cast,
    and for a value whose type is disjoint from the target's. Either case
    is an IR bug.
  - The narrows of fresh allocations to their lowered type stay (they
    narrow `object` to a refined type), and so does the look-through in
    `ObjectStackPromotion` (D130913113).
- **D9 narrows.** `intersectLeafTy` still returns `a` for leaves that
  overlap without a subtype relation (`TypeContext.cpp:1317-1326`): two
  refined leaves that D5 does not declare disjoint and that the relation
  does not relate in either direction. Fewer pairs qualify than under D4,
  for example: functions with different arity or flags or incompatible
  components, exact objects with different names or incompatible fields,
  arrays and tuples with non-equivalent elements, a class or class
  constructor and a structural type, a class constructor and a class
  instance, two class constructors keyed by different arrays (DS8), and
  `untypedFunction` with any other refined type.
- **`areDisjoint` stays** (D5). It calls the hook only to detect overlap
  (`TypeContext.cpp:695-696`): more "subtype" answers mean more overlap,
  which is conservative.
- **Redundant casts.** `InstSimplify` drops a `CheckedTypeCastInst` whose
  operand is already within its type (`InstSimplify.cpp:1086-1088`). It
  now also drops casts between compatible structural types: no behavior
  change under D2; under D10 correct only because the relation agrees with
  Flow outside recorded merges.
- **dz `01a1d4ff-efd8`.** One of its producers, `widen` in
  `test/Optimizer/flow/tuple-object-literal-type.js:48-56`, returns an
  `exactObject(x: number)` under a declared `{+x: number | string}`; with
  DS6 the value is within the declared type. The other producer (the async
  outer function) is unaffected.

### DS13. The async and generator merge (owner)

**Decision.** For async and generator signatures the IR relation is
coarser than Flow's. This is a recorded merge (DS3), accepted until real
promise and generator types exist (dz `01a1cb5b-f083`). It must be removed
before any precise runtime check of an async or generator signature
exists.

**Where it comes from.** Under FC2 the return type of an IR signature is
the type of a call. `lowerTypedFunction` lowers the return type of an
async function or a generator to `object`
(`ESTreeIRGen-typed-class.cpp:776-781`), while Flow's `TypedFunctionType`
keeps the annotation, which it needs to check `return` statements, and
compares it in `canAFlowIntoB` (`FlowChecker.cpp:3573-3578`).

**What it does.** `async (): number` and `async (): string` lower to the
same IR type, `function(async () => object)`, so each is a subtype of the
other in the IR; Flow rejects both directions. In general the IR answer
for two async (or two generator) signatures ignores their return
annotations: `async (x: number): number` and
`async (x: number | string): string` lower to types where the second is a
subtype of the first; Flow rejects that flow. Lowering stays monotone.

**Why it is sound today.** No IR consumer reads the erased annotation. The
signature's return field is read only as the type of a call (`emitCall`,
FC2; `returnType_` starts at it, FC4), and for a call `object` is right:
it is a promise or a generator object. Casts to function types check only
object-ness (D2).

**Why it cannot outlive runtime checks.** A precise check of
`async () => number` against a closure of `async () => string` would pass
on the erased signature, and redundant-cast elimination
(`InstSimplify.cpp:1086-1088`) would delete the check whenever the IR says
"subtype". Precise checks of async or generator signatures therefore
require `Promise<T>` and generator types, which restore the distinction.

**How the differential test handles it.** The oracle erases the annotation
on the Flow side too: every async or generator `TypedFunctionType` in the
pair gets one fixed return type (`mixed`) before `canAFlowIntoB`, so Flow
compares exactly what the IR keeps.

**Records.** dz `01a1cb5b-f083` states the merge and the condition. The
texts that said "no special rule" now name the merge: the comment on
`TypeContext::createFunction` since `[SH]: Deep subtyping for functions
and arrays` (`TypeContext.h:930-938`), and the note after D10
(`phase3-5-design.md:485-506`) and the `01a1cb5b-f083` entry of
`HANDOFF.md` (`:543-553`) since `[SH]: Document deep structural
subtyping`.

### DS14. The strategy for values without descriptors moves (owner)

**Decision.** How values that carry no runtime descriptor (untyped
functions, arrays from untyped code) are handled once structural kinds get
precise checks is decided with the runtime checks, in D10 step 3, not with
deep subtyping.

**Why.** D10 lists step 2 as deep subtyping "together with the strategy
for values without descriptors" (`phase3-5-design.md:366-368`), and its
open question says the choice "must be made together with deep structural
subtyping" (`:590-594`; also `ir-type-system-v2-design.md:420-424`). The
choice changes what a cast means at run time; this work changes no cast.
The texts move the strategy to step 3 in implementation step 1.

### DS15. Refactor first (owner)

**Decision.** The first step changes no behavior and makes both sides
callable from a unit test:
- **Lowering.** `flowTypeToIRType`, `lowerTypedFunction`,
  `lowerArrayClassType`, `lowerTupleType`, `lowerExactObjectType`, the
  structural-lowering helpers and `FlowTypeStructuralInfo` move out of
  `ESTreeIRGen` into a standalone lowering class that owns the three
  caches (`ESTreeIRGen.h:637-656`). It needs only a `TypeContext &` and a
  `flow::FlowContext &` (it reads `isArrayClassType` and
  `getArrayElementType`, `FlowContext.h:1524-1555`). `ESTreeIRGen` owns
  one instance for the module and forwards `flowTypeToIRType` to it, so
  its roughly 50 uses elsewhere in `lib/IRGen` do not change.
- **Flow relation.** `canAFlowIntoB` and its per-kind overloads,
  `CanFlowResult`, `CanFlowState`, `ThisFlowDirection` and
  `CheckedCastMode` move to a component that takes a
  `flow::FlowContext &` (the body reads only `flowContext_`'s array
  helpers and the free function `widenLiteralKind`; DS4 adds the
  omittable predicate). `FlowChecker` keeps thin wrappers,
  `canAOverrideB` included, so its callers in `lib/Sema` do not change.

**Builder's choices:** names and files, provided the headers are public
(`include/hermes/IRGen/`, `include/hermes/Sema/`) so the unit test can
include them, and the new sources are added to the CMake lists.

### DS16. Proof (owner)

**Differential unit test.** Flow types are built programmatically with
`FlowContext`'s factories (`FlowContext.h:1408-1480`) and lowered with the
DS15 lowering class into a fresh `TypeContext`. For every pair `(A, B)`,
with `N(X)` the oracle's normalization of a Flow type (below):
- **monotonicity, on every pair:** if `canAFlowIntoB(A, B)` is cast-free,
  then `isSubsetOf(lower(A), lower(B))`;
- **equality, except on recorded merges:**
  `isSubsetOf(lower(A), lower(B)) == canAFlowIntoB(N(A), N(B))`
  `.canFlowWithoutCast()`.

`N` maps the Flow side onto what the IR keeps, recursively and before any
comparison (Flow's invariant positions use `equals`, which must see the
normalized types):
- `mixed` to `any`; literals to their base kinds; `CPtr` and native
  function types to `number`; async and generator return types to `mixed`
  (DS13);
- a parameter whose type `void` flows into is marked optional (DS4's
  canonical flags, DS3);
- each `Array` specialization is rebuilt from its normalized type argument
  through the harness's own specialization cache, keyed by Flow equality
  as the checker's is (`FlowChecker.h:40-53`), so `Array<"a">` and
  `Array<string>` become one class. Every other class maps to one
  normalized copy (memoized, so each class keeps one distinct identity)
  whose superclass is the normalized superclass, so a class extending
  `Array<"a">` reaches the normalized `Array<string>`, as its lowering
  reaches `array(string)` (DS7). Class constructor types are rebuilt over
  the normalized classes, one per normalized class (Flow compares them by
  identity, `FlowContext.h:168-170, 1472-1475`), so the constructors of
  `Array<"a">` and `Array<string>` become one type;
- separately specialized recursive arrays are unified (DS3): Flow's
  specializations of recursive type arguments are not canonical, so the
  cache alone leaves `Array<{next: A}>` and `Array<{next: B}>`, with `A`
  and `B` the same recursive type built twice, two classes. After each
  top-level normalization, `N` unifies every new `Array` specialization
  with an earlier one whose element type is the same up to the identity
  of `Array` specializations (co-inductively), and redirects to it the
  normalized types that named the copy. The copy's class constructor type
  is redirected to the kept one's too: constructors follow the instance
  merge. A merge can make two arms of a union equivalent (`[A | B]` with
  `type A = A[]` and `type B = B[]`, Codex code review), so `N` then
  normalizes every union it built again, until none changes, and unifies
  the arrays again if one did (`FlowNormalizer::unifyAndRenormalize`,
  `ArrayBisimulation`,
  `unittests/IR/DeepSubtypeDifferentialTest.cpp:44-200, 320-396`);
- unions are normalized the way the IR normalizes them (DS9): an arm that
  flows without a cast into another arm that does not flow back is
  dropped, and of a group of arms that flow into each other one is kept,
  chosen deterministically.

Pairs that contain an indexer object or a signature whose rest parameter
is not an array have no Flow image of their IR type and are checked for
monotonicity only. A `this` of type `empty` is not generated: no program
produces one, and it lowers to the same `NoType` as no `this` (DS3),
which Flow tells apart. **Builder's choice:** how `N` normalizes recursive
unions, or whether such pairs are checked for monotonicity only.

Inputs:
- hand-picked pairs: functions with optional, rest and `this` parameters,
  arity changes (expected false), exact objects with each field variance
  on each side, tuples and arrays, class constructors along a chain and
  across unrelated classes, a class extending `Array<T>`, recursive types
  (functions, objects, arrays, mutually recursive pairs, the DS9 and DS10
  examples), unions with related arms, `empty`; the oracle's own
  witnesses: `[(x: number | void) => void]` against
  `[(x?: number | void) => void]`, `Array<"a">` against `Array<string>`,
  a class extending `Array<"a">` against `Array<string>`, and a tuple of
  the constructor of `Array<"a">` against one of the constructor of
  `Array<string>`;
- randomly generated types and pairs.

The equality check fails before deep subtyping: `(x: number) => number`
into `(x: number) => mixed` is cast-free in Flow and false under D4.

**Builder's choices:** the random generator: depth, kind weights, fixed
seeds printed on failure. It must produce related pairs, not only random
ones (almost always unrelated): e.g. derive `B` from `A` by widening
covariant and narrowing contravariant components. The test counts true and
false answers and requires each to be non-zero, as
`IntersectionIsSubsetOfSecondOperandExceptD9` does for its exemption
(`TypeContextTest.cpp:2698-2699`).

Building Flow types without the checker needs: unions canonicalized, with
recursive arms marked as looping (`UnionType::setCanonicalTypes`,
`FlowContext.h:346-350`; `hasAny` asserts it, `:378-381`), because
`FindLoopingTypes` is private to the checker
(`FlowChecker-scopetypes.cpp:84`); and a stand-in generic `Array`
declaration for arrays (`FlowContext::setArrayGenericClassDecl`,
`FlowContext.h:1511-1514`).

**Lit tests.**
- The narrow disappears: a `(x: number) => number` closure stored into a
  `(x: number) => mixed` slot (a static field or a captured variable, so
  the store is a `StoreFrameInst`), and `{x: number}` stored into
  `{+x: mixed}`. Checks `-O0 -dump-ir` (no `UnionNarrowTrustedInst`
  between the value and the store) and runs with `-verify-ir` at `-O0`
  and `-O`. Fails before implementation step 7 (the function pair) and
  step 8 (the object pair): the narrow is present.
- Class constructors: the DS8 program (`let c = A; c = B;` in a function,
  then a use of `c`), at `-O0` and `-O` with `-verify-ir`; the IR shows
  `classConstructor(A)` for `c` and `classConstructor(B)` for `B`'s
  closure, and no narrow. Fails before step 6: `c` is typed with `A`'s
  constructor signature and the store needs the narrow. Beside
  `test/shermes/typed-class-expr-create-class-type.js`, a typed class
  expression with an implicit constructor: its `CreateClassInst` is
  `classConstructor(C)` and its code operand `functionCode(untyped)`.
- Sema tests for DS4: the table in DS4, the drop-a-parameter and override
  tests, and the consequence's rejection; the old hole repro is a compile
  error; call sites unchanged (`f1()` accepted, `f1(undefined)` rejected,
  `f2()` accepted); an unannotated callback parameter inherits the
  optional flag, an annotated one does not. Exec tests: such a callback
  sees `undefined` when the argument is left out; `Map.forEach` and
  `Set.forEach` callbacks with one, two and three parameters run at `-O0`
  and `-O`.
- IRGen: `(x: number | void)` prints as an optional parameter.

## Interactions with earlier decisions

- **D2** holds; `classConstructor` is one more object kind for it.
- **D3** changes: the type operations need cycle handling (DS10). Its
  statement that they "do not need cycle handling"
  (`phase3-5-design.md:94-96`) is replaced.
- **D4**'s deferred part is done: function variance and exact-object depth
  subtyping. Classes stay nominal (plus DS7's array chain); arrays and
  tuples stay invariant, compared by equivalence (DS9).
- **D5** holds; `classConstructor` follows `ClassInstance` (DS8).
- **D6** holds; DS6 decides how class fields and exact-object fields share
  or split their record.
- **D7** holds, as a recorded merge (DS3).
- **D8** is reversed (DS6).
- **D9** holds with fewer pairs (DS12). Its text ("Under D4 and D5 this
  happens for exactly three kinds of pair", `phase3-5-design.md:236-242`)
  and the comment on `intersectTy` (`TypeContext.h:1027-1035`) are
  updated.
- **D10**: this is step 2 (`phase3-5-design.md:366-368`). The strategy for
  values without descriptors moves to step 3 (DS14). Each recorded merge
  of DS3 is a precondition of step 3 for the checks it names.
- **FC1** is amended for constructors (DS8). **FC2** holds; its
  consequence is DS13. **FC5**'s closure rule gains the constructor case
  (DS8). **FC6** holds. **FC10**: static initializers and static methods
  of a typed class take `classConstructor(C)` as `this` (DS8).
- **Inference does not replace the signature** (option (a)) holds;
  option (d) stays out of scope.

## Implementation steps

Each step leaves the tree green: everything builds, all unit and lit
tests pass as written, and `update-lit` changes are reviewed and
explained.

1. **Refactor (DS15).** Lowering class; standalone Flow relation. No
   behavior change; `update-lit` changes nothing. The D10 text and its
   open question move the strategy for values without descriptors to
   step 3 (DS14).
2. **Flow fix and canonical signatures (DS4).** The omittable rule in
   `canAFlowIntoB` (the common-parameter loop, and every dropped parameter
   in the drop-a-parameter branch), with the DS4 Sema tests; the
   contextual-typing flag and the TypedLib `forEach` signatures; existing
   tests that relied on the hole are updated with a stated reason.
   Canonical optional flags in every signature producer, with the assert
   and the IRGen printing test. Printed signatures change wherever a
   parameter's type includes `undefined` (`any=`, `undefined|number=`):
   `update-lit` baselines, and by hand the plain `FileCheck` lines, such as
   the `LOWERED` checks of the FC9 resume value in
   `test/Optimizer/flow/generator-inner-signature.js:62-68`; each change
   explained.
3. **`empty` lowers to `NoType` (DS3)**, with the checks DS3 lists and a
   lowering unit test.
4. **dz `01a1c623-7eed` (DS9).** Lower two Flow-equal recursive types in
   both orders and compare ids; fix an order dependence if the test finds
   one. Close the issue with the result.
5. **Differential harness (DS16), soundness direction only.** Type
   builders, hand-picked pairs and the generator, asserting that
   `isSubsetOf(lower(A), lower(B))` implies Flow's cast-free answer on
   `N(A)`, `N(B)`. It passes on the shallow relation because `N` also
   applies the merges that exist at this point and are removed later:
   field variance is erased to invariant (D8 is still in force), and
   pairs with class constructors are left out (they still lower to
   signatures). `N` canonicalizes optional flags and normalizes classes
   from this step on (DS16); the hand-picked pairs include DS16's oracle
   witnesses.
6. **`classConstructor(C)` (DS8).** The kind, algebra, printing, interning,
   lowering, closure typing, FC5 rule, IR hash, consumer audit. The
   algebra is the nominal part of DS8 only. Subtyping walks superclass
   chains: against a class key, the other key must be a subclass of it;
   against an `Array<T>` key, the other key's chain must end at the
   identical array id (so `classConstructor(Foo)` is a subtype of the
   constructor of `Array<number>` for `class Foo extends Array<number>`).
   Disjointness: two class keys are decided nominally, so their
   constructors are disjoint when neither class is a subclass of the
   other, even if their chains end at different arrays; and a class key
   whose chain ends at no array is disjoint from every array key. Two
   constructors are neither subtypes nor disjoint only where the subtype
   rule compared two distinct arrays: two array keys, which always overlap
   (conservatively, DS8), and an array key against a class key whose
   chain ends at another array, which step 7 decides by the element types
   (`isClassConstructorSubtype` and `areClassConstructorsDisjoint` in
   `[SH]: Add the classConstructor IR type kind`). Step 7 adds the rest.
   Unit tests (algebra, totality samples, lowering). The DS16
   class-constructor lit tests are added here: the nominal relation
   already makes `c = B` a subset, so the subset test of
   `narrowToFlowType` (`ESTreeIRGen-expr.cpp:31`) skips the narrow from
   this step on. Baselines change:
   `test/shermes/typed-class-expr-create-class-type.js:30` (the type of
   the `CreateClassInst`), and through `update-lit`
   `test/IRGen/flow/synthesized-signatures.js` (the constructor closures,
   the casts of a superclass constructor value, and the static
   initializer's `this`). The harness stops leaving out class-constructor
   pairs.
7. **Deep relation (DS5, DS7, DS9–DS11)**, with exact objects compared
   field by field as invariant. Their lowered fields have no variance
   yet, so the rule is stricter than Flow for read-only and write-only
   fields, and also looser until step 8: lowering drops variance (D8), so
   `{+x: T}`, `{-x: T}` and `{x: T}` are one IR type. Both are sound,
   since nothing reads exact-object field types (`[SH]: Deep subtyping
   for objects and array classes`). The co-inductive engine with reuse
   within a query, the unfilled-entry rule, the memo and pre-filter, and
   the equivalence rules of DS9 (union and intersection normalization,
   `isProperSubsetOf`, `≡` in invariant positions, `equivalent`), and the
   rest of DS8: class constructors whose array keys are equivalent are
   related, and the constructor of a class whose chain ends at an array
   and one keyed by an unrelated array are disjoint unless only an
   unresolved answer separates them; two array keys stay overlapping.
   Unit tests: each DS5 rule with a positive and a negative case; recursive
   types; the DS10 union example; the unfilled-entry, equivalence, memo
   and reuse tests of the test strategy; `TypeAlgebraTotalityTest` with
   the new samples. The harness adds monotonicity and equality for pairs
   whose exact objects have only invariant fields in Flow. Lit baselines
   change where unions absorb function arms and where casts become
   redundant. The narrow no longer fires for function pairs: update
   `test/shermes/function-type-flow.js:16-31`, which pins it, and add the
   DS16 function-pair narrow test.
8. **Exact-object variance (DS6).** Entries, key, factory API, printing,
   lowering; the exact-object rule. `N` stops erasing variance; the harness
   checks monotonicity on every pair and equality outside recorded merges.
   Rewrite `test/IRGen/flow/exact-object-variance-indexer.js:21-52`, which
   pins D8. The narrow no longer fires for exact-object pairs:
   `test/Optimizer/flow/object-stack-promotion-narrow.js:57-69`, whose
   `chain` relies on two narrows, needs another way to build a chain or
   loses that case; `test/Optimizer/flow/tuple-object-literal-type.js:40-56`
   changes (comments and baseline); add the DS16 object-pair narrow test.
9. **Remove the narrow on store (DS12).** Delete the branch. Since steps
   6 to 8 every pair that Flow accepts without a cast is a subset. Pairs
   that Flow accepts only with a checked cast, at stores with no
   `ImplicitCheckedCast` (for-of and destructuring targets, and
   destructuring defaults), get that cast at the store, and static and
   instance field initializers go through the field-type check of other
   stores. Lit tests store such pairs through each kind of target. The
   full lit suite stays the regression evidence for the rest: a pair that
   still needed the branch reports the internal error.
10. **Documents.** D3, D4, D8, D9 and D10 in `phase3-5-design.md` and the
   note after D10; FC1, FC5 and FC10 notes in
   `typed-functioncode-design.md`; `HANDOFF.md` (D4, D8 and D9 lines,
   "What remains", the `01a1cb5b-f083` entry, the gotchas about reserved
   entries and the D8 constraint); the comments on `isLeafSubtypeById`,
   `createExactObject`, `createFunction`, the reserve factories and
   `intersectTy` in `TypeContext.h`, and on the lowering of exact objects
   and class constructors; a note on dz `01a1d4ff-efd8` (DS12).

## Test strategy

- **Unit, TypeContext.** Per rule of DS5–DS9, a positive and a negative
  case, each failing when the rule is removed or inverted (name the
  mutation in the test's comment). Recursive types through every
  structural kind, including mutually recursive ones and a type compared
  with its unrolling. Unfilled entries: a query on one answers by id and
  is not memoized; after the fill the deep answer appears. The assertions
  of `ReservedUnfilledEntriesInAlgebra` that need no payload stay (a
  reserved entry is a subset of `object` and disjoint from the
  primitives); a reserved `Derived` over a filled `Base` is a subtype of
  `Base`, and not disjoint from it, before its fill; the constructor of
  a class whose chain ends at an unfilled `Array` and one keyed by
  another `Array` are not disjoint until the fill establishes the arrays
  as unrelated.
- **Unit, totality.** `TypeAlgebraTotalityTest` with class constructors
  (a chain and an unrelated one), a class extending an array, and a
  recursive pair; two equivalent ids (two reserved entries filled with
  the same payload); optional, required and `undefined`-including
  parameter samples; the DS11 law.
- **Unit, equivalence.** Two equivalent ids `L1`, `L2`, `L1` the smaller:
  their union and their intersection are `L1` in both argument orders;
  `intersectTy(L2, L1 | number)` and its reverse are the same id;
  `isProperSubsetOf` is false both ways; `subtractTy(L1, L2)` is
  `NoType`; `{x: L1}` is equivalent to `{x: L2}`; and a union of the two
  built before their fill, joined with `number` after it, keeps one of
  them. The `Expr` example of DS9, lowered first in a fresh context: the
  top-level union has two arms, the smaller of the two unary variants'
  ids and the `num` variant; the union in the variants' `arg` fields,
  built while one of them was unfilled, keeps all three and is equivalent
  to the top-level one. Each with a mutation that makes it fail
  (normalization dropping both arms; normalization keeping both;
  intersection returning its first operand).
- **Unit, optional parameters.** `(x?: number)` is a subtype of
  `(x: number)`; `(x: number)` is not a subtype of `(x?: number)`;
  `(x: number | undefined)` lowers to the same id as
  `(x?: number | undefined)`. Each with a mutation that makes it fail. The
  differential test covers these pairs with no recorded merge.
- **Unit, memo.** A sub-result computed under an assumption of an
  enclosing triple is not written to the memo: build a recursive pair
  where the assumed answer is wrong for an inner pair taken alone, query
  the inner pair afterwards as a top-level query, and require the right
  answer. Reuse within a query: the `A_i` chain of DS10 against a
  compatible `B_i`, open and closed into a cycle, evaluates each pair once
  (count the evaluations). Invalidation: a pair that holds only under an
  assumption that a failing union alternative refutes, asked again by the
  next alternative, gets the answer computed without that assumption.
- **Differential (DS16).** Monotonicity on every pair; equality outside
  recorded merges.
- **Lit.** The DS16 tests; baselines through `update-lit`, each change
  explained (absorbed union arms, removed casts, removed narrows, class
  constructor types). `-verify-ir` runs of the recursive-type tests
  (`recursive-type-exec.js`, `tuple-object-type-exec.js`) at `-O0` and
  `-O`.
- **Compile time (DS10).** `hermesc -O` instruction counts before and
  after on Octane and the typed benchmarks, median of several runs,
  within 1%, with wall-clock as secondary evidence (ruling, DS10); a
  generated recursive-type stress of the shapes in DS10's work bound,
  whose walk count grows linearly with the pair states it reaches and
  whose time per walk stays flat. Since the Codex code review, also a
  query with all its 90,300 pair states active at once (DS10 **Depth**)
  and an object whose 64 fields lead back to its one pair state, on which
  the pre-filter runs once per query, as on a pair it rejects that each of
  64 fields asks.
