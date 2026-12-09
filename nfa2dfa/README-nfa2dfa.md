# nfa2dfa

## From NFA (CSV) to DFA (CSV + DOT/SVG)

Converts an NFA described in CSV (with `#states` and `#transitions` sections) into its equivalent DFA using the subset construction, ε-closure included. It writes the DFA in the same CSV format (so [`dfa2dot`](../dfa2dot/README-dfa2dot.md) can read it back), plus a `.dot` and, if Graphviz is available, an `.svg`.

## Build
```bash
make                  # from the repository root: builds build/nfa2dfa
# or, by hand:
gcc -O2 -Icommon nfa2dfa/nfa2dfa.c common/automata.c -o nfa2dfa-bin
# optional, for SVG rendering:
sudo pacman -S graphviz   # (or your package manager)
```
## Usage
```bash
./build/nfa2dfa <nfa.csv> <output_base>
./build/nfa2dfa --help   # or -h
```
## Input
The format is shared by all the tools; see the [root README](../README.md#input-format-shared-by-all-three-tools). In short:
```
#states
state,isStart,isFinal
p,yes,no
q,no,yes
r,no,no
s,no,yes

#transitions
from,symbol,to
p,0,q|s
p,1,q
q,0,r
q,1,q|r
r,0,s
r,1,p
s,0,-
s,1,p
```
- Several destinations in one cell: `q|s` (also valid: `q;s`, `'q|s'` or `"q s"`).
- `-` or an empty cell means "no transition". The symbol still counts as part of the alphabet.
- Epsilon: use `eps`, `epsilon`, `ε` or `λ` in the symbol column.
- Lines starting with `#` (other than the section names) are comments. Do not append comments to a row: they would become part of the cell.

## Output
`<output_base>.csv` is the DFA in the same sectioned format, so start and final states are preserved:
```
#states
state,isStart,isFinal
{p},yes,no
"{q,s}",no,yes
...
#transitions
from,symbol,to
{p},0,"{q,s}"
...
```
Names that contain commas are written in double quotes, as CSV requires. `<output_base>.dot` is the Graphviz source and `<output_base>.svg` the rendered graph.

### Notes
- DFA states are named after the set of NFA states they stand for: `{p,q}`, `{r,s}`, and `∅` for the empty set (the dead state, which appears only if it is reachable).
- The DFA is always total.
- Limits: up to 64 NFA states (a state set is one 64-bit word) and 100000 DFA states. The DFA of an NFA can have exponentially more states, so a very large NFA may hit the second limit; the tool then stops with an error instead of misbehaving.
- Every state named in `#transitions` must be declared in `#states`; unknown names are errors reported with their line number.
- If Graphviz is missing or fails, the CSV and DOT files are still written, the problem is reported as a warning and the exit code is still 0.
- Exit codes: `0` ok, `1` usage error, invalid input or limit exceeded.

### Quick example
```bash
./build/nfa2dfa examples/exerciseA.csv dfa_exA
# -> dfa_exA.csv  dfa_exA.dot  dfa_exA.svg
./build/dfa2dot dfa_exA.csv dfa_exA_png   # the generated CSV can be fed back to dfa2dot
```
