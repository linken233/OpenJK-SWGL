// Light edit mode: surface mode. Tools 1, 5 and 8 act on the material overrides of the RTX tracer.
// A material is a shader name. The renderer keeps a map layer and a global layer; the editor writes to one (the scope).

#include "cg_headers.h"
#include "cg_lightedit.h"
#include "cg_lightedit_local.h"

#include <vector>
#include <math.h>
#include <ctype.h>

#define LEDIT_MAT_NAME_SHOWN	44
#define LEDIT_MAT_PANEL_LINES	20
#define LEDIT_MAT_MIRROR_ROUGH	0.02f	// MAX_MIRROR_ROUGHNESS of the tracer: a mirror needs less
#define LEDIT_MAT_EMI_MIN_UP	0.01f	// an emission of 0 steps up from here

typedef struct {
	char	name[RTX_MAT_NAME_LEN];
	int		shader;		// shader index for GetMaterial, -1 when not known
} ledMatRef_t;

static qboolean					s_matMode = qfalse;
static std::vector<ledMatRef_t>	s_matSel;					// selected materials; the last one is the primary
static ledMatRef_t				s_matAim;					// material under the crosshair, empty name for none
static int						s_matProp = LEMP_ROUGHNESS;
static int						s_matLayer = RTX_MAT_LAYER_MAP;	// layer that the editor writes to
static std::vector<ledMatRef_t>	s_matHlPushed;				// names given to SetMaterialHighlight
static qboolean					s_matHlValid = qtrue;		// the renderer has s_matHlPushed
static std::vector<ledMatRef_t>	s_matEntryTargets;
static int						s_matEntryProp = LEMP_ROUGHNESS;

static const char	*s_matPropNames[LEMP_NUM] = {
	"kind", "roughness", "metalness", "specular", "bump", "albedo", "emission", "tint hue", "tint saturation", "scope"
};
static const char	*s_matKindNames[RTX_MATK_COUNT] = { "keep", "regular", "mirror", "glass", "water" };
static const char	*s_matLayerNames[RTX_MAT_NUM_LAYERS] = { "map", "global" };

static const vec4_t	colMatPanel		= { 0.00f, 0.00f, 0.00f, 0.45f };
static const vec4_t	colMatText		= { 1.00f, 1.00f, 1.00f, 1.0f };
static const vec4_t	colMatGrey		= { 0.60f, 0.60f, 0.60f, 1.0f };
static const vec4_t	colMatActive	= { 1.00f, 0.90f, 0.20f, 1.0f };
static const vec4_t	colMatSet		= { 1.00f, 0.55f, 0.10f, 1.0f };

void LE_MatInit( void )
{
	// The map load removed the highlight and the overrides in the renderer.
	s_matMode = qfalse;
	s_matSel.clear();
	memset( &s_matAim, 0, sizeof( s_matAim ) );
	s_matAim.shader = -1;
	s_matProp = LEMP_ROUGHNESS;
	s_matLayer = RTX_MAT_LAYER_MAP;
	s_matHlPushed.clear();
	s_matHlValid = qtrue;
	s_matEntryTargets.clear();
}

qboolean LE_MatMode( void )
{
	return s_matMode;
}

const char *LE_MatScopeName( void )
{
	return s_matLayerNames[s_matLayer];
}

static const char *LE_MatKindName( int kind )
{
	if ( kind >= 0 && kind < RTX_MATK_COUNT )
	{
		return s_matKindNames[kind];
	}
	return "other";
}

// Name cut at the start so that it fits the panel.
static const char *LE_MatShort( const char *name )
{
	const int	len = (int)strlen( name );

	return len > LEDIT_MAT_NAME_SHOWN ? va( "~%s", name + len - ( LEDIT_MAT_NAME_SHOWN - 1 ) ) : name;
}

static void LE_MatRef( ledMatRef_t *r, const char *name, int shader )
{
	Q_strncpyz( r->name, name, sizeof( r->name ) );
	r->shader = shader;
}

static int LE_MatSelFind( const char *name )
{
	for ( size_t i = 0; i < s_matSel.size(); i++ )
	{
		if ( !Q_stricmp( s_matSel[i].name, name ) )
		{
			return (int)i;
		}
	}
	return -1;
}

// Targets of an action: the aimed material when it is not selected, else the selection.
static void LE_MatTargets( std::vector<ledMatRef_t> &out )
{
	out.clear();
	if ( s_matAim.name[0] && LE_MatSelFind( s_matAim.name ) < 0 )
	{
		out.push_back( s_matAim );
		return;
	}
	out = s_matSel;
}

// Hash of an action kind, the layer and the target names: merges the wheel steps of one gesture into one undo group.
static unsigned LE_MatHash( int kind, const std::vector<ledMatRef_t> &t )
{
	unsigned	h = 2166136261u ^ (unsigned)kind ^ ( (unsigned)s_matLayer << 8 );

	for ( size_t i = 0; i < t.size(); i++ )
	{
		for ( const char *c = t[i].name; *c; c++ )
		{
			h = ( h ^ (unsigned)tolower( (unsigned char)*c ) ) * 16777619u;
		}
		h = ( h ^ 0xffu ) * 16777619u;
	}
	return h ? h : 1u;
}

static qboolean LE_MatGet( const ledMatRef_t &t, rtxMaterialDesc_t *d )
{
	return s_api->GetMaterial( t.shader, t.name, d );
}

static qboolean	s_matNoEmiRefused;	// LE_MatNoEmission refused a value since the caller cleared it

// True when no stage of the shader emits: emission and tint then do nothing. Prints the reason.
static qboolean LE_MatNoEmission( const rtxMaterialDesc_t *d )
{
	if ( d->emissiveIndex >= 0 || d->hasEmission )
	{
		return qfalse;
	}
	LE_Msg( "light edit: %s has no emission; emission and tint do nothing", d->name );
	s_matNoEmiRefused = qtrue;
	return qtrue;
}

/*
=================
Values
=================
*/
static int LE_MatPropField( int prop )
{
	switch ( prop )
	{
	case LEMP_KIND:			return RTX_MAT_F_KIND;
	case LEMP_ROUGHNESS:	return RTX_MAT_F_ROUGHNESS;
	case LEMP_METALNESS:	return RTX_MAT_F_METALNESS;
	case LEMP_SPECULAR:		return RTX_MAT_F_SPECULAR;
	case LEMP_BUMP:			return RTX_MAT_F_BUMP;
	case LEMP_ALBEDO:		return RTX_MAT_F_ALBEDO;
	case LEMP_EMISSION:		return RTX_MAT_F_EMISSION;
	case LEMP_TINT_HUE:
	case LEMP_TINT_SAT:		return RTX_MAT_F_TINT;
	}
	return 0;
}

static float *LE_MatPropPtr( rtxMaterialOverride_t *o, int prop )
{
	switch ( prop )
	{
	case LEMP_ROUGHNESS:	return &o->roughness;
	case LEMP_METALNESS:	return &o->metalness;
	case LEMP_SPECULAR:		return &o->specular;
	case LEMP_BUMP:			return &o->bump;
	case LEMP_ALBEDO:		return &o->albedo;
	case LEMP_EMISSION:		return &o->emission;
	}
	return NULL;
}

static float LE_MatPropMax( int prop )
{
	switch ( prop )
	{
	case LEMP_SPECULAR:		return RTX_MAT_MAX_SPECULAR;
	case LEMP_BUMP:			return RTX_MAT_MAX_BUMP;
	case LEMP_ALBEDO:		return RTX_MAT_MAX_ALBEDO;
	case LEMP_EMISSION:		return RTX_MAT_MAX_EMISSION;
	}
	return 1.0f;
}

