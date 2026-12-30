# GivEnergyArchiver

A macOS application that archives the history of a GivEnergy inverter and battery from the GivEnergy cloud API,
the smart meter readings and tariff history from Octopus Energy, and the car charger's records from MyEnergi, into
a local SQLite file, for working out what
the system has saved. Built on
[SynthLib](https://github.com/chrispurusha/SynthLib), like its siblings. Work in progress: it fetches, but there is
no analysis yet.

## What it does

- Finds your inverter and fetches its history **newest first**, working back to the day it was commissioned.
- Stops cleanly when GivEnergy's daily request limit is reached, shows when it lifts, and carries on from where it
  stopped next time. Nothing already held is fetched twice.
- With Octopus set up, also archives your half-hourly import and export and the rates of every tariff you have been
  on.
- Keeps every API answer whole in `~/Library/Application Support/GivEnergyArchiver/archive.sqlite`, so analysis
  can be redone without fetching again.

To come: half-hourly tables, your tariff, and the savings against no battery and no system at all. See
`Docs/design.md` for the plan and `Docs/todo.md` for what is next.

## Using it

You need a GivEnergy API token (portal: Account Settings, API Tokens) with the `api:inverter` scopes, and an
account that has GivEnergy's API access.

Open **GivEnergyArchiver**. On the DATA tab, press **Set Up...** in the GivEnergy section and paste the token: it is
kept in your login Keychain, nowhere else. In the Octopus section, **Set Up...** asks
for your account number and API key (Octopus dashboard, personal details, API access), kept the same way. **MyEnergi**'s Set Up... asks for your hub serial and an API key (myaccount.myenergi.com), for the zappi's
own charging records. After that **Fetch History** fetches them all, newest first; run it again to carry on. The window shows what is held and a log
of each request.

**SAVINGS** shows each year held, and an average one - what you paid, and what it would have cost without the battery and without the
system - with a chart by month; **OVER TIME** shows the costs and savings building up month by month, when the system breaks even, and the CO2 saved; **MONTHS** has the figures behind it, and **CAR** the car's charging sessions.
**SCENARIOS** compares each measure (solar, battery, EV, heat pump) alone and together. SAVINGS, CAR and SCENARIOS can
show any whole year held, or the average; point at a chart for its figures. **File > Export Analysis as CSV...** writes
them for a spreadsheet. **File > Export Archive...** and **Import Archive...** move the archive to another Mac (it
merges, so both can fetch); credentials are never in the file.

A command line version, for scheduled runs, is built by `./tools/do-tools`:

```
./build/givarchiver fetch -v
./build/givarchiver status
```

It reads the same Keychain items, or `$GIVENERGY_TOKEN` and `$OCTOPUS_API_KEY`; `givarchiver octopus-setup` sets
Octopus up.

## Building

Clone beside SynthLib:

```
git clone --recurse-submodules https://github.com/chrispurusha/SynthLib.git
git clone https://github.com/chrispurusha/GivEnergyArchiver.git
cd GivEnergyArchiver && ./do-build
```

`./do-build` builds a universal Release app and installs it in `/Applications` (`--no-install` builds only; it will
not replace a running copy). Or open `GivEnergyArchiver.xcodeproj` and build; either runs `../SynthLib/do-build`
first. After editing source files, run `./do-uncrustify` (`brew install uncrustify`).

## Trademarks

GivEnergy is a trademark of GivEnergy Ltd; Octopus Energy is a trademark of Octopus Energy Group; myenergi and
zappi are trademarks of myenergi Ltd. This project is not affiliated with or endorsed by any of them.

## Support

If this is useful to you, you can [buy me a coffee](https://www.buymeacoffee.com/chrispurusha).

## Licence

GPLv3. See [LICENSE](LICENSE). Third-party code: [THIRD_PARTY.md](THIRD_PARTY.md).

## Working with LLMs

Development uses LLM assistance as a tool for research, coding, debugging and experimentation.
