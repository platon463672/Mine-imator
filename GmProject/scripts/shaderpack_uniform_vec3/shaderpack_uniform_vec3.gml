/// shaderpack_uniform_vec3(name, x, y, z)
/// @arg name
/// @arg x
/// @arg y
/// @arg z

function shaderpack_uniform_vec3(name, xx, yy, zz)
{
	var u = shader_get_uniform(shaderpack_cur, name);
	if (u > -1)
		shader_submit_vec3(u, xx, yy, zz)
}
