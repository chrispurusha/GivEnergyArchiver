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
#define OCTO_BASELINE_PRODUCT    "VAR-22-11-01"     // notes §9

bool octo_init(const char * apiKey);
void octo_shutdown(void);
bool octo_key_refused(void);                     // a 401 or 403: the key is wrong or revoked
long octo_request_count(void);

// Reads the account (meters, tariff history), then each tariff's rates and each meter's half-hourly readings by
// month, newest first. Resumable like the GivEnergy walk. `slot` is OCTO_CURRENT or OCTO_OLDER (notes §7); the
// account number comes from the archive's meta (octo_account_meta()).
#define OCTO_CURRENT     0
#define OCTO_OLDER       1
#define OCTO_ACCOUNTS    2
const char * octo_account_meta(int slot);
bool octo_fetch(int slot);

#endif // __OCTO_FETCH_H__
