# CPACK_PROJECT_CONFIG_FILE: CPack lo ejecuta en CADA corrida de cpack (no al configurar).
# Recalcula la version = fecha local AA.MM.DD del momento de empaquetar, asi el instalador
# siempre lleva la fecha del dia en que se genero, sin tener que reconfigurar cmake.
string(TIMESTAMP _w3d_date "%y.%m.%d")
set(CPACK_PACKAGE_VERSION "${_w3d_date}")
# win64 / win32 (CPACK_SYSTEM_NAME lo pone CPack segun el build: el de 32 bits es para Windows 7 / netbooks)
if(CPACK_SYSTEM_NAME)
    set(CPACK_PACKAGE_FILE_NAME "Whisk3D-${_w3d_date}-${CPACK_SYSTEM_NAME}")
else()
    set(CPACK_PACKAGE_FILE_NAME "Whisk3D-${_w3d_date}-win64")
endif()

# La firma de Windows se activa solo para las publicaciones que indican un certificado.
if(CPACK_GENERATOR STREQUAL "NSIS" AND DEFINED W3D_SIGN_CERT_THUMBPRINT)
    string(LENGTH "${W3D_SIGN_CERT_THUMBPRINT}" _w3d_sign_thumbprint_length)
    if(NOT _w3d_sign_thumbprint_length EQUAL 40 OR NOT W3D_SIGN_CERT_THUMBPRINT MATCHES "^[0-9A-Fa-f]+$")
        message(FATAL_ERROR "W3D_SIGN_CERT_THUMBPRINT debe tener 40 digitos hexadecimales.")
    endif()
    if(NOT W3D_SIGNTOOL)
        find_program(W3D_SIGNTOOL signtool REQUIRED)
    endif()
    if(NOT W3D_SIGN_TIMESTAMP_URL)
        set(W3D_SIGN_TIMESTAMP_URL "http://timestamp.digicert.com")
    endif()
    list(APPEND CPACK_PRE_BUILD_SCRIPTS "${CMAKE_CURRENT_LIST_DIR}/CPackSignWindows.cmake")
    list(APPEND CPACK_POST_BUILD_SCRIPTS "${CMAKE_CURRENT_LIST_DIR}/CPackSignWindows.cmake")
endif()
