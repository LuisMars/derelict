/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>

/* Fills the pictures, sounds and letters that the build carries deflated (see
 * tools/squeeze.py). Before anything draws or sounds; false: they are damaged. */
bool unsqueeze(void);
