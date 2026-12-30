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

#include <math.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "analysis.h"
#include "archive.h"
#include "fuelFetch.h"
#include "octoFetch.h"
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
    "DROP TABLE IF EXISTS temp.an_gagree",
    "DROP TABLE IF EXISTS temp.an_grates",
    "DROP TABLE IF EXISTS temp.an_gstanding",
    "DROP TABLE IF EXISTS temp.an_base",
    "DROP TABLE IF EXISTS temp.an_ci",
    "DROP TABLE IF EXISTS temp.an_gasraw",
    "DROP TABLE IF EXISTS temp.an_gas",
    "DROP TABLE IF EXISTS temp.an_gasmonth",
    "DROP TABLE IF EXISTS temp.an_gasfill",
    "DROP TABLE IF EXISTS temp.an_case",
    "DROP TABLE IF EXISTS temp.an_gascase",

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
    // notes §3: the highest of each running total in the half hour, not the last (a reset can come before midnight)
    "   max(solar) AS solar, max(home) AS home, max(gi) AS gi, max(ge) AS ge, max(bc) AS bc, max(bd) AS bd"
    "   FROM an_pts GROUP BY day, slot),"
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
    "  FROM pages pg, json_each(pg.body, '$.\"U' || pg.serial || '\"') r WHERE pg.kind = 'myenergi-minutes'"
    // notes §19: most minutes have no charging, and reading every field of them took longest of all
    "   AND (instr(r.value, '\"h1') OR instr(r.value, '\"h2') OR instr(r.value, '\"h3')))"
    " WHERE yr IS NOT NULL GROUP BY slot",

    "CREATE TEMP TABLE an_hh AS"
    " WITH slots AS (SELECT slot FROM an_oct UNION SELECT slot FROM an_ge UNION SELECT slot FROM an_flows"
    "  UNION SELECT slot FROM an_zap),"
    " j AS (SELECT s.slot,"
    "   coalesce(o.imp, g.gi, f.f3 + f.f4) AS imp, (o.imp IS NOT NULL) AS fromMeter,"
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
    "  CASE WHEN zcover THEN zc WHEN home >= " CAR_SLOT_KWH " THEN home - " HOUSE_SLOT_KWH " ELSE 0 END AS car,"
    "  CASE WHEN zcover THEN zc - zsolar"
    "   WHEN home >= " CAR_SLOT_KWH " THEN home - " HOUSE_SLOT_KWH " ELSE 0 END AS carGrid,"
    "  CASE WHEN zcover THEN zsolar ELSE 0 END AS carSolar"
    // notes §8: the car's solar is what the solar had left after the rest of the house, as GivEnergy saw it
    " FROM (SELECT *, CASE WHEN solar IS NULL OR home IS NULL THEN 0"
    "   ELSE min(zc, max(solar - max(home - zc, 0), 0)) END AS zsolar"
    "  FROM (SELECT *, coalesce(boost, 0) + coalesce(divert, 0) AS zc FROM j))",

    // notes §11: the case study - gas, the baseline tariff and the grid's carbon intensity
    "CREATE TEMP TABLE an_gagree AS SELECT DISTINCT json_extract(a.value, '$.tariff_code') AS tariff,"
    "  coalesce(datetime(json_extract(a.value, '$.valid_from')), '0000-01-01 00:00:00') AS t0,"
    "  coalesce(datetime(json_extract(a.value, '$.valid_to')), '9999-12-31 00:00:00') AS t1"
    " FROM pages pg, json_each(pg.body, '$.properties') pr,"
    "  json_each(pr.value, '$.gas_meter_points') mp, json_each(mp.value, '$.agreements') a"
    " WHERE pg.kind = 'octopus-account'",

    "CREATE TEMP TABLE an_grates AS SELECT DISTINCT standing, t0, t1, p FROM ("
    "  SELECT (pg.serial LIKE '%/standing-charges') AS standing,"
    "   max(g.t0, coalesce(datetime(json_extract(r.value, '$.valid_from')), '0000-01-01 00:00:00')) AS t0,"
    "   min(g.t1, coalesce(datetime(json_extract(r.value, '$.valid_to')), '9999-12-31 00:00:00')) AS t1,"
    "   json_extract(r.value, '$.value_inc_vat') AS p"
    "  FROM an_gagree g JOIN pages pg ON pg.kind = 'octopus-rates'"
    "   AND pg.serial IN (g.tariff || '/standard-unit-rates', g.tariff || '/standing-charges'),"
    "   json_each(pg.body, '$.results') r"
    "  WHERE coalesce(json_extract(r.value, '$.payment_method'), 'DIRECT_DEBIT') = 'DIRECT_DEBIT')"
    " WHERE t0 < t1",

    "CREATE TEMP TABLE an_base AS SELECT DISTINCT substr(pg.serial, 1, 1) AS fuel,"
    "  (pg.serial LIKE '%/standing-charges') AS standing,"
    "  coalesce(datetime(json_extract(r.value, '$.valid_from')), '0000-01-01 00:00:00') AS t0,"
    "  coalesce(datetime(json_extract(r.value, '$.valid_to')), '9999-12-31 00:00:00') AS t1,"
    "  json_extract(r.value, '$.value_inc_vat') AS p"
    " FROM pages pg, json_each(pg.body, '$.results') r WHERE pg.kind = 'octopus-baseline'"
    "  AND coalesce(json_extract(r.value, '$.payment_method'), 'DIRECT_DEBIT') = 'DIRECT_DEBIT'",

    "CREATE TEMP TABLE an_ci AS SELECT datetime(json_extract(d.value, '$.from')) AS slot,"
    "  avg(json_extract(d.value, '$.intensity.forecast')) AS g"
    " FROM pages pg, json_each(pg.body, '$.data.data') d WHERE pg.kind = 'carbon-intensity' GROUP BY slot",
    "CREATE INDEX temp.an_ci_slot ON an_ci (slot)",

    "CREATE TEMP TABLE an_gasraw AS SELECT datetime(json_extract(r.value, '$.interval_start')) AS slot,"
    "  max(json_extract(r.value, '$.consumption')) AS raw"
    " FROM pages pg, json_each(pg.body, '$.results') r WHERE pg.kind = 'octopus-gas' GROUP BY slot",

    "CREATE TEMP TABLE an_case AS SELECT h.slot AS slot, h.imp AS imp, h.exp AS exp, h.home AS home, h.solar AS solar,"
    "  h.ri AS ri, h.re AS re, h.car AS car, h.carGrid AS carGrid, h.carSolar AS carSolar,"
    "  max(h.home - h.car, 0) AS house,"
    "  (SELECT p FROM an_base WHERE fuel = 'E' AND standing = 0 AND t0 <= h.slot AND t1 > h.slot"
    "   ORDER BY t0 DESC LIMIT 1) AS rb,"
    "  coalesce(c.g, (SELECT avg(g) FROM an_ci)) AS ci, (c.g IS NOT NULL) AS cik"
    " FROM an_hh h LEFT JOIN an_ci c ON c.slot = h.slot WHERE h.model",
};

