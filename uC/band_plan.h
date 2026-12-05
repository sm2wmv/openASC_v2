/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef OPENASC_BAND_PLAN_H
#define OPENASC_BAND_PLAN_H
/* IDs 0..9 are part of the installed WMV/Controller protocol. Never reorder. */
#define BAND_UNDEFINED 0
#define BAND_160M 1
#define BAND_80M 2
#define BAND_40M 3
#define BAND_30M 4
#define BAND_20M 5
#define BAND_17M 6
#define BAND_15M 7
#define BAND_12M 8
#define BAND_10M 9
#define BAND_60M 10
#define BAND_6M 11
#define BAND_MAX BAND_6M
#define BAND_LEGACY_COUNT 9
#define BAND_SEGMENT_MAX 5
/* RX band slots preserve indices: 160, 80, 40, 30, then 60 m. */
#define RX_BAND_COUNT 5
#endif
