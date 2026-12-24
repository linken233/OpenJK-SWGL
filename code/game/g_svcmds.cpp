/*
===========================================================================
Copyright (C) 1999 - 2005, Id Software, Inc.
Copyright (C) 2000 - 2013, Raven Software, Inc.
Copyright (C) 2001 - 2013, Activision, Inc.
Copyright (C) 2013 - 2015, OpenJK contributors

This file is part of the OpenJK source code.

OpenJK is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as
published by the Free Software Foundation.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, see <http://www.gnu.org/licenses/>.
===========================================================================
*/

#include "../cgame/cg_local.h"
#include "Q3_Interface.h"

#include "g_local.h"
#include "wp_saber.h"
#include "g_functions.h"
#include "g_characterRandom.h"

extern void G_NextTestAxes( void );
extern void G_ChangePlayerModel( gentity_t *ent, const char *newModel );
extern void G_InitPlayerFromCvars( gentity_t *ent );
extern void Q3_SetViewEntity(int entID, const char *name);
extern qboolean G_ClearViewEntity( gentity_t *ent );
extern void G_Knockdown( gentity_t *self, gentity_t *attacker, const vec3_t pushDir, float strength, qboolean breakSaberLock );


extern void WP_SetSaber( gentity_t *ent, int saberNum, const char *saberName );
extern void WP_RemoveSaber( gentity_t *ent, int saberNum );
extern lightningColor_t TranslateLightningColor( const char *name );
extern qboolean WP_SaberBladeUseSecondBladeStyle( saberInfo_t *saber, int bladeNum );
extern qboolean WP_UseFirstValidSaberStyle( gentity_t *ent, int *saberAnimLevel );

extern void G_SetWeapon( gentity_t *self, int wp );
extern stringID_table_t WPTable[];

extern void SP_NPC_spawner(gentity_t *self);
extern void Inquisitor_Spin(gentity_t* ent, qboolean increment = qtrue);
extern void Inquisitor_Stop(gentity_t* ent, qboolean running = qfalse);

extern cvar_t	*g_char_model;
extern cvar_t	*g_char_skin_head;
extern cvar_t	*g_char_skin_torso;
extern cvar_t	*g_char_skin_legs;
extern cvar_t	*g_char_color_red;
extern cvar_t	*g_char_color_green;
extern cvar_t	*g_char_color_blue;
extern cvar_t	*g_npc_color_red;
extern cvar_t	*g_npc_color_green;
extern cvar_t	*g_npc_color_blue;
extern cvar_t	*g_saber;
extern cvar_t	*g_saber2;
extern cvar_t	*g_saber3;
extern cvar_t	*g_saber4;
extern cvar_t	*g_saber_color;
extern cvar_t	*g_saber2_color;
extern cvar_t	*g_saber3_color;
extern cvar_t	*g_saber4_color;
extern cvar_t	*g_NPChead;
extern cvar_t	*g_NPCtorso;
extern cvar_t	*g_NPClegs;

// NPC attributes
extern cvar_t *g_NPCtype;
extern cvar_t *g_NPCteam;
extern cvar_t *g_NPCweapon;
extern cvar_t *g_NPCsaber;
extern cvar_t *g_NPCsabercolor;
extern cvar_t *g_NPCLightningColor;
extern cvar_t *g_NPCsabertwo;
extern cvar_t *g_NPCsabertwocolor;
extern cvar_t *g_NPCsaberthree;
extern cvar_t *g_NPCsaberthreecolor;
extern cvar_t *g_NPCsaberfour;
extern cvar_t *g_NPCsaberfourcolor;
extern cvar_t *g_NPChealth;
extern cvar_t *g_NPCspawnscript;
extern cvar_t *g_NPCmoveset;
extern char g_spawnAnimOverride[MAX_QPATH];
extern cvar_t *g_NPCfleescript;
extern cvar_t* g_NPCdeathscript;
extern cvar_t* g_NPCmodel;
extern cvar_t* g_NPCtargetname;

extern cvar_t* g_npc_jump_level;
extern cvar_t* g_npc_push_level;
extern cvar_t* g_npc_pull_level;
extern cvar_t* g_npc_speed_level;
extern cvar_t* g_npc_seeing_level;

extern cvar_t* g_npc_absorb_level;
extern cvar_t* g_npc_heal_level;
extern cvar_t* g_npc_protect_level;
extern cvar_t* g_npc_telepathy_level;
extern cvar_t* g_npc_stasis_level;
extern cvar_t* g_npc_grasp_level;
extern cvar_t* g_npc_blast_level;

extern cvar_t* g_npc_grip_level;
extern cvar_t* g_npc_lightning_level;
extern cvar_t* g_npc_drain_level;
extern cvar_t* g_npc_rage_level;
extern cvar_t* g_npc_destruction_level;
extern cvar_t* g_npc_fear_level;
extern cvar_t* g_npc_strike_level;

extern cvar_t* g_npc_saber_attack_level;
extern cvar_t* g_npc_saber_defend_level;
extern cvar_t* g_npc_saber_throw_level;

extern cvar_t* g_npc_saber_styles;
/*
===================
Svcmd_EntityList_f
===================
*/
void	Svcmd_EntityList_f (void) {
	int			e;
	gentity_t		*check;

	check = g_entities;
	for (e = 0; e < globals.num_entities ; e++, check++) {
		if ( !check->inuse ) {
			continue;
		}
		gi.Printf("%3i:", e);
		switch ( check->s.eType ) {
		case ET_GENERAL:
			gi.Printf( "ET_GENERAL          " );
			break;
		case ET_PLAYER:
			gi.Printf( "ET_PLAYER           " );
			break;
		case ET_ITEM:
			gi.Printf( "ET_ITEM             " );
			break;
		case ET_MISSILE:
			gi.Printf( "ET_MISSILE          " );
			break;
		case ET_MOVER:
			gi.Printf( "ET_MOVER            " );
			break;
		case ET_BEAM:
			gi.Printf( "ET_BEAM             " );
			break;
		case ET_PORTAL:
			gi.Printf( "ET_PORTAL           " );
			break;
		case ET_SPEAKER:
			gi.Printf( "ET_SPEAKER          " );
			break;
		case ET_PUSH_TRIGGER:
			gi.Printf( "ET_PUSH_TRIGGER     " );
			break;
		case ET_TELEPORT_TRIGGER:
			gi.Printf( "ET_TELEPORT_TRIGGER " );
			break;
		case ET_INVISIBLE:
			gi.Printf( "ET_INVISIBLE        " );
			break;
		case ET_THINKER:
			gi.Printf( "ET_THINKER          " );
			break;
		case ET_CLOUD:
			gi.Printf( "ET_CLOUD            " );
			break;
		case ET_TERRAIN:
			gi.Printf( "ET_TERRAIN          " );
			break;
		default:
			gi.Printf( "%-3i                ", check->s.eType );
			break;
		}

		if ( check->classname ) {
			gi.Printf("%s", check->classname);
		}
		gi.Printf("\n");
	}
}

