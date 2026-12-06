// Light settings contract: validation behaviour, not just the field lists that
// tools/check_settings_schema.py compares. Runs on the host with cJSON vendored
// under tests/firmware/third_party/cjson.
#include "../../firmware/piano_glint/src/web_config.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace pianoglint;

static Json config() {
    auto base = defaults();
    assert(base);
    return clone(base.get());
}

static void setNumber(cJSON *doc, const char *key, int value) {
    assert(cJSON_ReplaceItemInObjectCaseSensitive(doc, key, cJSON_CreateNumber(value)));
}

static void setString(cJSON *doc, const char *key, const char *value) {
    assert(cJSON_ReplaceItemInObjectCaseSensitive(doc, key, cJSON_CreateString(value)));
}

static bool accepts(const char *expected, Json doc) {
    const char *error = validate(doc.get());
    if (!expected) {
        if (error) std::fprintf(stderr, "expected valid, got: %s\n", error);
        return error == nullptr;
    }
    if (!error) {
        std::fprintf(stderr, "expected error '%s', got success\n", expected);
        return false;
    }
    if (std::strcmp(error, expected) != 0) {
        std::fprintf(stderr, "expected error '%s', got '%s'\n", expected, error);
        return false;
    }
    return true;
}

static void defaultsAreValid() {
    assert(accepts(nullptr, config()));
}

static void defaultsAreIndependentCopies() {
    auto first = config();
    auto second = config();
    assert(first && second);
    setNumber(first.get(), "brightness", 1);
    assert(number(get(first.get(), "brightness")) == 1);
    assert(number(get(second.get(), "brightness")) == 32);
}

static void rejectsUnknownAndMissingFields() {
    auto doc = config();
    assert(cJSON_AddNumberToObject(doc.get(), "unknown_field", 1));
    assert(accepts("配置字段不完整或含有未知字段", std::move(doc)));

    auto missing = config();
    cJSON_DeleteItemFromObjectCaseSensitive(missing.get(), "brightness");
    assert(accepts("配置字段不完整或含有未知字段", std::move(missing)));
}

static void enforcesStripAndStandbyBounds() {
    auto count = config();
    setNumber(count.get(), "count", 0);
    assert(accepts("灯带或待机参数超出范围", std::move(count)));

    auto bigCount = config();
    setNumber(bigCount.get(), "count", 513);
    assert(accepts("灯带或待机参数超出范围", std::move(bigCount)));

    auto start = config();
    setNumber(start.get(), "start", 512);
    assert(accepts("灯带或待机参数超出范围", std::move(start)));

    auto density = config();
    setNumber(density.get(), "density", 29);
    assert(accepts("灯带或待机参数超出范围", std::move(density)));

    auto standby = config();
    setNumber(standby.get(), "standby_seconds", 4);
    assert(accepts("灯带或待机参数超出范围", std::move(standby)));

    auto dim = config();
    setNumber(dim.get(), "standby_brightness", 4);
    assert(accepts("灯带或待机参数超出范围", std::move(dim)));

    auto bright = config();
    setNumber(bright.get(), "standby_brightness", 101);
    assert(accepts("灯带或待机参数超出范围", std::move(bright)));

    auto range = config();
    setNumber(range.get(), "note_min", 80);
    setNumber(range.get(), "note_max", 40);
    assert(accepts("方向或琴键范围无效", std::move(range)));

    auto order = config();
    setString(order.get(), "pixel_order", "WRONG");
    assert(accepts("未知的灯带通道顺序", std::move(order)));

    auto mode = config();
    setString(mode.get(), "standby_mode", "glitter");
    assert(accepts("未知的灯带待机模式", std::move(mode)));

    for (const char *animation : {"wave", "lava_lamp", "color_ripple", "stardust", "fireworks", "rainbow_cycle"}) {
        auto doc = config();
        setString(doc.get(), "standby_mode", animation);
        assert(accepts(nullptr, std::move(doc)));
    }
}

