# Syntax

## Source files and modules

A program is one or more source files. Top-level items are imports, `using` directives, namespaces, and declarations.

```sven
import std.math;          // module import
import "local.sven";      // file import
pub import std.text;      // re-export the imported names
using std::math;          // use names without qualification

namespace geometry {
    private const i32 SECRET = 0;   // hidden from other modules
    i32 size() { return SECRET + 1; }
}
```

Declarations are public by default; `private` hides them from other modules. A plain import is local to the importing module; `pub import` passes it on. Names are referenced through `::` paths (`std::math::max`, `geometry::size`). `using <namespace>;` brings that namespace's public names into scope. Imports must be reachable from the importing module; using a declaration requires an import.

The entry point is `void main()` or `i32 main()`. It takes no parameters.

## Lexical elements

- Identifiers start with an ASCII letter or `_`, followed by letters, digits, or `_`.
- Integer literals are decimal, hexadecimal (`0x`), or binary (`0b`). Underscores may separate digits (`1_000`).
- Floating literals have a decimal point and a digit after it (`1.5`). They have type `f64`.
- Character literals use single quotes (`'a'`, `'\n'`) and have type `u8`.
- String literals use double quotes and may not span lines (`"text"`, `""`).
- Escapes in strings and characters: `\n`, `\t`, `\r`, `\0`, `\\`, `\"`, `\'`. Any other escape is a syntax error.
- `true`, `false`, and `null` are literals.
- `//` starts a line comment; `/* ... */` is a block comment.

Reserved words:

```
namespace import using pub private struct enum type const extern static
where invariant requires ensures decreases diverges predicate fold unfold
forall exists own auto if else while for in match return break continue
delete new assert true false null as is old
void bool str f64 i8 i16 i32 i64 u8 u16 u32 u64
```

## Declarations

```sven
const i64 LIMIT = 100;

type Percent = i32 where self >= 0 && self <= 100;

struct Point {
    i32 x;
    i32 y;
    invariant(x >= 0 && y >= 0);
}

enum Result {
    Ok(i32 value),
    Missing,
}
```

- `const Type name = expression;` declares a compile-time constant.
- `type Name = Type where condition;` declares a refinement alias; `where` is optional. `self` refers to the value.
- `struct Name<T, ...> { fields; invariant(condition); methods }` declares a structure.
- `enum Name<T, ...> { Variant, Variant(Type name, ...), Variant = 5 }` declares an enum. Values are constant `i32` discriminants; without an explicit value they start at `0` and increment.
- `predicate Name<T, ...>(params) { condition }` declares a heap predicate.
- `ReturnType name(params) contracts { body }` declares a function. `extern` declares an external function without a body. `static` methods belong to a struct type; `const` methods may not mutate `this`.
- Generic parameters are written as `<T, U>` on structs, enums, functions, methods, and predicates.

## Statements

Statements end with `;` unless they are blocks or control structures.

```sven
i64 count = 0;              // typed local, must be initialized
auto total = point.x + 1;   // inferred type (not for void, null, references, or slices)
const i32 limit = 10;

if (count > 0) {
    count--;
} else if (count == 0) {
    count = 1;
} else {
    count = 0;
}

while (count < limit)
    invariant(0 <= count && count <= limit)
    decreases(limit - count)
{
    count++;
}

for (i64 i in 0..count)
    invariant(0 <= i && i <= count)
{
    if (i == 2) { continue; }
    if (i == 5) { break; }
}
```

- Local declarations require an initializer. `auto` infers the type from the initializer.
- `if (condition) { ... } else { ... }` requires braces; `else if` is allowed.
- `while` loops need `decreases(expr)` unless the enclosing function is marked `diverges`.
- `for (Type name in low..high) { ... }` iterates from `low` to `high - 1`. The loop variable is scoped to the loop; the upper bound is evaluated once.
- A loop may have any number of `invariant(condition)` clauses and at most one `decreases(expr)` clause.
- `return;` or `return expression;` exits a function. `break;` and `continue;` apply to the nearest loop.
- `delete expression;` frees an owned pointer or owned slice.
- `fold Predicate(args);` and `unfold Predicate(args);` fold or unfold a heap predicate.
- `assert(condition);` states a proof obligation. It is checked statically and emits no runtime check.
- `match` is a statement:

```sven
match (command) {
    Command::Move(delta) => { position = delta; }
    Command::Reset => position = Point{0, 0};
    Command::Repeat(times) => println("repeat ", times);
    _ => {}
}
```

Match patterns are enum variants with payload bindings, integer constants, boolean literals, or `_`. `_` must be last. Enum matches must cover every variant unless `_` is present; integer matches need `_`; boolean matches need both values or `_`. Duplicate arm values are rejected.

Assignment is a statement, not an expression: `=`, `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`, `>>=`, `+%=`, `-%=`, `*%=`. `x++;` and `x--;` are statement shorthands for adding or subtracting one; `++` and `--` are not expression operators.

## Expressions

```sven
Point p = Point{.x = 1, .y = 2};   // positional or .field = value; all fields required
i64[3] a = [1, 2, 3];
i64[4] zeros = [0; 4];
use(a[0..2]);                      // slice expression passed to a slice parameter
i64 first = a[0];
i64 len = a.len;
auto flag = command is Command::Reset;
auto value = condition ? 10 : 20;
```

Primary expressions: literals, names and `::` paths, calls, method calls, field access, indexing, slice expressions, parenthesized expressions, struct literals, enum literals, array literals, and `new` expressions.

- Struct literals: `Point{1, 2}` or `Point{.x = 1, .y = 2}`. Every field must be initialized.
- Array literals: `[a, b, c]` or `[value; length]`.
- Enum literals: `Option::Some(value)` or `Result::Missing`.
- `new T{...}`, `new T(value)`, `new T[N](value)` allocate on the heap.
- `forall(name in low..high: condition)` and `exists(name in low..high: condition)` are quantifier expressions.
- `old(expression)` refers to the value at function entry and is allowed only in `ensures`.
- `expr is Enum::Variant` tests an enum's variant and yields `bool`.
- `a[low..high]` and `a[low..]` create slices (or `str` slices when `a` is `str`). A slice over an array or slice may only be passed directly to a slice parameter.
- `expr.field`, `expr.method(args)`, `expr[index]`, and `.len` are postfix operations.
- `expr as Type` casts between scalar types and enums. Outside specifications, integer-to-integer casts are checked to fit the target; enum-to-integer casts produce the discriminant; floating-to-integer casts saturate at runtime. Enum-to-float casts are rejected.
- `print(...)` and `println(...)` accept any number of scalar or `str` arguments; `println` adds a newline. `take(place)` moves an owned nullable pointer out of a mutable `own T*?` variable or field and sets the place to `null`.

Unary operators: `-`, `!`, `~`, and `*` (pointer dereference). The ternary `condition ? a : b` is the lowest-precedence expression and is right-associative. Below it, binary operator precedence from lowest to highest is:

1. `==>` (specifications only, right-associative)
2. `||`
3. `&&`
4. `|`
5. `^`
6. `&`
7. `==`, `!=`
8. `<`, `<=`, `>`, `>=`, `is`
9. `<<`, `>>`
10. `+`, `-`, `+%`, `-%`
11. `*`, `/`, `%`, `*%`

Normal integer `+`, `-`, `*`, `/`, unary `-`, and casts must not overflow; division and remainder must not divide by zero or by `-1` on a signed minimum. `+%`, `-%`, `*%` wrap on overflow without a proof obligation. Shifts require a shift amount in `0..bits-1`. Comparisons and arithmetic require matching operand types. Untyped integer literals take the expected integer type, or otherwise default to `i32`, then `i64`, then `u64`; character literals are always `u8`. `==>` is allowed only in specifications.
