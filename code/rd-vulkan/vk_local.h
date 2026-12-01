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

// Sunny: known issues/notes that I havent really looked into yet 
/*
	known issues:
-	broken capturebuffer on stopvideo avi recording
-	no surfacesprites with vbo enabled

	notes:
-	optimizations for worldeffects
-	optimizations for surfacesprites
-	glow & distortion?
-	using USE_REVERSED_DEPTH results in missing decals
-	attachments[MAX_ATTACHMENTS_IN_POOL + 1]; // +1 for SSAA? Need to disable MSAA when SSAA enabled?
-	SSAA enabled: console font scaling. need to change clientgame files. which is not an option rn
-	look into empty descriptorset bindings: descriptorBindingPartiallyBound / VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT
-	default tr.projectionShadowShader->sort results in artifacts with saber & shadow sort.

	sources:
-	https://github.com/eternalcodes/EternalJK
-	https://github.com/ec-/Quake3e
-	https://github.com/kennyalive/Quake-III-Arena-Kenny-Edition
-	https://github.com/suijingfeng/vkQuake3
*/

#pragma once

//#define VK_NO_PROTOTYPES
#include "vulkan/vulkan.h"

#if defined (_DEBUG)
#if defined (_WIN32)
#define USE_VK_VALIDATION
//#define USE_VK_OBJECT_TRACKER
#define USE_DEBUG_REPORT
//#define USE_DEBUG_UTILS
#endif
#endif

#ifndef MAX
#define MAX(x,y) ((x)>(y)?(x):(y))
#endif

#ifndef MIN
#define MIN(x,y) ((x)<(y)?(x):(y))
#endif

//#define USE_REVERSED_DEPTH
//#define USE_UPLOAD_QUEUE

// Darken inside RB_RenderDrawSurfList as soon as a shader sorts past SS_BANNER,
// like rd-vanilla. Doing it after the whole list instead paints the quad over
// translucent surfaces - a saber blade crossing a shadow came out darkened.
#define USE_VANILLA_SHADOWFINISH
#define USE_VK_STATS

#define	REFRACTION_EXTRACT_SCALE		2
#define NUM_COMMAND_BUFFERS				2
#define VK_NUM_BLUR_PASSES				4

#define MAX_SWAPCHAIN_IMAGES			8
#define MIN_SWAPCHAIN_IMAGES_IMM		3
#define MIN_SWAPCHAIN_IMAGES_FIFO		3
#define MIN_SWAPCHAIN_IMAGES_FIFO_0		4
#define MIN_SWAPCHAIN_IMAGES_MAILBOX	3

#define MAX_VK_SAMPLERS					32
#define MAX_VK_PIPELINES				((1024 + 128)*2)
#ifndef _DEBUG
#define USE_DEDICATED_ALLOCATION
#endif
// depth + msaa + msaa-resolve + screenmap.msaa + screenmap.resolve + screenmap.depth + (bloom_extract + blur pairs + dglow_extract + blur pairs) + dglow-msaa
// The trailing + 4 is the G-buffer family: normal, depth, motion vectors (r_velocityBuffer)
// and the ambient occlusion target (r_ssao). They are allocated from this same pool, and
// leaving the count at its pre-G-buffer value overflowed it as soon as bloom was also on.
// The last + 1 is the capture buffer, which the FBO always has now.
// The + 6 is FSR on the raster path: scene colour and depth, opaque copy, reactive mask,
// and the input and output copies when the SDK cannot use the colour format.
// The last + 1 is the HUD-less image of FSR frame generation.
#define MAX_ATTACHMENTS_IN_POOL			( 6 + ( ( 1 + VK_NUM_BLUR_PASSES * 2 ) * 2 ) + 1 + 4 + 1 + 6 + 1 )

#define VK_DESC_STORAGE					0
#define VK_DESC_UNIFORM					0
#define VK_DESC_TEXTURE0				1
#define VK_DESC_TEXTURE1				2
#define VK_DESC_TEXTURE2				3
#define VK_DESC_FOG_COLLAPSE			4
#ifdef USE_VK_PBR
#define VK_DESC_PBR_BRDFLUT				5
#define VK_DESC_PBR_NORMAL				6
#define VK_DESC_PBR_PHYSICAL			7
#define VK_DESC_PBR_CUBEMAP				8
#define VK_DESC_PBR_DELUXE				9
#define VK_DESC_COUNT					10
#else
#define VK_DESC_COUNT					5
#endif

#define VK_DESC_TEXTURE_BASE			VK_DESC_TEXTURE0
#define VK_DESC_FOG_ONLY				VK_DESC_TEXTURE1
#define VK_DESC_FOG_DLIGHT				VK_DESC_TEXTURE1

#define VK_DESC_UNIFORM_MAIN_BINDING		0
#define VK_DESC_UNIFORM_CAMERA_BINDING		1
#define VK_DESC_UNIFORM_ENTITY_BINDING		2
#define VK_DESC_UNIFORM_BONES_BINDING		3
#define VK_DESC_UNIFORM_FOGS_BINDING		4
#define VK_DESC_UNIFORM_GLOBAL_BINDING		5
#define VK_DESC_UNIFORM_COUNT				6

//#define MIN_IMAGE_ALIGN				( 128 * 1024 )

#define VERTEX_BUFFER_SIZE				( 16 * 1024 * 1024 )		/* by default */
#define VERTEX_BUFFER_SIZE_HI			( 32 * 1024 * 1024 )

#define STAGING_BUFFER_SIZE				( 2 * 1024 * 1024 )		/* by default */
#define STAGING_BUFFER_SIZE_HI			( 24 * 1024 * 1024 )	/* enough for max.texture size upload with all mip levels at */

#define VERTEX_CHUNK_SIZE				( 768 * 1024)

#define XYZ_SIZE						( 4 * VERTEX_CHUNK_SIZE )
#define COLOR_SIZE						( 1 * VERTEX_CHUNK_SIZE )
#define ST0_SIZE						( 2 * VERTEX_CHUNK_SIZE )
#define ST1_SIZE						( 2 * VERTEX_CHUNK_SIZE )

#define XYZ_OFFSET						0
#define COLOR_OFFSET					( XYZ_OFFSET + XYZ_SIZE )
#define ST0_OFFSET						( COLOR_OFFSET + COLOR_SIZE )
#define ST1_OFFSET						( ST0_OFFSET + ST0_SIZE )

#define IMAGE_CHUNK_SIZE				( 32 * 1024 * 1024 )
#define MAX_IMAGE_CHUNKS				256

#define TESS_XYZ						( 1 )
#define TESS_RGBA0 						( 2 )
#define TESS_RGBA1 						( 4 )
#define TESS_RGBA2 						( 8 )
#define TESS_ST0   						( 16 )
#define TESS_ST1   						( 32 )
#define TESS_ST2   						( 64 )
#define TESS_NNN   						( 128 )
#define TESS_VPOS  						( 256 )	// uniform with eyePos
#define TESS_ENV   						( 512 )	// mark shader stage with environment mapping
#define TESS_QTANGENT					( 1024 )	// PBR: tangents, binding 10
#define TESS_LIGHTDIR					( 2048 )	// PBR: light grid directions, binding 11

// the light of a PBR stage (pbr.glsl)
#define LIGHTDEF_USE_LIGHTMAP			0x0001	// texture * lightmap
#define LIGHTDEF_USE_LIGHT_VECTOR		0x0002	// lightingDiffuse model VBO
#define LIGHTDEF_USE_LIGHT_VERTEX		0x0004	// texture * vertex color

// extra math
#define DotProduct4( a , b )			((a)[0]*(b)[0] + (a)[1]*(b)[1] + (a)[2]*(b)[2] + (a)[3]*(b)[3])
#define VectorScale4( a , b , c )		((c)[0]=(a)[0]*(b),(c)[1]=(a)[1]*(b),(c)[2]=(a)[2]*(b),(c)[3]=(a)[3]*(b))
#define Vector4Set( v, x, y, z, w )		((v)[0]=(x),(v)[1]=(y),(v)[2]=(z),v[3]=(w))
#define Vector4Copy( a, b )				((b)[0]=(a)[0],(b)[1]=(a)[1],(b)[2]=(a)[2],(b)[3]=(a)[3])
#define LERP( a, b, w )					((a)*(1.0f-(w))+(b)*(w))
#define LUMA( r, g, b )					(0.2126f*(r)+0.7152f*(g)+0.0722f*(b))
#define EPSILON 1e-6f
#ifndef SGN
#define SGN( x )						(((x) >= 0) ? !!(x) : -1)
#endif

// shaders
#define GLS_SRCBLEND_ZERO						0x00000001
#define GLS_SRCBLEND_ONE						0x00000002
#define GLS_SRCBLEND_DST_COLOR					0x00000003
#define GLS_SRCBLEND_ONE_MINUS_DST_COLOR		0x00000004
#define GLS_SRCBLEND_SRC_ALPHA					0x00000005
#define GLS_SRCBLEND_ONE_MINUS_SRC_ALPHA		0x00000006
#define GLS_SRCBLEND_DST_ALPHA					0x00000007
#define GLS_SRCBLEND_ONE_MINUS_DST_ALPHA		0x00000008
#define GLS_SRCBLEND_ALPHA_SATURATE				0x00000009
#define	GLS_SRCBLEND_BITS		    			0x0000000f

#define GLS_DSTBLEND_ZERO						0x00000010
#define GLS_DSTBLEND_ONE						0x00000020
#define GLS_DSTBLEND_SRC_COLOR					0x00000030
#define GLS_DSTBLEND_ONE_MINUS_SRC_COLOR		0x00000040
#define GLS_DSTBLEND_SRC_ALPHA					0x00000050
#define GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA		0x00000060
#define GLS_DSTBLEND_DST_ALPHA					0x00000070
#define GLS_DSTBLEND_ONE_MINUS_DST_ALPHA		0x00000080
#define	GLS_DSTBLEND_BITS					    0x000000f0

#define GLS_BLEND_BITS							( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS )

#define GLS_DEPTHMASK_TRUE						0x00000100

#define GLS_POLYMODE_LINE						0x00001000

#define GLS_DEPTHTEST_DISABLE					0x00010000
#define GLS_DEPTHFUNC_EQUAL						0x00020000

#define GLS_ATEST_GT_0							0x10000000
#define GLS_ATEST_LT_80							0x20000000
#define GLS_ATEST_GE_80							0x40000000
#define GLS_ATEST_GE_C0							0x80000000
#define	GLS_ATEST_BITS					    	0xF0000000

#define GLS_DEFAULT								GLS_DEPTHMASK_TRUE

#ifndef GL_REPEAT
#define GL_REPEAT				0x2901
#endif
#ifndef GL_CLAMP
#define GL_CLAMP				0x2900
#endif

