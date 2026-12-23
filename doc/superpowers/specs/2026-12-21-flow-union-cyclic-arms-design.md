# Classify union arms by whether they reach a cycle

Fixes dz `01a2832c-cafc` ("Flow's TypeInfo::compare is not transitive on
cyclic types") and dz `01a28b21-3cee` ("Union canonicalization asserts that
recursive unions are not comparable"). Owner-approved design: option (D) of
the decision memo of 2026-12-21. Line numbers are at `48e89935307e`; all
paths are relative to `xplat/static_h`.

## Problem

A canonical union keeps two lists of arms (`include/hermes/Sema/FlowContext.h:284-401`):
non-looping arms, sorted by `TypeInfo::compare` and compared by position,
and looping arms, kept in insertion order and matched as a set
(`lib/Sema/FlowContext.cpp:421-430`, `:856-889`, `:945-960`).
`UnionType::canonicalizeTypes` (`FlowContext.cpp:1294-1326`) puts an arm in
the looping list when its `Type` has `isLooping` set (`:1317`). That flag
lives on the `Type`, not on the `TypeInfo` (`FlowContext.h:197`), and is set
by two path-based walks: `FindLoopingTypes`
(`lib/Sema/FlowChecker-scopetypes.cpp:149-226`), which runs on each arm of an
annotated union or nullable (`lib/Sema/FlowChecker.cpp:2959-2978`), and the
marking in `DeclareScopeTypes::beginForwardType`
(`FlowChecker-scopetypes.cpp:1120-1125`). Unions that the checker builds
(`maybeCreateUnion`, e.g. for a conditional expression, an optional
parameter or an array literal: `FlowChecker.cpp:1975`, `:3222`,
`FlowChecker-expr.cpp:1069`, `:1472`, `:2401`, `:2711`, `:3295`) run neither
walk, so their arms keep whatever marks their `Type`s happen to carry.

Two failures follow.

1. `compare` (`FlowContext.cpp:962-1062`, `:1235-1239`) is not a strict weak
   order on cyclic types. It is meant as the depth-first lexicographic order
   of the infinite unfoldings, and compares an object's field count only
   after its common fields (`:1146-1155`). On two infinite trees that order
   may have no first difference, and "assume equal on revisit" cuts the walk
   at the first repeated pair, whose position depends on the query's root:
   for `type T0 = {a: T2}; type T1 = {a: T2, b: T0, c: T1}; type T2 = {a: T0,
   b: T0, c: T0}`, `T0 < T1`, `T1 < T2` and `T0 > T2`. `std::sort` in
   `sortAndUniqueNonLoopingTypes` (`:1328-1370`) then orders the same cyclic
   arms differently by input order, two equal unions compare unequal by
   position, and the generic specialization cache (`FlowChecker.h:31-55`,
   keyed by `equals`) reports false errors:

   ```js
   type T0 = {a: T2};
   type T1 = {a: T2, b: T0, c: T1};
   type T2 = {a: T0, b: T0, c: T0};
   class Box<T> { v: T; constructor(v: T) { this.v = v; } }
   function mk<T>(x: T): Box<T> { return new Box<T>(x); }
   function f(c1: boolean, c2: boolean, t0: T0, t1: T1, t2: T2): void {
     const u = c1 ? {v: t0} : c2 ? {v: t1} : {v: t2};
     const w = c1 ? {v: t1} : c2 ? {v: t0} : {v: t2};
     let b = mk(u);
     b = mk(w);   // error: cannot implicitly cast from class Box<...> to class Box<...>
   }
   ```

2. Equal unions get different partitions, because the flag is per `Type`:

   ```js
   type L = {next: L, x: number};
   type U = {v: L} | {v: number};
   class Box<T> { v: T; constructor(v: T) { this.v = v; } }
   function mk<T>(x: T): Box<T> { return new Box<T>(x); }
   function f(c: boolean, l: L, n: number): void {
     const u = c ? {v: l} : {v: n};
     let b: Box<U> = mk(u);   // false error; with type L = {x: number} it compiles
   }
   ```

   The annotated `U` puts `{v: L}` in its looping list (`FindLoopingTypes`
   marks it), the checker-built union sorts it, the two unions have
   different non-looping counts, and `shapesMatch` (`FlowContext.cpp:370-389`)
   finds them unequal. The same mismatch lets `compare` reach a union with
   looping arms from an arm that was not marked, which is dz `01a28b21-3cee`:
   the assertion `"recursive unions are not comparable"` (`:1072-1074`)
   fires under ASan Debug on the issue's program and on valid code such as
   `type L = null | {next: L}; type A2 = ?L; type A10 = [A2] | [?{}];`.

## Decision

Sort only the arms that reach no cycle, and decide which arms those are from
the structure of the arm's `TypeInfo`, by a cached predicate, not from a
per-`Type` flag. Arms that reach a cycle go to the looping list, in insertion
order, deduplicated by `equals` (`uniqueLoopingTypesSlow`, `:1372-1386`), and
are matched as a set, as looping arms are today. `compare` then only sees
types whose unfoldings are finite, where the depth-first lexicographic order
is a strict total order and the seen-set of `OrderQuery` is sound, and the
assertion of dz `01a28b21-3cee` becomes an invariant. `FindLoopingTypes`, its
calls, the marking in `beginForwardType` and `Type::isLooping` are deleted.

Rejected (from the memo): (A) a breadth-first (shortlex) order on cyclic
types: sound, but about 200 lines, it reorders acyclic arms (many baselines)
unless made hybrid, and it does not fix 3cee; (B) running the looping
analysis on checker-built unions: stays exponential (dz `01a28b21-2fde`) and
keeps the per-`Type` flag that causes the mismatch; done right it becomes
(D); (C) sorting cyclic arms by hash with a tie-break: needs a
refinement-style deep hash, string literals hash by pointer (`:1417-1420`),
and collisions still need an order.

## Design

### 1. `TypeInfo::reachesCycle()`

`bool TypeInfo::reachesCycle() const` in `include/hermes/Sema/FlowContext.h`,
defined in `lib/Sema/FlowContext.cpp`.

Parts. The parts of a type are the nested types `TypeInfo::equals` relates
(`nestedPartAt`, `FlowContext.cpp:403-496`): every arm of a union, the
elements of a tuple, the fields of an exact object and the key and value of
its indexer, the `this`, parameters and return type of a typed function, and
the element of an inference placeholder array. Every other kind has no
parts: singletons, literals, untyped and native functions (a native
function's types are C types), and the nominal types, classes and class
constructors, which `equals` and `compare` relate by id (`:285-288`,
`:330-335`). These are the parts of issue 1's `StructuralTypeHasher`
(`lib/Sema/FlowTypeHash.cpp:64-145`).

Definition. A type reaches a cycle if a path of parts from it revisits a
type, or if it reaches a canonical union that has looping arms. The second
clause carries a union's partition upward: a type that reaches a union with
a looping arm counts as cyclic, so it is never sorted and `compare` never
reaches that union. When every union was partitioned exactly, the clause
adds nothing: a looping arm reaches a cycle, and so does its union.

Not ready. During `DeclareScopeTypes` a part can still be unsettled, and its
final structure is unknown: a null `Type *` or `info`, a `GenericType`
(an unexpanded generic alias on the completion path,
`FlowChecker-scopetypes.cpp:1323-1361`), or a union that is not canonical
yet (`getNumNonLoopingTypes() < 0`), whose arms may still collapse or, in a
union-only cycle, become `any` (`:1164-1203`). A walk that meets one answers
"reaches a cycle" for every type that reaches it, unless that type also
reaches a proven cycle. The answer keeps the type out of the sort, which is
what the old walks did there: a scratch probe in `canonicalizeTypes` at
`48e89935307e` found 89 arms of 187,537 in the typed lit tests and 7,735 of
5.9 M in a corpus of 10,000 generated programs whose walk met an unsettled
part, and the old walks had marked every one of them looping.

Placeholders. Inference writes the type it finds into an
`InferencePlaceholderType`'s `Type::info` (`FlowChecker-expr.cpp:54-62`),
after the constraint unions over it were canonicalized, and replaces an
`InferencePlaceholderArrayType`'s `Type::info` with the array class it
matches (`:76-91`), which cuts the path through the element. A placeholder
is a leaf, as for the old walks, so `[T] | number` sorts `[T]` as it does
today; a placeholder array has its element as its part. No answer that
depends on either is cached.

Cache. Two bits next to `hashed_` (`FlowContext.h:110-114`): unknown, no,
yes. Call a part edge mutable when it leaves a placeholder array (to its
element); every other part edge is stable. A "yes" is cached when the type
reaches a cycle along stable edges through settled types (a stable cycle);
a "no" is cached when the walk met no unsettled part, no placeholder and no
placeholder array. The changes Sema makes to settled types after a query
preserve which types reach a cycle along stable edges: a temporary class is
replaced by its final class (`FlowChecker-scopetypes.cpp:1559-1616`), an
alias of a forward generic class takes its source's class (`:961-993`), and
a fixup that specializes a generic class again replaces one class with
another (`:1680-1695`), all leaves; a canonical union that collapses to one
arm at the fixup gives its `Type` that arm's info (`:1287-1298`), which keeps
every path. The collapse can drop a conservative looping suffix, so a "yes"
that rests only on the second clause is not cached. Unsettled parts,
placeholders and placeholder arrays are where the remaining changes happen
(a `GenericType` expanding, a raw union collapsing or becoming `any`,
inference), and no answer that depends on one is cached either.

Walk. One memoized iterative depth-first walk over the uncached types
reachable from the queried type (three colours: on the stack, finished, not
seen), on an explicit stack (dz `01a2835a-3648`). A canonical union's walk
covers all its arms, looping ones included. A frame records:

- `cycle`: it reaches a cycle by some path (a back edge, a part cached
  "yes", or a part with `cycle`);
- `stableCycle`: it reaches one along stable edges (a back edge whose cycle
  on the stack has no mutable edge, a part cached "yes" over a stable edge,
  or a part with `stableCycle` over a stable edge);
- `marker`: it reaches a canonical union with looping arms;
- `unsettled`: it reaches an unsettled part;
- `mutable`: it reaches a placeholder or a placeholder array.

On pop each fact passes to the parent frame, `stableCycle` only over a
stable edge. The answer is "yes" iff `cycle`, `marker` or `unsettled` holds:
a placeholder alone answers "no". A "yes" is cached iff `stableCycle`; a
"no" iff neither `unsettled` nor `mutable` holds. `cycle` is exact.
`stableCycle` is a sufficient proof, not a complete one: when a type first
reaches a node of its cycle through a placeholder array, the walk may not
record the stable path it meets later, and that "yes" is simply not
cached. Missing a cacheable answer costs only a later walk.

Cost. A settled type that depends on none of these is walked once and then
cached. A type that depends on an unsettled part, a placeholder, a
placeholder array or a conservative looping suffix is not cached, and later
queries walk it again, so a chain of such types queried one by one costs
quadratic time. The probe counts above say how rare unsettled parts are;
placeholders occur only in the constraints of one call's inference, and
conservative suffixes only after an unsettled part.

### 2. Classifying arms

`UnionType::canonicalizeTypes` classifies each arm that is not a union by
`elemType->info->reachesCycle()` instead of `elemType->isLooping`. A nested
canonical union contributes its looping arms as looping and its non-looping
arms classified again (`:1306-1316`): inference can make a sorted arm cyclic
after its union was built, when a placeholder below it gets its type
(`[T] | number` with `T` inferred as a recursive type), and flattening that
union would otherwise copy the cyclic arm into the next sort. For a settled
acyclic arm the query is a cached "no".

A union is canonicalized once while Sema completes it
(`DeclareScopeTypes::canonicalizeUnionType`, `FlowChecker-scopetypes.cpp:1270-1303`,
from `UnionArmsDone`, `:1068-1080`) and again by
`fixupNonLoopingArmsRecursive` (`:1590-1613`), which dedupes arms whose
temporary classes were replaced. The second pass classifies all the union's
arms again, as the first did, against the types as they are when the sweep
visits the union. By then every part has settled, so a looping arm that the
first pass kept out of the sort only because it met an unsettled part moves
into the sorted list, unless it reaches another union whose own
conservative suffix the sweep has not yet removed: the sweep visits the
forward unions in order and does not revisit dependents when a suffix
disappears, so such an arm stays looping.
That partition is conservative, never unsafe: an arm is sorted only if it
reaches no cycle and no looping suffix. This is what lets settled equal
arms merge: in `type B<T> = number; type C<T> = [B<D>]; type D = [B<D>] |
C<number>;` the first pass puts `[B<D>]` in the looping list (it reaches
the unexpanded `B<D>`) and `C<number>` in the sorted one; both become
`[number]`, and only the second classification brings them into one list,
where they merge and `D` collapses to `[number]`, as it does today (where
the sticky flags put both in the looping list, which dedupes them by
`equals`). Keeping the first pass's looping arms instead leaves two equal
arms in different lists, and `regress-generic-union-cycle-7.js` and code
indexing `D` stop compiling. No cached answer goes stale: a "yes" that rests
on a conservative looping arm alone is never cached (section 1), and a
union whose count changes drops its cached shallow hash, with the
records that hold it moved to their new buckets (section 7). A union that another
union flattened before the fixup keeps its first partition there; that is
the provisional-partition limitation of "Out of scope".

A union rebuilt from its arms (`FlowChecker::widenLiteralType`,
`FlowChecker.cpp:3200-3225`) is a new union and classifies its arms again,
with what is settled by then.

### 3. `compare`'s precondition

`TypeInfo::compare` asserts in Debug that neither operand reaches a cycle,
and its doc comment states the precondition (`FlowContext.h:139-152`). By
the definition, an operand that reaches no cycle reaches no unsettled part
and no union with looping arms, so the assertions in `OrderQuery::nextPart`
(`FlowContext.cpp:1069-1074`), that every union is canonical and has no
looping arms, become invariants. `TypeInfoLessThan` (`FlowContext.h:176-180`)
has no users and is deleted.

### 4. Deleting the looping walks

Delete `FlowChecker::FindLoopingTypes` (`FlowChecker-scopetypes.cpp:149-226`),
`FlowChecker::findLoopingTypes` (`:1788-1790`) and their declarations and
comments (`FlowChecker.h:552`, `:571-579`, `FlowChecker-scopetypes.cpp:14`),
the two calls in `parseUnionTypeAnnotation` and
`parseNullableTypeAnnotation` (`FlowChecker.cpp:2959-2978`), the marking in
`beginForwardType` (`FlowChecker-scopetypes.cpp:1120-1125`; the insertion
into `completeVisited`, the cycle check and both circular-reference
diagnostics, `:1164-1203` and `populateTypeAlias`, `:817-872`, stay), and
`Type::isLooping` (`FlowContext.h:195-197`). `FindLoopingTypes` writes only
`isLooping`, and its `hermes_fatal` on a `GenericType` (`:207-209`) is a
sanity check that no test reaches; the predicate treats a `GenericType` as
unsettled instead.

### 5. The structural hasher

`StructuralTypeHasher` (issue 1) is unchanged. It decides with its own walk
which nodes reach a cycle (`FlowTypeHash.cpp:198-243`), by the same parts
but without the predicate's second clause, and its consistency argument
needs only that `equals` preserves its classification
(`FlowTypeHash.h:29-90`). The partition rule does not enter: for any two
canonical unions that `equals` accepts, their non-looping arms match by
position and their looping arms as sets, which is what the hasher hashes.
It does not depend on how arms were partitioned. A test pins the one case
where the two classifications differ: a union whose looping arm reaches no
cycle (a conservative partition, built directly) hashes alike for equal
copies in both query orders.

### 7. The union hash

`UnionType::_hashImpl` (`FlowContext.cpp:1695-1699`) hashes the kind and
the non-looping count. `TypeInfo::hash` caches its first result
(`FlowContext.h:110-114`), and Sema's generic specialization keys read it
(`TypeArrayDenseMapInfo`, `FlowChecker.h:31-55`), the only reader of a
union's shallow hash: no other kind's `_hashImpl` reads a nested type's
hash, and `StructuralTypeHasher` reads `TypeInfo::hash` only for leaves and
the labels of other kinds, computing a union's label itself from the kind
and the current non-looping count (`FlowTypeHash.cpp:158`), which this
change leaves alone. The
fixup rewrites a canonical union in place, deduping arms (dz
`01a2922c-27e9`) and now also moving settled arms into the sorted list, so a
key built before the fixup keeps the old count, and a lookup with an equal
union built after it misses and makes a second specialization:

```js
type R = [A] | boolean; type A = G<U>; type U = [A] | string;
type U2 = [A] | string; type G<T> = number;
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
function f(b: Box<U>): void { const c: Box<U2> = b; }
```

compiles at `48e89935307e` (the sticky flags gave `U` and `U2` the same
split) and fails with section 2's reclassification alone ("cannot assign
class Box<union U> to class Box<union U2>"): `G<U>` hashes `U` while it
holds `[A]` looping.

A hash that reads only the kind would never go stale, but it puts every
union argument in one bucket: N specializations of one generic whose
arguments differ only in distinct unions cost `O(N^2)` key comparisons. On
800 distinct unions of 2 to 9 object arms, each an argument of `Box`,
`-typed -dump-sema` took 49% more instructions than with the count hash
(576 M against 385 M; 19% at N = 200). No property of a union that both
spreads unions and stays fixed while the fixup rewrites them exists without
reading arms whose `info` can still change (an unexpanded generic alias
arm, an inference placeholder), so the hash keeps the count, and the stale
keys are repaired instead:

A first repair, rebuilding every specialization map after any in-place
rewrite, was correct but cubic: the rewrites happen once per scope and once
per iteration of the fixup's re-lookup loop, and each rebuild re-inserts a
whole map (55 times the parent's instructions for 400 functions that each
declare a local recursive union keyed by `Box`). The repair is therefore
targeted:

- `UnionType::setCanonicalTypes` drops the union's cached `TypeInfo::hash`
  (the next `hash()` recomputes it from the new count).
- A generic's specialization table (`GenericInfo`, for both
  `FlowChecker::generics_` and `genericAliases_`) keeps its records (key,
  specialization, the hash it was filed under, its position in its
  bucket) in insertion order and indexes them by hash value: a map from a
  hash to a vector of record indices, in no particular order. A lookup
  hashes its key, scans that whole bucket, and returns the record with the
  smallest index whose key `equals` it; an insertion appends a record to
  the table and its index to the bucket. Equal keys may coexist (nothing
  asserts on them, unlike a `DenseMap` keyed by the key itself), and a
  lookup finds the earliest, whatever the order of the bucket.
- `FlowChecker` indexes, for every canonical union that is a type argument
  of a record, the records that hold it directly. Only a direct argument's
  hash reads the union: no other kind's hash reads a nested type's hash.
- `DeclareScopeTypes::canonicalizeUnionType` is the only place Sema
  rewrites an already canonical union in place (the fixup's union pass, its
  re-lookup loop, and a completion that reaches a union shared by several
  alias `Type`s). When the rewrite changes the union's non-looping count,
  and so its hash, it recomputes the full hash of each record that holds
  the union directly (each such record is indexed once, however many of
  its arguments are the union) and, if it differs from the filed one, moves
  the record: a swap-remove from its old bucket using its stored position
  (updating the position of the record swapped into its place), then an
  append to the new bucket, constant and amortized constant time. A rewrite that changes
  only equality leaves every record in its bucket, where lookups compare
  keys with `equals` again; a collapse gives the union's `Type` the arm's
  info and leaves the old union, and the keys that hold it, unchanged.
- When a rewrite makes two keys equal, every later lookup finds the earlier
  record. `fixupUnionsAndGenericTables`'s re-lookup loop re-points each
  forward generic class instantiation it tracks to the winner of its own
  lookup, as it already does for `C<T | T>` and `C<T>`; an instantiation
  that the loop handled before a later iteration made its key equal to an
  earlier record is not revisited and keeps its class (the
  provisional-partition limitation). Nothing re-points other earlier uses of the
  later one, generic type-alias instantiations included; they keep it, a
  distinct nominal class whose key compares equal to the earlier one's
  ("Out of scope"). Every specialization stays listed in its table, so
  code that enumerates a generic's specializations still sees it.
- Keys can also become equal without a union rewrite, when a temporary class
  nested in two keys is replaced by one final class. The parent's
  `DenseMap` then returns whichever equal key it probes first, or asserts
  when it grows; the table returns the earliest. This is accepted as part of
  this change, and the equivalence check below logs every lookup whose
  bucket holds two equal records, and, in the parent, every insertion into
  a map that already holds two equal keys (where its growth would assert).
- Cost: a lookup or insertion costs a hash and the `equals` calls on the
  records sharing it, as a `DenseMap` probe does, except that a lookup
  compares the whole bucket rather than stopping at the first match; a
  rewrite that changes a count costs, per record holding the union
  directly, one full-key hash and an amortized constant-time move. No table is ever
  rebuilt.

This closes dz `01a2922c-27e9`.

### 6. Test infrastructure

`FlowTypeBuilder::unionOf` (`unittests/IR/FlowTypeBuilder.h:343-377`) takes
the partition from its caller, which may build cycles from forward types
not yet defined. It keeps that interface and checks the partition against
the predicate. The non-looping arms, flattened, must be ready before
`unionOf` sorts them: it asserts that none reaches an undefined forward type
or a cycle. The looping arms are checked at once if none reaches an
undefined forward type, otherwise when the last of them is defined
(`define`, `:322-341`), for every such union, whatever its number of
looping arms. Fixtures that need a
partition the predicate rejects build it directly, as
`FlowTypeEqualityTest`'s `canonicalUnion` (`FlowTypeEqualityTest.cpp:34-48`)
does, and say so. `FlowTypeEqualityTest.DeepCoprimeCycles` (`:214-235`)
stops calling `compare` on its cyclic types; `DeepChains` keeps it.

## Out of scope: provisional partitions

`DeclareScopeTypes` canonicalizes a union as soon as its immediate arms are
resolved, while parts below them may still be unsettled. The fixup
classifies its arms again (section 2), but a union that flattened it before
that keeps the first partition, the sweep's order can leave an arm
conservatively looping, and two specializations whose keys only the fixup
makes equal (created before the fixup) both stay in use where they were
used: later lookups find the earlier one (section 7), but
nothing re-points the uses of the other; such unions and classes differ
from equal ones built later. Two generic placeholders also compare equal by identity, so arms
that differ only in unexpanded generic aliases can be deduplicated. And an
inference constraint union keeps the partition it got while its placeholder
was a leaf: section 2's reclassification protects later unions that
flatten it, not the constraint union itself, which a callback parameter can
carry out. All three fail at `48e89935307e` too. Fixing the first two needs
canonicalization to wait until the parts below the arms settle; the third
needs inference to rebuild the constraint types it hands out. They are filed
as dz issues with this change.

```js
// E.value's union is fixed before U, so it keeps [U] looping.
type R = [A] | {r: number}; type E = {value: [U] | {e: number}};
type U = [A] | {u: number}; type A = G<U>; type G<T> = number;
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
function f(b: Box<E>): void {
  const c: Box<{value: [[number] | {u: number}] | {e: number}}> = b;
}
// [A] and [B] dedupe while A and B are generic placeholders.
type R = [A] | boolean; type A = GA<B>; type B = GB<U>; type U = [A] | [B];
type GA<T> = number; type GB<T> = string;
function f(n: [number], s: [string]): void { const x: U = n; const y: U = s; }
// x keeps the constraint [T] | number, [L] sorted.
type L = {next: L};
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
function mk<T>(x: T): Box<T> { return new Box<T>(x); }
function f<T>(t: T, cb: (x: [T] | number) => void): void {}
function g(l: L): void { f(l, x => { let b: Box<[L] | number> = mk(x); }); }
```

The fixup does not re-sort unions that a temporary class's replacement
reorders unless they are forward unions; this is not changed here.

## Expected output changes

Output changes only where a union's partition changes, that is where the
old walks and the predicate disagree on an arm, or where the parent read a
stale union hash, rewrote a canonical union in place, or held two equal
keys in a specialization map, which also happens without a union rewrite
(section 7), whose repair (records moved to their current buckets, the earlier of two equal
keys found first) can reuse an equal
specialization the parent duplicated. The scratch probe counted,
for each arm that is not a union:

| input | arms | old looping, now sorted | old sorted, now looping | programs with a disagreement |
|---|---|---|---|---|
| typed lit tests (558) | 187,537 | 306 | 4 | 20 |
| `gen.py` corpus (10,000) | 5.9 M | 46,794 | 489 | 3,007 |
| conditional-union corpus (10,000) | 4.4 M | 0 | 33,999 | 7,195 |

Old looping, now sorted: arms the old walks marked because they lay on a
completion path that closed a cycle through a generic class's type argument
(classes, and tuples, objects and functions that reach a cycle only through
a class, e.g. `[B<D>]` in `regress-class-union-dedup.js`), or whose `info`
became `any` after a circular-reference error. They reach no cycle and move
into the sorted list, where classes compare by id. Old sorted, now looping:
cyclic arms of unions the checker built, of unions whose arms the old walks
missed (`recursive-type.js`, `recursive-compare-coprime-cycles.js`), and
arms that reach a union with a looping arm (the 3cee case). They move to the
looping list, in source order. The memo's "only unions that sort cyclic arms
change" understates the first group, which changes for the same reason.

Moving an arm changes what the sorted list does with it: deduplication by
adjacency, literal absorption, `true | false` folding, and the void/null
positions that `hasVoid`, `hasNull` and `UnionExcludes` read
(`FlowContext.cpp:1328-1370`, `:1596-1626`, `FlowContext.h:349-364`). It can
also change which unions `equals` accepts, and through that the
specializations Sema reuses (`FlowChecker.h:31-55`), flow and cast decisions
that compare invariant parts with `equals` (`FlowRelation.cpp`), and the
order in which the lowering meets arms. These are the intended effects. A
changed program is acceptable when its diagnostics only lose errors that
the old partition, a stale union hash or a stale resident key caused, it
compiles whenever the parent did, nothing crashes or asserts, and its other
diffs follow from the arm moves or from a lookup that now finds its equal
specialization through the repaired table: arm
order and numbering; arm membership by the sorted list's rules (adjacent
duplicates, absorbed literals, `boolean` for `true | false`, void/null
placement); the reuse of an equal specialization or IR type; flow and cast
decisions that follow from the changed equalities; and the IR that follows
from all of these.

