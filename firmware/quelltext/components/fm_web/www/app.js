'use strict';
/* Einrichtungsseite des SmartFleet-Clients, Variante A (Schritte).
 * Geheime Felder ueber das Einrichtungs-WLAN gehen nur als nacl.box auf den
 * Schluessel des Geraets hinaus (Spec P1a 4.1). Sprache nach Browser. */

const TEXT = {
  de: {
    laden: 'Lade …', keine_verbindung: 'Keine Verbindung zum Gerät.',
    chip_ap: 'Einrichtungs-WLAN', chip_ok: 'Verbunden', chip_dev: 'Entwicklungs-Build',
    schritt_netz: 'Netz', schritt_gateway: 'Gateway', schritt_ms: 'Miniserver',
    netz_info: 'Netz', verbindung_l: 'Verbindung', signal: 'Signal',
    netz_hinweis: 'Zum Ändern des Netzes den Taster am Gateway 3 Sekunden drücken und loslassen. Das Einrichtungs-WLAN öffnet sich dann für 15 Minuten.',
    netz_titel: 'Wie soll der Client ins Netz?', netz_unter: 'Wählen Sie das Netz, über das der Client den SmartFleet-Server erreicht. Alles Weitere richten Sie danach im eigenen Netz ein.',
    netz_aendern: 'Netz ändern', netz_aendern_unter: 'Zum Ändern des Netzes ist das Admin-Passwort nötig.',
    wlan: 'WLAN', lan: 'LAN-Kabel', suche: 'Suche Netze …', nicht_dabei: 'Netz nicht dabei?', erneut_suchen: 'Erneut suchen', nur24: 'Der ESP32 nutzt nur 2,4 GHz.',
    wlan_name: 'WLAN-Name', passwort_fuer: 'Passwort für „{0}"', wlan_pw: 'WLAN-Passwort',
    dhcp: 'Adresse automatisch beziehen (DHCP)', ip: 'IP-Adresse', maske: 'Subnetzmaske', gateway: 'Gateway', dns: 'DNS-Server',
    testen: 'Verbindung testen', erneut_testen: 'Erneut testen',
    test_titel: 'Verbindung wird getestet', test_mit: 'Verbinde mit „{0}" …', test_lan: 'Verbinde über LAN …', test_hinweis: 'Das Einrichtungs-WLAN bleibt dabei an. Fällt die Verbindung kurz weg, verbindet sich Ihr Gerät meist von selbst wieder.',
    ok_titel: 'Verbindung steht.', ok_unter: 'Der Client hat im eigenen Netz eine Adresse bekommen.',
    adresse_titel: 'Notieren Sie die neue Adresse', adresse_unter: 'Nach dem Neustart ist das Einrichtungs-WLAN aus. Verbinden Sie Ihr Gerät wieder mit Ihrem eigenen Netz und öffnen Sie eine dieser Adressen.',
    netz: 'Netz', adresse: 'Adresse', name: 'Name', zurueck: 'Zurück', uebernehmen: 'Übernehmen und neu starten',
    gespeichert_neustart: 'Gespeichert. Der Client startet neu. Verbinden Sie Ihr Gerät wieder mit Ihrem eigenen Netz.', neustart_titel: 'Das Gateway startet neu',
    admin_titel: 'Admin-Passwort festlegen', admin_unter: 'Es schützt diese Seite. Ohne das Passwort kann niemand Einstellungen ändern, auch nicht über das Einrichtungs-WLAN.',
    neues_pw: 'Neues Passwort', pw_wdh: 'Passwort wiederholen', min10: 'Mindestens 10 Zeichen.', speichern: 'Speichern', pw_ungleich: 'Die beiden Eingaben stimmen nicht überein.',
    anmelden_titel: 'Anmelden', admin_pw: 'Admin-Passwort', anmelden: 'Anmelden', abmelden: 'Abmelden',
    gesperrt_s: 'Zu viele Fehlversuche. Anmelden ist in {0} s wieder möglich.',
    ap_offen_s: 'Einrichtungs-WLAN offen, schließt in {0}. Der Client arbeitet währenddessen weiter.',
    ap_offen_anmelden: 'Einrichtungs-WLAN offen. Zum Ändern des Netzes bitte anmelden.',
    geraet_titel: 'Gateway', geraetename: 'Name des Gateways', geraet_hilfe: 'Erscheint in der Partner-UI in der Spalte „Gerät".', gespeichert: 'Gespeichert.',
    koppeln_titel: 'Mit dem Server koppeln', koppeln_unter: 'Den Bereitstellungscode erzeugen Sie in der Partner-UI unter Einstellungen.',
    koppeln_schon: 'Gekoppelt als Standort „{0}". Ein neuer Code ersetzt die Kopplung; der alte Standort bleibt auf dem Server bestehen.',
    code: 'Bereitstellungscode', koppeln: 'Koppeln', neu_koppeln: 'Neu koppeln', koppelt: 'Prüft den Server und koppelt …',
    gekoppelt_als: 'Gekoppelt. Der Client ist als Standort „{0}" angemeldet{1}.', bei: ' bei {0}',
    ms_titel: 'Miniserver', ms_unter: 'Bis zu 8 Miniserver im lokalen Netz. Zugangsdaten bleiben auf diesem Gerät.',
    ms_keiner: 'Noch kein Miniserver eingetragen.', ms_neu: '+ Miniserver hinzufügen', ms_bearbeiten: 'Miniserver {0} bearbeiten', ms_neu_titel: 'Miniserver hinzufügen',
    ms_name: 'Name', http_port: 'HTTP-Port', https_port: 'HTTPS-Port', verbindung: 'Verbindung', https_empf: 'HTTPS (empfohlen)',
    benutzer: 'Benutzer', passwort: 'Passwort', unveraendert: 'unverändert', ms_hilfe: 'Nur private Adressen (192.168.x.x, 10.x.x.x, 172.16–31.x.x). Das Passwort wird nie angezeigt.',
    entfernen: 'Entfernen', abbrechen: 'Abbrechen', ms_bearbeiten_btn: 'Bearbeiten',
    ms_ok: 'Verbunden. Firmware {0}. Der Benutzer hat Admin-Rechte.', ms_kein_admin: 'Verbunden. Firmware {0}. Der Benutzer hat keine Admin-Rechte.', ms_umleitung: 'Der Miniserver leitet auf HTTPS um. Er antwortet über HTTP nur mit einer Weiterleitung. Stellen Sie die Verbindung auf HTTPS um.',
    ms_401: 'Benutzer oder Passwort falsch.', ms_weg: 'Miniserver nicht erreichbar.', ms_http: 'Antwort HTTP {0}.', ms_gespeichert: 'Als Miniserver {0} gespeichert.',
    status_titel: 'Status', server: 'Server', standort: 'Standort', firmware: 'Firmware', verfuegbar: 'Neue Version', letztes_update: 'Letztes Update', upd_aktuell: 'aktuell', upd_neustart: 'installiert, startet neu', upd_installiert: 'installiert', upd_zurueckgerollt: 'zurückgerollt', upd_liste_signatur: 'Signatur der Versionsliste ungültig', upd_liste_form: 'Versionsliste ungültig', upd_liste_netz: 'Versionsliste nicht erreichbar', upd_liste_gross: 'Versionsliste zu groß', upd_partition: 'keine freie Partition', upd_speicher: 'kein Speicher', upd_download: 'Download abgebrochen', upd_groesse: 'Größe stimmt nicht', upd_flash: 'Schreibfehler', upd_hash: 'Prüfsumme stimmt nicht', upd_image: 'Image ungültig', upd_bootpartition: 'Umschalten gescheitert', upd_paket_signatur: 'Signatur ungültig', upd_paket_form: 'kein gültiges Paket', upd_paket_chip: 'Paket für einen anderen Chip', upd_upload: 'Übertragung abgebrochen', upd_update_laeuft: 'es läuft bereits ein Update', nicht_gekoppelt: 'nicht gekoppelt', verbunden: 'verbunden', getrennt: 'getrennt',
    einstellungen: 'Einstellungen',
    fwu_titel: 'Firmware', fwu_unter: 'Neue Versionen kommen signiert vom SmartFleet-Server. Das Gateway prüft Signatur und Prüfsumme und startet danach neu.',
    installiert: 'Installiert', keine_neuere: 'keine neuere', fwu_knopf: 'Update installieren', fwu_suchen: 'Nach Update suchen', fwu_prueft: 'wird geprüft …', fwu_such_fehler: 'Nachsehen gescheitert: {0}.', fwu_taeglich: 'Das Gateway sieht einmal am Tag nach.',
    fwu_frage: 'Firmware {0} jetzt installieren?',
    fwu_frage_text: 'Das Gateway lädt die Firmware vom Server, prüft sie und startet neu. Meldet sich die neue Firmware nicht beim Server, kehrt es von selbst zur bisherigen zurück.',
    fwu_frage_fern: ' <b>Die Fernwartung endet mit dem Neustart</b>; danach in der Partner-UI neu öffnen.', fwu_installieren: 'Installieren und neu starten',
    fwu_sucht: 'Suche nach neuer Firmware …', fwu_laedt: 'Firmware {0} wird geladen …', fwu_kb: '{0} von {1} KB', fwu_danach: 'Danach prüft das Gateway die Prüfsumme und startet neu.',
    fwu_neustart: 'Firmware {0} ist installiert. Das Gateway startet neu …', fwu_wieder: 'Die Seite verbindet sich danach von selbst wieder.',
    fwu_fern_ende: 'Die Fernwartung ist damit beendet. Nach dem Neustart lässt sie sich in der Partner-UI neu öffnen.',
    fwu_ausstehend: 'Firmware {0} meldet sich gerade zum ersten Mal beim Server. Erst danach ist ein weiteres Update möglich.',
    fwu_ist_aktuell: 'Firmware {0} ist aktuell.', fwu_gescheitert: 'Update gescheitert: {0}. Die laufende Firmware bleibt.', fwu_laeuft_jetzt: 'Firmware {0} läuft.',
    sfw_titel: 'Firmware-Datei einspielen', sfw_unter: 'Signiertes Firmwarepaket (.sfw) aus dem Download-Bereich, etwa für eine bestimmte oder ältere Version. Andere Dateien lehnt das Gateway ab.',
    sfw_feld: 'Firmwarepaket', sfw_knopf: 'Datei einspielen', sfw_datei: 'Datei', sfw_chip: 'Chip', sfw_groesse: 'Größe', sfw_erstellt: 'Erstellt', sfw_roh: 'Entwicklungs-Image ohne Signatur',
    sfw_frage: 'Firmware {0} einspielen?', sfw_frage_roh: 'Entwicklungs-Image einspielen?',
    sfw_frage_text: 'Das Gateway prüft Signatur und Prüfsumme des Pakets, spielt es ein und startet neu. Meldet sich die neue Firmware nicht beim Server, kehrt es von selbst zur bisherigen zurück.',
    sfw_frage_server: 'Die Datei geht zuerst an den Server, das Gateway holt sie dort ab. ', sfw_einspielen: 'Einspielen und neu starten',
    sfw_aelter: 'Diese Version ist älter als die installierte ({0}).', sfw_falsch: 'Die Datei ist kein SmartFleet-Firmwarepaket.', sfw_chip_falsch: 'Das Paket ist für einen anderen Chip ({0}).',
    sfw_uebertragen: 'Firmware {0} wird übertragen …', sfw_an_gw: '{0} von {1} KB an das Gateway', sfw_offen: 'Das Gateway prüft die Signatur vor dem Schreiben und die Prüfsumme danach. Bitte die Seite offen lassen.',
    sfw_zum_server: '{0} von {1} KB zum Server', sfw_beim_server: 'beim Server', sfw_holt: 'Gateway holt die Datei ab', sfw_holt_kb: 'Gateway holt die Datei ab: {0} von {1} KB',
    sfw_tab_offen: 'Bitte den Tab offen lassen, bis die Datei beim Server ist.', sfw_eingespielt: 'Firmware {0} ist eingespielt. Das Gateway startet neu …',
    fuss_ap: 'Einrichtungs-WLAN {0} · Passwort laut Handbuch', fuss_reset: 'Werksreset: Taster 20 Sekunden halten',
    arbeit_anmelden: 'Passwort wird geprüft …', arbeit_admin: 'Wird gespeichert …', arbeit_koppeln: 'Kopple mit dem Server …',
    arbeit_geraet: 'Wird gespeichert …', arbeit_uebernehmen: 'Wird gespeichert …', arbeit_abmelden: 'Melde ab …',
    arbeit_ms_test: 'Teste die Verbindung …', arbeit_ms_speichern: 'Wird gespeichert …', arbeit_ms_loeschen: 'Wird entfernt …', arbeit_fwu_ja: 'Wird gestartet …', arbeit_sfw_ja: 'Wird übertragen …',
    schritt_sicher: 'Sicherheit',
    tr_titel: 'Passwort-Tresor', tr_unter: 'Legt fest, ob dieses Gateway Passwörter verschlüsselt an den Tresor des Standorts übertragen darf.',
    tr_uebertragung: 'Übertragung', tr_nicht_aktiv: 'nicht aktiv', tr_aktiv: 'aktiv', tr_aktiv_seit: 'aktiv seit {0}',
    tr_server: 'Tresor des Servers', tr_wird_uebernommen: 'wird beim nächsten Kontakt übernommen', tr_abgelehnt: 'Schlüssel abgelehnt', tr_defekt: 'gespeicherter Schlüssel unlesbar',
    tr_uebertragen: 'Übertragen', tr_alle: 'alle Passwörter', tr_warten: '{0} Einträge warten', tr_wartet1: '1 Eintrag wartet',
    tr_info_wartet: 'Der Schlüssel des Tresors wird beim nächsten Kontakt mit dem Server übernommen, meist innerhalb einer Minute. Danach gehen die Passwörter hinaus.',
    tr_info_abgelehnt: 'Der Server meldet einen anderen Tresorschlüssel als den, den sich das Gateway gemerkt hat. Bis zur Klärung wird nichts übertragen. Wurde der Tresor auf dem Server neu angelegt, setzen Sie den Tresorschlüssel hier zurück.',
    tr_info_defekt: 'Der gespeicherte Tresorschlüssel ist unlesbar. Es wird nichts übertragen, bis Sie ihn zurücksetzen.',
    tr_info_widerruf: 'Die Löschung der Einträge auf dem Server wird beim nächsten Kontakt übertragen.',
    tr_info_ungekoppelt: 'Der Tresor lässt sich erst nutzen, wenn das Gateway mit dem Server gekoppelt ist (Schritt „Gateway“).',
    tr_t1: 'Bei Zustimmung sendet dieses Gateway folgende Passwörter dieses Standorts an den SmartFleet-Server, mit dem es gekoppelt ist:',
    tr_t2: 'die Passwörter der eingetragenen Miniserver – bei jeder Änderung automatisch neu', tr_t3: 'das Fernwartungs-Passwort dieses Gateways, sobald es gesetzt wird',
    tr_t4: 'So funktioniert es:', tr_t5: 'Die Passwörter werden hier auf dem Gateway mit dem öffentlichen Schlüssel des Tresors dieses Standorts verschlüsselt, bevor sie das Gateway verlassen. Auf dem Server liegen ausschließlich verschlüsselte Daten; auch der Server kann sie nicht lesen. Entschlüsseln kann sie nur, wer das Masterpasswort dieses Tresors kennt und für diesen Standort berechtigt ist.',
    tr_t6: 'Bitte beachten:', tr_t7: 'Wer eines dieser Passwörter erlangt, erhält Zugriff auf den jeweiligen Miniserver bzw. dieses Gateway: Einstellungen ändern, Ausgänge schalten, Daten einsehen.',
    tr_t8: 'Das Verfahren ist nach heutigem Stand der Technik so aufgebaut, dass es sicher ist. Vollständige Sicherheit gibt es nicht; sie hängt auch am Masterpasswort und an den Geräten derer, die es kennen.',
    tr_t9a: 'Die Übertragung erfolgt', tr_t9b: 'auf eigenes Risiko', tr_t9c: '. Für diese Funktion wird – soweit gesetzlich zulässig – keine Gewährleistung und keine Haftung übernommen. Zwingende gesetzliche Haftung, etwa bei Vorsatz, bleibt unberührt.',
    tr_t10: 'Widerruf ist jederzeit möglich: Die Übertragung endet, und die Einträge dieses Gateways werden auf dem Server gelöscht. Passwörter, die bereits abgerufen wurden, sind damit nicht ungesehen; im Zweifel müssen sie am Miniserver geändert werden.',
    tr_haken: 'Ich habe den Hinweis gelesen und übernehme das Risiko. Ich stimme der Übertragung zu.',
    tr_zustimmen: 'Zustimmen', tr_widerrufen: 'Widerrufen', tr_reset: 'Tresorschlüssel zurücksetzen',
    tr_w_titel: 'Übertragung wirklich widerrufen?', tr_w_text: 'Die Übertragung endet, und die Einträge dieses Gateways (Miniserver- und Fernwartungs-Passwort) werden auf dem Server gelöscht. Passwörter, die bereits abgerufen wurden, sind damit nicht ungesehen. Zum erneuten Aktivieren ist eine neue Zustimmung nötig.',
    tr_w_ja: 'Ja, widerrufen', tr_r_titel: 'Tresorschlüssel wirklich zurücksetzen?', tr_r_text: 'Das Gateway vergisst den bisher gemerkten Tresorschlüssel des Servers und übernimmt beim nächsten Kontakt den aktuellen. Das ist nur nötig, wenn der Tresor auf dem Server neu angelegt wurde.',
    tr_r_ja: 'Ja, zurücksetzen', tr_m_zustimmung: 'Die Übertragung an den Tresor ist aktiviert.', tr_m_widerruf: 'Die Übertragung wurde widerrufen. Die Einträge dieses Gateways werden auf dem Server gelöscht.',
    tr_m_reset: 'Der Tresorschlüssel wurde zurückgesetzt. Beim nächsten Kontakt übernimmt das Gateway den aktuellen Schlüssel des Servers.',
    fw_titel: 'Fernwartung', fw_unter: 'Ihr Partner braucht das Fernwartungs-Passwort, um eine Fernwartung zu öffnen. Ohne Passwort ist keine Fernwartung möglich.',
    fw_passwort: 'Passwort', fw_vergeben: 'vergeben', fw_nicht_vergeben: 'nicht vergeben', fw_im_tresor: 'Im Tresor', fw_tr_aus: 'keine Zustimmung', fw_tr_uebertragen: 'übertragen', fw_tr_wartet: 'wartet',
    fw_neu: 'Neues Passwort', fw_neu_vergeben: 'Neues Passwort vergeben', fw_vorschlag: 'Neuer Vorschlag', fw_speichern: 'Passwort speichern',
    fw_hilfe_vorschlag: 'Vorschlag aus sechs zufälligen Wörtern. Notieren Sie das Passwort, bevor Sie speichern.',
    fw_hilfe_eigen: 'Eigene Wahl: mehrere zufällige, unzusammenhängende Wörter oder mindestens 20 zufällige Zeichen.',
    fw_stark: 'Sehr schwer zu erraten (rund {0} Bit, nötig sind 45).', fw_schwach: 'Zu leicht zu erraten (rund {0} Bit, nötig sind 45). Wörterbuchwörter, Namen, Jahreszahlen und Muster fallen auch bei vielen Zeichen durch.',
    fw_laenge: 'Das Passwort braucht 10 bis 128 Zeichen.', fw_laedt: 'Passwortprüfung wird geladen …', fw_ladefehler: 'Die Passwortprüfung ließ sich nicht laden. Ohne sie kann kein Passwort gespeichert werden.',
    fw_leitet: 'Schlüssel wird abgeleitet …', fw_dauer: 'Das dauert rund eine halbe Minute. Das Gateway arbeitet währenddessen weiter.',
    fw_ungekoppelt: 'Das Passwort lässt sich erst setzen, wenn das Gateway mit dem Server gekoppelt ist (Schritt „Gateway“).', fw_fehler: 'Das Passwort konnte nicht gespeichert werden.',
    arbeit_tr_zustimmen: 'Wird gespeichert …', arbeit_tr_widerruf: 'Wird widerrufen …', arbeit_tr_reset: 'Wird zurückgesetzt …', arbeit_fw_speichern: 'Wird gespeichert …',
    menue: 'Konfiguration', m_uebersicht: 'Übersicht', m_ms: 'Miniserver', m_netz: 'Netzwerk', m_gateway: 'Gateway', m_sicher: 'Sicherheit',
    m_log: 'Protokoll', m_pruefen: 'Netz prüfen', m_neustart: 'Neustart',
    uebersicht: 'Übersicht', letzter_sync: 'Letzter Sync', laufzeit: 'Laufzeit', ms_erreichbar: '{0} von {1} erreichbar', fernwartung: 'Fernwartung',
    fw_k_kein_pw: 'kein Passwort', fw_k_aus: 'nicht erlaubt', fw_k_an: 'erlaubt', fw_k_offen: 'offen bis {0}', fw_k_dauerhaft: 'offen, ohne festes Ende',
    vor: 'vor {0}', d_s: '{0} s', d_min: '{0} Min.', d_std: '{0} Std. {1} Min.', d_tag: '1 Tag {0} Std.', d_tage: '{0} Tage {1} Std.',
    ms_rf_titel: 'Miniserver {0} „{1}“ entfernen?', ms_rf_text: 'Das Gateway sammelt dann keine Werte und keine Backups mehr von diesem Miniserver. Die Daten auf dem Server bleiben erhalten.',
    fw_erlaubt: 'Fernwartung erlaubt', fw_erlaubt_hilfe: 'Nur solange eingeschaltet, kann Ihr Partner eine Fernwartung öffnen.', fw_erlaubt_ohne_pw: 'Lässt sich erst einschalten, wenn ein Passwort vergeben ist.',
    fw_offen: 'Fernwartung offen seit {0}, endet um {1}. Ausschalten beendet sie sofort.', fw_offen_dauerhaft: 'Fernwartung offen seit {0}, ohne festes Ende. Ausschalten beendet sie sofort.',
    log_titel: 'Protokoll · letzte 8 KB', aktualisieren: 'Aktualisieren', log_leer: 'Das Protokoll ist leer.', arbeit_log: 'Lade …',
    pr_titel: 'Netz prüfen', pruefen: 'Prüfen', erneut_pruefen: 'Erneut prüfen', pr_laeuft: 'Prüfe Server und Miniserver …', pr_dauer: 'Das dauert bis zu einer halben Minute.',
    pr_ziel: 'Ziel', pr_server: 'Server', pr_keine: 'keine Antwort', pr_dns: 'Name nicht aufgelöst', pr_zeit: 'Zeitgrenze erreicht', pr_fehler: 'Die Prüfung hat nicht innerhalb einer Minute geantwortet.',
    ns_titel: 'Neustart', ns_unter: 'Startet das Gateway neu. Einstellungen und Kopplung bleiben erhalten; nach rund 30 Sekunden ist die Seite wieder erreichbar.',
    ns_frage: 'Das Gateway jetzt neu starten?', ns_frage_text: 'Eine laufende Fernwartung oder ein laufendes Backup bricht ab.', ns_ja: 'Neu starten',
    ns_laeuft: 'Das Gateway startet neu. Die Seite lädt sich danach von selbst neu.', arbeit_neustart: 'Starte neu …',
    adm_titel: 'Admin-Passwort', adm_unter: 'Schützt diese Seite. Ändern lässt es sich nur hier, nicht über die Fernwartung.', adm_aendern: 'Admin-Passwort ändern',
    adm_form_unter: 'Gilt sofort. Alle anderen angemeldeten Browser werden abgemeldet.', adm_alt: 'Bisheriges Passwort', adm_wdh: 'Wiederholen',
    adm_hilfe: 'Mindestens 10 Zeichen. Bei vergessenem Passwort hilft nur der Werksreset am Gerät.', adm_falsch: 'Das bisherige Passwort ist falsch.',
    adm_geaendert: 'Das Admin-Passwort ist geändert. Alle anderen Browser wurden abgemeldet.', arbeit_adm_speichern: 'Wird gespeichert …', anzeigen: 'Anzeigen',
    fw_fertig_meldung: 'Das Fernwartungs-Passwort ist gespeichert.', fw_kopie_titel: 'Passwort jetzt kopieren', kopieren: 'Kopieren', kopiert: 'Kopiert', fertig: 'Fertig',
    fw_kopie_hilfe: 'Es wird nur jetzt angezeigt. Ist die Übertragung zum Passwort-Tresor aktiv, findet Ihr Partner es auch dort.',
    fw_rf_titel: 'Die offene Fernwartung wird beendet.', fw_rf_text: 'Sie wurde mit dem bisherigen Passwort geöffnet. Ihr Partner muss sie mit dem neuen Passwort neu starten.',
    fw_rf_ja: 'Speichern und Fernwartung beenden', arbeit_fw_ja: 'Wird gespeichert …',
    nb_titel: 'Netzwerk', nb_bezug: 'Bezug', nb_statisch: 'statisch', nb_router: 'Router', nb_aendern: 'Einstellungen ändern', nb_dhcp: 'Adresse per DHCP beziehen',
    nb_dns_hilfe: 'Ohne DNS-Server fragt das Gateway den Router.', nb_netze: 'Netze in Reichweite', nb_neu_suchen: 'Neu suchen',
    nb_wlan_hilfe: 'Im WLAN bezieht das Gateway seine Adresse per DHCP. Das LAN-Kabel bleibt dann ungenutzt.', nb_uebernehmen: 'Übernehmen …',
    nb_rf_titel: 'Neue Netzeinstellungen übernehmen?', nb_rf_adresse: ' und ist danach unter {0} erreichbar',
    nb_rf_text: 'Das Gateway startet neu{0}. Erreicht es innerhalb von 5 Minuten weder den Server noch einen Miniserver, stellt es die bisherigen Einstellungen wieder her und startet erneut.',
    nb_rf_ja: 'Übernehmen und neu starten', arbeit_nb_uebernehmen: 'Wird gespeichert …',
    nb_warten: 'Das Gateway startet mit den neuen Einstellungen.', nb_warten_text: 'Danach ist diese Seite unter {0} erreichbar. Bleibt es dort stumm, ist es spätestens nach rund 6 Minuten wieder unter der bisherigen Adresse da.',
    nb_zur_adresse: 'Zur neuen Adresse', nb_probe: 'Die neuen Netzeinstellungen laufen auf Probe. Sobald der Server oder ein Miniserver antwortet, bleiben sie.',
    nb_probezeit: 'Probezeit', nb_noch: 'noch {0} min', nb_uebernommen: 'Die neuen Netzeinstellungen sind übernommen. Die erste Antwort kam nach {0} Sekunden.',
    nb_zurueck: 'Die neuen Netzeinstellungen wurden verworfen: Weder der Server noch ein Miniserver war 5 Minuten lang erreichbar. Das Gateway arbeitet wieder mit den bisherigen Einstellungen.',
    nb_feld: 'Bitte prüfen: {0}.', nb_pw_platzhalter: 'unverändert',
    schliessen: 'Meldung schließen',
    fern: 'Fernwartung', fern_uebertragung: 'Wird übertragen …', fern_bis: 'schließt um {0}', fern_dauerhaft: 'bleibt offen', fern_ende: 'Sitzung beenden', arbeit_fern_ende: 'Beende …',
    fern_vor_ort: 'Nur direkt am Gateway änderbar, nicht über die Fernwartung.',
    fern_riegel: 'Ausschalten beendet diese Fernwartung.',
    fern_fw_rf_text: 'Diese Fernwartung wurde mit dem bisherigen Passwort geöffnet und endet, sobald das neue gespeichert ist. Das neue Passwort steht danach zum Kopieren im Tab; damit die Fernwartung neu starten.',
    fern_kopplung: 'Gekoppelt als Standort „{0}“. Eine neue Kopplung ist nur direkt am Gateway möglich.',
    fern_ms_hilfe: 'Das Passwort wird hier im Browser verschlüsselt; nur das Gateway kann es lesen.',
    fern_ns: 'Das Gateway startet neu. Die Fernwartung ist damit beendet.',
    fern_nb: 'Das Gateway startet mit den neuen Einstellungen. Die Fernwartung ist damit beendet; das Ergebnis erscheint in den Meldungen des Standorts.'
  },
  en: {
    laden: 'Loading …', keine_verbindung: 'No connection to the device.',
    chip_ap: 'Setup Wi-Fi', chip_ok: 'Connected', chip_dev: 'Development build',
    schritt_netz: 'Network', schritt_gateway: 'Gateway', schritt_ms: 'Miniservers',
    netz_info: 'Network', verbindung_l: 'Connection', signal: 'Signal',
    netz_hinweis: 'To change the network, press the button on the gateway for 3 seconds and release it. The setup Wi-Fi then opens for 15 minutes.',
    netz_titel: 'How should the client connect?', netz_unter: 'Choose the network through which the client reaches the SmartFleet server. Everything else is set up afterwards in your own network.',
    netz_aendern: 'Change network', netz_aendern_unter: 'Changing the network requires the admin password.',
    wlan: 'Wi-Fi', lan: 'LAN cable', suche: 'Searching for networks …', nicht_dabei: 'Network not listed?', erneut_suchen: 'Search again', nur24: 'The ESP32 only supports 2.4 GHz.',
    wlan_name: 'Wi-Fi name', passwort_fuer: 'Password for “{0}”', wlan_pw: 'Wi-Fi password',
    dhcp: 'Obtain address automatically (DHCP)', ip: 'IP address', maske: 'Subnet mask', gateway: 'Gateway', dns: 'DNS server',
    testen: 'Test connection', erneut_testen: 'Test again',
    test_titel: 'Testing the connection', test_mit: 'Connecting to “{0}” …', test_lan: 'Connecting via LAN …', test_hinweis: 'The setup Wi-Fi stays on. If the connection drops briefly, your device usually reconnects by itself.',
    ok_titel: 'Connected.', ok_unter: 'The client got an address in your own network.',
    adresse_titel: 'Note the new address', adresse_unter: 'After the restart the setup Wi-Fi is off. Reconnect your device to your own network and open one of these addresses.',
    netz: 'Network', adresse: 'Address', name: 'Name', zurueck: 'Back', uebernehmen: 'Save and restart',
    gespeichert_neustart: 'Saved. The client restarts. Reconnect your device to your own network.', neustart_titel: 'The gateway is restarting',
    admin_titel: 'Set the admin password', admin_unter: 'It protects this page. Without it nobody can change settings, not even through the setup Wi-Fi.',
    neues_pw: 'New password', pw_wdh: 'Repeat password', min10: 'At least 10 characters.', speichern: 'Save', pw_ungleich: 'The two entries do not match.',
    anmelden_titel: 'Sign in', admin_pw: 'Admin password', anmelden: 'Sign in', abmelden: 'Sign out',
    gesperrt_s: 'Too many failed attempts. You can sign in again in {0} s.',
    ap_offen_s: 'Setup Wi-Fi open, closes in {0}. The client keeps working meanwhile.',
    ap_offen_anmelden: 'Setup Wi-Fi open. Sign in to change the network.',
    geraet_titel: 'Gateway', geraetename: 'Gateway name', geraet_hilfe: 'Shown in the partner UI in the “Device” column.', gespeichert: 'Saved.',
    koppeln_titel: 'Pair with the server', koppeln_unter: 'You create the provisioning code in the partner UI under Settings.',
    koppeln_schon: 'Paired as site “{0}”. A new code replaces the pairing; the old site stays on the server.',
    code: 'Provisioning code', koppeln: 'Pair', neu_koppeln: 'Pair again', koppelt: 'Checking the server and pairing …',
    gekoppelt_als: 'Paired. The client is registered as site “{0}”{1}.', bei: ' at {0}',
    ms_titel: 'Miniservers', ms_unter: 'Up to 8 Miniservers in the local network. Credentials stay on this device.',
    ms_keiner: 'No Miniserver added yet.', ms_neu: '+ Add Miniserver', ms_bearbeiten: 'Edit Miniserver {0}', ms_neu_titel: 'Add Miniserver',
    ms_name: 'Name', http_port: 'HTTP port', https_port: 'HTTPS port', verbindung: 'Connection', https_empf: 'HTTPS (recommended)',
    benutzer: 'User', passwort: 'Password', unveraendert: 'unchanged', ms_hilfe: 'Private addresses only (192.168.x.x, 10.x.x.x, 172.16–31.x.x). The password is never shown.',
    entfernen: 'Remove', abbrechen: 'Cancel', ms_bearbeiten_btn: 'Edit',
    ms_ok: 'Connected. Firmware {0}. The user has admin rights.', ms_kein_admin: 'Connected. Firmware {0}. The user has no admin rights.', ms_umleitung: 'The Miniserver redirects to HTTPS. Over HTTP it only answers with a redirect. Switch the connection to HTTPS.',
    ms_401: 'User or password is wrong.', ms_weg: 'Miniserver not reachable.', ms_http: 'Answer HTTP {0}.', ms_gespeichert: 'Saved as Miniserver {0}.',
    status_titel: 'Status', server: 'Server', standort: 'Site', firmware: 'Firmware', verfuegbar: 'New version', letztes_update: 'Last update', upd_aktuell: 'up to date', upd_neustart: 'installed, restarting', upd_installiert: 'installed', upd_zurueckgerollt: 'rolled back', upd_liste_signatur: 'Version list signature invalid', upd_liste_form: 'Version list invalid', upd_liste_netz: 'Version list not reachable', upd_liste_gross: 'Version list too large', upd_partition: 'no free partition', upd_speicher: 'out of memory', upd_download: 'download aborted', upd_groesse: 'size mismatch', upd_flash: 'write error', upd_hash: 'checksum mismatch', upd_image: 'image invalid', upd_bootpartition: 'switching failed', upd_paket_signatur: 'signature invalid', upd_paket_form: 'not a valid package', upd_paket_chip: 'package for another chip', upd_upload: 'transfer interrupted', upd_update_laeuft: 'an update is already running', nicht_gekoppelt: 'not paired', verbunden: 'connected', getrennt: 'disconnected',
    einstellungen: 'Settings',
    fwu_titel: 'Firmware', fwu_unter: 'New versions come signed from the SmartFleet server. The gateway checks signature and checksum and restarts afterwards.',
    installiert: 'Installed', keine_neuere: 'no newer', fwu_knopf: 'Install update', fwu_suchen: 'Check for update', fwu_prueft: 'checking …', fwu_such_fehler: 'Check failed: {0}.', fwu_taeglich: 'The gateway checks once a day.',
    fwu_frage: 'Install firmware {0} now?',
    fwu_frage_text: 'The gateway downloads the firmware from the server, checks it and restarts. If the new firmware does not report to the server, it returns to the previous one by itself.',
    fwu_frage_fern: ' <b>Remote maintenance ends with the restart</b>; reopen it in the partner UI afterwards.', fwu_installieren: 'Install and restart',
    fwu_sucht: 'Checking for new firmware …', fwu_laedt: 'Downloading firmware {0} …', fwu_kb: '{0} of {1} KB', fwu_danach: 'The gateway then checks the checksum and restarts.',
    fwu_neustart: 'Firmware {0} is installed. The gateway restarts …', fwu_wieder: 'The page reconnects by itself afterwards.',
    fwu_fern_ende: 'Remote maintenance has ended. After the restart it can be reopened in the partner UI.',
    fwu_ausstehend: 'Firmware {0} is reporting to the server for the first time. Another update is possible after that.',
    fwu_ist_aktuell: 'Firmware {0} is up to date.', fwu_gescheitert: 'Update failed: {0}. The running firmware stays.', fwu_laeuft_jetzt: 'Firmware {0} is running.',
    sfw_titel: 'Install firmware file', sfw_unter: 'Signed firmware package (.sfw) from the download area, for example for a specific or older version. The gateway rejects other files.',
    sfw_feld: 'Firmware package', sfw_knopf: 'Install file', sfw_datei: 'File', sfw_chip: 'Chip', sfw_groesse: 'Size', sfw_erstellt: 'Created', sfw_roh: 'Development image without signature',
    sfw_frage: 'Install firmware {0}?', sfw_frage_roh: 'Install development image?',
    sfw_frage_text: 'The gateway checks signature and checksum of the package, installs it and restarts. If the new firmware does not report to the server, it returns to the previous one by itself.',
    sfw_frage_server: 'The file goes to the server first; the gateway fetches it there. ', sfw_einspielen: 'Install and restart',
    sfw_aelter: 'This version is older than the installed one ({0}).', sfw_falsch: 'The file is not a SmartFleet firmware package.', sfw_chip_falsch: 'The package is for another chip ({0}).',
    sfw_uebertragen: 'Transferring firmware {0} …', sfw_an_gw: '{0} of {1} KB to the gateway', sfw_offen: 'The gateway checks the signature before writing and the checksum afterwards. Please keep the page open.',
    sfw_zum_server: '{0} of {1} KB to the server', sfw_beim_server: 'at the server', sfw_holt: 'Gateway fetches the file', sfw_holt_kb: 'Gateway fetches the file: {0} of {1} KB',
    sfw_tab_offen: 'Please keep the tab open until the file is at the server.', sfw_eingespielt: 'Firmware {0} is installed. The gateway restarts …',
    fuss_ap: 'Setup Wi-Fi {0} · password see manual', fuss_reset: 'Factory reset: hold the button for 20 seconds',
    arbeit_anmelden: 'Checking password …', arbeit_admin: 'Saving …', arbeit_koppeln: 'Pairing with the server …',
    arbeit_geraet: 'Saving …', arbeit_uebernehmen: 'Saving …', arbeit_abmelden: 'Signing out …',
    arbeit_ms_test: 'Testing the connection …', arbeit_ms_speichern: 'Saving …', arbeit_ms_loeschen: 'Removing …', arbeit_fwu_ja: 'Starting …', arbeit_sfw_ja: 'Transferring …',
    schritt_sicher: 'Security',
    tr_titel: 'Password vault', tr_unter: 'Decides whether this gateway may transfer passwords, encrypted, to the vault of this site.',
    tr_uebertragung: 'Transfer', tr_nicht_aktiv: 'not active', tr_aktiv: 'active', tr_aktiv_seit: 'active since {0}',
    tr_server: 'Server vault', tr_wird_uebernommen: 'taken over at the next contact', tr_abgelehnt: 'key rejected', tr_defekt: 'stored key unreadable',
    tr_uebertragen: 'Transferred', tr_alle: 'all passwords', tr_warten: '{0} entries waiting', tr_wartet1: '1 entry waiting',
    tr_info_wartet: 'The vault key is taken over at the next contact with the server, usually within a minute. The passwords are sent after that.',
    tr_info_abgelehnt: 'The server reports a different vault key than the one this gateway remembered. Nothing is transferred until this is resolved. If the vault was recreated on the server, reset the vault key here.',
    tr_info_defekt: 'The stored vault key is unreadable. Nothing is transferred until you reset it.',
    tr_info_widerruf: 'Deleting the entries on the server is transferred at the next contact.',
    tr_info_ungekoppelt: 'The vault can only be used once the gateway is paired with the server (step “Gateway”).',
    tr_t1: 'With your consent, this gateway sends the following passwords of this site to the SmartFleet server it is paired with:',
    tr_t2: 'the passwords of the configured Miniservers – automatically again after every change', tr_t3: 'the remote maintenance password of this gateway, as soon as it is set',
    tr_t4: 'How it works:', tr_t5: 'The passwords are encrypted here on the gateway with the public key of this site’s vault before they leave the gateway. The server only stores encrypted data; the server itself cannot read it. Only someone who knows the master password of this vault and is authorised for this site can decrypt it.',
    tr_t6: 'Please note:', tr_t7: 'Anyone who obtains one of these passwords gets access to the respective Miniserver or this gateway: change settings, switch outputs, view data.',
    tr_t8: 'The procedure is designed to be secure according to the current state of the art. There is no complete security; it also depends on the master password and on the devices of those who know it.',
    tr_t9a: 'The transfer is', tr_t9b: 'at your own risk', tr_t9c: '. To the extent permitted by law, no warranty and no liability is assumed for this function. Mandatory statutory liability, for example in case of intent, remains unaffected.',
    tr_t10: 'You can revoke at any time: the transfer stops and the entries of this gateway are deleted on the server. Passwords that have already been retrieved are not unseen by this; if in doubt, change them on the Miniserver.',
    tr_haken: 'I have read the notice and accept the risk. I agree to the transfer.',
    tr_zustimmen: 'Agree', tr_widerrufen: 'Revoke', tr_reset: 'Reset vault key',
    tr_w_titel: 'Really revoke the transfer?', tr_w_text: 'The transfer stops and the entries of this gateway (Miniserver and remote maintenance password) are deleted on the server. Passwords that have already been retrieved are not unseen by this. Enabling it again requires new consent.',
    tr_w_ja: 'Yes, revoke', tr_r_titel: 'Really reset the vault key?', tr_r_text: 'The gateway forgets the server’s vault key it remembered and takes over the current one at the next contact. This is only needed if the vault was recreated on the server.',
    tr_r_ja: 'Yes, reset', tr_m_zustimmung: 'The transfer to the vault is enabled.', tr_m_widerruf: 'The transfer was revoked. The entries of this gateway are deleted on the server.',
    tr_m_reset: 'The vault key was reset. At the next contact the gateway takes over the server’s current key.',
    fw_titel: 'Remote maintenance', fw_unter: 'Your partner needs the remote maintenance password to open a remote maintenance session. Without a password no remote maintenance is possible.',
    fw_passwort: 'Password', fw_vergeben: 'set', fw_nicht_vergeben: 'not set', fw_im_tresor: 'In the vault', fw_tr_aus: 'no consent', fw_tr_uebertragen: 'transferred', fw_tr_wartet: 'waiting',
    fw_neu: 'New password', fw_neu_vergeben: 'Set a new password', fw_vorschlag: 'New suggestion', fw_speichern: 'Save password',
    fw_hilfe_vorschlag: 'Suggestion of six random words. Write the password down before you save it.',
    fw_hilfe_eigen: 'Your own choice: several random, unrelated words or at least 20 random characters.',
    fw_stark: 'Very hard to guess (about {0} bits, 45 are required).', fw_schwach: 'Too easy to guess (about {0} bits, 45 are required). Dictionary words, names, years and patterns fail even with many characters.',
    fw_laenge: 'The password needs 10 to 128 characters.', fw_laedt: 'Loading the password check …', fw_ladefehler: 'The password check could not be loaded. Without it no password can be saved.',
    fw_leitet: 'Deriving the key …', fw_dauer: 'This takes about half a minute. The gateway keeps working meanwhile.',
    fw_ungekoppelt: 'The password can only be set once the gateway is paired with the server (step “Gateway”).', fw_fehler: 'The password could not be saved.',
    arbeit_tr_zustimmen: 'Saving …', arbeit_tr_widerruf: 'Revoking …', arbeit_tr_reset: 'Resetting …', arbeit_fw_speichern: 'Saving …',
    menue: 'Configuration', m_uebersicht: 'Overview', m_ms: 'Miniservers', m_netz: 'Network', m_gateway: 'Gateway', m_sicher: 'Security',
    m_log: 'Log', m_pruefen: 'Check network', m_neustart: 'Restart',
    uebersicht: 'Overview', letzter_sync: 'Last sync', laufzeit: 'Uptime', ms_erreichbar: '{0} of {1} reachable', fernwartung: 'Remote maintenance',
    fw_k_kein_pw: 'no password', fw_k_aus: 'not allowed', fw_k_an: 'allowed', fw_k_offen: 'open until {0}', fw_k_dauerhaft: 'open, no fixed end',
    vor: '{0} ago', d_s: '{0} s', d_min: '{0} min', d_std: '{0} h {1} min', d_tag: '1 day {0} h', d_tage: '{0} days {1} h',
    ms_rf_titel: 'Remove Miniserver {0} “{1}”?', ms_rf_text: 'The gateway then collects no more values and no more backups from this Miniserver. The data on the server is kept.',
    fw_erlaubt: 'Remote maintenance allowed', fw_erlaubt_hilfe: 'Only while switched on can your partner open a remote maintenance session.', fw_erlaubt_ohne_pw: 'Can only be switched on once a password is set.',
    fw_offen: 'Remote maintenance open since {0}, ends at {1}. Switching off ends it immediately.', fw_offen_dauerhaft: 'Remote maintenance open since {0}, no fixed end. Switching off ends it immediately.',
    log_titel: 'Log · last 8 KB', aktualisieren: 'Refresh', log_leer: 'The log is empty.', arbeit_log: 'Loading …',
    pr_titel: 'Check network', pruefen: 'Check', erneut_pruefen: 'Check again', pr_laeuft: 'Checking server and Miniservers …', pr_dauer: 'This takes up to half a minute.',
    pr_ziel: 'Target', pr_server: 'Server', pr_keine: 'no answer', pr_dns: 'name not resolved', pr_zeit: 'time limit reached', pr_fehler: 'The check did not answer within a minute.',
    ns_titel: 'Restart', ns_unter: 'Restarts the gateway. Settings and pairing are kept; the page is reachable again after about 30 seconds.',
    ns_frage: 'Restart the gateway now?', ns_frage_text: 'A running remote maintenance session or backup is aborted.', ns_ja: 'Restart',
    ns_laeuft: 'The gateway is restarting. The page reloads by itself afterwards.', arbeit_neustart: 'Restarting …',
    adm_titel: 'Admin password', adm_unter: 'Protects this page. It can only be changed here, not through remote maintenance.', adm_aendern: 'Change admin password',
    adm_form_unter: 'Takes effect immediately. All other signed-in browsers are signed out.', adm_alt: 'Current password', adm_wdh: 'Repeat',
    adm_hilfe: 'At least 10 characters. If the password is forgotten, only a factory reset on the device helps.', adm_falsch: 'The current password is wrong.',
    adm_geaendert: 'The admin password is changed. All other browsers were signed out.', arbeit_adm_speichern: 'Saving …', anzeigen: 'Show',
    fw_fertig_meldung: 'The remote maintenance password is saved.', fw_kopie_titel: 'Copy the password now', kopieren: 'Copy', kopiert: 'Copied', fertig: 'Done',
    fw_kopie_hilfe: 'It is only shown now. If the transfer to the password vault is active, your partner also finds it there.',
    fw_rf_titel: 'The open remote maintenance session will end.', fw_rf_text: 'It was opened with the previous password. Your partner has to start it again with the new password.',
    fw_rf_ja: 'Save and end remote maintenance', arbeit_fw_ja: 'Saving …',
    nb_titel: 'Network', nb_bezug: 'Assignment', nb_statisch: 'static', nb_router: 'Router', nb_aendern: 'Change settings', nb_dhcp: 'Obtain address via DHCP',
    nb_dns_hilfe: 'Without a DNS server the gateway asks the router.', nb_netze: 'Networks in range', nb_neu_suchen: 'Search again',
    nb_wlan_hilfe: 'On Wi-Fi the gateway obtains its address via DHCP. The LAN cable then stays unused.', nb_uebernehmen: 'Apply …',
    nb_rf_titel: 'Apply the new network settings?', nb_rf_adresse: ' and is then reachable at {0}',
    nb_rf_text: 'The gateway restarts{0}. If it reaches neither the server nor a Miniserver within 5 minutes, it restores the previous settings and restarts again.',
    nb_rf_ja: 'Apply and restart', arbeit_nb_uebernehmen: 'Saving …',
    nb_warten: 'The gateway is starting with the new settings.', nb_warten_text: 'Afterwards this page is reachable at {0}. If it stays silent there, it is back at the previous address after about 6 minutes at the latest.',
    nb_zur_adresse: 'Go to the new address', nb_probe: 'The new network settings are on trial. As soon as the server or a Miniserver answers, they stay.',
    nb_probezeit: 'Trial period', nb_noch: '{0} min left', nb_uebernommen: 'The new network settings are applied. The first answer came after {0} seconds.',
    nb_zurueck: 'The new network settings were discarded: neither the server nor a Miniserver was reachable for 5 minutes. The gateway works with the previous settings again.',
    nb_feld: 'Please check: {0}.', nb_pw_platzhalter: 'unchanged',
    schliessen: 'Close message',
    fern: 'Remote maintenance', fern_uebertragung: 'Transferring …', fern_bis: 'closes at {0}', fern_dauerhaft: 'stays open', fern_ende: 'End session', arbeit_fern_ende: 'Ending …',
    fern_vor_ort: 'Can only be changed directly at the gateway, not through remote maintenance.',
    fern_riegel: 'Switching off ends this remote maintenance session.',
    fern_fw_rf_text: 'This session was opened with the previous password and ends as soon as the new one is saved. The new password is then shown in the tab for copying; start remote maintenance again with it.',
    fern_kopplung: 'Paired as site “{0}”. A new pairing is only possible directly at the gateway.',
    fern_ms_hilfe: 'The password is encrypted here in the browser; only the gateway can read it.',
    fern_ns: 'The gateway is restarting. This remote maintenance session has ended.',
    fern_nb: 'The gateway is starting with the new settings. This remote maintenance session has ended; the result appears in the messages of the site.'
  }
};