// Value of the tracer without an override. With a physical map the texture gives roughness and metalness; 0.5 and 0
// are only the start of the first wheel step.
static float LE_MatBase( const rtxMaterialDesc_t *d, int prop )
{
	switch ( prop )
	{
	case LEMP_ROUGHNESS:	return d->hasPhysicalMap ? 0.5f : 1.0f;
	case LEMP_METALNESS:	return 0.0f;
	}
	return 1.0f;
}

// Start of an edit: the write layer, else the effective value, else the tracer value.
static float LE_MatStart( const rtxMaterialDesc_t *d, int prop )
{
	const int		field = LE_MatPropField( prop );
	const rtxMaterialOverride_t	*w = &d->layer[s_matLayer];

	if ( w->fields & field )
	{
		return *LE_MatPropPtr( (rtxMaterialOverride_t *)w, prop );
	}
	if ( d->effective.fields & field )
	{
		return *LE_MatPropPtr( (rtxMaterialOverride_t *)&d->effective, prop );
	}
	return LE_MatBase( d, prop );
}

static int LE_MatStartKind( const rtxMaterialDesc_t *d )
{
	if ( d->layer[s_matLayer].fields & RTX_MAT_F_KIND )
	{
		return d->layer[s_matLayer].kind;
	}
	return ( d->effective.fields & RTX_MAT_F_KIND ) ? d->effective.kind : RTX_MATK_KEEP;
}

static void LE_MatStartTint( const rtxMaterialDesc_t *d, vec3_t tint )
{
	if ( d->layer[s_matLayer].fields & RTX_MAT_F_TINT )
	{
		VectorCopy( d->layer[s_matLayer].emissionTint, tint );
	}
	else if ( d->effective.fields & RTX_MAT_F_TINT )
	{
		VectorCopy( d->effective.emissionTint, tint );
	}
	else
	{
		VectorSet( tint, 1.0f, 1.0f, 1.0f );
	}
}

// Clears the values that are not set: then two overrides compare with memcmp, as in the renderer.
static void LE_MatClean( rtxMaterialOverride_t *o )
{
	rtxMaterialOverride_t	c;

	memset( &c, 0, sizeof( c ) );
	c.fields = o->fields & RTX_MAT_F_ALL;
	if ( c.fields & RTX_MAT_F_KIND )		c.kind = o->kind;
	if ( c.fields & RTX_MAT_F_ROUGHNESS )	c.roughness = o->roughness;
	if ( c.fields & RTX_MAT_F_METALNESS )	c.metalness = o->metalness;
	if ( c.fields & RTX_MAT_F_SPECULAR )	c.specular = o->specular;
	if ( c.fields & RTX_MAT_F_BUMP )		c.bump = o->bump;
	if ( c.fields & RTX_MAT_F_ALBEDO )		c.albedo = o->albedo;
	if ( c.fields & RTX_MAT_F_EMISSION )	c.emission = o->emission;
	if ( c.fields & RTX_MAT_F_TINT )		VectorCopy( o->emissionTint, c.emissionTint );
	*o = c;
}

// Kind into the write-layer entry. Keep with no kind in the other layer is no override. A mirror without a roughness
// gets roughness 0: the tracer makes a mirror with a roughness of 0.02 or more a regular surface.
static void LE_MatSetKind( const rtxMaterialDesc_t *d, rtxMaterialOverride_t *ov, int kind )
{
	const int	other = 1 - s_matLayer;

	ov->fields |= RTX_MAT_F_KIND;
	ov->kind = kind;
	if ( kind == RTX_MATK_KEEP && !( d->layer[other].fields & RTX_MAT_F_KIND ) )
	{
		ov->fields &= ~RTX_MAT_F_KIND;
	}
	if ( kind != RTX_MATK_MIRROR )
	{
		return;
	}
	if ( !( d->effective.fields & RTX_MAT_F_ROUGHNESS ) && !( ov->fields & RTX_MAT_F_ROUGHNESS ) )
	{
		ov->fields |= RTX_MAT_F_ROUGHNESS;
		ov->roughness = 0.0f;
	}
	else if ( ( ( ov->fields & RTX_MAT_F_ROUGHNESS ) ? ov->roughness : d->effective.roughness ) >= LEDIT_MAT_MIRROR_ROUGH )
	{
		LE_Msg( "light edit: %s is a mirror only with a roughness below %g", d->name, LEDIT_MAT_MIRROR_ROUGH );
	}
}

static float LE_MatEmiStep( float scale, int wheel, qboolean fine )
{
	const float	step = powf( fine ? 1.01f : 1.1f, (float)wheel );
	float		out = ( scale < LEDIT_MAT_EMI_MIN_UP && wheel > 0 ? LEDIT_MAT_EMI_MIN_UP : scale ) * step;

	// The factor stops at 1 when a step crosses it.
	if ( ( scale - 1.0f ) * ( out - 1.0f ) < 0.0f )
	{
		out = 1.0f;
	}
	return Com_Clamp( 0.0f, RTX_MAT_MAX_EMISSION, out );
}

/*
=================
Writes with undo entries (the caller opens the undo group)
=================
*/
// SetMaterial on one layer, one undo entry when the entry changes.
static qboolean LE_MatWrite( const char *name, int layer, rtxMaterialOverride_t want, const char *label )
{
	rtxMaterialDesc_t		d;
	rtxMaterialOverride_t	before;

	if ( !s_api->GetMaterial( -1, name, &d ) )
	{
		LE_Msg( "light edit: material %s: %s", name, s_api->LastError() );
		return qfalse;
	}
	LE_MatClean( &want );
	before = d.layer[layer];
	if ( !memcmp( &before, &want, sizeof( want ) ) )
	{
		return qtrue;
	}
	if ( !s_api->SetMaterial( name, layer, &want ) )
	{
		LE_Msg( "light edit: material %s refused (%s)", name, s_api->LastError() );
		return qfalse;
	}
	// The renderer clamps the values: the undo entry keeps what it stored.
	if ( s_api->GetMaterial( -1, name, &d ) && memcmp( &before, &d.layer[layer], sizeof( before ) ) )
	{
		LE_UndoPushMaterial( name, layer, &before, &d.layer[layer], label );
	}
	return qtrue;
}

// The emission of a shader that casts light is its emissive factor (.lgt): the undo kind of the emissive shaders.
static qboolean LE_MatWriteEmissive( int index, float scale, const char *label )
{
	float	before;

	if ( !LE_Finite( scale ) || !s_api->GetEmissiveShader( index, NULL, 0, &before, NULL ) )
	{
		return qfalse;
	}
	scale = Com_Clamp( 0.0f, RTX_MAT_MAX_EMISSION, scale );
	if ( scale == before )
	{
		return qtrue;
	}
	if ( !s_api->SetEmissiveScale( index, scale ) )
	{
		LE_Msg( "light edit: emissive scale refused (%s)", s_api->LastError() );
		return qfalse;
	}
	LE_UndoPushScale( index, before, scale, label );
	return qtrue;
}

