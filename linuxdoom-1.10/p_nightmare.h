// PS1 Nightmare Spectres (p_nightmare.c).
#ifndef __P_NIGHTMARE__
#define __P_NIGHTMARE__

#include "doomtype.h"

// F4 Nethermost, PS1 Nightmare Spectres; the platform sets it from its settings.
extern boolean psxnightmares;

// After a level's things spawn: the PS1's Nightmare Spectres on it.
void P_PsxNightmares (const char *map, int thingslump);

#endif
