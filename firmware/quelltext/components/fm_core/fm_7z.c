/* 7z-Writer im Datenstrom (Spec 2026-10-06-esp32-p2-backup, 5): ein solider
 * Strom Deflate -> 7zAES, Kopf am Ende (kEncodedHeader, selbst Deflate ->
 * 7zAES), die 32 Byte Startkopf erst nach dem letzten Byte bekannt - sie
 * reisen mit backup/complete. Format wie in P0 gegen 7-Zip nachgewiesen. */
#include "fm_7z.h"
#include "fm_7zkey.h"
#include "fm_crc32.h"
#include <string.h>

/* Name als UTF-8 (halber Platz gegenueber UTF-16 bei einigen tausend Dateien),
 * len16 = Laenge in UTF-16 mit Terminator, fuer den Kopf */
typedef struct { char *name; size_t len16; uint64_t groesse; uint32_t crc; } datei_t;
typedef struct { uint8_t *p; size_t n, cap; int fehler; } buf_t;

struct fm_7z {
    const fm_7z_mittel_t *m;
    uint8_t key[32];
    int ohne_aes;                      /* key NULL: nur Deflate, SFX1 verschluesselt danach */
    int kopie;
    fm_7z_aus_fn aus;
    void *aus_ctx;
    uint8_t iv[16], iv0[16];
    uint8_t puf[4096];                 /* Klartext vor AES, volle Bloecke gehen hinaus */
    size_t plen;
    uint64_t roh, gepackt, chiffre;    /* aktueller Strom */
    int strom_an;
    datei_t *d;
    size_t n, cap;
    int offen;
    uint64_t dgr;
    uint32_t crc;
    _Alignas(8) uint8_t sha[FM_7Z_SHA_ZUSTAND];
    int fehler;
};

static void *neu(const fm_7z_mittel_t *m, size_t n) { return m->mem ? m->mem(m->ctx, n) : NULL; }
static void weg(const fm_7z_mittel_t *m, void *p) { if (p && m->frei) m->frei(m->ctx, p); }

static void b_put(const fm_7z_mittel_t *m, buf_t *b, const void *p, size_t n)
{
    if (b->fehler) return;
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 1024;
        while (c < b->n + n) c *= 2;
        uint8_t *q = neu(m, c);
        if (!q) { b->fehler = 1; return; }
        if (b->p) { memcpy(q, b->p, b->n); weg(m, b->p); }
        b->p = q;
        b->cap = c;
    }
    memcpy(b->p + b->n, p, n);
    b->n += n;
}

static void b_byte(const fm_7z_mittel_t *m, buf_t *b, uint8_t v) { b_put(m, b, &v, 1); }

