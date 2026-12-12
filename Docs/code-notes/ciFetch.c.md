# ciFetch.c notes

The grid's carbon intensity for the household's region, from the National Grid ESO Carbon Intensity API
(`api.carbonintensity.org.uk`), for the case study's emissions (`Docs/design.md` §10). Public: no key, no account.

## 1. What is fetched (2026-12-12)

`GET /regional/intensity/{from}/{to}/regionid/{id}`: each half hour's `intensity.forecast` in gCO2/kWh and the
generation mix, for one of the fourteen regions. The regional series is a forecast (there is no regional
"actual"), kept from May 2018. A whole month comes back in one answer (about 1,490 half hours, a few hundred KB),
stored as one page under `carbon-intensity`, keyed by region id, by month. A month is complete once it is over.

## 2. The region without the address

The API takes a postcode or a region id. The region id is worked out from the Octopus tariff's region letter (the
GSP group, meta `octopus_region`, `octoFetch.c` notes §9), so no part of the address is sent anywhere.

## 3. How far back

Newest month first, back to the oldest month anything else in the archive covers (Octopus readings, GivEnergy,
the zappi), not before May 2018. About sixty months the first time, then one a run; 0.2 s apart.

## 4. The month's bounds

`from` is the first of the month at 00:30Z and `to` the first of the next at 00:00Z: the API returns the half hour
*ending* after `from`, so a 00:00Z start would bring in the last half hour of the month before.
