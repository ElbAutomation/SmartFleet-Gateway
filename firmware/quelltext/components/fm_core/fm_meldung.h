/* Meldung mit Code und Werten, wie FM::Meldung im Plugin (Server:
 * FM\Meldungstext). Der Server zeigt eine Meldung oder Auftragsrueckmeldung
 * in der Sprache des Betrachters, wenn sie einen Code traegt
 * (lang/<sprache>.ini, "meldung.<code>", Platzhalter {1} {2} ...). Ein Wert
 * ist eine Zahl, ein Text oder selbst wieder eine Meldung.
 *
 * Eine Meldung ist ein cJSON-Objekt {code, args}; fm_m_text() setzt den
 * deutschen Satz aus dem Katalog zusammen - er geht als msg mit und ist
 * Rueckfall und Schluessel beim Server. tests/perl/t_105_meldung.t prueft,
 * dass jeder Code hier wortgleich in server/lang/de.ini steht und in en.ini
 * uebersetzt ist. */
#ifndef FM_MELDUNG_H
#define FM_MELDUNG_H
#include <stddef.h>
#include "cJSON.h"

#define FM_MELDUNG_KATALOG(X) \
    X(ms, "Miniserver {1}: {2}") \
    X(nicht_hochgeladen_grund, "nicht hochgeladen - {1}") \
    X(grund_anderes_gateway, "der Miniserver wird von einem anderen Gateway übertragen") \
    X(grund_speicher_voll, "Speicherplatz des Standorts erschöpft") \
    X(grund_speicher_voll_stueck, "Speicherplatz des Standorts erschöpft (nach Stück {1})") \
    X(grund_uebertragung_stueck, "Übertragung fehlgeschlagen (Stück {1}, HTTP {2})") \
    X(grund_abschluss_abgelehnt, "Abschluss abgelehnt (HTTP {1})") \
    X(grund_keine_datei_holbar, "keine einzige Datei holbar") \
    X(grund_kein_ms_passwort, "kein Miniserver-Passwort hinterlegt - Verschlüsselung nicht möglich") \
    X(backup_kein_tresor, "Kein Passwort Tresor eingerichtet - keine Backups") \
    X(grund_kein_tresor, "beim Server ist kein Passwort Tresor eingerichtet") \
    X(grund_tresor_ungueltig, "Schlüssel des Passwort Tresors unbrauchbar") \
    X(fw_kein_speicher, "kein Backup - zu wenig Speicher {1} ({2} Dateien, PSRAM frei {3} KB, größter Block {4} KB)") \
    X(fw_wenig_speicher, "zu wenig Speicher {1}") \
    X(fw_fuer_puffer, "für die Puffer des Laufs") \
    X(fw_fuer_archiv, "für das Archiv") \
    X(fw_fuer_verbindung, "für die Verbindung zum Miniserver") \
    X(fw_fuer_listen_fp, "für den Listen-Fingerabdruck") \
    X(fw_fuer_kopfangaben, "für die Kopfangaben") \
    X(fw_fuer_upload, "für den Upload") \
    X(fw_fuer_projektstand, "für den Projektstand") \
    X(fw_ms_passwort_unbrauchbar, "Miniserver-Passwort unbrauchbar") \
    X(fw_lesen_abgebrochen, "Lesen am Miniserver abgebrochen") \
    X(fw_lesen_abgebrochen_bei, "Lesen abgebrochen: {1} (HTTP {2}, {3} von {4} Byte)") \
    X(fw_archiv_nicht_abschliessbar, "Archiv nicht abschließbar ({1} Dateien, PSRAM frei {2} KB, größter Block {3} KB)") \
    X(fw_archiv_nicht_schreibbar, "Archiv nicht schreibbar bei {1} ({2} Dateien, PSRAM frei {3} KB)") \
    X(fw_puffer_grosse_datei, "zu wenig Speicher für eine große Datei ({1} KB im Puffer)") \
    X(fw_speicher_dateiliste, "zu wenig Speicher für die Dateiliste ({1} Dateien, PSRAM frei {2} KB)") \
    X(fw_auflisten_http, "Auflisten fehlgeschlagen: {1} (HTTP {2})") \
    X(fw_ms_weg, "Miniserver nicht mehr erreichbar (bei {1})") \
    X(fw_abschluss_unklar_backup, "Abschluss unklar - Antwort verloren, das Backup ist vermutlich gespeichert") \
    X(fw_abschluss_unklar_projekt, "Abschluss unklar - Antwort verloren, die Projektdatei ist vermutlich gespeichert") \
    X(fw_backup_bekannt, "Backup erfolgreich hochgeladen (unverändert, bereits bekannt)") \
    X(fw_backup_erfolgreich, "Backup erfolgreich hochgeladen ({1} Dateien, {2} KB)") \
    X(fw_nicht_gesichert, "{1} von {2} Dateien nicht gesichert") \
    X(fw_nicht_gesichert_1, "{1} von {2} Dateien nicht gesichert: {3} ({4})") \
    X(fw_nicht_gesichert_1_mehr, "{1} von {2} Dateien nicht gesichert: {3} ({4}) und {5} weitere") \
    X(fw_nicht_gesichert_2, "{1} von {2} Dateien nicht gesichert: {3} ({4}), {5} ({6})") \
    X(fw_nicht_gesichert_2_mehr, "{1} von {2} Dateien nicht gesichert: {3} ({4}), {5} ({6}) und {7} weitere") \
    X(grund_datei_http, "HTTP {1}") \
    X(grund_datei_keine_antwort, "keine Antwort") \
    X(grund_datei_pfad_zu_lang, "Pfad zu lang") \
    X(grund_datei_archiv, "Archiv-Eintrag nicht anlegbar") \
    X(fw_keine_dateien_gefunden, "keine Dateien gefunden") \
    X(fw_nicht_gekoppelt, "nicht gekoppelt oder zu wenig Speicher") \
    X(fw_server_nicht_erreichbar, "Server nicht erreichbar") \
    X(fw_server_andere_stelle, "Server steht an einer anderen Stelle") \
    X(fw_nicht_hochgeladen_http, "nicht hochgeladen - {1} (HTTP {2})") \
    X(fw_fehler, "Fehler") \
    X(fw_prog_leer, "Programmdatei nicht lesbar - leer") \
    X(fw_prog_name_lang, "Programmdatei nicht lesbar - Name zu lang") \
    X(fw_prog_nicht_lesbar, "Programmdatei nicht lesbar - {1}") \
    X(fw_entpacken_speicher, "zu wenig Speicher zum Entpacken (PSRAM frei {1} KB)") \
    X(fw_prog_kein_platz, "Zu wenig zusammenhängender Speicher für die Programmdatei (benötigt {1} KB, größter freier Block {2} KB)") \
    X(fw_prog_wenig_speicher, "Zu wenig freier Speicher für die Programmdatei (benötigt {1} KB, frei {2} KB)") \
    X(fw_prog_nicht_holbar, "Programmdatei nicht holbar (HTTP {1}, {2} von {3} Byte)") \
    X(fw_prog_version, "Programmversion nicht lesbar") \
    X(fw_prog_geaendert, "Programmdatei hat sich während der Übertragung geändert") \
    X(fw_stueck_zu_gross, "Stück zu groß") \
    X(fw_stueck_http, "Stück {1}, HTTP {2}") \
    X(projekt_verzeichnis, "Programmverzeichnis nicht auflistbar") \
    X(projekt_kein_stand, "kein Programmstand gefunden") \
    X(projekt_uebertragung, "Übertragung fehlgeschlagen - {1}") \
    X(projekt_aktualisiert, "Programm aktualisiert") \
    X(chart_nicht_lesbar, "{1} Chart-Werte nicht lesbar") \
    X(chart_zeitbudget, "Zeitbudget erreicht, Chart-Werte unvollständig") \
    X(fw_update_wird_installiert, "Firmware {1} wird installiert") \
    X(fw_update_wird_installiert_datei, "Firmware {1} wird installiert (Datei)") \
    X(fw_update_aktuell, "Firmware {1} ist aktuell") \
    X(fw_update_gescheitert, "Firmware-Update auf {1} gescheitert: {2}") \
    X(fw_paket_abgelehnt, "Firmwarepaket abgelehnt: {1}") \
    X(fw_zurueckgerollt, "Firmware {1} zurückgerollt, {2} läuft wieder") \
    X(fw_installiert, "Firmware {1} installiert") \
    X(fw_upd_download, "Download fehlgeschlagen") \
    X(fw_upd_speicher, "zu wenig Speicher") \
    X(fw_upd_bootpartition, "Startpartition nicht setzbar") \
    X(fw_upd_flash, "Schreiben in den Flash fehlgeschlagen") \
    X(fw_upd_groesse, "Größe stimmt nicht") \
    X(fw_upd_hash, "Prüfsumme stimmt nicht") \
    X(fw_upd_image, "Image ungültig") \
    X(fw_upd_partition, "keine Update-Partition") \
    X(fw_upd_paket_signatur, "Signatur des Pakets ungültig") \
    X(fw_upd_paket_chip, "Paket für einen anderen Chip") \
    X(fw_upd_paket_form, "Paket ungültig") \
    X(fw_liste_signatur, "Signatur der Versionsliste ungültig") \
    X(fw_liste_form, "Versionsliste ungültig") \
    X(fw_liste_gross, "Versionsliste zu groß") \
    X(fw_liste_netz, "Versionsliste nicht erreichbar") \
    X(fw_neustart_absturz, "Neustart nach einem Absturz") \
    X(fw_neustart_iwdt, "Neustart durch den Interrupt-Watchdog") \
    X(fw_neustart_twdt, "Neustart durch den Task-Watchdog") \
    X(fw_neustart_wdt, "Neustart durch einen Watchdog") \
    X(fw_neustart_unterspannung, "Neustart nach Unterspannung") \
    X(fw_absturz_details, "{1}: {2} auf Kern {3} (Task {4}) bei {5}, Backtrace{6}") \
    X(fw_art_debug, "Debug-Ausnahme") \
    X(fw_art_iwdt, "Interrupt-Watchdog") \
    X(fw_art_twdt, "Task-Watchdog") \
    X(fw_art_abort, "abort()") \
    X(fw_art_ausnahme, "Ausnahme") \
    X(fw_art_nr, "Art {1}") \
    X(fw_waechter_neustart, "Neustart durch Verbindungswächter (15 min ohne Antwort von Server und Miniserver)") \
    X(fw_netz_uebernommen, "Neue Netzeinstellungen übernommen (erste Antwort nach {1} s)") \
    X(fw_netz_verworfen, "Neue Netzeinstellungen verworfen: 5 Minuten ohne Antwort von Server und Miniserver, bisherige Einstellungen wiederhergestellt") \
    X(tresor_abgelehnt, "Der Tresorschlüssel des Servers wurde abgelehnt.") \
    X(tresor_pin_defekt, "Die lokale Tresor-Pinndatei ist unlesbar - es wird nichts gesendet.") \
    X(job_pong, "Antwort erhalten") \
    X(job_unbekannt, "Das Gateway kennt diesen Auftrag nicht") \
    X(job_backup_gestartet, "Backup gestartet") \
    X(job_backup_eingereiht, "Eingereiht - wartet auf das laufende Backup") \
    X(job_backup_schon, "Läuft bereits oder wartet schon") \
    X(job_ms_nicht_eingerichtet, "Miniserver nicht eingerichtet") \
    X(job_projekt_neu, "Projektdatei wird beim nächsten Lauf neu abgerufen") \
    X(job_tresor_aus, "Übermittlung an den Tresor ist auf dem Gateway nicht aktiviert") \
    X(job_tresor_neu, "Neuer Tresor: Schlüssel wird übernommen, Passwörter werden neu übertragen") \
    X(job_tresor_erneut, "Passwörter werden neu übertragen") \
    X(job_fw_version_ungueltig, "Zielversion ungültig") \
    X(job_fw_angenommen, "Angenommen")

/* Meldung mit n Werten; jeder Wert ist ein cJSON (fm_mz, fm_mt oder fm_m),
 * NULL wird zu "". Die Werte gehen in die Meldung ueber. */
cJSON *fm_m(const char *code, int n, ...);
cJSON *fm_mz(double v);           /* Zahl */
cJSON *fm_mt(const char *s);      /* Text */

/* Deutsche Vorlage zu einem Code, NULL wenn unbekannt. */
const char *fm_m_vorlage(const char *code);

/* Deutscher Satz nach out (immer abgeschlossen, an einer UTF-8-Grenze
 * gekuerzt); Laenge in Bytes. Unbekannter Code: der Code selbst. */
size_t fm_m_text(const cJSON *m, char *out, size_t cap);

#endif
