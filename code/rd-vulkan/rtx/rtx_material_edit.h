/*
===========================================================================
Copyright (C) 2026 OpenJK-SWGL contributors

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as published
by the Free Software Foundation.
===========================================================================
*/

// Material overrides of the RTX tracer, by shader name in a map layer and a global layer. Include after tr_local.h.
// A field of the map layer wins over the global layer. The render thread packs one GPU row per material.

#pragma once

// Layers, kinds, field bits, limits and rtxMaterialOverride_t are in the API header (version 8).
#include "rd-common/rtx_light_edit_api.h"

// GPU row: one uvec4 per material, all zero = no override. shaders/glsl/rtx/material_override.h must agree.
// x: kind bits 0-2, field bits 3-10, tint RGB565 bits 16-31. y, z, w: half pairs (rough, metal), (spec, bump), (albedo, emission).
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

// Store. Every change counts in RTX_MaterialEdit_Generation and RTX_LightEdit_Generation. Set replaces the
// entry (fields 0 removes it), clamps the values, refuses non-finite values, names >= MAX_QPATH and a full layer.
void		RTX_MaterialEdit_ResetAll( void );
qboolean	RTX_MaterialEdit_Set( const char *name, int layer, const rtxMaterialOverride_t *ov );
qboolean	RTX_MaterialEdit_Get( const char *name, int layer, rtxMaterialOverride_t *out );
qboolean	RTX_MaterialEdit_Reset( const char *name, int layer );
void		RTX_MaterialEdit_ResetLayer( int layer );
int			RTX_MaterialEdit_Count( int layer );
qboolean	RTX_MaterialEdit_GetByIndex( int layer, int i, char *name, int nameSize, rtxMaterialOverride_t *out );
int			RTX_MaterialEdit_Generation( void );
qboolean	RTX_MaterialEdit_LayerChanged( int layer );	// the entries differ from the last load or save
void		RTX_MaterialEdit_ClearChanged( int layer );	// after a load or a save of the layer: keeps the entries as saved
int			RTX_MaterialEdit_CountUnsaved( int layer );	// materials whose entry differs from the last load or save
const char	*RTX_MaterialEdit_LastError( void );

// Clamps the set values of an override as Set does. False with the last error on a non-finite value or a bad kind.
qboolean	RTX_MaterialEdit_Sanitize( const rtxMaterialOverride_t *in, rtxMaterialOverride_t *out );

// True when the shader casts light through the emissive list (its emission is the emissive factor).
qboolean	RTX_MaterialEdit_IsEmissiveListed( const char *name );

// API version 8 (rtx_light_edit.cpp wraps them with R_SyncRenderThread and the IsReady check).
qboolean	RTX_MaterialEdit_Describe( int shaderHint, const char *name, rtxMaterialDesc_t *out );
qboolean	RTX_MaterialEdit_PickName( int *shader, char *name, int nameSize );
void		RTX_MaterialEdit_SetHighlight( const char * const *names, int count );

// API version 11: the materials of these names get no override row and no pulse (A/B compare). Not an edit.
void		RTX_MaterialEdit_SetBypass( const char * const *names, int count );

// Tint of the light that the polygons of a material cast, from its row. O(1). 1 1 1 without a tint.
void		RTX_MaterialEdit_EmissionTint( const rtx_material_t *material, vec3_t out );

// Render thread. SetPick takes the readback material; PickShader gives the shader index under the
// crosshair, frame materials mapped to their shader, or -1.
void		RTX_MaterialEdit_SetPick( uint32_t readbackMaterial );
int			RTX_MaterialEdit_PickShader( void );

// Render thread, or main thread after R_SyncRenderThread. UpdateRows builds the rows when the store, the active
// materials or the emissive list change. UploadToStaging also fills the staging slot of the frame when it is dirty.
void		RTX_MaterialEdit_UpdateRows( void );
void		RTX_MaterialEdit_UploadToStaging( void );
void		RTX_MaterialEdit_MarkStagingDirty( void );
const uint32_t *RTX_MaterialEdit_Row( int index );

// Console commands.
void		RTX_MaterialEdit_List_f( void );
void		RTX_MaterialEdit_Set_f( void );
void		RTX_MaterialEdit_Reset_f( void );
void		RTX_MaterialEdit_Aim_f( void );
