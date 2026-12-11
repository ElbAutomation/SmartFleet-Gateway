#include "fm_gross.h"
#include <stdlib.h>

static void *vorgabe_calloc(size_t n) { return calloc(1, n); }

static void *(*s_calloc)(size_t) = vorgabe_calloc;
static void (*s_frei)(void *) = free;

void *fm_gross_calloc(size_t n) { return s_calloc(n); }
void fm_gross_frei(void *p) { s_frei(p); }

void fm_gross_setzen(void *(*calloc_fn)(size_t n), void (*frei_fn)(void *p))
{
    s_calloc = calloc_fn ? calloc_fn : vorgabe_calloc;
    s_frei = frei_fn ? frei_fn : free;
}
