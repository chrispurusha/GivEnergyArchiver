# GivEnergyArchiver - to do

One line per item. Plan and reasoning are in `design.md`.

## Now

- First fetch with gas and carbon: check the gas walk (m3 or kWh, `analysis.c` notes §10), gas rates, Flexible Octopus for the region, carbon intensity back to the oldest month
- Case Study Settings: type in the household's figures (install cost, miles a year, petrol price, mpg); solar farm terms if known
- SCENARIOS: check each scenario against a known bill once a full year of GivEnergy detail is held
- The older Octopus account's gas, if it had one: its readings fill the years before December 2024

- Install the current build (hide identifiers, MyEnergi history floor); the installed one predates them
- MyEnergi: check the walk now stops at 2023-08-23 after three refused runs, and says so
- CAR chart: span every month with car data (back to 2023-08) and scale the y axis to the largest month (nice steps)
- Check View > Hide Identifiers masks every serial and account number, the log included
- Check energy flows now work with `YYYY-MM-DD hh:mm` times; if still refused, read GivEnergy's message in the log
- Check `data-points` accepts `pageSize` 1500 (one request a day); falls back to 300 if not
- Note the logged `X-RateLimit-*` headers; the daily cap was hit at 336 requests on 2026-12-12
- Check the new day/night rate fetch for the Intelligent Octopus Go tariffs on a real run
- Older Octopus account: check its readings fill 2022-2024, and that overlapping months are not doubled
- First MyEnergi run: login works, which server, how far back the zappi's history goes, whether 2 s between requests is enough
- Check the zappi's grid/solar split against the CAR tab's estimate for the same nights
- Check Export Archive / Import Archive between two Macs; Export CSV opens cleanly in Numbers/Excel
- Check the token dialog and the Keychain prompt on a real first run; check Stop mid-fetch
- An app icon
- Handle more than one inverter on the account (a `--serial` choice)

## Next

- Case study: heat pump sized from the house (radiators, rooms) rather than the gas alone; the heat pump using solar
- Pound sign: Latin-1 in SynthLib's glyph atlas (affects every project), then GBP -> £
- Intelligent Octopus dispatches (GraphQL completedDispatches) so day-time smart charging is priced at the night rate
- Savings: battery cycles and round-trip loss, self-consumption, payback so far
- Charts for presenting: a yearly summary chart; save a chart as an image
- Car charging: check the 5 kW threshold against known charging sessions
- Command line: export-csv, export-archive, import-archive
- A coverage bar for Octopus import/export by month
- Fetch `events` to explain gaps in the data
- A `launchd` agent for a daily run (token from the Keychain)

## Later

- Car charging before the zappi's history starts: estimates guided by the household's own notes
- `do-release` like the siblings once there is something to hand out
