# Typed Language

The typed language implementation is in progress and considered unstable. This is a usage guide that explains how to use it and what features currently work.

## Type System

The Flow type syntax is supported (use `-typed`).

The TypeScript type syntax is partially supported (use `-parse-ts` to convert TS to Flow before compilation).

### Primitive Types

* `void` (`undefined`)
* `null` (`null`)
* `boolean` (`true`, `false`)
* `string` (`"abc"`)
* `number` (`1`, `3.5`, `Infinity`, `NaN`)
* `bigint` (`1n`)

### Integer Types

* `i32`: the integers from -2^31 to 2^31 - 1
* `u32`: the integers from 0 to 2^32 - 1

They are subtypes of `number`, so an integer can be used wherever a `number` is expected. Neither is a subtype of the other. The compiler keeps variables of these types as 32-bit integers. Parameters, results, fields and array elements still hold ordinary numbers, because untyped code can see them.

In native code, loops that count, hash or manipulate bits become many times faster. Code that only loads numbers from fields or arrays, adds a few of them and stores the result does not get faster, and can get slower. Neither does bytecode, which has no integer instructions.

```
function hash(s: string): u32 {
  let h: i32 = -2128831035;
  for (let i: i32 = 0; i < s.length; ++i)
    h = Math.imul(h ^ s.charCodeAt(i), 16777619);
  return h >>> 0;
}
```

They are not part of Flow. For Flow, declare them as `type i32 = number; type u32 = number;`. The compiler then treats them as `number` too, so leave that out of the compiled program. The program does the same either way, except for `-0` and on overflow.

#### Getting an Integer

* An integer literal in the range can be used directly: `let i: i32 = 5`. In `let x = 5`, `x` is a `number`.
* A bit operation can be used directly if its result always fits. `a >>> b` is a `u32`, and also an `i32` if `b` is a literal from 1 to 31. `a & b` fits both types if one operand is a literal from 0 to 2^31 - 1. All others are an `i32`.
* A cast from `any` to a literal type does not check the value. If a variable of such a type decides that a result is an `i32` or `u32`, it is checked: with `const one: 1 = x`, `i + one` throws a `TypeError` if `one` is 1.5.
* Any other `number` needs a cast, `(x: i32)`, which throws a `TypeError` if the value is not an integer in the range. So does a cast between `i32` and `u32`. `i >>> 0` and `u | 0` convert between them without a check.
* `any`, and a nullable type like `?i32`, are cast implicitly, as for other types.

```
const middle: i32 = (low + high) >>> 1;
let u: u32 = (n: u32);    // checked
u &= 255;
u |= 1;                   // error: the result is an i32
```

#### Operators

| Expression | Type |
|---|---|
| `a + b`, `a - b`, `a * b` with two `i32`, or an `i32` and a literal in its range | `i32`, and the same for `u32` |
| `++`, `--` | the type of the variable |
| `-i` | `i32` |
| `u % d` with a nonzero literal `d` in the range of `u32` | `u32` |
| a bit operation with an `i32` or `u32` | the one that fits. If both do, that of the operand: `i >>> 1` is an `i32`, `u & 255` a `u32` |
| everything else, such as `i / 2`, `i + u`, `-u` and `i + 0.5` | `number` |

The comparison of an `i32` with a `u32` compares their values, so `-1 < u` is always true.

There is no `-0` among the integers: `0 * -5` and `(-0: i32)` are 0.

#### Overflow

If the result of `+`, `-`, `*`, `++`, `--` or unary `-` with an integer type is not in its range, the program is wrong:

* without optimization (`-O0`, `-Og`) it throws a `TypeError`. The variable that was to be assigned keeps its value;
* with optimization the result wraps around.

`-Xcheck-integer-overflow` and `-Xcheck-integer-overflow=0` select one of these at every level.

For arithmetic that should wrap, use a bit operation, as in JS. `+`, `-`, `*` and unary `-` that are directly an operand of one are never checked, and give what they give in JS. `i32` and `u32` can be mixed there:

```
h = (h * 31 + c) | 0;     // wraps, in every mode
u = (u + i) >>> 0;        // moves u by a signed distance
h = (f(h + 1)) | 0;       // h + 1 is an argument, so it is checked
```

`(a * b) | 0` rounds large products like in JS. Use `Math.imul(a, b)` for the low 32 bits of the exact one.

#### Integers in Unions

`?i32` and `u32 | string` are fine. A union cannot contain an integer type and another number type: `i32 | u32`, `i32 | number` and `u32 | -1` are errors. Where the compiler computes such a union, as for `c ? i : u`, the result is `number`.

### Native Types

* `c_ptr` (raw C pointer)

### Any/Mixed

* `any` is a supertype of all types, casts implicitly to other types with a runtime type check.
* `mixed` is a supertype of all types, but does not cast implicitly.

### Empty

* `empty` has no values. It is the subtype of all other types.

### Literal Types

* String literal types: `"left"`, `"right"`
* Number literal types: `1`, `-3`
* Boolean literal types: `true`, `false`

`"abc"` is typed as `"abc"`. Literal types flows into their general (widened) types, and into another literal only when the value is identical. Operators treat a literal as the widened type. This can be used for tagged unions and string enums.

#### Widening

A fresh literal is widened to its general type (`"abc"` -> `string`) when it becomes the inferred type of a mutable binding, for example:

* `let`/`var`: `let x = 'a'` infers `string`.
* Array literals: `['a','b']` infers `Array<string>`.
* Object fields, indexer keys, and indexer values.

The literal is kept (no widening) for `const`, or any annotated context (e.g. `Array<"a">`).

#### Absorption in unions

A literal arm is dropped from a union that already contains a type the literal flows into: its general type, `any`, or `mixed`. So `string | "abc"` is just `string`, while `"a" | "b"` stays a union.

### Unions

`A | B` indicates a union between two types `A` and `B`. Values that are either `A` or `B` are valid values of `A | B`. Unions may be cyclic, but cycles must include another type. For example: `type A = A` is invalid, but `type A = [A, B] | null` is valid.

### Arrays

The typed language implements Array as a generic: `Array<T>` or `T[]` both work, and mean the same thing.

These soundly typed arrays are incompatible with untyped JS arrays and are more restrictive. They do not allow holes or empty spaces: every element of an array `a` in the range `[0, a.length)` _must_ be of type `T`. Indexed access to arrays is bounds-checked and throws on out-of-bounds access.

### Tuple

Tuples are shown with brackets: `[A, B, C]`.

When instantiating a tuple, it is typically necessary to specify the type to avoid confusion with arrays:
```
var x: [number, string] = [1, "abc"];
```

Tuples are objects with properties `"0"`, `"1"`, ..., not arrays, so
untyped code that expects an iterable (e.g. `new Map(Object.entries(o))`)
does not accept them. Like object literals, they are frozen to untyped code.

The length of a tuple is a constant that is part of its type. `t.length` can be
read in typed code, but not written. The object has no `"length"` property, so
untyped code reads `undefined`.

### Objects

All object types in the typed language are _exact_ objects.
```
var obj: {a: number, b: string} = {a: 1, b: "xyz"};
```

They must have exactly the set of properties listed in their type (no extra properties allowed). Properties must be in the same order as the type requires. This allows the compiler to make access extremely efficient.

Object literals with exact types are frozen to untyped code, even when assigned to `any`: untyped code cannot add, delete or write their properties. The empty literal `{}` is an ordinary extensible object. Use an indexer type, e.g. `({a: 1}: {[string]: number})`, for an object that untyped code may modify.

An object literal with a method, an accessor or a `__proto__: value` property has type `any`. Its properties are type-checked all the same, and a method is checked like a function expression, so it cannot have type parameters. `super` has type `any` in such a method.

#### Variance

Object properties (and indexers, below) may carry a variance sigil:
```
var obj: {+ro: number, -wo: string} = {ro: 1, wo: "x"};
```
`+` or `readonly` makes a property read-only (covariant); `-` or `writeonly` makes it write-only (contravariant). The default (no sigil) is invariant: readable and writable, and subtyping requires the property type to match exactly.

#### Indexers

