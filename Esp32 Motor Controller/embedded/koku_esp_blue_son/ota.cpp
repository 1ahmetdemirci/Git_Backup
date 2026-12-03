#include "ota.h"

#include <BLECharacteristic.h>
#include <Update.h>

#include "version.h"

static const char *VERSION_UUID = "4b4f4b55-000f-4000-8000-4b4f4b555301";
static const char *OTA_CONTROL_UUID = "4b4f4b55-0010-4000-8000-4b4f4b555301";
static const char *OTA_DATA_UUID = "4b4f4b55-0011-4000-8000-4b4f4b555301";

enum class OtaState : uint8_t { Idle, Receiving, Done, Error };

static BLECharacteristic *versionChar = nullptr;
static BLECharacteristic *controlChar = nullptr;
static BLECharacteristic *dataChar = nullptr;

static volatile OtaState state = OtaState::Idle;
static size_t expectedSize = 0;
static size_t receivedSize = 0;
static uint32_t restartAt = 0;
static uint32_t lastDataAt = 0;
static size_t lastLoggedKb = 0;

static void setControl(const String &text) {
  if (controlChar != nullptr) {
    controlChar->setValue(text.c_str());
  }
}

static void fail(const char *reason) {
  if (Update.isRunning()) {
    Update.abort();
  }
  state = OtaState::Error;
  setControl(String("error ") + reason);
  Serial.print("OTA hata: ");
  Serial.println(reason);
}

static void resetToIdle() {
  if (Update.isRunning()) {
    Update.abort();
  }
  state = OtaState::Idle;
  expectedSize = 0;
  receivedSize = 0;
  setControl("idle");
}

static void handleBegin(String args) {
  // args: "<boyut> <md5>"
  args.trim();
  int space = args.indexOf(' ');
  String sizeText = space > 0 ? args.substring(0, space) : args;
  String md5 = space > 0 ? args.substring(space + 1) : "";
  sizeText.trim();
  md5.trim();
  long size = sizeText.toInt();
  if (size <= 0) {
    fail("size");
    return;
  }
  if (Update.isRunning()) {
    Update.abort();
  }
  if (!Update.begin(static_cast<size_t>(size), U_FLASH)) {
    fail("space");
    return;
  }
  if (md5.length() == 32 && !Update.setMD5(md5.c_str())) {
    fail("md5");
    return;
  }
  expectedSize = static_cast<size_t>(size);
  receivedSize = 0;
  lastLoggedKb = 0;
  lastDataAt = millis();
  state = OtaState::Receiving;
  setControl("ready");
  Serial.printf("OTA basladi: %u bayt\n", static_cast<unsigned>(expectedSize));
}

static void handleEnd() {
  if (state != OtaState::Receiving) {
    fail("state");
    return;
  }
  if (receivedSize != expectedSize) {
    fail("length");
    return;
  }
  if (!Update.end(true)) {
    // Update.end MD5 veya imaj dogrulamasi basarisizsa false doner.
    fail(Update.hasError() ? Update.errorString() : "verify");
    return;
  }
  state = OtaState::Done;
  setControl("done");
  restartAt = millis() + 1500;
  Serial.println("OTA tamam, yeniden baslatiliyor");
}

class OtaControlCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *characteristic) override {
    String value = characteristic->getValue();
    value.trim();
    if (value.startsWith("begin")) {
      handleBegin(value.substring(5));
    } else if (value == "end") {
      handleEnd();
    } else if (value == "abort") {
      resetToIdle();
      Serial.println("OTA iptal");
    } else {
      fail("command");
    }
  }
};

class OtaDataCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *characteristic) override {
    if (state != OtaState::Receiving) {
      return;
    }
    uint8_t *data = characteristic->getData();
    size_t length = characteristic->getLength();
    if (data == nullptr || length == 0) {
      return;
    }
    if (receivedSize + length > expectedSize) {
      fail("overflow");
      return;
    }
    // Yanitli yazma: bu cagri bitmeden telefona onay gitmez.
    size_t written = Update.write(data, length);
    if (written != length) {
      fail("write");
      return;
    }
    receivedSize += length;
    lastDataAt = millis();
    setControl(String("receiving ") + receivedSize);
  }
};

void otaCreateCharacteristics(BLEService *service) {
  versionChar = service->createCharacteristic(VERSION_UUID, BLECharacteristic::PROPERTY_READ);
  versionChar->setValue(FIRMWARE_VERSION);

  controlChar = service->createCharacteristic(
      OTA_CONTROL_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE);
  controlChar->setCallbacks(new OtaControlCallbacks());
  controlChar->setValue("idle");

  dataChar = service->createCharacteristic(
      OTA_DATA_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  dataChar->setCallbacks(new OtaDataCallbacks());

  Serial.print("Yazilim surumu: ");
  Serial.println(FIRMWARE_VERSION);
}

bool otaActive() {
  return state == OtaState::Receiving || state == OtaState::Done;
}

void otaOnDisconnect() {
  if (state == OtaState::Receiving) {
    Serial.println("OTA yarida kaldi (baglanti koptu)");
    resetToIdle();
  } else if (state == OtaState::Error) {
    resetToIdle();
  }
}

void otaLoop() {
  if (state == OtaState::Receiving) {
    size_t kb = receivedSize / 51200;  // her 50 KB'de bir log
    if (kb != lastLoggedKb) {
      lastLoggedKb = kb;
      Serial.printf("OTA: %u / %u\n", static_cast<unsigned>(receivedSize),
                    static_cast<unsigned>(expectedSize));
    }
    if (millis() - lastDataAt > 30000) {
      fail("timeout");
    }
  }
  if (state == OtaState::Done && static_cast<int32_t>(millis() - restartAt) >= 0) {
    delay(100);
    ESP.restart();
  }
}
