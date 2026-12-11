#include "fm_zipstrom.h"
#include <stdio.h>
#include <string.h>

enum { ZK, ZNAME, ZEXTRA, ZDATEN, ZFERTIG, ZFEHLER };

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int fehler(fm_zs_t *z, const char *g)
{
    if (g && !z->fehler[0]) snprintf(z->fehler, sizeof z->fehler, "%s", g);
    z->z = ZFEHLER;
    return -1;
}

void fm_zs_init(fm_zs_t *z, int (*beginn)(void *ctx, int art, int methode), fm_senke_fn daten, void *ctx)
{
    memset(z, 0, sizeof *z);
    z->beginn = beginn;
    z->daten = daten;
    z->ctx = ctx;
    z->z = ZK;
}

/* Zustandswechsel, sobald ein Abschnitt vollstaendig ist - auch bei Laenge 0 */
static int weiter(fm_zs_t *z)
{
    for (;;) {
        switch (z->z) {
        case ZK:
            if (z->kn < 30) return 0;
            z->flags = le16(z->kopf + 6);
            z->methode = le16(z->kopf + 8);
            z->crc = le32(z->kopf + 14);
            z->csize = le32(z->kopf + 18);
            z->usize = le32(z->kopf + 22);
            z->name_n = le16(z->kopf + 26);
            z->extra_n = le16(z->kopf + 28);
            z->ni = 0;
            memset(z->name, 0, sizeof z->name);
            z->z = ZNAME;
            continue;
        case ZNAME:
            if (z->ni < z->name_n) return 0;
            z->ziel = z->name_n == 11 && !memcmp(z->name, "sps0.Loxone", 11) ? FM_ZS_LOXONE
                    : z->name_n == 10 && !memcmp(z->name, "sps0.LoxCC", 10) ? FM_ZS_LOXCC : 0;
            if (z->flags & 8) return fehler(z, "Eintrag ohne Groesse im Kopf (Bit 3)");
            if (z->ziel) {
                char g[48];
                if (z->flags & 1) return fehler(z, "verschluesselter Eintrag");
                if (z->csize == 0xFFFFFFFFu) return fehler(z, "ZIP64 nicht unterstuetzt");
                if (z->methode != 0 && z->methode != 8) {
                    snprintf(g, sizeof g, "Methode %u nicht unterstuetzt", (unsigned)z->methode);
                    return fehler(z, g);
                }
            }
            z->rest = z->extra_n;
            z->z = ZEXTRA;
            continue;
        case ZEXTRA:
            if (z->rest) return 0;
            z->rest = z->csize;
            z->z = ZDATEN;
            if (z->ziel) {
                z->gefunden = 1;
                if (z->beginn && z->beginn(z->ctx, z->ziel, z->methode)) return fehler(z, NULL);
            }
            continue;
        case ZDATEN:
            if (z->rest) return 0;
            if (z->ziel) { z->z = ZFERTIG; return 0; }
            z->kn = 0;
            z->z = ZK;
            continue;
        default:
            return 0;
        }
    }
}

int fm_zs_schreiben(fm_zs_t *z, const uint8_t *p, size_t n)
{
    if (z->z == ZFEHLER) return -1;
    size_t i = 0;
    while (i < n && z->z != ZFERTIG) {
        size_t k;
        switch (z->z) {
        case ZK:
            k = 30 - z->kn;
            if (k > n - i) k = n - i;
            memcpy(z->kopf + z->kn, p + i, k);
            z->kn += k;
            i += k;
            /* kein lokaler Dateikopf mehr (Zentralverzeichnis oder kein ZIP): Ziel fehlt */
            if (z->kn >= 4 && le32(z->kopf) != 0x04034b50u) return fehler(z, "weder sps0.Loxone noch sps0.LoxCC im Archiv");
            break;
        case ZNAME:
            k = (size_t)(z->name_n - z->ni);
            if (k > n - i) k = n - i;
            for (size_t j = 0; j < k; j++)
                if (z->ni + j < sizeof z->name - 1) z->name[z->ni + j] = (char)p[i + j];
            z->ni = (uint16_t)(z->ni + k);
            i += k;
            break;
        case ZEXTRA:
            k = z->rest < n - i ? z->rest : n - i;
            z->rest -= (uint32_t)k;
            i += k;
            break;
        case ZDATEN:
            k = z->rest < n - i ? z->rest : n - i;
            if (z->ziel && k && z->daten && z->daten(z->ctx, p + i, k)) return fehler(z, NULL);
            z->rest -= (uint32_t)k;
            i += k;
            break;
        default:
            return -1;
        }
        if (weiter(z)) return -1;
    }
    return 0;
}

int fm_zs_ende(fm_zs_t *z)
{
    if (z->z == ZFERTIG) return 0;
    if (z->z == ZFEHLER) return -1;
    return fehler(z, z->gefunden ? "Archiv abgeschnitten" : "weder sps0.Loxone noch sps0.LoxCC im Archiv");
}
