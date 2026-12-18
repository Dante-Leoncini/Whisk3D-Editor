# Bundle nativo de iPhone/iPad, compilado con Xcode y SDL2.
set(W3D_IOS_BUNDLE_ID "org.whisk3d.editor" CACHE STRING "App Store bundle identifier")
set(W3D_IOS_BUILD_NUMBER "1" CACHE STRING "App Store build number")
option(W3D_IOS_UNSIGNED "Build without provisioning for compilation tests" ON)
string(TIMESTAMP W3D_IOS_VERSION "%y.%m.%d")

target_include_directories(whisk3d PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_SOURCE_DIR}/platform/web"
)
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)

set(ios_assets "${CMAKE_CURRENT_LIST_DIR}/Assets.xcassets")
set(ios_launch "${CMAKE_CURRENT_LIST_DIR}/LaunchScreen.storyboard")
set(ios_privacy "${CMAKE_CURRENT_LIST_DIR}/PrivacyInfo.xcprivacy")
target_sources(whisk3d PRIVATE "${ios_assets}" "${ios_launch}" "${ios_privacy}")
set_source_files_properties("${ios_assets}" "${ios_launch}" "${ios_privacy}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

set_target_properties(whisk3d PROPERTIES
    OUTPUT_NAME Whisk3D
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_LIST_DIR}/Info.plist.in"
    MACOSX_BUNDLE_BUNDLE_NAME Whisk3D
    MACOSX_BUNDLE_GUI_IDENTIFIER "${W3D_IOS_BUNDLE_ID}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${W3D_IOS_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${W3D_IOS_BUILD_NUMBER}"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${W3D_IOS_BUNDLE_ID}"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon
    XCODE_ATTRIBUTE_SKIP_INSTALL NO
)
if(W3D_IOS_UNSIGNED)
    set_target_properties(whisk3d PROPERTIES XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
endif()