static void b_u32(const fm_7z_mittel_t *m, buf_t *b, uint32_t v)
{
    uint8_t x[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    b_put(m, b, x, 4);
}

/* 7z-Zahl (COutArchive::WriteNumber): Praefixbits im ersten Byte, Rest LE */
static void b_zahl(const fm_7z_mittel_t *m, buf_t *b, uint64_t v)
{
    uint8_t first = 0, mask = 0x80;
    int i;
    for (i = 0; i < 8; i++) {
        if (v < ((uint64_t)1 << (7 * (i + 1)))) { first |= (uint8_t)(v >> (8 * i)); break; }
        first |= mask;
        mask >>= 1;
    }
    b_byte(m, b, first);
    for (int k = 0; k < i; k++) b_byte(m, b, (uint8_t)(v >> (8 * k)));
}

/* Klartext in den AES-Puffer; volle 4-KB-Bloecke verschluesselt hinaus */
static int an_aes(void *ctx, const uint8_t *p, size_t n)
{
    fm_7z_t *z = ctx;
    z->gepackt += n;
    if (z->ohne_aes) {
        z->chiffre += n;
        return n ? z->aus(z->aus_ctx, p, n) : 0;
    }
    while (n) {
        size_t k = sizeof z->puf - z->plen;
        if (k > n) k = n;
        memcpy(z->puf + z->plen, p, k);
        z->plen += k;
        p += k;
        n -= k;
        if (z->plen == sizeof z->puf) {
            if (z->m->aes_cbc(z->m->ctx, z->key, z->iv, z->puf, z->plen) || z->aus(z->aus_ctx, z->puf, z->plen)) return -1;
            z->chiffre += z->plen;
            z->plen = 0;
        }
    }
    return 0;
}

static int strom_beginn(fm_7z_t *z)
{
    if (!z->ohne_aes) z->m->zufall(z->m->ctx, z->iv, 16);
    memcpy(z->iv0, z->iv, 16);
    z->roh = z->gepackt = z->chiffre = 0;
    z->plen = 0;
    z->strom_an = 1;
    return z->kopie ? 0 : z->m->deflate_start(z->m->ctx);
}

static int strom_daten(fm_7z_t *z, const uint8_t *p, size_t n)
{
    z->roh += n;
    if (z->kopie) return an_aes(z, p, n);
    return z->m->deflate(z->m->ctx, p, n, 0, an_aes, z);
}

static int strom_ende(fm_7z_t *z)
{
    if (!z->kopie && z->m->deflate(z->m->ctx, NULL, 0, 1, an_aes, z)) return -1;
    if (z->plen) {
        size_t k = (z->plen + 15) & ~(size_t)15;
        memset(z->puf + z->plen, 0, k - z->plen);   /* 7zAES fuellt mit Nullen, die Entpackgroesse schneidet ab */
        if (z->m->aes_cbc(z->m->ctx, z->key, z->iv, z->puf, k) || z->aus(z->aus_ctx, z->puf, k)) return -1;
        z->chiffre += k;
        z->plen = 0;
    }
    z->strom_an = 0;
    return 0;
}

/* Folder: Coder 0 Deflate (oder Copy), Coder 1 7zAES; In 0 <- Out 1.
 * iv NULL: nur Coder 0, ohne Bindung (Backups mit dem Passwort Tresor) */
static void ordner(const fm_7z_mittel_t *m, buf_t *b, int kopie, const uint8_t iv[16])
{
    b_zahl(m, b, iv ? 2 : 1);
    if (kopie) { b_byte(m, b, 0x01); b_byte(m, b, 0x00); }
    else { const uint8_t d[] = { 0x03, 0x04, 0x01, 0x08 }; b_put(m, b, d, sizeof d); }
    if (!iv) return;
    const uint8_t a[] = { 0x24, 0x06, 0xF1, 0x07, 0x01 };
    b_put(m, b, a, sizeof a);
    b_zahl(m, b, 18);
    b_byte(m, b, 0x53);   /* 2^19 Runden, IV vorhanden, kein Salt */
    b_byte(m, b, 0x0F);   /* IV 16 Byte */
    b_put(m, b, iv, 16);
    b_zahl(m, b, 0);
    b_zahl(m, b, 1);
}

/* PackInfo + UnPackInfo (endet mit kEnd der UnPackInfo) */
static void strom_info(const fm_7z_mittel_t *m, buf_t *b, uint64_t packpos, uint64_t packsize, int kopie,
                       const uint8_t iv[16], uint64_t roh, uint64_t gepackt, int mit_crc, uint32_t crc)
{
    b_byte(m, b, 0x06);
    b_zahl(m, b, packpos);
    b_zahl(m, b, 1);
    b_byte(m, b, 0x09);
    b_zahl(m, b, packsize);
    b_byte(m, b, 0x00);
    b_byte(m, b, 0x07);
    b_byte(m, b, 0x0B);
    b_zahl(m, b, 1);
    b_byte(m, b, 0x00);
    ordner(m, b, kopie, iv);
    b_byte(m, b, 0x0C);
    b_zahl(m, b, roh);
    if (iv) b_zahl(m, b, gepackt);
    if (mit_crc) { b_byte(m, b, 0x0A); b_byte(m, b, 1); b_u32(m, b, crc); }
    b_byte(m, b, 0x00);
}

/* Bitvektor, hoechstes Bit zuerst: nur_leere=0 -> je Datei "leer?";
 * nur_leere=1 -> je leerer Datei "ist Datei" (immer 1) */
static void bits(const fm_7z_mittel_t *m, buf_t *b, const datei_t *d, size_t n, int nur_leere)
{
    uint8_t c = 0, mask = 0x80;
    for (size_t i = 0; i < n; i++) {
        if (nur_leere && d[i].groesse) continue;
        if (nur_leere || !d[i].groesse) c |= mask;
        mask >>= 1;
        if (!mask) { b_byte(m, b, c); c = 0; mask = 0x80; }
    }
    if (mask != 0x80) b_byte(m, b, c);
}

fm_7z_t *fm_7z_neu(const fm_7z_mittel_t *m, const uint8_t key[32], int kopie, fm_7z_aus_fn aus, void *aus_ctx)
{
    fm_7z_t *z = neu(m, sizeof *z);
    if (!z) return NULL;
    memset(z, 0, sizeof *z);
    z->m = m;
    if (key) memcpy(z->key, key, 32);
    z->ohne_aes = key == NULL;
    z->kopie = kopie;
    z->aus = aus;
    z->aus_ctx = aus_ctx;
    uint8_t null[32] = { 0 };
    if (aus(aus_ctx, null, 32)) { weg(m, z); return NULL; }
    return z;
}

int fm_7z_datei(fm_7z_t *z, const char *name)
{
    if (z->fehler || z->offen) return -1;
    if (z->n == z->cap) {
        size_t c = z->cap ? z->cap * 2 : 64;
        datei_t *d = neu(z->m, c * sizeof *d);
        if (!d) return z->fehler = -1;
        if (z->d) { memcpy(d, z->d, z->n * sizeof *d); weg(z->m, z->d); }
        z->d = d;
        z->cap = c;
    }
    uint8_t tmp[1024];
    size_t l = fm_utf16le(name, tmp, sizeof tmp - 2);
    if (l == (size_t)-1 || l == 0) return -1;
    size_t lu = strlen(name);
    datei_t *e = &z->d[z->n];
    e->name = neu(z->m, lu + 1);
    if (!e->name) return z->fehler = -1;
    memcpy(e->name, name, lu + 1);
    e->len16 = l + 2;
    e->groesse = 0;
    e->crc = 0;
    z->n++;
    z->offen = 1;
    z->dgr = 0;
    z->crc = 0;
    z->m->sha_start(z->m->ctx, z->sha);
    return 0;
}

int fm_7z_daten(fm_7z_t *z, const uint8_t *p, size_t n)
{
    if (z->fehler || !z->offen) return -1;
    if (!n) return 0;
    if (!z->strom_an && strom_beginn(z)) return z->fehler = -1;
    z->crc = fm_crc32(z->crc, p, n);
    z->m->sha_upd(z->m->ctx, z->sha, p, n);
    z->dgr += n;
    if (strom_daten(z, p, n)) return z->fehler = -1;
    return 0;
}

int fm_7z_datei_weg(fm_7z_t *z)
{
    if (!z->offen || z->dgr) return -1;
    uint8_t egal[32];
    z->m->sha_ende(z->m->ctx, z->sha, egal);
    z->n--;
    weg(z->m, z->d[z->n].name);
    z->offen = 0;
    return 0;
}

int fm_7z_datei_ende(fm_7z_t *z, uint8_t sha[32], uint64_t *groesse)
{
    if (z->fehler || !z->offen) return -1;
    z->m->sha_ende(z->m->ctx, z->sha, sha);
    z->d[z->n - 1].groesse = z->dgr;
    z->d[z->n - 1].crc = z->crc;
    *groesse = z->dgr;
    z->offen = 0;
    return 0;
}

int fm_7z_ende(fm_7z_t *z, uint8_t kopf[32], uint64_t *gesamt)
{
    if (z->fehler || z->offen || !z->strom_an) return -1;
    const fm_7z_mittel_t *m = z->m;
    if (strom_ende(z)) return z->fehler = -1;
    uint64_t haupt_roh = z->roh, haupt_gep = z->gepackt, haupt_pack = z->chiffre;
    uint8_t haupt_iv[16];
    memcpy(haupt_iv, z->iv0, 16);

    /* Klartextkopf */
    buf_t h = { 0 };
    size_t voll = 0, leer = 0, namen = 1;
    for (size_t i = 0; i < z->n; i++) {
        if (z->d[i].groesse) voll++;
        else leer++;
        namen += z->d[i].len16;
    }
    b_byte(m, &h, 0x01);   /* kHeader */
    b_byte(m, &h, 0x04);   /* kMainStreamsInfo */
    strom_info(m, &h, 0, haupt_pack, z->kopie, z->ohne_aes ? NULL : haupt_iv, haupt_roh, haupt_gep, 0, 0);
    b_byte(m, &h, 0x08);   /* kSubStreamsInfo */
    b_byte(m, &h, 0x0D);
    b_zahl(m, &h, voll);
    if (voll > 1) {
        b_byte(m, &h, 0x09);
        size_t k = 0;
        for (size_t i = 0; i < z->n; i++) if (z->d[i].groesse && ++k < voll) b_zahl(m, &h, z->d[i].groesse);
    }
    b_byte(m, &h, 0x0A);
    b_byte(m, &h, 1);
    for (size_t i = 0; i < z->n; i++) if (z->d[i].groesse) b_u32(m, &h, z->d[i].crc);
    b_byte(m, &h, 0x00);   /* Ende SubStreamsInfo */
    b_byte(m, &h, 0x00);   /* Ende MainStreamsInfo */
    b_byte(m, &h, 0x05);   /* kFilesInfo */
    b_zahl(m, &h, z->n);
    if (leer) {
        b_byte(m, &h, 0x0E);
        b_zahl(m, &h, (z->n + 7) / 8);
        bits(m, &h, z->d, z->n, 0);
        b_byte(m, &h, 0x0F);
        b_zahl(m, &h, (leer + 7) / 8);
        bits(m, &h, z->d, z->n, 1);
    }
    b_byte(m, &h, 0x11);   /* kName */
    b_zahl(m, &h, namen);
    b_byte(m, &h, 0x00);   /* nicht extern */
    for (size_t i = 0; i < z->n; i++) {
        uint8_t tmp[1024];
        size_t l = fm_utf16le(z->d[i].name, tmp, sizeof tmp - 2);
        tmp[l] = tmp[l + 1] = 0;
        b_put(m, &h, tmp, l + 2);
    }
    b_byte(m, &h, 0x00);   /* Ende FilesInfo */
    b_byte(m, &h, 0x00);   /* Ende Header */
    if (h.fehler) { weg(m, h.p); return z->fehler = -1; }

    const uint8_t sig[8] = { '7', 'z', 0xBC, 0xAF, 0x27, 0x1C, 0, 4 };
    uint64_t off, len;
    uint32_t e_crc;
    if (z->ohne_aes) {
        /* Ohne AES: der Kopf unverschluesselt und ungepackt hinter den Daten */
        if (z->aus(z->aus_ctx, h.p, h.n)) { weg(m, h.p); return z->fehler = -1; }
        off = haupt_pack;
        len = h.n;
        e_crc = fm_crc32(0, h.p, h.n);
        weg(m, h.p);
        goto startkopf;
    }

    /* Kopf durch dieselbe Kette, eigener IV */
    uint32_t h_crc = fm_crc32(0, h.p, h.n);
    if (strom_beginn(z) || strom_daten(z, h.p, h.n) || strom_ende(z)) { weg(m, h.p); return z->fehler = -1; }
    uint64_t kopf_roh = h.n, kopf_gep = z->gepackt, kopf_pack = z->chiffre;
    weg(m, h.p);

    buf_t e = { 0 };
    b_byte(m, &e, 0x17);   /* kEncodedHeader */
    strom_info(m, &e, haupt_pack, kopf_pack, z->kopie, z->iv0, kopf_roh, kopf_gep, 1, h_crc);
    b_byte(m, &e, 0x00);
    if (e.fehler || z->aus(z->aus_ctx, e.p, e.n)) { weg(m, e.p); return z->fehler = -1; }

    off = haupt_pack + kopf_pack;
    len = e.n;
    e_crc = fm_crc32(0, e.p, e.n);
    weg(m, e.p);
startkopf:
    memcpy(kopf, sig, 8);
    for (int i = 0; i < 8; i++) {
        kopf[12 + i] = (uint8_t)(off >> (8 * i));
        kopf[20 + i] = (uint8_t)(len >> (8 * i));
    }
    for (int i = 0; i < 4; i++) kopf[28 + i] = (uint8_t)(e_crc >> (8 * i));
    uint32_t s_crc = fm_crc32(0, kopf + 12, 20);
    for (int i = 0; i < 4; i++) kopf[8 + i] = (uint8_t)(s_crc >> (8 * i));
    *gesamt = 32 + off + len;
    return 0;
}

void fm_7z_frei(fm_7z_t *z)
{
    if (!z) return;
    const fm_7z_mittel_t *m = z->m;
    for (size_t i = 0; i < z->n; i++) weg(m, z->d[i].name);
    weg(m, z->d);
    memset(z->key, 0, sizeof z->key);
    weg(m, z);
}
