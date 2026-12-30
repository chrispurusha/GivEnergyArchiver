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

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenarios.h"

#define LITRES_PER_GALLON      4.54609
#define PETROL_KG_PER_LITRE    2.09  // notes §3
#define GAS_KG_PER_KWH         0.183

void case_settings_defaults(tCaseSettings * settings) {   // notes §1: typical figures, not the household's
    memset(settings, 0, sizeof(*settings));
    settings->petrolPencePerLitre = 140.0;
    settings->mpg                 = 45.0;
    settings->evMilesPerKwh       = 3.5;
    settings->publicPencePerKwh   = 70.0;
    settings->heatPumpCop         = 3.0;
    settings->boilerEfficiency    = 0.9;
}

double system_cost(const tCaseSettings * settings) {   // notes §7
    double parts = settings->solarPounds + settings->inverterPounds + settings->batteryPounds;

    return (parts > 0.0) ? parts : settings->installPounds;
}

double scenario_total_pence(const tScenario * scenario) {
    return scenario->homePence + scenario->carPence + scenario->standingPence;
}

// The year's sums: each month scaled to its whole length by its own coverage (notes §2).
typedef struct {
    double home, house, solar, imp, exp, car, carGrid, carSolar, soloImp, soloExp;
    double expG, carGridG, baseP, tariffP, soloP, housePaidP, paidP, exportP, carGridP, carSolarP;
    double houseG, soloG, housePaidG, carG, netG, ciSum;
    int    ciN;
    double gas, gasP, gasBaseP, gasElecBaseP, gasElecP, gasG;
} tYearSums;

static void add_year(const tAnalysis * analysis, const tCasePeriod * period, tScenarios * out, tYearSums * y) {
    memset(y, 0, sizeof(*y));

    for (int i = 0; i < analysis->caseCount; i++) {
        const tCaseMonth * c = &analysis->caseMonths[i];

        if (!analysis_in_period(period, c->month)) {
            continue;
        }

        if (c->modelSlots >= 48) {
            double k = (c->daysInMonth * 48.0) / c->modelSlots;

            out->monthsModelled++;
            y->home       += c->homeKwh * k;
            y->house      += c->houseKwh * k;
            y->solar      += c->solarKwh * k;
            y->imp        += c->importKwh * k;
            y->exp        += c->exportKwh * k;
            y->car        += c->carKwh * k;
            y->carGrid    += c->carGridKwh * k;
            y->carSolar   += c->carSolarKwh * k;
            y->soloImp    += c->soloImportKwh * k;
            y->soloExp    += c->soloExportKwh * k;
            y->baseP      += c->baseElecPence * k;
            y->soloP      += c->soloPence * k;
            y->housePaidP += c->housePaidPence * k;
            y->tariffP    += c->houseTariffPence * k;
            y->expG       += c->exportGrams * k;
            y->carGridG   += c->carGridGrams * k;
            y->paidP      += c->paidPence * k;
            y->exportP    += c->exportPence * k;
            y->carGridP   += c->carGridPence * k;
            y->carSolarP  += c->carSolarPence * k;
            y->houseG     += c->houseGrams * k;
            y->soloG      += c->soloGrams * k;
            y->housePaidG += c->housePaidGrams * k;
            y->carG       += c->carGrams * k;
            y->netG       += c->netGrams * k;
            y->ciSum      += c->intensitySum;
            y->ciN        += c->intensitySlots;
        }

        if (c->gasSlots >= 48) {
            double k = c->gasFromMonthly ? 1.0 : (c->daysInMonth * 48.0) / c->gasSlots;   // the whole month's already

            out->monthsGas++;
            out->monthsGasSpread += c->gasFromMonthly ? 1 : 0;
            y->gas               += c->gasKwh * k;
            y->gasP              += c->gasPence * k;
            y->gasBaseP          += c->gasBasePence * k;
            y->gasElecBaseP      += c->gasElecBasePence * k;
            y->gasElecP          += c->gasElecPence * k;
            y->gasG              += c->gasGrams * k;
        }
    }
}