## Tests

- Lit (`test/Sema/flow/`): the two `Box` programs type-check (they fail at
  `48e89935307e`). The program of dz `01a2832c-cafc`, with its arms written
  in each of three orders, gives three equal unions: assigning between them
  through `Box` type-checks, and each prints its looping arms in source
  order. dz `01a28b21-3cee`'s program gives its diagnostics and exit status 2
  under ASan Debug, and its two valid-code repros,
  `type L = null | {next: L}; type A2 = ?L; type A10 = [A2] | [?{}];` and
  `type L = null | {next: L}; function f(c: boolean, l: ?L, o: ?{}) { const u = c ? {v: l} : {v: o}; }`,
  pass; all three assert at `48e89935307e`. The forward-union case of the
  review (`type W = number | string; type R = [U] | boolean; type U = C<V> |
  number; type V = [U] | [W]; class C<T> {}`) passes under ASan Debug
  without comparing a raw union. The inference case of the review
  (`type L = {next: L}; function f<T>(t: T, cb: (x: [T] | number) => void):
  void {}` called as `f(l, x => { const u = b ? x : "s"; })`, and a variant
  whose constraint has two arms over `T` and whose conditional adds `[l]`)
  passes under ASan Debug: the inherited arm `[L]` is not sorted. A
  scratch prototype of the design asserts on both without the
  reclassification of inherited arms, and passes with it. The lit tests of the circular-reference
  diagnostics (`union-cycle-error.js`, `union-chain-cycle-error.js`,
  `generic-type-alias-cycle-error.js`, `generic-type-alias-union-cycle-error.js`)
  keep their diagnostics. Section 7's program and a variant keyed by
  `Box<U | number>` compile; so do its variant `type K = Box<U>; type K2 =
  Box<U2>; function f(k: K): void { const c: K2 = k; }`, where both
  specializations exist before the fixup, and the sweep-order program of
  "Out of scope" with an anonymous `Box<[U] | {e: number}>` argument
  declared before `U`, whose union changes its count in the fixup's
  re-lookup loop, used next to an equal `Box` argument built later. Equal unions with nullable recursive arms
  match through `Box`: `{v: ?L} | {v: number}` built by a conditional and
  annotated, `{v: L | void}` arms, `?L | number`, and `[?L] | [number]`,
  with `type L = null | {next: L}`. A program whose enclosing union is fixed before
  the union it reaches, `type R = [A] | {r: number}; type E = {value: [U]
  | {e: number}}; type U = [A] | {u: number}; type A = G<U>; type G<T> =
  number;` (object arms, which sort after tuples, so the printed order
  shows the partition)
  with all used, passes under ASan Debug, and its dump shows `U` without a
  looping arm and `E.value` keeping `[U]` looping.
