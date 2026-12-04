/// shaderpack_uniform_mat(name, matrix)
/// @arg name
/// @arg matrix
/// @desc Sets a mat4 uniform. Packs that declare a mat3 get it through a mat4 named "_u_<name>".

function shaderpack_uniform_mat(name, mat)
{
	var u = shader_get_uniform(shaderpack_cur, name);
	if (u > -1)
		shader_submit_float_array(u, mat)
	
	u = shader_get_uniform(shaderpack_cur, "_u_" + name)
	if (u > -1)
		shader_submit_float_array(u, mat)
}
