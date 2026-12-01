/*
===========================================================================
Copyright (C) 1999 - 2005, Id Software, Inc.
Copyright (C) 2000 - 2013, Raven Software, Inc.
Copyright (C) 2001 - 2013, Activision, Inc.
Copyright (C) 2013 - 2015, OpenJK contributors

This file is part of the OpenJK source code.

OpenJK is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as
published by the Free Software Foundation.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, see <http://www.gnu.org/licenses/>.
===========================================================================
*/

#include <stdio.h>
#include "tr_local.h"
#include <algorithm>
#include "../rd-common/tr_common.h"
#include "tr_WorldEffects.h"
#include "qcommon/MiniHeap.h"
#include "vk_fsr.h"

int vkSamples = VK_SAMPLE_COUNT_1_BIT;
int vkMaxSamples = VK_SAMPLE_COUNT_1_BIT;

/*
===============
vk_fbo_wanted

r_fbo 1, or a mode that draws through the FBO path: FSR on the raster path, or RTX (the tracer
resumes the main pass of the FBO path). The cvars are latched, so the result is constant.
===============
*/
qboolean vk_fbo_wanted( void )
{
	if ( r_fbo->integer || vk_fsr_raster_forced() )
		return qtrue;
#ifdef USE_RTX
	if ( r_rtx != NULL && r_rtx->integer )
		return qtrue;
#endif
	return qfalse;
}

static void vk_set_render_scale( void )
{
	if (gls.windowWidth != glConfig.vidWidth || gls.windowHeight != glConfig.vidHeight)
	{
		if (r_renderScale->integer > 0)
		{
			int scaleMode = r_renderScale->integer - 1;
			if (scaleMode & 1)
			{
				// preserve aspect ratio (black bars on sides)
				float windowAspect = (float)gls.windowWidth / (float)gls.windowHeight;
				float renderAspect = (float)glConfig.vidWidth / (float)glConfig.vidHeight;
				if (windowAspect >= renderAspect)
				{
					float scale = (float)gls.windowHeight / (float)glConfig.vidHeight;
					int bias = (gls.windowWidth - scale * (float)glConfig.vidWidth) / 2;
					vk.blitX0 += bias;
				}
				else
				{
					float scale = (float)gls.windowWidth / (float)glConfig.vidWidth;
					int bias = (gls.windowHeight - scale * (float)glConfig.vidHeight) / 2;
					vk.blitY0 += bias;
				}
			}
			// linear filtering
			if (scaleMode & 2)
				vk.blitFilter = GL_LINEAR;
			else
				vk.blitFilter = GL_NEAREST;
		}

		vk.windowAdjusted = qtrue;
	}

	if (vk_fbo_wanted() && r_ext_supersample->integer && !r_renderScale->integer && !vk_fsr_raster_forced())
	{
		vk.blitFilter = GL_LINEAR;
	}
}

void get_viewport_rect( VkRect2D *r )
{
	if (backEnd.projection2D)
	{
		r->offset.x = 0;
		r->offset.y = 0;
		r->extent.width = vk.renderWidth;
		r->extent.height = vk.renderHeight;
	}
	else
	{
		r->offset.x = backEnd.viewParms.viewportX * vk.renderScaleX;
		r->offset.y = vk.renderHeight - (backEnd.viewParms.viewportY + backEnd.viewParms.viewportHeight) * vk.renderScaleY;
		r->extent.width = (float)backEnd.viewParms.viewportWidth * vk.renderScaleX;
		r->extent.height = (float)backEnd.viewParms.viewportHeight * vk.renderScaleY;
	}
}

void get_viewport( VkViewport *viewport, Vk_Depth_Range depth_range ) {
	VkRect2D r;

	get_viewport_rect(&r);

	viewport->x = (float)r.offset.x;
	viewport->y = (float)r.offset.y;
	viewport->width = (float)r.extent.width;
	viewport->height = (float)r.extent.height;

	switch (depth_range) {
		default:
#ifdef USE_REVERSED_DEPTH
		//case DEPTH_RANGE_NORMAL:
			viewport->minDepth = 0.0f;
			viewport->maxDepth = 1.0f;
			break;
		case DEPTH_RANGE_ZERO:
			viewport->minDepth = 1.0f;
			viewport->maxDepth = 1.0f;
			break;
		case DEPTH_RANGE_ONE:
			viewport->minDepth = 0.0f;
			viewport->maxDepth = 0.0f;
			break;
		case DEPTH_RANGE_WEAPON:
			viewport->minDepth = 0.6f;
			viewport->maxDepth = 1.0f;
			break;
#else
		//case DEPTH_RANGE_NORMAL:
			viewport->minDepth = 0.0f;
			viewport->maxDepth = 1.0f;
			break;
		case DEPTH_RANGE_ZERO:
			viewport->minDepth = 0.0f;
			viewport->maxDepth = 0.0f;
			break;
		case DEPTH_RANGE_ONE:
			viewport->minDepth = 1.0f;
			viewport->maxDepth = 1.0f;
			break;
		case DEPTH_RANGE_WEAPON:
			viewport->minDepth = 0.0f;
			viewport->maxDepth = 0.3f;
			break;
#endif
	}
}

