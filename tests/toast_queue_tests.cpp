#include "toast_queue.hpp"
#include "check.hpp"
#include <iostream>

int main() {
    using namespace m1arc;
    std::deque<Toast> queue;
    EnqueueToast(queue, "", 3.2f, ToastKind::Info);
    REQUIRE(queue.empty());

    EnqueueToast(queue, "Saved", 3.2f, ToastKind::Success);
    REQUIRE(queue.size() == 1);
    REQUIRE(ToastStatusLabel("SUCCESS", queue.front()) == "SUCCESS");
    queue.front().elapsed = 1.5f;
    EnqueueToast(queue, "Saved", 5.f, ToastKind::Success);
    EnqueueToast(queue, "Saved", 5.f, ToastKind::Success);
    REQUIRE(queue.size() == 1);
    REQUIRE(queue.front().count == 3);
    REQUIRE(queue.front().elapsed == 1.5f);
    REQUIRE(queue.front().duration == 3.2f);
    REQUIRE(ToastStatusLabel("SUCCESS", queue.front()) == "SUCCESS (x3)");

    EnqueueToast(queue, "Saved", 3.2f, ToastKind::Warning);
    EnqueueToast(queue, "Other", 3.2f, ToastKind::Success);
    EnqueueToast(queue, "Saved", 3.2f, ToastKind::Warning);
    REQUIRE(queue.size() == 3);
    REQUIRE(queue[1].count == 2 && queue[1].elapsed == 0.f);
    REQUIRE(queue[2].count == 1);
    REQUIRE(queue.front().count == 3);

    queue[1].count = std::numeric_limits<std::uint32_t>::max();
    EnqueueToast(queue, "Saved", 3.2f, ToastKind::Warning);
    REQUIRE(queue[1].count == std::numeric_limits<std::uint32_t>::max());

    queue.pop_front();
    EnqueueToast(queue, "Saved", .1f, ToastKind::Success);
    REQUIRE(queue.back().count == 1 && queue.back().duration == .6f);
    EnqueueToast(queue, "Fourth", 3.f, ToastKind::Info);
    EnqueueToast(queue, "Fifth", 3.f, ToastKind::Info);
    REQUIRE(queue.size() == 4 && queue.front().text == "Other");
    std::cout << "Toast queue coalescing tests passed\n";
    return 0;
}
