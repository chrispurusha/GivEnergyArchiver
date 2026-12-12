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

#include <sqlite3.h>
#include <stdio.h>

#include "report.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "archive.h"

static sqlite3 *    sDb;

static const char * kSchema =   // notes §1
                              "PRAGMA journal_mode=WAL;"
                              "CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT);"
                              "CREATE TABLE IF NOT EXISTS pages ("
                              "  kind TEXT NOT NULL, serial TEXT NOT NULL, date TEXT NOT NULL, page INTEGER NOT NULL,"
                              "  fetched_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ','now')), body TEXT NOT NULL,"
                              "  PRIMARY KEY (kind, serial, date, page));"
                              "CREATE TABLE IF NOT EXISTS days ("
                              "  kind TEXT NOT NULL, serial TEXT NOT NULL, date TEXT NOT NULL, state INTEGER NOT NULL,"
                              "  pages INTEGER NOT NULL DEFAULT 0,"
                              "  updated_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ','now')),"
                              "  PRIMARY KEY (kind, serial, date));"
                              "CREATE TABLE IF NOT EXISTS requests (day TEXT PRIMARY KEY, count INTEGER NOT NULL);";

static bool exec_sql(const char * sql) {
    char * error = NULL;

    if (sqlite3_exec(sDb, sql, NULL, NULL, &error) != SQLITE_OK) {
        report("archive: %s", (error != NULL) ? error : "unknown error");
        sqlite3_free(error);
        return false;
    }
    return true;
}

static sqlite3_stmt * prepare(const char * sql) {
    sqlite3_stmt * statement = NULL;

    if (sqlite3_prepare_v2(sDb, sql, -1, &statement, NULL) != SQLITE_OK) {
        report("archive: %s", sqlite3_errmsg(sDb));
        return NULL;
    }
    return statement;
}

static bool step_done(sqlite3_stmt * statement) {
    bool done = (sqlite3_step(statement) == SQLITE_DONE);

    if (!done) {
        report("archive: %s", sqlite3_errmsg(sDb));
    }
    sqlite3_finalize(statement);
    return done;
}

bool archive_open(const char * path) {
    if (sqlite3_open(path, &sDb) != SQLITE_OK) {
        report("archive: cannot open %s", path);
        return false;
    }
    sqlite3_busy_timeout(sDb, 5000);
    return exec_sql(kSchema);
}

void archive_close(void) {
    sqlite3_close(sDb);
    sDb = NULL;
}

bool archive_set_meta(const char * key, const char * value) {
    sqlite3_stmt * statement = prepare("INSERT OR REPLACE INTO meta (key, value) VALUES (?, ?)");

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, value, -1, SQLITE_TRANSIENT);
    return step_done(statement);
}

// When the newest page of `kind` was stored, "" when none
bool archive_get_page_time(const char * kind, char * out, int outSize) {
    sqlite3_stmt * statement = prepare("SELECT max(fetched_at) FROM pages WHERE kind = ?");
    bool           found     = false;

    out[0] = '\0';

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_text(statement, 0) != NULL) {
        snprintf(out, (size_t)outSize, "%s", (const char *)sqlite3_column_text(statement, 0));
        found = true;
    }
    sqlite3_finalize(statement);
    return found;
}

bool archive_get_meta(const char * key, char * out, int outSize) {
    sqlite3_stmt * statement = prepare("SELECT value FROM meta WHERE key = ?");
    bool           found     = false;

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, key, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_text(statement, 0) != NULL) {
        snprintf(out, (size_t)outSize, "%s", (const char *)sqlite3_column_text(statement, 0));
        found = true;
    }
    sqlite3_finalize(statement);
    return found;
}

bool archive_store_page(const char * kind, const char * serial, const char * date, int page, const char * body) {
    sqlite3_stmt * statement = prepare("INSERT OR REPLACE INTO pages (kind, serial, date, page, body) "
                                       "VALUES (?, ?, ?, ?, ?)");

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, serial, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 4, page);
    sqlite3_bind_text(statement, 5, body, -1, SQLITE_TRANSIENT);
    return step_done(statement);
}

// notes §4: a compact single-file copy, safe while the archive is open
bool archive_export(const char * path) {
    sqlite3_stmt * statement;

    unlink(path);
    statement = prepare("VACUUM INTO ?");

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, path, -1, SQLITE_TRANSIENT);
    return step_done(statement);
}

