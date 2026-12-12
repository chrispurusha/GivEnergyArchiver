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

#ifndef __REPORT_H__
#define __REPORT_H__

typedef void (*tReportSink)(const char * line);

// Where progress lines go: stdout by default, the window's log in the application.
void report_set_sink(tReportSink sink);
void report(const char * format, ...) __attribute__((format(printf, 1, 2)));

#endif // __REPORT_H__
