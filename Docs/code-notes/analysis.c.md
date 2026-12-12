# analysis.c notes

What the system saved, from the archive's raw pages. Nothing is stored: every build reads the pages into temporary
tables, so a correction here applies to the whole history at once. `Docs/design.md` §5 is the plan.

## 1. Half hours in temporary tables (2026-12-12)

All times are UTC (`datetime()` turns Octopus's local offsets and GivEnergy's `Z` into one form); months and
days are grouped in local time. One row per half hour (`an_hh`): metered import and export from Octopus (else
GivEnergy's own grid readings), the house's use and the solar from GivEnergy, and the import and export rates in
force. A half hour is **metered** when it has an import reading and a rate, and **modelled** when it also has the
house's use and the solar.

## 2. Rates

Each agreement on the account (import or export, its tariff and dates) is joined to its tariff's published rates,
each rate cut to the agreement's dates. A half hour takes the rate whose span holds it. Tariffs that publish only a
day and a night rate (Intelligent Octopus Go's later ones, `octoFetch.c` notes §6) take the night rate from 23:30
to 05:30 local time, the product's off-peak window. Intelligent Octopus also bills car charging at the night rate
when it schedules it in the day; those slots are not in the published rates, so such charging is priced at the day
rate here until the dispatches are fetched (design §7.4). Standing charges are taken per day, at noon.

## 3. GivEnergy's half hours

The data points carry the day's running totals (`today`: solar, consumption, grid import and export, battery
charge and discharge, kWh). The last point in each half hour is taken and the previous half hour's subtracted; a
total that goes down has been reset, and its value is the half hour's. Energy flows, where they have been fetched,
fill half hours the data points do not cover: home is PV-to-home + grid-to-home + battery-to-home, solar is
PV-to-home + PV-to-battery + PV-to-grid. Where both sources cover a half hour, GivEnergy's grid import agrees with
Octopus's meter to within a few percent.

## 4. The three cases

For each modelled half hour, the same house use met three ways:

- **Paid:** import x import rate - export x export rate, as metered.
- **No battery:** the same solar used in the house first; the rest of the use imported, the surplus exported.
- **No system:** all the house's use imported.

The battery's saving is no battery - paid; the solar's is no system - no battery. Standing charges are the same in
every case and are left out of the comparison.

## 5. Car charging (estimate)

GivEnergy's consumption includes the charger. A half hour of 2.5 kWh or more (5 kW or more for the half hour) is
taken as charging, and 0.4 kWh of it as the house's own. In the owner's data these half hours fall almost all
overnight, as they should. MyEnergi's own records would replace this (design §9).

Charging half hours up to an hour apart make one **session**: Intelligent Octopus Go splits a night's charging into
several slots. A session's cost is at each half hour's import rate. Intelligent Octopus bills the slots it schedules
at the night rate even in the day, so a session priced at the day rate may in truth have been cheaper; the
dispatches (design §7.4) or the zappi's records settle it. Monthly car figures cover every day with GivEnergy detail,
priced where a rate is known, and are not scaled.

## 6. A year

The last twelve complete months. What was paid and the standing charges are summed as metered. The three cases are
summed over the months with at least a day modelled, each month scaled to its whole length by its share of modelled
half hours. Months with no GivEnergy detail are left out, which is why the window says how many months a figure
covers until all twelve are modelled.

## 7. CSV

`half-hours.csv` (every half hour: readings, rates, battery, the car estimate and the three cases in pence) and
`months.csv` (the MONTHS table, in pounds), written to a folder the owner picks. Spreadsheet-ready: one header row,
plain numbers, local times.

## 8. The zappi's records

Where the archive holds the zappi's day (any UTC day with records), its minutes are summed into half hours and
replace the estimate for every half hour of that day, charging or not: `h1b`+`h2b`+`h3b` is energy to the car
from the grid ("boosted"), `h1d`+`h2d`+`h3d` diverted from the solar, both in joules (/ 3,600,000 for kWh). The
grid part is priced at the half hour's import rate; the solar part is free (it would otherwise have been exported,
which the savings already count). A measured half hour under 0.05 kWh is not charging. Sessions say whether every
half hour of them was measured. A missing minute (a lost radio packet, about two a day) is not filled in.
