#pragma once
#include "native.hpp"
namespace DK {
struct BatteryReading {
    QString name;
    QString state;
    int percent = -1;
    double watts = -1;
    double wattHours = -1;
};
QList<BatteryReading> batteryReadings(const QString &root);
std::function<void()> powerPanel(Frame *, QBoxLayout *);
} // namespace DK
