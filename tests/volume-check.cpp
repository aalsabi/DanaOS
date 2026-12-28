#include "volumecheck.hpp"
#include <cstdio>
#include <fcntl.h>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
int main(int argc, char **argv) {
    if (argc != 3 && argc != 4)
        return 2;
    int fd = open(argv[2], O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    struct stat st{};
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode))
        return 2;
    if (argc == 4) {
        using namespace DK::VolumeCheck;
        const std::string_view mode(argv[3]);
        bool nilfs = std::string_view(argv[1]) == "nilfs2";
        auto r = inspect(fd, st.st_size, nilfs, {}, [&](int) { return mode != "cancel"; });
        if (mode == "debug")
            fprintf(stderr, "state=%d checked=%lu\n", int(r.state), r.checked);
        if ((mode == "repair" || mode == "stale") && r.state == State::Repairable) {
            int writeFd = open(argv[2], O_RDWR | O_NOFOLLOW | O_NONBLOCK);
            struct stat info{};
            if (writeFd < 0 || fstat(writeFd, &info) || !S_ISREG(info.st_mode) ||
                st.st_dev != info.st_dev || st.st_ino != info.st_ino)
                return 2;
            if (mode == "stale")
                r.stamp[0] ^= 1;
            r = inspect(writeFd, st.st_size, nilfs, r.stamp);
            close(writeFd);
        }
        close(fd);
        const char *names[] = {"clean",     "repairable", "unsafe",      "unsafe",     "changed",
                               "cancelled", "repaired",   "rolled-back", "write-error"};
        puts(names[int(r.state)]);
        return 0;
    }
    auto result = DK::VolumeCheck::verify(fd, st.st_size, std::string_view(argv[1]) == "nilfs2");
    close(fd);
    using enum DK::VolumeCheck::Result;
    puts(result == ValidMetadata ? "valid" : result == InvalidMetadata ? "invalid" : "incomplete");
}