//---------------------------
extern void G_StopCinematicSkip( void );
extern void G_StartCinematicSkip( void );
extern void ExitEmplacedWeapon( gentity_t *ent );
static void Svcmd_ExitView_f( void )
{
extern cvar_t	*g_skippingcin;
	static int exitViewDebounce = 0;
	if ( exitViewDebounce > level.time )
	{
		return;
	}
	exitViewDebounce = level.time + 500;
	if ( in_camera )
	{//see if we need to exit an in-game cinematic
		if ( g_skippingcin->integer )	// already doing cinematic skip?
		{// yes...   so stop skipping...
			G_StopCinematicSkip();
		}
		else
		{// no... so start skipping...
			G_StartCinematicSkip();
		}
	}
	else if ( !G_ClearViewEntity( player ) )
	{//didn't exit control of a droid or turret
		//okay, now try exiting emplaced guns or AT-ST's
		if ( player->s.eFlags & EF_LOCKED_TO_WEAPON )
		{//get out of emplaced gun
			ExitEmplacedWeapon( player );
		}
		else if ( player->client && player->client->NPC_class == CLASS_ATST )
		{//a player trying to get out of his ATST
			GEntity_UseFunc( player->activator, player, player );
		}
	}
}

gentity_t *G_GetSelfForPlayerCmd( void )
{
	if ( g_entities[0].client->ps.viewEntity > 0
		&& g_entities[0].client->ps.viewEntity < ENTITYNUM_WORLD
		&& g_entities[g_entities[0].client->ps.viewEntity].client
		&& g_entities[g_entities[0].client->ps.viewEntity].s.weapon == WP_SABER )
	{//you're controlling another NPC
		return (&g_entities[g_entities[0].client->ps.viewEntity]);
	}
	else
	{
		return (&g_entities[0]);
	}
}

static void Svcmd_Saber_f()
{
	const char *saber = gi.argv(1);
	const char *saber2 = gi.argv(2);
	const char *saber3 = gi.argv(3);
	const char *saber4 = gi.argv(4);
	char name[MAX_CVAR_VALUE_STRING] = {0};

	if (gi.Cvar_VariableIntegerValue("ui_npc_saber"))
		return;

	if ( gi.argc() < 2 )
	{
		gi.Printf( "Usage: saber <saber1> [saber2] [saber3] [saber4]\n" );
		gi.Cvar_VariableStringBuffer( "g_saber", name, sizeof(name) );
		gi.Printf("g_saber is set to %s\n", name);
		gi.Cvar_VariableStringBuffer( "g_saber2", name, sizeof(name) );
		if ( name[0] )
			gi.Printf("g_saber2 is set to %s\n", name);
		gi.Cvar_VariableStringBuffer( "g_saber3", name, sizeof(name) );
		if ( name[0] )
			gi.Printf("g_saber3 is set to %s\n", name);
		gi.Cvar_VariableStringBuffer( "g_saber4", name, sizeof(name) );
		if ( name[0] )
			gi.Printf("g_saber4 is set to %s\n", name);
		return;
	}

	if ( !g_entities[0].client || !saber || !saber[0] )
	{
		return;
	}

	gi.cvar_set( "g_saber", saber );
	WP_SetSaber( &g_entities[0], 0, saber );
	if ( saber2 && saber2[0] && !(g_entities[0].client->ps.saber[0].saberFlags&SFL_TWO_HANDED) )
	{//want to use a second saber and first one is not twoHanded
		gi.cvar_set( "g_saber2", saber2 );
		WP_SetSaber( &g_entities[0], 1, saber2 );
	}
	else
	{
		gi.cvar_set( "g_saber2", "" );
		WP_RemoveSaber( &g_entities[0], 1 );
	}

	if (WP_EntityHasGrievousSaberTags(&g_entities[0]))
	{
		const char *extraSabers[MAX_SABERS] = { saber3, saber4 };
		const char *cvarNames[MAX_SABERS] = { "g_saber3", "g_saber4" };
		for (int i = 0; i < MAX_SABERS; i++)
		{
			if (extraSabers[i] && extraSabers[i][0])
			{
				if (!WP_EntityHasGrievousSaberSurface(&g_entities[0], i))
				{
					const char* missingSurface = i == 0 ? "r_hand2b" : "l_hand2b";
					gi.Printf("Cannot apply saber %d: required surface '%s' is missing from the jedi_gri model.\n", i + 3, missingSurface);
					gi.cvar_set(cvarNames[i], "");
					WP_RemoveSaber(&g_entities[0], MAX_SABERS + i);
					continue;
				}
				gi.cvar_set(cvarNames[i], extraSabers[i]);
				WP_SetSaber(&g_entities[0], MAX_SABERS + i, extraSabers[i]);
			}
			else
			{
				gi.cvar_set(cvarNames[i], "");
				WP_RemoveSaber(&g_entities[0], MAX_SABERS + i);
			}
		}
	}
	else if ((saber3 && saber3[0]) || (saber4 && saber4[0]))
	{
		gi.Printf("Third and fourth sabers require the jedi_gri model, both extra hand tags, and their matching r_hand2b/l_hand2b surfaces.\n");
	}
}

