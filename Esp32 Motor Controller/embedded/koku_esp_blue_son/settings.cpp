#include "settings.h"

#include <Preferences.h>
#include <Wire.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

static const char *STORAGE_NAME = "oreo";

static DiffuserSettings current = {
    8, 0, 22, 0, 30, 10, 255, 255, 255, "", "1234", 1, 1};

const DiffuserSettings &settings() {
  return current;
}

static bool allDigits(const String &text) {
  if (text.length() == 0) {
    return false;
  }
  for (unsigned i = 0; i < text.length(); i++) {
    if (!isDigit(text[i])) {
      return false;
    }
  }
  return true;
}

static bool parseTime(const String &text, uint8_t &hour, uint8_t &minute) {
  int colon = text.indexOf(':');
  if (colon <= 0 || text.indexOf(':', colon + 1) >= 0) {
    return false;
  }

  String hours = text.substring(0, colon);
  String minutes = text.substring(colon + 1);
  hours.trim();
  minutes.trim();
  if (hours.length() < 1 || hours.length() > 2 || minutes.length() != 2) {
    return false;
  }
  if (!allDigits(hours) || !allDigits(minutes)) {
    return false;
  }

  int hourValue = hours.toInt();
  int minuteValue = minutes.toInt();
  if (hourValue > 23 || minuteValue > 59) {
    return false;
  }

  hour = static_cast<uint8_t>(hourValue);
  minute = static_cast<uint8_t>(minuteValue);
  return true;
}

static String formatTime(uint8_t hour, uint8_t minute) {
  char buffer[8];
  snprintf(buffer, sizeof(buffer), "%02u:%02u", hour, minute);
  return String(buffer);
}

static bool parseUint(const String &text, long minimum, long maximum, long &value) {
  String copy = text;
  copy.trim();
  if (!allDigits(copy) || copy.length() > 5) {
    return false;
  }
  value = copy.toInt();
  return value >= minimum && value <= maximum;
}