// notes §2: months short of twelve stand for the year, each kind by its own count
static void scale_year(tYearSums * y, double e, double g) {
    double * elec[] = {
        &y->home,   &y->house,    &y->solar,      &y->imp,     &y->exp,   &y->car,        &y->carGrid, &y->carSolar, &y->soloImp,  &y->soloExp,
        &y->expG,   &y->carGridG, &y->baseP,      &y->tariffP, &y->soloP, &y->housePaidP, &y->paidP,   &y->exportP,  &y->carGridP, &y->carSolarP,
        &y->houseG, &y->soloG,    &y->housePaidG, &y->carG,    &y->netG
    };
    double * gas[]  = {&y->gas, &y->gasP, &y->gasBaseP, &y->gasElecBaseP, &y->gasElecP, &y->gasG};

    for (size_t i = 0; i < sizeof(elec) / sizeof(elec[0]); i++) {
        *elec[i] *= e;
    }

    for (size_t i = 0; i < sizeof(gas) / sizeof(gas[0]); i++) {
        *gas[i] *= g;
    }
}

// notes §6: the year's monthly UK pump prices, each month weighted by the car's kWh that month
static void petrol_price(const tAnalysis * analysis, const tCaseSettings * settings, tScenarios * out) {
    double weighted = 0.0;
    double weights  = 0.0;
    double plain    = 0.0;
    int    months   = 0;

    for (int i = 0; i < analysis->count; i++) {
        const tAnalysisMonth * m = &analysis->months[i];

        if (strcmp(m->month, out->from) < 0 || strcmp(m->month, out->to) > 0 || m->petrolPence <= 0.0) {
            continue;
        }
        plain += m->petrolPence;
        months++;

        if (m->homeDays > 0 && m->carKwh > 0.0) {
            weighted += m->carKwh * m->petrolPence;
            weights  += m->carKwh;
        }
    }

    out->petrolFromPrices = (months > 0);
    out->petrolPence      = (weights > 0.0) ? weighted / weights : (months > 0) ? plain / months
                                                                                 : settings->petrolPencePerLitre;
}

// notes §9: public charging on the bills over the case year, and the kWh it bought at the assumed rate
static void public_charging(const tAnalysis * analysis, const tCaseSettings * settings, tScenarios * out) {
    for (int i = 0; i < analysis->count; i++) {
        const tAnalysisMonth * m = &analysis->months[i];

        if (strcmp(m->month, out->from) >= 0 && strcmp(m->month, out->to) <= 0) {
            out->publicPence += m->publicChargePence;
        }
    }

    out->publicPence /= out->years;
    out->publicKwh    = (settings->publicPencePerKwh > 0.0) ? out->publicPence / settings->publicPencePerKwh : 0.0;
}

static tScenario * set(tScenarios * out, tScenarioId id, const char * name, const char * note) {
    tScenario * s = &out->scenarios[id];

    s->name      = name;
    s->note      = note;
    s->available = true;
    return s;
}

