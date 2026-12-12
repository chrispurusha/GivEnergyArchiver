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

#ifndef __DATES_H__
#define __DATES_H__

#include <stdbool.h>

#define DATE_LENGTH    11   // "YYYY-MM-DD" and its NUL

void today_local(char * out);
// Moves a YYYY-MM-DD date by `count` days, or a YYYY-MM month by `count` months when `months` is set.
void date_shift(char * date, int count, bool months);

#endif // __DATES_H__
