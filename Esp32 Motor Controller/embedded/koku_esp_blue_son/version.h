#pragma once

// Cihaz yazilim surumu. Yeni yazilim yayinlarken yalnizca bu satiri artirin
// (ornegin 1.2.0 -> 1.2.1). Derleme sonrasi scripts/copy_to_app.py bu degeri
// okuyup firmware.bin ile birlikte mobil uygulamanin YAZILIM klasorune kopyalar.
// Mobil uygulama cihazdaki surumu bununla karsilastirir.
#define FIRMWARE_VERSION "1.2.0"