void get_scissor_rect( VkRect2D *r ) {

	if (backEnd.viewParms.portalView != PV_NONE)
	{
		r->offset.x = backEnd.viewParms.scissorX;
		r->offset.y = glConfig.vidHeight - backEnd.viewParms.scissorY - backEnd.viewParms.scissorHeight;
		r->extent.width = backEnd.viewParms.scissorWidth;
		r->extent.height = backEnd.viewParms.scissorHeight;

		// FSR scene images: the scissor is in display pixels, the pass in render pixels.
		if ( vk.fsrScene && vk.renderPassIndex != RENDER_PASS_SCREENMAP && !backEnd.projection2D )
		{
			const int x0 = MAX( (int)floorf( (float)r->offset.x * vk.renderScaleX ), 0 );
			const int y0 = MAX( (int)floorf( (float)r->offset.y * vk.renderScaleY ), 0 );
			const int x1 = MIN( (int)ceilf( (float)( r->offset.x + (int)r->extent.width ) * vk.renderScaleX ), (int)vk.renderWidth );
			const int y1 = MIN( (int)ceilf( (float)( r->offset.y + (int)r->extent.height ) * vk.renderScaleY ), (int)vk.renderHeight );

			r->offset.x = x0;
			r->offset.y = y0;
			r->extent.width = (uint32_t)MAX( x1 - x0, 0 );
			r->extent.height = (uint32_t)MAX( y1 - y0, 0 );
		}
	}
	else
	{
		get_viewport_rect(r);

		if (r->offset.x < 0)
			r->offset.x = 0;
		if (r->offset.y < 0)
			r->offset.y = 0;

		if (r->offset.x + r->extent.width > glConfig.vidWidth)
			r->extent.width = glConfig.vidWidth - r->offset.x;
		if (r->offset.y + r->extent.height > glConfig.vidHeight)
			r->extent.height = glConfig.vidHeight - r->offset.y;
	}
}

