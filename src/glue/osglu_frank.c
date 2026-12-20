/*
	osglu_frank.c

	frank-mac: Mini vMac's operating system glue for the FRANK boards
	(and the desktop build), compiled once for every machine variant.
	Everything outside the emulated Macintosh is asked of the firmware
	through machost.h.

	Built on the structure of OSGLUNDS.c (Copyright (C) 2012 Lazyone,
	Paul C. Pratt) and OSGLUSDL.c (Copyright (C) 2012 Paul C. Pratt).
	Copyright (C) 2026 Mikhail Matveev <xtreme@rh1.tech>

	You can redistribute this file and/or modify it under the terms
	of version 2 of the GNU General Public License as published by
	the Free Software Foundation.  You should have received a copy
	of the license along with this file; see the file COPYING.
*/

#include "OSGCOMUI.h"
#include "OSGCOMUD.h"

#ifdef WantOSGLUFRK

#include "machost.h"

EXPORTVAR(ui5b, FRANK_SubTicks) /* PROGMAIN.c: sub-ticks emulated */
EXPORTVAR(ui3p, FRANK_PRAM) /* RTCEMDEV.c: the parameter RAM */
EXPORTVAR(ui5r, FRANK_PRAMSize)

#if IncludeVidMem
EXPORTVAR(ui3p, FRANK_VidSram) /* GLOBGLUE.c: the screen's part of VidMem */
#define FRANK_VidSramSize ((((ui5r)vMacScreenHeight * vMacScreenWidth \
	<< vMacScreenDepth) / 8 + 0xFFF) & ~ 0xFFF) /* as GLOBGLUE.c's */
#endif

/* --- some simple utilities --- */

GLOBALOSGLUPROC MyMoveBytes(anyp srcPtr, anyp destPtr, si5b byteCount)
{
	(void) memmove((char *)destPtr, (char *)srcPtr, byteCount);
}

/* --- control mode and internationalization --- */

#define NeedCell2PlainAsciiMap 1

#include "INTLCHAR.h"

#define WantColorTransValid 0

#include "COMOSGLU.h"

#if NonDiskProtect
GLOBALOSGLUPROC WarnMsgUnsupportedDisk(void)
{
	MacMsg("Unsupported disk",
		"The disk image is not one the machine can use.", falseblnr);
}
#endif

LOCALPROC NativeStrFromCStr(char *r, char *s)
{
	ui3b ps[ClStrMaxLength];
	int i;
	int L;

	ClStrFromSubstCStr(&L, ps, s);

	for (i = 0; i < L; ++i) {
		r[i] = Cell2PlainAsciiMap[ps[i]];
	}

	r[L] = 0;
}

LOCALPROC CheckSavedMacMsg(void)
{
	if (nullpr != SavedBriefMsg) {
		char briefMsg0[ClStrMaxLength + 1];
		char longMsg0[ClStrMaxLength + 1];

		NativeStrFromCStr(briefMsg0, SavedBriefMsg);
		NativeStrFromCStr(longMsg0, SavedLongMsg);

		mh_message(briefMsg0, longMsg0);

		SavedBriefMsg = nullpr;
	}
}

/* --- drives --- */

LOCALVAR int Drives[NumDrives]; /* the firmware's handle of each image */

GLOBALOSGLUFUNC tMacErr vSonyTransfer(blnr IsWrite, ui3p Buffer,
	tDrive Drive_No, ui5r Sony_Start, ui5r Sony_Count,
	ui5r *Sony_ActCount)
{
	tMacErr err = mnvm_miscErr;

	if (mh_disk_rw(Drives[Drive_No], IsWrite, Sony_Start, Sony_Count,
		Buffer))
	{
		err = mnvm_noErr;
	} else {
		Sony_Count = 0;
	}

	if (nullpr != Sony_ActCount) {
		*Sony_ActCount = Sony_Count;
	}

	return err;
}