// notes §5: merge another archive into this one; the better-held copy of each day wins
static const char * kMerge[] = {
    "CREATE TEMP TABLE merge_days AS SELECT o.kind, o.serial, o.date FROM other.days o"
    " LEFT JOIN main.days m ON m.kind = o.kind AND m.serial = o.serial AND m.date = o.date"
    " WHERE m.state IS NULL OR (CASE WHEN o.state IN (2, 3) THEN 2 WHEN o.state = 1 THEN 1 ELSE 0 END)"
    "  > (CASE WHEN m.state IN (2, 3) THEN 2 WHEN m.state = 1 THEN 1 ELSE 0 END)",
    "DELETE FROM main.pages WHERE EXISTS (SELECT 1 FROM merge_days d"
    " WHERE d.kind = pages.kind AND d.serial = pages.serial AND d.date = pages.date)",
    "INSERT OR REPLACE INTO main.pages (kind, serial, date, page, fetched_at, body)"
    " SELECT o.kind, o.serial, o.date, o.page, o.fetched_at, o.body FROM other.pages o"
    " JOIN merge_days d ON d.kind = o.kind AND d.serial = o.serial AND d.date = o.date",
    "INSERT OR REPLACE INTO main.days (kind, serial, date, state, pages, updated_at)"
    " SELECT o.kind, o.serial, o.date, o.state, o.pages, o.updated_at FROM other.days o"
    " JOIN merge_days d ON d.kind = o.kind AND d.serial = o.serial AND d.date = o.date",
    // pages with no ledger row (the device list, the Octopus account): the newer copy
    "INSERT OR REPLACE INTO main.pages (kind, serial, date, page, fetched_at, body)"
    " SELECT o.kind, o.serial, o.date, o.page, o.fetched_at, o.body FROM other.pages o"
    " WHERE NOT EXISTS (SELECT 1 FROM other.days d WHERE d.kind = o.kind AND d.serial = o.serial AND d.date = o.date)"
    "  AND NOT EXISTS (SELECT 1 FROM main.pages m WHERE m.kind = o.kind AND m.serial = o.serial AND m.date = o.date"
    "   AND m.page = o.page AND m.fetched_at >= o.fetched_at)",
    "INSERT OR IGNORE INTO main.meta (key, value) SELECT key, value FROM other.meta"
    " WHERE key != 'givenergy_resume_at'",
};

bool archive_merge(const char * path, int * daysTaken) {
    sqlite3_stmt * statement;
    bool           ok = true;

    *daysTaken = 0;
    statement  = prepare("ATTACH DATABASE ? AS other");

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, path, -1, SQLITE_TRANSIENT);

    if (!step_done(statement)) {
        return false;
    }

    if (!exec_sql("SELECT kind, serial, date, page, fetched_at, body FROM other.pages LIMIT 0;"
                  "SELECT kind, serial, date, state, pages, updated_at FROM other.days LIMIT 0;"
                  "SELECT key, value FROM other.meta LIMIT 0;")) {
        report("That file is not a GivEnergyArchiver archive.");
        exec_sql("DETACH DATABASE other;");
        return false;
    }
    exec_sql("DROP TABLE IF EXISTS temp.merge_days; BEGIN;");

    for (size_t i = 0; ok && i < sizeof(kMerge) / sizeof(kMerge[0]); i++) {
        ok = exec_sql(kMerge[i]);

        if (ok && i == 0) {
            sqlite3_stmt * count = prepare("SELECT count(*) FROM temp.merge_days");

            if (count != NULL) {
                *daysTaken = (sqlite3_step(count) == SQLITE_ROW) ? sqlite3_column_int(count, 0) : 0;
                sqlite3_finalize(count);
            }
        }
    }

    exec_sql(ok ? "COMMIT;" : "ROLLBACK;");
    exec_sql("DROP TABLE IF EXISTS temp.merge_days; DETACH DATABASE other;");
    return ok;
}

sqlite3 * archive_db(void) {
    return sDb;
}

