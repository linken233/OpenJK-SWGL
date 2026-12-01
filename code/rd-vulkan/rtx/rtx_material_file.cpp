/*
===========================================================================
Copyright (C) 2026 OpenJK-SWGL contributors

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as published
by the Free Software Foundation.
===========================================================================
*/

// The .mat files (see rtx_material_file.h). A file is a version line and blocks of keys.
// Unknown keys and blocks are kept per layer and written back. The file can come from a pk3: every value is checked.

#include "../tr_local.h"
#include "rtx_light_edit.h"
#include "rtx_material_edit.h"
#include "rtx_material_file.h"

#include <string>
#include <vector>
#include <map>
#include <unordered_set>
#include <cmath>
#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>

#define MFILE_VERSION		1
#define MFILE_MAX_BYTES		( 1024 * 1024 )
#define MFILE_MAX_BLOCKS	( MAX_PBR_MATERIALS * 2 )
#define MFILE_MAX_KEYS		64		// per block
#define MFILE_MAX_VALUES	16		// per key
#define MFILE_GLOBAL_PATH	"materials/global.mat"
#define MFILE_PRESETS_PATH	"materials/presets.mat"
#define MFILE_MAX_PRESETS	64
#define MFILE_PRESET_NAME	RTX_MAT_PRESET_NAME_LEN

struct matKV_t {
	std::string					key;
	std::vector<std::string>	vals;
};

struct matBlock_t {
	std::vector<matKV_t>	kv;
};

struct matExtra_t {
	std::string				name;	// as in the file
	std::vector<matKV_t>	kv;		// keys that the editor does not know
};

struct matKept_t {
	std::vector<matBlock_t>				unknown;	// blocks that are not applied
	std::map<std::string, matExtra_t>	extra;		// by lower-case shader name
};

struct matPreset_t {
	std::string				name;
	rtxMaterialOverride_t	ov;
};

static matKept_t	g_kept[RTX_MAT_NUM_LAYERS];
static char			g_mapName[MAX_QPATH] = "";
static std::vector<matPreset_t>	g_presets;
static qboolean		g_presetsLoaded = qfalse;

static const char * const g_kinds[RTX_MATK_COUNT] = { "keep", "regular", "mirror", "glass", "water" };
static const char * const g_layerNames[RTX_MAT_NUM_LAYERS] = { "map", "global" };

static void Fail( const char *fmt, ... )
{
	char		buf[256];
	va_list		argptr;

	va_start( argptr, fmt );
	Q_vsnprintf( buf, sizeof( buf ), fmt, argptr );
	va_end( argptr );

	Com_Printf( "material file: %s\n", buf );
	RTX_LightEdit_SetError( "%s", buf );
}

static std::string Lower( const std::string &s )
{
	std::string o = s;

	for ( size_t i = 0; i < o.size(); i++ )
		o[i] = (char)tolower( (unsigned char)o[i] );

	return o;
}

// The path of a layer file. False when the map name is not known or too long.
static qboolean LayerPath( int layer, const char *suffix, char *path, int size )
{
	if ( layer == RTX_MAT_LAYER_GLOBAL )
	{
		Com_sprintf( path, size, "%s%s", MFILE_GLOBAL_PATH, suffix );
		return qtrue;
	}

	if ( !g_mapName[0] || strlen( g_mapName ) + strlen( suffix ) + 10 >= (size_t)size )
	{
		Fail( "no usable map name for the map layer" );
		return qfalse;
	}

	Com_sprintf( path, size, "maps/%s.mat%s", g_mapName, suffix );
	return qtrue;
}

/*
=================
Parsing
=================
*/

// A finite number with nothing after it.
static qboolean ParseNumber( const std::string &s, float &out )
{
	char		*end = NULL;
	const double v = strtod( s.c_str(), &end );

	if ( s.empty() || !end || *end || !std::isfinite( v ) || fabs( v ) > 1.0e30 )
		return qfalse;

	out = (float)v;
	return qtrue;
}

static const matKV_t *FindKey( const matBlock_t &b, const char *key )
{
	for ( size_t i = 0; i < b.kv.size(); i++ )
	{
		if ( !Q_stricmp( b.kv[i].key.c_str(), key ) )
			return &b.kv[i];
	}

	return NULL;
}

