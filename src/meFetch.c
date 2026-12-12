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

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "archive.h"
#include "dates.h"
#include "fetch.h"
#include "http.h"
#include "meFetch.h"
#include "report.h"

#define ME_DIRECTOR      "director.myenergi.net"
#define ME_GAP_US        (2000000)       // notes §4: between requests
#define ME_EMPTY_DAYS    (30)            // notes §5
#define ME_MAX_HOP       (3)             // server changes in one run
#define ME_STALL_RUNS    (3)             // notes §7

typedef enum {
    eMeOk,
    eMeStop,
    eMeFailed,
    eMeHistoryStart
} tMeResult;

static tHttpClient sClient;
static char        sServer[64];
static int         sHops;

bool me_init(const char * hubSerial, const char * apiKey) {
    if (!http_client_init(&sClient)) {
        return false;
    }
    sClient.digest = true;   // notes §1
    snprintf(sClient.userPassword, sizeof(sClient.userPassword), "%s:%s", hubSerial, apiKey);

    if (!archive_get_meta("myenergi_server", sServer, sizeof(sServer)) || sServer[0] == '\0') {
        snprintf(sServer, sizeof(sServer), "%s", ME_DIRECTOR);
    }
    sHops          = 0;
    return true;
}

void me_shutdown(void) {
    http_client_shutdown(&sClient);
}

void me_on_accepted(void ( *callback )(void)) {
    sClient.onAccepted = callback;
}

bool me_key_accepted(void) {
    return sClient.accepted;
}

// notes §2: every answer may name the server to use from then on
static bool follow_server(const tHttpResponse * response) {
    if (  response->server[0] == '\0' || strcmp(response->server, "undefined") == 0
       || strcmp(response->server, sServer) == 0 || strstr(response->server, ".myenergi.net") == NULL) {
        return false;
    }

    if (++sHops > ME_MAX_HOP) {
        report("MyEnergi keeps changing server; stopping.");
        return false;
    }
    snprintf(sServer, sizeof(sServer), "%s", response->server);
    archive_set_meta("myenergi_server", sServer);
    return true;
}

static tMeResult get(const char * path, tHttpResponse * response) {
    char url[512];

    for (int attempt = 0; attempt < 4; attempt++) {
        if (fetch_stop_requested()) {
            report("Stopped.");
            return eMeStop;
        }
        snprintf(url, sizeof(url), "https://%s%s", sServer, path);
        archive_count_request(GE_SERVICE_MYENERGI);

        if (!http_request(&sClient, url, NULL, true, response)) {
            if (strcmp(sServer, ME_DIRECTOR) != 0) {   // the server may have moved: ask the director again
                snprintf(sServer, sizeof(sServer), "%s", ME_DIRECTOR);
                continue;
            }
            return eMeFailed;
        }

        if (follow_server(response) && (response->status != 200)) {
            http_response_free(response);
            continue;
        }

        if (response->status == 401) {
            report("MyEnergi refused the hub serial and API key (HTTP 401)%s",
                   (response->server[0] == '\0') ? ": the hub serial is not known" : "");
            http_response_free(response);
            return eMeStop;
        }

        if (response->status == 429 || response->status == 503) {
            http_response_free(response);
            report("MyEnergi is busy; waiting a minute.");
            sleep(60);
            continue;
        }

        if (response->status != 200) {
            report("MyEnergi: HTTP %ld", response->status);
            http_response_free(response);
            return eMeFailed;
        }
        return eMeOk;
    }

    return eMeStop;
}

