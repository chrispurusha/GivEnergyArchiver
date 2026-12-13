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

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sqlite3.h>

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
#define OCTO_EMPTY_MONTHS       3                      // notes §5
#define OCTO_GRAPHQL            "https://api.octopus.energy/v1/graphql/"
#define GAS_M3_TO_KWH           (1.02264 * 39.5 / 3.6) // as analysis.c
#define REG_MAX_READS           400
#define OCTO_BILL_PAGES         20                     // notes §12: 100 charges a page
#define BILL_MAX_CHARGES        2000
#define BILL_FIRST_DAY          18262                  // 2020-01-01, the day bitmap's start
#define BILL_DAYS               7300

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
            fetch_sleep((unsigned)wait);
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

    snprintf(key, sizeof(key), "%s/%s", meter->mpan, meter->serial);
    today_local(today);
    snprintf(month, sizeof(month), "%.7s", today);
    snprintf(floor, sizeof(floor), "%.7s", (meter->from[0] != '\0') ? meter->from : "2015-01");

    while (strcmp(month, floor) >= 0) {
        int       held;
        tDayState state = archive_day_state(kind, key, month, &held);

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

        if (meter->from[0] == '\0' && seenData && emptyRun >= OCTO_EMPTY_MONTHS) {   // notes §5: only with no known start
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

// ---- register readings, from the GraphQL API (notes §10) ----

static const char * kReadingsQuery =
    "query($acc:String!){account(accountNumber:$acc){properties{"
    "electricityMeterPoints{direction meters(includeInactive:true){consumptionUnits "
    "readings(first:100){pageInfo{hasNextPage} edges{node{readAt source registers{value isQuarantined}}}}}}"
    "gasMeterPoints{meters(includeInactive:true){consumptionUnits "
    "readings(first:100){pageInfo{hasNextPage} edges{node{readAt source registers{value isQuarantined}}}}}}}}}";

// notes §12: the energy charges on the bills, each with the kWh billed for its period
static const char * kBillsQuery    =
    "query($acc:String!,$after:String){account(accountNumber:$acc){transactions(first:100,after:$after)"
    "{pageInfo{hasNextPage endCursor} edges{node{__typename postedDate title amounts{gross} "
    "... on Charge{isReversed isExport consumption{startDate endDate quantity unit}}}}}}}";

static void fetch_bills(const char * account) {
    static char   body[4096];
    char          after[256]  = "";
    char          cursor[256] = "";
    tHttpResponse response;
    int           page        = 0;
    bool          more        = true;

    while (more && page < OCTO_BILL_PAGES && sRunRequests < OCTO_RUN_LIMIT && !fetch_stop_requested()) {
        if (after[0] == '\0') {
            snprintf(body, sizeof(body), "{\"query\":\"%s\",\"variables\":{\"acc\":\"%s\"}}", kBillsQuery, account);
        } else {
            snprintf(body, sizeof(body), "{\"query\":\"%s\",\"variables\":{\"acc\":\"%s\",\"after\":\"%s\"}}",
                     kBillsQuery, account, after);
        }
        sRunRequests++;
        archive_count_request(GE_SERVICE_OCTOPUS);

        if (  !http_request(&sClient, OCTO_GRAPHQL, body, true, &response) || response.status != 200
           || strstr(response.body, "\"errors\"") != NULL || strstr(response.body, "\"edges\"") == NULL) {
            report("Octopus: the bills were refused (HTTP %ld)", response.status);
            http_response_free(&response);
            return;
        }

        if (page == 0) {
            archive_delete_pages(OCTO_KIND_BILLS, "-", "-");   // replaced whole each time
        }
        page++;
        archive_store_page(OCTO_KIND_BILLS, "-", "-", page, response.body);
        more = (strstr(response.body, "\"hasNextPage\":true") != NULL)
               && archive_json_text(response.body, "$.data.account.transactions.pageInfo.endCursor", cursor,
                                    sizeof(cursor));
        snprintf(after, sizeof(after), "%s", cursor);
        http_response_free(&response);
    }
    report("Octopus: the kWh on %d page%s of bills", page, (page == 1) ? "" : "s");
}

static tOctoResult fetch_register_readings(const char * account) {
    static char   body[4096];
    static char   saved[sizeof(sClient.userPassword)];
    static char   token[2048];
    size_t        keyLength = strlen(sClient.userPassword);   // "key:"
    tHttpResponse response;
    bool          ok;

    if (keyLength < 2 || sRunRequests + 2 > OCTO_RUN_LIMIT) {
        return eOctoFailed;
    }
    snprintf(body, sizeof(body), "{\"query\":\"mutation($k:String!){obtainKrakenToken(input:{APIKey:$k}){token}}\","
             "\"variables\":{\"k\":\"%.*s\"}}", (int)(keyLength - 1), sClient.userPassword);
    sRunRequests++;
    archive_count_request(GE_SERVICE_OCTOPUS);
    ok = http_request(&sClient, OCTO_GRAPHQL, body, false, &response);   // the key goes in the body, not a header
    memset(body, 0, sizeof(body));

    if (  !ok || response.status != 200
       || !archive_json_text(response.body, "$.data.obtainKrakenToken.token", token, sizeof(token))) {
        report("Octopus: no token from its GraphQL API (HTTP %ld), so no meter readings this time", response.status);
        http_response_free(&response);
        return eOctoFailed;
    }
    http_response_free(&response);

    memcpy(saved, sClient.userPassword, sizeof(saved));   // the token alone, not Basic as well
    memset(sClient.userPassword, 0, sizeof(sClient.userPassword));
    snprintf(sClient.authHeader, sizeof(sClient.authHeader), "Authorization: %s", token);
    memset(token, 0, sizeof(token));
    snprintf(body, sizeof(body), "{\"query\":\"%s\",\"variables\":{\"acc\":\"%s\"}}", kReadingsQuery, account);
    sRunRequests++;
    archive_count_request(GE_SERVICE_OCTOPUS);
    ok = http_request(&sClient, OCTO_GRAPHQL, body, true, &response);

    if (ok && response.status == 200) {
        fetch_bills(account);   // notes §12: same token
    }
    memset(sClient.authHeader, 0, sizeof(sClient.authHeader));
    memcpy(sClient.userPassword, saved, sizeof(saved));
    memset(saved, 0, sizeof(saved));

    if (  !ok || response.status != 200 || strstr(response.body, "\"errors\"") != NULL
       || strstr(response.body, "\"edges\"") == NULL) {
        char message[200] = "";

        if (ok) {
            archive_json_text(response.body, "$.errors[0].message", message, sizeof(message));
        }
        report("Octopus: the meter readings were refused (HTTP %ld) %s", ok ? response.status : 0L, message);
        http_response_free(&response);
        return eOctoFailed;
    }
    archive_store_page(OCTO_KIND_READINGS, "-", "-", 1, response.body);

    if (strstr(response.body, "\"hasNextPage\":true") != NULL) {
        report("Octopus: a meter has more than 100 readings; the oldest are not fetched");
    }
    report("Octopus: the meters' register readings, back to the start of supply");
    http_response_free(&response);
    return eOctoOk;
}

// notes §11: days since 1970-01-01 for a YYYY-MM-DD date, and back
static int day_number(const char * date) {
    int y = atoi(date);
    int m = atoi(date + 5);
    int d = atoi(date + 8);
    int era;
    int yoe;
    int doy;

    y  -= (m <= 2) ? 1 : 0;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + ((m > 2) ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

static void day_text(int z, char * out, size_t size) {
    int era;
    int doe;
    int yoe;
    int doy;
    int mp;
    int d;
    int m;
    int y;

    z  += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp  = (5 * doy + 2) / 153;
    d   = doy - (153 * mp + 2) / 5 + 1;
    m   = mp + ((mp < 10) ? 3 : -9);
    y   = yoe + era * 400 + ((m <= 2) ? 1 : 0);
    snprintf(out, size, "%04d-%02d-%02d", y, m, d);
}

typedef struct {
    int    day;
    double value;
} tRead;

typedef struct {
    tRegisterHistory * out;
    int                kind;
    double             factor;
    tRead              reads[REG_MAX_READS];
    int                count;
} tRegContext;

static void on_reg_edge(const char * element, void * context) {
    tRegContext * c     = context;
    char          text[40];
    char          path[48];
    double        value = 0.0;
    int           n     = 0;

    if (  c->count >= REG_MAX_READS || !archive_json_text(element, "$.node.source", text, sizeof(text))
       || strcmp(text, "SMART_METER") != 0) {    // notes §11: the meter's own readings only
        return;
    }

    for (int i = 0; i < 4; i++) {
        snprintf(path, sizeof(path), "$.node.registers[%d].isQuarantined", i);

        if (archive_json_int(element, path, 0) != 0) {
            return;
        }
        snprintf(path, sizeof(path), "$.node.registers[%d].value", i);

        if (archive_json_text(element, path, text, sizeof(text))) {
            value += atof(text);
            n++;
        }
    }

    if (n > 0 && archive_json_text(element, "$.node.readAt", text, sizeof(text)) && strlen(text) >= 10) {
        c->reads[c->count].day   = day_number(text);
        c->reads[c->count].value = value;
        c->count++;
    }
}

static int read_order(const void * a, const void * b) {
    return ((const tRead *)a)->day - ((const tRead *)b)->day;
}

static tRegisterMonth * month_slot(tRegisterHistory * out, const char * month) {
    int i = 0;

    while (i < out->count && strcmp(out->months[i].month, month) < 0) {
        i++;
    }

    if (i < out->count && strcmp(out->months[i].month, month) == 0) {
        return &out->months[i];
    }

    if (out->count >= OCTO_REG_MAX_MONTHS) {
        return NULL;
    }
    memmove(&out->months[i + 1], &out->months[i], (size_t)(out->count - i) * sizeof(out->months[0]));
    memset(&out->months[i], 0, sizeof(out->months[0]));
    snprintf(out->months[i].month, sizeof(out->months[i].month), "%s", month);
    out->count++;
    return &out->months[i];
}

// notes §11: sorted, one a day, never going down, no interval far faster than any other; then spread by day
static void spread_reads(tRegContext * c) {
    tRead kept[REG_MAX_READS];
    int   n = 0;

    qsort(c->reads, (size_t)c->count, sizeof(tRead), read_order);

    for (int i = 0; i < c->count; i++) {
        if (n > 0 && c->reads[i].day == kept[n - 1].day) {
            kept[n - 1] = c->reads[i];
        } else if (n == 0 || c->reads[i].value >= kept[n - 1].value) {
            kept[n++] = c->reads[i];
        }
    }

    for (int i = 1; i < n; i++) {
        double rate = (kept[i].value - kept[i - 1].value) / (kept[i].day - kept[i - 1].day);
        double most = 0.0;

        for (int j = 1; j < n; j++) {
            if (j != i && kept[j].day - kept[j - 1].day >= 5) {
                most = fmax(most, (kept[j].value - kept[j - 1].value) / (kept[j].day - kept[j - 1].day));
            }
        }

        if (most > 0.0 && rate > 2.5 * most) {
            memmove(&kept[i], &kept[i + 1], (size_t)(n - i - 1) * sizeof(tRead));
            n--;
            i--;
        }
    }

    if (n < 2) {
        return;
    }
    day_text(kept[0].day, c->out->from[c->kind], sizeof(c->out->from[0]));
    day_text(kept[n - 1].day, c->out->to[c->kind], sizeof(c->out->to[0]));

    for (int i = 1; i < n; i++) {
        double perDay = (kept[i].value - kept[i - 1].value) / (kept[i].day - kept[i - 1].day) * c->factor;

        for (int d = kept[i - 1].day; d < kept[i].day; d++) {
            char             date[DATE_LENGTH];
            tRegisterMonth * m;

            day_text(d, date, sizeof(date));
            date[7] = '\0';
            m       = month_slot(c->out, date);

            if (m != NULL) {
                m->kwh[c->kind]  += perDay;
                m->days[c->kind] += 1;
            }
        }
    }
}

static void on_reg_meter(const char * element, void * context) {
    tRegContext * c         = context;
    char          units[16] = "";

    archive_json_text(element, "$.consumptionUnits", units, sizeof(units));
    c->factor = (c->kind == OCTO_REG_GAS && units[0] == 'm') ? GAS_M3_TO_KWH : 1.0;
    c->count  = 0;
    archive_json_each(element, "$.readings.edges", on_reg_edge, c);
    spread_reads(c);
}

static void on_reg_electricity(const char * element, void * context) {
    tRegContext * c             = context;
    char          direction[16] = "";

    archive_json_text(element, "$.direction", direction, sizeof(direction));
    c->kind = (strcmp(direction, "EXPORT") == 0) ? OCTO_REG_EXPORT : OCTO_REG_IMPORT;
    archive_json_each(element, "$.meters", on_reg_meter, c);
}

static void on_reg_gas(const char * element, void * context) {
    tRegContext * c = context;

    c->kind = OCTO_REG_GAS;
    archive_json_each(element, "$.meters", on_reg_meter, c);
}

static void on_reg_property(const char * element, void * context) {
    archive_json_each(element, "$.electricityMeterPoints", on_reg_electricity, context);
    archive_json_each(element, "$.gasMeterPoints", on_reg_gas, context);
}

bool octo_register_history(tRegisterHistory * out) {
    static tRegContext context;
    sqlite3 *          db        = archive_db();
    sqlite3_stmt *     statement = NULL;
    bool               found     = false;

    memset(out, 0, sizeof(*out));

    if (db == NULL || sqlite3_prepare_v2(db, "SELECT body FROM pages WHERE kind = ?1 ORDER BY fetched_at DESC LIMIT 1",
                                         -1, &statement, NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_text(statement, 1, OCTO_KIND_READINGS, -1, SQLITE_STATIC);

    if (sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_text(statement, 0) != NULL) {
        memset(&context, 0, sizeof(context));
        context.out = out;
        archive_json_each((const char *)sqlite3_column_text(statement, 0), "$.data.account.properties", on_reg_property,
                          &context);
        found       = (out->count > 0);
    }
    sqlite3_finalize(statement);
    return found;
}

// ---- the bills' kWh into calendar months (notes §12) ----

typedef struct {
    int    kind;
    char   posted[DATE_LENGTH];
    int    first;   // day numbers, both ends billed
    int    last;
    double kwh;
} tCharge;

typedef struct {
    tCharge charges[BILL_MAX_CHARGES];
    int     count;
    char    publicMonth[BILL_MAX_CHARGES][8];   // notes §13: public charging, by month posted
    double  publicPence[BILL_MAX_CHARGES];
    int     publicCount;
} tBillContext;

static void on_bill_edge(const char * element, void * context) {
    tBillContext * c         = context;
    tCharge *      charge;
    char           title[64] = "";
    char           text[40]  = "";
    char           end[40]   = "";

    if (  c->count >= BILL_MAX_CHARGES || archive_json_int(element, "$.node.isReversed", 0) != 0
       || !archive_json_text(element, "$.node.title", title, sizeof(title))) {
        return;
    }

    if (strstr(title, "Electroverse") != NULL || strncmp(title, "EV Charging", 11) == 0) {   // notes §13
        char posted[DATE_LENGTH] = "";

        if (  c->publicCount < BILL_MAX_CHARGES && archive_json_text(element, "$.node.postedDate", posted, sizeof(posted))
           && strlen(posted) >= 7) {
            snprintf(c->publicMonth[c->publicCount], 8, "%.7s", posted);
            c->publicPence[c->publicCount] = (double)archive_json_int(element, "$.node.amounts.gross", 0);
            c->publicCount++;
        }
        return;
    }

    if (  !archive_json_text(element, "$.node.consumption.startDate", text, sizeof(text))
       || !archive_json_text(element, "$.node.consumption.endDate", end, sizeof(end))
       || strlen(text) < 10 || strlen(end) < 10) {
        return;
    }
    charge        = &c->charges[c->count];

    if (strcmp(title, "Gas") == 0) {
        charge->kind = OCTO_REG_GAS;
    } else if (strcmp(title, "Electricity") == 0) {
        charge->kind = (archive_json_int(element, "$.node.isExport", 0) != 0) ? OCTO_REG_EXPORT : OCTO_REG_IMPORT;
    } else {
        return;   // public charging and the like
    }
    charge->first = day_number(text);
    charge->last  = day_number(end);
    archive_json_text(element, "$.node.postedDate", charge->posted, sizeof(charge->posted));
    archive_json_text(element, "$.node.consumption.quantity", text, sizeof(text));
    charge->kwh   = atof(text);
    archive_json_text(element, "$.node.consumption.unit", text, sizeof(text));

    if (text[0] == 'm' || text[0] == 'M') {
        charge->kwh *= GAS_M3_TO_KWH;
    }

    if (charge->last >= charge->first && charge->kwh >= 0.0) {
        c->count++;
    }
}

static int newest_posted_first(const void * a, const void * b) {
    return strcmp(((const tCharge *)b)->posted, ((const tCharge *)a)->posted);
}

bool octo_bill_history(tRegisterHistory * out) {
    static tBillContext  context;
    static unsigned char covered[OCTO_REG_KINDS][BILL_DAYS];
    sqlite3 *            db        = archive_db();
    sqlite3_stmt *       statement = NULL;
    int                  first[OCTO_REG_KINDS];
    int                  last[OCTO_REG_KINDS];

    memset(out, 0, sizeof(*out));
    memset(&context, 0, sizeof(context));
    memset(covered, 0, sizeof(covered));

    if (db == NULL || sqlite3_prepare_v2(db, "SELECT body FROM pages WHERE kind = ?1 ORDER BY page", -1, &statement,
                                         NULL) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_text(statement, 1, OCTO_KIND_BILLS, -1, SQLITE_STATIC);

    while (sqlite3_step(statement) == SQLITE_ROW) {
        if (sqlite3_column_text(statement, 0) != NULL) {
            archive_json_each((const char *)sqlite3_column_text(statement, 0), "$.data.account.transactions.edges",
                              on_bill_edge, &context);
        }
    }
    sqlite3_finalize(statement);
    qsort(context.charges, (size_t)context.count, sizeof(tCharge), newest_posted_first);

    for (int k = 0; k < OCTO_REG_KINDS; k++) {
        first[k] = INT_MAX;
        last[k]  = INT_MIN;
    }

    for (int i = 0; i < context.count; i++) {   // notes §12: a later bill for the same days replaces an earlier one
        tCharge * charge = &context.charges[i];
        double    perDay = charge->kwh / (charge->last - charge->first + 1);

        for (int d = charge->first; d <= charge->last; d++) {
            int              slot = d - BILL_FIRST_DAY;
            char             date[DATE_LENGTH];
            tRegisterMonth * m;

            if (slot < 0 || slot >= BILL_DAYS || covered[charge->kind][slot]) {
                continue;
            }
            covered[charge->kind][slot] = 1;
            day_text(d, date, sizeof(date));
            date[7]                     = '\0';
            m                           = month_slot(out, date);

            if (m != NULL) {
                m->kwh[charge->kind]  += perDay;
                m->days[charge->kind] += 1;
            }
        }

        first[charge->kind] = (charge->first < first[charge->kind]) ? charge->first : first[charge->kind];
        last[charge->kind]  = (charge->last > last[charge->kind]) ? charge->last : last[charge->kind];
    }

    for (int i = 0; i < context.publicCount; i++) {
        tRegisterMonth * m = month_slot(out, context.publicMonth[i]);

        if (m != NULL) {
            m->publicPence += context.publicPence[i];
        }
    }

    for (int k = 0; k < OCTO_REG_KINDS; k++) {
        if (first[k] != INT_MAX) {
            day_text(first[k], out->from[k], sizeof(out->from[0]));
            day_text(last[k], out->to[k], sizeof(out->to[0]));
        }
    }

    return out->count > 0;
}

bool octo_fetch(void) {
    static tAccount account;   // large: off the stack
    char            number[64];

    if (!archive_get_meta(OCTO_ACCOUNT_META, number, sizeof(number)) || number[0] == '\0') {
        return false;
    }

    if (read_account(number, &account) != eOctoOk) {
        return false;
    }

    for (int i = 0; i < account.agreementCount; i++) {
        if (walk_rates(&account.agreements[i]) == eOctoStop) {
            return true;
        }
    }

    if (fetch_baseline(&account) == eOctoStop) {
        return true;
    }

    for (int i = 0; i < account.meterCount; i++) {
        if (walk_meter(&account.meters[i]) == eOctoStop) {
            return true;
        }
    }

    if (!fetch_stop_requested()) {
        fetch_register_readings(number);
    }
    report("Octopus history is up to date.");
    return true;
}
