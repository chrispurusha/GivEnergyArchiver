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
// Notes: Docs/code-notes/analysis.c.md - "// notes §k" refers there.

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "analysis.h"
#include "archive.h"
#include "report.h"

#define CAR_MIN_KWH          "0.05"  // notes §8: a measured half hour below this is not charging
#define CAR_SLOT_KWH         "2.5"   // notes §5: a half hour of 5 kW or more
#define HOUSE_SLOT_KWH       "0.4"
#define SESSION_GAP_SLOTS    "3"     // notes §5: up to an hour apart is the same session
#define NIGHT_FROM           "23:30" // notes §2: Intelligent Octopus Go's off-peak hours, local time
#define NIGHT_TO             "05:30"

// notes §1: the archive's raw pages, read into half hours in temporary tables
static const char * kBuild[] = {
    "DROP TABLE IF EXISTS temp.an_agree",
    "DROP TABLE IF EXISTS temp.an_rates",
    "DROP TABLE IF EXISTS temp.an_standing",
    "DROP TABLE IF EXISTS temp.an_dn",
    "DROP TABLE IF EXISTS temp.an_oct",
    "DROP TABLE IF EXISTS temp.an_pts",
    "DROP TABLE IF EXISTS temp.an_ge",
    "DROP TABLE IF EXISTS temp.an_flows",
    "DROP TABLE IF EXISTS temp.an_zap",
    "DROP TABLE IF EXISTS temp.an_zapdays",
    "DROP TABLE IF EXISTS temp.an_hh",

    // notes §2: every agreement, import (dir 0) and export (dir 1), in UTC
    "CREATE TEMP TABLE an_agree AS SELECT DISTINCT"
    "  coalesce(json_extract(mp.value, '$.is_export'), 0) AS dir,"
    "  json_extract(a.value, '$.tariff_code') AS tariff,"
    "  coalesce(datetime(json_extract(a.value, '$.valid_from')), '0000-01-01 00:00:00') AS t0,"
    "  coalesce(datetime(json_extract(a.value, '$.valid_to')), '9999-12-31 00:00:00') AS t1"
    " FROM pages pg, json_each(pg.body, '$.properties') pr,"
    "  json_each(pr.value, '$.electricity_meter_points') mp, json_each(mp.value, '$.agreements') a"
    " WHERE pg.kind = 'octopus-account'",

    "CREATE TEMP TABLE an_rates AS SELECT DISTINCT dir, t0, t1, p FROM ("
    "  SELECT g.dir AS dir,"
    "   max(g.t0, coalesce(datetime(json_extract(r.value, '$.valid_from')), '0000-01-01 00:00:00')) AS t0,"
    "   min(g.t1, coalesce(datetime(json_extract(r.value, '$.valid_to')), '9999-12-31 00:00:00')) AS t1,"
    "   json_extract(r.value, '$.value_inc_vat') AS p"
    "  FROM an_agree g JOIN pages pg ON pg.kind = 'octopus-rates' AND pg.serial = g.tariff || '/standard-unit-rates',"
    "   json_each(pg.body, '$.results') r"
    "  WHERE coalesce(json_extract(r.value, '$.payment_method'), 'DIRECT_DEBIT') = 'DIRECT_DEBIT')"
    " WHERE t0 < t1",
    "CREATE INDEX temp.an_rates_t0 ON an_rates (dir, t0)",

    // notes §2: a tariff that publishes only a day and a night rate, night in the off-peak window
    "CREATE TEMP TABLE an_dn AS SELECT DISTINCT t0, t1, night, p FROM ("
    "  SELECT max(g.t0, coalesce(datetime(json_extract(r.value, '$.valid_from')), '0000-01-01 00:00:00')) AS t0,"
    "   min(g.t1, coalesce(datetime(json_extract(r.value, '$.valid_to')), '9999-12-31 00:00:00')) AS t1,"
    "   (pg.serial LIKE '%/night-unit-rates') AS night, json_extract(r.value, '$.value_inc_vat') AS p"
    "  FROM an_agree g JOIN pages pg ON pg.kind = 'octopus-rates'"
    "   AND pg.serial IN (g.tariff || '/day-unit-rates', g.tariff || '/night-unit-rates'),"
    "   json_each(pg.body, '$.results') r"
    "  WHERE g.dir = 0 AND coalesce(json_extract(r.value, '$.payment_method'), 'DIRECT_DEBIT') = 'DIRECT_DEBIT')"
    " WHERE t0 < t1",

    "CREATE TEMP TABLE an_standing AS SELECT DISTINCT t0, t1, p FROM ("
    "  SELECT max(g.t0, coalesce(datetime(json_extract(r.value, '$.valid_from')), '0000-01-01 00:00:00')) AS t0,"
    "   min(g.t1, coalesce(datetime(json_extract(r.value, '$.valid_to')), '9999-12-31 00:00:00')) AS t1,"
    "   json_extract(r.value, '$.value_inc_vat') AS p"
    "  FROM an_agree g JOIN pages pg ON pg.kind = 'octopus-rates' AND pg.serial = g.tariff || '/standing-charges',"
    "   json_each(pg.body, '$.results') r"
    "  WHERE g.dir = 0 AND coalesce(json_extract(r.value, '$.payment_method'), 'DIRECT_DEBIT') = 'DIRECT_DEBIT')"
    " WHERE t0 < t1",

    "CREATE TEMP TABLE an_oct AS SELECT datetime(json_extract(r.value, '$.interval_start')) AS slot,"
    "  max(CASE WHEN pg.kind = 'octopus-import' THEN json_extract(r.value, '$.consumption') END) AS imp,"
    "  max(CASE WHEN pg.kind = 'octopus-export' THEN json_extract(r.value, '$.consumption') END) AS exp"
    " FROM pages pg, json_each(pg.body, '$.results') r"
    " WHERE pg.kind IN ('octopus-import', 'octopus-export') GROUP BY slot",

    // notes §3: the day's running totals, read at the last point of each half hour and differenced
    "CREATE TEMP TABLE an_pts AS SELECT pg.date AS day, datetime(json_extract(d.value, '$.time')) AS t,"
    "  json_extract(d.value, '$.today.solar') AS solar, json_extract(d.value, '$.today.consumption') AS home,"
    "  json_extract(d.value, '$.today.grid.import') AS gi, json_extract(d.value, '$.today.grid.export') AS ge,"
    "  json_extract(d.value, '$.today.battery.charge') AS bc,"
    "  json_extract(d.value, '$.today.battery.discharge') AS bd"
    " FROM pages pg, json_each(pg.body, '$.data') d WHERE pg.kind = 'data-points'",

    "CREATE TEMP TABLE an_ge AS"
    " WITH last AS (SELECT day, datetime((CAST(strftime('%s', t) AS INTEGER) / 1800) * 1800, 'unixepoch') AS slot,"
    "   max(t), solar, home, gi, ge, bc, bd FROM an_pts GROUP BY day, slot),"
    " d AS (SELECT slot,"
    "   solar - lag(solar, 1, 0) OVER w AS solar, solar AS solarRaw,"
    "   home - lag(home, 1, 0) OVER w AS home, home AS homeRaw,"
    "   gi - lag(gi, 1, 0) OVER w AS gi, gi AS giRaw,"
    "   ge - lag(ge, 1, 0) OVER w AS ge, ge AS geRaw,"
    "   bc - lag(bc, 1, 0) OVER w AS bc, bc AS bcRaw,"
    "   bd - lag(bd, 1, 0) OVER w AS bd, bd AS bdRaw"
    "   FROM last WINDOW w AS (PARTITION BY day ORDER BY slot))"
    " SELECT slot,"
    "  sum(CASE WHEN solar < 0 THEN solarRaw ELSE solar END) AS solar,"
    "  sum(CASE WHEN home < 0 THEN homeRaw ELSE home END) AS home,"
    "  sum(CASE WHEN gi < 0 THEN giRaw ELSE gi END) AS gi,"
    "  sum(CASE WHEN ge < 0 THEN geRaw ELSE ge END) AS ge,"
    "  sum(CASE WHEN bc < 0 THEN bcRaw ELSE bc END) AS bc,"
    "  sum(CASE WHEN bd < 0 THEN bdRaw ELSE bd END) AS bd"
    " FROM d GROUP BY slot",

    // notes §3: energy flows, where they exist, fill in half hours the data points do not cover
    "CREATE TEMP TABLE an_flows AS SELECT datetime(json_extract(e.value, '$.start_time'), 'utc') AS slot,"
    "  coalesce(json_extract(e.value, '$.data.\"0\"'), json_extract(e.value, '$.data[0]'), 0) AS f0,"
    "  coalesce(json_extract(e.value, '$.data.\"1\"'), json_extract(e.value, '$.data[1]'), 0) AS f1,"
    "  coalesce(json_extract(e.value, '$.data.\"2\"'), json_extract(e.value, '$.data[2]'), 0) AS f2,"
    "  coalesce(json_extract(e.value, '$.data.\"3\"'), json_extract(e.value, '$.data[3]'), 0) AS f3,"
    "  coalesce(json_extract(e.value, '$.data.\"4\"'), json_extract(e.value, '$.data[4]'), 0) AS f4,"
    "  coalesce(json_extract(e.value, '$.data.\"5\"'), json_extract(e.value, '$.data[5]'), 0) AS f5,"
    "  coalesce(json_extract(e.value, '$.data.\"6\"'), json_extract(e.value, '$.data[6]'), 0) AS f6"
    " FROM pages pg, json_each(pg.body, '$.data') e"
    " WHERE pg.kind = 'energy-flows' AND json_extract(e.value, '$.start_time') IS NOT NULL",

    // notes §8: the zappi's minutes (joules, UTC) into half hours; boosted is from the grid, diverted from the solar
    "CREATE TEMP TABLE an_zapdays AS SELECT DISTINCT date FROM days WHERE kind = 'myenergi-minutes' AND state IN (1, 2)",
    "CREATE TEMP TABLE an_zap AS SELECT"
    "  datetime((CAST(strftime('%s', printf('%04d-%02d-%02d %02d:%02d:00', yr, mon, dom, hr, mi)) AS INTEGER) / 1800)"
    "   * 1800, 'unixepoch') AS slot,"
    "  sum(boost) / 3600000.0 AS boost, sum(divert) / 3600000.0 AS divert"
    " FROM (SELECT json_extract(r.value, '$.yr') AS yr, json_extract(r.value, '$.mon') AS mon,"
    "   json_extract(r.value, '$.dom') AS dom, coalesce(json_extract(r.value, '$.hr'), 0) AS hr,"
    "   coalesce(json_extract(r.value, '$.min'), 0) AS mi,"
    "   coalesce(json_extract(r.value, '$.h1b'), 0) + coalesce(json_extract(r.value, '$.h2b'), 0)"
    "    + coalesce(json_extract(r.value, '$.h3b'), 0) AS boost,"
    "   coalesce(json_extract(r.value, '$.h1d'), 0) + coalesce(json_extract(r.value, '$.h2d'), 0)"
    "    + coalesce(json_extract(r.value, '$.h3d'), 0) AS divert"
    "  FROM pages pg, json_each(pg.body, '$.\"U' || pg.serial || '\"') r WHERE pg.kind = 'myenergi-minutes')"
    " WHERE yr IS NOT NULL GROUP BY slot",

    "CREATE TEMP TABLE an_hh AS"
    " WITH slots AS (SELECT slot FROM an_oct UNION SELECT slot FROM an_ge UNION SELECT slot FROM an_flows"
    "  UNION SELECT slot FROM an_zap),"
    " j AS (SELECT s.slot,"
    "   coalesce(o.imp, g.gi, f.f3 + f.f4) AS imp,"
    "   coalesce(o.exp, g.ge, f.f2 + f.f6, 0) AS exp,"
    "   coalesce(g.home, f.f0 + f.f3 + f.f5) AS home,"
    "   coalesce(g.solar, f.f0 + f.f1 + f.f2) AS solar,"
    "   coalesce((SELECT p FROM an_rates WHERE dir = 0 AND t0 <= s.slot AND t1 > s.slot ORDER BY t0 DESC LIMIT 1),"
    "    (SELECT p FROM an_dn WHERE t0 <= s.slot AND t1 > s.slot AND night = (time(s.slot, 'localtime') >= '"
    NIGHT_FROM "' OR time(s.slot, 'localtime') < '" NIGHT_TO "') ORDER BY t0 DESC LIMIT 1)) AS ri,"
    "   coalesce((SELECT p FROM an_rates WHERE dir = 1 AND t0 <= s.slot AND t1 > s.slot ORDER BY t0 DESC LIMIT 1), 0)"
    "    AS re,"
    "   z.boost AS boost, z.divert AS divert, (date(s.slot) IN (SELECT date FROM an_zapdays)) AS zcover"
    "   FROM slots s LEFT JOIN an_zap z ON z.slot = s.slot LEFT JOIN an_oct o ON o.slot = s.slot LEFT JOIN an_ge g ON g.slot = s.slot"
    "   LEFT JOIN an_flows f ON f.slot = s.slot)"
    " SELECT *, (imp IS NOT NULL AND ri IS NOT NULL) AS metered,"
    "  (imp IS NOT NULL AND ri IS NOT NULL AND home IS NOT NULL AND solar IS NOT NULL) AS model,"
    "  CASE WHEN zcover THEN coalesce(boost, 0) + coalesce(divert, 0)"
    "   WHEN home >= " CAR_SLOT_KWH " THEN home - " HOUSE_SLOT_KWH " ELSE 0 END AS car,"
    "  CASE WHEN zcover THEN coalesce(boost, 0)"
    "   WHEN home >= " CAR_SLOT_KWH " THEN home - " HOUSE_SLOT_KWH " ELSE 0 END AS carGrid,"
    "  CASE WHEN zcover THEN coalesce(divert, 0) ELSE 0 END AS carSolar"
    " FROM j",
};

