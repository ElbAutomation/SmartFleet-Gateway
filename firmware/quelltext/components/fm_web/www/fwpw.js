/* Fernwartungs-Passwort (Spec 2026-10-09-esp32-p4a-tresor, 5.6): Vorschlag
   aus sechs Woertern (wie FM::TunnelPw) und Staerkepruefung mit zxcvbn,
   Schwelle 45 Bit. Die Staerke prueft nur der Browser; das Geraet prueft die
   Laenge. Ohne DOM, geprueft in tests/js/gateway-passwort.mjs.
   Erwartet window.FMVaultWortliste (wortliste.js) und window.FMZxcvbn
   (zxcvbn.js, erst beim Oeffnen des Abschnitts geladen). */
(function (global) {
  'use strict';
  var SCHWELLE_BIT = 45, WOERTER = 6, MIN = 10, MAX = 128;
  var LOG2_10 = Math.log(10) / Math.log(2);

  /* gleichverteilt ohne Modulo-Verzerrung; getRandomValues gibt es auch
     ueber einfaches HTTP (crypto.subtle nicht) */
  function zufallsindex(n) {
    var grenze = Math.floor(4294967296 / n) * n, p = new Uint32Array(1);
    for (;;) { global.crypto.getRandomValues(p); if (p[0] < grenze) return p[0] % n; }
  }

  function vorschlag(liste) {
    var wl = liste || global.FMVaultWortliste;
    if (!wl || !wl.length) throw new Error('wortliste');
    var w = [];
    for (var i = 0; i < WOERTER; i++) w.push(wl[zufallsindex(wl.length)]);
    return w.join('-');
  }

  /* fehlt zxcvbn oder liefert Unbrauchbares: abgelehnt, nicht angenommen */
  function staerke(pw, zx) {
    var z = zx !== undefined ? zx : global.FMZxcvbn, r;
    if (!z || typeof z.bewerten !== 'function') return { ok: false, grund: 'fehlt', bits: 0 };
    try { r = z.bewerten(String(pw)); } catch (e) { return { ok: false, grund: 'fehlt', bits: 0 }; }
    if (!r || typeof r.guessesLog10 !== 'number' || !isFinite(r.guessesLog10)) return { ok: false, grund: 'fehlt', bits: 0 };
    var bits = r.guessesLog10 * LOG2_10;
    return { ok: bits >= SCHWELLE_BIT, grund: bits >= SCHWELLE_BIT ? '' : 'schwach', bits: bits };
  }

  /* Balken: Anteil bis 80 Bit, stark ab der Schwelle, mittel ab 30 Bit */
  function stufe(bits) {
    return { anteil: Math.min(100, Math.round(bits / 80 * 100)), stufe: bits >= SCHWELLE_BIT ? 'stark' : bits >= 30 ? 'mittel' : 'schwach' };
  }

  function laengeOk(pw) {
    var n = new TextEncoder().encode(String(pw)).length;
    return n >= MIN && n <= MAX;
  }

  var api = { vorschlag: vorschlag, staerke: staerke, stufe: stufe, laengeOk: laengeOk, SCHWELLE_BIT: SCHWELLE_BIT };
  global.FMGwPw = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
