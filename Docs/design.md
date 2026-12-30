# GivEnergyArchiver - design

A living note: what the archiver is for, what the GivEnergy API offers, and how the history is pieced together.
The list of what to do is `todo.md`; longer notes on the code are in `code-notes/`.

## 1. Purpose

Pull the whole history of a GivEnergy inverter and battery out of the GivEnergy cloud into a local archive, and
from it work out what the system has saved: the cost of the electricity actually bought and sold, against what it
would have cost with no battery, and with no system at all.

GivEnergy first, then Octopus Energy, the supplier, for the metered import and export and the tariff history (§7),
then MyEnergi for the zappi's own charging records (§9) (owner, 2026-12-12).

## 2. The GivEnergy API

From the public reference, <https://givenergy.cloud/docs/api/v1> (v1.54.0, read 2026-12-12).

### 2.1 Access

- Base URL `https://api.givenergy.cloud/v1`.
- `Authorization: Bearer <token>`, with `Accept: application/json` and `Content-Type: application/json` on every
  request (the docs say answers may be wrong without them).
- Tokens are made by the account holder on the portal's API Tokens page (account settings). Each endpoint lists
  the scopes a token needs; the archiver needs `api:inverter:list` and `api:inverter:data`
  (`api:inverter:read` and `api:site:*` for the later extras).
- Every endpoint is marked as needing GivEnergy's subscription: without it the answer is 402. Some (meter data,
  `request-data`) are for approved actors only and may answer 403 to a personal token.

### 2.2 Limits

- **Documented:** 300 requests a minute, shared across all endpoints, in a fixed window from the first request.
  Every answered request counts, whatever its status. Over it: 429. Every answer carries `X-RateLimit-Limit` and
  `X-RateLimit-Remaining`.
- **Observed (2026-12-12):** there is also a daily cap (it was reached after 336 requests in one day) the docs do not mention. After a few hundred requests in a
  day the API answered 429 with `Retry-After` of about ten hours, which is until the day ends. The archiver had a
  daily budget of its own until then; it now relies on GivEnergy's answer instead: it records when the limit lifts,
  shows it, and sends nothing before then, since even refused requests count (`code-notes/fetch.c.md` §7). The
  `X-RateLimit-*` headers are logged once a run, so the size of the cap can be learnt.
- No limit is stated on how far back history goes or on the span of one request.

### 2.3 Pagination

Paginated endpoints take `page` and `pageSize` (default 15; no maximum stated) and answer with `data`, `links`
(`first`, `last`, `prev`, `next`) and `meta` (`current_page`, `last_page`, `per_page`, `total`, ...). A large
`pageSize` matters: at the default 15 a day of data points costs about twenty requests.

### 2.4 Endpoints for history

| Endpoint | Gives | Notes |
|---|---|---|
| `GET communication-device` | The dongle: `serial_number`, `commission_date`, and `inverter` {`serial`, `info` (model, battery, charge rates), `connections` {`batteries`, `meters`}} | Discovery. Paginated |
| `GET inverter/{serial}/data-points/{date}` | Every data packet of one day, local date | The core history. Paginated. Each point: `time` (UTC), `status`; `power` {`solar` {`power`, `arrays[]`}, `grid` {`voltage`, `current`, `power` (W, + export, − import), `frequency`}, `battery` {`percent`, `power` (W, − charging, + discharging), `temperature`}, `consumption` {`power`}, `inverter` {...}}; `today` and `total` {`solar`, `grid` {`import`, `export`}, `battery` {`charge`, `discharge`}, `consumption`, `ac_charge`} in kWh; `is_metered` |
| `POST inverter/{serial}/energy-flows` | Energy between source and sink, kWh, per interval | Body `start_time`, `end_time` (local), `grouping` (0 half-hourly, 1 daily, 2 monthly, 3 yearly, 4 total), `types` (0 PV→home, 1 PV→battery, 2 PV→grid, 3 grid→home, 4 grid→battery, 5 battery→home, 6 battery→grid; empty for all). Not paginated. **Deprecated** (moving to the site). Calculated, not metered |
| `GET inverter/{serial}/events` | Faults and warnings with start and end | Paginated; for explaining gaps |
| `GET inverter/{serial}/meter/data` | A meter's readings between two dates (`address` 1 import/export, 4 EV charger, ...) | Approved actors only; units undocumented |
| `GET ev-charger/{uuid}/meter-data`, `charging-sessions` | A GivEnergy EV charger's readings and sessions | Only with a GivEnergy charger |

