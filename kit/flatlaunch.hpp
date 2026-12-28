#pragma once
#include <QDir>
#include "languages.hpp"
#include <QFileInfo>
#include <QSettings>
#include <QProcess>
#include <QStandardPaths>

namespace DK {
// These two programs support the Qt Widgets -stylesheet option. Keep other
// applications on their own desktop file, arguments and activation route.
inline bool qtProfile(const QString &id) {
    return id == "org.kde.kcalc" || id == "org.kde.kwrite";
}
inline QStringList qtStyleArguments(const QString &id) {
    if (!qtProfile(id))
        return {};
    QSettings cfg(QSettings::IniFormat, QSettings::UserScope, "DanaOS", "Desktop");
    if (cfg.value("increaseContrast").toBool())
        return {};
    auto path = QDir::homePath() + "/.var/app/" + id + "/config/danaos-" +
                (cfg.value("dark", false).toBool() ? "dark" : "light") + ".qss";
    QFileInfo file(path);
    if (!file.isFile() || file.isSymLink() || file.canonicalFilePath() != path || file.size() > 16384)
        return {};
    return {"-stylesheet", path};
}
inline QString languageArgument(const QString &id, const QString &languages) {
    const auto code = languages.section(':', 0, 0);
    if (code.isEmpty())
        return {};
    if (id == "com.google.Chrome" || id == "com.brave.Browser" || id == "com.microsoft.Edge" ||
        id == "org.chromium.Chromium")
        return "--lang=" + code;
    if (id == "com.visualstudio.code" || id == "com.vscodium.codium")
        return "--locale=" + code;
    return {};
}
inline QStringList flatpakArguments(const QString &id) {
    QStringList args{"run", "--user"};
    auto lang = launchLanguages(id);
    if (!lang.isEmpty())
        args << "--env=LANGUAGE=" + lang;
    const auto locale = messageLocale(lang);
    if (!locale.isEmpty())
        args << "--unset-env=LC_ALL" << "--env=LANG=" + locale << "--env=LC_MESSAGES=" + locale;
    args << id << qtStyleArguments(id);
    const auto option = languageArgument(id, lang);
    if (!option.isEmpty())
        args << option;
    return args;
}
inline bool launchStyledEntry(const QString &file) {
    const auto name = QFileInfo(file).fileName();
    const auto id = name.chopped(8);
    if (!name.endsWith(".desktop"))
        return false;
    if (qtStyleArguments(id).isEmpty() && languageArgument(id, launchLanguages(id)).isEmpty())
        return false;
    const auto root = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const auto exported = root + "/flatpak/exports/share/applications/" + name;
    if (QFileInfo(file).canonicalFilePath() != QFileInfo(exported).canonicalFilePath())
        return false;
    QSettings desktop(file, QSettings::IniFormat);
    if (desktop.value("Desktop Entry/X-Flatpak").toString() != id)
        return false;
    return QProcess::startDetached("flatpak", flatpakArguments(id));
}
} // namespace DK
