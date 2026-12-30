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
charge and discharge, kWh). The highest value of each total in a half hour is taken and the previous half hour's
subtracted; a total that goes down has been reset, and its value is the half hour's.

The highest, not the last (2026-12-12): the inverter's clock sometimes resets the totals a few seconds before
midnight, so a day's page can end with a point at 23:59 reading 0. Taking the last point lost the whole 23:30
half hour on those days, about one day in five in the owner's November 2026, and that is when Intelligent Octopus
Go starts the car: up to 1.5 kWh a day, found by comparing GivEnergy's grid import with the Octopus meter. Energy flows, where an archive holds them (no longer fetched: `fetch.c` notes §5),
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
replace the estimate for every half hour of that day, charging or not: `h1b`+`h2b`+`h3b` ("boosted") and
`h1d`+`h2d`+`h3d` ("diverted") together are the energy to the car, in joules (/ 3,600,000 for kWh).

Which part was solar is not taken from the zappi (2026-12-12). It splits boosted from diverted by its own mode and
sensors, and a zappi with no generation sensor (`gen` always 0, as here) cannot know: from December 2025 every
charge in the owner's records is "diverted", winter nights included; the owner confirms little solar went to the car
in that time, Octopus having taken over when it charges. So the car's solar in a half hour is the
smaller of what it took and the solar left over after the rest of the house (GivEnergy's solar less its home use
without the car); the rest is grid. With no GivEnergy detail for the half hour it is all grid. Solar that went
through the battery first counts as grid, so the solar share is if anything low. The grid part is priced at the
half hour's import rate; the solar part is free (it would otherwise have been exported). A measured half hour under 0.05 kWh is not charging. Sessions say whether every
half hour of them was measured. A missing minute (a lost radio packet, about two a day) is not filled in.

## 10. Gas in cubic metres or kWh (2026-12-12)

Octopus gives a gas meter's readings as the meter reports them: SMETS2 in m3, SMETS1 in kWh, unmarked. The last
365 days of readings, as a year, are compared with the meter point's `consumption_standard` (its annual quantity,
in kWh): whichever of ×1 and ×11.22 lands nearer is the factor (11.22 = 1.02264 volume correction × 39.5 MJ/m3
calorific value / 3.6). With no annual quantity, under 3,000 a year is taken as m3.

## 11. The case study's sums

For `scenarios.c`: `an_case` is the modelled half hours with the baseline electricity rate (Flexible Octopus,
`octoFetch.c` notes §9) and the regional carbon intensity (missing half hours take the mean); `an_gascase` the gas
half hours with the actual and baseline gas rates and the electricity rates of the same half hour. `kCase` sums them
by local month: kWh, pence and grams for each way of meeting the same use, nothing that depends on a setting (the
heat pump's electricity is linear in the gas, so the setting is applied after). `kCaseYear` sums the standing
charges over each day of the last twelve complete months: baseline electricity and gas, actual electricity and gas.

## 12. GivEnergy against the meter (2026-12-12)

Each month carries GivEnergy's grid import and the Octopus meter's over the half hours both hold, and the worst
whole day's difference (days of 48 half hours with at least 1 kWh metered). GivEnergy normally reads a little under
the meter (a few per cent: its totals step in 0.1 kWh); a month well off, or one bad day,
points at a fault in reading GivEnergy's pages, as the early midnight reset of §3 did. In `months.csv` too.

## 13. Monthly meter readings (2026-12-12)

After the case study, `merge_registers()` copies each month's gas half hours into the month, then adds the
meters' monthly readings (`octoFetch.c` notes §11): into the months already there, and as new months where the
half hours do not reach. They carry readings only; the money, home, solar and model
columns stay empty for them. `months.csv` gains gas and the readings' kWh and days.

## 14. Billed kWh (2026-12-12)

`merge_registers()` adds the bills' months (`octoFetch.c` notes §12) the same way as the readings, into
`billKwh`/`billDays`, adding months where neither half hours nor readings reach. MONTHS uses the readings first, the
bills when the readings do not span the month. `months.csv` gains the billed columns.

## 15. Petrol by month (2026-12-12)

`add_petrol()` puts each month's mean UK pump price (`fuelFetch.c` notes §2) into `petrolPence`, for the case
study's petrol car (`scenarios.c` notes §6).

## 16. Public charging (2026-12-13)

Each month's public charging (`octoFetch.c` notes §13) is copied into `publicChargePence` with the bills.

## 17. Case years (2026-12-30)

`years[]` holds the last twelve complete months, then each twelve before them, newest first, with the standing
charges of each. The newest is always there, scaled up when it is short of months (§6); an earlier one only when all
twelve of its months are modelled and have a baseline rate, and the first that is not ends the list. The baseline
tariff starts in November 2022, so that is as far back as a year can begin. `analysis_period()` gives one of them, or
with `ANALYSIS_ALL_YEARS` the span of them all, whose figures are then the mean a year: one mild winter or dear
tariff counts for less in it than in any single year. SAVINGS, CAR and SCENARIOS all use it.

Where the smart meter's half hours are not held, GivEnergy's own import and export stand in (§1). `meterSlots`
counts the half hours that are the meter's, so the window can say which months rest on GivEnergy alone. Over a year
the two agree within a few per cent (§12), and so do GivEnergy's and the bills'.

## 18. Gas before the half hours (2026-12-30)

A month with no gas half hours takes its kWh from the meter's readings, or the bills where the readings do not span
it (the rule of §13 and §14), and spreads them over the month's half hours. The shape is the household's own: the mean
of each half hour of the day over the same month of the years that are held, or level where that month never is. It
matters only to the heat pump, whose electricity is priced and its emissions counted at the half hour the gas was
burnt. `gasFromMonthly` marks such a month; it needs no scaling, and MONTHS still shows it as a reading.

## 19. Time (2026-12-30)

Nearly all of the time goes in reading JSON. The zappi's minutes are read only where there was any charging, and
the standing charges are summed once by month rather than searched for again in every month. The temporary tables
stay until the next analysis, so Export CSV writes from them instead of making them again.
