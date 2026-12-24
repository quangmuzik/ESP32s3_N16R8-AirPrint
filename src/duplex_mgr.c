#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "DUPLEX";
#define MAX_DUPLEX_PAGES 64

typedef enum {
    DUPLEX_IDLE = 0,
    DUPLEX_PRINTING_ODD,
    DUPLEX_WAIT_FLIP,
    DUPLEX_PRINTING_EVEN
} duplex_state_t;

typedef struct {
    uint8_t *data;
    size_t len;
} page_buf_t;

static page_buf_t s_even_pages[MAX_DUPLEX_PAGES];
static int s_even_count = 0;
static duplex_state_t s_state = DUPLEX_IDLE;

extern int lbp2900_send_raw_page(const uint8_t *data, size_t len);

int duplex_get_state(void) {
    return (int)s_state;
}

void duplex_clear(void) {
    for (int i = 0; i < s_even_count; i++) {
        if (s_even_pages[i].data) {
            heap_caps_free(s_even_pages[i].data);
            s_even_pages[i].data = NULL;
        }
    }
    s_even_count = 0;
    s_state = DUPLEX_IDLE;
    ESP_LOGI(TAG, "Da xoa bo dem in 2 mat");
}

bool duplex_queue_even_page(const uint8_t *compressed_data, size_t len) {
    if (s_even_count >= MAX_DUPLEX_PAGES) return false;
    uint8_t *buf = (uint8_t *)heap_caps_malloc(len, MALLOC_CAP_SPIRAM);
    if (!buf) {
        ESP_LOGE(TAG, "Khong du PSRAM cho trang chan %d", s_even_count + 1);
        return false;
    }
    memcpy(buf, compressed_data, len);
    s_even_pages[s_even_count].data = buf;
    s_even_pages[s_even_count].len = len;
    s_even_count++;
    return true;
}

void duplex_mark_waiting_flip(void) {
    if (s_even_count > 0) {
        s_state = DUPLEX_WAIT_FLIP;
        ESP_LOGI(TAG, "Cho lat giay de in %d trang mat 2", s_even_count);
    } else {
        s_state = DUPLEX_IDLE;
    }
}

void duplex_continue_even_reverse(void) {
    if (s_state != DUPLEX_WAIT_FLIP) return;
    s_state = DUPLEX_PRINTING_EVEN;
    ESP_LOGI(TAG, "Bat dau in dao nguoc mat 2 (%d trang)", s_even_count);

    for (int i = s_even_count - 1; i >= 0; i--) {
        if (s_even_pages[i].data) {
            lbp2900_send_raw_page(s_even_pages[i].data, s_even_pages[i].len);
        }
    }
    duplex_clear();
}
