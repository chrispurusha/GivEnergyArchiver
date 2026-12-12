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

#ifndef __APP_MENU_BAR_H__
#define __APP_MENU_BAR_H__

#include "menuBar.h"

#ifdef __cplusplus
extern "C" {
#endif

extern tMenuBarItem gAppMenuBar[];
tRectangle app_menu_bar_rect(void);

#ifdef __cplusplus
}
#endif

#endif // __APP_MENU_BAR_H__
