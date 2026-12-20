from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
SOURCE_ROOT = ROOT / "DirectX12/SourceCode"
EDITOR = SOURCE_ROOT / "99_Utility/Debug/Imgui/ActionTimelineEditor.cpp"
HEADER = EDITOR.with_suffix(".h")
LIBRARY = ROOT / "DirectX12/Data/Library"
WRITER = SOURCE_ROOT / "99_Utility/FileManager/JsonFileWriter.h"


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
    helper_defs = "\n".join(
        definition(editor, sig)
        for sig in (
            "const ActionTimelineSettings::StateDescriptor* ActionTimelineEditor::CurrentStateDescriptor()",
            "bool ActionTimelineEditor::HasStateCapability(",
            "bool ActionTimelineEditor::IsDodge()",
            "bool ActionTimelineEditor::IsExtendedState()",
            "bool ActionTimelineEditor::SaveSelected()",
        )
    )
    source = r"""
#define NOMINMAX
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
#include "json/json.hpp"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"
#include "WRITER_PATH"
CombatTuningData& CombatTuning::Get() noexcept { static CombatTuningData data{}; return data; }
namespace FileManager { bool JsonSave(const std::filesystem::path&, const nlohmann::json&); }
class ActionTimelineEditor {
public:
DECLARATIONS
PlayerState::eID m_SelectedState = PlayerState::eID::AttackCombo_0;
std::string m_SelectedFile;
std::filesystem::path m_SelectedPath;
SettingsData m_Data{};
SettingsData m_SavedData{};
std::string m_ClipName;
std::string m_SavedClipName;
bool m_IsLoadFailed = false;
const ActionTimelineSettings::StateDescriptor* CurrentStateDescriptor() const noexcept;
bool HasStateCapability(ActionTimelineSettings::StateCapability Capability) const noexcept;
bool IsDodge() const noexcept;
bool IsExtendedState() const noexcept;
bool SaveSelected();
};
bool fail_save = false;
bool FileManager::JsonSave(const std::filesystem::path& path, const nlohmann::json& data) {
    return !fail_save && JsonFileWriter::Write(path, data);
}
HELPER_DEFS
int main() {
    ActionTimelineEditor editor;
    editor.m_SelectedPath = "absent.json";
    editor.m_Data.ComboEndTime = -1.0f;
    editor.m_Data.Windows = {{2.0f, 1.0f}};
    if (editor.SaveSelected() || editor.m_Data.ComboEndTime != -1.0f || editor.m_Data.Windows[0].Start != 2.0f) return 1;
    { std::ofstream file("target.json"); file << "{\"AnimationSpeed\":2.5,\"UnknownKey\":99}"; }
    editor.m_SelectedPath = "target.json";
    editor.m_Data.Tracks.Speed = 2.5f;
    editor.m_SavedData.Tracks.Speed = 2.5f;
    fail_save = true;
    if (editor.SaveSelected() || editor.m_Data.ComboEndTime != -1.0f || editor.m_Data.Windows[0].Start != 2.0f) return 2;
    fail_save = false;
    if (!editor.SaveSelected() || editor.m_Data.ComboEndTime != 0.1f) return 3;
    {
        std::ifstream file("target.json");
        auto saved = nlohmann::json::parse(file);
        if (saved["AnimationSpeed"] != 2.5 || saved["UnknownKey"] != 99 || saved["ColliderWindows"].size() != 1) return 4;
        const auto window = saved["ColliderWindows"][0];
        if (window["start"].get<float>() + window["duration"].get<float>() > editor.m_Data.ComboEndTime) return 5;
    }

    // Attack 3rd's 0.001s (1ms) windows must be preserved without clamping up to 0.01s.
    {
        std::ofstream file("AttackCombo_2.json");
        file << "{\"AnimationSpeed\":4.0,\"ComboStartTime\":0.5,\"MinComboTransTime\":0.7,\"ComboEndTime\":1.4,"
                "\"ColliderWindows\":[{\"start\":0.30,\"duration\":0.001},{\"start\":0.55,\"duration\":0.001}]}";
    }
    editor.m_SelectedState = PlayerState::eID::AttackCombo_2;
    editor.m_SelectedPath = "AttackCombo_2.json";
    editor.m_ClipName = "player_attack3";
    editor.m_Data = ActionTimelineEditor::SettingsData{};
    editor.m_Data.ComboStartTime = 0.5f;
    editor.m_Data.MinComboTransTime = 0.7f;
    editor.m_Data.ComboEndTime = 1.4f;
    editor.m_Data.Tracks.Clip = "player_attack3";
    editor.m_Data.Tracks.Speed = 4.5f;
    editor.m_Data.Windows = {{0.30f, 0.001f}, {0.55f, 0.001f}};
    editor.m_Data.Sword.RightRadiusScale = 2.0f;
    editor.m_Data.Sword.LeftRadiusScale = 0.5f;
    if (!editor.SaveSelected()) return 6;
    {
        std::ifstream file("AttackCombo_2.json");
        auto saved = nlohmann::json::parse(file);
        if (std::abs(saved["ColliderWindows"][0]["duration"].get<float>() - 0.001f) > 1e-6f ||
            std::abs(saved["ColliderWindows"][1]["duration"].get<float>() - 0.001f) > 1e-6f) return 7;
        if (saved["RightSwordRadiusScale"] != 2.0f || saved["LeftSwordRadiusScale"] != 0.5f) return 8;
    }

    // Corrupt JSON must never be overwritten.
    { std::ofstream file("corrupt.json"); file << "{not valid json"; }
    editor.m_SelectedPath = "corrupt.json";
    if (editor.SaveSelected()) return 9;
    {
        std::ifstream file("corrupt.json");
        std::string raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (raw != "{not valid json") return 10;
    }
    return 0;
}
""".replace("WRITER_PATH", WRITER.as_posix()).replace("DECLARATIONS", "\n".join(declarations)).replace("HELPER_DEFS", helper_defs)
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
                f'@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /WX {option} /I"{SOURCE_ROOT}" /I"{LIBRARY}" /Fe:test.exe test.cpp\n'
                '@exit /b %errorlevel%\n', encoding="ascii")
            subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=folder, check=True)
            subprocess.run([str(folder / "test.exe")], cwd=run, check=True)
    print("PASS: missing target, simulated save failure, 1ms window preservation, corrupt JSON protection, and retained fields (debug/optimized)")
    print("NOT VERIFIED: UI, concurrent edits, real disk-full/write interruption")


if __name__ == "__main__":
    main()