// notes §4: each scenario from the same year of half hours
bool scenarios_compute(const tAnalysis * analysis, const tCaseSettings * settings, int year, tScenarios * out) {
    tCasePeriod       period;
    const tCaseYear * cy = &period.sum;
    tYearSums         y;
    double            litres, petrolP, petrolKg, publicKg, gasKg, hpFactor, credit, carRate, saving;
    tScenario *       s;

    memset(out, 0, sizeof(*out));

    if (!analysis_period(analysis, year, &period)) {
        return false;
    }
    out->years                   = period.years;
    snprintf(out->from, sizeof(out->from), "%s", cy->from);
    snprintf(out->to, sizeof(out->to), "%s", cy->to);
    add_year(analysis, &period, out, &y);

    for (int i = 0; i < analysis->count; i++) {
        const tAnalysisMonth * m = &analysis->months[i];

        out->monthsNoMeter += (analysis_in_period(&period, m->month) && m->modelSlots >= 48 && m->meterSlots == 0) ? 1 : 0;
        out->monthsNoZappi += (analysis_in_period(&period, m->month) && m->modelSlots >= 48 && m->carMeasuredDays < m->daysInMonth / 2) ? 1 : 0;
    }

    if (out->monthsModelled == 0) {
        return false;
    }
    scale_year(&y, 12.0 / out->monthsModelled, (out->monthsGas > 0) ? 12.0 / out->monthsGas : 0.0);
    out->haveBaseline            = (y.baseP > 0.0);
    out->haveIntensity           = (y.ciN > 0);
    out->meanIntensity           = out->haveIntensity ? y.ciSum / y.ciN : 0.0;
    out->homeKwh                 = y.home;
    out->solarKwh                = y.solar;
    out->selfSufficiency         = (y.home > 0.0) ? fmax(0.0, 1.0 - y.imp / y.home) : 0.0;
    public_charging(analysis, settings, out);
    out->miles                   = (settings->annualMiles > 0.0) ? settings->annualMiles
                                                                 : (y.car + out->publicKwh) * settings->evMilesPerKwh;
    litres                       = (settings->mpg > 0.0) ? out->miles / settings->mpg * LITRES_PER_GALLON : 0.0;
    petrol_price(analysis, settings, out);
    petrolP                      = litres * out->petrolPence;
    petrolKg                     = litres * PETROL_KG_PER_LITRE;
    out->petrolKg                = petrolKg;
    publicKg                     = out->publicKwh * out->meanIntensity / 1000.0;
    out->evKg                    = y.carG / 1000.0 + publicKg;
    gasKg                        = y.gas * GAS_KG_PER_KWH;
    hpFactor                     = (settings->heatPumpCop > 0.0) ? settings->boilerEfficiency / settings->heatPumpCop : 0.0;
    credit                       = (settings->farmCreditPence > 0.0) ? settings->farmCreditPence : (y.exp > 0.0) ? y.exportP / y.exp : 0.0;
    carRate                      = (y.carGrid > 0.0) ? y.carGridP / y.carGrid : 0.0;

    s                            = set(out, eScenarioBaseline, "Baseline", "plain tariff, no solar or battery, petrol car, gas heating");
    s->homePence                 = y.baseP + y.gasBaseP;
    s->carPence                  = petrolP;
    s->standingPence             = cy->baseElec + cy->baseGas;
    s->elecKwh                   = y.house;
    s->gasKwh                    = y.gas;
    s->petrolLitres              = litres;
    s->kgCo2                     = y.houseG / 1000.0 + gasKg + petrolKg;
    s->available                 = out->haveBaseline;

    s                            = set(out, eScenarioSolar, "Solar only", "plain tariff; the house uses the solar first, exports the rest");
    s->homePence                 = y.soloP + y.gasBaseP;
    s->carPence                  = petrolP;
    s->standingPence             = cy->baseElec + cy->baseGas;
    s->elecKwh                   = y.soloImp;
    s->exportKwh                 = y.soloExp;
    s->gasKwh                    = y.gas;
    s->petrolLitres              = litres;
    s->kgCo2                     = y.soloG / 1000.0 + gasKg + petrolKg;
    s->available                 = out->haveBaseline;

    s                            = set(out, eScenarioSolarBattery, "Solar + battery", "as metered on your tariff, less the car");
    s->homePence                 = y.housePaidP + y.gasBaseP;
    s->carPence                  = petrolP;
    s->standingPence             = cy->elec + cy->baseGas;
    s->elecKwh                   = fmax(0.0, y.imp - y.carGrid);
    s->exportKwh                 = y.exp + y.carSolar;
    s->gasKwh                    = y.gas;
    s->petrolLitres              = litres;
    s->kgCo2                     = y.housePaidG / 1000.0 + gasKg + petrolKg;

    s                            = set(out, eScenarioEv, "EV only", "plain tariff for the house; the car's kWh at what charging cost");
    s->homePence                 = y.baseP + y.gasBaseP;
    s->carPence                  = y.car * carRate + out->publicPence;
    s->standingPence             = cy->baseElec + cy->baseGas;
    s->elecKwh                   = y.house + y.car;
    s->gasKwh                    = y.gas;
    s->kgCo2                     = (y.houseG + y.carG) / 1000.0 + publicKg + gasKg;
    s->available                 = out->haveBaseline && y.car > 0.0;

    s                            = set(out, eScenarioHeatPump, "Heat pump only", "modelled: the gas's heat from electricity at the plain tariff");
    s->homePence                 = y.baseP + y.gasElecBaseP * hpFactor;
    s->carPence                  = petrolP;
    s->standingPence             = cy->baseElec;
    s->elecKwh                   = y.house + y.gas * hpFactor;
    s->petrolLitres              = litres;
    s->kgCo2                     = (y.houseG + y.gasG * hpFactor) / 1000.0 + petrolKg;
    s->available                 = out->haveBaseline && out->monthsGas > 0;

    s                            = set(out, eScenarioFarm, "Solar farm shares", "baseline, less the shares' output credited");
    s->homePence                 = y.baseP + y.gasBaseP - settings->farmKwhPerYear * credit;
    s->carPence                  = petrolP;
    s->standingPence             = cy->baseElec + cy->baseGas;
    s->elecKwh                   = y.house;
    s->gasKwh                    = y.gas;
    s->petrolLitres              = litres;
    s->kgCo2                     = y.houseG / 1000.0 + gasKg + petrolKg - settings->farmKwhPerYear * out->meanIntensity / 1000.0;
    s->available                 = out->haveBaseline && settings->farmKwhPerYear > 0.0;

    s                            = set(out, eScenarioFitted, "Now: solar, battery, EV", "what you have now, as metered; gas at your tariff");
    s->homePence                 = y.housePaidP + y.gasP;
    s->carPence                  = y.carGridP + y.carSolarP + out->publicPence;
    s->standingPence             = cy->elec + cy->gas;
    s->elecKwh                   = y.imp;
    s->exportKwh                 = y.exp;
    s->gasKwh                    = y.gas;
    s->kgCo2                     = y.netG / 1000.0 + gasKg + publicKg;

    s                            = set(out, eScenarioFittedHeatPump, "Now + heat pump", "what you have now, with the gas's heat from electricity at your tariff");
    s->homePence                 = y.housePaidP + y.gasElecP * hpFactor;
    s->carPence                  = y.carGridP + y.carSolarP + out->publicPence;
    s->standingPence             = cy->elec;
    s->elecKwh                   = y.imp + y.gas * hpFactor;
    s->exportKwh                 = y.exp;
    s->kgCo2                     = (y.netG + y.gasG * hpFactor) / 1000.0 + publicKg;
    s->available                 = out->monthsGas > 0;

    out->scenarios[eScenarioAll] = out->scenarios[eScenarioFittedHeatPump];
    s                            = &out->scenarios[eScenarioAll];
    s->name                      = "Now + heat pump + farm";
    s->note                      = "what you have now, a heat pump and solar farm shares";
    s->homePence                -= settings->farmKwhPerYear * credit;
    s->kgCo2                    -= settings->farmKwhPerYear * out->meanIntensity / 1000.0;
    s->available                 = out->scenarios[eScenarioFittedHeatPump].available && settings->farmKwhPerYear > 0.0;

    saving                       = scenario_total_pence(&out->scenarios[eScenarioBaseline]) - scenario_total_pence(&out->scenarios[eScenarioSolarBattery]);

    // notes §8: the total against the baseline, in four parts that add up to it exactly
    out->partTariff              = (y.baseP - y.tariffP) + (y.gasBaseP - y.gasP);
    out->partExport              = y.exportP;
    out->partSystem              = y.tariffP - y.housePaidP - y.exportP - y.carSolarP; // less bought
    out->partEv                  = petrolP - y.carGridP - out->publicPence;            // the car's solar is free here, its export value counted above
    // notes §10: the CO2 saving in parts that add up to it exactly
    out->kgSystem                = (y.houseG - y.housePaidG - y.expG - (y.carG - y.carGridG)) / 1000.0;
    out->kgExport                = y.expG / 1000.0;   // the car's solar is in kgSystem, as the money's is
    out->kgEv                    = petrolKg - y.carGridG / 1000.0 - publicKg;
    out->partStanding            = (cy->baseElec + cy->baseGas) - (cy->elec + cy->gas);

    // notes §7: the whole system, and its parts where their costs are given
    out->systemPounds            = system_cost(settings);

    if (out->systemPounds > 0.0 && saving > 0.0 && out->haveBaseline) {
        double solo  = scenario_total_pence(&out->scenarios[eScenarioBaseline]) - scenario_total_pence(&out->scenarios[eScenarioSolar]);
        double added = saving - solo;

        out->paybackYears = out->systemPounds * 100.0 / saving;

        if (settings->solarPounds + settings->inverterPounds > 0.0 && solo > 0.0) {
            out->solarPaybackYears = (settings->solarPounds + settings->inverterPounds) * 100.0 / solo;
        }

        if (settings->batteryPounds > 0.0 && added > 0.0) {
            out->batteryPaybackYears = settings->batteryPounds * 100.0 / added;
        }
    }

    if (settings->farmPounds > 0.0 && settings->farmKwhPerYear * credit > 0.0) {
        out->farmPaybackYears = settings->farmPounds * 100.0 / (settings->farmKwhPerYear * credit);
    }
    return true;
}