// notes §10: m3 or kWh, from the year's total against the meter point's annual quantity (in kWh)
#define GAS_M3_TO_KWH    (1.02264 * 39.5 / 3.6)

static const char * kGasCheck =
    "SELECT (SELECT sum(raw) * 17520.0 / count(*) FROM an_gasraw"
    "   WHERE slot >= (SELECT datetime(max(slot), '-365 days') FROM an_gasraw)),"
    " (SELECT max(json_extract(mp.value, '$.consumption_standard')) FROM pages pg,"
    "   json_each(pg.body, '$.properties') pr, json_each(pr.value, '$.gas_meter_points') mp"
    "   WHERE pg.kind = 'octopus-account')";

// notes §18: a month with no half hours takes its reading or bill, burnt through the day as the same month of other years
static const char * kGasFill  =
    "DROP TABLE IF EXISTS temp.an_gasheld;"
    "DROP TABLE IF EXISTS temp.an_gasprof;"
    "CREATE TEMP TABLE an_gasheld AS SELECT strftime('%Y-%m', slot, 'localtime') AS m, count(*) AS n"
    " FROM an_gasraw GROUP BY m;"
    "CREATE TEMP TABLE an_gasprof (at TEXT PRIMARY KEY, w REAL);"
    "INSERT INTO an_gasprof SELECT strftime('%m %H:%M', slot, 'localtime') AS at, avg(raw) FROM an_gasraw GROUP BY at;"
    // part of a day's profile would put all the gas in it: burn evenly instead
    "DELETE FROM an_gasprof WHERE substr(at, 1, 2) IN"
    " (SELECT substr(at, 1, 2) FROM an_gasprof GROUP BY 1 HAVING count(*) < 48 OR sum(w) <= 0);"
    "CREATE TEMP TABLE an_gasfill AS"
    " WITH s AS MATERIALIZED (SELECT slot, strftime('%Y-%m', slot, 'localtime') AS m,"
    "   strftime('%m %H:%M', slot, 'localtime') AS at FROM an_hh),"
    " w AS (SELECT s.slot, s.m, n.kwh, coalesce(p.w, 1.0) AS w FROM s JOIN an_gasmonth n ON n.m = s.m"
    "   LEFT JOIN an_gasprof p ON p.at = s.at"
    "   WHERE s.m NOT IN (SELECT m FROM an_gasheld WHERE n >= 48))"
    " SELECT slot, kwh * w / sum(w) OVER (PARTITION BY m) AS kwh FROM w;";