typedef enum {
	TYPE_COLOR_BLACK,
	TYPE_COLOR_WHITE,
	TYPE_COLOR_GREEN,
	TYPE_COLOR_RED,
	TYPE_FOG_ONLY,
	TYPE_DOT,
	TYPE_REFRACTION,

	TYPE_SINGLE_TEXTURE_LIGHTING,
	TYPE_SINGLE_TEXTURE_LIGHTING_LINEAR,

	TYPE_SINGLE_TEXTURE_DF,

	TYPE_GENERIC_BEGIN, // start of non-env/env shader pairs
	TYPE_SINGLE_TEXTURE = TYPE_GENERIC_BEGIN,
	TYPE_SINGLE_TEXTURE_ENV,

	TYPE_SINGLE_TEXTURE_IDENTITY,
	TYPE_SINGLE_TEXTURE_IDENTITY_ENV,

	TYPE_SINGLE_TEXTURE_FIXED_COLOR,
	TYPE_SINGLE_TEXTURE_FIXED_COLOR_ENV,

	TYPE_MULTI_BEGIN, // start of multi-textured stages
	TYPE_MULTI_TEXTURE_ADD2_IDENTITY = TYPE_MULTI_BEGIN,
	TYPE_MULTI_TEXTURE_ADD2_IDENTITY_ENV,
	TYPE_MULTI_TEXTURE_MUL2_IDENTITY,
	TYPE_MULTI_TEXTURE_MUL2_IDENTITY_ENV,

	TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR,
	TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR_ENV,
	TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR,
	TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR_ENV,

	TYPE_MULTI_TEXTURE_MUL2,
	TYPE_MULTI_TEXTURE_MUL2_ENV,
	TYPE_MULTI_TEXTURE_ADD2_1_1,
	TYPE_MULTI_TEXTURE_ADD2_1_1_ENV,
	TYPE_MULTI_TEXTURE_ADD2,
	TYPE_MULTI_TEXTURE_ADD2_ENV,

	TYPE_MULTI_TEXTURE_MUL3,
	TYPE_MULTI_TEXTURE_MUL3_ENV,
	TYPE_MULTI_TEXTURE_ADD3_1_1,
	TYPE_MULTI_TEXTURE_ADD3_1_1_ENV,
	TYPE_MULTI_TEXTURE_ADD3,
	TYPE_MULTI_TEXTURE_ADD3_ENV,

	TYPE_BLEND2_ADD,
	TYPE_BLEND2_ADD_ENV,
	TYPE_BLEND2_MUL,
	TYPE_BLEND2_MUL_ENV,
	TYPE_BLEND2_ALPHA,
	TYPE_BLEND2_ALPHA_ENV,
	TYPE_BLEND2_ONE_MINUS_ALPHA,
	TYPE_BLEND2_ONE_MINUS_ALPHA_ENV,
	TYPE_BLEND2_MIX_ALPHA,
	TYPE_BLEND2_MIX_ALPHA_ENV,
	TYPE_BLEND2_MIX_ONE_MINUS_ALPHA,
	TYPE_BLEND2_MIX_ONE_MINUS_ALPHA_ENV,

	TYPE_BLEND2_DST_COLOR_SRC_ALPHA,
	TYPE_BLEND2_DST_COLOR_SRC_ALPHA_ENV,

	TYPE_BLEND3_ADD,
	TYPE_BLEND3_ADD_ENV,
	TYPE_BLEND3_MUL,
	TYPE_BLEND3_MUL_ENV,
	TYPE_BLEND3_ALPHA,
	TYPE_BLEND3_ALPHA_ENV,
	TYPE_BLEND3_ONE_MINUS_ALPHA,
	TYPE_BLEND3_ONE_MINUS_ALPHA_ENV,
	TYPE_BLEND3_MIX_ALPHA,
	TYPE_BLEND3_MIX_ALPHA_ENV,
	TYPE_BLEND3_MIX_ONE_MINUS_ALPHA,
	TYPE_BLEND3_MIX_ONE_MINUS_ALPHA_ENV,

	TYPE_BLEND3_DST_COLOR_SRC_ALPHA,
	TYPE_BLEND3_DST_COLOR_SRC_ALPHA_ENV,

	TYPE_GENERIC_END = TYPE_BLEND3_MIX_ONE_MINUS_ALPHA_ENV

} Vk_Shader_Type;

// used with cg_shadows == 2
typedef enum {
	SHADOW_DISABLED,
	SHADOW_EDGES,
	SHADOW_FS_QUAD,
} Vk_Shadow_Phase;

typedef enum {
	TRIANGLE_LIST = 0,
	TRIANGLE_STRIP,
	LINE_LIST,
	POINT_LIST
} Vk_Primitive_Topology;

// Instance
extern PFN_vkGetInstanceProcAddr						qvkGetInstanceProcAddr;
extern PFN_vkCreateInstance							    qvkCreateInstance;
extern PFN_vkEnumerateInstanceExtensionProperties		qvkEnumerateInstanceExtensionProperties;
extern PFN_vkCreateDevice								qvkCreateDevice;
extern PFN_vkDestroyInstance							qvkDestroyInstance;
extern PFN_vkEnumerateDeviceExtensionProperties	    	qvkEnumerateDeviceExtensionProperties;
extern PFN_vkEnumeratePhysicalDevices					qvkEnumeratePhysicalDevices;
extern PFN_vkGetDeviceProcAddr							qvkGetDeviceProcAddr;
extern PFN_vkGetPhysicalDeviceFeatures					qvkGetPhysicalDeviceFeatures;
extern PFN_vkGetPhysicalDeviceFormatProperties			qvkGetPhysicalDeviceFormatProperties;
extern PFN_vkGetPhysicalDeviceMemoryProperties			qvkGetPhysicalDeviceMemoryProperties;
extern PFN_vkGetPhysicalDeviceProperties				qvkGetPhysicalDeviceProperties;
extern PFN_vkGetPhysicalDeviceQueueFamilyProperties	    qvkGetPhysicalDeviceQueueFamilyProperties;
extern PFN_vkDestroySurfaceKHR							qvkDestroySurfaceKHR;
extern PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR	qvkGetPhysicalDeviceSurfaceCapabilitiesKHR;
extern PFN_vkGetPhysicalDeviceSurfaceFormatsKHR		    qvkGetPhysicalDeviceSurfaceFormatsKHR;
extern PFN_vkGetPhysicalDeviceSurfacePresentModesKHR	qvkGetPhysicalDeviceSurfacePresentModesKHR;
extern PFN_vkGetPhysicalDeviceSurfaceSupportKHR		    qvkGetPhysicalDeviceSurfaceSupportKHR;
#ifdef USE_VK_VALIDATION
	#ifdef USE_DEBUG_REPORT
		extern PFN_vkCreateDebugReportCallbackEXT				qvkCreateDebugReportCallbackEXT;
		extern PFN_vkDestroyDebugReportCallbackEXT				qvkDestroyDebugReportCallbackEXT;
	#endif
	#ifdef USE_DEBUG_UTILS
		extern PFN_vkCreateDebugUtilsMessengerEXT				qvkCreateDebugUtilsMessengerEXT;
		extern PFN_vkDestroyDebugUtilsMessengerEXT				qvkDestroyDebugUtilsMessengerEXT;
	#endif
#endif
extern PFN_vkAllocateCommandBuffers					    qvkAllocateCommandBuffers;
extern PFN_vkAllocateDescriptorSets					    qvkAllocateDescriptorSets;
extern PFN_vkAllocateMemory							    qvkAllocateMemory;
extern PFN_vkBeginCommandBuffer					    	qvkBeginCommandBuffer;
extern PFN_vkBindBufferMemory							qvkBindBufferMemory;
extern PFN_vkBindImageMemory							qvkBindImageMemory;
extern PFN_vkCmdBeginRenderPass					    	qvkCmdBeginRenderPass;
extern PFN_vkCmdBindDescriptorSets						qvkCmdBindDescriptorSets;
extern PFN_vkCmdBindIndexBuffer					    	qvkCmdBindIndexBuffer;
extern PFN_vkCmdBindPipeline							qvkCmdBindPipeline;
extern PFN_vkCmdBindVertexBuffers						qvkCmdBindVertexBuffers;
extern PFN_vkCmdBlitImage								qvkCmdBlitImage;
extern PFN_vkCmdClearAttachments						qvkCmdClearAttachments;
extern PFN_vkCmdCopyBuffer								qvkCmdCopyBuffer;
extern PFN_vkCmdCopyBufferToImage						qvkCmdCopyBufferToImage;
extern PFN_vkCmdClearColorImage						qvkCmdClearColorImage;
extern PFN_vkCmdCopyImage								qvkCmdCopyImage;
extern PFN_vkCmdCopyImageToBuffer                       qvkCmdCopyImageToBuffer;
extern PFN_vkCmdDraw									qvkCmdDraw;
extern PFN_vkCmdDrawIndexed						    	qvkCmdDrawIndexed;
extern PFN_vkCmdEndRenderPass							qvkCmdEndRenderPass;
extern PFN_vkCmdPipelineBarrier					    	qvkCmdPipelineBarrier;
extern PFN_vkCmdPushConstants							qvkCmdPushConstants;
extern PFN_vkCmdSetDepthBias							qvkCmdSetDepthBias;
extern PFN_vkCmdSetScissor								qvkCmdSetScissor;
extern PFN_vkCmdSetViewport						    	qvkCmdSetViewport;
extern PFN_vkCreateBuffer								qvkCreateBuffer;
extern PFN_vkCreateCommandPool							qvkCreateCommandPool;
extern PFN_vkCreateDescriptorPool						qvkCreateDescriptorPool;
extern PFN_vkCreateDescriptorSetLayout					qvkCreateDescriptorSetLayout;
extern PFN_vkCreateFence								qvkCreateFence;
extern PFN_vkCreateFramebuffer							qvkCreateFramebuffer;
extern PFN_vkCreateGraphicsPipelines					qvkCreateGraphicsPipelines;
extern PFN_vkCreateImage								qvkCreateImage;
extern PFN_vkCreateImageView							qvkCreateImageView;
extern PFN_vkCreatePipelineLayout						qvkCreatePipelineLayout;
extern PFN_vkCreatePipelineCache						qvkCreatePipelineCache;
extern PFN_vkCreateRenderPass							qvkCreateRenderPass;
extern PFN_vkCreateSampler								qvkCreateSampler;
extern PFN_vkCreateSemaphore							qvkCreateSemaphore;
extern PFN_vkCreateShaderModule				    		qvkCreateShaderModule;
extern PFN_vkDestroyBuffer								qvkDestroyBuffer;
extern PFN_vkDestroyCommandPool					    	qvkDestroyCommandPool;
extern PFN_vkDestroyDescriptorPool						qvkDestroyDescriptorPool;
extern PFN_vkDestroyDescriptorSetLayout			    	qvkDestroyDescriptorSetLayout;
extern PFN_vkDestroyPipelineCache						qvkDestroyPipelineCache;
extern PFN_vkDestroyDevice								qvkDestroyDevice;
extern PFN_vkDestroyFence								qvkDestroyFence;
extern PFN_vkDestroyFramebuffer					    	qvkDestroyFramebuffer;
extern PFN_vkDestroyImage								qvkDestroyImage;
extern PFN_vkDestroyImageView							qvkDestroyImageView;
extern PFN_vkDestroyPipeline							qvkDestroyPipeline;
extern PFN_vkDestroyPipelineLayout						qvkDestroyPipelineLayout;
extern PFN_vkDestroyRenderPass							qvkDestroyRenderPass;
extern PFN_vkDestroySampler						    	qvkDestroySampler;
extern PFN_vkDestroySemaphore							qvkDestroySemaphore;
extern PFN_vkDestroyShaderModule						qvkDestroyShaderModule;
extern PFN_vkDeviceWaitIdle						    	qvkDeviceWaitIdle;
extern PFN_vkEndCommandBuffer							qvkEndCommandBuffer;
extern PFN_vkResetCommandBuffer							qvkResetCommandBuffer;
extern PFN_vkFreeCommandBuffers					    	qvkFreeCommandBuffers;
extern PFN_vkFreeDescriptorSets					    	qvkFreeDescriptorSets;
extern PFN_vkFreeMemory							    	qvkFreeMemory;
extern PFN_vkGetBufferMemoryRequirements				qvkGetBufferMemoryRequirements;
extern PFN_vkGetDeviceQueue						    	qvkGetDeviceQueue;
extern PFN_vkGetImageMemoryRequirements			    	qvkGetImageMemoryRequirements;
extern PFN_vkGetImageSubresourceLayout					qvkGetImageSubresourceLayout;
extern PFN_vkInvalidateMappedMemoryRanges				qvkInvalidateMappedMemoryRanges;
extern PFN_vkMapMemory									qvkMapMemory;
extern PFN_vkUnmapMemory                                qvkUnmapMemory;
extern PFN_vkQueueSubmit								qvkQueueSubmit;
extern PFN_vkQueueWaitIdle								qvkQueueWaitIdle;
extern PFN_vkResetDescriptorPool						qvkResetDescriptorPool;
extern PFN_vkResetFences								qvkResetFences;
extern PFN_vkCreateQueryPool							qvkCreateQueryPool;
extern PFN_vkDestroyQueryPool							qvkDestroyQueryPool;
extern PFN_vkCmdResetQueryPool							qvkCmdResetQueryPool;
extern PFN_vkCmdWriteTimestamp							qvkCmdWriteTimestamp;
extern PFN_vkGetQueryPoolResults						qvkGetQueryPoolResults;
extern PFN_vkUpdateDescriptorSets						qvkUpdateDescriptorSets;
extern PFN_vkWaitForFences								qvkWaitForFences;
extern PFN_vkAcquireNextImageKHR						qvkAcquireNextImageKHR;
extern PFN_vkCreateSwapchainKHR				    		qvkCreateSwapchainKHR;
extern PFN_vkDestroySwapchainKHR						qvkDestroySwapchainKHR;
extern PFN_vkGetSwapchainImagesKHR						qvkGetSwapchainImagesKHR;
extern PFN_vkQueuePresentKHR							qvkQueuePresentKHR;

