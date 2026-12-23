#pragma once

#include <QHash>
#include <QMenu>
#include <QSystemTrayIcon>

class Engine;
class Memory;
class QQuickWindow;

/** The icon beside the clock, and the messages that come from there. */
class Tray final : public QObject
{
    Q_OBJECT

public:
    Tray(QQuickWindow *window, Engine *engine, Memory *memory, QObject *parent = nullptr);

    void bringWindow();

private:
    void follow();
    void hideWindow();
    void quit();

    QQuickWindow *m_window;
    Engine *m_engine;
    Memory *m_memory;
    QMenu m_menu;
    QHash<QAction *, QString> m_signs;
    QSystemTrayIcon m_icon;
};
