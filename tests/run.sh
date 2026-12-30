#!/bin/sh
cd "$(dirname "$0")/.." || exit 1
sven=$PWD/sven
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failed=0

report() {
    echo "FAIL $1"
    sed 's/^/    /' "$work/log"
    failed=1
}

for test in tests/fail/*.sven; do
    expected=$(sed -n '1s|^// error: ||p' "$test")
    if "$sven" verify "$test" >"$work/log" 2>&1 || ! grep -qF -- "$expected" "$work/log"; then
        report "$test"
    fi
done

for test in tests/pass/*.sven; do
    for mode in "" --release; do
        if ! "$sven" compile "$test" -o "$work/bin" $mode >"$work/log" 2>&1 ||
            ! "$work/bin" >"$work/log" 2>&1 || ! diff --strip-trailing-cr "${test%.sven}.out" "$work/log" >/dev/null; then
            report "$test $mode"
        fi
    done
done

for test in examples/*.sven; do
    "$sven" compile "$test" -o "$work/bin" >"$work/log" 2>&1 && "$work/bin" >"$work/log" 2>&1 || report "$test"
done

cat >"$work/diagnostics.sven" <<'SVEN_EOF'
void main() {
    i64 value = 1;
    if (value > 0) {
        assert(value == 2);
    } else {
        assert(value == 1);
    }
}
SVEN_EOF
"$sven" verify "$work/diagnostics.sven" --explain >"$work/log" 2>&1
status=$?
if [ $status = 0 ] || ! grep -q "^function main$" "$work/log" || ! grep -q "if (value > 0)" "$work/log" ||
    ! grep -q "goal: (=" "$work/log" || ! grep -q "not proved: counterexample: value = 1" "$work/log"; then
    report explain
fi

cat >"$work/smt.sven" <<'SVEN_EOF'
void main() {
    i64 value = 4;
    assert(value + 1 == 5);
}
SVEN_EOF
"$sven" verify "$work/smt.sven" >"$work/log" 2>&1
if ! "$sven" verify "$work/smt.sven" --emit-smt "$work/vc.smt2" >"$work/log" 2>&1 ||
    ! grep -q "(set-logic UFNIA)" "$work/vc.smt2" || ! grep -q "(check-sat)" "$work/vc.smt2"; then
    report emit-smt
fi

cat >"$work/contracts.sven" <<'SVEN_EOF'
i64 bad(i64 x) requires(x >= 0 && x <= 10) ensures(result == old(x) + 2) {
    return x + 1;
}
void main() {
    i64 v = 1;
    assert(v == 2 && v == 1);
}
SVEN_EOF
if "$sven" verify "$work/contracts.sven" >"$work/log" 2>&1 ||
    ! grep -q "postcondition of 'bad' may not hold: result == old(x) + 2" "$work/log" ||
    ! grep -q "assertion may fail (clause 1 of 2): v == 2" "$work/log" ||
    ! grep -q "old(x) = " "$work/log"; then
    report diagnostics-contracts
fi

cat >"$work/incremental.sven" <<'SVEN_EOF'
i64 one(i64 x) requires(x >= 0 && x <= 100) ensures(result == x + 1) { return x + 1; }
i64 two(i64 x) requires(x >= 0 && x <= 100) ensures(result == x + 2) { return x + 2; }
void main() { println(one(3) + two(4)); }
SVEN_EOF
if ! "$sven" verify "$work/incremental.sven" >"$work/log" 2>&1 ||
    ! "$sven" verify "$work/incremental.sven" >"$work/log" 2>&1 ||
    ! grep -q "(0 checked, 3 cached)" "$work/log"; then
    report incremental-verify
fi
sed 's/return x + 2;/return x + 2 + 0;/' "$work/incremental.sven" > "$work/incremental.tmp" &&
    mv "$work/incremental.tmp" "$work/incremental.sven"
if ! "$sven" verify "$work/incremental.sven" >"$work/log" 2>&1 ||
    ! grep -q "(1 checked, 2 cached)" "$work/log"; then
    report incremental-verify-change
fi
if ! "$sven" verify "$work/incremental.sven" --explain >"$work/log" 2>&1 ||
    ! grep -q "^function main$" "$work/log" || ! grep -q "proved" "$work/log"; then
    report incremental-verify-bypass
fi
if ! "$sven" compile "$work/incremental.sven" -o "$work/incremental" >"$work/log" 2>&1 ||
    ! grep -q "compiled: 3 of 3 functions (0 cached)" "$work/log"; then
    report incremental-compile
fi
if ! "$sven" compile "$work/incremental.sven" -o "$work/incremental" >"$work/log" 2>&1 ||
    ! grep -q "compiled: 0 of 3 functions (3 cached)" "$work/log"; then
    report incremental-compile-cached
fi
sed 's/return x + 2 + 0;/return x + 2;/' "$work/incremental.sven" > "$work/incremental.tmp" &&
    mv "$work/incremental.tmp" "$work/incremental.sven"
if ! "$sven" compile "$work/incremental.sven" -o "$work/incremental" >"$work/log" 2>&1 ||
    ! grep -q "compiled: 1 of 3 functions (2 cached)" "$work/log" ||
    ! "$work/incremental" >"$work/log" 2>&1 || ! grep -q '^10$' "$work/log"; then
    report incremental-compile-change
fi
cvc5_bin=third_party/cvc5/bin/cvc5
[ -x "$cvc5_bin.exe" ] && cvc5_bin="$cvc5_bin.exe"
if [ -x "$cvc5_bin" ]; then
    if ! "$cvc5_bin" "$work/vc.smt2" >"$work/log" 2>&1 ||
        grep -q "^sat$" "$work/log" || ! grep -q "^unsat$" "$work/log"; then
        report emit-smt-cvc5
    fi
fi

SVEN="$sven" sh tests/packages.sh "$work" >"$work/log" 2>&1 || report tests/packages.sh

[ $failed = 0 ] && echo "all tests passed"
exit $failed