static const char * kMonths   =
    "SELECT strftime('%Y-%m', slot, 'localtime') AS m,"
    " count(DISTINCT CASE WHEN metered THEN date(slot, 'localtime') END),"
    " CAST(strftime('%d', date(strftime('%Y-%m-01', slot, 'localtime'), '+1 month', '-1 day')) AS INTEGER),"
    " sum(metered), sum(model),"
    " sum(CASE WHEN metered THEN imp END), sum(CASE WHEN metered THEN exp END),"
    " sum(CASE WHEN metered THEN imp * ri - exp * re END),"
    " (SELECT sum((SELECT p FROM an_standing WHERE t0 <= d.noon AND t1 > d.noon ORDER BY t0 DESC LIMIT 1))"
    "   FROM (SELECT DISTINCT datetime(date(h2.slot, 'localtime'), '+12 hours') AS noon FROM an_hh h2"
    "   WHERE h2.metered AND strftime('%Y-%m', h2.slot, 'localtime') = strftime('%Y-%m', h.slot, 'localtime')) d),"
    " sum(CASE WHEN model THEN home END), sum(CASE WHEN model THEN solar END),"
    " sum(car), sum(carGrid * ri),"
    " sum(CASE WHEN model THEN imp * ri - exp * re END),"
    " sum(CASE WHEN model THEN max(home - solar, 0) * ri - max(solar - home, 0) * re END),"
    " sum(CASE WHEN model THEN home * ri END),"
    " count(DISTINCT CASE WHEN home IS NOT NULL OR zcover THEN date(slot, 'localtime') END),"
    " sum(carSolar), count(DISTINCT CASE WHEN zcover THEN date(slot, 'localtime') END)"
    " FROM an_hh h GROUP BY m ORDER BY m";

