#pragma once

#include <functional>

#include <QString>
#include <QVariant>

/** One thing that can be set, with all that the window needs to show it and the engine to look at it. */
struct Setting
{
    enum class Kind
    {
        Switch,
        Number,
        Real,
        Text,
        Secret, // is never shown; an empty one changes nothing
        Folder,
        File,
        Lines,
        Choice,
        Time, // hh:mm
        Action // does something at once
    };

    QString key;
    QString page;
    QString group;
    QString name;
    QString hint;
    Kind kind = Kind::Switch;
    double least = 0;
    double most = 0;
    bool optional = false; // an empty field stands for "none", as the value -1
    QString needs; // the key of a switch that makes sense of this one
    QVariantList choices; // maps of "value" and "text"
    std::function<QVariant ()> get;
    std::function<void (const QVariant &)> set;
};
