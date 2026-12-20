/* SPDX-License-Identifier: MPL-2.0 */
/* SF2 Player para a M-Vave SMK-37, sobre o fm1-base. O lado do app no contrato com a plataforma. */
#pragma once
#include <stdint.h>
#include "plat.h"
#if !BOARD_SMK37
#error "o SF2 Player e so para a SMK-37 (BOARD=smk37)"
#endif
#define APP_NAME "SF2PLAYER"
#define APP_SPLASH_RGB RGB(255, 185, 48)
#define APP_TAGLINE "Music Place"
#ifndef APP_VERSION
#define APP_VERSION "1.0"
#endif
#define APP_BLOCK 256u
#define APP_CANVAS_PX (240u * 48u)
#define APP_BIG_FONT FONT_M
#define APP_SPLASH
void app_splash(void);
#define APP_OVERLOAD
void app_overload(void);
#define APP_GAIN(m) ((m) * (m) >> 12)
#define APP_SYSEX                        /* o banco do usuario, pela USB (bank.c) */
int app_sysex(const uint8_t *p, uint32_t n);
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_EDITS, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u}
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
#ifdef PLAT_HOST
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
#endif
