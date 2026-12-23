#include "qcommon/cm_shader_compat.h"

#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE( shader_compat )

BOOST_AUTO_TEST_CASE( compiler_helpers_do_not_block_sight )
{
	const char* const helpers[] = {
		"textures/new_system/hintskip", "textures/new_system/skip",
		"textures/new_system/subtlehint", "textures/new_system/lightgrid",
		"textures/new_system/alpha_0", "textures/new_system/alpha_25",
		"textures/new_system/alpha_50", "textures/new_system/alpha_75"
	};
	const int contents = CONTENTS_OPAQUE | CONTENTS_DETAIL | CONTENTS_TRANSLUCENT;
	for (const char* shader : helpers)
	{
		BOOST_CHECK_EQUAL(CM_CompatibleShaderContents(shader, contents), contents & ~CONTENTS_OPAQUE);
	}
	BOOST_CHECK_EQUAL(CM_CompatibleShaderContents("TEXTURES/NEW_SYSTEM/SUBTLEHINT", contents), contents & ~CONTENTS_OPAQUE);
}

BOOST_AUTO_TEST_CASE( nonsolid_caulk_matches_stock_collision )
{
	const int contents = CONTENTS_SOLID | CONTENTS_OPAQUE | CONTENTS_DETAIL;
	BOOST_CHECK_EQUAL(CM_CompatibleShaderContents("textures/new_system/caulk_nonsolid", contents), contents & ~CONTENTS_SOLID);
}

BOOST_AUTO_TEST_CASE( real_collision_and_other_shaders_are_unchanged )
{
	const int contents = CONTENTS_SOLID | CONTENTS_OPAQUE | CONTENTS_SHOTCLIP | CONTENTS_PLAYERCLIP | CONTENTS_MONSTERCLIP;
	const char* const unchanged[] = {
		"textures/new_system/clip", "textures/new_system/clipall",
		"textures/new_system/block_shotonly", "textures/new_system/clipmodel",
		"textures/new_system/caulk", "textures/new_system/nodrawsolid",
		"textures/system/skip", "textures/new_system/subtlehint_extra"
	};
	for (const char* shader : unchanged)
	{
		BOOST_CHECK_EQUAL(CM_CompatibleShaderContents(shader, contents), contents);
	}
}

BOOST_AUTO_TEST_SUITE_END()
