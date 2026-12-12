# geApi.c notes

The GivEnergy client on `http.c`: the base URL and a bearer header. The token is held only in that header, cleared
at shutdown, and never printed. Every request sends `Accept` and `Content-Type: application/json`, which
GivEnergy's docs say are needed for correct answers; `http.c` reads the `X-RateLimit-Limit`,
`X-RateLimit-Remaining` and `Retry-After` headers of every answer.
