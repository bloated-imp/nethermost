// PS1 Nightmare Spectres (F4 Nethermost): the PlayStation version turned some
// of DOOM's Demons and Spectres into Nightmare Spectres, drawn subtractively
// (darkening what is behind them) and with twice the health, and placed a few
// more where the PC maps have none. When a level from the PC game loads, the
// Demon or Spectre standing where the PS1 placed one becomes one, on the skills
// it had there, and where nothing stands a new one is spawned
// (p_nightmare_table.h, from the PS1 disc's maps). Not in netgames or demos:
// it changes play.

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "p_local.h"
#include "w_wad.h"
#include "p_nightmare.h"

typedef struct
{
    const char *map;
    int things;		// the PC map's THINGS count: a PWAD map of the same name differs
    short x, y, angle;
    unsigned char skills;	// mapthing options: 1 easy, 2 medium, 4 hard
} psx_nightmare_t;

#include "p_nightmare_table.h"

boolean psxnightmares = true;

static boolean same_map (const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
	if (toupper ((unsigned char) *a) != toupper ((unsigned char) *b))
	    return false;
    return *a == *b;
}

// The Demon or Spectre nearest (x, y), within 48 units, not one already.
static mobj_t *standing_there (fixed_t x, fixed_t y)
{
    thinker_t *th;
    mobj_t *best = NULL;
    fixed_t bestdist = 48*FRACUNIT + 1;

    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
	mobj_t *mo;
	fixed_t dist;
	if (th->function.acp1 != (actionf_p1) P_MobjThinker)
	    continue;
	mo = (mobj_t *) th;
	if ((mo->type != MT_SERGEANT && mo->type != MT_SHADOWS) || (mo->flags & MF_NIGHTMARE) || mo->health <= 0)
	    continue;
	dist = P_AproxDistance (mo->x - x, mo->y - y);
	if (dist < bestdist)
	{
	    bestdist = dist;
	    best = mo;
	}
    }
    return best;
}

void P_PsxNightmares (const char *map, int thingslump)
{
    int i, bit, things, made = 0, added = 0;

    if (!psxnightmares || netgame || demoplayback || demorecording || gamemode == shareware)
	return;
    // The map must be the PC game's own: same name, same things.
    things = W_LumpLength (thingslump) / sizeof (mapthing_t);
    if (gameskill == sk_baby)
	bit = 1;
    else if (gameskill == sk_nightmare)
	bit = 4;
    else
	bit = 1 << (gameskill - 1);

    for (i = 0; i < (int) (sizeof psx_nightmares / sizeof psx_nightmares[0]); i++)
    {
	const psx_nightmare_t *n = &psx_nightmares[i];
	fixed_t x, y;
	mobj_t *mo;

	if (!same_map (n->map, map) || n->things != things || !(n->skills & bit))
	    continue;
	x = n->x << FRACBITS;
	y = n->y << FRACBITS;
	mo = standing_there (x, y);
	if (!mo)
	{
	    mo = P_SpawnMobj (x, y, ONFLOORZ, MT_SHADOWS);
	    mo->angle = ANG45 * (n->angle / 45);
	    mo->spawnpoint.x = n->x;
	    mo->spawnpoint.y = n->y;
	    mo->spawnpoint.angle = n->angle;
	    mo->spawnpoint.type = mobjinfo[MT_SHADOWS].doomednum;
	    mo->spawnpoint.options = n->skills;
	    if (mo->flags & MF_COUNTKILL)
		totalkills++;
	    added++;
	}
	// A Demon and a Spectre differ only by MF_SHADOW: it becomes a Spectre,
	// keeping where it stands, faces and waits.
	mo->type = MT_SHADOWS;
	mo->info = &mobjinfo[MT_SHADOWS];
	mo->flags |= MF_SHADOW | MF_NIGHTMARE;
	mo->health = mobjinfo[MT_SHADOWS].spawnhealth * 2;
	made++;
    }
    if (made)
	printf ("PS1 Nightmare Spectres: %d (%d new)\n", made, added);
}
