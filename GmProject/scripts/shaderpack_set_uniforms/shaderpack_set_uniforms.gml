/// shaderpack_set_uniforms(pass)
/// @arg pass
/// @desc Binds buffers and sets the OptiFine/Iris uniforms for a program. The program must already be set with shader_set().
/// World space follows Minecraft: X east, Y up, Z south. Mine-imator is Z-up so everything is converted.

function shaderpack_set_uniforms(pass)
{
	var w, h, near, far, fov, aspect, time, sunangle, sundir, sunmc, sunview, moonview, upview, campos, cammc;
	w = render_width
	h = render_height
	near = cam_near
	far = cam_far_prev
	fov = cam_fov
	aspect = w / h
	time = app.timeline_marker / app.project_tempo
	
	// Matrices
	var mT, mSz, mv, mvinv, proj, projinv, a, b, c, d;
	mT = [1, 0, 0, 0,   0, 0, 1, 0,   0, -1, 0, 0,   0, 0, 0, 1]  // Minecraft world -> Mine-imator world
	mSz = [1, 0, 0, 0,   0, 1, 0, 0,   0, 0, -1, 0,   0, 0, 0, 1] // Mine-imator view (z forward) -> OpenGL view (-z forward)
	
	mv = matrix_multiply(matrix_multiply(mT, view_matrix), mSz)
	mvinv = matrix_inverse(mv)
	
	// OpenGL perspective. Y is negated because the pack's texcoord has V pointing down like all Mine-imator surfaces.
	b = cos(degtorad(fov) / 2) / sin(degtorad(fov) / 2)
	a = b / aspect
	c = -(far + near) / (far - near)
	d = -2 * far * near / (far - near)
	proj = [a, 0, 0, 0,   0, -b, 0, 0,   0, 0, c, -1,   0, 0, d, 0]
	projinv = matrix_inverse(proj)
	
	if (shaderpack_prev_mv = null)
	{
		shaderpack_prev_mv = mv
		shaderpack_prev_proj = proj
	}
	
	// Camera in Minecraft coordinates
	cammc = [cam_from[X], cam_from[Z], -cam_from[Y]]
	if (shaderpack_prev_cam = null)
		shaderpack_prev_cam = cammc
	
	// Sun (Mine-imator gives the direction towards the sun in world space)
	sundir = background_sun_direction
	sunmc = [sundir[X], sundir[Z], -sundir[Y]]
	
	// Direction -> view space (rotation part only)
	var sx, sy, sz;
	sx = sundir[X] * view_matrix[0] + sundir[Y] * view_matrix[4] + sundir[Z] * view_matrix[8]
	sy = sundir[X] * view_matrix[1] + sundir[Y] * view_matrix[5] + sundir[Z] * view_matrix[9]
	sz = -(sundir[X] * view_matrix[2] + sundir[Y] * view_matrix[6] + sundir[Z] * view_matrix[10])
	sunview = [sx * 100, sy * 100, sz * 100]
	moonview = [-sx * 100, -sy * 100, -sz * 100]
	upview = [view_matrix[1] * 100, view_matrix[5] * 100, -view_matrix[9] * 100]
	
	// Time of day: 0 = sunrise, 0.25 = noon, 0.5 = sunset, 0.75 = midnight
	sunangle = frac(0.25 + background_sky_time / 360)
	if (sunangle < 0)
		sunangle += 1
	
	// Samplers
	var bufnames = ["colortex0", "colortex1", "colortex2", "colortex3", "colortex4", "colortex5", "colortex6", "colortex7"];
	for (var i = 0; i < 8; i++)
		if (shaderpack_buf_main[i] != null)
			shaderpack_bind(bufnames[i], shaderpack_buf_main[i])
	
	// Legacy sampler names
	shaderpack_bind("gcolor", shaderpack_buf_main[0])
	shaderpack_bind("gdepth", shaderpack_buf_main[1])
	shaderpack_bind("gnormal", shaderpack_buf_main[2])
	shaderpack_bind("composite", shaderpack_buf_main[3])
	shaderpack_bind("gaux1", shaderpack_buf_main[4])
	shaderpack_bind("gaux2", shaderpack_buf_main[5])
	shaderpack_bind("gaux3", shaderpack_buf_main[6])
	shaderpack_bind("gaux4", shaderpack_buf_main[7])
	
	shaderpack_bind("depthtex0", shaderpack_depth_surf, false)
	shaderpack_bind("depthtex1", shaderpack_depth_surf, false)
	shaderpack_bind("depthtex2", shaderpack_depth_surf, false)
	
	// No shadow map yet: everything reads as "nothing blocks the light" (depth 1.0)
	shaderpack_bind("shadowtex0", shaderpack_dummy_surf, false)
	shaderpack_bind("shadowtex1", shaderpack_dummy_surf, false)
	shaderpack_bind("shadow", shaderpack_dummy_surf, false)
	shaderpack_bind("shadowcolor0", shaderpack_dummy_surf, false)
	shaderpack_bind("shadowcolor1", shaderpack_dummy_surf, false)
	
	if (surface_exists(render_sample_noise_texture))
	{
		shaderpack_bind("noisetex", render_sample_noise_texture, true)
		var ns = shader_get_sampler_index(shaderpack_cur, "noisetex");
		if (ns > -1)
			gpu_set_texrepeat_ext(ns, true)
	}
	
	// Screen
	shaderpack_uniform_f("viewWidth", w)
	shaderpack_uniform_f("viewHeight", h)
	shaderpack_uniform_f("aspectRatio", aspect)
	shaderpack_uniform_f("near", near)
	shaderpack_uniform_f("far", far)
	
	// Time
	shaderpack_uniform_i("frameCounter", shaderpack_frame)
	shaderpack_uniform_f("frameTimeCounter", time)
	shaderpack_uniform_f("frameTime", 1 / max(1, app.project_tempo))
	shaderpack_uniform_f("sunAngle", sunangle)
	shaderpack_uniform_f("shadowAngle", (sunangle < 0.5 ? sunangle : sunangle - 0.5))
	shaderpack_uniform_i("worldTime", floor(frac(sunangle - 0.25) * 24000 + 6000) mod 24000)
	shaderpack_uniform_i("worldDay", 0)
	shaderpack_uniform_i("moonPhase", 0)
	
	// Environment
	shaderpack_uniform_f("rainStrength", 0)
	shaderpack_uniform_f("wetness", 0)
	shaderpack_uniform_f("nightVision", 0)
	shaderpack_uniform_f("blindness", 0)
	shaderpack_uniform_f("darknessFactor", 0)
	shaderpack_uniform_f("darknessLightFactor", 0)
	shaderpack_uniform_f("screenBrightness", 1)
	shaderpack_uniform_f("centerDepthSmooth", 0.9)
	shaderpack_uniform_f("eyeAltitude", cammc[1])
	shaderpack_uniform_i("isEyeInWater", 0)
	shaderpack_uniform_i("_u_hideGUI", 0)
	shaderpack_uniform_vec2("_u_eyeBrightness", 240, 240)
	shaderpack_uniform_vec2("_u_eyeBrightnessSmooth", 240, 240)
	
	// Colors
	var skycol, fogcol;
	skycol = background_sky_color
	fogcol = background_fog_color_final
	shaderpack_uniform_vec3("skyColor", color_get_red(skycol) / 255, color_get_green(skycol) / 255, color_get_blue(skycol) / 255)
	shaderpack_uniform_vec3("fogColor", color_get_red(fogcol) / 255, color_get_green(fogcol) / 255, color_get_blue(fogcol) / 255)
	shaderpack_uniform_f("fogStart", 0)
	shaderpack_uniform_f("fogEnd", far)
	
	// Positions
	shaderpack_uniform_vec3("sunPosition", sunview[0], sunview[1], sunview[2])
	shaderpack_uniform_vec3("moonPosition", moonview[0], moonview[1], moonview[2])
	shaderpack_uniform_vec3("shadowLightPosition", sunview[0], sunview[1], sunview[2])
	shaderpack_uniform_vec3("upPosition", upview[0], upview[1], upview[2])
	shaderpack_uniform_vec3("cameraPosition", cammc[0], cammc[1], cammc[2])
	shaderpack_uniform_vec3("previousCameraPosition", shaderpack_prev_cam[0], shaderpack_prev_cam[1], shaderpack_prev_cam[2])
	
	// Matrices
	shaderpack_uniform_mat("gbufferModelView", mv)
	shaderpack_uniform_mat("gbufferModelViewInverse", mvinv)
	shaderpack_uniform_mat("gbufferProjection", proj)
	shaderpack_uniform_mat("gbufferProjectionInverse", projinv)
	shaderpack_uniform_mat("gbufferPreviousModelView", shaderpack_prev_mv)
	shaderpack_uniform_mat("gbufferPreviousProjection", shaderpack_prev_proj)
	
	// Shadow matrices (no shadow pass yet, identity keeps pack math finite)
	var ident = [1, 0, 0, 0,   0, 1, 0, 0,   0, 0, 1, 0,   0, 0, 0, 1];
	shaderpack_uniform_mat("shadowModelView", ident)
	shaderpack_uniform_mat("shadowModelViewInverse", ident)
	shaderpack_uniform_mat("shadowProjection", ident)
	shaderpack_uniform_mat("shadowProjectionInverse", ident)
	
	// Remember for the next frame (once per render, after the last pass)
	if (pass = shaderpack_pass_count - 1)
	{
		shaderpack_prev_mv = mv
		shaderpack_prev_proj = proj
		shaderpack_prev_cam = cammc
	}
}