An object type may declare a single _indexer_ (index signature) instead of named properties, describing a dictionary with a uniform value type:
```
var dict: {[string]: number} = {};
var n: number = dict["x"];   // read
dict["y"] = 3;               // write
var m: number = dict.x;      // dot access works too
dict.y = 3;
```

An object type has at most one indexer, and an indexer cannot be combined with named properties. The key type is checked against the index expression.

Reads yield `T` but are checked by a checked cast at runtime (so a read of a missing key throws if `undefined` is not in `T`). Writes require the value type `T`.

Non-computed access (`dict.x`) routes through the indexer using a `string` key, so it requires a `string`-keyed indexer.

An object with named properties flows into a `string`-keyed indexer type only if the indexer is read-only, since `delete` through the indexer would break the properties' types. An object literal constrained to an indexer type is itself an indexer object.

Spreading an object that has an indexer produces an object with an indexer of the same key type. If the result also has named properties, they fold into the indexer and its value type becomes the union of all the value types:
```
var d: {[string]: number} = {};
var a = {...d};            // {[string]: number}
var b = {...d, x: "s"};    // {[string]: number | string}
```

A computed property (`{[k]: v}`) in an object literal also produces an indexer object: the key type is the union of all computed key types (plus `string` if named fields are present, plus any spread indexer key type), and the value type is the union of all value types. Mixing computed and named properties results in an indexer. If the literal is constrained to an indexer type, its key and value types are used.

```
var k: string;
var x = {[k]: 1};          // {[string]: number}
var n: number;
var y = {[n]: 1};          // {[number]: number}
```

### Functions

Function types can be quite complex:
```
type F = (this: string, x: number, y?: boolean) => void;
```

The type can contain the type of `this` inside the function, as well as optional arguments.

If a function has NO type annotations, it is considered to be an "untyped" function, and calls to it _will not be typechecked_. This allows for convenient calling to untyped JS from typed JS without extra effort or modification.

### Classes

Classes are declared as in JS:
```
class C {
  x: number;
  y: number;

  constructor(x: number, y: number) {
    this.x = x;
    this.y = y;
  }
}
```

Classes in the typed language are _nominally typed_. This means that two classes that happen to have the same field names cannot be used interchangeably.

Class methods can be decorated as final, meaning they cannot be overridden by a subclass:
```
class A {
  @Hermes.final
  foo(): number { return 1; }
}
class B extends A {
  foo(): number { return 2; } // ERROR
}
```

Methods and getter-only accessors are read-only; setter-only accessors are write-only.

`C.prototype` is the object holding the class's methods. It is read-only, and only methods that live on it are reachable: `@Hermes.final`, private and accessor members are stored in variables instead and cannot be read through it.
```
class A { foo(): number { return 1; } }
const f = A.prototype.foo; // OK
A.prototype.foo = f; // ERROR
```

A method read through `.prototype` is selected statically, not dispatched on the receiver.

Static members are stored in variables and resolved at compile time, including through `this` (the class) and `super` (the superclass) inside static members. To keep that consistent with JS:
* A subclass cannot redeclare an inherited static field or method.
* A static field can only be written through the name of the class that declares it, not through `this`, `super` or a subclass name, because JS would create a separate property on the receiver.
* A class declaration's name cannot be reassigned, so it always refers to exactly that class.
* A private static can only be accessed through the name of the class that declares it, because JS would throw for a subclass receiver.
* Static members cannot reference the class type parameters.
* Inside a generic class, a member access on the class name (`G.x`, `G.#x`) refers to the current specialization, which has its own static storage.
* `new this()` in a static method constructs the declaring class.
```
class A {
  static x: number = 1;
  static set(): void { A.x = 2; } // OK
  static bad(): void { this.x = 2; } // ERROR
}
class B extends A {
  static x: number = 3; // ERROR
}
B.x = 4; // ERROR
```

