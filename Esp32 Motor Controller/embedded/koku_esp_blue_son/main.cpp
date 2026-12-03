#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <time.h>

#include "ota.h"
#include "settings.h"
#include "version.h"

// ESP32-S3-MINI-1-N8 yalnizca BLE konusur.
// Ayarlar cihazda kalici durur ve telefon yazinca guncellenir.
//
// Servis: 4b4f4b55-0001-4000-8000-4b4f4b555301
// Komut (yaz): 4b4f4b55-0002-4000-8000-4b4f4b555301
//   "test" -> cikis zamandan bagimsiz 20 sn calisir; periyot zamanlamasini degistirmez.
// Durum (oku / bildir): 4b4f4b55-0003-4000-8000-4b4f4b555301
// Baslangic saati HH:MM:        4b4f4b55-0004-4000-8000-4b4f4b555301
// Bitis saati HH:MM:            4b4f4b55-0005-4000-8000-4b4f4b555301
// Periyot, dakika (2-30):       4b4f4b55-0006-4000-8000-4b4f4b555301
// Calisma suresi, saniye:       4b4f4b55-0007-4000-8000-4b4f4b555301
// Renk R,G,B (0-255):           4b4f4b55-0008-4000-8000-4b4f4b555301
// Esans doldurma YYYY-MM-DD:    4b4f4b55-0009-4000-8000-4b4f4b555301
// Sifre (yalnizca yaz):         4b4f4b55-000a-4000-8000-4b4f4b555301
// Baglaninca giden veri:        4b4f4b55-000b-4000-8000-4b4f4b555301
// Cumartesi 1 aktif / 0 pasif:  4b4f4b55-000c-4000-8000-4b4f4b555301
// Pazar 1 aktif / 0 pasif:      4b4f4b55-000d-4000-8000-4b4f4b555301
// Telefon saati YYYY-MM-DD HH:MM:SS: 4b4f4b55-000e-4000-8000-4b4f4b555301
// Yazilim surumu (oku):        4b4f4b55-000f-4000-8000-4b4f4b555301
// OTA kontrol / veri:           4b4f4b55-0010 / 0011  (ayrinti: ota.h)
//   start=08:00 / end=22:00 / period=30 / duration=10 / rgb=255,255,255 / essence=2026-11-01 / saturday=1 / sunday=1

static const char *DEVICE_NAME = "ore";
static const char *SERVICE_UUID = "4b4f4b55-0001-4000-8000-4b4f4b555301";
static const char *COMMAND_UUID = "4b4f4b55-0002-4000-8000-4b4f4b555301";
static const char *STATUS_UUID = "4b4f4b55-0003-4000-8000-4b4f4b555301";
static const char *START_UUID = "4b4f4b55-0004-4000-8000-4b4f4b555301";
static const char *END_UUID = "4b4f4b55-0005-4000-8000-4b4f4b555301";
static const char *PERIOD_UUID = "4b4f4b55-0006-4000-8000-4b4f4b555301";
static const char *DURATION_UUID = "4b4f4b55-0007-4000-8000-4b4f4b555301";
static const char *COLOR_UUID = "4b4f4b55-0008-4000-8000-4b4f4b555301";
static const char *ESSENCE_UUID = "4b4f4b55-0009-4000-8000-4b4f4b555301";
static const char *PASSWORD_UUID = "4b4f4b55-000a-4000-8000-4b4f4b555301";
static const char *DATA_UUID = "4b4f4b55-000b-4000-8000-4b4f4b555301";
static const char *SATURDAY_UUID = "4b4f4b55-000c-4000-8000-4b4f4b555301";
static const char *SUNDAY_UUID = "4b4f4b55-000d-4000-8000-4b4f4b555301";
static const char *TIME_UUID = "4b4f4b55-000e-4000-8000-4b4f4b555301";

static const uint32_t SETTING_PROPS = BLECharacteristic::PROPERTY_READ |
                                      BLECharacteristic::PROPERTY_WRITE |
                                      BLECharacteristic::PROPERTY_NOTIFY;

struct SettingField {
  const char *uuid;
  const char *name;
  BLECharacteristic *chr;
  bool (*apply)(const String &);
  String (*format)();
  bool secret;
};