static bool validDate(int year, int month, int day) {
  if (year < 2020 || year > 2099 || month < 1 || month > 12) {
    return false;
  }
  const uint8_t daysInMonth[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int lastDay = daysInMonth[month];
  bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
  if (month == 2 && leap) {
    lastDay = 29;
  }
  return day >= 1 && day <= lastDay;
}

static bool parseDate(const String &text, char out[11]) {
  String copy = text;
  copy.trim();
  if (copy.length() == 0) {
    out[0] = '\0';
    return true;
  }
  if (copy.length() != 10 || copy.charAt(4) != '-' || copy.charAt(7) != '-') {
    return false;
  }

  String yearText = copy.substring(0, 4);
  String monthText = copy.substring(5, 7);
  String dayText = copy.substring(8, 10);
  if (!allDigits(yearText) || !allDigits(monthText) || !allDigits(dayText)) {
    return false;
  }
  if (!validDate(yearText.toInt(), monthText.toInt(), dayText.toInt())) {
    return false;
  }

  strncpy(out, copy.c_str(), 10);
  out[10] = '\0';
  return true;
}

static uint16_t maxDurationFor(uint16_t periodMinutes) {
  uint16_t period = periodMinutes;
  if (period < 2) {
    period = 2;
  }
  if (period > 30) {
    period = 30;
  }
  return period * 60 - 5;
}

static void clampSchedule() {
  if (current.periodMinutes < 2) {
    current.periodMinutes = 2;
  }
  if (current.periodMinutes > 30) {
    current.periodMinutes = 30;
  }
  uint16_t maxDuration = maxDurationFor(current.periodMinutes);
  if (current.durationSeconds < 1) {
    current.durationSeconds = 1;
  }
  if (current.durationSeconds > maxDuration) {
    current.durationSeconds = maxDuration;
  }
}

static bool saveSettings() {
  Preferences prefs;
  if (!prefs.begin(STORAGE_NAME, false)) {
    return false;
  }
  prefs.putUChar("sh", current.startHour);
  prefs.putUChar("sm", current.startMinute);
  prefs.putUChar("eh", current.endHour);
  prefs.putUChar("em", current.endMinute);
  prefs.putUShort("per", current.periodMinutes);
  prefs.putUShort("dur", current.durationSeconds);
  prefs.putUChar("r", current.red);
  prefs.putUChar("g", current.green);
  prefs.putUChar("b", current.blue);
  prefs.putString("ess", current.essenceDate);
  prefs.putString("pw", current.password);
  prefs.putUChar("sat", current.saturday ? 1 : 0);
  prefs.putUChar("sun", current.sunday ? 1 : 0);
  prefs.end();
  return true;
}

static void copyText(char *dest, size_t destSize, const String &text) {
  strncpy(dest, text.c_str(), destSize - 1);
  dest[destSize - 1] = '\0';
}

void settingsLoad() {
  Preferences prefs;
  if (!prefs.begin(STORAGE_NAME, true)) {
    saveSettings();
    return;
  }

  if (!prefs.isKey("sh")) {
    prefs.end();
    saveSettings();
    return;
  }

  current.startHour = prefs.getUChar("sh", current.startHour);
  current.startMinute = prefs.getUChar("sm", current.startMinute);
  current.endHour = prefs.getUChar("eh", current.endHour);
  current.endMinute = prefs.getUChar("em", current.endMinute);
  current.periodMinutes = prefs.getUShort("per", current.periodMinutes);
  current.durationSeconds = prefs.getUShort("dur", current.durationSeconds);
  current.red = prefs.getUChar("r", current.red);
  current.green = prefs.getUChar("g", current.green);
  current.blue = prefs.getUChar("b", current.blue);
  copyText(current.essenceDate, sizeof(current.essenceDate), prefs.getString("ess", ""));
  copyText(current.password, sizeof(current.password), prefs.getString("pw", "1234"));
  current.saturday = prefs.getUChar("sat", 1) ? 1 : 0;
  current.sunday = prefs.getUChar("sun", 1) ? 1 : 0;
  prefs.end();

  DiffuserSettings loaded = current;
  clampSchedule();
  if (loaded.periodMinutes != current.periodMinutes ||
      loaded.durationSeconds != current.durationSeconds) {
    saveSettings();
  }
}

String settingsStartText() {
  return formatTime(current.startHour, current.startMinute);
}

String settingsEndText() {
  return formatTime(current.endHour, current.endMinute);
}

String settingsPeriodText() {
  return String(current.periodMinutes);
}

String settingsDurationText() {
  return String(current.durationSeconds);
}

String settingsRgbText() {
  char buffer[16];
  snprintf(buffer, sizeof(buffer), "%u,%u,%u", current.red, current.green, current.blue);
  return String(buffer);
}

String settingsEssenceText() {
  return String(current.essenceDate);
}

String settingsPasswordText() {
  return String(current.password);
}

static String activeText(uint8_t active) {
  return active ? String("1") : String("0");
}

String settingsSaturdayText() {
  return activeText(current.saturday);
}

String settingsSundayText() {
  return activeText(current.sunday);
}

static bool parseActive(const String &text, uint8_t &active) {
  String copy = text;
  copy.trim();
  copy.toLowerCase();
  if (copy == "1" || copy == "aktif" || copy == "active" || copy == "on" || copy == "true") {
    active = 1;
    return true;
  }
  if (copy == "0" || copy == "pasif" || copy == "passive" || copy == "off" || copy == "false") {
    active = 0;
    return true;
  }
  return false;
}

static bool assignDay(uint8_t &field, const String &text) {
  uint8_t active = 0;
  if (!parseActive(text, active)) {
    return false;
  }
  DiffuserSettings backup = current;
  field = active;
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}

bool settingsSetStart(const String &text) {
  uint8_t hour = 0;
  uint8_t minute = 0;
  if (!parseTime(text, hour, minute)) {
    return false;
  }
  DiffuserSettings backup = current;
  current.startHour = hour;
  current.startMinute = minute;
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}

bool settingsSetEnd(const String &text) {
  uint8_t hour = 0;
  uint8_t minute = 0;
  if (!parseTime(text, hour, minute)) {
    return false;
  }
  DiffuserSettings backup = current;
  current.endHour = hour;
  current.endMinute = minute;
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}

bool settingsSetPeriod(const String &text) {
  long value = 0;
  if (!parseUint(text, 2, 30, value)) {
    return false;
  }
  DiffuserSettings backup = current;
  current.periodMinutes = static_cast<uint16_t>(value);
  uint16_t maxDuration = maxDurationFor(current.periodMinutes);
  if (current.durationSeconds > maxDuration) {
    current.durationSeconds = maxDuration;
  }
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}

bool settingsSetDuration(const String &text) {
  long value = 0;
  if (!parseUint(text, 1, maxDurationFor(current.periodMinutes), value)) {
    return false;
  }
  DiffuserSettings backup = current;
  current.durationSeconds = static_cast<uint16_t>(value);
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}

bool settingsSetRgb(const String &text) {
  int first = text.indexOf(',');
  int second = first >= 0 ? text.indexOf(',', first + 1) : -1;
  if (first < 0 || second < 0 || text.indexOf(',', second + 1) >= 0) {
    return false;
  }

  long red = 0;
  long green = 0;
  long blue = 0;
  if (!parseUint(text.substring(0, first), 0, 255, red) ||
      !parseUint(text.substring(first + 1, second), 0, 255, green) ||
      !parseUint(text.substring(second + 1), 0, 255, blue)) {
    return false;
  }

  DiffuserSettings backup = current;
  current.red = static_cast<uint8_t>(red);
  current.green = static_cast<uint8_t>(green);
  current.blue = static_cast<uint8_t>(blue);
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}

bool settingsSetEssence(const String &text) {
  char date[11];
  if (!parseDate(text, date)) {
    return false;
  }
  DiffuserSettings backup = current;
  memcpy(current.essenceDate, date, sizeof(current.essenceDate));
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}

bool settingsSetSaturday(const String &text) {
  return assignDay(current.saturday, text);
}

bool settingsSetSunday(const String &text) {
  return assignDay(current.sunday, text);
}

static bool clockReady = false;

static bool clockIsValid() {
  time_t now = time(nullptr);
  struct tm parts;
  gmtime_r(&now, &parts);
  return parts.tm_year + 1900 >= 2024;
}

static bool applyClock(int year, int month, int day, int hour, int minute, int second) {
  struct tm parts = {};
  parts.tm_year = year - 1900;
  parts.tm_mon = month - 1;
  parts.tm_mday = day;
  parts.tm_hour = hour;
  parts.tm_min = minute;
  parts.tm_sec = second;
  parts.tm_isdst = 0;
  time_t epoch = mktime(&parts);
  if (epoch < 0) {
    return false;
  }

  timeval clock = {};
  clock.tv_sec = epoch;
  if (settimeofday(&clock, nullptr) != 0) {
    return false;
  }
  clockReady = true;
  return true;
}

// PCF8563, pil ile saat tutar. SDA IO4, SCL IO3. INT IO2'ye bagli, kullanilmiyor
// (kesmeler kapali tutulur).
static const uint8_t RTC_SDA_PIN = 4;
static const uint8_t RTC_SCL_PIN = 3;
static const uint8_t RTC_ADDR = 0x51;
static const uint8_t RTC_CONTROL1_REG = 0x00;
static const uint8_t RTC_CONTROL2_REG = 0x01;
static const uint8_t RTC_TIME_REG = 0x02;    // 0x02..0x08: sn, dk, saat, gun, haftagunu, ay, yil
static const uint8_t RTC_CLKOUT_REG = 0x0D;
static const uint8_t RTC_VL = 0x80;          // saniye reg. bit7: pil/osilator kesildi, saat guvenilmez
static const uint8_t RTC_STOP = 0x20;        // control1 bit5: saat durduruldu

enum class RtcHold { Absent, Held, Lost, Unknown };

static bool rtcFound = false;

static int fromBcd(uint8_t value) {
  int hi = (value >> 4) & 0x0F;
  int lo = value & 0x0F;
  if (hi > 9 || lo > 9) {
    return -1;
  }
  return hi * 10 + lo;
}

static uint8_t toBcd(int value) {
  return static_cast<uint8_t>(((value / 10) << 4) | (value % 10));
}

static bool rtcRead(uint8_t reg, uint8_t *data, uint8_t length) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(RTC_ADDR, length) != length) {
    return false;
  }
  for (uint8_t i = 0; i < length; i++) {
    data[i] = static_cast<uint8_t>(Wire.read());
  }
  return true;
}

