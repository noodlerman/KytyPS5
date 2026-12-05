#ifndef LAUNCHER_THEME_H
#define LAUNCHER_THEME_H

class QApplication;

namespace LauncherTheme {

void Initialize(QApplication& application);
// Switches between the base stylesheet and the PS5 system-ui look (palette +
// extra stylesheet). Call after Initialize; safe to toggle at runtime.
void SetPs5Style(bool enabled);

} // namespace LauncherTheme

#endif // LAUNCHER_THEME_H
