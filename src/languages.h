#pragma once

#include <QVariantList>

namespace Languages
{
    /** Codes and own names of the languages there are; the first, with an empty code, is the one of the system. */
    QVariantList all();
    /** For everything that is told from now on. Empty means the one of the system, or English when that is not there. */
    void use(const QString &code);
}