extern PFN_vkGetBufferMemoryRequirements2KHR			qvkGetBufferMemoryRequirements2KHR;
extern PFN_vkGetImageMemoryRequirements2KHR				qvkGetImageMemoryRequirements2KHR;

extern PFN_vkDebugMarkerSetObjectNameEXT				qvkDebugMarkerSetObjectNameEXT;

extern PFN_vkCmdDrawIndexedIndirect						qvkCmdDrawIndexedIndirect;
extern PFN_vkCmdDispatch								qvkCmdDispatch;
extern PFN_vkCreateComputePipelines						qvkCreateComputePipelines;

#ifdef USE_RTX
extern PFN_vkGetPhysicalDeviceProperties2					qvkGetPhysicalDeviceProperties2;

extern PFN_vkCreateAccelerationStructureKHR					qvkCreateAccelerationStructureKHR;
extern PFN_vkDestroyAccelerationStructureKHR				qvkDestroyAccelerationStructureKHR;
extern PFN_vkCmdBuildAccelerationStructuresKHR				qvkCmdBuildAccelerationStructuresKHR;
extern PFN_vkCmdCopyAccelerationStructureKHR				qvkCmdCopyAccelerationStructureKHR;
extern PFN_vkGetAccelerationStructureDeviceAddressKHR		qvkGetAccelerationStructureDeviceAddressKHR;
extern PFN_vkCmdWriteAccelerationStructuresPropertiesKHR	qvkCmdWriteAccelerationStructuresPropertiesKHR;
extern PFN_vkGetAccelerationStructureBuildSizesKHR			qvkGetAccelerationStructureBuildSizesKHR;
extern PFN_vkGetBufferDeviceAddress							qvkGetBufferDeviceAddress;
extern PFN_vkCreateRayTracingPipelinesKHR					qvkCreateRayTracingPipelinesKHR;
extern PFN_vkCmdTraceRaysKHR								qvkCmdTraceRaysKHR;
extern PFN_vkGetRayTracingShaderGroupHandlesKHR				qvkGetRayTracingShaderGroupHandlesKHR;

extern PFN_vkBindBufferMemory2								qvkBindBufferMemory2;
extern PFN_vkCmdFillBuffer									qvkCmdFillBuffer;
extern PFN_vkCmdUpdateBuffer								qvkCmdUpdateBuffer;

extern PFN_vkCreateBufferView								qvkCreateBufferView;
extern PFN_vkDestroyBufferView								qvkDestroyBufferView;

extern PFN_vkCmdBeginDebugUtilsLabelEXT						qvkCmdBeginDebugUtilsLabelEXT;
extern PFN_vkCmdEndDebugUtilsLabelEXT						qvkCmdEndDebugUtilsLabelEXT;

typedef float mat3[3][3];
typedef mat3 prim_positions_t;
#endif

typedef float mat4_t[16];
typedef float mat3x4_t[12];
typedef unsigned int uvec4_t[4];

#define BUFFER_OFFSET(i) ((char *)NULL + (i))

void Matrix16Identity( mat4_t out );
void Matrix16Copy( const mat4_t in, mat4_t out );

typedef union floatint_u
{
	int32_t		i;
	uint32_t	u;
	float		f;
	byte		b[4];
} floatint_t;

typedef struct vk_storage_buffer_s {
	VkBuffer			buffer;
	byte				*buffer_ptr;
	VkDeviceMemory		memory;
	VkDescriptorSet		descriptor;
} vk_storage_buffer_t;

typedef enum {
	DEPTH_RANGE_NORMAL, // [0..1]
	DEPTH_RANGE_ZERO, // [0..0]
	DEPTH_RANGE_ONE, // [1..1]
	DEPTH_RANGE_WEAPON, // [0..0.3]
	DEPTH_RANGE_COUNT
} Vk_Depth_Range;

typedef enum {
	RENDER_PASS_MAIN = 0,
	RENDER_PASS_SCREENMAP,
	RENDER_PASS_POST_BLEND,
	RENDER_PASS_DGLOW,
	RENDER_PASS_REFRACTION,
	RENDER_PASS_GBUFFER,
#ifdef VK_CUBEMAP
	RENDER_PASS_CUBEMAP,
#endif
	RENDER_PASS_COUNT
} renderPass_t;

typedef struct {
	uint32_t				state_bits; // GLS_XXX flags
	cullType_t				face_culling;// cullType_t

	qboolean				polygon_offset;
	qboolean				mirror;
#ifdef USE_VBO
	qboolean				vbo_ghoul2;
	qboolean				vbo_mdv;
#endif
	Vk_Shader_Type			shader_type;	
	Vk_Shadow_Phase			shadow_phase;
	Vk_Primitive_Topology	primitives;
	uint32_t				surface_sprite_flags;

	int line_width;
	int fog_stage; // off, fog-in / fog-out
	int abs_light;
	int allow_discard;
	int acff; // none, rgb, rgba, alpha
	struct {
		byte rgb;
		byte alpha;
	} color;
#ifdef USE_VK_PBR
	uint32_t vk_light_flags;	// LIGHTDEF_*: PBR shading
	uint32_t vk_pbr_flags;		// PBR_HAS_*
#endif
} Vk_Pipeline_Def;

typedef struct VK_Pipeline {
	Vk_Pipeline_Def def;
	VkPipeline		handle[RENDER_PASS_COUNT];
} VK_Pipeline_t;

typedef struct vktcMod_s {
	vec4_t	matrix;
	vec4_t	offTurb;
} vktcMod_t;

typedef struct vktcGen_s {
	vec3_t	vector0;
	int32_t	pad0;
	vec3_t	vector1;
	int32_t	type;
} vktcGen_t;

// this structure must be in sync with shader uniforms!
typedef struct vkUniform_s {
	// light/env/material parameters:
	vec4_t eyePos;
	vec4_t lightPos;
	vec4_t lightColor; // rgb + 1/(r*r)
	vec4_t lightVector;

	// fog parameters:
	union {
		struct {
			vec4_t fogDistanceVector;
			vec4_t fogDepthVector;
			vec4_t fogEyeT;
			vec4_t fogColor;
		} fog;

		struct {
			vktcMod_t tcMod;
			vktcGen_t tcGen;
		} refraction;
	};

	mat4_t	modelMatrix;
} vkUniform_t;

#ifdef USE_VBO_GHOUL2
typedef struct vkBundle_s {
	vec4_t		baseColor;
	vec4_t		vertColor;
	vktcMod_t	tcMod;
	vktcGen_t	tcGen;
	int32_t		rgbGen;
	int32_t		alphaGen;
	int32_t		numTexMods;	// make this to a specialization constant
	int32_t		pad0;
} vkBundle_t;

typedef struct vkDisintegration_s {
	vec3_t	origin;
	float	threshold;
} vkDisintegration_t;

typedef struct vkDeform_s {
	float	base;
	float	amplitude;
	float	phase;
	float	frequency;

	vec3_t	vector;
	float	time;

	int32_t	type;
	int32_t	func;
	vec2_t	pad0;
} vkDeform_t;

typedef struct vkUniformCamera_s {
	vec4_t viewOrigin;
	// proj_prev * view_prev of the last displayed frame, carrying the same reversed-depth
	// Y flip vk_get_mvp_transform() applies (r_velocityBuffer only; identity-equivalent to
	// this frame's transform before any history exists, so the first frame reports zero
	// motion rather than a bogus delta).
	//
	// Lives here rather than in a push constant because the skinned gbuffer pipeline has to
	// stay on vk.pipeline_layout: a dedicated layout with a wider push constant range would
	// not be push-constant compatible with it, which disturbs the descriptor set bindings
	// vk_bind_descriptor_sets() makes with vk.pipeline_layout - the exact trap that produced
	// the corruption on bolted Ghoul2 models. Only gbuffer_skinned_vel.vert reads this field;
	// every other shader declaring the Camera block stops at viewOrigin, which is legal - the
	// binding's range simply covers more than they access.
	mat4_t prevViewProjection;
	// World->view for this frame. Lets the skinned gbuffer shaders emit view-space
	// normals like every other gbuffer shader does, instead of the world-space ones they
	// used to write - a consumer reading the normal attachment cannot tell the two apart,
	// so characters and the world around them have to agree.
	mat4_t viewMatrix;
} vkUniformCamera_t;

// push constants for the gbuffer extraction pass (vk.pipeline_layout_gbuffer /
// _gbuffer_ghoul2); 128 bytes, exactly the Vulkan-guaranteed minimum maxPushConstantsSize.
typedef struct vkGBufferPushConstants_s {
	mat4_t mvp;			// proj * modelview - same value the main pass pushes for this surface
	mat4_t modelView;	// modelview alone, to bring the normal into view space
	// x: 1 when this surface belongs to an entity that already casts a stencil shadow
	// (r_shadows 2), 0 otherwise. Written to the normal attachment's alpha, which nothing
	// else uses, so a consumer can tell the two apart. vec4-sized to keep the block
	// 16-byte aligned and leave room for further per-surface flags.
	vec4_t surfaceFlags;
} vkGBufferPushConstants_t;

// push constants for the velocity-capable gbuffer variants
// (vk.pipeline_layout_gbuffer_velocity); 192 bytes, exceeds the guaranteed minimum
// so vk.velocityActive additionally requires maxPushConstantsSize >= sizeof(this) -
// see vk_initialize(). Used by every rigid surface (world, brush models, MDV);
// Ghoul2 (skinned) surfaces stay on the 128-byte layout above and leave the velocity
// attachment at its clear value - see RB_RenderGBufferSurfList().
typedef struct vkGBufferVelocityPushConstants_s {
	mat4_t mvp;
	mat4_t modelView;
	mat4_t prevMvp;		// proj_prev * view_prev * model_now, for this frame's object-space position
	vec4_t surfaceFlags;	// see vkGBufferPushConstants_t
} vkGBufferVelocityPushConstants_t;

// Push constants for the GTAO pass (vk.pipeline_layout_ssao), 52 bytes. Field order
// matches ssao.frag's Params block exactly: all members are 4-byte, and invScreen lands
// at offset 24, which already satisfies a vec2's 8-byte alignment - so no explicit
// padding is needed and none must be added without changing the shader to match.
typedef struct vkGTAOPushConstants_s {
	float	p0, p5, p8, p9, p10, p14;	// viewParms.projectionMatrix terms, p5 unflipped
	float	invScreenX, invScreenY;
	float	radius;						// world units
	float	intensity;					// power curve on the result
	float	frameNoise;					// per-frame rotation of the slice pattern
	int32_t	sliceCount;
	int32_t	stepCount;
	// Contact shadows. Loose floats, not a vec3: a vec3 here would align to 16 and add
	// padding ssao.frag's block would have to mirror exactly. Points TOWARD the light.
	float	lightX, lightY, lightZ;
	float	csLength;		// world units; 0 disables
	float	csThickness;
	float	csStrength;		// upper bound on the darkening; a contact shadow never takes the whole pixel
	int32_t	csSteps;
} vkSSAOPushConstants_t;

typedef struct vkUniformEntity_s {
	vec4_t ambientLight;
	vec4_t directedLight;
	vec4_t lightOrigin;
	vec4_t modelLightDir;
	vec4_t localViewOrigin;
	mat4_t modelMatrix;
	// x: 1 when this entity already casts a stencil shadow volume. The skinned gbuffer
	// shaders read it from here rather than from a push constant, because they ride
	// vk.pipeline_layout whose push range is only the 64-byte mvp - and per-entity is
	// exactly the granularity the flag has. Shaders declaring this block without the
	// field are unaffected; the binding's range simply covers more than they read.
	vec4_t surfaceFlags;
} vkUniformEntity_t;

