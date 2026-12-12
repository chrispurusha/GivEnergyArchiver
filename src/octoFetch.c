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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "archive.h"
#include "dates.h"
#include "fetch.h"
#include "http.h"
#include "octoFetch.h"
#include "report.h"

#define OCTO_MAX_METERS         16
#define OCTO_MAX_AGREEMENTS     64
#define OCTO_RUN_LIMIT          3000  // notes §4
#define OCTO_PAGE_SIZE          25000
#define OCTO_RATES_PAGE_SIZE    1500
#define OCTO_EMPTY_MONTHS       3     // notes §5

static const char * kBases[] = {"https://api.octopus.energy/v1", "https://api.oegb-kraken.energy/v1"};   // notes §1

typedef struct {
    char mpan[24];
    char serial[40];
    bool isExport;
    bool isGas;               // notes §8: an MPRN, not an MPAN
    char from[DATE_LENGTH];   // the meter point's earliest agreement, the floor of its walk
} tMeter;

typedef struct {
    char tariff[64];
    char from[32];            // as Octopus gives them, ISO 8601 with offset
    char to[32];              // "" while still running
} tAgreement;

typedef struct {
    tMeter     meters[OCTO_MAX_METERS];
    int        meterCount;
    tAgreement agreements[OCTO_MAX_AGREEMENTS];
    int        agreementCount;
    char       pointMpan[24];
    bool       pointExport;
    bool       pointGas;
    char       pointFrom[DATE_LENGTH];
} tAccount;

typedef enum {
    eOctoOk,
    eOctoStop,
    eOctoFailed
} tOctoResult;

static tHttpClient sClient;
static char        sKeyPrefix[32];   // notes §7: "" for the current account, "A-XXXXXXXX:" for an older one
static int         sBase;
static int         sRunRequests;

bool octo_init(const char * apiKey) {
    if (!http_client_init(&sClient)) {
        return false;
    }
    snprintf(sClient.userPassword, sizeof(sClient.userPassword), "%s:", apiKey);   // the key is the user name
    sRunRequests = 0;
    return true;
}

void octo_shutdown(void) {
    http_client_shutdown(&sClient);
}

bool octo_key_refused(void) {
    return sClient.refused;
}

long octo_request_count(void) {
    return sClient.requestCount;
}

static bool known_host(const char * url) {
    for (size_t i = 0; i < sizeof(kBases) / sizeof(kBases[0]); i++) {
        if (strncmp(url, kBases[i], strlen(kBases[i])) == 0) {
            return true;
        }
    }

    return false;
}

// `target` is a path under the API, or a whole "next" link from a previous answer (only to a known host).
static tOctoResult get(const char * target, bool withKey, tHttpResponse * response) {
    char url[2048];

    for (int attempt = 0; attempt < 3; attempt++) {
        if (fetch_stop_requested()) {
            report("Stopped.");
            return eOctoStop;
        }

        if (sRunRequests >= OCTO_RUN_LIMIT) {
            report("Octopus: %d requests this run; carrying on next time.", sRunRequests);
            return eOctoStop;
        }

        if (strncmp(target, "https://", 8) == 0) {
            if (!known_host(target)) {
                report("Octopus: refusing a link to an unknown host");
                return eOctoFailed;
            }
            snprintf(url, sizeof(url), "%s", target);
        } else {
            snprintf(url, sizeof(url), "%s%s", kBases[sBase], target);
        }
        sRunRequests++;
        archive_count_request(GE_SERVICE_OCTOPUS);

        if (!http_request(&sClient, url, NULL, withKey, response)) {
            if (strncmp(target, "https://", 8) != 0 && sBase == 0) {   // notes §1
                report("Octopus: trying %s", kBases[1]);
                sBase = 1;
                continue;
            }
            return eOctoFailed;
        }

        if (response->status == 429) {
            long wait = (response->retryAfter > 0) ? response->retryAfter : 30;

            http_response_free(response);

            if (wait > 120) {
                report("Octopus: rate limited for %ld s; stopping.", wait);
                return eOctoStop;
            }
            report("Octopus: rate limited; waiting %ld s", wait);
            sleep((unsigned)wait);
            continue;
        }

        if (response->status == 401 || response->status == 403) {
            report("Octopus refused the request (HTTP %ld): check the API key and account number", response->status);
            http_response_free(response);
            return eOctoStop;
        }

        if (response->status < 200 || response->status >= 300) {
            report("Octopus: HTTP %ld", response->status);
            http_response_free(response);
            return eOctoFailed;
        }
        return eOctoOk;
    }

    return eOctoStop;
}

// ---- the account: meters and agreements (notes §2) ----

