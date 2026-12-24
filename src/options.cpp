#include "options.h"

#include "filemodel.h"

using namespace Qt::Literals;
using BitTorrent::AddTorrentParams;
using BitTorrent::DownloadPriority;
using BitTorrent::ShareLimitAction;
using BitTorrent::ShareLimits;
using BitTorrent::ShareLimitsMode;
using BitTorrent::TorrentContentLayout;
using StopCondition = BitTorrent::Torrent::StopCondition;

namespace
{
    template <typename T>
    using Table = QList<std::pair<T, QString>>;

    const Table<StopCondition> conditions {{StopCondition::None, u"never"_s}, {StopCondition::MetadataReceived, u"known"_s}, {StopCondition::FilesChecked, u"checked"_s}};
    const Table<TorrentContentLayout> layouts {{TorrentContentLayout::Original, u"asIs"_s}, {TorrentContentLayout::Subfolder, u"always"_s}, {TorrentContentLayout::NoSubfolder, u"never"_s}};
    const Table<ShareLimitsMode> modes {{ShareLimitsMode::Default, u"usual"_s}, {ShareLimitsMode::MatchAny, u"any"_s}, {ShareLimitsMode::MatchAll, u"all"_s}};
    const Table<ShareLimitAction> actions {{ShareLimitAction::Default, u"usual"_s}, {ShareLimitAction::Stop, u"stop"_s}, {ShareLimitAction::Remove, u"remove"_s}
        , {ShareLimitAction::RemoveWithContent, u"removeWithFiles"_s}, {ShareLimitAction::EnableSuperSeeding, u"superSeeding"_s}};
    const QList<std::pair<DownloadPriority, int>> priorities {{DownloadPriority::Mixed, FileModel::Mixed}, {DownloadPriority::Ignored, FileModel::Skip}, {DownloadPriority::Normal, FileModel::Normal}
        , {DownloadPriority::High, FileModel::High}, {DownloadPriority::Maximum, FileModel::Highest}};

    template <typename T>
    QString wordOf(const Table<T> &table, const T value)
    {
        const auto found = std::ranges::find(table, value, &std::pair<T, QString>::first);
        return found == table.cend() ? table.first().second : found->second;
    }

    template <typename T>
    void readWord(const Table<T> &table, const QString &word, T &value)
    {
        if (const auto found = std::ranges::find(table, word, &std::pair<T, QString>::second); found != table.cend())
            value = found->first;
    }

    // For the window: -2 as usual, -1 without an end.
    template <typename T>
    double plain(const T limit, const T usual, const T none) { return limit == usual ? -2 : limit == none ? -1 : limit; }
    template <typename T>
    T limitOf(const QVariant &given, const T usual, const T none)
    {
        const double value = given.isValid() ? given.toDouble() : -2;
        return value == -2 ? usual : value < 0 ? none : T(value);
    }
}

QString Words::of(const StopCondition condition) { return wordOf(conditions, condition); }
QString Words::of(const TorrentContentLayout layout) { return wordOf(layouts, layout); }
QString Words::of(const ShareLimitsMode mode) { return wordOf(modes, mode); }
QString Words::of(const ShareLimitAction action) { return wordOf(actions, action); }
void Words::read(const QString &word, StopCondition &condition) { readWord(conditions, word, condition); }
void Words::read(const QString &word, TorrentContentLayout &layout) { readWord(layouts, word, layout); }
void Words::read(const QString &word, ShareLimitsMode &mode) { readWord(modes, word, mode); }
void Words::read(const QString &word, ShareLimitAction &action) { readWord(actions, word, action); }

int Words::of(const DownloadPriority priority)
{
    const auto found = std::ranges::find(priorities, priority, &std::pair<DownloadPriority, int>::first);
    return found == priorities.cend() ? int(FileModel::Normal) : found->second;
}

DownloadPriority Words::priority(const int one)
{
    const auto found = std::ranges::find(priorities, one, &std::pair<DownloadPriority, int>::second);
    return found == priorities.cend() ? DownloadPriority::Normal : found->first;
}

QVariantMap mapOf(const ShareLimits &limits)
{
    using namespace BitTorrent;
    return {{u"ratio"_s, plain(limits.ratioLimit, DEFAULT_RATIO_LIMIT, NO_RATIO_LIMIT)}, {u"time"_s, plain(limits.seedingTimeLimit, DEFAULT_SEEDING_TIME_LIMIT, NO_SEEDING_TIME_LIMIT)}
        , {u"idle"_s, plain(limits.inactiveSeedingTimeLimit, DEFAULT_SEEDING_TIME_LIMIT, NO_SEEDING_TIME_LIMIT)}, {u"mode"_s, Words::of(limits.mode)}, {u"action"_s, Words::of(limits.action)}};
}

