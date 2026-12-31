/*
 * core_state.c - adamcore's part of a snapshot: the state of the machine it
 * emulates, which it has no functions of its own for.
 *
 * What isn't here: the ROMs and the cartridge, which snapshots.c checks are the
 * same; what the host connects (drives, printer, clock, terminal, a call, its video chip);
 * the picture, which the next frame draws; and the keys, controllers and spinners,
 * which are as they are now. The machine must have been built with the same cards
 * and memory. Sound goes on from its chips' registers, without the last 50 ms that
 * were still to be heard.
 *
 * When adamcore is updated, compare its structs with these (docs/UPDATING.md):
 * snapshot_test.c finds a part that is missing if a program uses it.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "adamcore.h"
#include "boip.h"
#include "machine.h"

#include "core_state.h"

static void z80_state(struct snapshot_io *io, z80 *z)
{
	SNAP(io, z->a); SNAP(io, z->f); SNAP(io, z->b); SNAP(io, z->c);
	SNAP(io, z->d); SNAP(io, z->e); SNAP(io, z->h); SNAP(io, z->l);
	SNAP(io, z->a2); SNAP(io, z->f2); SNAP(io, z->b2); SNAP(io, z->c2);
	SNAP(io, z->d2); SNAP(io, z->e2); SNAP(io, z->h2); SNAP(io, z->l2);
	SNAP(io, z->ix); SNAP(io, z->iy); SNAP(io, z->sp); SNAP(io, z->pc);
	SNAP(io, z->wz);
	SNAP(io, z->i); SNAP(io, z->r);
	SNAP(io, z->iff1); SNAP(io, z->iff2); SNAP(io, z->im);
	SNAP(io, z->q); SNAP(io, z->halted); SNAP(io, z->ei_pending);
	SNAP(io, z->irq_line); SNAP(io, z->irq_vector); SNAP(io, z->nmi_pending);
	SNAP(io, z->cycles);
}

static void tms_state(struct snapshot_io *io, tms9928a *v)
{
	SNAP_BYTES(io, v->vram);
	SNAP_BYTES(io, v->regs);
	SNAP(io, v->status); SNAP(io, v->read_ahead); SNAP(io, v->addr);
	SNAP(io, v->latch); SNAP(io, v->latched); SNAP(io, v->int_line);
}

static void sn_state(struct snapshot_io *io, sn76489 *s)
{
	SNAP_NUMBERS(io, s->period); SNAP_NUMBERS(io, s->counter);
	SNAP_BYTES(io, s->out); SNAP_BYTES(io, s->atten);
	SNAP(io, s->noise_ctrl); SNAP(io, s->lfsr); SNAP(io, s->noise_counter);
	SNAP(io, s->noise_out); SNAP(io, s->latched_reg);
}

static void ay_state(struct snapshot_io *io, ay8910 *a)
{
	SNAP_BYTES(io, a->reg);
	SNAP_NUMBERS(io, a->tone_period); SNAP_NUMBERS(io, a->tone_counter);
	SNAP_BYTES(io, a->tone_out);
	SNAP(io, a->noise_period); SNAP(io, a->noise_counter);
	SNAP(io, a->noise_lfsr); SNAP(io, a->noise_out);
	SNAP(io, a->env_period); SNAP(io, a->env_counter); SNAP(io, a->env_pos);
	SNAP(io, a->env_att); SNAP(io, a->env_alt); SNAP(io, a->env_hold); SNAP(io, a->env_held);
}

/* All but its ROM, and whether it has one. */
static void speech_state(struct snapshot_io *io, sp0256 *s)
{
	SNAP(io, s->pc); SNAP(io, s->stack);
	SNAP(io, s->page); SNAP(io, s->mode); SNAP(io, s->prefix); SNAP(io, s->halted);
	SNAP(io, s->command);
	SNAP(io, s->amp); SNAP(io, s->pitch); SNAP(io, s->amp_step); SNAP(io, s->pitch_step);
	SNAP_BYTES(io, s->b); SNAP_BYTES(io, s->f);
	SNAP(io, s->repeat); SNAP(io, s->left); SNAP(io, s->start); SNAP(io, s->noise);
	SNAP_NUMBERS(io, s->z1); SNAP_NUMBERS(io, s->z2);
}

static void clock_state(struct snapshot_io *io, eveclock *k)
{
	speech_state(io, &k->speech);
	SNAP(io, k->mode); SNAP(io, k->a); SNAP(io, k->b); SNAP(io, k->c);
	SNAP(io, k->h12); SNAP(io, k->wday); SNAP(io, k->wday_digit); SNAP(io, k->setting);
	SNAP_BYTES(io, k->digits);
}

static void serial_state(struct snapshot_io *io, usart2651 *u)
{
	SNAP_BYTES(io, u->mode); SNAP(io, u->command); SNAP(io, u->second_mode);
	SNAP(io, u->held); SNAP(io, u->rx); SNAP(io, u->rx_last);
	SNAP(io, u->tx_end); SNAP(io, u->rx_next);
}