const FEHLER = {
  de: {
    nicht_gefunden: 'Netz nicht gefunden. Der Client nutzt nur 2,4 GHz; prüfen Sie den Namen.', passwort: 'Das WLAN-Passwort wurde abgelehnt. Prüfen Sie Groß- und Kleinschreibung und testen Sie erneut.',
    verbindung: 'Keine Verbindung möglich.', zeit: 'Innerhalb von 20 Sekunden kam keine Verbindung zustande.', kein_lan: 'Diese Hardware hat keinen LAN-Anschluss.',
    ungueltig: 'Die Angaben sind unvollständig oder ungültig.', admin_noetig: 'Zum Ändern des Netzes ist das Admin-Passwort nötig.', challenge: 'Die Sicherheitsabfrage ist abgelaufen. Bitte erneut versuchen.', nicht_ueber_einrichtungs_wlan: 'Über das Einrichtungs-WLAN nicht möglich. Bitte die Seite im eigenen Netz öffnen.', falsch: 'Das Admin-Passwort ist falsch.',
    gesperrt: 'Zu viele Fehlversuche. Bitte warten.', zu_kurz: 'Das Passwort muss mindestens 10 Zeichen haben.', nicht_getestet: 'Bitte zuerst die Verbindung testen.',
    upload: 'Die Übertragung ist abgebrochen.', image_ungueltig: 'Die Datei ist kein gültiges Firmware-Image.', anmeldung_noetig: 'Bitte anmelden.',
    code_ungueltig: 'Der Bereitstellungscode ist ungültig.', uhrzeit: 'Die Uhrzeit ist noch nicht gestellt. Bitte in einer Minute erneut versuchen.',
    hello: 'Der Server ist nicht erreichbar.', kette: 'Das Zertifikat des Servers ist ungültig.', fingerprint: 'Der Server passt nicht zum Bereitstellungscode. Es wurde nichts gesendet.',
    enroll: 'Der Server hat die Kopplung abgelehnt.', status: 'Der Server hat kein Zertifikat ausgestellt.', zertifikat: 'Das ausgestellte Zertifikat ist ungültig.',
    fremder_schluessel: 'Das Zertifikat trägt einen fremden Schlüssel.', schon_gekoppelt: 'Das Gerät ist bereits gekoppelt.',
    ip_nicht_privat: 'Nur private Adressen sind erlaubt (192.168.x.x, 10.x.x.x, 172.16–31.x.x).', voll: 'Es sind bereits 8 Miniserver eingetragen.',
    erst_netz: 'Bitte zuerst das Netz einrichten.', test_laeuft: 'Ein Test läuft bereits.', kopplung_laeuft: 'Eine Kopplung läuft bereits.', keine_antwort_kop: 'Die Kopplung hat nicht innerhalb von 90 Sekunden geantwortet.', keine_antwort: 'Keine Antwort vom Gerät. Ist Ihr Gerät noch mit dem Einrichtungs-WLAN verbunden?',
    haken_fehlt: 'Ohne die Bestätigung im Häkchenfeld wurde nichts aktiviert.', laeuft: 'Ein Passwort wird gerade gespeichert. Bitte warten.', nicht_gekoppelt: 'Das Gateway ist nicht mit dem Server gekoppelt.',
    belegt: 'Gerade läuft schon eine Prüfung, auch eine aus der Fernwartung. Bitte gleich erneut versuchen.', kein_passwort: 'Bitte zuerst ein Fernwartungs-Passwort vergeben.',
    kein_speicher: 'Auf dem Gateway ist gerade nicht genug Speicher frei.', speicher: 'Auf dem Gateway ist gerade nicht genug Speicher frei.',
    nvs: 'Die Einstellungen ließen sich nicht speichern.',
    fern_zeit: 'Keine Antwort vom Gateway. Der Befehl kann trotzdem noch ausgeführt werden.', fern_gesperrt: 'Das geht nur direkt am Gateway, nicht über die Fernwartung.',
    fern_ohne_k: 'Für Passwörter bitte die Fernwartung im Popup des Standorts neu öffnen.', fern_beendet: 'Die Fernwartung ist beendet.',
    host: 'Die Seite bitte über die IP-Adresse oder den Namen des Gateways (….local) öffnen.', pass_lang: 'Das Passwort darf höchstens 63 Byte lang sein (Umlaute zählen doppelt).',
    paket_signatur: 'Firmwarepaket abgelehnt: Signatur ungültig. Die laufende Firmware bleibt.', paket_form: 'Die Datei ist kein gültiges SmartFleet-Firmwarepaket.',
    paket_chip: 'Das Firmwarepaket ist für einen anderen Chip.', update_laeuft: 'Es läuft bereits ein Update.', paket_weg: 'Das Paket ist auf dem Server nicht mehr vorhanden. Bitte erneut einspielen.',
    paket_stueck: 'Die Übertragung zum Server ist abgebrochen. Bitte erneut einspielen.', speicher: 'Dem Gateway fehlt gerade der Speicher dafür. Bitte später erneut versuchen.',
    klartext_abgelehnt: 'Das Passwort wurde nicht verschlüsselt übertragen und daher abgelehnt.', pass_k: 'Das Passwort ließ sich nicht entschlüsseln. Bitte die Fernwartung neu öffnen.', update_ausstehend: 'Eine neue Firmware wartet noch auf ihre erste Meldung an den Server; ein Neustart jetzt würde sie zurücknehmen. Bitte in ein bis zwei Minuten erneut versuchen.', pass_box: 'Das WLAN-Passwort ließ sich nicht entschlüsseln. Bitte die Seite neu laden.'
  },
  en: {
    nicht_gefunden: 'Network not found. The client only supports 2.4 GHz; check the name.', passwort: 'The Wi-Fi password was rejected. Check upper and lower case and test again.',
    verbindung: 'No connection possible.', zeit: 'No connection within 20 seconds.', kein_lan: 'This hardware has no LAN port.',
    ungueltig: 'The entries are incomplete or invalid.', admin_noetig: 'Changing the network requires the admin password.', challenge: 'The security check has expired. Please try again.', nicht_ueber_einrichtungs_wlan: 'Not possible over the setup Wi-Fi. Please open the page in your own network.', falsch: 'The admin password is wrong.',
    gesperrt: 'Too many failed attempts. Please wait.', zu_kurz: 'The password needs at least 10 characters.', nicht_getestet: 'Please test the connection first.',
    upload: 'The transfer was interrupted.', image_ungueltig: 'The file is not a valid firmware image.', anmeldung_noetig: 'Please sign in.',
    code_ungueltig: 'The provisioning code is invalid.', uhrzeit: 'The clock is not set yet. Please try again in a minute.',
    hello: 'The server is not reachable.', kette: 'The server certificate is invalid.', fingerprint: 'The server does not match the provisioning code. Nothing was sent.',
    enroll: 'The server refused the pairing.', status: 'The server did not issue a certificate.', zertifikat: 'The issued certificate is invalid.',
    fremder_schluessel: 'The certificate carries a foreign key.', schon_gekoppelt: 'The device is already paired.',
    ip_nicht_privat: 'Private addresses only (192.168.x.x, 10.x.x.x, 172.16–31.x.x).', voll: '8 Miniservers are already configured.',
    erst_netz: 'Please set up the network first.', test_laeuft: 'A test is already running.', kopplung_laeuft: 'A pairing is already running.', keine_antwort_kop: 'The pairing did not answer within 90 seconds.', keine_antwort: 'No answer from the device. Is your device still connected to the setup Wi-Fi?',
    haken_fehlt: 'Nothing was enabled without the confirmation checkbox.', laeuft: 'A password is being saved. Please wait.', nicht_gekoppelt: 'The gateway is not paired with the server.',
    belegt: 'A check is already running, possibly one from remote maintenance. Please try again in a moment.', kein_passwort: 'Please set a remote maintenance password first.',
    kein_speicher: 'Not enough memory is free on the gateway right now.', speicher: 'Not enough memory is free on the gateway right now.',
    nvs: 'The settings could not be saved.',
    fern_zeit: 'No answer from the gateway. The command may still be carried out.', fern_gesperrt: 'This is only possible directly at the gateway, not through remote maintenance.',
    fern_ohne_k: 'For passwords please reopen remote maintenance in the popup of the site.', fern_beendet: 'Remote maintenance has ended.',
    host: 'Please open the page via the IP address or the name of the gateway (….local).', pass_lang: 'The password may be at most 63 bytes long (non-ASCII characters count double).',
    paket_signatur: 'Firmware package rejected: signature invalid. The running firmware stays.', paket_form: 'The file is not a valid SmartFleet firmware package.',
    paket_chip: 'The firmware package is for another chip.', update_laeuft: 'An update is already running.', paket_weg: 'The package is no longer on the server. Please install it again.',
    paket_stueck: 'The transfer to the server was interrupted. Please install it again.', speicher: 'The gateway is short of memory right now. Please try again later.',
    klartext_abgelehnt: 'The password was not transferred encrypted and was therefore rejected.', pass_k: 'The password could not be decrypted. Please reopen remote maintenance.', update_ausstehend: 'A new firmware is still waiting for its first report to the server; a restart now would roll it back. Please try again in a minute or two.', pass_box: 'The Wi-Fi password could not be decrypted. Please reload the page.'
  }
};

