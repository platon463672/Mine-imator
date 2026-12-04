/// shaderpack_bind(sampler, surface, [linear])
/// @arg sampler
/// @arg surface
/// @arg [linear]
/// @desc Binds a surface to a sampler of the current shader pack program (if it exists).

function shaderpack_bind(name, surf, linear = true)
{
	var s = shader_get_sampler_index(shaderpack_cur, name);
	if (s < 0)
		return 0
	
	if (surface_exists(surf))
		texture_set_stage(s, surface_get_texture(surf))
	else
		texture_set_stage(s, 0)
	
	gpu_set_texfilter_ext(s, linear)
	gpu_set_texrepeat_ext(s, false)
}