static void vk_render_splash( void )
{
	VkCommandBufferBeginInfo	begin_info;
	VkSubmitInfo				submit_info;
	VkPresentInfoKHR			present_info;
	VkPipelineStageFlags		wait_dst_stage_mask;
	VkImage						imageBuffer;
	image_t						*splashImage;
	VkImageBlit					imageBlit;
	float						ratio;

	ratio = ( (float)( SCREEN_WIDTH * glConfig.vidHeight ) / (float)( SCREEN_HEIGHT * glConfig.vidWidth ) );

	if ( cl_ratioFix->integer && ratio >= 0.74f && ratio <= 0.76f ){
		splashImage = R_FindImageFile("menu/splash_16_9", IMGFLAG_CLAMPTOEDGE);

		if ( !splashImage ){
			splashImage = R_FindImageFile("menu/splash", IMGFLAG_CLAMPTOEDGE);
		}
	}
	else{
		splashImage = R_FindImageFile("menu/splash", IMGFLAG_CLAMPTOEDGE);
	}

	if( !splashImage ){
		return;
	}

	//VK_CHECK( qvkWaitForFences( vk.device, 1, &vk.cmd->rendering_finished_fence, VK_TRUE, 1e10 ) );
	//VK_CHECK( qvkResetFences( vk.device, 1, &vk.cmd->rendering_finished_fence ) );

#ifdef USE_UPLOAD_QUEUE
	vk_flush_staging_buffer( qfalse );
#endif

	qvkAcquireNextImageKHR( vk.device, vk.swapchain, 1 * 1000000000ULL, vk.cmd->image_acquired, VK_NULL_HANDLE, &vk.cmd->swapchain_image_index );
	imageBuffer = vk.swapchain_images[vk.cmd->swapchain_image_index];

	// begin the command buffer
	Com_Memset( &begin_info, 0, sizeof(begin_info) );
	begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	begin_info.pNext = NULL;
	begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	begin_info.pInheritanceInfo = NULL;
	VK_CHECK( qvkBeginCommandBuffer( vk.cmd->command_buffer, &begin_info ) );

	vk_record_image_layout_transition( vk.cmd->command_buffer, splashImage->handle, VK_IMAGE_ASPECT_COLOR_BIT, 
		VK_IMAGE_LAYOUT_UNDEFINED,
		VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		0, 0 );

	vk_record_image_layout_transition( vk.cmd->command_buffer, imageBuffer, VK_IMAGE_ASPECT_COLOR_BIT, 
		VK_IMAGE_LAYOUT_UNDEFINED,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		0, 0 );

	Com_Memset( &imageBlit, 0, sizeof(imageBlit) );
	imageBlit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	imageBlit.srcSubresource.mipLevel = 0;
	imageBlit.srcSubresource.baseArrayLayer = 0;
	imageBlit.srcSubresource.layerCount = 1;
	imageBlit.srcOffsets[0] = { 0, 0, 0 };
	imageBlit.srcOffsets[1] = { splashImage->width, splashImage->height, 1 };
	imageBlit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	imageBlit.dstSubresource.mipLevel = 0;
	imageBlit.dstSubresource.baseArrayLayer = 0;
	imageBlit.dstSubresource.layerCount = 1;
	imageBlit.dstOffsets[0] = { vk.blitX0, vk.blitY0, 0 };
	imageBlit.dstOffsets[1] = { ( gls.windowWidth - vk.blitX0 ), ( gls.windowHeight - vk.blitY0 ), 1 };

	qvkCmdBlitImage( vk.cmd->command_buffer, splashImage->handle,
		VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, imageBuffer,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&imageBlit, VK_FILTER_LINEAR );

	vk_record_image_layout_transition( vk.cmd->command_buffer, imageBuffer, VK_IMAGE_ASPECT_COLOR_BIT,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 
		VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
		0, 0 );

	// we can end the command buffer now
	VK_CHECK( qvkEndCommandBuffer( vk.cmd->command_buffer ) );

	wait_dst_stage_mask = VK_PIPELINE_STAGE_TRANSFER_BIT;

	submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit_info.pNext = NULL;
	submit_info.commandBufferCount = 1;
	submit_info.pCommandBuffers = &vk.cmd->command_buffer;
	submit_info.waitSemaphoreCount = 1;
	submit_info.pWaitSemaphores = &vk.cmd->image_acquired;
	submit_info.pWaitDstStageMask = &wait_dst_stage_mask;
	submit_info.signalSemaphoreCount = 1;
	submit_info.pSignalSemaphores = &vk.swapchain_rendering_finished[ vk.cmd->swapchain_image_index ];
	VK_CHECK( qvkQueueSubmit( vk.queue, 1, &submit_info, VK_NULL_HANDLE ) );

	present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	present_info.pNext = NULL;
	present_info.waitSemaphoreCount = 1;
	present_info.pWaitSemaphores = &vk.swapchain_rendering_finished[ vk.cmd->swapchain_image_index ];
	present_info.swapchainCount = 1;
	present_info.pSwapchains = &vk.swapchain;
	present_info.pImageIndices = &vk.cmd->swapchain_image_index;
	present_info.pResults = NULL;
	vk_fsr_framegen_before_present();
	qvkQueuePresentKHR( vk.queue, &present_info );
	//VK_CHECK( qvkResetFences( vk.device, 1, &vk.cmd->rendering_finished_fence ) );
	return;
}

void vk_set_clearcolor( void ) {
	vec4_t clr = { 0.75, 0.75, 0.75, 1.0 };

	if ( r_fastsky->integer ) 
	{
		vec4_t *out;

		switch( r_fastsky->integer ){
			case 1: out = &colorBlack; break;
			case 2: out = &colorRed; break;
			case 3: out = &colorGreen; break;
			case 4: out = &colorBlue; break;
			case 5: out = &colorYellow; break;
			case 6: out = &colorOrange; break;
			case 7: out = &colorMagenta; break;
			case 8: out = &colorCyan; break;
			case 9: out = &colorWhite; break;
			case 10: out = &colorLtGrey; break;
			case 11: out = &colorMdGrey; break;
			case 12: out = &colorDkGrey; break;
			case 13: out = &colorLtBlue; break;
			case 14: out = &colorDkBlue; break;
			default: out = &colorBlack;
		}

		Com_Memcpy(  tr.clearColor, *out, sizeof( vec4_t ) );
		return;
	}

	if ( tr.world && tr.world->globalFog != -1 ) 
	{
		const fog_t	*fog = &tr.world->fogs[tr.world->globalFog];
		Com_Memcpy(clr, (float*)fog->color, sizeof(vec3_t));
	}

	Com_Memcpy( tr.clearColor, clr, sizeof( vec4_t ) );
}

// FSR upscaling sets the render size on both paths, so r_renderScale and r_ext_supersample are off.
// vk is not initialized yet: the RTX test uses r_rtx.
static qboolean vk_fsr_ignores_render_scale( void )
{
	if ( vk_fsr_raster_forced() )
		return qtrue;
	if ( r_fsr == NULL || !r_fsr->integer || r_rtx == NULL || !r_rtx->integer )
		return qfalse;
	return vk_fsr_load_library();
}

