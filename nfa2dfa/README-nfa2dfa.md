# Automatools

## nfa2dfa — from NFA (CSV) to DFA (CSV + DOT/SVG)

Converts an NFA described in CSV with `#states` and `#transitions` sections into its equivalent DFA (subset construction). Exports the DFA table as CSV and, if Graphviz is available, also the `.dot` and `.svg`.

## Build
```bash
gcc nfa2dfa.c -o nfa2dfa
# optional for SVG rendering (requires Graphviz):
sudo pacman -S graphviz   # (or your package manager)
```
## Usage
```bash
./nfa2dfa <nfa.csv> <output_base>
./nfa2dfa --help   # or -h
```
## NFA CSV format
```bash
#states
state,isStart,isFinal
p,yes,no
q,no,yes
r,no,no

#transitions
from,symbol,to
p,0,q|s        # multiple destinations in one cell: q|s  (also valid: 'q|s' or "q s")
p,1,q
q,0,r
q,1,q|r
r,0,s
r,1,p
s,0,-
s,1,p
```
In `#states` there must be exactly one `isStart=yes`.

`isFinal` accepts: yes/true/1/y (case-insensitive).

In `#transitions` the `to` field can list multiple destinations with `|`, `;`, or space.

`-` or empty cell ⇒ no transition.

Epsilon: use `epsilon/eps/e/ε/λ` in the symbol column.
### Notes
- Educational limit: up to 64 states in the NFA (64-bit bitset).

- DFA states are named as sets: {p,q}, {r,s}, ∅.

- Parser is tolerant of CRLF/BOM/incomplete rows; warns to stderr.

- Exit codes: 0 ok, >0 error.

### Quick example
```bash
./nfa2dfa exerciseA.csv dfa_exA
# -> dfa_exA.csv  dfa_exA.dot  dfa_exA.svg
```
