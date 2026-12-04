// Shader pack support: GML-visible functions that load OptiFine/Iris style programs (composite, deferred, final)
// and turn them into Mine-imator dynamic shaders. The actual GLSL translation lives in ShaderPackTranslate.hpp.

#include "Generated/GmlFunc.hpp"

#include "Asset/Shader.hpp"
#include "Asset/ShaderPackTranslate.hpp"
#include "Common.hpp"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QSet>
#include <QString>

namespace CppProject
{
	namespace
	{
		struct ProgramInfo
		{
			QString drawBuffers;      // e.g. "04"
			QSet<QString> uniforms;   // Uniform names found in the translated code
		};

		QHash<IntType, ProgramInfo> programInfo; // shader id -> info
		QString lastError;

		bool ReadPackFile(const QString& shadersDir, const std::string& rel, std::string& out)
		{
			QFile file(QDir(shadersDir).filePath(QString::fromStdString(rel)));
			if (!file.open(QFile::ReadOnly | QFile::Text))
				return false;
			out = QString::fromUtf8(file.readAll()).toStdString();
			return true;
		}
	}

	// Returns whether the given program (e.g. "composite1") exists in the pack's shaders folder.
	BoolType shaderpack_program_exists(StringType shadersDir, StringType program)
	{
		return QFile::exists(QDir(shadersDir.QStr()).filePath(program.QStr() + ".fsh"));
	}

	// Translates and compiles a program, returns the Shader id or -1 (see shaderpack_get_error).
	IntType shaderpack_load_program(StringType shadersDirStr, StringType programStr)
	{
		QString shadersDir = shadersDirStr.QStr();
		QString program = programStr.QStr();
		lastError.clear();

		auto reader = [&](const std::string& rel, std::string& out) { return ReadPackFile(shadersDir, rel, out); };

		// Fragment
		ShaderPackTranslate::Result fs = ShaderPackTranslate::Translate((program + ".fsh").toStdString(), false, reader);
		if (!fs.ok)
		{
			lastError = program + ".fsh: " + QString::fromStdString(fs.error);
			return -1;
		}

		// Vertex (generated when the pack has none)
		std::string vsCode;
		std::set<std::string> vsUniforms;
		std::string probe;
		if (ReadPackFile(shadersDir, (program + ".vsh").toStdString(), probe))
		{
			ShaderPackTranslate::Result vs = ShaderPackTranslate::Translate((program + ".vsh").toStdString(), true, reader);
			if (!vs.ok)
			{
				lastError = program + ".vsh: " + QString::fromStdString(vs.error);
				return -1;
			}
			vsCode = vs.code;
			vsUniforms = vs.usedUniforms;
		}
		else
			vsCode = ShaderPackTranslate::GenerateDefaultVertex(fs.code);

		Shader* shader = new Shader("shaderpack/" + program, QString::fromStdString(vsCode), QString::fromStdString(fs.code));
		if (!shader->IsLoaded())
		{
			lastError = program + ": GLSL compile/link failed, see log";
			DEBUG("Shader pack: failed program " + program + "\n--- VS ---\n" + QString::fromStdString(vsCode) + "\n--- FS ---\n" + QString::fromStdString(fs.code));
			Shader::allShaders.removeAll(shader);
			delete shader;
			return -1;
		}

		ProgramInfo info;
		for (int b : fs.drawBuffers)
			info.drawBuffers += QString::number(b);
		if (info.drawBuffers.isEmpty())
			info.drawBuffers = "0";
		for (const auto& u : fs.usedUniforms) info.uniforms.insert(QString::fromStdString(u));
		for (const auto& u : vsUniforms) info.uniforms.insert(QString::fromStdString(u));
		programInfo[shader->id] = info;

		return shader->id;
	}

	// Buffers the program writes, as a string of digits ("04" = colortex0 and colortex4).
	StringType shaderpack_get_draw_buffers(IntType id)
	{
		if (programInfo.contains(id))
			return programInfo[id].drawBuffers;
		return "0";
	}

	StringType shaderpack_get_error()
	{
		return lastError;
	}

	void shaderpack_forget_program(IntType id)
	{
		programInfo.remove(id);
	}

	// Locates the "shaders" folder: accepts the pack folder itself, or a folder that contains "shaders".
	// Also looks one level down for zip extractions that nest the pack in a sub-folder.
	StringType shaderpack_find_shaders_dir(StringType pathStr)
	{
		QDir base(pathStr.QStr());
		if (base.dirName().toLower() == "shaders" && base.exists())
			return base.absolutePath() + "/";
		if (base.exists("shaders"))
			return base.absoluteFilePath("shaders") + "/";
		for (const QString& sub : base.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
		{
			QDir subDir(base.absoluteFilePath(sub));
			if (subDir.exists("shaders"))
				return subDir.absoluteFilePath("shaders") + "/";
		}
		return "";
	}

	// Reads a whole text file from the shaders folder, returns "" when missing (used for shaders.properties).
	StringType shaderpack_read_text(StringType shadersDir, StringType rel)
	{
		std::string out;
		if (ReadPackFile(shadersDir.QStr(), rel.ToStdString(), out))
			return QString::fromStdString(out);
		return "";
	}
}
