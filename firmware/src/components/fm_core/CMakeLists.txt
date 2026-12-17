idf_component_register(SRCS "fm_b64.c" "fm_ed.c" "fm_sig.c" "fm_cert.c" "fm_code.c" "fm_catalog.c" "fm_jobs.c" "fm_meldung.c"
                            "fm_events.c" "fm_spool.c" "fm_record.c" "fm_version.c" "fm_gwindex.c"
                            "fm_crc32.c" "fm_7zkey.c" "fm_bkcat.c" "fm_bkfehl.c" "fm_cron.c" "fm_7z.c" "fm_sfx1.c" "fm_bkplan.c"
                            "fm_gross.c" "fm_loxcc.c" "fm_zipstrom.c" "fm_loxplan.c" "fm_projektstrom.c" "fm_stueck.c" "fm_chart.c" "fm_chartliste.c" "fm_wa.c" "fm_tresor.c" "fm_rpc.c" "fm_ringlog.c" "fm_absturz.c" "fm_netz.c" "fm_selftest.c" "fm_firewall.c"
                       INCLUDE_DIRS "."
                       REQUIRES json espressif__libsodium espressif__expat)