// Tokens outside a block are skipped. Limits: blocks, keys, values.
static void ParseText( const char *text, const char *path, std::vector<matBlock_t> &blocks )
{
	const char	*p = text;
	qboolean	stray = qfalse;

	COM_BeginParseSession( "RTX_MaterialFile_Parse" );

	while ( 1 )
	{
		const char *token = COM_ParseExt( &p, qtrue );

		if ( !token[0] )
			break;

		if ( token[0] != '{' )
		{
			if ( !Q_stricmp( token, "version" ) )
			{
				const int v = atoi( COM_ParseExt( &p, qfalse ) );

				if ( v > MFILE_VERSION )
					Com_Printf( "material file: %s: version %i is newer than %i, unknown keys are kept\n", path, v, MFILE_VERSION );
			}
			else if ( !stray )
			{
				Com_Printf( "material file: %s line %i: text outside a block is ignored\n", path, COM_GetCurrentParseLine() );
				stray = qtrue;
			}

			continue;
		}

		if ( (int)blocks.size() >= MFILE_MAX_BLOCKS )
		{
			Com_Printf( "material file: %s: more than %i blocks, the rest is ignored\n", path, MFILE_MAX_BLOCKS );
			break;
		}

		matBlock_t	blk;
		qboolean	closed = qfalse;

		while ( 1 )
		{
			token = COM_ParseExt( &p, qtrue );

			if ( !token[0] )
				break;

			if ( token[0] == '}' )
			{
				closed = qtrue;
				break;
			}

			matKV_t kv;
			kv.key = token;

			while ( 1 )
			{
				token = COM_ParseExt( &p, qfalse );

				if ( !token[0] )
					break;

				if ( (int)kv.vals.size() < MFILE_MAX_VALUES )
					kv.vals.push_back( token );
			}

			if ( kv.key[0] == '{' )
				Com_Printf( "material file: %s line %i: '{' inside a block is ignored\n", path, COM_GetCurrentParseLine() );
			else if ( (int)blk.kv.size() < MFILE_MAX_KEYS )
				blk.kv.push_back( kv );
			else
				Com_Printf( "material file: %s line %i: more than %i keys in a block, key %s ignored\n", path, COM_GetCurrentParseLine(), MFILE_MAX_KEYS, kv.key.c_str() );
		}

		if ( !closed )
			Com_Printf( "material file: %s: the last block has no closing brace\n", path );

		blocks.push_back( blk );
	}

	COM_EndParseSession();
}

// Reads the values of a numeric key. A bad value is a warning and the key stays an unknown key.
static qboolean ReadNumberKey( const matKV_t &kv, const char *path, float *target, int count )
{
	float v[3];

	if ( (int)kv.vals.size() < count )
	{
		Com_Printf( "material file: %s: key %s needs %i value(s)\n", path, kv.key.c_str(), count );
		return qfalse;
	}

	for ( int i = 0; i < count; i++ )
	{
		if ( !ParseNumber( kv.vals[i], v[i] ) )
		{
			Com_Printf( "material file: %s: key %s has a value that is not a finite number: %s\n", path, kv.key.c_str(), kv.vals[i].c_str() );
			return qfalse;
		}
	}

	for ( int i = 0; i < count; i++ )
		target[i] = v[i];

	return qtrue;
}

