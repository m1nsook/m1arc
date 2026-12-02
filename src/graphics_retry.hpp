#pragma once
#include <cstdint>
#include <string_view>

namespace m1arc {
// Monotonic milliseconds supplied by the caller; deterministic without Windows.
class GraphicsRetry {
public:
    bool CanAttempt(std::uint64_t now) const noexcept { return now >= next_; }
    void BeginAttempt() noexcept { ++attempts_; }
    std::uint64_t Attempts() const noexcept { return attempts_; }
    bool Failure(std::uint64_t now, std::string_view stage, std::uint32_t code) noexcept {
        next_ = now + 1000;
        const bool report = !reported_ || stage != stage_ || code != code_ ||
                            now - lastReport_ >= 10000;
        if (report) {
            reported_ = true;
            stage_ = stage; // callers provide static stage labels
            code_ = code;
            lastReport_ = now;
        }
        return report;
    }
    void Reset() noexcept { *this = GraphicsRetry{}; }
private:
    std::uint64_t attempts_ = 0;
    std::uint64_t next_ = 0, lastReport_ = 0;
    std::string_view stage_{};
    std::uint32_t code_ = 0;
    bool reported_ = false;
};
}
