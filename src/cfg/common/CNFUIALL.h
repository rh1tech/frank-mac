/*
	frank-mac: Mini vMac's compiler configuration for every variant
	(arm-none-eabi on the RP2350's Cortex-M33, and the host build).
	SPDX-License-Identifier: GPL-2.0-only
*/

#include <stdint.h>

#define MayInline inline __attribute__((always_inline))
#define MayNotInline __attribute__((noinline))
#define SmallGlobals 1
#define cIncludeUnused 0
#define UnusedParam(p) (void) p

#define HaveRealui3b 1
#define HaveRealsi3b 1
#define HaveRealui4b 1
#define HaveRealsi4b 1
#define HaveRealui5b 1
#define HaveRealsi5b 1
#define HaveRealui6b 1
#define HaveRealsi6b 1
typedef uint64_t ui6b;
typedef int64_t si6b;
typedef uint64_t ui6r;
typedef int64_t si6r;
#define LIT64(a) a##ULL

typedef uint8_t ui3b;
typedef int8_t si3b;
typedef uint16_t ui4b;
typedef int16_t si4b;
typedef uint32_t ui5b;
typedef int32_t si5b;

typedef ui3b ui3r;
typedef si3b si3r;
typedef ui4b ui4r;
typedef si4b si4r;
typedef ui5b ui5r;
typedef si5b si5r;

#define ui3beqr 1
#define si3beqr 1
#define ui4beqr 1
#define si4beqr 1
#define ui5beqr 1
#define si5beqr 1

/* the M33 loads halfwords and words at any address (not LDRD/LDM) */
#define LittleEndianUnaligned 1
#define HaveMySwapUi5r 1
#define MySwapUi5r(x) __builtin_bswap32(x)
#define my_cond_rare(x) __builtin_expect((x), 0)
#define my_cond_likely(x) __builtin_expect(!!(x), 1)
#define Have_ASR 1

/* frank-mac: the 68k core's most used variables in registers of its own
 * (MINEM68K.c saves them for the rest at Em_Enter and Em_Exit) */
#if defined(__arm__)
#define HaveGlbReg 1
#define r_regs "r4"
#define r_pc_p "r5"
#define r_MaxCyclesToGo "r6"
#define r_pc_pHi "r7"
#endif

/* frank-mac: decode entries cached in SRAM (MINEM68K.c), entries: a power of
 * two (16 bytes each). With the main loop in assembly every machine gains. */
#define FRANK_DECODE_CACHE 2048
