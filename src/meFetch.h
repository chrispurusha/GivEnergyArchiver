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
// Notes: Docs/code-notes/meFetch.c.md - "// notes §k" refers there.

#ifndef __ME_FETCH_H__
#define __ME_FETCH_H__

#include <stdbool.h>

#define ME_KIND_STATUS     "myenergi-status"
#define ME_KIND_MINUTES    "myenergi-minutes"

bool me_init(const char * hubSerial, const char * apiKey);
void me_shutdown(void);
bool me_key_accepted(void);
void me_on_accepted(void ( *callback )(void)); // after me_init

// Finds the hub's server and the zappi, then fetches its per-minute history a UTC day at a time, newest first.
// Resumable like the other walks; the hub serial is the archive's meta "myenergi_hub".
bool me_fetch(void);

#endif // __ME_FETCH_H__
