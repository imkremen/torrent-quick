#include "memory.h"

#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>

using namespace Qt::Literals;

Memory::Memory(const QString &file, QObject *parent)
    : QObject(parent)
{
    if (!file.isEmpty())
    {
        m_file = std::make_unique<QSettings>(file, QSettings::IniFormat);
        // For later versions, should the kind of what is kept here ever change.
        if (!m_file->contains(u"format"_s))
            m_file->setValue(u"format"_s, 1);
    }
}

QVariant Memory::value(const QString &name, const QVariant &usual) const
{
    if (!m_file)
        return m_values.value(name, usual);
    // JSON keeps the kinds of values, which an ini file does not.
    const QJsonDocument stored = QJsonDocument::fromJson(m_file->value(name).toString().toUtf8());
    return stored.isArray() && !stored.array().isEmpty() ? stored.array().first().toVariant() : usual;
}

void Memory::setValue(const QString &name, const QVariant &value)
{
    const QVariant plain = value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
    if (this->value(name) == plain)
        return;
    if (m_file)
        m_file->setValue(name, QString::fromUtf8(QJsonDocument(QJsonArray {QJsonValue::fromVariant(plain)}).toJson(QJsonDocument::Compact)));
    else
        m_values.insert(name, plain);
    ++m_revision;
    emit changed(name);
}
