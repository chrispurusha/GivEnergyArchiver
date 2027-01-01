# graphics.c notes

The window: a SynthLib/GLFW window drawn with Metal, laid out like Osmoser's (menu bar, title and status, a row of
controls, then the content). It never touches the network or the archive: every frame draws from
`worker_snapshot()`, a copy of the worker's state, so a slow request never stalls a redraw.

## 1. GE_SCREENSHOT (2026-12-12)

`GE_SCREENSHOT=<path>` writes the app's own frame to a PNG whenever that file is missing, as Osmoser's
`OSMOSER_SCREENSHOT` does: a way to check the layout without a person at the screen. Point `HOME` at a folder with a
made-up archive to see the coverage bar without real data.

## 2. Fetch History

The token comes from the Keychain (or `$GIVENERGY_TOKEN`); with none, `ask_token_dialog()` (`misc.mm` notes §1)
asks for it. The token is handed to the worker, which saves a typed one in the Keychain as the run begins
(`worker.c` notes §3, §9). The local copy is cleared at once. The daily budget and page size are read from
prefs here, on the main thread, and passed with the command: SynthLib's prefs are not meant to be shared between
threads.

## 3. The coverage chart

One row per source - GivEnergy's data points, Octopus's import readings, MyEnergi's zappi minutes - on one
timeline (`worker.c` notes §10). Octopus is fetched by month, so a month's state colours all its days. Each row
has one sliver per day from the commission date to yesterday, coloured by the day's state in the archive: held,
partly held (a run stopped part way through the day), fetched with no data, not fetched yet. Runs of one state
are drawn as a single rectangle, so a few years cost a handful of draws. Year marks fall on 1 January.

## 4. Buttons

`draw_button()` fits its label to the button's height, which at a usable button size is far bigger than the
window's text. The window draws `draw_button_face()` and centres its own label at the text size instead.

## 5. Octopus and GivEnergy's limit

The Octopus section's **Set Up...** (or Octopus > Set Up...) asks for the account number and key (`misc.mm` notes §2) and
starts an Octopus-only run, which saves the key as it begins. The account number goes into URLs, so
anything but capital letters, digits and dashes is refused. Once set up, Fetch History does GivEnergy and then
Octopus. While GivEnergy's daily limit is in force, the controls row says until when (`fetch.c` notes §7).

## 6. Tabs

DATA (fetching, §7), SAVINGS and MONTHS (§9). The tabs are drawn as Osmoser's are: a button face per tab, the
selected one in the section blue. `GE_TAB=savings` or `months` opens on that tab, for screenshots (§1).

## 7. One section per source

Fetch History sits alone at the top: it covers every source that is set up. Below it a section per source,
GivEnergy and Octopus, each with a Set Up... button, its credential's state and requests today on the same line,
and what is held under it. GivEnergy's Set Up... asks for the token and runs a GivEnergy-only fetch, which saves
the token as it begins, as Octopus's does for its key. The menus follow the same order
(`appMenuBar.c` notes §1).

## 8. Export and import

Export Archive... writes a single-file copy of the archive through a save panel (dated name), Import Archive...
merges one in (`archive.c` notes §4, §5), and Export CSV... writes the analysis to a chosen folder (`analysis.c`
notes §7). Each switches to DATA, where the log says what happened. The panels are native, so the app reads and
writes only where the owner points it.

## 9. SAVINGS and MONTHS

(Since 2026-12-30 any year can be shown: §29, §31.)

SAVINGS: the last twelve complete months as metered, then the savings over the months GivEnergy's detail covers
(`analysis.c` notes §6). The headline says "a year" only when all twelve are modelled; until then it names how many
months it covers, so one winter month is never passed off as a year. Under it a bar chart of the last 24 complete
months: what was paid (as metered, every month) and, for modelled months, the two comparisons scaled to the whole
month. Standing charges are left out of the chart, being the same in every case. MONTHS: the same months as a
table, newest first.

CAR (§10) follows them.

Amounts have a pound sign since 2026-12-30 (§33); they were written "GBP" before.

## 10. CAR