void vk_create_window( void ) {
	//R_Set2DRatio();

	if (glConfig.vidWidth == 0)
	{
		windowDesc_t windowDesc = { GRAPHICS_API_VULKAN };

		glConfig.deviceSupportsGamma = qfalse;
		window = ri.WIN_Init(&windowDesc, &glConfig);

		if (r_ignorehwgamma->integer)
			glConfig.deviceSupportsGamma = qfalse;

		gls.windowWidth = glConfig.vidWidth;
		gls.windowHeight = glConfig.vidHeight;

		gls.captureWidth = glConfig.vidWidth;
		gls.captureHeight = glConfig.vidHeight;

		//ri.CL_SetScaling(1.0, glConfig.vidWidth, glConfig.vidHeight);	// consolefont and avi capture

		// FSR sets the scene size, so no render scale and no supersampling.
		const qboolean fsrScale = vk_fsr_ignores_render_scale();
		if (vk_fbo_wanted())
		{
			if (r_renderScale->integer && !fsrScale){
				glConfig.vidWidth = r_renderWidth->integer;
				glConfig.vidHeight = r_renderHeight->integer;
			}

			gls.captureWidth = glConfig.vidWidth;
			gls.captureHeight = glConfig.vidHeight;

			//ri.CL_SetScaling(1.0, gls.captureWidth, gls.captureHeight);	// consolefont and avi capture

			if (r_ext_supersample->integer && !fsrScale){
				glConfig.vidWidth *= 2;
				glConfig.vidHeight *= 2;

				//ri.CL_SetScaling(2.0, gls.captureWidth, gls.captureHeight);	// consolefont and avi capture
			}
		}

		vk_initialize();

		gls.initTime = ri.Milliseconds();
	}

	if ( !vk.active && vk.instance ){
		// might happen after REF_KEEP_WINDOW
		vk_initialize();
		gls.initTime = ri.Milliseconds();
	}
	if ( vk.active ) {
		vk_init_descriptors();
	}
	else {
		ri.Error( ERR_FATAL, "Recursive error during Vulkan initialization" );
	}

	glState.glStateBits = GLS_DEPTHTEST_DISABLE | GLS_DEPTHMASK_TRUE;

	tr.inited = qtrue;
}

static void vk_initTextureCompression( void )
{
	if ( r_ext_compressed_textures->integer )
	{
		VkFormatProperties formatProps;
		qvkGetPhysicalDeviceFormatProperties( vk.physical_device, VK_FORMAT_BC3_UNORM_BLOCK, &formatProps );
		if ( formatProps.linearTilingFeatures && formatProps.optimalTilingFeatures )
		{
			vk.compressed_format = VK_FORMAT_BC3_UNORM_BLOCK; //GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
		}
	}
}

