/*
 * frank-mac — the Mac's screen on HDMI (HSTX: frank-sdk psx_video; PIO:
 * frank-sdk hdmi_pio), and the menus' picture drawn over it.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "macgfx.h"

/* how a 512x342 screen is shown: 2x on 1024x768, or 1:1 on 640x480 (the
 * PIO output: 640x480 always) */
enum { DISPLAY_COMPACT_LARGE = 0, DISPLAY_COMPACT_VGA = 1 };

void display_init(void);           /* core 0, after frank_init */
void display_start_core1(void);    /* on core 1: the line IRQ is bound there */
void display_set_compact_mode(int mode);
/* the output shows a w x h screen whole (PIO: 640x480 at most) */
bool display_fits(int w, int h);
const char *display_backend(void);   /* "HSTX" or "PIO" */
void display_mode(int *w, int *h);   /* the output's mode now */

/* The menus' picture: a 1-bit canvas (macgfx) at most OVL_MAX_W x OVL_MAX_H,
 * in the middle of the Mac's screen, a shadow at its right and bottom. A
 * menu draws on the canvas display_overlay_canvas() gives and shows it with
 * display_overlay_flush() (at the next vertical blank, whole). */
#define OVL_MAX_W 480
#define OVL_MAX_H 316
bool display_overlay(bool on);    /* false: no memory for it */
bool display_overlay_on(void);
/* the canvas to draw the next picture on: w (a multiple of 8) x h, as it was
 * left (the last picture drawn) */
mac_canvas_t *display_overlay_canvas(int w, int h);
void display_overlay_flush(void);
/* the menus' pointer at x, y of the canvas (-1: none); moved at once, and
 * drawn again over every picture flushed */
void display_overlay_pointer(int x, int y);

/* a frame as the HDMI shows it (the source picture, no overlay), for the
 * console's "shot": 1 << depth bits a pixel, w x h */
void display_info(const uint8_t **fb, int *w, int *h, int *depth, int *stride);
const uint16_t *display_palette(void);   /* BGR555, 256 entries */
uint32_t display_frames(void);
/* the console's "shot": the frame as shown, the menus on it (tools/shot.py) */
void display_shot(void);