static void Svcmd_SaberBlade_f()
{
	if ( gi.argc() < 2 )
	{
		gi.Printf( "USAGE: saberblade <sabernum> <bladenum> [0 = off, 1 = on, no arg = toggle]\n" );
		return;
	}
	if ( &g_entities[0] == NULL || g_entities[0].client == NULL )
	{
		return;
	}
	int sabernum = atoi(gi.argv(1)) - 1;
	if ( sabernum < 0 || sabernum > 1 )
	{
		return;
	}
	if ( sabernum > 0 && !g_entities[0].client->ps.dualSabers )
	{
		return;
	}
	//FIXME: what if don't even have a single saber at all?
	int bladenum = atoi(gi.argv(2)) - 1;
	if ( bladenum < 0 || bladenum >= g_entities[0].client->ps.saber[sabernum].numBlades )
	{
		return;
	}
	qboolean turnOn;
	if ( gi.argc() > 2 )
	{//explicit
		turnOn = (qboolean)(atoi(gi.argv(3))!=0);
	}
	else
	{//toggle
		turnOn = (qboolean)!g_entities[0].client->ps.saber[sabernum].blade[bladenum].active;
	}

	g_entities[0].client->ps.SaberBladeActivate( sabernum, bladenum, turnOn );
}

static void Svcmd_LightningColor_f()
{//FIXME: just list the colors, each additional listing sets that blade
	char* color = gi.argv(1);
	if (gi.argc() < 2)
	{
		gi.Printf("Usage:  lightningColor <color>\n");
		gi.Printf("valid colors:  red, orange, yellow, green, blue, purple, white, and black\n");

		return;
	}

	gentity_t* self = G_GetSelfForPlayerCmd();

	self->forceLightningColor = TranslateLightningColor(color);
}

static void Svcmd_SaberColor_f()
{//FIXME: just list the colors, each additional listing sets that blade
	int saberNum = atoi(gi.argv(1));
	const char *color[MAX_BLADES];
	int bladeNum;

	for ( bladeNum = 0; bladeNum < MAX_BLADES; bladeNum++ )
	{
		color[bladeNum] = gi.argv(2+bladeNum);
	}

	if ( saberNum < 1 || saberNum > 4 || gi.argc() < 3 )
	{
		gi.Printf( "Usage:  saberColor <saberNum> <blade1 color> [blade2 color] ... [blade8 color]\n" );
		gi.Printf( "valid saberNums:  1 through 4 (3 and 4 require jedi_gri with both extra hand tags)\n" );
		gi.Printf( "valid colors: red, orange, yellow, green, blue, purple, white, xRRGGBB, black, and darksaber\n" );
		gi.Printf( "Prefix a default or RGB color with unstable_ or black_ to select its core.\n" );

		return;
	}
	saberNum--;

	gentity_t *self = G_GetSelfForPlayerCmd();
	if (!self || !self->client)
	{
		return;
	}
	if (saberNum >= MAX_SABERS && !WP_EntityHasGrievousSaberTags(self))
	{
		gi.Printf("Third and fourth saber colors are only available on the jedi_gri model with both extra hand tags.\n");
		return;
	}

	for ( bladeNum = 0; bladeNum < MAX_BLADES && color[bladeNum] && color[bladeNum][0]; bladeNum++ )
	{
		saber_colors_t parsed;
		if ( Q_HasSaberCorePrefix( color[bladeNum] ) && !Q_ParseNamedSaberColor( color[bladeNum], &parsed ) )
		{
			gi.Printf( "Invalid saber color '%s': use unstable_ or black_ followed by a default color, white, or xRRGGBB.\n", color[bladeNum] );
			return;
		}
	}
	for ( bladeNum = 0; bladeNum < MAX_BLADES && color[bladeNum] && color[bladeNum][0]; bladeNum++ )
		WP_SaberSetColor(self, saberNum, bladeNum, color[bladeNum]);

	if ( self->s.number == 0 )
	{
		const char *const cvars[] = { "g_saber_color", "g_saber2_color", "g_saber3_color", "g_saber4_color" };
		gi.cvar_set( cvars[saberNum], color[0] );
	}
}

static void Svcmd_SaberCore_f()
{
	if ( gi.argc() != 3 || strlen( gi.argv(1) ) != 1 || gi.argv(1)[0] < '1' || gi.argv(1)[0] > '4' )
	{
		gi.Printf( "Usage: saberCore <saberNum 1-4> <default|normal|unstable|black>\n" );
		return;
	}

	const int saberNum = gi.argv(1)[0] - '1';
	const char *option = gi.argv(2);
	saber_core_t core;
	if ( !Q_ParseSaberCore( option, &core ) )
	{
		gi.Printf( "Invalid saber core '%s'; choose default, normal, unstable, or black.\n", option );
		return;
	}

	gentity_t *self = G_GetSelfForPlayerCmd();
	saberInfo_t *saber = WP_GetSaberInfo( self, saberNum );
	if ( !saber || !saber->name || !saber->name[0] || saber->numBlades < 1 )
	{
		gi.Printf( "Saber %d is not available.\n", saberNum + 1 );
		return;
	}
	for ( int i = 0; i < saber->numBlades; ++i )
	{
		const saber_colors_t base = Q_SaberBaseColor( saber->blade[i].color );
		if ( (base < SABER_RED || base > SABER_PURPLE) && base < SABER_RGB )
		{
			gi.Printf( "saberCore supports standard and RGB colors; blade %d uses another color.\n", i + 1 );
			return;
		}
	}
	for ( int i = 0; i < saber->numBlades; ++i )
		saber->blade[i].color = Q_SaberColorWithCore( saber->blade[i].color, core );

	if ( self->s.number == 0 )
	{
		const char *const cvars[] = { "g_saber_color", "g_saber2_color", "g_saber3_color", "g_saber4_color" };
		char colorName[SABER_COLOR_STRING_SIZE];
		if ( Q_FormatSaberColor( saber->blade[0].color, colorName, sizeof(colorName) ) )
			gi.cvar_set( cvars[saberNum], colorName );
		else
			gi.Printf( "Could not save saber %d color.\n", saberNum + 1 );
	}
}

