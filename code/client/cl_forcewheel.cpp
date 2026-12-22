// Force power wheel: button, pointer input and time ramp.
// The cgame does the veto, the selection and the drawing (CG_FORCE_WHEEL).

#include "../server/exe_headers.h"

#include "client.h"
#include "vmachine.h"

#define FORCEWHEEL_MOUSE_RANGE	150.0f	// mouse counts for a full pointer length

extern cvar_t	*in_joystick;
extern cvar_t	*j_yaw_axis;
extern cvar_t	*j_pitch_axis;
extern cvar_t	*com_skippingcin;

static cvar_t	*cl_forceWheelTimescale = NULL;
static cvar_t	*cl_forceWheelRampTime = NULL;

static struct {
	qboolean	open;		// the cgame shows the wheel
	qboolean	cancel;		// close without selection until the next press
	float		blend;		// 0 = normal time, 1 = full slow-down
	float		mouse[2];	// mouse pointer while the wheel is open
} fw;

void CL_ForceWheel_Init( void )
{
	cl_forceWheelTimescale = Cvar_Get( "cl_forceWheelTimescale", "0.2", CVAR_ARCHIVE_ND );
	cl_forceWheelRampTime = Cvar_Get( "cl_forceWheelRampTime", "150", CVAR_ARCHIVE_ND );
}

void CL_ForceWheel_Reset( void )
{
	fw.open = qfalse;
	fw.blend = 0.0f;
	fw.mouse[0] = fw.mouse[1] = 0.0f;
	// A button held through a load stays closed until the next press.
	fw.cancel = in_forcewheel.active;
}

qboolean CL_ForceWheel_Open( void )
{
	return fw.open;
}

// A forced release (catcher change) closes the wheel without selection.
// IN_ForceWheelDown clears the cancel latch on the next press.
void CL_ForceWheel_Release( qboolean forced )
{
	if ( forced )
	{
		fw.cancel = qtrue;
	}
}

void CL_ForceWheel_ClearCancel( void )
{
	fw.cancel = qfalse;
}

// Look stick direction as a pointer of length 0-1, screen axes (y down).
static void CL_ForceWheel_StickVector( float *x, float *y )
{
	*x = *y = 0.0f;

	if ( !in_joystick || !in_joystick->integer || !j_yaw_axis || !j_pitch_axis )
	{
		return;
	}

	const int yawAxis = j_yaw_axis->integer;
	const int pitchAxis = j_pitch_axis->integer;
	if ( yawAxis < 0 || yawAxis >= MAX_JOYSTICK_AXIS || pitchAxis < 0 || pitchAxis >= MAX_JOYSTICK_AXIS )
	{
		return;
	}

	// The sensitivity is signed: dividing by it keeps the pointer direction when it is inverted.
	const float sensYaw = Cvar_VariableValue( "j_sens_yaw" );
	const float sensPitch = Cvar_VariableValue( "j_sens_pitch" );
	if ( fabsf( sensYaw ) < 0.001f || fabsf( sensPitch ) < 0.001f )
	{
		return;
	}

	float sx = (float)cl.joystickAxis[yawAxis] / ( 32767.0f * sensYaw );
	float sy = (float)cl.joystickAxis[pitchAxis] / ( 32767.0f * sensPitch );
	const float len = sqrtf( sx * sx + sy * sy );
	if ( len <= 0.0f )
	{
		return;
	}

	// Undo the j_curve response curve of sdl_input.cpp to get the real stick deflection.
	float curve = Cvar_VariableValue( "j_curve" );
	curve = Com_Clamp( 1.0f, 4.0f, curve );
	const float realLen = powf( Q_min( len, 1.0f ), 1.0f / curve );

	*x = sx * realLen / len;
	*y = sy * realLen / len;
}

void CL_ForceWheel_Frame( void )
{
	if ( cls.state != CA_ACTIVE || !cls.cgameStarted )
	{
		fw.open = qfalse;
		return;
	}

	const qboolean gate = ( !Key_GetCatcher() && !CL_IsRunningInGameCinematic()
		&& !Cvar_VariableIntegerValue( "com_unfocused" ) ) ? qtrue : qfalse;

	if ( in_forcewheel.active && !gate )
	{
		fw.cancel = qtrue;
	}

	const int state = fw.cancel ? 2 : ( in_forcewheel.active ? 1 : 0 );

	if ( !fw.open && ( fw.cancel || !gate ) )
	{
		return;
	}

	if ( !fw.open )
	{
		fw.mouse[0] = fw.mouse[1] = 0.0f;
	}

	float x, y;
	CL_ForceWheel_StickVector( &x, &y );
	if ( x == 0.0f && y == 0.0f )
	{
		x = fw.mouse[0] / FORCEWHEEL_MOUSE_RANGE;
		y = fw.mouse[1] / FORCEWHEEL_MOUSE_RANGE;
	}

	fw.open = (qboolean)( VM_Call( CG_FORCE_WHEEL, (intptr_t)state, (intptr_t)( x * 1000.0f ), (intptr_t)( y * 1000.0f ) ) == 1 );
}

qboolean CL_ForceWheel_MouseMove( float mx, float my )
{
	if ( !fw.open )
	{
		return qfalse;
	}

	fw.mouse[0] += mx;
	fw.mouse[1] += my;

	const float len = sqrtf( fw.mouse[0] * fw.mouse[0] + fw.mouse[1] * fw.mouse[1] );
	if ( len > FORCEWHEEL_MOUSE_RANGE )
	{
		fw.mouse[0] *= FORCEWHEEL_MOUSE_RANGE / len;
		fw.mouse[1] *= FORCEWHEEL_MOUSE_RANGE / len;
	}
	return qtrue;
}

/*
===================
CL_ForceWheel_TimeScale

Returns the time factor of the wheel; exactly 1 when the wheel is closed.
realMsec is the real (not scaled) frame time.
===================
*/
float CL_ForceWheel_TimeScale( int realMsec )
{
	if ( !cl_forceWheelTimescale || !cl_forceWheelRampTime )
	{
		return 1.0f;
	}

	if ( cls.state != CA_ACTIVE || ( com_skippingcin && com_skippingcin->integer ) || CL_IsRunningInGameCinematic() )
	{
		fw.blend = 0.0f;
		return 1.0f;
	}

	// fw.open is old while the game is paused: check the catcher too.
	const qboolean target = ( fw.open && !fw.cancel && !Key_GetCatcher() ) ? qtrue : qfalse;

	realMsec = Q_max( 0, Q_min( realMsec, 100 ) );
	const float rampTime = Com_Clamp( 0.0f, 1000.0f, cl_forceWheelRampTime->value );
	if ( rampTime <= 0.0f )
	{
		fw.blend = target ? 1.0f : 0.0f;
	}
	else
	{
		const float step = (float)realMsec / rampTime;
		fw.blend += target ? step : -step;
	}
	fw.blend = Com_Clamp( 0.0f, 1.0f, fw.blend );

	if ( fw.blend <= 0.0f )
	{
		return 1.0f;
	}

	const float factor = Com_Clamp( 0.05f, 1.0f, cl_forceWheelTimescale->value );
	return 1.0f + ( factor - 1.0f ) * fw.blend;
}
