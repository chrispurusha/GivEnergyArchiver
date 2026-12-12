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

#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "http.h"
#include "report.h"

bool http_client_init(tHttpClient * client) {
    static bool globalDone;

    memset(client, 0, sizeof(*client));

    if (!globalDone) {   // notes §1
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
            return false;
        }
        globalDone = true;
    }
    client->curl = curl_easy_init();
    return client->curl != NULL;
}

void http_client_shutdown(tHttpClient * client) {
    if (client->curl != NULL) {
        curl_easy_cleanup(client->curl);
    }
    memset(client, 0, sizeof(*client));
}

static size_t on_body(char * data, size_t size, size_t count, void * user) {
    tHttpResponse * response = user;
    size_t          bytes    = size * count;
    char *          grown    = realloc(response->body, response->length + bytes + 1);

    if (grown == NULL) {
        return 0;
    }
    response->body                   = grown;
    memcpy(response->body + response->length, data, bytes);
    response->length                += bytes;
    response->body[response->length] = '\0';
    return bytes;
}

static bool header_value(const char * line, size_t length, const char * name, long * out) {
    size_t nameLength = strlen(name);

    if (length <= nameLength + 1 || strncasecmp(line, name, nameLength) != 0 || line[nameLength] != ':') {
        return false;
    }
    *out = strtol(line + nameLength + 1, NULL, 10);
    return true;
}

static void header_host(const char * line, size_t length, const char * name, char * out, size_t outSize) {
    size_t nameLength = strlen(name);
    size_t i          = nameLength + 1;
    size_t n          = 0;

    if (length <= nameLength + 1 || strncasecmp(line, name, nameLength) != 0 || line[nameLength] != ':') {
        return;
    }

    while (i < length && line[i] == ' ') {
        i++;
    }

    while (i < length && n + 1 < outSize && (  (line[i] >= 'a' && line[i] <= 'z') || (line[i] >= 'A' && line[i] <= 'Z')
                                            || (line[i] >= '0' && line[i] <= '9') || line[i] == '.' || line[i] == '-')) {
        out[n++] = line[i++];   // notes §3: a host name only, nothing else goes into a URL
    }
    out[n] = '\0';
}

static size_t on_header(char * data, size_t size, size_t count, void * user) {
    tHttpResponse * response = user;
    size_t          bytes    = size * count;

    header_host(data, bytes, "X_MYENERGI-asn", response->server, sizeof(response->server));

    header_value(data, bytes, "X-RateLimit-Limit", &response->rateLimit)
    || header_value(data, bytes, "X-RateLimit-Remaining", &response->rateRemaining)
    || header_value(data, bytes, "Retry-After", &response->retryAfter);
    return bytes;
}

static bool (*sCancel)(void) = NULL;   // notes §5

void http_set_cancel(bool ( *cancel )(void)) {
    sCancel = cancel;
}

static int on_progress(void * data, curl_off_t dlTotal, curl_off_t dlNow, curl_off_t ulTotal, curl_off_t ulNow) {
    (void)data;
    (void)dlTotal;
    (void)dlNow;
    (void)ulTotal;
    (void)ulNow;
    return (sCancel != NULL && sCancel()) ? 1 : 0;   // non-zero aborts the transfer
}

bool http_request(tHttpClient * client, const char * url, const char * jsonBody, bool withCredentials,
                  tHttpResponse * response) {
    CURL *              curl    = client->curl;
    struct curl_slist * headers = NULL;
    CURLcode            result;

    memset(response, 0, sizeof(*response));
    response->rateLimit     = -1;
    response->rateRemaining = -1;
    response->retryAfter    = -1;

    if (withCredentials && client->authHeader[0] != '\0') {
        headers = curl_slist_append(headers, client->authHeader);
    }
    headers                 = curl_slist_append(headers, "Accept: application/json");
    headers                 = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_reset(curl);
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");   // notes §2
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, response);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, on_header);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 120L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "GivEnergyArchiver");
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

    if (withCredentials && client->userPassword[0] != '\0') {
        curl_easy_setopt(curl, CURLOPT_HTTPAUTH, client->digest ? (long)CURLAUTH_DIGEST : (long)CURLAUTH_BASIC);
        curl_easy_setopt(curl, CURLOPT_USERPWD, client->userPassword);
    }

    if (jsonBody != NULL) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody);
    }
    result = curl_easy_perform(curl);
    client->requestCount++;
    curl_slist_free_all(headers);

    if (result != CURLE_OK) {
        report("Request failed: %s", curl_easy_strerror(result));   // never the URL's credentials or headers
        return false;
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response->status);

    if (withCredentials) {
        client->refused = client->refused || response->status == 401 || response->status == 403;    // notes §4
    }
    return true;
}

void http_response_free(tHttpResponse * response) {
    free(response->body);
    response->body   = NULL;
    response->length = 0;
}
