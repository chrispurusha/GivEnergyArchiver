# scenarios.c notes

The organiser's case study (`Docs/design.md` §10): a year of each measure alone and together, from the analysis's
monthly sums (`analysis.c` notes §11) and the owner's settings. Pure arithmetic, no archive: the window runs it
every frame and the worker for the CSV.

## 1. Settings (2026-12-12)

Install cost, petrol price, the petrol car's mpg, the EV's miles per kWh and miles a year, heat pump COP, boiler
efficiency, and the solar farm's cost, yearly kWh credited and credit rate. The defaults are typical figures
(140 p/litre, 45 mpg, 3.5 miles/kWh, COP 3, boiler 0.9), never the household's; the household's own go in the
prefs from the dialog. Miles a year at 0 means the car's kWh × miles per kWh; a farm credit of 0 means the year's
mean export rate.

## 2. A year from fewer months

The year is twelve complete months, the last unless another is picked (§11). Each month with enough electricity detail (a day's worth of modelled
half hours) is scaled to its whole length, then the months held are scaled to twelve (12 / months modelled); gas
the same by its own months. Until all twelve are held the tab says how many months it rests on: a year scaled up
from winter months, say, overstates use and understates solar.

## 3. Factors

Petrol 2.09 kg CO2 a litre, gas 0.183 kg a kWh (UK government conversion factors, rounded); electricity at each
half hour's regional intensity (`ciFetch.c`), export credited at the intensity it displaced. A UK gallon is
4.546 litres.

## 4. The scenarios

| Scenario | Electricity | Gas | Car | Standing charges |
|---|---|---|---|---|
| Baseline | the house (no car) at Flexible Octopus | Flexible Octopus | petrol | Flexible Octopus, both |
| Solar only | the house less the solar at the time, at Flexible; surplus at the actual export rate | Flexible | petrol | Flexible |
| Solar + battery | as metered, less the car (its grid energy, and its solar exported instead) | Flexible | petrol | actual electricity, Flexible gas |
| EV only | the house at Flexible | Flexible | the car's kWh at what its grid charging cost | Flexible |
| Heat pump only | the house, plus gas kWh × boiler efficiency / COP, at Flexible | none | petrol | Flexible electricity only |
| Solar farm shares | the baseline less the shares' kWh × credit | Flexible | petrol | Flexible |
| Now: solar, battery, EV | as metered | actual tariff | (in the meter) | actual |
| Now + heat pump | as metered, plus the heat pump at the actual import rate | none | (in the meter) | actual electricity |
| Now + heat pump + farm | as above, less the farm credit | none | (in the meter) | actual electricity |

Solar + battery is on the household's own tariff because the battery's worth is mostly that tariff (charged at
the night rate, used by day); it buys more kWh than solar alone and pays less. The heat pump's electricity is
spread over the day as the gas was burnt (the gas meter's own half hours) and takes no solar, so it is if anything
dear. Payback is the install cost over Baseline less Solar + battery (the car is petrol in both, so it cancels).

## 5. CSV

`scenarios.csv` beside the others: a row per scenario with its pounds, its saving against the baseline in pounds
and as a percentage of the baseline's total, kWh, litres, kg and what it assumes, then the
year, the months it rests on, self-sufficiency, mean intensity, miles and the paybacks.

## 6. Petrol at the year's pump prices (2026-12-12)

The petrol car the EV is compared with is priced at the case year's UK pump prices rather than one setting: each
month's mean price weighted by the car's kWh that month (so a month of heavy driving counts for more), or a plain
mean where the car's kWh are not known. The setting is used only when no prices are held. The year's petrol kg CO2
and the charging's kg CO2 (at the grid's intensity each half hour charged) are kept for the emissions line, which
says what the EV emits against petrol for the same miles.

## 7. Payback by part (2026-12-12)

