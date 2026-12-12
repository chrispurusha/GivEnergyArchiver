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
// Notes: Docs/code-notes/givarchiver.c.md - "// notes §k" refers there.

#include <readpassphrase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prefs.h"
#include "archive.h"
#include "ciFetch.h"
#include "geDefs.h"
#include "fetch.h"
#include "geApi.h"
#include "meFetch.h"
#include "octoFetch.h"
#include "report.h"
#include "token.h"


#ifndef GE_VERSION
#define GE_VERSION    "development build"
#endif

static void usage(void) {
    printf("usage: givarchiver <command> [options]\n"
           "\n"
           "  fetch               fetch history, newest first: GivEnergy, then Octopus if set up\n"
           "  discover            find the inverter again (fetch does this the first time)\n"
           "  octopus-setup       give the Octopus account number and API key\n"
           "  status              what the archive holds\n"
           "  forget-token        remove the saved GivEnergy token from the Keychain\n"
           "  forget-octopus      remove the saved Octopus key from the Keychain\n"
           "  version\n"
           "\n"
           "  --page-size N       data points per request (saved; now %ld)\n"
           "  --archive PATH      another archive file\n"
           "  -v                  print every request\n"
           "\n"
           "Credentials are asked for on first use and kept in the login Keychain\n"
           "($GIVENERGY_TOKEN and $OCTOPUS_API_KEY override).\n",
           prefs_get_int(PREF_PAGE_SIZE, DEFAULT_PAGE_SIZE));
}

static void print_summary(const char * kind, const char * serial) {
    tArchiveSummary summary;

    archive_summary(kind, serial, &summary);
    printf("%s: %d complete, %d partial, %d empty%s%s%s%s\n", kind, summary.days[eDayComplete],
           summary.days[eDayPartial], summary.days[eDayEmpty], (summary.oldest[0] != '\0') ? "; complete from " : "",
           summary.oldest, (summary.oldest[0] != '\0') ? " to " : "", summary.newest);
}

// notes §2
static bool run_online(const char * command, const tFetchOptions * options) {
    char         token[1024];
    char         serial[64];
    tTokenSource source = token_lookup(token, sizeof(token));
    bool         ok     = false;

    if (source == eTokenNone) {   // notes §3
        printf("No GivEnergy API token saved yet. Make one at https://givenergy.cloud/account-settings/api-tokens\n"
               "(it needs the api:inverter scopes). It is kept in your login Keychain, nowhere else.\n");

        if (readpassphrase("Paste the token (not shown): ", token, sizeof(token), RPP_REQUIRE_TTY) == NULL) {
            fprintf(stderr, "No terminal to ask on: set GIVENERGY_TOKEN instead\n");
            return false;
        }
        token_trim(token);
        source = (token[0] != '\0') ? eTokenTyped : eTokenNone;

        if (source == eTokenTyped) {   // saved as entered, before any request
            token_save(token);
        }
    }

    if (source == eTokenNone || !ge_api_init(token)) {
        memset(token, 0, sizeof(token));
        return false;
    }
    memset(token, 0, sizeof(token));   // libcurl's header has its own copy

    if (strcmp(command, "discover") == 0 || !archive_get_meta("inverter_serial", serial, sizeof(serial))) {
        ok = fetch_discover(options);
    } else {
        ok = true;
    }

    if (ok && !ge_api_token_refused() && strcmp(command, "fetch") == 0) {
        ok = fetch_history(options);
    }

    if (ge_api_token_refused()) {
        fprintf(stderr, "GivEnergy refused the token: check it, or run forget-token and enter another\n");
        ok = false;
    }
    printf("GivEnergy: %ld request%s made\n", ge_api_request_count(), (ge_api_request_count() == 1) ? "" : "s");
    ge_api_shutdown();
    return ok;
}

// notes §4: `typedKey` when octopus-setup has just asked for it
static bool run_octopus(const char * typedKey) {
    char key[256];
    bool typed = (typedKey != NULL);

    if (typed) {
        snprintf(key, sizeof(key), "%s", typedKey);
        octopus_key_save(OCTO_CURRENT, key); // saved as entered, before any request
    } else if (octopus_key_lookup(OCTO_CURRENT, key, sizeof(key)) == eTokenNone) {
        return true;                         // not set up: nothing to do
    }

    if (!octo_init(key)) {
        memset(key, 0, sizeof(key));
        return false;
    }
    octo_fetch(OCTO_CURRENT);

    if (octo_key_refused()) {
        fprintf(stderr, "Octopus refused the key: check it, or run octopus-setup again\n");
    }

    if (!typed && octopus_key_lookup(OCTO_OLDER, key, sizeof(key)) != eTokenNone) {   // notes §4
        octo_shutdown();

        if (octo_init(key)) {
            octo_fetch(OCTO_OLDER);
        }
    }
    memset(key, 0, sizeof(key));
    printf("Octopus: %ld request%s made\n", octo_request_count(), (octo_request_count() == 1) ? "" : "s");
    octo_shutdown();
    return true;
}

