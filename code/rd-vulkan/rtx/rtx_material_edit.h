/*
===========================================================================
Copyright (C) 2026 OpenJK-SWGL contributors

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as published
by the Free Software Foundation.
===========================================================================
*/

// Material overrides of the RTX tracer. Include after tr_local.h.
//
// An override is keyed by shader name (case-insensitive) and is in one of two layers. A field set in
// the map layer wins over the global layer. A field set in neither layer keeps the tracer value.
// The render thread packs the effective values into one GPU row per material (BINDING_OFFSET_MATERIAL_OVERRIDE).

#pragma once

enum {
	RTX_MAT_LAYER_MAP,
	RTX_MAT_LAYER_GLOBAL,
	RTX_MAT_NUM_LAYERS
};

// Values of rtxMaterialOverride_t::kind and of the row kind bits.
enum {
	RTX_MATK_KEEP,		// the kind of the tracer
	RTX_MATK_REGULAR,
	RTX_MATK_MIRROR,	// MATERIAL_KIND_CHROME
	RTX_MATK_GLASS,
	RTX_MATK_WATER,
	RTX_MATK_COUNT
};

// rtxMaterialOverride_t::fields
#define RTX_MAT_F_ROUGHNESS		0x01
#define RTX_MAT_F_METALNESS		0x02
#define RTX_MAT_F_SPECULAR		0x04
#define RTX_MAT_F_BUMP			0x08
#define RTX_MAT_F_ALBEDO		0x10
#define RTX_MAT_F_EMISSION		0x20
#define RTX_MAT_F_TINT			0x40
#define RTX_MAT_F_KIND			0x80
#define RTX_MAT_F_ALL			0xff

// Limits of the values.
#define RTX_MAT_MAX_SPECULAR	4.0f
#define RTX_MAT_MAX_BUMP		4.0f
#define RTX_MAT_MAX_ALBEDO		4.0f
#define RTX_MAT_MAX_EMISSION	100.0f

typedef struct {
	int		fields;			// RTX_MAT_F_* bits: the values that are set; 0 = no override
	int		kind;			// RTX_MATK_*, read only with RTX_MAT_F_KIND
	float	roughness;		// 0..1, absolute
	float	metalness;		// 0..1, absolute
	float	specular;		// 0..4, factor on the dielectric F0
	float	bump;			// 0..4, normal map strength
	float	albedo;			// 0..4, base colour factor
	float	emission;		// 0..100, factor on the emission of the surface
	vec3_t	emissionTint;	// 0..1
} rtxMaterialOverride_t;

// GPU row: one uvec4 per material, all zero = no override. shaders/glsl/rtx/material_override.h must agree.
// x: bits 0-2 kind (RTX_MATK_*), bits 3-10 field mask, bits 16-31 tint as RGB565 (red in the low bits).
// y: half roughness, half metalness << 16. z: half specular, half bump << 16. w: half albedo, half emission << 16.
#define RTX_MAT_ROW_KIND_MASK		0x7u
#define RTX_MAT_ROW_FIELD_SHIFT		3			// fields & 0x7f (no kind bit) shifted by this
#define RTX_MAT_ROW_ROUGHNESS		( 1u << 3 )
#define RTX_MAT_ROW_METALNESS		( 1u << 4 )
#define RTX_MAT_ROW_SPECULAR		( 1u << 5 )
#define RTX_MAT_ROW_BUMP			( 1u << 6 )
#define RTX_MAT_ROW_ALBEDO			( 1u << 7 )
#define RTX_MAT_ROW_EMISSION		( 1u << 8 )
#define RTX_MAT_ROW_TINT			( 1u << 9 )
#define RTX_MAT_ROW_HIGHLIGHT		( 1u << 10 )
#define RTX_MAT_ROW_TINT_SHIFT		16
#define RTX_MATERIAL_OVERRIDE_SIZE	( MAX_PBR_MATERIALS * 4 * sizeof(uint32_t) )

// Store. Every change counts in RTX_MaterialEdit_Generation and RTX_LightEdit_Generation.
// Set replaces the entry of the name in the layer (fields 0 removes it), clamps the values and
// refuses non-finite values, names of MAX_QPATH or more characters and a full layer.
void		RTX_MaterialEdit_ResetAll( void );
qboolean	RTX_MaterialEdit_Set( const char *name, int layer, const rtxMaterialOverride_t *ov );
qboolean	RTX_MaterialEdit_Get( const char *name, int layer, rtxMaterialOverride_t *out );
qboolean	RTX_MaterialEdit_Reset( const char *name, int layer );
void		RTX_MaterialEdit_ResetLayer( int layer );
int			RTX_MaterialEdit_Count( int layer );
qboolean	RTX_MaterialEdit_GetByIndex( int layer, int i, char *name, int nameSize, rtxMaterialOverride_t *out );
int			RTX_MaterialEdit_Generation( void );
qboolean	RTX_MaterialEdit_LayerChanged( int layer );
const char	*RTX_MaterialEdit_LastError( void );

// True when the shader casts light through the emissive list (its emission is the emissive factor).
qboolean	RTX_MaterialEdit_IsEmissiveListed( const char *name );

// Tint of the light that the polygons of a material cast. O(1). 1 1 1 in this version.
void		RTX_MaterialEdit_EmissionTint( const rtx_material_t *material, vec3_t out );

// Render thread. SetPick takes the readback material; PickShader gives the shader index under the
// crosshair, frame materials mapped to their shader, or -1.
void		RTX_MaterialEdit_SetPick( uint32_t readbackMaterial );
int			RTX_MaterialEdit_PickShader( void );

// Render thread (or the main thread after R_SyncRenderThread). UpdateRows builds the rows again
// when the store, the active materials or the emissive list changed. UploadToStaging also copies
// the rows into the staging buffer of the current frame when that slot is out of date.
void		RTX_MaterialEdit_UpdateRows( void );
void		RTX_MaterialEdit_UploadToStaging( void );
void		RTX_MaterialEdit_MarkStagingDirty( void );
const uint32_t *RTX_MaterialEdit_Row( int index );

// Console commands.
void		RTX_MaterialEdit_List_f( void );
void		RTX_MaterialEdit_Set_f( void );
void		RTX_MaterialEdit_Reset_f( void );
void		RTX_MaterialEdit_Aim_f( void );
