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
#define LEDIT_MAT_HL_QUIET		2000	// ms without the selection pulse after an edit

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
static qboolean					s_matHlOn = qtrue;			// Ctrl+H, ledit_mat_highlight
static int						s_matHlQuietUntil = 0;		// cg.time until which an edit hides the pulse
static char						s_matPubName[RTX_MAT_NAME_LEN + 1];	// last ledit_mat_sel value; 0xff: not written
static int						s_matPubCount = -1;
static int						s_matPreset = -1;			// tool 6 paste source: -1 the clipboard, else a preset index
static qboolean					s_matCompare = qfalse;		// Ctrl+B held: the compared materials render without overrides
static int						s_matCmpKeys[2];			// keys that hold the compare, as kbutton_t: 0 free, -1 console
static std::vector<ledMatRef_t>	s_matCmpPushed;				// names given to SetMaterialBypass

// Fields that the writes of one action pinned in the map layer or wrote under a map value (LE_MatPin*).
static struct {
	int		pinned;			// materials with a field newly set in the map layer over a global value
	int		hidden;			// materials with a global field that the map layer hides
	int		fields;
	char	name[RTX_MAT_NAME_LEN];
	char	value[32];		// global value of the last pinned field
} s_matPin;

static const char	*s_matPropNames[LEMP_NUM] = {
	"kind", "roughness", "metalness", "specular", "bump", "albedo", "emission", "tint hue", "tint saturation"
};
// Command and file keywords; "default" is also taken for keep.
static const char	*s_matKindNames[RTX_MATK_COUNT] = { "keep", "regular", "mirror", "glass", "water" };
static const char	*s_matKindShown[RTX_MATK_COUNT] = { "default", "regular", "mirror", "glass", "water" };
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
	s_matHlQuietUntil = 0;
	s_matEntryTargets.clear();
	s_matPubName[0] = (char)0xff;
	s_matPubName[1] = 0;
	s_matPubCount = -1;
	s_matPreset = -1;
	s_matCompare = qfalse;
	s_matCmpKeys[0] = s_matCmpKeys[1] = 0;
	s_matCmpPushed.clear();
}

qboolean LE_MatMode( void )
{
	return s_matMode;
}

const char *LE_MatScopeName( void )
{
	return s_matLayerNames[s_matLayer];
}

int LE_MatScope( void )
{
	return s_matLayer;
}

int LE_MatUnsaved( int layer )
{
	return s_api && s_api->CountUnsavedMaterials ? s_api->CountUnsavedMaterials( layer ) : 0;
}

static const char *LE_MatKindName( int kind )
{
	if ( kind >= 0 && kind < RTX_MATK_COUNT )
	{
		return s_matKindShown[kind];
	}
	return "other";
}

