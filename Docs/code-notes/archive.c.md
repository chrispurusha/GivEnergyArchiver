# archive.c notes

## 1. Raw pages plus a ledger (2026-12-12)

The archive keeps every API answer whole (`pages`), keyed by endpoint, serial, date and page, and a ledger of what
is held (`days`: missing, partial with the pages so far, complete, empty). Parsing into analysis tables is a later,
separate step that reads `pages`: a mistake in it can then be fixed and rerun without spending a single request,
and fields the first parser ignored are still there. `requests` counts requests per service and UTC day (§3). `meta` holds the inverter serial and commission date. WAL mode lets a reader query while a fetch runs.

## 2. JSON through SQLite

SQLite's `json_extract()` reads the few values the walk needs (`meta.last_page`, `meta.total`, the serial), so the
tool needs no JSON library. A body that is not JSON (an HTML error page) makes it return nothing, which the caller
treats as absent.

## 3. Requests per service

Rows are keyed `octopus:YYYY-MM-DD` for Octopus and by the bare date for GivEnergy, which is how GivEnergy's rows
were written before Octopus was added, so an older archive's counts still read. They are a record, not a limit
(`fetch.c` notes §7).

## 4. Export

`VACUUM INTO` writes a compact copy of the whole archive while it is open, in one file. Credentials are not in the
archive (they are in each Mac's Keychain), so the copy carries none; it does carry the household's readings, the
inverter serial and the Octopus account number, so it is the owner's to keep private.

## 5. Merging another archive

Import attaches the other file, checks it has the archive's tables, and in one transaction takes from it each day
(or month) it holds better than this one: complete or empty beats part held beats missing. A day taken has its own
pages replaced by the other's, so pages cut at different page sizes never mix. Pages with no ledger row (the device
list, the Octopus account) are taken when the other's copy is newer. Meta keys this archive lacks are added; when
GivEnergy's limit lifts is per Mac and is not copied, nor are the request counts. Merging the same file twice adds
nothing, so two Macs can fetch and swap archives either way.

## 6. Day states for the coverage chart

`archive_day_states()` reads day rows (`YYYY-MM-DD`) and month rows (`YYYY-MM`, how Octopus readings are
fetched), a month filling each of its days. With no serial it takes the best state across every serial: Octopus
keys a month by meter, and a meter exchange leaves two meters' months.
