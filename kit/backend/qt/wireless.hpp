#pragma once
#include "native.hpp"
namespace DK {
std::function<void()> wirelessPanel(Frame *owner, QBoxLayout *page);
QString driverReport();
} // namespace DK