// notes §5: consecutive charging half hours make a session
static const char * kSessions =
    "WITH c AS (SELECT slot, car, carGrid * ri AS cost, ri, carSolar, zcover,"
    "  CAST(strftime('%s', slot) AS INTEGER) / 1800 AS n FROM an_hh WHERE car > " CAR_MIN_KWH "),"
    " b AS (SELECT *, (n - lag(n, 1, n - 99) OVER (ORDER BY n) > " SESSION_GAP_SLOTS ") AS fresh FROM c),"
    " g AS (SELECT *, sum(fresh) OVER (ORDER BY n) AS grp FROM b)"
    " SELECT strftime('%Y-%m-%d %H:%M', min(slot), 'localtime'),"
    "  strftime('%H:%M', datetime(max(slot), '+30 minutes'), 'localtime'),"
    "  count(*), sum(car), sum(coalesce(cost, 0)), sum(ri IS NOT NULL), sum(carSolar), min(zcover)"
    " FROM g GROUP BY grp ORDER BY min(slot) DESC";

static bool exec_all(sqlite3 * db) {
    for (size_t i = 0; i < sizeof(kBuild) / sizeof(kBuild[0]); i++) {
        char * error = NULL;

        if (sqlite3_exec(db, kBuild[i], NULL, NULL, &error) != SQLITE_OK) {
            report("Analysis failed at step %zu: %s", i, (error != NULL) ? error : "?");
            sqlite3_free(error);
            return false;
        }
    }

    return true;
}

