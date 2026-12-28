# Types and ownership

## Primitive types

- `void` is only a function return type. `void` is not a value and cannot be a parameter, field, or variable type.
- `bool` has values `true` and `false`.
- Integers: `i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32`, `u64`. Normal arithmetic and casts carry proof obligations against overflow; `+%`, `-%`, `*%` wrap instead.
- `f64` is a 64-bit floating-point type. Arithmetic and comparisons on `f64` are supported at runtime, but the verifier models float results as opaque values; do not expect proofs about exact float values. Float-to-integer casts saturate at runtime.
- `str` is an immutable view of bytes: `str.len` is the byte count and `str[i]` is a `u8`. String literals are `str`. Slicing a `str` (`s[a..b]`) produces another `str`. Character literals are `u8`.
- `T[N]` is a fixed-size array. `N` must be a constant integer from `1` to `16777216`; up to four dimensions are supported. Arrays may contain only copyable, non-slice values; owned pointers, owned slices, linear structs, slices, and `void` are rejected as elements.
- `T[]` and `const T[]` are slice views. Slices are allowed only as function parameters. `T[]` can modify elements; `const T[]` cannot. An array, slice, owned slice, or `str` can be passed where a slice is expected; array slices (`a[lo..hi]`) are passed directly to slice parameters.

## Refinement types

```sven
type Percent = i32 where self >= 0 && self <= 100;
type NonEmpty = str where self.len > 0;

struct Meter {
    i32 used where self <= 1000;
    i32 limit;
    invariant(used <= limit);
}
```

`type Name = Base where condition;` creates a refined alias. `self` is the value being checked. Refinement is erased at runtime and enforced by the verifier. Refinable bases are integers, `bool`, `str`, structs, and enums; arrays, slices, pointers, references, and `f64` cannot be refined. A `where` clause on a struct field refines that field using `self` as the field value. An alias may be used anywhere its base type is expected, with the condition becoming a proof obligation when constructing or coercing a value.

## Structures

```sven
struct Stack {
    i64[8] items;
    i32 count where self >= 0 && self <= 8;
    invariant(count <= 8);

    static Stack create() ensures(result.count == 0) {
        return Stack{[0; 8], 0};
    }

    bool empty() const ensures(result == (count == 0)) {
        return count == 0;
    }

    void push(i64 value)
        requires(count < 8)
        ensures(count == old(count) + 1 && items[old(count)] == value)
    {
        items[count] = value;
        count++;
    }
}
```

A struct contains named fields, any number of `invariant(condition);` clauses, methods, and `static` methods. Invariants use `self` implicitly through field names. Invariants are proof obligations when values are constructed or exposed by methods; they are not runtime checks.

Methods may access fields without `self.`. Non-static methods receive `this` as an implicit mutable reference; `const` methods receive it as read-only. `static` methods have no `this` and are called as `Type::method(...)`. A struct may contain pointers to itself (for example `own Node*? next`), but cannot contain itself by value. A struct containing any linear field (`own T*`, `own T[]`, or a nested linear struct) is itself linear.

Struct literals require every field: `Point{1, 2}` or `Point{.x = 1, .y = 2}`. Temporaries and function results can be mutated through fields and methods.

## Enumerations

```sven
enum Command {
    Move(Vec2 delta),
    Reset,
    Repeat(i32 times),
    Wait = 9,
}
```

Enum variants have an `i32` discriminant. Without `= value`, discriminants start at `0` and increase; explicit values must fit `i32`. Variant names and values must be unique. Payload types cannot contain owned memory (and therefore cannot be linear). Enums cannot contain themselves by value. An enum whose variants all have empty payloads supports `==` and `!=`.

`expr is Command::Reset` tests the discriminant and yields `bool`. `match` requires every variant to be covered unless `_` is present. Casting an enum to an integer yields its discriminant. Casting an integer to an enum is not allowed.

## Generics

Structs, enums, functions, methods, and predicates accept type parameters written as `<T, U>`:

```sven
struct Pair<K, V> {
    K key;
    V value;
}

Pair<i64, str> entry(i64 key, str value) {
    return Pair<i64, str>{key, value};
}

T max<T>(T lhs, T rhs) {
    return lhs > rhs ? lhs : rhs;
}
```

Type arguments can be written explicitly (`Pair<i64, str>`) or inferred from argument values and the expected type. Each instantiation is checked against the operators and fields used by the generic declaration; for example, `max<T>` requires `>` and the ternary expression for `T`. Generic instantiations are compiled separately for the concrete type arguments. Type parameters have no value representation at runtime.

## Ownership and memory

There are three pointer forms:

| Form | Ownership | Nullable | Notes |
| --- | --- | --- | --- |
| `T*` / `T*?` | Raw, non-owning | `?` form only | `T` must be a struct. Used with separation-logic predicates and `acc`. |
| `own T*` / `own T*?` | Exclusive, linear | `?` form only | Any element type. Tracked as an owned resource. |
| `own T[]` | Exclusive, linear | No | Heap array created by `new T[N](init)`; has `.len` and indexing. |

`own T*` and `own T[]` are linear: a value must not be copied, duplicated, or leaked. Passing, returning, assigning, or storing a linear value moves it, making the source unusable. The compiler rejects use after move, double free, and unreleased linear values. A struct is linear when any field is linear; linear values cannot be stored in arrays or enum payloads and cannot be produced by `?:`.

```sven
void main() {
    own i32* value = new i32(5);
    delete value;
}
```

- `new T{...}`, `new T(value)`, and `new T[N](init)` allocate heap memory. The expected pointer kind decides whether `new` produces a raw or owned pointer where applicable. Allocation is zero-initialized and traps if allocation fails.
- `delete place;` frees an owned pointer or owned slice and ends its ownership. A raw pointer can also be freed when its chunk is managed through a predicate/`acc`; freeing requires an unborrowed mutable place.
- `take(place)` reads a mutable `own T*?` field or variable, stores `null` into the place, and returns the moved value. It is the way to move a nullable owned field out.
- No values are implicitly dropped; there is no destructor. Release every owned resource explicitly with `delete`, a move, or `take`.

Raw pointers (`T*`, `T*?`) do not carry automatic ownership. Their memory is described by predicates with `acc(ptr)` and manipulated with `fold`/`unfold`; this is how linked structures such as `examples/dlist.sven` are written. Only structs may be accessed through `T*`; primitive raw pointers are not allowed, though owned pointers such as `own i32*` are.

### References and borrows

`T&` and `const T&` are non-null mutable and read-only borrows. They may be function parameters or local aliases initialized from an existing variable, field, or element:

```sven
i64& balance = account.balance;
balance += 5;
const i64& view = data[2];
```

There is no address-of operator in source syntax; passing a place to a reference parameter or initializing a local reference borrows it.

- A mutable borrow requires a mutable place and is exclusive.
- `const T&` borrows read-only; multiple shared borrows are allowed.
- `T&?` and `const T&?` are nullable references and are allowed only as function parameters. They accept `null`; null must be excluded before dereferencing fields.

While a value is mutably borrowed it cannot be reassigned, moved, or borrowed again. While shared-borrowed it cannot be mutated or moved. References and slices cannot be stored in fields or returned from functions, and a nullable reference cannot be a local variable; assigning to a borrow itself is rejected. A reference cannot point at an owned pointer, owned slice, slice, or `void`, nor into a `*` cell.