void vk_initialize( void )
{
	VkPhysicalDeviceProperties props;
	uint32_t i;

	vk_init_library();

	qvkGetDeviceQueue( vk.device, vk.queue_family_index, 0, &vk.queue );

	// FSR frame generation: the queues vk_create_device added (none with r_fsrFrameGen 0).
	for ( i = 0; i < ARRAY_LEN( vk.fsrFgQueue ); i++ ) {
		vk.fsrFgQueue[i] = VK_NULL_HANDLE;
		if ( vk.fsrFgQueueFamily[i] != ~0U )
			qvkGetDeviceQueue( vk.device, vk.fsrFgQueueFamily[i], vk.fsrFgQueueIndex[i], &vk.fsrFgQueue[i] );
	}
#ifdef USE_RTX
	// Upstream selects a separate transfer queue family for the tracer. Sharing the
	// graphics queue is correct, just less parallel, and avoids rebuilding device
	// creation around a second queue.
	if ( vk.rtxActive ) {
		vk.queue_graphics = vk.queue;
		vk.queue_transfer = vk.queue;
		vk.queue_idx_graphics = (int32_t)vk.queue_family_index;
		vk.queue_idx_transfer = (int32_t)vk.queue_family_index;
	}
#endif

	vk_get_vulkan_properties(&props);

	// Command buffer
	vk.cmd_index = 0;
	//vk.cmd = vk.tess + vk.cmd_index;
	vk.cmd = &vk.tess[vk.cmd_index];

	// Memory alignment
	vk.uniform_alignment		= props.limits.minUniformBufferOffsetAlignment;
	vk.uniform_item_size		= PAD( sizeof(vkUniform_t),			(size_t)vk.uniform_alignment );
	vk.uniform_camera_item_size	= PAD( sizeof(vkUniformCamera_t),	(size_t)vk.uniform_alignment );
	vk.uniform_entity_item_size = PAD( sizeof(vkUniformEntity_t),	(size_t)vk.uniform_alignment );
	vk.uniform_bones_item_size	= PAD( sizeof(vkUniformBones_t),	(size_t)vk.uniform_alignment );
	vk.uniform_global_item_size	= PAD( sizeof(vkUniformGlobal_t),	(size_t)vk.uniform_alignment );
	vk.uniform_fogs_item_size	= PAD( sizeof(vkUniformFog_t),		(size_t)vk.uniform_alignment );

	vk.storage_alignment = MAX( props.limits.minStorageBufferOffsetAlignment, sizeof(uint32_t) ); //for flare visibility tests
	vk.surface_sprites_ssbo_item_size = PAD( sizeof(SurfaceSpriteBlock), (size_t)props.limits.minStorageBufferOffsetAlignment );

	vk.defaults.geometry_size = VERTEX_BUFFER_SIZE;
	vk.defaults.staging_size = STAGING_BUFFER_SIZE;

	// get memory size & defaults
	{
		VkPhysicalDeviceMemoryProperties props;
		VkDeviceSize maxDedicatedSize = 0;
		VkDeviceSize maxBARSize = 0;
		qvkGetPhysicalDeviceMemoryProperties( vk.physical_device, &props );
		for ( i = 0; i < props.memoryTypeCount; i++ ) {
			if ( props.memoryTypes[i].propertyFlags == VK_MEMORY_HEAP_DEVICE_LOCAL_BIT ) {
				maxDedicatedSize = props.memoryHeaps[props.memoryTypes[i].heapIndex].size;
			}
			else if ( props.memoryTypes[i].propertyFlags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT ) {
				if ( maxDedicatedSize == 0 || props.memoryHeaps[props.memoryTypes[i].heapIndex].size > maxDedicatedSize ) {
					maxDedicatedSize = props.memoryHeaps[props.memoryTypes[i].heapIndex].size;
				}
			}
			if ( props.memoryTypes[i].propertyFlags == (VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) ) {
				maxBARSize = props.memoryHeaps[props.memoryTypes[i].heapIndex].size;
			}
			else if ( (props.memoryTypes[i].propertyFlags & (VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) == (VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) ) {
				if ( maxBARSize == 0 ) {
					maxBARSize = props.memoryHeaps[props.memoryTypes[i].heapIndex].size;
				}
			}
		}

		if ( maxDedicatedSize != 0 ) {
			ri.Printf( PRINT_ALL, "...device memory size: %iMB\n", (int)((maxDedicatedSize + (1024 * 1024) - 1) / (1024 * 1024)) );
		}
		if ( maxBARSize != 0 ) {
			if ( maxBARSize >= 128 * 1024 * 1024 ) {
				// user larger buffers to avoid potential reallocations
				vk.defaults.geometry_size = VERTEX_BUFFER_SIZE_HI;
				vk.defaults.staging_size = STAGING_BUFFER_SIZE_HI;
			}
#ifdef _DEBUG
			ri.Printf( PRINT_ALL, "...BAR memory size: %iMB\n", (int)((maxBARSize + (1024 * 1024) - 1) / (1024 * 1024)) );
#endif
		}
	}

	// maxTextureSize must not exceed IMAGE_CHUNK_SIZE
	glConfig.maxTextureSize = MIN( props.limits.maxImageDimension2D, log2pad( sqrtf( IMAGE_CHUNK_SIZE / 4 ), 0 ) );
	if (glConfig.maxTextureSize > MAX_TEXTURE_SIZE)
		glConfig.maxTextureSize = MAX_TEXTURE_SIZE; // ResampleTexture() relies on that maximum

	// default chunk size, may be doubled on demand
	vk.image_chunk_size = IMAGE_CHUNK_SIZE; 

	// maxActiveTextures must not exceed MAX_TEXTURE_UNITS
	if ( props.limits.maxPerStageDescriptorSamplers != 0xFFFFFFFF )
		glConfig.maxActiveTextures = props.limits.maxPerStageDescriptorSamplers;
	else
		glConfig.maxActiveTextures = props.limits.maxBoundDescriptorSets;

	if ( glConfig.maxActiveTextures > MAX_TEXTURE_UNITS )
		glConfig.maxActiveTextures = MAX_TEXTURE_UNITS;

	vk.maxBoundDescriptorSets = props.limits.maxBoundDescriptorSets;

	if ( r_ext_texture_env_add->integer != 0 )
		glConfig.textureEnvAddAvailable = qtrue;
	else
		glConfig.textureEnvAddAvailable = qfalse;

	vk.maxAnisotropy = props.limits.maxSamplerAnisotropy;
	vk.maxLod = 1 + Q_log2( glConfig.maxTextureSize );

	ri.Printf( PRINT_ALL, "\nVK_MAX_TEXTURE_SIZE: %d\n", glConfig.maxTextureSize );
	ri.Printf( PRINT_ALL, "VK_MAX_TEXTURE_UNITS: %d\n", glConfig.maxActiveTextures );

	R_InitImageScratch();
#ifdef USE_RTX
	// Emissive extraction does not read compressed textures, and a card that can trace
	// rays has no need of the memory saving.
	if ( !vk.rtxActive )
#endif
	vk_initTextureCompression();

	vk.xscale2D = glConfig.vidWidth * ( 1.0 / 640.0 );
	vk.yscale2D = glConfig.vidHeight * ( 1.0 / 480.0 );

	vk.windowAdjusted = qfalse;
	vk.blitFilter = GL_NEAREST;
	vk.blitX0 = vk.blitY0 = 0;

	vk_set_render_scale();

	if ( vk_fbo_wanted() )
		vk.fboActive = qtrue;

	if ( vk.fboActive && !r_fbo->integer && !vk_fsr_raster_forced() )
		ri.Printf( PRINT_WARNING, "...ignoring r_fbo 0: RTX requires \\r_fbo 1\n" );

#ifdef USE_VBO
	if ( r_vbo->integer )
		vk.vboWorldActive = qtrue;

	if ( r_vbo_models->integer ) {
		vk.vboGhoul2Active = qtrue;
		vk.vboMdvActive = qtrue;
	}
#endif

	//if (r_ext_multisample->integer && !r_ext_supersample->integer)
	if ( r_ext_multisample->integer && !vk_fsr_raster_forced() )
		vk.msaaActive = qtrue;

#ifdef USE_RTX
	// The tracer resolves its own anti-aliasing (TAA, then A-SVGF), and it never goes
	// through the rasterised main pass MSAA would apply to. Upstream also forces its
	// cubemap and normal/specular mapping flags here; SP has none of those.
	if ( vk.rtxActive )
		vk.msaaActive = qfalse;
#endif

	// MSAA
	vkMaxSamples = MIN( props.limits.sampledImageColorSampleCounts, props.limits.sampledImageDepthSampleCounts);

	if ( vk.msaaActive ) {
		VkSampleCountFlags mask = vkMaxSamples;
		vkSamples = MAX( log2pad( r_ext_multisample->integer, 1 ), VK_SAMPLE_COUNT_2_BIT );
		while ( vkSamples > mask )
			vkSamples >>= 1;
	}
	else {
		vkSamples = VK_SAMPLE_COUNT_1_BIT;
	}

	ri.Printf( PRINT_ALL, "MSAA max: %dx, using %dx\n", vkMaxSamples, vkSamples );

	// Anisotropy
	ri.Printf( PRINT_ALL, "Anisotropy max: %dx, using %dx\n\n", (int)vk.maxAnisotropy,
		( r_ext_texture_filter_anisotropic->integer && vk.samplerAnisotropy ) ? (int)MIN( r_ext_max_anisotropy->integer, vk.maxAnisotropy ) : 0 );
		
	// Bloom
	if ( vk.fboActive && r_bloom->integer )
		vk.bloomActive = qtrue;

	// Dynamic glow
	if ( vk.fboActive && glConfig.maxActiveTextures >= 4 && r_DynamicGlow->integer )
		vk.dglowActive = qtrue;

	// "Hardware" fog mode
	vk.hw_fog = r_drawfog->integer == 2 ? 1 : 0;

	// Refraction
	if ( vk.fboActive && glConfig.maxActiveTextures >= 4 )
		vk.refractionActive = qtrue;

#ifdef USE_VK_PBR
	// PBR shading of the lit stages: descriptor sets 5 to 8
	if ( ( r_normalMapping->integer || r_specularMapping->integer ) && vk.maxBoundDescriptorSets >= VK_DESC_COUNT )
		vk.pbrActive = qtrue;
#endif
#ifdef VK_CUBEMAP
	// reflections of the map probes: the path tracer has its own
	if ( vk.pbrActive && vk.fboActive && r_cubeMapping->integer && !vk.rtxActive )
		vk.cubemapActive = qtrue;
#endif

	// depth+normal G-buffer extraction pass, foundation for later screen-space techniques
	if ( vk.fboActive && ( r_depthPrepass->integer || vk_fsr_raster_forced() ) )
		vk.gbufferActive = qtrue;
	else if ( r_depthPrepass->integer )
		ri.Printf( PRINT_WARNING, "...ignoring r_depthPrepass: requires \\r_fbo 1\n" );

	// screen-space motion vectors, piggy-backs on the gbuffer extraction pass.
	// The velocity-capable pipelines need a 192-byte push constant range
	// (vkGBufferVelocityPushConstants_t), above the Vulkan-guaranteed 128-byte
	// minimum, so this also requires the device to actually support that size -
	// virtually all desktop GPUs do (commonly 256 bytes), but this stays off rather
	// than assume it.
	if ( vk.gbufferActive && ( r_velocityBuffer->integer || vk_fsr_raster_forced() ) ) {
		if ( props.limits.maxPushConstantsSize >= sizeof( vkGBufferVelocityPushConstants_t ) )
			vk.velocityActive = qtrue;
		else
			ri.Printf( PRINT_WARNING, "...ignoring r_velocityBuffer: device maxPushConstantsSize is %u, need %u\n",
				(unsigned)props.limits.maxPushConstantsSize, (unsigned)sizeof( vkGBufferVelocityPushConstants_t ) );
	}
	else if ( r_velocityBuffer->integer && !vk.gbufferActive ) {
		ri.Printf( PRINT_WARNING, "...ignoring r_velocityBuffer: requires \\r_depthPrepass 1 (and \\r_fbo 1)\n" );
	}

	// The AO pass reads the gbuffer depth attachment, so it needs the pass itself and a
	// sampleable depth format - see get_gbuffer_depth_format(). r_ssao selects which
	// estimator fills it: 1 = hemisphere SSAO, 2 = GTAO. Both share this pass, its
	// attachment and its contact-shadow half; only a spec constant differs.
	if ( vk.gbufferActive && vk.gbufferDepthSampled && r_ssao->integer ) {
		vk.ssaoActive = qtrue;
		vk.ssaoMode = r_ssao->integer;
	}
	else if ( r_ssao->integer ) {
		ri.Printf( PRINT_WARNING, "...ignoring \\r_ssao: requires \\r_depthPrepass 1 and a sampleable depth format\n" );
	}

	// One line saying what actually came up, so "is it on?" never has to be inferred from
	// the picture. Every flag here is latched, so this is the whole truth for the session.
	if ( vk.gbufferActive ) {
		ri.Printf( PRINT_ALL, "...G-buffer: depth+normal%s%s (depth %ssampleable)\n",
			vk.velocityActive ? " + velocity" : "",
			vk.ssaoActive ? ( vk.ssaoMode == 1 ? " + SSAO" : " + GTAO" ) : "",
			vk.gbufferDepthSampled ? "" : "NOT " );
	}

	// FSR on the raster path: the context and the render size, before the attachments use it.
	vk_fsr_raster_init();

	// Screenmap
	vk.screenMapSamples = MIN(vkMaxSamples, VK_SAMPLE_COUNT_4_BIT);
	vk.screenMapWidth = (float)glConfig.vidWidth / 16.0;
	vk.screenMapHeight = (float)glConfig.vidHeight / 16.0;	

	if ( vk.screenMapWidth < 4 )
		vk.screenMapWidth = 4;	
	
	if ( vk.screenMapHeight < 4 )
		vk.screenMapHeight = 4;

	// do early texture mode setup to avoid redundant descriptor updates in GL_SetDefaultState()
	vk.samplers.filter_min = -1;
	vk.samplers.filter_max = -1;
	vk_texture_mode( r_textureMode->string, qtrue );
	r_textureMode->modified = qfalse;

	vk_create_sync_primitives();
	vk_create_command_pool();
	vk_create_command_buffer();
	vk_create_descriptor_layout();
	vk_create_pipeline_layout();
#ifdef USE_VK_PBR
	vk_create_pbr_resources();
#endif

	vk.geometry_buffer_size_new = vk.defaults.geometry_size;
	vk.indirect_buffer_size_new = sizeof(VkDrawIndexedIndirectCommand) * 1024 * 1024;
	vk_create_vertex_buffer( vk.geometry_buffer_size_new );
	vk_create_indirect_buffer( vk.indirect_buffer_size_new );
	vk_create_storage_buffer( &vk.storage, MAX_FLARES * vk.storage_alignment, "storage (flares)" );
	vk_create_shader_modules();
#ifdef VK_COMPUTE_NORMALMAP
	vk_create_compute_normalmap_pipelines();
#endif

	{
		VkPipelineCacheCreateInfo ci;
		Com_Memset(&ci, 0, sizeof(ci));
		ci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
		VK_CHECK(qvkCreatePipelineCache(vk.device, &ci, VK_NULL_HANDLE, &vk.pipelineCache));
	}

	vk.renderPassIndex = RENDER_PASS_MAIN; // default render pass
	vk.initSwapchainLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

	vk_create_swapchain( vk.physical_device, vk.device, vk.surface, vk.present_format, &vk.swapchain );
	//vk_texture_mode( r_textureMode->string, qtrue );
#ifndef USE_RTX
	vk_render_splash();
#endif
	vk_create_attachments();
	vk_create_render_passes();
	vk_create_framebuffers();
#ifdef VK_CUBEMAP
	vk_create_cubemap_resources();
#endif

#ifdef USE_RTX
	// Everything the tracer owns is built here: its buffers, images, pipelines and
	// acceleration structures. Without it the first frame maps a null readback buffer.
	if ( vk.rtxActive ) {
		Com_Memcpy( &vk.props, &props, sizeof(VkPhysicalDeviceProperties) );
		vk_rtx_initialize();
	}

	// After the tracer, not before: the splash creates images, and every image is now
	// bound into vk.imageDescriptor, which vk_rtx_initialize is what creates.
	vk_render_splash();
#endif

	// preallocate staging buffer?
	if ( vk.defaults.staging_size == STAGING_BUFFER_SIZE_HI ) {
		vk_alloc_staging_buffer( vk.defaults.staging_size );
	}

	vk.active = qtrue;
}

// Shutdown vulkan subsystem by releasing resources acquired by Vk_Instance.
void vk_shutdown( void )
{
    ri.Printf( PRINT_ALL, "vk_shutdown()\n" );

	if ( qvkQueuePresentKHR == NULL ) {// not fully initialized
		goto __cleanup;
	}

	// FSR frame generation: its threads can still present with the images freed below.
	if ( vk.fsrFgSwapchain ) {
		vk_fsr_framegen_wait_presents();
		qvkDeviceWaitIdle( vk.device );
	}

	vk_destroy_framebuffers();
	vk_destroy_pipelines( qtrue ); // reset counter
	vk_destroy_render_passes();
	vk_destroy_attachments();
	vk_destroy_swapchain();

	if (vk.pipelineCache != VK_NULL_HANDLE) {
		qvkDestroyPipelineCache(vk.device, vk.pipelineCache, NULL);
		vk.pipelineCache = VK_NULL_HANDLE;
	}

	qvkDestroyCommandPool(vk.device, vk.command_pool, NULL);

	qvkDestroyDescriptorPool(vk.device, vk.descriptor_pool, NULL);

	qvkDestroyDescriptorSetLayout(vk.device, vk.set_layout_sampler, NULL);
	qvkDestroyDescriptorSetLayout(vk.device, vk.set_layout_uniform, NULL);
	qvkDestroyDescriptorSetLayout(vk.device, vk.set_layout_storage, NULL);

	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_storage, NULL);
#ifdef USE_VBO_SS
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_surface_sprite, NULL);
#endif
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_post_process, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_blend, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_gbuffer, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_gbuffer_velocity, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_gbuffer_at, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_gbuffer_at_velocity, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_ssao, NULL);
	qvkDestroyPipelineLayout(vk.device, vk.pipeline_layout_shadow_volume, NULL);

