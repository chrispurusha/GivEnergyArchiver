/*
 * GivEnergyArchiver - an archive of a GivEnergy system's history, for analysis.
 *
 * Copyright (C) 2026 Chris Turner
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
// Notes: Docs/code-notes/misc.mm.md - "// notes §k" refers there.

#ifndef __MISC_H__
#define __MISC_H__

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void setup_main_menu(void);

// A native dialog with a secure field (no echo, no copy out); false when cancelled or left empty.
bool ask_token_dialog(char * out, size_t outSize);
// Account number (plain, prefilled with `account` if set) and API key (secure); false when cancelled or incomplete.
bool ask_octopus_dialog(char * account, size_t accountSize, char * key, size_t keySize);
// The hub serial (plain) and API key (secure) for MyEnergi; as above.
bool ask_myenergi_dialog(char * hub, size_t hubSize, char * key, size_t keySize);
// The case study's figures, each a number (scenarios.h); false when cancelled. Fields left unchanged keep their value.
bool ask_case_settings(double * values, const char *const * labels, int count);
// Native file panels; false when cancelled.
bool choose_save_file(const char * title, const char * defaultName, char * out, size_t outSize);
bool choose_open_file(const char * title, char * out, size_t outSize);
bool choose_folder(const char * title, char * out, size_t outSize);
void reveal_in_finder(const char * path);
void open_url(const char * url);

// notes §6: a white pound sign, RGBA, to sit level with SynthLib text of that height in pixels; free() it. NULL if it cannot
unsigned char * rasterise_pound(int height, int * width, int * rows);

#ifdef __cplusplus
}
#endif

#endif // __MISC_H__
