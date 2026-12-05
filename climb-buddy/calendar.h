#pragma once

// Days as packed yyyymmdd ints, the 12-hour face, and whether the RTC's date
// can be trusted.

#include <M5Unified.h>

inline int daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int)doe - 719468;
}

inline bool isLeapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

inline int daysInMonth(int year, int month) {
  static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2) {
    return isLeapYear(year) ? 29 : 28;
  }
  if (month < 1 || month > 12) {
    return 31;
  }
  return days[month];
}

// 12-hour face. 12 AM is 0 on the RTC, 12 PM is 12.
inline int hourTo12(int hour24) {
  int hour = hour24 % 12;
  if (hour < 0) {
    hour += 12;
  }
  return hour == 0 ? 12 : hour;
}

inline bool hourIsPm(int hour24) {
  return hour24 >= 12;
}

inline int hourTo24(int hour12, bool pm) {
  if (hour12 < 1) {
    hour12 = 1;
  }
  if (hour12 > 12) {
    hour12 = 12;
  }
  if (hour12 == 12) {
    return pm ? 12 : 0;
  }
  return pm ? hour12 + 12 : hour12;
}

inline int packYmd(int y, int m, int d) {
  return y * 10000 + m * 100 + d;
}

inline void unpackYmd(int ymd, int &y, int &m, int &d) {
  y = ymd / 10000;
  m = (ymd / 100) % 100;
  d = ymd % 100;
}

inline int daysBetween(int fromYmd, int toYmd) {
  int y0, m0, d0, y1, m1, d1;
  unpackYmd(fromYmd, y0, m0, d0);
  unpackYmd(toYmd, y1, m1, d1);
  return daysFromCivil(y1, m1, d1) - daysFromCivil(y0, m0, d0);
}

// A reading counts only as a real calendar date. isValid() allows days up to
// 31 in every month, and after a voltage drop on its backup supply the RTC
// flags its date as garbage.
inline bool rtcTrusted(const m5::rtc_datetime_t &dt) {
  return dt.date.isValid() && dt.time.isValid() && dt.date.year >= 2024 &&
         dt.date.date <= daysInMonth(dt.date.year, dt.date.month) && !M5.Rtc.getVoltLow();
}

inline bool clockOk() {
  return rtcTrusted(M5.Rtc.getDateTime());
}

inline int todayYmd() {
  m5::rtc_datetime_t dt = M5.Rtc.getDateTime();
  if (!rtcTrusted(dt)) {
    return 0;
  }
  return packYmd(dt.date.year, dt.date.month, dt.date.date);
}
