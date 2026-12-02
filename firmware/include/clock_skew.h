// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Pure helpers: compare the DS3231 time with the website's authenticated
// heartbeat time. Never writes the RTC; the operator still sets the clock.
#include <cstdint>
#include <cstdlib>

namespace fort { namespace iot {

constexpr int32_t CLOCK_SKEW_WARN_SECONDS = 10;
// Larger differences are treated as an unusable reference, not a correction.
constexpr int32_t CLOCK_SKEW_MAX_SECONDS = 86400;

// Accepts YYYY-MM-DDTHH:MM:SS, optional .fraction (truncated), then Z.
inline bool parseIsoUtc(const char *text, uint32_t &epoch) {
    if (!text) return false;
    const auto digits = [&](int at, int count, int &value) {
        value = 0;
        for (int i = 0; i < count; ++i) {
            const char c = text[at + i];
            if (c < '0' || c > '9') return false;
            value = value * 10 + (c - '0');
        }
        return true;
    };
    int y, mo, d, h, mi, s;
    if (!digits(0, 4, y) || text[4] != '-' || !digits(5, 2, mo) || text[7] != '-' ||
        !digits(8, 2, d) || text[10] != 'T' || !digits(11, 2, h) || text[13] != ':' ||
        !digits(14, 2, mi) || text[16] != ':' || !digits(17, 2, s))
        return false;
    int at = 19;
    if (text[at] == '.') {
        ++at;
        if (text[at] < '0' || text[at] > '9') return false;
        while (text[at] >= '0' && text[at] <= '9') ++at;
    }
    if (text[at] != 'Z' || text[at + 1] != 0) return false;
    static const uint8_t days[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (y < 2000 || y > 2099 || mo < 1 || mo > 12 || d < 1 ||
        d > days[mo - 1] - (mo == 2 && !leap ? 1 : 0) || h > 23 || mi > 59 || s > 59)
        return false;
    // Days from civil (Howard Hinnant), valid for the accepted range.
    const int yy = y - (mo <= 2);
    const int era = yy / 400, yoe = yy - era * 400;
    const int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const int64_t z = int64_t(era) * 146097 + doe - 719468;
    epoch = uint32_t(z * 86400 + h * 3600 + mi * 60 + s);
    return true;
}

inline bool rawClockSkew(uint32_t deviceUTC,const char *serverTime,int64_t &skew){
  uint32_t server=0;
  if(!deviceUTC||!parseIsoUtc(serverTime,server))return false;
  skew=int64_t(server)-int64_t(deviceUTC);return true;
}

// skew = server - device. Rejects an absent device clock or an implausible gap.
inline bool clockSkew(uint32_t deviceUTC, const char *serverTime, int32_t &skew) {
    uint32_t server;
    if (!deviceUTC || !parseIsoUtc(serverTime, server)) return false;
    const int64_t gap = int64_t(server) - int64_t(deviceUTC);
    if (gap > CLOCK_SKEW_MAX_SECONDS || gap < -CLOCK_SKEW_MAX_SECONDS) return false;
    skew = int32_t(gap);
    return true;
}

// Server-referenced time for comparing server deadlines such as live_until_utc.
inline uint32_t serverReferencedUTC(uint32_t deviceUTC, bool known, int32_t skew) {
    return known ? uint32_t(int64_t(deviceUTC) + skew) : deviceUTC;
}

inline bool clockSkewWarning(bool known, int32_t skew) {
    return known && std::abs(skew) > CLOCK_SKEW_WARN_SECONDS;
}

}} // namespace fort::iot
