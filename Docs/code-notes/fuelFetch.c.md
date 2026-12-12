# fuelFetch.c

UK pump prices, for pricing the petrol car the EV is compared with.

## 1. Where they come from (2026-12-12)

The Department for Energy Security and Net Zero publishes average UK pump prices every week ("Weekly road fuel
prices", accredited official statistics), as a CSV of 2018 onwards. The CSV's address changes with each week's
edition, so `fuel_fetch()` first asks GOV.UK's content API for the publication
(`/api/content/government/statistics/weekly-road-fuel-prices`) and takes the attachment whose URL ends `.csv` and
whose title has "2018", on `assets.publishing.service.gov.uk` only. The CSV is stored whole as kind `fuel-prices`,
replacing the last one. Public, no key; at most once in six days (two requests), counted as service `fuel`.

## 2. Monthly means (2026-12-12)

`fuel_months()` reads the rows (`dd/mm/yyyy`, then unleaded petrol in pence a litre) and averages each calendar
month's weeks, by the week's date. Prices outside 50-400p are taken as a misread row and skipped.
