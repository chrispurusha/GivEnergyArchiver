# http.c notes

One libcurl handle per client, reused for every request so the TLS connection is kept alive. The GivEnergy client
(`geApi.c`) sends a bearer header; the Octopus one (`octoFetch.c`) HTTP Basic with the key as the user name. The
credentials live only in the client and are cleared at shutdown; an error names the failure, never the URL or the
headers.

## 1. Global initialisation once

`curl_global_init()` is not thread-safe and is meant to be called once; the first client does it and it is never
undone, as both clients may run in one process.

## 2. HTTPS only

`CURLOPT_PROTOCOLS_STR` limits requests to HTTPS, so neither a mistyped base nor a `next` link can send a credential
in clear text. The system libcurl of macOS 12 predates the option and ignores it; every URL the tool builds is
`https://` anyway.

## 3. MyEnergi's server header and Digest

`X_MYENERGI-asn` names the server to use (`meFetch.c` notes §2). It is read from every answer and kept only if it
is a host name - letters, digits, dots and dashes - since it goes into the next URL. `digest` makes the
user:password Digest rather than Basic.

## 4. refused

Set once any request with the client's credentials gets a 401 or 403: the key is wrong or has been revoked. The
worker and the tool report it, naming the Forget... item that clears the key (`worker.c` notes §9). Keys are
saved as entered, so this is how a mistyped one comes to light.

## 5. Cancelling a transfer (2026-12-12)

The worker sets `http_set_cancel(fetch_stop_requested)`; curl's progress callback asks it several times a second
and aborts the transfer when it says true, so a slow request no longer holds up Stop or quitting for up to the
120 s timeout. The request then fails as any network error does, and the caller stops because Stop was asked.