static bool zappi_serial(const char * body, char * out, size_t outSize) {   // notes §3
    sqlite3_stmt * statement;
    bool           found = false;

    if (sqlite3_prepare_v2(archive_db(), "SELECT value FROM json_tree(?) WHERE key = 'sno' AND path LIKE '%zappi%' LIMIT 1",
                           -1, &statement, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_text(statement, 1, body, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_text(statement, 0) != NULL) {
        const char * value = (const char *)sqlite3_column_text(statement, 0);

        found = (strspn(value, "0123456789") == strlen(value) && value[0] != '\0');

        if (found) {
            snprintf(out, outSize, "%s", value);
        }
    }
    sqlite3_finalize(statement);
    return found;
}

static tMeResult discover(char * zappi, size_t zappiSize) {
    tHttpResponse response;
    tMeResult     result = get("/cgi-jstatus-Z", &response);
    char          today[DATE_LENGTH];

    if (result != eMeOk) {
        return result;
    }
    today_local(today);
    archive_store_page(ME_KIND_STATUS, "hub", today, 1, response.body);

    if (!zappi_serial(response.body, zappi, zappiSize)) {
        report("MyEnergi: no zappi on this hub.");
        http_response_free(&response);
        return eMeStop;
    }
    http_response_free(&response);
    archive_set_meta("myenergi_zappi", zappi);
    report("MyEnergi: zappi %s on %s", zappi, sServer);
    return eMeOk;
}

static void utc_date(time_t when, char * out) {
    struct tm parts;

    gmtime_r(&when, &parts);
    strftime(out, DATE_LENGTH, "%Y-%m-%d", &parts);
}

static int records_in(const char * body, const char * zappi) {
    sqlite3_stmt * statement;
    char           path[40];
    int            count = 0;

    snprintf(path, sizeof(path), "$.\"U%s\"", zappi);

    if (sqlite3_prepare_v2(archive_db(), "SELECT json_array_length(?, ?)", -1, &statement, NULL) != SQLITE_OK) {
        return 0;
    }
    sqlite3_bind_text(statement, 1, body, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, path, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(statement) == SQLITE_ROW) {
        count = sqlite3_column_int(statement, 0);
    }
    sqlite3_finalize(statement);
    return count;
}

// notes §4: a UTC day of per-minute records
static tMeResult fetch_day(const char * zappi, const char * date, bool latest, bool * empty) {
    tHttpResponse response;
    tMeResult     result;
    char          path[160];
    char          key[40];
    int           held;
    tDayState     state = archive_day_state(ME_KIND_MINUTES, zappi, date, &held);

    *empty = (state == eDayEmpty);

    if (state == eDayComplete || state == eDayEmpty) {
        return eMeOk;
    }
    snprintf(path, sizeof(path), "/cgi-jday-Z%s-%d-%d-%d", zappi, atoi(date), atoi(date + 5), atoi(date + 8));
    usleep(ME_GAP_US);
    result = get(path, &response);

    if (result != eMeOk) {
        return result;
    }
    snprintf(key, sizeof(key), "\"U%s\"", zappi);

    if (strstr(response.body, key) == NULL) {   // notes §6: a 200 that is not history
        char stall[40];
        char was[40] = "";
        int  times   = 1;

        if (archive_get_meta("myenergi_stall", was, sizeof(was)) && strncmp(was, date, 10) == 0 && was[10] == ' ') {
            times = atoi(was + 11) + 1;
        }
        snprintf(stall, sizeof(stall), "%s %d", date, times);
        archive_set_meta("myenergi_stall", stall);
        http_response_free(&response);

        if (times >= ME_STALL_RUNS) {   // notes §7: the same day refused run after run is before the history
            archive_set_meta("myenergi_floor", date);
            report("MyEnergi has nothing for %s, %d runs running: taking the history to start the day after.", date,
                   times);
            return eMeHistoryStart;
        }
        report("MyEnergi gave no history for %s (busy, or before its history?); carrying on next time.", date);
        return eMeStop;
    }
    *empty = (records_in(response.body, zappi) == 0);
    archive_store_page(ME_KIND_MINUTES, zappi, date, 1, response.body);
    archive_set_day_state(ME_KIND_MINUTES, zappi, date, *empty ? eDayEmpty : (latest ? eDayPartial : eDayComplete), 1);
    http_response_free(&response);
    report("zappi %s%s", date, *empty ? ": none" : "");
    return eMeOk;
}

bool me_fetch(void) {
    char      zappi[24];
    char      date[DATE_LENGTH];
    char      latest[DATE_LENGTH];
    int       emptyRun           = 0;
    bool      seen               = false;
    char      floor[DATE_LENGTH] = "";
    tMeResult result             = discover(zappi, sizeof(zappi));

    if (result != eMeOk) {
        return result != eMeFailed;
    }
    archive_get_meta("myenergi_floor", floor, sizeof(floor));
    utc_date(time(NULL) - 24 * 3600, latest);   // yesterday, UTC: today's records are never there (notes §4)
    snprintf(date, sizeof(date), "%s", latest);

    for ( ; ;) {
        bool empty;

        if (floor[0] != '\0' && strcmp(date, floor) <= 0) {   // notes §7
            break;
        }
        result   = fetch_day(zappi, date, strcmp(date, latest) == 0, &empty);

        if (result == eMeHistoryStart) {
            break;
        }

        if (result == eMeStop) {
            return true;
        }

        if (result == eMeFailed) {
            report("MyEnergi: stopping at %s; carrying on next time.", date);
            return true;
        }
        seen     = seen || !empty;
        emptyRun = empty ? emptyRun + 1 : 0;

        if (emptyRun >= ME_EMPTY_DAYS) {   // notes §5
            report(seen ? "MyEnergi: %d empty days in a row - taking that as the start of the history."
                        : "MyEnergi: no history in the last %d days.", emptyRun);
            break;
        }
        date_shift(date, -1, false);
    }

    report("MyEnergi history is up to date.");
    return true;
}