GLOBALOSGLUFUNC tMacErr vSonyGetSize(tDrive Drive_No, ui5r *Sony_Count)
{
	*Sony_Count = mh_disk_size(Drives[Drive_No]);
	return mnvm_noErr;
}

GLOBALOSGLUFUNC tMacErr vSonyEject(tDrive Drive_No)
{
	int h = Drives[Drive_No];

	DiskEjectedNotify(Drive_No);
	Drives[Drive_No] = -1;
	mh_disk_ejected(h);

	return mnvm_noErr;
}

LOCALPROC CheckInsertRequests(void)
{
	tDrive Drive_No;
	int h;
	bool locked;

	while (FirstFreeDisk(&Drive_No) && mh_disk_take_insert(&h, &locked)) {
		Drives[Drive_No] = h;
		DiskInsertNotify(Drive_No, locked);
	}
}

LOCALPROC InitDrives(void)
{
	tDrive i;

	for (i = 0; i < NumDrives; ++i) {
		Drives[i] = -1;
	}
}

/* --- ROM --- */

LOCALFUNC blnr LoadMacRom(void)
{
	static const uint32_t sums[3] = {
#ifdef kRomCheckSum1
		kRomCheckSum1,
#else
		0,
#endif
#ifdef kRomCheckSum2
		kRomCheckSum2,
#else
		0,
#endif
#ifdef kRomCheckSum3
		kRomCheckSum3,
#else
		0,
#endif
	};

	if (! mh_load_rom(ROM, kROM_Size, sums)) {
		return falseblnr;
	}
	ROM_loaded = trueblnr;
	return trueblnr;
}

/* --- video out --- */

LOCALVAR ui3p ShownFb = nullpr;

#if 0 != vMacScreenDepth
LOCALVAR blnr ShownColorMode = falseblnr;
#endif

LOCALPROC ShowScreen(void)
{
#if 0 != vMacScreenDepth
	mh_log("screen: %s", UseColorMode ? "colour" : "1 bit");
#endif
#if 0 != vMacScreenDepth
	if (UseColorMode) {
		mh_display_set(ShownFb, vMacScreenWidth, vMacScreenHeight,
			vMacScreenDepth, vMacScreenByteWidth);
	} else
#endif
	{
		mh_display_set(ShownFb, vMacScreenWidth, vMacScreenHeight,
			0, vMacScreenMonoByteWidth);
	}
}

#if (0 != vMacScreenDepth) && (vMacScreenDepth < 4)
LOCALPROC ShowPalette(void)
{
	mh_display_palette(CLUT_size, CLUT_reds, CLUT_greens, CLUT_blues);
}
#endif

GLOBALOSGLUPROC DoneWithDrawingForTick(void)
{
#if 0 != vMacScreenDepth
	if (ColorMappingChanged) {
		ColorMappingChanged = falseblnr;
		if (ShownColorMode != UseColorMode) {
			ShownColorMode = UseColorMode;
			ShowScreen();
		}
#if vMacScreenDepth < 4
		ShowPalette();
#endif
	}
#endif
	ScreenClearChanges();
}

LOCALFUNC blnr Screen_Init(void)
{
#if IncludeVidMem
	ShownFb = FRANK_VidSram;
#else
	ShownFb = screencomparebuff;
#endif
#if 0 != vMacScreenDepth
	ColorModeWorks = trueblnr;
	/*
		The card starts in the mode the parameter RAM names
		(RTCEMDEV.c: 0x81, colour, up to 8 bits a pixel): the Slot
		Manager builds the screen from it and no SetVidMode comes, so
		left in 1-bit mode the Mac drew 8-bit pixels into a screen
		shown as 1 bit.
	*/
	UseColorMode = (vMacScreenDepth < 4);
	ShownColorMode = UseColorMode;
	ColorMappingChanged = trueblnr; /* the card's colours, at the first tick */
	/* (the first tick also takes the mode a saved parameter RAM names) */
#endif
	ShowScreen();
	return trueblnr;
}

