/*
===========================================================================
Copyright (C) 2026 OpenJK-SWGL contributors

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as published
by the Free Software Foundation.
===========================================================================
*/

// Material overrides of the RTX tracer (rtx_material_edit.h). A layer is a vector plus a hash of lower-case names.
// The main thread changes the store after R_SyncRenderThread; the render thread reads it in UpdateRows.

#include "../tr_local.h"
#include "conversion.h"
#include "rtx_light_edit.h"
#include "rtx_light_emissive.h"
#include "rtx_material_edit.h"

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <ctype.h>
#include <stdarg.h>

struct matEntry_t {
	std::string				name;	// as given by the first Set
	rtxMaterialOverride_t	ov;
};

struct matLayer_t {
	std::vector<matEntry_t>					entries;
	std::unordered_map<std::string, int>	byKey;		// lower-case name -> index in entries
	qboolean								changed;	// entries differ from the last load or save
	std::unordered_map<std::string, rtxMaterialOverride_t>	saved;	// entries of the last load or save, by key
};

static matLayer_t	g_layers[RTX_MAT_NUM_LAYERS];
static int			g_generation = 0;
static int			g_pick = -1;
static char			g_lastError[128] = "";

static uint32_t		g_rows[MAX_PBR_MATERIALS][4];
static_assert( sizeof( g_rows ) == MAX_PBR_MATERIALS * 16, "one uvec4 per material" );
static_assert( sizeof( g_rows ) == RTX_MATERIAL_OVERRIDE_SIZE, "rows and GPU buffer differ" );

static qboolean		g_stagingDirty[VK_MAX_SWAPCHAIN_SIZE];
static qboolean		g_rowsValid = qfalse;
static int			g_rowsGeneration;
static uint32_t		g_rowsMaterials;
static int			g_rowsEmissiveGeneration;
static int			g_rowsEmissiveCount;
static int			g_rowsHighlightGeneration;

static std::unordered_set<std::string>	g_highlight;	// lower-case names
static int			g_highlightGeneration = 0;
static std::unordered_set<std::string>	g_bypass;		// lower-case names drawn without their overrides (A/B compare)
static int			g_bypassGeneration = 0;
static int			g_rowsBypassGeneration;

static const char * const g_kindNames[RTX_MATK_COUNT] = { "keep", "regular", "mirror", "glass", "water" };
static const char * const g_layerNames[RTX_MAT_NUM_LAYERS] = { "map", "global" };

static void SetError( const char *fmt, ... )
{
	va_list argptr;

	va_start( argptr, fmt );
	Q_vsnprintf( g_lastError, sizeof( g_lastError ), fmt, argptr );
	va_end( argptr );

	RTX_LightEdit_SetError( "%s", g_lastError );
}

const char *RTX_MaterialEdit_LastError( void )
{
	return g_lastError;
}

// Lower-case key of a name. False when the name is empty or too long.
static qboolean MakeKey( const char *name, std::string &key )
{
	if ( !name || !name[0] )
	{
		SetError( "no material name" );
		return qfalse;
	}

	const size_t len = strlen( name );

	if ( len >= MAX_QPATH )
	{
		SetError( "material name longer than %i characters", MAX_QPATH - 1 );
		return qfalse;
	}

	key.resize( len );

	for ( size_t i = 0; i < len; i++ )
		key[i] = (char)tolower( (unsigned char)name[i] );

	return qtrue;
}

static qboolean ValidLayer( int layer )
{
	if ( layer >= 0 && layer < RTX_MAT_NUM_LAYERS )
		return qtrue;

	SetError( "bad material layer %i", layer );
	return qfalse;
}

// True when the entries differ from the entries of the last load or save.
static qboolean DiffersFromSaved( const matLayer_t &l )
{
	if ( l.entries.size() != l.saved.size() )
		return qtrue;

	std::string key;

	for ( size_t i = 0; i < l.entries.size(); i++ )
	{
		MakeKey( l.entries[i].name.c_str(), key );

		std::unordered_map<std::string, rtxMaterialOverride_t>::const_iterator it = l.saved.find( key );

		if ( it == l.saved.end() || memcmp( &it->second, &l.entries[i].ov, sizeof( it->second ) ) )
			return qtrue;
	}

	return qfalse;
}

static void Changed( int layer )
{
	g_layers[layer].changed = DiffersFromSaved( g_layers[layer] );
	g_generation++;
	RTX_LightEdit_BumpGeneration();
}

static float ClampF( float lo, float v, float hi )
{
	return v < lo ? lo : v > hi ? hi : v;
}

