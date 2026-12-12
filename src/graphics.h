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

#ifndef __GRAPHICS_H__
#define __GRAPHICS_H__

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void init_graphics(void);
void do_graphics_loop(void);
void clean_up_graphics(void);
void wake_graphics(void);   // any thread

// What the buttons and menus do.
void app_fetch(void);
void app_stop(void);
void app_forget_token(void);
void app_reveal_archive(void);
void app_setup_octopus(void);
void app_forget_octopus(void);
void app_setup_givenergy(void);
void app_setup_myenergi(void);
void app_toggle_identifiers(void);
bool app_identifiers_hidden(void);
void app_setup_octopus_older(void);
void app_forget_octopus_older(void);
void app_forget_myenergi(void);
void app_recalculate(void);
void app_export_csv(void);
void app_export_archive(void);
void app_import_archive(void);
void app_case_settings(void);

#ifdef __cplusplus
}
#endif

#endif // __GRAPHICS_H__