`system-data/latest` and `meter-data/latest` give only the present, and are not used.

## 3. The archive

A SQLite file, `~/Library/Application Support/GivEnergyArchiver/archive.sqlite` by default (`--archive PATH`).

- `pages` - every API answer kept whole, keyed by endpoint, inverter serial, date (or month) and page.
- `days` - the ledger: for each endpoint and date, missing / partial (with pages held) / complete / empty.
- `requests` - requests per service and UTC day, for the record.
- `meta` - the inverter serial and commission date, when GivEnergy's limit lifts, the Octopus account number.

Raw answers first, parsed tables later (§5): a parser can then be corrected and rerun without a single request,
and nothing the first parser ignored is lost (`code-notes/archive.c.md` §1).

The archive holds the household's own data. It is never in the repository.

## 4. Fetching: newest first, within the limit

1. **Discover** (first run): `communication-device` gives the inverter serial and the commission date - the floor
   of the history. One request.
2. ~~Energy flows~~, dropped 2026-12-13: GivEnergy refused every request (`code-notes/fetch.c.md` §5).
3. **Data points**, a day at a time from yesterday back to the commission date, every page of each day.

A run stops cleanly when GivEnergy's daily limit is reached (a long 429), or when the API refuses the token; the next run
starts again from the newest gap. A complete day is never fetched twice; a day stopped half way resumes at the
next page; a day the API has nothing for is marked empty. Run it daily (by hand, or later from `launchd`) and the
history fills in backwards while new days are added at the front.

The data points come about once a minute, some 1,450 a day: at `pageSize` 1,500 one request a day (300 if the
larger size is refused; `code-notes/fetch.c.md` §9). Four years then take roughly 1,500 requests: a week or so at
the cap seen so far.

### 4.1 The token

Asked for on the first Fetch History, in a secure field (the command line tool asks at the terminal with no echo),
and saved in the login Keychain as soon as it is entered. `$GIVENERGY_TOKEN` overrides it for scheduled
runs; GivEnergy > Forget Token... removes it. Never in the repository, a log, a URL,
a command line or the archive (`code-notes/token.c.md`).

## 5. Analysis

Built 2026-12-12 (`src/analysis.c`, method in `code-notes/analysis.c.md`). Every half hour is read from the raw
pages afresh each time, so nothing derived is stored and a correction applies to the whole history:

- **Octopus** supplies the metered import and export and the rate in force for every half hour (§7), so no tariff
  needs typing in. Tariffs that publish only a day and a night rate take the night rate in the off-peak window.
- **GivEnergy** says where the energy went inside the house: the house's use and the solar, from the data points'
  running totals, or from the energy flows where those are held. Where both cover a half hour, GivEnergy's grid
  import agrees with Octopus's meter to within a few percent.

For each half hour with both (a **modelled** half hour), the same use is costed three ways:

- **Paid:** import × rate − export × export rate, as metered.
- **Without the battery:** the same solar used in the house first, the rest imported, the surplus exported.
- **Without the system:** all the house's use imported.

The battery's saving is the difference of the first two, the solar's that of the last two. **A typical year** is
the last twelve complete months: what was paid as metered, and the savings over the modelled months, each scaled to
its whole length; the window says "a year" only once all twelve months are modelled. **Car charging** is estimated
from half hours of 5 kW or more of house use (almost all overnight in the owner's data); MyEnergi would make it
exact where it has records (§9).

The charging is grouped into **sessions** (half hours up to an hour apart) and shown in the CAR tab with their kWh,
cost and rate, and the kWh charged by month.

It is shown in the SAVINGS, MONTHS and CAR tabs and exported as CSV (one row per half hour, and the months), for charts
of one's own in a spreadsheet. Still to come: battery cycles and round-trip loss, self-consumption.

## 6. The application

A SynthLib window like the siblings' (GLFW, drawn with Metal, SynthLib's menu bar and dialogs), made from Osmoser's
Xcode project and `do-build`, with tabs (`code-notes/graphics.c.md` §6-§9). Names are hierarchical and the same in
the window and the menus (owner, 2026-12-12): what covers everything first, then one section or menu per source,
each with the same actions.