// Clamps the set values; clears the values that are not set. False on a non-finite value or a bad kind.
static qboolean Sanitize( const rtxMaterialOverride_t *in, rtxMaterialOverride_t *out )
{
	rtxMaterialOverride_t o;

	Com_Memset( &o, 0, sizeof( o ) );
	o.fields = in->fields & RTX_MAT_F_ALL;

	const float values[] = { in->roughness, in->metalness, in->specular, in->bump, in->albedo, in->emission,
		in->emissionTint[0], in->emissionTint[1], in->emissionTint[2] };
	const int	bits[] = { RTX_MAT_F_ROUGHNESS, RTX_MAT_F_METALNESS, RTX_MAT_F_SPECULAR, RTX_MAT_F_BUMP, RTX_MAT_F_ALBEDO,
		RTX_MAT_F_EMISSION, RTX_MAT_F_TINT, RTX_MAT_F_TINT, RTX_MAT_F_TINT };

	for ( size_t i = 0; i < ARRAY_LEN( values ); i++ )
	{
		if ( ( o.fields & bits[i] ) && !std::isfinite( values[i] ) )
		{
			SetError( "material value is not a finite number" );
			return qfalse;
		}
	}

	if ( o.fields & RTX_MAT_F_KIND )
	{
		if ( in->kind < 0 || in->kind >= RTX_MATK_COUNT )
		{
			SetError( "bad material kind %i", in->kind );
			return qfalse;
		}

		o.kind = in->kind;
	}

	if ( o.fields & RTX_MAT_F_ROUGHNESS )	o.roughness = ClampF( 0.0f, in->roughness, 1.0f );
	if ( o.fields & RTX_MAT_F_METALNESS )	o.metalness = ClampF( 0.0f, in->metalness, 1.0f );
	if ( o.fields & RTX_MAT_F_SPECULAR )	o.specular = ClampF( 0.0f, in->specular, RTX_MAT_MAX_SPECULAR );
	if ( o.fields & RTX_MAT_F_BUMP )		o.bump = ClampF( 0.0f, in->bump, RTX_MAT_MAX_BUMP );
	if ( o.fields & RTX_MAT_F_ALBEDO )		o.albedo = ClampF( 0.0f, in->albedo, RTX_MAT_MAX_ALBEDO );
	if ( o.fields & RTX_MAT_F_EMISSION )	o.emission = ClampF( 0.0f, in->emission, RTX_MAT_MAX_EMISSION );

	if ( o.fields & RTX_MAT_F_TINT )
	{
		for ( int k = 0; k < 3; k++ )
			o.emissionTint[k] = ClampF( 0.0f, in->emissionTint[k], 1.0f );
	}

	*out = o;
	return qtrue;
}

qboolean RTX_MaterialEdit_Sanitize( const rtxMaterialOverride_t *in, rtxMaterialOverride_t *out )
{
	return Sanitize( in, out );
}

/*
=================
Store
=================
*/

void RTX_MaterialEdit_ResetAll( void )
{
	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		g_layers[l].entries.clear();
		g_layers[l].byKey.clear();
		g_layers[l].saved.clear();
		g_layers[l].changed = qfalse;
	}

	g_pick = -1;
	g_highlight.clear();
	g_highlightGeneration++;
	g_bypass.clear();
	g_bypassGeneration++;
	g_generation++;
	RTX_LightEdit_BumpGeneration();
}

void RTX_MaterialEdit_ResetLayer( int layer )
{
	if ( !ValidLayer( layer ) || g_layers[layer].entries.empty() )
		return;

	g_layers[layer].entries.clear();
	g_layers[layer].byKey.clear();
	Changed( layer );
}

static void RemoveAt( matLayer_t &l, int index )
{
	std::string key;

	MakeKey( l.entries[index].name.c_str(), key );
	l.byKey.erase( key );

	const int last = (int)l.entries.size() - 1;

	if ( index != last )
	{
		l.entries[index] = l.entries[last];
		MakeKey( l.entries[index].name.c_str(), key );
		l.byKey[key] = index;
	}

	l.entries.pop_back();
}

qboolean RTX_MaterialEdit_Set( const char *name, int layer, const rtxMaterialOverride_t *ov )
{
	std::string				key;
	rtxMaterialOverride_t	clean;

	if ( !ov || !ValidLayer( layer ) || !MakeKey( name, key ) || !Sanitize( ov, &clean ) )
		return qfalse;

	matLayer_t &l = g_layers[layer];
	std::unordered_map<std::string, int>::iterator it = l.byKey.find( key );

	if ( clean.fields == 0 )
	{
		if ( it != l.byKey.end() )
		{
			RemoveAt( l, it->second );
			Changed( layer );
		}

		return qtrue;
	}

	if ( it != l.byKey.end() )
	{
		matEntry_t &e = l.entries[it->second];

		if ( !memcmp( &e.ov, &clean, sizeof( clean ) ) )
			return qtrue;

		e.ov = clean;
		Changed( layer );
		return qtrue;
	}

	if ( (int)l.entries.size() >= MAX_PBR_MATERIALS )
	{
		SetError( "material table full" );
		return qfalse;
	}

	matEntry_t e;

	e.name = name;
	e.ov = clean;
	l.entries.push_back( e );
	l.byKey[key] = (int)l.entries.size() - 1;
	Changed( layer );

	return qtrue;
}

