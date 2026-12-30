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

A token typed in the dialog is saved in the Keychain when the run begins, before any request (§9). If GivEnergy
answers 401 or 403 the log says the token was refused and the history walk is skipped; Forget Token... and a new
one put it right. The worker's copy is cleared as soon as libcurl's header holds it.

## 4. Checking for a saved token

Whether a token is saved is checked when the worker starts and after each command, but not on the once-a-second
refreshes during a fetch. Each Keychain read of an item made by an earlier (ad-hoc signed) build can raise macOS's
access prompt, and a prompt a second would be unusable.

## 5. One request, two services

A fetch request carries the GivEnergy token and the Octopus key (either may be empty) and, from the setup dialog,
a new account number. GivEnergy runs first, then Octopus unless the run was stopped; each credential is cleared once
its client holds it; a typed one has already been saved (§9).

## 6. The analysis

Built on the worker, which owns the archive: at start, after every fetch and import, and on Recalculate. It takes
a few seconds over a couple of years of half hours; `analysing` lets the window say so. The result is copied into
the window's snapshot with everything else.

## 7. Exports and imports

They run between fetches on the worker, since they use the archive's connection; asked for during a fetch, they
are refused with a line in the log.

## 8. MyEnergi

Third in a fetch, after Octopus: the hub serial comes from meta (set from the dialog), the key from the request,
saved when the run begins (§9). A new hub serial clears the remembered server, so the director is asked again.

## 9. Saving a typed key on entry (2026-12-12, owner)

Every key typed into a Set Up... dialog is saved in the Keychain as the run begins, before any request. It used to
be saved only once its service had answered a request with it with a 2xx, so that a mistyped key was not kept.
That held the key hostage to the service: while GivEnergy's daily limit is in force nothing is sent, so a token
entered then could not be saved until the limit lifted, and an archive brought from another Mac skipped the one
request that used to come first. Now a wrong key is caught the other way: a 401 or 403 (`http.c` notes §4) puts a
line in the log naming the Forget... item that clears it.

## 10. Coverage by source

The snapshot carries one row of day states per source (GivEnergy data points, Octopus import readings, MyEnergi
minutes) on one timeline: from commissioning, or before an inverter is known, from the oldest Octopus or MyEnergi
day held, to yesterday.

## 11. Pending commands (2026-12-12)

The window posts commands to the worker; each waiting command is a bit in `sPending`, and the worker takes Quit
first, then the rest in the enum's order. It used to be one slot that each post overwrote. `worker_fetch` sets
`busy` at once, so the button reads Stop, and posts Fetch; if the window then posted a Refresh before the worker
woke (closing the token dialog gives the window focus back, and focus posts a Refresh) the Fetch was lost and
`busy` was never cleared: the window said "Fetching..." for good with nothing running. The worker is often busy
just after launch, analysing the archive, which made the gap wide.

## 12. Analysed

`analysed` turns true when the first analysis since launch finishes and stays true; the window uses it to tell
"still reading" from "nothing there" (`graphics.c` notes §15).

## 13. Quitting promptly (2026-12-12)

Quitting joins the worker, so whatever it is doing has to end quickly: `worker_quit()` asks the fetch to stop
(waits end, `fetch.c` notes §10; a transfer under way is aborted through `http_set_cancel()`, `http.c` notes §5),
and interrupts an analysis under way with `sqlite3_interrupt()`, which is safe from another thread. The
interrupted analysis is simply abandoned; nothing it builds is kept.

## 14. Days covered by monthly readings (2026-12-12)

On the Octopus row a day with no half hours (not fetched, or none there) that lies between the first and last
import readings used is marked `WORKER_DAY_READINGS`, drawn teal. The readings are parsed again only when a new
answer has been stored (`archive_get_page_time()`), not at every refresh.

## 15. Days covered by bills (2026-12-12)

After the readings (§14), a day still without half hours that lies within the import bills' span (both ends
included) is marked `WORKER_DAY_BILLS`, drawn lilac on the Octopus bar.

## 16. When something goes wrong (2026-12-30)

An analysis is made aside and replaces the last only when it finishes, so a failed or interrupted one no longer
empties the window. If the archive cannot be opened, the reason goes to the log on DATA (it went to stdout, which
nobody sees in an app) and the tabs stop saying that it is being read.