Class expressions are typed classes too, without static members, private fields and methods, final methods, accessors and type parameters. Their values are often used as `any`:
```
const L: any = class {
  x: number = 1;
  getX(): number { return this.x; }
  setX(x: number): void { this.x = x; }
};
const o: any = new L();
print(o.x, o.getX(), o instanceof L); // OK
o.setX(2); // OK
o.x = 2; // TypeError
```
* The instances and the prototype of a class expression are frozen to untyped code, like all typed objects: untyped code cannot add, delete or write their properties. In strict mode this throws a TypeError. As with any frozen object, it applies to an assignment to an object that inherits such a property too. The methods of the class can write its fields.
* An untyped class can extend a class expression. In its class body it can add and override methods, but calls through the type of the class expression, like `this.getX()` in its methods, do not call the overrides. It cannot have public fields, or write to those it inherits. The prototype of its instances is an internal object that inherits from the `prototype` of the untyped class.
* Typed code can construct and extend a class only in the scope that defines it, and in the loops and functions nested in it. The scope is the innermost loop body or function that contains the class. The condition and the update of a `for` loop with `let` or `const` belong to its body. This holds for class declarations too, and for their static members, accessors and final methods. Elsewhere, construct a class expression through `any`.
* A class expression can extend a variable. If the variable does not hold the class that it has by its type, but a subclass of that one, or if that class was evaluated again in the same scope in the meantime (see below), this throws a TypeError. The same check is made for a class declaration that extends a variable, if the class in the type of the variable is a class expression.
* If a class expression is evaluated several times in one scope, for instance in the condition of a `while` loop, every evaluation makes a class, but the typed code of all of them uses the methods of the last one. The body of a loop has a new scope in each iteration, so the classes there are independent.

### Optional Types

The `?` indicates that a type may also be either `null` or `void`:
```
type A = ?number;
```

### Type Aliases

Types can be aliased using the `type` keyword:
```
type A = number;
```

### Generics

Classes and type aliases can both be generic.

```
class Wrapper<T> { x: T }
type NumberTuple<T> = [T, number];
```

#### Bounds

A type parameter may have a bound (`<T extends Bound>`). Each type argument must flow into the bound, otherwise it's an error. Bounds are checked for each specialization of a generic. A bound may reference any of the type parameters, including its own (`<T extends C<T>>`). Example:

```
function g<T extends Base, U extends T>(x: T, y: U): void {}
```

## Typechecking

### Compile-time Typechecking

The compiler will emit errors for any type errors which can be detected ahead of time.

### Runtime Typechecking

Certain operations will result in checked casts which must happen at runtime.

```
function foo(a: any) {
  var b: number = a; // Checked cast inserted, will throw if 'a' is not a number.
}
```

### Type Inference

#### Variable Declarations

If the declarator has an annotation, it wins.

Otherwise the initializer is visited and its type becomes the declaration's type. Globals and `catch` variables are always `any`.

Reassignments to a `let`/`var` variable must obey the type inferred/declared at the variable's declaration.

#### Initial Values

A variable or field that has no value yet has the default value of its type:

| Type | Default |
|------|---------|
| `number`, `bigint` | `0`, `0n` |
| `i32`, `u32` | `0` |
| `string` | `""` |
| `boolean` | `false` |
| `c_ptr` | the null pointer |
| a literal type | the literal |
| `any`, `mixed`, `void`, `?T` | `undefined` |
| `null` | `null` |
| a union | `undefined` or `null` if it allows them, otherwise the default of one of its types |

Other types, such as classes, arrays, functions and `symbol`, have no default. Reading such a variable or field before it is assigned throws a `ReferenceError`.
```
let n: number;
print(n);                  // 0
let a: Array<number>;
print(a);                  // ReferenceError
```

This also holds for a read that runs before the declaration, in every iteration of a loop. There is no temporal dead zone in typed mode, and `-Xenable-tdz` is an error.

If the parameters of a function contain expressions, for example default values, a `var` in its body with the name of a parameter is a separate variable that starts with the value of the parameter, as in JS. The types must allow that, like those of a variable and its initializer. If a function declaration in the body has the name, the variable starts with the function instead.

If the parameters contain no expressions, a `var` or a function declaration with the name of a parameter is the parameter itself. A function replaces the value of the parameter, so its type must fit that of the parameter, and it cannot be generic.