static const matEntry_t *Find( int layer, const std::string &key )
{
	const matLayer_t &l = g_layers[layer];

	if ( l.entries.empty() )
		return NULL;

	std::unordered_map<std::string, int>::const_iterator it = l.byKey.find( key );

	return it != l.byKey.end() ? &l.entries[it->second] : NULL;
}

qboolean RTX_MaterialEdit_Get( const char *name, int layer, rtxMaterialOverride_t *out )
{
	std::string key;

	if ( out )
		Com_Memset( out, 0, sizeof( *out ) );

	if ( !ValidLayer( layer ) || !MakeKey( name, key ) )
		return qfalse;

	const matEntry_t *e = Find( layer, key );

	if ( out && e )
		*out = e->ov;

	return e ? qtrue : qfalse;
}

qboolean RTX_MaterialEdit_Reset( const char *name, int layer )
{
	std::string key;

	if ( !ValidLayer( layer ) || !MakeKey( name, key ) )
		return qfalse;

	matLayer_t &l = g_layers[layer];
	std::unordered_map<std::string, int>::iterator it = l.byKey.find( key );

	if ( it == l.byKey.end() )
		return qtrue;

	RemoveAt( l, it->second );
	Changed( layer );

	return qtrue;
}

int RTX_MaterialEdit_Count( int layer )
{
	return layer >= 0 && layer < RTX_MAT_NUM_LAYERS ? (int)g_layers[layer].entries.size() : 0;
}

qboolean RTX_MaterialEdit_GetByIndex( int layer, int i, char *name, int nameSize, rtxMaterialOverride_t *out )
{
	if ( layer < 0 || layer >= RTX_MAT_NUM_LAYERS || i < 0 || i >= (int)g_layers[layer].entries.size() )
		return qfalse;

	const matEntry_t &e = g_layers[layer].entries[i];

	if ( name && nameSize > 0 )
		Q_strncpyz( name, e.name.c_str(), nameSize );

	if ( out )
		*out = e.ov;

	return qtrue;
}

int RTX_MaterialEdit_Generation( void )
{
	return g_generation;
}

qboolean RTX_MaterialEdit_LayerChanged( int layer )
{
	return layer >= 0 && layer < RTX_MAT_NUM_LAYERS ? g_layers[layer].changed : qfalse;
}

int RTX_MaterialEdit_CountUnsaved( int layer )
{
	if ( layer < 0 || layer >= RTX_MAT_NUM_LAYERS || !g_layers[layer].changed )
		return 0;

	const matLayer_t	&l = g_layers[layer];
	std::string			key;
	size_t				kept = 0;
	int					count = 0;

	for ( size_t i = 0; i < l.entries.size(); i++ )
	{
		if ( !MakeKey( l.entries[i].name.c_str(), key ) )
			continue;

		std::unordered_map<std::string, rtxMaterialOverride_t>::const_iterator it = l.saved.find( key );

		if ( it == l.saved.end() )
		{
			count++;
			continue;
		}
		kept++;
		if ( memcmp( &it->second, &l.entries[i].ov, sizeof( it->second ) ) )
			count++;
	}

	// Saved entries that the layer no longer has.
	return count + (int)( l.saved.size() - kept );
}

void RTX_MaterialEdit_ClearChanged( int layer )
{
	if ( layer < 0 || layer >= RTX_MAT_NUM_LAYERS )
		return;

	matLayer_t	&l = g_layers[layer];
	std::string	key;

	l.saved.clear();

	for ( size_t i = 0; i < l.entries.size(); i++ )
	{
		if ( MakeKey( l.entries[i].name.c_str(), key ) )
			l.saved[key] = l.entries[i].ov;
	}

	l.changed = qfalse;
}

qboolean RTX_MaterialEdit_IsEmissiveListed( const char *name )
{
	const int count = RTX_LightEmissive_NumListed();

	for ( int i = 0; i < count; i++ )
	{
		if ( !Q_stricmp( RTX_LightEmissive_ListedName( i ), name ) )
			return qtrue;
	}

	return qfalse;
}

void RTX_MaterialEdit_EmissionTint( const rtx_material_t *material, vec3_t out )
{
	if ( !material )
	{
		VectorSet( out, 1.0f, 1.0f, 1.0f );
		return;
	}

	const uint32_t index = material->index;

	if ( index >=(uint32_t)MAX_PBR_MATERIALS || !( g_rows[index][0] & RTX_MAT_ROW_TINT ) )
	{
		VectorSet( out, 1.0f, 1.0f, 1.0f );
		return;
	}

	// Same decode as material_override_tint in material_override.h.
	const uint32_t c = g_rows[index][0] >> RTX_MAT_ROW_TINT_SHIFT;

	VectorSet( out, (float)( c & 31u ) / 31.0f, (float)( ( c >> 5 ) & 63u ) / 63.0f, (float)( ( c >> 11 ) & 31u ) / 31.0f );
}