The install can be given as three costs, the panels, the inverter and the battery, or as one figure for the whole
(used only when the three are all zero). The system's payback is its cost over what solar and battery save a year
against the baseline. The panels and inverter (the inverter goes with the solar, which cannot run without it) are
set against the solar's saving alone ("Solar only"), and the battery against what it adds on top ("Solar +
battery" less "Solar only"). The parts' paybacks need not add up to the whole: the solar alone is reckoned on the
plain tariff, the system on the owner's own.

## 8. The total and its parts (2026-12-13)

The total saving is the baseline (plain tariffs, no solar or battery, a petrol car) less what the household pays
now. It is split into five parts that add up to it exactly:

- **Cheap tariffs:** the house's electricity (no car) all bought at the actual import rates rather than the plain
  one (`houseTariffPence`), and the gas at its actual rate rather than the plain one.
- **Solar and battery:** less bought: that same all-bought figure less what the house's import actually cost.
- **Export:** what the export earned, at the actual export rate.
- **EV:** petrol for the same miles less what the car's grid charging cost; its solar is free here, since what that
  solar would have earned is in the house's figure.
- **Standing charges:** the plain tariffs' less the actual.

The farm and heat pump are not in it: they are what-ifs, not what the household has. Public charging (Electroverse,
on the bills) is not counted on either side yet.

## 9. Public charging (2026-12-13)

The year's public charging is added to the EV's cost in the EV and Now rows, and so taken off the EV's part of the
total. The bills give no kWh, so its kWh are estimated at an assumed public rate (a setting, 70p by default); those
kWh add to the miles (and so to the petrol car's litres in the baseline) and to the EV's emissions, at the year's
mean grid intensity. For the owner's year the miles from the charging, home and public, came within a few per cent
of two MOT odometer readings a year apart, which bears out the miles per kWh setting.

## 10. The CO2 saving in parts (2026-12-13)

Like the money (§8), the CO2 saving against the baseline is split into parts that add up to it exactly, each at the
grid's intensity in the half hour: solar and battery (the house's grid import avoided), export (the grid
emissions the exported kWh displaced) and the EV (petrol for the same miles, less the grid charging's emissions and
the public charging's at the year's mean intensity). The car's solar counts with solar and battery, as in the
money. Tariffs have no part: the same kWh, whatever they cost.

## 11. Any year, or the mean of them (2026-12-30)

`scenarios_compute()` takes the case year (`analysis.c` notes §17): 0 the newest, 1 the one before, or
`ANALYSIS_ALL_YEARS`. The mean is the sums over all the months held, scaled to twelve, with the standing charges and
public charging a year; the parts of §8 and §10 still add up exactly. `scenarios.csv` has every year and the mean,
with the year in the first columns, and a second table of what each rests on: the months modelled, those with gas
from monthly readings, those with GivEnergy's import, and those with the car estimated.

Prices move between years as much as use does (2023's plain tariff was much dearer), so a measure's saving in one
year says little about the next; the mean, or the hover box's list by year, is the fairer guide to payback.

## 12. CO2 by month (2026-12-30)

`scenarios_co2_months()` gives the parts of §10 for each month, scaled to its whole length, with running totals. A
year's months add up to that year's figure in SCENARIOS, except that the EV's public charging is taken at the month's
mean intensity rather than the year's, a difference of a kilogram or two. A set miles a year is shared evenly over the
months with any charging. A month with no carbon intensity of its own uses the mean of all that is held, and is
counted so the window can say so. What it took to make the panels, the battery and the car is not in it.

## 13. Break-even (2026-12-30)

`scenarios_break_even()` adds up the energy saved, on the owner's own tariff, over the complete months held, then
carries on from the last one until the total meets the cost (§7). Each month to come is taken as the mean of that
calendar month over the case years, so a year is the Average on SAVINGS and summer still saves more than winter. The
same shape at the best and the worst case year's total gives the soonest and latest dates. With no case year, all the
months held are averaged; a calendar month never held is taken as the mean one.

It starts from the first month with GivEnergy's detail, not from when the system was fitted: anything saved before
that is not known, which makes the date a little late if anything. Prices, wear and interest are taken as unchanged.
Past 40 years it says there is no break-even.
