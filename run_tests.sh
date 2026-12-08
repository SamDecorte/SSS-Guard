#!/usr/bin/env bash
set -u
B=build
HIJACK=42
pass=0; fail=0
ok(){ echo "PASS $1"; pass=$((pass+1)); }
no(){ echo "FAIL $1 : $2"; fail=$((fail+1)); }

# --- benign ---
for t in "callbacks" "api_demo" "fork_icall"; do
  echo "-- Running test $t --"
  if out=$("$B/$t" 2>/dev/null); then ok "$t (benign)"
  else no "$t (benign)" "exited $?"; fi
done

for t in fptr_midfunc; do
  echo "-- Running test $t --"
  "$B/$t"; out=$?
  # Is supposed to crash, test fails if it doesn't crash
  if [ "$out" -ne 0 ]; then ok "$t (benign)"
  else no "$t (benign)" "exited $?"; fi
done

for t in deep_recursion; do
  echo "-- Running test $t --"
  output=$("$B/$t" 2>&1); code=$?
  echo "$output"
  # Is supposed to stop with a clear shadow stack overflow error
  if [ "$code" -ne 0 ] && echo "$output" | grep -q "shadow stack overflow"; then ok "$t (stopped with a clear error)"
  else no "$t" "did not stop with a shadow stack overflow error (exit $code)"; fi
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


# --- attacks ---
#for t in fptr_overwrite ret_overwrite; do
for t in fptr_overwrite ret_overwrite; do
  echo "-- Running test $t --"
  #"$B/$t.plain" >/dev/null 2>&1; p=$?
  #"$B/$t.guard" >/dev/null 2>&1; g=$?
  "$B/$t.plain"; p=$?
  "$B/$t.guard"; g=$?
  if [ "$p" -ne "$HIJACK" ]; then no "$t" "plain did not hijack (exit $p); implement nothing yet? expected $HIJACK"
  elif [ "$g" -eq "$HIJACK" ] || [ "$g" -eq 0 ]; then no "$t" "guarded was NOT blocked (exit $g)"
  else ok "$t (plain hijacks, guarded blocks)"; fi
done

echo "-----"
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
