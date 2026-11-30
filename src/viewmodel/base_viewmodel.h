/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "subjects.h"
#include "base_model.h"

#include "lvgl.h"

namespace viewmodel {

class BaseViewModel {
public:
    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    lv_subject_t* title_subject();
    lv_subject_t* dark_mode_subject();
    lv_subject_t* quit_requested_subject();

    model::BaseModel& model() { return model_; }
    model::Settings& settings() { return model_.settings(); }

    void set_title(const char* title);

    bool is_dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();
    void request_quit();

private:
    model::BaseModel model_;
    reactive::StringSubject<96> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::BoolSubject quit_requested_subject_;
};

} // namespace viewmodel
