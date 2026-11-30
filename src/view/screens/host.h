/*
 * SPDX-License-Identifier: MIT
 *
 * What screens need from the application: navigation, the API client,
 * settings persistence and toasts. Implemented by app::Navigator.
 */

#pragma once

#include "client.h"
#include "image_loader.h"

#include <functional>
#include <memory>
#include <string>

namespace screen {

class BaseScreen;

enum class ToastKind { Info, Success, Warning, Error };

class Host {
public:
    virtual ~Host() = default;

    // Navigation changes are deferred to the next LVGL tick, so a screen may
    // call these from its own key handler or callbacks.
    virtual void push(std::unique_ptr<BaseScreen> screen) = 0;
    virtual void pop() = 0;
    virtual void reset_to(std::unique_ptr<BaseScreen> screen) = 0;

    // nullptr until an instance is chosen.
    virtual lemmy::Client* client() = 0;
    // Info about the connected instance (empty until connected).
    virtual const lemmy::Site& site() const = 0;
    // Checks that instance_url (normalized) is a Lemmy instance, then switches
    // to it, saves it as the default and opens its feed. On failure, `failed`
    // is called with the error and nothing changes.
    virtual void connect(const std::string& instance_url,
                         std::function<void(const lemmy::Error&)> failed) = 0;

    // Shared image downloader and cache.
    virtual lemmy::ImageLoader& images() = 0;

    virtual void save_settings() = 0;
    virtual void toast(const std::string& message, ToastKind kind = ToastKind::Info) = 0;
};

} // namespace screen
