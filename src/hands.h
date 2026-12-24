#pragma once

#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QtQmlIntegration>

/** Whether somebody works with the keyboard or the mouse just now: lists show where the focus is only for the keyboard, as every system does. */
class Hands : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool keys READ keys NOTIFY keysChanged)

public:
    explicit Hands(QObject *parent = nullptr) : QObject(parent) { qGuiApp->installEventFilter(this); }
    bool keys() const { return m_keys; }
    /** Those held down now, which the click of a button does not tell. */
    Q_INVOKABLE static int modifiers() { return int(QGuiApplication::keyboardModifiers()); }

signals:
    void keysChanged();

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        bool now = m_keys;
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin)
            now = false;
        else if (event->type() == QEvent::KeyPress && !isModifier(static_cast<QKeyEvent *>(event)->key()))
            now = true;
        if (now != m_keys)
        {
            m_keys = now;
            emit keysChanged();
        }
        return false;
    }

private:
    static bool isModifier(const int key) { return key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt || key == Qt::Key_Meta; }

    bool m_keys = false;
};