typedef struct vkUniformGlobal_s {
	vkBundle_t			bundle[3];
	vkDisintegration_t	disintegration;
	vkDeform_t			deform;
	float				portalRange;
	vec3_t				pad0;
	vec4_t				normalScale;		// PBR
	vec4_t				specularScale;		// PBR
} vkUniformGlobal_t;

typedef struct vkUniformBones_s {
	mat3x4_t boneMatrices[72];
	// Last frame's pose and model->world placement (r_velocityBuffer), so
	// gbuffer_skinned_vel.vert can skin the vertex a second time with last frame's
	// bones and place it with last frame's transform - the two terms a camera-only
	// motion vector misses. Carried in this block rather than a new binding because
	// it is already keyed by CBoneCache, which is what owns the history; shaders that
	// declare only boneMatrices[72] are unaffected, they just read less than the
	// binding's range. Costs the block its size again per cache per frame, out of the
	// shared geometry buffer, which grows on demand.
	mat3x4_t prevBoneMatrices[72];
	mat4_t   prevModelMatrix;
} vkUniformBones_t;
#endif

// Fog volumes in the fog UBO. Must match fogs[] in the fragment shaders.
// The sort key has 5 bits of fog index (FOGNUM_BITS), so 64 is a safe margin.
#define VK_MAX_FOGS 64

typedef struct vkUniformFogEntry_s {
	vec4_t	plane;
	vec4_t	color;
	float	depthToOpaque;
	int		hasPlane;
	float	linearStart;	// linear fog range, used when linearEnd > 0
	float	linearEnd;
} vkUniformFogEntry_t;

typedef struct vkUniformFog_s {
	int			num_fogs;
	vec3_t		pad0;
	vkUniformFogEntry_t fogs[VK_MAX_FOGS];
} vkUniformFog_t;

// 16 + 64 * 48 = 3088 bytes. The Vulkan minimum for maxUniformBufferRange is 16384.
static_assert( sizeof(vkUniformFog_t) <= 16384, "fog UBO is larger than the minimum maxUniformBufferRange" );

typedef struct {
	VkSamplerAddressMode address_mode; // clamp/repeat texture addressing mode

	int gl_mag_filter; // GL_XXX mag filter
	int gl_min_filter; // GL_XXX min filter

	qboolean max_lod_1_0; // fixed 1.0 lod
	qboolean noAnisotropy;
	qboolean fsrLodBias; // FSR on the raster path: vk.fsrMipBias as mipLodBias
} Vk_Sampler_Def;

struct ImageChunk_t {
	VkDeviceMemory memory;
	uint32_t used;
	uint32_t size;
	uint32_t items;
};

struct Image_Upload_Data  {
	byte *buffer;
	int buffer_size;
	int mip_levels;
	int base_level_width;
	int base_level_height;
};

extern int vkSamples;
extern int vkMaxSamples;

extern unsigned char s_intensitytable[256];
extern unsigned char s_gammatable[256];
extern unsigned char s_gammatable_linear[256];

// Vk_World contains vulkan resources/state requested by the game code.
// It is reinitialized on a map change.
typedef struct {
	// memory allocations.
	int				num_image_chunks;
	ImageChunk_t	image_chunks[MAX_IMAGE_CHUNKS];

	// This flag is used to decide whether framebuffer's depth attachment should be cleared
	// with vmCmdClearAttachment (dirty_depth_attachment != 0), or it have just been
	// cleared by render pass instance clear op (dirty_depth_attachment == 0).
	int dirty_depth_attachment;

	// MVP
	float modelview_transform[16]  QALIGN(16);

	// depth+normal(+velocity) G-buffer extraction pass (r_velocityBuffer). Previous
	// *displayed* frame's primary-view world (camera-only) transform, committed once
	// per real frame in RB_DrawSurfs, used to compute world-geometry motion vectors.
	// Reinitialized along with the rest of Vk_World on map change, so a restart can't
	// diff against a stale camera position from a different scene.
	float		prevWorldModelView[16]	QALIGN(16);
	float		prevProjection[16]		QALIGN(16);
	qboolean	prevViewValid;			// qfalse until the first frame has committed one
	// Previous frame's camera position. Sky surfaces need it: a sky is at infinity, so its
	// only real screen motion is rotation, and its previous position is this frame's world
	// position shifted by (prevViewOrigin - viewOrigin). Baking that translation into
	// prevMvp cancels the parallax the finite sky brushes would otherwise report.
	vec3_t		prevViewOrigin;
} Vk_World;


#ifdef USE_RTX
typedef struct semaphore_group_s {
	VkSemaphore		transfer_finished;
	VkSemaphore		trace_finished;
	bool			trace_signaled;
	bool			prev_trace_signaled;
} semaphore_group_t;
#endif
typedef struct vk_tess_s {
	VkCommandBuffer		command_buffer;

	VkSemaphore			image_acquired;
	uint32_t			swapchain_image_index;
	qboolean			swapchain_image_acquired;
#ifdef USE_UPLOAD_QUEUE
	VkSemaphore			rendering_finished2;
#endif

#ifdef USE_RTX
	semaphore_group_t	semaphores;
#endif
	VkFence				rendering_finished_fence;
	qboolean			waitForFence;
	
	VkBuffer			vertex_buffer;
	byte				*vertex_buffer_ptr; // pointer to mapped vertex buffer
	VkDeviceSize		vertex_buffer_offset; // moved to uint32_t in q3e:63d6d7402d78254bebe28035006fe600f645c8de

	VkBuffer			indirect_buffer;
	byte				*indirect_buffer_ptr; // pointer to mapped indirect buffer
	VkDeviceSize		indirect_buffer_offset;

	VkDescriptorSet		uniform_descriptor;
	VkDeviceSize		buf_offset[12];
	VkDeviceSize		vbo_offset[12];

	VkBuffer			curr_index_buffer;
	uint32_t			curr_index_offset;

	struct {
		uint32_t		start, end;
		VkDescriptorSet	current[VK_DESC_COUNT];			// 0:uniform, 1:color0, 2:color1, 3:color2, 4:fog
		uint32_t		offset[VK_DESC_UNIFORM_COUNT];	// 0:uniform, 1:data uniform, 2:bones uniform
	} descriptor_set;
	
	uint32_t			num_indexes; // value from most recent vk_bind_index() call
	VkPipeline			last_pipeline;
	Vk_Depth_Range		depth_range;
	VkRect2D			scissor_rect;

	uint32_t			camera_ubo_offset;
	uint32_t			entity_ubo_offset[REFENTITYNUM_WORLD + 1];
	uint32_t			bones_ubo_offset;
	uint32_t			fogs_ubo_offset;
} vk_tess_t;

// Vk_Instance contains engine-specific vulkan resources that persist entire renderer lifetime.
// This structure is initialized/deinitialized by vk_initialize/vk_shutdown functions correspondingly.

#ifdef USE_RTX
#ifdef USE_VK_PBR
#define PBR_HAS_NORMALMAP				( 1 )
#define PBR_HAS_PHYSICALMAP				( 2 )
#define PBR_HAS_SPECULARMAP				( 4 )
#define PBR_HAS_DELUXEMAP				( 8 )

#define PHYS_NONE						( 1 )
#define PHYS_RMO						( 2 )
#define PHYS_RMOS						( 4 )
#define PHYS_MOXR						( 8 )
#define PHYS_MOSR						( 16 )
#define PHYS_ORM						( 32 )
#define PHYS_ORMS						( 64 )
#define PHYS_NORMAL						( 128 )
#define PHYS_NORMALHEIGHT				( 256 )
#define PHYS_SPECGLOSS					( 512 )

#define ByteToFloat(a)					((float)(a) * 1.0f/255.0f)
#define FloatToByte(a)					(byte)((a) * 255.0f)
#define sRGBtoRGB(a)					(((a) <= 0.04045f) ? ((a) / 12.92f) : (pow((((a) + 0.055f) / 1.055f), 2.4)))
#endif

// A PBR map: the suffix it has next to the diffuse texture, and the swizzle of its view. The
// physical maps are read as occlusion, roughness, metalness, specular; the normal maps as .agb.
typedef struct textureMapType_s {
	uint32_t			type;
	const char			*suffix;
	VkComponentMapping	swizzle;
} textureMapType_t;

const textureMapType_t textureMapTypes[] = {
	{ 0,					"",			{ VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY } },
#ifdef USE_VK_PBR
	{ PHYS_RMO,				"_rmo",		{ VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_ONE } },
	{ PHYS_RMOS,			"_rmos",	{ VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_A } },
	{ PHYS_MOXR,			"_moxr",	{ VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE } },
	{ PHYS_MOSR,			"_mosr",	{ VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_B } },
	{ PHYS_ORM,				"_orm",		{ VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY } },
	{ PHYS_ORMS,			"_orms",	{ VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY } },
	{ PHYS_NORMAL,			"_n",		{ VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_R } },
	{ PHYS_NORMALHEIGHT,	"_nh",		{ VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_R } },
#endif
};

#include "rtx/vk_rtx.h"

typedef struct shader_s shader_t;
typedef struct msurface_s msurface_t;

