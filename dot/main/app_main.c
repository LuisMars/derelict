/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "esp_timer.h"
#include "kode_sys.h"

#include "app_ao.h"
#include "unsqueeze.h"

#define TAG "derelict"

KODE_APP_MANIFEST("Derelict", "games");

void app_main(void)
{
    kode_init(); /* first, always: nothing may post to an AO before its queue exists */

    int64_t const from = esp_timer_get_time();
    bool const whole = unsqueeze();     /* about a quarter of a second, the glass still dark */

    if (whole) {
        KLOG_N(TAG, "tables unpacked in %u ms", (unsigned)((esp_timer_get_time() - from) / 1000));
    } else {
        KLOG_E(TAG, "the pictures and sounds are damaged: install the app again");
    }
    AppAO_ctor(whole);
    AppAO_start();
}
