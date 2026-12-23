/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * The methods that the front ends of both Direct3D 8 and 9 follow. Define the macros that are needed before including; the others are empty, and
 * all of them are undefined at the end. INTERFACE is without the number of the version.
 *
 * D3D_CALL(INTERFACE, METHOD, handler)            a method, and the member function that follows it. If the arguments of a method depend on the version,
 *                                                 the front end of the version has a handler of that name, which hides the one of D3DFrontendBase.
 * D3D_RESOURCE_CALL(INTERFACE, METHOD, describer) a method that creates a resource, and the function of D3DResourceDescriber that describes it.
 * D3D_STATE_CALL(INTERFACE, METHOD, handler)      like D3D_CALL, for a method that sets the state of the device.
 */
#ifndef D3D_CALL
    #define D3D_CALL(INTERFACE, METHOD, handler)
#endif

#ifndef D3D_RESOURCE_CALL
    #define D3D_RESOURCE_CALL(INTERFACE, METHOD, describer)
#endif

#ifndef D3D_STATE_CALL
    #define D3D_STATE_CALL(INTERFACE, METHOD, handler)
#endif

D3D_CALL(IDIRECT3D,             CREATEDEVICE,           handle_create_device)
D3D_CALL(IDIRECT3DCUBETEXTURE,  GETCUBEMAPSURFACE,      handle_get_cube_map_surface)
D3D_CALL(IDIRECT3DCUBETEXTURE,  UNLOCKRECT,             handle_unlock_cube_texture)
D3D_CALL(IDIRECT3DDEVICE,       CLEAR,                  handle_clear)
D3D_CALL(IDIRECT3DDEVICE,       CREATEPIXELSHADER,      handle_create_pixel_shader)
D3D_CALL(IDIRECT3DDEVICE,       CREATEVERTEXSHADER,     handle_create_vertex_shader)
D3D_CALL(IDIRECT3DDEVICE,       DRAWINDEXEDPRIMITIVE,   handle_draw_indexed_primitive)
D3D_CALL(IDIRECT3DDEVICE,       DRAWINDEXEDPRIMITIVEUP, handle_draw_indexed_primitive_up)
D3D_CALL(IDIRECT3DDEVICE,       DRAWPRIMITIVE,          handle_draw_primitive)
D3D_CALL(IDIRECT3DDEVICE,       DRAWPRIMITIVEUP,        handle_draw_primitive_up)
D3D_CALL(IDIRECT3DDEVICE,       GETBACKBUFFER,          handle_get_back_buffer)
D3D_CALL(IDIRECT3DDEVICE,       GETDEPTHSTENCILSURFACE, handle_get_depth_stencil_surface)
D3D_CALL(IDIRECT3DDEVICE,       GETRENDERTARGET,        handle_get_render_target)
D3D_CALL(IDIRECT3DDEVICE,       PRESENT,                handle_present)
D3D_CALL(IDIRECT3DDEVICE,       RESET,                  handle_reset)
D3D_CALL(IDIRECT3DDEVICE,       UPDATETEXTURE,          handle_update_texture)
D3D_CALL(IDIRECT3DINDEXBUFFER,  LOCK,                   handle_lock)
D3D_CALL(IDIRECT3DINDEXBUFFER,  UNLOCK,                 handle_unlock_buffer)
D3D_CALL(IDIRECT3DSURFACE,      UNLOCKRECT,             handle_unlock_surface)
D3D_CALL(IDIRECT3DTEXTURE,      GETSURFACELEVEL,        handle_get_surface_level)
D3D_CALL(IDIRECT3DTEXTURE,      UNLOCKRECT,             handle_unlock_texture)
D3D_CALL(IDIRECT3DVERTEXBUFFER, LOCK,                   handle_lock)
D3D_CALL(IDIRECT3DVERTEXBUFFER, UNLOCK,                 handle_unlock_buffer)

D3D_RESOURCE_CALL(IDIRECT3DDEVICE, CREATECUBETEXTURE,         describe_cube_texture)
D3D_RESOURCE_CALL(IDIRECT3DDEVICE, CREATEDEPTHSTENCILSURFACE, describe_depth_stencil_surface)
D3D_RESOURCE_CALL(IDIRECT3DDEVICE, CREATEINDEXBUFFER,         describe_index_buffer)
D3D_RESOURCE_CALL(IDIRECT3DDEVICE, CREATERENDERTARGET,        describe_render_target)
D3D_RESOURCE_CALL(IDIRECT3DDEVICE, CREATETEXTURE,             describe_texture)
D3D_RESOURCE_CALL(IDIRECT3DDEVICE, CREATEVERTEXBUFFER,        describe_vertex_buffer)
D3D_RESOURCE_CALL(IDIRECT3DDEVICE, CREATEVOLUMETEXTURE,       describe_volume_texture)

D3D_STATE_CALL(IDIRECT3DDEVICE, LIGHTENABLE,          handle_light_enable)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETINDICES,           handle_set_indices)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETLIGHT,             handle_set_light)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETPIXELSHADER,       handle_set_pixel_shader)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETRENDERSTATE,       handle_set_render_state)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETRENDERTARGET,      handle_set_render_target)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETSTREAMSOURCE,      handle_set_stream_source)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETTEXTURE,           handle_set_texture)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETTEXTURESTAGESTATE, handle_set_texture_stage_state)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETTRANSFORM,         handle_set_transform)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETVERTEXSHADER,      handle_set_vertex_shader)
D3D_STATE_CALL(IDIRECT3DDEVICE, SETVIEWPORT,          handle_set_viewport)

#undef D3D_STATE_CALL
#undef D3D_RESOURCE_CALL
#undef D3D_CALL
