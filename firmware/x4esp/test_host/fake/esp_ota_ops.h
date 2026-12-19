#pragma once
#include <cstdint>
#include <string>
typedef int esp_err_t;
typedef int esp_ota_handle_t;
enum { ESP_OK = 0, OTA_WITH_SEQUENTIAL_WRITES = 1 };
struct esp_partition_t { uint32_t size, address; };
extern esp_partition_t slot, laeuft;
inline const esp_partition_t *esp_ota_get_running_partition() { return &laeuft; }
extern std::string flash;
extern int otaFehlerBei;       // Schreibaufruf, der scheitert (0 = keiner)
extern bool umgeschaltet;
inline const esp_partition_t *esp_ota_get_next_update_partition(void *) { return &slot; }
inline int esp_ota_begin(const esp_partition_t *, uint32_t, int *) { flash.clear(); return ESP_OK; }
inline int esp_ota_write(int, const void *d, size_t n) { if (otaFehlerBei && !--otaFehlerBei) return 1; flash.append((const char *)d, n); return ESP_OK; }
inline int esp_ota_abort(int) { return ESP_OK; }
inline int esp_ota_end(int) { return ESP_OK; }
inline int esp_ota_set_boot_partition(const esp_partition_t *) { umgeschaltet = true; return ESP_OK; }