- `TypeInfo::reachesCycle` unit tests: on a cycle; reaching a cycle without
  being on one; a DAG; a cycle through each kind of part (union arm, tuple
  element, field, indexer key, indexer value, `this`, parameter, return,
  placeholder element); a class as a leaf; a canonical union with a looping
  arm whose arms are acyclic; an unsettled part (a `GenericType`, a null
  `info`, a raw union) answers yes, and after it settles acyclic, and
  separately cyclic, a second query answers no, and yes; a placeholder
  answers no and is not cached, and after its `info` becomes a cyclic type a
  second query answers yes; a type whose path to a self-recursive type
  (cached "yes" before the query) passes through a placeholder array's
  element answers yes, is not cached, and answers no after the array's
  `info` becomes the array class; a type that reaches a union whose looping suffix
  is acyclic answers yes, is not cached, and answers no once the union's
  `Type` collapses to one acyclic arm; a 100,000-deep chain and cycle
  without recursion.
- Death test: `compare` on a type that reaches a cycle asserts.
- Invariant test, from the generator of the issue's search (random sets of
  mutually recursive exact objects, as in the scratch
  `CompareCacheExperiment`), with random acyclic arms mixed in: (a) every
  triple of acyclic arms satisfies trichotomy and transitivity, and
  `compare == 0` exactly when `equals`; (b) for random shuffles of each arm
  set, `maybeCreateUnion` returns unions that are `equals`, have identical
  non-looping sequences, and hash alike in `StructuralTypeHasher`. (b) fails
  at `48e89935307e` on the issue's triple.