// Reads the known keys of a block into ov. The keys that are not used (unknown or bad) go to extra.
static void ReadKeys( const matBlock_t &blk, const matKV_t *nameKey, const char *path, rtxMaterialOverride_t &ov, std::vector<matKV_t> &extra )
{
	Com_Memset( &ov, 0, sizeof( ov ) );

	for ( size_t i = 0; i < blk.kv.size(); i++ )
	{
		const matKV_t	&kv = blk.kv[i];
		const char		*k = kv.key.c_str();
		qboolean		ok = qfalse;

		if ( &kv == nameKey )
			continue;

		if ( !Q_stricmp( k, "kind" ) )
		{
			if ( !( ov.fields & RTX_MAT_F_KIND ) && !kv.vals.empty() )
			{
				for ( int n = 0; n < RTX_MATK_COUNT; n++ )
				{
					if ( !Q_stricmp( kv.vals[0].c_str(), g_kinds[n] ) )
					{
						ov.kind = n;
						ov.fields |= RTX_MAT_F_KIND;
						ok = qtrue;
					}
				}

				if ( !ok )
					Com_Printf( "material file: %s: unknown kind %s (keep regular mirror glass water)\n", path, kv.vals[0].c_str() );
			}
		}
		else
		{
			const struct { const char *key; int bit; float *dst; int count; } keys[] = {
				{ "roughness", RTX_MAT_F_ROUGHNESS, &ov.roughness, 1 },
				{ "metalness", RTX_MAT_F_METALNESS, &ov.metalness, 1 },
				{ "specular", RTX_MAT_F_SPECULAR, &ov.specular, 1 },
				{ "bump", RTX_MAT_F_BUMP, &ov.bump, 1 },
				{ "albedo", RTX_MAT_F_ALBEDO, &ov.albedo, 1 },
				{ "emission", RTX_MAT_F_EMISSION, &ov.emission, 1 },
				{ "tint", RTX_MAT_F_TINT, ov.emissionTint, 3 }
			};

			for ( size_t n = 0; n < ARRAY_LEN( keys ); n++ )
			{
				if ( !Q_stricmp( k, keys[n].key ) )
				{
					if ( !( ov.fields & keys[n].bit ) && ReadNumberKey( kv, path, keys[n].dst, keys[n].count ) )
					{
						ov.fields |= keys[n].bit;
						ok = qtrue;
					}

					break;
				}
			}
		}

		if ( !ok )
			extra.push_back( kv );
	}
}

// Applies one block to a layer. Gives qtrue when an entry was stored.
static qboolean ApplyBlock( const matBlock_t &blk, int layer, const char *path, std::unordered_set<std::string> &seen )
{
	const matKV_t *shader = FindKey( blk, "shader" );

	if ( !shader || shader->vals.empty() || shader->vals[0].empty() || shader->vals[0].size() >= MAX_QPATH )
	{
		Com_Printf( "material file: %s: block without a usable shader name is kept, not applied\n", path );
		g_kept[layer].unknown.push_back( blk );
		return qfalse;
	}

	rtxMaterialOverride_t	ov;
	matExtra_t				extra;

	extra.name = shader->vals[0];
	ReadKeys( blk, shader, path, ov, extra.kv );

	if ( ov.fields == 0 )
	{
		Com_Printf( "material file: %s: block of %s has no usable key, kept, not applied\n", path, extra.name.c_str() );
		g_kept[layer].unknown.push_back( blk );
		return qfalse;
	}

	const std::string key = Lower( extra.name );

	if ( !seen.insert( key ).second )
		Com_Printf( "material file: %s: shader %s appears twice, the last block wins\n", path, extra.name.c_str() );

	if ( !RTX_MaterialEdit_Set( extra.name.c_str(), layer, &ov ) )
	{
		Com_Printf( "material file: %s: %s not applied: %s\n", path, extra.name.c_str(), RTX_MaterialEdit_LastError() );
		g_kept[layer].unknown.push_back( blk );
		return qfalse;
	}

	if ( extra.kv.empty() )
		g_kept[layer].extra.erase( key );
	else
		g_kept[layer].extra[key] = extra;

	return qtrue;
}

// Reads one file into a layer.
static void LoadLayer( int layer )
{
	char	path[MAX_QPATH];
	void	*buffer = NULL;

	if ( !LayerPath( layer, "", path, sizeof( path ) ) )
		return;

	const long len = ri.FS_ReadFile( path, &buffer );

	if ( len <= 0 || !buffer )
	{
		if ( buffer )
			ri.FS_FreeFile( buffer );

		return;
	}

	if ( len > MFILE_MAX_BYTES )
	{
		Fail( "%s is larger than %i bytes, not read", path, MFILE_MAX_BYTES );
		ri.FS_FreeFile( buffer );
		return;
	}

	std::vector<matBlock_t>			blocks;
	std::unordered_set<std::string>	seen;

	ParseText( (const char *)buffer, path, blocks );
	ri.FS_FreeFile( buffer );

	for ( size_t i = 0; i < blocks.size(); i++ )
		ApplyBlock( blocks[i], layer, path, seen );

	RTX_MaterialEdit_ClearChanged( layer );
	Com_Printf( "material file: %s: %i overrides\n", path, RTX_MaterialEdit_Count( layer ) );
}

