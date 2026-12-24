#include <stddef.h>
#include "printers.h"

extern const printer_driver_t lbp2900_driver;

const printer_driver_t *const g_printers[] = {
    &lbp2900_driver, // Chỉ giữ lại Canon LBP 2900 (VID: 0x04a9, PID: 0x2676)
};

const size_t g_printers_count = sizeof(g_printers) / sizeof(g_printers[0]);
