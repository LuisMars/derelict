/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Raw IMU samples into what app_sense() takes. */
#pragma once
#include <stdint.h>
#include "app.h"

/* out's shake is this sample's jolt, 0 when muted (the motor is running). */
void sense_feed(const int32_t a_mg[3], const int32_t w_mdps[3], uint32_t now_ms, bool muted, Sense *out);
