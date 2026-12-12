# octoFetch.c notes

Octopus Energy's REST API: the account, the rates of every tariff period, and each meter's half-hourly readings.
The plan is `Docs/design.md` §7.

## 1. Two hosts (2026-12-12)

Octopus's developer docs moved to `developer.oegb-kraken.energy`, and their examples now call
`api.oegb-kraken.energy`; every client written before uses `api.octopus.energy`. The fetch tries the old host and
switches to the new one for the rest of the run if the old one cannot be reached. `next` links in answers are
followed only to one of those two hosts, so a page cannot send the key elsewhere.

## 2. Reading the account

`GET accounts/{number}/` is stored whole on every run (it is one request, and the agreements change when the
tariff does). From it: each property's electricity meter points, each with its MPAN, `is_export`, meter serials and
agreements. A meter point's earliest agreement is the floor of its meters' walks. Gas meter points are read the
same way (§8).

## 3. Rates by month, without the key

The rate endpoints are public, so they are fetched without credentials. Each tariff period is walked a month at a
time from its end (or now) back to its start, so an open Agile tariff costs one request per new month rather
than its whole history each run. The product code is the tariff code without its `E-1R-` prefix and region letter.

## 4. A cap per run

No REST limit is documented. A run stops at 3,000 requests, which covers several years of readings and rates, and
carries on next time; a 429 waits for `Retry-After` (or 30 s) once, and stops if the wait is over two minutes.

## 5. Where a meter's history starts

Readings are walked from this month back to the meter point's first agreement. A replaced meter keeps its own
serial with its own months, so an old meter shows empty recent months before its data; three empty months in a row
end a walk only after data has been seen.

## 6. Day and night rates

Intelligent Octopus Go's later tariffs publish no standard unit rates at all (the list is empty) but a day rate and
a night rate, with no times; the times are the product's off-peak window (`analysis.c` notes §2). So for a
single-register tariff, day and night rates are fetched for each month whose standard list came back empty, and
only then.

## 7. An older account

An Octopus API key belongs to one login and reads only its accounts, and an account gives readings only for its own
time on supply. After a change of account the earlier readings need the earlier account and its key, so there is a
second slot (`OCTO_OLDER`): account number in meta `octopus_account_older`, key in the Keychain as
`octopus-api-key-older`. Its months are keyed `<account>:<mpan>/<serial>`, so that months the current account found
empty are still asked of it; a month the current account already holds complete is skipped. The analysis takes one
reading a half hour whichever account gave it (`an_oct` groups by slot), so an overlap is not counted twice.

## 8. Gas (2026-12-12)

The account's `gas_meter_points` are read like the electricity ones: the MPRN in place of the MPAN, its meters and
agreements. Readings go to `octopus-gas` by month (`/gas-meter-points/{mprn}/meters/{serial}/consumption/`), and a
gas tariff's rates (`/products/{p}/gas-tariffs/{t}/standard-unit-rates/` and `standing-charges/`) to
`octopus-rates` beside the electricity ones. The readings are stored as the meter gives them: a SMETS2 meter reports
cubic metres, a SMETS1 kWh, and nothing in the answer says which (`analysis.c` notes §10 decides).

## 9. The baseline tariff (2026-12-12)

The case study's baseline is a year on a plain tariff with no panels or battery. Flexible Octopus
(`VAR-22-11-01`), the variable tariff that follows the price cap, is that tariff; its unit rates and standing
charges, electricity and gas, for the household's region (the letter at the end of its own tariff codes, kept in
meta `octopus_region`) are public, and each list's whole history since November 2022 fits one page. So all four are
fetched afresh on every run (four requests, no key) into `octopus-baseline`, keyed `E/standard-unit-rates`,
`E/standing-charges`, `G/...`.