static void enforcesAppearanceRules() {
    auto brightness = config();
    setNumber(brightness.get(), "brightness", 256);
    assert(accepts("灯光参数超出范围", std::move(brightness)));

    auto modeMs = config();
    setNumber(modeMs.get(), "mode_ms", 199);
    assert(accepts("灯光参数超出范围", std::move(modeMs)));

    auto lightMode = config();
    setString(lightMode.get(), "light_mode", "disco");
    assert(accepts("未知的演奏灯光模式", std::move(lightMode)));

    auto colorMode = config();
    setString(colorMode.get(), "color_mode", "plasma");
    assert(accepts("未知的演奏配色模式", std::move(colorMode)));

    auto color = config();
    cJSON *colorA = cJSON_GetObjectItemCaseSensitive(color.get(), "color_a");
    assert(cJSON_ReplaceItemInArray(colorA, 0, cJSON_CreateNumber(300)));
    assert(accepts("颜色必须是三个 0–255 整数", std::move(color)));

    auto stops = config();
    cJSON *gradient = cJSON_GetObjectItemCaseSensitive(stops.get(), "gradient_stops");
    for (int i = 0; i < 7; ++i) {
        auto *stop = cJSON_CreateArray();
        cJSON_AddItemToArray(stop, cJSON_CreateNumber(40 + i));
        auto *rgb = cJSON_CreateArray();
        for (int c = 0; c < 3; ++c) cJSON_AddItemToArray(rgb, cJSON_CreateNumber(c));
        cJSON_AddItemToArray(stop, rgb);
        cJSON_AddItemToArray(gradient, stop);
    }
    assert(accepts("渐变配色最多设置 6 个中间色点", std::move(stops)));

    auto unordered = config();
    cJSON *ordered = cJSON_GetObjectItemCaseSensitive(unordered.get(), "gradient_stops");
    for (int note : {60, 40}) {
        auto *stop = cJSON_CreateArray();
        cJSON_AddItemToArray(stop, cJSON_CreateNumber(note));
        auto *rgb = cJSON_CreateArray();
        for (int c = 0; c < 3; ++c) cJSON_AddItemToArray(rgb, cJSON_CreateNumber(c));
        cJSON_AddItemToArray(stop, rgb);
        cJSON_AddItemToArray(ordered, stop);
    }
    assert(accepts("渐变色点需要按 MIDI 键号 21–108 递增排列，键号不可重复", std::move(unordered)));

    auto zones = config();
    cJSON *limits = cJSON_GetObjectItemCaseSensitive(zones.get(), "zone_limits");
    assert(cJSON_ReplaceItemInArray(limits, 0, cJSON_CreateNumber(90)));
    assert(accepts("低音区和中音区的末键必须按音高递增", std::move(zones)));

    auto curve = config();
    setNumber(curve.get(), "velocity_curve", 101);
    assert(accepts("灯光参数超出范围", std::move(curve)));

    auto rainbowScale = config();
    setNumber(rainbowScale.get(), "rainbow_scale", 24);
    assert(accepts("灯光参数超出范围", std::move(rainbowScale)));

    auto rainbowOffset = config();
    setNumber(rainbowOffset.get(), "rainbow_offset", 360);
    assert(accepts("灯光参数超出范围", std::move(rainbowOffset)));

    auto palette = config();
    setString(palette.get(), "rainbow_palette", "dark");
    assert(accepts("未知的彩虹调色板", std::move(palette)));

    auto flicker = config();
    setNumber(flicker.get(), "pulse_flicker", 101);
    assert(accepts("灯光参数超出范围", std::move(flicker)));

    auto hand = config();
    cJSON *handColor = cJSON_GetObjectItemCaseSensitive(hand.get(), "hand_left_color");
    assert(cJSON_ReplaceItemInArray(handColor, 0, cJSON_CreateNumber(256)));
    assert(accepts("颜色必须是三个 0–255 整数", std::move(hand)));
}

static void enforcesPresetsOffsetsAndCalibration() {
    // Name rules are enforced by presetName(): 1-20 characters, no control codes.
    PresetName name{};
    auto *longText = cJSON_CreateString("123456789012345678901");
    assert(!presetName(longText, name));
    cJSON_Delete(longText);
    auto *blank = cJSON_CreateString("   ");
    assert(!presetName(blank, name));
    cJSON_Delete(blank);
    auto *short_ = cJSON_CreateString("夜间");
    assert(presetName(short_, name));
    cJSON_Delete(short_);
    assert(std::strcmp(name.text, "夜间") == 0);

    auto offsets = config();
    cJSON *offsetRows = cJSON_GetObjectItemCaseSensitive(offsets.get(), "offsets");
    for (int i = 0; i < 17; ++i) {
        auto *segment = cJSON_CreateArray();
        cJSON_AddItemToArray(segment, cJSON_CreateNumber(40));
        cJSON_AddItemToArray(segment, cJSON_CreateNumber(1));
        cJSON_AddItemToArray(offsetRows, segment);
    }
    assert(accepts("分段修正最多 16 项", std::move(offsets)));

    auto key = config();
    cJSON *mapping = cJSON_GetObjectItemCaseSensitive(key.get(), "note_map");
    cJSON_AddItemToObject(mapping, "060", cJSON_CreateNumber(1));
    assert(accepts("逐键校准需要 MIDI 21–108 与有效灯珠索引，-1 表示忽略", std::move(key)));

    auto index = config();
    cJSON *indexes = cJSON_GetObjectItemCaseSensitive(index.get(), "note_map");
    cJSON_AddItemToObject(indexes, "60", cJSON_CreateNumber(999));
    assert(accepts("逐键校准需要 MIDI 21–108 与有效灯珠索引，-1 表示忽略", std::move(index)));
}

