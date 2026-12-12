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

#ifndef __GE_API_H__
#define __GE_API_H__

#include <stdbool.h>

#include "http.h"

#define GE_API_BASE    "https://api.givenergy.cloud/v1"

typedef tHttpResponse tGeResponse;

bool ge_api_init(const char * token);
void ge_api_shutdown(void);

// `path` is relative to GE_API_BASE and begins with '/'. `jsonBody` NULL for a GET, otherwise a POST.
bool ge_api_request(const char * path, const char * jsonBody, tGeResponse * response);
#define ge_response_free    http_response_free

bool ge_api_token_refused(void);   // GivEnergy answered 401 or 403: the token is wrong or revoked

// Requests made by this process so far.
long ge_api_request_count(void);

#endif // __GE_API_H__