// Wheel step of a property on one material. Returns qfalse when the property does not apply.
static qboolean LE_MatStep( const ledMatRef_t &t, int prop, int wheel, qboolean fine, const char *label )
{
	rtxMaterialDesc_t		d;
	rtxMaterialOverride_t	ov;
	const float				n = (float)wheel;

	if ( !LE_MatGet( t, &d ) )
	{
		return qfalse;
	}
	if ( ( prop == LEMP_EMISSION || prop == LEMP_TINT_HUE || prop == LEMP_TINT_SAT ) && LE_MatNoEmission( &d ) )
	{
		return qfalse;
	}
	ov = d.layer[s_matLayer];
	switch ( prop )
	{
	case LEMP_KIND:
		if ( d.baseKind == RTX_MATK_OTHER )
		{
			return qfalse;
		}
		LE_MatSetKind( &d, &ov, ( ( LE_MatStartKind( &d ) + wheel ) % RTX_MATK_COUNT + RTX_MATK_COUNT ) % RTX_MATK_COUNT );
		break;
	case LEMP_ROUGHNESS:
	case LEMP_METALNESS:
	case LEMP_SPECULAR:
	case LEMP_BUMP:
	case LEMP_ALBEDO:
	{
		const float	unit = ( prop == LEMP_ROUGHNESS || prop == LEMP_METALNESS ) ? 0.05f : 0.1f;

		if ( prop == LEMP_BUMP && !d.hasNormalMap )
		{
			return qfalse;
		}
		*LE_MatPropPtr( &ov, prop ) = Com_Clamp( 0.0f, LE_MatPropMax( prop ), LE_MatStart( &d, prop ) + n * ( fine ? 0.01f : unit ) );
		ov.fields |= LE_MatPropField( prop );
		break;
	}
	case LEMP_EMISSION:
		if ( d.emissiveIndex >= 0 )
		{
			float	scale;

			if ( !s_api->GetEmissiveShader( d.emissiveIndex, NULL, 0, &scale, NULL ) )
			{
				return qfalse;
			}
			return LE_MatWriteEmissive( d.emissiveIndex, LE_MatEmiStep( scale, wheel, fine ), label );
		}
		ov.emission = LE_MatEmiStep( LE_MatStart( &d, prop ), wheel, fine );
		ov.fields |= RTX_MAT_F_EMISSION;
		break;
	case LEMP_TINT_HUE:
	case LEMP_TINT_SAT:
	{
		vec3_t	tint;
		float	h, s, v;

		LE_MatStartTint( &d, tint );
		LE_ColorToHSV( tint, &h, &s, &v );
		if ( v <= 0.0f )
		{
			v = 1.0f;
		}
		if ( prop == LEMP_TINT_HUE )
		{
			h = fmodf( h + n * ( fine ? 1.0f : 10.0f ) + 3600.0f * 8.0f, 360.0f );
		}
		else
		{
			s = Com_Clamp( 0.0f, 1.0f, s + n * ( fine ? 0.01f : 0.05f ) );
		}
		LE_HSVToColor( h, s, v, ov.emissionTint );
		ov.fields |= RTX_MAT_F_TINT;
		break;
	}
	default:
		return qfalse;
	}
	return LE_MatWrite( t.name, s_matLayer, ov, label );
}

// Typed values of a property on one material; keep clears the field (the factor 1 for a shader that casts light).
// Kind takes 0..4 (keep regular mirror glass water); tint hue takes "hue [saturation]".
static qboolean LE_MatApply( const ledMatRef_t &t, int prop, const float *val, int count, qboolean keep, const char *label )
{
	rtxMaterialDesc_t		d;
	rtxMaterialOverride_t	ov;
	const int				field = LE_MatPropField( prop );

	if ( !field || ( !keep && count < 1 ) || !LE_MatGet( t, &d ) )
	{
		return qfalse;
	}
	for ( int i = 0; !keep && i < count; i++ )
	{
		if ( !LE_Finite( val[i] ) )
		{
			return qfalse;
		}
	}
	if ( prop == LEMP_EMISSION && d.emissiveIndex >= 0 )
	{
		return LE_MatWriteEmissive( d.emissiveIndex, keep ? 1.0f : val[0], label );
	}
	if ( !keep && ( ( prop == LEMP_BUMP && !d.hasNormalMap ) || ( prop == LEMP_KIND && d.baseKind == RTX_MATK_OTHER ) ) )
	{
		return qfalse;
	}
	if ( !keep && ( prop == LEMP_EMISSION || prop == LEMP_TINT_HUE || prop == LEMP_TINT_SAT ) && LE_MatNoEmission( &d ) )
	{
		return qfalse;
	}
	ov = d.layer[s_matLayer];
	if ( keep )
	{
		ov.fields &= ~field;
		return LE_MatWrite( t.name, s_matLayer, ov, label );
	}
	switch ( prop )
	{
	case LEMP_KIND:
		LE_MatSetKind( &d, &ov, Com_Clampi( 0, RTX_MATK_COUNT - 1, (int)floorf( val[0] + 0.5f ) ) );
		break;
	case LEMP_TINT_HUE:
	case LEMP_TINT_SAT:
	{
		vec3_t	tint;
		float	h, s, v;

		LE_MatStartTint( &d, tint );
		LE_ColorToHSV( tint, &h, &s, &v );
		if ( v <= 0.0f )
		{
			v = 1.0f;
		}
		if ( prop == LEMP_TINT_HUE )
		{
			h = fmodf( fmodf( val[0], 360.0f ) + 360.0f, 360.0f );
			if ( count >= 2 )
			{
				s = Com_Clamp( 0.0f, 1.0f, val[1] );
			}
		}
		else
		{
			s = Com_Clamp( 0.0f, 1.0f, val[0] );
		}
		LE_HSVToColor( h, s, v, ov.emissionTint );
		ov.fields |= RTX_MAT_F_TINT;
		break;
	}
	default:
		*LE_MatPropPtr( &ov, prop ) = Com_Clamp( 0.0f, LE_MatPropMax( prop ), val[0] );
		ov.fields |= field;
		break;
	}
	return LE_MatWrite( t.name, s_matLayer, ov, label );
}

// Removes the write-layer entry of each target, one undo group.
static void LE_MatResetList( const std::vector<ledMatRef_t> &targets )
{
	rtxMaterialOverride_t	none;
	int						done = 0;

	memset( &none, 0, sizeof( none ) );
	LE_UndoBegin( "reset material" );
	for ( size_t i = 0; i < targets.size(); i++ )
	{
		rtxMaterialDesc_t	d;

		if ( !LE_MatGet( targets[i], &d ) || !d.layer[s_matLayer].fields )
		{
			continue;
		}
		if ( LE_MatWrite( targets[i].name, s_matLayer, none, "reset material" ) )
		{
			done++;
		}
	}
	LE_UndoEnd();
	LE_Msg( "light edit: %d %s material override%s removed", done, s_matLayerNames[s_matLayer], done == 1 ? "" : "s" );
}

/*
=================
Pipette: copy and paste of the overrides (the clipboard and the filters are in cg_lightedit_pipette.cpp)
=================
*/
// "kind roughness tint": the names of the set fields.
static void LE_MatFieldsText( int fields, char *out, int size )
{
	static const struct { int bit; const char *name; } list[] = {
		{ RTX_MAT_F_KIND, "kind" }, { RTX_MAT_F_ROUGHNESS, "roughness" }, { RTX_MAT_F_METALNESS, "metalness" },
		{ RTX_MAT_F_SPECULAR, "specular" }, { RTX_MAT_F_BUMP, "bump" }, { RTX_MAT_F_ALBEDO, "albedo" },
		{ RTX_MAT_F_EMISSION, "emission" }, { RTX_MAT_F_TINT, "tint" }
	};

	out[0] = 0;
	for ( size_t i = 0; i < ARRAY_LEN( list ); i++ )
	{
		if ( fields & list[i].bit )
		{
			Q_strcat( out, size, out[0] ? va( " %s", list[i].name ) : list[i].name );
		}
	}
}