static void on_meter(const char * element, void * context) {
    tAccount * account = context;

    if (account->meterCount < OCTO_MAX_METERS) {
        tMeter * meter = &account->meters[account->meterCount];

        if (archive_json_text(element, "$.serial_number", meter->serial, sizeof(meter->serial))) {
            snprintf(meter->mpan, sizeof(meter->mpan), "%s", account->pointMpan);
            snprintf(meter->from, sizeof(meter->from), "%s", account->pointFrom);
            meter->isExport = account->pointExport;
            meter->isGas    = account->pointGas;
            account->meterCount++;
        }
    }
}

static void on_agreement(const char * element, void * context) {
    tAccount * account = context;

    if (account->agreementCount < OCTO_MAX_AGREEMENTS) {
        tAgreement * agreement = &account->agreements[account->agreementCount];

        if (archive_json_text(element, "$.tariff_code", agreement->tariff, sizeof(agreement->tariff))) {
            archive_json_text(element, "$.valid_from", agreement->from, sizeof(agreement->from));

            if (!archive_json_text(element, "$.valid_to", agreement->to, sizeof(agreement->to))) {
                agreement->to[0] = '\0';
            }

            if (account->pointFrom[0] == '\0' || strncmp(agreement->from, account->pointFrom, 10) < 0) {
                snprintf(account->pointFrom, sizeof(account->pointFrom), "%.10s", agreement->from);
            }
            account->agreementCount++;
        }
    }
}

static void on_meter_point(const char * element, void * context) {
    tAccount * account = context;
    int        before  = account->meterCount;

    if (account->pointGas) {
        archive_json_text(element, "$.mprn", account->pointMpan, sizeof(account->pointMpan));
    } else {
        archive_json_text(element, "$.mpan", account->pointMpan, sizeof(account->pointMpan));
    }
    account->pointExport  = !account->pointGas && (archive_json_int(element, "$.is_export", 0) != 0);
    account->pointFrom[0] = '\0';
    archive_json_each(element, "$.agreements", on_agreement, account);
    archive_json_each(element, "$.meters", on_meter, account);

    for (int i = before; i < account->meterCount; i++) {   // the floor is known only once the agreements are read
        snprintf(account->meters[i].from, sizeof(account->meters[i].from), "%s", account->pointFrom);
    }
}

static void on_property(const char * element, void * context) {
    tAccount * account = context;

    account->pointGas = false;
    archive_json_each(element, "$.electricity_meter_points", on_meter_point, context);
    account->pointGas = true;   // notes §8
    archive_json_each(element, "$.gas_meter_points", on_meter_point, context);
    account->pointGas = false;
}

static tOctoResult read_account(const char * number, tAccount * account) {
    char          path[128];
    tHttpResponse response;
    tOctoResult   result;
    int           exports = 0;
    int           gas     = 0;

    snprintf(path, sizeof(path), "/accounts/%s/", number);
    result = get(path, true, &response);

    if (result != eOctoOk) {
        return result;
    }
    archive_store_page(OCTO_KIND_ACCOUNT, number, "-", 1, response.body);
    memset(account, 0, sizeof(*account));
    archive_json_each(response.body, "$.properties", on_property, account);
    http_response_free(&response);

    for (int i = 0; i < account->meterCount; i++) {
        exports += account->meters[i].isExport ? 1 : 0;
        gas     += account->meters[i].isGas ? 1 : 0;
    }

    report("Octopus: %d import meter%s, %d export, %d gas, %d tariff period%s", account->meterCount - exports - gas,
           (account->meterCount - exports - gas == 1) ? "" : "s", exports, gas, account->agreementCount,
           (account->agreementCount == 1) ? "" : "s");
    return eOctoOk;
}

// ---- month walks ----

static void month_bounds(const char * month, char * from, char * to) {
    char next[DATE_LENGTH];

    snprintf(next, sizeof(next), "%s", month);
    date_shift(next, 1, true);
    snprintf(from, 32, "%s-01T00:00:00Z", month);
    snprintf(to, 32, "%s-01T00:00:00Z", next);
}

static bool month_over(const char * month) {
    char today[DATE_LENGTH];
    char next[DATE_LENGTH];

    today_local(today);
    snprintf(next, sizeof(next), "%s", month);
    date_shift(next, 1, true);
    return strncmp(today, next, 7) >= 0;
}

// Fetches every page of `first` into the archive under (kind, key, month). `count` gets the first page's count.
static tOctoResult fetch_pages(const char * first, bool withKey, const char * kind, const char * key,
                               const char * month, long * count) {
    char          target[2048];
    int           page = 1;
    tHttpResponse response;

    snprintf(target, sizeof(target), "%s", first);
    *count = -1;

    for ( ; ;) {
        tOctoResult result = get(target, withKey, &response);
        char        next[2048];

        if (result != eOctoOk) {
            return result;
        }

        if (page == 1) {
            *count = archive_json_int(response.body, "$.count", -1);
        }
        archive_store_page(kind, key, month, page, response.body);

        if (!archive_json_text(response.body, "$.next", next, sizeof(next)) || next[0] == '\0') {
            http_response_free(&response);
            return eOctoOk;
        }
        http_response_free(&response);
        snprintf(target, sizeof(target), "%s", next);
        page++;
    }
}

