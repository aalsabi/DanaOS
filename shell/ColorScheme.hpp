#pragma once
#include <string>

namespace DK {
// Returns only a value the shell owns. Empty means there is no managed override.
std::string publishColorScheme(const std::string &previous, bool enabled, bool dark);
}