/*
=================
Pick
=================
*/

void RTX_MaterialEdit_SetPick( uint32_t readbackMaterial )
{
	if ( readbackMaterial == ~0u )
	{
		g_pick = -1;
		return;
	}

	uint32_t index = readbackMaterial & MATERIAL_INDEX_MASK;

	// A frame material is above the shaders: give the shader it is a frame of.
	if ( index >= (uint32_t)tr.numShaders )
	{
		const rtx_material_t *mat = vk_rtx_peek_material( index );

		index = mat ? mat->parent : 0;
	}

	const uint32_t limit = (uint32_t)MIN( tr.numShaders, MAX_PBR_MATERIALS );

	g_pick = ( index > 0 && index < limit && tr.shaders[index] ) ? (int)index : -1;
}

int RTX_MaterialEdit_PickShader( void )
{
	return g_pick;
}

qboolean RTX_MaterialEdit_PickName( int *shader, char *name, int nameSize )
{
	const int pick = g_pick >= 0 && g_pick < tr.numShaders && tr.shaders[g_pick] ? g_pick : -1;

	if ( shader )
		*shader = pick;

	if ( name && nameSize > 0 )
		Q_strncpyz( name, pick >= 0 ? tr.shaders[pick]->name : "", nameSize );

	return pick >= 0 ? qtrue : qfalse;
}

/*
=================
Highlight and description (API version 8)
=================
*/

void RTX_MaterialEdit_SetHighlight( const char * const *names, int count )
{
	std::unordered_set<std::string>	set;
	std::string						key;

	for ( int i = 0; names && i < count; i++ )
	{
		if ( names[i] && MakeKey( names[i], key ) )
			set.insert( key );
	}

	if ( set == g_highlight )
		return;

	g_highlight.swap( set );
	g_highlightGeneration++;
	RTX_LightEdit_BumpGeneration();
}

void RTX_MaterialEdit_SetBypass( const char * const *names, int count )
{
	std::unordered_set<std::string>	set;
	std::string						key;

	for ( int i = 0; names && i < count; i++ )
	{
		if ( names[i] && MakeKey( names[i], key ) )
			set.insert( key );
	}

	if ( set == g_bypass )
		return;

	g_bypass.swap( set );
	g_bypassGeneration++;
	RTX_LightEdit_BumpGeneration();
}

static qboolean Effective( const std::string &key, rtxMaterialOverride_t *out );

// RTX_MATK_* of a baked kind, or RTX_MATK_OTHER for a kind that an override does not replace.
static int BaseKind( const shader_t *shader, const rtx_material_t *mat )
{
	if ( shader->isSky || !mat )
		return shader->isSky ? RTX_MATK_OTHER : RTX_MATK_REGULAR;

	switch ( mat->flags & MATERIAL_KIND_MASK )
	{
	case MATERIAL_KIND_REGULAR:	return RTX_MATK_REGULAR;
	case MATERIAL_KIND_CHROME:	return RTX_MATK_MIRROR;
	case MATERIAL_KIND_GLASS:	return RTX_MATK_GLASS;
	case MATERIAL_KIND_WATER:	return RTX_MATK_WATER;
	}

	return RTX_MATK_OTHER;
}

qboolean RTX_MaterialEdit_Describe( int shaderHint, const char *name, rtxMaterialDesc_t *out )
{
	std::string key;

	if ( !out )
		return qfalse;

	Com_Memset( out, 0, sizeof( *out ) );
	out->shader = -1;
	out->emissiveIndex = -1;
	out->hasEmission = 1;

	if ( !MakeKey( name, key ) )
		return qfalse;

	Q_strncpyz( out->name, name, sizeof( out->name ) );

	// The hint (a picked index) first: R_FindShaderByName gives the first shader of the name, maybe one with no material.
	const shader_t *shader = NULL;

	if ( shaderHint >= 0 && shaderHint < tr.numShaders && tr.shaders[shaderHint] && !Q_stricmp( tr.shaders[shaderHint]->name, name ) )
		shader = tr.shaders[shaderHint];
	else
	{
		shader = R_FindShaderByName( name );

		if ( shader == tr.defaultShader && Q_stricmp( shader->name, name ) )
			shader = NULL;
	}

	if ( shader )
	{
		const rtx_material_t *mat = shader->index < MAX_PBR_MATERIALS ? vk_rtx_peek_material( (uint32_t)shader->index ) : NULL;

		out->shader = shader->index;
		out->active = mat ? 1 : 0;
		out->baseKind = BaseKind( shader, mat );
		out->hasNormalMap = mat && mat->normals ? 1 : 0;
		out->hasPhysicalMap = mat && mat->phyiscal ? 1 : 0;
		out->hasEmission = !mat || vk_rtx_material_emits( mat ) ? 1 : 0;
	}
	else
		out->baseKind = RTX_MATK_REGULAR;

	const int count = RTX_LightEmissive_NumListed();

	for ( int i = 0; i < count; i++ )
	{
		if ( !Q_stricmp( RTX_LightEmissive_ListedName( i ), name ) )
		{
			out->emissiveIndex = i;
			out->hasEmission = 1;
			break;
		}
	}

	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		const matEntry_t *e = Find( l, key );

		if ( e )
			out->layer[l] = e->ov;

		out->layerChanged[l] = g_layers[l].changed ? 1 : 0;
	}

	if ( Effective( key, &out->effective ) && out->emissiveIndex >= 0 )
	{
		out->effective.fields &= ~RTX_MAT_F_EMISSION;
		out->effective.emission = 0.0f;
	}

	return qtrue;
}

