#pragma once

#include <Arduino.h>
#include <BLEServer.h>

// BLE uzerinden yazilim guncelleme (OTA).
//
// Surum (oku):                  4b4f4b55-000f-4000-8000-4b4f4b555301  -> "1.1.0"
// OTA kontrol (yaz / oku):      4b4f4b55-0010-4000-8000-4b4f4b555301
//   Telefon yazar:  "begin <boyut> <md5>"  -> guncelleme baslar
//                   "end"                  -> imaj dogrulanir, cihaz yeniden baslar
//                   "abort"                -> iptal
//   Telefon okur:   "idle" | "ready" | "receiving <bayt>" | "done" | "error <sebep>"
// OTA veri (yaz):               4b4f4b55-0011-4000-8000-4b4f4b555301
//   Ham firmware.bin parcalari, sirali. Yanitli yazma kullanilir; cihaz parcayi
//   flasha yazmadan onay vermez, boylece akis kontrolu kendiliginden saglanir.

void otaCreateCharacteristics(BLEService *service);
void otaLoop();
bool otaActive();
void otaOnDisconnect();
