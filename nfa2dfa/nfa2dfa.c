// nfa2dfa.c — AFND (CSV seccionado estilo nfa2dot) -> AFD (CSV + DOT + SVG)
// Build:  gcc -O2 -o nfa2dfa nfa2dfa.c
// Run:    ./nfa2dfa <afnd.csv> <salida_base>
//         (Genera: <base>.csv, <base>.dot, <base>.svg)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_STATES   256
#define MAX_SYMBOLS  64
#define MAX_LINE     2048
#define MAX_NAME     128

// ---------- Utils ----------
static char *trim(char *s){
    while (isspace((unsigned char)*s)) s++;
    if (!*s) return s;
    char *e = s + strlen(s) - 1;
    while (e > s && isspace((unsigned char)*e)) *e-- = 0;
    return s;
}
static int ieq(const char *a, const char *b){
    for (; *a && *b; a++, b++) if (tolower((unsigned char)*a)!=tolower((unsigned char)*b)) return 0;
    return *a==*b;
}
static int is_eps(const char *sym){
    return ieq(sym,"epsilon")||ieq(sym,"eps")||ieq(sym,"e")||strcmp(sym,"ε")==0||strcmp(sym,"λ")==0;
}
static int contains_delim(char c){ return c=='|'||c==';'||isspace((unsigned char)c); }

// Parsear lista de destinos "q|s" o "q s" (con o sin comillas) y OR sobre bitset
static void add_targets_list_bitset(unsigned long long *bitset, const char *to_field, char state_names[][MAX_NAME], int n_states){
    if (!to_field) return;
    // quitar comillas envolventes si hay
    char buf[MAX_LINE];
    strncpy(buf, to_field, sizeof(buf)-1); buf[sizeof(buf)-1]=0;
    char *s = trim(buf);
    size_t L = strlen(s);
    if ((L>=2) && ((s[0]=='\'' && s[L-1]=='\'') || (s[0]=='\"' && s[L-1]=='\"'))){
        s[L-1] = 0; s++; // fuera comillas
    }
    // tokenizar por | ; espacio
    while (*s){
        while (*s && contains_delim(*s)) s++;
        if (!*s) break;
        char *e = (char*)s;
        while (*e && !contains_delim(*e)) e++;
        char saved = *e; *e = 0;
        // buscar índice del estado
        for (int i=0;i<n_states;i++){
            if (strcmp(state_names[i], s)==0){
                *bitset |= (1ULL<<i);
                break;
            }
        }
        *e = saved;
        s = e;
    }
}
// ---------- Graphviz ----------
static int render_with_dot(const char *dot_path, const char *fmt, const char *out_path){
    char cmd[2048];
    snprintf(cmd,sizeof(cmd),"dot -T%s \"%s\" -o \"%s\"",fmt,dot_path,out_path);
    int rc = system(cmd);
    if (rc!=0) fprintf(stderr,"[warn] Falló Graphviz al renderizar %s (rc=%d). ¿Está instalado 'dot'?\n", out_path, rc);
    return rc;
}

// ---------- Estructuras ----------
typedef struct {
    int n_states;
    char state_names[MAX_STATES][MAX_NAME];
    int is_start[MAX_STATES];
    int is_final[MAX_STATES];

    int n_symbols;
    char symbols[MAX_SYMBOLS][MAX_NAME]; // excluye epsilon

    // NFA transiciones: por símbolo (sin ε)
    unsigned long long trans[MAX_STATES][MAX_SYMBOLS];
    // ε-transiciones
    unsigned long long eps[MAX_STATES];

    int start_index;                   // único start (se valida)
    unsigned long long finals_bitset;  // finales como bitset
} NFA;

typedef struct {
    int n_states;
    unsigned long long nfa_sets[MAX_STATES*8];
    char names[MAX_STATES*8][1024];
    int is_final[MAX_STATES*8];

    int n_symbols;
    char symbols[MAX_SYMBOLS][MAX_NAME];
    int start_index;
    int trans[MAX_STATES*8][MAX_SYMBOLS];
} DFA;

