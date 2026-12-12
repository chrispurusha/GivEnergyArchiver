# meFetch.c notes

MyEnergi's cloud API, for the zappi's own charging records. The API is not official: what follows is from the
community's clients (pymyenergi, the Home Assistant integration, mec, myenergi-api) and myenergi's forum, read
2026-12-12. The plan is `Docs/design.md` §9.

## 1. Logging in (2026-12-12)

HTTP Digest (MD5), user name the hub's serial number, password an API key made at myaccount.myenergi.com
(Products, Advanced; shown once, and making a new one cancels the old). Every exchange starts with a 401 carrying
the nonce, which libcurl answers itself. myenergi also has an OAuth login for its newer account features, but the
status and history endpoints still take the digest login, so it is not needed here.

## 2. The server

Requests go first to `director.myenergi.net`; every answer, the first 401 included, carries an `X_MYENERGI-asn`
header naming the server the hub lives on (`s18.myenergi.net` for most), and later requests go there. There is no
redirect to follow: the client reads the header (`http.c` notes §3). The server is kept in meta and asked for again
from the director if it stops answering; more than three changes in a run stop it. A 401 with no such header means
the hub serial is not known.

## 3. Finding the zappi

`/cgi-jstatus-Z` lists the hub's zappis; the first one's `sno` (digits only) is kept in meta. The status answer is
stored, as every answer is.

## 4. A UTC day per request

`/cgi-jday-Z<serial>-<Y>-<M>-<D>` (unpadded) gives that UTC day's records, one a minute, keyed `"U<serial>"`. Days
are walked newest first from yesterday (UTC); yesterday is marked part held and fetched once more next run, since
myenergi corrects recent figures. Two seconds between requests: myenergi began rate limiting in 2026, and the
history of years would otherwise be asked for as fast as it answers.

## 5. Where the history starts

Thirty days in a row with no records end the walk: taken as the start of the history once some has been seen, as
"nothing recent" otherwise. A day with no records (an empty array) is marked empty, not zero charging.

## 6. A 200 that is not history

When busy, myenergi may answer 200 with a status object rather than records. An answer without the `"U<serial>"`
key ends the run without marking the day, so it is asked for again next time.

## 7. Where the history starts, when myenergi will not say

Before its history starts myenergi does not answer with an empty day but with a 200 that has no records key, the
same as when it is busy (§6). So the walk would stop at the same day every run. The day and how many runs in a row
it has been refused are kept in meta (`myenergi_stall`); refused on three runs, it is taken as the day before the
history (`myenergi_floor`) and later walks stop there. Seen 2026-12-12: the owner's zappi history starts
2023-08-23. Today's records are never there, so the walk starts at yesterday (UTC).
