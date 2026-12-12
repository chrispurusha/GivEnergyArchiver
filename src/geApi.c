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
// Notes: Docs/code-notes/geApi.c.md - "// notes §k" refers there.

#include <stdio.h>

#include "geApi.h"

static tHttpClient sClient;

bool ge_api_init(const char * token) {
    if (!http_client_init(&sClient)) {
        return false;
    }
    snprintf(sClient.authHeader, sizeof(sClient.authHeader), "Authorization: Bearer %s", token);
    return true;
}

void ge_api_shutdown(void) {
    http_client_shutdown(&sClient);
}

bool ge_api_request(const char * path, const char * jsonBody, tGeResponse * response) {
    char url[2048];

    snprintf(url, sizeof(url), "%s%s", GE_API_BASE, path);
    return http_request(&sClient, url, jsonBody, true, response);
}

bool ge_api_token_accepted(void) {
    return sClient.accepted;
}

long ge_api_request_count(void) {
    return sClient.requestCount;
}