// Keyword of a kind in a command: the file keywords, and "default" for keep. -1 when unknown.
static int LE_MatParseKind( const char *s )
{
	for ( int k = 0; k < RTX_MATK_COUNT; k++ )
	{
		if ( !Q_stricmp( s, s_matKindNames[k] ) || !Q_stricmp( s, s_matKindShown[k] ) )
		{
			return k;
		}
	}
	return -1;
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

// Value of one field of an entry as text.
static void LE_MatFieldValue( const rtxMaterialOverride_t *o, int field, char *out, int size )
{
	switch ( field )
	{
	case RTX_MAT_F_KIND:		Q_strncpyz( out, LE_MatKindName( o->kind ), size ); return;
	case RTX_MAT_F_ROUGHNESS:	Com_sprintf( out, size, "%.3g", o->roughness ); return;
	case RTX_MAT_F_METALNESS:	Com_sprintf( out, size, "%.3g", o->metalness ); return;
	case RTX_MAT_F_SPECULAR:	Com_sprintf( out, size, "%.3g", o->specular ); return;
	case RTX_MAT_F_BUMP:		Com_sprintf( out, size, "%.3g", o->bump ); return;
	case RTX_MAT_F_ALBEDO:		Com_sprintf( out, size, "%.3g", o->albedo ); return;
	case RTX_MAT_F_EMISSION:	Com_sprintf( out, size, "%.3g", o->emission ); return;
	case RTX_MAT_F_TINT:
		Com_sprintf( out, size, "%.2g %.2g %.2g", o->emissionTint[0], o->emissionTint[1], o->emissionTint[2] );
		return;
	}
	out[0] = 0;
}

static void LE_MatPinBegin( void )
{
	memset( &s_matPin, 0, sizeof( s_matPin ) );
}

// Fields whose presence or value differs between two entries.
static int LE_MatChangedFields( const rtxMaterialOverride_t *a, const rtxMaterialOverride_t *b )
{
	int	out = 0;

	for ( int bit = 1; bit & RTX_MAT_F_ALL; bit <<= 1 )
	{
		rtxMaterialOverride_t	x = *a, y = *b;

		x.fields &= bit;
		y.fields &= bit;
		LE_MatClean( &x );
		LE_MatClean( &y );
		if ( memcmp( &x, &y, sizeof( x ) ) )
		{
			out |= bit;
		}
	}
	return out;
}

// After a write: a map field newly set over a global value pins the material on this map; a global field under a
// map value has no effect on this map.
static void LE_MatPinNote( const rtxMaterialDesc_t *d, int layer, const rtxMaterialOverride_t *before )
{
	const rtxMaterialOverride_t	*now = &d->layer[layer];

	if ( layer == RTX_MAT_LAYER_MAP )
	{
		const int	pinned = now->fields & ~before->fields & d->layer[RTX_MAT_LAYER_GLOBAL].fields;

		if ( pinned )
		{
			s_matPin.pinned++;
			s_matPin.fields |= pinned;
			Q_strncpyz( s_matPin.name, d->name, sizeof( s_matPin.name ) );
			LE_MatFieldValue( &d->layer[RTX_MAT_LAYER_GLOBAL], pinned & -pinned, s_matPin.value, sizeof( s_matPin.value ) );
		}
		return;
	}
	const int	hidden = LE_MatChangedFields( before, now ) & now->fields & d->layer[RTX_MAT_LAYER_MAP].fields;

	if ( hidden )
	{
		s_matPin.hidden++;
		s_matPin.fields |= hidden;
		Q_strncpyz( s_matPin.name, d->name, sizeof( s_matPin.name ) );
	}
}

// Prints what LE_MatPinNote saw since LE_MatPinBegin. Call it after the summary message of the action.
static void LE_MatPinReport( void )
{
	char	fields[96];

	LE_MatFieldsText( s_matPin.fields, fields, sizeof( fields ) );
	if ( s_matPin.pinned == 1 )
	{
		LE_Msg( "light edit: %s now set in the map layer of %s (global %s hidden on this map)", fields, LE_MatShort( s_matPin.name ),
			s_matPin.value );
	}
	else if ( s_matPin.pinned > 1 )
	{
		LE_Msg( "light edit: %s now set in the map layer of %d materials (their global values are hidden on this map)", fields,
			s_matPin.pinned );
	}
	else if ( s_matPin.hidden )
	{
		LE_Msg( "light edit: %s set in the global layer, but the map layer hides it on this map (%d material%s)", fields,
			s_matPin.hidden, s_matPin.hidden == 1 ? "" : "s" );
	}
}

/*
=================
Writes with undo entries (the caller opens the undo group)
=================
*/
// Result of a write on one material. Counts and messages take only LEMW_CHANGED.
enum { LEMW_FAIL, LEMW_SAME, LEMW_CHANGED };

static int LE_MatWriteMax( int a, int b )
{
	return a > b ? a : b;
}

// SetMaterial on one layer, one undo entry when the entry changes.
static int LE_MatWrite( const char *name, int layer, rtxMaterialOverride_t want, const char *label )
{
	rtxMaterialDesc_t		d;
	rtxMaterialOverride_t	before;

	if ( !s_api->GetMaterial( -1, name, &d ) )
	{
		LE_Msg( "light edit: material %s: %s", name, s_api->LastError() );
		return LEMW_FAIL;
	}
	LE_MatClean( &want );
	before = d.layer[layer];
	if ( !memcmp( &before, &want, sizeof( want ) ) )
	{
		return LEMW_SAME;
	}
	if ( !s_api->SetMaterial( name, layer, &want ) )
	{
		LE_Msg( "light edit: material %s refused (%s)", name, s_api->LastError() );
		return LEMW_FAIL;
	}
	// The renderer clamps the values: the undo entry keeps what it stored.
	if ( s_api->GetMaterial( -1, name, &d ) && memcmp( &before, &d.layer[layer], sizeof( before ) ) )
	{
		LE_UndoPushMaterial( name, layer, &before, &d.layer[layer], label );
		LE_MatPinNote( &d, layer, &before );
		s_matHlQuietUntil = cg.time + LEDIT_MAT_HL_QUIET;
		return LEMW_CHANGED;
	}
	return LEMW_SAME;
}

// The emission of a shader that casts light is its emissive factor (.lgt): the undo kind of the emissive shaders.
static int LE_MatWriteEmissive( int index, float scale, const char *label )
{
	float	before;

	if ( !LE_Finite( scale ) || !s_api->GetEmissiveShader( index, NULL, 0, &before, NULL ) )
	{
		return LEMW_FAIL;
	}
	scale = Com_Clamp( 0.0f, RTX_MAT_MAX_EMISSION, scale );
	if ( scale == before )
	{
		return LEMW_SAME;
	}
	if ( !s_api->SetEmissiveScale( index, scale ) )
	{
		LE_Msg( "light edit: emissive scale refused (%s)", s_api->LastError() );
		return LEMW_FAIL;
	}
	LE_UndoPushScale( index, before, scale, label );
	s_matHlQuietUntil = cg.time + LEDIT_MAT_HL_QUIET;
	return LEMW_CHANGED;
}

// Message tail for the targets that had the values already.
static const char *LE_MatSameText( int same )
{
	static char	buf[48];

	if ( !same )
	{
		return "";
	}
	Com_sprintf( buf, sizeof( buf ), ", %d unchanged", same );
	return buf;
}

// Wheel step of a property on one material. Returns LEMW_FAIL when the property does not apply.
static int LE_MatStep( const ledMatRef_t &t, int prop, int wheel, qboolean fine, const char *label )
{
	rtxMaterialDesc_t		d;
	rtxMaterialOverride_t	ov;
	const float				n = (float)wheel;

	if ( !LE_MatGet( t, &d ) )
	{
		return LEMW_FAIL;
	}
	if ( ( prop == LEMP_EMISSION || prop == LEMP_TINT_HUE || prop == LEMP_TINT_SAT ) && LE_MatNoEmission( &d ) )
	{
		return LEMW_FAIL;
	}
	ov = d.layer[s_matLayer];
	switch ( prop )
	{
	case LEMP_KIND:
		if ( d.baseKind == RTX_MATK_OTHER )
		{
			return LEMW_FAIL;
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
			return LEMW_FAIL;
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
				return LEMW_FAIL;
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
		return LEMW_FAIL;
	}
	return LE_MatWrite( t.name, s_matLayer, ov, label );
}

// Typed values of a property on one material; keep clears the field (the factor 1 for a shader that casts light).
// Kind takes 0..4 (keep regular mirror glass water); tint hue takes "hue [saturation]". Gives a LEMW_ result.
static int LE_MatApply( const ledMatRef_t &t, int prop, const float *val, int count, qboolean keep, const char *label )
{
	rtxMaterialDesc_t		d;
	rtxMaterialOverride_t	ov;
	const int				field = LE_MatPropField( prop );

	if ( !field || ( !keep && count < 1 ) || !LE_MatGet( t, &d ) )
	{
		return LEMW_FAIL;
	}
	for ( int i = 0; !keep && i < count; i++ )
	{
		if ( !LE_Finite( val[i] ) )
		{
			return LEMW_FAIL;
		}
	}
	if ( prop == LEMP_EMISSION && d.emissiveIndex >= 0 )
	{
		return LE_MatWriteEmissive( d.emissiveIndex, keep ? 1.0f : val[0], label );
	}
	if ( !keep && ( ( prop == LEMP_BUMP && !d.hasNormalMap ) || ( prop == LEMP_KIND && d.baseKind == RTX_MATK_OTHER ) ) )
	{
		return LEMW_FAIL;
	}
	if ( !keep && ( prop == LEMP_EMISSION || prop == LEMP_TINT_HUE || prop == LEMP_TINT_SAT ) && LE_MatNoEmission( &d ) )
	{
		return LEMW_FAIL;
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
		if ( LE_MatWrite( targets[i].name, s_matLayer, none, "reset material" ) == LEMW_CHANGED )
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

// Writes the fields "take" of clip into the write layer of one material. Gives LEMW_FAIL when no field applies:
// bump needs a normal map, kind does not apply to the sky.
static int LE_MatPasteFields( const ledMatRef_t &t, const rtxMaterialOverride_t &clip, int take, const char *label )
{
	rtxMaterialDesc_t			d;
	rtxMaterialOverride_t		ov;
	int							applied = 0, emiResult = LEMW_FAIL;

	if ( !take || !LE_MatGet( t, &d ) )
	{
		return LEMW_FAIL;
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
			emiResult = LE_MatWriteEmissive( d.emissiveIndex, clip.emission, label );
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
		// Only emission or tint was asked: give the reason.
		if ( take & ( RTX_MAT_F_EMISSION | RTX_MAT_F_TINT ) )
		{
			LE_MatNoEmission( &d );
		}
		return LEMW_FAIL;
	}
	return LE_MatWriteMax( emiResult, LE_MatWrite( t.name, s_matLayer, ov, label ) );
}

// Writes the clipboard fields that the filter selects.
static int LE_MatPasteOne( const ledMatRef_t &t, const char *label )
{
	const rtxMaterialOverride_t	&clip = *LE_MatClipOverride();

	return LE_MatPasteFields( t, clip, clip.fields & LE_MatFilterMask(), label );
}

/*
=================
Presets: named overrides of the renderer (materials/presets.mat or the built-in list)
=================
*/
static int LE_MatPresetCount( void )
{
	return s_api && s_api->CountMaterialPresets ? s_api->CountMaterialPresets() : 0;
}

static qboolean LE_MatPresetGet( int i, char *name, int size, rtxMaterialOverride_t *ov )
{
	return (qboolean)( s_api && s_api->GetMaterialPreset && s_api->GetMaterialPreset( i, name, size, ov ) );
}

// Preset index of a name, else of a number (1 = first). -1 when unknown.
static int LE_MatPresetFind( const char *arg )
{
	const int	count = LE_MatPresetCount();
	char		name[RTX_MAT_PRESET_NAME_LEN];

	for ( int i = 0; i < count; i++ )
	{
		if ( LE_MatPresetGet( i, name, sizeof( name ), NULL ) && !Q_stricmp( name, arg ) )
		{
			return i;
		}
	}
	if ( arg[0] >= '0' && arg[0] <= '9' )
	{
		const int	n = atoi( arg );

		return n >= 1 && n <= count ? n - 1 : -1;
	}
	return -1;
}

// Writes the fields of a preset into the write layer of each target, one undo group. Other fields stay.
static void LE_MatApplyPreset( const std::vector<ledMatRef_t> &targets, int index )
{
	char					name[RTX_MAT_PRESET_NAME_LEN], label[48];
	rtxMaterialOverride_t	ov;
	int						done = 0, same = 0;

	if ( !LE_MatPresetGet( index, name, sizeof( name ), &ov ) || !ov.fields )
	{
		LE_Msg( "light edit: no preset %d (ledit_mat_preset lists them)", index + 1 );
		return;
	}
	if ( targets.empty() )
	{
		LE_Msg( "light edit: aim at a surface or select some" );
		return;
	}
	Com_sprintf( label, sizeof( label ), "preset %s", name );
	LE_MatPinBegin();
	LE_UndoBegin( label );
	for ( size_t i = 0; i < targets.size(); i++ )
	{
		const int	r = LE_MatPasteFields( targets[i], ov, ov.fields, label );

		done += r == LEMW_CHANGED;
		same += r == LEMW_SAME;
	}
	LE_UndoEnd();
	LE_Msg( "light edit: preset %s changed %d of %d material%s (%s layer)%s", name, done, (int)targets.size(),
		targets.size() == 1 ? "" : "s", s_matLayerNames[s_matLayer], LE_MatSameText( same ) );
	LE_MatPinReport();
}

// Name of the tool 6 paste source: "clipboard, filter all" or "preset mirror".
static const char *LE_MatSourceName( void )
{
	static char	buf[64];
	char		name[RTX_MAT_PRESET_NAME_LEN];

	if ( s_matPreset >= 0 && LE_MatPresetGet( s_matPreset, name, sizeof( name ), NULL ) )
	{
		Com_sprintf( buf, sizeof( buf ), "preset %s", name );
	}
	else
	{
		Com_sprintf( buf, sizeof( buf ), "clipboard, filter %s", LE_MatFilterName() );
	}
	return buf;
}

// The tool 6 wheel: the paste filters of the clipboard, then the presets.
static void LE_MatSourceStep( int wheel )
{
	const int	filters = LE_MatFilterCount();
	const int	total = filters + LE_MatPresetCount();
	int			pos = s_matPreset >= 0 ? filters + s_matPreset : LE_MatFilterIndex();

	pos = ( ( pos + wheel ) % total + total ) % total;
	if ( pos < filters )
	{
		s_matPreset = -1;
		LE_MatFilterSetIndex( pos );
	}
	else
	{
		s_matPreset = pos - filters;
	}
}

// Pastes on each target as one undo group.
static void LE_MatPaste( const std::vector<ledMatRef_t> &targets )
{
	int	done = 0, same = 0;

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
	LE_MatPinBegin();
	LE_UndoBegin( "paste material" );
	for ( size_t i = 0; i < targets.size(); i++ )
	{
		const int	r = LE_MatPasteOne( targets[i], "paste material" );

		done += r == LEMW_CHANGED;
		same += r == LEMW_SAME;
	}
	LE_UndoEnd();
	LE_Msg( "light edit: pasted %s of %s: changed %d of %d material%s (%s layer)%s", LE_MatFilterName(), LE_MatClipName(), done,
		(int)targets.size(), targets.size() == 1 ? "" : "s", s_matLayerNames[s_matLayer], LE_MatSameText( same ) );
	LE_MatPinReport();
}

static void LE_MatToolPipette( qboolean priDown, qboolean secDown, int wheel )
{
	std::vector<ledMatRef_t>	targets;

	if ( s_matPreset >= LE_MatPresetCount() )
	{
		s_matPreset = -1;	// the preset list got shorter (reload)
	}
	if ( wheel )
	{
		LE_MatSourceStep( wheel );
	}
	if ( priDown )
	{
		if ( !s_matAim.name[0] )
		{
			LE_Msg( "light edit: aim at the material to copy" );
		}
		else if ( LE_MatCopyFrom( s_matAim ) )
		{
			s_matPreset = -1;	// the next paste uses the copy
		}
	}
	if ( secDown )
	{
		LE_MatTargets( targets );
		if ( s_matPreset >= 0 )
		{
			LE_MatApplyPreset( targets, s_matPreset );
		}
		else
		{
			LE_MatPaste( targets );
		}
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
	// An edit hides the pulse for a short time: the surface shows its new look.
	const qboolean							show = (qboolean)( s_matMode && s_matHlOn
		&& ( cg.time >= s_matHlQuietUntil || s_matHlQuietUntil - cg.time > LEDIT_MAT_HL_QUIET ) );
	const std::vector<ledMatRef_t>			&want = show ? s_matSel : none;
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
	s_matCmpPushed.clear();
	if ( s_matCompare && s_api && s_api->SetMaterialBypass )
	{
		s_api->SetMaterialBypass( NULL, 0 );
	}
	s_matCompare = qfalse;
	s_matCmpKeys[0] = s_matCmpKeys[1] = 0;
}

/*
=================
A/B compare: while Ctrl+B is held, the selection (else the aimed material) renders without its overrides.
The renderer skips the rows; nothing changes in the layers, no undo entry, nothing unsaved.
=================
*/
static void LE_MatCompareUpdate( void )
{
	static const std::vector<ledMatRef_t>	none;
	const std::vector<ledMatRef_t>			*want = &none;
	std::vector<ledMatRef_t>				aimed;

	if ( !s_api || !s_api->SetMaterialBypass )
	{
		return;
	}
	// The menu ends it, as a key catcher ends the Ctrl+B hold.
	if ( s_matCompare && LE_MenuOpen() )
	{
		s_matCompare = qfalse;
		s_matCmpKeys[0] = s_matCmpKeys[1] = 0;
	}
	if ( s_matCompare && s_matMode )
	{
		if ( !s_matSel.empty() )
		{
			want = &s_matSel;
		}
		else if ( s_matAim.name[0] )
		{
			aimed.push_back( s_matAim );
			want = &aimed;
		}
	}
	qboolean	same = (qboolean)( want->size() == s_matCmpPushed.size() );

	for ( size_t i = 0; same && i < want->size(); i++ )
	{
		same = (qboolean)!Q_stricmp( ( *want )[i].name, s_matCmpPushed[i].name );
	}
	if ( same )
	{
		return;
	}
	std::vector<const char *>	names;

	for ( size_t i = 0; i < want->size(); i++ )
	{
		names.push_back( ( *want )[i].name );
	}
	s_api->SetMaterialBypass( names.empty() ? NULL : &names[0], (int)names.size() );
	s_matCmpPushed = *want;
}

void LE_MatCompare( qboolean on )
{
	if ( !on )
	{
		s_matCmpKeys[0] = s_matCmpKeys[1] = 0;
	}
	if ( on == s_matCompare )
	{
		return;
	}
	if ( on && ( !s_api || !s_api->SetMaterialBypass ) )
	{
		return;
	}
	s_matCompare = on;
	LE_MatCompareUpdate();
}

// The key holds the A/B compare (surface mode). key: the key id, -1 for the console.
void LE_MatCompareDown( int key )
{
	if ( !CG_LightEdit_Active() || !s_matMode )
	{
		LE_Msg( "light edit: A/B compare needs surface mode (lightedit 1, then Ctrl+T or ledit_surface 1)" );
		return;
	}
	if ( LE_MenuOpen() || key == s_matCmpKeys[0] || key == s_matCmpKeys[1] )
	{
		return;
	}
	const int	slot = !s_matCmpKeys[0] ? 0 : ( !s_matCmpKeys[1] ? 1 : -1 );

	if ( slot < 0 )
	{
		return;
	}
	LE_MatCompare( qtrue );
	if ( s_matCompare )
	{
		s_matCmpKeys[slot] = key;
	}
}

// The key releases the A/B compare; it ends when no key holds it. key 0: all keys release it.
void LE_MatCompareUp( int key )
{
	if ( key == 0 )
	{
		LE_MatCompare( qfalse );
		return;
	}
	if ( key == s_matCmpKeys[0] )
	{
		s_matCmpKeys[0] = 0;
	}
	else if ( key == s_matCmpKeys[1] )
	{
		s_matCmpKeys[1] = 0;
	}
	else
	{
		return;
	}
	if ( !s_matCmpKeys[0] && !s_matCmpKeys[1] )
	{
		LE_MatCompare( qfalse );
	}
}

// +ledit_mat_compare [key time]: the engine gives the key id; typed at the console, it holds until -ledit_mat_compare.
void LE_CmdMatCompareDown( void )
{
	const int	key = cgi_Argc() > 1 ? atoi( CG_Argv( 1 ) ) : -1;

	LE_MatCompareDown( key > 0 ? key : -1 );
}

// -ledit_mat_compare [key time]: without a key id, all keys release the compare.
void LE_CmdMatCompareUp( void )
{
	const int	key = cgi_Argc() > 1 ? atoi( CG_Argv( 1 ) ) : 0;

	LE_MatCompareUp( key > 0 ? key : 0 );
}

static void LE_MatHighlightSet( qboolean on )
{
	s_matHlOn = on;
	s_matHlQuietUntil = 0;
	LE_MatHighlightUpdate();
	LE_Msg( "light edit: selection pulse %s (Ctrl+H)", on ? "on" : "off" );
}

void LE_MatHighlightToggle( void )
{
	LE_MatHighlightSet( (qboolean)!s_matHlOn );
}

static void LE_MatScopeSet( int layer )
{
	s_matLayer = layer;
	if ( layer == RTX_MAT_LAYER_GLOBAL )
	{
		LE_Msg( "light edit: edits go to the GLOBAL layer: they apply to every map (Ctrl+G: map)" );
	}
	else
	{
		LE_Msg( "light edit: edits go to the map layer (Ctrl+G: global)" );
	}
}

void LE_MatScopeToggle( void )
{
	LE_MatScopeSet( 1 - s_matLayer );
}

// The menu follows the primary material through ledit_mat_sel (name, empty for none) and ledit_mat_nsel (count).
void LE_MatPublish( void )
{
	const char	*name = s_matSel.empty() ? "" : s_matSel.back().name;

	if ( strcmp( name, s_matPubName ) )
	{
		Q_strncpyz( s_matPubName, name, sizeof( s_matPubName ) );
		cgi_Cvar_Set( "ledit_mat_sel", name );
	}
	if ( (int)s_matSel.size() != s_matPubCount )
	{
		s_matPubCount = (int)s_matSel.size();
		cgi_Cvar_Set( "ledit_mat_nsel", va( "%d", s_matPubCount ) );
	}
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
		LE_Msg( "light edit: surface mode, writes to the %s layer (Ctrl+G: layer, Ctrl+H: pulse, Ctrl+T: lights)",
			s_matLayerNames[s_matLayer] );
		return;
	}
	s_matMode = qfalse;
	LE_MatCompare( qfalse );
	LE_MatHighlightUpdate();
	LE_Msg( "light edit: light mode" );
}

void LE_MatLeave( void )
{
	s_matMode = qfalse;
	LE_MatCompare( qfalse );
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

// Value of the active property of a material for a copy. Gives qfalse for "no value" (the targets lose the field).
static qboolean LE_MatPropValue( const rtxMaterialDesc_t *d, int prop, float *val )
{
	const rtxMaterialOverride_t	*e = &d->effective;

	switch ( prop )
	{
	case LEMP_KIND:
		*val = (float)e->kind;
		return (qboolean)( ( e->fields & RTX_MAT_F_KIND ) != 0 );
	case LEMP_EMISSION:
		if ( d->emissiveIndex >= 0 )
		{
			return s_api->GetEmissiveShader( d->emissiveIndex, NULL, 0, val, NULL );
		}
		break;
	case LEMP_TINT_HUE:
	case LEMP_TINT_SAT:
	{
		float	h, s, v;

		if ( !( e->fields & RTX_MAT_F_TINT ) )
		{
			return qfalse;
		}
		LE_ColorToHSV( e->emissionTint, &h, &s, &v );
		*val = prop == LEMP_TINT_HUE ? h : s;
		return qtrue;
	}
	}
	if ( !( e->fields & LE_MatPropField( prop ) ) )
	{
		return qfalse;
	}
	*val = *LE_MatPropPtr( (rtxMaterialOverride_t *)e, prop );
	return qtrue;
}

// Tool 5 fire: the active property of the aimed material goes to every other selected material, one undo group.
// A property without an override removes the field of the write layer on the targets.
static void LE_MatCopyProp( void )
{
	rtxMaterialDesc_t	src;
	const char			*prop = s_matPropNames[s_matProp];
	float				val = 0.0f;
	int					done = 0, same = 0;

	if ( !s_matAim.name[0] || !LE_MatGet( s_matAim, &src ) )
	{
		LE_Msg( "light edit: aim at the material to copy from" );
		return;
	}
	if ( s_matProp == LEMP_KIND && src.baseKind == RTX_MATK_OTHER )
	{
		LE_Msg( "light edit: %s has no kind to copy", LE_MatShort( src.name ) );
		return;
	}
	const qboolean	keep = (qboolean)!LE_MatPropValue( &src, s_matProp, &val );
	char			label[48];

	Com_sprintf( label, sizeof( label ), "copy %s", prop );
	LE_MatPinBegin();
	LE_UndoBegin( label );
	s_matNoEmiRefused = qfalse;
	for ( size_t i = 0; i < s_matSel.size(); i++ )
	{
		if ( Q_stricmp( s_matSel[i].name, s_matAim.name ) )
		{
			const int	r = LE_MatApply( s_matSel[i], s_matProp, &val, 1, keep, label );

			done += r == LEMW_CHANGED;
			same += r == LEMW_SAME;
		}
	}
	LE_UndoEnd();
	if ( !done && !same )
	{
		if ( !s_matNoEmiRefused )
		{
			LE_Msg( "light edit: select the materials to change, then aim at the one to copy from" );
		}
		return;
	}
	if ( keep )
	{
		LE_Msg( "light edit: %s has the default %s: removed from the %s layer of %d material%s%s", LE_MatShort( src.name ), prop,
			s_matLayerNames[s_matLayer], done, done == 1 ? "" : "s", LE_MatSameText( same ) );
	}
	else
	{
		LE_Msg( "light edit: %s of %s copied to %d material%s (%s layer)%s", prop, LE_MatShort( src.name ), done, done == 1 ? "" : "s",
			s_matLayerNames[s_matLayer], LE_MatSameText( same ) );
	}
	LE_MatPinReport();
}

static void LE_MatToolProps( qboolean priDown, qboolean secDown, int wheel, qboolean fine )
{
	std::vector<ledMatRef_t>	targets;
	int							done = 0;

	if ( priDown )
	{
		LE_MatCopyProp();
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
	LE_MatPinBegin();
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
		const int	r = wheel ? LE_MatStep( targets[i], s_matProp, wheel, fine, s_matPropNames[s_matProp] )
			: LE_MatApply( targets[i], s_matProp, NULL, 0, qtrue, "reset property" );

		if ( r != LEMW_FAIL )
		{
			done++;		// applies, also at a limit
		}
	}
	LE_UndoEnd();
	if ( !done && !s_matNoEmiRefused )
	{
		LE_Msg( "light edit: %s does not apply to the targets", s_matPropNames[s_matProp] );
	}
	LE_MatPinReport();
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
		LE_MatToolProps( priDown, secDown, wheel, fine );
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
	LE_MatCompareUpdate();
}

// Target of the next tool 5/6/8 action as text: "on <aimed> only (...)", "on the N selected", ...
// Gives qtrue when the aimed material is not selected while others are.
static qboolean LE_MatTargetText( char *out, int size )
{
	const int	len = s_matAim.name[0] ? (int)strlen( s_matAim.name ) : 0;
	const char	*aim = len > 28 ? va( "~%s", s_matAim.name + len - 27 ) : s_matAim.name;

	if ( s_matAim.name[0] && LE_MatSelFind( s_matAim.name ) < 0 )
	{
		if ( s_matSel.empty() )
		{
			Com_sprintf( out, size, "on %s", aim );
			return qfalse;
		}
		Com_sprintf( out, size, "on %s only (aim at a selected one for all %d)", aim, (int)s_matSel.size() );
		return qtrue;
	}
	if ( s_matSel.empty() )
	{
		Q_strncpyz( out, "on nothing (aim at a surface or select some)", size );
	}
	else
	{
		Com_sprintf( out, size, "on the %d selected", (int)s_matSel.size() );
	}
	return qfalse;
}

void LE_MatHelp( const char **name, const char **fire, const char **alt, char *wheelBuf, int wheelSize )
{
	static char	nameBuf[64], fireBuf[160], altBuf[160];
	char		target[96];

	LE_MatTargetText( target, sizeof( target ) );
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
		Com_sprintf( fireBuf, sizeof( fireBuf ), "copy the %s of the aimed material to the selection", s_matPropNames[s_matProp] );
		Com_sprintf( altBuf, sizeof( altBuf ), "%s back to default (%s layer) %s", s_matPropNames[s_matProp], s_matLayerNames[s_matLayer],
			target );
		*name = nameBuf;
		*fire = fireBuf;
		*alt = altBuf;
		Com_sprintf( wheelBuf, wheelSize, "%s %s (walk = fine); [ ] property; Enter value", s_matPropNames[s_matProp], target );
		break;
	case LEDIT_TOOL_PIPETTE:
		Com_sprintf( nameBuf, sizeof( nameBuf ), "6 Pipette [surface: %s]", LE_MatSourceName() );
		Com_sprintf( fireBuf, sizeof( fireBuf ), "copy the overrides of the aimed material%s%s",
			LE_MatClipValid() ? ", now: " : "", LE_MatClipValid() ? LE_MatShort( LE_MatClipName() ) : "" );
		Com_sprintf( altBuf, sizeof( altBuf ), "paste %s %s (%s layer)", LE_MatSourceName(), target, s_matLayerNames[s_matLayer] );
		*name = nameBuf;
		*fire = fireBuf;
		*alt = altBuf;
		Com_sprintf( wheelBuf, wheelSize, "paste filter: %s, then %d presets (now %s)", LE_MatFilterList(), LE_MatPresetCount(),
			LE_MatSourceName() );
		break;
	case LEDIT_TOOL_DELETE:
		*name = "8 Reset [surface]";
		Com_sprintf( fireBuf, sizeof( fireBuf ), "remove all overrides of the %s layer %s", s_matLayerNames[s_matLayer], target );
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
	return s_matEntryProp == LEMP_KIND ? "kind 0 default 1 regular 2 mirror 3 glass 4 water" : s_matPropNames[s_matEntryProp];
}

void LE_MatEntryApply( const float *val, int count )
{
	const char	*label = va( "set %s", s_matPropNames[s_matEntryProp] );
	char		labelBuf[48];
	int			done = 0, same = 0;

	for ( int i = 0; i < count; i++ )
	{
		if ( !LE_Finite( val[i] ) )
		{
			LE_Msg( "light edit: the value is not a finite number" );
			return;
		}
	}
	Q_strncpyz( labelBuf, label, sizeof( labelBuf ) );
	LE_MatPinBegin();
	LE_UndoBegin( labelBuf );
	s_matNoEmiRefused = qfalse;
	for ( size_t i = 0; i < s_matEntryTargets.size(); i++ )
	{
		const int	r = LE_MatApply( s_matEntryTargets[i], s_matEntryProp, val, count, qfalse, labelBuf );

		done += r == LEMW_CHANGED;
		same += r == LEMW_SAME;
	}
	LE_UndoEnd();
	if ( done || same )
	{
		LE_Msg( "light edit: %d material%s: %s set%s", done, done == 1 ? "" : "s", s_matPropNames[s_matEntryProp], LE_MatSameText( same ) );
	}
	else if ( !s_matNoEmiRefused )
	{
		LE_Msg( "light edit: %s does not apply to the targets", s_matPropNames[s_matEntryProp] );
	}
	LE_MatPinReport();
}

/*
=================
Panel
=================
*/
// Value of a property in one layer as text.
static void LE_MatLayerText( const rtxMaterialOverride_t *o, int prop, char *out, int size )
{
	if ( prop == LEMP_TINT_HUE || prop == LEMP_TINT_SAT )
	{
		float	h, s, v;

		LE_ColorToHSV( o->emissionTint, &h, &s, &v );
		Com_sprintf( out, size, prop == LEMP_TINT_HUE ? "%.0f" : "%.2f", prop == LEMP_TINT_HUE ? h : s );
		return;
	}
	if ( prop == LEMP_KIND )
	{
		Q_strncpyz( out, LE_MatKindName( o->kind ), size );
		return;
	}
	Com_sprintf( out, size, "%.3g", *LE_MatPropPtr( (rtxMaterialOverride_t *)o, prop ) );
}

// "roughness: default (1)", "roughness: 0.25 [map] (default 1)" or "roughness: 0.6 [map] (global 0.2, default 1)".
// Gives qtrue when the editor writes to the global layer and the map layer hides its global value on this map.
static qboolean LE_MatPropText( const rtxMaterialDesc_t *d, int prop, char *out, int size )
{
	const int	field = LE_MatPropField( prop );
	const int	inMap = d->layer[RTX_MAT_LAYER_MAP].fields & field;
	const int	inGlobal = d->layer[RTX_MAT_LAYER_GLOBAL].fields & field;
	char		base[16], top[24], below[24];

	switch ( prop )
	{
	case LEMP_KIND:
		if ( d->baseKind == RTX_MATK_OTHER )
		{
			Com_sprintf( out, size, "kind: other (sky, ...), no override" );
			return qfalse;
		}
		Q_strncpyz( base, LE_MatKindName( d->baseKind ), sizeof( base ) );
		break;
	case LEMP_EMISSION:
		if ( d->emissiveIndex >= 0 )
		{
			float	scale = 1.0f;

			s_api->GetEmissiveShader( d->emissiveIndex, NULL, 0, &scale, NULL );
			Com_sprintf( out, size, "emission: x%g (light factor in the map .lgt, emissive %d)", scale, d->emissiveIndex );
			return qfalse;
		}
		if ( !d->hasEmission )
		{
			Com_sprintf( out, size, ( d->effective.fields & RTX_MAT_F_EMISSION ) ? "emission: no emission (x%g [%s] does nothing)"
				: "emission: no emission", d->effective.emission, inMap ? "map" : "global" );
			return qfalse;
		}
		Com_sprintf( base, sizeof( base ), "%g", LE_MatBase( d, prop ) );
		break;
	case LEMP_TINT_HUE:
	case LEMP_TINT_SAT:
		if ( d->emissiveIndex < 0 && !d->hasEmission )
		{
			Com_sprintf( out, size, ( d->effective.fields & RTX_MAT_F_TINT ) ? "%s: no emission ([%s] tint does nothing)" : "%s: no emission",
				s_matPropNames[prop], inMap ? "map" : "global" );
			return qfalse;
		}
		Q_strncpyz( base, "white", sizeof( base ) );
		break;
	case LEMP_BUMP:
		if ( !d->hasNormalMap )
		{
			Com_sprintf( out, size, "bump: no normal map" );
			return qfalse;
		}
		Com_sprintf( base, sizeof( base ), "%g", LE_MatBase( d, prop ) );
		break;
	case LEMP_ROUGHNESS:
	case LEMP_METALNESS:
		if ( d->hasPhysicalMap )
		{
			Q_strncpyz( base, "texture", sizeof( base ) );
			break;
		}
		// fall through
	default:
		Com_sprintf( base, sizeof( base ), "%g", LE_MatBase( d, prop ) );
		break;
	}
	if ( !inMap && !inGlobal )
	{
		Com_sprintf( out, size, "%s: default (%s)", s_matPropNames[prop], base );
		return qfalse;
	}
	LE_MatLayerText( &d->layer[inMap ? RTX_MAT_LAYER_MAP : RTX_MAT_LAYER_GLOBAL], prop, top, sizeof( top ) );
	if ( inMap && inGlobal )
	{
		LE_MatLayerText( &d->layer[RTX_MAT_LAYER_GLOBAL], prop, below, sizeof( below ) );
		Com_sprintf( out, size, "%s: %s [map] (global %s, default %s)", s_matPropNames[prop], top, below, base );
	}
	else
	{
		Com_sprintf( out, size, "%s: %s [%s] (default %s)", s_matPropNames[prop], top, inMap ? "map" : "global", base );
	}
	// Only a global value can be hidden.
	if ( inMap && inGlobal && s_matLayer == RTX_MAT_LAYER_GLOBAL )
	{
		Q_strcat( out, size, " - hidden by map" );
		return qtrue;
	}
	return qfalse;
}

void LE_MatDrawPanel( int y )
{
	char				lines[LEDIT_MAT_PANEL_LINES][112];
	const float			*cols[LEDIT_MAT_PANEL_LINES];
	int					n = 0, maxw = 0;
	const int			h = LE_TextH();
	rtxMaterialDesc_t	d;
	const ledMatRef_t	*shown = !s_matSel.empty() ? &s_matSel.back() : ( s_matAim.name[0] ? &s_matAim : NULL );
	const int			unsaved[RTX_MAT_NUM_LAYERS] = { LE_MatUnsaved( RTX_MAT_LAYER_MAP ), LE_MatUnsaved( RTX_MAT_LAYER_GLOBAL ) };

	if ( s_matCompare )
	{
		Com_sprintf( lines[n], sizeof( lines[0] ), "A/B: %d material%s WITHOUT overrides (release Ctrl+B or -ledit_mat_compare)",
			(int)s_matCmpPushed.size(), s_matCmpPushed.size() == 1 ? "" : "s" );
		cols[n++] = colMatActive;
	}
	Com_sprintf( lines[n], sizeof( lines[0] ), "aim: %s", s_matAim.name[0] ? LE_MatShort( s_matAim.name ) : "-" );
	cols[n++] = colMatGrey;
	if ( s_tool == LEDIT_TOOL_PROPS || s_tool == LEDIT_TOOL_PIPETTE || s_tool == LEDIT_TOOL_DELETE )
	{
		char	target[96];

		cols[n] = LE_MatTargetText( target, sizeof( target ) ) ? colMatActive : colMatText;
		Com_sprintf( lines[n++], sizeof( lines[0] ), "next edit: %s", target );
	}
	if ( s_tool == LEDIT_TOOL_PIPETTE )
	{
		if ( s_matPreset >= 0 )
		{
			Com_sprintf( lines[n], sizeof( lines[0] ), "paste: %s (wheel: filters, presets)", LE_MatSourceName() );
		}
		else
		{
			Com_sprintf( lines[n], sizeof( lines[0] ), "clipboard: %s, paste %s", LE_MatClipValid() ? LE_MatShort( LE_MatClipName() ) : "empty",
				LE_MatFilterName() );
		}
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
			Com_sprintf( lines[n], sizeof( lines[0] ), "%d materials selected (values of the last one)", (int)s_matSel.size() );
			cols[n++] = colMatText;
		}
		Com_sprintf( lines[n], sizeof( lines[0] ), "%s%s", s_matSel.empty() ? "aimed: " : "", LE_MatShort( d.name ) );
		cols[n++] = colMatText;
		Com_sprintf( lines[n], sizeof( lines[0] ), "normal map %s, physical map %s%s", d.hasNormalMap ? "yes" : "no",
			d.hasPhysicalMap ? "yes" : "no", d.shader < 0 ? ", no drawn surface" : ( d.active ? "" : ", not built" ) );
		cols[n++] = colMatGrey;
		for ( int p = 0; p < LEMP_NUM && n < LEDIT_MAT_PANEL_LINES - 1; p++ )
		{
			const qboolean	hidden = LE_MatPropText( &d, p, lines[n], sizeof( lines[0] ) );

			if ( s_tool == LEDIT_TOOL_PROPS && p == s_matProp )
			{
				cols[n] = colMatActive;
			}
			else if ( hidden )
			{
				cols[n] = colMatGrey;
			}
			else
			{
				cols[n] = ( d.effective.fields & LE_MatPropField( p ) ) ? colMatSet : colMatText;
			}
			n++;
		}
	}
	Com_sprintf( lines[n], sizeof( lines[0] ), "edits go to: %s%s   unsaved: map %d, global %d",
		s_matLayer == RTX_MAT_LAYER_GLOBAL ? "GLOBAL (every map)" : "map", s_matHlOn ? "" : ", pulse off",
		unsaved[RTX_MAT_LAYER_MAP], unsaved[RTX_MAT_LAYER_GLOBAL] );
	cols[n++] = s_matLayer == RTX_MAT_LAYER_GLOBAL ? colMatSet : colMatGrey;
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
	int			prop = -1, done = 0, same = 0, lightDone = 0;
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
		LE_Msg( "usage: ledit_mat_set <kind default|regular|mirror|glass|water | roughness v | metalness v | specular v | bump v | albedo v | emission v | tint r g b> (value keep: no override)" );
		return;
	}
	if ( prop == LEMP_KIND && !keep )
	{
		const int	k = LE_MatParseKind( a2 );

		if ( k < 0 )
		{
			LE_Msg( "light edit: unknown kind %s (default regular mirror glass water)", a2 );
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
	LE_MatPinBegin();
	LE_UndoBegin( labelBuf );
	s_matNoEmiRefused = qfalse;
	for ( size_t i = 0; i < s_matSel.size(); i++ )
	{
		int					ok;
		rtxMaterialDesc_t	ld;

		// The emission of a shader that casts light is its factor in the light file, not a layer entry.
		const qboolean	toLight = (qboolean)( prop == LEMP_EMISSION && LE_MatGet( s_matSel[i], &ld ) && ld.emissiveIndex >= 0 );

		if ( tint )
		{
			rtxMaterialDesc_t		d;
			rtxMaterialOverride_t	ov;

			ok = ( LE_MatGet( s_matSel[i], &d ) && !( !keep && LE_MatNoEmission( &d ) ) ) ? LEMW_SAME : LEMW_FAIL;
			if ( ok != LEMW_FAIL )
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
		if ( ok == LEMW_CHANGED && toLight )
		{
			lightDone++;
		}
		else if ( ok == LEMW_CHANGED )
		{
			done++;
		}
		else if ( ok == LEMW_SAME )
		{
			same++;
		}
	}
	LE_UndoEnd();
	if ( lightDone )
	{
		LE_Msg( "light edit: %d material%s cast%s light: emission goes to the emissive factor of the light file (.lgt)", lightDone,
			lightDone == 1 ? "" : "s", lightDone == 1 ? "s" : "" );
	}
	if ( done || same || ( !lightDone && !s_matNoEmiRefused ) )
	{
		LE_Msg( "light edit: %d material%s: %s set in the %s layer%s", done, done == 1 ? "" : "s", what, s_matLayerNames[s_matLayer],
			LE_MatSameText( same ) );
	}
	LE_MatPinReport();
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

// ledit_mat_scope <map|global>: the layer that the editor writes to. Moves nothing (ledit_mat_move does).
void LE_CmdMatScope( void )
{
	const int	layer = LE_MatParseLayer( CG_Argv( 1 ) );
	int			other = 0;

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	if ( layer < 0 )
	{
		LE_Msg( "usage: ledit_mat_scope <map | global> (ledit_mat_move moves the entries of the selection)" );
		return;
	}
	for ( size_t i = 0; i < s_matSel.size(); i++ )
	{
		rtxMaterialDesc_t	d;

		if ( LE_MatGet( s_matSel[i], &d ) && d.layer[1 - layer].fields )
		{
			other++;
		}
	}
	LE_MatScopeSet( layer );
	if ( other )
	{
		CG_Printf( "light edit: %d selected material%s also %s an entry in the %s layer; ledit_mat_move %s moves it\n", other,
			other == 1 ? "" : "s", other == 1 ? "has" : "have", s_matLayerNames[1 - layer], s_matLayerNames[layer] );
	}
}

// ledit_mat_move <map|global>: the selected materials move their entry of the other layer into this one (its
// fields win), one undo group. The write layer does not change.
void LE_CmdMatMove( void )
{
	const int	layer = LE_MatParseLayer( CG_Argv( 1 ) );
	int			moved = 0;

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	if ( layer < 0 )
	{
		LE_Msg( "usage: ledit_mat_move <map | global>" );
		return;
	}
	if ( s_matSel.empty() )
	{
		LE_Msg( "light edit: no material selected (tool 1 in surface mode, or ledit_mat_select)" );
		return;
	}
	const int	other = 1 - layer;

	LE_UndoBegin( "move material" );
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
		const int	r = LE_MatWrite( s_matSel[i].name, layer, dst, "move material" );
		const int	r2 = r != LEMW_FAIL ? LE_MatWrite( s_matSel[i].name, other, none, "move material" ) : LEMW_FAIL;

		if ( r2 != LEMW_FAIL && LE_MatWriteMax( r, r2 ) == LEMW_CHANGED )
		{
			moved++;
		}
	}
	LE_UndoEnd();
	LE_Msg( "light edit: %d material%s moved from the %s layer to the %s layer%s; edits still go to %s", moved, moved == 1 ? "" : "s",
		s_matLayerNames[other], s_matLayerNames[layer], layer == RTX_MAT_LAYER_GLOBAL ? " (every map)" : "", s_matLayerNames[s_matLayer] );
}

// ledit_mat_highlight [0|1]: the pulse on the selected materials. No argument toggles it.
void LE_CmdMatHighlight( void )
{
	if ( !CG_LightEdit_Active() )
	{
		LE_Msg( "light edit: not active" );
		return;
	}
	LE_MatHighlightSet( cgi_Argc() > 1 ? (qboolean)( atoi( CG_Argv( 1 ) ) != 0 ) : (qboolean)!s_matHlOn );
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

// ledit_mat_preset [name|number]: no argument lists the presets; else the preset goes on the selected materials,
// one undo group, in the write layer.
void LE_CmdMatPreset( void )
{
	const int	count = LE_MatPresetCount();
	char		arg[RTX_MAT_PRESET_NAME_LEN + 8];

	if ( !LE_MatCmdReady() )
	{
		return;
	}
	Q_strncpyz( arg, CG_Argv( 1 ), sizeof( arg ) );
	if ( !arg[0] )
	{
		for ( int i = 0; i < count; i++ )
		{
			char					name[RTX_MAT_PRESET_NAME_LEN], fields[96];
			rtxMaterialOverride_t	ov;

			if ( LE_MatPresetGet( i, name, sizeof( name ), &ov ) )
			{
				LE_MatFieldsText( ov.fields, fields, sizeof( fields ) );
				CG_Printf( "%2d %-16s %s\n", i + 1, name, fields );
			}
		}
		LE_Msg( "light edit: %d presets; ledit_mat_preset <name|number> applies one to the selection", count );
		return;
	}
	const int	index = LE_MatPresetFind( arg );

	if ( index < 0 )
	{
		LE_Msg( "light edit: no preset %s (ledit_mat_preset lists them)", arg );
		return;
	}
	if ( s_matSel.empty() )
	{
		LE_Msg( "light edit: no material selected (tool 1 in surface mode, or ledit_mat_select)" );
		return;
	}
	LE_MatApplyPreset( s_matSel, index );
}
