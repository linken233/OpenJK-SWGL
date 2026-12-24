#ifndef CG_SABER_TRAIL_H
#define CG_SABER_TRAIL_H

#include "../qcommon/q_shared.h"

inline qhandle_t CG_SaberTrailShader( saber_colors_t color, qhandle_t normal, qhandle_t black, qhandle_t darksaber )
{
	if ( color == SABER_BLACK || Q_SaberCore( color ) == SABER_CORE_BLACK )
		return black;
	if ( color == SABER_DARKSABER )
		return darksaber;
	return normal;
}

#endif
