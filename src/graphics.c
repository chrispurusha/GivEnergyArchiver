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
// Notes: Docs/code-notes/graphics.c.md - "// notes §k" refers there.

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define GL_SILENCE_DEPRECATION    1
#include <GLFW/glfw3.h>
#pragma clang diagnostic pop

#include <math.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>

// notes §1
#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "../../SynthLib/ThirdParty/glfw/deps/stb_image_write.h"
#pragma clang diagnostic pop

#include "synthlibDefs.h"
#include "synthlibGlobals.h"
#include "synthlibWindow.h"
#include "synthlibPersistence.h"
#include "synthlibPopups.h"
#include "controlHelp.h"
#include "tooltip.h"
#include "alertDialog.h"
#include "animation.h"
#include "contextMenu.h"
#include "geometry.h"
#include "inputState.h"
#include "prefs.h"
#include "utilsGraphics.h"
#include "appMenuBar.h"
#include "geDefs.h"
#include "geHelp.h"
#include "graphics.h"
#include "misc.h"
#include "octoFetch.h"
#include "scenarios.h"
#include "token.h"
#include "worker.h"

#define MARGIN_X       (16.0)
#define TITLE_Y        (34.0)
#define TABS_Y         (60.0)
#define TAB_H          (20.0)
#define BUTTONS_Y      (94.0)
#define BUTTON_H       (26.0)
#define GE_Y           (140.0)  // the GivEnergy section
#define OCTO_Y         (226.0)  // the Octopus section
#define ME_Y           (294.0)  // the MyEnergi section
#define SECTION_X      (130.0)  // a section's Set Up button
#define STATUS_X       (256.0)
#define LINE_H         (18.0)
#define TEXT_H         (12.0)
#define BAR_Y          (388.0)
#define ROW_H          (14.0)   // one source's row in the coverage chart
#define ROW_GAP        (5.0)
#define BAR_H          (3.0 * ROW_H + 2.0 * ROW_GAP)
#define BAR_LABEL_W    (80.0)
#define LOG_Y          (496.0)
#define LOG_LINE_H     (15.0)
#define LOG_TEXT_H     (11.0)

static const tRgb    kComplete  = {0.30, 0.75, 0.40};
static const tRgb    kPartial   = RGB_ORANGE_2;
static const tRgb    kReadings  = {0.35, 0.78, 0.80};  // notes §19: from the meters' monthly readings
static const tRgb    kBills     = {0.72, 0.62, 0.92};  // notes §19: from the kWh on the bills
static const tRgb    kEmpty     = {0.45, 0.45, 0.50};
static const tRgb    kMissing   = {0.17, 0.17, 0.19};
static const tRgb    kText      = {0.92, 0.92, 0.94};
static const tRgb    kDim       = RGB_GREY_7;
static const tRgb    kPaid      = {0.30, 0.75, 0.40};
static const tRgb    kNoBattery = RGB_ORANGE_2;
static const tRgb    kNoSystem  = {0.45, 0.55, 0.80};

static tWorkerState  gView;  // the worker's state as of this frame
static tRectangle    gFetchButton;
static tRectangle    gGivEnergyButton;
static tRectangle    gOctopusButton;
static tRectangle    gMyEnergiButton;
static tRectangle    gRecalcButton;
static tRectangle    gCsvButton;
static tRectangle    gSettingsButton;
static tCaseSettings gCase;                              // notes §14: the owner's figures, from the prefs
static int           gYear;                              // notes §29: the case year shown, 0 the newest, or ANALYSIS_ALL_YEARS
static tRectangle    gYearRects[ANALYSIS_MAX_YEARS + 1]; // as drawn this frame, the mean year last
static int           gYearRectCount;

typedef enum {   // notes §6
    eTabData,
    eTabSavings,
    eTabOverTime,
    eTabMonths,
    eTabCar,
    eTabScenarios,
    eTabCount
} tTab;

static const char *  kTabTitles[eTabCount]   = {"DATA", "SAVINGS", "OVER TIME", "MONTHS", "CAR", "SCENARIOS"};
static tTab          gTab;
static tRectangle    gTabRects[eTabCount];

typedef enum {   // notes §34
    eTimeCosts,
    eTimeBreakEven,
    eTimeCo2,
    eTimeCount
} tTimeView;

static const char *  kTimeTitles[eTimeCount] = {"Costs", "Break-even", "CO2"};
static tTimeView     gTimeView;
static tRectangle    gTimeRects[eTimeCount];
static tRectangle    gShotButton;    // notes §23
static bool          sShotWanted;
static char          sShotNote[200]; // notes §24: what the last screenshot did, shown by the button
static double        sShotNoteUntil;
static bool          sMouseHeld;     // notes §25: a button is drawn pressed while held on it, acts on release
static tCoord        sPressAt;
static tCoord        sCursor;
static bool          sAway;          // the pointer is outside the window
static bool          sKeyRepeats;
static tAnimation    sReveal;        // notes §27: OVER TIME drawing itself in

#define MAX_LABELLED    64             // notes §26: the backdoor's BUTTON finds a button by its label
static struct {
    char       label[48];
    tRectangle rect;
}                    sLabelled[MAX_LABELLED];
static int           sLabelledCount;
static char          gArchivePath[1024];

// notes §13: for screenshots, the system's identifiers drawn as Xs
static bool          sHideIds;

static void mask_word(char * s, const char * word) {
    size_t length = strlen(word);
    char * at;

    if (length < 3 || strspn(word, "X") == length) {
        return;
    }

    while ((at = strstr(s, word)) != NULL) {
        memset(at, 'X', length);
    }
}

static const char * masked(const char * s) {
    static char  buffer[1024];
    const char * home = getenv("HOME");

    if (!sHideIds) {
        return s;
    }
    snprintf(buffer, sizeof(buffer), "%s", s);
    mask_word(buffer, gView.serial);
    mask_word(buffer, gView.octoAccount);
    mask_word(buffer, gView.meHub);
    mask_word(buffer, gView.meZappi);

    if (home != NULL) {
        mask_word(buffer, home);
    }
    return buffer;
}

// notes §33: the pound sign, which SynthLib's ASCII atlas has not got, as a texture for each height drawn
#define POUND          "£"
#define POUND_SIZES    16

static void draw_pound(double x, double y, double h) {
    static struct {
        int      height;    // framebuffer pixels
        int      width;
        int      rows;
        uint32_t texture;
    }               sPounds[POUND_SIZES];
    static int      sCount = 0;
    int             height = (int)lround(h * gGlobalGuiScale);
    unsigned char * pixels = NULL;
    int             width  = 0;
    int             rows   = 0;
    int             i      = 0;

    while (i < sCount && sPounds[i].height != height) {
        i++;
    }

    if (i == sCount) {
        if (i == POUND_SIZES) {   // the window has been resized a good deal: start again
            for (i = 0; i < sCount; i++) {
                render_backend_texture_destroy(sPounds[i].texture);
            }

            sCount = 0;
            i      = 0;
        }
        pixels             = rasterise_pound(height, &width, &rows);

        if (pixels == NULL) {
            return;
        }
        sPounds[i].height  = height;
        sPounds[i].width   = width;
        sPounds[i].rows    = rows;
        sPounds[i].texture = render_backend_texture_create(width, rows, pixels, eTextureNearest);
        sCount             = i + 1;
        free(pixels);
    }
    render_texture_region(mainArea, (tRectangle){{round(x * gGlobalGuiScale) / gGlobalGuiScale, round(y * gGlobalGuiScale) / gGlobalGuiScale},
                                                 {sPounds[i].width / gGlobalGuiScale, sPounds[i].rows / gGlobalGuiScale}
                          }, sPounds[i].texture, (tRectangle){{0.0, 0.0}, {1.0, 1.0}});
}

static void text(double x, double y, double h, tRgb colour, const char * s) {
    char   line[1024] = "";
    char * at         = line;

    snprintf(line, sizeof(line), "%s", masked(s));
    set_rgb_colour(colour);

    while ((at = strstr(at, POUND)) != NULL) {   // two spaces are as wide as it is
        *at   = '\0';
        draw_pound(x + get_text_width(line, h, eNoCache), y, h);
        at[0] = ' ';
        at[1] = ' ';
        at   += 2;
    }
    render_text(mainArea, (tRectangle){{x, y}, {0.0, h}}, line);
}

bool app_identifiers_hidden(void) {
    return sHideIds;
}

void app_toggle_identifiers(void) {
    sHideIds = !sHideIds;
    prefs_set_int(PREF_HIDE_IDS, sHideIds ? 1 : 0);
    synthlib_request_redraw();
}

static bool inside(tRectangle r, tCoord c);

// notes §30: the figures of what is under the mouse, drawn over everything else at the end of the frame
#define TIP_LINES    14
static struct {
    char title[64];
    char label[TIP_LINES][48];
    char value[TIP_LINES][48];
    tRgb colour[TIP_LINES];
    int  count;
    bool shown;
} sTip;

// notes §27: a picture shows the finished chart, never one part way
static double progress_of(tAnimation * a) {
    if (sShotWanted || (getenv("GE_SCREENSHOT") != NULL)) {
        animation_finish(a);
    }
    return animation_progress(a);
}

static void select_tab(tTab tab) {
    gTab = tab;

    if (tab == eTabOverTime) {
        animation_start(&sReveal, 1.2, eEaseInOut);
    }
    synthlib_request_redraw();
}

// notes §25: drawn pressed while the mouse went down on it and is still on it
// notes §37: geHelp.h's words for something drawn, under its name
static void help_tip(tRectangle r, const char * section, const char * name) {
    char         words[400] = "";
    char         plain[48]  = "";
    char *       pound      = NULL;
    const char * help       = NULL;

    if (!tooltip_wanted(r)) {
        return;
    }
    snprintf(plain, sizeof(plain), "%s", name);
    pound = strstr(plain, " " POUND);

    if (pound != NULL) {   // "Paid £"
        *pound = '\0';
    }
    help  = synthlib_help_find(kGeHelp, sizeof(kGeHelp) / sizeof(kGeHelp[0]), NULL, section, plain);

    if (help != NULL) {
        snprintf(words, sizeof(words), "%s\n%s", plain, help);
        tooltip_at(r, words);
    }
}

// a column's heading, by its right edge
static void head_tip(const char * section, const char * title, double right, double y) {
    double w = get_text_width(title, 11.0, eNoCache);

    help_tip((tRectangle){{right - w - 4.0, y - 4.0}, {w + 8.0, 19.0}}, section, title);
}

void app_toggle_tooltips(void) {
    tooltip_turn(!tooltip_on());
    prefs_set_int(PREF_TOOLTIPS, tooltip_on() ? 1 : 0);
    synthlib_request_redraw();
}

static tRectangle face(tRectangle r, tRgb colour, const char * label) {
    tRectangle drawn;

    if (sMouseHeld && inside(r, sPressAt) && inside(r, sCursor)) {
        draw_button_next_pressed();
    }
    drawn = draw_button_face(mainArea, r, colour);

    if ((label != NULL) && (sLabelledCount < MAX_LABELLED)) {
        snprintf(sLabelled[sLabelledCount].label, sizeof(sLabelled[0].label), "%s", label);
        sLabelled[sLabelledCount++].rect = r;
    }

    if (label != NULL) {
        help_tip(r, "BUTTON", label);
    }
    return drawn;
}

// notes §4: a button face with the label at the window's text size
static tRectangle button(double x, double y, double w, const char * label, tRgb colour) {
    tRectangle r = face((tRectangle){{x, y}, {w, BUTTON_H}}, colour, label);

    text(x + (w - get_text_width(label, TEXT_H, eNoCache)) / 2.0, y + (BUTTON_H - TEXT_H) / 2.0, TEXT_H,
         contrasting_text_colour(colour), label);
    return r;
}

void app_fetch(void) {   // notes §2
    static tFetchRequest request;
    static tCredentials  keys;
    tTokenSource         source;

    if (gView.busy) {
        return;
    }
    memset(&request, 0, sizeof(request));
    credentials_lookup(&keys);   // one Keychain read (token.c notes §6)

    if (keys.keychainError != 0) {   // token.c notes §8: the keys are there but unread; do not ask for them again
        static char message[400];
        int         error = keys.keychainError;

        memset(&keys, 0, sizeof(keys));
        snprintf(message, sizeof(message), "macOS did not let GivEnergyArchiver read its keys (Keychain error %d), so "
                 "nothing was fetched. Your keys are not lost. Quit and open the app again, and choose Always Allow "
                 "when macOS asks.", error);
        show_alert("Keychain", message);
        worker_refresh();
        return;
    }
    source             = keys.givenergy;
    snprintf(request.token, sizeof(request.token), "%s", keys.givenergyKey);

    if (source == eTokenNone) {
        if (!ask_token_dialog(request.token, sizeof(request.token))) {
            memset(&request, 0, sizeof(request));
            memset(&keys, 0, sizeof(keys));
            return;
        }
        source = eTokenTyped;
    }
    request.tokenTyped = (source == eTokenTyped);

    if (gView.octoAccount[0] != '\0') {   // Octopus too, once it is set up
        snprintf(request.octoKey, sizeof(request.octoKey), "%s", keys.octopusKey);
    }

    if (gView.meHub[0] != '\0') {   // and MyEnergi
        snprintf(request.meKey, sizeof(request.meKey), "%s", keys.myenergiKey);
    }
    memset(&keys, 0, sizeof(keys));
    request.pageSize   = (int)prefs_get_int(PREF_PAGE_SIZE, DEFAULT_PAGE_SIZE);
    worker_fetch(&request);
    memset(&request, 0, sizeof(request));
    synthlib_request_redraw();
}

// token.c notes §8: "unreadable" when the Keychain refused, rather than "not set"
static const char * key_state(bool have) {
    static char unreadable[64];

    if (have) {
        return "in Keychain";
    }

    if (gView.keychainError == 0) {
        return "not set";
    }
    snprintf(unreadable, sizeof(unreadable), "Keychain unreadable (error %d)", gView.keychainError);
    return unreadable;
}

// notes §5: an Octopus account number is letters, digits and dashes; nothing else goes into a URL
static bool account_number_valid(const char * number) {
    if (number[0] == '\0' || strlen(number) > 20) {
        return false;
    }

    for (const char * c = number; *c != '\0'; c++) {
        if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-')) {
            return false;
        }
    }

    return true;
}

void app_setup_octopus(void) {
    static tFetchRequest request;

    if (gView.busy) {
        show_alert("Octopus", "Wait for the fetch to finish (or stop it) first.");
        return;
    }
    memset(&request, 0, sizeof(request));
    snprintf(request.octoAccount, sizeof(request.octoAccount), "%s", gView.octoAccount);

    if (!ask_octopus_dialog(request.octoAccount, sizeof(request.octoAccount), request.octoKey,
                            sizeof(request.octoKey))) {
        memset(&request, 0, sizeof(request));
        return;
    }

    if (!account_number_valid(request.octoAccount)) {
        memset(&request, 0, sizeof(request));
        show_alert("Octopus", "That does not look like an account number: it should be like A-1234ABCD.");
        return;
    }
    request.octoKeyTyped = true;
    worker_fetch(&request);   // Octopus only: no GivEnergy token
    memset(&request, 0, sizeof(request));
    synthlib_request_redraw();
}

// notes §7: a hub serial is digits; nothing else goes into the login
static bool hub_serial_valid(const char * serial) {
    size_t length = strlen(serial);

    return length >= 4 && length <= 12 && strspn(serial, "0123456789") == length;
}

void app_setup_myenergi(void) {
    static tFetchRequest request;

    if (gView.busy) {
        show_alert("MyEnergi", "Wait for the fetch to finish (or stop it) first.");
        return;
    }
    memset(&request, 0, sizeof(request));
    snprintf(request.meHub, sizeof(request.meHub), "%s", gView.meHub);

    if (!ask_myenergi_dialog(request.meHub, sizeof(request.meHub), request.meKey, sizeof(request.meKey))) {
        memset(&request, 0, sizeof(request));
        return;
    }

    if (!hub_serial_valid(request.meHub)) {
        memset(&request, 0, sizeof(request));
        show_alert("MyEnergi", "That does not look like a hub serial number: it should be digits only.");
        return;
    }
    request.meKeyTyped = true;
    worker_fetch(&request);   // MyEnergi only
    memset(&request, 0, sizeof(request));
    synthlib_request_redraw();
}

static void on_forget_myenergi_confirmed(bool confirmed) {
    if (confirmed) {
        worker_log(myenergi_key_forget() ? "The MyEnergi key is gone from the Keychain." : "Could not remove the MyEnergi key.");
        worker_refresh();
    }
}

void app_forget_myenergi(void) {
    show_confirm("MyEnergi: Forget Key", "Remove the MyEnergi API key from your Keychain? MyEnergi is then left out of "
                 "fetches until it is set up again.", "Forget", on_forget_myenergi_confirmed);
}

static void on_forget_octopus_confirmed(bool confirmed) {
    if (confirmed) {
        worker_log(octopus_key_forget() ? "The Octopus key is gone from the Keychain." : "Could not remove the Octopus key.");
        worker_refresh();
    }
}

void app_forget_octopus(void) {
    show_confirm("Octopus: Forget Key", "Remove the Octopus API key from your Keychain? Octopus is then left out of "
                 "fetches until it is set up again.", "Forget", on_forget_octopus_confirmed);
}

void app_stop(void) {
    worker_stop();
}

static void on_forget_confirmed(bool confirmed) {
    if (confirmed) {
        worker_log(token_forget() ? "The saved token is gone from the Keychain." : "Could not remove the token.");
        worker_refresh();
    }
}

void app_forget_token(void) {
    show_confirm("GivEnergy: Forget Token", "Remove the GivEnergy API token from your Keychain? The next fetch will ask for it again.",
                 "Forget", on_forget_confirmed);
}

void app_reveal_archive(void) {
    reveal_in_finder(gArchivePath);
}

void app_setup_givenergy(void) {   // notes §7
    static tFetchRequest request;

    if (gView.busy) {
        show_alert("GivEnergy", "Wait for the fetch to finish (or stop it) first.");
        return;
    }
    memset(&request, 0, sizeof(request));

    if (!ask_token_dialog(request.token, sizeof(request.token))) {
        memset(&request, 0, sizeof(request));
        return;
    }
    request.tokenTyped = true;
    request.pageSize   = (int)prefs_get_int(PREF_PAGE_SIZE, DEFAULT_PAGE_SIZE);
    worker_fetch(&request);   // GivEnergy only
    memset(&request, 0, sizeof(request));
    synthlib_request_redraw();
}

