#include "fm_bkplan.h"

static int wunsch(fm_bkplan_t *p, int art, int msno, uint16_t belegt, int auch_laufend)
{
    belegt &= 0xFFFE;
    uint16_t bits = msno > 0 ? (msno < 16 ? (uint16_t)(1u << msno) & belegt : 0) : belegt;
    if (!bits) return FM_BKPLAN_NICHTS;
    uint16_t *w = art == FM_BKPLAN_PROJEKT ? &p->warte_p : &p->warte;
    uint16_t laufend = !auch_laufend && p->aktiv && p->art == art ? (uint16_t)(1u << p->aktiv) : 0;
    uint16_t neu = bits & (uint16_t)~*w & (uint16_t)~laufend;
    if (!neu) return FM_BKPLAN_SCHON;
    int war_leer = !p->aktiv && !p->warte && !p->warte_p;
    *w |= neu;
    return war_leer ? FM_BKPLAN_GESTARTET : FM_BKPLAN_EINGEREIHT;
}

int fm_bkplan_wunsch_art(fm_bkplan_t *p, int art, int msno, uint16_t belegt) { return wunsch(p, art, msno, belegt, 0); }

int fm_bkplan_erneut(fm_bkplan_t *p, int art, int msno, uint16_t belegt) { return wunsch(p, art, msno, belegt, 1); }

int fm_bkplan_wunsch(fm_bkplan_t *p, int msno, uint16_t belegt)
{
    return fm_bkplan_wunsch_art(p, FM_BKPLAN_BACKUP, msno, belegt);
}

static int nimm(uint16_t *w)
{
    for (int n = 1; n < 16; n++) {
        if (*w & (1u << n)) {
            *w &= (uint16_t)~(1u << n);
            return n;
        }
    }
    return 0;
}

int fm_bkplan_naechster(fm_bkplan_t *p)
{
    if (p->aktiv) return 0;
    int n = nimm(&p->warte_p);
    if (n) { p->aktiv = n; p->art = FM_BKPLAN_PROJEKT; return n; }
    n = nimm(&p->warte);
    if (n) { p->aktiv = n; p->art = FM_BKPLAN_BACKUP; }
    return n;
}

void fm_bkplan_fertig(fm_bkplan_t *p) { p->aktiv = 0; }

int fm_bkplan_laeuft(const fm_bkplan_t *p) { return p->aktiv != 0 || p->warte != 0 || p->warte_p != 0; }
