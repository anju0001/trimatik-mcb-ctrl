// Zeitregister des DS3231 <-> Sekunden seit 1970 (UTC). Ohne Arduino-Abhängigkeit, Test: test_host/.
#pragma once
#include <stdint.h>

namespace rtcz {
inline int64_t days(int y, int m, int d) {   // Tage seit 1.1.1970 (gregorianisch)
  y -= m <= 2;
  int era = y / 400;
  int yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return (int64_t)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
inline bool bcd(uint8_t v, int lo, int hi, int *out) {
  if ((v & 15) > 9 || (v >> 4) > 9) return false;
  *out = (v >> 4) * 10 + (v & 15);
  return *out >= lo && *out <= hi;
}
inline uint8_t toBcd(int v) { return (uint8_t)((v / 10) << 4 | (v % 10)); }

// r = Register 00..06; false bei unmöglichen Werten
inline bool decode(const uint8_t r[7], int64_t *t) {
  int s, mi, h, d, m, y;
  if (r[2] & 0x40) return false;   // 12-h-Format: von uns nie geschrieben
  if (!bcd(r[0], 0, 59, &s) || !bcd(r[1], 0, 59, &mi) || !bcd(r[2], 0, 23, &h) || !bcd(r[4], 1, 31, &d) ||
      !bcd(r[5] & 0x7F, 1, 12, &m) || !bcd(r[6], 0, 99, &y))
    return false;
  *t = days(2000 + y, m, d) * 86400 + h * 3600 + mi * 60 + s;
  return true;
}
inline void encode(int64_t t, uint8_t r[7]) {
  int64_t z = t / 86400;
  int sec = (int)(t % 86400);
  int wd = (int)((z + 3) % 7) + 1;   // 1 = Montag
  z += 719468;
  int era = (int)(z / 146097), doe = (int)(z - (int64_t)era * 146097);
  int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9, y = yoe + era * 400 + (m <= 2);
  r[0] = toBcd(sec % 60);
  r[1] = toBcd(sec / 60 % 60);
  r[2] = toBcd(sec / 3600);
  r[3] = (uint8_t)wd;
  r[4] = toBcd(d);
  r[5] = toBcd(m);
  r[6] = toBcd(y - 2000);
}
}  // namespace rtcz
