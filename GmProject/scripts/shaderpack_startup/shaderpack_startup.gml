/// shaderpack_startup()
/// @desc Declares the global state of the shader pack renderer.

function shaderpack_startup()
{
	globalvar shaderpack_active, shaderpack_name, shaderpack_path, shaderpack_dir, shaderpack_error,
			  shaderpack_pass_count, shaderpack_pass_shader, shaderpack_pass_stage, shaderpack_pass_name, shaderpack_pass_buffers,
			  shaderpack_buf_count, shaderpack_buf_main, shaderpack_buf_alt, shaderpack_depth_surf, shaderpack_dummy_surf,
			  shaderpack_shader_encode, shaderpack_shader_depth, shaderpack_cur, shaderpack_frame,
			  shaderpack_prev_mv, shaderpack_prev_proj, shaderpack_prev_cam;
	
	shaderpack_active = false
	shaderpack_name = ""
	shaderpack_path = ""
	shaderpack_dir = ""
	shaderpack_error = ""
	
	shaderpack_pass_count = 0
	shaderpack_pass_shader = array_create(48, -1)
	shaderpack_pass_stage = array_create(48, 0)
	shaderpack_pass_name = array_create(48, "")
	shaderpack_pass_buffers = array_create(48, "0")
	
	shaderpack_buf_count = 0
	shaderpack_buf_main = array_create(8, null)
	shaderpack_buf_alt = array_create(8, null)
	shaderpack_depth_surf = null
	shaderpack_dummy_surf = null
	
	shaderpack_shader_encode = -1
	shaderpack_shader_depth = -1
	shaderpack_cur = -1
	shaderpack_frame = 0
	shaderpack_prev_mv = null
	shaderpack_prev_proj = null
	shaderpack_prev_cam = null
}
