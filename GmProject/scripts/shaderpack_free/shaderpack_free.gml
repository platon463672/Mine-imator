/// shaderpack_free()
/// @desc Unloads the current shader pack and frees its shaders and surfaces.

function shaderpack_free()
{
	for (var i = 0; i < shaderpack_pass_count; i++)
	{
		if (shaderpack_pass_shader[i] > -1)
		{
			shaderpack_forget_program(shaderpack_pass_shader[i])
			shader_free_dynamic(shaderpack_pass_shader[i])
		}
		shaderpack_pass_shader[i] = -1
	}
	
	for (var b = 0; b < 8; b++)
	{
		if (shaderpack_buf_main[b] != null && surface_exists(shaderpack_buf_main[b]))
			surface_free(shaderpack_buf_main[b])
		if (shaderpack_buf_alt[b] != null && surface_exists(shaderpack_buf_alt[b]))
			surface_free(shaderpack_buf_alt[b])
		shaderpack_buf_main[b] = null
		shaderpack_buf_alt[b] = null
	}
	
	if (shaderpack_depth_surf != null && surface_exists(shaderpack_depth_surf))
		surface_free(shaderpack_depth_surf)
	shaderpack_depth_surf = null
	
	if (shaderpack_dummy_surf != null && surface_exists(shaderpack_dummy_surf))
		surface_free(shaderpack_dummy_surf)
	shaderpack_dummy_surf = null
	
	if (shaderpack_shader_encode > -1)
		shader_free_dynamic(shaderpack_shader_encode)
	if (shaderpack_shader_depth > -1)
		shader_free_dynamic(shaderpack_shader_depth)
	shaderpack_shader_encode = -1
	shaderpack_shader_depth = -1
	
	shaderpack_pass_count = 0
	shaderpack_buf_count = 0
	shaderpack_active = false
	shaderpack_name = ""
	shaderpack_prev_mv = null
	shaderpack_prev_proj = null
	shaderpack_prev_cam = null
	shaderpack_frame = 0
}
