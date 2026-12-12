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

#ifndef __TOKEN_H__
#define __TOKEN_H__

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    eTokenNone,
    eTokenFromEnvironment,
    eTokenFromKeychain,
    eTokenTyped            // just asked for (window or terminal); saved once the API accepts it
} tTokenSource;

// The API token: $GIVENERGY_TOKEN, else the Keychain. eTokenNone when neither has one: the caller asks.
tTokenSource token_lookup(char * out, size_t outSize);
void token_trim(char * token);   // a pasted token's stray spaces and line ends

// Saves a typed token in the login Keychain (as soon as it is entered).
bool token_save(const char * token);
bool token_forget(void);

// The Octopus API key, the same way: $OCTOPUS_API_KEY, else the Keychain.
tTokenSource octopus_key_lookup(char * out, size_t outSize);
bool octopus_key_save(const char * key);
bool octopus_key_forget(void);

// The MyEnergi API key (its user name, the hub serial, is in the archive's meta): $MYENERGI_API_KEY, else the Keychain.
tTokenSource myenergi_key_lookup(char * out, size_t outSize);
bool myenergi_key_save(const char * key);
bool myenergi_key_forget(void);

// Every key at once, from one Keychain read (notes §6). Clear it after use.
typedef struct {
    tTokenSource givenergy, octopus, myenergi;
    char         givenergyKey[1024];
    char         octopusKey[256];
    char         myenergiKey[256];
    int          keychainError;   // 0, or the Keychain's error when it could not be read (token.c notes §8)
    int          keychainStatus;  // the Keychain's answer as it came, errSecItemNotFound included
} tCredentials;

void credentials_lookup(tCredentials * out);

#endif // __TOKEN_H__
