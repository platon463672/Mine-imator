/// shaderpack_uniform_i(name, value)
/// @arg name
/// @arg value

function shaderpack_uniform_i(name, val)
{
	var u = shader_get_uniform(shaderpack_cur, name);
	if (u > -1)
		shader_submit_int(u, val)
}
