#pragma once

#include "qcommon/q_string.h"

inline bool R_IsBlackSaberCoreShader( const char *name )
{
	return !Q_stricmp( name, "gfx/effects/sabers/black_line" )
		|| !Q_stricmp( name, "SFX_Sabers/saber_blade_black" )
		|| !Q_stricmp( name, "SFX_Sabers/saber_end_black" );
}
