# Wortliste und zxcvbn kommen aus der Partner-UI (server/ui/assets). Ohne den
# Server-Ordner, etwa im oeffentlichen Repo SmartFleet-Gateway, liegen dieselben
# Dateien als Kopie in extern/.
set(FM_ASSETS "${CMAKE_CURRENT_LIST_DIR}/../../../../server/ui/assets")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/extern/vault-zxcvbn.js")
    set(FM_ASSETS "${CMAKE_CURRENT_LIST_DIR}/extern")
endif()

idf_component_register(SRCS "fm_web.c" "fm_box.c" "fm_auth.c"
                       INCLUDE_DIRS "."
                       EMBED_TXTFILES "www/index.html" "www/app.js" "www/nacl-fast.min.js" "www/fwpw.js"
                                      "${FM_ASSETS}/vault-wortliste.js"
                       REQUIRES esp_http_server esp_netif esp_timer app_update json mbedtls
                                espressif__libsodium fm_core fm_net fm_agent)

# zxcvbn der Partner-UI (Spec P4a, 8): dieselbe Datei, beim Bauen gepackt
# (gzip, ohne Zeitstempel - reproduzierbar) und mit Content-Encoding: gzip
# ausgeliefert. Eine Quelle fuer Partner-UI und Gateway.
set(ZX_SRC "${FM_ASSETS}/vault-zxcvbn.js")
set(ZX_GZ "${CMAKE_CURRENT_BINARY_DIR}/zxcvbn.js.gz")
idf_build_get_property(python PYTHON)
add_custom_command(OUTPUT "${ZX_GZ}"
    COMMAND ${python} -c "import gzip,shutil,sys; s=open(sys.argv[1],'rb'); d=open(sys.argv[2],'wb'); g=gzip.GzipFile(filename='',mode='wb',compresslevel=9,fileobj=d,mtime=0); shutil.copyfileobj(s,g); g.close(); d.close()" "${ZX_SRC}" "${ZX_GZ}"
    DEPENDS "${ZX_SRC}" VERBATIM)
add_custom_target(fm_web_zxcvbn DEPENDS "${ZX_GZ}")
target_add_binary_data(${COMPONENT_LIB} "${ZX_GZ}" BINARY DEPENDS fm_web_zxcvbn)
