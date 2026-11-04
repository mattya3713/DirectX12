#include <crtdbg.h>
#include <cstdlib>
#include <windows.h>

#include "../../SourceCode/10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormatIO.h"

int main()
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);

	RuntimeFormat::MmatData material{};
	material.BaseColorTexturePath = "test.png";
	RuntimeFormat::MmatData read_material{};
	if (!RuntimeFormatIO::WriteMmat("material.mmat", material) ||
		!RuntimeFormatIO::ReadMmat("material.mmat", read_material) ||
		read_material.BaseColorTexturePath != material.BaseColorTexturePath) { return 1; }

	RuntimeFormat::MstcData mesh{};
	mesh.Vertices.resize(3);
	mesh.Indices = { 0, 1, 2 };
	mesh.MaterialPath = "material.mmat";
	RuntimeFormat::MstcData read_mesh{};
	if (!RuntimeFormatIO::WriteMstc("mesh.mstc", mesh) ||
		!RuntimeFormatIO::ReadMstc("mesh.mstc", read_mesh) ||
		read_mesh.Indices != mesh.Indices || read_mesh.MaterialPath != mesh.MaterialPath) { return 2; }

	RuntimeFormat::MclpData clip{};
	clip.ClipName = "test";
	clip.Duration = 1.5f;
	RuntimeFormat::MclpData read_clip{};
	if (!RuntimeFormatIO::WriteMclp("clip.mclp", clip) ||
		!RuntimeFormatIO::ReadMclp("clip.mclp", read_clip) ||
		read_clip.ClipName != clip.ClipName || read_clip.Duration != clip.Duration) { return 3; }

	if (RuntimeFormatIO::WriteMmat("missing_directory/material.mmat", material)) { return 4; }
	RuntimeFormat::MsknData skin{};
	RuntimeFormat::MsknData read_skin{};
	if (!RuntimeFormatIO::WriteMskn("skin.mskn", skin) ||
		!RuntimeFormatIO::ReadMskn("skin.mskn", read_skin) ||
		read_skin.FrontCompositeOpacity != skin.FrontCompositeOpacity) { return 5; }

	RuntimeFormat::MstcData empty_mesh{};
	if (!RuntimeFormatIO::WriteMstc("empty.mstc", empty_mesh) ||
		!RuntimeFormatIO::ReadMstc("empty.mstc", read_mesh) ||
		!read_mesh.MaterialPath.empty()) { return 6; }
	RuntimeFormat::MclpData empty_clip{};
	if (!RuntimeFormatIO::WriteMclp("empty.mclp", empty_clip) ||
		!RuntimeFormatIO::ReadMclp("empty.mclp", read_clip) ||
		!read_clip.ClipName.empty()) { return 7; }
	return 0;
}
