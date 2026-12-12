# token.c notes

The GivEnergy token and the Octopus key are kept the same way. The GivEnergy token can read the whole system's history and, with the wrong scopes, change its settings. It is the
owner's to give: the tool asks for it once, on first run, and keeps it in the login Keychain. It never goes in the
repository, a log, a URL, a command line (where `ps` would show it), the settings file or the archive.

Where it comes from, in order: `$GIVENERGY_TOKEN` (for a scheduled run), then the Keychain. With neither, the caller
asks: the application in a secure dialog (`misc.mm` notes §1), the command line tool at the terminal
(`givarchiver.c` notes §3). GivEnergy > Forget Token..., or `givarchiver forget-token`, removes it.

## 1. Why the Keychain and not a file (2026-12-12)

A token in a file is one `cp` or backup away from leaking, and only as safe as its mode bits. The Keychain
encrypts it at rest, locks with the login session, and keeps it out of Time Machine's plain files. It is a generic
password item, service `GivEnergyArchiver`, account `api-token`, and can be seen or deleted in Keychain Access.

The item's access list names the binary that created it by its code signature. The build is ad-hoc signed, so each
rebuild is a "different" program and macOS asks once whether it may read the item: answer Always Allow. That
prompt is the Keychain doing its job, not a fault.

## 2. Saving only what works

A typed token is saved only after the API has answered a request with it (`worker.c` notes §3), so a mistyped one
is not kept. The buffers holding it are cleared once libcurl has its own copy in the header.

## 3. The Octopus key

A second Keychain item, service `GivEnergyArchiver`, account `octopus-api-key`, with `$OCTOPUS_API_KEY` in front
of it. It can read the account's address, meters and every reading, so it is treated exactly like the token.

## 4. The MyEnergi key

A third Keychain item, account `myenergi-api-key`, with `$MYENERGI_API_KEY` in front of it. Its user name, the hub
serial, is not secret and is kept in the archive's meta, like the Octopus account number.

## 5. The older Octopus account's key

A second Octopus Keychain item, `octopus-api-key-older`, for an account from before a change (`octoFetch.c` notes
§7). `$OCTOPUS_API_KEY` stands in for the current account's key only.

## 6. One Keychain item for every key (2026-12-12)

Every key is kept in one generic password, service `GivEnergyArchiver`, account `credentials`, as `field=value`
lines (`givenergy`, `octopus`, `octopus-older`, `myenergi`). The reason is the build's signature: without a paid
developer account each build is signed ad hoc, macOS grants "Always Allow" to the exact build, and so each new
build asked once per item. With one item it asks once. `credentials_lookup()` reads them all in one call, for the
places that want several (the snapshot's "in Keychain" flags, a fetch). Saving or forgetting one key rewrites the
item; forgetting the last deletes it. The environment variables still stand in for a key, and when one does the
Keychain is not read for it.
