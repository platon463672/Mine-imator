#pragma once
// Translates OptiFine/Iris shader pack GLSL (composite / deferred / final programs) into the GLSL ES 1.0 style
// dialect that Mine-imator's Shader loader understands (see ShaderLoadOpenGL.cpp).
//
// This header only depends on the C++ standard library so it can be unit tested without Qt (see Tests/).
//
// What it does:
//  - Resolves #include (relative and pack-root-relative paths)
//  - Evaluates #if/#ifdef/#elif/#else/#endif itself (Mine-imator's loader moves all '#' lines to the top of the file
//    and would break conditionals), predefines the same MC_* macros OptiFine/Iris provide
//  - Converts GLSL 130-330 syntax (in/out/layout/texture/out vec4) to the 120 style (varying/gl_FragData/texture2D)
//  - Replaces texelFetch/textureLod/textureSize with calls the loader supports
//  - Splits `uniform float a, b;`, converts bool/ivecN/mat3 uniforms, which the loader can't handle
//  - Provides shims for gl_Vertex, gl_MultiTexCoord0, gl_Color, ftransform(), gl_TexCoord[n]
//  - Reads /* DRAWBUFFERS:0123 */ so the runtime knows which colortex buffers a pass writes

#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace ShaderPackTranslate
{
	// Reads a file relative to the pack's "shaders" folder, returns false if missing.
	using ReadFn = std::function<bool(const std::string& relPath, std::string& out)>;

	struct Result
	{
		bool ok = false;
		std::string code;
		std::string error;
		std::vector<int> drawBuffers; // Parsed from DRAWBUFFERS comment (fragment shaders), empty = {0}
		std::set<std::string> usedUniforms; // All uniforms declared in the final code
	};

	// ---------------------------------------------------------------------------------------------------------
	// Small string helpers
	// ---------------------------------------------------------------------------------------------------------
	inline std::string Trim(const std::string& s)
	{
		size_t a = 0, b = s.size();
		while (a < b && std::isspace((unsigned char)s[a])) a++;
		while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
		return s.substr(a, b - a);
	}

	inline std::vector<std::string> SplitLines(const std::string& s)
	{
		std::vector<std::string> lines;
		std::string cur;
		for (char c : s)
		{
			if (c == '\r') continue;
			if (c == '\n') { lines.push_back(cur); cur.clear(); }
			else cur += c;
		}
		lines.push_back(cur);
		return lines;
	}

	inline bool StartsWith(const std::string& s, const std::string& p)
	{
		return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
	}

	inline bool IsIdentChar(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

	inline std::string NormalizePath(const std::string& path)
	{
		std::vector<std::string> parts;
		std::stringstream ss(path);
		std::string item;
		while (std::getline(ss, item, '/'))
		{
			if (item.empty() || item == ".") continue;
			if (item == "..") { if (!parts.empty()) parts.pop_back(); continue; }
			parts.push_back(item);
		}
		std::string r;
		for (size_t i = 0; i < parts.size(); i++) r += (i ? "/" : "") + parts[i];
		return r;
	}

	inline std::string DirOf(const std::string& path)
	{
		size_t p = path.find_last_of('/');
		return p == std::string::npos ? "" : path.substr(0, p + 1);
	}

	// Removes // and /* */ comments but keeps the DRAWBUFFERS information elsewhere. Preserves newlines.
	inline std::string StripComments(const std::string& s)
	{
		std::string o;
		o.reserve(s.size());
		for (size_t i = 0; i < s.size(); i++)
		{
			if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '/')
			{
				while (i < s.size() && s[i] != '\n') i++;
				if (i < s.size()) o += '\n';
			}
			else if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '*')
			{
				i += 2;
				while (i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/'))
				{
					if (s[i] == '\n') o += '\n';
					i++;
				}
				i++; // skip '/'
			}
			else
				o += s[i];
		}
		return o;
	}

	// ---------------------------------------------------------------------------------------------------------
	// Preprocessor
	// ---------------------------------------------------------------------------------------------------------
	struct Macro
	{
		bool funcLike = false;
		std::string value;
	};

	struct ExprParser
	{
		const std::string& s;
		size_t p = 0;
		bool err = false;
		ExprParser(const std::string& str) : s(str) {}

		void Ws() { while (p < s.size() && std::isspace((unsigned char)s[p])) p++; }
		bool Eat(const char* t)
		{
			Ws();
			size_t n = strlen(t);
			if (s.compare(p, n, t) == 0) { p += n; return true; }
			return false;
		}
		long Primary()
		{
			Ws();
			if (p >= s.size()) { err = true; return 0; }
			if (s[p] == '(') { p++; long v = Or(); if (!Eat(")")) err = true; return v; }
			if (s[p] == '!' ) { p++; return !Primary(); }
			if (s[p] == '-') { p++; return -Primary(); }
			if (s[p] == '+') { p++; return Primary(); }
			if (s[p] == '~') { p++; return ~Primary(); }
			if (std::isdigit((unsigned char)s[p]))
			{
				size_t st = p;
				if (s[p] == '0' && p + 1 < s.size() && (s[p + 1] == 'x' || s[p + 1] == 'X')) p += 2;
				while (p < s.size() && (std::isalnum((unsigned char)s[p]) || s[p] == '.')) p++;
				std::string tok = s.substr(st, p - st);
				// Floats in #if are not valid GLSL but packs do it, truncate
				try { return (long)std::stod(tok, nullptr); } catch (...) { err = true; return 0; }
			}
			if (IsIdentChar(s[p]))
			{
				while (p < s.size() && IsIdentChar(s[p])) p++;
				return 0; // Unknown identifier evaluates to 0
			}
			err = true;
			return 0;
		}
		long Mul()
		{
			long v = Primary();
			while (true)
			{
				if (Eat("*")) v *= Primary();
				else if (Eat("/")) { long d = Primary(); v = d ? v / d : 0; }
				else if (Eat("%")) { long d = Primary(); v = d ? v % d : 0; }
				else break;
			}
			return v;
		}
		long Add()
		{
			long v = Mul();
			while (true)
			{
				if (Eat("+")) v += Mul();
				else if (Eat("-")) v -= Mul();
				else break;
			}
			return v;
		}
		long Shift()
		{
			long v = Add();
			while (true)
			{
				if (Eat("<<")) v <<= Add();
				else if (Eat(">>")) v >>= Add();
				else break;
			}
			return v;
		}
		long Rel()
		{
			long v = Shift();
			while (true)
			{
				if (Eat("<=")) v = v <= Shift();
				else if (Eat(">=")) v = v >= Shift();
				else if (Eat("<") ) v = v < Shift();
				else if (Eat(">")) v = v > Shift();
				else break;
			}
			return v;
		}
		long Eq()
		{
			long v = Rel();
			while (true)
			{
				if (Eat("==")) v = (v == Rel());
				else if (Eat("!=")) v = (v != Rel());
				else break;
			}
			return v;
		}
		long BitAnd()
		{
			long v = Eq();
			while (true)
			{
				Ws();
				if (p < s.size() && s[p] == '&' && !(p + 1 < s.size() && s[p + 1] == '&')) { p++; v &= Eq(); }
				else break;
			}
			return v;
		}
		long BitXor()
		{
			long v = BitAnd();
			while (Eat("^")) v ^= BitAnd();
			return v;
		}
		long BitOr()
		{
			long v = BitXor();
			while (true)
			{
				Ws();
				if (p < s.size() && s[p] == '|' && !(p + 1 < s.size() && s[p + 1] == '|')) { p++; v |= BitXor(); }
				else break;
			}
			return v;
		}
		long And()
		{
			long v = BitOr();
			while (Eat("&&")) { long r = BitOr(); v = (v && r); }
			return v;
		}
		long Or()
		{
			long v = And();
			while (Eat("||")) { long r = And(); v = (v || r); }
			return v;
		}
	};

	struct Preprocessor
	{
		ReadFn read;
		std::map<std::string, Macro> macros;
		std::vector<std::string> body;        // Non-directive lines
		std::vector<std::string> defineLines; // Active #define/#undef lines, in order
		std::string error;
		std::string drawBuffersComment;       // Raw text of DRAWBUFFERS comment
		int depth = 0;

		struct Cond { bool parentActive; bool taken; bool active; };

		std::string ExpandForIf(std::string expr)
		{
			// defined(X) / defined X
			std::regex defRe("defined\\s*(?:\\(\\s*(\\w+)\\s*\\)|(\\w+))");
			std::smatch m;
			std::string out;
			std::string rest = expr;
			while (std::regex_search(rest, m, defRe))
			{
				std::string name = m[1].matched ? m[1].str() : m[2].str();
				out += m.prefix().str() + (macros.count(name) ? "1" : "0");
				rest = m.suffix().str();
			}
			out += rest;
			expr = out;

			// Expand object-like macros (limited depth to avoid recursion)
			for (int iter = 0; iter < 16; iter++)
			{
				bool changed = false;
				std::string res;
				size_t i = 0;
				while (i < expr.size())
				{
					if (std::isalpha((unsigned char)expr[i]) || expr[i] == '_')
					{
						size_t st = i;
						while (i < expr.size() && IsIdentChar(expr[i])) i++;
						std::string id = expr.substr(st, i - st);
						auto it = macros.find(id);
						if (it != macros.end() && !it->second.funcLike)
						{
							res += "(" + (Trim(it->second.value).empty() ? std::string("1") : it->second.value) + ")";
							changed = true;
						}
						else res += id;
					}
					else if (std::isdigit((unsigned char)expr[i]))
					{
						// Skip numbers entirely (incl. 1.0f, 0x1F) so suffixes aren't read as identifiers
						size_t st = i;
						while (i < expr.size() && (std::isalnum((unsigned char)expr[i]) || expr[i] == '.')) i++;
						std::string num = expr.substr(st, i - st);
						while (!num.empty() && (num.back() == 'f' || num.back() == 'F' || num.back() == 'u' || num.back() == 'U') && num.find("0x") == std::string::npos)
							num.pop_back();
						res += num;
					}
					else res += expr[i++];
				}
				expr = res;
				if (!changed) break;
			}
			return expr;
		}

		bool EvalIf(const std::string& expr)
		{
			std::string e = ExpandForIf(expr);
			ExprParser ep(e);
			long v = ep.Or();
			return v != 0;
		}

		void Process(const std::string& rawSrc, const std::string& curDir, const std::string& curFile)
		{
			if (depth > 24) { error = "Include depth exceeded in " + curFile; return; }

			// Remember DRAWBUFFERS before comments are stripped
			{
				std::regex dbRe("/\\*\\s*DRAWBUFFERS\\s*:\\s*([0-9A-Za-z]*)\\s*\\*/");
				std::smatch m;
				if (drawBuffersComment.empty() && std::regex_search(rawSrc, m, dbRe))
					drawBuffersComment = m[1].str();
			}

			// Join continuation lines, strip comments
			std::string joined;
			{
				std::string tmp;
				for (size_t i = 0; i < rawSrc.size(); i++)
				{
					if (rawSrc[i] == '\\' && i + 1 < rawSrc.size() && (rawSrc[i + 1] == '\n' || (rawSrc[i + 1] == '\r' && i + 2 < rawSrc.size() && rawSrc[i + 2] == '\n')))
					{
						i += (rawSrc[i + 1] == '\r') ? 2 : 1;
						continue;
					}
					tmp += rawSrc[i];
				}
				joined = StripComments(tmp);
			}

			std::vector<Cond> stack;
			auto active = [&]() { return stack.empty() || stack.back().active; };

			for (const std::string& rawLine : SplitLines(joined))
			{
				std::string line = Trim(rawLine);

				if (!line.empty() && line[0] == '#')
				{
					std::string d = Trim(line.substr(1));
					std::string word, rest;
					size_t sp = 0;
					while (sp < d.size() && IsIdentChar(d[sp])) sp++;
					word = d.substr(0, sp);
					rest = Trim(d.substr(sp));

					if (word == "ifdef" || word == "ifndef")
					{
						bool defd = macros.count(rest.substr(0, rest.find_first_of(" \t"))) > 0;
						bool cond = (word == "ifdef") ? defd : !defd;
						bool pa = active();
						stack.push_back({ pa, pa && cond, pa && cond });
					}
					else if (word == "if")
					{
						bool pa = active();
						bool cond = pa ? EvalIf(rest) : false;
						stack.push_back({ pa, pa && cond, pa && cond });
					}
					else if (word == "elif")
					{
						if (stack.empty()) { error = "#elif without #if in " + curFile; return; }
						Cond& c = stack.back();
						if (c.taken) c.active = false;
						else
						{
							bool cond = c.parentActive ? EvalIf(rest) : false;
							c.active = c.parentActive && cond;
							c.taken = c.active;
						}
					}
					else if (word == "else")
					{
						if (stack.empty()) { error = "#else without #if in " + curFile; return; }
						Cond& c = stack.back();
						c.active = c.parentActive && !c.taken;
						c.taken = true;
					}
					else if (word == "endif")
					{
						if (stack.empty()) { error = "#endif without #if in " + curFile; return; }
						stack.pop_back();
					}
					else if (!active())
					{
						// Inside an inactive block: ignore everything
					}
					else if (word == "define")
					{
						size_t i = 0;
						while (i < rest.size() && IsIdentChar(rest[i])) i++;
						std::string name = rest.substr(0, i);
						Macro m;
						if (i < rest.size() && rest[i] == '(')
						{
							m.funcLike = true;
							size_t close = rest.find(')', i);
							m.value = close == std::string::npos ? "" : Trim(rest.substr(close + 1));
						}
						else
							m.value = Trim(rest.substr(i));
						macros[name] = m;
						defineLines.push_back("#define " + rest);
					}
					else if (word == "undef")
					{
						macros.erase(rest);
						defineLines.push_back("#undef " + rest);
					}
					else if (word == "include")
					{
						size_t a = rest.find('"');
						size_t b = rest.rfind('"');
						if (a == std::string::npos || b == a) { error = "Bad #include in " + curFile; return; }
						std::string inc = rest.substr(a + 1, b - a - 1);
						std::string path = (!inc.empty() && inc[0] == '/') ? NormalizePath(inc) : NormalizePath(curDir + inc);
						std::string src;
						if (!read(path, src)) { error = "Missing include " + path + " (from " + curFile + ")"; return; }
						depth++;
						Process(src, DirOf(path), path);
						depth--;
						if (!error.empty()) return;
					}
					else
					{
						// #version, #extension, #pragma, #line, #error: dropped
					}
					continue;
				}

				if (active())
					body.push_back(rawLine);
			}

			if (!stack.empty())
				error = "Unterminated #if in " + curFile;
		}
	};

	// ---------------------------------------------------------------------------------------------------------
	// Code transformation helpers
	// ---------------------------------------------------------------------------------------------------------

	// Splits arguments of a call at top level commas. `start` points right after the opening parenthesis.
	// Returns the index right after the matching closing parenthesis, or npos if unbalanced.
	inline size_t ParseCallArgs(const std::string& s, size_t start, std::vector<std::string>& args)
	{
		int depth = 1;
		std::string cur;
		for (size_t i = start; i < s.size(); i++)
		{
			char c = s[i];
			if (c == '(' || c == '[' ) depth++;
			else if (c == ')' || c == ']')
			{
				depth--;
				if (depth == 0)
				{
					args.push_back(Trim(cur));
					return i + 1;
				}
			}
			if (c == ',' && depth == 1)
			{
				args.push_back(Trim(cur));
				cur.clear();
				continue;
			}
			cur += c;
		}
		return std::string::npos;
	}

	// Replaces every `name(args)` with builder(args). Builder returns empty string to leave the call alone.
	inline std::string ReplaceCall(const std::string& code, const std::string& name,
		const std::function<std::string(const std::vector<std::string>&)>& builder)
	{
		std::string out;
		size_t i = 0;
		while (i < code.size())
		{
			size_t f = code.find(name, i);
			if (f == std::string::npos) { out += code.substr(i); break; }

			bool boundaryBefore = (f == 0) || !IsIdentChar(code[f - 1]);
			size_t after = f + name.size();
			size_t k = after;
			while (k < code.size() && (code[k] == ' ' || code[k] == '\t')) k++;
			bool isCall = boundaryBefore && k < code.size() && code[k] == '(';

			if (!isCall) { out += code.substr(i, after - i); i = after; continue; }

			std::vector<std::string> args;
			size_t end = ParseCallArgs(code, k + 1, args);
			if (end == std::string::npos) { out += code.substr(i); break; }

			// Recursively transform arguments (nested calls)
			for (auto& a : args) a = ReplaceCall(a, name, builder);

			std::string rep = builder(args);
			out += code.substr(i, f - i);
			if (rep.empty()) out += code.substr(f, end - f);
			else out += rep;
			i = end;
		}
		return out;
	}

	inline std::string ReplaceWord(const std::string& code, const std::string& word, const std::string& with)
	{
		std::string out;
		size_t i = 0;
		while (i < code.size())
		{
			size_t f = code.find(word, i);
			if (f == std::string::npos) { out += code.substr(i); break; }
			bool before = (f == 0) || !IsIdentChar(code[f - 1]);
			bool afterOk = (f + word.size() >= code.size()) || !IsIdentChar(code[f + word.size()]);
			out += code.substr(i, f - i);
			out += (before && afterOk) ? with : word;
			i = f + word.size();
		}
		return out;
	}

	inline bool ContainsWord(const std::string& code, const std::string& word)
	{
		size_t i = 0;
		while ((i = code.find(word, i)) != std::string::npos)
		{
			bool before = (i == 0) || !IsIdentChar(code[i - 1]);
			bool after = (i + word.size() >= code.size()) || !IsIdentChar(code[i + word.size()]);
			if (before && after) return true;
			i += word.size();
		}
		return false;
	}

	inline std::string Join(const std::vector<std::string>& lines)
	{
		std::string o;
		for (const auto& l : lines) o += l + "\n";
		return o;
	}

	// Predefined macros, same names OptiFine/Iris expose
	inline void AddBuiltinMacros(Preprocessor& pp)
	{
		auto add = [&](const std::string& name, const std::string& val)
		{
			Macro m; m.value = val;
			pp.macros[name] = m;
			pp.defineLines.push_back("#define " + name + (val.empty() ? "" : " " + val));
		};
		add("MC_VERSION", "12111");
		add("MC_GL_VERSION", "330");
		add("MC_GLSL_VERSION", "330");
		add("MC_RENDER_QUALITY", "1.0");
		add("MC_SHADOW_QUALITY", "1.0");
		add("MC_HAND_DEPTH", "0.125");
		add("MC_NORMAL_MAP", "");
		add("MINE_IMATOR", "");
		add("IS_IRIS", "");
	}

	// Parses a DRAWBUFFERS value like "0124" or "0A" into buffer indices (A..F = 10..15 not supported, ignored)
	inline std::vector<int> ParseDrawBuffers(const std::string& s)
	{
		std::vector<int> r;
		for (char c : s)
			if (c >= '0' && c <= '9') r.push_back(c - '0');
		return r;
	}

	// ---------------------------------------------------------------------------------------------------------
	// Main entry point
	// ---------------------------------------------------------------------------------------------------------
	inline Result Translate(const std::string& relPath, bool isVertex, const ReadFn& read)
	{
		Result res;
		std::string src;
		if (!read(relPath, src))
		{
			res.error = "File not found: " + relPath;
			return res;
		}

		Preprocessor pp;
		pp.read = read;
		AddBuiltinMacros(pp);
		if (isVertex) { Macro m; pp.macros["MC_VERTEX_SHADER"] = m; }
		else { Macro m; pp.macros["MC_FRAGMENT_SHADER"] = m; }
		pp.Process(src, DirOf(NormalizePath(relPath)), relPath);
		if (!pp.error.empty()) { res.error = pp.error; return res; }

		res.drawBuffers = ParseDrawBuffers(pp.drawBuffersComment);

		std::string code = Join(pp.body);

		std::vector<std::string> extraDefines; // Shims that must be emitted as '#' lines
		std::vector<std::string> extraDecls;   // Shim declarations (non-'#')

		// -----------------------------------------------------------------------------------------------------
		// Qualifiers / syntax from GLSL 130+
		// -----------------------------------------------------------------------------------------------------
		// precision statements
		code = std::regex_replace(code, std::regex("(^|\\n)[ \\t]*precision\\s+\\w+\\s+\\w+\\s*;"), "$1");
		// precision qualifiers
		code = std::regex_replace(code, std::regex("\\b(highp|mediump|lowp)\\s+"), "");
		// layout(...) qualifiers: capture fragment output locations first
		if (!isVertex)
		{
			std::regex outRe("(?:layout\\s*\\(\\s*location\\s*=\\s*(\\d+)\\s*\\)\\s*)?(?:flat\\s+)?out\\s+vec4\\s+(\\w+)\\s*;");
			std::smatch m;
			std::string rest = code, rebuilt;
			int autoIdx = 0;
			std::vector<std::pair<std::string, int>> outs;
			while (std::regex_search(rest, m, outRe))
			{
				int loc = m[1].matched ? std::stoi(m[1].str()) : autoIdx;
				autoIdx = loc + 1;
				outs.push_back({ m[2].str(), loc });
				rebuilt += m.prefix().str();
				rest = m.suffix().str();
			}
			rebuilt += rest;
			code = rebuilt;
			for (auto& o : outs)
				code = ReplaceWord(code, o.first, "gl_FragData[" + std::to_string(o.second) + "]");
			if (!outs.empty() && res.drawBuffers.empty())
				for (auto& o : outs) res.drawBuffers.push_back(o.second);
		}
		code = std::regex_replace(code, std::regex("layout\\s*\\([^)]*\\)\\s*"), "");

		// in/out -> varying/attribute (declaration level only)
		if (isVertex)
		{
			code = std::regex_replace(code, std::regex("(^|\\n)[ \\t]*(?:flat\\s+|smooth\\s+|noperspective\\s+)?out\\s+"), "$1varying ");
			code = std::regex_replace(code, std::regex("(^|\\n)[ \\t]*in\\s+(?=(?:float|vec[234]|ivec[234]|mat[234]|int)\\b)"), "$1attribute ");
		}
		else
		{
			code = std::regex_replace(code, std::regex("(^|\\n)[ \\t]*(?:flat\\s+|smooth\\s+|noperspective\\s+)?in\\s+(?=(?:float|vec[234]|ivec[234]|mat[234]|int)\\b)"), "$1varying ");
		}

		// -----------------------------------------------------------------------------------------------------
		// Function replacements the Mine-imator loader can't handle (it only rewrites texture2D(sampler, ...))
		// -----------------------------------------------------------------------------------------------------
		bool needsView = false;

		code = ReplaceCall(code, "texelFetch", [&](const std::vector<std::string>& a) -> std::string
		{
			if (a.size() < 2) return "";
			needsView = true;
			return "texture2D(" + a[0] + ", (vec2(" + a[1] + ") + vec2(0.5)) / vec2(viewWidth, viewHeight))";
		});
		for (const char* fn : { "texture2DLod", "textureLod" })
			code = ReplaceCall(code, fn, [&](const std::vector<std::string>& a) -> std::string
			{
				if (a.size() < 2) return "";
				return "texture2D(" + a[0] + ", " + a[1] + ")";
			});
		code = ReplaceCall(code, "textureSize", [&](const std::vector<std::string>& a) -> std::string
		{
			needsView = true;
			return "ivec2(int(viewWidth), int(viewHeight))";
		});
		code = ReplaceCall(code, "texture", [&](const std::vector<std::string>& a) -> std::string
		{
			if (a.size() < 2) return "";
			if (a.size() == 2) return "texture2D(" + a[0] + ", " + a[1] + ")";
			return "texture2D(" + a[0] + ", " + a[1] + ")"; // bias dropped
		});

		// -----------------------------------------------------------------------------------------------------
		// Builtins removed in core profile
		// -----------------------------------------------------------------------------------------------------
		bool usesTexCoord0 = code.find("gl_TexCoord[0]") != std::string::npos;
		bool usesTexCoord1 = code.find("gl_TexCoord[1]") != std::string::npos;
		code = ReplaceWord(code, "gl_TexCoord[0]", "_texCoord0");
		// ReplaceWord can't match '[' as part of identifier, do plain replace
		for (size_t f; (f = code.find("gl_TexCoord[0]")) != std::string::npos; )
			code.replace(f, 14, "_texCoord0");
		for (size_t f; (f = code.find("gl_TexCoord[1]")) != std::string::npos; )
			code.replace(f, 14, "_texCoord1");

		for (size_t f; (f = code.find("gl_TextureMatrix[0]")) != std::string::npos; )
			code.replace(f, 19, "mat4(1.0)");
		for (size_t f; (f = code.find("gl_TextureMatrix[1]")) != std::string::npos; )
			code.replace(f, 19, "mat4(1.0)");

		if (usesTexCoord0) extraDecls.push_back("varying vec4 _texCoord0;");
		if (usesTexCoord1) extraDecls.push_back("varying vec4 _texCoord1;");

		if (isVertex)
		{
			extraDecls.insert(extraDecls.begin(), {
				"attribute vec3 in_Position;",
				"attribute vec4 in_Colour;",
				"attribute vec2 in_TextureCoord;" });
			extraDefines.push_back("#define gl_Vertex vec4(in_Position, 1.0)");
			extraDefines.push_back("#define gl_MultiTexCoord0 vec4(in_TextureCoord, 0.0, 1.0)");
			extraDefines.push_back("#define gl_MultiTexCoord1 vec4(in_TextureCoord, 0.0, 1.0)");
			extraDefines.push_back("#define gl_Color in_Colour");
			extraDefines.push_back("#define gl_Normal vec3(0.0, 0.0, 1.0)");
			extraDefines.push_back("#define gl_ModelViewProjectionMatrix gm_Matrices[MATRIX_WORLD_VIEW_PROJECTION]");
			extraDefines.push_back("#define gl_ModelViewMatrix gm_Matrices[MATRIX_WORLD_VIEW]");
			extraDefines.push_back("#define gl_ProjectionMatrix gm_Matrices[MATRIX_PROJECTION]");
			code = ReplaceCall(code, "ftransform", [&](const std::vector<std::string>&) -> std::string
			{
				return "(gm_Matrices[MATRIX_WORLD_VIEW_PROJECTION] * vec4(in_Position, 1.0))";
			});
		}

		// -----------------------------------------------------------------------------------------------------
		// Uniform normalisation: one declaration per line, only types int/float/vec2/3/4/mat4/sampler2D
		// -----------------------------------------------------------------------------------------------------
		{
			std::vector<std::string> outLines;
			std::set<std::string> declared;
			std::regex uniRe("^\\s*uniform\\s+(\\w+)\\s+(.+?)\\s*;\\s*$");
			for (const std::string& line : SplitLines(code))
			{
				std::smatch m;
				if (!std::regex_match(line, m, uniRe)) { outLines.push_back(line); continue; }

				std::string type = m[1].str();
				// Split `a, b, c`
				std::vector<std::string> names;
				{
					std::string cur;
					int br = 0;
					for (char c : m[2].str())
					{
						if (c == '[') br++;
						if (c == ']') br--;
						if (c == ',' && br == 0) { names.push_back(Trim(cur)); cur.clear(); }
						else cur += c;
					}
					names.push_back(Trim(cur));
				}

				for (const std::string& nm : names)
				{
					std::string name = nm, arr;
					size_t b = nm.find('[');
					if (b != std::string::npos) { name = Trim(nm.substr(0, b)); arr = nm.substr(b); }
					if (declared.count(name)) continue; // Duplicate declarations (e.g. from includes)
					declared.insert(name);

					if (type == "bool")
					{
						extraDefines.push_back("#define " + name + " (_u_" + name + " != 0)");
						outLines.push_back("uniform int _u_" + name + arr + ";");
						res.usedUniforms.insert("_u_" + name);
					}
					else if (type == "ivec2" || type == "ivec3" || type == "ivec4")
					{
						std::string fv = "vec" + type.substr(4);
						extraDefines.push_back("#define " + name + " " + type + "(_u_" + name + ")");
						outLines.push_back("uniform " + fv + " _u_" + name + arr + ";");
						res.usedUniforms.insert("_u_" + name);
					}
					else if (type == "mat3")
					{
						// Rebuild from mat4 uploaded by the runtime
						extraDefines.push_back("#define " + name + " mat3(_u_" + name + ")");
						outLines.push_back("uniform mat4 _u_" + name + arr + ";");
						res.usedUniforms.insert("_u_" + name);
					}
					else if (type == "sampler2DShadow" || type == "sampler2DArray" || type == "sampler3D" || type == "samplerCube")
					{
						outLines.push_back("uniform sampler2D " + name + ";");
						res.usedUniforms.insert(name);
					}
					else
					{
						outLines.push_back("uniform " + type + " " + name + arr + ";");
						res.usedUniforms.insert(name);
					}
				}
			}
			code = Join(outLines);
		}

		if (needsView)
		{
			if (!res.usedUniforms.count("viewWidth")) { extraDecls.push_back("uniform float viewWidth;"); res.usedUniforms.insert("viewWidth"); }
			if (!res.usedUniforms.count("viewHeight")) { extraDecls.push_back("uniform float viewHeight;"); res.usedUniforms.insert("viewHeight"); }
		}

		// -----------------------------------------------------------------------------------------------------
		// Assemble: the Mine-imator loader moves every '#' line to the top *in reverse order*, so emit them reversed
		// to end up in the original order.
		// -----------------------------------------------------------------------------------------------------
		std::vector<std::string> directives = pp.defineLines;
		for (auto& d : extraDefines) directives.push_back(d);
		// User defines may reference shims and vice versa; macros expand lazily so order only matters for #undef.

		std::string final;
		for (auto it = directives.rbegin(); it != directives.rend(); ++it)
			final += *it + "\n";
		for (auto& d : extraDecls) final += d + "\n";
		final += code;

		res.code = final;
		res.ok = true;
		return res;
	}

	// Builds a vertex shader for a fragment shader that has no .vsh in the pack (e.g. final.fsh).
	// Every vec2 varying receives the quad's texture coordinates, other varyings are declared but left unwritten.
	inline std::string GenerateDefaultVertex(const std::string& translatedFragment)
	{
		std::string decls, assigns;
		std::regex varRe("(^|\\n)\\s*varying\\s+(\\w+)\\s+(\\w+)\\s*;");
		auto begin = std::sregex_iterator(translatedFragment.begin(), translatedFragment.end(), varRe);
		for (auto it = begin; it != std::sregex_iterator(); ++it)
		{
			std::string type = (*it)[2].str(), name = (*it)[3].str();
			decls += "varying " + type + " " + name + ";\n";
			if (type == "vec2") assigns += "\t" + name + " = in_TextureCoord;\n";
			else if (type == "vec4" && name.rfind("_texCoord", 0) == 0) assigns += "\t" + name + " = vec4(in_TextureCoord, 0.0, 1.0);\n";
		}
		return std::string("attribute vec3 in_Position;\nattribute vec4 in_Colour;\nattribute vec2 in_TextureCoord;\n") + decls +
			"void main()\n{\n" + assigns + "\tgl_Position = gm_Matrices[MATRIX_WORLD_VIEW_PROJECTION] * vec4(in_Position, 1.0);\n}\n";
	}
}
