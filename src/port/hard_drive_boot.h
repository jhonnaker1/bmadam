/*
 * hard_drive_boot.h - the first sector of a new blank hard drive.
 *
 * AJM Software's hard disk system divides and prepares a drive, but its disks
 * only start it from a drive that has it already: the ADAM's hard drives were
 * sold with it on them. So a new drive starts it from the disk. AJM's disk
 * loads this sector to 0C800H and runs it (when the drive's table, which goes
 * in bytes 3 to 9, says the drive is set up); it finds the program HARDDISK in
 * the disk's directory, loads it to 0100H and starts it. AJM's program then
 * puts its own loader here.
 *
 * This is BMAdam's own code. 0FCF3H is EOS's "read a block" (A the drive, BCDE
 * the block, HL where to), 0FCE7H its way to SmartWriter.
 */

#ifndef HARD_DRIVE_BOOT_H
#define HARD_DRIVE_BOOT_H

static const unsigned char hard_drive_boot[512] = {
	0xc3, 0xd0, 0xc8,         /* JP start */
	[0x0D0] =
	0x31, 0x58, 0xfe,         /* start: LD SP,0FE58H */
	0x21, 0xe1, 0xc8,         /* LD HL,body - move out of the way of AJM's own loader */
	0x11, 0x00, 0xd0,         /* LD DE,0D000H */
	0x01, 0x8a, 0x00,         /* LD BC,size */
	0xed, 0xb0,               /* LDIR */
	0xc3, 0x00, 0xd0,         /* JP 0D000H */
	0x21, 0x7c, 0xd0,         /* LD HL,devices */
	0x7e,                     /* device: LD A,(HL) - the next drive to look at */
	0xb7,                     /* OR A */
	0xca, 0xe7, 0xfc,         /* JP Z,0FCE7H - none has it: SmartWriter */
	0x23,                     /* INC HL */
	0xe5,                     /* PUSH HL */
	0x32, 0x89, 0xd0,         /* LD (drive),A */
	0x01, 0x00, 0x00,         /* LD BC,0 */
	0x11, 0x01, 0x00,         /* LD DE,1 - block 1, the directory */
	0x21, 0x00, 0xd4,         /* LD HL,0D400H */
	0xcd, 0xf3, 0xfc,         /* CALL 0FCF3H - EOS: read a block */
	0x21, 0x00, 0xd4,         /* LD HL,0D400H */
	0x0e, 0x27,               /* LD C,39 - names in a block */
	0xe5,                     /* entry: PUSH HL */
	0x11, 0x81, 0xd0,         /* LD DE,name */
	0x06, 0x08,               /* LD B,8 */
	0x1a,                     /* letter: LD A,(DE) */
	0xbe,                     /* CP (HL) */
	0x20, 0x07,               /* JR NZ,other */
	0x23,                     /* INC HL */
	0x13,                     /* INC DE */
	0x10, 0xf8,               /* DJNZ letter */
	0xe1,                     /* POP HL */
	0x18, 0x0b,               /* JR found */
	0xe1,                     /* other: POP HL */
	0x11, 0x1a, 0x00,         /* LD DE,26 */
	0x19,                     /* ADD HL,DE */
	0x0d,                     /* DEC C */
	0x20, 0xe7,               /* JR NZ,entry */
	0xe1,                     /* POP HL */
	0x18, 0xc9,               /* JR device */
	0x11, 0x0d, 0x00,         /* found: LD DE,13 */
	0x19,                     /* ADD HL,DE */
	0x5e,                     /* LD E,(HL) - its first block */
	0x23,                     /* INC HL */
	0x56,                     /* LD D,(HL) */
	0x23,                     /* INC HL */
	0x23,                     /* INC HL */
	0x23,                     /* INC HL */
	0x46,                     /* LD B,(HL) - and how many */
	0x21, 0x00, 0x01,         /* LD HL,0100H */
	0xc5,                     /* load: PUSH BC */
	0xd5,                     /* PUSH DE */
	0xe5,                     /* PUSH HL */
	0x3a, 0x89, 0xd0,         /* LD A,(drive) */
	0x01, 0x00, 0x00,         /* LD BC,0 */
	0xcd, 0xf3, 0xfc,         /* CALL 0FCF3H */
	0xe1,                     /* POP HL */
	0xd1,                     /* POP DE */
	0xc1,                     /* POP BC */
	0x13,                     /* INC DE */
	0x7c,                     /* LD A,H */
	0xc6, 0x04,               /* ADD A,4 */
	0x67,                     /* LD H,A */
	0x10, 0xea,               /* DJNZ load */
	0x2a, 0x16, 0x01,         /* LD HL,(0116H) - is it a version for this card? */
	0x11, 0x00, 0xc8,         /* LD DE,0C800H */
	0xb7,                     /* OR A */
	0xed, 0x52,               /* SBC HL,DE */
	0xc2, 0xe7, 0xfc,         /* JP NZ,0FCE7H */
	0x2a, 0x19, 0x01,         /* LD HL,(0119H) - where it keeps its own loader, */
	0x01, 0x6f, 0x03,         /* LD BC,036FH - which it takes from 0C800H when */
	0xed, 0xb0,               /* LDIR - it installs itself */
	0x3a, 0x89, 0xd0,         /* LD A,(drive) */
	0x01, 0x00, 0x00,         /* LD BC,0 */
	0x50,                     /* LD D,B */
	0xc3, 0x00, 0x01,         /* JP 0100H */
	0x04, 0x05, 0x08, 0x09, 0x00,/* devices: disk drives 1 and 2, data packs 1 and 2 */
	0x48, 0x41, 0x52, 0x44, 0x44, 0x49, 0x53, 0x4b,/* name: "HARDDISK" */
	0x00,                     /* drive: */
};

#endif