static const char * kGasBuild =
    "CREATE TEMP TABLE an_gascase AS SELECT g.slot AS slot, g.kwh AS kwh, g.filled AS filled,"
    "  (SELECT p FROM an_grates WHERE standing = 0 AND t0 <= g.slot AND t1 > g.slot ORDER BY t0 DESC LIMIT 1) AS rg,"
    "  (SELECT p FROM an_base WHERE fuel = 'G' AND standing = 0 AND t0 <= g.slot AND t1 > g.slot"
    "   ORDER BY t0 DESC LIMIT 1) AS gb,"
    "  (SELECT p FROM an_base WHERE fuel = 'E' AND standing = 0 AND t0 <= g.slot AND t1 > g.slot"
    "   ORDER BY t0 DESC LIMIT 1) AS eb,"
    "  h.ri AS ri, coalesce(c.g, (SELECT avg(g) FROM an_ci)) AS ci"
    " FROM (SELECT slot, raw * %f AS kwh, 0 AS filled FROM an_gasraw UNION ALL SELECT slot, kwh, 1 FROM an_gasfill) g"
    " LEFT JOIN an_hh h ON h.slot = g.slot LEFT JOIN an_ci c ON c.slot = g.slot";

static const char * kCase     =
    "WITH e AS (SELECT strftime('%Y-%m', slot, 'localtime') AS m, count(*) AS n, sum(home) AS home, sum(house) AS house,"
    "  sum(solar) AS solar, sum(imp) AS imp, sum(exp) AS exp, sum(car) AS car, sum(carGrid) AS carGrid,"
    "  sum(carSolar) AS carSolar, sum(max(house - solar, 0)) AS soloImp, sum(max(solar - house, 0)) AS soloExp,"
    "  sum(house * rb) AS baseP, sum(max(house - solar, 0) * rb - max(solar - house, 0) * re) AS soloP,"
    "  sum(imp * ri - exp * re - carGrid * ri - carSolar * re) AS housePaidP, sum(imp * ri - exp * re) AS paidP,"
    "  sum(exp * re) AS exportP, sum(house * ri) AS houseTariffP, sum(exp * ci) AS expG, sum(carGrid * ci) AS carGridG,"
    "  sum(carGrid * ri) AS carGridP, sum(carSolar * re) AS carSolarP,"
    "  sum(house * ci) AS houseG, sum((max(house - solar, 0) - max(solar - house, 0)) * ci) AS soloG,"
    "  sum((imp - carGrid - exp - carSolar) * ci) AS housePaidG, sum(car * ci) AS carG, sum((imp - exp) * ci) AS netG,"
    "  sum(CASE WHEN cik THEN ci END) AS ciSum, sum(cik) AS ciN"
    "  FROM an_case GROUP BY m),"
    " g AS (SELECT strftime('%Y-%m', slot, 'localtime') AS m, count(*) AS n, sum(kwh) AS kwh, sum(kwh * rg) AS p,"
    "  sum(kwh * gb) AS baseP, sum(kwh * eb) AS elecBaseP, sum(kwh * coalesce(ri, eb)) AS elecP, sum(kwh * ci) AS ciG,"
    "  max(filled) AS filled"
    "  FROM an_gascase GROUP BY m),"
    " ms AS (SELECT m FROM e UNION SELECT m FROM g)"
    " SELECT ms.m, CAST(strftime('%d', date(ms.m || '-01', '+1 month', '-1 day')) AS INTEGER),"
    "  e.n, e.home, e.house, e.solar, e.imp, e.exp, e.car, e.carGrid, e.carSolar, e.soloImp, e.soloExp,"
    "  e.baseP, e.soloP, e.housePaidP, e.paidP, e.exportP, e.carGridP, e.carSolarP,"
    "  e.houseG, e.soloG, e.housePaidG, e.carG, e.netG, e.ciSum, e.ciN,"
    "  g.n, g.kwh, g.p, g.baseP, g.elecBaseP, g.elecP, g.ciG, e.houseTariffP, e.expG, e.carGridG, g.filled"
    " FROM ms LEFT JOIN e ON e.m = ms.m LEFT JOIN g ON g.m = ms.m ORDER BY ms.m";

