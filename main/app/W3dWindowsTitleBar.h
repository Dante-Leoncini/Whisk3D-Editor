#ifndef W3D_WINDOWS_TITLE_BAR_H
#define W3D_WINDOWS_TITLE_BAR_H

#ifdef _WIN32
enum W3dTitleBarTheme {
    W3dTitleBarSystem,
    W3dTitleBarDark,
    W3dTitleBarLight,
    W3dTitleBarThemeCount
};
extern W3dTitleBarTheme g_windowsTitleBarTheme;
const char* W3dTitleBarThemeKey(W3dTitleBarTheme theme);
void W3dWindowsTitleBarApply();
#endif

#endif
