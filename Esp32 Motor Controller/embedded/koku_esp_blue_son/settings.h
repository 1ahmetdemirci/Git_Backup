#pragma once

#include <Arduino.h>

struct DiffuserSettings {
  uint8_t startHour;
  uint8_t startMinute;
  uint8_t endHour;
  uint8_t endMinute;
  uint16_t periodMinutes;
  uint16_t durationSeconds;
  uint8_t red;
  uint8_t green;
  uint8_t blue;
  char essenceDate[11];
  char password[17];
  uint8_t saturday;
  uint8_t sunday;
};

const DiffuserSettings &settings();
void settingsLoad();

String settingsStartText();
String settingsEndText();
String settingsPeriodText();
String settingsDurationText();
String settingsRgbText();
String settingsEssenceText();
String settingsPasswordText();
String settingsSaturdayText();
String settingsSundayText();
String settingsTimeText();
void settingsClockBegin();

bool settingsSetStart(const String &text);
bool settingsSetEnd(const String &text);
bool settingsSetPeriod(const String &text);
bool settingsSetDuration(const String &text);
bool settingsSetRgb(const String &text);
bool settingsSetEssence(const String &text);
bool settingsSetPassword(const String &text);
bool settingsSetSaturday(const String &text);
bool settingsSetSunday(const String &text);
bool settingsSetTime(const String &text);