// notes §11, §17: standing charges for each day of a case year, from ?1 to before ?2
static const char * kCaseYear =
    "WITH RECURSIVE d(day) AS (SELECT date('now', 'localtime', 'start of month', ?1)"
    "  UNION ALL SELECT date(day, '+1 day') FROM d WHERE date(day, '+1 day') < date('now', 'localtime', 'start of month', ?2)),"
    " n AS (SELECT day, datetime(day, '+12 hours') AS noon FROM d)"
    " SELECT strftime('%Y-%m', min(day)), strftime('%Y-%m', max(day)), count(*),"
    "  sum((SELECT p FROM an_base WHERE fuel = 'E' AND standing = 1 AND t0 <= noon AND t1 > noon ORDER BY t0 DESC LIMIT 1)),"
    "  sum((SELECT p FROM an_base WHERE fuel = 'G' AND standing = 1 AND t0 <= noon AND t1 > noon ORDER BY t0 DESC LIMIT 1)),"
    "  sum((SELECT p FROM an_standing WHERE t0 <= noon AND t1 > noon ORDER BY t0 DESC LIMIT 1)),"
    "  sum((SELECT p FROM an_grates WHERE standing = 1 AND t0 <= noon AND t1 > noon ORDER BY t0 DESC LIMIT 1))"
    " FROM n";

static const char * kMonths   =
    "WITH dd AS (SELECT DISTINCT date(slot, 'localtime') AS day FROM an_hh WHERE metered),"
    " st AS MATERIALIZED (SELECT substr(day, 1, 7) AS sm, sum((SELECT p FROM an_standing"
    "   WHERE t0 <= datetime(day, '+12 hours') AND t1 > datetime(day, '+12 hours') ORDER BY t0 DESC LIMIT 1)) AS p"
    "   FROM dd GROUP BY sm)"
    " SELECT strftime('%Y-%m', slot, 'localtime') AS m,"
    " count(DISTINCT CASE WHEN metered THEN date(slot, 'localtime') END),"
    " CAST(strftime('%d', date(strftime('%Y-%m-01', slot, 'localtime'), '+1 month', '-1 day')) AS INTEGER),"
    " sum(metered), sum(model),"
    " sum(CASE WHEN metered THEN imp END), sum(CASE WHEN metered THEN exp END),"
    " sum(CASE WHEN metered THEN imp * ri - exp * re END),"
    " (SELECT p FROM st WHERE sm = strftime('%Y-%m', h.slot, 'localtime')),"
    " sum(CASE WHEN model THEN home END), sum(CASE WHEN model THEN solar END),"
    " sum(car), sum(carGrid * ri),"
    " sum(CASE WHEN model THEN imp * ri - exp * re END),"
    " sum(CASE WHEN model THEN max(home - solar, 0) * ri - max(solar - home, 0) * re END),"
    " sum(CASE WHEN model THEN home * ri END),"
    " count(DISTINCT CASE WHEN home IS NOT NULL OR zcover THEN date(slot, 'localtime') END),"
    " sum(carSolar), count(DISTINCT CASE WHEN zcover THEN date(slot, 'localtime') END), sum(fromMeter)"
    " FROM an_hh h GROUP BY m ORDER BY m";

// notes §12: GivEnergy's grid import against the meter's, where both have the half hour
static const char * kCheck    =
    "WITH d AS (SELECT date(o.slot, 'localtime') AS day, count(*) AS n, sum(o.imp) AS mi, sum(g.gi) AS gi"
    "  FROM an_oct o JOIN an_ge g ON g.slot = o.slot WHERE o.imp IS NOT NULL AND g.gi IS NOT NULL GROUP BY day)"
    " SELECT substr(day, 1, 7), sum(n), sum(mi), sum(gi),"
    "  max(CASE WHEN n = 48 AND mi >= 1.0 THEN abs(gi - mi) / mi END) FROM d GROUP BY 1";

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

