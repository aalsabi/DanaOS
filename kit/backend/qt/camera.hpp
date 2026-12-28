#pragma once
#include "native.hpp"

namespace DK {
// Tests supply a stream here. The public application only accepts a mode switch.
struct CameraSource {
    QString name;
    QStringList pipeline;
};
using CameraSources = std::function<QList<CameraSource>()>;
Frame *camera(bool magnifier, CameraSources sources = {});
} // namespace DK
