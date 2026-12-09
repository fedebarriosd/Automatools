#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
#
# Regression tests for Automatools. Usage: tests/run_tests.sh [build_dir]
# Every test is a function that returns 0 on success; it runs in a scratch
# directory, so nothing is written inside the repository.

BIN=$(cd "${1:-build}" && pwd) || exit 1
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
EX=$ROOT/examples
GOLD=$ROOT/tests/expected
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

HAVE_DOT=0; command -v dot >/dev/null 2>&1 && HAVE_DOT=1
NODOT=(env PATH=/nonexistent)   # makes Graphviz unavailable (and skips slow renders)

pass=0; fail=0
run() {
    local name=$1 dir="$TMP/$1"
    mkdir -p "$dir"
    if (cd "$dir" && "$name") >"$dir/.log" 2>&1; then
        pass=$((pass+1)); printf '  ok    %s\n' "$name"
    else
        fail=$((fail+1)); printf '  FAIL  %s\n' "$name"; sed 's/^/        | /' "$dir/.log"
    fi
}
valid_dot() { [ "$HAVE_DOT" = 0 ] || dot -Tdot "$1" >/dev/null; }

# ---------------------------------------------------------------- nfa2dfa ----

t_nfa2dfa_matches_golden() {
    "$BIN/nfa2dfa" "$EX/exerciseA.csv" out || return 1
    diff -u "$GOLD/exerciseA_dfa.csv" out.csv
}

t_nfa2dfa_epsilon_closure() {
    "$BIN/nfa2dfa" "$EX/epsilon_demo.csv" out || return 1
    diff -u "$GOLD/epsilon_demo_dfa.csv" out.csv
}

t_nfa2dfa_output_feeds_dfa2dot() {   # was broken: the old CSV had no #states section
    "$BIN/nfa2dfa" "$EX/exerciseA.csv" a || return 1
    "$BIN/dfa2dot" a.csv b || return 1
    [ "$(grep -c doublecircle b.dot)" = 7 ] || return 1   # 7 final DFA states
    ! grep -q '"sink"' b.dot || return 1                  # the empty-set state is ours, no extra sink
    grep -q '"∅" -> "∅" \[label="0,1"\]' b.dot && valid_dot b.dot
}

t_state_names_containing_state() {   # was dropped as if it were the header row
    printf '#states\nstate,isStart,isFinal\nstate0,yes,no\nstate1,no,yes\n\n#transitions\nfrom,symbol,to\nstate0,a,state1\nstate1,a,state1\n' > in.csv
    "$BIN/nfa2dfa" in.csv out || return 1
    grep -q '^{state0},yes,no$' out.csv
}

t_bom_and_crlf() {
    { printf '\xef\xbb\xbf'; sed 's/$/\r/' "$EX/exerciseA.csv"; } > in.csv
    "$BIN/nfa2dfa" in.csv out || return 1
    diff -u "$GOLD/exerciseA_dfa.csv" out.csv
}

t_symbol_e_is_not_epsilon() {
    printf '#states\nstate,isStart,isFinal\nA,yes,no\nB,no,yes\n\n#transitions\nfrom,symbol,to\nA,e,B\nA,a,A\n' > in.csv
    "$BIN/nfa2dfa" in.csv out || return 1
    grep -q '^{A},e,{B}$' out.csv
}

t_symbol_only_used_with_dash_stays_in_alphabet() {
    printf '#states\nstate,isStart,isFinal\nA,yes,yes\n\n#transitions\nfrom,symbol,to\nA,a,A\nA,b,-\n' > in.csv
    "$BIN/nfa2dfa" in.csv out || return 1
    grep -q '^{A},b,∅$' out.csv
}

t_more_than_2048_dfa_states() {      # was a buffer overflow (fixed arrays of 2048)
    local n=12 i
    {
        echo '#states'; echo 'state,isStart,isFinal'
        for ((i=0;i<=n;i++)); do
            echo "s$i,$([ $i = 0 ] && echo yes || echo no),$([ $i = $n ] && echo yes || echo no)"
        done
        echo; echo '#transitions'; echo 'from,symbol,to'
        echo 's0,0,s0'; echo 's0,1,s0|s1'
        for ((i=1;i<n;i++)); do echo "s$i,0,s$((i+1))"; echo "s$i,1,s$((i+1))"; done
    } > in.csv
    "${NODOT[@]}" "$BIN/nfa2dfa" in.csv out 2>/dev/null || return 1
    [ "$(grep -cE ',(yes|no),(yes|no)$' out.csv)" = 4096 ]
}

t_very_long_state_names() {          # was an unbounded strcat into a 1024-byte buffer
    local n=12 i long
    long=$(printf 'x%.0s' $(seq 1 115))
    {
        echo '#states'; echo 'state,isStart,isFinal'
        for ((i=0;i<n;i++)); do
            printf 'n%02d_%s,%s,%s\n' $i "$long" "$([ $i = 0 ] && echo yes || echo no)" "$([ $i = $((n-1)) ] && echo yes || echo no)"
        done
        echo; echo '#transitions'; echo 'from,symbol,to'
        printf 'n00_%s,a,' "$long"
        for ((i=0;i<n;i++)); do printf 'n%02d_%s' $i "$long"; [ $i -lt $((n-1)) ] && printf '|'; done
        echo
    } > in.csv
    "${NODOT[@]}" "$BIN/nfa2dfa" in.csv out 2>/dev/null || return 1
    awk 'length($0) > 1500 { found=1 } END { exit !found }' out.csv   # the full-set name is ~1.5 KB
}