static bool         sTables; // notes §19: the temporary tables are those of the last analysis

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

static double column(sqlite3_stmt * statement, int c) {
    return sqlite3_column_double(statement, c);
}

// notes §10, §11
static int days_in(const char * month) {
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int              y       = atoi(month);
    int              m       = atoi(month + 5);

    if (m < 1 || m > 12) {
        return 30;
    }
    return (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) ? 29 : kDays[m - 1];
}

static bool run_sql(sqlite3 * db, const char * sql, const char * what) {
    char * error = NULL;

    if (sqlite3_exec(db, sql, NULL, NULL, &error) != SQLITE_OK) {
        report("Analysis failed at %s: %s", what, (error != NULL) ? error : "?");
        sqlite3_free(error);
        return false;
    }
    return true;
}

// notes §18: the months' gas from the meter's readings, and from the bills where those do not span the month
static bool build_gas_months(sqlite3 * db) {
    static tRegisterHistory history;
    sqlite3_stmt *          statement = NULL;
    bool                    held      = false;
    int                     source    = 0;
    int                     i         = 0;

    if (  !run_sql(db, "CREATE TEMP TABLE an_gasmonth (m TEXT PRIMARY KEY, kwh REAL)", "the gas readings")
       || sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO an_gasmonth VALUES (?1, ?2)", -1, &statement, NULL) != SQLITE_OK) {
        return false;
    }

    for (source = 0; source < 2; source++) {
        held = (source == 0) ? octo_register_history(&history) : octo_bill_history(&history);

        for (i = 0; held && i < history.count; i++) {
            const tRegisterMonth * month = &history.months[i];
            int                    days  = days_in(month->month);

            if (month->days[OCTO_REG_GAS] < days - 1) {
                continue;
            }
            sqlite3_bind_text(statement, 1, month->month, -1, SQLITE_TRANSIENT);
            sqlite3_bind_double(statement, 2, month->kwh[OCTO_REG_GAS] * days / month->days[OCTO_REG_GAS]);
            sqlite3_step(statement);
            sqlite3_reset(statement);
        }
    }

    sqlite3_finalize(statement);
    return run_sql(db, kGasFill, "the gas by month");
}

// notes §17: every one of the twelve months modelled, with a baseline to compare it with
static bool whole_year(const tAnalysis * analysis, const tCaseYear * year) {
    int whole = 0;
    int i     = 0;

    for (i = 0; i < analysis->caseCount; i++) {
        const tCaseMonth * c = &analysis->caseMonths[i];

        if (  strcmp(c->month, year->from) >= 0 && strcmp(c->month, year->to) <= 0 && c->modelSlots >= 48
           && c->baseElecPence > 0.0) {
            whole++;
        }
    }

    return whole == 12;
}

