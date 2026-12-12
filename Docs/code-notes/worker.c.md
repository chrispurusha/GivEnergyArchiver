# worker.c notes

## 1. One thread owns the archive and the network (2026-12-12)

The worker thread opens the archive and is the only thread that ever touches SQLite or libcurl. The window posts
commands (fetch, refresh, quit) and reads a copy of `tWorkerState` under a mutex. A stop is a flag that the fetch
loop checks before every request (`fetch.c` notes §6), so it takes effect within one request.

## 2. Coverage while a fetch runs

Each progress line goes into the log, and if more than a second has passed since the last refresh the worker
reads the archive's summary and coverage again, on its own thread, between requests. So the bar fills in as days
arrive without a query per line.

## 3. Saving a typed token

As in the command line tool: a token typed in the dialog is saved in the Keychain only once a request with it has
had a 2xx answer, so a mistyped one is not kept. The worker's copy is cleared once libcurl has its header.

## 4. Checking for a saved token

Whether a token is saved is checked when the worker starts and after each command, but not on the once-a-second
refreshes during a fetch. Each Keychain read of an item made by an earlier (ad-hoc signed) build can raise macOS's
access prompt, and a prompt a second would be unusable.

## 5. One request, two services

A fetch request carries the GivEnergy token and the Octopus key (either may be empty) and, from the setup dialog,
a new account number. GivEnergy runs first, then Octopus unless the run was stopped; each credential is cleared once
its client holds it, and a typed one is saved only if its own service accepted it.

## 6. The analysis

Built on the worker, which owns the archive: at start, after every fetch and import, and on Recalculate. It takes
a few seconds over a couple of years of half hours; `analysing` lets the window say so. The result is copied into
the window's snapshot with everything else.

## 7. Exports and imports

They run between fetches on the worker, since they use the archive's connection; asked for during a fetch, they
are refused with a line in the log.

## 8. MyEnergi

Third in a fetch, after Octopus: the hub serial comes from meta (set from the dialog), the key from the request,
saved once MyEnergi has accepted it. A new hub serial clears the remembered server, so the director is asked again.

## 9. Saving a typed key early

A key typed into Set Up... is saved in the Keychain the moment its service first answers it with a 2xx
(`http.c` notes §4), not when the run ends. A first MyEnergi run walks a year or more at two seconds a day, and
saving at the end left the window saying "key not set" throughout, and lost the key altogether if the app was quit
part way. The GivEnergy token was already saved after its first request.

## 10. Coverage by source

The snapshot carries one row of day states per source (GivEnergy data points, Octopus import readings, MyEnergi
minutes) on one timeline: from commissioning, or before an inverter is known, from the oldest Octopus or MyEnergi
day held, to yesterday.
