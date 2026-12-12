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

The year is the last twelve complete months. Each month with enough electricity detail (a day's worth of modelled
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
