/*
 * SPDX-License-Identifier: MIT
 */

#include "ui_dispatcher.h"

namespace app {

UiDispatcher::UiDispatcher() {
    timer_ = lv_timer_create(timer_cb, 20, this);
}

UiDispatcher::~UiDispatcher() {
    if (timer_) lv_timer_delete(timer_);
}

void UiDispatcher::post(std::function<void()> task) {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_.push_back(std::move(task));
}

void UiDispatcher::timer_cb(lv_timer_t* timer) {
    static_cast<UiDispatcher*>(lv_timer_get_user_data(timer))->drain();
}

void UiDispatcher::drain() {
    std::vector<std::function<void()>> tasks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tasks.swap(pending_);
    }
    for (auto& task : tasks) task();
}

} // namespace app