// The effective override of the material goes to the clipboard. A shader that casts light gives its factor as the emission.
static qboolean LE_MatCopyFrom( const ledMatRef_t &t )
{
	rtxMaterialDesc_t		d;
	rtxMaterialOverride_t	ov;
	char					text[96];

	if ( !LE_MatGet( t, &d ) )
	{
		LE_Msg( "light edit: material %s: %s", t.name, s_api->LastError() );
		return qfalse;
	}
	ov = d.effective;
	if ( d.emissiveIndex >= 0 && s_api->GetEmissiveShader( d.emissiveIndex, NULL, 0, &ov.emission, NULL ) )
	{
		ov.fields |= RTX_MAT_F_EMISSION;
	}
	LE_MatClean( &ov );
	if ( !ov.fields )
	{
		LE_Msg( "light edit: %s has no override to copy", d.name );
		return qfalse;
	}
	LE_MatClipSet( d.name, &ov );
	LE_MatFieldsText( ov.fields, text, sizeof( text ) );
	LE_Msg( "light edit: copied %s (%s); paste filter %s", d.name, text, LE_MatFilterName() );
	return qtrue;
}

// Writes the clipboard fields that the filter selects into the write layer of one material. Returns qfalse when
// no field applies: bump needs a normal map, kind does not apply to the sky.
static qboolean LE_MatPasteOne( const ledMatRef_t &t, const char *label )
{
	const rtxMaterialOverride_t	&clip = *LE_MatClipOverride();
	const int					take = clip.fields & LE_MatFilterMask();
	rtxMaterialDesc_t			d;
	rtxMaterialOverride_t		ov;
	int							applied = 0;

	if ( !take || !LE_MatGet( t, &d ) )
	{
		return qfalse;
	}
	ov = d.layer[s_matLayer];
	if ( ( take & RTX_MAT_F_KIND ) && d.baseKind != RTX_MATK_OTHER )
	{
		LE_MatSetKind( &d, &ov, clip.kind );
		applied |= RTX_MAT_F_KIND;
	}
	if ( take & RTX_MAT_F_ROUGHNESS )	{ ov.roughness = clip.roughness; applied |= RTX_MAT_F_ROUGHNESS; }
	if ( take & RTX_MAT_F_METALNESS )	{ ov.metalness = clip.metalness; applied |= RTX_MAT_F_METALNESS; }
	if ( take & RTX_MAT_F_SPECULAR )	{ ov.specular = clip.specular; applied |= RTX_MAT_F_SPECULAR; }
	if ( ( take & RTX_MAT_F_BUMP ) && d.hasNormalMap )	{ ov.bump = clip.bump; applied |= RTX_MAT_F_BUMP; }
	if ( take & RTX_MAT_F_ALBEDO )		{ ov.albedo = clip.albedo; applied |= RTX_MAT_F_ALBEDO; }
	// Emission and tint do nothing on a shader that does not emit.
	const qboolean	emits = (qboolean)( d.emissiveIndex >= 0 || d.hasEmission );

	if ( ( take & RTX_MAT_F_TINT ) && emits )	{ VectorCopy( clip.emissionTint, ov.emissionTint ); applied |= RTX_MAT_F_TINT; }
	ov.fields |= applied & ~RTX_MAT_F_KIND;		// LE_MatSetKind set the kind bit itself
	if ( ( take & RTX_MAT_F_EMISSION ) && emits )
	{
		// The emission of a shader that casts light is its factor, not an override.
		if ( d.emissiveIndex >= 0 )
		{
			LE_MatWriteEmissive( d.emissiveIndex, clip.emission, label );
		}
		else
		{
			ov.emission = clip.emission;
			ov.fields |= RTX_MAT_F_EMISSION;
		}
		applied |= RTX_MAT_F_EMISSION;
	}
	if ( !applied )
	{
		return qfalse;
	}
	return LE_MatWrite( t.name, s_matLayer, ov, label );
}

// Pastes on each target as one undo group.
static void LE_MatPaste( const std::vector<ledMatRef_t> &targets )
{
	int	done = 0;

	if ( !LE_MatClipValid() )
	{
		LE_Msg( "light edit: the clipboard is empty (tool 6 fire copies the aimed material)" );
		return;
	}
	if ( targets.empty() )
	{
		LE_Msg( "light edit: aim at a surface or select some" );
		return;
	}
	if ( !( LE_MatClipOverride()->fields & LE_MatFilterMask() ) )
	{
		LE_Msg( "light edit: %s has nothing for the paste filter %s", LE_MatClipName(), LE_MatFilterName() );
		return;
	}
	LE_UndoBegin( "paste material" );
	for ( size_t i = 0; i < targets.size(); i++ )
	{
		if ( LE_MatPasteOne( targets[i], "paste material" ) )
		{
			done++;
		}
	}
	LE_UndoEnd();
	LE_Msg( "light edit: pasted %s of %s on %d of %d material%s (%s layer)", LE_MatFilterName(), LE_MatClipName(), done,
		(int)targets.size(), targets.size() == 1 ? "" : "s", s_matLayerNames[s_matLayer] );
}

static void LE_MatToolPipette( qboolean priDown, qboolean secDown, int wheel )
{
	std::vector<ledMatRef_t>	targets;

	if ( wheel )
	{
		LE_MatFilterStep( wheel );
	}
	if ( priDown )
	{
		if ( s_matAim.name[0] )
		{
			LE_MatCopyFrom( s_matAim );
		}
		else
		{
			LE_Msg( "light edit: aim at the material to copy" );
		}
	}
	if ( secDown )
	{
		LE_MatTargets( targets );
		LE_MatPaste( targets );
	}
}

/*
=================
Mode and highlight
=================
*/
static void LE_MatHighlightUpdate( void )
{
	static const std::vector<ledMatRef_t>	none;
	const std::vector<ledMatRef_t>			&want = s_matMode ? s_matSel : none;
	qboolean								same = (qboolean)( s_matHlValid && want.size() == s_matHlPushed.size() );

	for ( size_t i = 0; same && i < want.size(); i++ )
	{
		same = (qboolean)!Q_stricmp( want[i].name, s_matHlPushed[i].name );
	}
	if ( same || !s_api )
	{
		return;
	}
	std::vector<const char *>	names;

	for ( size_t i = 0; i < want.size(); i++ )
	{
		names.push_back( want[i].name );
	}
	s_api->SetMaterialHighlight( names.empty() ? NULL : &names[0], (int)names.size() );
	s_matHlPushed = want;
	s_matHlValid = qtrue;
}

void LE_MatHighlightDirty( void )
{
	s_matHlValid = qfalse;
}

void LE_MatSetMode( qboolean on )
{
	if ( on == s_matMode )
	{
		return;
	}
	if ( on )
	{
		if ( !CG_LightEdit_Active() || !s_api || !s_api->IsAvailable() )
		{
			LE_Msg( "light edit: surface mode needs the light editor and the RTX renderer" );
			return;
		}
		LE_EndGrab();
		s_matMode = qtrue;
		s_matHlValid = qfalse;
		LE_Msg( "light edit: surface mode, writes to the %s layer (Ctrl+T: lights)", s_matLayerNames[s_matLayer] );
		return;
	}
	s_matMode = qfalse;
	LE_MatHighlightUpdate();
	LE_Msg( "light edit: light mode" );
}

void LE_MatLeave( void )
{
	s_matMode = qfalse;
	LE_MatHighlightUpdate();
	memset( &s_matAim, 0, sizeof( s_matAim ) );
	s_matAim.shader = -1;
}

void LE_MatPropCycle( int dir )
{
	s_matProp = ( s_matProp + ( dir > 0 ? 1 : LEMP_NUM - 1 ) ) % LEMP_NUM;
	LE_Msg( "light edit: material property %s", s_matPropNames[s_matProp] );
}

void LE_MatDeselect( void )
{
	s_matSel.clear();
	LE_Msg( "light edit: material selection cleared" );
}

void LE_MatResetTargets( void )
{
	std::vector<ledMatRef_t>	targets;

	LE_MatTargets( targets );
	if ( targets.empty() )
	{
		LE_Msg( "light edit: aim at a surface or select some" );
		return;
	}
	LE_MatResetList( targets );
}