bool analysis_build(tAnalysis * out) {
    sqlite3 *      db = archive_db();
    sqlite3_stmt * statement;

    memset(out, 0, sizeof(*out));

    if (db == NULL || !exec_all(db)) {
        return false;
    }

    if (sqlite3_prepare_v2(db, kMonths, -1, &statement, NULL) != SQLITE_OK) {
        report("Analysis failed: %s", sqlite3_errmsg(db));
        return false;
    }

    while (sqlite3_step(statement) == SQLITE_ROW && out->count < ANALYSIS_MAX_MONTHS) {
        tAnalysisMonth * m     = &out->months[out->count];
        const char *     month = (const char *)sqlite3_column_text(statement, 0);

        if (month == NULL) {
            continue;
        }
        snprintf(m->month, sizeof(m->month), "%s", month);
        m->days            = sqlite3_column_int(statement, 1);
        m->daysInMonth     = sqlite3_column_int(statement, 2);
        m->meteredSlots    = sqlite3_column_int(statement, 3);
        m->modelSlots      = sqlite3_column_int(statement, 4);
        m->importKwh       = sqlite3_column_double(statement, 5);
        m->exportKwh       = sqlite3_column_double(statement, 6);
        m->energyPence     = sqlite3_column_double(statement, 7);
        m->standingPence   = sqlite3_column_double(statement, 8);
        m->homeKwh         = sqlite3_column_double(statement, 9);
        m->solarKwh        = sqlite3_column_double(statement, 10);
        m->carKwh          = sqlite3_column_double(statement, 11);
        m->carPence        = sqlite3_column_double(statement, 12);
        m->paidPence       = sqlite3_column_double(statement, 13);
        m->noBatteryPence  = sqlite3_column_double(statement, 14);
        m->noSystemPence   = sqlite3_column_double(statement, 15);
        m->homeDays        = sqlite3_column_int(statement, 16);
        m->carSolarKwh     = sqlite3_column_double(statement, 17);
        m->carMeasuredDays = sqlite3_column_int(statement, 18);
        out->count++;
    }
    sqlite3_finalize(statement);

    if (sqlite3_prepare_v2(db, kSessions, -1, &statement, NULL) != SQLITE_OK) {
        report("Analysis failed: %s", sqlite3_errmsg(db));
        return false;
    }

    while (sqlite3_step(statement) == SQLITE_ROW && out->sessionCount < ANALYSIS_MAX_SESSIONS) {
        tCarSession * s     = &out->sessions[out->sessionCount++];
        const char *  start = (const char *)sqlite3_column_text(statement, 0);
        const char *  end   = (const char *)sqlite3_column_text(statement, 1);

        snprintf(s->start, sizeof(s->start), "%s", (start != NULL) ? start : "");
        snprintf(s->end, sizeof(s->end), "%s", (end != NULL) ? end : "");
        s->slots       = sqlite3_column_int(statement, 2);
        s->kwh         = sqlite3_column_double(statement, 3);
        s->pence       = sqlite3_column_double(statement, 4);
        s->pricedSlots = sqlite3_column_int(statement, 5);
        s->solarKwh    = sqlite3_column_double(statement, 6);
        s->measured    = sqlite3_column_int(statement, 7) != 0;
    }
    sqlite3_finalize(statement);
    return true;
}

