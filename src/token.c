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
// Notes: Docs/code-notes/token.c.md - "// notes §k" refers there.

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <pthread.h>
#include <stdio.h>

#include "report.h"
#include <stdlib.h>
#include <string.h>

#include "geDefs.h"
#include "token.h"

#define KEYCHAIN_BUNDLE    "credentials"   // notes §6: one item holding every key
#define BUNDLE_SIZE        (4096)

typedef enum {
    eCredGivEnergy,
    eCredOctopus,
    eCredMyEnergi,
    eCredCount
} tCredential;

static const struct {
    const char * field;        // the name in the bundle
    const char * environment;  // the variable standing in for it, if any
} kCredentials[eCredCount] = {
    {"givenergy", "GIVENERGY_TOKEN" },
    {"octopus",   "OCTOPUS_API_KEY" },
    {"myenergi",  "MYENERGI_API_KEY"},
};

static void trim(char * s) {
    size_t len = strlen(s);

    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
}

static CFMutableDictionaryRef keychain_query(const char * accountName) {   // notes §1
    CFMutableDictionaryRef query   = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                               &kCFTypeDictionaryValueCallBacks);
    CFStringRef            service = CFStringCreateWithCString(NULL, GE_APP_NAME, kCFStringEncodingUTF8);
    CFStringRef            account = CFStringCreateWithCString(NULL, accountName, kCFStringEncodingUTF8);

    CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query, kSecAttrService, service);
    CFDictionarySetValue(query, kSecAttrAccount, account);
    CFRelease(service);
    CFRelease(account);
    return query;
}

static bool keychain_read_once(const char * accountName, char * out, size_t outSize, OSStatus * status) {
    CFMutableDictionaryRef query  = keychain_query(accountName);
    CFTypeRef              result = NULL;
    bool                   found  = false;
    OSStatus               answer;

    CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(query, kSecMatchLimit, kSecMatchLimitOne);
    answer = SecItemCopyMatching(query, &result);

    if (status != NULL) {
        *status = answer;
    }

    if (answer == errSecSuccess && result != NULL) {
        CFIndex length = CFDataGetLength((CFDataRef)result);

        if ((size_t)length < outSize) {
            memcpy(out, CFDataGetBytePtr((CFDataRef)result), (size_t)length);
            out[length] = '\0';
            found       = (length > 0);
        }
        CFRelease(result);
    }
    CFRelease(query);
    return found;
}

static bool keychain_write(const char * accountName, const char * label, const char * value) {
    CFMutableDictionaryRef query = keychain_query(accountName);
    CFDataRef              data  = CFDataCreate(NULL, (const UInt8 *)value, (CFIndex)strlen(value));
    CFStringRef            text  = CFStringCreateWithCString(NULL, label, kCFStringEncodingUTF8);
    OSStatus               status;

    SecItemDelete(query);
    CFDictionarySetValue(query, kSecValueData, data);
    CFDictionarySetValue(query, kSecAttrLabel, text);
    status = SecItemAdd(query, NULL);
    CFRelease(text);
    CFRelease(data);
    CFRelease(query);

    if (status != errSecSuccess) {
        report("Could not save to the Keychain (error %d)", (int)status);
    }
    return status == errSecSuccess;
}

static void keychain_may_ask(bool may) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"   // the login keychain has no newer way
    SecKeychainSetUserInteractionAllowed(may);
#pragma clang diagnostic pop
}