#ifdef USE_VBO	
	vk_release_world_vbo();
	vk_release_model_vbo();
#endif

	vk_clean_staging_buffer();

	vk_release_geometry_buffers();
	vk_release_indirect_buffers();

	vk_destroy_samplers();

    vk_destroy_sync_primitives();
   
	// storage buffer
	VK_DESTROY_BUFFER(vk.device, vk.storage.buffer);
	VK_FREE_MEMORY(vk.device, vk.storage.memory);

#ifdef USE_VBO_SS
	vk_clean_surface_sprites();
#endif

#ifdef VK_COMPUTE_NORMALMAP
	vk_destroy_compute_normalmap_pipelines();
#endif
#ifdef USE_VK_PBR
	vk_destroy_pbr_resources();
#endif
#ifdef VK_CUBEMAP
	vk_destroy_cubemap_resources();
#endif
    vk_destroy_shader_modules();

	R_DestroyImageScratch();
#ifdef USE_RTX
	if ( vk.rtxActive )
		vk_rtx_shutdown();
#endif


__cleanup:
	// The FSR frame generation DLL keeps objects of this device: unload it before the device goes.
	vk_fsr_release_device();

	if (vk.device != VK_NULL_HANDLE) {
#ifdef USE_VK_OBJECT_TRACKER
		vk_dump_tracked_objects();
#endif // USE_VK_OBJECT_TRACKER
		qvkDestroyDevice(vk.device, NULL);
	}
	if (vk.surface != VK_NULL_HANDLE)
		qvkDestroySurfaceKHR(vk.instance, vk.surface, NULL);

#ifdef USE_VK_VALIDATION
	#ifdef USE_DEBUG_REPORT
		if (qvkDestroyDebugReportCallbackEXT && vk.debug_callback)
			qvkDestroyDebugReportCallbackEXT(vk.instance, vk.debug_callback, NULL);
	#endif
	#ifdef USE_DEBUG_UTILS
		if (qvkDestroyDebugUtilsMessengerEXT && vk.debug_utils_messenger)
			qvkDestroyDebugUtilsMessengerEXT(vk.instance, vk.debug_utils_messenger, NULL);
	#endif
#endif

	if (vk.instance != VK_NULL_HANDLE)
		qvkDestroyInstance(vk.instance, NULL);

	Com_Memset(&vk, 0, sizeof(vk));
	Com_Memset(&vk_world, 0, sizeof(vk_world));

	vk_deinit_library();
}
