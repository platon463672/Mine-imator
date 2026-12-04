/// shaderpack_uniform_f(name, value)
/// @arg name
/// @arg value
/// @desc Sets a float uniform on the current shader pack program (if it exists).

function shaderpack_uniform_f(name, val)
{
	var u = shader_get_uniform(shaderpack_cur, name);
	if (u > -1)
		shader_submit_float(u, val)
}