static void ide_state(struct snapshot_io *io, ide *d)
{
	int i;
	for (i = 0; i < 2; i++) {
		SNAP(io, d->unit[i].set_heads);
		SNAP(io, d->unit[i].set_spt);
		/* The drive divides by them. */
		if (io->way == SNAPSHOT_LOAD
		    && (d->unit[i].set_heads == 0 || d->unit[i].set_spt == 0)) {
			d->unit[i].set_heads = d->unit[i].heads;
			d->unit[i].set_spt = d->unit[i].spt;
		}
	}
	SNAP(io, d->error); SNAP(io, d->count); SNAP(io, d->sector);
	SNAP(io, d->cyl_lo); SNAP(io, d->cyl_hi); SNAP(io, d->head);
	SNAP(io, d->status); SNAP(io, d->control);
	SNAP(io, d->in_high); SNAP(io, d->out_high); SNAP(io, d->writing);
	SNAP(io, d->left); SNAP(io, d->pos);
	SNAP_BYTES(io, d->buf);
	if (io->way == SNAPSHOT_LOAD && (d->pos >= sizeof d->buf || d->pos % 2 != 0)) {
		d->pos = sizeof d->buf;
		d->status &= (uint8_t) ~0x08;   /* DRQ: no more of it to come */
	}
}

/* The two sound chips as they are once they have been sent what still waits. */
static void sound_state(struct snapshot_io *io, psg *p, uint64_t cycles)
{
	sn76489 sn = p->sn;
	ay8910 ay = p->ay;
	uint32_t r;
	if (io->way == SNAPSHOT_SAVE)
		for (r = p->qr; r != p->qw; r++) {
			uint32_t i = r & (PSG_QUEUE_LEN - 1);
			if (p->queue[i].target == PSG_TARGET_AY)
				ay_write_reg(&ay, p->queue[i].reg, p->queue[i].val);
			else
				sn_write_reg(&sn, p->queue[i].val);
		}
	sn_state(io, &sn);
	ay_state(io, &ay);
	if (io->way != SNAPSHOT_LOAD)
		return;
	p->sn = sn;
	p->ay = ay;
	p->qr = p->qw;
	/* The renderer goes 50 ms behind the machine, as it keeps itself. */
	psg_publish(p, cycles);
	p->sample_pos = p->emu_pos > p->rate / 20 ? p->emu_pos - p->rate / 20 : 0;
	memset(p->speech, 0, sizeof p->speech);
	p->speech_pos = cycles * SP0256_RATE / ADAM_CPU_CLOCK;
}

/* A call isn't gone back to: the far end has heard what was sent since. The line is
   hung up, and the program finds that there is no carrier. */
void core_modem_state(struct snapshot_io *io, adamcore *c)
{
	adamlink *u = &c->modem;
	if (io->way == SNAPSHOT_LOAD)
		adamlink_reset(u, c->cpu.cycles);
	SNAP(io, u->expect); SNAP(io, u->mode); SNAP(io, u->command);
	SNAP(io, u->rx); SNAP(io, u->rx_last);
	SNAP(io, u->tx_end); SNAP(io, u->rx_next);
	if (io->way == SNAPSHOT_LOAD && u->expect > ADAMLINK_COMMAND)
		u->expect = ADAMLINK_MODE;
}

void core_state(struct snapshot_io *io, adamcore *c)
{
	int load = io->way == SNAPSHOT_LOAD, i;
	int32_t bank = c->xram_bank != NULL ? (int32_t) ((c->xram_bank - c->xram) / 0x10000) : -1;
	int32_t reset = c->pending_reset;

	z80_state(io, &c->cpu);
	tms_state(io, &c->vdp);
	sn_state(io, &c->sn_mirror);
	sound_state(io, &c->snd, c->cpu.cycles);
	clock_state(io, &c->clock);
	speech_state(io, &c->synth);
	ide_state(io, &c->hd);
	for (i = 0; i < 4; i++)
		serial_state(io, &c->serial[i]);

	SNAP_BYTES(io, c->ram);
	snapshot_bytes(io, c->xram, (uint32_t) c->xram_banks * 0x10000);
	SNAP(io, bank);
	SNAP(io, c->sgm_ram_en); SNAP(io, c->sgm_bios_off);
	SNAP(io, c->ay_addr); SNAP_BYTES(io, c->ay_regs);
	SNAP(io, c->mem_ctrl); SNAP(io, c->net_ctrl); SNAP(io, c->game_mode);
	SNAP(io, c->joy_mode); SNAP(io, c->video_int);
	SNAP(io, reset);

	for (i = 0; i < 2; i++) {
		SNAP(io, c->spin[i].todo); SNAP(io, c->spin[i].up); SNAP(io, c->spin[i].low);
		SNAP(io, c->spin[i].taken); SNAP(io, c->spin[i].age);
	}
	SNAP(io, c->an.pcb_addr); SNAP(io, c->an.active);
	SNAP_BYTES(io, c->an.blk_staged);
	SNAP_NUMBERS(io, c->an.blk_block);

	if (!load)
		return;
	c->xram_bank = bank >= 0 && bank < c->xram_banks ? c->xram + bank * 0x10000L : NULL;
	c->pending_reset = reset;
	c->ay_addr &= AY_NREG - 1;
	/* Whatever was typed or turned meanwhile isn't for this program. */
	c->keyq_r = c->keyq_w;
	for (i = 0; i < 2; i++)
		c->spin[i].seen = c->spin[i].turned;
	/* An answer FujiNet still owes would go in the wrong program's memory. What
	   this one had asked for, it is asked again. */
	if (c->an.link != NULL)
		boip_bus_reset(c->an.link);
}