const SPRACHE = (navigator.language || 'en').toLowerCase().startsWith('de') ? 'de' : 'en';
document.documentElement.lang = SPRACHE;
const t = (k, ...a) => (TEXT[SPRACHE][k] || TEXT.de[k] || k).replace(/\{(\d)\}/g, (_, i) => a[+i]);
const fehlertext = j => (FEHLER[SPRACHE][j.fehler] || ('HTTP ' + (j._status || '?') + (j.fehler ? ' · ' + j.fehler : '')))
  + (j.server_fehler ? ' (' + j.server_fehler + ')' : '');

const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const b64e = u8 => btoa(String.fromCharCode.apply(null, Array.from(u8))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
const b64d = s => { s = s.replace(/-/g, '+').replace(/_/g, '/'); while (s.length % 4) s += '='; return Uint8Array.from(atob(s), c => c.charCodeAt(0)); };

const ICON = {
  logo: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><rect x="4" y="5" width="16" height="14" rx="2"/><path d="M8 9h8M8 12h5M8 15h8"/><path d="M2 9h2M2 15h2M20 9h2M20 15h2"/></svg>',
  wlan: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><path d="M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.5 16a5 5 0 0 1 7 0"/><circle cx="12" cy="19" r="1" fill="currentColor"/></svg>',
  neu: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M20 11a8 8 0 1 0-2.3 5.7"/><path d="M20 4v7h-7"/></svg>',
  lan: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><rect x="5" y="4" width="14" height="12" rx="1.5"/><path d="M9 16v4M15 16v4M12 16v4M9 8v3M12 8v3M15 8v3"/></svg>',
  schloss: '<svg class="schloss" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><rect x="5" y="11" width="14" height="9" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/></svg>',
  ok: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="m8 12 3 3 5-6"/></svg>',
  fehler: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="M12 7v6M12 16.5v.5"/></svg>',
  info: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="M12 11v6M12 7.5v.5"/></svg>',
  stift: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><path d="M4 20h4L19 9l-4-4L4 16v4Z"/></svg>',
  auge: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><path d="M2 12s3.6-7 10-7 10 7 10 7-3.6 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/></svg>',
  wuerfel: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M3 12a9 9 0 0 1 15.5-6.3L21 8"/><path d="M21 3v5h-5"/><path d="M21 12a9 9 0 0 1-15.5 6.3L3 16"/><path d="M3 21v-5h5"/></svg>'
};

/* Symbole des Konfigurationsmenues (Artefakt "Gateway Konfiguration") */
const msvg = p => `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${p}</svg>`;
const MENUE = [
  ['uebersicht', msvg('<path d="M3 12h4l3-8 4 16 3-8h4"/>')],
  ['ms', msvg('<rect x="4" y="4" width="16" height="16" rx="2"/><path d="M8 9h8M8 13h8M8 17h4"/>')],
  ['netz', ICON.lan],
  ['gateway', msvg('<rect x="3" y="7" width="18" height="10" rx="2"/><path d="M7 12h.01M11 12h.01M15 12h2"/>')],
  ['sicher', msvg('<path d="M12 3 4.5 6v5.5c0 4.6 3.2 8.3 7.5 9.5 4.3-1.2 7.5-4.9 7.5-9.5V6z"/><path d="m9 12 2 2 4-4"/>')],
  ['log', msvg('<path d="M5 4h14v16H5z"/><path d="M8 8h8M8 12h8M8 16h5"/>')],
  ['pruefen', msvg('<circle cx="12" cy="5" r="2.5"/><circle cx="5" cy="19" r="2.5"/><circle cx="19" cy="19" r="2.5"/><path d="M12 7.5v4M12 11.5l-5.5 5.5M12 11.5l5.5 5.5"/>')],
  ['neustart', msvg('<path d="M20 12a8 8 0 1 1-2.3-5.6"/><path d="M20 4v5h-5"/>')]
];

/* ---------------------------------------------------------------- Zustand */

const S = {
  status: null,
  fw: null,               // Firmware-Update laeuft: {quelle: 'update'|'datei', phase, ab, gesamt} (Spec P4b 16)
  paket: null,            // gewaehltes Firmwarepaket: {name, groesse, v, chip, datum, roh, fehler, datei}
  modus: 'wlan',          // Stufe 1 / Taster-Modus: wlan | lan
  dhcp: true,
  netze: null,            // Scanliste
  scant: false,
  test: null,             // null | 'laeuft' | {zustand:'ok'|'fehler', ...}
  ms: null,               // Liste
  msEdit: null,           // null | {msno, ...} | {neu:true}
  meldungen: [],          // [{art, text}]
  busy: null,             // Aktion, die gerade laeuft
  abschnitt: null,        // Stufe 2: 'netz' | 'gateway' | 'ms' | 'sicher'; Menue in Stufe 3 zusaetzlich
                          // 'uebersicht' | 'log' | 'pruefen' | 'neustart' (null = automatisch)
  rueckfrage: null,       // null | 'widerruf' | 'reset' (Tresor) | 'ms' | 'neustart' (Rueckfrage in der Karte, kein Popup)
  log: null,              // Protokoll: {text, zeit}
  pruef: null,            // Netz pruefen: {laeuft, zeit, ergebnis}
  pw: null,               // Fernwartungs-Passwort: null | 'laedt' | 'bereit' | 'ladefehler'
  pwStand: null,          // Ableitung von K: {laeuft, prozent, ...}
  pwKopie: null,          // Fernwartungs-Passwort nach der Ableitung einmal zum Kopieren (nur im Browser)
  admForm: false,         // Admin-Passwort aendern (Spec P4b 14)
  nb: null,               // Netzwerk im Betrieb: Daten von GET /api/netz
  nbModus: 'lan', nbDhcp: true,
  npZu: false,            // Meldung zum Ergebnis der Probezeit geschlossen
  f: {}                   // Formularwerte nach data-feld
};

async function api(pfad, rumpf, roh) {
  if (FERN) return FERN.api(pfad, rumpf, roh);
  const opt = rumpf === undefined ? {} : roh ? { method: 'POST', body: rumpf }
    : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(rumpf) };
  /* Zeitlimit: Wechselt das Einrichtungs-WLAN den Kanal, kann eine Verbindung
     still abreissen - ohne Limit wartete fetch() dann ewig. */
  const ab = new AbortController();
  const uhr = setTimeout(() => ab.abort(), roh ? 180000 : 25000);
  opt.signal = ab.signal;
  let j = {};
  try {
    const r = await fetch('/api/' + pfad, opt);
    try { j = await r.json(); } catch (e) { j = {}; }
    j._status = r.status;
  } catch (e) {
    j = { ok: false, fehler: 'verbindung', _status: 0 };
  }
  clearTimeout(uhr);
  return j;
}