struct PublicLine {
  const char *key;
  String (*format)();
};

static SettingField fields[] = {
    {START_UUID, "start", nullptr, settingsSetStart, settingsStartText, false},
    {END_UUID, "end", nullptr, settingsSetEnd, settingsEndText, false},
    {PERIOD_UUID, "period", nullptr, settingsSetPeriod, settingsPeriodText, false},
    {DURATION_UUID, "duration", nullptr, settingsSetDuration, settingsDurationText, false},
    {COLOR_UUID, "rgb", nullptr, settingsSetRgb, settingsRgbText, false},
    {ESSENCE_UUID, "essence", nullptr, settingsSetEssence, settingsEssenceText, false},
    {SATURDAY_UUID, "saturday", nullptr, settingsSetSaturday, settingsSaturdayText, false},
    {SUNDAY_UUID, "sunday", nullptr, settingsSetSunday, settingsSundayText, false},
    {TIME_UUID, "time", nullptr, settingsSetTime, settingsTimeText, false},
    {PASSWORD_UUID, "password", nullptr, settingsSetPassword, settingsPasswordText, true},
};

static PublicLine publicLines[] = {
    {"start", settingsStartText},
    {"end", settingsEndText},
    {"period", settingsPeriodText},
    {"duration", settingsDurationText},
    {"rgb", settingsRgbText},
    {"essence", settingsEssenceText},
    {"saturday", settingsSaturdayText},
    {"sunday", settingsSundayText},
    {"time", settingsTimeText},
};

struct PendingWrite {
  BLECharacteristic *chr;
  char text[32];
};

static PendingWrite writeQueue[12];
static uint8_t writeHead = 0;
static uint8_t writeTail = 0;
static portMUX_TYPE writeMux = portMUX_INITIALIZER_UNLOCKED;

static bool enqueueWrite(BLECharacteristic *characteristic, const String &value) {
  portENTER_CRITICAL(&writeMux);
  uint8_t next = (writeTail + 1) % (sizeof(writeQueue) / sizeof(writeQueue[0]));
  if (next == writeHead) {
    portEXIT_CRITICAL(&writeMux);
    return false;
  }
  writeQueue[writeTail].chr = characteristic;
  strncpy(writeQueue[writeTail].text, value.c_str(), sizeof(writeQueue[writeTail].text) - 1);
  writeQueue[writeTail].text[sizeof(writeQueue[writeTail].text) - 1] = '\0';
  writeTail = next;
  portEXIT_CRITICAL(&writeMux);
  return true;
}

static bool dequeueWrite(PendingWrite &item) {
  portENTER_CRITICAL(&writeMux);
  if (writeHead == writeTail) {
    portEXIT_CRITICAL(&writeMux);
    return false;
  }
  item = writeQueue[writeHead];
  writeHead = (writeHead + 1) % (sizeof(writeQueue) / sizeof(writeQueue[0]));
  portEXIT_CRITICAL(&writeMux);
  return true;
}

static BLECharacteristic *statusCharacteristic = nullptr;
static BLECharacteristic *commandCharacteristic = nullptr;

// Test calistirma: telefondan "test" gelince cikis 20 sn acik kalir.
// Zamanlayici (periyot / calisma suresi) saatten hesaplandigi icin etkilenmez;
// test bitince cikis zamanlayicinin o anki durumuna doner.
static const uint32_t TEST_RUN_MS = 20000;
static volatile bool testRequested = false;
static bool testRunning = false;
static uint32_t testEndsAt = 0;
static BLECharacteristic *dataCharacteristic = nullptr;
static BLEAdvertising *advertising = nullptr;
static bool clientConnected = false;
static bool syncRequested = false;
static bool lastNotifyOk = false;

static String publicSnapshot() {
  String text;
  text.reserve(96);
  for (PublicLine &line : publicLines) {
    if (text.length() > 0) {
      text += '\n';
    }
    text += line.key;
    text += '=';
    text += line.format();
  }
  return text;
}