// ---------- Bitset helpers ----------
static int bit_first(unsigned long long x){ return x? __builtin_ctzll(x): -1; }

// ---------- Parse sección #states/#transitions ----------
static int idx_of_state(const NFA *A, const char *name){
    for (int i=0;i<A->n_states;i++) if (strcmp(A->state_names[i],name)==0) return i;
    return -1;
}
static int idx_of_symbol(NFA *A, const char *sym){
    // no guardar epsilon acá
    if (is_eps(sym)) return -2;
    for (int i=0;i<A->n_symbols;i++) if (strcmp(A->symbols[i],sym)==0) return i;
    if (A->n_symbols>=MAX_SYMBOLS){ fprintf(stderr,"[err] Demasiados símbolos.\n"); return -1; }
    strncpy(A->symbols[A->n_symbols], sym, MAX_NAME-1);
    A->symbols[A->n_symbols][MAX_NAME-1]=0;
    return A->n_symbols++;
}

static int parse_csv_sectioned(const char *path, NFA *A){
    memset(A,0,sizeof(*A));
    FILE *f=fopen(path,"r");
    if(!f){ perror("open"); return -1; }
    char line[MAX_LINE];
    enum {NONE,STATES,TRANS} sec = NONE;

    // ----- PASADA 1: #states (mapear índices, start/final) -----
    while (fgets(line,sizeof(line),f)){
        char *L=trim(line); if(!*L) continue;
        if (L[0]=='#'){
            if (ieq(L,"#states")) sec=STATES;
            else if (ieq(L,"#transitions")) { sec=TRANS; break; }
            continue;
        }
        if (sec==STATES){
            // header opcional
            if (strstr(L,"state") && strstr(L,",")) continue;
            // state,isStart,isFinal
            char *p=L, *c1=strchr(p,','); if(!c1){ fprintf(stderr,"[warn] #states fila sin comas: %s\n",L); continue; }
            *c1=0; char *name=trim(p); p=c1+1;
            char *c2=strchr(p,','); if(!c2){ fprintf(stderr,"[warn] #states incompleta: %s\n",L); continue; }
            *c2=0; char *start=trim(p); char *final=trim(c2+1);

            if (A->n_states>=64){ fprintf(stderr,"[err] Máx 64 estados.\n"); fclose(f); return -1; }
            strncpy(A->state_names[A->n_states], name, MAX_NAME-1);
            A->is_start[A->n_states] = (ieq(start,"yes")||ieq(start,"true")||!strcasecmp(start,"1")||ieq(start,"y"));
            A->is_final[A->n_states] = (ieq(final,"yes")||ieq(final,"true")||!strcasecmp(final,"1")||ieq(final,"y"));
            A->n_states++;
        }
    }

    // validar start único + finales
    int starts=0;
    for (int i=0;i<A->n_states;i++){
        if (A->is_start[i]){ A->start_index=i; starts++; }
        if (A->is_final[i]) A->finals_bitset |= (1ULL<<i);
    }
    if (starts!=1){ fprintf(stderr,"[err] Debe haber exactamente un estado inicial en #states.\n"); fclose(f); return -1; }

    // ----- PASADA 2: #transitions (releer archivo) -----
    fseek(f,0,SEEK_SET); sec=NONE;
    while (fgets(line,sizeof(line),f)){
        char *L=trim(line); if(!*L) continue;
        if (L[0]=='#'){ sec = ieq(L,"#transitions")?TRANS:(ieq(L,"#states")?STATES:NONE); continue; }
        if (sec!=TRANS) continue;
        if (strstr(L,"from") && strstr(L,"symbol") && strstr(L,"to")) continue; // header

        // from,symbol,to   (to puede ser lista: q|s / 'q|s' / "q s")
        char *p=L, *c1=strchr(p,','); if(!c1){ fprintf(stderr,"[warn] #transitions fila sin comas: %s\n",L); continue; }
        *c1=0; char *from=trim(p); p=c1+1;
        char *c2=strchr(p,','); if(!c2){ fprintf(stderr,"[warn] #transitions incompleta: %s\n",L); continue; }
        *c2=0; char *sym = trim(p); char *to = trim(c2+1);

        int i_from = -1;
        for (int i=0;i<A->n_states;i++) if (!strcmp(A->state_names[i],from)) { i_from=i; break; }
        if (i_from<0){ fprintf(stderr,"[warn] Estado inexistente: %s\n", from); continue; }

        if (is_eps(sym)){
            add_targets_list_bitset(&A->eps[i_from], to, A->state_names, A->n_states);
        } else {
            // alta perezosa de símbolo (sin duplicar)
            int sidx=-1;
            for (int s=0;s<A->n_symbols;s++) if (!strcmp(A->symbols[s],sym)) { sidx=s; break; }
            if (sidx<0){
                if (A->n_symbols>=MAX_SYMBOLS){ fprintf(stderr,"[err] Demasiados símbolos.\n"); fclose(f); return -1; }
                strncpy(A->symbols[A->n_symbols], sym, MAX_NAME-1);
                A->symbols[A->n_symbols][MAX_NAME-1]=0;
                sidx = A->n_symbols++;
            }
            add_targets_list_bitset(&A->trans[i_from][sidx], to, A->state_names, A->n_states);
        }
    }
    fclose(f);
    return 0;
}


