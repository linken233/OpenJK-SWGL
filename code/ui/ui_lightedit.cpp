/*
===========================================================================
Copyright (C) 2026 OpenJK-SWGL contributors

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as published
by the Free Software Foundation.
===========================================================================
*/

// In-game menu of the RTX light edit mode.
//
// The command ledit_menu (sent by the cgame on Ctrl+M) opens the menu "lighteditMenu". The
// list of lights comes from the light edit API of the renderer (read only). Every change goes
// through the cgame commands (ledit_select, ledit_set, ...) so that it stays undoable.

#include "../server/exe_headers.h"
#include "ui_local.h"
#include "menudef.h"
#include "ui_shared.h"
#include "../rd-common/rtx_light_edit_api.h"
#include "ui_lightedit.h"

#include <math.h>
#include <cmath>
#include <string>
#include <vector>

menuDef_t	*Menus_FindByName( const char *p );
void		Menus_CloseByName( const char *p );
void		UI_Cursor_Show( qboolean flag );

#define LE_MENU_NAME		"lighteditMenu"
#define LE_MENU_FILE		"ui/lightedit.menu"
#define LE_FILTER_LEN		32
#define LE_SEARCH_LEN		64

// Menu text used when ui/lightedit.menu does not exist. Panel in the right half of the screen.
static const char s_menuTextHead[] = R"MENU(
{
 menuDef
 {
  name "lighteditMenu"
  fullScreen 0
  rect 0 0 640 480
  visible 1
  focusColor 1 1 1 1
  onESC { play "sound/interface/esc.wav" ; uiScript "ledit_close" }
  onClose { setcvar ui_ledit_open 0 }

  itemDef { name panel style WINDOW_STYLE_FILLED rect 318 0 322 480 backcolor 0 0 0 .72 bordercolor 1 .682 0 .6 border 1 bordersize 1 visible 1 decoration }
  itemDef { name title text "Light edit" rect 326 4 200 14 font 2 textscale .8 textaligny 0 forecolor 1 .682 0 1 visible 1 decoration }
  itemDef { name stats ownerdraw 267 rect 326 22 308 24 font 2 textscale .45 forecolor .8 .8 .8 1 visible 1 decoration }
  itemDef { name f_page type ITEM_TYPE_MULTI text "Page:" cvar "ui_ledit_page" rect 450 4 184 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1
   cvarStrList { "Lights" "lights" "Sky and sun" "sky" "Emissive" "emissive" "Materials" "materials" }
   action { play "sound/interface/button1.wav" } }
)MENU";

// The pages. LE_TagPage adds the page test to each item of them.
static const char s_menuTextLights1[] = R"MENU(
  itemDef { name f_filter type ITEM_TYPE_MULTI text "Filter:" cvar "ui_ledit_filter" rect 326 50 110 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1
   cvarStrList { "All" "all" "Added" "added" "Entity" "entity" "Lgt" "lgt" "Emissive" "emissive" "Modified" "modified" "Disabled" "disabled" "Spots" "spots" }
   action { play "sound/interface/button1.wav" } }
  itemDef { name f_search type ITEM_TYPE_EDITFIELD text "Search:" cvar "ui_ledit_search" maxchars 24 rect 440 50 194 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }

  itemDef { name l_lights type ITEM_TYPE_LISTBOX style WINDOW_STYLE_FILLED rect 326 66 308 140 elementwidth 300 elementheight 11 elementtype LISTBOX_TEXT feeder 32
   font 2 textscale .42 border 1 bordersize 1 bordercolor 1 .682 0 .6 backcolor 0 0 0 .55 forecolor .85 .85 .85 1 outlinecolor 1 .682 0 .3 visible 1
   columns 6  0 22 22  24 44 44  70 34 34  106 34 34  142 24 24  168 120 120
   action { play "sound/interface/button1.wav" } }

  itemDef { name b_select type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 210 60 14 text "Select" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_select" } }
  itemDef { name b_addsel type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 388 210 60 14 text "Add to sel." font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_addsel" } }
  itemDef { name b_goto type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 450 210 60 14 text "Go to" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_goto" } }
  itemDef { name b_delete type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 512 210 60 14 text "Delete" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_delete" } }
  itemDef { name b_restore type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 574 210 60 14 text "Restore" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_restore" } }

  itemDef { name b_solo type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 226 60 14 text "Solo" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_solo" } }
  itemDef { name b_endsolo type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 388 226 60 14 text "End solo" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_endsolo" } }
  itemDef { name b_revert type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 450 226 60 14 text "Revert" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_revert" } }
)MENU";

static const char s_menuTextLights2[] = R"MENU(
  itemDef { name colour_title text "Colour" rect 326 248 100 12 font 2 textscale .6 textaligny 0 forecolor 1 1 1 1 visible 1 decoration }
  itemDef { name swatch ownerdraw 266 rect 326 262 44 44 visible 1 decoration }
  itemDef { name s_hue type ITEM_TYPE_SLIDER text "Hue" cvarfloat "ui_ledit_hue" 0 0 360 rect 376 262 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name s_sat type ITEM_TYPE_SLIDER text "Saturation" cvarfloat "ui_ledit_sat" 0 0 1 rect 376 276 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name s_val type ITEM_TYPE_SLIDER text "Value" cvarfloat "ui_ledit_val" 1 0 1 rect 376 290 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name s_temp type ITEM_TYPE_SLIDER text "Kelvin" cvarfloat "ui_ledit_temp" 6500 1000 12000 rect 376 304 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }

  itemDef { name b_load type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 322 74 14 text "Load from light" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 37 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_load" } }
  itemDef { name b_applycol type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 402 322 70 14 text "Apply colour" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 35 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_applycolor" } }
  itemDef { name b_usetemp type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 474 322 76 14 text "Use temperature" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 38 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_usetemp" } }
  itemDef { name b_applytemp type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 552 322 82 14 text "Apply temperature" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 41 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_applytemp" } }

  itemDef { name num_title text "Values" rect 326 346 100 12 font 2 textscale .6 textaligny 0 forecolor 1 1 1 1 visible 1 decoration }
  itemDef { name e_intensity type ITEM_TYPE_EDITFIELD text "Intensity:" cvar "ui_ledit_intensity" maxchars 12 rect 326 362 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_applyint type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 574 361 60 14 text "Apply" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_applyintensity" } }
  itemDef { name e_radius type ITEM_TYPE_EDITFIELD text "Radius:" cvar "ui_ledit_radius" maxchars 12 rect 326 380 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_applyrad type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 574 379 60 14 text "Apply" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_applyradius" } }

  itemDef { name e_name type ITEM_TYPE_EDITFIELD text "Name:" cvar "ui_ledit_name" maxchars 31 rect 326 398 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_applyname type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 574 397 60 14 text "Apply" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_applyname" } }
  itemDef { name e_cone_ext type ITEM_TYPE_EDITFIELD text "Cone ext:" cvar "ui_ledit_cone_ext" maxchars 8 rect 326 416 150 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name e_cone_int type ITEM_TYPE_EDITFIELD text "int:" cvar "ui_ledit_cone_int" maxchars 8 rect 480 416 90 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_applycone type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 574 415 60 14 text "Apply" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_applycone" } }
)MENU";

static const char s_menuTextSky[] = R"MENU(
  itemDef { name sky_title text "Sky and sun of the map" rect 326 50 200 12 font 2 textscale .6 textaligny 0 forecolor 1 1 1 1 visible 1 decoration }
  itemDef { name sky_state ownerdraw 268 rect 326 66 308 24 font 2 textscale .45 forecolor .8 .8 .8 1 visible 1 decoration }

  itemDef { name b_sky_global type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 96 74 14 text "Global" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 37 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_global" } }
  itemDef { name b_sky_skybox type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 402 96 74 14 text "Skybox" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 37 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_skybox" } }
  itemDef { name b_sky_physical type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 478 96 74 14 text "Physical" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 37 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_physical" } }
  itemDef { name b_sky_hybrid type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 554 96 74 14 text "Hybrid" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 37 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_hybrid" } }
  itemDef { name sky_note text "Global: the cvars physical_sky and sun_* apply. A sun change leaves it." rect 326 114 308 12 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }

  itemDef { name e_sun_az type ITEM_TYPE_EDITFIELD text "Azimuth:" cvar "ui_ledit_sun_az" maxchars 10 rect 326 138 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name e_sun_el type ITEM_TYPE_EDITFIELD text "Elevation:" cvar "ui_ledit_sun_el" maxchars 10 rect 326 156 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name e_sun_angle type ITEM_TYPE_EDITFIELD text "Angle (1-10):" cvar "ui_ledit_sun_angle" maxchars 10 rect 326 174 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name e_sun_bright type ITEM_TYPE_EDITFIELD text "Brightness:" cvar "ui_ledit_sun_bright" maxchars 10 rect 326 192 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name e_sun_color type ITEM_TYPE_EDITFIELD text "Colour r g b:" cvar "ui_ledit_sun_color" maxchars 24 rect 326 210 308 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }

  itemDef { name e_sky_diffuse type ITEM_TYPE_EDITFIELD text "Cloud (0-1):" cvar "ui_ledit_sky_diffuse" maxchars 10 rect 326 228 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name e_amb_color type ITEM_TYPE_EDITFIELD text "Floor colour r g b:" cvar "ui_ledit_amb_color" maxchars 24 rect 326 246 308 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name e_amb_int type ITEM_TYPE_EDITFIELD text "Floor intensity:" cvar "ui_ledit_amb_int" maxchars 10 rect 326 264 200 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }

  itemDef { name b_sky_load type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 288 90 14 text "Load from sky" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 45 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_load" } }
  itemDef { name b_sky_apply type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 418 288 70 14 text "Apply" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 35 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_apply" } }
  itemDef { name b_sky_here type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 490 288 70 14 text "Sun here" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 35 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_here" } }
  itemDef { name b_sky_reset type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 562 288 72 14 text "Reset sky" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 36 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_reset" } }
  itemDef { name b_sky_nofloor type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 306 90 14 text "No floor" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 45 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_sky_nofloor" } }
  itemDef { name sky_note2 text "Sun here: the sun comes from the direction of the view." rect 326 326 308 12 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }
  itemDef { name sky_note3 text "Cloud: sun to sky light (physical, hybrid). Floor: minimum lighting, any mode." rect 326 338 308 12 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }
)MENU";

static const char s_menuTextEmissive[] = R"MENU(
  itemDef { name emi_title text "Emissive shaders" rect 326 50 200 12 font 2 textscale .6 textaligny 0 forecolor 1 1 1 1 visible 1 decoration }
  itemDef { name e_emi_search type ITEM_TYPE_EDITFIELD text "Search:" cvar "ui_ledit_emi_search" maxchars 24 rect 440 50 194 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }

  itemDef { name l_emi type ITEM_TYPE_LISTBOX style WINDOW_STYLE_FILLED rect 326 66 308 200 elementwidth 300 elementheight 11 elementtype LISTBOX_TEXT feeder 33
   font 2 textscale .42 border 1 bordersize 1 bordercolor 1 .682 0 .6 backcolor 0 0 0 .55 forecolor .85 .85 .85 1 outlinecolor 1 .682 0 .3 visible 1
   columns 4  0 22 22  24 34 34  60 44 44  106 190 190
   action { play "sound/interface/button1.wav" } }
  itemDef { name emi_cols text "index  polygons  scale  shader" rect 326 268 308 12 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }

  itemDef { name e_emi_scale type ITEM_TYPE_EDITFIELD text "Multiplier (0-100):" cvar "ui_ledit_emi_scale" maxchars 10 rect 326 288 240 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_emi_set type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 574 287 60 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_emi_set" } }
  itemDef { name b_emi_reset type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 308 60 14 text "Reset" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_emi_reset" } }
  itemDef { name b_emi_resetall type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 388 308 70 14 text "Reset all" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 35 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_emi_resetall" } }
  itemDef { name emi_note text "The multiplier scales the light and the glow of the surface. A click on a shader selects it in the game: its dots get a yellow frame (ledit_show 2)." rect 326 332 308 24 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration autowrapped }
)MENU";

static const char s_menuTextMaterials[] = R"MENU(
  itemDef { name mat_title text "Materials with overrides" rect 326 50 120 12 font 2 textscale .6 textaligny 0 forecolor 1 1 1 1 visible 1 decoration }
  itemDef { name e_mat_search type ITEM_TYPE_EDITFIELD text "Search:" cvar "ui_ledit_mat_search" maxchars 24 rect 450 50 184 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }

  itemDef { name l_mat type ITEM_TYPE_LISTBOX style WINDOW_STYLE_FILLED rect 326 66 308 86 elementwidth 300 elementheight 11 elementtype LISTBOX_TEXT feeder 35
   font 2 textscale .42 border 1 bordersize 1 bordercolor 1 .682 0 .6 backcolor 0 0 0 .55 forecolor .85 .85 .85 1 outlinecolor 1 .682 0 .3 visible 1
   columns 3  0 30 30  32 170 170  206 94 94
   action { play "sound/interface/button1.wav" } }
  itemDef { name mat_col_name text "layer   shader" rect 326 154 200 12 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }
  itemDef { name mat_col_set text "set fields" rect 532 154 100 12 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }

  itemDef { name b_mat_addsel type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 168 70 14 text "Add to sel." font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 35 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_addsel" } }
  itemDef { name b_mat_deselect type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 398 168 60 14 text "Deselect" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_deselect" } }
  itemDef { name b_mat_reset type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 460 168 60 14 text "Reset row" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_reset" } }
  itemDef { name b_mat_resetall type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 522 168 112 14 text "Reset all (layer)" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 56 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_resetall" } }
  itemDef { name b_mat_surface type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 326 186 100 14 text "Surface mode" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 50 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_surface" } }
  itemDef { name b_mat_tomap type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 430 186 100 14 text "Edits to map" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 50 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_scope_map" } }
  itemDef { name b_mat_toglobal type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 534 186 100 14 text "Edits to global" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 50 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_scope_global" } }
  itemDef { name b_mat_movemap type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 430 204 100 14 text "Move to map" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 50 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_move_map" } }
  itemDef { name b_mat_moveglobal type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 534 204 100 14 text "Move to global" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 50 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_move_global" } }

  itemDef { name mat_vals cvar "ui_ledit_mat_head" rect 326 224 308 12 font 2 textscale .6 textaligny 0 forecolor 1 1 1 1 visible 1 decoration }
  itemDef { name f_mat_kind type ITEM_TYPE_MULTI text "Kind:" cvar "ui_ledit_mat_kind" rect 326 240 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1
   cvarStrList { "Default" "keep" "Regular" "regular" "Mirror" "mirror" "Glass" "glass" "Water" "water" }
   action { play "sound/interface/button1.wav" } }
  itemDef { name b_mat_set_kind type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 239 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_kind" } }
  itemDef { name b_mat_keep_kind type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 239 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_kind" } }
  itemDef { name e_mat_rough type ITEM_TYPE_EDITFIELD text "Roughness (0-1):" cvar "ui_ledit_mat_rough" maxchars 12 rect 326 258 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_mat_set_rough type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 257 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_rough" } }
  itemDef { name b_mat_keep_rough type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 257 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_rough" } }
  itemDef { name e_mat_metal type ITEM_TYPE_EDITFIELD text "Metalness (0-1):" cvar "ui_ledit_mat_metal" maxchars 12 rect 326 276 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_mat_set_metal type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 275 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_metal" } }
  itemDef { name b_mat_keep_metal type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 275 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_metal" } }
  itemDef { name e_mat_spec type ITEM_TYPE_EDITFIELD text "Specular (0-4):" cvar "ui_ledit_mat_spec" maxchars 12 rect 326 294 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_mat_set_spec type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 293 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_spec" } }
  itemDef { name b_mat_keep_spec type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 293 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_spec" } }
  itemDef { name e_mat_bump type ITEM_TYPE_EDITFIELD text "Bump (0-4):" cvar "ui_ledit_mat_bump" maxchars 12 rect 326 312 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_mat_set_bump type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 311 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_bump" } }
  itemDef { name b_mat_keep_bump type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 311 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_bump" } }
  itemDef { name e_mat_albedo type ITEM_TYPE_EDITFIELD text "Albedo (0-4):" cvar "ui_ledit_mat_albedo" maxchars 12 rect 326 330 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_mat_set_albedo type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 329 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_albedo" } }
  itemDef { name b_mat_keep_albedo type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 329 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_albedo" } }
  itemDef { name e_mat_emission type ITEM_TYPE_EDITFIELD text "Emission (0-100):" cvar "ui_ledit_mat_emission" maxchars 12 rect 326 348 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_mat_set_emission type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 347 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_emission" } }
  itemDef { name b_mat_keep_emission type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 347 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_emission" } }
  itemDef { name e_mat_tint type ITEM_TYPE_EDITFIELD text "Tint r g b (0-1):" cvar "ui_ledit_mat_tint" maxchars 24 rect 326 366 190 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1 }
  itemDef { name b_mat_set_tint type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 520 365 54 14 text "Set" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_set_tint" } }
  itemDef { name b_mat_keep_tint type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 580 365 54 14 text "Default" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 27 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_keep_tint" } }

  itemDef { name f_mat_filter type ITEM_TYPE_MULTI text "Paste:" cvar "ui_ledit_mat_filter" rect 326 388 150 12 font 2 textscale .5 textaligny 1 forecolor 1 .682 0 1 visible 1
   cvarStrList { "All" "all" "Surface" "surface" "Kind" "kind" "Emission" "emission" "Albedo" "albedo" }
   action { play "sound/interface/button1.wav" } }
  itemDef { name b_mat_copy type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 480 387 70 14 text "Copy" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 35 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_copy" } }
  itemDef { name b_mat_paste type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 556 387 78 14 text "Paste" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 39 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_paste" } }
)MENU";

// Second part of the Materials page: presets. A separate literal keeps each one under the compiler limit.
static const char s_menuTextMaterials2[] = R"MENU(
  itemDef { name l_mat_preset type ITEM_TYPE_LISTBOX style WINDOW_STYLE_FILLED rect 326 405 228 34 elementwidth 220 elementheight 10 elementtype LISTBOX_TEXT feeder 36
   font 2 textscale .4 border 1 bordersize 1 bordercolor 1 .682 0 .6 backcolor 0 0 0 .55 forecolor .85 .85 .85 1 outlinecolor 1 .682 0 .3 visible 1
   columns 2  0 100 100  104 116 116
   action { play "sound/interface/button1.wav" } }
  itemDef { name b_mat_preset type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 558 405 76 14 text "Apply preset" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 38 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_mat_preset" } }
  itemDef { name mat_preset_note text "on the selection (edit layer)" rect 558 421 76 18 font 2 textscale .35 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration autowrapped }
  itemDef { name mat_note text "Fields: game selection. Default removes a field." rect 326 442 244 12 font 2 textscale .35 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }
)MENU";

static const char s_menuTextClose[] = R"MENU(
  itemDef { name b_close type ITEM_TYPE_BUTTON style WINDOW_STYLE_FILLED rect 574 440 60 14 text "Close" font 2 textscale .5 textalign ITEM_ALIGN_CENTER textalignx 30 textaligny 2 forecolor 1 .682 0 1 backcolor .12 .06 0 .9 border 1 bordersize 1 bordercolor 1 .682 0 .6 visible 1
   action { play "sound/interface/button1.wav" ; uiScript "ledit_close" } }
  itemDef { name hint text "Esc closes the menu. Every change can be undone with Ctrl+Z." rect 326 460 308 12 font 2 textscale .4 textaligny 0 forecolor .6 .6 .6 1 visible 1 decoration }
 }
}
)MENU";

static const char *const s_menuFilters[] = { "all", "added", "entity", "lgt", "modified", "disabled", "spots" };

static std::vector<int>	s_rows;						// ids of the lights that pass the filter
static qboolean			s_rowsValid;
static int				s_rowsGeneration;
static int				s_rowsCount;
static char				s_rowsFilter[LE_FILTER_LEN];
static char				s_rowsSearch[LE_SEARCH_LEN];
static qboolean			s_warned;					// "no API" message printed since the menu opened

static std::vector<int>	s_emiRows;					// indices of the emissive shaders that pass the search
static qboolean			s_emiRowsValid;
static int				s_emiRowsGeneration;
static int				s_emiRowsCount;
static char				s_emiRowsSearch[LE_SEARCH_LEN];

typedef struct {
	int		layer;						// RTX_MAT_LAYER_*
	int		fields;						// RTX_MAT_F_* bits of the entry
	char	name[RTX_MAT_NAME_LEN];
} ledMatRow_t;

static std::vector<ledMatRow_t>	s_matRows;		// overrides of both layers that pass the search

typedef struct {
	int		fields;
	char	name[RTX_MAT_PRESET_NAME_LEN];
} ledPresetRow_t;

static std::vector<ledPresetRow_t>	s_presetRows;	// presets of the renderer
static qboolean			s_presetRowsValid;
static int				s_presetRowsGeneration;		// a reload of the presets also changes Generation
static qboolean			s_matRowsValid;
static int				s_matRowsGeneration;
static int				s_matRowsCount;
static char				s_matRowsSearch[LE_SEARCH_LEN];

static int				s_seenSel = -2;				// last values of ledit_sel and ledit_emi_sel that the menu followed
static int				s_seenEmi = -2;
static rtxSkyDesc_t		s_seenSky;					// last sky that the fields were loaded from
static qboolean			s_seenSkyValid;
static qboolean			s_seenMatPage;				// the Materials page was shown at the last frame
static char				s_seenMatSel[RTX_MAT_NAME_LEN];	// ledit_mat_sel that the material fields show
static int				s_seenMatCount;
static rtxMaterialOverride_t	s_seenMatEff;		// effective override and emissive factor that the fields show
static float			s_seenMatScale;

/*
=================
LE_Api

Returns the light edit table of the renderer, or NULL when it is missing, of another version
or not available (no RTX path, no world).
=================
*/
static const rtxLightEditAPI_t *LE_Api( void )
{
	if ( !re.GetExtension )
	{
		return NULL;
	}

	const rtxLightEditAPI_t *api = (const rtxLightEditAPI_t *)re.GetExtension( RTX_LIGHTEDIT_API_NAME );
	if ( !api || api->version != RTX_LIGHTEDIT_API_VERSION )
	{
		return NULL;
	}
	if ( !api->IsAvailable || !api->Count || !api->Get || !api->GetStats || !api->Generation )
	{
		return NULL;
	}
	return api->IsAvailable() ? api : NULL;
}

// Same as LE_Api; prints a message the first time it fails after the menu opened.
static const rtxLightEditAPI_t *LE_ApiOrWarn( void )
{
	const rtxLightEditAPI_t *api = LE_Api();

	if ( !api && !s_warned )
	{
		s_warned = qtrue;
		Com_Printf( "light edit: the renderer gives no light list (RTX path off or no world)\n" );
	}
	return api;
}

static void LE_CvarString( const char *name, char *out, int size )
{
	ui.Cvar_VariableStringBuffer( name, out, size );
}

static void LE_Exec( const char *fmt, ... )
{
	va_list	args;
	char	text[256];

	va_start( args, fmt );
	Q_vsnprintf( text, sizeof( text ) - 1, fmt, args );
	va_end( args );
	Q_strcat( text, sizeof( text ), "\n" );
	ui.Cmd_ExecuteText( EXEC_APPEND, text );
}

static void LE_CvarFloat( const char *name, float value )
{
	ui.Cvar_Set( name, va( "%g", value ) );
}

static void LE_EnsureCvars( void )
{
	ui.Cvar_Create( "ui_ledit_filter", "all", 0 );
	ui.Cvar_Create( "ui_ledit_search", "", 0 );
	ui.Cvar_Create( "ui_ledit_row", "-1", 0 );
	ui.Cvar_Create( "ui_ledit_hue", "0", 0 );
	ui.Cvar_Create( "ui_ledit_sat", "0", 0 );
	ui.Cvar_Create( "ui_ledit_val", "1", 0 );
	ui.Cvar_Create( "ui_ledit_temp", "6500", 0 );
	ui.Cvar_Create( "ui_ledit_intensity", "0", 0 );
	ui.Cvar_Create( "ui_ledit_radius", "0", 0 );
	ui.Cvar_Create( "ui_ledit_page", "lights", 0 );
	ui.Cvar_Create( "ui_ledit_open", "0", 0 );
	ui.Cvar_Create( "ui_ledit_name", "", 0 );
	ui.Cvar_Create( "ui_ledit_cone_ext", "35", 0 );
	ui.Cvar_Create( "ui_ledit_cone_int", "25", 0 );
	ui.Cvar_Create( "ui_ledit_sun_az", "0", 0 );
	ui.Cvar_Create( "ui_ledit_sun_el", "30", 0 );
	ui.Cvar_Create( "ui_ledit_sun_angle", "4", 0 );
	ui.Cvar_Create( "ui_ledit_sun_bright", "1", 0 );
	ui.Cvar_Create( "ui_ledit_sun_color", "1 1 1", 0 );
	ui.Cvar_Create( "ui_ledit_sky_diffuse", "0", 0 );
	ui.Cvar_Create( "ui_ledit_amb_color", "1 1 1", 0 );
	ui.Cvar_Create( "ui_ledit_amb_int", "0", 0 );
	ui.Cvar_Create( "ui_ledit_emi_search", "", 0 );
	ui.Cvar_Create( "ui_ledit_emi_row", "-1", 0 );
	ui.Cvar_Create( "ui_ledit_emi_scale", "1", 0 );
	ui.Cvar_Create( "ui_ledit_mat_search", "", 0 );
	ui.Cvar_Create( "ui_ledit_mat_name", "", 0 );
	ui.Cvar_Create( "ui_ledit_mat_kind", "keep", 0 );
	ui.Cvar_Create( "ui_ledit_mat_rough", "1", 0 );
	ui.Cvar_Create( "ui_ledit_mat_metal", "0", 0 );
	ui.Cvar_Create( "ui_ledit_mat_spec", "1", 0 );
	ui.Cvar_Create( "ui_ledit_mat_bump", "1", 0 );
	ui.Cvar_Create( "ui_ledit_mat_albedo", "1", 0 );
	ui.Cvar_Create( "ui_ledit_mat_emission", "1", 0 );
	ui.Cvar_Create( "ui_ledit_mat_tint", "1 1 1", 0 );
	ui.Cvar_Create( "ui_ledit_mat_filter", "all", 0 );
	ui.Cvar_Create( "ui_ledit_mat_head", "", 0 );
	ui.Cvar_Create( "ui_ledit_mat_preset", "", 0 );
}

/*
=================
LE_ParseBuffer

Parses the menu text like UI_ParseMenu does, from a buffer that the caller keeps.
The parse session ends on every path and the buffer is not freed here.
=================
*/
static void LE_ParseBuffer( const char *text, const char *name )
{
	COM_BeginParseSession();
	Q_strncpyz( parseData[parseDataCount].fileName, name, sizeof( parseData[0].fileName ) );
	parseData[parseDataCount].bufferStart = text;
	parseData[parseDataCount].bufferCurrent = text;

	while ( 1 )
	{
		const char *token = PC_ParseExt();

		if ( !*token || *token == '}' )
		{
			break;
		}
		if ( *token == '{' )
		{
			continue;
		}
		if ( Q_stricmp( token, "menudef" ) == 0 )
		{
			Menu_New( (char *)text );
			continue;
		}
		PC_ParseWarning( va( "Invalid keyword '%s'", token ) );
	}

	COM_EndParseSession();
}

// Shows the items of a page only while ui_ledit_page has that value: each "visible 1" gets the test.
static std::string LE_TagPage( const char *items, const char *page )
{
	static const char	key[] = "visible 1";
	const std::string	tag = std::string( key ) + " cvarTest \"ui_ledit_page\" showCvar { \"" + page + "\" }";
	std::string			text( items );

	for ( size_t pos = text.find( key ); pos != std::string::npos; pos = text.find( key, pos + tag.size() ) )
	{
		text.replace( pos, sizeof( key ) - 1, tag );
	}
	return text;
}

/*
=================
LE_LoadMenu

Loads the menu from ui/lightedit.menu when the file exists, else from the embedded text.
=================
*/
static qboolean LE_LoadMenu( void )
{
	if ( Menus_FindByName( LE_MENU_NAME ) )
	{
		return qtrue;
	}
	if ( Menu_Count() >= MAX_MENUS )
	{
		Com_Printf( "light edit: too many menus, cannot load %s\n", LE_MENU_NAME );
		return qfalse;
	}

	char *fileBuffer = NULL;
	const long len = ui.FS_ReadFile( LE_MENU_FILE, (void **)&fileBuffer );

	if ( len > 0 && fileBuffer )
	{
		std::string text( fileBuffer, (size_t)len );

		ui.FS_FreeFile( fileBuffer );
		LE_ParseBuffer( text.c_str(), LE_MENU_FILE );
	}
	else
	{
		std::string text( s_menuTextHead );

		text += LE_TagPage( s_menuTextLights1, "lights" );
		text += LE_TagPage( s_menuTextLights2, "lights" );
		text += LE_TagPage( s_menuTextSky, "sky" );
		text += LE_TagPage( s_menuTextEmissive, "emissive" );
		text += LE_TagPage( s_menuTextMaterials, "materials" );
		text += LE_TagPage( s_menuTextMaterials2, "materials" );
		text += s_menuTextClose;
		LE_ParseBuffer( text.c_str(), "lightedit (built in)" );
	}

	if ( !Menus_FindByName( LE_MENU_NAME ) )
	{
		Com_Printf( "light edit: the menu %s did not load\n", LE_MENU_NAME );
		return qfalse;
	}
	return qtrue;
}

/*
=================
UI_LightEdit_ConsoleCommand

ledit_menu: opens the menu while the mode is active. UI_ConsoleCommand calls this before its
save check, because the game refuses saves during the mode.
=================
*/
qboolean UI_LightEdit_ConsoleCommand( void )
{
	char cmd[MAX_STRING_CHARS];
	char active[16];

	ui.Argv( 0, cmd, sizeof( cmd ) );
	if ( Q_stricmp( cmd, "ledit_menu" ) != 0 )
	{
		return qfalse;
	}

	LE_CvarString( "ledit_active", active, sizeof( active ) );
	if ( atoi( active ) != 1 )
	{
		Com_Printf( "light edit: not active\n" );
		return qtrue;
	}
	// The cvars come first: the menu parse creates its item cvars with an empty value.
	LE_EnsureCvars();
	if ( !LE_LoadMenu() )
	{
		return qtrue;
	}

	s_warned = qfalse;
	s_rowsValid = qfalse;
	s_emiRowsValid = qfalse;
	s_matRowsValid = qfalse;
	s_seenSel = s_seenEmi = -2;
	s_seenSkyValid = qfalse;
	s_seenMatPage = qfalse;
	LE_ApiOrWarn();

	Menus_CloseByName( "mainhud" );
	Menus_ActivateByName( LE_MENU_NAME );
	ui.Cvar_Set( "ui_ledit_open", "1" );
	UI_Cursor_Show( qtrue );
	ui.Key_SetCatcher( ui.Key_GetCatcher() | KEYCATCH_UI );
	return qtrue;
}

/*
=================
LE_RowPasses

Tests one light against the filter and the lower-case search text.
=================
*/
static qboolean LE_RowPasses( const rtxLightDesc_t *d, const char *filter, const char *search )
{
	// A deleted light is gone. A compacted light shows in the filter "disabled" only, to restore it.
	if ( ( d->flags & RTX_LFLAG_DELETED ) && !( d->flags & RTX_LFLAG_COMPACTED ) )
	{
		return qfalse;
	}
	if ( ( d->flags & RTX_LFLAG_COMPACTED ) && Q_stricmp( filter, "disabled" ) )
	{
		return qfalse;
	}
	// The emissive surfaces are many: they show in the filters emissive, modified and disabled only.
	if ( d->source == RTX_LSRC_EMISSIVE && Q_stricmp( filter, "emissive" ) && Q_stricmp( filter, "modified" ) && Q_stricmp( filter, "disabled" ) )
	{
		return qfalse;
	}
	if ( !Q_stricmp( filter, "emissive" ) && d->source != RTX_LSRC_EMISSIVE )
	{
		return qfalse;
	}
	if ( !Q_stricmp( filter, "added" ) && d->source != RTX_LSRC_ADDED )
	{
		return qfalse;
	}
	if ( !Q_stricmp( filter, "entity" ) && d->source != RTX_LSRC_ENTITY )
	{
		return qfalse;
	}
	if ( !Q_stricmp( filter, "lgt" ) && d->source != RTX_LSRC_LGT )
	{
		return qfalse;
	}
	if ( !Q_stricmp( filter, "modified" ) && !( d->flags & RTX_LFLAG_MODIFIED ) )
	{
		return qfalse;
	}
	if ( !Q_stricmp( filter, "disabled" ) && !( d->flags & ( RTX_LFLAG_DISABLED | RTX_LFLAG_COMPACTED ) ) )
	{
		return qfalse;
	}
	if ( !Q_stricmp( filter, "spots" ) && d->type != RTX_LTYPE_SPOT )
	{
		return qfalse;
	}
	if ( search[0] )
	{
		char name[RTX_LIGHTEDIT_NAME_LEN];

		Q_strncpyz( name, d->name, sizeof( name ) );
		Q_strlwr( name );
		if ( !strstr( name, search ) )
		{
			return qfalse;
		}
	}
	return qtrue;
}

/*
=================
LE_Rows

Returns the ids of the visible lights. The list rebuilds when the light list, the filter or
the search text changes.
=================
*/
static const std::vector<int> &LE_Rows( const rtxLightEditAPI_t *api )
{
	char filter[LE_FILTER_LEN], search[LE_SEARCH_LEN];

	if ( !api )
	{
		s_rows.clear();
		s_rowsValid = qfalse;
		return s_rows;
	}

	LE_CvarString( "ui_ledit_filter", filter, sizeof( filter ) );
	LE_CvarString( "ui_ledit_search", search, sizeof( search ) );
	Q_strlwr( search );

	const int count = api->Count();
	const int generation = api->Generation();

	if ( s_rowsValid && count == s_rowsCount && generation == s_rowsGeneration
		&& !strcmp( filter, s_rowsFilter ) && !strcmp( search, s_rowsSearch ) )
	{
		return s_rows;
	}

	s_rows.clear();
	for ( int id = 0; id < count; id++ )
	{
		rtxLightDesc_t d;

		if ( api->Get( id, &d ) && LE_RowPasses( &d, filter, search ) )
		{
			s_rows.push_back( id );
		}
	}

	s_rowsValid = qtrue;
	s_rowsCount = count;
	s_rowsGeneration = generation;
	Q_strncpyz( s_rowsFilter, filter, sizeof( s_rowsFilter ) );
	Q_strncpyz( s_rowsSearch, search, sizeof( s_rowsSearch ) );
	return s_rows;
}

int UI_LightEdit_FeederCount( void )
{
	return (int)LE_Rows( LE_Api() ).size();
}

/*
=================
UI_LightEdit_FeederItemText

Columns: id, source, type, intensity, flags (M modified, D disabled, C compacted, S in solid, m muted), name.
=================
*/
const char *UI_LightEdit_FeederItemText( int index, int column )
{
	static char		buffers[8][64];
	static int		next;
	rtxLightDesc_t	d;

	const rtxLightEditAPI_t *api = LE_Api();
	const std::vector<int> &rows = LE_Rows( api );

	if ( !api || index < 0 || index >= (int)rows.size() || !api->Get( rows[index], &d ) )
	{
		return "";
	}

	char *out = buffers[next++ & 7];

	switch ( column )
	{
	case 0:
		Com_sprintf( out, 64, "%d", d.id );
		break;
	case 1:
		if ( d.source == RTX_LSRC_ADDED )
		{
			Com_sprintf( out, 64, "added" );
		}
		else
		{
			Com_sprintf( out, 64, "%s %d", d.source == RTX_LSRC_ENTITY ? "ent" : d.source == RTX_LSRC_EMISSIVE ? "emi" : "lgt", d.sourceKey );
		}
		break;
	case 2:
		if ( d.type == RTX_LTYPE_RECT )
		{
			Com_sprintf( out, 64, "rect %.4gx%.4g", d.width, d.height );
		}
		else
		{
			Com_sprintf( out, 64, "%s", d.type == RTX_LTYPE_SPOT ? "spot" : d.type == RTX_LTYPE_SURFACE ? "surface" : "sphere" );
		}
		if ( d.style )
		{
			Q_strcat( out, 64, va( " s%d", d.style ) );
		}
		break;
	case 3:
		Com_sprintf( out, 64, "%.5g", d.intensity );
		break;
	case 4:
		Com_sprintf( out, 64, "%s%s%s%s%s", ( d.flags & RTX_LFLAG_MODIFIED ) ? "M" : "", ( d.flags & RTX_LFLAG_DISABLED ) ? "D" : "",
			( d.flags & RTX_LFLAG_COMPACTED ) ? "C" : "", ( d.flags & RTX_LFLAG_IN_SOLID ) ? "S" : "",
			( d.flags & RTX_LFLAG_MUTED ) ? "m" : "" );
		break;
	case 5:
		Com_sprintf( out, 64, "%s", d.name );
		break;
	default:
		return "";
	}
	return out;
}

/*
=================
UI_LightEdit_FeederSelection

A click on a row stores its id in ui_ledit_row and selects the light in the cgame.
=================
*/
void UI_LightEdit_FeederSelection( int index )
{
	const rtxLightEditAPI_t *api = LE_Api();
	const std::vector<int> &rows = LE_Rows( api );

	if ( !api || index < 0 || index >= (int)rows.size() )
	{
		return;
	}
	ui.Cvar_Set( "ui_ledit_row", va( "%d", rows[index] ) );
	LE_Exec( "ledit_select %d", rows[index] );
}

/*
=================
Emissive shaders (page "emissive", feeder FEEDER_LIGHTEDIT_EMI)

The rows are the shader indices of the API that pass the search text.
=================
*/
static qboolean LE_EmiApi( const rtxLightEditAPI_t *api )
{
	return (qboolean)( api && api->CountEmissiveShaders && api->GetEmissiveShader );
}

static const std::vector<int> &LE_EmiRows( const rtxLightEditAPI_t *api )
{
	char search[LE_SEARCH_LEN];

	if ( !LE_EmiApi( api ) )
	{
		s_emiRows.clear();
		s_emiRowsValid = qfalse;
		return s_emiRows;
	}

	LE_CvarString( "ui_ledit_emi_search", search, sizeof( search ) );
	Q_strlwr( search );

	const int count = api->CountEmissiveShaders();
	const int generation = api->Generation();

	if ( s_emiRowsValid && count == s_emiRowsCount && generation == s_emiRowsGeneration
		&& !strcmp( search, s_emiRowsSearch ) )
	{
		return s_emiRows;
	}

	s_emiRows.clear();
	for ( int i = 0; i < count; i++ )
	{
		char name[96];

		if ( !api->GetEmissiveShader( i, name, sizeof( name ), NULL, NULL ) )
		{
			continue;
		}
		Q_strlwr( name );
		if ( !search[0] || strstr( name, search ) )
		{
			s_emiRows.push_back( i );
		}
	}

	s_emiRowsValid = qtrue;
	s_emiRowsCount = count;
	s_emiRowsGeneration = generation;
	Q_strncpyz( s_emiRowsSearch, search, sizeof( s_emiRowsSearch ) );
	return s_emiRows;
}

int UI_LightEdit_EmiFeederCount( void )
{
	return (int)LE_EmiRows( LE_Api() ).size();
}

// Columns: shader index, polygons, scale (a "*" when it is not 1), name.
const char *UI_LightEdit_EmiFeederItemText( int index, int column )
{
	static char	buffers[8][96];
	static int	next;
	char		name[96];
	float		scale = 1.0f;
	int			polys = 0;

	const rtxLightEditAPI_t *api = LE_Api();
	const std::vector<int> &rows = LE_EmiRows( api );

	if ( !LE_EmiApi( api ) || index < 0 || index >= (int)rows.size()
		|| !api->GetEmissiveShader( rows[index], name, sizeof( name ), &scale, &polys ) )
	{
		return "";
	}

	char *out = buffers[next++ & 7];

	switch ( column )
	{
	case 0:
		Com_sprintf( out, 96, "%d", rows[index] );
		break;
	case 1:
		Com_sprintf( out, 96, "%d", polys );
		break;
	case 2:
		Com_sprintf( out, 96, "%g%s", scale, scale != 1.0f ? " *" : "" );
		break;
	case 3:
		Q_strncpyz( out, name, 96 );
		break;
	default:
		return "";
	}
	return out;
}

// A click on a row stores the shader in ui_ledit_emi_row, loads its scale and selects it in the cgame.
void UI_LightEdit_EmiFeederSelection( int index )
{
	const rtxLightEditAPI_t *api = LE_Api();
	const std::vector<int> &rows = LE_EmiRows( api );
	float scale = 1.0f;

	if ( !LE_EmiApi( api ) || index < 0 || index >= (int)rows.size() )
	{
		return;
	}
	api->GetEmissiveShader( rows[index], NULL, 0, &scale, NULL );
	ui.Cvar_Set( "ui_ledit_emi_row", va( "%d", rows[index] ) );
	LE_CvarFloat( "ui_ledit_emi_scale", scale );
	LE_Exec( "ledit_emissive_select %d", rows[index] );
}

/*
=================
Materials (page "materials", feeder FEEDER_LIGHTEDIT_MAT)

The rows are the overrides of both layers whose shader name passes the search text.
=================
*/
static const char *const s_matKinds[] = { "keep", "regular", "mirror", "glass", "water" };

static qboolean LE_MatApi( const rtxLightEditAPI_t *api )
{
	return (qboolean)( api && api->CountMaterialOverrides && api->GetMaterialOverride && api->GetMaterial );
}

static const std::vector<ledMatRow_t> &LE_MatRows( const rtxLightEditAPI_t *api )
{
	char search[LE_SEARCH_LEN];

	if ( !LE_MatApi( api ) )
	{
		s_matRows.clear();
		s_matRowsValid = qfalse;
		return s_matRows;
	}

	LE_CvarString( "ui_ledit_mat_search", search, sizeof( search ) );
	Q_strlwr( search );

	const int counts[RTX_MAT_NUM_LAYERS] = { api->CountMaterialOverrides( RTX_MAT_LAYER_MAP ), api->CountMaterialOverrides( RTX_MAT_LAYER_GLOBAL ) };
	const int generation = api->Generation();

	if ( s_matRowsValid && counts[0] + counts[1] == s_matRowsCount && generation == s_matRowsGeneration
		&& !strcmp( search, s_matRowsSearch ) )
	{
		return s_matRows;
	}

	s_matRows.clear();
	for ( int l = 0; l < RTX_MAT_NUM_LAYERS; l++ )
	{
		for ( int i = 0; i < counts[l]; i++ )
		{
			ledMatRow_t				row;
			rtxMaterialOverride_t	o;
			char					lower[RTX_MAT_NAME_LEN];

			if ( !api->GetMaterialOverride( l, i, row.name, sizeof( row.name ), &o ) )
			{
				continue;
			}
			Q_strncpyz( lower, row.name, sizeof( lower ) );
			Q_strlwr( lower );
			if ( search[0] && !strstr( lower, search ) )
			{
				continue;
			}
			row.layer = l;
			row.fields = o.fields;
			s_matRows.push_back( row );
		}
	}

	s_matRowsValid = qtrue;
	s_matRowsCount = counts[0] + counts[1];
	s_matRowsGeneration = generation;
	Q_strncpyz( s_matRowsSearch, search, sizeof( s_matRowsSearch ) );
	return s_matRows;
}

int UI_LightEdit_MatFeederCount( void )
{
	return (int)LE_MatRows( LE_Api() ).size();
}

// Columns: layer, shader name, short names of the fields that are set ("kind rough ..", cut at LE_MAT_SET_SHOWN).
#define LE_MAT_SET_SHOWN	20
#define LE_MAT_NAME_SHOWN	30

const char *UI_LightEdit_MatFeederItemText( int index, int column )
{
	static char	buffers[8][RTX_MAT_NAME_LEN + 8];
	static int	next;
	static const struct { int bit; const char *word; } fieldWords[] = {
		{ RTX_MAT_F_KIND, "kind" }, { RTX_MAT_F_ROUGHNESS, "rough" }, { RTX_MAT_F_METALNESS, "metal" }, { RTX_MAT_F_SPECULAR, "spec" },
		{ RTX_MAT_F_BUMP, "bump" }, { RTX_MAT_F_ALBEDO, "albedo" }, { RTX_MAT_F_EMISSION, "emit" }, { RTX_MAT_F_TINT, "tint" }
	};

	const std::vector<ledMatRow_t> &rows = LE_MatRows( LE_Api() );

	if ( index < 0 || index >= (int)rows.size() )
	{
		return "";
	}

	char *out = buffers[next++ & 7];
	const ledMatRow_t &row = rows[index];

	switch ( column )
	{
	case 0:
		Q_strncpyz( out, row.layer == RTX_MAT_LAYER_MAP ? "map" : "global", sizeof( buffers[0] ) );
		break;
	case 1:
	{
		// Cut at the start: the column has room for LE_MAT_NAME_SHOWN characters; the end of a name differs most.
		const int len = (int)strlen( row.name );

		if ( len > LE_MAT_NAME_SHOWN )
		{
			Com_sprintf( out, sizeof( buffers[0] ), "~%s", row.name + len - ( LE_MAT_NAME_SHOWN - 1 ) );
		}
		else
		{
			Q_strncpyz( out, row.name, sizeof( buffers[0] ) );
		}
		break;
	}
	case 2:
		out[0] = 0;
		for ( size_t i = 0; i < ARRAY_LEN( fieldWords ); i++ )
		{
			if ( row.fields & fieldWords[i].bit )
			{
				Q_strcat( out, sizeof( buffers[0] ), out[0] ? va( " %s", fieldWords[i].word ) : fieldWords[i].word );
			}
		}
		if ( strlen( out ) > LE_MAT_SET_SHOWN )
		{
			Q_strncpyz( out + LE_MAT_SET_SHOWN - 2, "..", 3 );
		}
		break;
	default:
		return "";
	}
	return out;
}

// Fills the value fields from the effective override of the material, else from the start values of the tracer.
static void LE_LoadMatFields( const rtxLightEditAPI_t *api, const char *name )
{
	rtxMaterialDesc_t	d;

	if ( !api->GetMaterial( -1, name, &d ) )
	{
		return;
	}

	const rtxMaterialOverride_t *e = &d.effective;
	float						scale = 1.0f;

	ui.Cvar_Set( "ui_ledit_mat_kind", s_matKinds[( e->fields & RTX_MAT_F_KIND ) && e->kind >= 0 && e->kind < RTX_MATK_COUNT ? e->kind : 0] );
	LE_CvarFloat( "ui_ledit_mat_rough", ( e->fields & RTX_MAT_F_ROUGHNESS ) ? e->roughness : ( d.hasPhysicalMap ? 0.5f : 1.0f ) );
	LE_CvarFloat( "ui_ledit_mat_metal", ( e->fields & RTX_MAT_F_METALNESS ) ? e->metalness : 0.0f );
	LE_CvarFloat( "ui_ledit_mat_spec", ( e->fields & RTX_MAT_F_SPECULAR ) ? e->specular : 1.0f );
	LE_CvarFloat( "ui_ledit_mat_bump", ( e->fields & RTX_MAT_F_BUMP ) ? e->bump : 1.0f );
	LE_CvarFloat( "ui_ledit_mat_albedo", ( e->fields & RTX_MAT_F_ALBEDO ) ? e->albedo : 1.0f );
	if ( d.emissiveIndex >= 0 && api->GetEmissiveShader )
	{
		api->GetEmissiveShader( d.emissiveIndex, NULL, 0, &scale, NULL );
	}
	else if ( e->fields & RTX_MAT_F_EMISSION )
	{
		scale = e->emission;
	}
	LE_CvarFloat( "ui_ledit_mat_emission", scale );
	if ( e->fields & RTX_MAT_F_TINT )
	{
		ui.Cvar_Set( "ui_ledit_mat_tint", va( "%g %g %g", e->emissionTint[0], e->emissionTint[1], e->emissionTint[2] ) );
	}
	else
	{
		ui.Cvar_Set( "ui_ledit_mat_tint", "1 1 1" );
	}
}

// Writes the name in quotes into out. Returns qfalse for a name that a command line cannot carry.
static qboolean LE_QuoteName( const char *name, char *out, int size )
{
	if ( !name[0] || (int)strlen( name ) + 3 > size )
	{
		return qfalse;
	}
	for ( const char *c = name; *c; c++ )
	{
		if ( *c == '"' || *c == ';' || *c == '\\' || *c == '\n' || *c == '\r' )
		{
			return qfalse;
		}
	}
	Com_sprintf( out, size, "\"%s\"", name );
	return qtrue;
}

// A click on a row stores the name in ui_ledit_mat_name, loads the fields and selects the material in the cgame.
void UI_LightEdit_MatFeederSelection( int index )
{
	const rtxLightEditAPI_t *api = LE_Api();
	const std::vector<ledMatRow_t> &rows = LE_MatRows( api );
	char quoted[RTX_MAT_NAME_LEN + 2];

	if ( !LE_MatApi( api ) || index < 0 || index >= (int)rows.size() )
	{
		return;
	}
	ui.Cvar_Set( "ui_ledit_mat_name", rows[index].name );
	LE_LoadMatFields( api, rows[index].name );
	if ( LE_QuoteName( rows[index].name, quoted, sizeof( quoted ) ) )
	{
		LE_Exec( "ledit_mat_select %s", quoted );
	}
}

/*
=================
Presets (page "materials", feeder FEEDER_LIGHTEDIT_PRESET)
=================
*/
static const std::vector<ledPresetRow_t> &LE_PresetRows( const rtxLightEditAPI_t *api )
{
	if ( !api || !api->CountMaterialPresets || !api->GetMaterialPreset )
	{
		s_presetRows.clear();
		s_presetRowsValid = qfalse;
		return s_presetRows;
	}

	const int generation = api->Generation();

	if ( s_presetRowsValid && generation == s_presetRowsGeneration )
	{
		return s_presetRows;
	}

	const int count = api->CountMaterialPresets();

	s_presetRows.clear();
	for ( int i = 0; i < count; i++ )
	{
		ledPresetRow_t			row;
		rtxMaterialOverride_t	o;

		if ( api->GetMaterialPreset( i, row.name, sizeof( row.name ), &o ) )
		{
			row.fields = o.fields;
			s_presetRows.push_back( row );
		}
	}
	s_presetRowsValid = qtrue;
	s_presetRowsGeneration = generation;
	return s_presetRows;
}

int UI_LightEdit_PresetFeederCount( void )
{
	return (int)LE_PresetRows( LE_Api() ).size();
}

// Columns: name, fields that the preset sets.
const char *UI_LightEdit_PresetFeederItemText( int index, int column )
{
	static char	buffers[4][64];
	static int	next;
	static const struct { int bit; const char *word; } fieldWords[] = {
		{ RTX_MAT_F_KIND, "kind" }, { RTX_MAT_F_ROUGHNESS, "rough" }, { RTX_MAT_F_METALNESS, "metal" }, { RTX_MAT_F_SPECULAR, "spec" },
		{ RTX_MAT_F_BUMP, "bump" }, { RTX_MAT_F_ALBEDO, "albedo" }, { RTX_MAT_F_EMISSION, "emit" }, { RTX_MAT_F_TINT, "tint" }
	};

	const std::vector<ledPresetRow_t> &rows = LE_PresetRows( LE_Api() );

	if ( index < 0 || index >= (int)rows.size() )
	{
		return "";
	}

	char *out = buffers[next++ & 3];

	out[0] = 0;
	if ( column == 0 )
	{
		Q_strncpyz( out, rows[index].name, sizeof( buffers[0] ) );
	}
	else if ( column == 1 )
	{
		for ( size_t i = 0; i < ARRAY_LEN( fieldWords ); i++ )
		{
			if ( rows[index].fields & fieldWords[i].bit )
			{
				Q_strcat( out, sizeof( buffers[0] ), out[0] ? va( " %s", fieldWords[i].word ) : fieldWords[i].word );
			}
		}
	}
	return out;
}

// A click on a row only chooses the preset; "Apply preset" sends it.
void UI_LightEdit_PresetFeederSelection( int index )
{
	const std::vector<ledPresetRow_t> &rows = LE_PresetRows( LE_Api() );

	if ( index >= 0 && index < (int)rows.size() )
	{
		ui.Cvar_Set( "ui_ledit_mat_preset", rows[index].name );
	}
}

/*
=================
LE_HsvToRgb / LE_RgbToHsv

Hue in degrees (0..360), saturation and value in 0..1.
=================
*/
static void LE_HsvToRgb( float h, float s, float v, float *rgb )
{
	h = h - 360.0f * floorf( h / 360.0f );
	s = Com_Clamp( 0.0f, 1.0f, s );
	v = Com_Clamp( 0.0f, 1.0f, v );

	const float c = v * s;
	const float hp = h / 60.0f;
	const float x = c * ( 1.0f - fabsf( fmodf( hp, 2.0f ) - 1.0f ) );
	float r = 0.0f, g = 0.0f, b = 0.0f;

	if ( hp < 1.0f )		{ r = c; g = x; }
	else if ( hp < 2.0f )	{ r = x; g = c; }
	else if ( hp < 3.0f )	{ g = c; b = x; }
	else if ( hp < 4.0f )	{ g = x; b = c; }
	else if ( hp < 5.0f )	{ r = x; b = c; }
	else					{ r = c; b = x; }

	const float m = v - c;
	rgb[0] = r + m;
	rgb[1] = g + m;
	rgb[2] = b + m;
}

static void LE_RgbToHsv( const float *rgb, float *h, float *s, float *v )
{
	const float mx = Q_max( rgb[0], Q_max( rgb[1], rgb[2] ) );
	const float mn = Q_min( rgb[0], Q_min( rgb[1], rgb[2] ) );
	const float d = mx - mn;

	*v = mx;
	*s = mx > 0.0f ? d / mx : 0.0f;
	if ( d <= 0.0f )
	{
		*h = 0.0f;
		return;
	}
	if ( mx == rgb[0] )			*h = 60.0f * fmodf( ( rgb[1] - rgb[2] ) / d, 6.0f );
	else if ( mx == rgb[1] )	*h = 60.0f * ( ( rgb[2] - rgb[0] ) / d + 2.0f );
	else						*h = 60.0f * ( ( rgb[0] - rgb[1] ) / d + 4.0f );
	if ( *h < 0.0f )
	{
		*h += 360.0f;
	}
}

/*
=================
LE_TemperatureToRgb

Black body colour of 1000..12000 K (Tanner Helland approximation), normalised to a maximum of 1.
=================
*/
static void LE_TemperatureToRgb( float kelvin, float *rgb )
{
	const float t = Com_Clamp( 1000.0f, 12000.0f, kelvin ) / 100.0f;
	float r, g, b;

	r = t <= 66.0f ? 255.0f : 329.698727446f * powf( t - 60.0f, -0.1332047592f );
	g = t <= 66.0f ? 99.4708025861f * logf( t ) - 161.1195681661f : 288.1221695283f * powf( t - 60.0f, -0.0755148492f );
	b = t >= 66.0f ? 255.0f : ( t <= 19.0f ? 0.0f : 138.5177312231f * logf( t - 10.0f ) - 305.0447927307f );

	rgb[0] = Com_Clamp( 0.0f, 255.0f, r ) / 255.0f;
	rgb[1] = Com_Clamp( 0.0f, 255.0f, g ) / 255.0f;
	rgb[2] = Com_Clamp( 0.0f, 255.0f, b ) / 255.0f;

	const float mx = Q_max( rgb[0], Q_max( rgb[1], rgb[2] ) );
	if ( mx > 0.0f )
	{
		rgb[0] /= mx;
		rgb[1] /= mx;
		rgb[2] /= mx;
	}
}

static void LE_PickerColor( float *rgb )
{
	LE_HsvToRgb( ui.Cvar_VariableValue( "ui_ledit_hue" ), ui.Cvar_VariableValue( "ui_ledit_sat" ),
		ui.Cvar_VariableValue( "ui_ledit_val" ), rgb );
}

void UI_LightEdit_DrawSwatch( float x, float y, float w, float h )
{
	vec4_t	color;
	float	rgb[3];

	LE_PickerColor( rgb );
	VectorCopy( rgb, color );
	color[3] = 1.0f;
	DC->fillRect( x, y, w, h, color );

	const vec4_t border = { 1.0f, 1.0f, 1.0f, 0.8f };
	DC->drawRect( x, y, w, h, 1.0f, border );
}

// Fills the fields of the lights page from a light.
static void LE_LoadFields( const rtxLightDesc_t *d )
{
	float h, s, v;

	LE_RgbToHsv( d->color, &h, &s, &v );
	LE_CvarFloat( "ui_ledit_hue", h );
	LE_CvarFloat( "ui_ledit_sat", s );
	LE_CvarFloat( "ui_ledit_val", v );
	LE_CvarFloat( "ui_ledit_intensity", d->intensity );
	LE_CvarFloat( "ui_ledit_radius", d->radius );
	ui.Cvar_Set( "ui_ledit_name", d->name );
	if ( d->type == RTX_LTYPE_SPOT )
	{
		LE_CvarFloat( "ui_ledit_cone_ext", d->coneOuter );
		LE_CvarFloat( "ui_ledit_cone_int", d->coneInner );
	}
}

// Fills the fields of the sky page from the sky in effect.
static void LE_LoadSky( const rtxSkyDesc_t *s )
{
	LE_CvarFloat( "ui_ledit_sun_az", s->sunAzimuth );
	LE_CvarFloat( "ui_ledit_sun_el", s->sunElevation );
	LE_CvarFloat( "ui_ledit_sun_angle", s->sunAngle );
	LE_CvarFloat( "ui_ledit_sun_bright", s->sunBrightness );
	ui.Cvar_Set( "ui_ledit_sun_color", va( "%g %g %g", s->sunColor[0], s->sunColor[1], s->sunColor[2] ) );
	LE_CvarFloat( "ui_ledit_sky_diffuse", s->skyDiffuse );
	ui.Cvar_Set( "ui_ledit_amb_color", va( "%g %g %g", s->ambientColor[0], s->ambientColor[1], s->ambientColor[2] ) );
	LE_CvarFloat( "ui_ledit_amb_int", s->ambientIntensity );
}

// Chooses a row of a list box of the menu and scrolls it into view. An index of -1 chooses none.
static void LE_ShowRow( const char *itemName, int index )
{
	menuDef_t *menu = Menus_FindByName( LE_MENU_NAME );
	itemDef_t *item = menu ? Menu_FindItemByName( menu, itemName ) : NULL;
	listBoxDef_t *list = item ? (listBoxDef_t *)item->typeData : NULL;

	if ( !list )
	{
		return;
	}
	item->cursorPos = index;
	if ( index >= 0 && list->elementHeight > 0.0f )
	{
		const int visible = Q_max( 1, (int)( item->window.rect.h / list->elementHeight ) - 1 );

		if ( index < list->startPos || index >= list->startPos + visible )
		{
			list->startPos = Q_max( 0, index - visible / 2 );
		}
	}
}

static int LE_RowOf( const std::vector<int> &rows, int value )
{
	for ( size_t i = 0; i < rows.size(); i++ )
	{
		if ( rows[i] == value )
		{
			return (int)i;
		}
	}
	return -1;
}

/*
=================
LE_FollowMaterial

The Materials page shows the values of the primary material of the game (ledit_mat_sel, ledit_mat_nsel): the
fields load when the selection or its values change, and its row becomes the chosen row.
=================
*/
static void LE_FollowMaterial( const rtxLightEditAPI_t *api )
{
	char				sel[RTX_MAT_NAME_LEN], text[16];
	rtxMaterialDesc_t	d;
	float				scale = 1.0f;

	LE_CvarString( "ledit_mat_sel", sel, sizeof( sel ) );
	LE_CvarString( "ledit_mat_nsel", text, sizeof( text ) );

	const int		count = atoi( text );
	const qboolean	have = (qboolean)( sel[0] && count > 0 && api->GetMaterial( -1, sel, &d ) );

	if ( have && d.emissiveIndex >= 0 && api->GetEmissiveShader )
	{
		api->GetEmissiveShader( d.emissiveIndex, NULL, 0, &scale, NULL );
	}
	if ( s_seenMatPage && !strcmp( sel, s_seenMatSel ) && count == s_seenMatCount
		&& ( !have || ( !memcmp( &d.effective, &s_seenMatEff, sizeof( s_seenMatEff ) ) && scale == s_seenMatScale ) ) )
	{
		return;
	}
	Q_strncpyz( s_seenMatSel, sel, sizeof( s_seenMatSel ) );
	s_seenMatCount = count;
	s_seenMatScale = scale;
	memset( &s_seenMatEff, 0, sizeof( s_seenMatEff ) );
	if ( !have )
	{
		ui.Cvar_Set( "ui_ledit_mat_head", "No material selected: pick a row or aim with tool 1" );
		ui.Cvar_Set( "ui_ledit_mat_name", "" );
		LE_ShowRow( "l_mat", -1 );
		return;
	}
	s_seenMatEff = d.effective;

	const int	len = (int)strlen( sel );
	const char	*shown = len > 36 ? va( "~%s", sel + len - 35 ) : sel;
	char		head[RTX_MAT_NAME_LEN + 32];

	if ( count > 1 )
	{
		Com_sprintf( head, sizeof( head ), "Values of: %s (+%d more)", shown, count - 1 );
	}
	else
	{
		Com_sprintf( head, sizeof( head ), "Values of: %s", shown );
	}
	ui.Cvar_Set( "ui_ledit_mat_head", head );
	LE_LoadMatFields( api, sel );

	const std::vector<ledMatRow_t> &rows = LE_MatRows( api );
	int	row = -1;

	for ( size_t i = 0; i < rows.size() && row < 0; i++ )
	{
		if ( !Q_stricmp( rows[i].name, sel ) )
		{
			row = (int)i;
		}
	}
	LE_ShowRow( "l_mat", row );
	ui.Cvar_Set( "ui_ledit_mat_name", row >= 0 ? rows[row].name : "" );
}

/*
=================
LE_FollowGame

Called every frame while the menu draws. A selection that the game made (ledit_sel, ledit_emi_sel) becomes
the chosen row of its list and fills the fields. A change of the sky (command, undo) fills the sky fields.
=================
*/
static void LE_FollowGame( const rtxLightEditAPI_t *api )
{
	char text[16];

	LE_CvarString( "ledit_sel", text, sizeof( text ) );
	if ( text[0] && atoi( text ) != s_seenSel )
	{
		rtxLightDesc_t d;

		s_seenSel = atoi( text );
		if ( s_seenSel >= 0 && api->Get( s_seenSel, &d ) && !( d.flags & RTX_LFLAG_DELETED ) )
		{
			ui.Cvar_Set( "ui_ledit_row", va( "%d", s_seenSel ) );
			LE_LoadFields( &d );
			LE_ShowRow( "l_lights", LE_RowOf( LE_Rows( api ), s_seenSel ) );
		}
	}

	LE_CvarString( "ledit_emi_sel", text, sizeof( text ) );
	if ( text[0] && atoi( text ) != s_seenEmi )
	{
		float scale = 1.0f;

		s_seenEmi = atoi( text );
		if ( s_seenEmi >= 0 && LE_EmiApi( api ) && api->GetEmissiveShader( s_seenEmi, NULL, 0, &scale, NULL ) )
		{
			ui.Cvar_Set( "ui_ledit_emi_row", va( "%d", s_seenEmi ) );
			LE_CvarFloat( "ui_ledit_emi_scale", scale );
			LE_ShowRow( "l_emi", LE_RowOf( LE_EmiRows( api ), s_seenEmi ) );
		}
	}

	LE_CvarString( "ui_ledit_page", text, sizeof( text ) );

	const qboolean matPage = (qboolean)!Q_stricmp( text, "materials" );

	if ( matPage && LE_MatApi( api ) )
	{
		LE_FollowMaterial( api );
	}
	s_seenMatPage = matPage;

	rtxSkyDesc_t sky;

	memset( &sky, 0, sizeof( sky ) );
	if ( api->GetSky && api->GetSky( &sky ) )
	{
		sky.flags = 0;
		if ( !s_seenSkyValid || memcmp( &sky, &s_seenSky, sizeof( sky ) ) )
		{
			s_seenSky = sky;
			s_seenSkyValid = qtrue;
			LE_LoadSky( &sky );
		}
	}
}

void UI_LightEdit_DrawStats( float x, float y, float scale, const vec4_t color, int fontIndex )
{
	rtxLightStats_t			st;
	const rtxLightEditAPI_t	*api = LE_Api();
	char					line[160];

	if ( !api )
	{
		DC->drawText( x, y, scale, (float *)color, "no light data (RTX path off or no world)", 0, ITEM_TEXTSTYLE_SHADOWED, fontIndex );
		return;
	}

	LE_FollowGame( api );
	memset( &st, 0, sizeof( st ) );
	api->GetStats( &st );

	const int unsavedMats = api->CountUnsavedMaterials ? api->CountUnsavedMaterials( RTX_MAT_LAYER_MAP )
		+ api->CountUnsavedMaterials( RTX_MAT_LAYER_GLOBAL ) : 0;

	Com_sprintf( line, sizeof( line ), "Map %s    lights %d    emissive surfaces %d%s", st.mapName, st.numRecords - st.numEmissive,
		st.numEmissive, st.unsavedChanges || unsavedMats ? "    * unsaved" : "" );
	DC->drawText( x, y, scale, (float *)color, line, 0, ITEM_TEXTSTYLE_SHADOWED, fontIndex );

	Com_sprintf( line, sizeof( line ), "entity %d lgt %d added %d modified %d disabled %d compacted %d slots %d/%d",
		st.numEntity, st.numLgt, st.numAdded, st.numModified, st.numDisabled, st.numCompacted, st.slotsUsed, st.maxLightPolys );
	DC->drawText( x, y + 11.0f, scale, (float *)color, line, 0, ITEM_TEXTSTYLE_SHADOWED, fontIndex );
}

// Two lines on the sky page: the mode in effect, then the sun.
void UI_LightEdit_DrawSky( float x, float y, float scale, const vec4_t color, int fontIndex )
{
	static const char *const modes[] = { "global", "skybox", "physical", "hybrid" };
	const rtxLightEditAPI_t *api = LE_Api();
	rtxSkyDesc_t sky;
	char line[160];

	memset( &sky, 0, sizeof( sky ) );
	if ( !api || !api->GetSky || !api->GetSky( &sky ) )
	{
		DC->drawText( x, y, scale, (float *)color, "no sky data (RTX path off or no world)", 0, ITEM_TEXTSTYLE_SHADOWED, fontIndex );
		return;
	}

	Com_sprintf( line, sizeof( line ), "sky: %s%s  cloud %.2f  floor x%g", modes[Com_Clampi( 0, RTX_SKY_HYBRID, sky.mode )],
		sky.mode == RTX_SKY_GLOBAL ? "" : " (map)", sky.skyDiffuse, sky.ambientIntensity );
	DC->drawText( x, y, scale, (float *)color, line, 0, ITEM_TEXTSTYLE_SHADOWED, fontIndex );

	Com_sprintf( line, sizeof( line ), "sun az %.1f el %.1f  colour %.2f %.2f %.2f  x%g  angle %.1f", sky.sunAzimuth, sky.sunElevation,
		sky.sunColor[0], sky.sunColor[1], sky.sunColor[2], sky.sunBrightness, sky.sunAngle );
	DC->drawText( x, y + 11.0f, scale, (float *)color, line, 0, ITEM_TEXTSTYLE_SHADOWED, fontIndex );
}

/*
=================
LE_CurrentLight

Fills d with the light whose id is in ui_ledit_row. Prints a message and returns qfalse when
there is no such light.
=================
*/
static qboolean LE_CurrentLight( const rtxLightEditAPI_t *api, rtxLightDesc_t *d )
{
	if ( !api )
	{
		return qfalse;
	}

	const int id = (int)ui.Cvar_VariableValue( "ui_ledit_row" );

	if ( id < 0 || id >= api->Count() || !api->Get( id, d )
		|| ( ( d->flags & RTX_LFLAG_DELETED ) && !( d->flags & RTX_LFLAG_COMPACTED ) ) )
	{
		Com_Printf( "light edit: choose a light in the list first\n" );
		return qfalse;
	}
	return qtrue;
}

static qboolean LE_ParseNumber( const char *cvarName, float *out )
{
	char	text[64];
	char	*end;

	LE_CvarString( cvarName, text, sizeof( text ) );
	*out = (float)strtod( text, &end );
	if ( end == text || *end || !std::isfinite( *out ) )
	{
		Com_Printf( "light edit: %s is not a number\n", cvarName );
		return qfalse;
	}
	return qtrue;
}

// Sends the cloud and ambient floor fields as the commands that differ from the sky in effect.
static void LE_ApplyCloudAndFloor( const rtxSkyDesc_t *cur )
{
	float	diffuse, intensity, col[3];
	char	text[64];

	if ( LE_ParseNumber( "ui_ledit_sky_diffuse", &diffuse ) && fabsf( diffuse - cur->skyDiffuse ) > 0.001f )
	{
		LE_Exec( "ledit_sky_diffuse %g", diffuse );
	}

	LE_CvarString( "ui_ledit_amb_color", text, sizeof( text ) );
	if ( sscanf( text, "%f %f %f", &col[0], &col[1], &col[2] ) != 3 )
	{
		Com_Printf( "light edit: ui_ledit_amb_color needs three numbers\n" );
		return;
	}
	if ( !LE_ParseNumber( "ui_ledit_amb_int", &intensity ) )
	{
		return;
	}
	if ( fabsf( col[0] - cur->ambientColor[0] ) > 0.001f || fabsf( col[1] - cur->ambientColor[1] ) > 0.001f
		|| fabsf( col[2] - cur->ambientColor[2] ) > 0.001f || fabsf( intensity - cur->ambientIntensity ) > 0.001f )
	{
		LE_Exec( "ledit_ambient %g %g %g %g", col[0], col[1], col[2], intensity );
	}
}

// Sends the sun fields as the commands that differ from the sky in effect.
static void LE_ApplySun( const rtxLightEditAPI_t *api )
{
	rtxSkyDesc_t	cur;
	float			az, el, angle, bright, col[3];
	char			text[64];

	memset( &cur, 0, sizeof( cur ) );
	if ( !api->GetSky || !api->GetSky( &cur ) || !LE_ParseNumber( "ui_ledit_sun_az", &az ) || !LE_ParseNumber( "ui_ledit_sun_el", &el )
		|| !LE_ParseNumber( "ui_ledit_sun_angle", &angle ) || !LE_ParseNumber( "ui_ledit_sun_bright", &bright ) )
	{
		return;
	}
	LE_CvarString( "ui_ledit_sun_color", text, sizeof( text ) );
	if ( sscanf( text, "%f %f %f", &col[0], &col[1], &col[2] ) != 3 )
	{
		Com_Printf( "light edit: ui_ledit_sun_color needs three numbers\n" );
		return;
	}

	if ( fabsf( az - cur.sunAzimuth ) > 0.05f || fabsf( el - cur.sunElevation ) > 0.05f )
	{
		LE_Exec( "ledit_sun %g %g", az, el );
	}
	if ( fabsf( col[0] - cur.sunColor[0] ) > 0.001f || fabsf( col[1] - cur.sunColor[1] ) > 0.001f || fabsf( col[2] - cur.sunColor[2] ) > 0.001f )
	{
		LE_Exec( "ledit_sun_color %g %g %g", col[0], col[1], col[2] );
	}
	if ( fabsf( bright - cur.sunBrightness ) > 0.001f )
	{
		LE_Exec( "ledit_sun_brightness %g", bright );
	}
	if ( fabsf( angle - cur.sunAngle ) > 0.01f )
	{
		LE_Exec( "ledit_sun_angle %g", angle );
	}
	LE_ApplyCloudAndFloor( &cur );
}

// The uiScript names "sky_*" of the sky page.
static void LE_RunSkyScript( const rtxLightEditAPI_t *api, const char *name )
{
	rtxSkyDesc_t	sky;

	if ( !Q_stricmp( name, "global" ) || !Q_stricmp( name, "skybox" ) || !Q_stricmp( name, "physical" ) || !Q_stricmp( name, "hybrid" ) )
	{
		LE_Exec( "ledit_sky %s", name );
	}
	else if ( !Q_stricmp( name, "load" ) )
	{
		memset( &sky, 0, sizeof( sky ) );
		if ( api->GetSky && api->GetSky( &sky ) )
		{
			LE_LoadSky( &sky );
		}
	}
	else if ( !Q_stricmp( name, "apply" ) )
	{
		LE_ApplySun( api );
	}
	else if ( !Q_stricmp( name, "here" ) )
	{
		LE_Exec( "ledit_sun_here" );
	}
	else if ( !Q_stricmp( name, "reset" ) )
	{
		LE_Exec( "ledit_sky_reset" );
	}
	else if ( !Q_stricmp( name, "nofloor" ) )
	{
		LE_Exec( "ledit_ambient_reset" );
	}
}

// The uiScript names "emi_*" of the emissive page; they act on the shader in ui_ledit_emi_row.
static void LE_RunEmiScript( const rtxLightEditAPI_t *api, const char *name )
{
	float	v;

	if ( !Q_stricmp( name, "resetall" ) )
	{
		LE_Exec( "ledit_emissive_reset all" );
		LE_CvarFloat( "ui_ledit_emi_scale", 1.0f );
		return;
	}

	const int shader = (int)ui.Cvar_VariableValue( "ui_ledit_emi_row" );

	if ( !LE_EmiApi( api ) || shader < 0 || shader >= api->CountEmissiveShaders() )
	{
		Com_Printf( "light edit: choose an emissive shader in the list first\n" );
	}
	else if ( !Q_stricmp( name, "set" ) )
	{
		if ( LE_ParseNumber( "ui_ledit_emi_scale", &v ) )
		{
			LE_Exec( "ledit_emissive %d %g", shader, v );
		}
	}
	else if ( !Q_stricmp( name, "reset" ) )
	{
		LE_Exec( "ledit_emissive_reset %d", shader );
		LE_CvarFloat( "ui_ledit_emi_scale", 1.0f );
	}
}

// qtrue when the game has a material selection; else the heading of the values says why nothing happens.
static qboolean LE_MatNeedSelection( void )
{
	char	text[16];

	LE_CvarString( "ledit_mat_nsel", text, sizeof( text ) );
	if ( atoi( text ) > 0 )
	{
		return qtrue;
	}
	ui.Cvar_Set( "ui_ledit_mat_head", "No material selected: pick a row or aim with tool 1" );
	Com_Printf( "light edit: no material selected (pick a row, or tool 1 in surface mode)\n" );
	return qfalse;
}

// The uiScript names "mat_*" of the materials page. They only send the ledit_mat_* commands of the cgame.
static void LE_RunMatScript( const char *name )
{
	static const struct { const char *script; const char *prop; const char *cvar; } numeric[] = {
		{ "rough", "roughness", "ui_ledit_mat_rough" }, { "metal", "metalness", "ui_ledit_mat_metal" },
		{ "spec", "specular", "ui_ledit_mat_spec" }, { "bump", "bump", "ui_ledit_mat_bump" },
		{ "albedo", "albedo", "ui_ledit_mat_albedo" }, { "emission", "emission", "ui_ledit_mat_emission" }
	};
	char	row[RTX_MAT_NAME_LEN], quoted[RTX_MAT_NAME_LEN + 2];
	float	v;

	LE_CvarString( "ui_ledit_mat_name", row, sizeof( row ) );

	if ( !Q_stricmp( name, "surface" ) )
	{
		LE_Exec( "ledit_surface" );
	}
	else if ( !Q_stricmp( name, "deselect" ) )
	{
		LE_Exec( "ledit_mat_select none" );
	}
	else if ( !Q_stricmp( name, "resetall" ) )
	{
		LE_Exec( "ledit_mat_reset all" );
	}
	else if ( !Q_stricmp( name, "scope_map" ) )
	{
		LE_Exec( "ledit_mat_scope map" );
	}
	else if ( !Q_stricmp( name, "scope_global" ) )
	{
		LE_Exec( "ledit_mat_scope global" );
	}
	else if ( !Q_stricmp( name, "move_map" ) || !Q_stricmp( name, "move_global" ) )
	{
		if ( LE_MatNeedSelection() )
		{
			LE_Exec( "ledit_mat_move %s", !Q_stricmp( name, "move_map" ) ? "map" : "global" );
		}
	}
	else if ( ( !Q_stricmpn( name, "set_", 4 ) || !Q_stricmpn( name, "keep_", 5 ) || !Q_stricmp( name, "paste" ) || !Q_stricmp( name, "preset" ) )
		&& !LE_MatNeedSelection() )
	{
		// Set, Default and Paste write to the selection of the game: nothing to do without one.
	}
	else if ( !Q_stricmp( name, "preset" ) )
	{
		char	preset[RTX_MAT_PRESET_NAME_LEN];

		LE_CvarString( "ui_ledit_mat_preset", preset, sizeof( preset ) );
		if ( !LE_QuoteName( preset, quoted, sizeof( quoted ) ) )
		{
			Com_Printf( "light edit: choose a preset in the list first\n" );
		}
		else
		{
			LE_Exec( "ledit_mat_preset %s", quoted );
		}
	}
	else if ( !Q_stricmp( name, "paste" ) )
	{
		char	filter[16];

		LE_CvarString( "ui_ledit_mat_filter", filter, sizeof( filter ) );
		for ( const char *c = filter; *c; c++ )
		{
			if ( !isalpha( (unsigned char)*c ) )
			{
				filter[0] = 0;	// a command separator in the cvar: paste with the filter of the editor
				break;
			}
		}
		LE_Exec( "ledit_mat_paste %s", filter );
	}
	else if ( !Q_stricmp( name, "addsel" ) || !Q_stricmp( name, "reset" ) || !Q_stricmp( name, "copy" ) )
	{
		if ( !LE_QuoteName( row, quoted, sizeof( quoted ) ) )
		{
			Com_Printf( "light edit: choose a material in the list first\n" );
		}
		else if ( !Q_stricmp( name, "addsel" ) )
		{
			LE_Exec( "ledit_mat_select %s add", quoted );
		}
		else
		{
			LE_Exec( "ledit_mat_%s %s", Q_stricmp( name, "reset" ) ? "copy" : "reset", quoted );
		}
	}
	else if ( !Q_stricmpn( name, "keep_", 5 ) )
	{
		for ( int i = 0; i < 8; i++ )
		{
			static const char *const props[] = { "kind", "roughness", "metalness", "specular", "bump", "albedo", "emission", "tint" };
			static const char *const scripts[] = { "kind", "rough", "metal", "spec", "bump", "albedo", "emission", "tint" };

			if ( !Q_stricmp( name + 5, scripts[i] ) )
			{
				LE_Exec( "ledit_mat_set %s keep", props[i] );
			}
		}
	}
	else if ( !Q_stricmp( name, "set_kind" ) )
	{
		char	kind[16];

		LE_CvarString( "ui_ledit_mat_kind", kind, sizeof( kind ) );
		for ( int i = 0; i < RTX_MATK_COUNT; i++ )
		{
			if ( !Q_stricmp( kind, s_matKinds[i] ) )
			{
				LE_Exec( "ledit_mat_set kind %s", s_matKinds[i] );
			}
		}
	}
	else if ( !Q_stricmp( name, "set_tint" ) )
	{
		char	text[64], *p = text;
		float	rgb[3];
		int		n = 0;

		LE_CvarString( "ui_ledit_mat_tint", text, sizeof( text ) );
		while ( n < 3 )
		{
			char	*end;

			rgb[n] = (float)strtod( p, &end );
			if ( end == p || !std::isfinite( rgb[n] ) )
			{
				break;
			}
			n++;
			p = end;
		}
		while ( *p == ' ' )
		{
			p++;
		}
		if ( n == 3 && !*p )
		{
			LE_Exec( "ledit_mat_set tint %g %g %g", rgb[0], rgb[1], rgb[2] );
		}
		else
		{
			Com_Printf( "light edit: the tint is three numbers: r g b\n" );
		}
	}
	else if ( !Q_stricmpn( name, "set_", 4 ) )
	{
		for ( size_t i = 0; i < ARRAY_LEN( numeric ); i++ )
		{
			if ( !Q_stricmp( name + 4, numeric[i].script ) && LE_ParseNumber( numeric[i].cvar, &v ) )
			{
				LE_Exec( "ledit_mat_set %s %g", numeric[i].prop, v );
			}
		}
	}
}

/*
=================
UI_LightEdit_RunScript

The uiScript names of the menu. Only the names that start with "ledit_" are handled.
=================
*/
qboolean UI_LightEdit_RunScript( const char *name )
{
	rtxLightDesc_t	d;
	float			rgb[3], v;

	if ( Q_stricmpn( name, "ledit_", 6 ) != 0 )
	{
		return qfalse;
	}
	name += 6;

	if ( !Q_stricmp( name, "close" ) )
	{
		ui.Key_SetCatcher( ui.Key_GetCatcher() & ~KEYCATCH_UI );
		ui.Key_ClearStates();
		Menus_CloseAll();
		Menus_ActivateByName( "mainhud" );
		ui.Cvar_Set( "ui_ledit_open", "0" );
		return qtrue;
	}

	const rtxLightEditAPI_t *api = LE_ApiOrWarn();

	if ( !api )
	{
		return qtrue;
	}

	if ( !Q_stricmpn( name, "sky_", 4 ) )
	{
		LE_RunSkyScript( api, name + 4 );
	}
	else if ( !Q_stricmpn( name, "emi_", 4 ) )
	{
		LE_RunEmiScript( api, name + 4 );
	}
	else if ( !Q_stricmpn( name, "mat_", 4 ) )
	{
		LE_RunMatScript( name + 4 );
	}
	else if ( !Q_stricmp( name, "endsolo" ) )
	{
		LE_Exec( "pt_ledit_solo -1" );
	}
	else if ( !LE_CurrentLight( api, &d ) )
	{
		return qtrue;
	}
	else if ( ( d.flags & RTX_LFLAG_COMPACTED ) && Q_stricmp( name, "restore" ) )
	{
		Com_Printf( "light edit: light %d is compacted, restore it first\n", d.id );
	}
	else if ( !Q_stricmp( name, "select" ) )
	{
		LE_Exec( "ledit_select %d", d.id );
	}
	else if ( !Q_stricmp( name, "addsel" ) )
	{
		LE_Exec( "ledit_select %d add", d.id );
	}
	else if ( !Q_stricmp( name, "goto" ) )
	{
		LE_Exec( "ledit_select %d; ledit_goto", d.id );
	}
	else if ( !Q_stricmp( name, "delete" ) )
	{
		LE_Exec( "ledit_select %d; ledit_delete", d.id );
	}
	else if ( !Q_stricmp( name, "restore" ) )
	{
		LE_Exec( "pt_ledit_restore %d", d.id );
	}
	else if ( !Q_stricmp( name, "solo" ) )
	{
		LE_Exec( "pt_ledit_solo %d", d.id );
	}
	else if ( !Q_stricmp( name, "revert" ) )
	{
		LE_Exec( "ledit_select %d; ledit_revert", d.id );
	}
	else if ( !Q_stricmp( name, "load" ) )
	{
		LE_LoadFields( &d );
	}
	else if ( !Q_stricmp( name, "applycolor" ) )
	{
		LE_PickerColor( rgb );
		LE_Exec( "ledit_select %d; ledit_set color %.4f %.4f %.4f", d.id, rgb[0], rgb[1], rgb[2] );
	}
	else if ( !Q_stricmp( name, "usetemp" ) )
	{
		float h, s, val;

		LE_TemperatureToRgb( ui.Cvar_VariableValue( "ui_ledit_temp" ), rgb );
		LE_RgbToHsv( rgb, &h, &s, &val );
		LE_CvarFloat( "ui_ledit_hue", h );
		LE_CvarFloat( "ui_ledit_sat", s );
		LE_CvarFloat( "ui_ledit_val", val );
	}
	else if ( !Q_stricmp( name, "applytemp" ) )
	{
		LE_TemperatureToRgb( ui.Cvar_VariableValue( "ui_ledit_temp" ), rgb );
		LE_Exec( "ledit_select %d; ledit_set color %.4f %.4f %.4f", d.id, rgb[0], rgb[1], rgb[2] );
	}
	else if ( !Q_stricmp( name, "applyintensity" ) )
	{
		if ( LE_ParseNumber( "ui_ledit_intensity", &v ) )
		{
			LE_Exec( "ledit_select %d; ledit_set intensity %g", d.id, v );
		}
	}
	else if ( !Q_stricmp( name, "applyradius" ) )
	{
		if ( LE_ParseNumber( "ui_ledit_radius", &v ) )
		{
			LE_Exec( "ledit_select %d; ledit_set radius %g", d.id, v );
		}
	}
	else if ( !Q_stricmp( name, "applyname" ) )
	{
		char	text[RTX_LIGHTEDIT_NAME_LEN];

		LE_CvarString( "ui_ledit_name", text, sizeof( text ) );
		// A quote, a semicolon or a backslash would end the command text early.
		for ( char *c = text; *c; c++ )
		{
			if ( *c == '"' || *c == ';' || *c == '\\' || *c == '\n' )
			{
				*c = '_';
			}
		}
		LE_Exec( "ledit_select %d; ledit_set name \"%s\"", d.id, text );
	}
	else if ( !Q_stricmp( name, "applycone" ) )
	{
		float	inner;

		if ( d.type != RTX_LTYPE_SPOT )
		{
			Com_Printf( "light edit: light %d is not a spot\n", d.id );
		}
		else if ( LE_ParseNumber( "ui_ledit_cone_ext", &v ) && LE_ParseNumber( "ui_ledit_cone_int", &inner ) )
		{
			LE_Exec( "ledit_select %d; ledit_set cone %g %g", d.id, v, inner );
		}
	}
	else
	{
		return qfalse;
	}
	return qtrue;
}
