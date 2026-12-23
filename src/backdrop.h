#pragma once

class QQuickWindow;

/** Mica, the ground of windows in Windows 11, tinted by the wallpaper. Elsewhere all of this does nothing. */
namespace Backdrop
{
    /** To be called before the application object is made. */
    void prepare();
    /** To be called before the first window is made. Also takes the font of Windows 11 in place of the older one of Qt. */
    void prepareWindows();
    /** Whether the window has got it, and so must leave its ground transparent. */
    bool put(QQuickWindow *window);
}