// ---------- Clausura-e y move ----------
static unsigned long long eps_closure(const NFA *A, unsigned long long S){
    unsigned long long closure=S, stack=S;
    while (stack){
        int i=bit_first(stack); stack &= ~(1ULL<<i);
        unsigned long long nxt = A->eps[i] & ~closure;
        closure |= nxt; stack |= nxt;
    }
    return closure;
}
static unsigned long long move_on(const NFA *A, unsigned long long S, int sym){
    unsigned long long out=0, tmp=S;
    while (tmp){
        int i=bit_first(tmp); tmp &= ~(1ULL<<i);
        out |= A->trans[i][sym];
    }
    return out;
}

// ---------- Subset construction ----------
static void set_name(const NFA *A, unsigned long long set, char *out, size_t n){
    if (!set){ snprintf(out,n,"∅"); return; }
    out[0]=0; strcat(out,"{"); int first=1;
    for (int i=0;i<A->n_states;i++) if (set&(1ULL<<i)){
        if (!first) strcat(out,",");
        strcat(out,A->state_names[i]); first=0;
    }
    strcat(out,"}");
}
static int find_set(const DFA *D, unsigned long long S){
    for (int i=0;i<D->n_states;i++) if (D->nfa_sets[i]==S) return i; return -1;
}
static void subset_construction(const NFA *A, DFA *D){
    memset(D,0,sizeof(*D));
    D->n_symbols = A->n_symbols;
    for (int s=0;s<D->n_symbols;s++) strncpy(D->symbols[s],A->symbols[s],MAX_NAME-1);

    unsigned long long start = eps_closure(A, 1ULL<<A->start_index);
    D->nfa_sets[0]=start; set_name(A,start,D->names[0],sizeof(D->names[0]));
    D->is_final[0] = (start & A->finals_bitset)!=0;
    D->start_index=0; D->n_states=1;

    for (int i=0;i<D->n_states;i++){
        for (int s=0;s<D->n_symbols;s++){
            unsigned long long U = eps_closure(A, move_on(A, D->nfa_sets[i], s));
            int j = find_set(D,U);
            if (j<0){ j=D->n_states++; D->nfa_sets[j]=U; set_name(A,U,D->names[j],sizeof(D->names[j])); D->is_final[j]=(U & A->finals_bitset)!=0; }
            D->trans[i][s]=j;
        }
    }
}

