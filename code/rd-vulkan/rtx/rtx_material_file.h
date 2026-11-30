/*
===========================================================================
Copyright (C) 2026 OpenJK-SWGL contributors

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as published
by the Free Software Foundation.
===========================================================================
*/

// The .mat files of the material overrides: maps/<map>.mat and materials/global.mat. Include after tr_local.h.

#pragma once

// Resets both layers and reads the global file, then the file of the map. Missing files are not an error.
void		RTX_MaterialFile_Load( const char *mapname );

// Writes the layers that changed (layer -1) or one layer. Gives qfalse and sets the last error on failure.
qboolean	RTX_MaterialFile_Save( int layer );

// Console commands.
void		RTX_MaterialFile_Save_f( void );
void		RTX_MaterialFile_Reload_f( void );