let schluessel = null;
async function box(text) {
  if (!schluessel) {
    const k = await api('schluessel');
    if (!k.pub) throw new Error('kein Schlüssel');
    schluessel = b64d(k.pub);
  }
  const kp = nacl.box.keyPair();
  const nonce = nacl.randomBytes(24);
  const ct = nacl.box(new TextEncoder().encode(text), nonce, schluessel, kp.secretKey);
  return { epk: b64e(kp.publicKey), nonce: b64e(nonce), ct: b64e(ct) };
}

/* Taster-Modus ueber das Einrichtungs-WLAN: Challenge, Admin-Passwort und
   Netzdaten in EINEM verschluesselten Paket - eine mitgeschnittene Anfrage
   laesst sich weder wiederholen noch umschreiben. Je Paket eine frische
   Challenge vom Geraet. */
async function paket(inhalt) {
  const k = await api('schluessel');
  if (!k.pub || !k.challenge) throw new Error('kein Schlüssel');
  const kp = nacl.box.keyPair();
  const nonce = nacl.randomBytes(24);
  const klar = JSON.stringify(Object.assign({ challenge: k.challenge }, inhalt));
  const ct = nacl.box(new TextEncoder().encode(klar), nonce, b64d(k.pub), kp.secretKey);
  return { box: { epk: b64e(kp.publicKey), nonce: b64e(nonce), ct: b64e(ct) } };
}

const melden = (art, text) => { S.meldungen = [{ art, text }]; };
const app = document.getElementById('app');

/* Fernwartung (Spec P4b, 15): dieselbe Seite im Tab der Partner-UI. Die
   Aufrufe gehen ueber die Sitzung ans Geraet, Passwoerter verschluesselt mit
   K; was nur vor Ort geht, zeigt die Seite als Hinweis statt als Bedienung. */
const FERN = window.FM_FERN || null;
const vorOrt = () => `<div class="meldung info">${ICON.schloss}<p>${t('fern_vor_ort')}</p></div>`;

/* ------------------------------------------------------------- Bausteine */

const f = n => esc(S.f[n] == null ? '' : S.f[n]);
const feld = (name, label, typ, extra) => `<div class="feld"><label for="f_${name}">${label}</label>`
  + `<input id="f_${name}" data-feld="${name}" type="${typ || 'text'}" value="${f(name)}" ${extra || ''}></div>`;
/* Laeuft eine Aktion, zeigt ihr Button ein Drehsymbol und sagt, was passiert -
   das Pruefen eines Passworts dauert auf dem Geraet gut eine Sekunde. */
const knopf = (aktion, text, art, attr) => {
  const b = S.busy === aktion;
  const inhalt = b ? `<span class="dreh" aria-hidden="true"></span>${esc(TEXT[SPRACHE]['arbeit_' + aktion.replace('-', '_')] || text)}` : esc(text);
  return `<button type="button" class="btn ${art || ''}" data-aktion="${aktion}" ${attr || ''} ${b ? 'aria-busy="true"' : ''} ${b || (S.busy && art === 'primaer') ? 'disabled' : ''}>${inhalt}</button>`;
};
const balken = rssi => {
  const n = rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : 1;
  return `<span class="balken" aria-hidden="true">${[1, 2, 3, 4].map(i => `<i class="${i <= n ? 'v' : ''}" style="height:${3 + i * 3}px"></i>`).join('')}</span>`;
};
const minuten = s => Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');

function kopf() {
  const s = S.status;
  const chips = [];
  if (s.ap && s.ap.offen) chips.push(`<span class="chip ap">${t('chip_ap')}</span>`);
  if (s.stufe === 3 && s.netz && s.netz.verbunden) chips.push(`<span class="chip ok">${t('chip_ok')}</span>`);
  if (s.build === 'dev') chips.push(`<span class="chip dev">${t('chip_dev')}</span>`);
  const name = s.stufe === 1 ? s.ap.ssid : (s.netz && s.netz.mdns) || s.mdns || '';
  /* Im Konfigurationsmenue sitzt "Abmelden" klein in der Kopfzeile */
  const ab = FERN ? (S.neustart ? '' : knopf('fern-ende', t('fern_ende'), 'klein'))
    : menueModus() && !S.neustart ? knopf('abmelden', t('abmelden'), 'klein') : '';
  const band = FERN ? `<div class="fern-band">${ICON.lan}<span><b>${t('fern')}</b> · ${esc(FERN.standort)}</span>`
    + `<span class="fern-uebertragung" aria-live="polite"><span class="dreh" aria-hidden="true"></span>${t('fern_uebertragung')}</span>`
    + `<span class="bis">${FERN.ablauf ? t('fern_bis', esc(uhrzeit(FERN.ablauf))) : t('fern_dauerhaft')}</span></div>` : '';
  return band + `<header class="kopf"><div class="marke">${ICON.logo}SmartFleet</div><span class="name">${esc(name)}</span><div class="rechts">${chips.join('')}${ab}</div></header>`;
}

/* Nach der Ersteinrichtung (Stufe 3) und angemeldet: Konfigurationsmenue statt
   der Schritte (Spec P4b, 13; Artefakt "Gateway Konfiguration", gewaehlt
   2026-10-11). Die Schritte bleiben fuer ein frisches oder zurueckgesetztes Geraet. */
const menueModus = () => !!(S.status && S.status.stufe === 3 && S.status.angemeldet);

function menue(aktiv) {
  return `<nav class="menue" aria-label="${t('menue')}">` + MENUE.map(([k, svg]) =>
    (k === 'log' ? '<hr>' : '')
    + `<button type="button" data-aktion="abschnitt" data-wert="${k}" ${k === 'neustart' ? 'class="gefahr"' : ''} ${k === aktiv ? 'aria-current="page"' : ''}>${svg}<span>${t('m_' + k)}</span></button>`
  ).join('') + '</nav>';
}

/* Drei Schritte: Netz -> Gateway -> Miniserver (gewaehlt 2026-10-05). In der
   Einrichtung zeigt der Stepper den Fortschritt; erledigte Schritte und im
   Betrieb alle Schritte sind anklickbar und dienen als Navigation. */
function stepper(aktiv, fertig, klickbar) {
  const namen = [['netz', t('schritt_netz')], ['gateway', t('schritt_gateway')], ['ms', t('schritt_ms')]];
  /* Vierter Schritt "Sicherheit" (Tresor, Fernwartungs-Passwort; P4a, Variante A
     aus dem Artefakt "Gateway-Tresor") - nur nach der Anmeldung */
  if (klickbar) namen.push(['sicher', t('schritt_sicher')]);
  return `<nav class="stepper ${namen.length === 4 ? 'vier' : 'drei'}" aria-label="${namen.map(n => n[1]).join(' · ')}">` + namen.map(([k, n], i) => {
    const an = k === aktiv, ok = fertig[i];
    const cls = 's' + (an ? ' an' : '') + (ok ? ' fertig' : '');
    const zeichen = ok ? '✓' : String(i + 1);
    /* Nach der Anmeldung ist jeder Schritt anklickbar - auch ein noch offener,
       sonst kommt man nach einem Blick auf "Netz" nicht mehr zurueck. */
    return klickbar
      ? `<button type="button" class="${cls}" data-aktion="abschnitt" data-wert="${k}" aria-current="${an ? 'step' : 'false'}"><b>${zeichen}</b><span>${n}</span></button>`
      : `<div class="${cls}"><b>${zeichen}</b><span>${n}</span></div>`;
  }).join('<div class="linie"></div>') + '</nav>';
}

function netzInfoKarte() {
  const n = S.status.netz || {};
  const verb = n.modus === 'wlan' ? 'WLAN „' + esc(n.ssid || '') + '"' : n.modus === 'lan' ? 'LAN' : '–';
  return `<section class="karte"><h2>${t('netz_info')}</h2><dl class="ergebnis"><dt>${t('verbindung_l')}</dt><dd>${verb}</dd>`
    + (n.rssi !== undefined ? `<dt>${t('signal')}</dt><dd>${n.rssi} dBm</dd>` : '')
    + `<dt>${t('adresse')}</dt><dd>${esc(n.ip || '–')}</dd><dt>${t('name')}</dt><dd>${esc(n.mdns || '–')}</dd></dl>`
    + `<div class="meldung info">${ICON.info}<p>${t('netz_hinweis')}</p></div></section>`;
}

function meldungen() {
  return `<div class="meldungen" role="status">${S.meldungen.map((m, i) => `<div class="meldung ${m.art}">${ICON[m.art === 'ok' ? 'ok' : m.art === 'info' ? 'info' : 'fehler']}`
    + `<p>${m.text}</p><button type="button" class="x" data-aktion="meldung-zu" data-i="${i}" aria-label="${t('schliessen')}">×</button></div>`).join('')}</div>`;
}

function fuss() {
  const s = S.status;
  return `<footer class="fuss"><span>SmartFleet-Gateway ${esc(s.fw)} · ${esc(s.chip)}</span>`
    + `<span>${s.ap && s.ap.offen ? t('fuss_ap', esc(s.ap.ssid)) : t('fuss_reset')}</span></footer>`;
}

/* ----------------------------------------------------------- Netz (Stufe 1) */

function netzKarte(taster) {
  const lanHw = S.status.netz && S.status.netz.lan_hardware;
  if (S.test === 'laeuft') {
    return `<section class="karte"><h2>${t('test_titel')}</h2><div class="lauf"><div class="kreis" aria-hidden="true"></div>`
      + `<div>${S.modus === 'wlan' ? t('test_mit', esc(S.f.ssid || '')) : t('test_lan')}</div><div class="hilfe">${t('test_hinweis')}</div></div></section>`;
  }
  if (S.test && S.test.zustand === 'ok') {
    return `<section class="karte"><h2>${t('adresse_titel')}</h2><p class="unter">${t('adresse_unter')}</p>`
      + `<dl class="ergebnis"><dt>${t('netz')}</dt><dd>${S.modus === 'wlan' ? esc(S.f.ssid || '') : 'LAN'}</dd><dt>${t('adresse')}</dt><dd>http://${esc(S.test.ip)}/</dd>`
      + `<dt>${t('name')}</dt><dd>http://${esc(S.test.mdns)}/</dd></dl>`
      + `<div class="knoepfe">${knopf('test-zurueck', t('zurueck'))}${knopf('uebernehmen', t('uebernehmen'), 'primaer')}</div>${meldungen()}</section>`;
  }
  /* Angemeldet hat das Admin-Passwort schon die Anmeldung geprueft - kein zweites Feld. */
  const adminFeld = taster && !S.status.angemeldet && S.status.admin_gesetzt;
  let h = `<section class="karte"><h2>${taster ? t('netz_aendern') : t('netz_titel')}</h2><p class="unter">${adminFeld ? t('netz_aendern_unter') : t('netz_unter')}</p>`;
  if (adminFeld) h += feld('admin', t('admin_pw'), 'password', 'autocomplete="current-password"');
  h += `<div class="reiter" role="tablist"><button type="button" role="tab" data-aktion="modus" data-wert="wlan" aria-selected="${S.modus === 'wlan'}">${ICON.wlan}${t('wlan')}</button>`
    + `<button type="button" role="tab" data-aktion="modus" data-wert="lan" aria-selected="${S.modus === 'lan'}" ${lanHw ? '' : 'disabled'}>${ICON.lan}${t('lan')}</button></div>`;
  if (S.modus === 'wlan') {
    if (S.scant) h += `<div class="hilfe">${t('suche')}</div>`;
    else if (S.netze && S.netze.length) {
      h += `<div class="netze">${S.netze.map(n => `<button type="button" class="netz" data-aktion="netz" data-ssid="${esc(n.ssid)}" aria-pressed="${S.f.ssid === n.ssid}">`
        + `${balken(n.rssi)}<span class="n">${esc(n.ssid)}</span>${n.offen ? '' : ICON.schloss}<span class="db">${n.rssi} dBm</span></button>`).join('')}</div>`;
    }
    h += `<div class="hilfe">${t('nicht_dabei')} <button type="button" data-aktion="scan">${t('erneut_suchen')}</button> · ${t('nur24')}</div>`;
    h += feld('ssid', t('wlan_name'), 'text', 'autocomplete="off" maxlength="32"');
    h += feld('pw', S.f.ssid ? t('passwort_fuer', esc(S.f.ssid)) : t('wlan_pw'), 'password', 'autocomplete="new-password"');
  } else {
    h += `<button type="button" class="schalter ${S.dhcp ? '' : 'aus'}" data-aktion="dhcp"><span class="spur"></span>${t('dhcp')}</button>`;
    if (!S.dhcp) {
      h += `<div class="reihe">${feld('ip', t('ip'))}${feld('maske', t('maske'))}</div><div class="reihe">${feld('gw', t('gateway'))}${feld('dns', t('dns'))}</div>`;
    }
  }
  const erneut = S.test && S.test.zustand === 'fehler';
  h += `<div class="knoepfe">${knopf('test', erneut ? t('erneut_testen') : t('testen'), 'primaer')}</div>${meldungen()}</section>`;
  return h;
}