ShareLimits limitsOf(const QVariantMap &map)
{
    using namespace BitTorrent;
    ShareLimits limits;
    limits.ratioLimit = limitOf(map.value(u"ratio"_s), DEFAULT_RATIO_LIMIT, NO_RATIO_LIMIT);
    limits.seedingTimeLimit = limitOf(map.value(u"time"_s), DEFAULT_SEEDING_TIME_LIMIT, NO_SEEDING_TIME_LIMIT);
    limits.inactiveSeedingTimeLimit = limitOf(map.value(u"idle"_s), DEFAULT_SEEDING_TIME_LIMIT, NO_SEEDING_TIME_LIMIT);
    Words::read(map.value(u"mode"_s).toString(), limits.mode);
    Words::read(map.value(u"action"_s).toString(), limits.action);
    return limits;
}

AddTorrentParams paramsOf(const QVariantMap &options)
{
    const auto maybe = [&](const QString &name) { return options.contains(name) ? std::optional(options.value(name).toBool()) : std::nullopt; };
    AddTorrentParams params;
    params.name = options.value(u"name"_s).toString().trimmed();
    params.category = options.value(u"category"_s).toString();
    for (const QString &tag : options.value(u"tags"_s).toStringList())
        params.tags.insert(Tag(tag));
    params.savePath = Path(options.value(u"folder"_s).toString().trimmed());
    params.useDownloadPath = maybe(u"unfinished"_s);
    params.downloadPath = Path(options.value(u"unfinishedFolder"_s).toString().trimmed());
    if (params.useDownloadPath == false)
        params.downloadPath = {};
    if (const auto start = maybe(u"start"_s))
        params.addStopped = !*start;
    params.addToQueueTop = maybe(u"top"_s);
    params.useAutoTMM = maybe(u"managed"_s);
    if (options.contains(u"stopAt"_s))
        Words::read(options.value(u"stopAt"_s).toString(), params.stopCondition.emplace(StopCondition::None));
    if (options.contains(u"layout"_s))
        Words::read(options.value(u"layout"_s).toString(), params.contentLayout.emplace(TorrentContentLayout::Original));
    params.seedMode = options.value(u"trust"_s).toBool();
    params.sequential = options.value(u"sequential"_s).toBool();
    params.firstLastPiecePriority = options.value(u"firstLast"_s).toBool();
    params.addForced = options.value(u"forced"_s).toBool();
    const auto limit = [&](const QString &name) { return options.contains(name) ? options.value(name).toInt() * 1024 : -1; };
    params.downloadLimit = limit(u"downLimit"_s);
    params.uploadLimit = limit(u"upLimit"_s);
    params.shareLimits = limitsOf(options.value(u"limits"_s).toMap());
    return params;
}

QVariantMap optionsOf(const AddTorrentParams &params)
{
    QVariantMap options {{u"category"_s, params.category}, {u"trust"_s, params.seedMode}, {u"sequential"_s, params.sequential}, {u"firstLast"_s, params.firstLastPiecePriority}, {u"forced"_s, params.addForced}
        , {u"folder"_s, params.savePath.toString()}, {u"unfinishedFolder"_s, params.downloadPath.toString()}, {u"limits"_s, mapOf(params.shareLimits)}};
    QStringList tags;
    for (const Tag &tag : params.tags)
        tags.append(tag.toString());
    options.insert(u"tags"_s, tags);
    const auto put = [&](const QString &name, const std::optional<bool> &value) { if (value) options.insert(name, *value); };
    put(u"unfinished"_s, params.useDownloadPath);
    put(u"start"_s, params.addStopped ? std::optional(!*params.addStopped) : std::nullopt);
    put(u"top"_s, params.addToQueueTop);
    put(u"managed"_s, params.useAutoTMM);
    if (params.stopCondition)
        options.insert(u"stopAt"_s, Words::of(*params.stopCondition));
    if (params.contentLayout)
        options.insert(u"layout"_s, Words::of(*params.contentLayout));
    if (params.downloadLimit > 0)
        options.insert(u"downLimit"_s, params.downloadLimit / 1024);
    if (params.uploadLimit > 0)
        options.insert(u"upLimit"_s, params.uploadLimit / 1024);
    return options;
}
