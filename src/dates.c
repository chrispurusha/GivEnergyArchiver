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

#include <stdlib.h>
#include <time.h>

#include "dates.h"

void today_local(char * out) {
    time_t    now = time(NULL);
    struct tm local;

    localtime_r(&now, &local);
    strftime(out, DATE_LENGTH, "%Y-%m-%d", &local);
}

void date_shift(char * date, int count, bool months) {
    struct tm parts = {0};

    parts.tm_year = atoi(date) - 1900;
    parts.tm_mon  = atoi(date + 5) - 1;
    parts.tm_mday = months ? 1 : atoi(date + 8);
    parts.tm_hour = 12;

    if (months) {
        parts.tm_mon += count;
    } else {
        parts.tm_mday += count;
    }
    timegm(&parts);
    strftime(date, DATE_LENGTH, months ? "%Y-%m" : "%Y-%m-%d", &parts);
}