static bool rtcWrite(uint8_t reg, const uint8_t *data, uint8_t length) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  for (uint8_t i = 0; i < length; i++) {
    Wire.write(data[i]);
  }
  return Wire.endTransmission() == 0;
}

// raw[0]=saniye raw[1]=dakika raw[2]=saat raw[3]=gun raw[4]=haftagunu raw[5]=ay raw[6]=yil
static bool decodeRtcTime(const uint8_t raw[7], int &year, int &month, int &day, int &hour, int &minute,
                          int &second) {
  if ((raw[0] & RTC_VL) != 0) {
    return false;
  }
  second = fromBcd(raw[0] & 0x7F);
  minute = fromBcd(raw[1] & 0x7F);
  hour = fromBcd(raw[2] & 0x3F);
  day = fromBcd(raw[3] & 0x3F);
  month = fromBcd(raw[5] & 0x1F);
  year = fromBcd(raw[6]);
  if (year < 0) {
    return false;
  }
  year += 2000;
  return second >= 0 && second <= 59 && minute >= 0 && minute <= 59 && hour >= 0 && hour <= 23 &&
         month >= 1 && month <= 12 && day >= 1 && day <= 31 && year >= 2024 && year <= 2099;
}

// Kesmeleri ve CLKOUT'u kapatir (INT hattina yuk bindirmesin, pil daha az harcansin).
static void rtcConfigure() {
  uint8_t zero = 0;
  rtcWrite(RTC_CONTROL2_REG, &zero, 1);
  rtcWrite(RTC_CLKOUT_REG, &zero, 1);
}