long archive_page_int(const char * kind, const char * serial, const char * date, const char * path, long fallback) {
    sqlite3_stmt * statement = prepare("SELECT json_extract(body, ?) FROM pages "
                                       "WHERE kind = ? AND serial = ? AND date = ? AND page = 1");
    long           value     = fallback;

    if (statement == NULL) {
        return fallback;
    }
    sqlite3_bind_text(statement, 1, path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, serial, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 4, date, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_type(statement, 0) != SQLITE_NULL) {
        value = (long)sqlite3_column_int64(statement, 0);
    }
    sqlite3_finalize(statement);
    return value;
}

bool archive_delete_pages(const char * kind, const char * serial, const char * date) {
    sqlite3_stmt * statement = prepare("DELETE FROM pages WHERE kind = ? AND serial = ? AND date = ?");

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, serial, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, date, -1, SQLITE_TRANSIENT);
    return step_done(statement);
}

tDayState archive_day_state(const char * kind, const char * serial, const char * date, int * pagesHeld) {
    sqlite3_stmt * statement = prepare("SELECT state, pages FROM days WHERE kind = ? AND serial = ? AND date = ?");
    tDayState      state     = eDayMissing;

    *pagesHeld = 0;

    if (statement == NULL) {
        return eDayMissing;
    }
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, serial, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, date, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(statement) == SQLITE_ROW) {
        state      = (tDayState)sqlite3_column_int(statement, 0);
        *pagesHeld = sqlite3_column_int(statement, 1);
    }
    sqlite3_finalize(statement);
    return state;
}

bool archive_set_day_state(const char * kind, const char * serial, const char * date, tDayState state, int pagesHeld) {
    sqlite3_stmt * statement = prepare("INSERT OR REPLACE INTO days (kind, serial, date, state, pages) "
                                       "VALUES (?, ?, ?, ?, ?)");

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, serial, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 4, (int)state);
    sqlite3_bind_int(statement, 5, pagesHeld);
    return step_done(statement);
}

// notes §3: the GivEnergy rows keep the bare date they had from the start
static void bind_request_key(sqlite3_stmt * statement, const char * service) {
    bool givenergy = (service == NULL || strcmp(service, GE_SERVICE_GIVENERGY) == 0);

    sqlite3_bind_text(statement, 1, givenergy ? "" : service, -1, SQLITE_TRANSIENT);
}

int archive_requests_today(const char * service) {
    sqlite3_stmt * statement = prepare("SELECT count FROM requests "
                                       "WHERE day = (CASE WHEN ?1 = '' THEN '' ELSE ?1 || ':' END) || date('now')");
    int            count     = 0;

    if (statement == NULL) {
        return 0;
    }
    bind_request_key(statement, service);

    if (sqlite3_step(statement) == SQLITE_ROW) {
        count = sqlite3_column_int(statement, 0);
    }
    sqlite3_finalize(statement);
    return count;
}

bool archive_count_request(const char * service) {
    sqlite3_stmt * statement = prepare("INSERT INTO requests (day, count) "
                                       "VALUES ((CASE WHEN ?1 = '' THEN '' ELSE ?1 || ':' END) || date('now'), 1) "
                                       "ON CONFLICT(day) DO UPDATE SET count = count + 1");

    if (statement == NULL) {
        return false;
    }
    bind_request_key(statement, service);
    return step_done(statement);
}

int archive_json_each(const char * json, const char * path, void (*each)(const char * element, void * context),
                      void * context) {
    sqlite3_stmt * statement = prepare("SELECT value FROM json_each(?, ?)");
    int            count     = 0;

    if (statement == NULL) {
        return 0;
    }
    sqlite3_bind_text(statement, 1, json, -1, SQLITE_STATIC);
    sqlite3_bind_text(statement, 2, path, -1, SQLITE_STATIC);

    while (sqlite3_step(statement) == SQLITE_ROW) {
        const char * element = (const char *)sqlite3_column_text(statement, 0);

        if (element != NULL) {
            each(element, context);
            count++;
        }
    }
    sqlite3_finalize(statement);
    return count;
}

bool archive_json_text(const char * json, const char * path, char * out, int outSize) {   // notes §2
    sqlite3_stmt * statement = prepare("SELECT json_extract(?, ?)");
    bool           found     = false;

    if (statement == NULL) {
        return false;
    }
    sqlite3_bind_text(statement, 1, json, -1, SQLITE_STATIC);
    sqlite3_bind_text(statement, 2, path, -1, SQLITE_STATIC);

    if (sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_type(statement, 0) != SQLITE_NULL) {
        snprintf(out, (size_t)outSize, "%s", (const char *)sqlite3_column_text(statement, 0));
        found = true;
    }
    sqlite3_finalize(statement);
    return found;
}

