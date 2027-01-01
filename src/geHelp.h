/*
 * GivEnergyArchiver - what each button, heading and figure means, for its tooltip. Included by graphics.c only.
 *
 * Copyright (C) 2026 Chris Turner <chris_purusha@icloud.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef GE_HELP_H
#define GE_HELP_H

#include "controlHelp.h"

// *INDENT-OFF*
static const tSynthLibHelp kGeHelp[] = {
    {"BUTTON", "DATA", "Where the figures come from: the three accounts, what is held of each, and the log."},
    {"BUTTON", "SAVINGS", "What the solar and the battery saved, year by year and month by month."},
    {"BUTTON", "OVER TIME", "The savings added up since the start, when the system pays for itself, and the CO2 saved."},
    {"BUTTON", "MONTHS", "Every month in a table: energy, money, and the same month without the system."},
    {"BUTTON", "CAR", "What the car took at home, what it cost, and each time it charged."},
    {"BUTTON", "SCENARIOS", "A year with each measure alone and together, to compare what each is worth."},
    {"BUTTON", "Screenshot", "Saves a picture of this window. Hide Identifiers, in the View menu, leaves your account and serial numbers out of it."},
    {"BUTTON", "Fetch History", "Fetches what is missing from every account that is set up, newest first. It can be stopped and carried on at any time: what is held is kept."},
    {"BUTTON", "Stop", "Stops fetching. What has come so far is kept, and Fetch History carries on from there."},
    {"BUTTON", "Recalculate", "Works out the savings again from what is held. Nothing is fetched."},
    {"BUTTON", "Export CSV...", "Writes the figures as CSV files to a folder you choose, for a spreadsheet."},
    {"BUTTON", "Settings...", "What only you can know: what the system cost, the petrol car's mpg, the miles a year, a heat pump's efficiency and the like."},
    {"BUTTON", "Average", "The mean of all the years held, in place of one of them."},
    {"BUTTON", "Costs", "What was paid, added up month by month, against the same months without the battery and without the system."},
    {"BUTTON", "Break-even", "What has been saved so far against what the system cost, and when the two should meet."},
    {"BUTTON", "CO2", "The CO2 saved so far by the solar and battery, by what was exported, and by the car against a petrol one."},
    {"SETUP", "GivEnergy", "Asks for your GivEnergy token, which reads the inverter and battery. It is kept in the Keychain, and is never shown."},
    {"SETUP", "Octopus", "Asks for your account number and key, which read the smart meter and your tariffs. The key is kept in the Keychain."},
    {"SETUP", "MyEnergi", "Asks for your hub's serial and key, which read the zappi's own record of each charge. The key is kept in the Keychain."},
    {"DATA", "GivEnergy", "How many of the days since the system began are held, and the requests made today. GivEnergy allows only so many a day; when they run out, fetching goes on by itself later."},
    {"DATA", "Octopus", "How many months are held of what was bought, what was exported, and the tariffs' rates."},
    {"DATA", "MyEnergi", "How many days are held of what the zappi did, minute by minute."},
    {"DATA", "Held by day", "What is held for each day, one row an account. Green is all of a day, orange part of one, and dark not fetched yet. Green all the way across is complete."},
    {"DATA", "Log", "What fetching and calculating have done, the latest at the foot."},
    {"COLUMN", "Paid", "What the energy cost as metered, with the solar and battery, less what was exported."},
    {"COLUMN", "No battery", "What the same use would have cost with the solar but no battery."},
    {"COLUMN", "No solar or battery", "What the same use would have cost if all of it had been bought."},
    {"COLUMN", "No system", "What the same use would have cost if all of it had been bought, in pounds."},
    {"COLUMN", "Battery saved", "What the battery saved on top of the solar: No battery less Paid. Mostly it is from charging at a cheap rate and using it by day."},
    {"COLUMN", "Solar saved", "What the solar saved by itself: No solar or battery less No battery."},
    {"COLUMN", "Total saved", "The solar and the battery together."},
    {"COLUMN", "Saved", "What the solar and battery saved together over the days that could be worked out."},
    {"COLUMN", "Standing", "The daily charges for being connected, whatever is used."},
    {"COLUMN", "Car kWh", "What the car took at home."},
    {"COLUMN", "Car cost", "What that cost, at the rate of each half hour it charged in."},
    {"COLUMN", "Days", "The days of the month with half-hourly meter readings, of all the days in it."},
    {"COLUMN", "Import kWh", "What was bought from the grid. Teal is from the meter's monthly readings, lilac from the bills, and grey from GivEnergy."},
    {"COLUMN", "Export kWh", "What was sent to the grid. Teal is from the meter's monthly readings, lilac from the bills, and grey from GivEnergy."},
    {"COLUMN", "Gas kWh", "What the gas meter says was used. Teal is from its monthly readings, and lilac from the bills."},
    {"COLUMN", "Home kWh", "All that the house used, the car included, over the days with GivEnergy's detail."},
    {"COLUMN", "Solar kWh", "What the panels made, over the days with GivEnergy's detail."},
    {"COLUMN", "Car kWh*", "What the car took at home: from the zappi, or worked out from the house's use where that is not held."},
    {"COLUMN", "Modelled", "How many days had all that the comparison needs. The next columns cover these days only."},
    {"COLUMN", "GE/meter", "How far GivEnergy's figure for what was bought is from the meter's. A few per cent is usual. Orange is over 5% for the month, or over 10% on any one day."},
    {"COLUMN", "Home energy", "The house's electricity and gas, less what was exported, without standing charges."},
    {"COLUMN", "Car", "Petrol for the year's miles, or what charging the car cost."},
    {"COLUMN", "Total cost", "Home energy, the car and the standing charges together."},
    {"COLUMN", "Saving", "How much less than the baseline it costs. Orange is more than the baseline."},
    {"COLUMN", "Saving %", "The saving as a share of the baseline's cost."},
    {"COLUMN", "Grid kWh", "Electricity bought from the grid. A battery can buy more and still pay less, as it buys at the cheap rate."},
    {"COLUMN", "kg CO2", "From the grid's electricity at each half hour, the gas and any petrol, less what the exported solar displaced. Making the system is not counted."},
    {"CAR", "Started", "When the charge began."},
    {"CAR", "Until", "When it ended."},
    {"CAR", "Hours", "How long it charged for."},
    {"CAR", "kWh", "How much went into the car."},
    {"CAR", "Solar", "How many of those kWh came from the solar."},
    {"CAR", "Cost", "What was bought from the grid for it, at each half hour's rate."},
    {"CAR", "p/kWh", "What each unit bought for it cost. Near your cheap rate means it charged at the right time."},
    {"SUMMARY", "Saving", "How much less the year cost than the baseline: no solar or battery, a plain tariff and a petrol car."},
    {"SUMMARY", "made up of", "The same saving in its five parts, which add up to it."},
    {"SUMMARY", "Energy", "What was used in the year, and how much of it was not bought. Higher is more independent of the grid."},
    {"SUMMARY", "Paid", "What the year really cost, as metered."},
    {"SUMMARY", "Payback", "The system's cost over what it saves a year, with no change in prices and no wear."},
    {"SUMMARY", "CO2", "How much less the year gave off than the baseline would have, and where that came from."},
    {"SUMMARY", "Based on", "What the year rests on, where not all of it was measured. Orange: something is missing, and fetching more will help."},
    {"SCENARIO", "Baseline", "What everything else is compared with: a plain tariff, no solar or battery, a petrol car and gas heating."},
    {"SCENARIO", "Solar only", "The plain tariff with the solar: the house uses it first, and the rest is exported."},
    {"SCENARIO", "Solar + battery", "The system as it was metered, on your own tariff, with a petrol car."},
    {"SCENARIO", "EV only", "The plain tariff for the house with no system, and the electric car at what its charging cost."},
    {"SCENARIO", "Heat pump only", "No system and a petrol car, with the heat that the gas gave made by a heat pump instead. Its efficiency is in Settings."},
    {"SCENARIO", "Solar farm shares", "The baseline, less what shares in a solar farm would credit, as given in Settings."},
    {"SCENARIO", "Now: solar, battery, EV", "What you have, as metered and on your own tariffs."},
    {"SCENARIO", "Now + heat pump", "What you have, and a heat pump in place of the gas."},
    {"SCENARIO", "Now + heat pump + farm", "What you have, a heat pump, and the solar farm shares."},
};
// *INDENT-ON*

#endif // GE_HELP_H
