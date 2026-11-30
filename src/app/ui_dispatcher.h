/*
 * SPDX-License-Identifier: MIT
 *
 * Runs tasks posted from worker threads on the LVGL thread. LVGL is not
 * thread-safe, so network results are queued here and drained by a timer.
 */

#pragma once

#include "lvgl.h"

#include <functional>
#include <mutex>
#include <vector>

namespace app {

class UiDispatcher {
public:
    UiDispatcher();
    ~UiDispatcher();

    UiDispatcher(const UiDispatcher&) = delete;
    UiDispatcher& operator=(const UiDispatcher&) = delete;

    // Thread-safe.
    void post(std::function<void()> task);

private:
    static void timer_cb(lv_timer_t* timer);
    void drain();

    std::mutex mutex_;
    std::vector<std::function<void()>> pending_;
    lv_timer_t* timer_{nullptr};
};

} // namespace app