- **DATA** - pulling the data in:
  - **Fetch History** (Stop while running): every source that is set up, newest first.
  - **GivEnergy**, **Octopus** and **MyEnergi** sections, each with **Set Up...** (the token; the account number
    and key; the hub serial and key), its
    credential's state and requests today, and what is held. GivEnergy's daily limit, once reached, says when it
    lifts.
  - A **coverage chart**, one row per source (GivEnergy days, Octopus months, MyEnergi days) on one timeline,
    coloured held / part held / no data / not fetched.
  - A **log** of each request and what came back.
- **SAVINGS** - the typical year and a bar chart of the last 24 months (paid, without battery, without system).
- **OVER TIME** - the energy cost so far, paid against without battery and without system, and each month's saving; when the savings meet the system's cost; the CO2 saved.
- **MONTHS** - the months behind it as a table.
- **CAR** - the charging sessions, their cost, and kWh charged by month.
- Menus: **File** (Export Archive..., Import Archive..., Export Analysis as CSV..., Show Archive in Finder, Quit),
  **Fetch** (Fetch History, Stop Fetching, Recalculate Savings), **GivEnergy**, **Octopus** and **MyEnergi** (each:
  Set Up..., Forget..., the page where the credential is made), **Help**.

One worker thread owns the archive and the network; the window draws from a copy of its state, so it never waits
on a request (`code-notes/worker.c.md`). The same fetch code builds a command line tool (`tools/givarchiver.c`) for
scheduled runs.

### 6.1 Moving the archive to another Mac

**File > Export Archive...** writes the whole archive as one file; **File > Import Archive...** on the other Mac
merges it in, taking each day or month it holds better (`code-notes/archive.c.md` §4-§5). Merging is safe to repeat
and works either way, so two Macs can both fetch and swap. Credentials stay in each Mac's Keychain and are never in
the file: set each source up once on each Mac.

## 7. Octopus Energy

From Octopus's public developer documentation (REST API, read 2026-12-12; the docs have moved to
`developer.oegb-kraken.energy`). Code in `src/octoFetch.c`.

### 7.1 Access

HTTP Basic with the API key as the user name and no password. The key is in the Octopus dashboard's personal
details (developer settings); the account number is on the bill. The key is kept in the login Keychain like the
GivEnergy token (`$OCTOPUS_API_KEY` overrides); the account number is in the archive's `meta`. Product and rate
endpoints are public and are fetched without the key. No REST rate limit is stated; the archiver stops a run at
3,000 requests and handles 429 like GivEnergy's.

The examples now use `api.oegb-kraken.energy`; the long-standing `api.octopus.energy` is tried first and the new
host if that cannot be reached (`code-notes/octoFetch.c.md` §1). Which is right is checked on the first real run.

### 7.2 What is fetched

| Endpoint | Gives | Archived as |
|---|---|---|
| `GET accounts/{number}/` | Properties, each `electricity_meter_points[]` {`mpan`, `is_export`, `meters[]` {`serial_number`}, `agreements[]` {`tariff_code`, `valid_from`, `valid_to`}} | `octopus-account`, every run |
| `GET electricity-meter-points/{mpan}/meters/{serial}/consumption/` | Half-hourly kWh: `consumption`, `interval_start`, `interval_end`. On an export MPAN, "consumption" is the export | `octopus-import` / `octopus-export`, by month, key `mpan/serial` |
| `GET products/{product}/electricity-tariffs/{tariff}/standard-unit-rates/` (`day-` and `night-unit-rates` for Economy 7), `standing-charges/` | `value_exc_vat`, `value_inc_vat` (p/kWh, p/day), `valid_from`, `valid_to`. Agile: one per half hour; Go: one per change | `octopus-rates`, by month, key `tariff/unit` |

