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
// Notes: Docs/code-notes/worker.c.md - "// notes §k" refers there.

#include <pthread.h>
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "archive.h"
#include "ciFetch.h"
#include "fuelFetch.h"
#include "scenarios.h"
#include "dates.h"
#include "fetch.h"
#include "geApi.h"
#include "http.h"
#include "meFetch.h"
#include "octoFetch.h"
#include "report.h"
#include "token.h"
#include "worker.h"

typedef enum {
    eCommandNone,
    eCommandRefresh,
    eCommandFetch,
    eCommandAnalyse,
    eCommandExportCsv,
    eCommandExportArchive,
    eCommandImportArchive,
    eCommandQuit
} tCommand;

static pthread_t       sThread;
static pthread_mutex_t sLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  sWake = PTHREAD_COND_INITIALIZER;
static tWorkerState    sState;          // under sLock
static unsigned        sPending;        // under sLock: a bit per tCommand waiting (notes §11)
static tFetchRequest   sRequest;        // under sLock until taken
static char            sArchivePath[1024];
static char            sPath[1024];     // under sLock: the file or folder of an export or import
static tAnalysis       sAnalysis;       // worker thread only
static tCaseSettings   sCase;           // under sLock: the window's copy, for the scenarios CSV
static void            (*sWakeUi)(void);
static double          sLastRefresh;

