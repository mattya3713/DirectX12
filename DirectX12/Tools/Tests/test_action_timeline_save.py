from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
EDITOR = ROOT / "DirectX12/SourceCode/99_Utility/Debug/Imgui/ActionTimelineEditor.cpp"
HEADER = EDITOR.with_suffix(".h")
LIBRARY = ROOT / "DirectX12/Data/Library"
WRITER = ROOT / "DirectX12/SourceCode/99_Utility/FileManager/JsonFileWriter.h"


def definition(source, signature):
    start = source.index(signature)
    begin = source.index("{", start)
    depth, end = 1, begin + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    header = HEADER.read_text(encoding="utf-8-sig")
    editor = EDITOR.read_text(encoding="utf-8-sig")
    declarations = []
    for signature in ("struct WindowParam", "struct SettingsData", "static bool ClampSettings("):
        body = definition(header, signature)
        declarations.append(body + (";" if signature.startswith("struct") else ""))
    source = r"""
#define NOMINMAX
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>
#include "json/json.hpp"
#include "WRITER_PATH"
namespace FileManager { bool JsonSave(const std::filesystem::path&, const nlohmann::json&); }
class ActionTimelineEditor {
public:
DECLARATIONS
std::filesystem::path m_SelectedPath;
SettingsData m_Data;
bool SaveSelected();
};
bool fail_save = false;
bool FileManager::JsonSave(const std::filesystem::path& path, const nlohmann::json& data) {
    return !fail_save && JsonFileWriter::Write(path, data);
}
SAVE_DEFINITION
int main() {
    ActionTimelineEditor editor;
    editor.m_SelectedPath = "absent.json";
    editor.m_Data.ComboEndTime = -1.0f;
    editor.m_Data.Windows = {{2.0f, 1.0f}};
    if (editor.SaveSelected() || editor.m_Data.ComboEndTime != -1.0f || editor.m_Data.Windows[0].Start != 2.0f) return 1;
    { std::ofstream file("target.json"); file << "{\"AnimationSpeed\":2.5}"; }
    editor.m_SelectedPath = "target.json";
    fail_save = true;
    if (editor.SaveSelected() || editor.m_Data.ComboEndTime != -1.0f || editor.m_Data.Windows[0].Start != 2.0f) return 2;
    fail_save = false;
    if (!editor.SaveSelected() || editor.m_Data.ComboEndTime != 0.1f) return 3;
    std::ifstream file("target.json");
    auto saved = nlohmann::json::parse(file);
    if (saved["AnimationSpeed"] != 2.5 || saved["ColliderWindows"].size() != 1) return 4;
    const auto window = saved["ColliderWindows"][0];
    if (window["start"].get<float>() + window["duration"].get<float>() > editor.m_Data.ComboEndTime) return 5;
    return 0;
}
""".replace("WRITER_PATH", WRITER.as_posix()).replace("DECLARATIONS", "\n".join(declarations))
    source = source.replace("SAVE_DEFINITION", definition(editor, "bool ActionTimelineEditor::SaveSelected()"))
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = subprocess.check_output([str(vswhere), "-latest", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
    vsdev = Path(installation) / "Common7/Tools/VsDevCmd.bat"
    with tempfile.TemporaryDirectory(prefix="timeline_save_test_", dir=ROOT) as temporary:
        folder = Path(temporary)
        (folder / "test.cpp").write_text(source, encoding="utf-8-sig")
        for config, option in (("debug", "/Od"), ("optimized", "/O2")):
            run = folder / config
            run.mkdir()
            batch = folder / "build.cmd"
            batch.write_text(f'@call "{vsdev}" -no_logo -arch=x64 -host_arch=x64\n@if errorlevel 1 exit /b %errorlevel%\n'
                f'@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /WX {option} /I"{LIBRARY}" /Fe:test.exe test.cpp\n'
                '@exit /b %errorlevel%\n', encoding="ascii")
            subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=folder, check=True)
            subprocess.run([str(folder / "test.exe")], cwd=run, check=True)
    print("PASS: missing target, simulated save failure, successful save and retained fields (debug/optimized)")
    print("NOT VERIFIED: UI, concurrent edits, real disk-full/write interruption")


if __name__ == "__main__":
    main()