static RtcHold rtcHold(int &year, int &month, int &day, int &hour, int &minute, int &second) {
  Wire.beginTransmission(RTC_ADDR);
  if (Wire.endTransmission() != 0) {
    return RtcHold::Absent;
  }

  // Iki okuma ayni cikana kadar (saniye arada degisebilir) en fazla 3 deneme.
  for (int attempt = 0; attempt < 3; attempt++) {
    uint8_t first[7];
    uint8_t secondRaw[7];
    uint8_t control1 = 0;
    if (!rtcRead(RTC_TIME_REG, first, 7) || !rtcRead(RTC_CONTROL1_REG, &control1, 1) ||
        !rtcRead(RTC_TIME_REG, secondRaw, 7)) {
      continue;
    }
    if (memcmp(first, secondRaw, sizeof(first)) != 0 || control1 == 0xFF) {
      continue;
    }
    if ((control1 & RTC_STOP) != 0 || !decodeRtcTime(first, year, month, day, hour, minute, second)) {
      return RtcHold::Lost;
    }
    return RtcHold::Held;
  }
  return RtcHold::Unknown;
}

// 0 = Pazar ... 6 = Cumartesi (Sakamoto yontemi).
static uint8_t weekdayOf(int year, int month, int day) {
  static const int offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (month < 3) {
    year -= 1;
  }
  return static_cast<uint8_t>((year + year / 4 - year / 100 + year / 400 + offsets[month - 1] + day) % 7);
}

