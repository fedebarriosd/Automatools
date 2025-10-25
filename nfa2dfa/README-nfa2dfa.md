# Herramientas para Autómatas

## nfa2dfa — de AFND (CSV) a AFD (CSV + DOT/SVG)

Convierte un AFND descrito en CSV en su AFD equivalente (construcción por subconjuntos). Exporta la tabla del AFD en **CSV** y, si tenés Graphviz, también el **.dot** y el **.svg**.

## Build
```bash
gcc -O2 nfa2dfa.c -o nfa2dfa
# opcional para render SVG (requiere Graphviz):
sudo pacman -S graphviz   # (o el gestor que uses)
```
## Uso
```bash
./nfa2dfa <nfa.csv> --start <estado> --final <s1|s2|...> -o <dfa.csv> --dot <dfa.dot> --svg <dfa.svg> --png <dfa.png>

./nfa2dfa --help   # o -h
```
## Formato CSV del AFND
Encabezado
```bash
state,<sym1>,<sym2>,...,<symK>[,epsilon]
```
Filas (una por estado): cada celda lista 0 o más destinos.  
Separadores aceptados dentro de la celda: `|`, `;` o espacio.  
Celda vacía o `-` ⇒ sin transición.  
La columna epsilon es **opcional** y puede llamarse `epsilon`, `eps`, `e`, `ε` o `λ`.

Ejemplo:
```bash
state,0,1
q0,q0|q1,q0
q1,-,q2
q2,-,-
```
## Flags clave

-   `--start <estado>`: estado inicial del AFND.
    
-   `--final <s1|s2|...>`: estados finales del AFND (si pasás varios, citá o escapá el separador: `'q|s'`, `q\|s` o `'q s'`).
    
-   `-o/--out`: archivo CSV de salida del AFD (por defecto `dfa.csv`).
    
-   `--dot`: exporta el AFD en Graphviz DOT.
    
-   `--svg` / `--png`: si diste `--dot`, renderiza la imagen con `dot`.
---
### Notas

-   Límite didáctico: hasta 64 estados en el AFND (usa bitsets de 64 bits).
    
-   Los estados del AFD se nombran como conjuntos `{q0,q1,...}`.
    
-   Si el CSV tiene CRLF/BOM o filas incompletas, el parser las tolera y avisa por `stderr`.
    
-   Códigos de salida: `0` OK; `>0` error (entrada inválida, falta de flags, etc.).

### Ejemplo rápido
```bash
./nfa2dfa nfa.csv --start q0 --final q2 -o dfa.csv --dot dfa.dot --svg dfa.svg
# si querés PNG también, es cuestión de usar la flag --png:
# ./nfa2dfa nfa.csv --start q0 --final q2 -o dfa.csv --dot dfa.dot --png dfa.png
```
