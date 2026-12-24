#include "driver/temperature_sensor.h"
#include "esp_log.h"

static const char *TAG = "CPU_TEMP";
static temperature_sensor_handle_t s_temp_handle = NULL;

void cpu_temp_init(void) {
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
    if (temperature_sensor_install(&cfg, &s_temp_handle) == ESP_OK) {
        temperature_sensor_enable(s_temp_handle);
        ESP_LOGI(TAG, "Khoi tao cam bien nhiet do CPU thanh cong");
    } else {
        ESP_LOGE(TAG, "Loi khoi tao cam bien nhiet do CPU");
    }
}

float cpu_temp_read_celsius(void) {
    float tsens_out = 0.0f;
    if (s_temp_handle && temperature_sensor_get_celsius(s_temp_handle, &tsens_out) == ESP_OK) {
        return tsens_out;
    }
    return -1.0f;
}
