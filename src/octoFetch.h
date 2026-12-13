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
// Notes: Docs/code-notes/octoFetch.c.md - "// notes §k" refers there.

#ifndef __OCTO_FETCH_H__
#define __OCTO_FETCH_H__

#include <stdbool.h>

#define OCTO_KIND_ACCOUNT        "octopus-account"
#define OCTO_KIND_IMPORT         "octopus-import"
#define OCTO_KIND_EXPORT         "octopus-export"
#define OCTO_KIND_RATES          "octopus-rates"
#define OCTO_KIND_GAS            "octopus-gas"      // half-hourly, as the meter gives it (m3 or kWh: notes §8)
#define OCTO_KIND_BASELINE       "octopus-baseline" // Flexible Octopus for the region, key "E/standard-unit-rates" etc.
#define OCTO_KIND_READINGS       "octopus-readings" // every meter's register readings, from the GraphQL API (notes §10)
#define OCTO_KIND_BILLS          "octopus-bills"    // the bills' energy charges, pages 1.. (notes §12)
#define OCTO_BASELINE_PRODUCT    "VAR-22-11-01"     // notes §9

bool octo_init(const char * apiKey);
void octo_shutdown(void);
bool octo_key_refused(void);                     // a 401 or 403: the key is wrong or revoked
long octo_request_count(void);

// Reads the account (meters, tariff history), then each tariff's rates and each meter's half-hourly readings by
// month, newest first, and the meters' register readings (notes §10). Resumable like the GivEnergy walk. The
// account number comes from the archive's meta.
#define OCTO_ACCOUNT_META    "octopus_account"
bool octo_fetch(void);

// notes §11: the register readings as kWh by calendar month, where the meters' readings span the month
#define OCTO_REG_IMPORT        0
#define OCTO_REG_EXPORT        1
#define OCTO_REG_GAS           2
#define OCTO_REG_KINDS         3
#define OCTO_REG_MAX_MONTHS    240
typedef struct {
    char   month[8];                 // YYYY-MM
    double kwh[OCTO_REG_KINDS];      // gas converted from m3 where the meter counts m3
    double publicPence;              // bills only: public charging posted that month (notes §13)
    int    days[OCTO_REG_KINDS];     // days of the month between two readings
} tRegisterMonth;

typedef struct {
    tRegisterMonth months[OCTO_REG_MAX_MONTHS];   // oldest first
    int            count;
    char           from[OCTO_REG_KINDS][11];      // first and last reading used, YYYY-MM-DD, "" when none
    char           to[OCTO_REG_KINDS][11];
} tRegisterHistory;

bool octo_register_history(tRegisterHistory * out);   // from the archive; on the worker thread
bool octo_bill_history(tRegisterHistory * out);       // the bills' kWh the same way (notes §12)

#endif // __OCTO_FETCH_H__
