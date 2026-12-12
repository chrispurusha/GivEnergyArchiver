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
// Notes: Docs/code-notes/fuelFetch.c.md - "// notes §k" refers there.

#ifndef __FUEL_FETCH_H__
#define __FUEL_FETCH_H__

#include <stdbool.h>

#define FUEL_KIND       "fuel-prices"   // DESNZ's weekly UK pump prices, the CSV as published; key "-"
#define FUEL_SERVICE    "fuel"

// The government's weekly road fuel prices, at most once a week. Public, no key (notes §1).
bool fuel_fetch(void);

// The stored prices as monthly mean petrol pence a litre, oldest first; returns how many months (notes §2).
// On the worker thread.
int fuel_months(char months[][8], double * pence, int max);

#endif // __FUEL_FETCH_H__
