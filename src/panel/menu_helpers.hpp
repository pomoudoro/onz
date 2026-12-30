#pragma once

#include <imgui/imgui.h>
#include <nlohmann/json.hpp>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>

namespace onz::panel::uih {

using nlohmann::json;

inline json& sec_obj(json& j, const char* k) {
    if (!j.is_object()) j = json::object();
    if (!j.contains(k) || !j[k].is_object()) j[k] = json::object();
    return j[k];
}

inline float getf(const json& j, const char* k, float def) {
    return (j.is_object() && j.contains(k) && j[k].is_number()) ? j[k].get<float>() : def;
}
inline int geti(const json& j, const char* k, int def) {
    return (j.is_object() && j.contains(k) && j[k].is_number()) ? j[k].get<int>() : def;
}
inline bool getb(const json& j, const char* k, bool def) {
    return (j.is_object() && j.contains(k) && j[k].is_boolean()) ? j[k].get<bool>() : def;
}
inline std::string gets(const json& j, const char* k, const char* def) {
    return (j.is_object() && j.contains(k) && j[k].is_string()) ? j[k].get<std::string>() : std::string(def);
}

inline bool checkbox(const char* label, json& sec, const char* key, bool& dirty) {
    bool v = getb(sec, key, false);
    char id[160];
    std::snprintf(id, sizeof(id), "%s##%s", label, key);
    if (ImGui::Checkbox(id, &v)) {
        sec[key] = v;
        dirty = true;
        return true;
    }
    return false;
}

inline bool slider_f(const char* label, json& sec, const char* key, float lo, float hi, const char* fmt, bool& dirty) {
    float v = getf(sec, key, lo);
    char id[160];
    std::snprintf(id, sizeof(id), "%s##%s", label, key);
    if (ImGui::SliderFloat(id, &v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp)) {
        sec[key] = v;
        dirty = true;
        return true;
    }
    return false;
}

inline bool slider_i(const char* label, json& sec, const char* key, int lo, int hi, bool& dirty) {
    int v = geti(sec, key, lo);
    char id[160];
    std::snprintf(id, sizeof(id), "%s##%s", label, key);
    if (ImGui::SliderInt(id, &v, lo, hi, "%d", ImGuiSliderFlags_AlwaysClamp)) {
        sec[key] = v;
        dirty = true;
        return true;
    }
    return false;
}

inline bool input_u64(const char* label, json& sec, const char* key, bool& dirty) {
    unsigned long long v = 0;
    if (sec.is_object() && sec.contains(key) && sec[key].is_number_unsigned()) {
        v = sec[key].get<unsigned long long>();
    } else if (sec.is_object() && sec.contains(key) && sec[key].is_number_integer()) {
        v = static_cast<unsigned long long>(sec[key].get<long long>());
    }
    char id[160];
    std::snprintf(id, sizeof(id), "%s##%s", label, key);
    if (ImGui::InputScalar(id, ImGuiDataType_U64, &v)) {
        sec[key] = static_cast<uint64_t>(v);
        dirty = true;
        return true;
    }
    return false;
}

inline bool combo_str(const char* label, json& sec, const char* key, const char* const* items, const char* const* values,
                      int count, bool& dirty) {
    const std::string cur = gets(sec, key, items[0]);
    int cur_idx = 0;
    for (int i = 0; i < count; ++i) {
        if (cur == values[i] || cur == items[i]) {
            cur_idx = i;
            break;
        }
    }
    char id[160];
    std::snprintf(id, sizeof(id), "%s##%s", label, key);
    bool changed = false;
    if (ImGui::BeginCombo(id, items[cur_idx])) {
        for (int i = 0; i < count; ++i) {
            const bool sel = (i == cur_idx);
            if (ImGui::Selectable(items[i], sel)) {
                if (i != cur_idx) {
                    sec[key] = values[i];
                    dirty = true;
                    changed = true;
                }
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

inline void text_dim(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.65f, 0.70f, 1.0f));
    ImGui::TextV(fmt, args);
    ImGui::PopStyleColor();
    va_end(args);
}

inline void text_ok(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.48f, 0.86f, 0.56f, 1.0f));
    ImGui::TextV(fmt, args);
    ImGui::PopStyleColor();
    va_end(args);
}

inline void text_err(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.48f, 0.38f, 1.0f));
    ImGui::TextV(fmt, args);
    ImGui::PopStyleColor();
    va_end(args);
}

inline void text_hot(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.55f, 0.42f, 1.0f));
    ImGui::TextV(fmt, args);
    ImGui::PopStyleColor();
    va_end(args);
}

}  // namespace onz::panel::uih
