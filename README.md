# Herramientas para Autómatas
Bienvenido al ranchito de utilidades ANFD/AFD. Este README es el mapa de terreno, lo detalles finos (formatos exactos, flags, ejemplos largos) ya están en los README particulares de cada herramienta; acá te cuento qué es cada cosa, cuándo usarla y cómo encajan entre sí.

Qué hay en este directorio:
-   `nfa2dfa.c` → **AFND (CSV) ➜ AFD (CSV + DOT/SVG)**  
    Usa construcción por subconjuntos. Ideal para pasar de especificaciones no deterministas a deterministas y de ahí a diagrama.
    
-   `nfa2dot.c` → **AFND (CSV seccionado) ➜ DOT/PNG**  
    Dibuja directamente un AFND (incluye ε). Útil para chequear visualmente definiciones o ejercicios.
    
-   `dfa2dot.c` → **AFD (CSV seccionado) ➜ DOT/PNG**  
    Dibuja AFDs totales, agrupa etiquetas repetidas y te avisa si redefinís transiciones.
  
  ## Cuándo usar cada herramienta

- **Estoy diseñando un AFND y quiero su AFD equivalente**  
    → `nfa2dfa` (saca `dfa.csv` y, si querés, `dfa.dot`/`dfa.svg`).
    
- **Solo quiero ver el grafo del AFND que ya tengo**  
    → `nfa2dot` (lee CSV con secciones `#states`/`#transitions` y escupe DOT/PNG).
    
- **Ya tengo un AFD (por ejemplo, el que generó `nfa2dfa`) y quiero dibujarlo**
    → `dfa2dot` (misma onda que `nfa2dot` pero para deterministas).

## Pipelines típicos (flujo de trabajo)

1.  AFND ➜ AFD ➜ Diagrama
```bash
# 1) construir el AFD desde un AFND en CSV tabular
./nfa2dfa nfa.csv --start q0 --final 'q|s' -o dfa.csv --dot dfa.dot --svg dfa.svg
# 2) (opcional) si preferís tu AFD en formato seccionado, convertí/armá y dibujá con dfa2dot
./dfa2dot dfa_seccionado.csv dfa_seccionado
```
2. Dibujar un AFND o AFD seccionado
```bash
./nfa2dot mi_afnd.csv mi_afnd
./dfa2dot mi_afd.csv  mi_afd
```

## Formatos de entrada (resumen mental)

-   `nfa2dfa`: CSV tabular con encabezado `state,<símbolos>[,epsilon]` y una fila por estado.  
    En celdas, múltiples destinos con `|`, `;` o espacio. `-`/vacío = sin transición.
    
-   `nfa2dot` / `dfa2dot`: CSV seccionado con:
```bash
#states
state,isStart,isFinal
<datos>
#transitions
from,symbol,to
<datos>
```
`nfa2dot` además acepta `eps` como ε.

Elegí el formato que te quede más práctico según la etapa. Si estás cursando y el profe usa tablas, `nfa2dfa` es tu amigo; para informes/diagramas finales, los `.dot` te dibujan los diagramas.

## Requisitos y build (síntesis)
- C estándar y un compilador (yo personalmente uso [gcc](https://gcc.gnu.org/)).
- [Graphviz](https://graphviz.org/) (comando `dot`) para renderizar PNG/SVG desde DOT.
```bash
gcc -O2 nfa2dfa.c -o nfa2dfa
gcc -O2 -std=c11 nfa2dot.c -o nfa2dot
gcc -O2 dfa2dot.c -o dfa2dot
# Render (si pedís DOT/SVG/PNG): sudo pacman -S graphviz  # o el gestor que uses
```
---
### Consejos rápidos
-   Estados finales múltiples en `nfa2dfa`: acordate de las comillas (`--final 'q|s'`).
    
-   Epsilon: en `nfa2dfa`, la columna es opcional y podés llamarla `epsilon/eps/e/ε/λ`.
    
-   Errores típicos: CSV con BOM/CRLF o líneas vacías; estas herramientas ya son tolerantes, pero si algo suena raro, revisá el archivo con `hexdump -C` o `dos2unix`.