/* --- sound --- */

#if MySoundEnabled
#define kSoundTmpSz 1024
LOCALVAR tbSoundSamp SoundTmp[kSoundTmpSz];

GLOBALOSGLUFUNC tpSoundSamp MySound_BeginWrite(ui4r n, ui4r *actL)
{
	if (n > kSoundTmpSz) {
		n = kSoundTmpSz;
	}
	*actL = n;
	return SoundTmp;
}

GLOBALOSGLUPROC MySound_EndWrite(ui4r actL)
{
	mh_sound_write(SoundTmp, actL);
}
#endif

/* --- input --- */

LOCALPROC CheckInput(void)
{
	mh_event_t e;

	while (mh_event(&e)) {
		switch (e.kind) {
			case MH_EV_KEY:
				Keyboard_UpdateKeyMap(e.key, e.down);
				break;
			case MH_EV_BUTTON:
				MyMouseButtonSet(e.down);
				break;
			case MH_EV_DELTA:
				MyMousePositionSetDelta(e.dx, e.dy);
				break;
			case MH_EV_POS:
				MyMousePositionSet(e.dx, e.dy);
				break;
		}
	}
}

/* --- time, date, location --- */

#define MyInvTimeStep 16626 /* microseconds a tick: 1e6 / 60.14742 */

LOCALVAR ui5b TrueEmulatedTime = 0;
LOCALVAR uint64_t NextTickUs;

LOCALPROC UpdateTrueEmulatedTime(void)
{
	uint64_t now = mh_time_us();

	if (now >= NextTickUs) {
		if (now - NextTickUs > 4 * MyInvTimeStep) {
			/* emulation interrupted (a menu, a slow disk): forget it */
			++TrueEmulatedTime;
			NextTickUs = now + MyInvTimeStep;
		} else {
			do {
				++TrueEmulatedTime;
				NextTickUs += MyInvTimeStep;
			} while (now >= NextTickUs);
		}
	}
}

GLOBALOSGLUFUNC blnr ExtraTimeNotOver(void)
{
	UpdateTrueEmulatedTime();
	return TrueEmulatedTime == OnTrueTime;
}

LOCALFUNC blnr CheckDateTime(void)
{
	ui5b NewMacDateInSeconds = mh_mac_seconds();

	if (CurMacDateInSeconds != NewMacDateInSeconds) {
		CurMacDateInSeconds = NewMacDateInSeconds;
		return trueblnr;
	} else {
		return falseblnr;
	}
}

LOCALFUNC blnr InitLocationDat(void)
{
	CurMacDateInSeconds = mh_mac_seconds();
	NextTickUs = mh_time_us() + MyInvTimeStep;
	return trueblnr;
}

/* --- main program flow --- */

LOCALPROC CheckForSavedTasks(void)
{
	if (MyEvtQNeedRecover) {
		MyEvtQNeedRecover = falseblnr;

		/* attempt cleanup, MyEvtQNeedRecover may get set again */
		MyEvtQTryRecoverFromFull();
	}

	if (mh_ctl.power_off) {
		mh_ctl.power_off = false;
		ForceMacOff = trueblnr;
	}
	if (mh_ctl.reset) {
		mh_ctl.reset = false;
		WantMacReset = trueblnr;
	}
	if (mh_ctl.interrupt) {
		mh_ctl.interrupt = false;
		WantMacInterrupt = trueblnr;
	}
	SpeedValue = (ui3b) mh_ctl.speed;

	CheckSavedMacMsg();
	CheckInsertRequests();
}