/*
=================
Presets
=================
*/

// Built-in presets, used when materials/presets.mat is missing or has no usable block.
static void DefaultPresets( void )
{
	static const struct { const char *name; int fields; int kind; float rough, metal, spec, emission; } defs[] = {
		{ "polished_metal", RTX_MAT_F_KIND | RTX_MAT_F_ROUGHNESS | RTX_MAT_F_METALNESS, RTX_MATK_REGULAR, 0.08f, 1.0f, 0, 0 },
		{ "brushed_metal", RTX_MAT_F_KIND | RTX_MAT_F_ROUGHNESS | RTX_MAT_F_METALNESS, RTX_MATK_REGULAR, 0.35f, 1.0f, 0, 0 },
		{ "mirror", RTX_MAT_F_KIND | RTX_MAT_F_ROUGHNESS, RTX_MATK_MIRROR, 0.0f, 0, 0, 0 },
		{ "clear_glass", RTX_MAT_F_KIND, RTX_MATK_GLASS, 0, 0, 0, 0 },
		{ "water", RTX_MAT_F_KIND, RTX_MATK_WATER, 0, 0, 0, 0 },
		{ "matte", RTX_MAT_F_KIND | RTX_MAT_F_ROUGHNESS | RTX_MAT_F_METALNESS | RTX_MAT_F_SPECULAR, RTX_MATK_REGULAR, 1.0f, 0.0f, 0.5f, 0 },
		{ "glossy_plastic", RTX_MAT_F_KIND | RTX_MAT_F_ROUGHNESS | RTX_MAT_F_METALNESS | RTX_MAT_F_SPECULAR, RTX_MATK_REGULAR, 0.15f, 0.0f, 1.0f, 0 },
		{ "emissive", RTX_MAT_F_EMISSION, 0, 0, 0, 0, 4.0f }
	};

	g_presets.clear();

	for ( size_t i = 0; i < ARRAY_LEN( defs ); i++ )
	{
		matPreset_t p;

		Com_Memset( &p.ov, 0, sizeof( p.ov ) );
		p.name = defs[i].name;
		p.ov.fields = defs[i].fields;
		p.ov.kind = defs[i].kind;
		p.ov.roughness = defs[i].rough;
		p.ov.metalness = defs[i].metal;
		p.ov.specular = defs[i].spec;
		p.ov.emission = defs[i].emission;
		g_presets.push_back( p );
	}
}

// A preset name is a command argument: letters, digits, '_', '-' and '.' only.
static qboolean ValidPresetName( const std::string &name )
{
	if ( name.empty() || name.size() >= MFILE_PRESET_NAME )
		return qfalse;

	for ( size_t i = 0; i < name.size(); i++ )
	{
		const unsigned char c = (unsigned char)name[i];

		if ( !isalnum( c ) && c != '_' && c != '-' && c != '.' )
			return qfalse;
	}

	return qtrue;
}