/*
=================
Rows
=================
*/

static uint32_t PackHalf2( float lo, float hi )
{
	return (uint32_t)floatToHalf( lo ) | ( (uint32_t)floatToHalf( hi ) << 16 );
}

static uint32_t PackTint565( const vec3_t tint )
{
	const uint32_t r = (uint32_t)( tint[0] * 31.0f + 0.5f );
	const uint32_t g = (uint32_t)( tint[1] * 63.0f + 0.5f );
	const uint32_t b = (uint32_t)( tint[2] * 31.0f + 0.5f );

	return ( r & 31u ) | ( ( g & 63u ) << 5 ) | ( ( b & 31u ) << 11 );
}

// Effective override of a key: each field from the map layer, else from the global layer.
static qboolean Effective( const std::string &key, rtxMaterialOverride_t *out )
{
	const matEntry_t *m = Find( RTX_MAT_LAYER_MAP, key );
	const matEntry_t *g = Find( RTX_MAT_LAYER_GLOBAL, key );

	if ( !m && !g )
		return qfalse;

	if ( !m || !g )
	{
		*out = m ? m->ov : g->ov;
		return qtrue;
	}

	*out = g->ov;
	out->fields = m->ov.fields | g->ov.fields;

	const int f = m->ov.fields;

	if ( f & RTX_MAT_F_KIND )		out->kind = m->ov.kind;
	if ( f & RTX_MAT_F_ROUGHNESS )	out->roughness = m->ov.roughness;
	if ( f & RTX_MAT_F_METALNESS )	out->metalness = m->ov.metalness;
	if ( f & RTX_MAT_F_SPECULAR )	out->specular = m->ov.specular;
	if ( f & RTX_MAT_F_BUMP )		out->bump = m->ov.bump;
	if ( f & RTX_MAT_F_ALBEDO )		out->albedo = m->ov.albedo;
	if ( f & RTX_MAT_F_EMISSION )	out->emission = m->ov.emission;
	if ( f & RTX_MAT_F_TINT )		VectorCopy( m->ov.emissionTint, out->emissionTint );

	return qtrue;
}

static void PackRow( const rtxMaterialOverride_t *ov, qboolean emissiveListed, uint32_t *row )
{
	int fields = ov->fields;

	// The emissive factor of the light editor already scales the emission of a listed shader.
	if ( emissiveListed )
		fields &= ~RTX_MAT_F_EMISSION;

	row[0] = ( (uint32_t)( fields & ( RTX_MAT_F_ALL & ~RTX_MAT_F_KIND ) ) ) << RTX_MAT_ROW_FIELD_SHIFT;

	if ( fields & RTX_MAT_F_KIND )
		row[0] |= (uint32_t)ov->kind & RTX_MAT_ROW_KIND_MASK;

	if ( fields & RTX_MAT_F_TINT )
		row[0] |= PackTint565( ov->emissionTint ) << RTX_MAT_ROW_TINT_SHIFT;

	row[1] = PackHalf2( ( fields & RTX_MAT_F_ROUGHNESS ) ? ov->roughness : 0.0f, ( fields & RTX_MAT_F_METALNESS ) ? ov->metalness : 0.0f );
	row[2] = PackHalf2( ( fields & RTX_MAT_F_SPECULAR ) ? ov->specular : 0.0f, ( fields & RTX_MAT_F_BUMP ) ? ov->bump : 0.0f );
	row[3] = PackHalf2( ( fields & RTX_MAT_F_ALBEDO ) ? ov->albedo : 0.0f, ( fields & RTX_MAT_F_EMISSION ) ? ov->emission : 0.0f );

	// An override that changes nothing (kind keep only, or emission of a listed shader) is no override.
	if ( row[0] == 0 )
		row[1] = row[2] = row[3] = 0;
}

void RTX_MaterialEdit_MarkStagingDirty( void )
{
	for ( int i = 0; i < VK_MAX_SWAPCHAIN_SIZE; i++ )
		g_stagingDirty[i] = qtrue;
}

