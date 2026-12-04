/// shaderpack_add_pass(name, stage)
/// @arg name
/// @arg stage 0 = deferred, 1 = composite, 2 = final
/// @desc Compiles a program of the pack if its file exists, returns whether it was added.

function shaderpack_add_pass(name, stage)
{
	if (!shaderpack_program_exists(shaderpack_dir, name))
		return false
	
	if (shaderpack_pass_count >= 48)
		return false
	
	var sh = shaderpack_load_program(shaderpack_dir, name);
	if (sh < 0)
	{
		shaderpack_error += shaderpack_get_error() + "\n"
		log("Shader pack", shaderpack_get_error())
		return false
	}
	
	var i = shaderpack_pass_count;
	shaderpack_pass_shader[i] = sh
	shaderpack_pass_stage[i] = stage
	shaderpack_pass_name[i] = name
	shaderpack_pass_buffers[i] = shaderpack_get_draw_buffers(sh)
	shaderpack_pass_count++
	
	// Track how many colortex buffers are needed
	var bufs = shaderpack_pass_buffers[i];
	for (var c = 1; c <= string_length(bufs); c++)
		shaderpack_buf_count = max(shaderpack_buf_count, real(string_char_at(bufs, c)) + 1)
	
	for (var b = 0; b < 8; b++)
		if (shader_get_sampler_index(sh, "colortex" + string(b)) > -1)
			shaderpack_buf_count = max(shaderpack_buf_count, b + 1)
	
	return true
}