// Reads materials/presets.mat: blocks as in a layer file, with "preset <name>" (or "shader <name>") as the name.
static void LoadPresets( void )
{
	void	*buffer = NULL;
	const long len = ri.FS_ReadFile( MFILE_PRESETS_PATH, &buffer );

	g_presets.clear();
	g_presetsLoaded = qtrue;

	if ( len > 0 && buffer && len <= MFILE_MAX_BYTES )
	{
		std::vector<matBlock_t>	blocks;

		ParseText( (const char *)buffer, MFILE_PRESETS_PATH, blocks );

		for ( size_t b = 0; b < blocks.size(); b++ )
		{
			const matKV_t			*nameKey = FindKey( blocks[b], "preset" );
			matPreset_t				p;
			rtxMaterialOverride_t	ov;
			std::vector<matKV_t>	unused;

			if ( !nameKey )
				nameKey = FindKey( blocks[b], "shader" );

			if ( !nameKey || nameKey->vals.empty() || !ValidPresetName( nameKey->vals[0] ) )
			{
				Com_Printf( "material file: %s: preset block without a usable name (1 to %i of A-Z a-z 0-9 _ - .), ignored\n",
					MFILE_PRESETS_PATH, MFILE_PRESET_NAME - 1 );
				continue;
			}

			ReadKeys( blocks[b], nameKey, MFILE_PRESETS_PATH, ov, unused );

			for ( size_t k = 0; k < unused.size(); k++ )
				Com_Printf( "material file: %s: preset %s: key %s ignored\n", MFILE_PRESETS_PATH, nameKey->vals[0].c_str(), unused[k].key.c_str() );

			if ( !ov.fields || !RTX_MaterialEdit_Sanitize( &ov, &p.ov ) )
			{
				Com_Printf( "material file: %s: preset %s has no usable key, ignored\n", MFILE_PRESETS_PATH, nameKey->vals[0].c_str() );
				continue;
			}

			p.name = nameKey->vals[0];

			size_t n = 0;

			while ( n < g_presets.size() && Q_stricmp( g_presets[n].name.c_str(), p.name.c_str() ) )
				n++;

			if ( n < g_presets.size() )
			{
				Com_Printf( "material file: %s: preset %s appears twice, the last block wins\n", MFILE_PRESETS_PATH, p.name.c_str() );
				g_presets[n] = p;
			}
			else if ( (int)g_presets.size() < MFILE_MAX_PRESETS )
				g_presets.push_back( p );
			else
				Com_Printf( "material file: %s: more than %i presets, %s ignored\n", MFILE_PRESETS_PATH, MFILE_MAX_PRESETS, p.name.c_str() );
		}
	}
	else if ( len > MFILE_MAX_BYTES )
		Com_Printf( "material file: %s is larger than %i bytes, not read\n", MFILE_PRESETS_PATH, MFILE_MAX_BYTES );

	if ( buffer )
		ri.FS_FreeFile( buffer );

	if ( g_presets.empty() )
		DefaultPresets();
	else
		Com_Printf( "material file: %s: %i presets\n", MFILE_PRESETS_PATH, (int)g_presets.size() );
}

int RTX_MaterialFile_CountPresets( void )
{
	if ( !g_presetsLoaded )
		LoadPresets();

	return (int)g_presets.size();
}

qboolean RTX_MaterialFile_GetPreset( int i, char *name, int nameSize, rtxMaterialOverride_t *out )
{
	if ( i < 0 || i >= RTX_MaterialFile_CountPresets() )
		return qfalse;

	if ( name && nameSize > 0 )
		Q_strncpyz( name, g_presets[i].name.c_str(), nameSize );

	if ( out )
		*out = g_presets[i].ov;

	return qtrue;
}

void RTX_MaterialFile_Load( const char *mapname )
{
	if ( mapname != g_mapName )
		Q_strncpyz( g_mapName, mapname ? mapname : "", sizeof( g_mapName ) );

	RTX_MaterialEdit_ResetAll();

	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		g_kept[l].unknown.clear();
		g_kept[l].extra.clear();
	}

	LoadLayer( RTX_MAT_LAYER_GLOBAL );
	LoadLayer( RTX_MAT_LAYER_MAP );
	LoadPresets();
}

/*
=================
Save
=================
*/

// A number with at most four decimals.
static std::string Num( float v )
{
	char buf[48];

	Com_sprintf( buf, sizeof( buf ), "%.4f", v );

	std::string s = buf;

	while ( !s.empty() && s[s.size() - 1] == '0' )
		s.erase( s.size() - 1 );

	if ( !s.empty() && s[s.size() - 1] == '.' )
		s.erase( s.size() - 1 );

	return ( s == "-0" || s.empty() ) ? "0" : s;
}

