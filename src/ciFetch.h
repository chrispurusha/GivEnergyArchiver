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
// Notes: Docs/code-notes/ciFetch.c.md - "// notes §k" refers there.

#ifndef __CI_FETCH_H__
#define __CI_FETCH_H__

#include <stdbool.h>

#define CI_KIND_INTENSITY    "carbon-intensity"   // half-hourly gCO2/kWh for the region, by month; key the region id
#define CI_SERVICE           "carbon"

// The National Grid ESO Carbon Intensity API's regional half hours, newest month first, back to the archive's
// oldest month. Public, no key. Needs the Octopus region (meta octopus_region); without it, does nothing.
bool ci_fetch(void);

#endif // __CI_FETCH_H__
