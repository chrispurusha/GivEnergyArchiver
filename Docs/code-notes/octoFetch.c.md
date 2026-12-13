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

Since 2026-12-12 the run of empty months stops the walk only when the meter's start is unknown. When the account's
agreements give the date supply began, every month back to it is asked once: an owner's meter reported nothing for
three months in late 2024, with readings on either side possible, and the old rule never asked the 2022-2024 months.
Months found empty are recorded as empty and not asked again.

## 6. Day and night rates

Intelligent Octopus Go's later tariffs publish no standard unit rates at all (the list is empty) but a day rate and
a night rate, with no times; the times are the product's off-peak window (`analysis.c` notes §2). So for a
single-register tariff, day and night rates are fetched for each month whose standard list came back empty, and
only then.

## 7. An older account (removed 2026-12-12)

A second account number and key for readings from before a change of account. The owner's account turned out to
have been the same one throughout (the missing years were never on a half-hourly feed: §10), so the slot did
nothing and was taken out, with its menu items, dialog and Keychain field. A Keychain item that still has an
`octopus-older` line loses it at the next save.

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

## 10. Register readings from the GraphQL API (2026-12-12)

The REST API gives half hours only from when the meter's half-hourly feed began (December 2024 for the owner's
meters, though the account and its meters go back to April 2022). Octopus's GraphQL API, the one its own app uses,
also has each meter's register readings: the running total, mostly once a month, back to the start of supply.

Each fetch, after the half-hourly walk: `obtainKrakenToken` with the API key in the POST body (never a header or
URL), then one query with the token as the `Authorization` header (Basic is held back for that request) for every
meter point's meters, inactive ones too, with their `consumptionUnits` and newest 100 readings. The answer is
stored whole as kind `octopus-readings`, key `-`, and replaced each time: two requests a fetch. A meter with more
than 100 readings (about 2030 at monthly readings) is reported; paging them is for then.

## 11. Readings into calendar months (2026-12-12)

`octo_register_history()` turns the stored answer into kWh by calendar month for import, export and gas, used by
the analysis (notes §13 there) and the DATA bar (`worker.c` notes §14):

- Only the meter's own readings (`source` SMART_METER), none quarantined. Customer, estimated and data-collector
  readings were where the owner's odd values were.
- Sorted, one a day (the later), and never going down: a reading below the last one kept is dropped.
- A reading is dropped when the rate to it is more than 2.5 times the fastest rate between any other two readings
  at least five days apart: a reading that would mean several times the meter's busiest month is a fault.
- Each interval's kWh is spread evenly over its days and summed by month; `days` says how many days of the month
  lie between two readings. Gas counted in m3 (`consumptionUnits` "m³") is converted as `analysis.c` does.

Against the half hours where both exist the months agree within a few per cent; the difference is the readings
falling part way through a month, not on the 1st.

## 12. The bills' kWh (2026-12-12)

The meter readings can have gaps of months (the owner's import meter sent none for most of 2024) while Octopus
still billed every month, on readings that never reached the API. Each energy charge on the account
(`transactions`, type `ENERGY_CHARGES`) carries the kWh billed for its period, so each fetch, with the same token
as the readings, stores every page of charges (100 a page, at most 20) as kind `octopus-bills`, replacing the last
set.

`octo_bill_history()` reads them like the readings (§11): "Electricity" charges are import or export by
`isExport`, "Gas" is gas (kWh already, converted if ever in m3); other charges, such as public charging, and
reversed charges are skipped. Each charge's kWh is spread evenly over its days, both ends included. Where two
charges cover the same day, the later posted one wins, so a re-bill replaces what it corrects. Where both exist the
billed months agree with the readings.

## 13. Public charging on the bills (2026-12-13)

The bills query now takes every transaction, not only energy charges, with each one's amount, so that the
public charging Octopus bills (Electroverse: "EV Charging on Electroverse") is seen. Those charges carry no kWh;
`octo_bill_history()` sums their amounts by the month posted into `publicPence`. Payments and the rest are stored
with the page and ignored.