static std::string Quote( const std::string &v )
{
	qboolean plain = (qboolean)!v.empty();

	for ( size_t i = 0; i < v.size(); i++ )
	{
		const char c = v[i];

		if ( c <= ' ' || c == '"' || c == '{' || c == '}' || c == '/' )
			plain = qfalse;
	}

	if ( plain )
		return v;

	std::string out = "\"";

	for ( size_t i = 0; i < v.size(); i++ )
		out += v[i] == '"' ? '\'' : v[i];

	return out + "\"";
}

static void PutKV( std::string &s, const matKV_t &kv )
{
	s += "\t" + Quote( kv.key );

	for ( size_t i = 0; i < kv.vals.size(); i++ )
		s += " " + Quote( kv.vals[i] );

	s += "\n";
}

static void PutBlock( std::string &s, const std::string &shader, const rtxMaterialOverride_t *ov, const std::vector<matKV_t> &extra )
{
	s += "{\n\tshader " + Quote( shader ) + "\n";

	if ( ov )
	{
		if ( ov->fields & RTX_MAT_F_KIND )			s += std::string( "\tkind " ) + g_kinds[ov->kind] + "\n";
		if ( ov->fields & RTX_MAT_F_ROUGHNESS )		s += "\troughness " + Num( ov->roughness ) + "\n";
		if ( ov->fields & RTX_MAT_F_METALNESS )		s += "\tmetalness " + Num( ov->metalness ) + "\n";
		if ( ov->fields & RTX_MAT_F_SPECULAR )		s += "\tspecular " + Num( ov->specular ) + "\n";
		if ( ov->fields & RTX_MAT_F_BUMP )			s += "\tbump " + Num( ov->bump ) + "\n";
		if ( ov->fields & RTX_MAT_F_ALBEDO )		s += "\talbedo " + Num( ov->albedo ) + "\n";
		if ( ov->fields & RTX_MAT_F_EMISSION )		s += "\temission " + Num( ov->emission ) + "\n";
		if ( ov->fields & RTX_MAT_F_TINT )
			s += "\ttint " + Num( ov->emissionTint[0] ) + " " + Num( ov->emissionTint[1] ) + " " + Num( ov->emissionTint[2] ) + "\n";
	}

	for ( size_t i = 0; i < extra.size(); i++ )
		PutKV( s, extra[i] );

	s += "}\n";
}

static std::string BuildText( int layer )
{
	static const std::vector<matKV_t>	none;
	std::string							s;
	const int							count = RTX_MaterialEdit_Count( layer );

	s = "version " + std::string( 1, (char)( '0' + MFILE_VERSION ) ) + "\n";

	for ( int i = 0; i < count; i++ )
	{
		char					name[MAX_QPATH];
		rtxMaterialOverride_t	ov;

		if ( !RTX_MaterialEdit_GetByIndex( layer, i, name, sizeof( name ), &ov ) )
			continue;

		std::map<std::string, matExtra_t>::const_iterator it = g_kept[layer].extra.find( Lower( name ) );

		s += "\n";
		PutBlock( s, name, &ov, it != g_kept[layer].extra.end() ? it->second.kv : none );
	}

	// Extra keys of a shader whose entry was removed stay in the file.
	for ( std::map<std::string, matExtra_t>::const_iterator it = g_kept[layer].extra.begin(); it != g_kept[layer].extra.end(); ++it )
	{
		if ( !RTX_MaterialEdit_Get( it->second.name.c_str(), layer, NULL ) )
		{
			s += "\n";
			PutBlock( s, it->second.name, NULL, it->second.kv );
		}
	}

	for ( size_t i = 0; i < g_kept[layer].unknown.size(); i++ )
	{
		s += "\n{\n";

		for ( size_t k = 0; k < g_kept[layer].unknown[i].kv.size(); k++ )
			PutKV( s, g_kept[layer].unknown[i].kv[k] );

		s += "}\n";
	}

	return s;
}

static qboolean WriteBytes( const char *path, const std::string &data )
{
	fileHandle_t f = ri.FS_FOpenFileWrite( path, qtrue );

	if ( !f )
		return qfalse;

	const int written = ri.FS_Write( data.data(), (int)data.size(), f );

	ri.FS_FCloseFile( f );

	return written == (int)data.size() ? qtrue : qfalse;
}