// `status` (may be NULL) gets the Keychain's answer: errSecItemNotFound is the only safe "nothing there" (notes §7)
// notes §10: read without asking; if macOS must ask and its permission does not last, save the item as this build's own
static bool keychain_read_status(const char * accountName, char * out, size_t outSize, OSStatus * status) {
    static pthread_mutex_t lock   = PTHREAD_MUTEX_INITIALIZER;   // the setting is the whole process's
    OSStatus               answer = errSecSuccess;
    bool                   found  = false;

    pthread_mutex_lock(&lock);
    keychain_may_ask(false);
    found = keychain_read_once(accountName, out, outSize, &answer);
    keychain_may_ask(true);

    if (answer != errSecSuccess && answer != errSecItemNotFound) {
        found = keychain_read_once(accountName, out, outSize, &answer);

        if (found) {
            char     again[BUNDLE_SIZE] = "";
            OSStatus silent             = errSecSuccess;

            keychain_may_ask(false);
            keychain_read_once(accountName, again, sizeof(again), &silent);
            keychain_may_ask(true);
            memset(again, 0, sizeof(again));

            if (silent != errSecSuccess && !keychain_write(accountName, GE_APP_NAME " keys", out)) {
                keychain_write(accountName, GE_APP_NAME " keys", out);   // once more, rather than lose the keys
            }
        }
    }
    pthread_mutex_unlock(&lock);

    if (status != NULL) {
        *status = answer;
    }
    return found;
}

static bool keychain_read(const char * accountName, char * out, size_t outSize) {
    return keychain_read_status(accountName, out, outSize, NULL);
}

static bool keychain_forget(const char * accountName) {
    CFMutableDictionaryRef query  = keychain_query(accountName);
    OSStatus               status = SecItemDelete(query);

    CFRelease(query);
    return status == errSecSuccess || status == errSecItemNotFound;
}

// ---- the bundle: "field=value" lines (notes §6) ----

static bool field_get(const char * bundle, tCredential which, char * out, size_t outSize) {
    size_t       nameLength = strlen(kCredentials[which].field);
    const char * line       = bundle;

    while (line != NULL && *line != '\0') {
        const char * end    = strchr(line, '\n');
        size_t       length = (end != NULL) ? (size_t)(end - line) : strlen(line);

        if (length > nameLength && strncmp(line, kCredentials[which].field, nameLength) == 0 && line[nameLength] == '=') {
            size_t valueLength = length - nameLength - 1;

            if (valueLength == 0 || valueLength >= outSize) {
                return false;
            }
            memcpy(out, line + nameLength + 1, valueLength);
            out[valueLength] = '\0';
            return true;
        }
        line = (end != NULL) ? end + 1 : NULL;
    }
    return false;
}

static void bundle_compose(char values[eCredCount][1024], char * bundle, size_t bundleSize) {
    size_t used = 0;

    bundle[0] = '\0';

    for (int i = 0; i < eCredCount; i++) {
        if (values[i][0] != '\0' && used < bundleSize) {
            used += (size_t)snprintf(bundle + used, bundleSize - used, "%s=%s\n", kCredentials[i].field, values[i]);
        }
    }
}

static bool bundle_write(char values[eCredCount][1024]) {
    char bundle[BUNDLE_SIZE];
    bool empty = true;
    bool ok;

    for (int i = 0; i < eCredCount; i++) {
        empty = empty && (values[i][0] == '\0');
    }

    if (empty) {
        return keychain_forget(KEYCHAIN_BUNDLE);
    }
    bundle_compose(values, bundle, sizeof(bundle));
    ok = keychain_write(KEYCHAIN_BUNDLE, GE_APP_NAME " keys", bundle);
    memset(bundle, 0, sizeof(bundle));
    return ok;
}

static bool bundle_read(char * bundle, size_t bundleSize) {
    bundle[0] = '\0';
    return keychain_read(KEYCHAIN_BUNDLE, bundle, bundleSize);
}

static void bundle_values(const char * bundle, char values[eCredCount][1024]) {
    memset(values, 0, sizeof(char[eCredCount][1024]));

    for (int i = 0; i < eCredCount; i++) {
        field_get(bundle, (tCredential)i, values[i], sizeof(values[i]));
    }
}

static tTokenSource lookup(const char * bundle, tCredential which, char * out, size_t outSize) {
    const char * fromEnv = (kCredentials[which].environment != NULL) ? getenv(kCredentials[which].environment) : NULL;

    if (fromEnv != NULL && fromEnv[0] != '\0') {
        snprintf(out, outSize, "%s", fromEnv);
        trim(out);
        return eTokenFromEnvironment;
    }

    if (field_get(bundle, which, out, outSize)) {
        return eTokenFromKeychain;
    }
    out[0] = '\0';
    return eTokenNone;
}