void RTX_MaterialEdit_UpdateRows( void )
{
	const uint32_t	materials = vk_rtx_materials_changed();
	const int		emissiveGeneration = RTX_LightEmissive_Generation();
	const int		emissiveCount = RTX_LightEmissive_NumListed();

	if ( g_rowsValid && g_rowsGeneration == g_generation && g_rowsMaterials == materials
		&& g_rowsEmissiveGeneration == emissiveGeneration && g_rowsEmissiveCount == emissiveCount
		&& g_rowsHighlightGeneration == g_highlightGeneration && g_rowsBypassGeneration == g_bypassGeneration )
		return;

	g_rowsValid = qtrue;
	g_rowsGeneration = g_generation;
	g_rowsMaterials = materials;
	g_rowsEmissiveGeneration = emissiveGeneration;
	g_rowsEmissiveCount = emissiveCount;
	g_rowsHighlightGeneration = g_highlightGeneration;
	g_rowsBypassGeneration = g_bypassGeneration;

	Com_Memset( g_rows, 0, sizeof( g_rows ) );
	RTX_MaterialEdit_MarkStagingDirty();

	if ( g_layers[RTX_MAT_LAYER_MAP].entries.empty() && g_layers[RTX_MAT_LAYER_GLOBAL].entries.empty() && g_highlight.empty() )
		return;

	std::unordered_set<std::string>	emissive;
	std::string						key;

	for ( int i = 0; i < emissiveCount; i++ )
	{
		if ( MakeKey( RTX_LightEmissive_ListedName( i ), key ) )
			emissive.insert( key );
	}

	// Shader materials. The row index is the shader index, before the remap.
	const int numShaders = MIN( tr.numShaders, MAX_PBR_MATERIALS );

	for ( int i = 0; i < numShaders; i++ )
	{
		const rtx_material_t	*mat = vk_rtx_peek_material( (uint32_t)i );
		const shader_t			*shader = tr.shaders[i];
		rtxMaterialOverride_t	ov;

		if ( !mat || mat->parent || !shader || !MakeKey( shader->name, key ) )
			continue;

		// A/B compare: the row stays zero, no override and no pulse.
		if ( !g_bypass.empty() && g_bypass.count( key ) )
			continue;

		if ( Effective( key, &ov ) )
			PackRow( &ov, emissive.count( key ) ? qtrue : qfalse, g_rows[i] );

		if ( !g_highlight.empty() && g_highlight.count( key ) )
			g_rows[i][0] |= RTX_MAT_ROW_HIGHLIGHT;
	}

	// Frame materials take the row of their shader.
	for ( int i = 0; i < MAX_PBR_MATERIALS; i++ )
	{
		const rtx_material_t *mat = vk_rtx_peek_material( (uint32_t)i );

		if ( mat && mat->parent && mat->parent < (uint32_t)MAX_PBR_MATERIALS )
			Com_Memcpy( g_rows[i], g_rows[mat->parent], sizeof( g_rows[i] ) );
	}
}

void RTX_MaterialEdit_UploadToStaging( void )
{
	RTX_MaterialEdit_UpdateRows();

	const uint32_t	slot = vk.current_frame_index;
	vkbuffer_t		*staging = vk.buf_material_override_staging + slot;

	if ( slot >= VK_MAX_SWAPCHAIN_SIZE || !g_stagingDirty[slot] || staging->buffer == VK_NULL_HANDLE )
		return;

	void *mapped = buffer_map( staging );

	Com_Memcpy( mapped, g_rows, sizeof( g_rows ) );
	buffer_unmap( staging );

	g_stagingDirty[slot] = qfalse;
}

const uint32_t *RTX_MaterialEdit_Row( int index )
{
	return index >= 0 && index < MAX_PBR_MATERIALS ? g_rows[index] : NULL;
}

/*
=================
Console commands
=================
*/

// R_SyncRenderThread, then the RTX check. False with a message when the tracer is not active.
static qboolean CommandReady( void )
{
	R_SyncRenderThread();

	if ( !RTX_LightEdit_IsReady() )
	{
		Com_Printf( "material edit: RTX is not active\n" );
		return qfalse;
	}

	return qtrue;
}

// Layer of an argument "map" or "global", or -1.
static int ParseLayer( const char *s )
{
	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		if ( !Q_stricmp( s, g_layerNames[l] ) )
			return l;
	}

	return -1;
}

// Name of an argument, "aim" for the shader under the crosshair. NULL with a message.
static const char *ResolveName( const char *arg )
{
	if ( Q_stricmp( arg, "aim" ) )
		return arg;

	const int shader = RTX_MaterialEdit_PickShader();

	if ( shader < 0 )
	{
		Com_Printf( "material edit: no material under the crosshair\n" );
		return NULL;
	}

	return tr.shaders[shader]->name;
}