// Copies the file to <file>.bak when it exists. Gives qfalse on a write error.
static qboolean BackupLayer( int layer, const char *path )
{
	char	bak[MAX_QPATH];
	void	*old = NULL;

	if ( !LayerPath( layer, ".bak", bak, sizeof( bak ) ) )
		return qfalse;

	const long	len = ri.FS_ReadFile( path, &old );
	qboolean	ok = qtrue;

	if ( len > 0 && old )
		ok = WriteBytes( bak, std::string( (const char *)old, (size_t)len ) );

	if ( old )
		ri.FS_FreeFile( old );

	return ok;
}

static qboolean SaveLayer( int layer )
{
	char	path[MAX_QPATH];

	if ( !RTX_MaterialEdit_LayerChanged( layer ) )
		return qtrue;

	if ( !LayerPath( layer, "", path, sizeof( path ) ) )
		return qfalse;

	// An empty layer with no file gets no file.
	if ( RTX_MaterialEdit_Count( layer ) == 0 && g_kept[layer].extra.empty() && g_kept[layer].unknown.empty()
		&& ri.FS_ReadFile( path, NULL ) <= 0 )
	{
		RTX_MaterialEdit_ClearChanged( layer );
		return qtrue;
	}

	if ( !BackupLayer( layer, path ) )
	{
		Fail( "cannot write the backup of %s, file not saved", path );
		return qfalse;
	}

	if ( !WriteBytes( path, BuildText( layer ) ) )
	{
		Fail( "cannot write %s", path );
		return qfalse;
	}

	RTX_MaterialEdit_ClearChanged( layer );
	Com_Printf( "material file: %i overrides written to %s\n", RTX_MaterialEdit_Count( layer ), path );

	return qtrue;
}

qboolean RTX_MaterialFile_Save( int layer )
{
	if ( layer >= RTX_MAT_NUM_LAYERS )
	{
		Fail( "bad material layer %i", layer );
		return qfalse;
	}

	qboolean ok = qtrue;

	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		if ( ( layer < 0 || layer == l ) && !SaveLayer( l ) )
			ok = qfalse;
	}

	return ok;
}

/*
=================
Commands
=================
*/

static qboolean CommandReady( void )
{
	R_SyncRenderThread();

	if ( !RTX_LightEdit_IsReady() )
	{
		Com_Printf( "material file: RTX is not active\n" );
		return qfalse;
	}

	return qtrue;
}

// pt_mat_save [map|global|all]: writes the layers that changed.
void RTX_MaterialFile_Save_f( void )
{
	if ( !CommandReady() )
		return;

	int layer = -1;

	if ( ri.Cmd_Argc() > 1 && Q_stricmp( ri.Cmd_Argv( 1 ), "all" ) )
	{
		for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
		{
			if ( !Q_stricmp( ri.Cmd_Argv( 1 ), g_layerNames[l] ) )
				layer = l;
		}

		if ( layer < 0 )
		{
			Com_Printf( "usage: pt_mat_save [map|global|all]\n" );
			return;
		}
	}

	qboolean any = qfalse;

	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		if ( ( layer < 0 || layer == l ) && RTX_MaterialEdit_LayerChanged( l ) )
			any = qtrue;
	}

	if ( !any )
	{
		Com_Printf( "material file: no changes to save\n" );
		return;
	}

	RTX_MaterialFile_Save( layer );
}

// pt_mat_reload: drops the unsaved edits and reads both files again. As the light reload, no confirmation.
void RTX_MaterialFile_Reload_f( void )
{
	if ( !CommandReady() )
		return;

	if ( !g_mapName[0] )
	{
		Com_Printf( "material file: no map loaded\n" );
		return;
	}

	const int unsaved = RTX_MaterialEdit_CountUnsaved( RTX_MAT_LAYER_MAP ) + RTX_MaterialEdit_CountUnsaved( RTX_MAT_LAYER_GLOBAL );

	RTX_MaterialFile_Load( g_mapName );

	if ( unsaved > 0 )
		Com_Printf( S_COLOR_YELLOW "material file: %i unsaved material%s dropped (pt_mat_save writes them before a reload)\n", unsaved,
			unsaved == 1 ? "" : "s" );
}
