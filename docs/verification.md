# Verification

Sven checks every function before generating code. Safety properties are proof obligations, not runtime checks: `assert`, bounds checks, overflow checks, null checks, and ownership checks are erased by compilation. The only runtime safety trap added by codegen is allocation failure. Callers may assume a function's `ensures`; callees must prove their `requires`. Functions are checked independently.

## Contracts

```sven
i64 half(i64 value)
    requires(value >= 0 && value % 2 == 0)
    ensures(result == value / 2)
{
    return value / 2;
}

void bump(i64& value, i64 by)
    requires(value >= 0 && value <= 100 && by > 0 && by <= 100)
    ensures(value == old(value) + by)
{
    assert(value >= 0);
    value += by;
}
```

- `requires(condition)` adds a precondition. Every caller must prove it. Multiple clauses are allowed.
- `ensures(condition)` adds a postcondition. Multiple clauses are allowed. `result` names the return value of non-`void` functions. `old(expression)` refers to the value at function entry and is allowed only in `ensures`.
- A parameter may carry a `where` clause (`f(i32 n where n >= 0)`); it becomes a precondition.
- `==>` is implication and is allowed only in specifications.
- `forall(i in low..high: condition)` and `exists(i in low..high: condition)` range over integers, with `low` inclusive and `high` exclusive.
- `assert(condition)` is a proof obligation checked at that point. It has no runtime effect.
- An `invariant` on a struct or field is a refinement obligation: field `where` clauses and type aliases use `self` for the refined value.
- `decreases(expression)` is a termination measure. On a `while` loop it must be non-negative at the loop head and strictly decrease on every iteration. `for` loops are counted and need no `decreases`. A recursive function (or mutually recursive cycle) needs `decreases`; at a recursive call the callee's measure must be non-negative and smaller than the caller's. `decreases` accepts an integer expression or a pointer/reference measure such as a linked structure's length.
- `diverges` marks a function whose execution may not terminate. It removes the mandatory `decreases` requirement for its `while` loops and recursion, and every function calling a diverging function must also be marked `diverges`. `std::io::read_i64` is diverging.

A `while` loop without `decreases` is rejected unless its function is `diverges`. Loop invariants must hold on entry and be preserved by the body. If a function has loops and its explicit proof fails, the verifier retries with loop-invariant inference for simple scalar integer patterns (for example accumulated sums, parity counts, and countdown loops); inference is limited and does not replace invariants for arrays, heap structures, or predicates. The test suite demonstrates the supported patterns in `tests/pass/inference.sven`.

## Refinement checking

Integer and array reasoning covers:

- arithmetic overflow for `+`, `-`, `*`, `/`, unary `-`, and narrowing casts;
- division and remainder by zero and signed minimum divided by `-1`;
- array/slice indices and slice bounds (`index may be out of bounds`, `slice may be out of bounds`);
- allocation lengths (`0..2^40`);
- shift amounts in `0..bits-1`;
- `+%`, `-%`, `*%` modulo wraparound, which has no overflow obligation;
- preconditions at calls, postconditions at returns, `assert`, struct invariants, field `where` clauses, and type-alias refinements.

A failed goal is a proof error with a counterexample when the solver can produce one. Statements that are contradictory are warnings, not errors: for example a contradictory struct invariant, predicate, refinement alias, or function precondition is reported as a warning and does not fail compilation.

### Floats and other limits

`f64` is supported in code but is deliberately opaque to the verifier: arithmetic and comparisons produce fresh uninterpreted terms, and float-to-integer casts assume the result fits the target range (runtime casts saturate). Do not rely on proving exact `f64` values. The solver is an SMT solver (`cvc5`, logic `UFNIA`, incremental, model production, 8000 `tlimit-per`, `enum-inst`, `purify-triggers`, `nl-ext-tplanes`). It is not a complete decision procedure for arbitrary nonlinear arithmetic, quantifiers, or inductive properties; goals it cannot prove within the limit fail as proof errors. Recursive functions prove termination through `decreases`, not arbitrary induction: their contracts still need `requires`/`ensures` and invariants as usual.

`extern` functions have no verified body. Their declarations are restricted to scalar or `str` parameters and scalar or `void` returns; runtime symbols `main`, `printf`, `calloc`, `free`, `abort`, `memmove`, and `memcpy` are reserved. Packaged libraries can declare foreign calls only with permission in `sven.toml` (`[allow]`), cannot attach postconditions or refined return types to externs, and must be audited with `sven audit`; the standard library `std::io` externs are trusted.

A `str` argument reaches C as a pointer to a zero-terminated string. A string literal is passed directly; any other `str` is copied for the duration of the call and freed when it returns, so C must not keep or modify the pointer. C still stops at the first zero byte inside the text.

## Separation logic and predicates

```sven
struct Node {
    i64 value;
    Node* next;
}

predicate list(Node* node, i64 length) {
    node == null
        ? length == 0
        : length > 0 && acc(node) && list(node.next, length - 1)
}

void release(Node* node, i64 length)
    requires(list(node, length))
    decreases(length)
{
    unfold list(node, length);
    if (node != null) {
        Node* next = node.next;
        delete node;
        release(next, length - 1);
    }
}
```

- `predicate Name<T>(params) { assertion }` describes heap memory. Predicate parameters may be integers, booleans, or raw `T*` pointers. Predicates may recurse.
- `acc(pointer)` asserts permission/access for a raw pointer cell inside a predicate or assertion context. It requires a raw `*` pointer.
- `fold Predicate(args);` converts the predicate body's permissions into a predicate chunk; `unfold Predicate(args);` does the reverse and exposes `acc` and field access. An unfold requires that the predicate is currently held.
- Raw pointers (`T*`, `T*?`) have no automatic heap permission: field access and dereference require an `acc`/unfolded permission. Owned pointers and owned slices are tracked as linear resources and checked for moves, use-after-free, double free, leaks, and null dereferences.
- Each allocation receives a distinct non-null storage cell. The checker reports aliasing when a mutable argument may share memory with another argument (`'%s' is passed mutably while another argument may refer to the same memory`), use of deleted or moved values (`use of '%s' after it was %s`), missing permission (`no permission to access '%s'; 'acc' or 'unfold' is required`), and leaks (`memory leak: ...`, including heap memory left over at returns, loop ends, and paths that release on only one branch).
- A raw pointer cannot point to a struct containing `own` fields; such structures are handled through owned pointers.

`take(place)` is the explicit move for nullable owned fields: it returns the old nullable owned pointer and stores `null` in the place. Every owned resource must be deleted or moved before the variable or function scope ends; there are no destructors.

## Diagnostics and proof tools

Compiler diagnostics have the form `error[category]: message` with the source location; warnings use `warning:`. Categories include `syntax`, `type`, `name`, `ownership`, `separation`, `refinement`, `termination`, and `security`. Warnings do not make compilation fail.

- `sven verify [file.sven]` runs all proofs without producing code.
- `--explain` prints the goal tree at asserts and branches, including goals such as `goal: (=` and failed goals with counterexamples (`not proved: counterexample: ...`).
- `--emit-smt <file>` writes every solver query to a file in SMT-LIB2 format; emitted queries include `(set-logic UFNIA)` and `(check-sat)`.

There are no runtime bounds, overflow, null, or ownership assertions in generated code. Any property not proved by the verifier is rejected at compile time; the generated program only needs to handle explicit `return` values, `print`/`println`, trap on allocation failure, and the normal effects of verified operations.
