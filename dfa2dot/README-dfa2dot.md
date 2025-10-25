# Herramientas para Autómatas
## dfa2dot — de CSV a DOT/PNG
Convierte un **AFD** descrito en **CSV** (secciones `#states` y `#transitions`) en un **.dot** y, si tenés Graphviz, también un **.png**

## Build
```bash
gcc -O2 dfa2dot.c -o dfa2dot
# opcional para PNG:
sudo pacman -S graphviz   # (o el gestor que uses)
```
## Uso
```bash
./dfa2dot <dfa.csv> [salida]
./dfa2dot --help   # o -h
```
## Formato CSV mínimo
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
-   La primera línea tras cada sección se ignora como encabezado.

-   Booleanos válidos (case-insensitive): `true`, `1`, `yes`, `y`.

-   Debe haber exactamente un estado inicial.
---
### Notas
-   El AFD debe ser total; si faltan transiciones, se avisa por `stderr`.
    
-   Si redefinís δ(q, a), se sobrescribe (con aviso).
    
-   Agrupa etiquetas iguales por arista (ej.: `a,b`).
    
-   Códigos de salida: `0` ok, `1` error/CSV inválido.
### Ejemplo rápido
```bash
./dfa2dot contiene_01_alfabeto_0123.csv contiene_01
```
