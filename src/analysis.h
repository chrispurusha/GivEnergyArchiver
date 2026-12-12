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

#ifndef __ANALYSIS_H__
#define __ANALYSIS_H__

#include <stdbool.h>

#define ANALYSIS_MAX_MONTHS      (120)
#define ANALYSIS_MAX_SESSIONS    (400)

// One calendar month (local time). Money in pence, VAT included; energy in kWh.
typedef struct {
    char   month[8];          // YYYY-MM
    int    days;              // days in the month with any metered half hour
    int    daysInMonth;
    int    meteredSlots;      // half hours with an import reading and an import rate
    int    modelSlots;        // ... and the house's use and solar from GivEnergy (notes §3)
    double importKwh;         // metered, every metered half hour
    double exportKwh;
    double energyPence;       // import at its rate less export at its rate, every metered half hour
    double standingPence;
    double homeKwh;           // over model half hours
    double solarKwh;
    double carKwh;            // an estimate over every day with GivEnergy detail (notes §5)
    double carPence;          // ... at the import rate, where priced
    int    homeDays;          // days the car's charging is known (GivEnergy detail or the zappi)
    double carSolarKwh;       // diverted from the solar, by the zappi (notes §8)
    int    carMeasuredDays;   // days the zappi's own records cover
    double paidPence;         // the three ways of meeting the same use, over model half hours (notes §4)
    double noBatteryPence;
    double noSystemPence;
} tAnalysisMonth;

// A run of car-charging half hours with no gap (notes §5).
typedef struct {
    char   start[17];         // YYYY-MM-DD HH:MM, local
    char   end[6];            // HH:MM, local, when the last half hour ends
    int    slots;
    double kwh;
    double pence;             // at the import rate of each half hour; 0 where unpriced
    int    pricedSlots;
    double solarKwh;          // of `kwh`, diverted from the solar (zappi only)
    bool   measured;          // every half hour from the zappi's records, not estimated
} tCarSession;

typedef struct {
    int            count;
    tAnalysisMonth months[ANALYSIS_MAX_MONTHS];     // oldest first
    int            sessionCount;
    tCarSession    sessions[ANALYSIS_MAX_SESSIONS]; // newest first
} tAnalysis;

// Both run on the worker thread, which owns the archive.
bool analysis_build(tAnalysis * out);
bool analysis_export_csv(const char * folder, char * written, int writtenSize);

// A year's figures from the last twelve complete months, each month scaled up to its whole length (notes §6).
typedef struct {
    char   from[8];
    char   to[8];
    int    monthsModelled;    // of the twelve
    int    modelDays;         // whole days' worth of model half hours
    double energyPence;       // as metered, not scaled
    double standingPence;
    double paidPence;         // scaled
    double noBatteryPence;
    double noSystemPence;
    double carKwh;            // as held, over `carDays`
    double carPence;
    int    carDays;
} tAnalysisYear;

bool analysis_year(const tAnalysis * analysis, const char * currentMonth, tAnalysisYear * year);

#endif // __ANALYSIS_H__