t_too_many_nfa_states_is_an_error() {
    { echo '#states'; echo 'state,isStart,isFinal'
      for i in $(seq 0 64); do echo "s$i,$([ $i = 0 ] && echo yes || echo no),no"; done
      echo; echo '#transitions'; echo 'from,symbol,to'; echo 's0,a,s1'; } > in.csv
    ! "$BIN/nfa2dfa" in.csv out 2>err.txt || return 1
    grep -q 'at most 64' err.txt
}

t_missing_graphviz_is_not_fatal() {
    "${NODOT[@]}" "$BIN/nfa2dfa" "$EX/exerciseA.csv" out 2>err.txt || return 1
    [ -f out.csv ] && [ -f out.dot ] || return 1
    grep -q "Graphviz ('dot') not found" err.txt || return 1
    ! grep -q 'Generated out.svg' err.txt      # it used to claim the SVG had been generated
}

# ------------------------------------------------------------------ nfa2dot ----

t_nfa2dot_epsilon_aliases_and_lists() {   # README promised these; they used to make phantom states
    cat > in.csv <<'CSV'
#states
state,isStart,isFinal
q0,yes,no
q1,no,yes
q2,no,no

#transitions
from,symbol,to
q0,epsilon,q1
q0,ε,q2
q1,a,-
q1,b,q0;q2
q2,λ,q1
CSV
    "$BIN/nfa2dot" in.csv out || return 1
    [ "$(grep -c 'label="eps"' out.dot)" = 3 ] || return 1
    ! grep -qE '"-"|q0;q2' out.dot || return 1             # no phantom states
    grep -q '"q1" -> "q0" \[label="b"\]' out.dot && grep -q '"q1" -> "q2" \[label="b"\]' out.dot && valid_dot out.dot
}

t_nfa2dot_quoted_destination_lists() {
    printf '#states\nstate,isStart,isFinal\nq0,yes,no\nq1,no,yes\nq2,no,no\n\n#transitions\nfrom,symbol,to\nq0,a,"q1 q2"\nq0,b,'"'"'q1|q2'"'"'\n' > in.csv
    "$BIN/nfa2dot" in.csv out || return 1
    grep -q '"q0" -> "q1" \[label="a,b"\]' out.dot && grep -q '"q0" -> "q2" \[label="a,b"\]' out.dot
}

t_nfa2dot_isolated_state_is_drawn() {
    printf '#states\nstate,isStart,isFinal\nq0,yes,no\nlonely,no,no\n\n#transitions\nfrom,symbol,to\nq0,a,q0\n' > in.csv
    "$BIN/nfa2dot" in.csv out || return 1
    grep -q '"lonely" \[shape=circle\]' out.dot
}

t_headerless_csv_keeps_first_row() {  # dot tools used to drop the first row unconditionally
    printf '#states\nq0,yes,no\nq1,no,yes\n\n#transitions\nq0,a,q1\n' > in.csv
    "$BIN/nfa2dot" in.csv out || return 1
    grep -q '"q0" -> "q1" \[label="a"\]' out.dot
}

t_section_order_does_not_matter() {
    printf '#transitions\nfrom,symbol,to\nq0,a,q1\n\n#states\nstate,isStart,isFinal\nq0,yes,no\nq1,no,yes\n' > in.csv
    "$BIN/nfa2dot" in.csv out || return 1
    grep -q '"q0" -> "q1" \[label="a"\]' out.dot
}

t_spreadsheet_style_csv() {          # "#states,," markers, rows of empty cells, comment lines
    printf '# a comment\n#states,,\nstate,isStart,isFinal,\nq0,yes,no,\n,,,\nq1,no,yes,\n\n#transitions,,\nfrom,symbol,to,\nq0,a,q1,\n,,,\n' > in.csv
    "$BIN/nfa2dot" in.csv out 2>err.txt || return 1
    grep -q '"q0" -> "q1" \[label="a"\]' out.dot || return 1
    local noise; noise=$(grep -v -e '^Generated' -e 'Graphviz' err.txt)
    [ -z "$noise" ] || { echo "$noise"; return 1; }                      # no warnings at all (a missing Graphviz is not one)
}

t_unknown_state_is_an_error() {       # typos used to be dropped silently (or become phantom states)
    printf '#states\nstate,isStart,isFinal\nq0,yes,no\nq1,no,yes\n\n#transitions\nfrom,symbol,to\nq0,a,q1\nq0,b,q11\n' > in.csv
    ! "$BIN/nfa2dfa" in.csv out 2>err1.txt || return 1
    ! "$BIN/nfa2dot"  in.csv out 2>err2.txt || return 1
    grep -q "in.csv:9: error: unknown state 'q11'" err1.txt && grep -q "unknown state 'q11'" err2.txt
}

