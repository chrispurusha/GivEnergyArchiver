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
// Notes: Docs/code-notes/archive.c.md - "// notes §k" refers there.

#ifndef __ARCHIVE_H__
#define __ARCHIVE_H__

#include <stdbool.h>

typedef enum {
    eDayMissing  = 0,   // never fetched
    eDayPartial  = 1,   // some pages held; resume from the next one
    eDayComplete = 2,   // every page held, and the day was over when fetched
    eDayEmpty    = 3    // fetched, and the API had nothing for it
} tDayState;

bool archive_open(const char * path);
void archive_close(void);

// Settings kept in the archive itself, such as the inverter serial found by `discover`.
bool archive_set_meta(const char * key, const char * value);
bool archive_get_meta(const char * key, char * out, int outSize);
bool archive_get_page_time(const char * kind, char * out, int outSize);

// One API response, stored whole. `kind` names the endpoint ("data-points", "energy-flows", ...).
bool archive_store_page(const char * kind, const char * serial, const char * date, int page, const char * body);

bool archive_export(const char * path);
bool archive_merge(const char * path, int * daysTaken);
struct sqlite3;
// A number from the first page held for a key, or `fallback`.
long archive_page_int(const char * kind, const char * serial, const char * date, const char * path, long fallback);
struct sqlite3 * archive_db(void);   // for the analysis, on the worker thread only
bool archive_delete_pages(const char * kind, const char * serial, const char * date);
tDayState archive_day_state(const char * kind, const char * serial, const char * date, int * pagesHeld);
bool archive_set_day_state(const char * kind, const char * serial, const char * date, tDayState state, int pagesHeld);

// Requests per service and UTC day.
#define GE_SERVICE_GIVENERGY    "givenergy"
#define GE_SERVICE_OCTOPUS      "octopus"
#define GE_SERVICE_MYENERGI     "myenergi"
int archive_requests_today(const char * service);
bool archive_count_request(const char * service);

// Reads one value out of a JSON text with SQLite's json_extract(); `path` like "$.meta.last_page".
bool archive_json_text(const char * json, const char * path, char * out, int outSize);
long archive_json_int(const char * json, const char * path, long fallback);

// Calls `each` with the JSON text of every element of the array at `path`; returns how many there were.
int archive_json_each(const char * json, const char * path, void (*each)(const char * element, void * context), void * context);

typedef struct {
    int  days[4];         // by tDayState
    char oldest[11];      // oldest and newest date (or month) held complete, "" when none
    char newest[11];
} tArchiveSummary;

void archive_summary(const char * kind, const char * serial, tArchiveSummary * summary);

// The state of each day from `from` to `to` inclusive (YYYY-MM-DD) into states[0..], eDayMissing where no
// row; a month's row (YYYY-MM) fills its days. `serial` NULL takes the best of every serial. Returns the number
// of days filled, at most `max`.
int archive_day_states(const char * kind, const char * serial, const char * from, const char * to, unsigned char * states, int max);

#endif // __ARCHIVE_H__