/*
=================
Tools
=================
*/
static void LE_MatToolSelect( qboolean priDown, qboolean secDown )
{
	if ( priDown )
	{
		s_matSel.clear();
		if ( s_matAim.name[0] )
		{
			s_matSel.push_back( s_matAim );
		}
	}
	if ( secDown && s_matAim.name[0] )
	{
		const int	i = LE_MatSelFind( s_matAim.name );

		if ( i >= 0 )
		{
			s_matSel.erase( s_matSel.begin() + i );
		}
		else
		{
			s_matSel.push_back( s_matAim );
		}
	}
}

static void LE_MatToolProps( qboolean secDown, int wheel, qboolean fine )
{
	std::vector<ledMatRef_t>	targets;
	int							done = 0;

	if ( wheel && s_matProp == LEMP_SCOPE )
	{
		s_matLayer = wheel > 0 ? RTX_MAT_LAYER_GLOBAL : RTX_MAT_LAYER_MAP;
		LE_Msg( "light edit: edits go to the %s layer", s_matLayerNames[s_matLayer] );
		return;
	}
	if ( !wheel && !secDown )
	{
		return;
	}
	LE_MatTargets( targets );
	if ( targets.empty() )
	{
		LE_Msg( "light edit: aim at a surface or select some" );
		return;
	}
	if ( s_matProp == LEMP_SCOPE )
	{
		return;
	}
	if ( wheel )
	{
		LE_UndoBeginMerge( s_matPropNames[s_matProp], LE_MatHash( 0x70 + s_matProp, targets ) );
	}
	else
	{
		LE_UndoBegin( va( "reset %s", s_matPropNames[s_matProp] ) );
	}
	s_matNoEmiRefused = qfalse;
	for ( size_t i = 0; i < targets.size(); i++ )
	{
		const qboolean	ok = wheel ? LE_MatStep( targets[i], s_matProp, wheel, fine, s_matPropNames[s_matProp] )
			: LE_MatApply( targets[i], s_matProp, NULL, 0, qtrue, "reset property" );

		if ( ok )
		{
			done++;
		}
	}
	LE_UndoEnd();
	if ( !done && !s_matNoEmiRefused )
	{
		LE_Msg( "light edit: %s does not apply to the targets", s_matPropNames[s_matProp] );
	}
}

void LE_MatFrame( qboolean priDown, qboolean secDown, int wheel, qboolean fine )
{
	if ( !s_api->PickMaterial( &s_matAim.shader, s_matAim.name, sizeof( s_matAim.name ) ) )
	{
		s_matAim.name[0] = 0;
		s_matAim.shader = -1;
	}
	switch ( s_tool )
	{
	case LEDIT_TOOL_SELECT:
		LE_MatToolSelect( priDown, secDown );
		break;
	case LEDIT_TOOL_PROPS:
		LE_MatToolProps( secDown, wheel, fine );
		break;
	case LEDIT_TOOL_PIPETTE:
		LE_MatToolPipette( priDown, secDown, wheel );
		break;
	case LEDIT_TOOL_DELETE:
		if ( priDown )
		{
			LE_MatResetTargets();
		}
		break;
	default:
		if ( priDown || secDown || wheel )
		{
			LE_Msg( "light edit: tool %d is not in surface mode (tools 1, 5, 6, 8; Ctrl+T: lights)", s_tool );
		}
		break;
	}
	LE_MatHighlightUpdate();
}

void LE_MatHelp( const char **name, const char **fire, const char **alt, char *wheelBuf, int wheelSize )
{
	static char	nameBuf[64], fireBuf[96], altBuf[96];

	switch ( s_tool )
	{
	case LEDIT_TOOL_SELECT:
		*name = "1 Select [surface]";
		*fire = "select the aimed material (replaces the selection; none: clear)";
		*alt = "add the aimed material to the selection, or remove it";
		Q_strncpyz( wheelBuf, "none", wheelSize );
		break;
	case LEDIT_TOOL_PROPS:
		Com_sprintf( nameBuf, sizeof( nameBuf ), "5 Properties [surface: %s]", s_matPropNames[s_matProp] );
		Com_sprintf( altBuf, sizeof( altBuf ), "%s back to keep in the %s layer", s_matPropNames[s_matProp], s_matLayerNames[s_matLayer] );
		*name = nameBuf;
		*fire = "none";
		*alt = altBuf;
		Com_sprintf( wheelBuf, wheelSize, "%s (walk = fine); [ ] picks the property; Enter types a value", s_matPropNames[s_matProp] );
		break;
	case LEDIT_TOOL_PIPETTE:
		Com_sprintf( nameBuf, sizeof( nameBuf ), "6 Pipette [surface: %s]", LE_MatFilterName() );
		Com_sprintf( fireBuf, sizeof( fireBuf ), "copy the overrides of the aimed material%s%s",
			LE_MatClipValid() ? ", now: " : "", LE_MatClipValid() ? LE_MatShort( LE_MatClipName() ) : "" );
		Com_sprintf( altBuf, sizeof( altBuf ), "paste %s on the aimed material, or on the selection (%s layer)", LE_MatFilterName(),
			s_matLayerNames[s_matLayer] );
		*name = nameBuf;
		*fire = fireBuf;
		*alt = altBuf;
		Com_sprintf( wheelBuf, wheelSize, "paste filter: %s (now %s)", LE_MatFilterList(), LE_MatFilterName() );
		break;
	case LEDIT_TOOL_DELETE:
		*name = "8 Reset [surface]";
		Com_sprintf( fireBuf, sizeof( fireBuf ), "remove the %s override of the aimed material, or of the selection", s_matLayerNames[s_matLayer] );
		*fire = fireBuf;
		*alt = "none";
		Q_strncpyz( wheelBuf, "none", wheelSize );
		break;
	default:
		Com_sprintf( nameBuf, sizeof( nameBuf ), "%d (not in surface mode)", s_tool );
		*name = nameBuf;
		*fire = "none: use tools 1, 5, 6 and 8, or Ctrl+T for the lights";
		*alt = "none";
		Q_strncpyz( wheelBuf, "none", wheelSize );
		break;
	}
}

/*
=================
Numeric entry
=================
*/
static void LE_MatValueText( const rtxMaterialDesc_t *d, int prop, char *out, int size )
{
	float	val = 0.0f;

	switch ( prop )
	{
	case LEMP_KIND:
		val = (float)LE_MatStartKind( d );
		break;
	case LEMP_SCOPE:
		val = (float)s_matLayer;
		break;
	case LEMP_EMISSION:
		if ( d->emissiveIndex >= 0 )
		{
			s_api->GetEmissiveShader( d->emissiveIndex, NULL, 0, &val, NULL );
			break;
		}
		val = LE_MatStart( d, prop );
		break;
	case LEMP_TINT_HUE:
	case LEMP_TINT_SAT:
	{
		vec3_t	tint;
		float	h, s, v;

		LE_MatStartTint( d, tint );
		LE_ColorToHSV( tint, &h, &s, &v );
		val = prop == LEMP_TINT_HUE ? h : s;
		break;
	}
	default:
		val = LE_MatStart( d, prop );
		break;
	}
	Com_sprintf( out, size, "%g", val );
}

qboolean LE_MatEntryOpen( char *text, int size )
{
	rtxMaterialDesc_t	d;

	LE_MatTargets( s_matEntryTargets );
	if ( s_matEntryTargets.empty() || !LE_MatGet( s_matEntryTargets[0], &d ) )
	{
		LE_Msg( "light edit: aim at a surface or select some" );
		return qfalse;
	}
	s_matEntryProp = ( s_tool == LEDIT_TOOL_PROPS ) ? s_matProp : LEMP_ROUGHNESS;
	LE_MatValueText( &d, s_matEntryProp, text, size );
	return qtrue;
}

