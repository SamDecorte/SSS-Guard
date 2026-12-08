#!/usr/bin/env bash
# Test runner for `make test`. The test lists (BENIGN, DETECT, ATTACK)
# come from the Makefile so there is only one place to add a test.
set -u
B=build
HIJACK=42
: "${BENIGN:?run via 'make test'}" "${DETECT:?run via 'make test'}" "${ATTACK:?run via 'make test'}"

# Kill hanging tests instead of hanging CI (timeout is not on macOS).
T=""; command -v timeout >/dev/null && T="timeout 10"

pass=0; fail=0
ok(){ echo "PASS $1"; pass=$((pass+1)); }
no(){ echo "FAIL $1 : $2"; fail=$((fail+1)); }
show(){ [ -n "$2" ] && printf '%s\n' "$2" | sed "s/^/    [$1] /"; return 0; }

# run <binary>: sets $out (stdout), $err (stderr), $code (exit status).
run(){
  local e; e=$(mktemp)
  out=$($T "$1" 2>"$e"); code=$?
  err=$(cat "$e"); rm -f "$e"
}

# --- benign: exit 0, and same stdout as the unprotected build ---
for t in $BENIGN; do
  echo "-- $t --"
  run "$B/$t.plain"; pout=$out
  run "$B/$t"
  show out "$out"; show err "$err"
  if [ "$code" -ne 0 ]; then no "$t (benign)" "guarded exited $code"
  elif [ "$out" != "$pout" ]; then
    no "$t (benign)" "output differs from plain build"
    diff <(printf '%s\n' "$pout") <(printf '%s\n' "$out") | sed 's/^/    /'
  else ok "$t (benign)"; fi
done

# --- detect: guarded build must stop with a clear Guard error ---
for t in $DETECT; do
  echo "-- $t --"
  run "$B/$t"
  show out "$out"; show err "$err"
  if [ "$code" -eq 0 ]; then no "$t (detect)" "exited 0, nothing detected"
  elif ! grep -q "guard:" <<<"$err"; then
    no "$t (detect)" "exited $code without a 'guard:' message (crash, not detection?)"
  else ok "$t (detect)"; fi
done

# --- guardcc tests ---
echo "-- Running guardcc callback rewrite test --"
if ./guardcc testcases/plain/callbacks.c -o build/callbacks_plain; then
  rewritten=testcases/plain/callbacks.guard.c
  wrapped_count=$(grep -c 'GUARD_ICALL(' "$rewritten" || true)
  if [ "$wrapped_count" -eq 4 ] \
      && grep -Eq 'GUARD_ICALL\(fp\)\(2, 3\)' "$rewritten" \
      && grep -Eq 'GUARD_ICALL\(o\.fn\)\(2, 3\)' "$rewritten" \
      && grep -Eq 'GUARD_ICALL\(table\[1\]\)\(2, 3\)' "$rewritten" \
      && grep -Eq 'GUARD_ICALL\(pick\(0\)\)\(4, 5\)' "$rewritten" \
      && grep -Eq 'add\(1, 1\)' "$rewritten" \
      && ! grep -Eq 'GUARD_ICALL\(add\(' "$rewritten"; then
    ok "guardcc wraps indirect calls only"
  else
    no "guardcc wraps indirect calls only" "expected exactly four indirect-call wrappers and an unwrapped direct call"
  fi
else
  no "guardcc wraps indirect calls only" "failed to compile callbacks.c"
fi

echo "-- Running guardcc multi-translation-unit test --"
if ./guardcc testcases/plain/multi_tu_b.c testcases/plain/multi_tu_a.c -o build/multi_tu_plain; then
  if output=$(./build/multi_tu_plain 2>&1); then
    ok "guardcc multi-translation-unit program runs"
  else
    code=$?
    no "guardcc multi-translation-unit program runs" "exited $code: $output"
  fi
else
  no "guardcc multi-translation-unit program runs" "failed to compile multi_tu sources"
fi

# --- attacks: plain hijacks, guarded blocks before win() ---
for t in $ATTACK; do
  echo "-- $t --"
  run "$B/$t.plain"; p=$code
  show plain "$out"
  run "$B/$t.guard"; g=$code
  show guard "$out"; show guard "$err"
  if [ "$p" -ne "$HIJACK" ]; then no "$t" "plain did not hijack (exit $p, expected $HIJACK)"
  elif [ "$g" -eq "$HIJACK" ] || [ "$g" -eq 0 ]; then no "$t" "guarded was NOT blocked (exit $g)"
  elif ! grep -q "guard:" <<<"$err"; then
    no "$t" "guarded exited $g without a 'guard:' message (crash, not detection?)"
  else ok "$t (plain hijacks, guarded blocks)"; fi
done

echo "-----"
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
