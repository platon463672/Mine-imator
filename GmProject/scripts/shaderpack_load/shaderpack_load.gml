/// shaderpack_load(path)
/// @arg path Folder or .zip file of a Minecraft shader pack.
/// @desc Loads the deferred, composite and final programs of a shader pack. Returns whether anything could be loaded.

function shaderpack_load(path)
{
	shaderpack_free()
	shaderpack_error = ""
	shaderpack_path = path
	
	if (!is_cpp())
	{
		shaderpack_error = "Shader packs require the C++ build of Mine-imator."
		return false
	}
	
	var dir, name;
	dir = path
	name = filename_new_ext(filename_name(path), "")
	
	// Zip: extract to its own folder so other imports don't clear it
	if (string_lower(filename_ext(path)) = ".zip")
	{
		dir = file_directory + "shaderpacks/" + filename_get_valid(name) + "/"
		unzip(path, dir)
	}
	
	shaderpack_dir = shaderpack_find_shaders_dir(dir)
	if (shaderpack_dir = "")
	{
		shaderpack_error = "No 'shaders' folder found in " + path
		return false
	}
	
	shaderpack_name = name
	
	// Internal helper shaders
	var vs = "attribute vec3 in_Position;\nattribute vec4 in_Colour;\nattribute vec2 in_TextureCoord;\nvarying vec2 vTexCoord;\n" +
			 "void main()\n{\n\tvTexCoord = in_TextureCoord;\n\tgl_Position = gm_Matrices[MATRIX_WORLD_VIEW_PROJECTION] * vec4(in_Position, 1.0);\n}\n";
	
	// Linear scene -> gamma space, which is what packs expect in colortex0 (vanilla output is sRGB encoded)
	var fsencode = "varying vec2 vTexCoord;\n" +
				   "void main()\n{\n" +
				   "\tvec4 c = texture2D(gm_BaseTexture, vTexCoord);\n" +
				   "\tgl_FragColor = vec4(pow(max(c.rgb, vec3(0.0)), vec3(1.0 / 2.2)), c.a);\n}\n";
	
	// Mine-imator packed linear depth -> OpenGL style non-linear depth buffer value
	var fsdepth = "varying vec2 vTexCoord;\n" +
				  "uniform float uDepthNear;\nuniform float uDepthFar;\nuniform float uNear;\nuniform float uFar;\n" +
				  "float unpackValue(vec4 c)\n{\n\treturn c.r + c.g / 255.0 + c.b / (255.0 * 255.0);\n}\n" +
				  "void main()\n{\n" +
				  "\tvec4 p = texture2D(gm_BaseTexture, vTexCoord);\n" +
				  "\tfloat d = 1.0;\n" +
				  "\tif (p.a >= 1.0)\n\t{\n" +
				  "\t\tfloat z = unpackValue(p) * (uDepthFar - uDepthNear) + uDepthNear;\n" +
				  "\t\tfloat zndc = (uFar + uNear) / (uFar - uNear) - (2.0 * uFar * uNear) / ((uFar - uNear) * z);\n" +
				  "\t\td = clamp(zndc * 0.5 + 0.5, 0.0, 1.0);\n" +
				  "\t}\n" +
				  "\tgl_FragColor = vec4(d, d, d, 1.0);\n}\n";
	
	shaderpack_shader_encode = shader_create_from_code("shaderpack_encode", vs, fsencode)
	shaderpack_shader_depth = shader_create_from_code("shaderpack_depth", vs, fsdepth)
	
	if (shaderpack_shader_encode < 0 || shaderpack_shader_depth < 0)
	{
		shaderpack_error = "Could not create helper shaders"
		shaderpack_free()
		return false
	}
	
	// Deferred -> composite -> final, same order as OptiFine/Iris
	shaderpack_add_pass("deferred", 0)
	for (var i = 1; i <= 15; i++)
		shaderpack_add_pass("deferred" + string(i), 0)
	
	shaderpack_add_pass("composite", 1)
	for (var i = 1; i <= 15; i++)
		shaderpack_add_pass("composite" + string(i), 1)
	
	shaderpack_add_pass("final", 2)
	
	if (shaderpack_pass_count = 0)
	{
		if (shaderpack_error = "")
			shaderpack_error = "The pack has no deferred, composite or final programs"
		var err = shaderpack_error;
		shaderpack_free()
		shaderpack_error = err
		return false
	}
	
	shaderpack_buf_count = max(1, min(8, shaderpack_buf_count))
	shaderpack_active = true
	shaderpack_frame = 0
	
	log("Shader pack loaded", shaderpack_name, string(shaderpack_pass_count) + " programs")
	return true
}