static void PrintOverride( const char *name, int layer, const rtxMaterialOverride_t *ov )
{
	char line[512];

	Com_sprintf( line, sizeof( line ), "%-7s %s:", g_layerNames[layer], name );

	if ( ov->fields & RTX_MAT_F_KIND )		Q_strcat( line, sizeof( line ), va( " kind %s", g_kindNames[ov->kind] ) );
	if ( ov->fields & RTX_MAT_F_ROUGHNESS )	Q_strcat( line, sizeof( line ), va( " roughness %g", ov->roughness ) );
	if ( ov->fields & RTX_MAT_F_METALNESS )	Q_strcat( line, sizeof( line ), va( " metalness %g", ov->metalness ) );
	if ( ov->fields & RTX_MAT_F_SPECULAR )	Q_strcat( line, sizeof( line ), va( " specular %g", ov->specular ) );
	if ( ov->fields & RTX_MAT_F_BUMP )		Q_strcat( line, sizeof( line ), va( " bump %g", ov->bump ) );
	if ( ov->fields & RTX_MAT_F_ALBEDO )	Q_strcat( line, sizeof( line ), va( " albedo %g", ov->albedo ) );
	if ( ov->fields & RTX_MAT_F_EMISSION )	Q_strcat( line, sizeof( line ), va( " emission %g", ov->emission ) );
	if ( ov->fields & RTX_MAT_F_TINT )		Q_strcat( line, sizeof( line ), va( " tint %g %g %g", ov->emissionTint[0], ov->emissionTint[1], ov->emissionTint[2] ) );

	Com_Printf( "%s\n", line );
}

// pt_mat_list [filter]: the overrides of both layers and the GPU rows of their shaders.
void RTX_MaterialEdit_List_f( void )
{
	if ( !CommandReady() )
		return;

	const char *filter = ri.Cmd_Argc() > 1 ? ri.Cmd_Argv( 1 ) : "";
	int			shown = 0;

	RTX_MaterialEdit_UpdateRows();

	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		for ( int i = 0; i < (int)g_layers[l].entries.size(); i++ )
		{
			const matEntry_t &e = g_layers[l].entries[i];

			if ( filter[0] && !Q_stristr( e.name.c_str(), filter ) )
				continue;

			PrintOverride( e.name.c_str(), l, &e.ov );
			shown++;

			const int numShaders = MIN( tr.numShaders, MAX_PBR_MATERIALS );

			for ( int s = 0; s < numShaders; s++ )
			{
				if ( !tr.shaders[s] || Q_stricmp( tr.shaders[s]->name, e.name.c_str() ) )
					continue;

				const uint32_t *row = g_rows[s];

				Com_Printf( "        row %4i: %08x %08x %08x %08x%s\n", s, row[0], row[1], row[2], row[3],
					vk_rtx_peek_material( (uint32_t)s ) ? "" : " (material not active)" );
			}
		}
	}

	Com_Printf( "%i listed; overrides: %i map, %i global%s%s\n", shown,
		(int)g_layers[RTX_MAT_LAYER_MAP].entries.size(), (int)g_layers[RTX_MAT_LAYER_GLOBAL].entries.size(),
		g_layers[RTX_MAT_LAYER_MAP].changed ? ", map layer changed" : "",
		g_layers[RTX_MAT_LAYER_GLOBAL].changed ? ", global layer changed" : "" );
}

