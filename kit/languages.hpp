#pragma once
#include <QLocale>
#include <QSettings>
#include <QStringList>

namespace DK {
inline bool danaLanguage(const QString &code) {
    return code == "en" || code == "ar";
}

inline QStringList preferredLanguages(const QSettings &cfg) {
    const bool ar = cfg.value("arabic", QLocale::system().language() == QLocale::Arabic).toBool();
    const QString primary = ar ? "ar" : "en";
    QStringList languages;
    for (auto code : cfg.value("preferredLanguages").toStringList()) {
        if (code.size() != 2 || QLocale::languageToCode(QLocale::codeToLanguage(code)) != code ||
            languages.contains(code))
            continue;
        languages << code;
    }
    if (languages.isEmpty())
        return {primary, ar ? "en" : "ar"};
    // The setup assistant and older clients only know the legacy arabic flag.
    for (const auto &code : std::as_const(languages)) {
        if (danaLanguage(code)) {
            if (code == primary)
                return languages;
            break;
        }
    }
    languages.removeAll(primary);
    languages.prepend(primary);
    return languages;
}
inline QString appLanguage(const QSettings &cfg, QString id) {
    if (id.endsWith(".desktop"))
        id.chop(8);
    if (id.contains('=') || id.isEmpty())
        return {};
    for (const auto &entry : cfg.value("appLanguages").toStringList()) {
        if (!entry.startsWith(id + '='))
            continue;
        const auto code = entry.mid(id.size() + 1);
        if (code.size() == 2 && QLocale::languageToCode(QLocale::codeToLanguage(code)) == code)
            return code;
    }
    return {};
}
// These UTF-8 locales are generated when the offline language data is installed.
// LANGUAGE still supplies the complete fallback chain for other languages.
inline QString messageLocale(const QString &languages) {
    auto code = languages.section(':', 0, 0);
    for (QString name : {"ar_SA", "en_US", "fr_FR", "de_DE", "es_ES"})
        if (name.left(2) == code)
            return name + ".UTF-8";
    return {};
}
// GNU gettext and compatible applications can fall back through this list.
// Keep the caller's environment intact when no language has been chosen.
inline QString launchLanguages(const QString &id) {
    QSettings cfg(QSettings::IniFormat, QSettings::UserScope, "DanaOS", "Desktop");
    auto first = appLanguage(cfg, id);
    if (first.isEmpty() && !cfg.contains("preferredLanguages") && !cfg.contains("arabic"))
        return {};
    auto codes = preferredLanguages(cfg);
    if (!first.isEmpty()) {
        codes.removeAll(first);
        codes.prepend(first);
    }
    return codes.join(':');
}
} // namespace DK