static void publishStatus(const char *text) {
  if (statusCharacteristic == nullptr) {
    return;
  }
  statusCharacteristic->setValue(text);
  if (clientConnected) {
    statusCharacteristic->notify();
  }
}

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *server) override {
    (void)server;
    clientConnected = true;
    Serial.println("BLE baglandi");
  }

  void onDisconnect(BLEServer *server) override {
    (void)server;
    clientConnected = false;
    syncRequested = false;
    otaOnDisconnect();
    Serial.println("BLE koptu, yeniden yayin");
    if (advertising != nullptr) {
      advertising->start();
    }
  }
};

static void refreshCharacteristic(BLECharacteristic *characteristic) {
  if (characteristic == nullptr) {
    return;
  }
  if (characteristic == dataCharacteristic) {
    characteristic->setValue(publicSnapshot().c_str());
    return;
  }
  for (SettingField &field : fields) {
    if (field.chr != characteristic || field.secret) {
      continue;
    }
    characteristic->setValue(field.format().c_str());
    return;
  }
}

static void commitQueuedWrites() {
  PendingWrite item;
  while (dequeueWrite(item)) {
    bool handled = false;
    for (SettingField &field : fields) {
      if (field.chr != item.chr) {
        continue;
      }
      handled = true;
      Serial.print("Gelen ");
      Serial.print(field.name);
      Serial.print("=");
      Serial.println(field.secret ? "(gizli)" : item.text);
      if (!field.apply(item.text)) {
        if (field.secret) {
          field.chr->setValue("");
        } else {
          field.chr->setValue(field.format().c_str());
        }
        publishStatus("gecersiz");
        Serial.print("Reddedildi ");
        Serial.println(field.name);
        break;
      }

      if (field.secret) {
        field.chr->setValue("");
      } else {
        field.chr->setValue(field.format().c_str());
        if (dataCharacteristic != nullptr) {
          dataCharacteristic->setValue(publicSnapshot().c_str());
        }
      }
      publishStatus("kaydedildi");
      Serial.print("Kaydedildi ");
      Serial.print(field.name);
      Serial.print("=");
      Serial.println(field.secret ? "(gizli)" : field.format().c_str());
      break;
    }
    if (!handled) {
      publishStatus("gecersiz");
    }
  }
}

class SettingCallbacks : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic *characteristic) override {
    refreshCharacteristic(characteristic);
  }

  void onWrite(BLECharacteristic *characteristic) override {
    String value = characteristic->getValue();
    value.trim();
    if (!enqueueWrite(characteristic, value)) {
      Serial.println("Yazma kuyrugu dolu");
    }
  }

  void onSubscribe(BLECharacteristic *characteristic, ble_gap_conn_desc *desc, uint16_t subValue) override {
    (void)desc;
    if (characteristic == dataCharacteristic && subValue != 0) {
      syncRequested = true;
    }
  }

  void onStatus(BLECharacteristic *characteristic, Status status, uint32_t code) override {
    (void)characteristic;
    (void)code;
    lastNotifyOk = (status == SUCCESS_NOTIFY);
  }
};

class CommandCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *characteristic) override {
    String value = characteristic->getValue();
    value.trim();
    value.toLowerCase();
    if (value == "test") {
      testRequested = true;  // islemi loop() yapar, BLE gorevi bekletilmez
    } else {
      Serial.print("Bilinmeyen komut: ");
      Serial.println(value);
    }
  }
};

static bool notifyData(const String &payload) {
  if (dataCharacteristic == nullptr) {
    return false;
  }
  lastNotifyOk = false;
  dataCharacteristic->setValue(payload.c_str());
  dataCharacteristic->notify();
  return lastNotifyOk;
}

static void logStoredData() {
  Serial.println("--- Kayitli veri ---");
  for (PublicLine &line : publicLines) {
    Serial.print(line.key);
    Serial.print("=");
    Serial.println(line.format());
  }
}

static bool pushStoredData() {
  for (PublicLine &line : publicLines) {
    String payload = String(line.key) + "=" + line.format();
    if (!notifyData(payload)) {
      return false;
    }
    delay(30);
  }
  if (dataCharacteristic != nullptr) {
    dataCharacteristic->setValue(publicSnapshot().c_str());
  }
  return true;
}

