#include "adding.h"

#include <QDir>

using namespace Qt::Literals;

Adding::Adding(QObject *parent)
    : QObject(parent)
{
    connect(&m_newFiles, &FileModel::asked, this, &Adding::setNewPriority);
}

QString Adding::wrongFolder(const QVariantMap &options)
{
    for (const QString &name : {u"folder"_s, u"unfinishedFolder"_s})
    {
        const QString folder = options.value(name).toString().trimmed();
        if (!folder.isEmpty() && !QDir::isAbsolutePath(folder))
            return tr("There is no such folder: %1").arg(folder);
    }
    return {};
}
