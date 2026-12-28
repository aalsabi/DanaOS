#include "../../launcherart.hpp"
#include "../../tiles.hpp"
#include "../../flatlaunch.hpp"
#include <QTemporaryDir>
#include <map>

namespace Dana {
struct LauncherArtwork::Storage {
    QTemporaryDir directory;
    DK::TileTheme theme;
    std::map<std::string, std::string> paths;
};
LauncherArtwork::LauncherArtwork() : state(std::make_unique<Storage>()) {}
LauncherArtwork::~LauncherArtwork() = default;
const std::string &LauncherArtwork::resolve(const std::string &id, const std::string &original) {
    auto [it, first] = state->paths.try_emplace(id, original);
    if (first && state->theme.enabled && state->directory.isValid()) {
        const auto src = QString::fromStdString(original);
        auto icon = QDir::isAbsolutePath(src) ? QIcon(src) : QIcon::fromTheme(src);
        const auto tile = state->theme.render(QString::fromStdString(id), icon);
        const auto file = state->directory.filePath(QString::number(state->paths.size()) + ".png");
        if (!tile.isNull() && tile.save(file, "PNG"))
            it->second = file.toStdString();
    }
    return it->second;
}
std::string LauncherArtwork::languages(const std::string &id) const {
    return DK::launchLanguages(QString::fromStdString(id)).toStdString();
}
std::string LauncherArtwork::messageLocale(const std::string &languages) const {
    return DK::messageLocale(QString::fromStdString(languages)).toStdString();
}
bool LauncherArtwork::launchStyled(const char *entryPath) const {
    return entryPath && DK::launchStyledEntry(QString::fromUtf8(entryPath));
}
} // namespace Dana
