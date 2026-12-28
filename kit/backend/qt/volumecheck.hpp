#pragma once
#include <cstdint>

namespace DK::VolumeCheck {
enum class Result { ValidMetadata, InvalidMetadata, Incomplete };
Result verify(int fd, uint64_t bytes, bool nilfs);
} // namespace DK::VolumeCheck

#include <QByteArray>
#include <functional>

namespace DK::VolumeCheck {
enum class State {
    Clean,
    Repairable,
    Unsafe,
    Unsupported,
    Changed,
    Cancelled,
    Repaired,
    RolledBack,
    WriteError
};
struct Report {
    State state = State::Unsupported;
    QByteArray stamp;
    uint64_t checked = 0;
};
// Nonempty approval binds a repair to the previously scanned bytes.
// Never open a path here. The caller owns and validates the exclusive handle.
using Progress = std::function<bool(int)>;
Report inspect(int fd, uint64_t bytes, bool nilfs, const QByteArray &approval = {},
               Progress progress = {});
} // namespace DK::VolumeCheck
