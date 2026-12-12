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

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "geDefs.h"

void support_path(char * out, size_t outSize, const char * name) {
    const char * home = getenv("HOME");
    char         dir[1024];

    snprintf(dir, sizeof(dir), "%s/Library/Application Support/%s", (home != NULL) ? home : ".", GE_APP_NAME);
    mkdir(dir, 0700);
    snprintf(out, outSize, "%s/%s", dir, name);
}