// pt_mat_set <name|aim> <key> <value> [map|global]. Keys: kind (keep regular mirror glass water),
// roughness, metalness, specular, bump, albedo, emission, tint <r> <g> <b>. The value "keep" clears the field.
void RTX_MaterialEdit_Set_f( void )
{
	if ( !CommandReady() )
		return;

	int argc = ri.Cmd_Argc();
	int layer = RTX_MAT_LAYER_MAP;

	if ( argc >= 5 && ParseLayer( ri.Cmd_Argv( argc - 1 ) ) >= 0 )
	{
		layer = ParseLayer( ri.Cmd_Argv( argc - 1 ) );
		argc--;
	}

	if ( argc < 4 )
	{
		Com_Printf( "usage: pt_mat_set <name|aim> <kind|roughness|metalness|specular|bump|albedo|emission|tint> <value|keep> [map|global]\n" );
		return;
	}

	const char *name = ResolveName( ri.Cmd_Argv( 1 ) );

	if ( !name )
		return;

	const char				*key = ri.Cmd_Argv( 2 );
	const char				*value = ri.Cmd_Argv( 3 );
	const qboolean			keep = (qboolean)!Q_stricmp( value, "keep" );
	rtxMaterialOverride_t	ov;
	int						bit = 0;
	float					*target = NULL;

	RTX_MaterialEdit_Get( name, layer, &ov );

	if ( !Q_stricmp( key, "kind" ) )
	{
		bit = RTX_MAT_F_KIND;

		if ( !keep )
		{
			int k;

			for ( k = 0; k < RTX_MATK_COUNT && Q_stricmp( value, g_kindNames[k] ); k++ )
				;

			if ( k == RTX_MATK_COUNT )
			{
				Com_Printf( "material edit: unknown kind %s (keep regular mirror glass water)\n", value );
				return;
			}

			ov.kind = k;
		}
	}
	else if ( !Q_stricmp( key, "roughness" ) )	{ bit = RTX_MAT_F_ROUGHNESS;	target = &ov.roughness; }
	else if ( !Q_stricmp( key, "metalness" ) )	{ bit = RTX_MAT_F_METALNESS;	target = &ov.metalness; }
	else if ( !Q_stricmp( key, "specular" ) )	{ bit = RTX_MAT_F_SPECULAR;		target = &ov.specular; }
	else if ( !Q_stricmp( key, "bump" ) )		{ bit = RTX_MAT_F_BUMP;			target = &ov.bump; }
	else if ( !Q_stricmp( key, "albedo" ) )		{ bit = RTX_MAT_F_ALBEDO;		target = &ov.albedo; }
	else if ( !Q_stricmp( key, "emission" ) )	{ bit = RTX_MAT_F_EMISSION;		target = &ov.emission; }
	else if ( !Q_stricmp( key, "tint" ) )
	{
		bit = RTX_MAT_F_TINT;

		if ( !keep )
		{
			if ( argc < 6 )
			{
				Com_Printf( "usage: pt_mat_set <name|aim> tint <r> <g> <b> [map|global]\n" );
				return;
			}

			for ( int k = 0; k < 3; k++ )
				ov.emissionTint[k] = (float)atof( ri.Cmd_Argv( 3 + k ) );
		}
	}
	else
	{
		Com_Printf( "material edit: unknown key %s\n", key );
		return;
	}

	if ( bit == RTX_MAT_F_EMISSION && !keep && RTX_MaterialEdit_IsEmissiveListed( name ) )
	{
		Com_Printf( "material edit: %s casts light; use pt_ledit_emissive_scale for its emission\n", name );
		return;
	}

	if ( ( bit == RTX_MAT_F_EMISSION || bit == RTX_MAT_F_TINT ) && !keep )
	{
		rtxMaterialDesc_t d;

		if ( RTX_MaterialEdit_Describe( -1, name, &d ) && !d.hasEmission )
		{
			Com_Printf( "material edit: %s has no emission; emission and tint do nothing\n", name );
			return;
		}
	}

	if ( keep )
		ov.fields &= ~bit;
	else
	{
		if ( target )
			*target = (float)atof( value );

		ov.fields |= bit;
	}

	if ( !RTX_MaterialEdit_Set( name, layer, &ov ) )
	{
		Com_Printf( "material edit: %s\n", g_lastError );
		return;
	}

	if ( RTX_MaterialEdit_Get( name, layer, &ov ) )
		PrintOverride( name, layer, &ov );
	else
		Com_Printf( "%s: no %s override\n", name, g_layerNames[layer] );
}

// pt_mat_reset <name|aim|all> [map|global]: removes the override of a name, or all overrides of the layer.
void RTX_MaterialEdit_Reset_f( void )
{
	if ( !CommandReady() )
		return;

	const int argc = ri.Cmd_Argc();

	if ( argc < 2 || argc > 3 )
	{
		Com_Printf( "usage: pt_mat_reset <name|aim|all> [map|global]\n" );
		return;
	}

	int layer = RTX_MAT_LAYER_MAP;

	if ( argc == 3 )
	{
		layer = ParseLayer( ri.Cmd_Argv( 2 ) );

		if ( layer < 0 )
		{
			Com_Printf( "material edit: layer is map or global\n" );
			return;
		}
	}

	if ( !Q_stricmp( ri.Cmd_Argv( 1 ), "all" ) )
	{
		const int count = RTX_MaterialEdit_Count( layer );

		RTX_MaterialEdit_ResetLayer( layer );
		Com_Printf( "%i %s material overrides removed\n", count, g_layerNames[layer] );
		return;
	}

	const char *name = ResolveName( ri.Cmd_Argv( 1 ) );

	if ( !name )
		return;

	if ( !RTX_MaterialEdit_Get( name, layer, NULL ) )
	{
		Com_Printf( "%s: no %s override\n", name, g_layerNames[layer] );
		return;
	}

	if ( !RTX_MaterialEdit_Reset( name, layer ) )
		Com_Printf( "material edit: %s\n", g_lastError );
	else
		Com_Printf( "%s: %s override removed\n", name, g_layerNames[layer] );
}

// pt_mat_aim: the material under the crosshair and its overrides.
void RTX_MaterialEdit_Aim_f( void )
{
	if ( !CommandReady() )
		return;

	const int shader = RTX_MaterialEdit_PickShader();

	if ( shader < 0 )
	{
		Com_Printf( "material edit: no material under the crosshair\n" );
		return;
	}

	const char				*name = tr.shaders[shader]->name;
	rtxMaterialOverride_t	ov;
	qboolean				any = qfalse;

	Com_Printf( "aim: shader %i %s%s\n", shader, name, RTX_MaterialEdit_IsEmissiveListed( name ) ? " (casts light)" : "" );

	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		if ( RTX_MaterialEdit_Get( name, l, &ov ) )
		{
			PrintOverride( name, l, &ov );
			any = qtrue;
		}
	}

	if ( !any )
		Com_Printf( "no override\n" );
}
