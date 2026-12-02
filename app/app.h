/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Anıl Alper Öner */
/* YANKI: a monophonic synth with a dirty space delay for the M-VAVE SMK-37 Pro, on fm1-base (BOARD=smk37).
 * This header is the app's half of the contract with the platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#if !BOARD_SMK37
#error "YANKI is made for the SMK-37: build it with BOARD=smk37"
#endif

#define APP_NAME "YANKI"
#define APP_SPLASH_RGB RGB(255, 96, 40)
#define APP_BLOCK 128u
#define APP_CANVAS_PX (240u * 240u)       /* the whole screen in one canvas (115 KB of the pool): one blit a frame */                   /* frames per audio block: 2.9 ms at 44.1 kHz */

/* the store: the app's settings, the panel calibration (the platform's), Bluetooth's (unused: built without it).
 * Every object in the SMK's store window 0x9D000..0xBAFFF (felucca-bsp boards/smk37/smk_board.h), an A/B pair each */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0x9D000u, 0x9F000u, 0xA1000u}
#define APP_GAIN(m) (m)                  /* MASTER is fader 4 in dB (app.c): the position is the gain already */

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
