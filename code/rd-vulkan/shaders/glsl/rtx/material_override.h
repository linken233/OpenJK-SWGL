// ========================================================================== //
// Material overrides of the surface editor: one uvec4 per material index.
// A zero row changes nothing. rtx_material_edit.h packs the rows.
// ========================================================================== //

#ifndef _MATERIAL_OVERRIDE_H_
#define _MATERIAL_OVERRIDE_H_

// x: bits 0-2 kind, bits 3-10 field bits, bits 16-31 tint as RGB565 (red in the low bits).
// y, z, w: half pairs (roughness, metalness), (specular, bump), (albedo, emission).
#define MATERIAL_OVERRIDE_KIND_MASK		0x7u
#define MATERIAL_OVERRIDE_ROUGHNESS		(1u << 3)
#define MATERIAL_OVERRIDE_METALNESS		(1u << 4)
#define MATERIAL_OVERRIDE_SPECULAR		(1u << 5)
#define MATERIAL_OVERRIDE_BUMP			(1u << 6)
#define MATERIAL_OVERRIDE_ALBEDO		(1u << 7)
#define MATERIAL_OVERRIDE_EMISSION		(1u << 8)
#define MATERIAL_OVERRIDE_TINT			(1u << 9)
#define MATERIAL_OVERRIDE_HIGHLIGHT		(1u << 10)
#define MATERIAL_OVERRIDE_TINT_SHIFT	16

// Row kinds (RTX_MATK_*).
#define MATERIAL_OVERRIDE_KIND_REGULAR	1u
#define MATERIAL_OVERRIDE_KIND_MIRROR	2u
#define MATERIAL_OVERRIDE_KIND_GLASS	3u
#define MATERIAL_OVERRIDE_KIND_WATER	4u

layout( set = VERTEX_BUFFER_DESC_SET_IDX, binding = BINDING_OFFSET_MATERIAL_OVERRIDE, std430 ) readonly buffer MATERIAL_OVERRIDE_BUFFER {
	uvec4 rows[MAX_PBR_MATERIALS];
} material_override;

// The row of the material index, before the remap (the index of the readback).
uvec4 get_material_override( uint material_id )
{
	return material_override.rows[material_id & MATERIAL_INDEX_MASK];
}

// The kind of the row replaces only a REGULAR, CHROME, GLASS or WATER kind. Bits 0-27 do not change.
uint apply_material_override_kind( uint material_id )
{
	uint kind = get_material_override( material_id ).x & MATERIAL_OVERRIDE_KIND_MASK;

	if ( kind == 0u )
		return material_id;

	uint base = material_id & MATERIAL_KIND_MASK;

	if ( base != MATERIAL_KIND_REGULAR && base != MATERIAL_KIND_CHROME && base != MATERIAL_KIND_GLASS && base != MATERIAL_KIND_WATER )
		return material_id;

	uint new_kind;

	if ( kind == MATERIAL_OVERRIDE_KIND_REGULAR )
		new_kind = MATERIAL_KIND_REGULAR;
	else if ( kind == MATERIAL_OVERRIDE_KIND_MIRROR )
		new_kind = MATERIAL_KIND_CHROME;
	else if ( kind == MATERIAL_OVERRIDE_KIND_GLASS )
		new_kind = MATERIAL_KIND_GLASS;
	else if ( kind == MATERIAL_OVERRIDE_KIND_WATER )
		new_kind = MATERIAL_KIND_WATER;
	else
		return material_id;

	return ( material_id & ~MATERIAL_KIND_MASK ) | new_kind;
}

void apply_material_override_albedo( inout MaterialInfo minfo, uvec4 ov )
{
	if ( ( ov.x & MATERIAL_OVERRIDE_ALBEDO ) != 0u )
		minfo.base_factor *= unpackHalf2x16( ov.w ).x;
}

// RTX_MaterialEdit_EmissionTint decodes the tint with the same formula.
vec3 material_override_tint( uint x )
{
	uint c = x >> MATERIAL_OVERRIDE_TINT_SHIFT;

	return vec3( float( c & 31u ) / 31.0, float( ( c >> 5 ) & 63u ) / 63.0, float( ( c >> 11 ) & 31u ) / 31.0 );
}

bool has_material_override_emission( uvec4 ov )
{
	return ( ov.x & ( MATERIAL_OVERRIDE_EMISSION | MATERIAL_OVERRIDE_TINT ) ) != 0u;
}

// Emission factor times tint. Call only when has_material_override_emission is true.
vec3 material_override_emission( uvec4 ov )
{
	vec3 f = vec3( 1.0 );

	if ( ( ov.x & MATERIAL_OVERRIDE_EMISSION ) != 0u )
		f *= unpackHalf2x16( ov.w ).y;

	if ( ( ov.x & MATERIAL_OVERRIDE_TINT ) != 0u )
		f *= material_override_tint( ov.x );

	return f;
}

// Pulsing emission of the material that the editor selects. Primary rays only.
vec3 material_override_highlight( uint material_id )
{
	if ( ( get_material_override( material_id ).x & MATERIAL_OVERRIDE_HIGHLIGHT ) == 0u )
		return vec3( 0.0 );

	// global_ubo.time is in milliseconds: one pulse each second.
	float pulse = 0.5 + 0.5 * sin( mod( global_ubo.time, 1000.0 ) * ( 2.0 * M_PI / 1000.0 ) );

	return screen_to_hdr_color( vec3( 0.1, 0.35, 0.6 ) * pulse );
}

#endif // _MATERIAL_OVERRIDE_H_
