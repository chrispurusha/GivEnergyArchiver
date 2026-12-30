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
// Notes: Docs/code-notes/scenarios.c.md - "// notes §k" refers there.

#ifndef __SCENARIOS_H__
#define __SCENARIOS_H__

#include <stdbool.h>

#include "analysis.h"

// The owner's figures for the case study (notes §1). Kept in the prefs; zero where not given.
typedef struct {
    double installPounds;       // solar and battery, as fitted, when not split into the three below
    double solarPounds;         // notes §7: the panels and their fitting
    double inverterPounds;
    double batteryPounds;
    double petrolPencePerLitre;
    double mpg;                 // the petrol car the EV is compared with (UK gallons)
    double evMilesPerKwh;
    double annualMiles;         // 0: from the car's kWh and evMilesPerKwh
    double publicPencePerKwh;   // notes §9: to turn public charging's cost into kWh
    double heatPumpCop;         // seasonal
    double boilerEfficiency;
    double farmPounds;          // shares in a community solar farm
    double farmKwhPerYear;      // the shares' output credited to the household
    double farmCreditPence;     // per kWh; 0: the year's mean export rate
} tCaseSettings;

void case_settings_defaults(tCaseSettings * settings);

typedef enum {
    eScenarioBaseline,
    eScenarioSolar,
    eScenarioSolarBattery,
    eScenarioEv,
    eScenarioHeatPump,
    eScenarioFarm,
    eScenarioFitted,
    eScenarioFittedHeatPump,
    eScenarioAll,
    eScenarioCount
} tScenarioId;

typedef struct {
    const char * name;
    const char * note;          // what it assumes, in a few words
    double       homePence;     // electricity and gas for the house, a year
    double       carPence;      // petrol, or charging
    double       standingPence;
    double       elecKwh;       // bought from the grid (the car included where it charges)
    double       exportKwh;
    double       gasKwh;
    double       petrolLitres;
    double       kgCo2;
    bool         available;     // false where the data for it is not held
} tScenario;

typedef struct {
    char      from[8];
    char      to[8];
    int       years;            // notes §11: more than one: the mean year of them all
    int       monthsModelled;   // of twelve for each year, with GivEnergy detail
    int       monthsGas;        // ... with gas readings
    int       monthsGasSpread;  // ... of those, from the monthly reading or bill (analysis notes §18)
    int       monthsNoMeter;    // ... with GivEnergy's import and export, for want of the meter's half hours
    int       monthsNoZappi;    // ... with the car estimated for want of the zappi's records
    bool      haveBaseline;
    bool      haveIntensity;
    double    meanIntensity;    // g/kWh over the modelled half hours
    double    miles;
    double    selfSufficiency;  // of the house's electricity (car included), the share not bought (0..1)
    double    solarKwh;
    double    homeKwh;
    double    paybackYears;        // the install cost over the system's yearly saving; 0 when not known
    double    systemPounds;        // notes §7: the three parts, or the one install cost
    double    solarPaybackYears;   // panels and inverter over the solar's saving alone; 0 when not known
    double    batteryPaybackYears; // the battery over what it adds to the solar's saving
    double    farmPaybackYears;
    double    petrolPence;         // notes §6: pence a litre used, the year's pump prices weighted by charging
    bool      petrolFromPrices;    // false: the setting, for want of pump prices
    double    publicPence;         // notes §9: public charging on the bills over the year
    double    publicKwh;           // ... estimated from publicPencePerKwh
    double    kgSystem;            // notes §10: the CO2 saving's parts, kg a year: solar and battery, less bought
    double    kgExport;            // the grid emissions the export displaced
    double    kgEv;                // petrol against the charging's
    double    partTariff;          // notes §8: the total saving's parts, pence a year: your tariffs against the plain ones
    double    partSystem;          // solar and battery: less bought, on your tariff
    double    partExport;          // what the export earned
    double    partEv;              // petrol against charging
    double    partStanding;        // standing charges, yours against the plain tariffs
    double    petrolKg;            // a year's petrol for the car's miles, kg CO2
    double    evKg;                // the car's charging, kg CO2 at the grid's intensity each half hour
    tScenario scenarios[eScenarioCount];
} tScenarios;

// `year` counts back from the newest, 0; or ANALYSIS_ALL_YEARS
bool scenarios_compute(const tAnalysis * analysis, const tCaseSettings * settings, int year, tScenarios * out);
double scenario_total_pence(const tScenario * scenario);
bool scenarios_write_csv(const char * folder, const tAnalysis * analysis, const tCaseSettings * settings);   // scenarios.csv

// notes §12: the CO2 saved in one month, in the parts of notes §10
typedef struct {
    char   month[8];
    bool   modelled;         // false: no GivEnergy detail, nothing counted
    bool   ownIntensity;     // false: the mean of all the months held stands in for the grid's
    double kg[3];            // solar and battery, export, EV
    double total[3];         // ... up to the end of this month
    double intensity;        // g/kWh
} tCo2Month;

// notes §13: when the savings reach what the system cost, pounds
typedef struct {
    char   from[8];          // the months counted, complete ones only
    char   to[8];
    int    held;             // how many, any without detail included
    int    missing;          // ... those
    double install;          // 0: not given
    double saved;
    double yearly;           // a year at the mean of each calendar month
    double calendar[12];     // ... January first
    double best;             // the dearest and cheapest case years' savings; 0 with fewer than two
    double worst;
    int    at;               // months after the start of `from` to the end of the month it breaks even; 0: not in reach
    int    soonest;          // ... were every year the best one
    int    latest;           // ... or the worst
} tBreakEven;

#define BREAK_EVEN_MONTHS    (480)   // looked no further ahead than this

double system_cost(const tCaseSettings * settings);
// The complete months, those before `current` (YYYY-MM), from the first with GivEnergy's detail to the last
int scenarios_co2_months(const tAnalysis * analysis, const tCaseSettings * settings, const char * current, tCo2Month * out);
bool scenarios_break_even(const tAnalysis * analysis, const tCaseSettings * settings, const char * current, tBreakEven * out);
double break_even_month(const tBreakEven * b, int index, double yearly);   // the saving expected in a month, by its index from `from`

#endif // __SCENARIOS_H__
