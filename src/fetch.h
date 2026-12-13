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
// Notes: Docs/code-notes/fetch.c.md - "// notes §k" refers there.

#ifndef __FETCH_H__
#define __FETCH_H__

#include <stdbool.h>
#include <time.h>

#define GE_KIND_DATA_POINTS     "data-points"
#define GE_KIND_ENERGY_FLOWS    "energy-flows"
#define GE_KIND_DEVICES         "communication-device"

typedef struct {
    int  pageSize;      // data points per page
    bool verbose;
} tFetchOptions;

// When GivEnergy's daily limit lifts, as its last 429 said; 0 or a past time when not limited.
time_t fetch_resume_at(void);

// Finds the inverter serial and commission date and keeps them in the archive. One request.
bool fetch_discover(const tFetchOptions * options);

// Newest first, back to the commission date: data points by day (energy flows were dropped: notes §5). Stops when
// GivEnergy's daily limit is reached (it says until when) or the API refuses; the next run carries on where this one stopped.
bool fetch_history(const tFetchOptions * options);

// From another thread: the run ends before its next request. Cleared at the start of the next run by the caller.
void fetch_request_stop(void);
void fetch_clear_stop(void);
void fetch_sleep(unsigned seconds); // returns early when a stop is asked
bool fetch_stop_requested(void);    // shared with the Octopus fetch

#endif // __FETCH_H__
