/// shaderpack_uniform_vec2(name, x, y)
/// @arg name
/// @arg x
/// @arg y

function shaderpack_uniform_vec2(name, xx, yy)
{
	var u = shader_get_uniform(shaderpack_cur, name);
	if (u > -1)
		shader_submit_vec2(u, xx, yy)
}
