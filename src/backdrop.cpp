#include "backdrop.h"

#include <QOperatingSystemVersion>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQuickWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace
{
#ifdef Q_OS_WIN
    // The documented way came with Windows 11 22H2.
    constexpr QOperatingSystemVersionBase firstWithMica {QOperatingSystemVersionBase::Windows, 10, 0, 22621};

#endif
    bool possible()
    {
#ifdef Q_OS_WIN
        return QOperatingSystemVersion::current() >= firstWithMica
            && QQuickWindow::sceneGraphBackend() != QLatin1StringView("software") && qGuiApp->platformName() == QLatin1StringView("windows");
#else
        return false;
#endif
    }
}

void Backdrop::prepare()
{
#ifdef Q_OS_WIN
    // Without this an opaque surface of the window lies between the backdrop and what Qt draws.
    if (QOperatingSystemVersion::current() >= firstWithMica)
        qputenv("QT_QPA_DISABLE_REDIRECTION_SURFACE", "1");
#endif
}

void Backdrop::prepareWindows()
{
#ifdef Q_OS_WIN
    QFont font = QGuiApplication::font();
    if (const QString newer = QStringLiteral("Segoe UI Variable Text"); QFontDatabase::hasFamily(newer))
        font.setFamily(newer);
    // Coloured edges of letters need a known ground, which a transparent window has not. Windows 11 has given them up too.
    font.setStyleStrategy(QFont::NoSubpixelAntialias);
    QGuiApplication::setFont(font);
    if (possible())
        QQuickWindow::setDefaultAlphaBuffer(true);
#endif
}

bool Backdrop::put([[maybe_unused]] QQuickWindow *window)
{
#ifdef Q_OS_WIN
    if (!possible())
        return false;
    const auto handle = reinterpret_cast<HWND>(window->winId());
    // Only for this window: the menu of the tray needs that surface, or it stays empty.
    qunsetenv("QT_QPA_DISABLE_REDIRECTION_SURFACE");
    const MARGINS all {-1, -1, -1, -1};
    const DWM_SYSTEMBACKDROP_TYPE mica = DWMSBT_MAINWINDOW;
    return SUCCEEDED(DwmExtendFrameIntoClientArea(handle, &all))
        && SUCCEEDED(DwmSetWindowAttribute(handle, DWMWA_SYSTEMBACKDROP_TYPE, &mica, sizeof(mica)));
#else
    return false;
#endif
}
