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
// Notes: Docs/code-notes/fuelFetch.c.md - "// notes §k" refers there.

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "archive.h"
#include "fuelFetch.h"
#include "http.h"
#include "report.h"

#define FUEL_CONTENT    "https://www.gov.uk/api/content/government/statistics/weekly-road-fuel-prices"
#define FUEL_EVERY      (6 * 24 * 3600)   // notes §1: published weekly

typedef struct {
    char url[512];
} tFind;

// notes §1: the CSV's address changes with every week's edition; GOV.UK's content API names the current one
static void on_attachment(const char * element, void * context) {
    tFind * find       = context;
    char    url[512]   = "";
    char    title[200] = "";

    if (  find->url[0] == '\0' && archive_json_text(element, "$.url", url, sizeof(url))
       && archive_json_text(element, "$.title", title, sizeof(title)) && strlen(url) > 4
       && strcmp(url + strlen(url) - 4, ".csv") == 0 && strstr(title, "2018") != NULL
       && strncmp(url, "https://assets.publishing.service.gov.uk/", 41) == 0) {
        snprintf(find->url, sizeof(find->url), "%s", url);
    }
}

static bool fetched_lately(void) {
    char      when[32] = "";
    struct tm tm;
    time_t    then;

    if (!archive_get_page_time(FUEL_KIND, when, sizeof(when)) || strlen(when) < 19) {
        return false;
    }
    memset(&tm, 0, sizeof(tm));

    if (sscanf(when, "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6) {
        return false;
    }
    tm.tm_year -= 1900;
    tm.tm_mon  -= 1;
    then        = timegm(&tm);
    return difftime(time(NULL), then) < FUEL_EVERY;
}

bool fuel_fetch(void) {
    tHttpClient   client;
    tHttpResponse response;
    tFind         find;
    bool          ok = false;

    if (fetched_lately() || !http_client_init(&client)) {
        return false;
    }
    memset(&find, 0, sizeof(find));
    archive_count_request(FUEL_SERVICE);

    if (http_request(&client, FUEL_CONTENT, NULL, false, &response)) {
        if (response.status == 200) {
            archive_json_each(response.body, "$.details.attachments", on_attachment, &find);
        }
        http_response_free(&response);
    }

    if (find.url[0] == '\0') {
        report("Pump prices: the government's page did not name its CSV");
    } else {
        archive_count_request(FUEL_SERVICE);

        if (http_request(&client, find.url, NULL, false, &response)) {
            if (response.status == 200 && strstr(response.body, "Date,ULSP") != NULL) {
                archive_delete_pages(FUEL_KIND, "-", "-");
                archive_store_page(FUEL_KIND, "-", "-", 1, response.body);
                report("Pump prices: the UK's weekly petrol prices (DESNZ)");
                ok = true;
            } else {
                report("Pump prices: HTTP %ld for the CSV", response.status);
            }
            http_response_free(&response);
        }
    }
    http_client_shutdown(&client);
    return ok;
}

// notes §2: weekly rows "dd/mm/yyyy,petrol,diesel,...", averaged by calendar month of the week's date
int fuel_months(char months[][8], double * pence, int max) {
    sqlite3 *      db        = archive_db();
    sqlite3_stmt * statement = NULL;
    int            weeks[600];
    int            count     = 0;
    const char *   line      = NULL;

    if (db == NULL || sqlite3_prepare_v2(db, "SELECT body FROM pages WHERE kind = ?1 LIMIT 1", -1, &statement, NULL)
        != SQLITE_OK) {
        return 0;
    }
    sqlite3_bind_text(statement, 1, FUEL_KIND, -1, SQLITE_STATIC);

    if (sqlite3_step(statement) == SQLITE_ROW) {
        line = (const char *)sqlite3_column_text(statement, 0);
    }

    while (line != NULL && *line != '\0') {
        int    d     = 0;
        int    m     = 0;
        int    y     = 0;
        double price = 0.0;
        char   month[8];

        if (sscanf(line, "%d/%d/%d,%lf", &d, &m, &y, &price) == 4 && price > 50.0 && price < 400.0) {
            snprintf(month, sizeof(month), "%04d-%02d", y, m);

            if (count == 0 || strcmp(months[count - 1], month) != 0) {
                if (count >= max || count >= (int)(sizeof(weeks) / sizeof(weeks[0]))) {
                    break;
                }
                snprintf(months[count], 8, "%s", month);
                pence[count] = 0.0;
                weeks[count] = 0;
                count++;
            }
            pence[count - 1] += price;
            weeks[count - 1]++;
        }
        line = strchr(line, '\n');
        line = (line != NULL) ? line + 1 : NULL;
    }
    sqlite3_finalize(statement);

    for (int i = 0; i < count; i++) {
        pence[i] /= weeks[i];
    }

    return count;
}