The tariff code is `E-1R-<product>-<region letter>` (`E-2R-` for two registers), so the product is the middle.
Consumption is asked for with `period_from`/`period_to` in UTC (`Z`), `page_size` 25000, `order_by=period`;
answers carry the local offset after a clock change, rates are always UTC.

Intelligent Octopus Go's later tariffs publish no standard unit rates, only a day and a night rate with no times;
those are fetched for any month whose standard list is empty (`code-notes/octoFetch.c.md` §6).

### 7.3 The walk

Newest first, a month per request, like GivEnergy's energy flows: the account, then the rates for each tariff
period, then each meter's readings from this month back to its meter point's first agreement. A meter that has
had data and then shows three empty months in a row has reached its start (a replaced meter keeps its own serial,
so its months are walked separately). The current month is fetched again until it is over.

### 7.4 Later: smart-charge dispatches

Octopus's GraphQL API lists `completedDispatches` and `plannedDispatches` (Intelligent Octopus Go's car charging
slots). It wants a token rather than the REST key; whether one can be had from the API key, and how far back the
completed list goes (probably not far, so it would be archived daily from then on), is to be found out.

### 7.5 Monthly register readings (2026-12-12)

The REST API's half hours start when the meter's half-hourly feed began (December 2024 here), though the account
and meters go back to April 2022. Octopus's GraphQL API has each meter's register readings back to the start of
supply, mostly monthly, so each fetch also stores those and the analysis turns them into calendar months for the
years the half hours miss, drawn in their own colour (`code-notes/octoFetch.c.md` §10, §11). Readings cannot go
back before the account's supply began. An "older account" slot, tried first, was removed: the account had been
the same throughout. Where the readings have gaps, the kWh on each bill's energy charges fill them, in their own
colour (`code-notes/octoFetch.c.md` §12).

## 8. Credentials

No key is ever in the repository, a log, a URL, a command line or the archive. Each is asked for in a secure
field (or at the terminal with no echo) and saved in the login Keychain as soon as it is entered; a 401 or 403 from its service is reported in the log. All
of them share one Keychain item, so a new build asks for Keychain access once rather than once per source
(`code-notes/token.c.md` §6).

## 9. MyEnergi (zappi)

Added 2026-12-12 (owner), for the car's own charging records: the GivEnergy and Octopus figures include the charger
but cannot separate it. Code in `src/meFetch.c`, notes in `code-notes/meFetch.c.md`.

- **Access:** unofficial but long-standing. HTTP Digest with the hub serial as user name and an API key from
  myaccount.myenergi.com. The key is in the Keychain (`$MYENERGI_API_KEY` overrides), the hub serial in meta.
- **Server:** ask `director.myenergi.net`; its `X_MYENERGI-asn` header names the hub's server.
- **History:** `/cgi-jday-Z<serial>-<Y>-<M>-<D>`, one UTC day of per-minute records per request, energies in joules:
  to the car from the grid (`h1b`..`h3b`) and diverted from the solar (`h1d`..`h3d`), plus the grid CT's import and
  export. Walked newest first from yesterday, two seconds apart, until 30 days in a row come back empty. How far back
  myenergi keeps it is not documented.
- **Use:** in the analysis the zappi's records replace the estimated charging for every day they cover (§5,
  `code-notes/analysis.c.md` §8), splitting each session into grid and solar.

Earlier years the zappi does not reach stay estimated; the household's notes on how use changed (kept out of the
repository) can guide any further estimate.

## 10. What the organiser wants: the household case study (planned 2026-12-12, built the same day)

The organiser's brief, in outline (the household's own figures stay out of the repository; the install cost,
house details and car mileage are settings the owner types in, kept in the prefs, never in the code or docs):

- **Energy use and cost over a year**, and **how much of it the solar covered** (self-sufficiency: home use met
  by solar directly or through the battery, over all home use).
- **A baseline**: a year's gas and electricity in kWh and pounds, with and without standing charges, on a plain
  standard tariff, with no panels and no battery.
- **Each measure alone and combined**: solar only, solar + battery, the EV (against a petrol car's fuel for the
  same miles), an air source heat pump (not fitted: modelled), and shares in a community solar farm as an
  alternative to panels on the house.
