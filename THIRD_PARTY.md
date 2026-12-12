# Third-Party Software

Third-party libraries are maintained in [SynthLib](https://github.com/chrispurusha/SynthLib) and linked from the
shared checkout beside this project; see SynthLib's THIRD_PARTY.md. The application links SynthLib and two of its
third-party libraries, GLFW (window) and FreeType (text); the command line tool links only SynthLib's own code.

It also links two libraries that ship with macOS:

| Library | Licence | Used for |
|---|---|---|
| [libcurl](https://curl.se/) | curl licence (MIT-style) | HTTPS requests to the GivEnergy cloud API |
| [SQLite](https://sqlite.org/) | Public domain | The local archive, and parsing the API's JSON (SQLite's built-in JSON functions) |

## GivEnergy API

The client is written from GivEnergy's public API documentation (<https://givenergy.cloud/docs/api/v1>). Nothing
from it is copied into this repository.