struct SetForceCmd {
	const char *desc;
	const char *cmdname;
	const int maxlevel;
};

SetForceCmd SetForceTable[NUM_FORCE_POWERS] = {
	{ "forceHeal",			"setForceHeal",			FORCE_LEVEL_3			},
	{ "forceJump",			"setForceJump",			FORCE_LEVEL_3			},
	{ "forceSpeed",			"setForceSpeed",		FORCE_LEVEL_3			},
	{ "forcePush",			"setForcePush",			FORCE_LEVEL_3			},
	{ "forcePull",			"setForcePull",			FORCE_LEVEL_3			},
	{ "forceMindTrick",		"setForceMindTrick",	FORCE_LEVEL_4			},
	{ "forceGrip",			"setForceGrip",			FORCE_LEVEL_3			},
	{ "forceLightning",		"setForceLightning",	FORCE_LEVEL_3			},
	{ "saberThrow",			"setSaberThrow",		FORCE_LEVEL_4			},
	{ "saberDefense",		"setSaberDefense",		FORCE_LEVEL_3			},
	{ "saberOffense",		"setSaberOffense",		SS_NUM_SABER_STYLES-1	},
	{ "forceRage",			"setForceRage",			FORCE_LEVEL_3			},
	{ "forceProtect",		"setForceProtect",		FORCE_LEVEL_3			},
	{ "forceAbsorb",		"setForceAbsorb",		FORCE_LEVEL_3			},
	{ "forceDrain",			"setForceDrain",		FORCE_LEVEL_3			},
	{ "forceSight",			"setForceSight",		FORCE_LEVEL_3			},
	{ "forceStasis",		"setForceStasis",		FORCE_LEVEL_3			},
	{ "forceBlast",			"setForceBlast",		FORCE_LEVEL_3			},
	{ "forceGrasp",			"setForceGrasp",		FORCE_LEVEL_3			},
	{ "forceDestruction",	"setForceDestruction",	FORCE_LEVEL_3			},
	{ "forceFear",			"setForceFear",			FORCE_LEVEL_3			},
	{ "forceLightningStrike","setForceLightningStrike",	FORCE_LEVEL_3			},
};

static void Svcmd_ForceSetLevel_f( int forcePower )
{
	if ( !&g_entities[0] || !g_entities[0].client )
	{
		return;
	}
	const char *newVal = gi.argv(1);
	if ( !VALIDSTRING( newVal ) )
	{
		gi.Printf( "Current %s level is %d\n", SetForceTable[forcePower].desc, g_entities[0].client->ps.forcePowerLevel[forcePower] );
		gi.Printf( "Usage:  %s <level> (0 - %i)\n", SetForceTable[forcePower].cmdname, SetForceTable[forcePower].maxlevel );
		return;
	}
	int val = atoi(newVal);
	if ( val > FORCE_LEVEL_0 )
	{
		g_entities[0].client->ps.forcePowersKnown |= ( 1 << forcePower );
	}
	else
	{
		g_entities[0].client->ps.forcePowersKnown &= ~( 1 << forcePower );
	}
	g_entities[0].client->ps.forcePowerLevel[forcePower] = val;
	if ( g_entities[0].client->ps.forcePowerLevel[forcePower] < FORCE_LEVEL_0 )
	{
		g_entities[0].client->ps.forcePowerLevel[forcePower] = FORCE_LEVEL_0;
	}
	else if ( g_entities[0].client->ps.forcePowerLevel[forcePower] > SetForceTable[forcePower].maxlevel )
	{
		g_entities[0].client->ps.forcePowerLevel[forcePower] = SetForceTable[forcePower].maxlevel;
	}
}

qboolean G_ReleaseEntity( gentity_t *grabber )
{
	if ( grabber && grabber->client && grabber->client->ps.heldClient < ENTITYNUM_WORLD )
	{
		gentity_t *heldClient = &g_entities[grabber->client->ps.heldClient];
		grabber->client->ps.heldClient = ENTITYNUM_NONE;
		if ( heldClient && heldClient->client )
		{
			heldClient->client->ps.heldByClient = ENTITYNUM_NONE;

			heldClient->owner = NULL;
		}
		return qtrue;
	}
	return qfalse;
}

void G_GrabEntity( gentity_t *grabber, const char *target )
{
	if ( !grabber || !grabber->client )
	{
		return;
	}
	gentity_t	*heldClient = G_Find( NULL, FOFS(targetname), (char *)target );
	if ( heldClient && heldClient->client && heldClient != grabber )//don't grab yourself, it's not polite
	{//found him
		grabber->client->ps.heldClient = heldClient->s.number;
		heldClient->client->ps.heldByClient = grabber->s.number;

		heldClient->owner = grabber;
	}
}

static void Svcmd_ICARUS_f( void )
{
	Quake3Game()->Svcmd();
}

template <int32_t power>
static void Svcmd_ForceSetLevel_f(void)
{
	Svcmd_ForceSetLevel_f(power);
}

static void Svcmd_SetForceAll_f(void)
{
	for ( int i = FP_HEAL; i < NUM_FORCE_POWERS; i++ )
	{
		Svcmd_ForceSetLevel_f( i );
	}

	if( gi.argc() > 1 )
	{
		for ( int i = SS_NONE+1; i < SS_NUM_SABER_STYLES; i++ )
		{
			g_entities[0].client->ps.saberStylesKnown |= (1<<i);
		}
	}
}

static void Svcmd_SetSaberAll_f(void)
{
	Svcmd_ForceSetLevel_f( FP_SABERTHROW );
	Svcmd_ForceSetLevel_f( FP_SABER_DEFENSE );
	Svcmd_ForceSetLevel_f( FP_SABER_OFFENSE );
	for ( int i = SS_NONE+1; i < SS_NUM_SABER_STYLES; i++ )
	{
		g_entities[0].client->ps.saberStylesKnown |= (1<<i);
	}
}