- **Payback**: the installation cost against the yearly saving.
- **Emissions**: kg CO2 for each scenario.
- **Back-up power**: not configured on this system; a line saying so, nothing to model.
- **Graphs** for each scenario, in kWh and in pounds.

### 10.1 What is in hand and what is needed

| Item | Source | State |
|---|---|---|
| Electricity in/out, half-hourly | Octopus readings; GivEnergy | Have (half-hourly from Dec 2024; monthly readings from April 2022, §7.5) |
| Solar, home, battery | GivEnergy data points | Have, as far as the fetch has reached |
| Car charging, grid and solar | zappi, from 2023-08-23 (§9) | Have |
| Tariffs, electricity | Octopus | Have, from April 2022 |
| **Gas use and tariffs** | Octopus: the account has a gas meter point with agreements from April 2022 | **Fetched** (`code-notes/octoFetch.c.md` §8) - same REST pattern as electricity (`/gas-meter-points/{mprn}/meters/{serial}/consumption/`, `/products/{p}/gas-tariffs/{t}/standard-unit-rates/` and standing charges). SMETS2 meters report m3: convert with the volume correction (1.02264) and the calorific value (about 39.5 MJ/m3) to kWh |
| **Carbon intensity** | National Grid ESO Carbon Intensity API (`api.carbonintensity.org.uk`, regional half-hourly, from 2018, no key) | **Fetched** (`code-notes/ciFetch.c.md`) - a fourth source; archive by month like Octopus. Gas at a fixed factor (about 0.18 kg/kWh) |
| Plain standard tariff for the baseline | Flexible Octopus (`VAR-22-11-01`), the variable tariff that follows the price cap, for the region (public, no key) | **Fetched** (`code-notes/octoFetch.c.md` §9) |
| Install cost, petrol price and mpg, heat pump COP, solar farm terms | Owner's settings | **Added**: Case Study Settings... (`code-notes/scenarios.c.md` §1) |

### 10.2 Scenarios, from the half hours

All built on the half-hour table (`an_hh`), one year (the last 12 complete months), each giving kWh in, kWh out
and pounds:

1. **Baseline**: home use (electricity, less the car) + gas, all bought at the plain tariff, standing charges
   shown apart. No car charging (the petrol car's fuel is shown alongside instead).
2. **Solar only**: as now ("no battery"): home use less solar at the time, surplus exported.
3. **Solar + battery**: what was actually paid (the meter).
4. **EV**: the car's kWh (zappi) at the half hour's rate, against fuel for the same miles (miles from kWh at an
   assumed miles/kWh, or the owner's own mileage).
5. **Heat pump (modelled)**: gas kWh x boiler efficiency (about 0.9) / COP (about 3), added to electricity at the
   half hour's rate (gas use spread over the day by the gas meter's own half hours), gas standing charge dropped.
6. **Solar farm shares**: the owner's share of a farm's output credited at the export or a bill-credit rate, no
   change to the house's use. Needs the scheme's terms (owner).
7. **Combined**: the measures stacked in the order fitted.

Emissions per scenario: each half hour's grid import x that half hour's regional intensity, gas x its factor,
petrol x 2.3 kg/litre; export credited at the intensity it displaced.

### 10.3 Screens

A SCENARIOS tab: one bar per scenario (pounds), a second chart in kWh, a third in kg CO2, with payback in years
and self-sufficiency as figures above. The CSV export gains a scenarios table, for the organiser's own charts.

### 10.4 As built (2026-12-12)

The scenarios are as §10.2 with these choices (`code-notes/scenarios.c.md` §4): the baseline and the measures that
do not change the tariff use Flexible Octopus; Solar + battery and the "Now" rows (the system as it is) are as metered on the household's own
tariff, since the battery's worth is mostly that tariff; the heat pump takes the gas's heat at the boiler's
efficiency over the COP, priced at the half hour the gas was burnt. The year is the last twelve complete months,
scaled up from the months held until all twelve are, and the tab says so; since 2026-12-30 each earlier whole year
and the mean of them all can be picked too (`code-notes/analysis.c.md` §17). The car's solar share comes from
GivEnergy's surplus, not the zappi's "diverted" count (`code-notes/analysis.c.md` §8).
