#pragma once
#include <cstdint>
#include <unordered_set>

// A resume may precede DRM becoming ready. Only ever dereference objects
// returned by the current layout walk, never saved output pointers.
class ResumeScanouts {
    bool active = false;
    std::unordered_set<std::uintptr_t> completed;

  public:
    void begin() {
        completed.clear();
        active = true;
    }
    void finish() {
        active = false;
        completed.clear();
    }

    template <typename Output, typename Configure, typename Release>
    bool restore(Output *head, bool drm, Configure configure, Release release) {
        if (!active || !head || !drm || !head->enabled || !head->swapchain)
            return false;
        const auto id = reinterpret_cast<std::uintptr_t>(head);
        if (completed.contains(id))
            return false;
        auto previous = head->swapchain;
        decltype(previous) fresh = nullptr;
        // wlroots tests the candidate against the current mode before
        // returning it. Preserve the working chain if the test fails.
        if (!configure(&fresh) || !fresh || fresh == previous)
            return false;
        head->swapchain = fresh;
        completed.insert(id);
        release(previous);
        return true;
    }
};
