# Android 2.3 (API 10): ARMv6 (armeabi) y ARMv7-A (armeabi-v7a), con NDK r15c.
# La plataforma android-9 es la de la 2.3 (r15c no trae una android-10 aparte).
APP_ABI := armeabi armeabi-v7a
APP_PLATFORM := android-9
APP_STL := c++_static
NDK_TOOLCHAIN_VERSION := clang
APP_OPTIM := release
