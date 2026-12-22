// Force power wheel: veto, slice selection, commit and drawing.
// The client (cl_forcewheel.cpp) owns the button, the pointer input and the time ramp. It calls CG_FORCE_WHEEL each frame.

#include "cg_headers.h"
#include "cg_media.h"
#include "cg_freecam.h"
#include "cg_lightedit.h"

#define FW_CENTER_X		320.0f
#define FW_CENTER_Y		240.0f
#define FW_RADIUS		176.0f
#define FW_SMALL_ICON	44.0f	// weapon selector sizes plus 10 percent
#define FW_BIG_ICON		88.0f
#define FW_FADE_MSEC	100.0f

static struct {
	qboolean	open;
	int			latched;	// index in showPowers[] of the last pointed slice, -1 for none
	float		vx, vy;		// pointer, length 0-1, screen axes (y down)
	int			openTime;	// real time of the open, for the fade
} cfw;

void CG_ForceWheel_Reset( void )
{
	cfw.open = qfalse;
	cfw.latched = -1;
	cfw.vx = cfw.vy = 0.0f;
	cfw.openTime = 0;
}

// Fills slices[] with the showPowers[] indices of the known powers. Returns the count.
static int CG_ForceWheel_Slices( int *slices )
{
	int	n = 0;

	for ( int i = 0; i < MAX_SHOWPOWERS; i++ )
	{
		if ( ForcePower_Valid( i ) )
		{
			slices[n++] = i;
		}
	}
	return n;
}

// The order is important: ForcePower_Valid reads g_entities[0].client.
static qboolean CG_ForceWheel_Vetoed( void )
{
	if ( !cg_forceWheel.integer || !cg.snap || !g_entities[0].client )
	{
		return qtrue;
	}
	if ( !cg_draw2D.integer || cg.levelShot || in_camera || cg_skippingcin.integer )
	{
		return qtrue;
	}
	if ( cg.predicted_player_state.stats[STAT_HEALTH] <= 0 )
	{
		return qtrue;
	}
	// A viewEntity also covers misc_camera.
	if ( cg.snap->ps.viewEntity > 0 && cg.snap->ps.viewEntity < ENTITYNUM_WORLD )
	{
		return qtrue;
	}
	if ( cg.snap->ps.pm_type == PM_INTERMISSION || CG_FreeCam_Active() || CG_LightEdit_Active() )
	{
		return qtrue;
	}

	int	slices[MAX_SHOWPOWERS];
	return ( CG_ForceWheel_Slices( slices ) == 0 ) ? qtrue : qfalse;
}

/*
===================
CG_ForceWheel_Update

state: 0 = button released (selects the latched power), 1 = held, 2 = cancel.
x, y: pointer * 1000. Returns 1 when the wheel is open this frame.
===================
*/
int CG_ForceWheel_Update( int state, int x, int y )
{
	if ( state == 2 || CG_ForceWheel_Vetoed() )
	{
		CG_ForceWheel_Reset();
		return 0;
	}

	if ( state == 0 )
	{
		if ( cfw.open && cfw.latched >= 0 && ForcePower_Valid( cfw.latched ) )
		{
			// No SetForcePowerTime() here: the force strip must not show after a wheel selection.
			cg.forcepowerSelect = cfw.latched;
			cgi_S_StartSound( NULL, 0, CHAN_AUTO, cgs.media.selectSound2 );
		}
		CG_ForceWheel_Reset();
		return 0;
	}

	if ( !cfw.open )
	{
		CG_ForceWheel_Reset();
		cfw.open = qtrue;
		cfw.openTime = cgi_Milliseconds();
	}

	cfw.vx = (float)x / 1000.0f;
	cfw.vy = (float)y / 1000.0f;
	const float len = sqrtf( cfw.vx * cfw.vx + cfw.vy * cfw.vy );
	if ( len > 1.0f )
	{
		cfw.vx /= len;
		cfw.vy /= len;
	}

	int	slices[MAX_SHOWPOWERS];
	const int n = CG_ForceWheel_Slices( slices );

	// A centred pointer never selects, also with a dead zone of 0.
	if ( len > 0.0f && len >= cg_forceWheelDeadzone.value )
	{
		// Slice k is centred at k * 360 / n degrees, clockwise from the top.
		float a = atan2f( cfw.vx, -cfw.vy );
		if ( a < 0.0f )
		{
			a += 2.0f * M_PI;
		}
		const float sliceAngle = 2.0f * M_PI / n;
		const int k = (int)floorf( ( a + sliceAngle * 0.5f ) / sliceAngle ) % n;
		cfw.latched = slices[k];
	}

	return 1;
}

void CG_ForceWheel_Draw( void )
{
	if ( !cfw.open )
	{
		return;
	}

	int	slices[MAX_SHOWPOWERS];
	const int n = CG_ForceWheel_Slices( slices );
	if ( n == 0 )
	{
		return;
	}

	const float coef = cgs.widthRatioCoef;
	const float a = Com_Clamp( 0.0f, 1.0f, (float)( cgi_Milliseconds() - cfw.openTime ) / FW_FADE_MSEC );

	// The big icon shows the pointed power, else the current power.
	int bigIdx = cfw.latched;
	if ( bigIdx < 0 && ForcePower_Valid( cg.forcepowerSelect ) )
	{
		bigIdx = cg.forcepowerSelect;
	}

	// Two square icons cannot overlap when their centres are sqrt(2) mean sizes apart, at any angle.
	const float spacing = 2.0f * FW_RADIUS * sinf( M_PI / Q_max( n, 2 ) );
	const float needed = ( FW_SMALL_ICON + FW_BIG_ICON ) * 0.5f * sqrtf( 2.0f );
	const float scale = Q_min( 1.0f, spacing / needed );

	const vec4_t bigColor = { 1.0f, 1.0f, 1.0f, a };
	const vec4_t smallColor = { 1.0f, 1.0f, 1.0f, 0.6f * a };

	for ( int k = 0; k < n; k++ )
	{
		const int idx = slices[k];
		const qhandle_t icon = force_icons[showPowers[idx]];
		if ( !icon )
		{
			continue;
		}

		const float angle = k * 2.0f * M_PI / n;
		const float ix = FW_CENTER_X + sinf( angle ) * FW_RADIUS * coef;
		const float iy = FW_CENTER_Y - cosf( angle ) * FW_RADIUS;
		const float size = scale * ( idx == bigIdx ? FW_BIG_ICON : FW_SMALL_ICON );

		cgi_R_SetColor( idx == bigIdx ? bigColor : smallColor );
		CG_DrawPic( ix - size * 0.5f * coef, iy - size * 0.5f, size * coef, size, icon );
	}

	char text[1024] = { 0 };
	if ( bigIdx >= 0 && cgi_SP_GetStringTextString( showPowersName[bigIdx], text, sizeof( text ) ) )
	{
		vec4_t textColor;
		VectorCopy( colorTable[CT_ICON_BLUE], textColor );
		textColor[3] = a;
		const int w = cgi_R_Font_StrLenPixels( text, cgs.media.qhFontSmall, 1.0f, coef );
		const int h = cgi_R_Font_HeightPixels( cgs.media.qhFontSmall, 1.0f );
		cgi_R_Font_DrawString( ( SCREEN_WIDTH - w ) / 2, (int)FW_CENTER_Y - h / 2, text, textColor, cgs.media.qhFontSmall, -1, 1.0f, coef );
	}

	cgi_R_SetColor( NULL );
}