long archive_json_int(const char * json, const char * path, long fallback) {
    char text[64];

    return archive_json_text(json, path, text, sizeof(text)) ? strtol(text, NULL, 10) : fallback;
}

void archive_summary(const char * kind, const char * serial, tArchiveSummary * summary) {   // serial NULL: all
    sqlite3_stmt * statement = prepare("SELECT state, count(*) FROM days WHERE kind = ?1 AND (?2 IS NULL OR serial = ?2) GROUP BY state");

    memset(summary, 0, sizeof(*summary));

    if (statement == NULL) {
        return;
    }
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, serial, -1, SQLITE_TRANSIENT);

    while (sqlite3_step(statement) == SQLITE_ROW) {
        int state = sqlite3_column_int(statement, 0);

        if (state >= 0 && state <= 3) {
            summary->days[state] = sqlite3_column_int(statement, 1);
        }
    }
    sqlite3_finalize(statement);
    statement = prepare("SELECT min(date), max(date) FROM days WHERE kind = ?1 AND (?2 IS NULL OR serial = ?2) AND state = 2");

    if (statement == NULL) {
        return;
    }
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, serial, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_type(statement, 0) != SQLITE_NULL) {
        snprintf(summary->oldest, sizeof(summary->oldest), "%s", (const char *)sqlite3_column_text(statement, 0));
        snprintf(summary->newest, sizeof(summary->newest), "%s", (const char *)sqlite3_column_text(statement, 1));
    }
    sqlite3_finalize(statement);
}

static int state_rank(int state) {
    return (state == eDayComplete) ? 3 : (state == eDayPartial) ? 2 : (state == eDayEmpty) ? 1 : 0;
}

// notes §6: a row is a day (YYYY-MM-DD) or a whole month (YYYY-MM); with no serial, the best state of any
int archive_day_states(const char * kind, const char * serial, const char * from, const char * to,
                       unsigned char * states, int max) {
    sqlite3_stmt * statement = prepare("SELECT CAST(julianday(CASE WHEN length(date) = 7 THEN date || '-01' ELSE date END)"
                                       " - julianday(?3) AS INTEGER),"
                                       " CASE WHEN length(date) = 7 THEN CAST(julianday(date || '-01', '+1 month')"
                                       " - julianday(date || '-01') AS INTEGER) ELSE 1 END, state FROM days"
                                       " WHERE kind = ?1 AND (?2 IS NULL OR serial = ?2)"
                                       " AND ((length(date) = 10 AND date >= ?3 AND date <= ?4)"
                                       " OR (length(date) = 7 AND date >= substr(?3, 1, 7) AND date <= substr(?4, 1, 7)))");
    sqlite3_stmt * span      = prepare("SELECT CAST(julianday(?2) - julianday(?1) AS INTEGER) + 1");
    int            count     = 0;

    if (statement == NULL || span == NULL) {
        sqlite3_finalize(statement);
        sqlite3_finalize(span);
        return 0;
    }
    sqlite3_bind_text(span, 1, from, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(span, 2, to, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(span) == SQLITE_ROW) {
        count = sqlite3_column_int(span, 0);
    }
    sqlite3_finalize(span);
    count = (count < 0) ? 0 : (count > max) ? max : count;
    memset(states, eDayMissing, (size_t)count);
    sqlite3_bind_text(statement, 1, kind, -1, SQLITE_TRANSIENT);

    if (serial != NULL) {
        sqlite3_bind_text(statement, 2, serial, -1, SQLITE_TRANSIENT);
    }
    sqlite3_bind_text(statement, 3, from, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 4, to, -1, SQLITE_TRANSIENT);

    while (sqlite3_step(statement) == SQLITE_ROW) {
        int first = sqlite3_column_int(statement, 0);
        int days  = sqlite3_column_int(statement, 1);
        int state = sqlite3_column_int(statement, 2);

        for (int index = (first < 0) ? 0 : first; index < first + days && index < count; index++) {
            if (state_rank(state) > state_rank(states[index])) {
                states[index] = (unsigned char)state;
            }
        }
    }
    sqlite3_finalize(statement);
    return count;
}
