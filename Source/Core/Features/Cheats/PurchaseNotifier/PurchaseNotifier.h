#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace purchase_notifier {

struct CapturedPurchase {
    uint64_t sequence = 0;
    uint64_t eventId = 0;
    uint64_t arg0 = 0;
    uint64_t arg1 = 0;
    uint64_t arg2 = 0;
    uint64_t arg3 = 0;
};

void thread();
std::vector<CapturedPurchase> get_captured_purchases();
// Drain queued UI toasts (call from render thread).
std::vector<std::string> drain_toasts();
void replay_product(uintptr_t context, uint64_t userId, uint64_t productId, bool purchased);

} // namespace purchase_notifier
