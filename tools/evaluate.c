/* evaluate: how early the learner warns, on every battery, against a fixed
 * threshold rule. Prints a Markdown table.
 *   build/host/evaluate data/cells/B0005.csv data/cells/B0006.csv ...  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cycles.h"
#include "evaluate.h"

static struct reading *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    size_t cap = 1 << 16;
    struct reading *r = malloc(cap * sizeof *r);
    char line[256];
    *n = 0;
    if (!fgets(line, sizeof line, f)) { fclose(f); return r; }
    while (fgets(line, sizeof line, f)) {
        unsigned long long t;
        unsigned c;
        char ph[16];
        float v, a, tc;
        if (sscanf(line, "%llu,%u,%15[^,],%f,%f,%f", &t, &c, ph, &v, &a, &tc) != 6) continue;
        if (*n == cap) r = realloc(r, (cap *= 2) * sizeof *r);
        uint8_t p = !strcmp(ph, "charge") ? PHASE_CHARGE : !strcmp(ph, "discharge") ? PHASE_DISCHARGE : PHASE_REST;
        r[(*n)++] = (struct reading){t, c, p, v, a, tc};
    }
    fclose(f);
    return r;
}

static void cell(int32_t v) {
    if (v == EVAL_NEVER) printf(" – |");
    else printf(" %d |", v);
}

static void lead(int32_t eol, int32_t warn) {
    if (eol == EVAL_NEVER || warn == EVAL_NEVER) printf(" – |");
    else printf(" %d |", eol - warn);
}

int main(int argc, char **argv) {
    struct model_cfg mc = model_cfg_default();
    struct eval_cfg ec = eval_cfg_default();
    static struct cycle_summary cs[4096];
    printf("| cell | cycles | end of life | learner warns | fixed rule warns | learner lead | fixed lead | withdrawn (20/50/100) |\n");
    printf("|---|---|---|---|---|---|---|---|\n");
    for (int i = 1; i < argc; i++) {
        size_t n = 0, m = 0;
        struct reading *r = load(argv[i], &n);
        if (!r) { fprintf(stderr, "%s: cannot read\n", argv[i]); continue; }
        cycles_summarize(r, n, cs, 4096, &m);
        free(r);
        struct eval_result e = evaluate_cell(cs, m, &mc, &ec);
        const char *base = strrchr(argv[i], '/');
        base = base ? base + 1 : argv[i];
        printf("| %.*s | %u |", (int)(strcspn(base, ".")), base, e.cycles);
        cell(e.eol_cycle);
        cell(e.learned_cycle);
        cell(e.fixed_cycle);
        lead(e.eol_cycle, e.learned_cycle);
        lead(e.eol_cycle, e.fixed_cycle);
        printf(" %u / %u / %u |\n", e.retracted[0], e.retracted[1], e.retracted[2]);
    }
    return 0;
}
