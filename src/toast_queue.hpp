#pragma once

#include "ui.hpp"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <limits>
#include <utility>

namespace m1arc {

struct Toast {
    std::string text;
    float elapsed = 0.f;
    float duration = 3.2f;
    ToastKind kind = ToastKind::Info;
    std::uint32_t count = 1;
};

// Call under the UI's existing toast mutex. Match the original message and
// severity, not the rendered label. Never restart a duplicate's animation.
inline void EnqueueToast(std::deque<Toast>& queue, std::string message,
                         float seconds, ToastKind kind) {
    if (message.empty()) return;
    for (auto& toast : queue) {
        if (toast.kind != kind || toast.text != message) continue;
        if (toast.count < std::numeric_limits<std::uint32_t>::max()) ++toast.count;
        return;
    }
    queue.push_back({std::move(message), 0.f, std::max(0.6f, seconds), kind});
    while (queue.size() > 4) queue.pop_front(); // preserve bounded backlog
}

inline std::string ToastStatusLabel(std::string label, const Toast& toast) {
    if (toast.count > 1) label += " (x" + std::to_string(toast.count) + ")";
    return label;
}

} // namespace m1arc
