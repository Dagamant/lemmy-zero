/*
 * SPDX-License-Identifier: MIT
 */

#include "styles.h"

#include "asset_manager.h"

namespace view {
namespace {

const lv_font_t* pick(const lv_font_t* font, const lv_font_t* fallback) {
    return font ? font : fallback;
}

} // namespace

Styles& Styles::get() {
    static Styles styles;
    return styles;
}

void Styles::init(app::AssetManager& assets, bool dark_mode) {
    if (!initialized_) {
        using app::StandardFontWeight;
        fonts_.title = pick(assets.load_standard_font(13), &lv_font_montserrat_14);
        fonts_.body = pick(assets.load_standard_font(12, StandardFontWeight::Regular),
                           &lv_font_montserrat_12);
        fonts_.item = pick(assets.load_standard_font(12), &lv_font_montserrat_12);
        fonts_.meta = pick(assets.load_standard_font(10, StandardFontWeight::Regular),
                           &lv_font_montserrat_10);
        fonts_.meta_bold = pick(assets.load_standard_font(10), &lv_font_montserrat_10);
        fonts_.footer = pick(assets.load_standard_font(10, StandardFontWeight::Regular),
                             &lv_font_montserrat_10);

        for (auto* style : {&text_, &muted_, &accent_, &positive_, &negative_, &warning_,
                            &item_, &selected_, &footer_, &popup_, &image_box_}) {
            lv_style_init(style);
        }
        initialized_ = true;
    }
    apply_palette(dark_mode);
}

void Styles::apply_palette(bool dark_mode) {
    colors_ = palette(dark_mode);
    const auto muted = lv_color_mix(colors_.text, colors_.surface, LV_OPA_60);

    lv_style_set_text_color(&text_, colors_.text);
    lv_style_set_text_color(&muted_, muted);
    lv_style_set_text_color(&accent_, colors_.primary);
    lv_style_set_text_color(&positive_, dark_mode ? lv_color_hex(0xf2994a) : lv_color_hex(0xd35400));
    lv_style_set_text_color(&negative_, colors_.info);
    lv_style_set_text_color(&warning_, colors_.warning);

    lv_style_set_bg_opa(&item_, LV_OPA_TRANSP);
    lv_style_set_border_side(&item_, LV_BORDER_SIDE_LEFT);
    lv_style_set_border_width(&item_, 2);
    lv_style_set_border_color(&item_, colors_.surface);
    lv_style_set_pad_left(&item_, 6);
    lv_style_set_pad_right(&item_, 6);
    lv_style_set_pad_top(&item_, 2);
    lv_style_set_pad_bottom(&item_, 2);

    lv_style_set_bg_color(&selected_, lv_color_mix(colors_.primary, colors_.surface, LV_OPA_20));
    lv_style_set_bg_opa(&selected_, LV_OPA_COVER);
    lv_style_set_border_color(&selected_, colors_.primary);

    lv_style_set_text_color(&footer_, muted);
    lv_style_set_bg_color(&footer_, colors_.bar);
    lv_style_set_bg_opa(&footer_, LV_OPA_COVER);
    lv_style_set_text_font(&footer_, fonts_.footer);

    lv_style_set_bg_color(&popup_, colors_.surface);
    lv_style_set_bg_opa(&popup_, LV_OPA_COVER);
    lv_style_set_border_color(&popup_, colors_.primary);
    lv_style_set_border_width(&popup_, 1);
    lv_style_set_radius(&popup_, 4);
    lv_style_set_pad_all(&popup_, 4);
    lv_style_set_shadow_width(&popup_, 12);
    lv_style_set_shadow_opa(&popup_, LV_OPA_40);
    lv_style_set_shadow_color(&popup_, lv_color_black());

    lv_style_set_bg_color(&image_box_, colors_.surface);
    lv_style_set_bg_opa(&image_box_, LV_OPA_COVER);
    lv_style_set_border_color(&image_box_, colors_.border);
    lv_style_set_border_width(&image_box_, 1);
    lv_style_set_radius(&image_box_, 3);
    lv_style_set_clip_corner(&image_box_, true);
    lv_style_set_text_color(&image_box_, colors_.text_disabled);

    for (auto* style : {&text_, &muted_, &accent_, &positive_, &negative_, &warning_,
                        &item_, &selected_, &footer_, &popup_, &image_box_}) {
        lv_obj_report_style_change(style);
    }
}

} // namespace view