/* --------------------------------------------------------------- Stufe 2/3 */

function adminKarte() {
  return `<section class="karte"><h2>${t('admin_titel')}</h2><p class="unter">${t('admin_unter')}</p>`
    + feld('a1', t('neues_pw'), 'password', 'autocomplete="new-password"') + `<div class="hilfe">${t('min10')}</div>`
    + feld('a2', t('pw_wdh'), 'password', 'autocomplete="new-password"')
    + `<div class="knoepfe">${knopf('admin', t('speichern'), 'primaer')}</div></section>`;
}

function anmeldeKarte() {
  return `<section class="karte"><h2>${t('anmelden_titel')}</h2>` + feld('lp', t('admin_pw'), 'password', 'autocomplete="current-password"')
    + `<div class="knoepfe">${knopf('anmelden', t('anmelden'), 'primaer')}</div></section>`;
}

function geraetKarte() {
  return `<section class="karte"><h2>${t('geraet_titel')}</h2>` + feld('gname', t('geraetename'), 'text', 'maxlength="63"')
    + `<div class="hilfe">${t('geraet_hilfe')}</div><div class="knoepfe">${knopf('geraet', t('speichern'), 'primaer')}</div></section>`;
}

function koppelKarte() {
  const s = S.status;
  if (FERN) return `<section class="karte"><h2>${t('koppeln_titel')}</h2><p class="unter">${t('fern_kopplung', esc(s.standort))}</p></section>`;
  return `<section class="karte"><h2>${t('koppeln_titel')}</h2><p class="unter">${s.gekoppelt ? t('koppeln_schon', esc(s.standort)) : t('koppeln_unter')}</p>`
    + `<div class="feld"><label for="f_code">${t('code')}</label><textarea id="f_code" data-feld="code" autocomplete="off">${f('code')}</textarea></div>`
    + `<div class="knoepfe">${knopf('koppeln', s.gekoppelt ? t('neu_koppeln') : t('koppeln'), 'primaer')}</div></section>`;
}

/* Erreichbarkeit aus dem Sammler (status.ms_status); die Liste selbst kennt sie nicht */
function erreichbar(msno) {
  const e = (S.status.ms_status || []).find(x => x.msno === msno);
  return e ? e.erreichbar : undefined;
}

function msKarte() {
  /* "Hinzufuegen" in der Titelzeile (Artefakt "Gateway Konfiguration") */
  const neu = !S.msEdit && (!S.ms || S.ms.length < 8) ? knopf('ms-neu', t('ms_neu')) : '';
  let h = `<section class="karte"><div class="titel-zeile"><h2>${t('ms_titel')}</h2>${neu}</div><p class="unter">${t('ms_unter')}</p>`;
  if (!S.ms) h += `<div class="hilfe">${t('laden')}</div>`;
  else if (!S.ms.length) h += `<div class="hilfe">${t('ms_keiner')}</div>`;
  else {
    h += `<div class="ms">${S.ms.map(m => { const e = erreichbar(m.msno); return `<div class="ms-z${S.msEdit && S.msEdit.msno === m.msno ? ' an' : ''}"><span class="nr">${m.msno}</span><div class="t"><div><span class="punkt ${e === false ? 'aus' : e ? '' : 'grau'}"></span>${esc(m.name || '–')}</div>`
      + `<small>${esc(m.ip)} · ${m.https ? 'HTTPS' : 'HTTP'}</small></div>`
      + `<button type="button" class="icon-btn" data-aktion="ms-bearbeiten" data-msno="${m.msno}" aria-label="${t('ms_bearbeiten_btn')}">${ICON.stift}</button></div>`; }).join('')}</div>`;
  }
  h += '</section>';
  if (S.msEdit) {
    const e = S.msEdit;
    h += `<section class="karte"><h2>${e.neu ? t('ms_neu_titel') : t('ms_bearbeiten', e.msno)}</h2>` + feld('mname', t('ms_name'))
      + `<div class="reihe drei">${feld('mip', t('ip'), 'text', 'inputmode="decimal"')}${feld('mport', t('http_port'), 'text', 'inputmode="numeric"')}${feld('mports', t('https_port'), 'text', 'inputmode="numeric"')}</div>`
      + `<div class="feld"><label for="f_mhttps">${t('verbindung')}</label><select id="f_mhttps" data-feld="mhttps"><option value="0" ${S.f.mhttps === '1' ? '' : 'selected'}>HTTP</option>`
      + `<option value="1" ${S.f.mhttps === '1' ? 'selected' : ''}>${t('https_empf')}</option></select></div>`
      + `<div class="reihe">${feld('muser', t('benutzer'), 'text', 'autocomplete="off"')}${feld('mpw', t('passwort'), 'password', 'autocomplete="new-password" placeholder="' + (e.neu ? '' : t('unveraendert')) + '"')}</div>`
      + `<div class="hilfe">${t('ms_hilfe')}${FERN ? ' ' + t('fern_ms_hilfe') : ''}</div>`;
    if (S.rueckfrage === 'ms') {
      const m = S.ms.find(x => x.msno === e.msno) || {};
      h += `<div class="rueckfrage" role="alertdialog" aria-labelledby="rf-titel"><b id="rf-titel">${t('ms_rf_titel', e.msno, esc(m.name || ''))}</b><p>${t('ms_rf_text')}</p>`
        + `<div class="knoepfe">${knopf('ms-frage-zu', t('abbrechen'))}${knopf('ms-loeschen', t('entfernen'), 'gefahr-voll')}</div></div>`;
    } else {
      h += `<div class="knoepfe">${e.neu ? '' : `<span class="links-weg">${knopf('ms-frage', t('entfernen'), 'gefahr')}</span>`}${knopf('ms-abbrechen', t('abbrechen'))}`
        + `${knopf('ms-test', t('testen'))}${knopf('ms-speichern', t('speichern'), 'primaer')}</div>`;
    }
    h += '</section>';
  }
  return h;
}

/* Dauer wie im Fernwartungs-Popup: "3 Tage 4 Std.", "2 Std. 5 Min.", "12 Min." */
function dauer(sek) {
  const d = Math.floor(sek / 86400), h = Math.floor(sek % 86400 / 3600), m = Math.floor(sek % 3600 / 60);
  if (d > 1) return t('d_tage', d, h);
  if (d === 1) return t('d_tag', h);
  if (h > 0) return t('d_std', h, m);
  return t('d_min', m);
}
const vor = sek => t('vor', sek < 60 ? t('d_s', sek) : dauer(sek));
const uhrzeit = ts => new Date(ts * 1000).toLocaleTimeString(SPRACHE === 'de' ? 'de-DE' : 'en-GB', { hour: '2-digit', minute: '2-digit' });

function fwKachel(fw) {
  if (!fw) return '–';
  if (fw.sitzung && fw.sitzung.offen) return pkt('warn') + (fw.sitzung.ablauf ? t('fw_k_offen', esc(uhrzeit(fw.sitzung.ablauf))) : t('fw_k_dauerhaft'));
  if (!fw.gesetzt) return pkt('grau') + t('fw_k_kein_pw');
  return fw.erlaubt ? pkt() + t('fw_k_an') : pkt('grau') + t('fw_k_aus');
}

/* Startseite des Menues (Artefakt "Gateway Konfiguration", Ansicht 1) */
function uebersichtKarte() {
  const s = S.status, n = s.netz || {};
  const netz = n.modus === 'wlan' ? 'WLAN' + (n.rssi !== undefined ? ' · ' + n.rssi + ' dBm' : '') : n.modus === 'lan' ? 'LAN' : '–';
  const sync = s.sync && s.sync.ok_vor_s !== undefined ? pkt(s.sync.fehler ? 'warn' : '') + esc(vor(s.sync.ok_vor_s)) : '–';
  const st = s.ms_status || [], gesamt = st.length || s.miniserver || 0, da = st.filter(x => x.erreichbar).length;
  const ms = gesamt ? pkt(da === gesamt ? '' : da ? 'warn' : 'aus') + t('ms_erreichbar', da, gesamt) : '–';
  return `<section class="karte"><h2>${t('uebersicht')}</h2><div class="status-gitter">`
    + kachel(t('netz'), pkt(n.verbunden ? '' : 'aus') + esc(netz))
    + `<div class="kachel"><small>${t('adresse')}</small><span class="mono">${esc(n.ip || '–')}</span></div>`
    + kachel(t('standort'), s.gekoppelt ? esc(s.standort) : t('nicht_gekoppelt'))
    + kachel(t('letzter_sync'), sync) + kachel(t('m_ms'), ms) + kachel(t('fernwartung'), fwKachel(s.fernwartung))
    + `<div class="kachel"><small>${t('firmware')}</small><span class="mono">${esc(s.fw)}</span></div>`
    + neuKachel(s.update) + kachel(t('laufzeit'), esc(dauer(s.laufzeit_s || 0)))
    + updateKacheln(s.update) + '</div></section>';
}

function protokollKarte() {
  const l = S.log;
  const inhalt = !l ? `<div class="hilfe">${t('laden')}</div>` : l.text ? `<pre class="log">${esc(l.text)}</pre>` : `<div class="hilfe">${t('log_leer')}</div>`;
  return `<section class="karte"><div class="titel-zeile"><h2>${t('log_titel')}</h2>${l ? `<span class="zeit">${esc(uhrzeit(l.zeit))}</span>` : ''}`
    + `${knopf('log', t('aktualisieren'), 'klein')}</div><div class="ausgabe-inhalt" id="log-inhalt">${inhalt}</div></section>`;
}

/* Tabelle wie gwNetz im Fernwartungs-Popup */
function pruefTabelle(d) {
  const wert = (ms, sonst) => typeof ms === 'number' && ms >= 0 ? ms + ' ms' : sonst;
  const http = e => e.http_status ? e.http_status + ' · ' + e.http_ms + ' ms' : e.http_status === 0 ? t('pr_keine') : '–';
  const zeile = (fehler, zellen) => `<tr${fehler ? ' class="fehler"' : ''}>${zellen.map(z => `<td>${esc(z)}</td>`).join('')}</tr>`;
  const sv = d.server || {}, z = [];
  z.push(zeile(sv.fehler === 'dns' || sv.tcp_ms === -1 || sv.http_status === 0,
    [t('pr_server'), sv.fehler === 'dns' ? t('pr_dns') : wert(sv.dns_ms, '–'), wert(sv.tcp_ms, sv.fehler ? '–' : t('pr_keine')), http(sv)]));
  (d.ms || []).forEach(e => {
    const m = (S.ms || []).find(x => x.msno === e.msno);
    z.push(zeile(e.fehler === 'zeit' || e.tcp_ms === -1 || e.http_status === 0,
      [t('m_ms') + ' ' + e.msno + (m && m.name ? ' · ' + m.name : ''), '–', e.fehler === 'zeit' ? t('pr_zeit') : wert(e.tcp_ms, t('pr_keine')), e.tcp_ms >= 0 ? http(e) : '–']));
  });
  return `<div class="tabelle"><table><thead><tr><th>${t('pr_ziel')}</th><th>DNS</th><th>TCP</th><th>HTTP</th></tr></thead><tbody>${z.join('')}</tbody></table></div>`;
}

function pruefKarte() {
  const p = S.pruef || {};
  const inhalt = p.laeuft ? `<div class="lauf"><div class="kreis" aria-hidden="true"></div><div>${t('pr_laeuft')}</div><div class="hilfe">${t('pr_dauer')}</div></div>`
    : p.ergebnis ? pruefTabelle(p.ergebnis) : '';
  const btn = p.laeuft ? '' : knopf('pruefen', p.ergebnis ? t('erneut_pruefen') : t('pruefen'), 'klein');
  return `<section class="karte"><div class="titel-zeile"><h2>${t('pr_titel')}</h2>${p.zeit && !p.laeuft ? `<span class="zeit">${esc(uhrzeit(p.zeit))}</span>` : ''}${btn}</div>`
    + (inhalt ? `<div class="ausgabe-inhalt">${inhalt}</div>` : '') + '</section>';
}

function neustartFrageKarte() {
  let h = `<section class="karte"><h2>${t('ns_titel')}</h2><p class="unter">${t('ns_unter')}</p>`;
  if (S.rueckfrage === 'neustart') {
    h += `<div class="rueckfrage" role="alertdialog" aria-labelledby="rf-titel"><b id="rf-titel">${t('ns_frage')}</b><p>${t('ns_frage_text')}</p>`
      + `<div class="knoepfe">${knopf('ns-frage-zu', t('abbrechen'))}${knopf('neustart', t('ns_ja'), 'gefahr-voll')}</div></div>`;
  } else {
    h += `<div class="knoepfe links">${knopf('ns-frage', t('ns_ja'), 'gefahr')}</div>`;
  }
  return h + '</section>';
}

/* ---------------------- Netzwerk ohne Taster (Spec P4b 14, Artefakt "Gateway
   Netz und Passwoerter"). Neue Einstellungen gelten nach dem Neustart auf Probe. */

function probeMeldung() {
  const p = S.status && S.status.netzprobe;
  if (!p) return '';
  const zu = `<button type="button" class="x" data-aktion="np-zu" aria-label="${t('schliessen')}">×</button>`;
  if (p.laeuft) return `<div class="meldungen"><div class="meldung info">${ICON.info}<p>${t('nb_probe')}</p></div></div>`;
  if (S.npZu || !p.ergebnis) return '';
  const ok = p.ergebnis === 'uebernommen';
  return `<div class="meldungen"><div class="meldung ${ok ? 'ok' : 'warn'}">${ICON[ok ? 'ok' : 'fehler']}<p>${ok ? t('nb_uebernommen', p.dauer_s || 0) : t('nb_zurueck')}</p>${zu}</div></div>`;
}

function netzAnzeige() {
  const n = S.status.netz || {}, d = S.nb || {}, p = S.status.netzprobe || {};
  const mono = (k, v) => `<div class="kachel"><small>${k}</small><span class="mono">${esc(v || '–')}</span></div>`;
  let h = `<section class="karte"><h2>${t('nb_titel')}</h2>`;
  if (p.laeuft) {
    const anteil = Math.round(100 * (300 - (p.rest_s || 0)) / 300);
    h += `<div class="probe"><div class="spur"><i style="width:${anteil}%"></i></div><div><span>${t('nb_probezeit')}</span><span>${t('nb_noch', minuten(p.rest_s || 0))}</span></div></div>`;
  }
  h += '<div class="status-gitter">';
  if (d.modus === 'wlan') {
    h += kachel(t('verbindung_l'), pkt(n.verbunden ? '' : 'aus') + 'WLAN „' + esc(d.ssid || '') + '“' + (n.rssi !== undefined ? ' · ' + n.rssi + ' dBm' : ''));
    h += mono(t('adresse'), d.ip_aktuell || n.ip);
  } else {
    h += kachel(t('verbindung_l'), pkt(n.verbunden ? '' : 'aus') + 'LAN') + kachel(t('nb_bezug'), d.dhcp === false ? t('nb_statisch') : 'DHCP');
    h += mono(t('adresse'), d.ip_aktuell || n.ip);
    if (d.dhcp === false) h += mono(t('maske'), d.maske) + mono(t('nb_router'), d.gateway) + mono(t('dns'), d.dns);
  }
  return h + '</div></section>';
}

function netzBetrieb() {
  if (!S.nb) return probeMeldung() + `<section class="karte"><h2>${t('nb_titel')}</h2><div class="hilfe">${t('laden')}</div></section>`;
  const lanHw = S.status.netz && S.status.netz.lan_hardware;
  let h = probeMeldung() + netzAnzeige() + `<section class="karte"><h2>${t('nb_aendern')}</h2>`;
  h += `<div class="reiter" role="tablist"><button type="button" role="tab" data-aktion="nb-modus" data-wert="lan" aria-selected="${S.nbModus === 'lan'}" ${lanHw ? '' : 'disabled'}>${ICON.lan}LAN</button>`
    + `<button type="button" role="tab" data-aktion="nb-modus" data-wert="wlan" aria-selected="${S.nbModus === 'wlan'}">${ICON.wlan}WLAN</button></div>`;
  if (S.nbModus === 'lan') {
    h += `<button type="button" class="schalter ${S.nbDhcp ? '' : 'aus'}" role="switch" aria-checked="${S.nbDhcp}" data-aktion="nb-dhcp"><span class="spur"></span>${t('nb_dhcp')}</button>`;
    if (!S.nbDhcp) {
      h += `<div class="reihe">${feld('nip', t('ip'), 'text', 'inputmode="decimal"')}${feld('nmaske', t('maske'), 'text', 'inputmode="decimal"')}</div>`
        + `<div class="reihe">${feld('ngw', t('nb_router'), 'text', 'inputmode="decimal"')}${feld('ndns', t('dns'), 'text', 'inputmode="decimal"')}</div>`
        + `<p class="hilfe">${t('nb_dns_hilfe')}</p>`;
    }
  } else {
    h += `<div class="titel-zeile"><span class="hilfe">${t('nb_netze')}</span>${knopf('nb-scan', t('nb_neu_suchen'), 'klein')}</div>`;
    if (S.scant) h += `<div class="hilfe">${t('suche')}</div>`;
    else if (S.netze && S.netze.length) {
      h += `<div class="netze">${S.netze.map(n => `<button type="button" class="netz" data-aktion="nb-netz" data-ssid="${esc(n.ssid)}" aria-pressed="${S.f.nssid === n.ssid}">`
        + `${balken(n.rssi)}<span class="n">${esc(n.ssid)}</span>${n.offen ? '' : ICON.schloss}<span class="db">${n.rssi} dBm</span></button>`).join('')}</div>`;
    }
    h += feld('nssid', t('wlan_name'), 'text', 'autocomplete="off" maxlength="32"');
    const behalten = S.nb.modus === 'wlan' && S.nb.pass && S.f.nssid === S.nb.ssid;
    h += feld('npw', t('wlan_pw'), 'password', 'autocomplete="new-password"' + (behalten ? ` placeholder="${t('nb_pw_platzhalter')}"` : ''));
    h += `<p class="hilfe">${t('nb_wlan_hilfe')}</p>`;
  }
  if (S.rueckfrage === 'netz') {
    const statisch = S.nbModus === 'lan' && !S.nbDhcp;
    h += `<div class="rueckfrage" role="alertdialog" aria-labelledby="rf-titel"><b id="rf-titel">${t('nb_rf_titel')}</b>`
      + `<p>${t('nb_rf_text', statisch ? t('nb_rf_adresse', esc((S.f.nip || '').trim())) : '')}</p>`
      + `<div class="knoepfe">${knopf('nb-frage-zu', t('abbrechen'))}${knopf('nb-uebernehmen', t('nb_rf_ja'), 'gefahr-voll')}</div></div>`;
  } else {
    h += `<div class="knoepfe">${knopf('nb-frage', t('nb_uebernehmen'), 'primaer')}</div>`;
  }
  return h + '</section>';
}

