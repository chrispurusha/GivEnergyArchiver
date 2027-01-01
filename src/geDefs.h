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

#ifndef __GE_DEFS_H__
#define __GE_DEFS_H__

#include <stddef.h>

#define GE_APP_NAME                 "GivEnergyArchiver"
#define GE_ARCHIVE_FILE             "archive.sqlite"

#define WINDOW_TITLE                "GivEnergyArchiver"
#define TARGET_FRAME_BUFF_WIDTH     (2000)     // logical width is half: 1000 units
#define TARGET_FRAME_BUFF_HEIGHT    (1300)
#define MENU_BAR_HEIGHT             (24.0)

#define PREF_PAGE_SIZE              "pageSize"
#define PREF_HIDE_IDS               "hideIdentifiers"
#define PREF_TOOLTIPS               "tooltips"
#define DEFAULT_PAGE_SIZE           1500

// ~/Library/Application Support/GivEnergyArchiver/<name>, creating the folder (mode 700) if need be.
void support_path(char * out, size_t outSize, const char * name);

#endif // __GE_DEFS_H__
