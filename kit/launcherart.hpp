#pragma once
#include <memory>
#include <string>
namespace Dana {
class LauncherArtwork {
    struct Storage;
    std::unique_ptr<Storage> state;

  public:
    LauncherArtwork();
    ~LauncherArtwork();
    const std::string &resolve(const std::string &desktopId, const std::string &original);
    std::string languages(const std::string &id) const;
    std::string messageLocale(const std::string &languages) const;
    bool launchStyled(const char *entryPath) const;
};
} // namespace Dana
