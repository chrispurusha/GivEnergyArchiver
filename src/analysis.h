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
#define ANALYSIS_MAX_YEARS       (10)     // notes §17: case years, twelve months each
#define ANALYSIS_ALL_YEARS       (-1)     // ... and the mean of them all
#define ANALYSIS_MAX_SESSIONS    (2500)   // graphics notes §21: every session, for the CAR list

// One calendar month (local time). Money in pence, VAT included; energy in kWh.
typedef struct {
    char   month[8];          // YYYY-MM
    int    days;              // days in the month with any metered half hour
    int    daysInMonth;
    int    meteredSlots;      // half hours with an import reading and an import rate
    int    meterSlots;        // half hours whose import is the meter's own, not GivEnergy's (notes §1)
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
    int    checkSlots;        // notes §12: half hours with both the meter's import and GivEnergy's
    double checkMeterKwh;     // ... the meter's import over them
    double checkGeKwh;        // ... GivEnergy's grid import over them
    double checkWorstDay;     // the worst whole day's difference, as a fraction of the meter's (0.1 = 10%)
    int    gasSlots;          // gas half hours held, and their kWh (from the case study's months)
    double gasKwh;
    double regKwh[3];         // notes §13: from the meters' monthly readings - import, export, gas
    int    regDays[3];        // ... days of the month they span
    double billKwh[3];        // notes §14: the kWh on the bills, spread by day - import, export, gas
    int    billDays[3];       // ... days of the month billed
    double publicChargePence; // notes §16: public charging on the bills that month
    double petrolPence;       // notes §15: the UK's mean pump price that month, pence a litre; 0 when not held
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

// notes §11: the case study's sums for one month, before any setting is applied. Pence, kWh, grams of CO2.
typedef struct {
    char   month[8];
    int    daysInMonth;
    int    modelSlots;        // electricity: half hours with meter, rate, house's use and solar
    double homeKwh;           // the house's use, the car included
    double houseKwh;          // ... less the car
    double solarKwh;
    double importKwh;
    double exportKwh;
    double carKwh;
    double carGridKwh;
    double carSolarKwh;
    double soloImportKwh;     // solar only: the house's use less the solar at the time, the rest exported
    double soloExportKwh;
    double baseElecPence;     // the house (no car) at the baseline rate
    double soloPence;         // solar only, at the baseline rate, export at the actual export rate
    double housePaidPence;    // as metered, less the car's grid energy, its solar exported instead
    double paidPence;         // as metered
    double exportPence;       // what the export earned
    double carGridPence;
    double carSolarPence;     // the car's solar, at the export rate it would have earned
    double houseGrams;        // emissions at each half hour's regional intensity
    double soloGrams;
    double housePaidGrams;
    double carGrams;
    double netGrams;          // import less export
    double intensitySum;      // with intensitySlots, the mean intensity
    int    intensitySlots;
    int    gasSlots;          // gas: half hours with a reading
    bool   gasFromMonthly;    // notes §18: none, the month's reading or bill spread over it instead
    double gasKwh;
    double gasPence;          // at the actual gas rate
    double gasBasePence;      // at the baseline gas rate
    double gasElecBasePence;  // the same kWh of electricity at the baseline rate, then (heat pump)
    double gasElecPence;      // ... at the actual import rate
    double gasGrams;          // the same kWh of electricity's emissions
    double houseTariffPence;  // scenarios notes §8: the house (no car) all imported, at the actual import rate
    double exportGrams;       // scenarios notes §10: the grid emissions the export displaced
    double carGridGrams;      // the car's grid charging's emissions
} tCaseMonth;

// One case year and its standing charges, pence (notes §11, §17).
typedef struct {
    char   from[8];           // twelve complete months
    char   to[8];
    int    days;
    double baseElec;
    double baseGas;
    double elec;
    double gas;
} tCaseYear;

typedef struct {
    int            count;
    tAnalysisMonth months[ANALYSIS_MAX_MONTHS];     // oldest first
    int            sessionCount;
    tCarSession    sessions[ANALYSIS_MAX_SESSIONS]; // newest first
    int            caseCount;
    tCaseMonth     caseMonths[ANALYSIS_MAX_MONTHS]; // oldest first
    int            yearCount;
    tCaseYear      years[ANALYSIS_MAX_YEARS];       // newest first: the last twelve complete months, the twelve before...
    double         gasFactor;                       // kWh per unit the gas meter reports: 1, or about 11.2 for m3 (notes §10)
} tAnalysis;

// Both run on the worker thread, which owns the archive.
bool analysis_build(tAnalysis * out);
bool analysis_export_csv(tAnalysis * analysis, const char * folder, char * written, int writtenSize);

// notes §17: a case year, or ANALYSIS_ALL_YEARS for the mean of them all
typedef struct {
    int       years;          // how many it covers
    tCaseYear sum;            // from the first to the last, the standing charges a year
} tCasePeriod;

bool analysis_period(const tAnalysis * analysis, int year, tCasePeriod * period);
bool analysis_in_period(const tCasePeriod * period, const char * month);

// A year's figures over a period, each month scaled up to its whole length (notes §6).
typedef struct {
    char   from[8];
    char   to[8];
    int    years;             // more than one: every figure below but the counts is the mean a year
    int    monthsModelled;    // of twelve for each
    int    gridEstimated;     // months whose import is GivEnergy's own, for want of the meter's half hours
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

bool analysis_year(const tAnalysis * analysis, int which, tAnalysisYear * year);

#endif // __ANALYSIS_H__