function nbWerte() {
  if (S.nbModus === 'wlan') return { modus: 'wlan', ssid: (S.f.nssid || '').trim() };
  if (S.nbDhcp) return { modus: 'lan', dhcp: true };
  return { modus: 'lan', dhcp: false, ip: (S.f.nip || '').trim(), maske: (S.f.nmaske || '').trim(), gateway: (S.f.ngw || '').trim(), dns: (S.f.ndns || '').trim() };
}

async function nbLaden() {
  const j = await api('netz');
  if (!j.ok) { melden('fehler', esc(fehlertext(j))); zeichnen(); return; }
  S.nb = j;
  S.nbModus = j.modus === 'wlan' ? 'wlan' : 'lan';
  S.nbDhcp = j.modus !== 'lan' || j.dhcp !== false;
  Object.assign(S.f, { nip: j.ip || '', nmaske: j.maske || '255.255.255.0', ngw: j.gateway || '', ndns: j.dns || '', nssid: j.ssid || '', npw: '' });
  if (S.nbModus === 'wlan' && S.netze === null && !S.scant) scannen();
  zeichnen();
}

function adminKarteBetrieb() {
  if (FERN) return `<section class="karte"><h2>${t('adm_titel')}</h2><p class="unter">${t('adm_unter')}</p>${vorOrt()}</section>`;
  return `<section class="karte"><h2>${t('adm_titel')}</h2><p class="unter">${t('adm_unter')}</p>`
    + `<div class="knoepfe links">${knopf('adm-form', t('adm_aendern'))}</div></section>`;
}

function adminFormKarte() {
  return `<section class="karte"><h2>${t('adm_aendern')}</h2><p class="unter">${t('adm_form_unter')}</p>`
    + `<div class="feld"><label for="f_aalt">${t('adm_alt')}</label><div class="mit-knopf">`
    + `<input id="f_aalt" data-feld="aalt" type="${S.admAuge ? 'text' : 'password'}" value="${f('aalt')}" autocomplete="current-password">`
    + `<button type="button" class="icon-btn" data-aktion="adm-auge" aria-label="${t('anzeigen')}" title="${t('anzeigen')}">${ICON.auge}</button></div></div>`
    + `<div class="reihe">${feld('aneu', t('neues_pw'), 'password', 'autocomplete="new-password"')}${feld('awdh', t('adm_wdh'), 'password', 'autocomplete="new-password"')}</div>`
    + `<p class="hilfe">${t('adm_hilfe')}</p>`
    + `<div class="knoepfe">${knopf('adm-abbrechen', t('abbrechen'))}${knopf('adm-speichern', t('speichern'), 'primaer')}</div></section>`;
}

function menueInhalt(ab, taster) {
  switch (ab) {
    case 'ms': return msKarte();
    case 'netz': return taster ? netzKarte(true) : netzBetrieb();
    case 'gateway': return geraetKarte() + fwKarte() + sfwKarte() + koppelKarte();
    case 'sicher': return (S.admForm ? adminFormKarte() : adminKarteBetrieb()) + pwKarte() + tresorKarte();
    case 'log': return protokollKarte();
    case 'pruefen': return pruefKarte();
    case 'neustart': return neustartFrageKarte();
    default: return probeMeldung() + uebersichtKarte();
  }
}

/* Updates der Geraete (Spec 2026-10-06, 3.5, Variante A): verfuegbare Version
   und letztes Update als weitere Kacheln - nur, wenn es etwas zu zeigen gibt.
   Aktualisiert wird aus der Partner-UI. */
/* "Neue Version" steht direkt neben "Firmware" und ist gelb, damit sie
   hervorsticht (Nutzerwunsch 2026-10-24). */
