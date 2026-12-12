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

#include <stdatomic.h>
#include <stdio.h>

#include "report.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "archive.h"
#include "dates.h"
#include "fetch.h"
#include "geApi.h"

typedef enum {
    eCallOk,
    eCallStop,    // stopped, limited until later, or refused: end the run, keep what is held
    eCallFailed   // this request failed; others may still work
} tCallResult;

#define EMPTY_DAYS_TO_STOP    14  // notes §4

static bool         sLimitShown;  // the rate-limit headers are reported once a run
static _Atomic bool sStopAsked;   // notes §6
static bool         sVerbose;
static int          sPageSize;    // notes §9

#define FALLBACK_PAGE_SIZE    (300)

static tCallResult call(const char * path, const char * body, tGeResponse * response) {
    for (int attempt = 0; attempt < 2; attempt++) {
        if (sStopAsked) {
            report("Stopped.");
            return eCallStop;
        }

        if (!ge_api_request(path, body, response)) {
            return eCallFailed;
        }
        archive_count_request(GE_SERVICE_GIVENERGY);

        if (!sLimitShown && response->rateLimit >= 0) {   // notes §7
            report("GivEnergy rate limit: %ld, %ld left", response->rateLimit, response->rateRemaining);
            sLimitShown = true;
        }

        if (sVerbose) {
            report("  %ld %s  (limit %ld, remaining %ld)", response->status, path, response->rateLimit,
                   response->rateRemaining);
        }

        if (response->status == 429) {   // notes §2
            long wait = (response->retryAfter > 0) ? response->retryAfter : 61;

            ge_response_free(response);

            if (wait > 120) {   // notes §7: the daily cap
                char      when[32];
                char      until[24];
                time_t    resume = time(NULL) + wait;
                struct tm local;

                localtime_r(&resume, &local);
                strftime(when, sizeof(when), "%a %H:%M", &local);
                snprintf(until, sizeof(until), "%ld", (long)resume);
                archive_set_meta("givenergy_resume_at", until);
                report("GivEnergy's daily limit is reached: it allows requests again at %s (in %ldh %02ldm).", when,
                       wait / 3600, (wait % 3600) / 60);
                return eCallStop;
            }
            report("Rate limited; waiting %ld s", wait);
            fetch_sleep((unsigned)wait);
            continue;
        }

        if (response->status == 401 || response->status == 402 || response->status == 403) {   // notes §3
            report("The API refused the request (HTTP %ld): %s", response->status,
                   (response->status == 401) ? "the token is not valid" :
                   (response->status == 402) ? "the account needs a GivEnergy subscription for the API" :
                   "the token lacks a scope this needs");
            ge_response_free(response);
            return eCallStop;
        }

        if (response->status < 200 || response->status >= 300) {   // notes §8
            char message[160] = "";

            if (response->body != NULL) {
                archive_json_text(response->body, "$.message", message, sizeof(message));
            }
            report("HTTP %ld for %s%s%s", response->status, path, (message[0] != '\0') ? ": " : "", message);
            ge_response_free(response);
            return eCallFailed;
        }
        return eCallOk;
    }

    return eCallStop;
}

time_t fetch_resume_at(void) {
    char text[24];

    return archive_get_meta("givenergy_resume_at", text, sizeof(text)) ? (time_t)strtol(text, NULL, 10) : 0;
}

// True, with the time said, while GivEnergy's last 429 asked us to wait: even refused requests count (notes §7).
static bool limited_until_later(void) {
    time_t    resume = fetch_resume_at();
    char      when[32];
    struct tm local;

    if (resume <= time(NULL)) {
        return false;
    }
    localtime_r(&resume, &local);
    strftime(when, sizeof(when), "%a %H:%M", &local);
    report("GivEnergy asked us to wait until %s; fetching then.", when);
    return true;
}

static void begin_run(const tFetchOptions * options) {
    sVerbose    = options->verbose;
    sPageSize   = (options->pageSize > 0) ? options->pageSize : FALLBACK_PAGE_SIZE;
    sLimitShown = false;
}

bool fetch_discover(const tFetchOptions * options) {
    tGeResponse response;
    char        serial[64];
    char        commissioned[64] = "";
    long        devices;

    begin_run(options);

    if (limited_until_later()) {
        return false;
    }

    if (call("/communication-device?page=1&pageSize=50", NULL, &response) != eCallOk) {
        return false;
    }
    archive_store_page(GE_KIND_DEVICES, "-", "-", 1, response.body);
    devices          = archive_json_int(response.body, "$.meta.total", 1);

    if (!archive_json_text(response.body, "$.data[0].inverter.serial", serial, sizeof(serial))) {
        report("No inverter found on this account");
        ge_response_free(&response);
        return false;
    }
    archive_json_text(response.body, "$.data[0].commission_date", commissioned, sizeof(commissioned));
    ge_response_free(&response);

    commissioned[10] = '\0';   // keep YYYY-MM-DD
    archive_set_meta("inverter_serial", serial);
    archive_set_meta("commission_date", commissioned);
    report("Inverter found; commissioned %s.%s", (commissioned[0] != '\0') ? commissioned : "(date not given)",
           (devices > 1) ? " The account has more than one device: the first is used." : "");
    return true;
}