// The complete months from the first modelled to the last: how many, and where they start
static int span_months(const tAnalysis * analysis, const char * current, int * first) {
    int last = -1;

    *first = -1;

    for (int i = 0; i < analysis->count && strcmp(analysis->months[i].month, current) < 0; i++) {
        if (analysis->months[i].modelSlots >= 48) {
            *first = (*first < 0) ? i : *first;
            last   = i;
        }
    }

    return (*first < 0) ? 0 : last - *first + 1;
}

// notes §12
int scenarios_co2_months(const tAnalysis * analysis, const tCaseSettings * settings, const char * current, tCo2Month * out) {
    double total[3] = {0.0, 0.0, 0.0};
    int    first    = 0;
    int    count    = span_months(analysis, current, &first);

    for (int i = 0; i < count; i++) {
        const tAnalysisMonth * m = &analysis->months[first + i];
        const tCaseMonth *     c = NULL;
        tCo2Month *            p = &out[i];

        memset(p, 0, sizeof(*p));
        snprintf(p->month, sizeof(p->month), "%s", m->month);

        for (int j = 0; j < analysis->caseCount && c == NULL; j++) {
            c = (strcmp(analysis->caseMonths[j].month, m->month) == 0) ? &analysis->caseMonths[j] : NULL;
        }

        if (c != NULL && c->modelSlots >= 48) {
            double k         = (c->daysInMonth * 48.0) / c->modelSlots;
            double publicKwh = (settings->publicPencePerKwh > 0.0) ? m->publicChargePence / settings->publicPencePerKwh : 0.0;
            double carKwh    = c->carKwh * k + publicKwh;
            double miles     = (settings->annualMiles <= 0.0) ? carKwh * settings->evMilesPerKwh
                                                              : (carKwh > 0.0) ? settings->annualMiles / 12.0 : 0.0;
            double litres    = (settings->mpg > 0.0) ? miles / settings->mpg * LITRES_PER_GALLON : 0.0;

            p->modelled     = true;
            p->ownIntensity = (c->intensitySlots > 0);
            p->intensity    = p->ownIntensity ? c->intensitySum / c->intensitySlots
                                              : (c->houseKwh > 0.0) ? c->houseGrams / c->houseKwh : 0.0;
            p->kg[0]        = (c->houseGrams - c->housePaidGrams - c->exportGrams - (c->carGrams - c->carGridGrams)) * k / 1000.0;
            p->kg[1]        = c->exportGrams * k / 1000.0;
            p->kg[2]        = litres * PETROL_KG_PER_LITRE - (c->carGridGrams * k + publicKwh * p->intensity) / 1000.0;
        }

        for (int j = 0; j < 3; j++) {
            total[j]   += p->kg[j];
            p->total[j] = total[j];
        }
    }

    return count;
}