#### Array and Tuple Literals

An array literal becomes a tuple or an array based on the constraint:

* Tuple constraint: each element is checked against the matching slot.
* Array constraint: each element is checked against `T`, with checked casts inserted as needed.
* No constraint specified: element types are unioned and the literal becomes `Array<union>`.
* Empty literal, no constraint: Warns and assumes 'any'. Annotate the declaration for a proper type.

Tuples are never inferred without context — `[1,"x"]` alone is `Array<number|string>`, not a tuple.

#### Generic Calls

When a generic call omits type arguments, each type parameter is attempted to be inferred. Arguments are processed in two passes: first those whose parameter type is a bare type variable, then those with complex types like `(T) => U` from left to right. Inference succeeds only if every placeholder is resolved.

Type arguments may also be supplied partially, in which case only the unspecified trailing type parameters are inferred:

```
function makePair<T, U>(a: T, b: U): [T, U] { return [a, b]; }
makePair<number>(1, 'a');  // T = number (explicit), U = string (inferred)
```

Matching is structural: same-kind containers (`Array`, `Tuple`, `ExactObject`, function types) recurse into their components, a union constraint tries each arm against a non-union concrete, etc.

Limitations:

* First-write wins: `[T, T]` against `[number, string]` fixes `T = number`, and the second slot then fails the regular flow check.
* Single forward pass: fixpoint iteration.

Calling a method that is not generic with type arguments is an error. Type arguments are ignored when the method's type is `any` (including `Array.push()`, which is currently typed `any`).

### Type Refinement

Typed language doesn't have full proper type refinement support yet but it supports a partial implementation that allows for certain use cases by implicitly checking `null` or `void` at usage time.

```
function foo(a: number | void): number {
  var b: number = a; // Typechecks at compile time, but will throw if 'a' is not a number.
  return b;
}
```

### Decorations on Function Declarations

JS decorator syntax (`@Hermes.foo`) does not apply to function declarations, so the typed language uses a `Hermes.decorate(...)` call to attach decorations:

```
function charAt(this: string, pos: number): string { return this[pos]; }
Hermes.decorate(charAt, Hermes.builtin);
```

* The call must appear as a statement immediately following the `FunctionDeclaration` it decorates.
* The first argument must be an identifier matching the preceding function's name.
* The second argument must be the decorator.
* Exactly two arguments are required.

## JS Language Features

The typed language is a subset of JavaScript. Most common ES2015+ constructs work, with the notable exceptions listed under "Not yet supported" below.

### Block Scoping

Typed mode always has ES6 block scoping, which untyped code only has with `-Xes6-block-scoping`. Disabling it with `-Xes6-block-scoping=false` is an error. Each iteration of a loop has its own `let`, `const` and `class` variables, so closures from different iterations do not share them:
```
const fns: Array<() => number> = [];
for (let i: number = 0; i < 3; i++) fns.push((): number => i);
print(fns[0](), fns[1](), fns[2]()); // 0 1 2
```

### Function Parameters

Function parameters can be typed, optional, defaulted, or destructured.

```
// Typed parameter.
function f(x: number): void {}

// Optional parameter (must come last). Inside the body, type is `T | void`.
function g(x: number, y?: string): void {}

// Default parameter.
function h(x: number = 1): number { return x; }

// Object destructuring parameter, with optional default.
function i({x, y}: {x: number, y: string} = {x: 0, y: ""}): void {}

// Array (tuple) destructuring parameter, including nested patterns.
function j([a, b]: [number, string]): void {}
function k({a: {b}}: {a: {b: number}}): void {}
```

### Destructuring

Destructuring is supported in variable declarations and parameters, including nested patterns and default values. Type annotations inside destructuring patterns are not allowed; annotate the whole pattern instead.

```
const [x, y]: [number, string] = [1, "abc"];
const {a, b}: {a: number, b: number} = obj;
```

Destructuring names in object patterns can have defaults, but typed tuple and `Array<T>` patterns don't support defaults yet.

An unannotated `let`/`const` loop variable is typed from the loop: the element type for `for-of` over a typed array, `string` for `for-in`, and `any` otherwise. Loop targets are checked against that type. An annotated destructuring pattern must match it exactly (no implicit casts), since its leaves are read without a runtime check.

