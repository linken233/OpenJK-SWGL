#include "q_shared.h"

#include <cstring>

static const char *const saberColorNames[] = { "red", "orange", "yellow", "green", "blue", "purple" };
static const char *const saberCorePrefixes[] = { "", "unstable_", "black_" };

qboolean Q_ParseSaberCore( const char *name, saber_core_t *core )
{
	if ( !name || !core ) return qfalse;
	if ( !Q_stricmp( name, "default" ) || !Q_stricmp( name, "normal" ) )
		*core = SABER_CORE_DEFAULT;
	else if ( !Q_stricmp( name, "unstable" ) )
		*core = SABER_CORE_UNSTABLE;
	else if ( !Q_stricmp( name, "black" ) )
		*core = SABER_CORE_BLACK;
	else
		return qfalse;
	return qtrue;
}

qboolean Q_HasSaberCorePrefix( const char *name )
{
	if ( !Q_stricmpn( name, "darksaber_", 10 ) )
		return qtrue;
	for ( int core = SABER_CORE_UNSTABLE; core <= SABER_CORE_BLACK; ++core )
	{
		if ( !Q_stricmpn( name, saberCorePrefixes[core], (int)strlen( saberCorePrefixes[core] ) ) )
			return qtrue;
	}
	return qfalse;
}

qboolean Q_ParseNamedSaberColor( const char *name, saber_colors_t *color )
{
	for ( int core = SABER_CORE_DEFAULT; core <= SABER_CORE_BLACK; ++core )
	{
		const int prefixLength = (int)strlen( saberCorePrefixes[core] );
		if ( prefixLength && Q_stricmpn( name, saberCorePrefixes[core], prefixLength ) )
			continue;
		for ( int i = SABER_RED; i <= SABER_PURPLE; ++i )
		{
			if ( !Q_stricmp( name + prefixLength, saberColorNames[i] ) )
			{
				*color = Q_SaberColorWithCore( (saber_colors_t)i, (saber_core_t)core );
				return qtrue;
			}
		}
		const char *hex = name + prefixLength;
		if ( !Q_stricmp( hex, "white" ) )
			hex = "xFFFFFF";
		if ( (hex[0] == 'x' || hex[0] == 'X') && strlen( hex ) == 7 )
		{
			int components[3] = { 0, 0, 0 };
			int i;
			for ( i = 0; i < 6; ++i )
			{
				const char c = hex[i + 1];
				int digit;
				if ( c >= '0' && c <= '9' ) digit = c - '0';
				else if ( c >= 'a' && c <= 'f' ) digit = c - 'a' + 10;
				else if ( c >= 'A' && c <= 'F' ) digit = c - 'A' + 10;
				else break;
				components[i / 2] = (components[i / 2] << 4) | digit;
			}
			if ( i == 6 )
			{
				const saber_colors_t rgb = (saber_colors_t)(SABER_RGB | components[0] | (components[1] << 8) | (components[2] << 16));
				*color = Q_SaberColorWithCore( rgb, (saber_core_t)core );
				return qtrue;
			}
		}
	}
	return qfalse;
}

const char *Q_NamedSaberColorString( saber_colors_t color )
{
	static const char *const names[3][6] = {
		{ "red", "orange", "yellow", "green", "blue", "purple" },
		{ "unstable_red", "unstable_orange", "unstable_yellow", "unstable_green", "unstable_blue", "unstable_purple" },
		{ "black_red", "black_orange", "black_yellow", "black_green", "black_blue", "black_purple" }
	};
	const saber_colors_t base = Q_SaberBaseColor( color );
	if ( base >= SABER_RED && base <= SABER_PURPLE )
		return names[Q_SaberCore( color )][base];
	if ( color == SABER_BLACK )
		return "black";
	if ( color == SABER_DARKSABER )
		return "darksaber";
	return NULL;
}

qboolean Q_FormatSaberColor( saber_colors_t color, char *out, int size )
{
	const char *name = Q_NamedSaberColorString( color );
	if ( name )
	{
		if ( (int)strlen( name ) >= size ) return qfalse;
		strcpy( out, name );
		return qtrue;
	}
	if ( color < SABER_RGB ) return qfalse;

	const char *prefix = saberCorePrefixes[Q_SaberCore( color )];
	const int length = (int)strlen( prefix );
	if ( size < length + 8 ) return qfalse;
	memcpy( out, prefix, length );
	out[length] = 'x';
	const char *digits = "0123456789abcdef";
	for ( int i = 0; i < 3; ++i )
	{
		const int component = (color >> (i * 8)) & 0xff;
		out[length + 1 + i * 2] = digits[component >> 4];
		out[length + 2 + i * 2] = digits[component & 15];
	}
	out[length + 7] = '\0';
	return qtrue;
}
