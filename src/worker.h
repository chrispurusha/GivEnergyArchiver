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

#ifndef __WORKER_H__
#define __WORKER_H__

#define WORKER_DAY_READINGS    4   // notes §14: no half hours, but between two monthly meter readings
#define WORKER_DAY_BILLS       5   // notes §14: no half hours or readings, but billed

#include <stdbool.h>

#include "analysis.h"
#include "scenarios.h"
#include "archive.h"

#define WORKER_LOG_LINES    (40)
#define WORKER_LOG_WIDTH    (200)
#define WORKER_MAX_DAYS     (8000)    // about 22 years of coverage

typedef enum {
    eSourceGivEnergy,
    eSourceOctopus,
    eSourceMyEnergi,
    eSourceCount
} tSource;

// What the window shows: a copy taken under the worker's lock, so drawing never waits on the network.
typedef struct {
    bool            busy;
    bool            haveToken;          // a token is in the Keychain (or the environment)
    int             keychainError;      // 0, or why the Keychain could not be read (token.c notes §8)
    char            serial[64];
    char            commissioned[11];
    char            coverageFrom[11];   // the first day of `coverage`
    int             requestsToday;
    long            geResumeAt;         // when GivEnergy's daily limit lifts, 0 when not limited
    tArchiveSummary flows;
    tArchiveSummary points;
    char            octoAccount[24];    // "" until Octopus is set up
    bool            haveOctoKey;
    tArchiveSummary octoImport;         // months, every import meter together
    tArchiveSummary octoExport;
    tArchiveSummary octoRates;
    int             octoRequestsToday;
    char            meHub[24];          // "" until MyEnergi is set up
    char            meZappi[24];
    bool            haveMeKey;
    tArchiveSummary meDays;             // UTC days of the zappi's per-minute history
    int             meRequestsToday;
    int             coverageDays;
    unsigned char   coverage[eSourceCount][WORKER_MAX_DAYS]; // by source (notes §10): a tDayState, or below
    bool            analysing;
    bool            analysed;                                // the first analysis since launch is done (notes §12)
    tAnalysis       analysis;                                // rebuilt at start, after each fetch and import (notes §6)
    int             logCount;                                // lines in `log`, oldest first
    char            log[WORKER_LOG_LINES][WORKER_LOG_WIDTH];
} tWorkerState;

// Opens the archive on its own thread; `wake` is called (from that thread) whenever there is something new to draw.
bool worker_start(const char * archivePath, void (*wake)(void));
void worker_quit(void);

void worker_snapshot(tWorkerState * out);

// A fetch: GivEnergy when `token` is not empty, then Octopus when `octoKey` is not empty. Credentials are cleared
// by the worker once in use; a `typed` one is saved in the Keychain as soon as the run begins. A non-empty
// `octoAccount` sets (or changes) the Octopus account number first.
typedef struct {
    char token[1024];
    bool tokenTyped;
    char octoKey[256];
    bool octoKeyTyped;
    char octoAccount[24];
    char meKey[256];
    bool meKeyTyped;
    char meHub[24];
    int  pageSize;
} tFetchRequest;

void worker_fetch(const tFetchRequest * request);   // the caller clears its own copy
void worker_stop(void);
void worker_refresh(void);
void worker_log(const char * line);

void worker_analyse(void);
void worker_set_case_settings(const tCaseSettings * settings); // for the scenarios CSV
void worker_export_csv(const char * folder);                   // notes §7: these three run between fetches
void worker_export_archive(const char * path);
void worker_import_archive(const char * path);

#endif // __WORKER_H__