static double now_s(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void yesterday(char * out) {
    time_t    then = time(NULL) - 24 * 3600;
    struct tm local;

    localtime_r(&then, &local);
    strftime(out, 11, "%Y-%m-%d", &local);
}

// Worker thread only: reads the archive into the shared state.
// notes §14: days with no half hours but between two import readings; the span is worked out again only when a
// new answer has been stored
static void mark_span(const char * from, int days, unsigned char * states, const tRegisterHistory * history,
                      bool lastIncluded, unsigned char state) {
    char date[DATE_LENGTH];
    int  past = lastIncluded ? 1 : 0;

    if (history->from[OCTO_REG_IMPORT][0] == '\0') {
        return;
    }
    snprintf(date, sizeof(date), "%s", from);

    for (int i = 0; i < days; i++) {
        if (  (states[i] == eDayMissing || states[i] == eDayEmpty) && strcmp(date, history->from[OCTO_REG_IMPORT]) >= 0
           && strcmp(date, history->to[OCTO_REG_IMPORT]) < past) {
            states[i] = state;
        }
        date_shift(date, 1, false);
    }
}

static void mark_readings(const char * from, int days, unsigned char * states) {
    static tRegisterHistory readings;
    static tRegisterHistory bills;
    static char             stored[2][32] = {"?", "?"};
    char                    fetched[32]   = "";

    archive_get_page_time(OCTO_KIND_READINGS, fetched, sizeof(fetched));

    if (strcmp(fetched, stored[0]) != 0) {
        octo_register_history(&readings);
        snprintf(stored[0], sizeof(stored[0]), "%s", fetched);
    }
    fetched[0] = '\0';
    archive_get_page_time(OCTO_KIND_BILLS, fetched, sizeof(fetched));

    if (strcmp(fetched, stored[1]) != 0) {
        octo_bill_history(&bills);
        snprintf(stored[1], sizeof(stored[1]), "%s", fetched);
    }
    mark_span(from, days, states, &readings, false, WORKER_DAY_READINGS);
    mark_span(from, days, states, &bills, true, WORKER_DAY_BILLS);   // a bill's last day is billed
}

static void refresh_state(bool checkToken) {
    static tWorkerState fresh;   // large: kept off the thread's stack
    static tCredentials keys;
    char                last[11];

    memset(&fresh, 0, sizeof(fresh));

    if (checkToken) {   // notes §4: one Keychain read for all of them
        credentials_lookup(&keys);
        fresh.haveToken     = (keys.givenergy != eTokenNone);

        if (keys.keychainError != 0) {   // token.c notes §8: say what the Keychain answered
            report("Keychain: no keys read (answer %d)", keys.keychainStatus);
        }
        fresh.keychainError = keys.keychainError;
        fresh.haveOctoKey   = (keys.octopus != eTokenNone);
        fresh.haveMeKey     = (keys.myenergi != eTokenNone);
        memset(&keys, 0, sizeof(keys));
    }
    fresh.requestsToday     = archive_requests_today(GE_SERVICE_GIVENERGY);
    fresh.octoRequestsToday = archive_requests_today(GE_SERVICE_OCTOPUS);
    fresh.geResumeAt        = (fetch_resume_at() > time(NULL)) ? (long)fetch_resume_at() : 0;

    if (archive_get_meta("octopus_account", fresh.octoAccount, sizeof(fresh.octoAccount))) {
        archive_summary(OCTO_KIND_IMPORT, NULL, &fresh.octoImport);
        archive_summary(OCTO_KIND_EXPORT, NULL, &fresh.octoExport);
        archive_summary(OCTO_KIND_RATES, NULL, &fresh.octoRates);
    }

    if (archive_get_meta("myenergi_hub", fresh.meHub, sizeof(fresh.meHub)) && fresh.meHub[0] != '\0') {
        archive_get_meta("myenergi_zappi", fresh.meZappi, sizeof(fresh.meZappi));
        archive_summary(ME_KIND_MINUTES, NULL, &fresh.meDays);
        fresh.meRequestsToday = archive_requests_today(GE_SERVICE_MYENERGI);
    }

    if (archive_get_meta("inverter_serial", fresh.serial, sizeof(fresh.serial))) {
        archive_get_meta("commission_date", fresh.commissioned, sizeof(fresh.commissioned));
        archive_summary(GE_KIND_DATA_POINTS, fresh.serial, &fresh.points);
        snprintf(fresh.coverageFrom, sizeof(fresh.coverageFrom), "%s",
                 (fresh.commissioned[0] != '\0') ? fresh.commissioned : fresh.points.oldest);
    }
    yesterday(last);

    if (fresh.coverageFrom[0] == '\0') {   // notes §10: no inverter yet; start the timeline where the others do
        char octo[DATE_LENGTH] = "";

        if (fresh.octoImport.oldest[0] != '\0') {
            snprintf(octo, sizeof(octo), "%.7s-01", fresh.octoImport.oldest);
        }
        snprintf(fresh.coverageFrom, sizeof(fresh.coverageFrom), "%s",
                 (octo[0] != '\0' && (fresh.meDays.oldest[0] == '\0' || strcmp(octo, fresh.meDays.oldest) < 0))
                 ? octo : fresh.meDays.oldest);
    }

    if (fresh.coverageFrom[0] != '\0') {
        fresh.coverageDays = archive_day_states(GE_KIND_DATA_POINTS, (fresh.serial[0] != '\0') ? fresh.serial : "-",
                                                fresh.coverageFrom, last, fresh.coverage[eSourceGivEnergy],
                                                WORKER_MAX_DAYS);
        archive_day_states(OCTO_KIND_IMPORT, NULL, fresh.coverageFrom, last, fresh.coverage[eSourceOctopus],
                           WORKER_MAX_DAYS);
        mark_readings(fresh.coverageFrom, fresh.coverageDays, fresh.coverage[eSourceOctopus]);
        archive_day_states(ME_KIND_MINUTES, NULL, fresh.coverageFrom, last, fresh.coverage[eSourceMyEnergi],
                           WORKER_MAX_DAYS);
    }
    pthread_mutex_lock(&sLock);
    fresh.busy      = sState.busy;
    fresh.haveToken = checkToken ? fresh.haveToken : sState.haveToken;

    if (!checkToken) {
        fresh.haveOctoKey   = sState.haveOctoKey;
        fresh.haveMeKey     = sState.haveMeKey;
        fresh.keychainError = sState.keychainError;
    }
    fresh.analysing = sState.analysing;
    fresh.analysed  = sState.analysed;
    fresh.analysis  = sAnalysis;
    fresh.logCount  = sState.logCount;
    memcpy(fresh.log, sState.log, sizeof(fresh.log));
    sState          = fresh;
    pthread_mutex_unlock(&sLock);
    sLastRefresh    = now_s();

    if (sWakeUi != NULL) {
        sWakeUi();
    }
}

void worker_log(const char * line) {
    pthread_mutex_lock(&sLock);

    if (sState.logCount == WORKER_LOG_LINES) {
        memmove(sState.log[0], sState.log[1], sizeof(sState.log[0]) * (WORKER_LOG_LINES - 1));
        sState.logCount--;
    }
    snprintf(sState.log[sState.logCount++], WORKER_LOG_WIDTH, "%s", line);
    pthread_mutex_unlock(&sLock);

    if (sWakeUi != NULL) {
        sWakeUi();
    }
}

// The report sink while fetching: the log, and now and then the coverage (notes §2).
static void on_report(const char * line) {
    worker_log(line);

    if (now_s() - sLastRefresh > 1.0) {
        refresh_state(false);
    }
}

static void set_busy(bool busy) {
    pthread_mutex_lock(&sLock);
    sState.busy = busy;
    pthread_mutex_unlock(&sLock);
}

static void run_givenergy(tFetchRequest * request) {
    char          serial[64];
    tFetchOptions options = {0};
    bool          ok      = true;

    options.pageSize = request->pageSize;

    if (!ge_api_init(request->token)) {
        report("Could not start the network layer");
        return;
    }
    memset(request->token, 0, sizeof(request->token));   // libcurl's header has its own copy

    if (!archive_get_meta("inverter_serial", serial, sizeof(serial))) {
        ok = fetch_discover(&options);
    }

    if (ok && !ge_api_token_refused()) {
        fetch_history(&options);
    }

    if (ge_api_token_refused()) {   // notes §3
        report("GivEnergy refused the token: check it, or enter another after GivEnergy > Forget Token...");
    }
    report("GivEnergy: %ld request%s made", ge_api_request_count(), (ge_api_request_count() == 1) ? "" : "s");
    ge_api_shutdown();
}

static void run_octopus(tFetchRequest * request) {
    if (!octo_init(request->octoKey)) {
        memset(request->octoKey, 0, sizeof(request->octoKey));
        report("Could not start the network layer");
        return;
    }
    memset(request->octoKey, 0, sizeof(request->octoKey));
    octo_fetch();

    if (octo_key_refused()) {
        report("Octopus refused the key: check it, or enter another after Octopus > Forget Key...");
    }
    report("Octopus: %ld request%s made", octo_request_count(), (octo_request_count() == 1) ? "" : "s");
    octo_shutdown();
}

static void run_myenergi(tFetchRequest * request) {
    char hub[24];

    if (!archive_get_meta("myenergi_hub", hub, sizeof(hub)) || hub[0] == '\0' || !me_init(hub, request->meKey)) {
        memset(request->meKey, 0, sizeof(request->meKey));
        return;
    }
    memset(request->meKey, 0, sizeof(request->meKey));
    me_fetch();

    if (me_key_refused()) {
        report("MyEnergi refused the key: check it, or enter another after MyEnergi > Forget Key...");
    }
    me_shutdown();
}

// notes §9: a typed key is saved as soon as it is entered, before any request
static void save_typed_keys(const tFetchRequest * request) {
    bool any = false;

    if (request->tokenTyped) {
        any = token_save(request->token) || any;
    }

    if (request->octoKeyTyped) {
        any = octopus_key_save(request->octoKey) || any;
    }

    if (request->meKeyTyped) {
        any = myenergi_key_save(request->meKey) || any;
    }

    if (any) {
        refresh_state(true);
    }
}

static void run_fetch(void) {
    static tFetchRequest request;

    pthread_mutex_lock(&sLock);
    request = sRequest;
    memset(&sRequest, 0, sizeof(sRequest));
    pthread_mutex_unlock(&sLock);

    if (request.octoAccount[0] != '\0') {
        archive_set_meta(OCTO_ACCOUNT_META, request.octoAccount);
    }

    if (request.meHub[0] != '\0') {
        archive_set_meta("myenergi_hub", request.meHub);
        archive_set_meta("myenergi_server", "");   // a new hub: ask the director again
    }
    save_typed_keys(&request);

    if (request.token[0] != '\0') {
        run_givenergy(&request);
    }

    if (request.octoKey[0] != '\0' && !fetch_stop_requested()) {
        run_octopus(&request);
    }

    if (request.meKey[0] != '\0' && !fetch_stop_requested()) {
        run_myenergi(&request);
    }

    if (!fetch_stop_requested()) {
        ci_fetch();   // public; needs the Octopus region
    }

    if (!fetch_stop_requested()) {
        fuel_fetch();   // public; at most weekly
    }
    memset(&request, 0, sizeof(request));
}

static void analyse(void) {   // notes §6
    static tAnalysis fresh;   // notes §16: the figures shown stay until there are new ones
    bool             built = false;

    pthread_mutex_lock(&sLock);
    sState.analysing = true;
    pthread_mutex_unlock(&sLock);

    if (sWakeUi != NULL) {
        sWakeUi();
    }
    built            = analysis_build(&fresh);

    if (built) {
        sAnalysis = fresh;
    }
    pthread_mutex_lock(&sLock);
    sState.analysing = false;
    sState.analysed  = true;
    pthread_mutex_unlock(&sLock);
    refresh_state(false);
}

// notes §11: Quit first, then the others in the enum's order; none is lost to a later one. Under sLock.
static tCommand next_command(void) {
    tCommand command = eCommandRefresh;

    if (sPending & (1u << eCommandQuit)) {
        return eCommandQuit;
    }

    while (!(sPending & (1u << command))) {
        command++;
    }
    return command;
}

static void * worker_main(void * unused) {
    (void)unused;

    http_set_cancel(fetch_stop_requested);

    report_set_sink(worker_log);   // notes §16: until the archive is open, as on_report() reads it

    if (!archive_open(sArchivePath)) {
        worker_log("The archive could not be opened: quit, see that the disk has room and that no other program holds it, and try again.");
        pthread_mutex_lock(&sLock);
        sState.analysed = true;   // not "Reading the archive..." for ever
        pthread_mutex_unlock(&sLock);
        return NULL;
    }
    report_set_sink(on_report);
    report("Archive: %s", sArchivePath);
    refresh_state(true);
    analyse();

    for ( ; ;) {
        tCommand command;
        char     path[1024];

        pthread_mutex_lock(&sLock);

        while (sPending == 0) {
            pthread_cond_wait(&sWake, &sLock);
        }
        command   = next_command();
        sPending &= ~(1u << command);
        pthread_mutex_unlock(&sLock);

        if (command == eCommandQuit) {
            break;
        }
        pthread_mutex_lock(&sLock);
        snprintf(path, sizeof(path), "%s", sPath);
        pthread_mutex_unlock(&sLock);

        if (command == eCommandFetch) {
            set_busy(true);
            fetch_clear_stop();
            run_fetch();
            set_busy(false);
            analyse();
        } else if (command == eCommandAnalyse) {
            analyse();
        } else if (command == eCommandExportCsv) {
            char written[1024];

            if (analysis_export_csv(&sAnalysis, path, written, sizeof(written))) {
                tCaseSettings settings;

                pthread_mutex_lock(&sLock);
                settings = sCase;
                pthread_mutex_unlock(&sLock);
                scenarios_write_csv(written, &sAnalysis, &settings);
                report("Exported half-hours.csv, months.csv and scenarios.csv to %s", written);
            }
        } else if (command == eCommandExportArchive) {
            report(archive_export(path) ? "Archive exported to %s" : "Could not export the archive to %s", path);
        } else if (command == eCommandImportArchive) {
            int days;

            if (archive_merge(path, &days)) {
                report("Imported %s: %d day%s or month%s taken from it", path, days, (days == 1) ? "" : "s",
                       (days == 1) ? "" : "s");
                analyse();
            }
        }
        refresh_state(true);
    }

    archive_close();
    return NULL;
}

static void post(tCommand command) {
    pthread_mutex_lock(&sLock);

    sPending |= 1u << command;
    pthread_cond_signal(&sWake);
    pthread_mutex_unlock(&sLock);
}

bool worker_start(const char * archivePath, void (*wake)(void)) {
    snprintf(sArchivePath, sizeof(sArchivePath), "%s", archivePath);
    sWakeUi = wake;
    return pthread_create(&sThread, NULL, worker_main, NULL) == 0;
}

void worker_quit(void) {
    fetch_request_stop();
    post(eCommandQuit);
    pthread_mutex_lock(&sLock);   // notes §13: an analysis under way ends at once

    if (sState.analysing) {
        sqlite3_interrupt(archive_db());
    }
    pthread_mutex_unlock(&sLock);
    pthread_join(sThread, NULL);
}

void worker_snapshot(tWorkerState * out) {
    pthread_mutex_lock(&sLock);
    *out = sState;
    pthread_mutex_unlock(&sLock);
}

void worker_fetch(const tFetchRequest * request) {
    pthread_mutex_lock(&sLock);

    if (sState.busy || (sPending & (1u << eCommandFetch))) {
        pthread_mutex_unlock(&sLock);
        return;
    }
    sRequest    = *request;
    sState.busy = true;   // at once, so the button changes before the thread wakes
    pthread_mutex_unlock(&sLock);
    post(eCommandFetch);
}

void worker_stop(void) {
    fetch_request_stop();
}

void worker_refresh(void) {
    post(eCommandRefresh);
}

void worker_set_case_settings(const tCaseSettings * settings) {
    pthread_mutex_lock(&sLock);
    sCase = *settings;
    pthread_mutex_unlock(&sLock);
}

void worker_analyse(void) {
    post(eCommandAnalyse);
}

static void post_path(tCommand command, const char * path) {
    pthread_mutex_lock(&sLock);

    if (sState.busy) {
        pthread_mutex_unlock(&sLock);
        worker_log("Wait for the fetch to finish first.");
        return;
    }
    snprintf(sPath, sizeof(sPath), "%s", path);
    pthread_mutex_unlock(&sLock);
    post(command);
}

void worker_export_csv(const char * folder) {
    post_path(eCommandExportCsv, folder);
}

void worker_export_archive(const char * path) {
    post_path(eCommandExportArchive, path);
}

void worker_import_archive(const char * path) {
    post_path(eCommandImportArchive, path);
}
