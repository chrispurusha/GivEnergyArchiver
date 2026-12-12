# fetch.c notes

How the archiver walks back through the history. The plan behind it is `Docs/design.md` §4.

## 1. Newest first, starting with yesterday (2026-12-12)

The walk starts at yesterday, the newest day that is over, and goes back a day at a time to the commission date
`discover` found. A day is marked complete only when every page is held, so it is never asked for again; a run
that stops part way through a day resumes at the next page. Today is left until it is over. Dates are the
system's local dates, which is what `data-points/{date}` takes; the Mac and the inverter are assumed to share a
time zone.

## 2. 429: wait once, then stop

The documented limit is per minute (300, shared by every endpoint, and every answered request counts). A 429
waits for `Retry-After`, or 61 seconds when there is none, and tries once more. A wait over two minutes would mean
a longer limit than the docs describe, which could be the daily one the owner has seen, so the run stops and the
next one carries on (§7).

## 3. 401, 402 and 403 end the run

They will not get better by retrying: 401 is a bad token, 402 an account without the subscription every endpoint
needs, 403 a token without the scope (or an endpoint for approved actors only). Each is said in words.

## 4. When the commission date is missing

`communication-device` gives `commission_date`, which is the floor of the walk. If it is absent the walk carries
on until 14 empty days in a row, taken as the start of the history. Two weeks clears an ordinary outage of the
dongle without spending much of a day's allowance on nothing.

## 5. Energy flows, a month per request

`energy-flows` is not paginated and states no range limit, so one POST with grouping 0 (half-hourly) covers a
month: under 60 requests for the whole history, done before the data points. Times are the inverter's local time,
written `YYYY-MM-DD hh:mm`: the first version sent bare dates, every month was refused, and nothing said so but a
log line - and since nothing was recorded, every run asked for every month again. Now the first refusal ends the
walk for the run (the data points carry on) and the log shows GivEnergy's own message (§8). The walk no longer
needs the commission date either: it goes back until three months in a row come back empty. Whether `end_time` is
inclusive is not documented; the request runs from the first of the month to the first of the next, and analysis
keeps one value per `start_time`. The endpoint is marked deprecated (moving to the site), so its answers are worth having while it
lasts. The current month is fetched again on every run until it is over.

## 6. Stopping from the window

`fetch_request_stop()` sets an atomic flag that `call()` checks before every request and the month loop checks
between months. What is already held stays held, and the next run resumes as after any other stop.

## 7. GivEnergy's daily cap (2026-12-12)

The docs give only a per-minute limit, but the first long run, with the tool's own daily budget raised, ended with
a 429 asking for a wait of 35,914 s - about ten hours, until the day ended - after a few hundred requests. So
GivEnergy caps requests per day and says when the cap lifts. The tool's own budget went: a 429 with a wait over two
minutes now records the moment it lifts (`givenergy_resume_at` in `meta`), and every later run, in the window or
the command line, says so and sends nothing until then. Even a refused request counts, so knocking at the door
would only use up the next day's allowance. The `X-RateLimit-Limit` and `-Remaining` headers of the first answer are
logged once a run, which should show the size of the cap.

## 8. Saying why a request was refused

A refusal other than 401-403 and 429 is logged with its HTTP status and the `message` of GivEnergy's answer, which
says what was wrong with the request. Nothing else of the answer is printed.

## 9. Page size

The data points come at about one a minute, some 1,450 a day, so at 300 a page a day costs five requests - most of
the first runs' allowance went on that. The default is now 1,500, one request a day. The docs give only a default
(15) and no maximum, so if the first page of a run is refused at more than 300 the run drops to 300. A day held
part way is fetched again from page 1 (its old pages deleted), since its pages may have been cut at another size.

## 10. Waits that end on Stop (2026-12-12)

The waits after a 429 or 503 (GivEnergy, Octopus, MyEnergi) sleep in 0.2 s steps through `fetch_sleep()`, so Stop
or quitting the app ends them at once rather than after a minute or more.
