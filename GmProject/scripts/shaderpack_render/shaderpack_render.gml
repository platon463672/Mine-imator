/// shaderpack_render(scenesurf)
/// @arg scenesurf
/// @desc Runs the shader pack's deferred, composite and final programs on the lit HDR scene.
///       The result is written back into scenesurf, which is returned.

function shaderpack_render(scenesurf)
{
	if (!shaderpack_active || shaderpack_pass_count = 0)
		return scenesurf
	
	var w, h;
	w = render_width
	h = render_height
	
	// Buffers (full float HDR)
	for (var b = 0; b < shaderpack_buf_count; b++)
	{
		shaderpack_buf_main[b] = surface_require(shaderpack_buf_main[b], w, h, false, true)
		shaderpack_buf_alt[b] = surface_require(shaderpack_buf_alt[b], w, h, false, true)
		
		surface_set_target(shaderpack_buf_main[b])
		{
			draw_clear_alpha(c_black, 0)
		}
		surface_reset_target()
	}
	
	shaderpack_depth_surf = surface_require(shaderpack_depth_surf, w, h, false, true)
	shaderpack_dummy_surf = surface_require(shaderpack_dummy_surf, 4, 4, false, true)
	
	surface_set_target(shaderpack_dummy_surf)
	{
		draw_clear_alpha(c_white, 1)
	}
	surface_reset_target()
	
	gpu_set_blendmode_ext(bm_one, bm_zero)
	
	// colortex0 = scene in gamma space
	surface_set_target(shaderpack_buf_main[0])
	{
		draw_clear_alpha(c_black, 0)
		shader_set(shaderpack_shader_encode)
		draw_surface_exists(scenesurf, 0, 0)
		shader_reset()
	}
	surface_reset_target()
	
	// depthtex0 = OpenGL style depth
	if (surface_exists(render_surface_depth))
	{
		surface_set_target(shaderpack_depth_surf)
		{
			draw_clear_alpha(c_white, 1)
			shader_set(shaderpack_shader_depth)
			shaderpack_cur = shaderpack_shader_depth
			shaderpack_uniform_f("uDepthNear", depth_near)
			shaderpack_uniform_f("uDepthFar", depth_far)
			shaderpack_uniform_f("uNear", cam_near)
			shaderpack_uniform_f("uFar", cam_far_prev)
			draw_surface_exists(render_surface_depth, 0, 0)
			shader_reset()
		}
		surface_reset_target()
	}
	else
	{
		surface_set_target(shaderpack_depth_surf)
		{
			draw_clear_alpha(c_white, 1)
		}
		surface_reset_target()
	}
	
	var finaldone = false;
	
	for (var p = 0; p < shaderpack_pass_count; p++)
	{
		var sh, stage, bufs, nb, written;
		sh = shaderpack_pass_shader[p]
		stage = shaderpack_pass_stage[p]
		bufs = shaderpack_pass_buffers[p]
		nb = 0
		written = []
		
		if (stage = 2)
		{
			// Final: straight into the scene surface
			surface_set_target(scenesurf)
			{
				draw_clear_alpha(c_black, 0)
				shader_set(sh)
				shaderpack_cur = sh
				shaderpack_set_uniforms(p)
				draw_surface_exists(shaderpack_buf_main[0], 0, 0)
				shader_reset()
			}
			surface_reset_target()
			finaldone = true
			continue
		}
		
		// Targets: colortex buffers named in DRAWBUFFERS, written to the alternate surface (ping-pong)
		nb = min(4, string_length(bufs))
		for (var k = 0; k < nb; k++)
		{
			var tb = real(string_char_at(bufs, k + 1));
			written[k] = tb
			shaderpack_buf_alt[tb] = surface_require(shaderpack_buf_alt[tb], w, h, false, true)
			surface_set_target_ext(k, shaderpack_buf_alt[tb])
		}
		
		draw_clear_alpha(c_black, 0)
		shader_set(sh)
		shaderpack_cur = sh
		shaderpack_set_uniforms(p)
		draw_surface_exists(shaderpack_buf_main[0], 0, 0)
		shader_reset()
		surface_reset_target()
		
		// Written buffers become the new "current" contents
		for (var k = 0; k < nb; k++)
		{
			var tb = written[k];
			var tmp = shaderpack_buf_main[tb];
			shaderpack_buf_main[tb] = shaderpack_buf_alt[tb]
			shaderpack_buf_alt[tb] = tmp
		}
	}
	
	// No final program: show colortex0 as is
	if (!finaldone)
	{
		surface_set_target(scenesurf)
		{
			draw_clear_alpha(c_black, 0)
			draw_surface_exists(shaderpack_buf_main[0], 0, 0)
		}
		surface_reset_target()
	}
	
	gpu_set_blendmode(bm_normal)
	shaderpack_frame++
	
	return scenesurf
}
