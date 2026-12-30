# misc.mm notes

The one Objective-C file: the main menu GLFW expects (with an Edit menu, §4), and three things only Cocoa does well.

## 1. The token dialog (2026-12-12)

An `NSAlert` with an `NSSecureTextField`: the token is not shown, cannot be copied back out of the field, and macOS
turns on secure keyboard entry while the field has focus, so other apps cannot read the keystrokes. The field is
cleared before the dialog goes. SynthLib's own text input draws its characters, which is wrong for a secret.

## 2. Account-and-key dialogs

One dialog for Octopus (account number and key) and MyEnergi (hub serial and key). The account in a plain field (prefilled when set: it is not a secret, only private) and the key in a
secure one, both trimmed; the account number is upper-cased.

## 3. File panels

The native save and open panels, for exporting and importing the archive and choosing the CSV folder. A path the
owner picks in a panel is one the app may write without asking macOS for folder access.

## 4. The Edit menu (2026-12-12)

An `NSTextField` has no key handling of its own for Cmd-V, Cmd-C, Cmd-X, Cmd-A or Cmd-Z: they are the key
equivalents of the Edit menu's items, sent up the responder chain to the field editor. GLFW's menu bar has no Edit
menu, so in the dialogs those keys did nothing and a token could only be pasted with the right-click menu. The
native menu bar now has the standard Edit menu; the window's own menus are SynthLib's and unaffected. A secure field
still refuses Cut and Copy, so a key cannot be copied back out.

## 5. Case study settings (2026-12-12)

A grid of labelled number fields in an `NSAlert`, one per figure the SCENARIOS tab needs from the owner (install
cost, petrol price and mpg, the EV's miles, heat pump COP, boiler efficiency, the solar farm's terms). The window
supplies the labels and values and keeps them in the prefs (`graphics.c` notes §14); a field that is not a number,
or is negative, is taken as 0.

## 6. The pound sign (2026-12-30)

`rasterise_pound()` draws it with Core Text in Arial, the font SynthLib loads on the Mac, at the size SynthLib would:
its text height is the tallest ascent plus the deepest descent of the printable ASCII characters, so those are
measured here too, for the size and the baseline. White, with the coverage as alpha, as SynthLib's own glyphs are.