// notes §6
bool analysis_year(const tAnalysis * analysis, const char * currentMonth, tAnalysisYear * year) {
    int last = analysis->count - 1;
    int first;

    memset(year, 0, sizeof(*year));

    while (last >= 0 && strcmp(analysis->months[last].month, currentMonth) >= 0) {
        last--;
    }

    if (last < 0) {
        return false;
    }
    first = (last >= 11) ? last - 11 : 0;
    snprintf(year->from, sizeof(year->from), "%s", analysis->months[first].month);
    snprintf(year->to, sizeof(year->to), "%s", analysis->months[last].month);

    for (int i = first; i <= last; i++) {
        const tAnalysisMonth * m = &analysis->months[i];
        double                 scale;

        year->energyPence    += m->energyPence;
        year->carKwh         += m->carKwh;   // notes §5: as held, not scaled
        year->carPence       += m->carPence;
        year->carDays        += m->homeDays;
        year->standingPence  += m->standingPence;

        if (m->modelSlots < 48) {
            continue;
        }
        scale                 = (m->daysInMonth * 48.0) / m->modelSlots;
        year->monthsModelled++;
        year->modelDays      += m->modelSlots / 48;
        year->paidPence      += m->paidPence * scale;
        year->noBatteryPence += m->noBatteryPence * scale;
        year->noSystemPence  += m->noSystemPence * scale;
    }

    return year->monthsModelled > 0;
}

