# Automatools
## dfa2dot — from CSV to DOT/PNG
Converts a **DFA** described in **CSV** (with `#states` and `#transitions` sections) into a **.dot** file and, if Graphviz is available, also a **.png**.

## Build
```bash
gcc -O2 dfa2dot.c -o dfa2dot
# optional for PNG:
sudo pacman -S graphviz   # (or your package manager)
```
## Usage
```bash
./dfa2dot <dfa.csv> [output]
./dfa2dot --help   # or -h
```
## Minimum CSV format
```bash
#states
state,isStart,isFinal
q0,yes,no
q1,no,yes

#transitions
from,symbol,to
q0,a,q1
q1,b,q0
```
-   The first line after each section header is ignored.

-   Valid booleans (case-insensitive): `true`, `1`, `yes`, `y`.

-   There must be exactly one initial state.
---
### Notes
-   The DFA must be total; missing transitions are reported to `stderr`.

-   Implicit sink: you can send a transition "to nowhere" by leaving `to` empty or using `∅`, `-`, `_`, `sink`, `dead`, `null`, or `phi`. The program automatically creates a `sink` state with a self-loop for every symbol and completes missing δ transitions to `sink`. If you don't use this option, incomplete δ transitions are reported as warnings.
    
-   If you redefine δ(q, a), it is overwritten (with a warning).
    
-   Groups identical labels per edge (e.g.: `a,b`).
    
-   Exit codes: `0` ok, `1` error/invalid CSV.
### Quick example
```bash
./dfa2dot contains_01_alphabet_0123.csv contains_01
```