static tCallResult fetch_energy_flows(const char * serial, const char * floor) {
    char today[DATE_LENGTH];
    char month[DATE_LENGTH];
    char next[DATE_LENGTH];
    char floorMonth[DATE_LENGTH];
    char path[256];
    char body[256];
    int  emptyRun = 0;

    today_local(today);
    snprintf(month, sizeof(month), "%.7s", today);
    snprintf(floorMonth, sizeof(floorMonth), "%.7s", (floor[0] != '\0') ? floor : "2015-01");

    while (strcmp(month, floorMonth) >= 0) {
        int         held;
        tDayState   state = archive_day_state(GE_KIND_ENERGY_FLOWS, serial, month, &held);
        bool        over;
        tGeResponse response;
        tCallResult result;

        if (sStopAsked) {
            return eCallStop;
        }
        snprintf(next, sizeof(next), "%s", month);
        date_shift(next, 1, true);
        over = (strncmp(today, next, 7) >= 0);

        if (state != eDayComplete && state != eDayEmpty) {
            snprintf(path, sizeof(path), "/inverter/%s/energy-flows", serial);
            snprintf(body, sizeof(body),
                     "{\"start_time\":\"%s-01 00:00\",\"end_time\":\"%s-01 00:00\",\"grouping\":0}", month,
                     next);   // notes §5
            result = call(path, body, &response);

            if (result == eCallStop) {
                return eCallStop;
            }

            if (result == eCallFailed) {   // notes §5: one refusal ends the walk for this run
                report("Energy flows refused; the data points carry on.");
                return eCallFailed;
            }

            if (strstr(response.body, "\"data\":[]") != NULL || strstr(response.body, "\"data\":{}") != NULL) {
                archive_set_day_state(GE_KIND_ENERGY_FLOWS, serial, month, eDayEmpty, 0);
                ge_response_free(&response);
                report("energy flows %s: none", month);

                if (++emptyRun >= 3) {   // notes §5
                    report("Three empty months in a row: taking that as the start of the energy flows.");
                    return eCallOk;
                }
                date_shift(month, -1, true);
                continue;
            }
            emptyRun = 0;

            if (result == eCallOk) {
                archive_store_page(GE_KIND_ENERGY_FLOWS, serial, month, 1, response.body);
                archive_set_day_state(GE_KIND_ENERGY_FLOWS, serial, month, over ? eDayComplete : eDayPartial, 1);
                report("energy flows %s", month);
                ge_response_free(&response);
            }
        }
        date_shift(month, -1, true);
    }
    return eCallOk;
}

static tCallResult fetch_day(const char * serial, const char * date, bool * empty) {
    int       held;
    tDayState state = archive_day_state(GE_KIND_DATA_POINTS, serial, date, &held);
    long      lastPage;
    int       page;

    *empty   = (state == eDayEmpty);

    if (state == eDayComplete || state == eDayEmpty) {
        return eCallOk;
    }

    if (state == eDayPartial) {   // notes §9: the page size may have changed since
        archive_delete_pages(GE_KIND_DATA_POINTS, serial, date);
    }
    lastPage = 1;

    for (page = 1; page <= lastPage; page++) {
        char        path[256];
        tGeResponse response;
        tCallResult result;

        snprintf(path, sizeof(path), "/inverter/%s/data-points/%s?page=%d&pageSize=%d", serial, date, page,
                 sPageSize);
        result   = call(path, NULL, &response);

        if (result == eCallFailed && page == 1 && sPageSize > FALLBACK_PAGE_SIZE) {   // notes §9
            report("Page size %d refused; using %d.", sPageSize, FALLBACK_PAGE_SIZE);
            sPageSize = FALLBACK_PAGE_SIZE;
            page--;
            continue;
        }

        if (result != eCallOk) {
            return result;
        }
        lastPage = archive_json_int(response.body, "$.meta.last_page", page);

        if (page == 1 && archive_json_int(response.body, "$.meta.total", 0) == 0) {
            ge_response_free(&response);
            archive_set_day_state(GE_KIND_DATA_POINTS, serial, date, eDayEmpty, 0);
            *empty = true;
            report("data points %s: none", date);
            return eCallOk;
        }
        archive_store_page(GE_KIND_DATA_POINTS, serial, date, page, response.body);
        ge_response_free(&response);
        archive_set_day_state(GE_KIND_DATA_POINTS, serial, date, (page >= lastPage) ? eDayComplete : eDayPartial,
                              page);
    }

    report("data points %s: %ld page%s", date, lastPage, (lastPage == 1) ? "" : "s");
    return eCallOk;
}

bool fetch_history(const tFetchOptions * options) {
    char serial[64];
    char floor[DATE_LENGTH] = "";
    char date[DATE_LENGTH];
    int  emptyRun           = 0;

    begin_run(options);

    if (limited_until_later()) {
        return true;
    }

    if (!archive_get_meta("inverter_serial", serial, sizeof(serial))) {
        report("No inverter yet: find it first");
        return false;
    }
    archive_get_meta("commission_date", floor, sizeof(floor));

    if (fetch_energy_flows(serial, floor) == eCallStop) {
        return true;
    }
    today_local(date);
    date_shift(date, -1, false);   // notes §1

    while (floor[0] == '\0' || strcmp(date, floor) >= 0) {
        bool empty;

        if (fetch_day(serial, date, &empty) == eCallStop) {
            return true;
        }
        emptyRun = empty ? emptyRun + 1 : 0;

        if (floor[0] == '\0' && emptyRun >= EMPTY_DAYS_TO_STOP) {
            report("%d empty days in a row: taking that as the start of the history", emptyRun);
            break;
        }
        date_shift(date, -1, false);
    }
    report("History is complete back to %s", (floor[0] != '\0') ? floor : date);
    return true;
}

void fetch_request_stop(void) {
    sStopAsked = true;
}

bool fetch_stop_requested(void) {
    return sStopAsked;
}

// notes §10: a wait that ends early when a stop is asked
void fetch_sleep(unsigned seconds) {
    for (unsigned i = 0; i < seconds * 5u && !sStopAsked; i++) {
        usleep(200000);
    }
}

void fetch_clear_stop(void) {
    sStopAsked = false;
}
