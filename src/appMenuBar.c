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
// Notes: Docs/code-notes/appMenuBar.c.md - "// notes §k" refers there.

#include <stdio.h>

#include "appMenuBar.h"
#include "geDefs.h"
#include "synthlibDefs.h"
#include "synthlibGlobals.h"
#include "synthlibVersion.h"
#include "alertDialog.h"
#include "contextMenu.h"
#include "geometry.h"
#include "utilsGraphics.h"
#include "graphics.h"
#include "misc.h"

#define MENU_ITEM(label, action)    {label, (tRgb)RGB_GREY_3, action, 0, NULL, 0, 0.0, NULL}
#define MENU_END    {NULL, (tRgb)RGB_BLACK, NULL, 0, NULL, 0, 0.0, NULL}

#define ACTION(name, call)       \
   static void name(int index) { \
       (void)index;              \
       call;                     \
   }

ACTION(action_quit, synthlib_request_quit())
ACTION(action_export_archive, app_export_archive())
ACTION(action_import_archive, app_import_archive())
ACTION(action_export_csv, app_export_csv())
ACTION(action_reveal, app_reveal_archive())
ACTION(action_fetch, app_fetch())
ACTION(action_stop, app_stop())
ACTION(action_recalculate, app_recalculate())
ACTION(action_case_settings, app_case_settings())
ACTION(action_setup_givenergy, app_setup_givenergy())
ACTION(action_forget_givenergy, app_forget_token())
ACTION(action_givenergy_page, open_url("https://givenergy.cloud/account-settings/api-tokens"))
ACTION(action_setup_octopus, app_setup_octopus())
ACTION(action_forget_octopus, app_forget_octopus())
ACTION(action_octopus_page, open_url("https://octopus.energy/dashboard/new/accounts/personal-details/api-access"))
ACTION(action_setup_octo_older, app_setup_octopus_older())
ACTION(action_forget_octo_older, app_forget_octopus_older())
ACTION(action_toggle_ids, app_toggle_identifiers())
ACTION(action_setup_myenergi, app_setup_myenergi())
ACTION(action_forget_myenergi, app_forget_myenergi())
ACTION(action_myenergi_page, open_url("https://myaccount.myenergi.com"))
ACTION(action_about, show_alert("About", synthlib_about_text(WINDOW_TITLE)))

// notes §1: the menus follow the window - the archive, fetching, then one menu per source
static void open_file_menu(tCoord anchor) {
    static tMenuItem items[] = {
        MENU_ITEM("Export Archive...",         action_export_archive),
        MENU_ITEM("Import Archive...",         action_import_archive),
        MENU_ITEM("Export Analysis as CSV...", action_export_csv),
        MENU_ITEM("Show Archive in Finder",    action_reveal),
        MENU_ITEM("Quit",                      action_quit),
        MENU_END,
    };

    open_context_menu(anchor, items, 0, 0.0);
}

static void open_fetch_menu(tCoord anchor) {
    static tMenuItem items[] = {
        MENU_ITEM("Fetch History",          action_fetch),
        MENU_ITEM("Stop Fetching",          action_stop),
        MENU_ITEM("Recalculate Savings",    action_recalculate),
        MENU_ITEM("Case Study Settings...", action_case_settings),
        MENU_END,
    };

    open_context_menu(anchor, items, 0, 0.0);
}

static void open_givenergy_menu(tCoord anchor) {
    static tMenuItem items[] = {
        MENU_ITEM("Set Up...",            action_setup_givenergy),
        MENU_ITEM("Forget Token...",      action_forget_givenergy),
        MENU_ITEM("Open API Tokens Page", action_givenergy_page),
        MENU_END,
    };

    open_context_menu(anchor, items, 0, 0.0);
}

static void open_octopus_menu(tCoord anchor) {
    static tMenuItem items[] = {
        MENU_ITEM("Set Up...",                   action_setup_octopus),
        MENU_ITEM("Forget Key...",               action_forget_octopus),
        MENU_ITEM("Set Up Older Account...",     action_setup_octo_older),
        MENU_ITEM("Forget Older Account Key...", action_forget_octo_older),
        MENU_ITEM("Open API Access Page",        action_octopus_page),
        MENU_END,
    };

    open_context_menu(anchor, items, 0, 0.0);
}

static void open_myenergi_menu(tCoord anchor) {
    static tMenuItem items[] = {
        MENU_ITEM("Set Up...",             action_setup_myenergi),
        MENU_ITEM("Forget Key...",         action_forget_myenergi),
        MENU_ITEM("Open myenergi Account", action_myenergi_page),
        MENU_END,
    };

    open_context_menu(anchor, items, 0, 0.0);
}

static void open_view_menu(tCoord anchor) {
    static tMenuItem items[] = {
        MENU_ITEM("Hide Identifiers", action_toggle_ids),
        MENU_END,
    };

    items[0].label = app_identifiers_hidden() ? "Show Identifiers" : "Hide Identifiers (for screenshots)";
    open_context_menu(anchor, items, 0, 0.0);
}

static void open_help_menu(tCoord anchor) {
    static tMenuItem items[] = {
        MENU_ITEM("About GivEnergyArchiver...", action_about),
        MENU_END,
    };

    open_context_menu(anchor, items, 0, 0.0);
}

tMenuBarItem gAppMenuBar[] = {
    {"File",      open_file_menu     },
    {"Fetch",     open_fetch_menu    },
    {"GivEnergy", open_givenergy_menu},
    {"Octopus",   open_octopus_menu  },
    {"MyEnergi",  open_myenergi_menu },
    {"View",      open_view_menu     },
    {"Help",      open_help_menu     },
    {NULL,        NULL               },
};

tRectangle app_menu_bar_rect(void) {
    return (tRectangle){{
                            0.0, 0.0
                        }, {
                            (get_render_width() / gGlobalGuiScale), MENU_BAR_HEIGHT
                        }
    };
}