### Spread in Array Literals

Spread of an array into an array literal is supported.

```
const xs: number[] = [1, 2, ...other];
```

### Spread in Calls

Only a tuple can be spread into a call, because only a tuple has a width that
is known at compile time. The elements are read out individually and passed as
ordinary arguments, so the call is a direct call, and arity and element types
are checked as if the elements had been written out by hand.

```
function f(a: number, b: string): void {}
const t: [number, string] = [1, "abc"];
f(...t);          // same as f(t[0], t[1])
f(...t, ...([]: []));
```

This works in calls, method calls, `new`, `super()`, `fn.call()` and
`$SHBuiltin.call()`. In the last two, the `this` argument is consumed
positionally and cannot itself be a spread.

`Array.push()` is the exception: it is special-cased rather than treated as a
real function, so it takes an array spread and rejects a tuple one.

An array cannot be spread into a call: its length is not known at compile time,
so neither is the call's arity. An untyped callee accepts an array spread, but
not alongside a tuple spread, because tuples are not iterable.

An element whose type needs a checked cast to reach the parameter type is
rejected, because there is no argument expression to attach the cast to.

### Tagged Templates

A tagged template is checked like a call of the tag. The first argument is the
template object, the others are the substitutions, and the result has the return
type of the tag.

```
function tag(strings: any, x: number): string { return strings[0] + String(x); }
const s: string = tag`a${1}`;
```

The template object is an untyped array, not an `Array<string>`. Its type is
`mixed`, so the first parameter of the tag must have the type `any` or `mixed`.

Generic functions, overloaded methods and native functions cannot be tags.
The built-in methods of strings and numbers can be tags, but are untyped there.

### Overloading

Class methods can be overloaded using the `@Hermes.overload` decoration. Overloaded methods must be final.
```
class C {
  @Hermes.final
  @Hermes.overload
  foo(x: number): string { return 'a'; }
  @Hermes.final
  @Hermes.overload
  foo(x: string): void {}
}
```

Overloads are resolved at compile time, and are not stored on the home object.

Both public and private methods may be overloaded, and an overload set may mix non-generic and generic overloads.

Restrictions:
* No overloading constructors/accessors
* Overloaded methods must be called (`var x = obj.overloadedMethod` is an error)

### Comparisons

Strict equality (`===` and `!==`) is type-checked. An expression `a === b` (or `a !== b`) is legal only when one operand's type flows into the other's without a checked cast, or for an `i32` and a `u32`.

Loose equality (`==` and `!=`) is generally disallowed. To compare two values of the same type, use `===` / `!==`. It exists for the `x == null` / `x == undefined` idiom used to test nullability. Specifically, `a == b` is allowed only when either operand has type `any`, or one operand has type `null` or `void` and `null` or `void` flows into the other type.

### Other Features

* Arrow functions (without type parameters).
* `for-of` loops over arrays.
* `try`/`catch`/`throw` (the catch binding is typed `any`).
* Template literals.
* Classes with static members, private fields and methods (`#name`),
  inheritance, `super` calls, and `super.method()` access.
* Getters and setters on classes (must be marked `@Hermes.final`).
* Rest parameters in function declarations and function types
  (`function f(...args)`).

### Not supported (yet)

* Spreading an array into a call (`f(...args)` where `args` is an array).
* Rest elements in tuple destructuring (`[a, ...rest]` on a tuple).
* Spread elements in tuple literals.
* `async` methods and generator methods.
* Computed property names in class definitions.
* Optional call expressions (`f?.()`).
* Type-checking of optional member expressions (`o?.x`). They read the property
  dynamically, and the result has the type `any`. Members that are not
  properties of the object are an error, anywhere in the chain: final methods,
  accessors, static members, methods of `Array<T>`, and the length of a tuple.
  There is no error if the key is not known at compile time, or if they are read
  from the result, as in `(o?.x).y`. Such a read does not find the member, and
  usually gives `undefined`.
* Type parameters on function expressions and arrow functions.