static tOctoResult walk_meter(const tMeter * meter) {
    const char * kind     = meter->isGas ? OCTO_KIND_GAS : meter->isExport ? OCTO_KIND_EXPORT : OCTO_KIND_IMPORT;
    const char * what     = meter->isGas ? "gas" : meter->isExport ? "export" : "import";
    char         key[80];
    char         month[DATE_LENGTH];
    char         today[DATE_LENGTH];
    char         floor[DATE_LENGTH];
    int          emptyRun = 0;
    bool         seenData = false;

    snprintf(key, sizeof(key), "%s%s/%s", sKeyPrefix, meter->mpan, meter->serial);
    today_local(today);
    snprintf(month, sizeof(month), "%.7s", today);
    snprintf(floor, sizeof(floor), "%.7s", (meter->from[0] != '\0') ? meter->from : "2015-01");

    while (strcmp(month, floor) >= 0) {
        int       held;
        tDayState state = archive_day_state(kind, key, month, &held);

        if (sKeyPrefix[0] != '\0' && state != eDayComplete) {   // notes §7: the current account has it already
            char current[80];

            snprintf(current, sizeof(current), "%s/%s", meter->mpan, meter->serial);

            if (archive_day_state(kind, current, month, &held) == eDayComplete) {
                state = eDayComplete;
            }
        }

        if (state == eDayComplete) {
            seenData = true;
            emptyRun = 0;
        } else if (state == eDayEmpty) {
            emptyRun++;
        } else {
            char        path[512];
            char        from[32];
            char        to[32];
            long        count;
            tOctoResult result;

            month_bounds(month, from, to);
            snprintf(path, sizeof(path),
                     "/%s-meter-points/%s/meters/%s/consumption/?period_from=%s&period_to=%s&page_size=%d&order_by=period",
                     meter->isGas ? "gas" : "electricity", meter->mpan, meter->serial, from, to, OCTO_PAGE_SIZE);
            result = fetch_pages(path, true, kind, key, month, &count);

            if (result == eOctoStop) {
                return eOctoStop;
            }

            if (result == eOctoOk) {
                bool empty = (count == 0);

                archive_set_day_state(kind, key, month, empty ? eDayEmpty : month_over(month) ? eDayComplete : eDayPartial,
                                      1);
                report("Octopus %s %s: %ld half hours", what, month, (count < 0) ? 0 : count);
                emptyRun = empty ? emptyRun + 1 : 0;
                seenData = seenData || !empty;
            }
        }

        if (seenData && emptyRun >= OCTO_EMPTY_MONTHS) {   // notes §5
            break;
        }
        date_shift(month, -1, true);
    }
    return eOctoOk;
}

// The product code inside a tariff code: E-1R-AGILE-FLEX-22-11-25-C gives AGILE-FLEX-22-11-25.
static bool product_of(const char * tariff, char * out, size_t outSize) {
    size_t length = strlen(tariff);

    if (length < 8 || tariff[1] != '-' || tariff[4] != '-' || tariff[length - 2] != '-') {
        return false;
    }
    snprintf(out, outSize, "%.*s", (int)(length - 7), tariff + 5);
    return true;
}

