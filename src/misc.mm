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

// notes §4: Cocoa's text fields take Cmd-V and the rest from the Edit menu's key equivalents
static void add_edit_menu(NSMenu * menuBar) {
    NSMenuItem * holder;
    NSMenu *     edit;

    if ([menuBar itemWithTitle:@"Edit"] != nil) {
        return;
    }
    holder         = [[NSMenuItem alloc] initWithTitle:@"Edit" action:NULL keyEquivalent:@""];
    edit           = [[NSMenu alloc] initWithTitle:@"Edit"];
    [edit addItemWithTitle:@"Undo" action:NSSelectorFromString(@"undo:") keyEquivalent:@"z"];
    [[edit addItemWithTitle:@"Redo" action:NSSelectorFromString(@"redo:") keyEquivalent:@"z"]
     setKeyEquivalentModifierMask:NSEventModifierFlagCommand | NSEventModifierFlagShift];
    [edit addItem:[NSMenuItem separatorItem]];
    [edit addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [edit addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [edit addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [edit addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    holder.submenu = edit;
    [menuBar addItem:holder];
}

void setup_main_menu(void) {
    NSMenu * menuBar = [[NSApplication sharedApplication] mainMenu];

    if (menuBar == nil) {
        menuBar = [[NSMenu alloc] init];
        [[NSApplication sharedApplication] setMainMenu:menuBar];
    }
    add_edit_menu(menuBar);
}

bool ask_token_dialog(char * out, size_t outSize) {   // notes §1
    NSAlert *           alert = [[NSAlert alloc] init];
    NSSecureTextField * field = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(0, 0, 380, 24)];
    bool                ok    = false;

    alert.messageText                  = @"GivEnergy API token";
    alert.informativeText              = @"Paste a token made on the GivEnergy portal (Account Settings > API Tokens), with the "
                                         @"api:inverter scopes.\n\nIt is kept in your login Keychain - "
                                         @"nowhere else.";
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

bool ask_octopus_dialog(char * account, size_t accountSize, char * key, size_t keySize) {
    return account_key_dialog(@"Octopus Energy",
                              @"Your account number and API key let GivEnergyArchiver read your smart meter's half-hourly "
                              @"readings and your tariff history.\n\nThe key is kept in your login "
                              @"Keychain - nowhere else.",
                              @"Account number (A-XXXXXXXX, on your bill)",
                              @"API key (Octopus dashboard: Personal details > Developer settings)",
                              account, accountSize, key, keySize);
}

bool ask_myenergi_dialog(char * hub, size_t hubSize, char * key, size_t keySize) {
    return account_key_dialog(@"MyEnergi",
                              @"Your hub's serial number and an API key let GivEnergyArchiver read your zappi's charging "
                              @"history, minute by minute.\n\nMake the key at myaccount.myenergi.com (Products, Advanced, "
                              @"generate API key; it is shown once, and replaces any earlier key). It is kept in your login "
                              @"Keychain - nowhere else.",
                              @"Hub serial number (on the hub, or in the myenergi app)",
                              @"API key (myaccount.myenergi.com)",
                              hub, hubSize, key, keySize);
}

// notes §5: one labelled number field per figure
bool ask_case_settings(double * values, const char *const * labels, int count) {
    NSAlert *                       alert  = [[NSAlert alloc] init];
    NSMutableArray<NSArray *> *     rows   = [NSMutableArray array];
    NSMutableArray<NSTextField *> * fields = [NSMutableArray array];
    NSGridView *                    grid;
    bool                            ok     = false;

    for (int i = 0; i < count; i++) {
        NSTextField * label = [NSTextField labelWithString:[NSString stringWithUTF8String:labels[i]]];
        NSTextField * field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 110, 22)];

        field.stringValue                                        = [NSString stringWithFormat:@"%g", values[i]];
        field.alignment                                          = NSTextAlignmentRight;
        [field.widthAnchor constraintEqualToConstant:110].active = YES;
        [fields addObject:field];
        [rows addObject:@[label, field]];
    }

    grid                               = [NSGridView gridViewWithViews:rows];
    grid.rowSpacing                    = 6;
    grid.columnSpacing                 = 12;
    [grid setFrameSize:grid.fittingSize];
    alert.messageText                  = @"Case Study Settings";
    alert.informativeText              = @"The household's own figures for the SCENARIOS tab. They are kept in this Mac's "
                                         @"preferences, not in the archive. Leave a figure at 0 where it does not apply.";
    alert.accessoryView                = grid;
    [alert addButtonWithTitle:@"Save"];
    [alert addButtonWithTitle:@"Cancel"];
    alert.window.initialFirstResponder = fields.firstObject;

    if ([alert runModal] == NSAlertFirstButtonReturn) {
        for (int i = 0; i < count; i++) {
            NSString * text = [fields[i].stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];

            values[i] = (text.length > 0) ? fmax(0.0, text.doubleValue) : 0.0;
        }

        ok = true;
    }
    return ok;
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

// notes §6
unsigned char * rasterise_pound(int height, int * width, int * rows) {
    CTFontRef       font     = NULL;
    CGContextRef    context  = NULL;
    CGColorSpaceRef grey     = NULL;
    unsigned char * cover    = NULL;
    unsigned char * pixels   = NULL;
    UniChar         c        = 0;
    CGGlyph         glyph    = 0;
    CGPoint         at       = CGPointZero;
    CGRect          bounds   = CGRectZero;
    double          ascent   = 0.0;
    double          descent  = 0.0;
    double          em       = 0.0;
    int             baseline = 0;
    int             i        = 0;

    font     = CTFontCreateWithName(CFSTR("ArialMT"), 1000.0, NULL);

    if (font == NULL || height < 4) {
        if (font != NULL) {
            CFRelease(font);
        }
        return NULL;
    }

    for (c = 33; c < 127; c++) {   // SynthLib's height is the tallest and deepest of these
        if (CTFontGetGlyphsForCharacters(font, &c, &glyph, 1)) {
            bounds  = CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &glyph, NULL, 1);
            ascent  = fmax(ascent, CGRectGetMaxY(bounds));
            descent = fmax(descent, -CGRectGetMinY(bounds));
        }
    }

    CFRelease(font);
    em       = height * 1000.0 / (ascent + descent);
    font     = CTFontCreateWithName(CFSTR("ArialMT"), em, NULL);
    c        = 0x00A3;
    *width   = (int)ceil(em * 0.556) + 1;
    *rows    = height + 1;
    baseline = (int)lround(height * ascent / (ascent + descent));   // rows from the top
    cover    = (unsigned char *)calloc((size_t)*width ** rows, 1);
    pixels   = (unsigned char *)malloc((size_t)*width ** rows * 4);
    grey     = CGColorSpaceCreateDeviceGray();
    context  = (cover != NULL) ? CGBitmapContextCreate(cover, *width, *rows, 8, *width, grey, kCGImageAlphaNone) : NULL;

    if (context == NULL || pixels == NULL || font == NULL || !CTFontGetGlyphsForCharacters(font, &c, &glyph, 1)) {
        free(pixels);
        pixels = NULL;
    } else {
        CGContextSetGrayFillColor(context, 1.0, 1.0);
        CGContextSetShouldSmoothFonts(context, false);
        at = CGPointMake(0.0, *rows - baseline);
        CTFontDrawGlyphs(font, &glyph, &at, 1, context);
        CGContextFlush(context);

        for (i = 0; i < *width ** rows; i++) {
            pixels[i * 4]     = 255;
            pixels[i * 4 + 1] = 255;
            pixels[i * 4 + 2] = 255;
            pixels[i * 4 + 3] = cover[i];
        }
    }

    if (context != NULL) {
        CGContextRelease(context);
    }

    if (font != NULL) {
        CFRelease(font);
    }
    CGColorSpaceRelease(grey);
    free(cover);
    return pixels;
}