// notes §14: the case study's figures, each a pref
static const struct {
    const char * key;
    const char * label;
    size_t       offset;
} kCaseFields[] = {
    {"case.solarPounds",      "Solar panels, fitted (£)",                             offsetof(tCaseSettings, solarPounds)        },
    {"case.inverterPounds",   "Inverter, fitted (£)",                                 offsetof(tCaseSettings, inverterPounds)     },
    {"case.batteryPounds",    "Battery, fitted (£)",                                  offsetof(tCaseSettings, batteryPounds)      },
    {"case.installPounds",    "Or the whole install, if not split (£)",               offsetof(tCaseSettings, installPounds)      },
    {"case.petrolPence",      "Petrol price if no pump prices (p/litre)",             offsetof(tCaseSettings, petrolPencePerLitre)},
    {"case.mpg",              "The petrol car's mpg",                                 offsetof(tCaseSettings, mpg)                },
    {"case.evMilesPerKwh",    "The EV's miles per kWh",                               offsetof(tCaseSettings, evMilesPerKwh)      },
    {"case.publicPence",      "Public charging, pence a kWh (estimate)",              offsetof(tCaseSettings, publicPencePerKwh)  },
    {"case.annualMiles",      "Miles a year (0: from the kWh charged)",               offsetof(tCaseSettings, annualMiles)        },
    {"case.heatPumpCop",      "Heat pump COP over the year",                          offsetof(tCaseSettings, heatPumpCop)        },
    {"case.boilerEfficiency", "Gas boiler efficiency (0 to 1)",                       offsetof(tCaseSettings, boilerEfficiency)   },
    {"case.farmPounds",       "Solar farm shares: cost (£)",                          offsetof(tCaseSettings, farmPounds)         },
    {"case.farmKwhPerYear",   "Solar farm shares: kWh a year credited",               offsetof(tCaseSettings, farmKwhPerYear)     },
    {"case.farmCreditPence",  "Solar farm credit, pence a kWh (0: your export rate)", offsetof(tCaseSettings, farmCreditPence)    },
};
enum {kCaseFieldCount = sizeof(kCaseFields) / sizeof(kCaseFields[0])};

static double * case_field(tCaseSettings * settings, int i) {
    return (double *)((char *)settings + kCaseFields[i].offset);
}

static void load_case_settings(void) {
    tCaseSettings defaults;

    case_settings_defaults(&defaults);

    for (int i = 0; i < kCaseFieldCount; i++) {
        *case_field(&gCase, i) = prefs_get_double(kCaseFields[i].key, *case_field(&defaults, i));
    }

    worker_set_case_settings(&gCase);
}

void app_case_settings(void) {
    double       values[kCaseFieldCount];
    const char * labels[kCaseFieldCount];

    for (int i = 0; i < kCaseFieldCount; i++) {
        values[i] = *case_field(&gCase, i);
        labels[i] = kCaseFields[i].label;
    }

    if (ask_case_settings(values, labels, kCaseFieldCount)) {
        for (int i = 0; i < kCaseFieldCount; i++) {
            *case_field(&gCase, i) = values[i];
            prefs_set_double(kCaseFields[i].key, values[i]);
        }

        worker_set_case_settings(&gCase);
        gTab = eTabScenarios;
    }
}

void app_recalculate(void) {
    worker_analyse();
}

void app_export_csv(void) {   // notes §8
    char folder[1024];

    if (choose_folder("Export the analysis as CSV", folder, sizeof(folder))) {
        worker_export_csv(folder);
        gTab = eTabData;   // the log says where it went
    }
}

void app_export_archive(void) {   // notes §8
    char      path[1024];
    char      name[64];
    time_t    now = time(NULL);
    struct tm local;

    localtime_r(&now, &local);
    strftime(name, sizeof(name), "GivEnergyArchiver %Y-%m-%d.sqlite", &local);

    if (choose_save_file("Export the archive", name, path, sizeof(path))) {
        worker_export_archive(path);
        gTab = eTabData;
    }
}

void app_import_archive(void) {
    char path[1024];

    if (choose_open_file("Import an archive exported from another Mac", path, sizeof(path))) {
        worker_import_archive(path);
        gTab = eTabData;
    }
}

static void draw_header(void) {
    char status[200];

    text(MARGIN_X, TITLE_Y, 18.0, kText, WINDOW_TITLE);

    if (gView.serial[0] == '\0') {
        snprintf(status, sizeof(status), "No inverter yet: GivEnergy > Set Up... finds it");
    } else {
        snprintf(status, sizeof(status), "Inverter %s, commissioned %s", gView.serial,
                 (gView.commissioned[0] != '\0') ? gView.commissioned : "(date not given)");
    }
    text(210.0, TITLE_Y + 4.0, TEXT_H, kDim, status);
}

static const char * plural(int n) {
    return (n == 1) ? "" : "s";
}

static void section_title(double y, const char * title) {
    text(MARGIN_X, y + 4.0, 16.0, kText, title);
}

static void draw_fetch_row(void) {
    gFetchButton = button(MARGIN_X, BUTTONS_Y, 150.0, gView.busy ? "Stop" : "Fetch History",
                          gView.busy ? (tRgb){0.80, 0.38, 0.32}
                                                                : (tRgb)RGB_ORANGE_1);
    text(MARGIN_X + 166.0, BUTTONS_Y + 7.0, TEXT_H, kDim,
         gView.busy ? "Fetching..." : "Fetches every source that is set up, newest first; run it again to carry on.");
}

// notes §7: one section per source, each with the same controls
static void draw_givenergy(void) {
    char line[220];
    int  done = gView.points.days[eDayComplete] + gView.points.days[eDayEmpty];

    section_title(GE_Y, "GivEnergy");
    gGivEnergyButton = button(SECTION_X, GE_Y, 110.0, "Set Up...", (tRgb)RGB_GREY_5);
    help_tip((tRectangle){{MARGIN_X, GE_Y + 30.0}, {700.0, 20.0}}, "DATA", "GivEnergy");
    help_tip((tRectangle){{STATUS_X, GE_Y}, {500.0, BUTTON_H}}, "DATA", "GivEnergy");
    help_tip(gGivEnergyButton, "SETUP", "GivEnergy");

    if (gView.geResumeAt > 0) {   // notes §5
        char      when[32];
        time_t    resume = (time_t)gView.geResumeAt;
        struct tm local;

        localtime_r(&resume, &local);
        strftime(when, sizeof(when), "%a %H:%M", &local);
        snprintf(line, sizeof(line), "Token %s - daily limit reached (%d requests today): fetching again %s",
                 key_state(gView.haveToken), gView.requestsToday, when);
        text(STATUS_X, GE_Y + 7.0, TEXT_H, (tRgb)RGB_ORANGE_2, line);
    } else {
        snprintf(line, sizeof(line), "Token %s - %d request%s today", key_state(gView.haveToken),
                 gView.requestsToday, plural(gView.requestsToday));
        text(STATUS_X, GE_Y + 7.0, TEXT_H, kDim, line);
    }

    if (gView.serial[0] == '\0') {
        text(MARGIN_X, GE_Y + 34.0, TEXT_H, kText, "Nothing held yet.");
        return;
    }
    snprintf(line, sizeof(line), "Data points: %d of %d days held%s%s%s%s   (%d partial, %d with no data)", done,
             gView.coverageDays, (gView.points.oldest[0] != '\0') ? ", from " : "", gView.points.oldest,
             (gView.points.oldest[0] != '\0') ? " to " : "", gView.points.newest, gView.points.days[eDayPartial],
             gView.points.days[eDayEmpty]);
    text(MARGIN_X, GE_Y + 34.0, TEXT_H, kText, line);
}

static void draw_octopus(void) {
    char line[220];

    section_title(OCTO_Y, "Octopus");
    gOctopusButton = button(SECTION_X, OCTO_Y, 110.0, "Set Up...", (tRgb)RGB_GREY_5);
    help_tip((tRectangle){{MARGIN_X, OCTO_Y + 30.0}, {700.0, 20.0}}, "DATA", "Octopus");
    help_tip(gOctopusButton, "SETUP", "Octopus");

    if (gView.octoAccount[0] == '\0') {
        text(STATUS_X, OCTO_Y + 7.0, TEXT_H, kDim, "Not set up");
        text(MARGIN_X, OCTO_Y + 34.0, TEXT_H, kText,
             "Set Up... asks for your account number and API key, to read your smart meter and tariff history.");
        return;
    }
    snprintf(line, sizeof(line), "Account %s - key %s - %d request%s today", gView.octoAccount,
             key_state(gView.haveOctoKey), gView.octoRequestsToday, plural(gView.octoRequestsToday));
    text(STATUS_X, OCTO_Y + 7.0, TEXT_H, kDim, line);
    {
        char span[40] = "";

        if (gView.octoImport.oldest[0] != '\0') {
            snprintf(span, sizeof(span), " (%s to %s)", gView.octoImport.oldest, gView.octoImport.newest);
        }
        snprintf(line, sizeof(line), "Meter readings: import %d month%s%s, export %d month%s; tariff rates %d month%s",
                 gView.octoImport.days[eDayComplete], plural(gView.octoImport.days[eDayComplete]), span,
                 gView.octoExport.days[eDayComplete], plural(gView.octoExport.days[eDayComplete]),
                 gView.octoRates.days[eDayComplete], plural(gView.octoRates.days[eDayComplete]));
    }
    text(MARGIN_X, OCTO_Y + 34.0, TEXT_H, kText, line);
}

static void draw_myenergi(void) {
    char line[220];

    section_title(ME_Y, "MyEnergi");
    gMyEnergiButton = button(SECTION_X, ME_Y, 110.0, "Set Up...", (tRgb)RGB_GREY_5);
    help_tip((tRectangle){{MARGIN_X, ME_Y + 30.0}, {700.0, 20.0}}, "DATA", "MyEnergi");
    help_tip(gMyEnergiButton, "SETUP", "MyEnergi");

    if (gView.meHub[0] == '\0') {
        text(STATUS_X, ME_Y + 7.0, TEXT_H, kDim, "Not set up");
        text(MARGIN_X, ME_Y + 34.0, TEXT_H, kText,
             "Set Up... asks for your hub serial and API key, to read the zappi's own charging records.");
        return;
    }
    snprintf(line, sizeof(line), "Hub %s - key %s - %d request%s today", gView.meHub,
             key_state(gView.haveMeKey), gView.meRequestsToday, plural(gView.meRequestsToday));
    text(STATUS_X, ME_Y + 7.0, TEXT_H, kDim, line);

    if (gView.meZappi[0] == '\0') {
        text(MARGIN_X, ME_Y + 34.0, TEXT_H, kText, "No zappi found yet: Fetch History looks for it.");
        return;
    }
    snprintf(line, sizeof(line), "Zappi %s: %d day%s of minute-by-minute history%s%s%s%s   (%d with no data)",
             gView.meZappi, gView.meDays.days[eDayComplete] + gView.meDays.days[eDayPartial],
             plural(gView.meDays.days[eDayComplete] + gView.meDays.days[eDayPartial]),
             (gView.meDays.oldest[0] != '\0') ? ", from " : "", gView.meDays.oldest,
             (gView.meDays.oldest[0] != '\0') ? " to " : "", gView.meDays.newest, gView.meDays.days[eDayEmpty]);
    text(MARGIN_X, ME_Y + 34.0, TEXT_H, kText, line);
}

// notes §3: one row a source, on one timeline
static void draw_coverage_row(const unsigned char * states, double x0, double y, double dayW) {
    for (int i = 0; i < gView.coverageDays; i++) {
        int  run = 1;
        tRgb colour;

        while (i + run < gView.coverageDays && states[i + run] == states[i]) {
            run++;
        }

        switch (states[i]) {
            case eDayComplete: colour        = kComplete;
                break;

            case eDayPartial:  colour        = kPartial;
                break;

            case eDayEmpty:    colour        = kEmpty;
                break;

            case WORKER_DAY_READINGS: colour = kReadings;
                break;

            case WORKER_DAY_BILLS: colour    = kBills;
                break;

            default:           colour        = kMissing;
                break;
        }

        if (states[i] != eDayMissing) {
            set_rgb_colour(colour);
            render_rectangle(mainArea, (tRectangle){{x0 + i * dayW, y}, {run * dayW, ROW_H}});
        }
        i += run - 1;
    }
}

static void draw_coverage(double width) {
    static const char * kRowTitles[eSourceCount] = {"GivEnergy", "Octopus", "MyEnergi"};
    double              x0                       = MARGIN_X + BAR_LABEL_W;
    double              barW                     = width - MARGIN_X - x0;
    double              dayW;
    int                 lastYear                 = -1;

    char                title[80];

    snprintf(title, sizeof(title), "Held by day, %s to yesterday", gView.coverageFrom);
    text(MARGIN_X, BAR_Y - 22.0, TEXT_H, kDim, (gView.coverageFrom[0] != '\0') ? title : "Held by day");
    help_tip((tRectangle){{MARGIN_X, BAR_Y - 24.0}, {width - 2.0 * MARGIN_X, BAR_H + 42.0}}, "DATA", "Held by day");

    for (int s = 0; s < eSourceCount; s++) {
        double y = BAR_Y + s * (ROW_H + ROW_GAP);

        text(MARGIN_X, y + 1.0, 11.0, kDim, kRowTitles[s]);
        set_rgb_colour(kMissing);
        render_rectangle(mainArea, (tRectangle){{x0, y}, {barW, ROW_H}});
    }

    if (gView.coverageDays <= 0) {
        return;
    }
    dayW = barW / gView.coverageDays;

    for (int s = 0; s < eSourceCount; s++) {
        draw_coverage_row(gView.coverage[s], x0, BAR_Y + s * (ROW_H + ROW_GAP), dayW);
    }

    // year marks under the bar
    for (int i = 0; i < gView.coverageDays; i++) {
        struct tm parts = {0};
        char      label[8];
        int       year;
        int       dayOfYear;

        parts.tm_year = atoi(gView.coverageFrom) - 1900;
        parts.tm_mon  = atoi(gView.coverageFrom + 5) - 1;
        parts.tm_mday = atoi(gView.coverageFrom + 8) + i;
        parts.tm_hour = 12;
        timegm(&parts);
        year          = parts.tm_year + 1900;
        dayOfYear     = parts.tm_yday;

        if (year != lastYear && (dayOfYear == 0 || lastYear == -1)) {
            double x = x0 + i * dayW;

            set_rgb_colour(kDim);
            render_rectangle(mainArea, (tRectangle){{x, BAR_Y + BAR_H}, {1.0, 6.0}});
            snprintf(label, sizeof(label), "%d", year);
            text(x + 3.0, BAR_Y + BAR_H + 6.0, 10.0, kDim, label);
        }
        lastYear      = year;
    }

    // legend
    {
        static const struct {
            const char * label;
            tRgb         colour;
        }      kKeys[] = {
            {"held",             {0.30, 0.75, 0.40}},
            {"part held",        RGB_ORANGE_2},
            {"monthly readings", {0.35, 0.78, 0.80}},
            {"bills",            {0.72, 0.62, 0.92}},
            {"no data",          {0.45, 0.45, 0.50}},
            {"not fetched",      {0.17, 0.17, 0.19}},
        };
        double x       = width - MARGIN_X - 510.0;

        for (size_t k = 0; k < sizeof(kKeys) / sizeof(kKeys[0]); k++) {
            set_rgb_colour(kKeys[k].colour);
            render_rectangle(mainArea, (tRectangle){{x, BAR_Y - 21.0}, {10.0, 10.0}});
            text(x + 14.0, BAR_Y - 21.0, 10.0, kDim, kKeys[k].label);
            x += (k == 2) ? 115.0 : (k == 3) ? 55.0 : 85.0;
        }
    }
}

static void draw_log(double width, double height) {
    double top   = LOG_Y;
    double h     = height - top - MARGIN_X;
    int    shown = (int)((h - 12.0) / LOG_LINE_H);
    int    first = (gView.logCount > shown) ? gView.logCount - shown : 0;

    text(MARGIN_X, top - 20.0, TEXT_H, kDim, "Log");
    help_tip((tRectangle){{MARGIN_X, top - 22.0}, {60.0, 20.0}}, "DATA", "Log");
    set_rgb_colour((tRgb){0.12, 0.12, 0.13});
    render_rectangle(mainArea, (tRectangle){{MARGIN_X, top}, {width - 2.0 * MARGIN_X, h}});

    for (int i = first; i < gView.logCount; i++) {
        text(MARGIN_X + 8.0, top + 8.0 + (i - first) * LOG_LINE_H, LOG_TEXT_H, (tRgb){0.80, 0.85, 0.80}, gView.log[i]);
    }
}

static void draw_tabs(double width) {
    double x = MARGIN_X;

    gShotButton = face((tRectangle){{width - MARGIN_X - 100.0, TABS_Y}, {100.0, TAB_H}}, (tRgb)RGB_GREY_5, "Screenshot");

    if ((sShotNote[0] != '\0') && (glfwGetTime() < sShotNoteUntil)) {   // notes §24
        text(width - MARGIN_X - 110.0 - get_text_width(sShotNote, 11.0, eNoCache), TABS_Y + (TAB_H - 11.0) / 2.0, 11.0,
             kDim, sShotNote);
    }
    text(width - MARGIN_X - 100.0 + (100.0 - get_text_width("Screenshot", 11.0, eNoCache)) / 2.0,
         TABS_Y + (TAB_H - 11.0) / 2.0, 11.0, kText, "Screenshot");

    for (int i = 0; i < eTabCount; i++) {
        double w      = get_text_width(kTabTitles[i], 11.0, eNoCache) + 28.0;
        tRgb   colour = (i == (int)gTab) ? (tRgb)RGB_SECTION_PLUGIN : (tRgb)RGB_GREY_7;

        gTabRects[i] = face((tRectangle){{x, TABS_Y}, {w, TAB_H}}, colour, kTabTitles[i]);
        text(x + 14.0, TABS_Y + (TAB_H - 11.0) / 2.0, 11.0, contrasting_text_colour(colour), kTabTitles[i]);
        x           += w + 6.0;
    }
}

static void money(char * out, size_t size, double pence, int decimals) {
    double least = (decimals == 0) ? 50.0 : 0.5;   // what rounds to nothing has no sign

    snprintf(out, size, "%s" POUND "%.*f", (pence < -least) ? "-" : "", decimals, fabs(pence) / 100.0);
}

static void this_month(char * out) {
    time_t    now = time(NULL);
    struct tm local;

    localtime_r(&now, &local);
    strftime(out, 8, "%Y-%m", &local);
}