static tOctoResult walk_rates(const tAgreement * agreement) {   // notes §3
    static const char * kSingle[] = {
        "standard-unit-rates", "day-unit-rates", "night-unit-rates", "standing-charges",
        NULL
    };                                                                                 // notes §6: day and night only where the standard list is empty
    static const char * kDual[]   = {"day-unit-rates", "night-unit-rates", "standing-charges", NULL};
    static const char * kGas[]    = {"standard-unit-rates", "standing-charges", NULL}; // notes §8
    bool                gas       = (agreement->tariff[0] == 'G');
    const char **       units     = gas ? kGas : (strncmp(agreement->tariff, "E-2R-", 5) == 0) ? kDual : kSingle;
    char                product[64];
    char                first[DATE_LENGTH];
    char                last[DATE_LENGTH];
    char                today[DATE_LENGTH];

    if ((agreement->tariff[0] != 'E' && !gas) || !product_of(agreement->tariff, product, sizeof(product))) {
        return eOctoOk;   // a code of a shape not known
    }
    today_local(today);
    snprintf(first, sizeof(first), "%.7s", agreement->from);
    snprintf(last, sizeof(last), "%.7s", (agreement->to[0] != '\0' && strncmp(agreement->to, today, 7) < 0) ? agreement->to : today);

    for (int u = 0; units[u] != NULL; u++) {
        char key[160];
        char month[DATE_LENGTH];
        int  fetched = 0;

        snprintf(key, sizeof(key), "%s/%s", agreement->tariff, units[u]);
        snprintf(month, sizeof(month), "%s", last);

        while (strcmp(month, first) >= 0) {
            int held;

            if (units == kSingle && strstr(units[u], "-unit-rates") != NULL && units[u][0] != 's') {
                char standard[160];

                snprintf(standard, sizeof(standard), "%s/standard-unit-rates", agreement->tariff);

                if (archive_page_int(OCTO_KIND_RATES, standard, month, "$.count", -1) != 0) {
                    date_shift(month, -1, true);
                    continue;
                }
            }

            if (archive_day_state(OCTO_KIND_RATES, key, month, &held) != eDayComplete) {
                char        path[512];
                char        from[32];
                char        to[32];
                long        count;
                tOctoResult result;

                month_bounds(month, from, to);
                snprintf(path, sizeof(path), "/products/%s/%s-tariffs/%s/%s/?period_from=%s&period_to=%s&page_size=%d",
                         product, gas ? "gas" : "electricity", agreement->tariff, units[u], from, to, OCTO_RATES_PAGE_SIZE);
                result = fetch_pages(path, false, OCTO_KIND_RATES, key, month, &count);   // public: no key sent

                if (result == eOctoStop) {
                    return eOctoStop;
                }

                if (result == eOctoOk) {
                    archive_set_day_state(OCTO_KIND_RATES, key, month, month_over(month) ? eDayComplete : eDayPartial, 1);
                    fetched++;
                }
            }
            date_shift(month, -1, true);
        }

        if (fetched > 0) {
            report("Octopus rates: %s %s, %d month%s", agreement->tariff, units[u], fetched, (fetched == 1) ? "" : "s");
        }
    }

    return eOctoOk;
}

// notes §9: Flexible Octopus, the plain variable tariff, for the case study's baseline; public, every run
static tOctoResult fetch_baseline(const tAccount * account) {
    static const char * kLists[] = {
        "E/standard-unit-rates", "E/standing-charges", "G/standard-unit-rates", "G/standing-charges",
        NULL
    };
    char                region   = '\0';
    char                text[2]  = "";

    for (int i = 0; i < account->agreementCount && region == '\0'; i++) {
        const char * tariff = account->agreements[i].tariff;
        size_t       length = strlen(tariff);

        if (tariff[0] == 'E' && length > 2 && tariff[length - 2] == '-') {
            region = tariff[length - 1];
        }
    }

    if (region < 'A' || region > 'P') {
        return eOctoOk;
    }
    text[0] = region;
    archive_set_meta("octopus_region", text);

    for (int i = 0; kLists[i] != NULL; i++) {
        char        path[256];
        long        count;
        tOctoResult result;
        char        fuel = kLists[i][0];

        snprintf(path, sizeof(path), "/products/%s/%s-tariffs/%c-1R-%s-%c/%s/?page_size=%d", OCTO_BASELINE_PRODUCT,
                 (fuel == 'G') ? "gas" : "electricity", fuel, OCTO_BASELINE_PRODUCT, region, kLists[i] + 2,
                 OCTO_RATES_PAGE_SIZE);
        archive_delete_pages(OCTO_KIND_BASELINE, kLists[i], "-");
        result = fetch_pages(path, false, OCTO_KIND_BASELINE, kLists[i], "-", &count);

        if (result != eOctoOk) {
            return result;
        }
    }

    report("Octopus: Flexible Octopus rates for region %c (the baseline)", region);
    return eOctoOk;
}

const char * octo_account_meta(int slot) {
    return (slot == OCTO_OLDER) ? "octopus_account_older" : "octopus_account";
}

bool octo_fetch(int slot) {
    static tAccount account;   // large: off the stack
    char            number[64];

    if (!archive_get_meta(octo_account_meta(slot), number, sizeof(number)) || number[0] == '\0') {
        return false;
    }
    snprintf(sKeyPrefix, sizeof(sKeyPrefix), "%s%s", (slot == OCTO_OLDER) ? number : "", (slot == OCTO_OLDER) ? ":" : "");

    if (read_account(number, &account) != eOctoOk) {
        return false;
    }

    for (int i = 0; i < account.agreementCount; i++) {
        if (walk_rates(&account.agreements[i]) == eOctoStop) {
            return true;
        }
    }

    if (slot == OCTO_CURRENT && fetch_baseline(&account) == eOctoStop) {
        return true;
    }

    for (int i = 0; i < account.meterCount; i++) {
        if (walk_meter(&account.meters[i]) == eOctoStop) {
            return true;
        }
    }

    report("Octopus history is up to date.");
    return true;
}
