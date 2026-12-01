// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "flow_meter.h"

namespace fort { namespace flow_meter {

struct Alarms {
    uint8_t active = 0;
    uint8_t count[ALARM_COUNT]{};
    uint32_t lastGood = 0;
    bool monitoring = false;

    void evaluate(unsigned i, bool condition, uint8_t debounce) {
        const uint8_t mask = uint8_t(1u << i);
        if (condition == bool(active & mask)) { count[i] = 0; return; }
        if (++count[i] >= debounce) {
            active ^= mask;
            count[i] = 0;
        }
    }

    // Only a successful new poll counts toward measurement thresholds or link
    // recovery. The timer activates link loss even if polls are simply silent.
    void update(uint32_t now, const AlarmSettings &settings, const Sample *sample,
                bool lostSample) {
        if (!monitoring || sample) { lastGood = now; monitoring = true; }
        const float values[] = {sample ? sample->pressure : float(NAN),
                                sample ? sample->pressure : float(NAN),
                                sample ? sample->standard : float(NAN)};
        for (unsigned i = 0; i < THRESHOLD_COUNT; ++i) {
            const uint8_t mask = uint8_t(1u << i);
            if (!(settings.enabled & mask)) { active &= uint8_t(~mask); count[i] = 0; continue; }
            if (!sample || !isfinite(values[i])) {
                if (lostSample || sample) count[i] = 0;
                continue;
            }
            const auto &limit = settings.thresholds[i];
            const bool latched = active & mask;
            const bool triggered = i == PRESSURE_LOW
                ? (latched ? values[i] < limit.value + limit.hysteresis : values[i] < limit.value)
                : (latched ? values[i] > limit.value - limit.hysteresis : values[i] > limit.value);
            evaluate(i, triggered, settings.debounce);
        }
        const uint8_t link = 1u << LINK_LOST;
        if (!(settings.enabled & link)) { active &= uint8_t(~link); count[LINK_LOST] = 0; }
        else if (sample) evaluate(LINK_LOST, false, settings.debounce);
        else if (uint32_t(now - lastGood) >= settings.linkLostMs) {
            active |= link;
            count[LINK_LOST] = 0;
        } else if (lostSample) count[LINK_LOST] = 0;
    }
};

}} // namespace fort::flow_meter
