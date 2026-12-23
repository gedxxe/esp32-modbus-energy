// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Start-up choice of the meter mode (power or gas) from the saved settings
// and the meter profile of the compiled website card. Pure, so that the host
// tests cover every case without NVS.
#include "flow_meter.h"
#include <string.h>

namespace fort { namespace flow_meter {

// The mode a compiled card asks for. None: no card, or a LoRa-only build.
enum class CardMode : uint8_t { None, Power, Gas };

inline CardMode cardMode(const char *cardProfile) {
    if (!cardProfile || !cardProfile[0]) return CardMode::None;
    return !strcmp(cardProfile, PROFILE_KEY) ? CardMode::Gas : CardMode::Power;
}

struct ModeChoice {
    bool ready = false;     // false: stop reading until a mode is saved
    bool fromCard = false;  // no saved mode, the card chose it (not written to NVS)
    bool mismatch = false;  // a saved mode differs from the card's mode
    Settings settings{};
};

// A saved mode always wins, also when it does not match the card. Without a
// saved mode a gas card selects gas mode with the default slave and baud
// rate; every other case keeps the power default.
inline ModeChoice chooseMode(SavedMode saved, const Settings &stored, CardMode card) {
    ModeChoice choice;
    if (saved == SavedMode::Damaged) return choice;
    choice.ready = true;
    if (saved == SavedMode::Saved) {
        choice.settings = stored;
        choice.mismatch = card != CardMode::None &&
            (card == CardMode::Gas) != (stored.source == FLOW);
        return choice;
    }
    if (card == CardMode::Gas) {
        choice.settings.source = FLOW;
        choice.fromCard = true;
    }
    return choice;
}

}} // namespace fort::flow_meter