const char *LE_MatEntryName( void )
{
	return s_matEntryProp == LEMP_KIND ? "kind 0 keep 1 regular 2 mirror 3 glass 4 water"
		: s_matEntryProp == LEMP_SCOPE ? "scope 0 map 1 global" : s_matPropNames[s_matEntryProp];
}

void LE_MatEntryApply( const float *val, int count )
{
	const char	*label = va( "set %s", s_matPropNames[s_matEntryProp] );
	char		labelBuf[48];
	int			done = 0;

	for ( int i = 0; i < count; i++ )
	{
		if ( !LE_Finite( val[i] ) )
		{
			LE_Msg( "light edit: the value is not a finite number" );
			return;
		}
	}
	if ( s_matEntryProp == LEMP_SCOPE )
	{
		s_matLayer = val[0] >= 0.5f ? RTX_MAT_LAYER_GLOBAL : RTX_MAT_LAYER_MAP;
		LE_Msg( "light edit: edits go to the %s layer", s_matLayerNames[s_matLayer] );
		return;
	}
	Q_strncpyz( labelBuf, label, sizeof( labelBuf ) );
	LE_UndoBegin( labelBuf );
	s_matNoEmiRefused = qfalse;
	for ( size_t i = 0; i < s_matEntryTargets.size(); i++ )
	{
		if ( LE_MatApply( s_matEntryTargets[i], s_matEntryProp, val, count, qfalse, labelBuf ) )
		{
			done++;
		}
	}
	LE_UndoEnd();
	if ( done )
	{
		LE_Msg( "light edit: %d material%s: %s set", done, done > 1 ? "s" : "", s_matPropNames[s_matEntryProp] );
	}
	else if ( !s_matNoEmiRefused )
	{
		LE_Msg( "light edit: %s does not apply to the targets", s_matPropNames[s_matEntryProp] );
	}
}

/*
=================
Panel
=================
*/
// "roughness: keep (1)" or "roughness: 0.25 map (was 1)".
static void LE_MatPropText( const rtxMaterialDesc_t *d, int prop, char *out, int size )
{
	const int	field = LE_MatPropField( prop );
	const char	*from = ( d->layer[RTX_MAT_LAYER_MAP].fields & field ) ? "map" : "global";

	switch ( prop )
	{
	case LEMP_KIND:
		if ( d->baseKind == RTX_MATK_OTHER )
		{
			Com_sprintf( out, size, "kind: other (sky, ...), no override" );
		}
		else if ( d->effective.fields & RTX_MAT_F_KIND )
		{
			Com_sprintf( out, size, "kind: %s %s (was %s)", LE_MatKindName( d->effective.kind ), from, LE_MatKindName( d->baseKind ) );
		}
		else
		{
			Com_sprintf( out, size, "kind: keep (%s)", LE_MatKindName( d->baseKind ) );
		}
		return;
	case LEMP_SCOPE:
		Com_sprintf( out, size, "scope: edits go to %s%s%s", s_matLayerNames[s_matLayer],
			d->layerChanged[RTX_MAT_LAYER_MAP] ? "  M map unsaved" : "", d->layerChanged[RTX_MAT_LAYER_GLOBAL] ? "  M global unsaved" : "" );
		return;
	case LEMP_EMISSION:
		if ( d->emissiveIndex >= 0 )
		{
			float	scale = 1.0f;

			s_api->GetEmissiveShader( d->emissiveIndex, NULL, 0, &scale, NULL );
			Com_sprintf( out, size, "emission: x%g (light factor, emissive %d)", scale, d->emissiveIndex );
			return;
		}
		if ( !d->hasEmission )
		{
			Com_sprintf( out, size, ( d->effective.fields & RTX_MAT_F_EMISSION ) ? "emission: no emission (x%g %s does nothing)"
				: "emission: no emission", d->effective.emission, from );
			return;
		}
		break;
	case LEMP_TINT_HUE:
	case LEMP_TINT_SAT:
		if ( d->emissiveIndex < 0 && !d->hasEmission )
		{
			Com_sprintf( out, size, ( d->effective.fields & RTX_MAT_F_TINT ) ? "%s: no emission (%s tint does nothing)" : "%s: no emission",
				s_matPropNames[prop], from );
			return;
		}
		if ( d->effective.fields & RTX_MAT_F_TINT )
		{
			float	h, s, v;

			LE_ColorToHSV( d->effective.emissionTint, &h, &s, &v );
			Com_sprintf( out, size, prop == LEMP_TINT_HUE ? "tint hue: %.0f %s" : "tint saturation: %.2f %s", prop == LEMP_TINT_HUE ? h : s, from );
		}
		else
		{
			Com_sprintf( out, size, "%s: keep (white)", s_matPropNames[prop] );
		}
		return;
	case LEMP_BUMP:
		if ( !d->hasNormalMap )
		{
			Com_sprintf( out, size, "bump: no normal map" );
			return;
		}
		break;
	}

	char	base[16];

	if ( ( prop == LEMP_ROUGHNESS || prop == LEMP_METALNESS ) && d->hasPhysicalMap )
	{
		Q_strncpyz( base, "texture", sizeof( base ) );
	}
	else
	{
		Com_sprintf( base, sizeof( base ), "%g", LE_MatBase( d, prop ) );
	}
	if ( d->effective.fields & field )
	{
		Com_sprintf( out, size, "%s: %.3g %s (was %s)", s_matPropNames[prop], *LE_MatPropPtr( (rtxMaterialOverride_t *)&d->effective, prop ),
			from, base );
	}
	else
	{
		Com_sprintf( out, size, "%s: keep (%s)", s_matPropNames[prop], base );
	}
}

void LE_MatDrawPanel( int y )
{
	char				lines[LEDIT_MAT_PANEL_LINES][96];
	const float			*cols[LEDIT_MAT_PANEL_LINES];
	int					n = 0, maxw = 0;
	const int			h = LE_TextH();
	rtxMaterialDesc_t	d;
	const ledMatRef_t	*shown = !s_matSel.empty() ? &s_matSel.back() : ( s_matAim.name[0] ? &s_matAim : NULL );

	Com_sprintf( lines[n], sizeof( lines[0] ), "aim: %s", s_matAim.name[0] ? LE_MatShort( s_matAim.name ) : "-" );
	cols[n++] = colMatGrey;
	if ( s_tool == LEDIT_TOOL_PIPETTE )
	{
		Com_sprintf( lines[n], sizeof( lines[0] ), "clipboard: %s, paste %s", LE_MatClipValid() ? LE_MatShort( LE_MatClipName() ) : "empty",
			LE_MatFilterName() );
		cols[n++] = colMatActive;
	}
	if ( !shown || !LE_MatGet( *shown, &d ) )
	{
		Com_sprintf( lines[n], sizeof( lines[0] ), "no material selected" );
		cols[n++] = colMatText;
	}
	else
	{
		if ( s_matSel.size() > 1 )
		{
			Com_sprintf( lines[n], sizeof( lines[0] ), "%d materials (primary last)", (int)s_matSel.size() );
			cols[n++] = colMatText;
		}
		Com_sprintf( lines[n], sizeof( lines[0] ), "%s%s", s_matSel.empty() ? "aimed: " : "", LE_MatShort( d.name ) );
		cols[n++] = colMatText;
		Com_sprintf( lines[n], sizeof( lines[0] ), "normal map %s, physical map %s%s", d.hasNormalMap ? "yes" : "no",
			d.hasPhysicalMap ? "yes" : "no", d.shader < 0 ? ", no drawn surface" : ( d.active ? "" : ", not built" ) );
		cols[n++] = colMatGrey;
		for ( int p = 0; p < LEMP_NUM && n < LEDIT_MAT_PANEL_LINES; p++ )
		{
			LE_MatPropText( &d, p, lines[n], sizeof( lines[0] ) );
			if ( s_tool == LEDIT_TOOL_PROPS && p == s_matProp )
			{
				cols[n] = colMatActive;
			}
			else
			{
				cols[n] = ( d.effective.fields & LE_MatPropField( p ) ) ? colMatSet : colMatText;
			}
			n++;
		}
	}
	for ( int i = 0; i < n; i++ )
	{
		maxw = Q_max( maxw, LE_TextW( lines[i] ) );
	}
	CG_FillRect( 640 - 8 - maxw - 4, y - 3, maxw + 10, n * h + 6, colMatPanel );
	for ( int i = 0; i < n; i++ )
	{
		LE_Text( 640 - 8 - LE_TextW( lines[i] ), y + i * h, lines[i], cols[i] );
	}
}

