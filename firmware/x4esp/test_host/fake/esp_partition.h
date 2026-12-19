// Flash mit echten Regeln: Schreiben kann Bits nur löschen, nur Löschen (4 kB) setzt sie wieder
#pragma once
#include <cstdint>
#include <vector>
typedef int esp_err_t;
typedef int esp_partition_mmap_handle_t;
enum { ESP_OK = 0, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, ESP_PARTITION_MMAP_DATA };
struct esp_partition_t { uint32_t size; };
extern esp_partition_t partition;
extern std::vector<uint8_t> flash;
extern int geloescht;
inline const esp_partition_t *esp_partition_find_first(int, int, const char *) { return &partition; }
inline int esp_partition_mmap(const esp_partition_t *, uint32_t, uint32_t, int, const void **p, int *) { *p = flash.data(); return ESP_OK; }
inline int esp_partition_write(const esp_partition_t *, uint32_t o, const void *d, uint32_t n) { for (uint32_t i = 0; i < n; i++) flash.at(o + i) &= ((const uint8_t *)d)[i]; return ESP_OK; }
inline int esp_partition_erase_range(const esp_partition_t *, uint32_t o, uint32_t n) { for (uint32_t i = 0; i < n; i++) flash.at(o + i) = 0xFF; geloescht++; return ESP_OK; }