static void Svcmd_RunScript_f(void)
{
	const char *cmd2 = gi.argv(1);

	if ( cmd2 && cmd2[0] )
	{
		const char *cmd3 = gi.argv(2);
		if ( cmd3 && cmd3[0] )
		{
			gentity_t *found = NULL;
			if ( (found = G_Find(NULL, FOFS(targetname), cmd2 ) ) != NULL )
			{
				Quake3Game()->RunScript( found, cmd3 );
			}
			else
			{
				//can't find cmd2
				gi.Printf( S_COLOR_RED "runscript: can't find targetname %s\n", cmd2 );
			}
		}
		else
		{
			Quake3Game()->RunScript( &g_entities[0], cmd2 );
		}
	}
	else
	{
		gi.Printf( S_COLOR_RED "usage: runscript <ent targetname> scriptname\n" );
	}
}

static void Svcmd_PlayerTeam_f(void)
{
	const char *cmd2 = gi.argv(1);

	if ( !*cmd2 || !cmd2[0] )
	{
		gi.Printf( S_COLOR_RED "'playerteam' - change player team, requires a team name!\n" );
		gi.Printf( S_COLOR_RED "Current team is: %s\n", GetStringForID( TeamTable, g_entities[0].client->playerTeam ) );
		gi.Printf( S_COLOR_RED "Valid team names are:\n");
		for ( int n = (TEAM_FREE + 1); n < TEAM_NUM_TEAMS; n++ )
		{
			gi.Printf( S_COLOR_RED "%s\n", GetStringForID( TeamTable, n ) );
		}
	}
	else
	{
		team_t	team;

		team = (team_t)GetIDForString( TeamTable, cmd2 );
		if ( team == (team_t)-1 )
		{
			gi.Printf( S_COLOR_RED "'playerteam' unrecognized team name %s!\n", cmd2 );
			gi.Printf( S_COLOR_RED "Current team is: %s\n", GetStringForID( TeamTable, g_entities[0].client->playerTeam ) );
			gi.Printf( S_COLOR_RED "Valid team names are:\n");
			for ( int n = TEAM_FREE; n < TEAM_NUM_TEAMS; n++ )
			{
				gi.Printf( S_COLOR_RED "%s\n", GetStringForID( TeamTable, n ) );
			}
		}
		else
		{
			g_entities[0].client->playerTeam = team;
			//FIXME: convert Imperial, Malon, Hirogen and Klingon to Scavenger?
		}
	}
}

static void Svcmd_Control_f(void)
{
	const char	*cmd2 = gi.argv(1);
	if ( !*cmd2 || !cmd2[0] )
	{
		if ( !G_ClearViewEntity( &g_entities[0] ) )
		{
			gi.Printf( S_COLOR_RED "control <NPC_targetname>\n", cmd2 );
		}
	}
	else
	{
		Q3_SetViewEntity( 0, cmd2 );
	}
}

static void Svcmd_Grab_f(void)
{
	const char	*cmd2 = gi.argv(1);
	if ( !*cmd2 || !cmd2[0] )
	{
		if ( !G_ReleaseEntity( &g_entities[0] ) )
		{
			gi.Printf( S_COLOR_RED "grab <NPC_targetname>\n", cmd2 );
		}
	}
	else
	{
		G_GrabEntity( &g_entities[0], cmd2 );
	}
}

static void Svcmd_Knockdown_f(void)
{
	G_Knockdown( &g_entities[0], &g_entities[0], vec3_origin, 300, qtrue );
}

static void Svcmd_PlayerModel_f(void)
{
	if ( gi.argc() == 1 )
	{
		gi.Printf( S_COLOR_RED "USAGE: playerModel <NPC Name>\n       playerModel <g2model> <skinhead> <skintorso> <skinlower>\n       playerModel player (builds player from customized menu settings)" S_COLOR_WHITE "\n" );
		gi.Printf( "playerModel = %s ", va("%s %s %s %s\n", g_char_model->string, g_char_skin_head->string, g_char_skin_torso->string, g_char_skin_legs->string ) );
	}
	else if ( gi.argc() == 2 )
	{
		G_ChangePlayerModel( &g_entities[0], gi.argv(1) );
	}
	else if (  gi.argc() == 5 )
	{
		//instead of setting it directly via a command, we now store it in cvars
		//G_ChangePlayerModel( &g_entities[0], va("%s|%s|%s|%s", gi.argv(1), gi.argv(2), gi.argv(3), gi.argv(4)) );
		gi.cvar_set("g_char_model", gi.argv(1) );
		gi.cvar_set("g_char_skin_head", gi.argv(2) );
		gi.cvar_set("g_char_skin_torso", gi.argv(3) );
		gi.cvar_set("g_char_skin_legs", gi.argv(4) );
		G_InitPlayerFromCvars( &g_entities[0] );
	}
}

