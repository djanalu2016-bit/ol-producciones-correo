cmake_minimum_required(VERSION 3.16)
project(correo_ol LANGUAGES CXX)

# Sin dependencias externas: el ejecutable lleva la biblioteca de C++ dentro.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
  add_compile_options(/utf-8 /W3 /EHsc /MP)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX UNICODE _UNICODE)
endif()

set(CORE_SOURCES
  src/core/util.cpp
  src/core/net.cpp
  src/core/stream_plain.cpp
  src/core/message.cpp
  src/core/imap.cpp
  src/core/smtp.cpp
  src/core/account.cpp
  src/core/oauth.cpp
  src/core/service.cpp
  src/core/sha256.cpp
  src/core/manifest.cpp
  src/core/rsa_verify.cpp
  src/core/update_pubkey.cpp
)
if(WIN32)
  list(APPEND CORE_SOURCES src/core/stream_tls_schannel.cpp)
else()
  list(APPEND CORE_SOURCES src/core/stream_tls_openssl.cpp)
endif()

add_library(correo_core STATIC ${CORE_SOURCES})
target_include_directories(correo_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/core)

if(WIN32)
  target_link_libraries(correo_core PUBLIC ws2_32 secur32 crypt32)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(correo_core PUBLIC Threads::Threads)
  find_path(OSSL_INCLUDE_DIR openssl/ssl.h PATHS /usr/include /usr/include/node /usr/local/include)
  find_library(OSSL_SSL_LIB NAMES ssl libssl.so.3 PATHS /usr/lib/x86_64-linux-gnu /usr/lib /usr/local/lib)
  find_library(OSSL_CRYPTO_LIB NAMES crypto libcrypto.so.3 PATHS /usr/lib/x86_64-linux-gnu /usr/lib /usr/local/lib)
  if(OSSL_INCLUDE_DIR AND OSSL_SSL_LIB AND OSSL_CRYPTO_LIB)
    message(STATUS "TLS con OpenSSL para pruebas: ${OSSL_SSL_LIB}")
    target_compile_definitions(correo_core PUBLIC CORREO_HAVE_OPENSSL)
    target_include_directories(correo_core PUBLIC ${OSSL_INCLUDE_DIR})
    target_link_libraries(correo_core PUBLIC ${OSSL_SSL_LIB} ${OSSL_CRYPTO_LIB})
  endif()
endif()

add_executable(correo_tests
  tests/run_tests.cpp
  tests/test_core.cpp
  tests/test_protocol.cpp
  tests/test_live.cpp
  tests/test_update.cpp
  tests/test_update_firma.cpp
)
target_include_directories(correo_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_link_libraries(correo_tests PRIVATE correo_core)

if(WIN32)
  # Pruebas que usan las funciones de cifrado y el cliente HTTPS de Windows.
  target_sources(correo_tests PRIVATE
    tests/test_update_win.cpp
    src/win/updater.cpp
  )
  target_include_directories(correo_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/win)
  target_link_libraries(correo_tests PRIVATE winhttp crypt32)
  if(NOT MSVC)
    target_link_options(correo_tests PRIVATE -static)
  endif()
endif()

if(WIN32)
  add_executable(correo_ol WIN32
    src/win/main.cpp
    src/win/ui_main.cpp
    src/win/ui_compose.cpp
    src/win/ui_dialogs.cpp
    src/win/worker.cpp
    src/win/ui_update.cpp
    src/win/updater.cpp
    src/win/app.rc
  )
  set_target_properties(correo_ol PROPERTIES OUTPUT_NAME "OLProduccionesCorreo")
  # El manifiesto va dentro de app.rc; que el enlazador no agregue otro.
  if(MSVC)
    target_link_options(correo_ol PRIVATE "/MANIFEST:NO")
  else()
    # Con MinGW el punto de entrada Unicode necesita -municode.
    target_link_options(correo_ol PRIVATE -municode -static)
  endif()
  target_link_libraries(correo_ol PRIVATE correo_core comctl32 shlwapi shell32 ole32 uxtheme gdi32
                                            winhttp crypt32)
endif()

enable_testing()
add_test(NAME correo_tests COMMAND correo_tests)

# Interfaz alternativa con wxWidgets. Se elige con -DCORREO_UI=wx y por ahora
# solo arma la ventana: el nucleo de correo es el mismo de siempre.
set(CORREO_UI "win32" CACHE STRING "Interfaz: win32 o wx")
if(WIN32 AND CORREO_UI STREQUAL "wx")
  find_package(wxWidgets REQUIRED COMPONENTS core base)
  include(${wxWidgets_USE_FILE})
  add_executable(correo_ol_wx WIN32 src/wx/app_wx.cpp)
  target_link_libraries(correo_ol_wx PRIVATE correo_core ${wxWidgets_LIBRARIES})
  set_target_properties(correo_ol_wx PROPERTIES OUTPUT_NAME "OLProduccionesCorreoWx")
endif()
