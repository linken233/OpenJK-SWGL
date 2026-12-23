/*
===========================================================================
Copyright (C) 2026 OpenJK contributors

This file is part of the OpenJK source code.

OpenJK is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as
published by the Free Software Foundation.
===========================================================================
*/

#pragma once

#include "game/surfaceflags.h"
#include "qcommon/q_string.h"

inline int CM_CompatibleShaderContents(const char* shader, int contents)
{
	// These non-solid map-compiler helpers omit nonopaque in new_system.shader.
	static const char* const transparentHelpers[] = {
		"textures/new_system/hintskip",
		"textures/new_system/skip",
		"textures/new_system/subtlehint",
		"textures/new_system/lightgrid",
		"textures/new_system/alpha_0",
		"textures/new_system/alpha_25",
		"textures/new_system/alpha_50",
		"textures/new_system/alpha_75"
	};
	for (const char* name : transparentHelpers)
	{
		if (!Q_stricmp(shader, name))
		{
			return contents & ~CONTENTS_OPAQUE;
		}
	}

	// Unlike the stock shader, this shader omits the nonsolid surfaceparm.
	if (!Q_stricmp(shader, "textures/new_system/caulk_nonsolid"))
	{
		return contents & ~CONTENTS_SOLID;
	}
	return contents;
}