// notes §5: MyEnergi is set up in the app; here it is only fetched
static bool run_myenergi(void) {
    char key[256];
    char hub[24];

    if (  !archive_get_meta("myenergi_hub", hub, sizeof(hub)) || hub[0] == '\0'
       || myenergi_key_lookup(key, sizeof(key)) == eTokenNone) {
        return true;   // not set up
    }

    if (!me_init(hub, key)) {
        memset(key, 0, sizeof(key));
        return false;
    }
    memset(key, 0, sizeof(key));
    me_fetch();

    if (me_key_refused()) {
        fprintf(stderr, "MyEnergi refused the key: check it, or enter another in the app\n");
    }
    me_shutdown();
    return true;
}

static bool octopus_setup(void) {
    char account[32];
    char key[256];
    bool ok;

    printf("Octopus account number (A-XXXXXXXX, on your bill): ");
    fflush(stdout);

    if (fgets(account, sizeof(account), stdin) == NULL) {
        return false;
    }
    token_trim(account);

    for (char * c = account; *c != '\0'; c++) {
        *c = (*c >= 'a' && *c <= 'z') ? (char)(*c - 32) : *c;

        if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-')) {
            fprintf(stderr, "That does not look like an account number\n");
            return false;
        }
    }

    if (readpassphrase("Octopus API key (not shown): ", key, sizeof(key), RPP_REQUIRE_TTY) == NULL) {
        fprintf(stderr, "No terminal to ask on\n");
        return false;
    }
    token_trim(key);
    archive_set_meta("octopus_account", account);
    ok = run_octopus(key);
    memset(key, 0, sizeof(key));
    return ok;
}

int main(int argc, char ** argv) {
    const char *  command = (argc > 1) ? argv[1] : NULL;
    char          archivePath[1024];
    char          serial[64];
    tFetchOptions options = {0};
    bool          ok      = false;

    prefs_init(GE_APP_NAME);
    support_path(archivePath, sizeof(archivePath), GE_ARCHIVE_FILE);

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--page-size") == 0 && i + 1 < argc) {
            prefs_set_int(PREF_PAGE_SIZE, atol(argv[++i]));
        } else if (strcmp(argv[i], "--archive") == 0 && i + 1 < argc) {
            snprintf(archivePath, sizeof(archivePath), "%s", argv[++i]);
        } else if (strcmp(argv[i], "-v") == 0) {
            options.verbose = true;
        } else {
            usage();
            return 2;
        }
    }

    options.pageSize = (int)prefs_get_int(PREF_PAGE_SIZE, DEFAULT_PAGE_SIZE);

    if (command == NULL || strcmp(command, "help") == 0 || strcmp(command, "-h") == 0) {
        usage();
        return (command == NULL) ? 2 : 0;
    }

    if (strcmp(command, "version") == 0) {
        printf("%s %s\n", GE_APP_NAME, GE_VERSION);
        return 0;
    }

    if (strcmp(command, "forget-token") == 0) {
        ok = token_forget();
        printf(ok ? "The saved token is gone.\n" : "Could not remove the token from the Keychain.\n");
        return ok ? 0 : 1;
    }

    if (strcmp(command, "forget-octopus") == 0) {
        ok = octopus_key_forget(OCTO_CURRENT);
        printf(ok ? "The saved Octopus key is gone.\n" : "Could not remove the key from the Keychain.\n");
        return ok ? 0 : 1;
    }

    if (!archive_open(archivePath)) {
        return 1;
    }

    if (strcmp(command, "status") == 0) {
        time_t resume = fetch_resume_at();

        printf("Archive: %s\nGivEnergy requests today: %d%s\n", archivePath, archive_requests_today(GE_SERVICE_GIVENERGY),
               (resume > time(NULL)) ? " (daily limit reached)" : "");

        if (archive_get_meta("inverter_serial", serial, sizeof(serial))) {
            print_summary(GE_KIND_ENERGY_FLOWS, serial);
            print_summary(GE_KIND_DATA_POINTS, serial);
        } else {
            printf("No inverter yet: run `givarchiver fetch`\n");
        }
        print_summary(OCTO_KIND_IMPORT, NULL);
        print_summary(OCTO_KIND_EXPORT, NULL);
        print_summary(OCTO_KIND_RATES, NULL);
        print_summary(ME_KIND_MINUTES, NULL);
        ok = true;
    } else if (strcmp(command, "discover") == 0) {
        ok = run_online(command, &options);
    } else if (strcmp(command, "fetch") == 0) {
        ok = run_online(command, &options);
        ok = run_octopus(NULL) && ok;
        ok = run_myenergi() && ok;
        ci_fetch();   // public; needs the Octopus region
    } else if (strcmp(command, "octopus-setup") == 0) {
        ok = octopus_setup();
    } else {
        usage();
    }
    archive_close();
    return ok ? 0 : 1;
}