double break_even_month(const tBreakEven * b, int index, double yearly) {
    int calendar = (atoi(b->from + 5) - 1 + index) % 12;

    return (b->yearly > 0.0) ? b->calendar[calendar] * yearly / b->yearly : 0.0;
}

// The months from the start until the cost is met, at so much a year from here; 0 when not in reach
static int months_to_reach(const tBreakEven * b, double yearly) {
    double total = b->saved;

    for (int i = b->held; yearly > 0.0 && i < b->held + BREAK_EVEN_MONTHS; i++) {
        total += break_even_month(b, i, yearly);

        if (total >= b->install) {
            return i + 1;
        }
    }

    return 0;
}

// notes §13
bool scenarios_break_even(const tAnalysis * analysis, const tCaseSettings * settings, const char * current, tBreakEven * out) {
    tCasePeriod period;
    bool        average  = false;   // the case years' months make the average year, as on SAVINGS
    int         first    = 0;
    int         seen[12] = {0};
    int         counted  = 0;
    int         years    = 0;

    memset(out, 0, sizeof(*out));
    out->held    = span_months(analysis, current, &first);
    out->install = system_cost(settings);

    if (out->held == 0) {
        return false;
    }
    average      = analysis_period(analysis, ANALYSIS_ALL_YEARS, &period);
    snprintf(out->from, sizeof(out->from), "%s", analysis->months[first].month);
    snprintf(out->to, sizeof(out->to), "%s", analysis->months[first + out->held - 1].month);

    for (int i = 0; i < out->held; i++) {
        const tAnalysisMonth * m        = &analysis->months[first + i];
        int                    calendar = (atoi(m->month + 5) + 11) % 12;
        double                 saving   = 0.0;

        if (m->modelSlots < 48) {
            out->missing++;
            continue;
        }
        saving      = (m->noSystemPence - m->paidPence) * m->daysInMonth * 48.0 / m->modelSlots / 100.0;
        out->saved += saving;

        if (!average || analysis_in_period(&period, m->month)) {
            out->calendar[calendar] += saving;
            seen[calendar]++;
            counted++;
        }

        if (out->at == 0 && out->install > 0.0 && out->saved >= out->install) {   // it has already
            out->at = out->soonest = out->latest = i + 1;
        }
    }

    {
        double mean = 0.0;

        for (int i = 0; i < 12; i++) {
            mean += (counted > 0) ? out->calendar[i] / counted : 0.0;
        }

        for (int i = 0; i < 12; i++) {   // a calendar month never held is taken as the mean one
            out->calendar[i] = (seen[i] > 0) ? out->calendar[i] / seen[i] : mean;
            out->yearly     += out->calendar[i];
        }
    }

    for (int i = 0; i < analysis->yearCount; i++) {
        tAnalysisYear year;
        double        saving = 0.0;

        if (!analysis_year(analysis, i, &year) || year.monthsModelled < 12) {
            continue;
        }
        saving     = (year.noSystemPence - year.paidPence) / 100.0;
        out->best  = (years == 0) ? saving : fmax(out->best, saving);
        out->worst = (years == 0) ? saving : fmin(out->worst, saving);
        years++;
    }

    if (years < 2) {
        out->best = out->worst = 0.0;
    }

    if (out->at == 0 && out->install > 0.0) {
        out->at      = months_to_reach(out, out->yearly);
        out->soonest = months_to_reach(out, out->best);
        out->latest  = months_to_reach(out, out->worst);
    }
    return true;
}