static void rtcStore(int year, int month, int day, int hour, int minute, int second) {
  if (!rtcFound) {
    return;
  }
  // Yazarken saati durdur; STOP kalkinca bolucu sifirdan baslar, saniye kaymaz.
  uint8_t stop = RTC_STOP;
  rtcWrite(RTC_CONTROL1_REG, &stop, 1);

  uint8_t data[7] = {
      toBcd(second),  // VL biti 0 yazilir: saat yeniden guvenilir
      toBcd(minute),
      toBcd(hour),
      toBcd(day),
      weekdayOf(year, month, day),
      toBcd(month),   // yuzyil biti 0 = 20xx
      toBcd(year % 100),
  };
  bool written = rtcWrite(RTC_TIME_REG, data, sizeof(data));

  uint8_t run = 0;
  rtcWrite(RTC_CONTROL1_REG, &run, 1);
  rtcConfigure();
  if (!written) {
    Serial.println("RTC yazilamadi");
  }
}

static void rtcStoreRunning() {
  time_t now = time(nullptr);
  struct tm parts;
  gmtime_r(&now, &parts);
  rtcStore(parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday, parts.tm_hour, parts.tm_min, parts.tm_sec);
}

void settingsClockBegin() {
  setenv("TZ", "UTC0", 1);
  tzset();

  Wire.begin(RTC_SDA_PIN, RTC_SCL_PIN);
  Wire.setClock(100000);
  Wire.setTimeOut(20);

  int year = 0;
  int month = 0;
  int day = 0;
  int hour = 0;
  int minute = 0;
  int second = 0;
  RtcHold hold = rtcHold(year, month, day, hour, minute, second);
  rtcFound = hold != RtcHold::Absent;
  if (rtcFound) {
    rtcConfigure();
    Serial.println("RTC (PCF8563) bulundu");
  } else {
    Serial.println("RTC (PCF8563) bulunamadi: SDA IO4, SCL IO3, adres 0x51");
  }

  if (hold == RtcHold::Held && applyClock(year, month, day, hour, minute, second)) {
    Serial.print("RTC pil saati korundu: ");
    Serial.println(settingsTimeText());
    return;
  }

  if (clockIsValid()) {
    clockReady = true;
    if (hold == RtcHold::Lost) {
      rtcStoreRunning();
      Serial.println("RTC pili yeni, akan saat bozulmadi");
    }
    return;
  }

  if (applyClock(2024, 1, 1, 0, 0, 0)) {
    Serial.println("Saat tutulmamis, 00:00:00 baslatildi");
    if (hold == RtcHold::Lost) {
      rtcStoreRunning();
    }
  }
}

String settingsTimeText() {
  if (!clockReady && !clockIsValid()) {
    return String();
  }
  clockReady = true;
  time_t now = time(nullptr);
  struct tm parts;
  gmtime_r(&now, &parts);
  char buffer[24];
  snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d",
           parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday,
           parts.tm_hour, parts.tm_min, parts.tm_sec);
  return String(buffer);
}

bool settingsSetTime(const String &text) {
  String copy = text;
  copy.trim();
  int year = 0;
  int month = 0;
  int day = 0;
  int hour = 0;
  int minute = 0;
  int second = 0;
  if (sscanf(copy.c_str(), "%d-%d-%d %d:%d:%d", &year, &month, &day, &hour, &minute, &second) != 6) {
    return false;
  }
  if (year < 2024 || year > 2099 || month < 1 || month > 12 || day < 1 || day > 31) {
    return false;
  }
  if (hour > 23 || minute > 59 || second > 59) {
    return false;
  }

  if (!applyClock(year, month, day, hour, minute, second)) {
    return false;
  }
  rtcStore(year, month, day, hour, minute, second);
  return true;
}

bool settingsSetPassword(const String &text) {
  String copy = text;
  copy.trim();
  if (copy.length() < 4 || copy.length() > 16) {
    return false;
  }
  for (unsigned i = 0; i < copy.length(); i++) {
    char letter = copy[i];
    if (letter < 33 || letter > 126) {
      return false;
    }
  }

  DiffuserSettings backup = current;
  copyText(current.password, sizeof(current.password), copy);
  if (!saveSettings()) {
    current = backup;
    return false;
  }
  return true;
}