static bool write_query(sqlite3 * db, const char * path, const char * header, const char * sql) {
    sqlite3_stmt * statement;
    FILE *         file;

    if (sqlite3_prepare_v2(db, sql, -1, &statement, NULL) != SQLITE_OK) {
        report("Export failed: %s", sqlite3_errmsg(db));
        return false;
    }
    file = fopen(path, "w");

    if (file == NULL) {
        sqlite3_finalize(statement);
        report("Could not write %s", path);
        return false;
    }
    fprintf(file, "%s\n", header);

    while (sqlite3_step(statement) == SQLITE_ROW) {
        int columns = sqlite3_column_count(statement);

        for (int c = 0; c < columns; c++) {
            const char * value = (const char *)sqlite3_column_text(statement, c);

            fprintf(file, "%s%s", (c > 0) ? "," : "", (value != NULL) ? value : "");
        }

        fputc('\n', file);
    }
    fclose(file);
    sqlite3_finalize(statement);
    return true;
}

// notes §7
bool analysis_export_csv(const char * folder, char * written, int writtenSize) {
    sqlite3 * db = archive_db();
    char      path[1200];
    tAnalysis scratch;

    if (!analysis_build(&scratch)) {   // makes the temporary tables
        return false;
    }
    snprintf(path, sizeof(path), "%s/half-hours.csv", folder);

    if (!write_query(db, path,
                     "start (local),import kWh,export kWh,home kWh,solar kWh,import p/kWh,export p/kWh,"
                     "battery charge kWh,battery discharge kWh,car kWh (estimate),"
                     "paid p,no battery p,no system p",
                     "SELECT datetime(h.slot, 'localtime'), round(h.imp, 3), round(h.exp, 3), round(h.home, 3),"
                     " round(h.solar, 3), round(h.ri, 3), round(h.re, 3), round(g.bc, 3), round(g.bd, 3), round(h.car, 3),"
                     " round(CASE WHEN h.metered THEN h.imp * h.ri - h.exp * h.re END, 2),"
                     " round(CASE WHEN h.model THEN max(h.home - h.solar, 0) * h.ri - max(h.solar - h.home, 0) * h.re END, 2),"
                     " round(CASE WHEN h.model THEN h.home * h.ri END, 2)"
                     " FROM an_hh h LEFT JOIN an_ge g ON g.slot = h.slot ORDER BY h.slot")) {
        return false;
    }
    snprintf(path, sizeof(path), "%s/months.csv", folder);

    {
        FILE * file = fopen(path, "w");

        if (file == NULL) {
            report("Could not write %s", path);
            return false;
        }
        fprintf(file, "month,days metered,days in month,modelled half hours,import kWh,export kWh,energy cost GBP,"
                "standing charges GBP,home kWh,solar kWh,car kWh (estimate),car cost GBP,paid GBP,"
                "no battery GBP,no system GBP,battery saving GBP,system saving GBP\n");

        for (int i = 0; i < scratch.count; i++) {
            const tAnalysisMonth * m = &scratch.months[i];

            fprintf(file, "%s,%d,%d,%d,%.1f,%.1f,%.2f,%.2f,%.1f,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n", m->month,
                    m->days, m->daysInMonth, m->modelSlots, m->importKwh, m->exportKwh, m->energyPence / 100.0,
                    m->standingPence / 100.0, m->homeKwh, m->solarKwh, m->carKwh, m->carPence / 100.0,
                    m->paidPence / 100.0, m->noBatteryPence / 100.0, m->noSystemPence / 100.0,
                    (m->noBatteryPence - m->paidPence) / 100.0, (m->noSystemPence - m->paidPence) / 100.0);
        }

        fclose(file);
    }
    snprintf(written, writtenSize, "%s", folder);
    return true;
}
