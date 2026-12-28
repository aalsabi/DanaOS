#include "../session/wayfire/resume.hpp"
#include <cstdio>
#define CHECK(x)                                                                                       \
    do {                                                                                               \
        if (!(x)) {                                                                                    \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                       \
            return 1;                                                                                  \
        }                                                                                              \
    } while (false)
struct Head {
    const char *name;
    bool enabled;
    int *swapchain;
};
int main() {
    int old = 1, fresh = 2, releases = 0, attempts = 0;
    Head intel{"eDP-1", true, &old}, nvidia{"HDMI-A-1", true, &old}, amd{"DP-1", false, &old};
    Head virtualGpu{"Virtual-1", true, &old}, nested{"WL-1", true, &old};
    ResumeScanouts phase;
    auto visit = [&](Head *head, bool usable = true) {
        return phase.restore(
            head, head != &nested,
            [&](int **chain) {
                ++attempts;
                if (usable)
                    *chain = &fresh;
                return usable;
            },
            [&](int *chain) {
                if (chain == &old)
                    ++releases;
            });
    };
    CHECK(!visit(&intel) && !attempts);
    phase.begin();
    CHECK(!visit(nullptr) && !visit(&amd) && !visit(&nested) && !attempts);
    CHECK(visit(&intel) && intel.swapchain == &fresh);
    CHECK(!visit(&nvidia, false) && nvidia.swapchain == &old && releases == 1);
    CHECK(!visit(&intel) && attempts == 2);
    CHECK(visit(&nvidia) && visit(&virtualGpu));
    amd.enabled = true;
    CHECK(visit(&amd) && releases == 4 && attempts == 5);
    phase.finish();
    CHECK(!visit(&intel));
    phase.begin();
    intel.swapchain = nullptr;
    CHECK(!visit(&intel));
    intel.swapchain = &old;
    CHECK(visit(&intel) && releases == 5);
}
