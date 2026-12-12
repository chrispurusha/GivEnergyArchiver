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

## 4. onAccepted

Called once, on the worker thread, the first time a request with the client's credentials gets a 2xx answer: the
worker saves a just-typed key there (`worker.c` notes §9).