static void month_name(char * out, size_t size, const char * month) {   // "2026-11" -> "Nov 2026"
    static const char * kNames[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int                 m        = atoi(month + 5);

    snprintf(out, size, "%s %.4s", (m >= 1 && m <= 12) ? kNames[m - 1] : "?", month);
}

static double month_scale(const tAnalysisMonth * m) {   // analysis notes §6
    return (m->modelSlots >= 48) ? (m->daysInMonth * 48.0) / m->modelSlots : 0.0;
}

static void tip_start(const char * title) {
    memset(&sTip, 0, sizeof(sTip));
    snprintf(sTip.title, sizeof(sTip.title), "%s", title);
    sTip.shown = true;
}

static void tip_line(tRgb colour, const char * label, const char * format, ...) {
    va_list args;

    if (sTip.count >= TIP_LINES) {
        return;
    }
    va_start(args, format);
    vsnprintf(sTip.value[sTip.count], sizeof(sTip.value[0]), format, args);
    va_end(args);
    snprintf(sTip.label[sTip.count], sizeof(sTip.label[0]), "%s", label);
    sTip.colour[sTip.count++] = colour;
}

static void tip_money(tRgb colour, const char * label, double pence) {
    char pounds[32] = "";

    money(pounds, sizeof(pounds), pence, 2);
    tip_line(colour, label, "%s", pounds);
}

static void draw_tip(double width, double height) {
    double labelW = 0.0;
    double valueW = 0.0;
    double w      = 0.0;
    double h      = 0.0;
    double x      = sCursor.x + 14.0;
    double y      = sCursor.y + 14.0;
    int    i      = 0;

    if (!sTip.shown) {
        return;
    }

    for (i = 0; i < sTip.count; i++) {
        labelW = fmax(labelW, get_text_width(sTip.label[i], 11.0, eNoCache));
        valueW = fmax(valueW, get_text_width(sTip.value[i], 11.0, eNoCache));
    }

    w = fmax(labelW + 18.0 + valueW, get_text_width(sTip.title, 12.0, eNoCache)) + 20.0;
    h = 30.0 + sTip.count * 15.0;
    x = (x + w > width - 4.0) ? sCursor.x - 14.0 - w : x;
    x = fmax(4.0, x);
    y = fmax(4.0, fmin(y, height - h - 4.0));
    set_rgb_colour(kDim);
    render_rectangle(mainArea, (tRectangle){{x - 1.0, y - 1.0}, {w + 2.0, h + 2.0}});
    set_rgb_colour((tRgb){0.13, 0.13, 0.15});
    render_rectangle(mainArea, (tRectangle){{x, y}, {w, h}});
    text(x + 10.0, y + 7.0, 12.0, kText, sTip.title);

    for (i = 0; i < sTip.count; i++) {
        text(x + 10.0, y + 26.0 + i * 15.0, 11.0, kDim, sTip.label[i]);
        text(x + w - 10.0 - get_text_width(sTip.value[i], 11.0, eNoCache), y + 26.0 + i * 15.0, 11.0, sTip.colour[i],
             sTip.value[i]);
    }
}

// The column of `count` under the mouse, lit; -1 when it is elsewhere
static int hover_column(tRectangle plot, int count) {
    int at = -1;

    if (count > 0 && inside(plot, sCursor)) {
        at = (int)((sCursor.x - plot.coord.x) / (plot.size.w / count));
        at = (at >= count) ? count - 1 : at;
        set_rgb_colour((tRgb){0.38, 0.38, 0.42});
        render_rectangle(mainArea, (tRectangle){{plot.coord.x + at * plot.size.w / count, plot.coord.y},
                                                {plot.size.w / count, plot.size.h}
                         });
    }
    return at;
}

// notes §29: the case year shown on SAVINGS, CAR and SCENARIOS: a button for each, and one for their mean
static void draw_year_picker(double width) {
    static const char * kMean     = "Average";
    const tAnalysis *   a         = &gView.analysis;
    double              x         = width - MARGIN_X;
    double              w         = 0.0;
    char                label[32] = "";
    char                name[16]  = "";
    int                 i         = 0;

    gYearRectCount           = 0;

    if (gYear >= a->yearCount) {
        gYear = 0;
    }

    if (a->yearCount < 2) {   // nothing to choose from
        gYear = 0;
        return;
    }
    x                       -= 80.0;
    gYearRects[a->yearCount] = button(x, BUTTONS_Y, 80.0, kMean, (gYear == ANALYSIS_ALL_YEARS) ? kNoSystem : (tRgb)RGB_GREY_5);

    for (i = 0; i < a->yearCount; i++) {   // newest at the right, as on the charts
        w             = 54.0;
        x            -= w + 6.0;
        snprintf(label, sizeof(label), "%.4s", a->years[i].to);
        gYearRects[i] = button(x, BUTTONS_Y, w, label, (gYear == i) ? kNoSystem : (tRgb)RGB_GREY_5);
    }

    gYearRectCount           = a->yearCount + 1;
    month_name(name, sizeof(name), a->years[0].to);
    snprintf(label, sizeof(label), "Year to %.3s:", name);
    text(x - 10.0 - get_text_width(label, TEXT_H, eNoCache), BUTTONS_Y + 7.0, TEXT_H, kDim, label);
}

static void period_name(char * out, size_t size, const char * from, const char * to, int years) {
    char a[16] = "";
    char b[16] = "";

    month_name(a, sizeof(a), from);
    month_name(b, sizeof(b), to);

    if (years > 1) {
        snprintf(out, size, "An average year, over the %d from %s to %s", years, a, b);
    } else {
        snprintf(out, size, "The year from %s to %s", a, b);
    }
}

static void draw_analysis_row(void) {
    char line[160];

    gRecalcButton = button(MARGIN_X, BUTTONS_Y, 120.0, "Recalculate", (tRgb)RGB_GREY_5);
    gCsvButton    = button(MARGIN_X + 132.0, BUTTONS_Y, 120.0, "Export CSV...", (tRgb)RGB_GREY_5);

    if (gView.analysing) {
        snprintf(line, sizeof(line), "Calculating...");
    } else {
        snprintf(line, sizeof(line), "%d month%s held", gView.analysis.count, plural(gView.analysis.count));
    }
    text(MARGIN_X + 268.0, BUTTONS_Y + 7.0, TEXT_H, kDim, line);
}

// notes §15: until the first analysis is done, say so rather than "nothing yet"
static bool still_reading(double y) {
    if (gView.analysed) {
        return false;
    }
    text(MARGIN_X, y, 16.0, kText, "Reading the archive and calculating...");
    text(MARGIN_X, y + 26.0, TEXT_H + 1.0, kDim, "The first time after opening this takes about a minute; the figures "
         "appear here when it is done.");
    return true;
}

// notes §31: each case year in a row, and the mean; the one shown is bright. The y under it
static double savings_table(double y) {
    static const struct {
        const char * title;
        double       x;   // right edge
    }                kColumns[] = {
        {"£ a year",      0.0}, {"Paid",        210.0}, {"No battery", 300.0}, {"No solar or battery", 430.0}, {"Battery saved", 530.0},
        {"Solar saved", 620.0}, {"Total saved", 710.0}, {"Standing",   790.0}, {"Car kWh",             860.0}, {"Car cost",      935.0},
    };
    enum {kCols = sizeof(kColumns) / sizeof(kColumns[0])};
    static const int kMaxRows   = 6;
    tAnalysisYear    year;
    char             cells[kCols][48];
    char             a[16]      = "";
    char             b[16]      = "";
    double           w          = 0.0;
    int              count      = gView.analysis.yearCount;
    int              rows       = (count > kMaxRows) ? kMaxRows : count;
    int              which      = 0;
    int              i          = 0;
    int              c          = 0;

    for (c = 0; c < kCols; c++) {
        w = get_text_width(kColumns[c].title, 11.0, eNoCache);
        text((c == 0) ? MARGIN_X : MARGIN_X + kColumns[c].x - w, y, 11.0, kDim, kColumns[c].title);
        head_tip("COLUMN", kColumns[c].title, MARGIN_X + kColumns[c].x, y);
    }

    y += 18.0;

    for (i = 0; i <= rows; i++) {   // newest first, then the mean
        which = (i == rows) ? ANALYSIS_ALL_YEARS : i;

        if ((i == rows && count < 2) || !analysis_year(&gView.analysis, which, &year)) {
            continue;
        }
        month_name(a, sizeof(a), year.from);
        month_name(b, sizeof(b), year.to);
        snprintf(cells[0], 48, (i == rows) ? "Average" : "%s to %s", a, b);
        snprintf(cells[1], 48, "%.0f", year.paidPence / 100.0);
        snprintf(cells[2], 48, "%.0f", year.noBatteryPence / 100.0);
        snprintf(cells[3], 48, "%.0f", year.noSystemPence / 100.0);
        snprintf(cells[4], 48, "%.0f", (year.noBatteryPence - year.paidPence) / 100.0);
        snprintf(cells[5], 48, "%.0f", (year.noSystemPence - year.noBatteryPence) / 100.0);
        snprintf(cells[6], 48, "%.0f", (year.noSystemPence - year.paidPence) / 100.0);
        snprintf(cells[7], 48, "%.0f", year.standingPence / 100.0);
        snprintf(cells[8], 48, "%.0f", year.carKwh);
        snprintf(cells[9], 48, "%.0f", year.carPence / 100.0);

        if (which == gYear) {
            set_rgb_colour((tRgb){0.38, 0.38, 0.42});
            render_rectangle(mainArea, (tRectangle){{MARGIN_X - 6.0, y - 3.0}, {947.0, 17.0}});
        }

        for (c = 0; c < kCols; c++) {
            w = get_text_width(cells[c], 11.0, eNoCache);
            text((c == 0) ? MARGIN_X : MARGIN_X + kColumns[c].x - w, y, 11.0,
                 (c == 6) ? kPaid : (which == gYear) ? kText : kDim, cells[c]);
        }

        y += 17.0;
    }

    return y;
}

// notes §9, §31: the year, the years beside it, then the three costs for each of its months
static void draw_savings(double width, double height) {
    char          line[300];
    char          a[32], b[32], s[32];
    tAnalysisYear year;
    double        y = 134.0;

    draw_analysis_row();
    draw_year_picker(width);

    if (!analysis_year(&gView.analysis, gYear, &year) && year.from[0] == '\0') {
        if (!still_reading(y)) {
            text(MARGIN_X, y, 16.0, kText, "Nothing to analyse yet: set up Octopus and fetch.");
        }
        return;
    }
    period_name(line, sizeof(line), year.from, year.to, year.years);
    text(MARGIN_X, y, 18.0, kText, line);
    y += 28.0;

    if (year.monthsModelled == 0) {
        text(MARGIN_X, y, TEXT_H + 1.0, (tRgb)RGB_ORANGE_2,
             "The savings need GivEnergy's detail (the house's use and the solar) for these months: fetch more history.");
        y += 26.0;
    } else {
        bool whole    = (year.monthsModelled == 12 * year.years);   // notes §9: a year only once all twelve are modelled
        char span[64] = "";

        if (whole) {
            snprintf(span, sizeof(span), (year.years > 1) ? "a year" : "in the year");
        } else {
            snprintf(span, sizeof(span), "in the %d modelled month%s", year.monthsModelled, plural(year.monthsModelled));
        }
        money(a, sizeof(a), year.noSystemPence - year.paidPence, 0);
        money(b, sizeof(b), year.noBatteryPence - year.paidPence, 0);
        money(s, sizeof(s), year.noSystemPence - year.noBatteryPence, 0);
        snprintf(line, sizeof(line), "The system saved about %s %s: %s by the solar, %s by the battery.", a, span, s, b);
        text(MARGIN_X, y, 16.0, kPaid, line);
        y += 28.0;

        if (!whole) {
            snprintf(line, sizeof(line), "Modelled on %d day%s, each month scaled to its whole length. A full year needs "
                     "GivEnergy's detail for all twelve months: it fills in as the history is fetched.", year.modelDays,
                     plural(year.modelDays));
            text(MARGIN_X, y, TEXT_H, (tRgb)RGB_ORANGE_2, line);
            y += LINE_H + 4.0;
        }
        y  = savings_table(y) + 4.0;

        if (year.gridEstimated > 0) {
            snprintf(line, sizeof(line), "%d month%s of this from GivEnergy's own import and export: the smart meter's half hours are not held for %s.",
                     year.gridEstimated, plural(year.gridEstimated), (year.gridEstimated == 1) ? "it" : "them");
            text(MARGIN_X, y, 10.0, kDim, line);
        }
        y += 14.0;
    }
    // the chart: the months of the year shown, or of them all
    {
        double top    = y + 38.0;
        double bottom = height - 50.0;
        double left   = MARGIN_X + 50.0;
        double right  = width - MARGIN_X;
        int    last   = gView.analysis.count - 1;
        int    first;
        int    count;
        int    hover;
        double hi     = 0.0;
        double lo     = 0.0;
        double step;
        double slotW;

        while (last >= 0 && strcmp(gView.analysis.months[last].month, year.to) > 0) {
            last--;
        }

        if (last < 0 || bottom - top < 80.0) {
            return;
        }
        first = last;

        while (first > 0 && strcmp(gView.analysis.months[first - 1].month, year.from) >= 0) {
            first--;
        }
        count = last - first + 1;

        for (int i = first; i <= last; i++) {
            const tAnalysisMonth * m     = &gView.analysis.months[i];
            double                 scale = month_scale(m);

            hi = fmax(hi, fmax(m->energyPence, fmax(m->noBatteryPence * scale, m->noSystemPence * scale)));
            lo = fmin(lo, m->energyPence);
        }

        hi   /= 100.0;
        lo   /= 100.0;
        step  = (hi - lo > 200.0) ? 50.0 : (hi - lo > 80.0) ? 20.0 : 10.0;
        hi    = ceil(hi / step) * step;
        lo    = floor(lo / step) * step;

        if (hi <= lo) {
            hi = lo + step;
        }
        text(MARGIN_X, top - 26.0, TEXT_H, kDim, "Energy cost by month, £ (standing charges left out: the same either way)");

        hover = hover_column((tRectangle){{left, top}, {right - left, bottom - top}}, count);

        {
            static const struct {
                const char * label;
                const tRgb * colour;
            }      kKeys[] = {{"paid", &kPaid}, {"without battery", &kNoBattery}, {"without solar or battery", &kNoSystem}};
            double x       = right - 420.0;

            for (size_t k = 0; k < sizeof(kKeys) / sizeof(kKeys[0]); k++) {
                set_rgb_colour(*kKeys[k].colour);
                render_rectangle(mainArea, (tRectangle){{x, top - 25.0}, {10.0, 10.0}});
                text(x + 14.0, top - 26.0, 10.0, kDim, kKeys[k].label);
                x += 14.0 + get_text_width(kKeys[k].label, 10.0, eNoCache) + 24.0;
            }
        }

        for (double v = lo; v <= hi + 0.001; v += step) {   // grid lines and their labels
            double gy = bottom - (v - lo) / (hi - lo) * (bottom - top);
            char   label[16];

            set_rgb_colour((v == 0.0) ? kDim : (tRgb){0.36, 0.36, 0.38});
            render_rectangle(mainArea, (tRectangle){{left, gy}, {right - left, 1.0}});
            snprintf(label, sizeof(label), "%s%.0f", (v < 0) ? "-" : "", fabs(v));
            text(left - 8.0 - get_text_width(label, 10.0, eNoCache), gy - 6.0, 10.0, kDim, label);
        }

        slotW = (right - left) / count;

        for (int i = first; i <= last; i++) {
            const tAnalysisMonth * m          = &gView.analysis.months[i];
            double                 scale      = month_scale(m);
            double                 x          = left + (i - first) * slotW;
            double                 barW       = fmin(20.0, (slotW - fmin(16.0, slotW * 0.3)) / 3.0);
            double                 values[3]  = {m->energyPence, m->noBatteryPence * scale, m->noSystemPence * scale};
            const tRgb *           colours[3] = {&kPaid, &kNoBattery, &kNoSystem};
            double                 zero       = bottom - (0.0 - lo) / (hi - lo) * (bottom - top);
            char                   label[8];

            for (int k = 0; k < 3; k++) {
                double v  = values[k] / 100.0;
                double vy = bottom - (v - lo) / (hi - lo) * (bottom - top);

                if (k > 0 && scale == 0.0) {
                    continue;   // not modelled
                }
                set_rgb_colour(*colours[k]);
                render_rectangle(mainArea, (tRectangle){{x + (slotW - 3.0 * barW) / 2.0 + k * barW, fmin(vy, zero)},
                                                        {barW - 1.0, fmax(1.0, fabs(zero - vy))}
                                 });
            }

            snprintf(label, sizeof(label), "%.4s", m->month);   // the year at each January, else the month

            if (atoi(m->month + 5) != 1) {
                snprintf(label, sizeof(label), "%s", m->month + 5);

                if (slotW < 26.0 && (atoi(m->month + 5) - 1) % 3 != 0) {   // narrow: the quarters only
                    label[0] = '\0';
                }
            }
            text(x + (slotW - get_text_width(label, 10.0, eNoCache)) / 2.0, bottom + 6.0, 10.0, kDim, label);
        }

        if (hover >= 0) {   // notes §30
            const tAnalysisMonth * m     = &gView.analysis.months[first + hover];
            double                 scale = month_scale(m);
            char                   name[16];

            month_name(name, sizeof(name), m->month);
            tip_start(name);
            tip_money(kPaid, "Paid", m->energyPence);

            if (scale > 0.0) {
                tip_money(kNoBattery, "Without the battery", m->noBatteryPence * scale);
                tip_money(kNoSystem, "Without solar or battery", m->noSystemPence * scale);
                tip_money(kText, "Saved by the solar", (m->noSystemPence - m->noBatteryPence) * scale);
                tip_money(kText, "Saved by the battery", (m->noBatteryPence - m->paidPence) * scale);
            }
            tip_line(kText, "Bought", "%.0f kWh", m->importKwh);
            tip_line(kText, "Exported", "%.0f kWh", m->exportKwh);

            if (scale > 0.0) {
                tip_line(kText, "Used, the car included", "%.0f kWh", m->homeKwh);
                tip_line(kText, "Solar", "%.0f kWh", m->solarKwh);
            }

            if (m->meterSlots == 0) {
                tip_line(kDim, "Import and export", "GivEnergy's");
            }
        }
        text(MARGIN_X, height - 24.0, 10.0, kDim, "Point at a month for its figures.");
    }
}

// notes §27: one complete month's costs in pounds, and the totals up to its end
typedef struct {
    char   month[8];
    bool   modelled;
    double cost[3];    // paid, without battery, without solar or battery
    double total[3];
} tTimePoint;

static int time_points(tTimePoint * out) {
    char   current[8];
    double total[3] = {0.0, 0.0, 0.0};
    int    count    = 0;
    int    whole    = 0;

    this_month(current);

    for (int i = 0; i < gView.analysis.count && strcmp(gView.analysis.months[i].month, current) < 0; i++) {
        const tAnalysisMonth * m     = &gView.analysis.months[i];
        double                 scale = month_scale(m);
        tTimePoint *           p     = &out[count];

        if (count == 0 && scale == 0.0) {
            continue;   // from the first month with all three costs
        }
        memset(p, 0, sizeof(*p));
        snprintf(p->month, sizeof(p->month), "%s", m->month);
        p->modelled = (scale > 0.0);
        p->cost[0]  = m->paidPence * scale / 100.0;
        p->cost[1]  = m->noBatteryPence * scale / 100.0;
        p->cost[2]  = m->noSystemPence * scale / 100.0;

        for (int k = 0; k < 3; k++) {
            total[k]   += p->cost[k];
            p->total[k] = total[k];
        }

        count++;
        whole       = p->modelled ? count : whole;
    }

    return whole;       // ... to the last
}

// Round steps for about `lines` grid lines, and the range widened to them
static double axis_range(double * lo, double * hi, int lines) {
    static const double kSteps[] = {1.0, 2.0, 5.0, 10.0};
    double              rough    = fmax(*hi - *lo, 1.0) / lines;
    double              unit     = pow(10.0, floor(log10(rough)));
    double              step     = unit * 10.0;

    for (int i = 0; i < 4; i++) {
        if (kSteps[i] * unit >= rough) {
            step = kSteps[i] * unit;
            break;
        }
    }

    *hi = ceil(*hi / step) * step;
    *lo = floor(*lo / step) * step;

    if (*hi <= *lo) {
        *hi = *lo + step;
    }
    return step;
}

static void draw_axis(tRectangle plot, double lo, double hi, double step) {
    int lines = (int)lround((hi - lo) / step);

    for (int i = 0; i <= lines; i++) {
        double v  = lo + i * step;
        double gy = plot.coord.y + plot.size.h * (hi - v) / (hi - lo);
        char   label[16];

        set_rgb_colour((fabs(v) < step / 2.0) ? kDim : (tRgb){0.36, 0.36, 0.38});
        render_rectangle(mainArea, (tRectangle){{plot.coord.x, gy}, {plot.size.w, 1.0}});
        snprintf(label, sizeof(label), "%.0f", v);
        text(plot.coord.x - 8.0 - get_text_width(label, 10.0, eNoCache), gy - 6.0, 10.0, kDim, label);
    }
}

static void draw_key(double right, double y, const char *const * labels, const tRgb *const * colours, int count) {
    double x = right;

    for (int k = count - 1; k >= 0; k--) {
        x -= get_text_width(labels[k], 10.0, eNoCache) + 14.0;
        set_rgb_colour(*colours[k]);
        render_rectangle(mainArea, (tRectangle){{x, y + 1.0}, {10.0, 10.0}});
        text(x + 14.0, y, 10.0, kDim, labels[k]);
        x -= 24.0;
    }
}

// The area between two lines over one month, tinted
static void fill_between(double x0, double x1, double a0, double a1, double b0, double b1, tRgb colour) {
    set_rgba_colour((tRgba){colour.red, colour.green, colour.blue, 0.28});
    render_triangle(mainArea, (tTriangle){{x0, a0}, {x1 - x0, a1 - a0}, {0.0, b0 - a0}});
    render_triangle(mainArea, (tTriangle){{x1, a1}, {0.0, b1 - a1}, {x0 - x1, b0 - a1}});
}

// notes §34: the axis along the bottom, the year at each January and the months between as there is room
static void draw_month_label(double x, double slotW, double y, const char * month) {
    bool january  = (atoi(month + 5) == 1);
    char label[8] = "";

    snprintf(label, sizeof(label), january ? "%.4s" : "%s", january ? month : month + 5);

    if (january || slotW >= 24.0 || (slotW >= 10.0 && atoi(month + 5) % 3 == 1)) {
        text(x + (slotW - get_text_width(label, 10.0, eNoCache)) / 2.0, y, 10.0, kDim, label);
    }
}

// notes §27: the running costs, the savings the gaps between them, and each month's saving under them
static void draw_over_time(double width, double height) {
    static const tRgb *const kLines[3]  = {&kPaid, &kNoBattery, &kNoSystem};
    static const char *const kCosts[3]  = {"paid", "without battery", "without solar or battery"};
    static const tRgb *const kParts[2]  = {&kNoSystem, &kNoBattery};
    static const char *const kSaved[2]  = {"saved by the solar", "saved by the battery"};
    static tTimePoint        points[ANALYSIS_MAX_MONTHS];
    static double            sLastTotal = -1.0;
    static int               sLastCount = 0;
    double                   left       = MARGIN_X + 50.0;
    double                   right      = width - MARGIN_X - 60.0;     // room for the lines' totals
    double                   top        = 236.0;
    double                   split      = top + (height - top - 50.0) * 0.60;
    tRectangle               upper      = {{left, top}, {right - left, split - top - 24.0}};
    tRectangle               lower      = {{left, split + 34.0}, {right - left, height - 50.0 - split - 34.0}};
    double                   hi = 0.0, lo = 0.0, barHi = 0.0, barLo = 0.0, step, slotW, reach, install, saved, battery;
    int                      missing    = 0;
    int                      hover      = -1;
    int                      count;
    char                     a[32], b[32], c[32], from[16], to[16];
    char                     line[300];

    count   = time_points(points);

    if (count == 0) {
        text(MARGIN_X, 140.0, 16.0, kText, "Nothing to show yet: this needs a complete month of both meter readings and GivEnergy's detail.");
        return;
    }

    if (count != sLastCount || fabs(points[count - 1].total[2] - sLastTotal) > 0.005) {   // new figures: draw them in again
        sLastCount = count;
        sLastTotal = points[count - 1].total[2];
        animation_start(&sReveal, 1.2, eEaseInOut);
    }
    reach   = progress_of(&sReveal) * count;   // months drawn so far, the last in part
    saved   = points[count - 1].total[2] - points[count - 1].total[0];
    battery = points[count - 1].total[1] - points[count - 1].total[0];

    for (int i = 0; i < count; i++) {
        const tTimePoint * p        = &points[i];
        double             parts[2] = {p->cost[2] - p->cost[1], p->cost[1] - p->cost[0]};

        for (int k = 0; k < 3; k++) {
            hi = fmax(hi, p->total[k]);
            lo = fmin(lo, p->total[k]);
        }

        barHi    = fmax(barHi, fmax(0.0, parts[0]) + fmax(0.0, parts[1]));
        barLo    = fmin(barLo, fmin(0.0, parts[0]) + fmin(0.0, parts[1]));
        missing += p->modelled ? 0 : 1;
    }

    month_name(from, sizeof(from), points[0].month);
    month_name(to, sizeof(to), points[count - 1].month);
    money(a, sizeof(a), saved * 100.0, 0);
    snprintf(line, sizeof(line), "Saved from %s to %s: %s", from, to, a);
    text(MARGIN_X, 134.0, 18.0, kPaid, line);

    money(b, sizeof(b), (saved - battery) * 100.0, 0);
    money(c, sizeof(c), battery * 100.0, 0);
    install = system_cost(&gCase);

    if (install > 0.0) {
        money(a, sizeof(a), install * 100.0, 0);
        snprintf(line, sizeof(line), "%s from the solar and %s from the battery: %.0f%% of the system's cost of %s.", b, c,
                 saved / install * 100.0, a);
    } else {
        snprintf(line, sizeof(line), "%s from the solar and %s from the battery.", b, c);
    }
    text(MARGIN_X, 160.0, TEXT_H + 1.0, kText, line);

    if (missing > 0) {
        snprintf(line, sizeof(line), "%d month%s in between not counted, for want of GivEnergy's detail: the lines run level there.",
                 missing, plural(missing));
        text(MARGIN_X, 180.0, TEXT_H, (tRgb)RGB_ORANGE_2, line);
    }

    if (lower.size.h < 40.0) {
        return;
    }
    slotW   = upper.size.w / count;

    if (  sCursor.x >= left && sCursor.x < right && sCursor.y >= upper.coord.y
       && sCursor.y < lower.coord.y + lower.size.h && (sCursor.x - left) / slotW < reach) {
        hover = (int)((sCursor.x - left) / slotW);
    }

    if (hover >= 0) {
        set_rgb_colour((tRgb){0.38, 0.38, 0.42});
        render_rectangle(mainArea, (tRectangle){{left + hover * slotW, upper.coord.y}, {slotW, upper.size.h}});
        render_rectangle(mainArea, (tRectangle){{left + hover * slotW, lower.coord.y}, {slotW, lower.size.h}});
    }
    // the running totals
    text(MARGIN_X, top - 28.0, TEXT_H, kDim, "Energy cost so far, £ (standing charges left out)");
    draw_key(right, top - 28.0, kCosts, kLines, 3);
    step    = axis_range(&lo, &hi, 5);
    draw_axis(upper, lo, hi, step);

    {
        double perPound = upper.size.h / (hi - lo);
        double end[3]   = {0.0, 0.0, 0.0};
        double endX     = left;

        for (int i = 0; i < count && i < reach; i++) {
            double part = fmin(1.0, reach - i);
            double x0   = left + i * slotW;
            double x1   = x0 + part * slotW;
            double y0[3];
            double y1[3];

            for (int k = 0; k < 3; k++) {
                double before = (i > 0) ? points[i - 1].total[k] : 0.0;

                end[k] = animation_mix(before, points[i].total[k], part);
                y0[k]  = upper.coord.y + (hi - before) * perPound;
                y1[k]  = upper.coord.y + (hi - end[k]) * perPound;
            }

            fill_between(x0, x1, y0[2], y1[2], y0[1], y1[1], kNoSystem);
            fill_between(x0, x1, y0[1], y1[1], y0[0], y1[0], kNoBattery);

            for (int k = 2; k >= 0; k--) {
                set_rgb_colour(*kLines[k]);
                render_line(mainArea, (tCoord){x0, y0[k]}, (tCoord){x1, y1[k]}, 2.0);
            }

            endX = x1;
        }

        double labelY = -100.0;

        for (int k = 2; k >= 0; k--) {   // each line's total, travelling with its end; kept apart
            double y = upper.coord.y + (hi - end[k]) * perPound - 6.0;

            labelY = fmax(y, labelY + 12.0);
            snprintf(line, sizeof(line), "%.0f", end[k]);
            text(endX + 6.0, labelY, 11.0, *kLines[k], line);
        }
    }

    // each month's saving
    text(MARGIN_X, lower.coord.y - 24.0, TEXT_H, kDim, "Saved each month, £");
    draw_key(right, lower.coord.y - 24.0, kSaved, kParts, 2);
    step = axis_range(&barLo, &barHi, 3);
    draw_axis(lower, barLo, barHi, step);

    for (int i = 0; i < count; i++) {
        double x        = left + i * slotW;
        double grown    = fmax(0.0, fmin(1.0, reach - i));
        double perPound = lower.size.h / (barHi - barLo);
        double zero     = lower.coord.y + barHi * perPound;
        double parts[2] = {points[i].cost[2] - points[i].cost[1], points[i].cost[1] - points[i].cost[0]};
        double up       = 0.0;
        double down     = 0.0;

        for (int k = 0; k < 2; k++) {   // a month the battery cost more than it saved goes below the line
            double h = fabs(parts[k]) * perPound * grown;

            if (h <= 0.0) {
                continue;
            }
            set_rgb_colour(*kParts[k]);

            if (parts[k] > 0.0) {
                up += h;
                render_rectangle(mainArea, (tRectangle){{x + slotW * 0.15, zero - up}, {slotW * 0.70, h}});
            } else {
                render_rectangle(mainArea, (tRectangle){{x + slotW * 0.15, zero + down}, {slotW * 0.70, h}});
                down += h;
            }
        }

        draw_month_label(x, slotW, lower.coord.y + lower.size.h + 6.0, points[i].month);
    }

    // the month under the mouse
    if (hover >= 0) {
        const tTimePoint * p = &points[hover];

        month_name(from, sizeof(from), p->month);
        tip_start(from);

        if (p->modelled) {
            tip_money(kPaid, "Paid", p->cost[0] * 100.0);
            tip_money(kNoBattery, "Without the battery", p->cost[1] * 100.0);
            tip_money(kNoSystem, "Without solar or battery", p->cost[2] * 100.0);
            tip_money(kText, "Saved by the solar", (p->cost[2] - p->cost[1]) * 100.0);
            tip_money(kText, "Saved by the battery", (p->cost[1] - p->cost[0]) * 100.0);
            tip_money(kPaid, "Saved by then", (p->total[2] - p->total[0]) * 100.0);

            if (install > 0.0) {
                tip_line(kText, "Of the system's cost", "%.0f%%", (p->total[2] - p->total[0]) / install * 100.0);
            }
        } else {
            tip_line(kDim, "Not counted", "no GivEnergy detail");
        }
    }
    text(MARGIN_X, height - 24.0, 10.0, kDim, "Point at a month for its figures. Complete months only; one held in part is scaled up to its whole length.");
}

static void month_after(char * out, size_t size, const char * month, int ahead) {   // "2026-11", 2 -> "2027-01"
    int at = atoi(month) * 12 + atoi(month + 5) - 1 + ahead;

    snprintf(out, size, "%04d-%02d", at / 12, at % 12 + 1);
}

// notes §35: the savings so far against what the system cost, and where they are heading
static void draw_break_even(double width, double height) {
    static double total[ANALYSIS_MAX_MONTHS + BREAK_EVEN_MONTHS + 1][3];   // at each month's end: expected, best year, worst year
    tBreakEven    b;
    tRectangle    plot   = {{MARGIN_X + 50.0, 236.0}, {width - 2.0 * MARGIN_X - 60.0, height - 236.0 - 50.0}};
    double        lo     = 0.0;
    double        hi     = 0.0;
    double        step   = 0.0;
    double        slotW  = 0.0;
    double        perPound;
    double        reach;
    double        costY;
    int           first  = 0;
    int           months = 0;
    int           hover  = -1;
    char          current[8], month[8], cost[32], a[32], c[32], name[16], early[16], late[16];
    char          line[300];

    this_month(current);

    if (!scenarios_break_even(&gView.analysis, &gCase, current, &b)) {
        text(MARGIN_X, 140.0, 16.0, kText, "Nothing to show yet: this needs a complete month of both meter readings and GivEnergy's detail.");
        return;
    }

    if (b.install <= 0.0) {
        text(MARGIN_X, 140.0, 16.0, kText, "What did the system cost? Give it in Settings... on SCENARIOS, and the break-even point appears here.");
        return;
    }
    money(cost, sizeof(cost), b.install * 100.0, 0);
    money(a, sizeof(a), b.saved * 100.0, 0);
    month_name(name, sizeof(name), b.from);

    if (b.at == 0) {
        snprintf(line, sizeof(line), "No break-even within %d years at the average year's saving", BREAK_EVEN_MONTHS / 12);
    } else {
        month_after(month, sizeof(month), b.from, b.at - 1);
        month_name(early, sizeof(early), month);
        snprintf(line, sizeof(line), (b.at <= b.held) ? "The system broke even in %s, %.1f years from %s" : "Break-even expected in %s, %.1f years from %s",
                 early, b.at / 12.0, name);
    }
    text(MARGIN_X, 134.0, 18.0, (b.at == 0) ? (tRgb)RGB_ORANGE_2 : kPaid, line);

    money(c, sizeof(c), fabs(b.install - b.saved) * 100.0, 0);
    snprintf(line, sizeof(line), (b.saved < b.install) ? "%s of the %s cost saved so far (%.0f%%), %s to go." : "%s saved against the %s cost (%.0f%%): %s ahead.",
             a, cost, b.saved / b.install * 100.0, c);
    text(MARGIN_X, 160.0, TEXT_H + 1.0, kText, line);

    if (b.held < b.at || b.at == 0) {
        money(a, sizeof(a), b.yearly * 100.0, 0);
        snprintf(line, sizeof(line), "From here, %s a year: the average year held.", a);

        if (b.soonest > 0 && b.latest > 0) {
            month_after(month, sizeof(month), b.from, b.soonest - 1);
            month_name(early, sizeof(early), month);
            month_after(month, sizeof(month), b.from, b.latest - 1);
            month_name(late, sizeof(late), month);
            money(a, sizeof(a), b.best * 100.0, 0);
            money(c, sizeof(c), b.worst * 100.0, 0);
            snprintf(line + strlen(line), sizeof(line) - strlen(line), " If every year were like the best (%s), %s; like the worst (%s), %s.", a, early, c, late);
        }
        text(MARGIN_X, 180.0, TEXT_H, kDim, line);
    }

    if (plot.size.h < 80.0) {
        return;
    }
    // each month's end, then on past the last crossing
    months = (int)fmax(b.held, fmax(b.at, fmax(b.soonest, b.latest)));
    months = (int)fmin(months + 12, b.held + BREAK_EVEN_MONTHS);

    if (b.at == 0) {
        months = b.held + 240;
    }

    while (first < gView.analysis.count && strcmp(gView.analysis.months[first].month, b.from) < 0) {
        first++;
    }
    memset(total[0], 0, sizeof(total[0]));

    for (int i = 0; i < months; i++) {
        const double pace[3] = {b.yearly, (b.best > 0.0) ? b.best : b.yearly, (b.best > 0.0) ? b.worst : b.yearly};

        for (int k = 0; k < 3; k++) {
            double saving = 0.0;

            if (i < b.held) {
                const tAnalysisMonth * m = &gView.analysis.months[first + i];

                saving = (m->noSystemPence - m->paidPence) * month_scale(m) / 100.0;
            } else {
                saving = break_even_month(&b, i, pace[k]);
            }
            total[i + 1][k] = total[i][k] + saving;
            hi              = fmax(hi, total[i + 1][k]);
            lo              = fmin(lo, total[i + 1][k]);
        }
    }

    hi       = fmax(hi, b.install * 1.05);
    step     = axis_range(&lo, &hi, 6);
    slotW    = plot.size.w / months;
    perPound = plot.size.h / (hi - lo);
    reach    = progress_of(&sReveal) * months;
    costY    = plot.coord.y + (hi - b.install) * perPound;

    if (inside(plot, sCursor) && (sCursor.x - plot.coord.x) / slotW < reach) {
        hover = hover_column(plot, months);
    }
    text(MARGIN_X, plot.coord.y - 28.0, TEXT_H, kDim, "Saved so far, £ (energy cost with the system against without it)");
    draw_axis(plot, lo, hi, step);

    if (hover >= 0) {   // a wider mark than the thin column
        set_rgb_colour(kDim);
        render_rectangle(mainArea, (tRectangle){{plot.coord.x + (hover + 1) * slotW, plot.coord.y}, {1.0, plot.size.h}});
    }

    for (int i = 0; i < months && i < reach; i++) {
        double part = fmin(1.0, reach - i);
        double x0   = plot.coord.x + i * slotW;
        double x1   = x0 + part * slotW;
        double y0[3];
        double y1[3];

        for (int k = 0; k < 3; k++) {
            y0[k] = plot.coord.y + (hi - total[i][k]) * perPound;
            y1[k] = plot.coord.y + (hi - animation_mix(total[i][k], total[i + 1][k], part)) * perPound;
        }

        if (i < b.held) {
            double zero = plot.coord.y + hi * perPound;

            fill_between(x0, x1, y0[0], y1[0], zero, zero, kPaid);
            set_rgb_colour(kPaid);
            render_line(mainArea, (tCoord){x0, y0[0]}, (tCoord){x1, y1[0]}, 2.0);
        } else {
            fill_between(x0, x1, y0[1], y1[1], y0[2], y1[2], kNoSystem);
        }
    }

    set_rgb_colour(kPaid);

    for (int i = b.held; i < months && i < reach; i++) {   // the expected line, a dash a month
        double part = fmin(0.65, reach - i);
        double x    = plot.coord.x + i * slotW;

        render_line(mainArea, (tCoord){x, plot.coord.y + (hi - total[i][0]) * perPound},
                    (tCoord){x + part * slotW, plot.coord.y + (hi - animation_mix(total[i][0], total[i + 1][0], part)) * perPound}, 2.0);
    }

    set_rgb_colour(kNoBattery);
    render_rectangle(mainArea, (tRectangle){{plot.coord.x, costY - 1.0}, {plot.size.w, 2.0}});
    snprintf(line, sizeof(line), "The system's cost: %s", cost);
    text(plot.coord.x + 8.0, costY - 17.0, 11.0, kNoBattery, line);

    if (b.held < months && b.held <= reach) {   // where the figures held end
        double x = plot.coord.x + b.held * slotW;

        set_rgb_colour(kDim);
        render_rectangle(mainArea, (tRectangle){{x, plot.coord.y}, {1.0, plot.size.h}});
        text(x + 6.0, plot.coord.y + plot.size.h - 16.0, 10.0, kDim, "expected from here");
    }

    if (b.at > 0 && b.at <= reach) {   // the break-even point
        double x = plot.coord.x + b.at * slotW;
        double w = 0.0;

        month_after(month, sizeof(month), b.from, b.at - 1);
        month_name(name, sizeof(name), month);
        snprintf(line, sizeof(line), "Break-even: %s", name);
        w = get_text_width(line, 13.0, eNoCache);
        set_rgb_colour(kText);
        render_rectangle(mainArea, (tRectangle){{x, costY}, {1.0, plot.coord.y + plot.size.h - costY}});
        render_rectangle(mainArea, (tRectangle){{x - 4.0, costY - 4.0}, {9.0, 9.0}});
        text(fmax(plot.coord.x + 4.0, x - 10.0 - w), fmax(plot.coord.y + 2.0, costY - 38.0), 13.0, kText, line);
    }

    for (int i = 0; i < months; i++) {
        month_after(month, sizeof(month), b.from, i);
        draw_month_label(plot.coord.x + i * slotW, slotW, plot.coord.y + plot.size.h + 6.0, month);
    }

    if (hover >= 0) {
        bool held = (hover < b.held);

        month_after(month, sizeof(month), b.from, hover);
        month_name(name, sizeof(name), month);
        snprintf(line, sizeof(line), held ? "%s" : "%s, expected", name);
        tip_start(line);

        if (held && month_scale(&gView.analysis.months[first + hover]) == 0.0) {
            tip_line(kDim, "Not counted", "no GivEnergy detail");
        } else {
            tip_money(kText, "Saved in the month", (total[hover + 1][0] - total[hover][0]) * 100.0);
        }
        tip_money(kPaid, "Saved by then", total[hover + 1][0] * 100.0);
        tip_line(kText, "Of the system's cost", "%.0f%%", total[hover + 1][0] / b.install * 100.0);
        tip_money(kNoBattery, (total[hover + 1][0] < b.install) ? "Still to go" : "Ahead by", fabs(b.install - total[hover + 1][0]) * 100.0);

        if (!held && b.best > 0.0) {
            tip_money(kNoSystem, "By then, every year the best", total[hover + 1][1] * 100.0);
            tip_money(kNoSystem, "By then, every year the worst", total[hover + 1][2] * 100.0);
        }
    }

    if (b.missing > 0) {
        snprintf(line, sizeof(line), "%d month%s had no GivEnergy detail and count%s for nothing. ", b.missing, plural(b.missing), (b.missing == 1) ? "s" : "");
    } else {
        line[0] = '\0';
    }
    month_name(name, sizeof(name), b.from);
    snprintf(line + strlen(line), sizeof(line) - strlen(line), "Counted from %s, the first month held. On your own tariff; "
             "SCENARIOS' payback is against the plain one. No change in prices, wear or interest.", name);
    text(MARGIN_X, height - 24.0, 10.0, kDim, line);
}

// notes §36: the CO2 saved so far, and each month's under it
static void draw_co2(double width, double height) {
    static const tRgb *const kParts[3]  = {&kPaid, &kReadings, &kBills};
    static const char *const kLabels[3] = {"solar and battery", "export", "EV against petrol"};
    static const char *const kTips[3]   = {"Solar and battery", "Export", "EV against petrol"};
    static tCo2Month         months[ANALYSIS_MAX_MONTHS];
    double                   left       = MARGIN_X + 50.0;
    double                   right      = width - MARGIN_X - 60.0;
    double                   top        = 236.0;
    double                   split      = top + (height - top - 50.0) * 0.60;
    tRectangle               upper      = {{left, top}, {right - left, split - top - 24.0}};
    tRectangle               lower      = {{left, split + 34.0}, {right - left, height - 50.0 - split - 34.0}};
    double                   hi = 0.0, lo = 0.0, barHi = 0.0, barLo = 0.0, all = 0.0, step, slotW, reach, perKg;
    double                   endX       = left;
    double                   endY[3]    = {0.0, 0.0, 0.0};
    double                   end[3]     = {0.0, 0.0, 0.0};
    int                      missing    = 0;
    int                      standIn    = 0;
    int                      hover      = -1;
    int                      count      = 0;
    char                     current[8], from[16], to[16];
    char                     line[300];

    this_month(current);
    count = scenarios_co2_months(&gView.analysis, &gCase, current, months);

    if (count == 0) {
        text(MARGIN_X, 140.0, 16.0, kText, "Nothing to show yet: this needs a complete month of both meter readings and GivEnergy's detail.");
        return;
    }

    for (int i = 0; i < count; i++) {
        const tCo2Month * m    = &months[i];
        double            sum  = 0.0;
        double            up   = 0.0;
        double            down = 0.0;

        for (int k = 0; k < 3; k++) {
            sum  += m->total[k];
            hi    = fmax(hi, sum);
            lo    = fmin(lo, sum);
            up   += fmax(0.0, m->kg[k]);
            down += fmin(0.0, m->kg[k]);
        }

        barHi    = fmax(barHi, up);
        barLo    = fmin(barLo, down);
        missing += m->modelled ? 0 : 1;
        standIn += (m->modelled && !m->ownIntensity) ? 1 : 0;
        all      = sum;
    }

    if (standIn == count - missing) {
        text(MARGIN_X, 140.0, 16.0, kText, "The CO2 needs the grid's carbon intensity: Fetch History on DATA gets it.");
        return;
    }
    month_name(from, sizeof(from), months[0].month);
    month_name(to, sizeof(to), months[count - 1].month);
    snprintf(line, sizeof(line), "%.1f tonnes of CO2 saved from %s to %s", all / 1000.0, from, to);
    text(MARGIN_X, 134.0, 18.0, kPaid, line);
    snprintf(line, sizeof(line), "%.0f kg by using the solar and battery, %.0f kg by exporting, %.0f kg by driving on electricity rather than petrol.",
             months[count - 1].total[0], months[count - 1].total[1], months[count - 1].total[2]);
    text(MARGIN_X, 160.0, TEXT_H + 1.0, kText, line);

    if (missing > 0 || standIn > 0) {
        line[0] = '\0';

        if (missing > 0) {
            snprintf(line, sizeof(line), "%d month%s not counted, for want of GivEnergy's detail. ", missing, plural(missing));
        }

        if (standIn > 0) {
            snprintf(line + strlen(line), sizeof(line) - strlen(line), "%d month%s at the grid's average intensity, for want of its own.", standIn, plural(standIn));
        }
        text(MARGIN_X, 180.0, TEXT_H, (tRgb)RGB_ORANGE_2, line);
    }

    if (lower.size.h < 40.0) {
        return;
    }
    slotW = upper.size.w / count;
    reach = progress_of(&sReveal) * count;

    if (  sCursor.x >= left && sCursor.x < right && sCursor.y >= upper.coord.y
       && sCursor.y < lower.coord.y + lower.size.h && (sCursor.x - left) / slotW < reach) {
        hover = (int)((sCursor.x - left) / slotW);
        set_rgb_colour((tRgb){0.38, 0.38, 0.42});
        render_rectangle(mainArea, (tRectangle){{left + hover * slotW, upper.coord.y}, {slotW, upper.size.h}});
        render_rectangle(mainArea, (tRectangle){{left + hover * slotW, lower.coord.y}, {slotW, lower.size.h}});
    }
    text(MARGIN_X, top - 28.0, TEXT_H, kDim, "CO2 saved so far, kg");
    draw_key(right, top - 28.0, kLabels, kParts, 3);
    step  = axis_range(&lo, &hi, 5);
    draw_axis(upper, lo, hi, step);
    perKg = upper.size.h / (hi - lo);

    for (int i = 0; i < count && i < reach; i++) {   // the parts, one on another
        double part = fmin(1.0, reach - i);
        double x0   = left + i * slotW;
        double b0   = 0.0;
        double b1   = 0.0;

        endX = x0 + part * slotW;

        for (int k = 0; k < 3; k++) {
            double before = (i > 0) ? months[i - 1].total[k] : 0.0;
            double t0     = b0 + before;
            double t1     = 0.0;

            end[k]  = animation_mix(before, months[i].total[k], part);
            t1      = b1 + end[k];
            endY[k] = upper.coord.y + (hi - t1) * perKg;
            fill_between(x0, endX, upper.coord.y + (hi - t0) * perKg, endY[k], upper.coord.y + (hi - b0) * perKg,
                         upper.coord.y + (hi - b1) * perKg, *kParts[k]);
            set_rgb_colour(*kParts[k]);
            render_line(mainArea, (tCoord){x0, upper.coord.y + (hi - t0) * perKg}, (tCoord){endX, endY[k]}, 2.0);
            b0      = t0;
            b1      = t1;
        }
    }

    snprintf(line, sizeof(line), "%.0f", end[0] + end[1] + end[2]);
    text(endX + 6.0, endY[2] - 6.0, 11.0, kText, line);

    text(MARGIN_X, lower.coord.y - 24.0, TEXT_H, kDim, "CO2 saved each month, kg");
    step  = axis_range(&barLo, &barHi, 3);
    draw_axis(lower, barLo, barHi, step);
    perKg = lower.size.h / (barHi - barLo);

    for (int i = 0; i < count; i++) {
        double x     = left + i * slotW;
        double grown = fmax(0.0, fmin(1.0, reach - i));
        double zero  = lower.coord.y + barHi * perKg;
        double up    = 0.0;
        double down  = 0.0;

        for (int k = 0; k < 3; k++) {   // a month that part cost CO2 goes below the line
            double h = fabs(months[i].kg[k]) * perKg * grown;

            if (h <= 0.0) {
                continue;
            }
            set_rgb_colour(*kParts[k]);

            if (months[i].kg[k] > 0.0) {
                up += h;
                render_rectangle(mainArea, (tRectangle){{x + slotW * 0.15, zero - up}, {slotW * 0.70, h}});
            } else {
                render_rectangle(mainArea, (tRectangle){{x + slotW * 0.15, zero + down}, {slotW * 0.70, h}});
                down += h;
            }
        }

        draw_month_label(x, slotW, lower.coord.y + lower.size.h + 6.0, months[i].month);
    }

    if (hover >= 0) {
        const tCo2Month * m = &months[hover];

        month_name(from, sizeof(from), m->month);
        tip_start(from);

        if (m->modelled) {
            for (int k = 0; k < 3; k++) {
                tip_line(*kParts[k], kTips[k], "%.0f kg", m->kg[k]);
            }

            tip_line(kText, "Saved in the month", "%.0f kg", m->kg[0] + m->kg[1] + m->kg[2]);
            tip_line(kDim, m->ownIntensity ? "The grid averaged" : "The grid, assumed", "%.0f g/kWh", m->intensity);
        } else {
            tip_line(kDim, "Not counted", "no GivEnergy detail");
        }
        tip_line(kPaid, "Saved by then", "%.0f kg", m->total[0] + m->total[1] + m->total[2]);
    }
    text(MARGIN_X, height - 24.0, 10.0, kDim, "Against no solar or battery and a petrol car. Each half hour at the regional grid's "
         "intensity then. Making the panels, battery and car is not counted.");
}

// notes §34: OVER TIME's views
static void draw_time(double width, double height) {
    double x = width - MARGIN_X;

    draw_analysis_row();

    for (int i = eTimeCount - 1; i >= 0; i--) {
        double w = get_text_width(kTimeTitles[i], TEXT_H, eNoCache) + 28.0;

        x            -= w;
        gTimeRects[i] = button(x, BUTTONS_Y, w, kTimeTitles[i], (gTimeView == (tTimeView)i) ? kNoSystem : (tRgb)RGB_GREY_5);
        x            -= 6.0;
    }

    if (still_reading(140.0)) {
        return;
    }

    if (gTimeView == eTimeBreakEven) {
        draw_break_even(width, height);
    } else if (gTimeView == eTimeCo2) {
        draw_co2(width, height);
    } else {
        draw_over_time(width, height);
    }
}

// notes §16: GivEnergy's import off the meter's by 5% over the month, or 10% on a whole day
static bool check_off(const tAnalysisMonth * m) {
    double pct = (m->checkMeterKwh > 0.0) ? fabs(m->checkGeKwh - m->checkMeterKwh) / m->checkMeterKwh : 0.0;

    return m->checkSlots >= 48 && (pct > 0.05 || m->checkWorstDay > 0.10);
}

static double sMonthsScroll = 0.0;   // notes §17: rows scrolled past at the top of MONTHS
static double sScrollAsked  = -1.0;  // GE_SCROLL, applied once the months are there
static double sCarScroll    = 0.0;   // notes §21: sessions scrolled past at the top of CAR's list

// notes §9: the months behind it, newest first
// notes §19: a whole month from the meters' readings, where the half hours do not cover it
// and failing that from the bills: 1 readings, 2 bills, 0 the half hours
static int other_source(const tAnalysisMonth * m, int k, double halfHourDays, double * kwh) {
    if (halfHourDays >= 0.9 * m->daysInMonth) {
        return 0;
    }

    if (m->regDays[k] >= m->daysInMonth - 1) {
        *kwh = m->regKwh[k];
        return 1;
    }

    if (m->billDays[k] >= m->daysInMonth - 1) {
        *kwh = m->billKwh[k];
        return 2;
    }
    return 0;
}

static void draw_months(double width, double height) {
    static const struct {
        const char * title;
        double       x;    // right edge of the column
    }      kColumns[] = {
        {"Month",      70.0}, {"Days",     104.0}, {"Import kWh", 170.0}, {"Export kWh", 236.0},
        {"Gas kWh",   292.0}, {"Paid £",   357.0}, {"Standing",   422.0}, {"Home kWh",   484.0},
        {"Solar kWh", 546.0}, {"Car kWh*", 602.0}, {"Modelled",   664.0}, {"No battery", 734.0},
        {"No system", 802.0}, {"Saved",    866.0}, {"GE/meter",   936.0},
    };
    double y          = 140.0;
    double rowH       = 17.0;
    int    rows       = (int)((height - y - 84.0) / rowH);
    int    skip       = 0;
    int    shown      = 0;
    char   cells[15][32];
    int    from[15];   // other_source() for each cell

    (void)width;
    draw_analysis_row();

    if (still_reading(y)) {
        return;
    }

    for (size_t c = 0; c < 15; c++) {
        double w = get_text_width(kColumns[c].title, 11.0, eNoCache);

        text((c == 0) ? MARGIN_X : MARGIN_X + kColumns[c].x - w, y, 11.0, kDim, kColumns[c].title);
        head_tip("COLUMN", kColumns[c].title, MARGIN_X + kColumns[c].x, y);
    }

    y            += rowH + 4.0;

    if (sScrollAsked >= 0.0 && gView.analysis.count > rows) {
        sMonthsScroll = sScrollAsked;
        sScrollAsked  = -1.0;
    }
    sMonthsScroll = fmax(0.0, fmin(sMonthsScroll, (double)((gView.analysis.count > rows) ? gView.analysis.count - rows : 0)));
    skip          = (int)sMonthsScroll;

    for (int i = gView.analysis.count - 1 - skip; i >= 0 && shown++ < rows; i--) {
        const tAnalysisMonth * m       = &gView.analysis.months[i];
        double                 scale   = month_scale(m);
        double                 gasDays = m->gasSlots / 48.0;
        double                 kwh     = 0.0;

        memset(from, 0, sizeof(from));

        for (int c = 0; c < 15; c++) {
            cells[c][0] = '\0';
        }

        snprintf(cells[0], 32, "%s", m->month);
        snprintf(cells[1], 32, "%d/%d", m->days, m->daysInMonth);

        if ((from[2] = other_source(m, 0, m->days, &kwh)) != 0) {
            snprintf(cells[2], 32, "%.0f", kwh);
        } else if (m->days > 0) {
            snprintf(cells[2], 32, "%.0f", m->importKwh);
        }

        if ((from[3] = other_source(m, 1, m->days, &kwh)) != 0) {
            snprintf(cells[3], 32, "%.0f", kwh);
        } else if (m->days > 0) {
            snprintf(cells[3], 32, "%.0f", m->exportKwh);
        }

        if ((from[4] = other_source(m, 2, gasDays, &kwh)) != 0) {
            snprintf(cells[4], 32, "%.0f", kwh);
        } else if (m->gasSlots > 0) {
            snprintf(cells[4], 32, "%.0f", m->gasKwh);
        }

        if (m->days > 0) {
            snprintf(cells[5], 32, "%.2f", m->energyPence / 100.0);
            snprintf(cells[6], 32, "%.2f", m->standingPence / 100.0);
        }

        if (scale > 0.0) {
            snprintf(cells[7], 32, "%.0f", m->homeKwh);
            snprintf(cells[8], 32, "%.0f", m->solarKwh);
            snprintf(cells[10], 32, "%d days", m->modelSlots / 48);
            snprintf(cells[11], 32, "%.2f", m->noBatteryPence / 100.0);
            snprintf(cells[12], 32, "%.2f", m->noSystemPence / 100.0);
            snprintf(cells[13], 32, "%.2f", (m->noSystemPence - m->paidPence) / 100.0);
        } else {
            snprintf(cells[10], 32, "%s", "-");
        }

        if (m->checkSlots >= 48 && m->checkMeterKwh > 0.0) {   // notes §16
            snprintf(cells[14], 32, "%+.1f%%", (m->checkGeKwh - m->checkMeterKwh) / m->checkMeterKwh * 100.0);
        }

        if (m->homeDays > 0) {
            snprintf(cells[9], 32, "%.0f", m->carKwh);
        }

        for (size_t c = 0; c < 15; c++) {
            double w      = get_text_width(cells[c], 11.0, eNoCache);
            tRgb   colour = (from[c] == 1) ? kReadings : (from[c] == 2) ? kBills : (c == 13) ? kPaid : ((c == 2 || c == 3) && m->meterSlots == 0) ? kDim : (c == 14 && check_off(m)) ? (tRgb)RGB_ORANGE_2 : kText;

            text((c == 0) ? MARGIN_X : MARGIN_X + kColumns[c].x - w, y, 11.0, colour, cells[c]);
        }

        y += rowH;
    }

    if (gView.analysis.count > rows) {
        char more[96];

        snprintf(more, sizeof(more), "Months %d to %d of %d, newest first: scroll for more.", skip + 1,
                 skip + shown - ((shown > rows) ? 1 : 0), gView.analysis.count);
        text(MARGIN_X, height - 52.0, 10.0, kDim, more);
    }
    text(MARGIN_X, height - 36.0, 10.0, kDim,
         "Money in £. Teal: the meters' monthly readings; lilac: the bills; grey: GivEnergy's own import and export. Home, solar, comparisons: modelled days. "
         "* Zappi or estimate.");
}

static const tRgb kGas    = {0.80, 0.45, 0.35};
static const tRgb kCarCol = {0.55, 0.45, 0.80};

// notes §28: the bars as last asked for, and where they are gliding from. As shares of
// the longest, since the scale changes too
typedef struct {
    double     from[eScenarioCount][3];
    double     to[eScenarioCount][3];
    tAnimation glide;
} tScenarioBars;

// notes §14: horizontal bars, one row per scenario, rows level with the table's
static void scenario_tip(const tScenarios * sc, int id, int kind);

static void scenario_chart(double x, double w, double top, double rowH, const char * title, const tScenarios * sc,
                           const int * rows, int count, int kind) {
    static tScenarioBars shown[3];   // notes §28
    tScenarioBars *      bars = &shown[kind];
    double               grown;
    double               hi   = 1.0;
    double               left = x + 4.0;

    for (int r = 0; r < count; r++) {
        const tScenario * s = &sc->scenarios[rows[r]];
        double            v = (kind == 0) ? scenario_total_pence(s) / 100.0 : (kind == 1) ? s->elecKwh + s->gasKwh
                              : s->kgCo2;

        hi = fmax(hi, v);
    }

    grown = progress_of(&bars->glide);

    {
        double now[eScenarioCount][3] = {0};

        for (int r = 0; r < count; r++) {
            const tScenario * s        = &sc->scenarios[rows[r]];
            double            parts[3] = {s->homePence / 100.0, s->carPence / 100.0, s->standingPence / 100.0};

            if (kind == 1) {
                parts[0] = s->elecKwh;
                parts[1] = s->gasKwh;
                parts[2] = 0.0;
            } else if (kind == 2) {
                parts[0] = s->kgCo2;
                parts[1] = 0.0;
                parts[2] = 0.0;
            }

            for (int k = 0; k < 3; k++) {
                now[rows[r]][k] = fmax(0.0, parts[k]) / hi;
            }
        }

        if (memcmp(now, bars->to, sizeof(now)) != 0) {   // a setting or the figures changed: on from where they are
            for (int i = 0; i < eScenarioCount; i++) {
                for (int k = 0; k < 3; k++) {
                    bars->from[i][k] = animation_mix(bars->from[i][k], bars->to[i][k], grown);
                }
            }

            memcpy(bars->to, now, sizeof(now));
            animation_start(&bars->glide, 0.5, eEaseOut);
            grown = progress_of(&bars->glide);
        }
    }
    text(x, top - 34.0, 11.0, kDim, title);

    {   // the key, under the title
        static const char * kLabels[3][3]    = {{"home energy", "car", "standing charges"}, {"grid electricity", "gas", NULL},
                                                {"CO2",         NULL,  NULL              }};
        const tRgb *        keyColours[3][3] = {{&kPaid, &kCarCol, &kDim}, {&kNoSystem, &kGas, NULL}, {&kNoBattery, NULL, NULL}};
        double              kx               = x + 4.0;

        for (int k = 0; k < 3 && kLabels[kind][k] != NULL; k++) {
            set_rgb_colour(*keyColours[kind][k]);
            render_rectangle(mainArea, (tRectangle){{kx, top - 16.0}, {10.0, 10.0}});
            text(kx + 14.0, top - 17.0, 10.0, kDim, kLabels[kind][k]);
            kx += 14.0 + get_text_width(kLabels[kind][k], 10.0, eNoCache) + 16.0;
        }
    }

    for (int r = 0; r < count; r++) {
        if (inside((tRectangle){{x, top + r * rowH}, {w, rowH}}, sCursor)) {   // notes §30
            set_rgb_colour((tRgb){0.38, 0.38, 0.42});
            render_rectangle(mainArea, (tRectangle){{x, top + r * rowH - 0.5}, {w, rowH}});
            scenario_tip(sc, rows[r], kind);
        }
        const tScenario * s     = &sc->scenarios[rows[r]];
        double            y     = top + r * rowH;
        double            avail = w - 70.0;
        double            parts[3];
        const tRgb *      colours[3];
        int               n     = 0;
        double            px    = left;
        double            total = 0.0;
        char              label[32];

        if (kind == 0) {
            parts[0]   = s->homePence / 100.0;
            colours[0] = &kPaid;
            parts[1]   = s->carPence / 100.0;
            colours[1] = &kCarCol;
            parts[2]   = s->standingPence / 100.0;
            colours[2] = &kDim;
            n          = 3;
        } else if (kind == 1) {
            parts[0]   = s->elecKwh;
            colours[0] = &kNoSystem;
            parts[1]   = s->gasKwh;
            colours[1] = &kGas;
            n          = 2;
        } else {
            parts[0]   = s->kgCo2;
            colours[0] = &kNoBattery;
            n          = 1;
        }

        for (int k = 0; k < n; k++) {
            double bw = animation_mix(bars->from[rows[r]][k], bars->to[rows[r]][k], grown) * avail;

            set_rgb_colour(*colours[k]);
            render_rectangle(mainArea, (tRectangle){{px, y + 2.0}, {bw, rowH - 5.0}});
            px    += bw;
            total += parts[k];
        }

        snprintf(label, sizeof(label), (kind == 0) ? "%.0f" : "%.0f", total);
        text(px + 5.0, y + (rowH - 10.0) / 2.0 - 1.0, 10.0, kText, label);
    }
}

// A share as a whole percentage, never "-0%"
static double percent(double part, double whole) {
    double p = (whole > 0.0) ? round(part / whole * 100.0) : 0.0;

    return (p == 0.0) ? 0.0 : p;
}

// notes §32: a line of the summary, what it is about at its left
static void summary_line(double * y, const char * label, double h, tRgb colour, const char * s) {
    text(MARGIN_X, *y + (h - 11.0) / 2.0, 11.0, kDim, label);
    help_tip((tRectangle){{MARGIN_X, *y - 2.0}, {900.0, LINE_H}}, "SUMMARY", label);
    text(MARGIN_X + 68.0, *y, h, colour, s);
    *y += LINE_H;
}

// notes §30: a scenario's figures for the chart under the mouse, and its saving in every year
static void scenario_tip(const tScenarios * sc, int id, int kind) {
    static tScenarios other;
    const tScenario * s         = &sc->scenarios[id];
    const tScenario * baseline  = &sc->scenarios[eScenarioBaseline];
    double            base      = scenario_total_pence(baseline);
    double            total     = scenario_total_pence(s);
    char              label[48] = "";
    char              name[16]  = "";
    int               i         = 0;

    tip_start(s->name);

    if (kind == 0) {
        tip_money(kPaid, "Home energy", s->homePence);
        tip_money((tRgb){0.55, 0.45, 0.80}, "Car", s->carPence);
        tip_money(kText, "Standing charges", s->standingPence);
        tip_money(kText, "Total", total);

        if (id == eScenarioBaseline || !baseline->available) {
            return;
        }
        tip_line((base >= total) ? kPaid : kNoBattery, "Saved against the baseline", "%.0f%%", percent(base - total, base));

        for (i = 0; i < gView.analysis.yearCount && i < 6; i++) {
            if (  !scenarios_compute(&gView.analysis, &gCase, i, &other) || !other.scenarios[id].available
               || !other.scenarios[eScenarioBaseline].available) {
                continue;
            }
            month_name(name, sizeof(name), other.to);
            snprintf(label, sizeof(label), "Saved, year to %s", name);
            tip_money(kDim, label, scenario_total_pence(&other.scenarios[eScenarioBaseline]) - scenario_total_pence(&other.scenarios[id]));
        }
    } else if (kind == 1) {
        tip_line(kNoSystem, "Grid electricity", "%.0f kWh", s->elecKwh);
        tip_line(kText, "Gas", "%.0f kWh", s->gasKwh);
        tip_line(kText, "Exported", "%.0f kWh", s->exportKwh);
        tip_line(kText, "Petrol", "%.0f litres", s->petrolLitres);
    } else {
        tip_line(kNoBattery, "CO2", "%.0f kg", s->kgCo2);

        if (id != eScenarioBaseline && baseline->available && baseline->kgCo2 > 0.0) {
            tip_line(kText, "Less than the baseline", "%.0f kg", baseline->kgCo2 - s->kgCo2);
            tip_line(kText, "", "%.0f%%", (baseline->kgCo2 - s->kgCo2) / baseline->kgCo2 * 100.0);
        }
        tip_line(kText, "Petrol", "%.0f litres", s->petrolLitres);
    }
}

// notes §32: what the year rests on, where that is not half hours measured throughout
static bool scenario_basis(const tScenarios * sc, char * out, size_t size) {
    int    months = 12 * sc->years;
    size_t n      = 0;

    out[0] = '\0';

    if (sc->monthsModelled < months) {
        n += (size_t)snprintf(out + n, size - n, "%d of %d months of GivEnergy detail, scaled up. ", sc->monthsModelled, months);
    }

    if (sc->monthsGas < months) {
        n += (size_t)snprintf(out + n, size - n, "%d of %d months of gas, scaled up. ", sc->monthsGas, months);
    }

    if (sc->monthsGasSpread > 0) {
        n += (size_t)snprintf(out + n, size - n, "Gas from monthly readings in %d of the %d months. ", sc->monthsGasSpread, months);
    }

    if (sc->monthsNoMeter > 0) {
        n += (size_t)snprintf(out + n, size - n, "Import and export from GivEnergy, not the meter, in %d. ", sc->monthsNoMeter);
    }

    if (sc->monthsNoZappi > 0) {
        n += (size_t)snprintf(out + n, size - n, "Car estimated in %d. ", sc->monthsNoZappi);
    }

    if (!sc->haveBaseline) {
        n += (size_t)snprintf(out + n, size - n, "The baseline tariff is not fetched yet. ");
    }

    if (!sc->haveIntensity) {
        n += (size_t)snprintf(out + n, size - n, "Carbon intensity is not fetched yet. ");
    }
    return n > 0;
}

// notes §14, §32: the household case study (design §10)
static void draw_scenarios(double width, double height) {
    static tScenarios sc;

    static const struct {
        const char * title;
        double       x;   // right edge
    }                 kColumns[] = {
        {"£ a year",   0.0}, {"Home energy", 270.0}, {"Car",      345.0}, {"Standing", 425.0}, {"Total cost", 515.0},
        {"Saving",   600.0}, {"Saving %",    680.0}, {"Grid kWh", 765.0}, {"Gas kWh",  845.0}, {"kg CO2",     925.0},
    };
    enum {kCols = sizeof(kColumns) / sizeof(kColumns[0])};
    char              line[400], a[32], b[32];
    double            y          = 134.0;
    int               rows[eScenarioCount];
    int               count      = 0;
    double            base;
    bool              farm       = (gCase.farmKwhPerYear > 0.0);

    gRecalcButton   = button(MARGIN_X, BUTTONS_Y, 120.0, "Recalculate", (tRgb)RGB_GREY_5);
    gCsvButton      = button(MARGIN_X + 132.0, BUTTONS_Y, 120.0, "Export CSV...", (tRgb)RGB_GREY_5);
    gSettingsButton = button(MARGIN_X + 264.0, BUTTONS_Y, 120.0, "Settings...", (tRgb)RGB_GREY_5);
    draw_year_picker(width);

    if (gView.analysing) {
        text(MARGIN_X + 400.0, BUTTONS_Y + 7.0, TEXT_H, kDim, "Calculating...");
    }

    if (!scenarios_compute(&gView.analysis, &gCase, gYear, &sc)) {
        if (!still_reading(y)) {
            text(MARGIN_X, y, 16.0, kText, "Nothing to compare yet: it needs Octopus readings and GivEnergy's detail.");
        }
        return;
    }
    base            = scenario_total_pence(&sc.scenarios[eScenarioBaseline]);
    period_name(line, sizeof(line), sc.from, sc.to, sc.years);
    text(MARGIN_X, y, 18.0, kText, line);
    y              += 28.0;

    if (sc.scenarios[eScenarioBaseline].available) {   // notes §20: the total against the baseline, and its parts
        double all = base - scenario_total_pence(&sc.scenarios[eScenarioFitted]);
        char   c[32], d[32], e[32], g[32];

        money(a, sizeof(a), all, 0);
        snprintf(line, sizeof(line), "%s a year, %.0f%% less than the baseline", a, (base > 0.0) ? all / base * 100.0 : 0.0);
        summary_line(&y, "Saving", 16.0, kPaid, line);
        y += 3.0;
        money(b, sizeof(b), sc.partTariff, 0);
        money(c, sizeof(c), sc.partSystem, 0);
        money(d, sizeof(d), sc.partExport, 0);
        money(e, sizeof(e), sc.partEv, 0);
        money(g, sizeof(g), sc.partStanding, 0);
        snprintf(line, sizeof(line), "Solar and battery %s, export %s, EV %s, cheap tariffs %s, standing charges %s", c, d, e, b, g);
        summary_line(&y, "made up of", TEXT_H + 1.0, kPaid, line);
    }
    {
        const tScenario * f = &sc.scenarios[eScenarioFitted];

        snprintf(line, sizeof(line), "%.0f kWh used, the car included, %.0f%% of it met by the solar and battery; %.0f bought, %.0f exported. Gas %.0f kWh.",
                 sc.homeKwh, sc.selfSufficiency * 100.0, f->elecKwh, f->exportKwh, f->gasKwh);
        summary_line(&y, "Energy", TEXT_H + 1.0, kText, line);
        money(a, sizeof(a), f->homePence + f->carPence, 0);
        money(b, sizeof(b), f->standingPence, 0);
        snprintf(line, sizeof(line), "%s for energy and charging and %s in standing charges", a, b);

        if (sc.publicPence > 0.0) {   // notes §20
            char   c[32];
            size_t n = strlen(line);

            money(c, sizeof(c), sc.publicPence, 0);
            snprintf(line + n, sizeof(line) - n, ". Of the charging, %s was public (about %.0f kWh at %.0fp)", c, sc.publicKwh,
                     gCase.publicPencePerKwh);
        }
        summary_line(&y, "Paid", TEXT_H + 1.0, kText, line);
    }

    if (sc.paybackYears > 0.0) {   // notes §22
        char parts[200] = "";

        money(a, sizeof(a), sc.systemPounds * 100.0, 0);
        money(b, sizeof(b), base - scenario_total_pence(&sc.scenarios[eScenarioSolarBattery]), 0);

        if (sc.solarPaybackYears > 0.0 || sc.batteryPaybackYears > 0.0) {
            char p1[80] = "";
            char p2[80] = "";

            if (sc.solarPaybackYears > 0.0) {
                money(p1, sizeof(p1), (gCase.solarPounds + gCase.inverterPounds) * 100.0, 0);
                snprintf(parts, sizeof(parts), ". Panels + inverter (%s): %.1f alone", p1,
                         sc.solarPaybackYears);
            }

            if (sc.batteryPaybackYears > 0.0) {
                money(p2, sizeof(p2), gCase.batteryPounds * 100.0, 0);
                snprintf(parts + strlen(parts), sizeof(parts) - strlen(parts), "%sattery (%s): %.1f on its share", (parts[0] == '\0') ? ". B" : "; b", p2, sc.batteryPaybackYears);
            }
        }
        snprintf(line, sizeof(line), "%.1f years at this year's saving: the system cost %s and saves %s a year%s", sc.paybackYears, a, b, parts);

        if (sc.years > 1) {
            snprintf(line, sizeof(line), "%.1f years at the average saving: the system cost %s and saves %s a year%s", sc.paybackYears, a, b, parts);
        }
        summary_line(&y, "Payback", TEXT_H + 1.0, kText, line);
    } else {
        summary_line(&y, "Payback", TEXT_H + 1.0, kDim, "Set the cost of the panels, inverter and battery in Settings...");
    }

    if (sc.haveIntensity && sc.scenarios[eScenarioBaseline].available) {
        double k0 = sc.scenarios[eScenarioBaseline].kgCo2;
        double k1 = sc.scenarios[eScenarioFitted].kgCo2;

        snprintf(line, sizeof(line), "%.0f kg a year less (%.0f%%): solar and battery %.0f, export %.0f, EV %.0f. The grid averaged %.0f g/kWh.", k0 - k1,
                 (k0 > 0.0) ? (k0 - k1) / k0 * 100.0 : 0.0, sc.kgSystem, sc.kgExport, sc.kgEv, sc.meanIntensity);
        summary_line(&y, "CO2", TEXT_H + 1.0, kText, line);
    }

    if (scenario_basis(&sc, line, sizeof(line))) {
        bool short_of = (sc.monthsModelled < 12 * sc.years || sc.monthsGas < 12 * sc.years || !sc.haveBaseline || !sc.haveIntensity);

        summary_line(&y, "Based on", TEXT_H, short_of ? (tRgb)RGB_ORANGE_2 : kDim, line);
    }
    y += 10.0;

    for (int c = 0; c < kCols; c++) {
        double w = get_text_width(kColumns[c].title, 11.0, eNoCache);

        text((c == 0) ? MARGIN_X : MARGIN_X + kColumns[c].x - w, y, 11.0, kDim, kColumns[c].title);
        head_tip("COLUMN", kColumns[c].title, MARGIN_X + kColumns[c].x, y);
    }

    y += 18.0;

    for (int i = 0; i < eScenarioCount; i++) {
        const tScenario * s      = &sc.scenarios[i];
        double            saving = base - scenario_total_pence(s);
        char              cells[kCols][48];

        if (s->name == NULL || (!farm && (i == eScenarioFarm || i == eScenarioAll))) {   // notes §32: no farm, no rows
            continue;
        }
        memset(cells, 0, sizeof(cells));
        snprintf(cells[0], 48, "%s", s->name);
        help_tip((tRectangle){{MARGIN_X, y - 2.0}, {155.0, 16.0}}, "SCENARIO", s->name);

        if (s->available) {
            snprintf(cells[1], 48, "%.0f", s->homePence / 100.0);
            snprintf(cells[2], 48, "%.0f", s->carPence / 100.0);
            snprintf(cells[3], 48, "%.0f", s->standingPence / 100.0);
            snprintf(cells[4], 48, "%.0f", scenario_total_pence(s) / 100.0);
            snprintf(cells[5], 48, "%.0f", saving / 100.0);
            snprintf(cells[6], 48, "%.0f%%", percent(saving, base));

            if (i == eScenarioBaseline) {
                snprintf(cells[5], 48, "-");
                snprintf(cells[6], 48, "-");
            }
            snprintf(cells[7], 48, "%.0f", s->elecKwh);
            snprintf(cells[8], 48, "%.0f", s->gasKwh);
            snprintf(cells[9], 48, "%.0f", s->kgCo2);
            rows[count++] = i;
        } else {
            snprintf(cells[1], 48, "%s", "needs gas readings or the baseline");
        }

        for (int k = 0; k < kCols; k++) {
            double w   = get_text_width(cells[k], 11.0, eNoCache);
            tRgb   col = !s->available ? kDim : (k == 5 || k == 6) ? ((saving < 0.0) ? kNoBattery : kPaid) : kText;

            text((k == 0 || !s->available) ? ((k == 0) ? MARGIN_X : MARGIN_X + 160.0) : MARGIN_X + kColumns[k].x - w, y,
                 11.0, col, cells[k]);
        }

        y += 16.0;
    }

    // three charts, one row per scenario shown in the table
    {
        double top   = y + 50.0;
        double rowH  = fmin(18.0, (height - 44.0 - top) / fmax(1, count));
        double nameW = 150.0;
        double panel = (width - 2.0 * MARGIN_X - nameW) / 3.0;

        snprintf(line, sizeof(line), "Solar + battery and Now: your own tariff; the rest: Flexible Octopus. "
                 "Heat pump COP %.1f. The car: %.0f miles a year; petrol %.0f p/litre%s.%s", gCase.heatPumpCop, sc.miles, sc.petrolPence,
                 sc.petrolFromPrices ? " (UK pump prices)" : " (Settings)", farm ? "" : " Solar farm: set its terms in Settings...");
        text(MARGIN_X, height - 24.0, 10.0, kDim, line);

        if (rowH < 8.0 || count == 0) {
            return;
        }

        for (int r = 0; r < count; r++) {
            text(MARGIN_X, top + r * rowH + (rowH - 10.0) / 2.0 - 1.0, 10.0, kText, sc.scenarios[rows[r]].name);
        }

        scenario_chart(MARGIN_X + nameW, panel - 10.0, top, rowH, "£ a year", &sc, rows, count, 0);
        scenario_chart(MARGIN_X + nameW + panel, panel - 10.0, top, rowH, "kWh a year", &sc, rows,
                       count, 1);
        scenario_chart(MARGIN_X + nameW + 2.0 * panel, panel - 10.0, top, rowH, "kg CO2 a year", &sc, rows, count, 2);
    }
}

// notes §30
static void car_month_tip(int hover, int first) {
    const tAnalysisMonth * m        = (hover >= 0) ? &gView.analysis.months[first + hover] : NULL;
    char                   name[16] = "";
    double                 grid     = 0.0;
    int                    sessions = 0;
    int                    i        = 0;

    if (m == NULL) {
        return;
    }

    for (i = 0; i < gView.analysis.sessionCount; i++) {
        sessions += (strncmp(gView.analysis.sessions[i].start, m->month, 7) == 0) ? 1 : 0;
    }

    grid = m->carKwh - m->carSolarKwh;
    month_name(name, sizeof(name), m->month);
    tip_start(name);
    tip_line(kText, "Charged at home", "%.0f kWh", m->carKwh);
    tip_line(kNoSystem, "From the grid", "%.0f kWh", grid);
    tip_line(kPaid, "From the solar", "%.0f kWh", m->carSolarKwh);
    tip_money(kText, "Cost", m->carPence);

    if (grid > 0.5) {
        tip_line(kText, "Grid rate", "%.1f p/kWh", m->carPence / grid);
    }
    tip_line(kText, "Sessions", "%d", sessions);

    if (m->publicChargePence > 0.0) {
        tip_money(kText, "Public charging, as well", m->publicChargePence);
    }

    if (m->carMeasuredDays < m->homeDays) {
        tip_line(kDim, "Estimated", "%d of %d days", m->homeDays - m->carMeasuredDays, m->homeDays);
    }
}

// notes §10: the charging sessions, from the zappi where it has records, and the car's months
static void draw_car(double width, double height) {
    char        line[300];
    char        a[32];
    char        name[96] = "";
    char        month[8] = "";
    tCasePeriod period;
    int         sessions = 0;
    int         measured = 0;
    double      kwh      = 0.0;
    double      solar    = 0.0;
    double      pence    = 0.0;
    double      hours    = 0.0;
    double      y        = 134.0;

    draw_analysis_row();
    draw_year_picker(width);

    if (still_reading(y)) {
        return;
    }
    analysis_period(&gView.analysis, gYear, &period);

    for (int i = 0; i < gView.analysis.sessionCount; i++) {
        const tCarSession * s = &gView.analysis.sessions[i];

        snprintf(month, sizeof(month), "%.7s", s->start);

        if (analysis_in_period(&period, month)) {
            sessions++;
            measured += s->measured ? 1 : 0;
            kwh      += s->kwh;
            solar    += s->solarKwh;
            pence    += s->pence;
            hours    += s->slots / 2.0;
        }
    }

    period_name(name, sizeof(name), period.sum.from, period.sum.to, period.years);
    text(MARGIN_X, y, 18.0, kText, name);
    y += 28.0;

    if (gView.analysis.sessionCount == 0) {
        text(MARGIN_X, y, TEXT_H + 1.0, kText,
             "No charging found yet: it needs the zappi's records (MyEnergi) or GivEnergy's detail for those days.");
        return;
    }

    if (sessions > 0) {
        double n = period.years;   // the mean year's

        money(a, sizeof(a), pence / n, 0);
        snprintf(line, sizeof(line), "The car took %.0f kWh at home for %s: %.1f p/kWh from the grid.", kwh / n, a,
                 (kwh - solar > 0.0) ? pence / (kwh - solar) : 0.0);
        text(MARGIN_X, y, 16.0, kPaid, line);
        y += 24.0;
        snprintf(line, sizeof(line), "%.0f session%s, typically %.1f kWh over %.1f hours. %.0f kWh came from the solar.", sessions / n, plural(sessions),
                 kwh / sessions, hours / sessions, solar / n);
        text(MARGIN_X, y, TEXT_H + 1.0, kText, line);
    } else {
        text(MARGIN_X, y, TEXT_H + 1.0, kText, "No charging in this period.");
        y += 24.0;
    }
    y += LINE_H;
    text(MARGIN_X, y, TEXT_H, kDim, (measured == sessions && sessions > 0)
         ? "From the zappi's minute-by-minute records, the solar share from GivEnergy's surplus at the time; grid energy at each half hour's rate."
         : "Sessions marked est. are estimated: half hours of 5 kW or more of house use, less the house's own share. "
         "MyEnergi > Set Up... brings in the zappi's own records.");

    // notes §10: every month from the first with car data, the axis in round steps
    {
        double top    = 262.0;
        double bottom = 404.0;
        double left   = MARGIN_X + 50.0;
        double right  = width - MARGIN_X;
        int    last   = gView.analysis.count - 1;
        int    first  = 0;
        double hi     = 10.0;
        double step   = 10.0;
        double slotW;

        while (first < last && gView.analysis.months[first].homeDays == 0) {
            first++;
        }

        if (last < 0) {
            return;
        }

        for (int i = first; i <= last; i++) {
            hi = fmax(hi, gView.analysis.months[i].carKwh);
        }

        {
            static const double kSteps[] = {10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0};

            for (size_t k = 0; k < sizeof(kSteps) / sizeof(kSteps[0]) && hi / kSteps[k] > 5.0; k++) {
                step = (k + 1 < sizeof(kSteps) / sizeof(kSteps[0])) ? kSteps[k + 1] : kSteps[k];
            }
        }

        hi    = ceil(hi / step) * step;
        slotW = (right - left) / (last - first + 1);
        text(MARGIN_X, top - 26.0, TEXT_H, kDim, "kWh charged by month (the current month so far); bright: the period above");

        {
            static const char *const kLabels[2]  = {"from the grid", "from the solar"};
            static const tRgb *const kColours[2] = {&kNoSystem, &kPaid};

            draw_key(right, top - 26.0, kLabels, kColours, 2);
        }
        car_month_tip(hover_column((tRectangle){{left, top}, {right - left, bottom - top}}, last - first + 1), first);

        for (double v = 0.0; v <= hi + 0.001; v += step) {
            double gy = bottom - v / hi * (bottom - top);
            char   label[16];

            set_rgb_colour((v == 0.0) ? kDim : (tRgb){0.36, 0.36, 0.38});
            render_rectangle(mainArea, (tRectangle){{left, gy}, {right - left, 1.0}});
            snprintf(label, sizeof(label), "%.0f", v);
            text(left - 8.0 - get_text_width(label, 10.0, eNoCache), gy - 6.0, 10.0, kDim, label);
        }

        for (int i = first; i <= last; i++) {
            const tAnalysisMonth * m = &gView.analysis.months[i];
            double                 x = left + (i - first) * slotW;
            double                 h = m->carKwh / hi * (bottom - top);
            char                   label[8];

            if (m->homeDays > 0) {
                double sun  = fmin(1.0, (m->carKwh > 0.0) ? m->carSolarKwh / m->carKwh : 0.0) * h;
                double fade = analysis_in_period(&period, m->month) ? 1.0 : 0.45;

                set_rgba_colour((tRgba){kNoSystem.red, kNoSystem.green, kNoSystem.blue, fade});
                render_rectangle(mainArea, (tRectangle){{x + slotW * 0.2, bottom - h + sun}, {slotW * 0.6, fmax(1.0, h - sun)}});

                if (sun >= 0.5) {
                    set_rgba_colour((tRgba){kPaid.red, kPaid.green, kPaid.blue, fade});
                    render_rectangle(mainArea, (tRectangle){{x + slotW * 0.2, bottom - h}, {slotW * 0.6, sun}});
                }
            }
            snprintf(label, sizeof(label), "%.4s", m->month);

            if (atoi(m->month + 5) != 1) {
                snprintf(label, sizeof(label), "%s", m->month + 5);

                if (slotW < 26.0 && (atoi(m->month + 5) - 1) % 3 != 0) {   // narrow: the quarters only
                    label[0] = '\0';
                }
            }
            text(x + (slotW - get_text_width(label, 10.0, eNoCache)) / 2.0, bottom + 6.0, 10.0, kDim, label);
        }
    }

    // the sessions, newest first, in two columns
    {
        static const struct {
            const char * title;
            double       x;   // right edge, from the column's left
        }      kColumns[] = {{"Started", 120.0}, {"Until", 165.0}, {"Hours", 210.0}, {"kWh", 255.0}, {"Solar", 305.0},
                             {"Cost",    385.0}, {"p/kWh", 435.0}, {"",      470.0}};
        enum {kCount = sizeof(kColumns) / sizeof(kColumns[0])};
        double top        = 440.0;
        double rowH       = 16.0;
        int    rows       = (int)((height - top - 46.0 - rowH) / rowH);
        double colW       = (width - 2.0 * MARGIN_X) / 2.0;
        int    count      = gView.analysis.sessionCount;
        int    skip       = 0;
        int    shown      = 0;

        rows       = (rows < 1) ? 1 : rows;
        sCarScroll = fmax(0.0, fmin(sCarScroll, (double)((count > 2 * rows) ? count - 2 * rows : 0)));
        skip       = (int)sCarScroll;

        for (int col = 0; col < 2; col++) {
            double x0 = MARGIN_X + col * colW;

            for (size_t c = 0; c < kCount; c++) {
                double w = get_text_width(kColumns[c].title, 11.0, eNoCache);

                text((c == 0) ? x0 : x0 + kColumns[c].x - w, top, 11.0, kDim, kColumns[c].title);
                head_tip("CAR", kColumns[c].title, (c == 0) ? x0 + w : x0 + kColumns[c].x, top);
            }
        }

        for (int i = 0; skip + i < count && i < 2 * rows; i++) {
            const tCarSession * s    = &gView.analysis.sessions[skip + i];
            double              x0   = MARGIN_X + (i / rows) * colW;
            double              ry   = top + rowH + 4.0 + (i % rows) * rowH;
            double              grid = s->kwh - s->solarKwh;
            char                cells[kCount][32];

            snprintf(cells[0], 32, "%s", s->start);
            snprintf(cells[1], 32, "%s", s->end);
            snprintf(cells[2], 32, "%.1f", s->slots / 2.0);
            snprintf(cells[3], 32, "%.1f", s->kwh);
            snprintf(cells[4], 32, "%.1f", s->solarKwh);
            money(cells[5], 32, s->pence, 2);
            snprintf(cells[6], 32, "%.1f", (grid > 0.0) ? s->pence / grid : 0.0);
            snprintf(cells[7], 32, "%s", s->measured ? "" : "est.");

            if (s->pricedSlots < s->slots) {
                snprintf(cells[5], 32, "%s", (s->pricedSlots == 0) ? "unpriced" : "part priced");
                cells[6][0] = '\0';
            }

            for (size_t c = 0; c < kCount; c++) {
                double w = get_text_width(cells[c], 11.0, eNoCache);

                text((c == 0) ? x0 : x0 + kColumns[c].x - w, ry, 11.0, s->measured ? kText : kDim, cells[c]);
            }

            shown++;
        }

        if (count > 2 * rows) {
            char more[96];

            snprintf(more, sizeof(more), "Sessions %d to %d of %d, newest first: scroll for more.", skip + 1, skip + shown,
                     count);
            text(MARGIN_X, height - 30.0, 10.0, kDim, more);
        }
    }
}

static void render_frame(void) {
    double width  = (double)get_render_width() / gGlobalGuiScale;
    double height = (double)get_render_height() / gGlobalGuiScale;

    worker_snapshot(&gView);
    sLabelledCount = 0;
    sTip.shown     = false;
    tooltip_begin(!sAway && !gContextMenu.active && !alert_dialog_active(), sCursor, glfwGetTime());
    render_backend_clear((tRgb)RGB_BACKGROUND_GREY);
    draw_header();
    draw_tabs(width);

    if (gTab == eTabData) {
        draw_fetch_row();
        draw_givenergy();
        draw_octopus();
        draw_myenergi();
        draw_coverage(width);
        draw_log(width, height);
    } else if (gTab == eTabSavings) {
        draw_savings(width, height);
    } else if (gTab == eTabOverTime) {
        draw_time(width, height);
    } else if (gTab == eTabMonths) {
        draw_months(width, height);
    } else if (gTab == eTabScenarios) {
        draw_scenarios(width, height);
    } else {
        draw_car(width, height);
    }

    if (!gContextMenu.active) {
        draw_tip(width, height);
    }

    if (sTip.shown) {   // a chart's own figures, and not both
        tooltip_cover();
    }
    tooltip_draw(width, height, 0.0);
    render_menu_bar(gAppMenuBar, app_menu_bar_rect());
    synthlib_popups_render();
    render_present();
}

// notes §1: GE_SCREENSHOT=<path> writes the app's own frame whenever that file is missing
static void screenshot_if_asked(void) {
    static int   frames;
    const char * path   = getenv("GE_SCREENSHOT");

    if ((path == NULL) || (++frames < 8) || (access(path, F_OK) == 0)) {
        return;
    }
    int          w      = get_render_width();
    int          h      = get_render_height();
    uint8_t *    pixels = malloc((size_t)w * (size_t)h * 3);

    if ((pixels != NULL) && render_backend_read_pixels_rgb(0, 0, w, h, pixels)) {
        stbi_flip_vertically_on_write(1);
        stbi_write_png(path, w, h, 3, pixels, w * 3);
    }
    free(pixels);
}

// notes §23: the window's own frame, as drawn, to the Desktop
static void save_screenshot(void) {
    int       w      = get_render_width();
    int       h      = get_render_height();
    uint8_t * pixels = malloc((size_t)w * (size_t)h * 3);
    char      path[1024];
    char      when[32];
    time_t    now    = time(NULL);
    struct tm local;

    localtime_r(&now, &local);
    strftime(when, sizeof(when), "%Y-%m-%d at %H.%M.%S", &local);
    snprintf(path, sizeof(path), "%s/Desktop/GivEnergyArchiver %s %s.png", getenv("HOME") ? getenv("HOME") : ".",
             kTabTitles[gTab], when);

    char      line[300];

    if ((pixels == NULL) || !render_backend_read_pixels_rgb(0, 0, w, h, pixels)) {
        snprintf(sShotNote, sizeof(sShotNote), "Could not read the window");
    } else {
        stbi_flip_vertically_on_write(1);
        errno = 0;

        if (stbi_write_png(path, w, h, 3, pixels, w * 3)) {
            snprintf(sShotNote, sizeof(sShotNote), "Saved to the Desktop");
        } else {   // notes §24: most likely macOS refusing the Desktop
            snprintf(sShotNote, sizeof(sShotNote), "Not saved: %s", (errno != 0) ? strerror(errno) : "write failed");
        }
    }
    snprintf(line, sizeof(line), "Screenshot %s: GivEnergyArchiver %s %s.png", sShotNote, kTabTitles[gTab], when);
    worker_log(line);   // worker_log: report() may touch the archive
    sShotNoteUntil = glfwGetTime() + 6.0;
    synthlib_request_redraw();
    free(pixels);
}

static bool inside(tRectangle r, tCoord c) {
    return c.x >= r.coord.x && c.x < r.coord.x + r.size.w && c.y >= r.coord.y && c.y < r.coord.y + r.size.h;
}

// notes §25: a button acts when released on it, having been pressed on it
static bool hit(tRectangle r, tCoord up) {
    return inside(r, up) && inside(r, sPressAt);
}

// notes §29: and CAR's list goes to the year's last session, or the newest of all
static void select_year(int year) {
    int i = 0;

    gYear      = year;
    sCarScroll = 0.0;

    if (year > 0) {
        while (i < gView.analysis.sessionCount && strncmp(gView.analysis.sessions[i].start, gView.analysis.years[year].to, 7) > 0) {
            i++;
        }
        sCarScroll = i;
    }
    synthlib_request_redraw();
}

static void on_mouse_button(tCoord coord, tMouseButton button, int mods) {
    set_modifier_state_from_glfw(mods);

    if (button == mouseButtonLeftDown) {
        tooltip_pressed(true);

        if (synthlib_popups_dispatch_click(coord, button)) {
            synthlib_request_redraw();
            return;
        }

        if (gContextMenu.active) {
            close_context_menu();
        }
        sMouseHeld = true;   // notes §25
        sPressAt   = coord;
        sCursor    = coord;
    } else if (button == mouseButtonLeftUp) {
        bool held = sMouseHeld;

        sMouseHeld = false;
        tooltip_pressed(false);

        if ((gContextMenu.active || alert_dialog_active()) && synthlib_popups_dispatch_click(coord, button)) {
            synthlib_request_redraw();
            return;
        }

        if (!held) {   // the press went to a menu or dialog
            synthlib_request_redraw();
            return;
        }

        if (hit(gShotButton, coord)) {   // notes §23: taken after the next frame is drawn
            sShotWanted = true;
            synthlib_request_redraw();
            return;
        }

        for (int i = 0; i < eTabCount; i++) {
            if (hit(gTabRects[i], coord)) {
                select_tab((tTab)i);
                return;
            }
        }

        if (gTab == eTabSavings || gTab == eTabCar || gTab == eTabScenarios) {   // notes §29
            for (int i = 0; i < gYearRectCount; i++) {
                if (hit(gYearRects[i], coord)) {
                    select_year((i == gYearRectCount - 1) ? ANALYSIS_ALL_YEARS : i);
                    return;
                }
            }
        }

        for (int i = 0; gTab == eTabOverTime && i < eTimeCount; i++) {   // notes §34
            if (hit(gTimeRects[i], coord)) {
                gTimeView = (tTimeView)i;
                select_tab(eTabOverTime);   // drawn in afresh
                return;
            }
        }

        if (gTab == eTabData) {
            if (hit(gFetchButton, coord)) {
                gView.busy ? app_stop() : app_fetch();
            } else if (hit(gGivEnergyButton, coord)) {
                app_setup_givenergy();
            } else if (hit(gOctopusButton, coord)) {
                app_setup_octopus();
            } else if (hit(gMyEnergiButton, coord)) {
                app_setup_myenergi();
            }
        } else if (gTab == eTabScenarios && hit(gSettingsButton, coord)) {
            app_case_settings();
        } else if (hit(gRecalcButton, coord)) {
            app_recalculate();
        } else if (hit(gCsvButton, coord)) {
            app_export_csv();
        }
    }
    synthlib_request_redraw();
}

static void on_cursor(tCoord coord) {
    sCursor = coord;

    // notes §25: the pressed look follows the mouse; §30: so do the figures; §37: and the tooltips
    if (sMouseHeld || tooltip_on() || (gTab != eTabData && gTab != eTabMonths)) {
        synthlib_request_redraw();
    }

    if (gContextMenu.active) {
        update_context_menu_hover();
        synthlib_request_redraw();
    } else {
        update_menu_bar_hover(gAppMenuBar, app_menu_bar_rect());
    }
}

static void on_key(int key, int scancode, int action, int mods) {
    (void)scancode;
    set_modifier_state_from_glfw(mods);
    sKeyRepeats = (action == GLFW_REPEAT);

    if (synthlib_popups_dispatch_key(key, mods, action)) {
        synthlib_request_redraw();
        return;
    }

    if ((action == GLFW_PRESS) && (key == GLFW_KEY_Q) && (mods & GLFW_MOD_SUPER)) {
        synthlib_request_quit();
    }
}

static void on_character(unsigned int codepoint) {   // notes §37
    if (synthlib_popups_dispatch_char(codepoint)) {
        synthlib_request_redraw();
        return;
    }

    if (!sKeyRepeats && !cmd_modifier_held() && !ctrl_modifier_held() && !synthlib_popups_modal_active() && tooltip_key(codepoint)) {
        prefs_set_int(PREF_TOOLTIPS, tooltip_on() ? 1 : 0);
        synthlib_request_redraw();
    }
}

static void on_enter(bool entered) {
    sAway = !entered;
    synthlib_request_redraw();
}

static void on_scroll(double dx, double dy) {
    (void)dx;

    if (synthlib_popups_dispatch_scroll(dy)) {
        synthlib_request_redraw();
    } else if (gTab == eTabMonths) {   // notes §17: up shows newer months
        sMonthsScroll -= dy;
        synthlib_request_redraw();
    } else if (gTab == eTabCar) {      // notes §21: a row's worth of sessions a step
        sCarScroll -= 2.0 * dy;
        synthlib_request_redraw();
    }
}

static void on_focus(bool focused) {
    if (focused) {
        worker_refresh();   // the command line tool may have fetched meanwhile
    }
}

static void on_refresh(void) {
    synthlib_request_redraw();
}

void wake_graphics(void) {
    synthlib_request_redraw();
    glfwPostEmptyEvent();
}

static int init_font(void) {
    static const char * paths[] = {"/System/Library/Fonts/Supplemental/Arial.ttf", "/System/Library/Fonts/Helvetica.ttc", NULL};

    for (int i = 0; paths[i] != NULL; i++) {
        if (preload_glyph_textures(paths[i], 72.0)) {
            return 0;
        }
    }

    return -1;
}

void init_graphics(void) {
    char title[128];

    support_path(gArchivePath, sizeof(gArchivePath), GE_ARCHIVE_FILE);
    sHideIds = (prefs_get_int(PREF_HIDE_IDS, 0) != 0);
    tooltip_turn(prefs_get_int(PREF_TOOLTIPS, 1) != 0);
    load_case_settings();
    snprintf(title, sizeof(title), "%s - Build %s %s", WINDOW_TITLE, __DATE__, __TIME__);
    synthlib_popups_set_menu_bar(gAppMenuBar, app_menu_bar_rect);

    synthlib_window_create(&(tSynthLibWindowConfig){
        .title        = title,
        .targetWidth  = TARGET_FRAME_BUFF_WIDTH,
        .targetHeight = TARGET_FRAME_BUFF_HEIGHT,
        .dialMode     = eDialModeVertical,
        .theme        = (tSynthLibTheme){
            .topBarHeight   = TOP_BAR_HEIGHT,
            .orange1        = (tRgb)RGB_ORANGE_1,
            .orange2        = (tRgb)RGB_ORANGE_2,
            .greenOn        = (tRgb)RGB_GREEN_ON,
            .backgroundGrey = (tRgb)RGB_BACKGROUND_GREY,
        },
        .mouseCoord   = synthlib_mouse_coord,
        .handlers     = &(const tSynthLibInputHandlers){
            .mouseButton   = on_mouse_button,
            .cursorPos     = on_cursor,
            .key           = on_key,
            .character     = on_character,
            .scroll        = on_scroll,
            .windowFocus   = on_focus,
            .cursorEnter   = on_enter,
            .windowRefresh = on_refresh,
        },
    }, NULL);

    glfwSetWindowSize((GLFWwindow *)synthlib_window(), TARGET_FRAME_BUFF_WIDTH / 2, TARGET_FRAME_BUFF_HEIGHT / 2);
    synthlib_load_window_and_dial_mode(TARGET_FRAME_BUFF_WIDTH, TARGET_FRAME_BUFF_HEIGHT); // notes §18

    const char * tab = getenv("GE_TAB");                                                   // notes §1: a test aid

    if (getenv("GE_SCROLL") != NULL) {     // notes §1: MONTHS scrolled, for a picture
        sScrollAsked = atof(getenv("GE_SCROLL"));
        sCarScroll   = sScrollAsked * 2.0; // and CAR's sessions
    }

    if (tab != NULL) {
        gTab = (strcmp(tab, "savings") == 0) ? eTabSavings : (strcmp(tab, "months") == 0) ? eTabMonths :
               (strcmp(tab, "overtime") == 0) ? eTabOverTime : (strcmp(tab, "car") == 0) ? eTabCar : (strcmp(tab, "scenarios") == 0) ? eTabScenarios : eTabData;
    }
    init_font();
}

// ── Backdoor command channel (testing only), notes §26 ─────────────────────────────────────────
static char sBackdoorShot[1024];   // a SCREENSHOT waits for the next frame

static const char * backdoor_dir(void) {
    const char * dir = getenv("GIVENERGYARCHIVER_BACKDOOR");

    return ((dir != NULL) && (dir[0] == '/')) ? dir : NULL;
}

static void backdoor_path(char * out, size_t size, const char * name) {
    snprintf(out, size, "%s/%s", backdoor_dir(), name);
}

static void backdoor_result(const char * text) {
    char   path[1100];
    char   temp[1100];
    FILE * f;

    backdoor_path(path, sizeof(path), "ge_result.txt");
    snprintf(temp, sizeof(temp), "%s.part", path);
    f = fopen(temp, "w");

    if (f != NULL) {   // whole or not at all: written aside, then renamed
        fputs(text, f);
        fclose(f);
        rename(temp, path);
    }
}

static int backdoor_find(const char * label) {
    int found = -1;

    for (int i = 0; i < sLabelledCount; i++) {
        if (strcasecmp(sLabelled[i].label, label) == 0) {
            return i;
        }

        if ((found < 0) && (strcasestr(sLabelled[i].label, label) != NULL)) {
            found = i;
        }
    }

    return found;
}

static void backdoor_state(void) {
    char   text[8192];
    size_t used = 0;

    used += (size_t)snprintf(text + used, sizeof(text) - used, "pid %d\nanalysed %d\nyear %d of %d\ntab %s\nshot note %s\nheld %d at %.0f,%.0f, cursor %.0f,%.0f\nbuttons:\n",
                             (int)getpid(), (gView.analysed && !gView.analysing) ? 1 : 0, gYear, gView.analysis.yearCount, kTabTitles[gTab], sShotNote, sMouseHeld ? 1 : 0, sPressAt.x, sPressAt.y, sCursor.x,
                             sCursor.y);

    for (int i = 0; (i < sLabelledCount) && (used < sizeof(text) - 200); i++) {
        tRectangle r = sLabelled[i].rect;

        used += (size_t)snprintf(text + used, sizeof(text) - used, "  %s at %.0f,%.0f size %.0fx%.0f\n", sLabelled[i].label,
                                 r.coord.x, r.coord.y, r.size.w, r.size.h);
    }

    used += (size_t)snprintf(text + used, sizeof(text) - used, "log:\n");

    for (int i = (gView.logCount > 12) ? gView.logCount - 12 : 0; (i < gView.logCount) && (used < sizeof(text) - 200); i++) {
        used += (size_t)snprintf(text + used, sizeof(text) - used, "  %s\n", gView.log[i]);
    }

    backdoor_result(text);
}

static void backdoor_mouse(tCoord at, const char * how) {
    bool down = (strcmp(how, "up") != 0);
    bool up   = (strcmp(how, "down") != 0);

    on_cursor(at);

    if (down) {
        on_mouse_button(at, mouseButtonLeftDown, 0);
    }

    if (up) {
        on_mouse_button(at, mouseButtonLeftUp, 0);
    }
}

static void backdoor_command(char * line) {
    char   cmd[32]   = "";
    char   arg[1024] = "";
    char   how[16]   = "click";
    double x         = 0.0;
    double y         = 0.0;

    line[strcspn(line, "\r\n")] = '\0';
    sscanf(line, "%31s %1023[^\n]", cmd, arg);

    if (strcasecmp(cmd, "STATE") == 0) {
        backdoor_state();
    } else if (strcasecmp(cmd, "TAB") == 0) {
        for (int i = 0; i < eTabCount; i++) {
            if (strcasecmp(kTabTitles[i], arg) == 0) {
                select_tab((tTab)i);
                backdoor_result("OK\n");
                return;
            }
        }

        backdoor_result("ERROR: no such tab\n");
    } else if (strcasecmp(cmd, "BUTTON") == 0) {   // BUTTON <label> [down|up]
        char * last = strrchr(arg, ' ');
        int    i;

        if ((last != NULL) && ((strcmp(last + 1, "down") == 0) || (strcmp(last + 1, "up") == 0))) {
            snprintf(how, sizeof(how), "%s", last + 1);
            *last = '\0';
        }
        i = backdoor_find(arg);

        if (i < 0) {
            backdoor_result("ERROR: no button with that label on this tab (STATE lists them)\n");
            return;
        }
        backdoor_mouse((tCoord){sLabelled[i].rect.coord.x + sLabelled[i].rect.size.w / 2.0,
                                sLabelled[i].rect.coord.y + sLabelled[i].rect.size.h / 2.0}, how);
        backdoor_result("OK\n");
    } else if (  (strcasecmp(cmd, "CLICK") == 0) || (strcasecmp(cmd, "DOWN") == 0) || (strcasecmp(cmd, "UP") == 0)
              || (strcasecmp(cmd, "MOVE") == 0)) {
        if (sscanf(arg, "%lf %lf", &x, &y) != 2) {
            backdoor_result("ERROR: expected '<CLICK|DOWN|UP|MOVE> x y' in window units\n");
            return;
        }

        if (strcasecmp(cmd, "MOVE") == 0) {
            on_enter(true);   // the real pointer may be elsewhere
            on_cursor((tCoord){x, y});
        } else {
            backdoor_mouse((tCoord){x, y}, (strcasecmp(cmd, "CLICK") == 0) ? "click" : (strcasecmp(cmd, "DOWN") == 0) ? "down" : "up");
        }
        backdoor_result("OK\n");
    } else if (strcasecmp(cmd, "SCROLL") == 0) {
        on_scroll(0.0, atof(arg));
        backdoor_result("OK\n");
    } else if (strcasecmp(cmd, "SCREENSHOT") == 0) {   // answered once the next frame is drawn
        if (arg[0] != '/') {
            backdoor_result("ERROR: expected 'SCREENSHOT /absolute/path.png'\n");
            return;
        }
        snprintf(sBackdoorShot, sizeof(sBackdoorShot), "%s", arg);
    } else if (strcasecmp(cmd, "QUIT") == 0) {
        backdoor_result("OK\n");
        synthlib_request_quit();
    } else {
        backdoor_result("Commands: STATE, TAB <name>, BUTTON <label> [down|up], CLICK|DOWN|UP|MOVE x y, SCROLL dy, "
                        "SCREENSHOT /path.png, QUIT\n");
    }
    synthlib_request_redraw();
}

static void backdoor_poll(void) {
    char   path[1100];
    char   line[1100];
    FILE * f;

    if (backdoor_dir() == NULL) {
        return;
    }
    backdoor_path(path, sizeof(path), "ge_cmd.txt");
    f = fopen(path, "r");

    if (f == NULL) {
        return;
    }

    if (fgets(line, sizeof(line), f) == NULL) {
        line[0] = '\0';
    }
    fclose(f);
    remove(path);
    backdoor_command(line);
}

static void backdoor_screenshot(void) {
    int       w      = get_render_width();
    int       h      = get_render_height();
    uint8_t * pixels = malloc((size_t)w * (size_t)h * 3);
    bool      ok     = false;

    if ((pixels != NULL) && render_backend_read_pixels_rgb(0, 0, w, h, pixels)) {
        stbi_flip_vertically_on_write(1);
        ok = (stbi_write_png(sBackdoorShot, w, h, 3, pixels, w * 3) != 0);
    }
    free(pixels);
    sBackdoorShot[0] = '\0';
    backdoor_result(ok ? "OK\n" : "ERROR: could not read or write the frame\n");
}

void do_graphics_loop(void) {
    GLFWwindow * win = (GLFWwindow *)synthlib_window();

    synthlib_request_redraw();

    while (!synthlib_quit_requested() && !glfwWindowShouldClose(win)) {
        synthlib_popups_tick();

        if (synthlib_consume_redraw()) {
            render_frame();
            screenshot_if_asked();

            if (sShotWanted) {
                sShotWanted = false;
                save_screenshot();
            }

            if (sBackdoorShot[0] != '\0') {
                backdoor_screenshot();
            }
        }

        if ((sShotNote[0] != '\0') && (sShotNoteUntil > 0.0) && (glfwGetTime() >= sShotNoteUntil)) {
            sShotNoteUntil = 0.0;   // notes §24: the note goes after a few seconds
            synthlib_request_redraw();
        }
        double due   = tooltip_due();   // notes §37: one is on its way, so wake for it
        double slept = glfwGetTime();

        glfwWaitEventsTimeout((due >= 0.0) ? fmin(fmax(due, 0.01), 0.1) : (backdoor_dir() != NULL) ? 0.1 : 0.5);

        if ((due >= 0.0) && ((glfwGetTime() - slept) > 0.005)) {
            synthlib_request_redraw();
        }
        backdoor_poll();

        if (getenv("GE_SCREENSHOT") != NULL) {
            synthlib_request_redraw();
        }
    }
}

void clean_up_graphics(void) {
    free_textures();
    glfwDestroyWindow((GLFWwindow *)synthlib_window());
    synthlib_set_window(NULL);
    glfwTerminate();
}