GLOBALOSGLUPROC WaitForNextTick(void)
{
#if EmVidCard && (0 != vMacScreenDepth)
	{
		/*
			Before the 68k's first instruction: the card in the mode
			the parameter RAM names (0x48: 0x80 one bit, 0x81 colour),
			saved from an earlier run (RTCEMDEV.c, main.c) or the
			default; the Slot Manager builds the screen from it.
		*/
		static blnr first = trueblnr;

		if (first && (nullpr != FRANK_PRAM)) {
			first = falseblnr;
			UseColorMode = (0x81 == FRANK_PRAM[0x48])
				&& (vMacScreenDepth < 4);
			ColorMappingChanged = trueblnr;
		}
	}
#endif

	for (;;) {
		mh_service();
		CheckInput();
		CheckForSavedTasks();
		if (ForceMacOff) {
			return;
		}
		if (! ExtraTimeNotOver()) {
			break;
		}
	}

	(void) CheckDateTime();

	OnTrueTime = TrueEmulatedTime;
	++mh_stat_ticks;

	/* the parameter RAM to the card when the Mac changed it (5 s apart) */
	if ((nullpr != FRANK_PRAM) && (0 == (mh_stat_ticks % 300))) {
		static ui3b saved[256];
		static blnr have_saved = falseblnr;

		if ((! have_saved) || (0 != memcmp(saved, FRANK_PRAM,
			FRANK_PRAMSize)))
		{
			if (have_saved) {
				mh_pram_save(FRANK_PRAM, FRANK_PRAMSize,
					CurMacDateInSeconds);
			}
			memcpy(saved, FRANK_PRAM, FRANK_PRAMSize);
			have_saved = trueblnr;
		}
	}
	mh_stat_subticks = FRANK_SubTicks;
}

/* --- platform independent code can be thought of as going here --- */

#include "PROGMAIN.h"

LOCALPROC ReserveAllocAll(void)
{
	EmulationReserveAlloc();
}

LOCALFUNC blnr AllocMyMemory(void)
{
	uimr n;

	/*
		The machine's RAM (and a video card's memory and ROM) in one
		block of big memory.
	*/
	ReserveAllocOffset = 0;
	ReserveAllocBigBlock = nullpr;
	ReserveAllocAll();
	n = ReserveAllocOffset;
	ReserveAllocBigBlock = (ui3p)mh_alloc_big(n);
	if (NULL == ReserveAllocBigBlock) {
		mh_message("Out of memory", "The machine's RAM does not fit.");
		return falseblnr;
	}
	ReserveAllocOffset = 0;
	ReserveAllocAll();

	/*
		Fast memory: what the screen is shown from first, then the
		ROM if it fits (the Toolbox runs from it).
	*/
#if IncludeVidMem
	FRANK_VidSram = (ui3p)mh_alloc_fast(FRANK_VidSramSize, 0);
	if (NULL == FRANK_VidSram) {
		mh_message("Out of memory", "The screen does not fit.");
		return falseblnr;
	}
#else
	screencomparebuff = (ui3p)mh_alloc_fast(vMacScreenNumBytes, 0);
	if (NULL == screencomparebuff) {
		mh_message("Out of memory", "The screen does not fit.");
		return falseblnr;
	}
#endif
	ROM = (ui3p)mh_alloc_fast(kROM_Size, 96 * 1024);
	if (NULL == ROM) {
		ROM = (ui3p)mh_alloc_big(kROM_Size);
	}
	if (NULL == ROM) {
		mh_message("Out of memory", "The ROM does not fit.");
		return falseblnr;
	}

	return trueblnr;
}

LOCALFUNC blnr InitOSGLU(void)
{
	InitDrives();
	if (AllocMyMemory())
	if (LoadMacRom())
	if (InitLocationDat())
	if (Screen_Init())
	{
		InitKeyCodes();
#if EnableFSMouseMotion
		HaveMouseMotion = trueblnr;
#endif
#if EnableAutoSlow
		WantNotAutoSlow = trueblnr;
#endif
		return trueblnr;
	}
	return falseblnr;
}

int FRANK_VARIANT_ENTRY(void)
{
	if (InitOSGLU()) {
		ProgramMain();
	}
	CheckSavedMacMsg();
	return 0;
}

#endif /* WantOSGLUFRK */