/*
=================
Commands
=================
*/
static qboolean LE_MatCmdReady( void )
{
	if ( !CG_LightEdit_Active() || !s_api )
	{
		LE_Msg( "light edit: not active" );
		return qfalse;
	}
	if ( !s_api->IsAvailable() )
	{
		LE_Msg( "light edit: the RTX renderer is not available" );
		return qfalse;
	}
	return qtrue;
}

static int LE_MatParseLayer( const char *s )
{
	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		if ( !Q_stricmp( s, s_matLayerNames[l] ) )
		{
			return l;
		}
	}
	return -1;
}

static qboolean LE_MatContains( const char *text, const char *part )
{
	const size_t	n = strlen( part );

	for ( ; *text; text++ )
	{
		if ( !Q_stricmpn( text, part, (int)n ) )
		{
			return qtrue;
		}
	}
	return qfalse;
}

// A name argument, or "aim". Prints the reason when it fails.
static qboolean LE_MatResolve( const char *arg, ledMatRef_t *out )
{
	if ( !Q_stricmp( arg, "aim" ) )
	{
		if ( !s_api->PickMaterial( &out->shader, out->name, sizeof( out->name ) ) )
		{
			LE_Msg( "light edit: no material under the crosshair" );
			return qfalse;
		}
		return qtrue;
	}
	if ( !arg[0] || strlen( arg ) >= RTX_MAT_NAME_LEN )
	{
		LE_Msg( "light edit: give a shader name of 1 to %d characters, or aim", RTX_MAT_NAME_LEN - 1 );
		return qfalse;
	}
	LE_MatRef( out, arg, -1 );
	return qtrue;
}

// ledit_surface [0|1]
void LE_CmdSurface( void )
{
	if ( !CG_LightEdit_Active() )
	{
		LE_Msg( "light edit: not active" );
		return;
	}
	LE_MatSetMode( cgi_Argc() > 1 ? (qboolean)( atoi( CG_Argv( 1 ) ) != 0 ) : (qboolean)!s_matMode );
}

// ledit_mat_list [filter]: the overrides of both layers.
void LE_CmdMatList( void )
{
	char	filter[64];
	int		shown = 0;

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	Q_strncpyz( filter, CG_Argv( 1 ), sizeof( filter ) );
	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		const int	count = s_api->CountMaterialOverrides( l );

		for ( int i = 0; i < count; i++ )
		{
			char					name[RTX_MAT_NAME_LEN];
			rtxMaterialOverride_t	o;
			char					line[256];

			if ( !s_api->GetMaterialOverride( l, i, name, sizeof( name ), &o ) || ( filter[0] && !LE_MatContains( name, filter ) ) )
			{
				continue;
			}
			Com_sprintf( line, sizeof( line ), "%-6s %s:", s_matLayerNames[l], name );
			if ( o.fields & RTX_MAT_F_KIND )		Q_strcat( line, sizeof( line ), va( " kind %s", LE_MatKindName( o.kind ) ) );
			if ( o.fields & RTX_MAT_F_ROUGHNESS )	Q_strcat( line, sizeof( line ), va( " roughness %g", o.roughness ) );
			if ( o.fields & RTX_MAT_F_METALNESS )	Q_strcat( line, sizeof( line ), va( " metalness %g", o.metalness ) );
			if ( o.fields & RTX_MAT_F_SPECULAR )	Q_strcat( line, sizeof( line ), va( " specular %g", o.specular ) );
			if ( o.fields & RTX_MAT_F_BUMP )		Q_strcat( line, sizeof( line ), va( " bump %g", o.bump ) );
			if ( o.fields & RTX_MAT_F_ALBEDO )		Q_strcat( line, sizeof( line ), va( " albedo %g", o.albedo ) );
			if ( o.fields & RTX_MAT_F_EMISSION )	Q_strcat( line, sizeof( line ), va( " emission %g", o.emission ) );
			if ( o.fields & RTX_MAT_F_TINT )		Q_strcat( line, sizeof( line ), va( " tint %.3g %.3g %.3g", o.emissionTint[0], o.emissionTint[1], o.emissionTint[2] ) );
			CG_Printf( "%s\n", line );
			shown++;
		}
	}
	LE_Msg( "light edit: %d material override%s listed (%d map, %d global)", shown, shown == 1 ? "" : "s",
		s_api->CountMaterialOverrides( RTX_MAT_LAYER_MAP ), s_api->CountMaterialOverrides( RTX_MAT_LAYER_GLOBAL ) );
}

// ledit_mat_select <name|aim|none> [add]
void LE_CmdMatSelect( void )
{
	char		arg[RTX_MAT_NAME_LEN + 8], mode[16];
	ledMatRef_t	r;

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	Q_strncpyz( arg, CG_Argv( 1 ), sizeof( arg ) );
	Q_strncpyz( mode, CG_Argv( 2 ), sizeof( mode ) );
	if ( !Q_stricmp( arg, "none" ) )
	{
		LE_MatDeselect();
		return;
	}
	if ( !LE_MatResolve( arg, &r ) )
	{
		return;
	}
	if ( Q_stricmp( mode, "add" ) )
	{
		s_matSel.clear();
	}
	if ( LE_MatSelFind( r.name ) < 0 )
	{
		s_matSel.push_back( r );
	}

	rtxMaterialDesc_t	d;

	if ( s_api->GetMaterial( r.shader, r.name, &d ) && d.shader < 0 )
	{
		LE_Msg( "light edit: %s selected; no drawn surface of this map uses it (overrides apply where a map draws it)", r.name );
		return;
	}
	LE_Msg( "light edit: %d material%s selected", (int)s_matSel.size(), s_matSel.size() > 1 ? "s" : "" );
}

