/*
 * frank-mac — disk images on the card.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DISK_PATH_MAX 160

/* Opens an image for the machine to take at its next tick. */
bool disk_mount(const char *path, bool read_only);
bool disk_is_mounted(const char *path);
/* The mounted images' paths (pointers stay valid while mounted). */
int disk_list(const char **paths, bool *locked, int max);
/* From the main loop: the cached writes to the card a second after the last
 * one; now = true at once (power off, a menu, a restart). */
void disk_service(bool now);

extern volatile uint32_t disk_reads, disk_writes, disk_errors, disk_flushes;