The charging sessions (`analysis.c` notes §5): the last twelve months' totals, a bar per month of kWh charged (the
current month so far), and the sessions newest first in two columns, as many as fit. A session not wholly priced
says so instead of showing a cost.

The CAR heading says where its figures come from: the zappi, the estimate, or both. Estimated sessions are dimmed
and marked "est.".

The chart of kWh by month runs from the first month with any car data (the zappi's records or GivEnergy's detail)
to now, not the last 24 months, with the axis in round steps (10, 20, 50, 100...) up to the busiest month; when the
months are too narrow to label each, only the quarters and each January's year are labelled (2026-12-12).

## 11. MyEnergi

A third section like the others: Set Up... asks for the hub serial (digits only, as it is the login's user name)
and the API key (`misc.mm` notes §2), and starts a MyEnergi-only fetch. Its line shows the zappi and the days of
minute-by-minute history held.

## 12. The older Octopus account (removed 2026-12-12)

The Set Up Older Account... and Forget Older Account Key... items are gone with the feature (`octoFetch.c` notes
§7).

## 13. Hiding identifiers

View > Hide Identifiers (remembered in the prefs as `hideIdentifiers`) replaces, in every string the window draws,
the inverter serial, the Octopus account number, the hub and zappi serials, and the home folder (in the log's
archive path) with Xs of the same length. Done in `text()`, the one place the window draws text, so a new line
cannot forget it. Meant for screenshots; the archive and the exports are unchanged.

## 14. SCENARIOS (2026-12-12)

The organiser's case study (`Docs/design.md` §10): a year in a few lines (use, self-sufficiency, cost, payback,
emissions, back-up power), a table of the scenarios (each one's total cost, and its saving against the baseline in pounds and as a percentage of
the baseline's total), and three charts with a row per scenario level with the
others: pounds (home energy, car, standing charges stacked), kWh (grid electricity and gas) and kg CO2. A scenario
the data cannot support yet is greyed with what it needs. The figures come from `scenarios_compute()`
(`scenarios.c`) each frame, from the analysis in the snapshot and the owner's settings, so a changed setting shows at
once without recalculating.

The settings are ten numbers in the prefs under `case.*` (install cost, petrol price and mpg, the EV's miles per
kWh and miles a year, heat pump COP, boiler efficiency, the solar farm's cost, output and credit), edited in Case
Study Settings... (the tab's Settings... button, or the Fetch menu) through `ask_case_settings()` (`misc.mm` notes
§5). The worker is given a copy for the scenarios CSV, as the prefs belong to the main thread. `GE_TAB=scenarios`
opens on the tab.

## 15. While the first analysis runs (2026-12-12)

The analysis takes up to half a minute over a few years of half hours, and runs as soon as the app opens. Until it
has finished once (`analysed` in the snapshot), SAVINGS, MONTHS, CAR and SCENARIOS say the archive is being read
rather than "nothing to analyse yet", which looked as if the archive were empty.

## 16. GE/meter in MONTHS (2026-12-12)

The last column of MONTHS is GivEnergy's grid import against the meter's for the month, as a signed percentage
(`analysis.c` notes §12), orange when the month is more than 5% off or any whole day more than 10%. Blank where the
two do not overlap. The other columns were drawn closer together to make room.

## 17. MONTHS scrolls (2026-12-12)

MONTHS lists every month, newest first, as many as the window holds; the wheel or trackpad scrolls the rest into
view (scrolling up shows newer months). The offset is clamped each frame to the months held, and a line above the
footnote says which months are showing.

## 18. The window where it was left (2026-12-12)

SynthLib saves the window's position and width (the aspect ratio is locked, so the width is enough) whenever they
change; `init_graphics()` now reads them back with `synthlib_load_window_and_dial_mode()` after setting the default
half size, which stands only until the first move or resize.

## 19. Monthly readings in their own colour (2026-12-12)

Teal marks figures from the meters' monthly readings rather than half hours. In MONTHS a month's import, export or
gas comes from the readings when the half hours cover less than 90% of it and the readings span it, and is drawn
teal; a new Gas kWh column shows the half hours' gas otherwise. Energy and standing are left empty for a month with
no half hours. On DATA the Octopus bar is teal on days between two import readings with no half hours
(`worker.c` notes §14), with a "monthly readings" key. `GE_SCROLL=<rows>` opens MONTHS scrolled, for a picture
(§1).

## 20. The combined saving (2026-12-12)

Since 2026-12-13 the line is the total with five parts (`scenarios.c` notes §8): "In all, ... cheap tariffs,
solar and battery, export, EV, standing charges". The first version below is kept for the record.

SCENARIOS says in one line what solar, battery and EV save together against the baseline, and what that is made
of: the solar and battery's saving, the EV's (petrol for the same miles against what the charging cost), and the
rest, which is what they save at once beyond the two alone, together with the difference between the owner's tariff
for gas and the plain one. Lilac in MONTHS and on the DATA bar marks the bills (§19).

## 21. CAR's sessions scroll (2026-12-12)

The analysis keeps every charging session (up to 2,500), not just the newest 400, and CAR's two-column list scrolls
with the wheel, two sessions a step, with a "Sessions a to b of n" line. The twelve-month summary still counts only
the last year's. `GE_SCROLL` scrolls this list too, for a picture.

## 22. Payback line (2026-12-12)

SCENARIOS' payback line gives the system's cost, yearly saving and years, then each part's years where its cost
is set (`scenarios.c` notes §7). Settings has the three costs and the whole-install figure.

## 23. Screenshot button (2026-12-13)

A Screenshot button at the right of the tabs saves the app's own window, as drawn after the next frame, to the
Desktop as `GivEnergyArchiver <TAB> <date> at <time>.png`, and says so in the log (through `worker_log`, since
`report()` may touch the archive, which is the worker's). Identifiers are hidden in it when they are on screen.

## 24. What the screenshot did, by the button (2026-12-13)

The first press of Screenshot seemed to do nothing: the outcome went only to the log, which is on DATA, and macOS
may first ask whether the app may use the Desktop. Now a short note left of the button says "Saved to the Desktop"
or "Not saved: <reason>" for six seconds, and the log keeps the line. The note is set after the picture is taken,
so it is never in it.

## 25. Buttons act on release and show when held (2026-12-13)

SynthLib's raised buttons that are drawn pushed in while the mouse is held
on them. A button acts when the mouse is released on it, having been pressed on it; sliding off before releasing
cancels, as on the Mac. `face()` draws every button and tab this way; `hit()` is the release test.

## 26. The backdoor (2026-12-13)

A file-driven command channel for tests, after EmuUtility's: off unless `GIVENERGYARCHIVER_BACKDOOR` names an
absolute folder, so a normal launch is untouched. Each tick reads the first line of `<folder>/ge_cmd.txt`, removes
the file and writes the whole answer to `<folder>/ge_result.txt` (written aside and renamed, so a reader never sees
half). Mouse commands go through the same handlers as the real mouse, in window units (half the screenshot's
pixels); `BUTTON` finds a button by its label among those drawn in the last frame (exact first, then part of the
label; the first of the three "Set Up..." is GivEnergy's), and `STATE` lists them with the press state and the last
log lines. `SCREENSHOT` is answered after the next frame is drawn. With the variable set the loop wakes ten times a
second instead of twice.

## 27. OVER TIME (2026-12-24)

Costs and savings as they build up, from the first month with all three costs to the last. Above, three running totals
of the energy cost: paid, without the battery, without solar or battery, in SAVINGS' colours. The tinted gaps between
them are what the battery and the solar have saved. Below, each month's saving, stacked; a month in which the battery
cost more than it saved goes under the line. The headline is the saving over the months shown, not since the system
was fitted, and as a share of its cost when Settings has one.

All three lines count the same half hours (`analysis.c` notes §4), each month scaled to its whole length as SAVINGS'
year is, so the last twelve months here add up to the figure there. A month without GivEnergy's detail adds nothing
to any line, and a note says how many there are. The current month is left out. Standing charges, gas and the EV's
saving against petrol are not in it. The saving is on the owner's own tariff, so it differs a little from SCENARIOS',
whose baseline is the plain one.

The chart draws itself in from the left (SynthLib's `animation.h`) when the tab is chosen and when the figures change:
the totals at the ends of the lines count up as they go. Pointing at a month gives its figures along the bottom.
`progress_of()` finishes any animation for the Screenshot button and `GE_SCREENSHOT`, so a picture is never part way;
the backdoor's `SCREENSHOT` takes what is on screen, so a test can see the movement. `GE_TAB=overtime` opens on the tab.

## 28. SCENARIOS' bars glide (2026-12-24)

When a setting or the figures change, the bars move from where they were to their new lengths in half a second, so it
can be seen which ones a setting affects. They are kept by scenario as shares of the longest bar, so resizing the
window does not start them. The figures beside them are the new ones at once.

## 29. The year picker (2026-12-30)

SAVINGS, CAR and SCENARIOS show one case year (`analysis.c` notes §17), picked by the buttons at the right: one a
year, named by the year it ends in, and Average. The choice is shared, so moving between the tabs keeps it. It is not
kept between launches: the newest year is where to start. With only one year there are no buttons. On CAR the months
of the period are bright, and the list goes to the last session of the year picked.

## 30. The hover box (2026-12-30)

Pointing at any chart gives the figures of what is under the mouse in a box beside it. A tab fills `sTip` as it draws
and `draw_tip()` draws it last, over everything, moved to stay in the window. `hover_column()` finds and lights the
month. A bar on SCENARIOS also lists its saving in each year. OVER TIME's line of figures at the bottom became this.

## 31. SAVINGS by year (2026-12-30)

The sentences of figures became a table, a row a year and the mean, the one shown lit. The chart is the months of
the year shown, or of every year for Average.

## 32. SCENARIOS' summary (2026-12-30)

Each line of the summary has what it is about at its left. "Based on" says what the year rests on where that is not
half hours measured throughout, orange when something is missing and grey when something stands in for it. The farm's
rows are left out until its terms are given. A saving below nothing is orange, not green. In the tables the pound sign is
in the heading, not in every cell. An amount below nothing is written "-£53", and one that rounds to nothing has no
sign.

## 33. The pound sign (2026-12-30)

Amounts were written "GBP", and "-GBP 53" was hard to read. SynthLib's glyph atlas is ASCII and every project shares
it, so the sign is made here instead: `text()`, the one place the window draws text, puts two spaces where each one
is, which in Arial are exactly as wide, and draws a texture of the real glyph over them (`misc.mm` notes §6), tinted
by the text's colour. `get_text_width()` measures it as "?", which is that width too, so right-aligned columns stay
true. The CSV files still say GBP in their headings.

## 34. OVER TIME's views (2026-12-30)

OVER TIME has three, picked by the buttons at the right: Costs (§27), Break-even (§35) and CO2 (§36). Each draws
itself in when picked. They cover the same months: the complete ones, from the first with GivEnergy's detail to the
last. The view is not kept between launches.

## 35. Break-even (2026-12-30)

What the system has saved so far, rising towards a level line at what it cost, and dashed from the last month held to
where it is heading (`scenarios.c` notes §13). It counts up to the cost, not up from a debt, so nothing on it is
negative. The point where they meet is marked with its month. The tinted band runs from every year being like the
best case year to every year being like the worst. With no cost in Settings it asks for one.

The saving is Costs' own, the energy on the owner's tariff with the system against without it, so "saved so far" is
the same figure on both. SCENARIOS' payback is against the plain tariff, so its years differ a little.

## 36. CO2 (2026-12-30)

The CO2 saved so far, its three parts one on another, and each month's below (`scenarios.c` notes §12). A part that
cost CO2 in a month goes under the line.

## 37. Tooltips (2027-01-01)

SynthLib's `tooltip.h`, with the words in `geHelp.h`, found by section and label: buttons and tabs as `face()` draws them, the
tables' headings, SCENARIOS' rows and summary, and DATA's sections. Where a chart's hover box (§30) shows there is no tooltip.
The window sleeps between events, so the loop wakes when `tooltip_due()` says one is on its way. View > Tooltips or the `?` key turns
them off; kept in the prefs as `tooltips`.