extern qboolean NPC_ParseParms(const char *NPCName, gentity_t *NPC);
extern void NPC_PrecacheByClassName(const char*);
static void Svcmd_Spawn_f(void)
{
	gentity_t		*NPCspawner = G_Spawn();

	vec3_t			forward, end;
	trace_t			trace;


	if (!NPCspawner)
	{
		gi.Printf(S_COLOR_RED"NPC_Spawn Error: Out of entities!\n");
		return;
	}

	NPCspawner->e_ThinkFunc = thinkF_G_FreeEntity;
	NPCspawner->nextthink = level.time + FRAMETIME;



	//Spawn it at spot of first player
	//FIXME: will gib them!
	AngleVectors(g_entities[0].client->ps.viewangles, forward, NULL, NULL);
	VectorNormalize(forward);
	VectorMA(g_entities[0].currentOrigin, 64, forward, end);
	gi.trace(&trace, g_entities[0].currentOrigin, NULL, NULL, end, 0, MASK_SOLID, (EG2_Collision)0, 0);
	VectorCopy(trace.endpos, end);
	end[2] -= 24;
	gi.trace(&trace, trace.endpos, NULL, NULL, end, 0, MASK_SOLID, (EG2_Collision)0, 0);
	VectorCopy(trace.endpos, end);
	end[2] += 24;
	G_SetOrigin(NPCspawner, end);
	VectorCopy(NPCspawner->currentOrigin, NPCspawner->s.origin);
	NPCspawner->s.angles[1] = g_entities[0].client->ps.viewangles[1];

	gi.linkentity(NPCspawner);

	NPCspawner->NPC_type = g_NPCtype->string;
	NPCspawner->NPC_skin = "default";

	NPCspawner->NPC_SaberTwo = "empty"; 
	NPCspawner->NPC_SaberThree = "empty"; 
	NPCspawner->NPC_SaberFour = "empty"; 

	std::string newSkin;

	newSkin.append(g_NPChead->string);
	newSkin.append("|");
	newSkin.append(g_NPCtorso->string);
	newSkin.append("|");
	newSkin.append(g_NPClegs->string);

	NPCspawner->NPC_skin = G_NewString(newSkin.c_str());

	NPCspawner->NPC_team = g_NPCteam->string;

	NPCspawner->NPC_Weapon = g_NPCweapon->string;

	NPCspawner->NPC_SaberOne = g_NPCsaber->string;

	NPCspawner->NPC_model = g_NPCmodel->string;

	if (Q_stricmp("", g_NPCsabertwo->string)
	&& Q_stricmp("empty", g_NPCsabertwo->string)
	&& Q_stricmp("null", g_NPCsabertwo->string))
		NPCspawner->NPC_SaberTwo = g_NPCsabertwo->string;



	if (Q_stricmp("", g_NPCsaberthree->string)
	&& Q_stricmp("empty", g_NPCsaberthree->string)
	&& Q_stricmp("null", g_NPCsaberthree->string))
		NPCspawner->NPC_SaberThree = g_NPCsaberthree->string;



	if (Q_stricmp("", g_NPCsaberfour->string)
		&& Q_stricmp("empty", g_NPCsaberfour->string)
		&& Q_stricmp("null", g_NPCsaberfour->string))
		NPCspawner->NPC_SaberFour = g_NPCsaberfour->string;

	NPCspawner->NPC_SaberOneColor = g_NPCsabercolor->string;

	NPCspawner->forceLightningColor = TranslateLightningColor(g_NPCLightningColor->string);

	NPCspawner->NPC_SaberTwoColor = g_NPCsabertwocolor->string;

	NPCspawner->NPC_SaberThreeColor = g_NPCsaberthreecolor->string;

	NPCspawner->NPC_SaberFourColor = g_NPCsaberfourcolor->string;

	NPCspawner->health = g_NPChealth->integer;

	if(Q_stricmp(g_NPCtargetname->string, ""))
		NPCspawner->NPC_targetname = g_NPCtargetname->string;

	if (Q_stricmp(g_NPCspawnscript->string, "none"))
		NPCspawner->behaviorSet[BSET_SPAWN] = g_NPCspawnscript->string;

	if (Q_stricmp(g_NPCfleescript->string, "none"))
		NPCspawner->behaviorSet[BSET_FLEE] = g_NPCfleescript->string;

	if (Q_stricmp(g_NPCdeathscript->string, "none"))
		NPCspawner->behaviorSet[BSET_DEATH] = g_NPCdeathscript->string;

	NPCspawner->NPC_color_red = g_npc_color_red->integer;
	NPCspawner->NPC_color_green = g_npc_color_green->integer;
	NPCspawner->NPC_color_blue = g_npc_color_blue->integer;

	// I hate myself for writing it like this, I really really hate myself for this....
	// If anyone in the future sees this code and has suggestions, I'm all ears.
	NPCspawner->NPC_FPLevel[FP_LEVITATION] = g_npc_jump_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_PUSH] = g_npc_push_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_PULL] = g_npc_pull_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_SPEED] = g_npc_speed_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_SEE] = g_npc_seeing_level->integer + 1;

	NPCspawner->NPC_FPLevel[FP_ABSORB] = g_npc_absorb_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_HEAL] = g_npc_heal_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_PROTECT] = g_npc_protect_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_TELEPATHY] = g_npc_telepathy_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_STASIS] = g_npc_stasis_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_BLAST] = g_npc_blast_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_GRASP] = g_npc_grasp_level->integer + 1;

	NPCspawner->NPC_FPLevel[FP_GRIP] = g_npc_grip_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_LIGHTNING] = g_npc_lightning_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_DRAIN] = g_npc_drain_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_RAGE] = g_npc_rage_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_DESTRUCTION] = g_npc_destruction_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_FEAR] = g_npc_fear_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_LIGHTNING_STRIKE] = g_npc_strike_level->integer + 1;

	NPCspawner->NPC_FPLevel[FP_SABER_OFFENSE] = g_npc_saber_attack_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_SABER_DEFENSE] = g_npc_saber_defend_level->integer + 1;
	NPCspawner->NPC_FPLevel[FP_SABERTHROW] = g_npc_saber_throw_level->integer + 1;

	NPCspawner->NPC_SaberStyles = g_npc_saber_styles->integer;

	NPCspawner->count = 1;

	NPCspawner->delay = 0;

	NPCspawner->wait = 500;

	CHA_RandomizeSpawner(NPCspawner);

	if (!NPCspawner->NPC_targetname)
	{
		NPCspawner->NPC_targetname = G_NewString(va("%s%i", NPCspawner->NPC_type, Q_irand(0, 100)));
		gi.Printf(va(S_COLOR_GREEN"Spawning NPC %s, assigning targetname %s\n", NPCspawner->NPC_type, NPCspawner->NPC_targetname));
	}

	NPC_PrecacheByClassName(NPCspawner->NPC_type);

	// The random NPCs of the menu come from the .cha file (CHA_RandomizeSpawner).
	// The moveset of the menu goes in place of the one of the .npc and of the model, for this spawn only.
	Q_strncpyz(g_spawnAnimOverride, Q_stricmp(g_NPCmoveset->string, "none") ? g_NPCmoveset->string : "", sizeof(g_spawnAnimOverride));
	NPC_Spawn(NPCspawner, NPCspawner, NPCspawner);
	g_spawnAnimOverride[0] = 0;

}

