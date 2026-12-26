/*
 * Copyright (C) 2013 Alexey Galakhov <agalakhov@gmail.com>
 *
 * Licensed under the GNU General Public License Version 3
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "capt-status.h"

#include "std.h"
#include "capt_transport.h"
#include "word.h"
#include "capt-command.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static struct capt_status_s status;

static inline char bit(enum capt_flags flag)
{
	return FLAG(&status, flag) ? '1' : '0';
}

#ifdef DEBUG
static void print_status(void)
{
	capt_log( "DEBUG: CAPT: printer status P1=%c P2=%c B=%c B0=%c B1=%c nE=%c\n",
		bit(CAPT_FL_NOTREADY), bit(CAPT_FL_NOPAPER2),
		bit(CAPT_FL_BUTTON_ON),
		bit(CAPT_FL_BUTTON), bit(CAPT_FL_BUTTON1),
		bit(CAPT_FL_nERROR)
	);
	capt_log( "DEBUG: CAPT: pages %u/%u/%u/%u\n",
		status.page_decoding,
		status.page_printing,
		status.page_out,
		status.page_completed
	);
}
#endif

static void decode_status(const uint8_t *s, size_t size)
{
    if (size < 2) capt_fail("short CAPT basic status");
    status.status[0] = WORD(s[0], s[1]);
    if (size >= 6) status.buf_level = s[4];
    if (size < 10) return;
    status.status[1] = WORD(s[8], s[9]);
    if (size < 40) return;
    status.aux = s[CAPT_XSTAT_AUX];
    status.xstat_cnt = s[CAPT_XSTAT_CNT];
    status.xstat_pap = s[CAPT_XSTAT_PAP];
    status.xstat_eng = WORD(s[CAPT_XSTAT_ENG_LO], s[CAPT_XSTAT_ENG_HI]);
    status.status[2] = WORD(s[10], s[11]);
    status.status[3] = WORD(s[12], s[13]);
    status.page_decoding = WORD(s[14], s[15]);
    status.page_printing = WORD(s[16], s[17]);
    status.page_out = WORD(s[18], s[19]);
    status.page_completed = WORD(s[20], s[21]);
    status.page_received = WORD(s[34], s[35]);
    status.status[4] = WORD(s[24], s[25]);
    status.status[5] = WORD(s[30], s[31]);
    status.status[6] = WORD(s[38], s[39]);
}

static void download_status(uint16_t cmd)
{
	uint8_t buf[256] = {0};
	size_t size = sizeof(buf);
	capt_sendrecv(cmd, NULL, 0, buf, &size);
	decode_status(buf, size);
}

void capt_init_status(void)
{
	memset(&status, 0, sizeof(status));
}

const struct capt_status_s *capt_get_status(void)
{
	download_status(CAPT_GET_BASIC_STATUS);
	return &status;
}

const struct capt_status_s *capt_get_xstatus_only(void)
{
	download_status(CAPT_GET_EXTENDED_STATUS);
#ifdef DEBUG
	print_status();
#endif
	if (FLAG(&status, CAPT_FL_NEED_INPUT_STATUS)) {
		capt_sendrecv(CAPT_GET_INPUT_STATUS, NULL, 0, NULL, 0);
	}

	return &status;
}

const struct capt_status_s *capt_get_xstatus(void)
{
	/* Fix 8: GetBasicStatus first, then check byte-2 flags (protocol §2.4):
	 *   CAPT_FL2_XSTATUS_CHANGED (0x01) → call GetExtendedStatus
	 *   CAPT_FL2_NEED_INPUT_STATUS (0x02) → call GetInputStatus */
	download_status(CAPT_GET_BASIC_STATUS);
	if (FLAG(&status, CAPT_FL_XSTATUS_CHANGED))
		capt_get_xstatus_only();
	if (FLAG(&status, CAPT_FL_NEED_INPUT_STATUS))
		capt_sendrecv(CAPT_GET_INPUT_STATUS, NULL, 0, NULL, 0);
	return &status;
}

bool capt_status_is_engine_busy(const struct capt_status_s *st)
{
	if (!st)
		return false;
	return FLAG(st, CAPT_FL_CMD_BUSY) ||
	       FLAG(st, CAPT_FL_PRINTING) ||
	       FLAG(st, CAPT_FL_PROCESSING1) ||
	       ((st->aux & (CAPT_AUX_PRINTER_BUSY | CAPT_AUX_PAPER_DELIVERY)) != 0);
}

bool capt_wait_ready_timeout(unsigned max_ms)
{
	unsigned elapsed = 0;
	unsigned polls = 0;
	while (elapsed < max_ms) {
		const struct capt_status_s *st = capt_get_status();
		if (!FLAG(st, CAPT_FL_CMD_BUSY))
			return true;
		if ((++polls % 30) == 0) {
			capt_log("WARNING: CAPT: wait_ready still busy (Basic=0x%04x, Aux=0x%02x, %u ms)\n",
				st->status[0], st->aux, elapsed);
		}
		usleep(100000);
		elapsed += 100;
	}
	return false;
}

void capt_wait_ready(void)
{
	/* Bounded wait (30 s) so a stuck CMD_BUSY cannot hang the job for 120 s. */
	if (!capt_wait_ready_timeout(30000)) {
		capt_log("WARNING: CAPT: wait_ready timed out after 30 s — checking extended status\n");
		const struct capt_status_s *st = capt_get_xstatus_only();
		if (FLAG(st, CAPT_FL_CMD_BUSY))
			capt_fail("CAPT printer remained busy");
	}
}

void capt_wait_xready(void)
{
	while (FLAG(capt_get_xstatus(), CAPT_FL_CMD_BUSY))
		usleep(100000);
}

void capt_wait_xready_only(void)
{
       while (FLAG(capt_get_xstatus_only(), CAPT_FL_CMD_BUSY))
               usleep(100000);
}
