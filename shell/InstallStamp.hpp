#pragma once
#include <QFile>
#include <array>
#include <sys/stat.h>

// An inotify subscription stays on the old inode when a mount covers a
// directory. Compare the installation and Flatpak's transaction marker by
// identity and timestamp. No directory scan or subprocess on an idle tick.
inline auto installStamp(const QString &base) {
    std::array<quint64, 8> values{};
    int i = 0;
    for (const auto &path : {base, base + "/.changed"}) {
        struct stat info {};
        if (::stat(QFile::encodeName(path).constData(), &info) == 0) {
            values[i] = info.st_dev;
            values[i + 1] = info.st_ino;
            values[i + 2] = info.st_mtim.tv_sec;
            values[i + 3] = info.st_mtim.tv_nsec;
        }
        i += 4;
    }
    return values;
}