- Mutations, each failing a named test: classify by structure only, without
  the second clause (the fixup-order lit test, whose `E.value` then sorts
  `[U]`, and the `reachesCycle` test of a union whose looping arm is
  acyclic; the 3cee repros' arms also reach real cycles, so they need not
  fail); keep a union's cached hash across `setCanonicalTypes`, or skip the
  bucket move (section 7's lit tests, including one whose count changes in
  the fixup's re-lookup loop and one where `K = Box<U>` and `K2 = Box<U2>`
  are both specialized before the fixup); return the first equal record of
  a bucket instead of the earliest (the `K`/`K2` test, whose dump pins
  which class a later lookup and the re-pointed uses get: the fixup moves
  `K`'s earlier record into `K2`'s bucket after it, so the first equal
  record there is the later one); treat a raw union as settled (the
  forward-union lit test); cache an answer that met an unsettled part, or a
  placeholder (the second-query unit tests); keep the first pass's looping
  arms at the fixup (`regress-generic-union-cycle-7.js` and a lit test that
  indexes its `D`); cache
  an answer that rests on the second clause alone (the collapse unit test);
  copy a nested union's sorted arms without classifying them (the inference
  lit test).

## Equivalence

Two scratch builds, not committed: the parent `48e89935307e` and the fix,
each logging at every canonicalization the partition it chose for each arm
(by the old flag in the parent, the predicate in the fix) and whether the
union collapsed, and in the parent also the predicate's answer. Release
builds of both then compile, with `-typed -dump-sema`, `-typed -O0 -dump-ir`
and `-typed -O -dump-ir`: the typed lit tests (replayed through lit with
recording wrappers, as for issue 1), the typed benchmarks, the `gen.py`
corpus, a corpus of conditional unions over groups of mutually recursive
objects, fed to a generic function (seeds 1-5 × 2,000 each), and a corpus
of section 7's shape, varied (generic aliases inside a union's cycle keying
a specialization next to equal unions; seeds 1-5 × 1,000). The parent's
log also records each read of a union's cached `TypeInfo::hash` that no
longer matches the union, and each in-place rewrite of an already canonical
union that changes its arms or collapses it, whether or not its hash is
cached (a resident key, the union itself or a tuple or object holding it,
that a lookup can miss without reading the union's hash, or that can come
to equal another). Required:
every program where the parent's log shows no disagreement, no stale read
and no such rewrite and no insertion into a map holding two equal keys, and
the fix's log shows no lookup whose bucket holds two equal records, gives
byte-identical
stdout, stderr and exit status in both builds, and the two logs agree arm
for arm; every program with any of these meets the acceptance rule of "Expected output changes", checked automatically (no new error message, no
exit status 2 or crash where the parent had 0) and by reading a sample of
the diffs of each kind of disagreement.

## Cost

The predicate is linear and amortized over settled types, with the
exceptions of section 1 ("Cost"); cyclic arms cost
`O(k^2)` `equals` calls per union, as looping arms do today; and
`FindLoopingTypes`, which is exponential on DAG-shaped types (dz
`01a28b21-2fde`), is gone. Compile time: `instructions:u` of Release
`hermesc -typed -O -emit-binary` on the typed benchmarks, confirmed with
callgrind above 0.5%. The union hash (section 7): the generated program
with N = 200, 400 and 800 distinct unions as arguments of one generic class
costs no more than at the parent, and so do generated programs that make
the fixup rewrite keyed unions: N functions each declaring a local
recursive union keyed by `Box`, N anonymous `Box<[U] | {e_i: number}>`
arguments declared before `U` (rewritten in the re-lookup loop), and N
forward unions `W_i = [U] | {e_i: number}` keyed by `Box` (N = 100 to
800); the corpora report how many records the rewrites move.

## Issues

Closes dz `01a2832c-cafc`, dz `01a28b21-3cee` and dz `01a2922c-27e9`. Files
the three bugs of "Out of scope". dz `01a28b21-2fde` (next) is then reduced
to `completeForwardType`.