static void Svcmd_Scale_f(void)
{
	if (gi.argc() == 1)
	{
		gi.Printf(S_COLOR_RED "USAGE: scale <30-150>" S_COLOR_WHITE "\n");
	}
	else if (gi.argc() == 2)
	{
		int value = atoi((char*)gi.argv(1));

		if (value < 30 || value > 150)
		{
			gi.Printf(S_COLOR_RED "ERROR: Scale must be between 30 and 150.\n");
		}
		else
		{
			player->s.modelScale[0] = player->s.modelScale[1] = player->s.modelScale[2] = value / 100.0f;
		}
	}
}

static void Svcmd_PlayerTint_f(void)
{
	if ( gi.argc() == 4 )
	{
		g_entities[0].client->renderInfo.customRGBA[0] = atoi(gi.argv(1));
		g_entities[0].client->renderInfo.customRGBA[1] = atoi(gi.argv(2));
		g_entities[0].client->renderInfo.customRGBA[2] = atoi(gi.argv(3));
		gi.cvar_set("g_char_color_red", gi.argv(1) );
		gi.cvar_set("g_char_color_green", gi.argv(2) );
		gi.cvar_set("g_char_color_blue", gi.argv(3) );
	}
	else
	{
		gi.Printf( S_COLOR_RED "USAGE: playerTint <red 0 - 255> <green 0 - 255> <blue 0 - 255>\n" );
		gi.Printf( "playerTint = %s\n", va("%d %d %d", g_char_color_red->integer, g_char_color_green->integer, g_char_color_blue->integer ) );
	}
}

static void Svcmd_IKnowKungfu_f(void)
{
	gi.cvar_set( "g_debugMelee", "1" );
	G_SetWeapon( &g_entities[0], WP_MELEE );
	for ( int i = FP_FIRST; i < NUM_FORCE_POWERS; i++ )
	{
		g_entities[0].client->ps.forcePowersKnown |= ( 1 << i );
		if ( i == FP_TELEPATHY )
		{
			g_entities[0].client->ps.forcePowerLevel[i] = FORCE_LEVEL_4;
		}
		else
		{
			g_entities[0].client->ps.forcePowerLevel[i] = FORCE_LEVEL_3;
		}
	}
}

static void Svcmd_Secrets_f(void)
{
	const gentity_t *pl = &g_entities[0];
	if(pl->client->sess.missionStats.totalSecrets < 1)
	{
		gi.Printf( "There are" S_COLOR_RED " NO " S_COLOR_WHITE "secrets on this map!\n" );
	}
	else if(pl->client->sess.missionStats.secretsFound == pl->client->sess.missionStats.totalSecrets)
	{
		gi.Printf( "You've found all " S_COLOR_GREEN "%i" S_COLOR_WHITE " secrets on this map!\n", pl->client->sess.missionStats.secretsFound );
	}
	else
	{
		gi.Printf( "You've found " S_COLOR_GREEN "%i" S_COLOR_WHITE " out of " S_COLOR_GREEN "%i" S_COLOR_WHITE " secrets!\n", pl->client->sess.missionStats.secretsFound, pl->client->sess.missionStats.totalSecrets );
	}
}

// PADAWAN - g_spskill 0 + cg_crosshairForceHint 1 + handicap 100
// JEDI - g_spskill 1 + cg_crosshairForceHint 1 + handicap 100
// JEDI KNIGHT - g_spskill 2 + cg_crosshairForceHint 0 + handicap 100
// JEDI MASTER - g_spskill 2 + cg_crosshairForceHint 0 + handicap 50

extern cvar_t *g_spskill;
static void Svcmd_Difficulty_f(void)
{
	if(gi.argc() == 1)
	{
		if(g_spskill->integer == 0)
		{
			gi.Printf( S_COLOR_GREEN "Current Difficulty: Padawan" S_COLOR_WHITE "\n" );
		}
		else if(g_spskill->integer == 1)
		{
			gi.Printf( S_COLOR_GREEN "Current Difficulty: Jedi" S_COLOR_WHITE "\n" );
		}
		else if(g_spskill->integer == 2)
		{
		 int crosshairHint = gi.Cvar_VariableIntegerValue("cg_crosshairForceHint");
		 int handicap = gi.Cvar_VariableIntegerValue("handicap");
			if(handicap == 100 && crosshairHint == 0)
			{
				gi.Printf( S_COLOR_GREEN "Current Difficulty: Jedi Knight" S_COLOR_WHITE "\n" );
			}
			else if(handicap == 50 && crosshairHint == 0)
			{
				gi.Printf( S_COLOR_GREEN "Current Difficulty: Jedi Master" S_COLOR_WHITE "\n" );
			}
			else
			{
				gi.Printf( S_COLOR_GREEN "Current Difficulty: Jedi Knight (Custom)" S_COLOR_WHITE "\n" );
				gi.Printf( S_COLOR_GREEN "Crosshair Force Hint: %i" S_COLOR_WHITE "\n", crosshairHint != 0 ? 1 : 0 );
				gi.Printf( S_COLOR_GREEN "Handicap: %i" S_COLOR_WHITE "\n", handicap );
			}
		}
		else
		{
			gi.Printf( S_COLOR_RED "Invalid difficulty cvar set! g_spskill (%i) [0-2] is valid range only" S_COLOR_WHITE "\n", g_spskill->integer );
		}
	}
}

#define CMD_NONE				(0x00000000u)
#define CMD_CHEAT				(0x00000001u)
#define CMD_ALIVE				(0x00000002u)

typedef struct svcmd_s {
	const char	*name;
	void		(*func)(void);
	uint32_t	flags;
} svcmd_t;

static int svcmdcmp( const void *a, const void *b ) {
	return Q_stricmp( (const char *)a, ((svcmd_t*)b)->name );
}