// ---------- Writers ----------
static int write_dfa_csv(const char *path, const DFA *D){
    FILE *f=fopen(path,"w"); if(!f){ perror("open out csv"); return -1; }
    fprintf(f,"state");
    for (int s=0;s<D->n_symbols;s++) fprintf(f,",%s",D->symbols[s]);
    fprintf(f,"\n");
    for (int i=0;i<D->n_states;i++){
        fprintf(f,"%s",D->names[i]);
        for (int s=0;s<D->n_symbols;s++){
            int j=D->trans[i][s];
            fprintf(f,",%s",D->names[j]);
        }
        fprintf(f,"\n");
    }
    fclose(f); return 0;
}
static int write_dfa_dot(const char *path, const DFA *D){
    FILE *f=fopen(path,"w"); if(!f){ perror("open out dot"); return -1; }
    fprintf(f,"digraph DFA {\n  rankdir=LR;\n  node [shape=circle];\n  _start [shape=point];\n");
    fprintf(f,"  _start -> \"%s\";\n", D->names[D->start_index]);
    for (int i=0;i<D->n_states;i++)
        fprintf(f,"  \"%s\" [shape=%s];\n", D->is_final[i]?D->names[i]:D->names[i], D->is_final[i]?"doublecircle":"circle");
    for (int i=0;i<D->n_states;i++)
        for (int s=0;s<D->n_symbols;s++)
            fprintf(f,"  \"%s\" -> \"%s\" [label=\"%s\"];\n", D->names[i], D->names[D->trans[i][s]], D->symbols[s]);
    fprintf(f,"}\n"); fclose(f); return 0;
}

// ---------- Help ----------
static void print_help(const char *prog){
    fprintf(stderr,
            "nfa2dfa — AFND (CSV seccionado) -> AFD (CSV + DOT + SVG)\n\n"
            "USO:\n"
            "  %s <afnd.csv> <salida_base>\n"
            "Ej.: %s ejercicioA.csv dfa_ejA  # genera dfa_ejA.csv/.dot/.svg\n\n"
            "Formato de entrada:\n"
            "  #states\n"
            "  state,isStart,isFinal\n"
            "  q0,yes,no\n"
            "  q1,no,yes\n"
            "  ...\n"
            "\n"
            "  #transitions\n"
            "  from,symbol,to\n"
            "  q0,a,q1\n"
            "  q0,epsilon,q0   # opcional, admite epsilon/eps/e/ε/λ\n"
            "  ...\n",
            prog, prog);
}

// ---------- Main ----------
int main(int argc, char **argv){
    if (argc>=2 && (!strcmp(argv[1],"--help") || !strcmp(argv[1],"-h"))){
        print_help(argv[0]); return 0;
    }
    if (argc<3){
        fprintf(stderr,"Error: faltan argumentos. Uso: %s <afnd.csv> <salida_base>\n", argv[0]);
        fprintf(stderr,"Sugerencia: %s --help\n", argv[0]);
        return 1;
    }

    const char *in_csv = argv[1];
    const char *out_base = argv[2];

    NFA A;
    if (parse_csv_sectioned(in_csv, &A)!=0) return 2;

    static DFA D; // evitar stack overflow
    subset_construction(&A, &D);

    // Salidas
    char csv_path[1024], dot_path[1024], svg_path[1024];
    snprintf(csv_path,sizeof(csv_path),"%s.csv",out_base);
    snprintf(dot_path,sizeof(dot_path),"%s.dot",out_base);
    snprintf(svg_path,sizeof(svg_path),"%s.svg",out_base);

    if (write_dfa_csv(csv_path,&D)!=0) return 3;
    if (write_dfa_dot(dot_path,&D)==0){
        render_with_dot(dot_path,"svg",svg_path); // intentar SVG directo
    }

    fprintf(stderr,"OK: %s, %s, %s generados.\n", csv_path, dot_path, svg_path);
    return 0;
}
