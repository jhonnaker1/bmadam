/*
 * core_state.h - adamcore's part of a snapshot (core_state.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_CORE_STATE_H_
#define BMADAM_CORE_STATE_H_

#include "adamcore.h"
#include "snapshot_io.h"

/* Between frames. Loading can't fail: the caller has checked that the snapshot is
   whole and that the machine is built as the one it is of. */
void core_state(struct snapshot_io *io, adamcore *c);
/* The modem's part of it, from version 2 of the snapshots. */
void core_modem_state(struct snapshot_io *io, adamcore *c);

#endif /* BMADAM_CORE_STATE_H_ */