t_exactly_one_initial_state() {
    printf '#states\nstate,isStart,isFinal\nq0,yes,no\nq1,yes,yes\n\n#transitions\nfrom,symbol,to\nq0,a,q1\n' > in.csv
    ! "$BIN/nfa2dot" in.csv out 2>err.txt || return 1
    grep -q 'exactly one initial state (found 2)' err.txt || return 1
    printf '#states\nstate,isStart,isFinal\nq0,no,no\n\n#transitions\nfrom,symbol,to\n' > in0.csv
    ! "$BIN/nfa2dot" in0.csv out 2>err.txt || return 1
    grep -q 'exactly one initial state (found 0)' err.txt
}

# ------------------------------------------------------------------ dfa2dot ----

t_dfa2dot_implicit_sink() {
    "$BIN/dfa2dot" "$EX/dfa_sink_demo.csv" out 2>err.txt || return 1
    grep -q '"q2" -> "sink" \[label="a,b"\]' out.dot || return 1
    grep -q '"sink" -> "sink" \[label="a,b"\]' out.dot || return 1
    ! grep -qi 'incomplete' err.txt
}

t_dfa2dot_warns_on_incomplete_and_overwrite() {
    printf '#states\nstate,isStart,isFinal\nq0,yes,no\nq1,no,yes\n\n#transitions\nfrom,symbol,to\nq0,a,q1\nq0,b,q0\nq1,a,q0\nq1,a,q1\n' > in.csv
    "$BIN/dfa2dot" in.csv out 2>err.txt || return 1
    grep -q 'in.csv:11: warning: overwriting delta(q1,a)' err.txt || return 1
    grep -q 'warning: incomplete delta at (q1,b)' err.txt
}

t_dfa2dot_rejects_nondeterminism_and_epsilon() {
    printf '#states\nstate,isStart,isFinal\nq0,yes,no\nq1,no,yes\n\n#transitions\nfrom,symbol,to\nq0,a,q0|q1\n' > nd.csv
    ! "$BIN/dfa2dot" nd.csv out 2>err.txt || return 1
    grep -q 'not allowed in a DFA' err.txt || return 1
    printf '#states\nstate,isStart,isFinal\nq0,yes,no\nq1,no,yes\n\n#transitions\nfrom,symbol,to\nq0,eps,q1\n' > eps.csv
    ! "$BIN/dfa2dot" eps.csv out 2>err.txt || return 1
    grep -q 'epsilon transitions are not allowed in a DFA' err.txt
}

# ------------------------------------------------------- output file names ----

t_output_names_with_paths_hyphens_spaces_and_quotes() {
    # was: invalid DOT ("digraph sub/my-dfa {"), broken PNG path, and shell injection
    mkdir sub
    "$BIN/dfa2dot" "$EX/contains_01_alphabet_0123.csv" sub/my-dfa || return 1
    valid_dot sub/my-dfa.dot || return 1
    "$BIN/nfa2dot" "$EX/contains_101.csv" 'out with space' || return 1
    [ -f 'out with space.dot' ] || return 1
    if [ "$HAVE_DOT" = 1 ]; then [ -f 'out with space.png' ] || return 1; fi
    valid_dot 'out with space.dot' || return 1
    "$BIN/nfa2dfa" "$EX/exerciseA.csv" 'x"; touch PWNED; echo "' || return 1
    [ ! -e PWNED ] || return 1
    valid_dot 'x"; touch PWNED; echo ".dot'
}

# ---------------------------------------------------------------------- CLI ----

t_help_and_usage_errors() {
    for t in nfa2dfa nfa2dot dfa2dot; do
        "$BIN/$t" --help >help.txt 2>&1 || return 1
        grep -q 'USAGE' help.txt || return 1
        ! "$BIN/$t" 2>/dev/null || return 1                  # missing arguments
        ! "$BIN/$t" a b c d 2>/dev/null || return 1          # too many arguments
        ! "$BIN/$t" /nonexistent/file.csv out 2>/dev/null || return 1
    done
}

t_every_example_runs() {
    for f in exerciseA contains_101 epsilon_demo; do
        "$BIN/nfa2dot" "$EX/$f.csv" "n_$f" || return 1
        "$BIN/nfa2dfa" "$EX/$f.csv" "d_$f" || return 1
        "$BIN/dfa2dot" "d_$f.csv" "r_$f" || return 1       # full pipeline
        valid_dot "d_$f.dot" && valid_dot "r_$f.dot" && valid_dot "n_$f.dot" || return 1
    done
    for f in contains_01_alphabet_0123 dfa_sink_demo; do
        "$BIN/dfa2dot" "$EX/$f.csv" "d_$f" || return 1
        valid_dot "d_$f.dot" || return 1
    done
}

echo "Running tests (Graphviz: $([ $HAVE_DOT = 1 ] && echo available || echo not found, DOT validity checks skipped))"
for t in $(declare -F | awk '$3 ~ /^t_/ { print $3 }'); do run "$t"; done
echo "$pass passed, $fail failed"
[ "$fail" = 0 ]