static void upgradesOldConfigs() {
    auto doc = config();
    cJSON_DeleteItemFromObjectCaseSensitive(doc.get(), "gradient_stops");
    assert(validate(doc.get(), false) != nullptr);
    assert(validate(doc.get(), true) == nullptr);

    auto curve = config();
    cJSON_DeleteItemFromObjectCaseSensitive(curve.get(), "velocity_curve");
    assert(validate(curve.get(), false) != nullptr);
    assert(validate(curve.get(), true) == nullptr);
    assert(number(get(curve.get(), "velocity_curve")) == 0);

    auto dim = config();
    cJSON_DeleteItemFromObjectCaseSensitive(dim.get(), "standby_brightness");
    assert(validate(dim.get(), false) != nullptr);
    assert(validate(dim.get(), true) == nullptr);
    assert(number(get(dim.get(), "standby_brightness")) == 100);
}

// Contract v6 moved from a relative pixel shift to the absolute index of the
// lowest key. Old settings must keep every LED where it was before.
static void migratesShiftToStart() {
    auto doc = config();
    cJSON_DeleteItemFromObjectCaseSensitive(doc.get(), "start");
    assert(cJSON_AddNumberToObject(doc.get(), "shift", 5));
    assert(validate(doc.get(), false) != nullptr);
    assert(validate(doc.get(), true) == nullptr);
    assert(number(get(doc.get(), "start")) == 7 && get(doc.get(), "shift") == nullptr);

    auto reversed = config();
    cJSON_DeleteItemFromObjectCaseSensitive(reversed.get(), "start");
    assert(cJSON_AddNumberToObject(reversed.get(), "shift", 0));
    cJSON_ReplaceItemInObjectCaseSensitive(reversed.get(), "reverse", cJSON_CreateTrue());
    assert(validate(reversed.get(), true) == nullptr);
    assert(number(get(reversed.get(), "start")) == 174);

    auto shifted = config();
    cJSON_DeleteItemFromObjectCaseSensitive(shifted.get(), "start");
    assert(cJSON_AddNumberToObject(shifted.get(), "shift", -6));
    assert(validate(shifted.get(), true) == nullptr);
    assert(number(get(shifted.get(), "start")) == 0);

    auto both = config();
    assert(cJSON_AddNumberToObject(both.get(), "shift", 9));
    assert(validate(both.get(), true) == nullptr);
    assert(number(get(both.get(), "start")) == 2 && get(both.get(), "shift") == nullptr);
}

static void backfillsPresetFieldsAddedLater() {
    auto doc = config();
    auto appearance = object();
    for (const char *key : appearanceKeys) {
        if (std::strcmp(key, "velocity_curve") == 0 || std::strcmp(key, "rainbow_palette") == 0 ||
            std::strcmp(key, "rainbow_scale") == 0 || std::strcmp(key, "rainbow_offset") == 0 ||
            std::strcmp(key, "pulse_flicker") == 0 || std::strcmp(key, "hand_left_color") == 0 ||
            std::strcmp(key, "hand_right_color") == 0) continue;
        assert(set(appearance.get(), key, clone(get(doc.get(), key))));
    }
    auto row = object();
    assert(cJSON_AddStringToObject(row.get(), "name", "夜间") != nullptr);
    assert(set(row.get(), "appearance", std::move(appearance)));
    assert(append(get(doc.get(), "presets"), std::move(row)));
    // Older presets did not store the curve; validation fills the default.
    assert(accepts(nullptr, std::move(doc)));
}

static void diffsStructuralChanges() {
    auto base = config();
    auto brightness = clone(base.get());
    setNumber(brightness.get(), "brightness", 64);
    assert(!structurallyDifferent(base.get(), brightness.get()));

    auto count = clone(base.get());
    setNumber(count.get(), "count", 100);
    assert(structurallyDifferent(base.get(), count.get()));

    auto merged = clone(base.get());
    auto patch = object();
    assert(cJSON_AddNumberToObject(patch.get(), "brightness", 12));
    assert(cJSON_AddNumberToObject(patch.get(), "start", 3));
    assert(merge(merged.get(), patch.get()) == nullptr);
    assert(number(merged.get(), "brightness") == 12 && number(merged.get(), "start") == 3);
}

int main() {
    defaultsAreValid();
    defaultsAreIndependentCopies();
    rejectsUnknownAndMissingFields();
    enforcesStripAndStandbyBounds();
    enforcesAppearanceRules();
    enforcesPresetsOffsetsAndCalibration();
    upgradesOldConfigs();
    migratesShiftToStart();
    backfillsPresetFieldsAddedLater();
    diffsStructuralChanges();
}