// FIXME some of these should be made CMD_ALIVE too!
static svcmd_t svcmds[] = {
	{ "entitylist",					Svcmd_EntityList_f,							CMD_NONE },
	{ "game_memory",				Svcmd_GameMem_f,							CMD_NONE },

	{ "nav",						Svcmd_Nav_f,								CMD_CHEAT },
	{ "npc",						Svcmd_NPC_f,								CMD_CHEAT },
	{ "use",						Svcmd_Use_f,								CMD_CHEAT },
	{ "ICARUS",						Svcmd_ICARUS_f,								CMD_CHEAT },

	{ "saberColor",					Svcmd_SaberColor_f,							CMD_CHEAT },
	{ "saberCore",					Svcmd_SaberCore_f,							CMD_CHEAT },
	{ "saber",						Svcmd_Saber_f,								CMD_CHEAT },
	{ "saberBlade",					Svcmd_SaberBlade_f,							CMD_CHEAT },
	{ "lightningColor",				Svcmd_LightningColor_f,						CMD_NONE  },

	{ "setForceJump",				Svcmd_ForceSetLevel_f<FP_LEVITATION>,		CMD_CHEAT },
	{ "setSaberThrow",				Svcmd_ForceSetLevel_f<FP_SABERTHROW>,		CMD_CHEAT },
	{ "setForceHeal",				Svcmd_ForceSetLevel_f<FP_HEAL>,				CMD_CHEAT },
	{ "setForcePush",				Svcmd_ForceSetLevel_f<FP_PUSH>,				CMD_CHEAT },
	{ "setForcePull",				Svcmd_ForceSetLevel_f<FP_PULL>,				CMD_CHEAT },
	{ "setForceSpeed",				Svcmd_ForceSetLevel_f<FP_SPEED>,			CMD_CHEAT },
	{ "setForceGrip",				Svcmd_ForceSetLevel_f<FP_GRIP>,				CMD_CHEAT },
	{ "setForceLightning",			Svcmd_ForceSetLevel_f<FP_LIGHTNING>,		CMD_CHEAT },
	{ "setMindTrick",				Svcmd_ForceSetLevel_f<FP_TELEPATHY>,		CMD_CHEAT },
	{ "setSaberDefense",			Svcmd_ForceSetLevel_f<FP_SABER_DEFENSE>,	CMD_CHEAT },
	{ "setSaberOffense",			Svcmd_ForceSetLevel_f<FP_SABER_OFFENSE>,	CMD_CHEAT },
	{ "setForceRage",				Svcmd_ForceSetLevel_f<FP_RAGE>,				CMD_CHEAT },
	{ "setForceDrain",				Svcmd_ForceSetLevel_f<FP_DRAIN>,			CMD_CHEAT },
	{ "setForceProtect",			Svcmd_ForceSetLevel_f<FP_PROTECT>,			CMD_CHEAT },
	{ "setForceAbsorb",				Svcmd_ForceSetLevel_f<FP_ABSORB>,			CMD_CHEAT },
	{ "setForceSight",				Svcmd_ForceSetLevel_f<FP_SEE>,				CMD_CHEAT },
	{ "setForceStasis",				Svcmd_ForceSetLevel_f<FP_STASIS>,			CMD_CHEAT },
	{ "setForceBlast",				Svcmd_ForceSetLevel_f<FP_BLAST>,			CMD_CHEAT },
	{ "setForceGrasp",				Svcmd_ForceSetLevel_f<FP_GRASP>,			CMD_CHEAT },
	{ "setForceDestruction",		Svcmd_ForceSetLevel_f<FP_DESTRUCTION>,		CMD_CHEAT },
	{ "setForceFear",				Svcmd_ForceSetLevel_f<FP_FEAR>,				CMD_CHEAT },
	{ "setForceLightningStrike",	Svcmd_ForceSetLevel_f<FP_LIGHTNING_STRIKE>,	CMD_CHEAT },
	{ "setForceAll",				Svcmd_SetForceAll_f,						CMD_CHEAT },
	{ "setSaberAll",				Svcmd_SetSaberAll_f,						CMD_CHEAT },

	{ "runscript",					Svcmd_RunScript_f,							CMD_CHEAT },

	{ "playerTeam",					Svcmd_PlayerTeam_f,							CMD_CHEAT },

	{ "control",					Svcmd_Control_f,							CMD_CHEAT },
	{ "grab",						Svcmd_Grab_f,								CMD_CHEAT },
	{ "knockdown",					Svcmd_Knockdown_f,							CMD_CHEAT },

	{ "playerModel",				Svcmd_PlayerModel_f,						CMD_NONE },
	{ "playerTint",					Svcmd_PlayerTint_f,							CMD_NONE },

	{ "nexttestaxes",				G_NextTestAxes,								CMD_NONE },

	{ "exitview",					Svcmd_ExitView_f,							CMD_NONE },

	{ "iknowkungfu",				Svcmd_IKnowKungfu_f,						CMD_CHEAT },

	{ "secrets",					Svcmd_Secrets_f,							CMD_NONE },
	{ "difficulty",					Svcmd_Difficulty_f,							CMD_NONE },
	{ "scale",						Svcmd_Scale_f,							CMD_NONE },
	{ "spawnNPC",					Svcmd_Spawn_f,							CMD_NONE},
	{ "characterRandom",			CHA_RandomizePlayer,					CMD_NONE},

	//{ "say",						Svcmd_Say_f,						qtrue },
	//{ "toggleallowvote",			Svcmd_ToggleAllowVote_f,			qfalse },
	//{ "toggleuserinfovalidation",	Svcmd_ToggleUserinfoValidation_f,	qfalse },
};
static const size_t numsvcmds = ARRAY_LEN( svcmds );

/*
=================
ConsoleCommand
=================
*/
qboolean	ConsoleCommand( void ) {
	const char *cmd = gi.argv(0);
	const svcmd_t *command = (const svcmd_t *)Q_LinearSearch( cmd, svcmds, numsvcmds, sizeof( svcmds[0] ), svcmdcmp );

	if ( !command )
		return qfalse;

	if ( (command->flags & CMD_CHEAT)
		&& !g_cheats->integer )
	{
		gi.Printf( "Cheats are not enabled on this server.\n" );
		return qtrue;
	}
	else if ( (command->flags & CMD_ALIVE)
		&& (g_entities[0].health <= 0) )
	{
		gi.Printf( "You must be alive to use this command.\n" );
		return qtrue;
	}
	else
		command->func();
	return qtrue;
}