static tTokenSource lookup_one(tCredential which, char * out, size_t outSize) {
    char         bundle[BUNDLE_SIZE] = "";
    const char * fromEnv             = (kCredentials[which].environment != NULL) ? getenv(kCredentials[which].environment) : NULL;
    tTokenSource source;

    if (fromEnv == NULL || fromEnv[0] == '\0') {   // the Keychain only when the environment has nothing
        bundle_read(bundle, sizeof(bundle));
    }
    source = lookup(bundle, which, out, outSize);
    memset(bundle, 0, sizeof(bundle));
    return source;
}

static bool save_one(tCredential which, const char * value, const char * label) {
    static char values[eCredCount][1024];
    char        bundle[BUNDLE_SIZE];
    bool        ok;
    OSStatus    status = errSecSuccess;

    bundle[0] = '\0';

    // notes §7: write only over what was read; a failed read would otherwise lose every other key
    if (!keychain_read_status(KEYCHAIN_BUNDLE, bundle, sizeof(bundle), &status) && status != errSecItemNotFound) {
        memset(bundle, 0, sizeof(bundle));
        report("Could not read the Keychain (error %d), so nothing was saved and the other keys are kept. If macOS asked "
               "for access, choose Always Allow and enter it again.", (int)status);
        return false;
    }
    bundle_values(bundle, values);
    memset(bundle, 0, sizeof(bundle));
    snprintf(values[which], sizeof(values[which]), "%s", (value != NULL) ? value : "");
    ok        = bundle_write(values);
    memset(values, 0, sizeof(values));

    if (ok && value != NULL) {
        report("%s saved in your login Keychain.", label);
    }
    return ok;
}

void credentials_lookup(tCredentials * out) {   // notes §6: one Keychain read for every key
    char     bundle[BUNDLE_SIZE] = "";
    OSStatus status              = errSecSuccess;

    // notes §8: a read that fails is not "no keys"; say so, so nothing asks for them again
    if (!keychain_read_status(KEYCHAIN_BUNDLE, bundle, sizeof(bundle), &status) && status != errSecItemNotFound) {
        bundle[0] = '\0';
    }
    out->keychainStatus = (int)status;
    out->keychainError  = (status == errSecSuccess || status == errSecItemNotFound) ? 0 : (int)status;
    out->givenergy      = lookup(bundle, eCredGivEnergy, out->givenergyKey, sizeof(out->givenergyKey));
    out->octopus        = lookup(bundle, eCredOctopus, out->octopusKey, sizeof(out->octopusKey));
    out->myenergi       = lookup(bundle, eCredMyEnergi, out->myenergiKey, sizeof(out->myenergiKey));
    memset(bundle, 0, sizeof(bundle));
}

tTokenSource token_lookup(char * out, size_t outSize) {
    return lookup_one(eCredGivEnergy, out, outSize);
}

void token_trim(char * token) {
    trim(token);
}

bool token_save(const char * token) {
    return save_one(eCredGivEnergy, token, "GivEnergy API token");
}

bool token_forget(void) {
    return save_one(eCredGivEnergy, NULL, NULL);
}

tTokenSource octopus_key_lookup(char * out, size_t outSize) {   // notes §3
    return lookup_one(eCredOctopus, out, outSize);
}

bool octopus_key_save(const char * key) {
    return save_one(eCredOctopus, key, "Octopus API key");
}

bool octopus_key_forget(void) {
    return save_one(eCredOctopus, NULL, NULL);
}

tTokenSource myenergi_key_lookup(char * out, size_t outSize) {   // notes §4
    return lookup_one(eCredMyEnergi, out, outSize);
}

bool myenergi_key_save(const char * key) {
    return save_one(eCredMyEnergi, key, "MyEnergi API key");
}

bool myenergi_key_forget(void) {
    return save_one(eCredMyEnergi, NULL, NULL);
}