static void printSettings() {
  const DiffuserSettings &stored = settings();
  Serial.printf("Baslangic: %s\n", settingsStartText().c_str());
  Serial.printf("Bitis: %s\n", settingsEndText().c_str());
  Serial.printf("Periyot: %u dk\n", stored.periodMinutes);
  Serial.printf("Sure: %u sn\n", stored.durationSeconds);
  Serial.printf("Renk: %u,%u,%u\n", stored.red, stored.green, stored.blue);
  Serial.printf("Esans: %s\n", stored.essenceDate[0] == '\0' ? "-" : stored.essenceDate);
  Serial.printf("Cumartesi: %s\n", stored.saturday ? "aktif" : "pasif");
  Serial.printf("Pazar: %s\n", stored.sunday ? "aktif" : "pasif");
  Serial.println("Sifre kayitli");
  String clock = settingsTimeText();
  Serial.printf("Saat: %s\n", clock.length() == 0 ? "-" : clock.c_str());
}

static void startBle() {
  BLEDevice::init(DEVICE_NAME);
  BLEDevice::setMTU(517);  // OTA parcalari icin buyuk MTU
  BLEDevice::setPower(ESP_PWR_LVL_P9);

  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());

  // 15 karakteristik var; Bluedroid varsayilani (15 handle) yetmez, 64 ayir.
  BLEService *service = server->createService(BLEUUID(SERVICE_UUID), 64);
  SettingCallbacks *callbacks = new SettingCallbacks();

  for (SettingField &field : fields) {
    uint32_t props = field.secret ? BLECharacteristic::PROPERTY_WRITE : SETTING_PROPS;
    field.chr = service->createCharacteristic(field.uuid, props);
    field.chr->setCallbacks(callbacks);
    if (!field.secret) {
      field.chr->setValue(field.format().c_str());
    }
  }

  dataCharacteristic = service->createCharacteristic(
      DATA_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  dataCharacteristic->setCallbacks(callbacks);
  dataCharacteristic->setValue(publicSnapshot().c_str());

  statusCharacteristic = service->createCharacteristic(
      STATUS_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  statusCharacteristic->setValue("hazir");

  commandCharacteristic = service->createCharacteristic(
      COMMAND_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  commandCharacteristic->setCallbacks(new CommandCallbacks());

  otaCreateCharacteristics(service);

  service->start();

  advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setScanResponse(true);
  advertising->setName(DEVICE_NAME);
  advertising->start();

  Serial.print("BLE yayinda: ");
  Serial.println(DEVICE_NAME);
}

// Calisma cikisi: GPIO48 normal dijital IO olarak kullanilir (RGB LED surulmez).
// Acik = HIGH, kapali = LOW.
// Not: RGB_BUILTIN makrosu kullanilmaz; core'da o makro digitalWrite'i RGB LED'e
// yonlendirir. Bu yuzden pin numarasi dogrudan 48 yazildi.
static const uint8_t WORK_PIN = 48;

static void writeWorkLed(bool on) {
  static bool written = false;
  static bool lastOn = false;
  if (written && on == lastOn) {
    return;
  }
  digitalWrite(WORK_PIN, on ? HIGH : LOW);
  written = true;
  lastOn = on;
}

enum class WorkState : uint8_t { NoClock, DayOff, Outside, Working, Waiting };

static WorkState workState = WorkState::NoClock;

static const char *workStateText(WorkState state) {
  switch (state) {
    case WorkState::NoClock:
      return "saat yok";
    case WorkState::DayOff:
      return "gun kapali";
    case WorkState::Outside:
      return "aralik disi";
    case WorkState::Working:
      return "calisiyor";
    case WorkState::Waiting:
      return "periyot arasi";
  }
  return "";
}

static void setWorkState(WorkState state) {
  // Test calisirken cikis acik; zamanlayici durumu yine de izlenir.
  writeWorkLed(state == WorkState::Working || testRunning);
  if (state == workState) {
    return;
  }
  workState = state;
  Serial.print("Cikis: ");
  Serial.println(workStateText(state));
}

static bool readClock(struct tm &parts) {
  time_t now = time(nullptr);
  gmtime_r(&now, &parts);
  return parts.tm_year + 1900 >= 2024;
}

static bool dayAllowed(const struct tm &parts, const DiffuserSettings &stored) {
  if (parts.tm_wday == 6) {
    return stored.saturday != 0;
  }
  if (parts.tm_wday == 0) {
    return stored.sunday != 0;
  }
  return true;
}

// Baslangic bitisten buyukse aralik gece yarisini asar: 17:00-14:00 gibi.
// Esit saatler bos aralik sayilir, cikis kapali kalir.
static bool insideWindow(int nowMin, int startMin, int endMin, int &minutesFromStart) {
  if (startMin == endMin) {
    return false;
  }
  if (startMin < endMin) {
    if (nowMin < startMin || nowMin >= endMin) {
      return false;
    }
    minutesFromStart = nowMin - startMin;
    return true;
  }
  if (nowMin >= endMin && nowMin < startMin) {
    return false;
  }
  if (nowMin >= startMin) {
    minutesFromStart = nowMin - startMin;
  } else {
    minutesFromStart = (24 * 60 - startMin) + nowMin;
  }
  return true;
}

static void runSchedule() {
  struct tm parts;
  if (!readClock(parts)) {
    setWorkState(WorkState::NoClock);
    return;
  }

  const DiffuserSettings &stored = settings();
  if (!dayAllowed(parts, stored)) {
    setWorkState(WorkState::DayOff);
    return;
  }

  int minutesFromStart = 0;
  int nowMin = parts.tm_hour * 60 + parts.tm_min;
  int startMin = stored.startHour * 60 + stored.startMinute;
  int endMin = stored.endHour * 60 + stored.endMinute;
  if (!insideWindow(nowMin, startMin, endMin, minutesFromStart)) {
    setWorkState(WorkState::Outside);
    return;
  }

  uint32_t periodSeconds = static_cast<uint32_t>(stored.periodMinutes) * 60U;
  if (periodSeconds == 0) {
    setWorkState(WorkState::Waiting);
    return;
  }
  uint32_t elapsed = static_cast<uint32_t>(minutesFromStart) * 60U + static_cast<uint32_t>(parts.tm_sec);
  uint32_t phase = elapsed % periodSeconds;
  if (phase < stored.durationSeconds) {
    setWorkState(WorkState::Working);
  } else {
    setWorkState(WorkState::Waiting);
  }
}

void setup() {
  pinMode(WORK_PIN, OUTPUT);
  digitalWrite(WORK_PIN, LOW);  // acilista cikis kapali
  Serial.begin(115200);
  delay(400);
  Serial.println();
  Serial.println(DEVICE_NAME);
  Serial.print("Surum: ");
  Serial.println(FIRMWARE_VERSION);
  settingsLoad();
  settingsClockBegin();
  printSettings();
  startBle();
  runSchedule();
}

static void handleTestRun() {
  uint32_t now = millis();
  if (testRequested) {
    testRequested = false;
    testRunning = true;
    testEndsAt = now + TEST_RUN_MS;
    Serial.println("Test calistirma: 20 sn");
    publishStatus("test");
  }
  if (testRunning && static_cast<int32_t>(now - testEndsAt) >= 0) {
    testRunning = false;
    Serial.println("Test bitti");
    publishStatus("test bitti");
  }
}

void loop() {
  otaLoop();
  handleTestRun();
  runSchedule();
  commitQueuedWrites();

  static bool syncLogged = false;
  static uint32_t nextSyncTry = 0;
  if (!clientConnected) {
    syncLogged = false;
  }
  if (clientConnected && syncRequested && !otaActive()) {
    uint32_t now = millis();
    if (!syncLogged) {
      logStoredData();
      syncLogged = true;
      nextSyncTry = now;
    }
    if (static_cast<int32_t>(now - nextSyncTry) >= 0 && pushStoredData()) {
      Serial.println("Telefona gonderildi");
      syncRequested = false;
      syncLogged = false;
    } else if (static_cast<int32_t>(now - nextSyncTry) >= 0) {
      nextSyncTry = now + 1000;
    }
  }

  static uint32_t lastClockLog = 0;
  uint32_t now = millis();
  if (now - lastClockLog >= 1000) {
    lastClockLog = now;
    String clock = settingsTimeText();
    if (clock.length() > 0) {
      Serial.print("Saat: ");
      Serial.println(clock);
    }
  }
  delay(20);
}