function neuKachel(u) {
  return u && u.verfuegbar ? `<div class="kachel kachel-neu"><small>${t('verfuegbar')}</small><span class="mono">${esc(u.verfuegbar)}</span></div>` : '';
}
function updateKacheln(u) {
  if (!u) return '';
  let h = '';
  if (u.letzte || u.ergebnis) {
    const wann = u.ts ? new Date(u.ts * 1000).toLocaleString(SPRACHE === 'de' ? 'de-DE' : 'en-GB', { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' }) : '';
    h += `<div class="kachel"><small>${t('letztes_update')}</small><span>${esc([u.letzte, u.ergebnis && (TEXT[SPRACHE]['upd_' + u.ergebnis] || u.ergebnis)].filter(Boolean).join(' · '))}${wann ? ' · ' + esc(wann) : ''}</span></div>`;
  }
  return h;
}

/* Firmware-Update durch den Admin (Spec P4b 16, Artefakt "Firmware-Update am
   Gateway"): Update vom Server und signiertes Paket, vor Ort und in der
   Fernwartung gleich. Fortschritt und Ergebnis kommen aus dem Status. */
const kb = n => Math.round((n || 0) / 1024).toLocaleString(SPRACHE === 'de' ? 'de-DE' : 'en-GB');
const fwBalken = (text, ab, gesamt, rechts) => {
  const pz = gesamt ? Math.min(100, Math.round(ab * 100 / gesamt)) : 0;
  return `<div class="fortschritt"><div class="spur"><i${gesamt ? ` style="width:${pz}%"` : ' class="laufend"'}></i></div>`
    + `<div><span>${text}</span><span>${rechts !== undefined ? rechts : gesamt ? pz + ' %' : ''}</span></div></div>`;
};
const fwLauf = text => `<div class="lauf"><div class="kreis" aria-hidden="true"></div><div>${text}</div></div>`;

function letztesUpdate(u) {
  if (!u.letzte && !u.ergebnis) return '';
  const wann = u.ts ? new Date(u.ts * 1000).toLocaleString(SPRACHE === 'de' ? 'de-DE' : 'en-GB', { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' }) : '';
  return esc([u.letzte, u.ergebnis && (TEXT[SPRACHE]['upd_' + u.ergebnis] || u.ergebnis), wann].filter(Boolean).join(' · '));
}

function fwKarte() {
  const s = S.status, u = s.update || {}, p = S.fw;
  let h = `<section class="karte"><h2>${t('fwu_titel')}</h2>`;
  if (p && p.quelle === 'update') {
    h += u.laeuft && u.gesamt ? fwLauf(t('fwu_laedt', esc(u.verfuegbar || ''))) + fwBalken(t('fwu_kb', kb(u.geladen), kb(u.gesamt)), u.geladen, u.gesamt)
      + `<div class="hilfe">${t('fwu_danach')}</div>` : fwLauf(t('fwu_sucht'));
    return h + '</section>';
  }
  const sucht = S.busy === 'fwu-suchen' || u.sucht;
  const knopfNeu = `<button type="button" class="icon-btn" data-aktion="fwu-suchen" aria-label="${t('fwu_suchen')}" title="${t('fwu_suchen')}"`
    + `${sucht || S.busy ? ' disabled' : ''}${sucht ? ' aria-busy="true"' : ''}>${ICON.neu}</button>`;
  const wert = sucht ? `<span class="dreh" aria-hidden="true"></span>${t('fwu_prueft')}` : u.verfuegbar ? pkt('warn') + esc(u.verfuegbar) : pkt() + t('keine_neuere');
  h += `<p class="unter">${t('fwu_unter')}</p><div class="status-gitter">`
    + `<div class="kachel"><small>${t('installiert')}</small><span class="mono">${esc(s.fw)}</span></div>`
    + `<div class="kachel kachel-aktion${u.verfuegbar && !sucht ? ' kachel-neu' : ''}"><div><small>${t('verfuegbar')}</small><span>${wert}</span></div>${knopfNeu}</div></div>`;
  const letzt = letztesUpdate(u);
  h += `<div class="hilfe">${u.verfuegbar ? '' : t('fwu_taeglich') + ' '}${letzt ? t('letztes_update') + ': ' + letzt : ''}</div>`;
  const installieren = attr => `<div class="knoepfe">${knopf('fwu-frage', t('fwu_knopf'), 'primaer', attr)}</div>`;
  if (u.ausstehend) {
    return h + `<div class="meldung warn">${ICON.fehler}<p>${t('fwu_ausstehend', esc(s.fw))}</p></div>${installieren('disabled')}</section>`;
  }
  if (S.rueckfrage === 'fwu' && u.verfuegbar) {
    return h + `<div class="rueckfrage" role="alertdialog" aria-labelledby="rf-fw"><b id="rf-fw">${t('fwu_frage', esc(u.verfuegbar))}</b>`
      + `<p>${t('fwu_frage_text')}${FERN ? t('fwu_frage_fern') : ''}</p>`
      + `<div class="knoepfe">${knopf('fwu-frage-zu', t('abbrechen'))}${knopf('fwu-ja', t('fwu_installieren'), 'gefahr-voll')}</div></div></section>`;
  }
  return h + installieren(u.verfuegbar && !sucht ? '' : 'disabled') + '</section>';
}

function sfwKarte() {
  const s = S.status, u = s.update || {}, p = S.fw, k = S.paket;
  let h = `<section class="karte"><h2>${t('sfw_titel')}</h2>`;
  if (p && p.quelle === 'datei') {
    const v = esc(k && k.v || '');
    h += fwLauf(t('sfw_uebertragen', v));
    if (!FERN) h += fwBalken(t('sfw_an_gw', kb(p.ab), kb(p.gesamt)), p.ab, p.gesamt) + `<div class="hilfe">${t('sfw_offen')}</div>`;
    else if (p.phase === 'hoch') h += fwBalken(t('sfw_zum_server', kb(p.ab), kb(p.gesamt)), p.ab, p.gesamt) + fwBalken(t('sfw_holt'), 0, 0, '–') + `<div class="hilfe">${t('sfw_tab_offen')}</div>`;
    else h += fwBalken(t('sfw_beim_server'), 1, 1) + fwBalken(u.gesamt ? t('sfw_holt_kb', kb(u.geladen), kb(u.gesamt)) : t('sfw_holt'), u.geladen || 0, u.gesamt || 0)
      + `<div class="hilfe">${t('fwu_danach')}</div>`;
    return h + '</section>';
  }
  h += `<p class="unter">${t('sfw_unter')}</p><div class="feld"><label for="f_sfw">${t('sfw_feld')}</label>`
    + `<input id="f_sfw" type="file" accept=".sfw${s.build === 'dev' ? ',.bin' : ''}"></div>`;
  if (k && k.fehler) return h + `<div class="meldung fehler">${ICON.fehler}<p>${esc(k.fehler)}</p></div><div class="knoepfe">${knopf('sfw-frage', t('sfw_knopf'), '', 'disabled')}</div></section>`;
  if (!k) return h + `<div class="knoepfe">${knopf('sfw-frage', t('sfw_knopf'), '', 'disabled')}</div></section>`;
  const datum = k.datum ? new Date(k.datum * 1000).toLocaleDateString(SPRACHE === 'de' ? 'de-DE' : 'en-GB') : '';
  h += `<dl class="ergebnis"><dt>${t('sfw_datei')}</dt><dd>${esc(k.name)}</dd>`
    + (k.roh ? `<dt>${t('fwu_titel')}</dt><dd>${t('sfw_roh')}</dd>` : `<dt>${t('fwu_titel')}</dt><dd>${esc(k.v)}</dd><dt>${t('sfw_chip')}</dt><dd>${esc(k.chip)}</dd>`)
    + `<dt>${t('sfw_groesse')}</dt><dd>${kb(k.groesse)} KB</dd>` + (datum ? `<dt>${t('sfw_erstellt')}</dt><dd>${esc(datum)}</dd>` : '') + '</dl>';
  if (!k.roh && vergleiche(k.v, s.fw) < 0) h += `<div class="meldung warn">${ICON.fehler}<p>${t('sfw_aelter', esc(s.fw))}</p></div>`;
  if (u.ausstehend) return h + `<div class="meldung warn">${ICON.fehler}<p>${t('fwu_ausstehend', esc(s.fw))}</p></div></section>`;
  return h + `<div class="rueckfrage" role="alertdialog" aria-labelledby="rf-sfw"><b id="rf-sfw">${k.roh ? t('sfw_frage_roh') : t('sfw_frage', esc(k.v))}</b>`
    + `<p>${FERN ? t('sfw_frage_server') : ''}${t('sfw_frage_text')}${FERN ? t('fwu_frage_fern') : ''}</p>`
    + `<div class="knoepfe">${knopf('sfw-zu', t('abbrechen'))}${knopf('sfw-ja', t('sfw_einspielen'), 'gefahr-voll')}</div></div></section>`;
}

const vergleiche = (a, b) => {
  const x = String(a).split('.').map(Number), y = String(b).split('.').map(Number);
  for (let i = 0; i < 3; i++) if ((x[i] || 0) !== (y[i] || 0)) return (x[i] || 0) - (y[i] || 0);
  return 0;
};

/* Kopf des Pakets lesen, nur zur Anzeige - die Signatur prueft das Gateway */
async function paketLesen(datei) {
  const k = { name: datei.name || '', groesse: datei.size, datei };
  const kopf = new Uint8Array(await datei.slice(0, 4096).arrayBuffer());
  if (S.status.build === 'dev' && kopf[0] === 0xE9) return Object.assign(k, { roh: true });
  const text = new TextDecoder().decode(kopf), z = text.split('\n');
  try {
    if (z.length < 3 || z[0] !== 'SFGW1') throw new Error('form');
    const l = JSON.parse(new TextDecoder().decode(b64d(z[1].split('.')[0]))).versionen;
    if (!Array.isArray(l) || l.length !== 1 || typeof l[0].v !== 'string') throw new Error('form');
    if (l[0].chip !== S.status.chip) return Object.assign(k, { fehler: t('sfw_chip_falsch', esc(l[0].chip)) });
    return Object.assign(k, { v: l[0].v, chip: l[0].chip, groesse: l[0].groesse, datum: l[0].datum });
  } catch (e) {
    return Object.assign(k, { fehler: t('sfw_falsch') });
  }
}

/* Vor Ort: Upload mit Fortschritt (fetch kennt keinen) */
function hochladenLokal(datei, stand) {
  return new Promise(res => {
    const x = new XMLHttpRequest();
    x.open('POST', '/api/firmware');
    x.timeout = 600000;
    x.upload.onprogress = e => stand(e.loaded);
    x.onload = () => { let j = {}; try { j = JSON.parse(x.responseText); } catch (e) { j = {}; } j._status = x.status; res(j); };
    x.onerror = x.ontimeout = () => res({ ok: false, fehler: 'upload', _status: 0 });
    x.send(datei);
  });
}

/* Update laeuft im Geraet: Status verfolgen, bis ein neues Ergebnis da ist */
async function fwVerfolgen(vorher) {
  const ende = Date.now() + 15 * 60000;
  while (Date.now() < ende) {
    await new Promise(res => setTimeout(res, 2000));
    const j = await api('status');
    if (!j.stufe) continue;
    S.status = j;
    const u = j.update || {};
    if (!u.laeuft && u.ts !== vorher) return u;
    zeichnen();
  }
  return { ergebnis: 'zeit' };
}

/* Ergebnis: Neustart oder Meldung */
async function fwErgebnis(u, quelle) {
  const v = esc(u.letzte || (S.paket && S.paket.v) || '');
  S.fw = null;
  if (u.ergebnis === 'neustart') {
    const text = t(quelle === 'datei' ? 'sfw_eingespielt' : 'fwu_neustart', v);
    S.meldungen = [];
    if (FERN) { S.neustart = { text: text + `<div class="meldung info">${ICON.info}<p>${t('fwu_fern_ende')}</p></div>` }; FERN.endet('neustart'); return; }
    S.neustart = { text: text + `<div class="hilfe">${t('fwu_wieder')}</div>` };
    zeichnen();
    fwWiederkommen(S.status.laufzeit_s || 0, u.letzte);
    return;
  }
  S.paket = null;
  if (u.ergebnis === 'aktuell') melden('ok', t('fwu_ist_aktuell', esc(S.status.fw)));
  else melden('fehler', t('fwu_gescheitert', esc(TEXT[SPRACHE]['upd_' + u.ergebnis] || u.ergebnis || '?')));
}

/* Das Gateway startet erst nach dem naechsten Sync neu: warten, bis die
   Laufzeit von vorn beginnt */
async function fwWiederkommen(laufzeit, v) {
  const ende = Date.now() + 10 * 60000;
  while (Date.now() < ende) {
    await new Promise(res => setTimeout(res, 3000));
    const j = await api('status');
    /* Neustart erkannt: die Sitzung ist weg (ohne Anmeldung keine Laufzeit) oder die Laufzeit beginnt neu */
    if (j.stufe && (!j.angemeldet || j.laufzeit_s < laufzeit)) {
      Object.assign(S, { neustart: null, ms: null, msEdit: null, log: null, pruef: null, paket: null });
      await laden();
      if (v && S.status.fw === v) melden('ok', t('fwu_laeuft_jetzt', esc(v)));
      zeichnen();
      return;
    }
  }
}


/* ------------------------------------------- Sicherheit (P4a, Variante A) */

const datum = ts => new Date(ts * 1000).toLocaleString(SPRACHE === 'de' ? 'de-DE' : 'en-GB', { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' });
const kachel = (titel, inhalt) => `<div class="kachel"><small>${titel}</small><span>${inhalt}</span></div>`;
const pkt = art => `<span class="punkt ${art || ''}"></span>`;

function tresorText() {
  return `<div class="text" tabindex="0"><p>${t('tr_t1')}</p><ul><li>${t('tr_t2')}</li><li>${t('tr_t3')}</li></ul>`
    + `<p><b>${t('tr_t4')}</b> ${t('tr_t5')}</p><p><b>${t('tr_t6')}</b></p>`
    + `<ul><li>${t('tr_t7')}</li><li>${t('tr_t8')}</li><li>${t('tr_t9a')} <b>${t('tr_t9b')}</b>${t('tr_t9c')}</li><li>${t('tr_t10')}</li></ul></div>`;
}

function tresorKarte() {
  const tr = S.status.tresor;
  let h = `<section class="karte"><h2>${t('tr_titel')}</h2><p class="unter">${t('tr_unter')}</p>`;
  if (!tr) return h + `<div class="meldung info">${ICON.info}<p>${t('tr_info_ungekoppelt')}</p></div></section>`;
  if (!tr.optin) {
    h += `<div class="status-gitter">${kachel(t('tr_uebertragung'), pkt('grau') + t('tr_nicht_aktiv'))}</div>`;
    if (tr.widerruf) h += `<div class="meldung info">${ICON.info}<p>${t('tr_info_widerruf')}</p></div>`;
    return h + tresorText()
      + `<label class="haken"><input type="checkbox" id="f_haken" ${S.f.haken ? 'checked' : ''}>${t('tr_haken')}</label>`
      + `<div class="knoepfe">${knopf('tr_zustimmen', t('tr_zustimmen'), 'primaer', S.f.haken ? '' : 'disabled')}</div></section>`;
  }
  const seit = tr.optin_at ? t('tr_aktiv_seit', esc(datum(tr.optin_at))) : t('tr_aktiv');
  let info = '';
  if (tr.pin === 'keiner') {
    h += `<div class="status-gitter">${kachel(t('tr_uebertragung'), pkt() + seit)}${kachel(t('tr_server'), pkt('grau') + t('tr_wird_uebernommen'))}</div>`;
    info = `<div class="meldung info">${ICON.info}<p>${t('tr_info_wartet')}</p></div>`;
  } else if (tr.pin === 'abgelehnt' || tr.pin === 'defekt') {
    h += `<div class="status-gitter">${kachel(t('tr_uebertragung'), pkt() + seit)}${kachel(t('tr_server'), pkt('warn') + t(tr.pin === 'defekt' ? 'tr_defekt' : 'tr_abgelehnt'))}</div>`;
    info = `<div class="meldung warn">${ICON.fehler}<p>${t(tr.pin === 'defekt' ? 'tr_info_defekt' : 'tr_info_abgelehnt')}</p></div>`;
  } else {
    const offen = tr.korb > 0;
    h += `<div class="status-gitter">${kachel(t('tr_uebertragung'), pkt() + seit)}`
      + kachel(t('tr_uebertragen'), offen ? pkt('warn') + (tr.korb === 1 ? t('tr_wartet1') : t('tr_warten', tr.korb)) : pkt() + t('tr_alle')) + `</div>`;
  }
  h += info;
  if (S.rueckfrage === 'widerruf' || S.rueckfrage === 'reset') {
    const w = S.rueckfrage === 'widerruf';
    h += `<div class="rueckfrage" role="alertdialog" aria-labelledby="rf-titel"><b id="rf-titel">${t(w ? 'tr_w_titel' : 'tr_r_titel')}</b><p>${t(w ? 'tr_w_text' : 'tr_r_text')}</p>`
      + `<div class="knoepfe">${knopf('tr_frage_zu', t('abbrechen'))}${knopf(w ? 'tr_widerruf' : 'tr_reset', t(w ? 'tr_w_ja' : 'tr_r_ja'), 'gefahr-voll')}</div></div>`;
  } else {
    h += `<div class="knoepfe">${knopf('tr_frage_reset', t('tr_reset'))}${knopf('tr_frage_widerruf', t('tr_widerrufen'), 'gefahr')}</div>`;
  }
  return h + '</section>';
}

/* Passwortpruefung (zxcvbn, 1,3 MB gepackt) und Wortliste erst laden, wenn der
   Abschnitt geoeffnet wird (Spec P4a, 6) */
function skript(src) {
  /* Fernwartung: die Sandbox laedt nichts nach; der Tab liefert den Text
     (fwpw.js vom Geraet, Wortliste und zxcvbn aus der Partner-UI) */
  if (FERN) return FERN.skript(src.split('?')[0].replace(/^\//, '')).then(text => {
    const e = document.createElement('script');
    e.textContent = text;
    document.head.appendChild(e);
  });
  return new Promise((ok, fehler) => { const e = document.createElement('script'); e.src = src; e.onload = ok; e.onerror = fehler; document.head.appendChild(e); });
}
async function pwVorbereiten() {
  if (S.pw === 'bereit' || S.pw === 'laedt') return;
  S.pw = 'laedt';
  zeichnen();
  try {
    const v = encodeURIComponent(S.status.fw || '');
    await Promise.all([skript('/fwpw.js'), skript('/wortliste.js'), skript('/zxcvbn.js?v=' + v)]);
    S.pw = 'bereit';
    if (!S.f.fwpw) { S.f.fwpw = FMGwPw.vorschlag(); S.pwVorschlag = true; }
  } catch (e) { S.pw = 'ladefehler'; }
  zeichnen();
}

function pwBewertung() {
  if (S.pw !== 'bereit') return null;
  const pw = S.f.fwpw || '';
  const s = FMGwPw.staerke(pw), laenge = FMGwPw.laengeOk(pw);
  return { s, laenge, ok: s.ok && laenge, bits: Math.round(s.bits), stufe: FMGwPw.stufe(s.bits) };
}
function staerkeHtml(b) {
  if (!b) return '';
  const farbe = b.ok ? 'var(--accent)' : 'var(--warn)';
  const txt = !b.laenge ? t('fw_laenge') : b.s.ok ? t('fw_stark', b.bits) : t('fw_schwach', b.bits);
  return `<div class="spur"><i style="width:${b.stufe.anteil}%;background:${farbe}"></i></div><small class="${b.ok ? '' : 'warn'}">${txt}</small>`;
}
/* beim Tippen nur Balken und Button anpassen - ein Neuzeichnen setzte den Cursor zurueck */
function staerkeZeigen() {
  S.pwVorschlag = false;
  const b = pwBewertung(), el = document.getElementById('pw-staerke'), k = document.querySelector('[data-aktion="fw_speichern"]');
  if (el) el.innerHTML = staerkeHtml(b);
  if (k) k.disabled = !(b && b.ok);
  const hl = document.getElementById('pw-hilfe');
  if (hl) hl.textContent = t('fw_hilfe_eigen');
}

/* Schalter "Fernwartung erlaubt" (Spec P4b, 7; Variante 1 der Einrichtungsseite)
   und die Zeile zur offenen Sitzung. Ohne Passwort nicht bedienbar. */
function riegel(fw) {
  if (!fw) return '';
  const an = !!fw.erlaubt, aus = !fw.gesetzt || !!S.busy;
  let h = `<div class="riegel"><button type="button" class="schalter ${an ? '' : 'aus'}" role="switch" aria-checked="${an}" data-aktion="riegel" ${aus ? 'disabled' : ''}>`
    + `<span class="spur"></span>${t('fw_erlaubt')}</button><p class="hilfe">${t(FERN ? 'fern_riegel' : fw.gesetzt ? 'fw_erlaubt_hilfe' : 'fw_erlaubt_ohne_pw')}</p></div>`;
  const s = fw.sitzung;
  if (s && s.offen) {
    h += `<div class="meldung info">${ICON.info}<p>${s.ablauf ? t('fw_offen', esc(uhrzeit(s.seit)), esc(uhrzeit(s.ablauf))) : t('fw_offen_dauerhaft', esc(uhrzeit(s.seit)))}</p></div>`;
  }
  return h;
}

function pwKarte() {
  const tr = S.status.tresor;
  let h = `<section class="karte"><h2>${t('fw_titel')}</h2><p class="unter">${t('fw_unter')}</p>`;
  if (!tr) return h + `<div class="meldung info">${ICON.info}<p>${t('fw_ungekoppelt')}</p></div></section>`;
  const gesetzt = !!tr.fw_pw;
  const imTresor = !gesetzt ? '–' : !tr.optin ? pkt('grau') + t('fw_tr_aus') : tr.korb > 0 || tr.pin !== 'ok' ? pkt('warn') + t('fw_tr_wartet') : pkt() + t('fw_tr_uebertragen');
  h += `<div class="status-gitter">${kachel(t('fw_passwort'), gesetzt ? pkt() + t('fw_vergeben') : pkt('aus') + t('fw_nicht_vergeben'))}${kachel(t('fw_im_tresor'), imTresor)}</div>`;
  h += riegel(S.status.fernwartung);
  /* Nach der Ableitung einmal zum Kopieren (Spec P4b 14): volle Breite, damit
     moeglichst viel vom Passwort zu sehen ist. Nur der Browser kennt es noch. */
  if (S.pwKopie) {
    return h + `<div class="meldung ok">${ICON.ok}<p>${t('fw_fertig_meldung')}</p></div>`
      + `<div class="kopie"><label for="f_kopie">${t('fw_kopie_titel')}</label><input id="f_kopie" class="mono" type="text" readonly value="${esc(S.pwKopie)}">`
      + `<p class="hilfe">${t('fw_kopie_hilfe')}</p></div>`
      + `<div class="knoepfe">${knopf('fw-kopieren', S.kopiert ? t('kopiert') : t('kopieren'))}${knopf('fw-fertig', t('fertig'), 'primaer')}</div></section>`;
  }
  const st = S.pwStand;
  if (st && st.laeuft) {
    return h + `<div class="fortschritt" role="progressbar" aria-valuenow="${st.prozent}" aria-valuemin="0" aria-valuemax="100"><div class="spur"><i style="width:${st.prozent}%"></i></div>`
      + `<div><span>${t('fw_leitet')}</span><span>${st.prozent} %</span></div></div><p class="hilfe">${t('fw_dauer')}</p></section>`;
  }
  let form;
  if (S.pw === 'ladefehler') {
    form = `<div class="meldung fehler">${ICON.fehler}<p>${t('fw_ladefehler')}</p></div>`;
  } else if (S.pw !== 'bereit') {
    form = `<div class="fortschritt"><div class="spur"><i class="laufend"></i></div><div><span>${t('fw_laedt')}</span><span></span></div></div>`;
  } else {
    const b = pwBewertung();
    form = `<div class="feld"><label for="f_fwpw">${gesetzt ? t('fw_neu') : t('fw_passwort')}</label><div class="mit-knopf">`
      + `<input id="f_fwpw" data-feld="fwpw" class="mono" value="${f('fwpw')}" autocomplete="new-password" spellcheck="false" autocapitalize="off">`
      + `<button type="button" class="icon-btn" data-aktion="fw_vorschlag" aria-label="${t('fw_vorschlag')}" title="${t('fw_vorschlag')}">${ICON.wuerfel}</button></div></div>`
      + `<div class="staerke" id="pw-staerke" aria-live="polite">${staerkeHtml(b)}</div>`
      + `<p class="hilfe" id="pw-hilfe">${t(S.pwVorschlag ? 'fw_hilfe_vorschlag' : 'fw_hilfe_eigen')}</p>`
      + (S.rueckfrage === 'fw'
        ? `<div class="rueckfrage" role="alertdialog" aria-labelledby="rf-titel"><b id="rf-titel">${t('fw_rf_titel')}</b><p>${t(FERN ? 'fern_fw_rf_text' : 'fw_rf_text')}</p>`
          + `<div class="knoepfe">${knopf('fw-frage-zu', t('abbrechen'))}${knopf('fw_ja', t('fw_rf_ja'), 'gefahr-voll')}</div></div>`
        : `<div class="knoepfe">${knopf('fw_speichern', t('fw_speichern'), 'primaer', b && b.ok ? '' : 'disabled')}</div>`);
  }
  if (gesetzt) h += `<details class="mehr" ${S.f.fwOffen ? 'open' : ''}><summary data-aktion="fw_offen">${t('fw_neu_vergeben')}</summary><div class="mehr-inhalt">${form}</div></details>`;
  else h += form;
  return h + '</section>';
}

const AKTION_SICHER = {
  tr_frage_widerruf: () => { S.rueckfrage = 'widerruf'; },
  tr_frage_reset: () => { S.rueckfrage = 'reset'; },
  tr_frage_zu: () => { S.rueckfrage = null; },
  async tr_zustimmen() {
    const j = await api('tresor', { aktion: 'zustimmen', haken: S.f.haken ? 1 : 0, textversion: 1 });
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    S.f.haken = false;
    melden('ok', t('tr_m_zustimmung'));
    await laden();
  },
  async tr_widerruf() {
    const j = await api('tresor', { aktion: 'widerrufen' });
    S.rueckfrage = null;
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    melden('ok', t('tr_m_widerruf'));
    await laden();
  },
  async tr_reset() {
    const j = await api('tresor', { aktion: 'zuruecksetzen' });
    S.rueckfrage = null;
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    melden('ok', t('tr_m_reset'));
    await laden();
  },
  fw_vorschlag: () => { S.f.fwpw = FMGwPw.vorschlag(); S.pwVorschlag = true; },
  fw_offen: () => { S.f.fwOffen = !S.f.fwOffen; },
  'fw-frage-zu': () => { S.rueckfrage = null; },
  async fw_ja() { S.rueckfrage = null; await fwSpeichern(); },
  async 'fw-kopieren'() {
    const el = document.getElementById('f_kopie');
    try { await navigator.clipboard.writeText(S.pwKopie); } catch (e) { if (el) { el.select(); document.execCommand('copy'); } }
    S.kopiert = true;
  },
  'fw-fertig': () => { S.pwKopie = null; S.kopiert = false; },
  'adm-form': () => { S.admForm = true; S.meldungen = []; Object.assign(S.f, { aalt: '', aneu: '', awdh: '' }); },
  'adm-abbrechen': () => { S.admForm = false; S.meldungen = []; Object.assign(S.f, { aalt: '', aneu: '', awdh: '' }); },
  'adm-auge': () => { S.admAuge = !S.admAuge; },
  async 'adm-speichern'() {
    if ((S.f.aneu || '') !== (S.f.awdh || '')) { melden('fehler', t('pw_ungleich')); return; }
    const j = await api('admin/aendern', { alt: S.f.aalt || '', neu: S.f.aneu || '' });
    if (!j.ok) {
      melden('fehler', j.fehler === 'gesperrt' ? t('gesperrt_s', j.sekunden) : j.fehler === 'falsch' ? t('adm_falsch') : esc(fehlertext(j)));
      return;
    }
    S.admForm = false;
    Object.assign(S.f, { aalt: '', aneu: '', awdh: '' });
    melden('ok', t('adm_geaendert'));
  },
  async fw_speichern() {
    const b = pwBewertung();
    if (!b || !b.ok) return;
    /* Eine offene Sitzung wurde mit dem alten Passwort geoeffnet und endet */
    const fw = S.status.fernwartung;
    if (fw && fw.sitzung && fw.sitzung.offen) { S.rueckfrage = 'fw'; return; }
    await fwSpeichern();
  }
};

async function fwSpeichern() {
  {
    let j;
    try {
      /* Fernwartung: mit K verschluesselt (pass_k); die Sitzung endet nach dem Speichern */
      j = await api('fernwartung/passwort', FERN ? { pass_k: await FERN.verschluesseln(S.f.fwpw) } : { box: await box(S.f.fwpw) });
    } catch (e) { j = { ok: false, fehler: FERN ? 'fern_ohne_k' : 'verbindung' }; }
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    if (FERN) FERN.endet('passwort', S.f.fwpw);   /* der Tab zeigt es nach dem Ende zum Kopieren */
    S.pwStand = { laeuft: true, prozent: 0 };
    zeichnen();
    /* Ableitung von K (rund eine halbe Minute) - Stand abfragen */
    for (let i = 0; i < 180; i++) {
      await new Promise(res => setTimeout(res, 1000));
      const st = await api('fernwartung/passwort');
      if (st._status === 200) { S.pwStand = st; zeichnen(); }
      if (st._status === 200 && !st.laeuft) break;
    }
    const st = S.pwStand || {};
    S.pwStand = null;
    if (!st.fertig) { melden('fehler', t('fw_fehler')); return; }
    S.pwKopie = S.f.fwpw;
    S.kopiert = false;
    S.f.fwpw = FMGwPw.vorschlag();
    S.pwVorschlag = true;
    S.f.fwOffen = false;
    await laden();
  }
}

/* -------------------------------------------------------------- Zeichnen */

function neustartKarte() {
  const n = S.neustart;
  let h = `<section class="karte"><h2>${t('neustart_titel')}</h2><div class="lauf"><div class="kreis" aria-hidden="true"></div><div>${n.text}</div></div>`;
  if (n.ip) {
    h += `<dl class="ergebnis"><dt>${t('adresse')}</dt><dd>http://${esc(n.ip)}/</dd><dt>${t('name')}</dt><dd>http://${esc(n.mdns || '')}/</dd></dl>`;
  }
  if (n.link) h += `<div class="knoepfe" style="justify-content:center"><a class="btn primaer" href="${esc(n.link)}">${t('nb_zur_adresse')}</a></div>`;
  return h + '</section>';
}

function zeichnen() {
  const s = S.status;
  if (!s || !s.stufe) { app.innerHTML = `<div class="meldungen"><div class="meldung fehler">${ICON.fehler}<p>${t('keine_verbindung')}</p></div></div>`; return; }
  /* Nach Uebernehmen oder Update: nur noch die Abschlusskarte. Bis zum
     Neustart vergehen einige Sekunden; Eingaben dort gingen verloren. */
  const menu = menueModus();
  app.classList.toggle('breit', menu && !S.neustart);
  if (S.neustart) { app.innerHTML = kopf() + neustartKarte(); return; }
  let h = kopf();
  const taster = s.stufe > 1 && s.ap && s.ap.offen;
  /* Abschnitt: von Hand gewaehlt, sonst im Taster-Modus Netz, im Menue die
     Uebersicht, in der Einrichtung der naechste offene Schritt. */
  const abschnitt = S.abschnitt || (taster ? 'netz' : menu ? 'uebersicht' : s.stufe === 2 && s.gekoppelt ? 'ms' : 'gateway');
  const gwFertig = !!s.gekoppelt, msFertig = (s.miniserver || 0) > 0;
  if (s.stufe === 1) h += stepper('netz', [false, false, false], false);
  else if (s.stufe === 2 && !s.admin_gesetzt) h += stepper('gateway', [true, false, false], false);
  else if (s.angemeldet && !menu) h += stepper(abschnitt, [true, gwFertig, msFertig, !!(s.tresor && s.tresor.fw_pw)], true);
  /* Mit dem Netzformular stehen die Meldungen unter "Verbindung testen" (netzKarte):
     auf dem Handy sah man sie oben nicht, ohne zurueckzuscrollen. */
  const netzSichtbar = s.stufe === 1 || (taster && ((s.ueber_ap && !s.angemeldet) || (s.angemeldet && abschnitt === 'netz')));
  if (!netzSichtbar) h += meldungen();
  if (taster && s.ap.rest_s > 0) {
    h += `<div class="meldungen"><div class="meldung info">${ICON.info}<p>${(s.angemeldet || s.ueber_ap) ? t('ap_offen_s', '<span class="uhr" id="ap-rest">' + minuten(s.ap.rest_s) + '</span>') : t('ap_offen_anmelden')}</p></div></div>`;
  }
  if (s.stufe === 1) h += netzKarte(false);
  /* Ueber das Einrichtungs-WLAN gibt es keine Anmeldung (Klartext ueber ein
     WLAN mit bekanntem Passwort) - dort nur das Netzformular mit Admin-Feld. */
  else if (taster && s.ueber_ap && !s.angemeldet) h += netzKarte(true);
  else if (s.stufe === 2 && !s.admin_gesetzt) h += adminKarte();
  else if (!s.angemeldet) h += anmeldeKarte();
  else if (menu) h += `<div class="menue-rahmen">${menue(abschnitt)}<div class="inhalt">${menueInhalt(abschnitt, taster)}</div></div>`;
  else {
    if (abschnitt === 'netz') h += taster ? netzKarte(true) : netzInfoKarte();
    else if (abschnitt === 'ms') h += msKarte();
    else if (abschnitt === 'sicher') h += tresorKarte() + pwKarte();
    else {
      h += geraetKarte() + koppelKarte();
    }
    h += `<div class="knoepfe">${knopf('abmelden', t('abmelden'))}</div>`;
  }
  h += fuss();
  const fokus = document.activeElement && document.activeElement.id;
  /* Das Neuzeichnen ersetzt das Protokoll - Leseposition behalten, nach dem Laden ans Ende */
  const alt = document.getElementById('log-inhalt'), pos = alt ? alt.scrollTop : 0;
  app.innerHTML = h;
  const log = document.getElementById('log-inhalt');
  if (log) log.scrollTop = S.logUnten ? log.scrollHeight : pos;
  S.logUnten = false;
  if (fokus && document.getElementById(fokus)) document.getElementById(fokus).focus();
}

async function laden() {
  S.status = await api('status');
  if (S.status.angemeldet && S.f.gname === undefined) S.f.gname = S.status.geraet || '';
  zeichnen();
  if (S.status.stufe === 1 || (S.status.ap && S.status.ap.offen && (S.status.angemeldet || S.status.ueber_ap))) {
    if (S.netze === null && !S.scant) scannen();
    if (!S.test) {
      const j = await api('netz/test');
      if (j.ok && j.zustand === 'ok') { S.test = j; zeichnen(); }
    }
  }
  if (S.status.angemeldet && S.status.stufe > 1 && S.ms === null) msLaden();
}

async function scannen() {
  S.scant = true;
  zeichnen();
  const j = await api('wlan/scan');
  S.scant = false;
  S.netze = j.ok ? j.netze : [];
  if (!j.ok) melden('fehler', esc(fehlertext(j)));
  zeichnen();
}

async function msLaden() {
  const j = await api('miniserver');
  S.ms = j.ok ? j.liste : [];
  zeichnen();
}

async function logLaden() {
  const j = await api('protokoll');
  if (!j.ok) { melden('fehler', esc(fehlertext(j))); zeichnen(); return; }
  S.log = { text: j.text || '', zeit: Date.now() / 1000 };
  S.logUnten = true;
  zeichnen();
}

/* Netz pruefen: laeuft auf dem Geraet im Hintergrund (bis rund 30 s), die
   Seite fragt nach - eine wartende Antwort hielte den Webserver fest. */
async function pruefen() {
  if (S.pruef && S.pruef.laeuft) return;
  S.pruef = Object.assign({}, S.pruef, { laeuft: true });
  zeichnen();
  const st = await api('netzpruefung', {});
  /* Ging nur die Antwort verloren (Status 0), laeuft die Pruefung vielleicht doch. */
  if (!st.ok && st._status !== 0) { S.pruef.laeuft = false; melden('fehler', esc(fehlertext(st))); zeichnen(); return; }
  const ende = Date.now() + 60000;
  while (Date.now() < ende) {
    await new Promise(res => setTimeout(res, 1500));
    const j = await api('netzpruefung');
    if (j.ok && !j.laeuft) { S.pruef = { laeuft: false, zeit: j.zeit, ergebnis: j.ergebnis }; zeichnen(); return; }
  }
  S.pruef.laeuft = false;
  melden('fehler', t('pr_fehler'));
  zeichnen();
}

/* Nach dem Neustart: warten, bis das Gateway wieder antwortet, dann neu laden */
async function wiederkommen(sekunden) {
  await new Promise(res => setTimeout(res, 8000));
  for (let i = 0; i < Math.ceil((sekunden || 120) / 3); i++) {
    const j = await api('status');
    if (j.stufe) {
      const netz = S.abschnitt === 'netz';
      Object.assign(S, { neustart: null, ms: null, msEdit: null, abschnitt: null, log: null, pruef: null, nb: null, npZu: false });
      await laden();
      if (netz && menueModus()) { S.abschnitt = 'netz'; nbLaden(); }
      return;
    }
    await new Promise(res => setTimeout(res, 3000));
  }
}

/* -------------------------------------------------------------- Aktionen */

const AKTION = {
  ...AKTION_SICHER,
  'meldung-zu': el => { S.meldungen.splice(+el.dataset.i, 1); },
  abschnitt: el => {
    S.abschnitt = el.dataset.wert; S.meldungen = []; S.rueckfrage = null;
    if (S.abschnitt === 'ms' && S.ms === null) msLaden();
    if (S.abschnitt === 'sicher') { pwVorbereiten(); S.admForm = false; }
    if (S.abschnitt === 'netz' && menueModus() && !(S.status.ap && S.status.ap.offen)) nbLaden();
    if (S.abschnitt === 'log') logLaden();
    if (S.abschnitt === 'pruefen' && !S.pruef) pruefen();
    if (S.abschnitt === 'uebersicht') laden();   /* Kacheln frisch */
  },
  'ms-frage': () => { S.rueckfrage = 'ms'; },
  'ms-frage-zu': () => { S.rueckfrage = null; },
  'ns-frage': () => { S.rueckfrage = 'neustart'; },
  'ns-frage-zu': () => { S.rueckfrage = null; },
  async log() { await logLaden(); },
  pruefen: () => { pruefen(); },
  async riegel() {
    const fw = S.status.fernwartung;
    const j = await api('fernwartung/riegel', { erlaubt: !fw.erlaubt });
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    S.status.fernwartung = { gesetzt: j.gesetzt, erlaubt: j.erlaubt, sitzung: j.sitzung };
  },
  async neustart() {
    const j = await api('neustart', {});
    S.rueckfrage = null;
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    S.meldungen = [];
    if (FERN) { S.neustart = { text: t('fern_ns') }; FERN.endet('neustart'); return; }
    S.neustart = { text: t('ns_laeuft') };
    wiederkommen();
  },
  'np-zu': () => { S.npZu = true; },
  'nb-modus': el => { S.nbModus = el.dataset.wert; S.rueckfrage = null; if (S.nbModus === 'wlan' && S.netze === null && !S.scant) scannen(); },
  'nb-dhcp': () => { S.nbDhcp = !S.nbDhcp; S.rueckfrage = null; },
  'nb-scan': () => { scannen(); },
  'nb-netz': el => { S.f.nssid = el.dataset.ssid; S.f.npw = ''; setTimeout(() => { const p = document.getElementById('f_npw'); if (p) p.focus(); }, 0); },
  'nb-frage': () => { S.meldungen = []; S.rueckfrage = 'netz'; },
  'nb-frage-zu': () => { S.rueckfrage = null; },
  async 'nb-uebernehmen'() {
    const r = nbWerte();
    try {
      if (r.modus === 'wlan' && S.f.npw) { if (FERN) r.pass_k = await FERN.verschluesseln(S.f.npw); else r.pass_box = await box(S.f.npw); }
    } catch (e) { melden('fehler', esc(e.message)); return; }
    const j = await api('netz', r);
    S.rueckfrage = null;
    if (!j.ok) {
      const namen = { ip: t('ip'), maske: t('maske'), gateway: t('nb_router'), dns: t('dns'), ssid: t('wlan_name'), pass: t('wlan_pw'), modus: t('verbindung_l') };
      melden('fehler', j.fehler === 'ungueltig' && j.feld ? t('nb_feld', esc(namen[j.feld] || j.feld)) : esc(fehlertext(j)));
      return;
    }
    const mdns = S.status.netz && S.status.netz.mdns;
    const ziel = r.modus === 'lan' && !r.dhcp ? r.ip : mdns;
    if (FERN) { S.neustart = { text: t('fern_nb') }; S.meldungen = []; FERN.endet('netz'); return; }
    S.neustart = { text: `<b>${t('nb_warten')}</b><div class="hilfe">${t('nb_warten_text', esc('http://' + ziel + '/'))}</div>`, link: 'http://' + ziel + '/' };
    S.meldungen = [];
    S.f.npw = '';
    wiederkommen(420);
  },
  modus: el => { S.modus = el.dataset.wert; S.test = null; },
  dhcp: () => { S.dhcp = !S.dhcp; },
  scan: () => { scannen(); },
  netz: el => { S.f.ssid = el.dataset.ssid; setTimeout(() => { const p = document.getElementById('f_pw'); if (p) p.focus(); }, 0); },
  'test-zurueck': () => { S.test = null; },
  async test() {
    let r = { modus: S.modus };
    /* Taster-Modus ueber das Einrichtungs-WLAN: alles in ein Paket */
    const imPaket = S.status.stufe > 1 && !S.status.angemeldet;
    try {
      if (S.modus === 'wlan') {
        r.ssid = (S.f.ssid || '').trim();
        if (imPaket) { if (S.f.pw) r.pass = S.f.pw; }
        else if (S.f.pw) r.pass_box = await box(S.f.pw);
      } else {
        r.dhcp = S.dhcp;
        if (!S.dhcp) Object.assign(r, { ip: (S.f.ip || '').trim(), maske: (S.f.maske || '').trim(), gateway: (S.f.gw || '').trim(), dns: (S.f.dns || '').trim() });
      }
      if (imPaket) r = await paket(Object.assign(r, { admin: S.f.admin || '' }));
    } catch (e) { melden('fehler', esc(e.message)); return; }
    S.meldungen = [];
    S.test = 'laeuft';
    zeichnen();
    const start = await api('netz/test', r);
    /* Ging nur die Antwort verloren (Status 0), laeuft der Test vielleicht doch. */
    if (!start.ok && start._status !== 0) { S.test = null; melden('fehler', esc(fehlertext(start))); return; }
    const ende = Date.now() + 45000;
    let j = null;
    while (Date.now() < ende) {
      await new Promise(res => setTimeout(res, 1500));
      const e = await api('netz/test');
      if (e.ok && (e.zustand === 'ok' || e.zustand === 'fehler')) { j = e; break; }
    }
    if (!j) { S.test = null; melden('fehler', esc(FEHLER[SPRACHE].keine_antwort)); return; }
    if (j.zustand === 'fehler') { S.test = { zustand: 'fehler' }; melden('fehler', '<b>' + esc(fehlertext(j)) + '</b>'); return; }
    S.test = j;
    melden('ok', `<b>${t('ok_titel')}</b> ${t('ok_unter')}`);
  },
  async uebernehmen() {
    let rumpf = {};
    try {
      if (S.status.stufe > 1 && !S.status.angemeldet) rumpf = await paket({ admin: S.f.admin || '' });
    } catch (e) { melden('fehler', esc(e.message)); return; }
    const u = await api('netz/uebernehmen', rumpf);
    if (u.ok) {
      S.neustart = { text: t('gespeichert_neustart'), ip: S.test && S.test.ip, mdns: S.test && S.test.mdns };
      S.meldungen = [];
    } else {
      melden('fehler', esc(fehlertext(u)));
    }
    S.test = null;
  },
  async admin() {
    if ((S.f.a1 || '') !== (S.f.a2 || '')) { melden('fehler', t('pw_ungleich')); return; }
    const j = await api('admin', { passwort: S.f.a1 || '' });
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    S.f.a1 = S.f.a2 = '';
    S.meldungen = [];
    await laden();
  },
  async anmelden() {
    const j = await api('anmelden', { passwort: S.f.lp || '' });
    if (!j.ok) { melden('fehler', j.fehler === 'gesperrt' ? t('gesperrt_s', j.sekunden) : esc(fehlertext(j))); return; }
    S.f.lp = '';
    S.meldungen = [];
    await laden();
  },
  async 'fern-ende'() { await FERN.beenden(); },
  async abmelden() {
    await api('abmelden', {});
    Object.assign(S, { ms: null, msEdit: null, meldungen: [], abschnitt: null, rueckfrage: null, log: null, pruef: null });
    await laden();
  },
  async geraet() {
    const j = await api('geraet', { name: (S.f.gname || '').trim() });
    melden(j.ok ? 'ok' : 'fehler', j.ok ? t('gespeichert') : esc(fehlertext(j)));
  },
  async koppeln() {
    const start = await api('kopplung', { code: (S.f.code || '').trim(), neu: !!S.status.gekoppelt });
    /* Ging nur die Antwort verloren (Status 0), laeuft die Kopplung vielleicht doch. */
    if (!start.ok && start._status !== 0) { melden('fehler', esc(fehlertext(start))); return; }
    const ende = Date.now() + 90000;
    let j = null;
    while (Date.now() < ende) {
      await new Promise(res => setTimeout(res, 1500));
      const e = await api('kopplung');
      if (e.ok && e.zustand === 'ok') { j = e; break; }
      if (e.zustand === 'fehler') { melden('fehler', esc(fehlertext(e))); return; }
    }
    if (!j) { melden('fehler', esc(FEHLER[SPRACHE].keine_antwort_kop)); return; }
    S.f.code = '';
    if (S.status.stufe === 2) S.abschnitt = 'ms';   /* naechster Schritt: Miniserver */
    melden('ok', `<b>${t('gekoppelt_als', esc(j.name || j.site), j.partner ? t('bei', esc(j.partner)) : '')}</b>`);
    await laden();
  },
  'ms-neu': () => { S.msEdit = { neu: true }; S.rueckfrage = null; Object.assign(S.f, { mname: '', mip: '', mport: '80', mports: '443', mhttps: '1', muser: '', mpw: '' }); },
  'ms-bearbeiten': el => {
    const m = S.ms.find(x => x.msno === +el.dataset.msno);
    S.msEdit = { msno: m.msno };
    S.rueckfrage = null;
    Object.assign(S.f, { mname: m.name, mip: m.ip, mport: String(m.port), mports: String(m.port_https), mhttps: m.https ? '1' : '0', muser: m.user, mpw: '' });
  },
  'ms-abbrechen': () => { S.msEdit = null; S.rueckfrage = null; },
  async 'ms-loeschen'() {
    S.rueckfrage = null;
    const j = await api('miniserver', { aktion: 'loeschen', msno: S.msEdit.msno });
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    S.msEdit = null;
    await msLaden();
    await laden();
  },
  async 'ms-test'() {
    let w;
    try { w = await msWerte(); } catch (e) { melden('fehler', esc(e.message)); return; }
    const j = await api('miniserver/test', w);
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    if (j.umleitung_https) { melden('warn', `<b>${t('ms_umleitung')}</b>`); S.f.mhttps = '1'; }
    else if (j.anmeldung) melden(j.admin ? 'ok' : 'warn', t(j.admin ? 'ms_ok' : 'ms_kein_admin', esc(j.firmware || '?')));
    else if (j.status === 401) melden('fehler', t('ms_401'));
    else melden('fehler', j.erreichbar ? t('ms_http', j.status) : t('ms_weg'));
  },
  async 'ms-speichern'() {
    let w;
    try { w = await msWerte(); } catch (e) { melden('fehler', esc(e.message)); return; }   /* Fernwartung ohne K */
    const j = await api('miniserver', Object.assign({ aktion: 'speichern' }, w));
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    melden('ok', t('ms_gespeichert', j.msno));
    S.msEdit = null;
    await msLaden();
    await laden();
  },
  'fwu-frage': () => { S.meldungen = []; S.rueckfrage = 'fwu'; },
  'fwu-frage-zu': () => { S.rueckfrage = null; },
  /* Nur nachsehen (Button neben "Verfuegbar") - installiert nichts */
  async 'fwu-suchen'() {
    const vorher = (S.status.update || {}).geprueft;
    S.meldungen = [];
    const j = await api('update', { suchen: true });
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    const ende = Date.now() + 60000;
    while (Date.now() < ende) {
      await new Promise(res => setTimeout(res, 1500));
      const st = await api('status');
      if (!st.stufe) continue;
      S.status = st;
      const u = st.update || {};
      if (!u.sucht && u.geprueft !== vorher) {
        if (u.pruef_fehler) melden('fehler', t('fwu_such_fehler', esc(TEXT[SPRACHE]['upd_' + u.pruef_fehler] || u.pruef_fehler)));
        else if (!u.verfuegbar) melden('ok', t('fwu_ist_aktuell', esc(st.fw)));
        return;
      }
    }
    melden('fehler', t('fwu_such_fehler', esc(fehlertext({ fehler: 'fern_zeit' }))));
  },
  async 'fwu-ja'() {
    const vorher = (S.status.update || {}).ts;
    const j = await api('update', {});
    S.rueckfrage = null;
    if (!j.ok) { melden('fehler', esc(fehlertext(j))); return; }
    S.fw = { quelle: 'update' };
    zeichnen();
    await fwErgebnis(await fwVerfolgen(vorher), 'update');
  },
  'sfw-zu': () => { S.paket = null; },
  async 'sfw-ja'() {
    const k = S.paket;
    if (!k || !k.datei || k.fehler) return;
    const vorher = (S.status.update || {}).ts;
    S.meldungen = [];
    S.fw = { quelle: 'datei', phase: 'hoch', ab: 0, gesamt: k.datei.size };
    zeichnen();
    const stand = ab => { if (S.fw) { S.fw.ab = ab; zeichnen(); } };
    if (!FERN) {
      const j = await hochladenLokal(k.datei, stand);
      if (!j.ok) { S.fw = null; S.paket = null; melden('fehler', esc(fehlertext(j))); return; }
      await fwErgebnis({ ergebnis: 'neustart', letzte: k.v || 'dev' }, 'datei');
      return;
    }
    const r = await FERN.paket(k.datei, stand);
    if (!r || !r.ok) { S.fw = null; S.paket = null; melden('fehler', esc(fehlertext({ fehler: r && r.fehler, _status: 502 }))); return; }
    S.fw.phase = 'server';
    zeichnen();
    const j = await api('update', { paket: r.id });
    if (!j.ok) { S.fw = null; S.paket = null; melden('fehler', esc(fehlertext(j))); return; }
    await fwErgebnis(await fwVerfolgen(vorher), 'datei');
  }
};

async function msWerte() {
  const r = { name: (S.f.mname || '').trim(), ip: (S.f.mip || '').trim(), port: +S.f.mport || 80, port_https: +S.f.mports || 443,
              https: S.f.mhttps === '1', user: (S.f.muser || '').trim() };
  if (S.f.mpw && new TextEncoder().encode(S.f.mpw).length > 63) throw new Error(FEHLER[SPRACHE].pass_lang);
  if (S.f.mpw && FERN) r.pass_k = await FERN.verschluesseln(S.f.mpw);
  else if (S.f.mpw) r.pass = S.f.mpw;
  if (S.msEdit && S.msEdit.msno) r.msno = S.msEdit.msno;
  return r;
}

app.addEventListener('input', e => { const n = e.target.dataset && e.target.dataset.feld; if (n) S.f[n] = e.target.value; if (n === 'fwpw') staerkeZeigen(); });
app.addEventListener('change', e => {
  if (e.target.id === 'f_sfw') {
    const d = e.target.files[0];
    S.paket = null;
    if (d) paketLesen(d).then(k => { S.paket = k; zeichnen(); });
    return;
  }
  const n = e.target.dataset && e.target.dataset.feld;
  if (n) S.f[n] = e.target.value;
  if (e.target.id === 'f_haken') { S.f.haken = e.target.checked; zeichnen(); }
});
app.addEventListener('click', async e => {
  const el = e.target.closest('[data-aktion]');
  if (!el || el.disabled) return;
  const a = el.dataset.aktion, fn = AKTION[a];
  if (!fn) return;
  if (fn.constructor.name === 'AsyncFunction') {
    if (S.busy) return;
    S.busy = a;
    zeichnen();
    try { await fn(el); } finally { S.busy = null; zeichnen(); }
  } else {
    fn(el);
    zeichnen();
  }
});
app.addEventListener('keydown', e => {
  if (e.key !== 'Enter' || e.target.tagName !== 'INPUT') return;
  const k = e.target.closest('.karte') && e.target.closest('.karte').querySelector('.btn.primaer');
  if (k && !k.disabled) k.click();
});

/* Taster-Modus: Restzeit des Einrichtungs-WLANs mitlaufen lassen. */
setInterval(() => {
  const el = document.getElementById('ap-rest');
  if (!el || !S.status || !S.status.ap || S.status.ap.rest_s <= 0) return;
  S.status.ap.rest_s--;
  el.textContent = minuten(S.status.ap.rest_s);
}, 1000);

laden();
