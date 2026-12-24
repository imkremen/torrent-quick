#include "tray.h"

#include <QCursor>
#include <QGuiApplication>
#include <QPainter>
#include <QPalette>
#include <QQuickWindow>
#include <QSessionManager>
#include <QSvgRenderer>

#include "engine.h"
#include "memory.h"

using namespace Qt::Literals;

namespace
{
    /** One of our drawings in a colour that can be seen on the menu. */
    QIcon icon(const QString &name)
    {
        QPixmap picture {32, 32};
        picture.fill(Qt::transparent);
        QPainter painter {&picture};
        QSvgRenderer(u":/qt/qml/TorrentQuick/icons/%1.svg"_s.arg(name)).render(&painter);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(picture.rect(), QGuiApplication::palette().color(QPalette::Text));
        return picture;
    }
}

Tray::Tray(QQuickWindow *window, Engine *engine, Memory *memory, QObject *parent)
    : QObject(parent)
    , m_window(window)
    , m_engine(engine)
    , m_memory(memory)
    , m_icon(QGuiApplication::windowIcon())
{
    const auto entry = [this](const QString &text, const QString &sign, const QKeySequence &keys, const auto &does)
    {
        QAction *action = m_menu.addAction(text);
        action->setShortcut(keys); // only shown; the window knows them itself
        m_signs.insert(action, sign);
        connect(action, &QAction::triggered, this, does);
        return action;
    };
    const auto ask = [this](const char *what)
    {
        return [this, what]
        {
            bringWindow();
            QMetaObject::invokeMethod(m_window, what);
        };
    };

    QAction *show = entry({}, {}, {}, [this] { m_window->isVisible() ? hideWindow() : bringWindow(); });
    m_menu.addSeparator();
    QAction *files = entry(tr("Add torrent files…"), u"list-add"_s, QKeySequence(u"Ctrl+O"_s), ask("askForFiles"));
    QAction *links = entry(tr("Add links…"), u"link"_s, QKeySequence(u"Ctrl+Shift+O"_s), ask("askToAdd"));
    m_menu.addSeparator();
    QAction *slow = entry(tr("Use the other speed limits"), {}, {}, [this](const bool on) { m_engine->setSlow(on); });
    QAction *limits = entry(tr("Speed limits…"), u"speed-limit"_s, {}, ask("askForSettings"));
    m_menu.addSeparator();
    QAction *pause = entry(tr("Pause everything"), {}, QKeySequence(u"Ctrl+Shift+P"_s), [this](const bool on) { m_engine->setPaused(on); });
    m_menu.addSeparator();
    entry(tr("Quit"), {}, QKeySequence(u"Ctrl+Q"_s), [this] { quit(); });
    slow->setCheckable(true);
    pause->setCheckable(true);

    const auto refresh = [=, this]
    {
        show->setText(m_window->isVisible() ? tr("Hide the window") : tr("Show the window"));
        slow->setChecked(m_engine->isSlow());
        pause->setChecked(m_engine->isPaused());
        for (QAction *action : {files, links, limits})
            action->setEnabled(m_engine->ready() && !m_engine->isLocked());
        for (QAction *action : {slow, pause})
            action->setEnabled(!m_engine->isLocked());
        for (const auto &[action, sign] : m_signs.asKeyValueRange())
        {
            if (!sign.isEmpty())
                action->setIcon(icon(sign));
        }
    };
    refresh();
    // Some desktops copy the menu and never tell that it opens.
    connect(&m_menu, &QMenu::aboutToShow, this, refresh);
    connect(m_window, &QWindow::visibleChanged, this, refresh);
    connect(m_engine, &Engine::modeChanged, this, refresh);
    connect(m_engine, &Engine::readyChanged, this, refresh);
    connect(m_engine, &Engine::lockedChanged, this, refresh);
#ifndef Q_OS_WIN
    m_icon.setContextMenu(&m_menu);
#endif

    connect(&m_icon, &QSystemTrayIcon::activated, this, [this](const QSystemTrayIcon::ActivationReason reason)
    {
#ifdef Q_OS_WIN
        // The system would draw the menu light in a dark system too, so Qt does.
        if (reason == QSystemTrayIcon::Context)
        {
            m_menu.popup(QCursor::pos());
            m_menu.activateWindow(); // or a click elsewhere would not close it
            return;
        }
#endif
        if (reason != QSystemTrayIcon::Trigger)
            return;
        if (m_window->isVisible() && m_window->visibility() != QWindow::Minimized)
            hideWindow();
        else
            bringWindow();
    });
    connect(&m_icon, &QSystemTrayIcon::messageClicked, this, &Tray::bringWindow);
    connect(m_engine->list(), &TorrentList::updated, this, [this]
    {
        if (m_icon.isVisible())
            m_icon.setToolTip(tr("Download %1, upload %2").arg(m_engine->list()->down(), m_engine->list()->up()));
    });
    connect(m_engine->list(), &TorrentList::finished, this, [this](const QString &name)
    {
        if (m_icon.isVisible() && m_memory->value(u"notify"_s, true).toBool())
            m_icon.showMessage(tr("Download finished"), name, QGuiApplication::windowIcon());
    });
    connect(m_engine->list(), &TorrentList::added, this, [this](const QString &name)
    {
        if (m_icon.isVisible() && m_memory->value(u"notifyAdded"_s, false).toBool())
            m_icon.showMessage(tr("New torrent"), name, QGuiApplication::windowIcon());
    });
    connect(m_window, &QWindow::visibleChanged, this, [this](const bool visible)
    {
        if (visible || !m_icon.isVisible() || m_window->property("leaving").toBool() || m_memory->value(u"toldOfTray"_s, false).toBool())
            return;
        m_memory->setValue(u"toldOfTray"_s, true);
        m_icon.showMessage(tr("The program goes on here"), tr("Click the icon to see the window again. The settings hold a way to end with the window instead."), QGuiApplication::windowIcon());
    });
    // The computer is switched off: hiding would hold it up.
    connect(qGuiApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager &)
    {
        QMetaObject::invokeMethod(m_window, "remember");
        m_window->setProperty("leaving", true);
    });
    connect(m_memory, &Memory::changed, this, &Tray::follow);
    follow();
}

void Tray::follow()
{
    const bool wanted = m_memory->value(u"tray"_s, true).toBool() && QSystemTrayIcon::isSystemTrayAvailable();
    m_icon.setVisible(wanted);
    // Without an icon a hidden window could not be brought back.
    m_window->setProperty("canHide", wanted);
    if (!wanted && !m_window->isVisible())
        bringWindow();
}

void Tray::bringWindow()
{
    if (m_window->visibility() == QWindow::Minimized)
        m_window->showNormal();
    m_window->show();
    m_window->raise();
    m_window->requestActivate();
}

void Tray::hideWindow()
{
    QMetaObject::invokeMethod(m_window, "remember");
    m_window->hide();
}

void Tray::quit()
{
    QMetaObject::invokeMethod(m_window, "askToQuit");
}
