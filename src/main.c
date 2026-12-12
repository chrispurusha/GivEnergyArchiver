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

#include "synthlibDefs.h"
#include "synthlibVersion.h"
#include "geDefs.h"
#include "graphics.h"
#include "misc.h"
#include "prefs.h"
#include "worker.h"

int main(int argc, char ** argv) {
    char archivePath[1024];

    (void)argc;
    (void)argv;

    SYNTHLIB_APP_INIT();
    prefs_init(GE_APP_NAME);
    init_graphics();
    setup_main_menu();
    support_path(archivePath, sizeof(archivePath), GE_ARCHIVE_FILE);

    if (!worker_start(archivePath, wake_graphics)) {
        exit(EXIT_FAILURE);
    }
    do_graphics_loop();
    worker_quit();
    clean_up_graphics();
    exit(EXIT_SUCCESS);
}
