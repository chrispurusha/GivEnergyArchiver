# givarchiver.c notes

The command line front end, `build/givarchiver` (`./tools/do-tools`): the same fetch code as the application, for
scheduled runs and for testing without the window. The application is the main way in.

## 1. No daily budget of its own (2026-12-12)

The tool had one (`--budget N`, default 100) until GivEnergy's own daily cap turned up; it now goes by GivEnergy's
429 and its `Retry-After` instead (`fetch.c` notes §7). `status` says when the limit is in force. `-v` prints the
rate-limit headers of every answer.

## 2. First run

`fetch` finds the inverter first when the archive has none (one request), so a first run is just `givarchiver
fetch`. A token typed at the prompt is saved in the Keychain only once a request has succeeded with it
(`token.c` notes §2).

## 3. Asking for the token at the terminal

With nothing in `$GIVENERGY_TOKEN` or the Keychain, the tool asks with `readpassphrase()`: echo off, read from the
terminal itself (`RPP_REQUIRE_TTY`), so the token is not left on screen or in a pipe. With no terminal (a scheduled
run) it refuses and says to set `$GIVENERGY_TOKEN`. The application asks in a dialog instead (`misc.mm` notes §1).

## 4. Octopus

`fetch` does GivEnergy and then, once `octopus-setup` has been run, Octopus. `octopus-setup` asks for the account
number (letters, digits and dashes only, as it goes into a URL) and the key with no echo, and saves the key at
once. A 401 or 403 from Octopus is reported.

## 5. MyEnergi

Set up in the app only (the hub serial and key dialog); `fetch` then fetches it too, with the key from the
Keychain or `$MYENERGI_API_KEY`, and `status` lists the zappi's days.

`fetch` also reads the meters' monthly register readings from Octopus's GraphQL API (`octoFetch.c` notes §10).
