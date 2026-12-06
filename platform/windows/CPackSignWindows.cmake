function(w3d_sign_windows_file path)
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "Falta el archivo que se va a firmar: ${path}")
    endif()
    set(store /s My)
    if(W3D_SIGN_MACHINE_STORE)
        list(APPEND store /sm)
    endif()
    message(STATUS "Firmando ${path}")
    execute_process(
        COMMAND "${W3D_SIGNTOOL}" sign ${store} /sha1 "${W3D_SIGN_CERT_THUMBPRINT}"
                /fd SHA256 /tr "${W3D_SIGN_TIMESTAMP_URL}" /td SHA256 "${path}"
        RESULT_VARIABLE sign_result
    )
    if(NOT sign_result STREQUAL "0")
        message(FATAL_ERROR "SignTool no pudo firmar ${path} (resultado: ${sign_result}).")
    endif()
    execute_process(
        COMMAND "${W3D_SIGNTOOL}" verify /pa /tw "${path}"
        RESULT_VARIABLE verify_result
    )
    if(NOT verify_result STREQUAL "0")
        message(FATAL_ERROR "SignTool no pudo verificar la firma de ${path} (resultado: ${verify_result}).")
    endif()
endfunction()

if(DEFINED CPACK_PACKAGE_FILES)
    # CPack publica los instaladores despues de este paso.
    foreach(package IN LISTS CPACK_PACKAGE_FILES)
        w3d_sign_windows_file("${package}")
    endforeach()
else()
    # Firmar las copias que van dentro del instalador sin tocar los binarios de compilacion.
    w3d_sign_windows_file("${CPACK_TEMPORARY_DIRECTORY}/whisk3d.exe")
    w3d_sign_windows_file("${CPACK_TEMPORARY_DIRECTORY}/ffmpeg/ffmpeg.exe")
endif()
