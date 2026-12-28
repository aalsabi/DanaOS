#pragma once
#include "native.hpp"
#include "../../appnames.hpp"

namespace DK {
inline QString appTitle(QString id, QString fallback = {}, QString provided = {}) {
    const auto app = DanaNames::identity(id.toLower().toStdString());
    if (app && (fallback.isEmpty() || fallback == id || fallback == id.section('.', -1)))
        fallback = QString::fromUtf8(app->english);
    if (fallback.isEmpty())
        fallback = id.section('.', -1);
    if (!rtl())
        return fallback;
    if (!id.endsWith(".desktop"))
        id += ".desktop";
    const auto labels = prefs().value("arabicAppNames").toStringList();
    for (const QString &entry : labels)
        if (entry.startsWith(id + '='))
            return entry.mid(id.size() + 1);
    if (app) {
        const auto desktop = QString::fromLatin1(app->desktop.data(), app->desktop.size()) + ".desktop";
        for (const auto &entry : labels)
            if (entry.startsWith(desktop + '='))
                return entry.mid(desktop.size() + 1);
    }
    auto known = DanaNames::arabic(id.toLower().toStdString());
    if (!known.empty())
        return QString::fromStdString(known);
    return provided.isEmpty() ? fallback : provided;
}
using Place = QStandardPaths;
struct KnownPlace {
    Place::StandardLocation type;
    const char *english, *arabic, *icon;
};
inline constexpr KnownPlace folders[] = {
    {Place::DesktopLocation, "Desktop", "سطح المكتب", "desktop"},
    {Place::DocumentsLocation, "Documents", "المستندات", "documents"},
    {Place::DownloadLocation, "Downloads", "التنزيلات", "downloads"},
    {Place::PicturesLocation, "Pictures", "الصور", "pictures"},
    {Place::MusicLocation, "Music", "الموسيقى", "music"},
    {Place::MoviesLocation, "Videos", "الفيديوهات", "videos"},
    {Place::TemplatesLocation, "Templates", "القوالب", "templates"},
    {Place::PublicShareLocation, "Public", "المشترك", "public"}};
inline QString placeTitle(const KnownPlace &entry) {
    return QString::fromUtf8(rtl() ? entry.arabic : entry.english);
}
struct Locations {
    QHash<QString, const KnownPlace *> places;
    const QString home = QDir::homePath();
    const QString trash = Place::writableLocation(Place::GenericDataLocation) + "/Trash/files";
    Locations() {
        for (const auto &entry : folders) {
            auto path = QDir::cleanPath(Place::writableLocation(entry.type));
            if (!path.isEmpty() && path != home && path != "/" && !places.contains(path))
                places.insert(path, &entry);
        }
    }
    QString title(const QString &path) const {
        if (path == home)
            return tr2("Home folder", "المجلد الرئيسي");
        if (path == trash)
            return tr2("Trash", "سلة المهملات");
        if (path == "/")
            return tr2("Computer", "الحاسوب");
        if (auto f = places.value(path); f && rtl())
            return placeTitle(*f);
        return QFileInfo(path).fileName();
    }
};
} // namespace DK
