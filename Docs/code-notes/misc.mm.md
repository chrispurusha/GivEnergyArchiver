# misc.mm notes

The one Objective-C file: the empty main menu GLFW expects, and three things only Cocoa does well.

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
