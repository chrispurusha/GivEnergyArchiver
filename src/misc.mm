/*
 * GivEnergyArchiver - an archive of a GivEnergy system's history, for analysis.
 *
 * Copyright (C) 2026 Chris Turner
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
// Notes: Docs/code-notes/misc.mm.md - "// notes §k" refers there.

#import <Cocoa/Cocoa.h>

#import "misc.h"

void setup_main_menu(void) {
    NSMenu * menuBar = [[NSApplication sharedApplication] mainMenu];

    if (menuBar == nil) {
        menuBar = [[NSMenu alloc] init];
        [[NSApplication sharedApplication] setMainMenu:menuBar];
    }
}

bool ask_token_dialog(char * out, size_t outSize) {   // notes §1
    NSAlert *           alert = [[NSAlert alloc] init];
    NSSecureTextField * field = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(0, 0, 380, 24)];
    bool                ok    = false;

    alert.messageText                  = @"GivEnergy API token";
    alert.informativeText              = @"Paste a token made on the GivEnergy portal (Account Settings > API Tokens), with the "
                                         @"api:inverter scopes.\n\nIt is checked with one request, then kept in your login "
                                         @"Keychain - nowhere else.";
    alert.accessoryView                = field;
    [alert addButtonWithTitle:@"Use Token"];
    [alert addButtonWithTitle:@"Cancel"];
    alert.window.initialFirstResponder = field;

    if ([alert runModal] == NSAlertFirstButtonReturn) {
        NSString * token = [field.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];

        ok = (token.length > 0) && [token getCString:out maxLength:outSize encoding:NSUTF8StringEncoding];
    }
    field.stringValue                  = @"";
    return ok;
}

// notes §2: an account (plain) and a key (secure) for one source
static bool account_key_dialog(NSString * title, NSString * info, NSString * accountHint, NSString * keyHint,
                               char * account, size_t accountSize, char * key, size_t keySize) {
    NSAlert *           alert    = [[NSAlert alloc] init];
    NSView *            fields   = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 380, 84)];
    NSTextField *       number   = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 52, 380, 24)];
    NSSecureTextField * secret   = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(0, 8, 380, 24)];
    NSCharacterSet *    trimming = NSCharacterSet.whitespaceAndNewlineCharacterSet;
    bool                ok       = false;

    number.placeholderString           = accountHint;
    number.stringValue                 = [NSString stringWithUTF8String:account];
    secret.placeholderString           = keyHint;
    [fields addSubview:number];
    [fields addSubview:secret];

    alert.messageText                  = title;
    alert.informativeText              = info;
    alert.accessoryView                = fields;
    [alert addButtonWithTitle:@"Use These"];
    [alert addButtonWithTitle:@"Cancel"];
    alert.window.initialFirstResponder = (number.stringValue.length > 0) ? secret : number;

    if ([alert runModal] == NSAlertFirstButtonReturn) {
        NSString * accountText = [number.stringValue stringByTrimmingCharactersInSet:trimming].uppercaseString;
        NSString * keyText     = [secret.stringValue stringByTrimmingCharactersInSet:trimming];

        ok = (accountText.length > 0) && (keyText.length > 0)
             && [accountText getCString:account maxLength:accountSize encoding:NSUTF8StringEncoding]
             && [keyText getCString:key maxLength:keySize encoding:NSUTF8StringEncoding];
    }
    secret.stringValue                 = @"";
    return ok;
}

bool ask_octopus_dialog(bool older, char * account, size_t accountSize, char * key, size_t keySize) {
    if (older) {
        return account_key_dialog(@"Octopus Energy: Older Account",
                                  @"An Octopus account from before a change (a new account number, or another login), "
                                  @"with the API key that belongs to it, for readings the current account does not "
                                  @"give.\n\nThe key is checked with one request, then kept in your login Keychain - "
                                  @"nowhere else.",
                                  @"Older account number (A-XXXXXXXX)",
                                  @"Its API key",
                                  account, accountSize, key, keySize);
    }
    return account_key_dialog(@"Octopus Energy",
                              @"Your account number and API key let GivEnergyArchiver read your smart meter's half-hourly "
                              @"readings and your tariff history.\n\nThe key is checked with one request, then kept in your "
                              @"login Keychain - nowhere else.",
                              @"Account number (A-XXXXXXXX, on your bill)",
                              @"API key (Octopus dashboard: Personal details > Developer settings)",
                              account, accountSize, key, keySize);
}

bool ask_myenergi_dialog(char * hub, size_t hubSize, char * key, size_t keySize) {
    return account_key_dialog(@"MyEnergi",
                              @"Your hub's serial number and an API key let GivEnergyArchiver read your zappi's charging "
                              @"history, minute by minute.\n\nMake the key at myaccount.myenergi.com (Products, Advanced, "
                              @"generate API key; it is shown once, and replaces any earlier key). It is checked with one "
                              @"request, then kept in your login Keychain - nowhere else.",
                              @"Hub serial number (on the hub, or in the myenergi app)",
                              @"API key (myaccount.myenergi.com)",
                              hub, hubSize, key, keySize);
}

void reveal_in_finder(const char * path) {
    NSURL * url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];

    [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[url]];
}

void open_url(const char * url) {
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:[NSString stringWithUTF8String:url]]];
}

static bool panel_path(NSURL * url, char * out, size_t outSize) {
    return url != nil && [url.path getCString:out maxLength:outSize encoding:NSUTF8StringEncoding];
}

bool choose_save_file(const char * title, const char * defaultName, char * out, size_t outSize) {   // notes §3
    NSSavePanel * panel = [NSSavePanel savePanel];

    panel.title                = [NSString stringWithUTF8String:title];
    panel.nameFieldStringValue = [NSString stringWithUTF8String:defaultName];
    panel.canCreateDirectories = YES;
    return [panel runModal] == NSModalResponseOK && panel_path(panel.URL, out, outSize);
}

bool choose_open_file(const char * title, char * out, size_t outSize) {
    NSOpenPanel * panel = [NSOpenPanel openPanel];

    panel.title                   = [NSString stringWithUTF8String:title];
    panel.canChooseFiles          = YES;
    panel.canChooseDirectories    = NO;
    panel.allowsMultipleSelection = NO;
    return [panel runModal] == NSModalResponseOK && panel_path(panel.URL, out, outSize);
}

bool choose_folder(const char * title, char * out, size_t outSize) {
    NSOpenPanel * panel = [NSOpenPanel openPanel];

    panel.title                   = [NSString stringWithUTF8String:title];
    panel.prompt                  = @"Export Here";
    panel.canChooseFiles          = NO;
    panel.canChooseDirectories    = YES;
    panel.canCreateDirectories    = YES;
    panel.allowsMultipleSelection = NO;
    return [panel runModal] == NSModalResponseOK && panel_path(panel.URL, out, outSize);
}