// notes §17: the last twelve complete months, then each twelve before them that is whole
static bool build_years(sqlite3 * db, tAnalysis * out) {
    sqlite3_stmt * statement = NULL;
    char           from[16]  = "";
    char           to[16]    = "";
    int            i         = 0;

    if (sqlite3_prepare_v2(db, kCaseYear, -1, &statement, NULL) != SQLITE_OK) {
        report("Analysis failed: %s", sqlite3_errmsg(db));
        return false;
    }

    for (i = 0; i < ANALYSIS_MAX_YEARS; i++) {
        tCaseYear * y = &out->years[i];

        snprintf(from, sizeof(from), "-%d months", 12 * (i + 1));
        snprintf(to, sizeof(to), "-%d months", 12 * i);
        sqlite3_bind_text(statement, 1, from, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(statement, 2, to, -1, SQLITE_TRANSIENT);

        if (sqlite3_step(statement) != SQLITE_ROW || sqlite3_column_text(statement, 0) == NULL) {
            break;
        }
        snprintf(y->from, sizeof(y->from), "%s", (const char *)sqlite3_column_text(statement, 0));
        snprintf(y->to, sizeof(y->to), "%s", (const char *)sqlite3_column_text(statement, 1));
        y->days        = sqlite3_column_int(statement, 2);
        y->baseElec    = column(statement, 3);
        y->baseGas     = column(statement, 4);
        y->elec        = column(statement, 5);
        y->gas         = column(statement, 6);
        sqlite3_reset(statement);

        if (i > 0 && !whole_year(out, y)) {
            memset(y, 0, sizeof(*y));
            break;
        }
        out->yearCount = i + 1;
    }

    sqlite3_finalize(statement);
    return true;
}

bool analysis_period(const tAnalysis * analysis, int year, tCasePeriod * period) {
    int first = (year == ANALYSIS_ALL_YEARS) ? 0 : year;
    int last  = (year == ANALYSIS_ALL_YEARS) ? analysis->yearCount - 1 : year;
    int i     = 0;

    memset(period, 0, sizeof(*period));

    if (first < 0 || last < first || last >= analysis->yearCount) {
        return false;
    }
    period->years = last - first + 1;
    snprintf(period->sum.from, sizeof(period->sum.from), "%s", analysis->years[last].from);
    snprintf(period->sum.to, sizeof(period->sum.to), "%s", analysis->years[first].to);

    for (i = first; i <= last; i++) {
        const tCaseYear * y = &analysis->years[i];

        period->sum.days     += y->days;
        period->sum.baseElec += y->baseElec / period->years;
        period->sum.baseGas  += y->baseGas / period->years;
        period->sum.elec     += y->elec / period->years;
        period->sum.gas      += y->gas / period->years;
    }

    return true;
}

bool analysis_in_period(const tCasePeriod * period, const char * month) {
    return strcmp(month, period->sum.from) >= 0 && strcmp(month, period->sum.to) <= 0;
}

static bool build_case(sqlite3 * db, tAnalysis * out) {
    sqlite3_stmt * statement;
    double         gasYear = 0.0;
    double         aq      = 0.0;
    double         factor  = 1.0;
    char *         sql;
    char *         error   = NULL;

    if (sqlite3_prepare_v2(db, kGasCheck, -1, &statement, NULL) == SQLITE_OK && sqlite3_step(statement) == SQLITE_ROW) {
        gasYear = column(statement, 0);
        aq      = column(statement, 1);
    }
    sqlite3_finalize(statement);

    if (gasYear > 0.0) {
        factor = (aq > 0.0) ? ((fabs(gasYear * GAS_M3_TO_KWH - aq) < fabs(gasYear - aq)) ? GAS_M3_TO_KWH : 1.0)
                 : ((gasYear < 3000.0) ? GAS_M3_TO_KWH : 1.0);
    }
    out->gasFactor = factor;

    if (!build_gas_months(db)) {
        return false;
    }
    sql            = sqlite3_mprintf(kGasBuild, factor);

    if (sqlite3_exec(db, sql, NULL, NULL, &error) != SQLITE_OK) {
        report("Analysis failed at the gas: %s", (error != NULL) ? error : "?");
        sqlite3_free(error);
        sqlite3_free(sql);
        return false;
    }
    sqlite3_free(sql);

    if (sqlite3_prepare_v2(db, kCase, -1, &statement, NULL) != SQLITE_OK) {
        report("Analysis failed: %s", sqlite3_errmsg(db));
        return false;
    }

    while (sqlite3_step(statement) == SQLITE_ROW && out->caseCount < ANALYSIS_MAX_MONTHS) {
        tCaseMonth * c     = &out->caseMonths[out->caseCount];
        const char * month = (const char *)sqlite3_column_text(statement, 0);
        int          k     = 2;

        if (month == NULL) {
            continue;
        }
        snprintf(c->month, sizeof(c->month), "%s", month);
        c->daysInMonth      = sqlite3_column_int(statement, 1);
        c->modelSlots       = sqlite3_column_int(statement, k++);
        c->homeKwh          = column(statement, k++);
        c->houseKwh         = column(statement, k++);
        c->solarKwh         = column(statement, k++);
        c->importKwh        = column(statement, k++);
        c->exportKwh        = column(statement, k++);
        c->carKwh           = column(statement, k++);
        c->carGridKwh       = column(statement, k++);
        c->carSolarKwh      = column(statement, k++);
        c->soloImportKwh    = column(statement, k++);
        c->soloExportKwh    = column(statement, k++);
        c->baseElecPence    = column(statement, k++);
        c->soloPence        = column(statement, k++);
        c->housePaidPence   = column(statement, k++);
        c->paidPence        = column(statement, k++);
        c->exportPence      = column(statement, k++);
        c->carGridPence     = column(statement, k++);
        c->carSolarPence    = column(statement, k++);
        c->houseGrams       = column(statement, k++);
        c->soloGrams        = column(statement, k++);
        c->housePaidGrams   = column(statement, k++);
        c->carGrams         = column(statement, k++);
        c->netGrams         = column(statement, k++);
        c->intensitySum     = column(statement, k++);
        c->intensitySlots   = sqlite3_column_int(statement, k++);
        c->gasSlots         = sqlite3_column_int(statement, k++);
        c->gasKwh           = column(statement, k++);
        c->gasPence         = column(statement, k++);
        c->gasBasePence     = column(statement, k++);
        c->gasElecBasePence = column(statement, k++);
        c->gasElecPence     = column(statement, k++);
        c->gasGrams         = column(statement, k++);
        c->houseTariffPence = column(statement, k++);
        c->exportGrams      = column(statement, k++);
        c->carGridGrams     = column(statement, k++);
        c->gasFromMonthly   = sqlite3_column_int(statement, k++) != 0;
        out->caseCount++;
    }
    sqlite3_finalize(statement);

    return build_years(db, out);
}

// notes §13: the meters' monthly readings join the months, adding any month the half hours do not reach
// notes §15: each month's mean UK petrol price, for the EV's comparison
static void add_petrol(tAnalysis * out) {
    static char   months[ANALYSIS_MAX_MONTHS * 4][8];
    static double pence[ANALYSIS_MAX_MONTHS * 4];
    int           count = fuel_months(months, pence, ANALYSIS_MAX_MONTHS * 4);

    for (int i = 0; i < out->count; i++) {
        for (int f = 0; f < count; f++) {
            if (strcmp(months[f], out->months[i].month) == 0) {
                out->months[i].petrolPence = pence[f];
                break;
            }
        }
    }
}

static void merge_registers(tAnalysis * out) {
    static tRegisterHistory history;

    for (int i = 0; i < out->count; i++) {
        for (int c = 0; c < out->caseCount; c++) {
            if (strcmp(out->caseMonths[c].month, out->months[i].month) == 0 && !out->caseMonths[c].gasFromMonthly) {
                out->months[i].gasSlots = out->caseMonths[c].gasSlots;
                out->months[i].gasKwh   = out->caseMonths[c].gasKwh;
                break;
            }
        }
    }

    for (int source = 0; source < 2; source++) {   // the readings, then the bills (notes §14)
        if (!((source == 0) ? octo_register_history(&history) : octo_bill_history(&history))) {
            continue;
        }

        for (int r = 0; r < history.count; r++) {
            const tRegisterMonth * reg = &history.months[r];
            int                    i   = 0;

            while (i < out->count && strcmp(out->months[i].month, reg->month) < 0) {
                i++;
            }

            if (i >= out->count || strcmp(out->months[i].month, reg->month) != 0) {
                if (out->count >= ANALYSIS_MAX_MONTHS) {
                    continue;
                }
                memmove(&out->months[i + 1], &out->months[i], (size_t)(out->count - i) * sizeof(out->months[0]));
                memset(&out->months[i], 0, sizeof(out->months[0]));
                snprintf(out->months[i].month, sizeof(out->months[i].month), "%s", reg->month);
                out->months[i].daysInMonth = days_in(reg->month);
                out->count++;
            }

            for (int k = 0; k < 3; k++) {
                if (source == 0) {
                    out->months[i].regKwh[k]  = reg->kwh[k];
                    out->months[i].regDays[k] = reg->days[k];
                } else {
                    out->months[i].billKwh[k]        = reg->kwh[k];
                    out->months[i].billDays[k]       = reg->days[k];
                    out->months[i].publicChargePence = reg->publicPence;   // notes §16
                }
            }
        }
    }
}

bool analysis_build(tAnalysis * out) {
    sqlite3 *      db = archive_db();
    sqlite3_stmt * statement;

    memset(out, 0, sizeof(*out));
    sTables = false;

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
        m->meterSlots      = sqlite3_column_int(statement, 19);
        out->count++;
    }
    sqlite3_finalize(statement);

    if (sqlite3_prepare_v2(db, kCheck, -1, &statement, NULL) == SQLITE_OK) {
        while (sqlite3_step(statement) == SQLITE_ROW) {
            const char * month = (const char *)sqlite3_column_text(statement, 0);

            for (int i = 0; month != NULL && i < out->count; i++) {
                if (strcmp(out->months[i].month, month) == 0) {
                    out->months[i].checkSlots    = sqlite3_column_int(statement, 1);
                    out->months[i].checkMeterKwh = sqlite3_column_double(statement, 2);
                    out->months[i].checkGeKwh    = sqlite3_column_double(statement, 3);
                    out->months[i].checkWorstDay = sqlite3_column_double(statement, 4);
                    break;
                }
            }
        }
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

    if (!build_case(db, out)) {
        return false;
    }
    merge_registers(out);
    add_petrol(out);
    sTables = true;
    return true;
}

// notes §6, §17
bool analysis_year(const tAnalysis * analysis, int which, tAnalysisYear * year) {
    tCasePeriod period;
    double      share = 1.0;   // a year's part of the period
    double      scale = 0.0;
    int         i     = 0;

    memset(year, 0, sizeof(*year));

    if (!analysis_period(analysis, which, &period)) {
        return false;
    }
    share       = 1.0 / period.years;
    year->years = period.years;
    snprintf(year->from, sizeof(year->from), "%s", period.sum.from);
    snprintf(year->to, sizeof(year->to), "%s", period.sum.to);

    for (i = 0; i < analysis->count; i++) {
        const tAnalysisMonth * m = &analysis->months[i];

        if (!analysis_in_period(&period, m->month)) {
            continue;
        }
        year->energyPence    += m->energyPence * share;
        year->carKwh         += m->carKwh * share;   // notes §5: as held, not scaled
        year->carPence       += m->carPence * share;
        year->carDays        += m->homeDays;
        year->standingPence  += m->standingPence * share;
        year->gridEstimated  += (m->meteredSlots > 0 && m->meterSlots == 0) ? 1 : 0;

        if (m->modelSlots < 48) {
            continue;
        }
        scale                 = (m->daysInMonth * 48.0) / m->modelSlots * share;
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

// notes §7, §19: from the last analysis, made now only if there is none
bool analysis_export_csv(tAnalysis * analysis, const char * folder, char * written, int writtenSize) {
    sqlite3 * db = archive_db();
    char      path[1200];

    if (!sTables && !analysis_build(analysis)) {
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
                "no battery GBP,no system GBP,battery saving GBP,system saving GBP,"
                "GivEnergy vs meter half hours,meter import kWh,GivEnergy import kWh,worst day difference,"
                "gas half hours,gas kWh,readings import kWh,readings export kWh,readings gas kWh,readings import days,"
                "readings export days,readings gas days,billed import kWh,billed export kWh,billed gas kWh,"
                "billed import days,billed export days,billed gas days\n");

        for (int i = 0; i < analysis->count; i++) {
            const tAnalysisMonth * m = &analysis->months[i];

            fprintf(file, "%s,%d,%d,%d,%.1f,%.1f,%.2f,%.2f,%.1f,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%.1f,%.1f,%.3f,"
                    "%d,%.1f,%.1f,%.1f,%.1f,%d,%d,%d,%.1f,%.1f,%.1f,%d,%d,%d\n", m->month,
                    m->days, m->daysInMonth, m->modelSlots, m->importKwh, m->exportKwh, m->energyPence / 100.0,
                    m->standingPence / 100.0, m->homeKwh, m->solarKwh, m->carKwh, m->carPence / 100.0,
                    m->paidPence / 100.0, m->noBatteryPence / 100.0, m->noSystemPence / 100.0,
                    (m->noBatteryPence - m->paidPence) / 100.0, (m->noSystemPence - m->paidPence) / 100.0,
                    m->checkSlots, m->checkMeterKwh, m->checkGeKwh, m->checkWorstDay, m->gasSlots, m->gasKwh,
                    m->regKwh[0], m->regKwh[1], m->regKwh[2], m->regDays[0], m->regDays[1], m->regDays[2],
                    m->billKwh[0], m->billKwh[1], m->billKwh[2], m->billDays[0], m->billDays[1], m->billDays[2]);
        }

        fclose(file);
    }
    snprintf(written, writtenSize, "%s", folder);
    return true;
}
