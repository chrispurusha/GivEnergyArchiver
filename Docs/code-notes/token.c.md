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

## 2. Saving on entry

A typed token or key is saved as soon as it is entered (`worker.c` notes §9); one its service refuses with a 401
or 403 is reported in the log, and Forget... clears it. The buffers holding it are cleared once libcurl has its
own copy.

## 3. The Octopus key

A second Keychain item, service `GivEnergyArchiver`, account `octopus-api-key`, with `$OCTOPUS_API_KEY` in front
of it. It can read the account's address, meters and every reading, so it is treated exactly like the token.

## 4. The MyEnergi key

A third Keychain item, account `myenergi-api-key`, with `$MYENERGI_API_KEY` in front of it. Its user name, the hub
serial, is not secret and is kept in the archive's meta, like the Octopus account number.

## 5. The older Octopus account's key (removed 2026-12-12)

Taken out with the feature (`octoFetch.c` notes §7). An `octopus-older` line left in the Keychain item is not read,
and goes at the next save, which writes only the fields it knows.

## 6. One Keychain item for every key (2026-12-12)

Every key is kept in one generic password, service `GivEnergyArchiver`, account `credentials`, as `field=value`
lines (`givenergy`, `octopus`, `myenergi`). The reason is the build's signature: without a paid
developer account each build is signed ad hoc, macOS grants "Always Allow" to the exact build, and so each new
build asked once per item. With one item it asks once. `credentials_lookup()` reads them all in one call, for the
places that want several (the snapshot's "in Keychain" flags, a fetch). Saving or forgetting one key rewrites the
item; forgetting the last deletes it. The environment variables still stand in for a key, and when one does the
Keychain is not read for it.

## 7. A failed read never becomes a save (2026-12-12)

Saving one key reads the bundle, changes that field and writes the bundle back over the old item. Until this date a
read that failed for any reason (access denied to a new ad-hoc build, a prompt dismissed, the login Keychain
locked) looked like an empty bundle, so the save wrote back only the one key and the owner's Octopus and MyEnergi
keys were lost. Now only `errSecItemNotFound` counts as "no keys yet"; any other failure saves nothing, keeps the
item as it is, and says so in the log.

## 8. An unreadable Keychain is not "no keys" (2026-12-12)

Each ad-hoc signed build is new to macOS, which asks before it lets it read the item; a missed or refused prompt
fails the read. `credentials_lookup()` now reports that as `keychainError` instead of returning no keys: the window
shows "Keychain unreadable" in place of "not set", and Fetch History says the keys are not lost and how to let the
app read them, rather than asking for the GivEnergy token again (which looked as if the keys had been forgotten).

## 9. Unsigned on Intel (2026-12-12)

On the owner's Intel Mac every new ad-hoc signed build got error -67671 (`errSecInternalError`) reading the item
the previous build had saved, with no prompt to allow it: the same small program reading the item worked unsigned
and failed once signed ad-hoc. Each build has its own code hash, and macOS refused the new one outright. This was
behind "the token is not stored" and the keys seeming to be forgotten after a build. `do-build` therefore leaves
the app unsigned on Intel (`GIVENERGYARCHIVER_SIGN=1` signs it anyway); Apple Silicon must run signed code, so it
still signs there, and the problem may show there too. A stable signing identity would be the general fix.

## 10. One identity for every build (2026-12-30)

Unsigned (§9), each build is still a different program to macOS, so each one was asked about, and "Allow" rather than
"Always Allow" meant every launch. Tried in a throwaway keychain with prompts off: a second build, unsigned or ad-hoc,
is refused the item the first one saved; signed with the same self-made certificate it reads it straight away.

`do-build` now signs with SynthLib's `tools/sign-local`, as the sibling projects do, which uses the certificate
"Local App Signing" when the keychain has one. The first certificate-signed build is asked about once, and those
after it are not. Without the certificate `do-build` says so and does as §9.

The app also looks after itself: it first reads with prompts off, and asks only when refused. If it is refused again
straight after a read the owner allowed, the permission was for that once, so it saves the item again as its own and
that build is not asked about again. A permission that lasts is left alone, so the app and `givarchiver` do not take
the item from each other.
