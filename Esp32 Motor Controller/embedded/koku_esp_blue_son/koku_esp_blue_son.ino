// koku_esp_blue - Arduino IDE sketch
//
// Kodun tamami bu klasordeki main.cpp, settings.cpp ve ota.cpp dosyalarinda.
// setup() ve loop() main.cpp icinde. Bu .ino dosyasi bilerek bos birakildi:
// Arduino IDE .ino icin otomatik fonksiyon prototipi uretir ve bu, main.cpp'deki
// enum/struct kullanan fonksiyonlarda derleme hatasina yol acabilirdi.
//
// Arduino IDE ayarlari (Tools menusu) - platformio.ini ile birebir:
//   Board:              ESP32S3 Dev Module   (esp32 by Espressif, 3.x)
//   USB CDC On Boot:    Enabled
//   USB Mode:           Hardware CDC and JTAG
//   CPU Frequency:      240MHz (WiFi)
//   Flash Mode:         QIO 80MHz
//   Flash Size:         8MB (64Mb)
//   Partition Scheme:   8M with spiffs (3MB APP/1.5MB SPIFFS)   <- default_8MB.csv, OTA icin 2 app bolumu
//   PSRAM:              Disabled
//   Upload Speed:       921600
//   Serial Monitor:     115200 baud
//
// Donanim pinleri:
//   Calisma cikisi:     GPIO48 (normal dijital cikis, acik = HIGH)
//   RTC PCF8563 (0x51): SDA = IO4, SCL = IO3, INT = IO2 (kullanilmiyor)
