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

#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "archive.h"
#include "ciFetch.h"
#include "dates.h"
#include "fetch.h"
#include "http.h"
#include "report.h"

#define CI_BASE         "https://api.carbonintensity.org.uk"
#define CI_RUN_LIMIT    200        // months a run; the whole history is about 60
#define CI_FLOOR        "2018-05"  // notes §1: the regional series starts in May 2018
#define CI_PAUSE_US     200000

// notes §2: Octopus's region letter (the GSP group) to the API's region id
static int region_id(char letter) {
    static const struct {
        char letter;
        int  id;
    } kRegions[] = {
        {'A', 10}, {'B',  9}, {'C', 13}, {'D',  6}, {'E', 8}, {'F', 4}, {'G', 3},
        {'H', 12}, {'J', 14}, {'K',  7}, {'L', 11}, {'M', 5}, {'N', 2}, {'P', 1},
    };

    for (size_t i = 0; i < sizeof(kRegions) / sizeof(kRegions[0]); i++) {
        if (kRegions[i].letter == letter) {
            return kRegions[i].id;
        }
    }

    return 0;
}

// notes §3: back as far as anything else the archive holds
static void oldest_month(char * out) {
    sqlite3_stmt * statement = NULL;
    const char *   sql       = "SELECT min(substr(date, 1, 7)) FROM days WHERE state IN (1, 2) AND kind IN"
                               " ('octopus-import', 'octopus-gas', 'data-points', 'energy-flows', 'myenergi-minutes')";

    snprintf(out, DATE_LENGTH, "%s", "");

    if (  sqlite3_prepare_v2(archive_db(), sql, -1, &statement, NULL) == SQLITE_OK && sqlite3_step(statement) == SQLITE_ROW
       && sqlite3_column_text(statement, 0) != NULL) {
        snprintf(out, DATE_LENGTH, "%s", (const char *)sqlite3_column_text(statement, 0));
    }
    sqlite3_finalize(statement);

    if (out[0] == '\0' || strcmp(out, CI_FLOOR) < 0) {
        snprintf(out, DATE_LENGTH, "%s", (out[0] == '\0') ? "" : CI_FLOOR);
    }
}

bool ci_fetch(void) {
    tHttpClient client;
    char        region[4];
    char        key[8];
    char        month[DATE_LENGTH];
    char        today[DATE_LENGTH];
    char        floor[DATE_LENGTH];
    int         id;
    int         fetched = 0;

    if (!archive_get_meta("octopus_region", region, sizeof(region)) || (id = region_id(region[0])) == 0) {
        return false;
    }
    oldest_month(floor);

    if (floor[0] == '\0' || !http_client_init(&client)) {
        return false;
    }
    snprintf(key, sizeof(key), "%d", id);
    today_local(today);
    snprintf(month, sizeof(month), "%.7s", today);

    while (strcmp(month, floor) >= 0 && fetched < CI_RUN_LIMIT && !fetch_stop_requested()) {
        int held;

        if (archive_day_state(CI_KIND_INTENSITY, key, month, &held) != eDayComplete) {
            char          url[256];
            char          next[DATE_LENGTH];
            char          now[DATE_LENGTH];
            tHttpResponse response;
            bool          over;

            snprintf(next, sizeof(next), "%s", month);
            date_shift(next, 1, true);
            snprintf(url, sizeof(url), "%s/regional/intensity/%s-01T00:30Z/%s-01T00:00Z/regionid/%d", CI_BASE, month, next, id);   // notes §4
            archive_count_request(CI_SERVICE);

            if (!http_request(&client, url, NULL, false, &response)) {
                break;
            }

            if (response.status < 200 || response.status >= 300) {
                report("Carbon intensity: HTTP %ld for %s", response.status, month);
                http_response_free(&response);
                break;
            }
            archive_delete_pages(CI_KIND_INTENSITY, key, month);
            archive_store_page(CI_KIND_INTENSITY, key, month, 1, response.body);
            http_response_free(&response);
            snprintf(now, sizeof(now), "%.7s", today);
            over = strcmp(next, now) <= 0;
            archive_set_day_state(CI_KIND_INTENSITY, key, month, over ? eDayComplete : eDayPartial, 1);
            fetched++;
            usleep(CI_PAUSE_US);
        }
        date_shift(month, -1, true);
    }

    if (fetched > 0) {
        report("Carbon intensity: %d month%s for region %d", fetched, (fetched == 1) ? "" : "s", id);
    }
    http_client_shutdown(&client);
    return true;
}