// ledit_mat_set <prop> <value|keep> on the selection. Props: kind <keep|regular|mirror|glass|water>, roughness,
// metalness, specular, bump, albedo, emission, tint <r> <g> <b>.
void LE_CmdMatSet( void )
{
	char		what[32], a2[32];
	const int	argc = cgi_Argc();
	int			prop = -1, done = 0, lightDone = 0;
	float		val[3] = { 0.0f, 0.0f, 0.0f };

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	Q_strncpyz( what, CG_Argv( 1 ), sizeof( what ) );
	Q_strncpyz( a2, CG_Argv( 2 ), sizeof( a2 ) );
	if ( s_matSel.empty() )
	{
		LE_Msg( "light edit: no material selected (tool 1 in surface mode, or ledit_mat_select)" );
		return;
	}
	const qboolean	keep = (qboolean)!Q_stricmp( a2, "keep" );
	const qboolean	tint = (qboolean)!Q_stricmp( what, "tint" );

	for ( int p = 0; p < LEMP_TINT_HUE; p++ )
	{
		if ( !Q_stricmp( what, s_matPropNames[p] ) )
		{
			prop = p;
		}
	}
	if ( ( prop < 0 && !tint ) || !a2[0] || ( tint && !keep && argc < 5 ) )
	{
		LE_Msg( "usage: ledit_mat_set <kind keep|regular|mirror|glass|water | roughness v | metalness v | specular v | bump v | albedo v | emission v | tint r g b> (value keep: no override)" );
		return;
	}
	if ( prop == LEMP_KIND && !keep )
	{
		int	k;

		for ( k = 0; k < RTX_MATK_COUNT && Q_stricmp( a2, s_matKindNames[k] ); k++ )
			;
		if ( k == RTX_MATK_COUNT )
		{
			LE_Msg( "light edit: unknown kind %s (keep regular mirror glass water)", a2 );
			return;
		}
		val[0] = (float)k;
	}
	else if ( !keep )
	{
		for ( int i = 0; i < ( tint ? 3 : 1 ); i++ )
		{
			val[i] = (float)atof( CG_Argv( 2 + i ) );
			if ( !LE_Finite( val[i] ) )
			{
				LE_Msg( "light edit: the value is not a finite number" );
				return;
			}
		}
	}

	const char	*label = va( "set %s", what );
	char		labelBuf[48];

	Q_strncpyz( labelBuf, label, sizeof( labelBuf ) );
	LE_UndoBegin( labelBuf );
	s_matNoEmiRefused = qfalse;
	for ( size_t i = 0; i < s_matSel.size(); i++ )
	{
		qboolean			ok;
		rtxMaterialDesc_t	ld;

		// The emission of a shader that casts light is its factor in the light file, not a layer entry.
		const qboolean	toLight = (qboolean)( prop == LEMP_EMISSION && LE_MatGet( s_matSel[i], &ld ) && ld.emissiveIndex >= 0 );

		if ( tint )
		{
			rtxMaterialDesc_t		d;
			rtxMaterialOverride_t	ov;

			ok = (qboolean)( LE_MatGet( s_matSel[i], &d ) && !( !keep && LE_MatNoEmission( &d ) ) );
			if ( ok )
			{
				ov = d.layer[s_matLayer];
				if ( keep )
				{
					ov.fields &= ~RTX_MAT_F_TINT;
				}
				else
				{
					for ( int k = 0; k < 3; k++ )
					{
						ov.emissionTint[k] = Com_Clamp( 0.0f, 1.0f, val[k] );
					}
					ov.fields |= RTX_MAT_F_TINT;
				}
				ok = LE_MatWrite( s_matSel[i].name, s_matLayer, ov, labelBuf );
			}
		}
		else
		{
			ok = LE_MatApply( s_matSel[i], prop, val, 1, keep, labelBuf );
		}
		if ( ok && toLight )
		{
			lightDone++;
		}
		else if ( ok )
		{
			done++;
		}
	}
	LE_UndoEnd();
	if ( lightDone )
	{
		LE_Msg( "light edit: %d material%s cast%s light: emission goes to the emissive factor of the light file (.lgt)", lightDone,
			lightDone == 1 ? "" : "s", lightDone == 1 ? "s" : "" );
	}
	if ( done || ( !lightDone && !s_matNoEmiRefused ) )
	{
		LE_Msg( "light edit: %d material%s: %s set in the %s layer", done, done == 1 ? "" : "s", what, s_matLayerNames[s_matLayer] );
	}
}

// ledit_mat_reset <name|aim|all>: removes overrides of the layer that the editor writes to.
void LE_CmdMatReset( void )
{
	char						arg[RTX_MAT_NAME_LEN + 8];
	std::vector<ledMatRef_t>	targets;
	ledMatRef_t					r;

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	Q_strncpyz( arg, CG_Argv( 1 ), sizeof( arg ) );
	if ( !Q_stricmp( arg, "all" ) )
	{
		const int	count = s_api->CountMaterialOverrides( s_matLayer );

		// Names first: each reset changes the order of the entries.
		for ( int i = 0; i < count; i++ )
		{
			if ( s_api->GetMaterialOverride( s_matLayer, i, r.name, sizeof( r.name ), NULL ) )
			{
				r.shader = -1;
				targets.push_back( r );
			}
		}
	}
	else if ( LE_MatResolve( arg, &r ) )
	{
		targets.push_back( r );
	}
	else
	{
		return;
	}
	LE_MatResetList( targets );
}

// ledit_mat_scope <map|global>: the editor writes to that layer; the selected materials move their entry of the
// other layer into it (its fields win), one undo group.
void LE_CmdMatScope( void )
{
	const int	layer = LE_MatParseLayer( CG_Argv( 1 ) );
	int			moved = 0;

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	if ( layer < 0 )
	{
		LE_Msg( "usage: ledit_mat_scope <map | global>" );
		return;
	}
	const int	other = 1 - layer;

	s_matLayer = layer;
	LE_UndoBegin( "material scope" );
	for ( size_t i = 0; i < s_matSel.size(); i++ )
	{
		rtxMaterialDesc_t		d;
		rtxMaterialOverride_t	dst, none;

		if ( !LE_MatGet( s_matSel[i], &d ) || !d.layer[other].fields )
		{
			continue;
		}
		const rtxMaterialOverride_t	&src = d.layer[other];

		dst = d.layer[layer];
		dst.fields |= src.fields;
		if ( src.fields & RTX_MAT_F_KIND )		dst.kind = src.kind;
		if ( src.fields & RTX_MAT_F_ROUGHNESS )	dst.roughness = src.roughness;
		if ( src.fields & RTX_MAT_F_METALNESS )	dst.metalness = src.metalness;
		if ( src.fields & RTX_MAT_F_SPECULAR )	dst.specular = src.specular;
		if ( src.fields & RTX_MAT_F_BUMP )		dst.bump = src.bump;
		if ( src.fields & RTX_MAT_F_ALBEDO )	dst.albedo = src.albedo;
		if ( src.fields & RTX_MAT_F_EMISSION )	dst.emission = src.emission;
		if ( src.fields & RTX_MAT_F_TINT )		VectorCopy( src.emissionTint, dst.emissionTint );
		memset( &none, 0, sizeof( none ) );
		if ( LE_MatWrite( s_matSel[i].name, layer, dst, "material scope" ) && LE_MatWrite( s_matSel[i].name, other, none, "material scope" ) )
		{
			moved++;
		}
	}
	LE_UndoEnd();
	LE_Msg( "light edit: edits go to the %s layer; %d material%s moved from the %s layer", s_matLayerNames[layer], moved,
		moved == 1 ? "" : "s", s_matLayerNames[other] );
}

// ledit_mat_copy <name|aim>: the effective override of the material goes to the clipboard of tool 6.
void LE_CmdMatCopy( void )
{
	ledMatRef_t	r;

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	if ( LE_MatResolve( CG_Argv( 1 ), &r ) )
	{
		LE_MatCopyFrom( r );
	}
}

// ledit_mat_paste [filter]: pastes the clipboard on the selected materials, one undo group.
void LE_CmdMatPaste( void )
{
	if ( !LE_MatCmdReady() )
	{
		return;
	}
	if ( CG_Argv( 1 )[0] && !LE_MatFilterSet( CG_Argv( 1 ) ) )
	{
		LE_Msg( "usage: ledit_mat_paste [%s]", LE_MatFilterList() );
		return;
	}
	if ( s_matSel.empty() )
	{
		LE_Msg( "light edit: no material selected (tool 1 in surface mode, or ledit_mat_select)" );
		return;
	}
	LE_MatPaste( s_matSel );
}