// notes §5: every year, newest first, then the mean of them
bool scenarios_write_csv(const char * folder, const tAnalysis * analysis, const tCaseSettings * settings) {
    static tScenarios years[ANALYSIS_MAX_YEARS + 1];
    char              path[1200];
    FILE *            file  = NULL;
    double            base  = 0.0;
    double            total = 0.0;
    int               count = 0;
    int               n     = 0;
    int               i     = 0;

    for (n = 0; n < analysis->yearCount; n++) {
        count += scenarios_compute(analysis, settings, n, &years[count]) ? 1 : 0;
    }

    if (count > 1) {
        count += scenarios_compute(analysis, settings, ANALYSIS_ALL_YEARS, &years[count]) ? 1 : 0;
    }
    snprintf(path, sizeof(path), "%s/scenarios.csv", folder);
    file = fopen(path, "w");

    if (file == NULL) {
        return false;
    }
    fprintf(file, "from,to,years averaged,scenario,home energy GBP,car GBP,standing charges GBP,total GBP,saving against baseline GBP,"
            "saving %%,grid electricity kWh,export kWh,gas kWh,petrol litres,kg CO2,assumes\n");

    for (n = 0; n < count; n++) {
        base = scenario_total_pence(&years[n].scenarios[eScenarioBaseline]);

        for (i = 0; i < eScenarioCount; i++) {
            const tScenario * s = &years[n].scenarios[i];

            if (!s->available) {
                continue;
            }
            total = scenario_total_pence(s);
            fprintf(file, "%s,%s,%d,\"%s\",%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%.0f,%.0f,%.0f,%.0f,%.0f,\"%s\"\n", years[n].from, years[n].to,
                    years[n].years, s->name, s->homePence / 100.0, s->carPence / 100.0, s->standingPence / 100.0, total / 100.0,
                    (base - total) / 100.0, (base > 0.0) ? (base - total) / base * 100.0 : 0.0, s->elecKwh, s->exportKwh,
                    s->gasKwh, s->petrolLitres, s->kgCo2, s->note);
        }
    }

    fprintf(file, "\nfrom,to,years averaged,months with GivEnergy detail,months with gas,of those from monthly readings,"
            "months with GivEnergy's import,months with the car estimated,self-sufficiency,mean grid intensity g/kWh,miles,payback years,"
            "solar farm payback years,solar and inverter payback years,battery payback years,petrol pence a litre,petrol from\n");

    for (n = 0; n < count; n++) {
        const tScenarios * y = &years[n];

        fprintf(file, "%s,%s,%d,%d,%d,%d,%d,%d,%.3f,%.0f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%s\n", y->from, y->to, y->years,
                y->monthsModelled, y->monthsGas, y->monthsGasSpread, y->monthsNoMeter, y->monthsNoZappi, y->selfSufficiency, y->meanIntensity,
                y->miles, y->paybackYears, y->farmPaybackYears, y->solarPaybackYears, y->batteryPaybackYears, y->petrolPence,
                y->petrolFromPrices ? "UK pump prices (DESNZ) weighted by charging" : "setting");
    }

    fclose(file);
    return true;
}