typedef enum {
	PIPELINE_PRIMARY_RAYS,
	PIPELINE_REFLECT_REFRACT_1,
	PIPELINE_REFLECT_REFRACT_2,
    PIPELINE_DIRECT_LIGHTING,
    PIPELINE_DIRECT_LIGHTING_CAUSTICS,
    PIPELINE_INDIRECT_LIGHTING_FIRST,
    PIPELINE_INDIRECT_LIGHTING_SECOND,
	PIPELINE_RADIANCE_CACHE_UPDATE,
	PIPELINE_RESTIR_GI_SPATIAL,

	PIPELINE_COUNT
} pipeline_index_t;
#endif
typedef struct {
	VkInstance			instance;
	VkPhysicalDevice	physical_device;
	VkSurfaceKHR		surface;
	VkSurfaceFormatKHR	base_format;
	VkSurfaceFormatKHR	present_format;

	// to prevent changes to rd-common, move these here
	char			renderer_string[MAX_STRING_CHARS];
	char			vendor_string[MAX_STRING_CHARS];
	char			version_string[MAX_STRING_CHARS];
	char			device_extensions_string[MAX_STRING_CHARS];
	char			instance_extensions_string[MAX_STRING_CHARS];

#ifdef USE_VK_VALIDATION
	#ifdef USE_DEBUG_REPORT
		VkDebugReportCallbackEXT debug_callback;
	#endif
	#ifdef USE_DEBUG_UTILS
		VkDebugUtilsMessengerEXT debug_utils_messenger;
	#endif
#endif

	uint32_t		queue_family_index;
	VkDevice		device;
	VkQueue			queue;

	// FSR frame generation: present, image acquire and async compute queues (vk_fsr.cpp).
	qboolean		fsrFgQueues;			// the device has the present and image acquire queues
	qboolean		fsrFgTimeline;			// the device has the timelineSemaphore feature on
	uint32_t		fsrFgQueueFamily[3];
	uint32_t		fsrFgQueueIndex[3];
	VkQueue			fsrFgQueue[3];			// VK_NULL_HANDLE when the device has no such queue

	VkPhysicalDeviceMemoryProperties devMemProperties;

#ifdef USE_RTX
	VkQueue			queue_graphics;
	VkQueue			queue_transfer;
	int32_t			queue_idx_graphics;
	int32_t			queue_idx_transfer;

	uint64_t		frame_counter;

	qboolean		rtxSupport;	// device supports raytracing
	qboolean		rtxActive;	// raytracing on
	qboolean		computeDerivatives;	// VK_KHR_compute_shader_derivatives is enabled
	qboolean		rtx_surf_is_hdr;

	VkPhysicalDeviceProperties							props;
	VkPhysicalDeviceProperties2							props2;
	VkPhysicalDeviceRayTracingPipelinePropertiesKHR		ray_pipeline_properties;
	VkPhysicalDeviceAccelerationStructurePropertiesKHR	accel_struct_properties;

	VkExtent2D		extent_screen_images;
	VkExtent2D		extent_render;
	VkExtent2D		extent_render_prev;
	VkExtent2D		extent_unscaled;
	VkExtent2D		extent_taa_images;
	VkExtent2D		extent_taa_output;

	uint32_t		shaderGroupHandleSize;
	uint32_t		shaderGroupBaseAlignment;
	uint32_t		minAccelerationStructureScratchOffsetAlignment;
	uint32_t		device_count;
	uint32_t		gpu_slice_width;
	uint32_t		gpu_slice_width_prev;

	vec2_t			taa_samples[NUM_TAA_SAMPLES];

	cmd_buf_group_t cmd_buffers_graphics;
	cmd_buf_group_t cmd_buffers_transfer;

	bool			supports_fp16;
	int				effective_aa_mode;

	char			cluster_debug_mask[VIS_MAX_BYTES];
	int				cluster_debug_index;

	vkbuffer_t		buf_shader_binding_table;

	VkPipelineLayout rt_pipeline_layout;
	VkPipeline		rt_pipelines[PIPELINE_COUNT];
	VkShaderModule  shader_modules[16];	// at least NUM_PATH_TRACER_SHADER_MODULES

	vkpipeline_t	asvgf_pipeline[ASVGF_NUM_PIPELINES];
	vkshader_t		*compute_shader[NUM_RTX_COMPUTE_SHADER_MODULES];

	vkpipeline_t	tonemap_pipeline[TM_NUM_PIPELINES];
	vkshader_t		*tonemap_shader[TM_NUM_SHADERS];

	vkpipeline_t	bloom_pipeline[BLOOM_NUM_PIPELINES];
	vkshader_t		*bloom_shader[BLOOM_NUM_SHADERS];

	vkpipeline_t	physical_sky_pipeline[PHYSICAL_SKY_NUM_PIPELINES];
	vkshader_t		*physical_sky_shader[NUM_PHYSICAL_SKY_SHADER_MODULES];

	VkPipeline		pipeline_final_blit;
	vkshader_t		*final_blit_shader_frag;
	
	vkimage_t		img_envmap;
	vkimage_t		img_blue_noise;
	vkimage_t		img_physical_sky[NUM_PHYSICAL_SKY_IMAGES];
	vkimage_t		img_rtx[NUM_RTX_IMAGES];

	VkDescriptorPool desc_pool_textures;

	VkDescriptorSetLayout       desc_set_layout_textures;
	VkDescriptorSet             desc_set_textures_even;
	VkDescriptorSet             desc_set_textures_odd;

	VkSampler       tex_sampler, 
                    tex_sampler_nearest,
                    tex_sampler_nearest_mipmap_aniso,
                    tex_sampler_linear_clamp;

	VkDescriptorSetLayout       desc_set_layout_ubo;
	VkDescriptorSet             desc_set_ubo;

	vkdescriptor_t	rt_descriptor_set		[VK_MAX_SWAPCHAIN_SIZE];
	vkdescriptor_t	desc_set_vertex_buffer	[VK_MAX_SWAPCHAIN_SIZE];
	vkdescriptor_t	imageDescriptor;

	struct {
		VkDescriptorPool		pool;
		VkDescriptorSetLayout	layout;
		vkbuffer_t				buffer_vertex;

		struct {
			VkDescriptorSet		vbos;
#ifdef USE_RTX_GLOBAL_MODEL_VBO
			VkDescriptorSet		ibos;
#endif
		} descriptor;

		struct {
			vk_blas_t	dynamic[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t	transparent_models[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t	masked_models[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t	viewer_models[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t	distortion_models[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t	viewer_weapon[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t	explosions[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t   beams[VK_MAX_SWAPCHAIN_SIZE];
			vk_blas_t   sprites[VK_MAX_SWAPCHAIN_SIZE];
		} blas;
	} model_instance;

	Shadowmap		precomputed_shadowmapdata;


	// Top AS (Buffers) for each swapchain image
	vk_tlas_t		tlas_geometry[VK_MAX_SWAPCHAIN_SIZE];
	vk_tlas_t		tlas_effects[VK_MAX_SWAPCHAIN_SIZE];

	// stores offset and stuff for in shader lookup
	vkbuffer_t		buf_instances[VK_MAX_SWAPCHAIN_SIZE];
	
	vkbuffer_t		buf_readback;

	// radiance cache
	vkbuffer_t		buf_rc_tags;
	vkbuffer_t		buf_rc_accum;
	vkbuffer_t		buf_rc_resolved;
	vkbuffer_t		buf_rc_last_frame;

	vkbuffer_t		buf_readback_staging[VK_MAX_SWAPCHAIN_SIZE];

	vkbuffer_t      buf_primitive_instanced;
	vkbuffer_t      buf_positions_instanced;

	vkbuffer_t		buf_light;
	vkbuffer_t		buf_light_staging[VK_MAX_SWAPCHAIN_SIZE];
	vkbuffer_t		buf_light_stats[NUM_LIGHT_STATS_BUFFERS];
	vkbuffer_t		buf_light_counts_history[LIGHT_COUNT_HISTORY];

	// material overrides (rtx_material_edit.h), copied from staging each frame
	vkbuffer_t		buf_material_override;
	vkbuffer_t		buf_material_override_staging[VK_MAX_SWAPCHAIN_SIZE];

	vkbuffer_t		buf_mdxm_matrices;
	vkbuffer_t		buf_mdxm_matrices_staging[VK_MAX_SWAPCHAIN_SIZE];
	mat3x4_t*		mdxm_matrices_shadow;
	mat3x4_t*		mdxm_matrices_prev;

	vkbuffer_t		buf_tonemap;

	vkbuffer_t		buf_sun_color;

	vkbuffer_t		buf_accel_scratch;
	size_t			scratch_buf_ptr;

	vkUniformRTX_t	uniform_buffer;
	InstanceBuffer	uniform_instance_buffer;
#endif

	VkSwapchainKHR	swapchain;
	uint32_t		swapchain_image_count;
	//uint32_t		swapchain_image_index;
	VkImage			swapchain_images[MAX_SWAPCHAIN_IMAGES];
	qboolean		swapchain_images_inited[MAX_SWAPCHAIN_IMAGES];
	VkImageView		swapchain_image_views[MAX_SWAPCHAIN_IMAGES];
	VkSemaphore		swapchain_rendering_finished[MAX_SWAPCHAIN_IMAGES];

	VkDeviceMemory	image_memory[MAX_ATTACHMENTS_IN_POOL];
	uint32_t		image_memory_count;

	VkCommandPool	command_pool;
#ifdef USE_UPLOAD_QUEUE
	VkCommandBuffer	staging_command_buffer;
#endif

	VkDescriptorSet	color_descriptor;
	VkDescriptorSet bloom_image_descriptor[1 + VK_NUM_BLUR_PASSES * 2];
	VkDescriptorSet dglow_image_descriptor[1 + VK_NUM_BLUR_PASSES * 2];
	
	VkImage			depth_image;
	VkImageView		depth_image_view;

	VkImage			msaa_image;
	VkImageView		msaa_image_view;

	VkImage			color_image;
	VkImageView		color_image_view;
	
	VkImage			refraction_extract_image;
	VkImageView		refraction_extract_image_view;
	VkDescriptorSet	refraction_extract_descriptor;

	// depth+normal G-buffer extraction pass (r_depthPrepass); self-contained, not shared with vk.depth_image.
	// All three are created with VK_IMAGE_USAGE_SAMPLED_BIT and left in
	// VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, but nothing samples them yet: the
	// consumer (SSAO/TAA/motion blur/...) is still to be written, and it is what should
	// allocate the descriptor sets for them - see vk_create_attachments().
	VkImage			gbuffer_normal_image;
	VkImageView		gbuffer_normal_image_view;

	VkImage			gbuffer_depth_image;
	VkImageView		gbuffer_depth_image_view;

	// screen-space motion vectors (r_velocityBuffer); 2nd color attachment of the gbuffer extract pass
	VkImage			gbuffer_velocity_image;
	VkImageView		gbuffer_velocity_image_view;

	// Sampler descriptors over the three attachments above, for whatever consumes the
	// G-buffer (r_showGBuffer today). Allocated alongside vk.color_descriptor.
	VkDescriptorSet	gbuffer_normal_descriptor;
	VkDescriptorSet	gbuffer_depth_descriptor;
	VkDescriptorSet	gbuffer_velocity_descriptor;

	// GTAO (r_ssao 2): single-channel visibility over the gbuffer's depth + normal.
	// Its own attachment, consumed today only by the r_showGBuffer debug view.
	VkImage			ssao_image;
	VkImageView		ssao_image_view;
	VkDescriptorSet	ssao_descriptor;
	VkFormat		ssao_format;
	qboolean		ssaoActive;	// the AO pass exists at all (either mode)
	int				ssaoMode;	// r_ssao: 1 = hemisphere SSAO, 2 = GTAO. Selects a spec constant.

	VkImage			bloom_image[1 + VK_NUM_BLUR_PASSES * 2];
	VkImageView		bloom_image_view[1 + VK_NUM_BLUR_PASSES * 2];

	VkImage			dglow_image[1 + VK_NUM_BLUR_PASSES * 2];
	VkImageView		dglow_image_view[1 + VK_NUM_BLUR_PASSES * 2];
	VkImage			dglow_msaa_image;
	VkImageView		dglow_msaa_image_view;

	// FSR on the raster path (vk_fsr_raster.cpp): the images of the world view, at render size.
	VkImage			fsr_scene_image;		// colour, input of FSR
	VkImageView		fsr_scene_image_view;
	VkImage			fsr_scene_depth_image;	// depth/stencil of the scene passes
	VkImageView		fsr_scene_depth_image_view;
	VkImage			fsr_opaque_image;		// copy of the colour before the blended surfaces
	VkImageView		fsr_opaque_image_view;
	VkImage			fsr_reactive_image;		// R8 reactive mask, written by fsr_reactive.frag
	VkImageView		fsr_reactive_image_view;
	VkImage			fsr_input_image;		// the scene colour in fsrColorFormat, when it is not color_format
	VkImageView		fsr_input_image_view;
	VkImage			fsr_output_image;		// the FSR output at display size, when it is not color_format
	VkImageView		fsr_output_image_view;
	VkImage			fsr_hudless_image;		// frame generation: the 3D scene after the gamma pass, no 2D
	VkImageView		fsr_hudless_image_view;

	// screenmap
	struct {
		VkImage			depth_image;
		VkImageView		depth_image_view;

		VkImage			color_image_msaa;
		VkImageView		color_image_view_msaa;

		VkDescriptorSet color_descriptor;
		VkImage			color_image;
		VkImageView		color_image_view;
	} screenMap;

	// render passes
	struct {
		VkRenderPass main;
		VkRenderPass main_resume;	// prepass, RTX, cubemaps: same attachment shape as main, LOAD instead of CLEAR - see vk_create_render_passes()
		VkRenderPass gamma;
		VkRenderPass screenmap;
		VkRenderPass capture;

		struct {
			VkRenderPass extract;
		} refraction;

		struct {
			VkRenderPass blur[VK_NUM_BLUR_PASSES * 2];
			VkRenderPass extract;
			VkRenderPass blend;
		} bloom;

		struct {
			VkRenderPass blur[VK_NUM_BLUR_PASSES * 2];
			VkRenderPass extract;
			VkRenderPass blend;
		} dglow;

#ifdef USE_RTX
		struct {
			VkRenderPass blit;
			VkRenderPass blend;
		} rtx_final_blit;
#endif

		struct {
			VkRenderPass extract; // depth+normal G-buffer extraction pass (r_depthPrepass)
		} gbuffer;

		// Consumes the gbuffer rather than belonging to it, so it sits alongside the other
		// top-level passes instead of inside the gbuffer group.
		VkRenderPass ssao; // ambient occlusion over the gbuffer (r_ssao 2)

		VkRenderPass fsr_reactive; // FSR raster: R8 reactive mask at render size
		VkRenderPass fsr_hudless; // frame generation: gamma pass into the HUD-less image, same shape as gamma
	} render_pass;

	struct {
		VkImage		image;
		VkImageView image_view;
	} capture;


	// framebuffers
	struct {
		VkFramebuffer main[MAX_SWAPCHAIN_IMAGES];
		VkFramebuffer gamma[MAX_SWAPCHAIN_IMAGES];
		VkFramebuffer screenmap;
		VkFramebuffer capture;
		
		struct {
			VkFramebuffer extract;
		} refraction;

		struct {
			VkFramebuffer blur[VK_NUM_BLUR_PASSES * 2];
			VkFramebuffer extract;
		} bloom;

		struct {
			VkFramebuffer blur[VK_NUM_BLUR_PASSES * 2];
			VkFramebuffer extract;
		} dglow;

#ifdef USE_RTX
		VkFramebuffer rtx_final_blit;
#endif

		struct {
			VkFramebuffer extract; // depth+normal G-buffer extraction pass (r_depthPrepass)
		} gbuffer;

		VkFramebuffer ssao; // ambient occlusion over the gbuffer (r_ssao 2)

		VkFramebuffer fsr_scene; // FSR raster: scene colour + scene depth, for the main pass shape
		VkFramebuffer fsr_reactive; // FSR raster: reactive mask
		VkFramebuffer fsr_hudless; // frame generation: HUD-less image
	} framebuffers;

#ifdef USE_UPLOAD_QUEUE
	VkSemaphore rendering_finished;	// reference to vk.cmd->rendering_finished2
	VkSemaphore image_uploaded2;
	VkSemaphore image_uploaded;		// reference to vk.image_uploaded2
#endif

	vk_tess_t tess[NUM_COMMAND_BUFFERS], *cmd;
	int cmd_index;

#ifdef USE_RTX
	uint32_t current_frame_index;
#endif

	vk_storage_buffer_t storage;

	uint32_t uniform_item_size;
	uint32_t uniform_alignment;
	uint32_t storage_alignment;

	uint32_t uniform_fogs_item_size;
	uint32_t uniform_camera_item_size;
#ifdef USE_VBO_GHOUL2
	uint32_t uniform_global_item_size;
	uint32_t uniform_entity_item_size;
	uint32_t uniform_bones_item_size;

	uint32_t ghoul2_vbo_stride;
	uint32_t mdv_vbo_stride;
#endif

	struct {
		VkBuffer		vertex_buffer;
		VkDeviceMemory	buffer_memory;
	} vbo;

	int vbo_world_index;

#ifdef USE_VBO_SS
	vk_storage_buffer_t surface_sprites_ssbo[MAX_SUB_BSP + 1];
	uint32_t			surface_sprites_ssbo_item_size;
#endif

	// statistics
	struct {
		VkDeviceSize	vertex_buffer_max;
		uint32_t		push_size;
		uint32_t		push_size_max;
	} stats;

	// host visible memory that holds vertex, index and uniform data
	VkDeviceMemory		geometry_buffer_memory;
	VkDeviceSize		geometry_buffer_size;
	VkDeviceSize		geometry_buffer_size_new;

	// host visible memory that holds indirect drawdata
	VkDeviceMemory		indirect_buffer_memory;
	VkDeviceSize		indirect_buffer_size;
	VkDeviceSize		indirect_buffer_size_new;

	VkDescriptorPool		descriptor_pool;
#ifdef VK_COMPUTE_NORMALMAP
	VkDescriptorSetLayout	set_layout_compute_normalmap;
	VkPipelineLayout		pipeline_layout_compute_normalmap;
	VkPipeline				compute_normalmap_pipeline;
#endif
	VkDescriptorSetLayout	set_layout_sampler;		// combined image sampler
	VkDescriptorSetLayout	set_layout_uniform;		// dynamic uniform buffer
	VkDescriptorSetLayout	set_layout_storage;		// feedback buffer

	// pipeline(s)
	VkPipelineLayout pipeline_layout;				// default shaders
	VkPipelineLayout pipeline_layout_storage;		// flare test shader layout
#ifdef USE_VBO_SS
	VkPipelineLayout pipeline_layout_surface_sprite;// surface sprites
#endif
	VkPipelineLayout pipeline_layout_post_process;	// post-processing
	VkPipelineLayout pipeline_layout_blend;			// post-processing
	VkPipelineLayout pipeline_layout_shadow_volume;	// GPU stencil shadow silhouette extrusion (vk.geometryShader only)
	VkPipeline shadow_volume_adjacency_pipeline[2][2];	// [cull: front/back][mirror] - lazily (re)created, always targets vk.render_pass.main; reset in vk_destroy_pipelines()
#ifdef _DEBUG
	VkPipeline shadow_volume_debug_pipeline[2];	// [cull] parity map for r_g2_shadowdebug 2
#endif

	// depth+normal(+velocity) G-buffer extraction pass (r_depthPrepass); no descriptor
	// sets, push-constant only (mvp + modelview) - see vk_create_gbuffer_pipeline().
	VkPipelineLayout pipeline_layout_gbuffer;
	// Every pipeline below is indexed by cullType_t (CT_FRONT_SIDED/CT_BACK_SIDED/
	// CT_TWO_SIDED), the same per-shader cull mode the main pass picks in
	// create_pipeline(): one hardcoded back-face mode dropped every CT_BACK_SIDED
	// surface out of the G-buffer and lost the back half of every CT_TWO_SIDED one.
	VkPipeline gbuffer_world_pipeline[3];	// SF_FACE/SF_GRID/SF_TRIANGLES/SF_MDV (world VBO or immediate), and CPU-skinned SF_MDX
	VkPipeline gbuffer_mdv_pipeline[3];	// SF_VBO_MDVMESH (rigid model VBO, own vertex stride)

	// Ghoul2 (skinned) variant of the above: uses vk.pipeline_layout instead of its
	// own (needs the same Entity+Bones UBOs, sets 0 bindings 2+3, that every other
	// Ghoul2 draw already binds via vk_update_descriptor_offset()/vk_bind_descriptor_sets()
	// - see gbuffer_skinned.vert and RB_RenderGBufferSurfList()).
	VkPipeline gbuffer_ghoul2_pipeline[3];

	// Velocity-capable variants: real per-pixel motion vectors need a previous-frame
	// mvp too (192-byte push constant, see vkGBufferVelocityPushConstants_t), which
	// exceeds the guaranteed-minimum 128 bytes the other gbuffer layouts stay within -
	// so these are additionally gated on a maxPushConstantsSize check (see
	// vk_initialize()). They replace the two rigid pipelines above whenever
	// vk.velocityActive. Ghoul2 is not in here: it keeps its single pipeline handle and
	// swaps shader stages instead, taking proj_prev * view_prev from the Camera UBO so it
	// can stay on vk.pipeline_layout - see vkUniformCamera_t and gbuffer_skinned_vel.vert.
	VkPipelineLayout pipeline_layout_gbuffer_velocity;
	VkPipeline gbuffer_rigid_velocity_pipeline[3];	// SF_FACE/SF_GRID/SF_TRIANGLES/SF_MDV, and CPU-skinned SF_MDX
	VkPipeline gbuffer_mdv_velocity_pipeline[3];	// SF_VBO_MDVMESH
	// Sky (SS_ENVIRONMENT) when r_velocityBuffer is on: same shaders as the rigid velocity
	// pipelines but with depth writes off, so the depth attachment stays cleared over the
	// sky and GTAO's "nothing here" early-out keeps holding.
	VkPipeline gbuffer_sky_velocity_pipeline[3];

	// Alpha-tested rigid surfaces (grates, fences, foliage). Their own layouts because they
	// are the only gbuffer pipelines that sample a texture, and so the only ones needing a
	// descriptor set on top of the push constants.
	VkPipelineLayout pipeline_layout_gbuffer_at;
	VkPipelineLayout pipeline_layout_gbuffer_at_velocity;
	VkPipeline gbuffer_at_pipeline[3];
	VkPipeline gbuffer_at_velocity_pipeline[3];

	// r_showGBuffer full-screen debug view, indexed by r_showGBuffer - 1
	// (0 = depth, 1 = normal, 2 = velocity). Drawn in the gamma pass, see vk_end_frame().
	VkPipeline gbuffer_debug_pipeline[5];

	// GTAO: two sampler sets (depth, normal) plus a push constant range, so it cannot
	// reuse pipeline_layout_post_process (one set, no push constants).
	VkPipelineLayout pipeline_layout_ssao;
	VkPipeline ssao_pipeline;
	// Multiplies the AO into the scene from inside the main render pass, so its sample
	// count has to match the main pass's - unlike ssao_pipeline, which owns its own.
	VkPipeline ssao_apply_pipeline;
	VkPipeline fsr_reactive_pipeline;	// FSR raster: reactive mask (fsr_reactive.frag)
	VkDescriptorSet fsr_opaque_descriptor;	// FSR raster: samplers of the opaque copy and the scene colour
	VkDescriptorSet fsr_scene_descriptor;

	VkPipeline gamma_pipeline;
	VkPipeline bloom_extract_pipeline;
	VkPipeline bloom_blur_pipeline[VK_NUM_BLUR_PASSES * 2]; // horizontal & vertical pairs
	VkPipeline bloom_blend_pipeline;
	VkPipeline capture_pipeline;
	VkPipeline dglow_blur_pipeline[VK_NUM_BLUR_PASSES * 2]; // horizontal & vertical pairs
	VkPipeline dglow_blend_pipeline;

	VkPipeline refraction_capture_pipeline;

	// Standard pipeline(s)
	struct  {
		uint32_t skybox_pipeline;
		uint32_t worldeffect_pipeline[2];

		// dim 0: 0 - front side, 1 - back size
		// dim 1: 0 - normal view, 1 - mirror view
		uint32_t shadow_volume_pipelines[2][2];
		uint32_t shadow_finish_pipeline;

		// dim 0 is based on fogPass_t: 0 - corresponds to FP_EQUAL, 1 - corresponds to FP_LE.
		// dim 1 is directly a cullType_t enum value.
		// dim 2 is a polygon offset value (0 - off, 1 - on).
		uint32_t fog_pipelines[3][2][3][2];

#ifdef USE_PMLIGHT
		// cullType[3], polygonOffset[2], fogStage[2], absLight[2]
		uint32_t dlight_pipelines_x[3][2][2][2];
		uint32_t dlight1_pipelines_x[3][2][2][2];
#endif

		// debug-visualization pipelines
		uint32_t tris_debug_pipeline;
		uint32_t tris_mirror_debug_pipeline;
		uint32_t tris_debug_green_pipeline;
		uint32_t tris_mirror_debug_green_pipeline;
		uint32_t tris_debug_red_pipeline;
		uint32_t tris_mirror_debug_red_pipeline;

		uint32_t normals_debug_pipeline;
		uint32_t surface_debug_pipeline_solid;
		uint32_t surface_debug_pipeline_outline;
		uint32_t images_debug_pipeline;
		uint32_t surface_beam_pipeline;
		uint32_t surface_axis_pipeline;
		uint32_t dot_pipeline;
	} std_pipeline;

	VK_Pipeline_t	pipelines[MAX_VK_PIPELINES];
	VkPipelineCache pipelineCache;

	uint32_t	pipelines_count;
	uint32_t	pipelines_world_base;
	int32_t		pipeline_create_count;

	
	// shader modules.
	struct {
		struct {
			VkShaderModule gen[3][3][2][2][2]; // sh[0,1,2], tx[0,1,2], cl[0,1] env0[0,1] fog[0,1]
			VkShaderModule ident1[3][2][2][2];
			VkShaderModule fixed[3][2][2][2];
			VkShaderModule light[2]; // fog[0,1]
			VkShaderModule fog[3][2];	// vbo[0,1,2], fog mode[0,1]
			VkShaderModule pbr[3][3][2];	// vbo[0,1,2], light[lightmap,vector,vertex], fog[0,1]
		}	vert;

		struct {
			VkShaderModule gen0_df;
			VkShaderModule gen[3][3][2][2]; // sh[0,1,2], tx[0,1,2] cl[0,1] fog[0,1]
			VkShaderModule ident1[3][2][2]; // tx[0,1], fog[0,1]
			VkShaderModule fixed[3][2][2];  // tx[0,1], fog[0,1]
			VkShaderModule light[2][2]; // linear[0,1] fog[0,1]
			VkShaderModule fog[2];	// vbo[0,1,2], fog mode[0,1]
			VkShaderModule pbr[3][2];	// light[lightmap,vector,vertex], fog[0,1]
		}	frag;

		VkShaderModule surface_sprite_fs[2];
		VkShaderModule surface_sprite_vs[2];

		VkShaderModule dot_fs;
		VkShaderModule dot_vs;

		VkShaderModule gamma_fs;
		VkShaderModule gamma_vs;

		VkShaderModule color_vs;
		VkShaderModule color_fs;
#ifdef VK_COMPUTE_NORMALMAP
		VkShaderModule normalmap;
#endif
#ifdef VK_CUBEMAP
		VkShaderModule filtercube_vs;
		VkShaderModule prefilterenvmap_fs;
#endif

		VkShaderModule bloom_fs;
		VkShaderModule blur_fs;
		VkShaderModule blend_fs;

		VkShaderModule refraction_vs[3];
		VkShaderModule refraction_fs;

		// GPU stencil shadow volume silhouette extrusion (only created when
		// vk.geometryShader is true; see shadow_volume.vert/.geom).
		VkShaderModule shadow_volume_vs;
		VkShaderModule shadow_volume_gs;

		// depth+normal(+velocity) G-buffer extraction pass (r_depthPrepass); see gbuffer.vert/.frag.
		VkShaderModule gbuffer_vs;
		VkShaderModule gbuffer_fs;
		VkShaderModule gbuffer_skinned_vs;	// Ghoul2 variant; see gbuffer_skinned.vert
		VkShaderModule gbuffer_skinned_velocity_vs;	// Ghoul2 + r_velocityBuffer; see gbuffer_skinned_vel.vert

		// World-only, velocity-capable variant; see gbuffer_velocity.vert/.frag and
		// vk.pipeline_layout_gbuffer_velocity.
		VkShaderModule gbuffer_velocity_vs;
		VkShaderModule gbuffer_velocity_fs;

		VkShaderModule gbuffer_debug_fs;	// r_showGBuffer; see gbuffer_debug.frag
		VkShaderModule ssao_fs;				// r_ssao 2; see ssao.frag
		VkShaderModule ssao_apply_fs;		// r_ssao 2; see ssao_apply.frag
		VkShaderModule fsr_reactive_fs;		// FSR raster reactive mask; see fsr_reactive.frag
		VkShaderModule shadow_volume_self_fs;	// self-shadow exclusion; see shadow_volume_self.frag

		// Alpha-tested gbuffer variants; see gbuffer_at.vert / gbuffer_atvel.vert.
		VkShaderModule gbuffer_at_vs;
		VkShaderModule gbuffer_at_fs;
		VkShaderModule gbuffer_at_velocity_vs;
		VkShaderModule gbuffer_at_velocity_fs;
	} shaders;

	uint32_t frame_count;
	qboolean shaderStorageImageMultisample;
	qboolean samplerAnisotropy;
	qboolean fragmentStores;
	qboolean geometryShader;		// enables GPU-side stencil shadow volume silhouette extrusion; CPU fallback otherwise
	qboolean fsrDeviceFeatures;		// the device has the features of the AMD FSR shaders enabled
	qboolean fsrRaster;				// FSR upscales the world view of the raster path (vk_fsr_raster.cpp)
	qboolean fsrScene;				// the main pass draws into the scene images at render size now
	uint32_t fsrRenderWidth;		// render size of the world view while fsrRaster
	uint32_t fsrRenderHeight;
	float	 fsrMipBias;			// texture LOD bias of the world and model samplers while fsrRaster
	qboolean fsrUpscaleRaster;		// fsrRaster with the upscaler; qfalse for frame generation only (native size)
	qboolean fsrFgSwapchain;		// the swapchain is the FSR frame generation swapchain
	VkExtent2D fsrFgExtent;			// back buffer size of that swapchain, also the HUD-less image size
	qboolean fsrColorDirect;		// FSR reads and writes color_format, with no copies
	VkFormat fsrColorFormat;		// colour format of the FSR input and output
	qboolean dedicatedAllocation;
	qboolean debugMarkers;
	qboolean wideLines;
	qboolean clearAttachment;		// requires VK_IMAGE_USAGE_TRANSFER_DST_BIT
	qboolean fboActive;
	qboolean blitEnabled;

	qboolean vboWorldActive;
	qboolean vboGhoul2Active;
	qboolean vboMdvActive;

	float maxAnisotropy;
	float maxLod;

	VkFormat depth_format;
	VkFormat color_format;
	VkFormat bloom_format;
	VkFormat capture_format;
	VkFormat compressed_format;
	VkFormat normal_format; // G-buffer extraction pass normal attachment (r_depthPrepass)
	VkFormat velocity_format; // G-buffer extraction pass motion vector attachment (r_velocityBuffer)
	// Stencil-free so the depth attachment can be sampled by a consumer (one aspect per
	// sampled view). Falls back to depth_format, with gbufferDepthSampled qfalse, if the
	// driver has no suitable format - see get_gbuffer_depth_format().
	VkFormat gbuffer_depth_format;
	qboolean gbufferDepthSampled;

	VkImageLayout initSwapchainLayout;

	qboolean active;
	qboolean msaaActive;
	qboolean bloomActive;
	qboolean dglowActive;
	qboolean refractionActive;
#ifdef USE_VK_PBR
	qboolean pbrActive;		// r_normalMapping or r_specularMapping: PBR shading of the lit stages

	struct {
		VkImage			empty_cube;
		VkDeviceMemory	empty_cube_memory;
		VkImageView		empty_cube_view;
		VkDescriptorSet	empty_cube_descriptor;
	} pbr;
#endif
#ifdef VK_CUBEMAP
	qboolean cubemapActive;	// r_cubeMapping: reflections of the map probes on the PBR stages

	// environment cubemaps, vk_cubemap.cpp
	struct {
		// the capture target: the faces of mip 0 are the color attachments, the mips feed the prefilter
		VkImage			color_image;
		VkDeviceMemory	color_memory;
		VkImageView		color_face_view[6];
		VkImageView		color_cube_view;
		VkDescriptorSet	color_descriptor;
		VkImage			depth_image;
		VkDeviceMemory	depth_memory;
		VkImageView		depth_view;
		VkRenderPass	render_pass;
		VkFramebuffer	framebuffer[6];
		renderPass_t	resumeRenderPass;	// the pass that the capture interrupts

		// the prefilter: one face of the scratch image at a time, then a copy into the mip of the probe
		VkImage			scratch_image;
		VkDeviceMemory	scratch_memory;
		VkImageView		scratch_face_view[6];
		VkFramebuffer	scratch_framebuffer[6];
		VkRenderPass	prefilter_render_pass;
		VkPipelineLayout prefilter_layout;
		VkPipeline		prefilter_pipeline;

		// the prefiltered cubemap of each probe, released with the map
		struct {
			VkImage			image;
			VkDeviceMemory	memory;
			VkImageView		view;
			VkDescriptorSet	descriptor;
		} probe[MAX_CUBEMAPS];
	} cubemap;
#endif
qboolean gbufferActive; // depth+normal G-buffer extraction pass (r_depthPrepass)
	qboolean velocityActive; // motion vector attachment on the gbuffer extraction pass (r_velocityBuffer)

	qboolean	offscreenRender;
	qboolean	windowAdjusted;
	int			blitX0;
	int			blitY0;
	int			blitFilter;

	uint32_t	hw_fog;	// "hardware" fog mode: r_drawfog 2

	uint32_t screenMapWidth;
	uint32_t screenMapHeight;
	uint32_t screenMapSamples;

	int		ctmu;	// current texture index

	uint32_t renderWidth;
	uint32_t renderHeight;

	float	renderScaleX;
	float	renderScaleY;
	float	yscale2D;
	float	xscale2D;

	renderPass_t renderPassIndex;

	uint32_t image_chunk_size;
	uint32_t maxBoundDescriptorSets;
	
#ifdef USE_UPLOAD_QUEUE
	VkFence aux_fence;
	qboolean aux_fence_wait;
#endif

	struct staging_buffer_s {
		VkBuffer handle;
		VkDeviceMemory memory;
		VkDeviceSize size;
		byte *ptr; // pointer to mapped staging buffer
#ifdef USE_UPLOAD_QUEUE
		VkDeviceSize offset;
#endif
	} staging_buffer;

	struct samplers_s {
		int count;
		Vk_Sampler_Def def[MAX_VK_SAMPLERS];
		VkSampler handle[MAX_VK_SAMPLERS];
		int filter_min;
		int filter_max;
	} samplers;

	struct defaults_t {
		VkDeviceSize staging_size;
		VkDeviceSize geometry_size;
	} defaults;

	char driverNote[200];

	struct {
		VkDescriptorSet *descriptor;
		uint32_t descriptor_size;
	} debug;

} Vk_Instance;

extern Vk_Instance	vk;				// shouldn't be cleared during ref re-init
extern Vk_World		vk_world;		// this data is cleared during ref re-init

// ...
qboolean	vk_surface_format_color_depth( VkFormat format, int* r, int* g, int* b );
void		vk_set_clearcolor( void );
void		vk_create_window( void );
void		vk_initialize( void );
void		vk_shutdown( void );
void		vk_init_library( void );
void		vk_deinit_library( void );
void		get_viewport( VkViewport *viewport, Vk_Depth_Range depth_range );
void		get_viewport_rect( VkRect2D *r );
void		get_scissor_rect( VkRect2D *r );
void		myGlMultMatrix( const float *a, const float *b, float *out );
qboolean	vk_select_surface_format( VkPhysicalDevice physical_device, VkSurfaceKHR surface );
void		vk_setup_surface_formats( VkPhysicalDevice physical_device );
qboolean	R_CanMinimize( void );

// pipeline
void		vk_create_pipelines(void);
void		vk_alloc_persistent_pipelines( void );
void		vk_create_descriptor_layout( void );
void		vk_create_pipeline_layout( void );
void		vk_destroy_pipelines( qboolean reset );
void		vk_update_post_process_pipelines( void );

// swapchain
void		vk_restart_swapchain( const char *funcname );
void		vk_destroy_swapchain( void );
void		vk_create_swapchain( VkPhysicalDevice physical_device, VkDevice device,
	VkSurfaceKHR surface, VkSurfaceFormatKHR surface_format, VkSwapchainKHR *swapchain);

// frame
void		vk_begin_frame( void );
void		vk_end_frame( void );
void		vk_present_frame( void );
void		vk_create_framebuffers( void );
void		vk_destroy_framebuffers( void );
void		vk_create_sync_primitives( void );
void		vk_destroy_sync_primitives( void );

// Waits for the frame generation presents, then for the device (vk_fsr.cpp).
void		vk_device_wait_idle( void );

// FSR upscaling on the raster path (vk_fsr_raster.cpp)
qboolean	vk_fsr_raster_forced( void );
qboolean	vk_fbo_wanted( void );			// r_fbo, FSR raster or RTX (vk_init.cpp)
void		vk_fsr_raster_init( void );
uint32_t	vk_scene_width( void );
uint32_t	vk_scene_height( void );
uint32_t	vk_dglow_width( void );
uint32_t	vk_dglow_height( void );
void		vk_fsr_raster_begin_frame( void );
void		vk_fsr_raster_begin_view( void );
qboolean	vk_fsr_raster_primary_view( void );
void		vk_fsr_raster_end_primary_view( void );
void		vk_fsr_raster_jitter_projection( float *proj );
void		vk_fsr_raster_unjittered_projection( float *proj );
void		vk_fsr_raster_copy_opaque( void );
void		vk_fsr_raster_set_glow_pending( void );
qboolean	vk_fsr_raster_split_pending( void );
void		vk_fsr_raster_after_world_view( void );
void		vk_dglow_blend( void );

// GPU frame timing with timestamp queries (vk_perf.cpp), shown by com_perflog.
typedef enum {
	VKP_TS_START,		// first trace command buffer (RTX only)
	VKP_TS_MAIN_TOP,	// start of the main command buffer
	VKP_TS_MAIN_COLOR,	// the main command buffer has the swapchain image
	VKP_TS_ACCEL_END,	// end of the TLAS build (RTX only)
	VKP_TS_RT_END,		// end of the post command buffer (RTX only)
	VKP_TS_MAIN_END,	// end of the main command buffer
	VKP_TS_COUNT
} vkGpuStamp_t;

void		vk_gpu_timer_create( void );
void		vk_gpu_timer_destroy( void );
void		vk_gpu_timer_begin_frame( int index, qboolean fenceWaited );
void		vk_gpu_timer_write( VkCommandBuffer cmd, int stamp, VkPipelineStageFlagBits stage );
void		vk_release_geometry_buffers( void );
void		vk_release_indirect_buffers( void );
void		vk_wait_idle( void );
void		vk_queue_wait_idle( void );
void		vk_release_resources( void );
void		vk_read_pixels( byte *buffer, uint32_t width, uint32_t height );

// vbo
void		vk_release_world_vbo( void );
void		vk_release_model_vbo( void );
qboolean	vk_alloc_vbo( const char *name, const byte *vbo_data, int vbo_size );
void		VBO_PrepareQueues( void );
void		VBO_RenderIBOItems( void );
void		VBO_ClearQueue( void );

int			get_mdv_stride( void );
int			get_mdxm_stride( void );

// shader
void		vk_create_shader_modules( void );
void		vk_destroy_shader_modules( void );

// command
VkCommandBuffer vk_begin_command_buffer_at( const char *file, int line, const char *func );
// The wait log of the render thread names the caller.
#define vk_begin_command_buffer()	vk_begin_command_buffer_at( __FILE__, __LINE__, __FUNCTION__ )
void		vk_end_command_buffer( VkCommandBuffer command_buffer, const char *location );
void		vk_create_command_pool( void );
void		vk_create_command_buffer( void );
void vk_record_image_layout_transition( VkCommandBuffer cmdBuf, VkImage image, 
	VkImageAspectFlags image_aspect_flags, 
	VkImageLayout old_layout, VkImageLayout new_layout, uint32_t src_stage_override, uint32_t dst_stage_override );

// memory
uint32_t	vk_find_memory_type( uint32_t memory_type_bits, VkMemoryPropertyFlags properties );
uint32_t	vk_find_memory_type_lazy( uint32_t memory_type_bits, VkMemoryPropertyFlags properties, VkMemoryPropertyFlags *outprops );

// attachment
void		vk_create_attachments( void );
void		vk_destroy_attachments( void );
void		vk_update_attachment_descriptors( void );
void		vk_clear_color_attachments( const vec4_t color );
void		vk_clear_depthstencil_attachments( qboolean clear_stencil );

// shade geometry
void		vk_set_2d( void );
void		vk_set_depthrange( const Vk_Depth_Range depthRange );
void		vk_update_mvp( const float *m );
void		vk_get_mvp_transform( float *out );

void		vk_create_render_passes( void );
void		vk_destroy_render_passes( void );
void		vk_select_texture( const int index );
uint32_t	vk_tess_index( uint32_t numIndexes, const void *src );
#ifdef USE_VBO
void		vk_draw_indexed( uint32_t indexCount, uint32_t firstIndex );
#endif
void		vk_bind_index_buffer( VkBuffer buffer, uint32_t offset, VkIndexType type = VK_INDEX_TYPE_UINT32 );
void		vk_bind_index( void );
void		vk_bind_index_ext( const int numIndexes, const uint32_t *indexes );
void		vk_bind_pipeline( uint32_t pipeline );
void		vk_draw_geometry( Vk_Depth_Range depth_range, qboolean indexed );
void		vk_draw_dot( uint32_t storage_offset );
void		vk_bind_geometry( uint32_t flags );
void		vk_bind_lighting( int stage, int bundle );
void		vk_reset_descriptor( int index);
void		vk_update_uniform_descriptor( VkDescriptorSet descriptor, VkBuffer buffer );
void		vk_create_storage_buffer( vk_storage_buffer_t *out, uint32_t size, const char *name );
void		vk_update_descriptor_offset( int index, uint32_t offset );
void		vk_bind_descriptor_sets( void );
void		vk_init_descriptors( void );
void		vk_create_vertex_buffer( VkDeviceSize size );
void		vk_create_indirect_buffer( VkDeviceSize size );
VkBuffer	vk_get_vertex_buffer( void );
void		vk_update_descriptor( int tmu, VkDescriptorSet curDesSet );
uint32_t	vk_find_pipeline_ext( uint32_t base, const Vk_Pipeline_Def *def, qboolean use );
VkPipeline	vk_gen_pipeline( uint32_t index );
VkPipeline	vk_get_shadow_volume_adjacency_pipeline( int cullIndex, qboolean mirror );
#ifdef _DEBUG
VkPipeline	vk_get_shadow_volume_debug_pipeline( int cullIndex );	// parity map, r_g2_shadowdebug 2
#endif
void		vk_end_render_pass( void );
// clearValues defaults to qtrue for the normal top-of-frame case; pass qfalse to
// resume the pass after a mid-frame detour (e.g. the gbuffer extraction pass) without
// discarding content already drawn into it (portal/mirror sub-views, in particular).
void		vk_begin_main_render_pass( qboolean clearValues = qtrue );
#ifdef VK_CUBEMAP
void		vk_begin_cubemap_render_pass( int face );
void		vk_end_cubemap_render_pass( void );
void		vk_resume_render_pass( renderPass_t pass );
#endif
void		vk_get_pipeline_def( uint32_t pipeline, Vk_Pipeline_Def *def );
uint32_t	vk_append_uniform( const void *uniform, size_t size, uint32_t min_offset );

// image process
void		R_SetColorMappings( void );
void		R_LightScaleTexture( byte *in, int inwidth, int inheight, qboolean only_gamma );
void		ResampleTexture( unsigned *in, int inwidth, int inheight, unsigned *out, int outwidth, int outheight );
void		R_BlendOverTexture( unsigned char *data, const uint32_t pixelCount, const uint32_t l );
void		R_MipMap( byte *out, byte *in, int width, int height );
void		R_MipMap2( unsigned* const out, unsigned* const in, int inWidth, int inHeight );

// image
void		vk_texture_mode( const char *string, const qboolean init );
void		vk_destroy_samplers( void );
VkSampler	vk_find_sampler( const Vk_Sampler_Def *def );
VkDescriptorSet	vk_get_nearest_descriptor( const struct image_s *image, VkDescriptorSet set, VkSampler *cachedSampler );
void		vk_delete_textures( void );
#if 0
void		vk_record_buffer_memory_barrier( VkCommandBuffer cb, VkBuffer buffer, 
	VkDeviceSize size, VkDeviceSize offset, VkPipelineStageFlags src_stages, VkPipelineStageFlags dst_stages, 
	VkAccessFlags src_access, VkAccessFlags dst_access );
#endif
// post-processing
void		vk_begin_post_blend_render_pass( VkRenderPass renderpass, qboolean clearValues );

// bloom
void		vk_begin_bloom_extract_render_pass( void );
void		vk_begin_bloom_blur_render_pass( uint32_t index );
qboolean	vk_bloom( void );

// refraction
void		vk_refraction_extract( void );
void		vk_begin_post_refraction_extract_render_pass( void );

// dynamic glow
void		vk_begin_dglow_extract_render_pass( void );
void		vk_begin_dglow_blur_render_pass( uint32_t index );
qboolean	vk_begin_dglow_blur( void );

// depth+normal G-buffer extraction pass (r_depthPrepass)
void		vk_begin_gbuffer_extract_render_pass( void );
void		vk_render_ssao( const void *viewParms );
void		vk_apply_ssao( void );

// info
const char	*vk_format_string( VkFormat format );
const char	*vk_result_string( VkResult code );
const char	*vk_shadertype_string( Vk_Shader_Type code );
const char	*renderer_name( const VkPhysicalDeviceProperties *props );
void		vk_get_vulkan_properties( VkPhysicalDeviceProperties *props );
void		vk_info_f( void );
void		GfxInfo_f( void );

// debug
void		vk_set_object_name( uint64_t obj, const char *objName, VkDebugReportObjectTypeEXT objType );
#define		VK_SET_OBJECT_NAME( obj, objName, objType) vk_set_object_name( (uint64_t)( obj ), ( objName ), ( objType ) );

// A negative VkResult is an error: log it (Debug builds) and stop with ERR_FATAL.
// A call whose error is an expected, handled case must not go through VK_CHECK.
#define VK_CHECK( function_call ) do { \
	const VkResult vk_check_result = ( function_call ); \
	if ( vk_check_result < 0 ) { \
		vk_debug( "Vulkan: error %s returned by %s \n", vk_result_string( vk_check_result ), #function_call ); \
		ri.Error( ERR_FATAL, "Vulkan: %s returned by %s", vk_result_string( vk_check_result ), #function_call ); \
	} \
} while ( 0 )

void		vk_debug( const char *msg, ... );
void		R_DebugGraphics( void );

#ifdef USE_VK_VALIDATION
	void	vk_create_debug_callback( void );

#ifdef USE_DEBUG_UTILS
	void	vk_create_debug_utils( VkDebugUtilsMessengerCreateInfoEXT &desc );
#endif
#endif

#ifdef USE_VK_OBJECT_TRACKER
	void		vk_dump_tracked_objects( void );

	void		vk_create_tracked_buffer( VkDevice device, const VkBufferCreateInfo* createInfo, VkBuffer* outBuffer, const char* debugName, const char* file, int line, const char* function );
	void		vk_destroy_tracked_buffer( VkDevice device, VkBuffer buffer );

	VkResult	vk_allocate_tracked_memory( VkDevice device, const VkMemoryAllocateInfo* allocInfo, VkDeviceMemory* outMemory, const char* debugName, const char* file, int line, const char* function );
	void		vk_allocate_tracked_memory_checked( VkDevice device, const VkMemoryAllocateInfo* allocInfo, VkDeviceMemory* outMemory, const char* debugName, const char* file, int line, const char* function );
	void		vk_free_tracked_memory( VkDevice device, VkDeviceMemory memory );
	
	#define VK_CREATE_BUFFER( device, info, outBuffer, name )				vk_create_tracked_buffer( device, info, outBuffer, name, __FILE__, __LINE__, __func__ )
	#define	VK_DESTROY_BUFFER( device, buffer )								vk_destroy_tracked_buffer( device, buffer )

	#define	VK_ALLOCATE_MEMORY( device, info, outMemory, name )				vk_allocate_tracked_memory( device, info, outMemory, name, __FILE__, __LINE__, __func__ )
	#define	VK_ALLOCATE_MEMORY_CHECK( device, info, outMemory, name )		vk_allocate_tracked_memory_checked( device, info, outMemory, name, __FILE__, __LINE__, __func__ )

	#define	VK_FREE_MEMORY( device, memory )								vk_free_tracked_memory( device, memory )
#else
	#define VK_CREATE_BUFFER(device, info, outBuffer, name)				VK_CHECK( qvkCreateBuffer( device, info, NULL, outBuffer ) )
	#define VK_DESTROY_BUFFER(device, buffer)							qvkDestroyBuffer( device, buffer, NULL )
	#define VK_ALLOCATE_MEMORY(device, info, outMemory, name)			qvkAllocateMemory( device, info, NULL, outMemory )
	#define VK_ALLOCATE_MEMORY_CHECK(device, info, outMemory, name)		VK_CHECK( qvkAllocateMemory( device, info, NULL, outMemory ) )
	#define VK_FREE_MEMORY(device, memory)								qvkFreeMemory( device, memory, NULL )
#endif // USE_VK_OBJECT_TRACKER
#ifdef USE_RTX
VkResult	vkpt_final_blit_filtered(VkCommandBuffer cmd_buf);
void		vk_rtx_create_final_blit_pipeline( void );
#endif
