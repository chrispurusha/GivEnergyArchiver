# CLAUDE.md

Guidance for Claude Code working in this repository. The workspace-wide rules in `../CLAUDE.md` apply too.

## What this is

GivEnergyArchiver pulls the history of a GivEnergy inverter and battery from the GivEnergy cloud API, and the
smart meter readings and tariff history from Octopus Energy, and the zappi's records from MyEnergi, into a local SQLite archive, for working out what the
system has saved. A macOS application in C, built on SynthLib (beside it at `../SynthLib`) with a SynthLib window
like Osmoser's, plus a command line front end in `tools/` for scheduled runs. GPLv3. Octopus was added 2026-12-12
(owner), and MyEnergi the same day.

`Docs/design.md` is the plan, `Docs/todo.md` the list of things to do (one line each).

## Building

```
./do-build            # GivEnergyArchiver.app, Release, universal; installs in /Applications and removes the build's copy (--no-install keeps it there)
./tools/do-tools      # build/givarchiver, the command line front end
./do-uncrustify       # after editing sources
```

`GivEnergyArchiver.xcodeproj` (made from Osmoser's) has `src/` as a synchronized folder: every file there is in
the app. The command line `main` lives in `tools/` for that reason. Both link `../SynthLib/build/libSynthLib.a` and
macOS's own libcurl, SQLite and Security (Keychain).

| File | Role |
|---|---|
| `main.c`, `graphics.c`, `appMenuBar.c`, `misc.mm` | The window, its menus, and the secure token dialog |
| `worker.c` | The one thread that touches the archive and the network; the window reads a snapshot |
| `fetch.c` | GivEnergy's newest-first walk through the history, stopping at its daily limit |
| `analysis.c` | Half hours from the raw pages; what was paid vs no battery vs no system; CSV |
| `meFetch.c` | MyEnergi: the hub's server, the zappi, its per-minute history by UTC day |
| `octoFetch.c` | Octopus: account, tariff rates and half-hourly meter readings (electricity and gas), by month; monthly register readings (GraphQL); Flexible Octopus for the baseline |
| `ciFetch.c` | The grid's regional carbon intensity (National Grid ESO), by month |
| `fuelFetch.c` | UK weekly pump prices (DESNZ, via GOV.UK), for the EV's petrol comparison |
| `scenarios.c` | The household case study: each measure alone and together, payback, emissions |
| `http.c`, `geApi.c` | HTTPS (libcurl), and the GivEnergy client on it |
| `dates.c` | Local dates and month arithmetic |
| `archive.c` | The SQLite archive: raw pages, the day ledger, request counts |
| `token.c` | The GivEnergy token and the Octopus and MyEnergi keys in the login Keychain |
| `report.c` | Progress lines: stdout for the tool, the log for the window |

## Hard rules

- **The credentials never enter the repo.** The owner types the GivEnergy token and the Octopus and MyEnergi keys
  into the app; all are kept together in one login Keychain item (`$GIVENERGY_TOKEN`, `$OCTOPUS_API_KEY`, `$MYENERGI_API_KEY`
  override). Never print it, log it, put it in a URL, a command line, the prefs
  or the archive, and never type it into anything yourself. See `Docs/code-notes/token.c.md`.
- **The archive never enters the repo.** It holds the household's own data; it lives in
  `~/Library/Application Support/GivEnergyArchiver/archive.sqlite` by default. `.gitignore` covers `*.sqlite`.
- **No personal details in the repo**: no email address, inverter serial, Octopus account number, MPAN, meter
  serial, address, tariff account numbers, hub or zappi serials or
  numbers taken from the owner's own data in docs, tests or commit messages.
- **GivEnergy is rate limited per day** (a 429 with a long `Retry-After`). Fetch newest first and work back; never
  re-fetch a complete day the archive already holds; send nothing until the limit lifts, and resume then.
- **Never commit or push**; the owner does.

## Driving the app in a test

Launch the built app with `GIVENERGYARCHIVER_BACKDOOR=<absolute folder>` (and `HOME` pointing at a scratch copy
whose prefs have `hideIdentifiers=1`). Write one command to `<folder>/ge_cmd.txt`; the answer appears in
`<folder>/ge_result.txt` and the command file is removed. `HELP` lists the commands: `STATE`, `TAB`, `BUTTON <label>
[down|up]`, `CLICK|DOWN|UP|MOVE x y`, `SCROLL`, `SCREENSHOT /path.png`, `QUIT`. Without the variable it does
nothing. See `Docs/code-notes/graphics.c.md` §26.

## Comments live in the docs

Code carries short comments only. Longer explanations go in a numbered section of `Docs/code-notes/<file>.md`,
and the code points there as `// notes §k`. Each source file names its notes file on the line after the licence
header.
