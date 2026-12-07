#pragma once
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_NOT_SUPPORTED 0x106
enum esp_ota_img_states_t {
  ESP_OTA_IMG_NEW = 0, ESP_OTA_IMG_PENDING_VERIFY = 1, ESP_OTA_IMG_VALID = 2,
  ESP_OTA_IMG_INVALID = 3, ESP_OTA_IMG_ABORTED = 4, ESP_OTA_IMG_UNDEFINED = 0xFFFFFFFF
};
struct esp_partition_t { int dummy; };
inline esp_partition_t g_part{0};
inline esp_ota_img_states_t g_ota_state = ESP_OTA_IMG_NEW;
inline const esp_partition_t* esp_ota_get_running_partition(){ return &g_part; }
inline esp_err_t esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t* s){ *s = g_ota_state; return ESP_OK; }
inline esp_err_t esp_ota_mark_app_valid_cancel_rollback(){ g_ota_state = ESP_OTA_IMG_VALID; return ESP_OK; }
inline bool esp_ota_check_rollback_is_possible(){ return true; }
