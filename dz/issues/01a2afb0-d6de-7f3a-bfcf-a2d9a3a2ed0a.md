---
id: 01a2afb0-d6de-7f3a-bfcf-a2d9a3a2ed0a
title: Typed class field without an initializer keeps an earlier value where JS
  resets it to undefined
type: bug
status: open
resolution: null
component: compiler
assignee: null
created: 2026-12-26T00:12:11.871Z
creator: Tzvetan Mikov <tmikov@gmail.com>
---

In JS a class field without an initializer is set to `undefined` at the point
where the fields of its class are initialized, in source order: before the
constructor body in a base class, when `super()` returns in a derived class, and
during the class definition for a static field. A typed class declaration gives
its fields their default values earlier, when the object is allocated or, for a
static field, when the scope is entered, and has no initializer code for a field
without an initializer (`SemanticResolver::visit(ClassPropertyNode)`,
`ESTreeIRGen::genFieldInitFunction`). A value stored between the two points
survives:

    class A { x: any; constructor() { this.x = 5; } }
    class B extends A { x: any; }
    class Base { constructor() { this.init(); } init(): void {} }
    class D extends Base { x: any; init(): void { this.x = 3; } }
    class F { a: any = this.set(); x: any; set(): any { this.x = 3; return 1; } }
    class T { static a: any = T.set(); static x: any; static set(): any { T.x = 3; return 1; } }
    print(new B().x, new D().x, new F().x, T.x);

`hermes -typed` prints `5 3 3 3`, at `-O0` and `-O`. The same program without the
types prints `undefined` four times, in Hermes without `-typed` and in node.
`x;` in place of `x: any;` behaves the same under `-typed` (before the fix of dz
`01a291ec-85e7` it crashes the compiler).

What a typed field should do is a decision about the language. A store of
`undefined` is possible only if the field's type admits it. If `A.x` and `B.x`
are both `number`, JS's value is not of the field's type, and the choices are to
keep the value, to store the type's default (0) or to report an error for a field
that is declared again without an initializer. A store also needs an initializer
function in classes that have none today, unless the compiler can prove that
nothing wrote the field before. If keeping the value is what typed mode wants,
`doc/TypedLanguage.md` should say so.

Found while fixing dz `01a291ec-85e7`.

## Log

- 2026-12-26T00:12:11.871Z  Tzvetan Mikov <tmikov@gmail.com>  created
- 2026-12-29T11:12:44.596Z  Tzvetan Mikov <tmikov@gmail.com>  comment
    Looked at on 2026-12-28, not fixed, because it is a decision about the language: keep the earlier value, store the default of the type, or report an error. The last two also need initializer functions in classes that have none today.
