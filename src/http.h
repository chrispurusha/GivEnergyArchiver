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
// Notes: Docs/code-notes/http.c.md - "// notes §k" refers there.

#ifndef __HTTP_H__
#define __HTTP_H__

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    long   status;           // HTTP status, 0 when the request never completed
    char * body;             // NUL-terminated, malloc'd; free with http_response_free()
    size_t length;
    long   rateLimit;        // X-RateLimit-Limit, -1 when absent
    long   rateRemaining;    // X-RateLimit-Remaining, -1 when absent
    long   retryAfter;       // Retry-After seconds, -1 when absent
    char   server[64];       // MyEnergi's X_MYENERGI-asn: the host to use, "" when absent (notes §3)
} tHttpResponse;

typedef struct {
    void * curl;
    char   authHeader[1200];   // a whole header line, "" for none
    char   userPassword[600];  // user:password for HTTP Basic (or Digest), "" for none
    bool   digest;             // HTTP Digest instead of Basic (MyEnergi)
    long   requestCount;
    bool   refused;            // a request with these credentials has had a 401 or 403: the key is wrong
} tHttpClient;

bool http_client_init(tHttpClient * client);
void http_client_shutdown(tHttpClient * client);   // clears the credentials

// A GET, or a POST of `jsonBody`. `withCredentials` false sends none (public endpoints).
bool http_request(tHttpClient * client, const char * url, const char * jsonBody, bool withCredentials, tHttpResponse * response);
void http_response_free(tHttpResponse * response);
void http_set_cancel(bool ( *cancel )(void)); // asked during each transfer; true aborts it

#endif // __HTTP_H__
