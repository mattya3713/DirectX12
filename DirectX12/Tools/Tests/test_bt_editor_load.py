from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / "DirectX12/SourceCode"
EDITOR = SOURCE / "99_Utility/Debug/Imgui/BTTreeEditor.cpp"
MODEL = SOURCE / "99_Utility/BehaviorTree/BTEditorModel.cpp"
LIBRARY = ROOT / "DirectX12/Data/Library"


def definition(source, signature):
    start = source.index(signature)
    begin = source.index("{", start)
    depth, end = 1, begin + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    editor = EDITOR.read_text(encoding="utf-8-sig")
    source = r"""
#include <filesystem>
#include <fstream>
#include <utility>
#include "99_Utility/BehaviorTree/BTEditorModel.h"
READ_JSON
READ_MODEL
int main() {
    nlohmann::json data = {{"keep", 1}};
    if (TryReadJson("missing.json", data) || data["keep"] != 1) return 1;
    { std::ofstream f("bad.json"); f << "{broken"; }
    if (TryReadJson("bad.json", data) || data["keep"] != 1) return 2;
    { std::ofstream f("empty.json"); }
    if (TryReadJson("empty.json", data) || data["keep"] != 1) return 3;
    { std::ofstream f("good.json"); f << "{\"root\":\"new\",\"nodes\":[{\"id\":\"new\",\"type\":\"Action\"}]}"; }
    if (!TryReadJson("good.json", data)) return 4;
    BTTreeModel model{};
    model.RootId = "keep";
    BTNodeDesc node{}; node.Id = "keep"; model.Nodes.push_back(node);
    nlohmann::json bad = {{"root", "new"}, {"nodes", {{{"id", "new"}, {"type", 42}}}}};
    if (TryReadModel(bad, model) || model.RootId != "keep" || model.Nodes.size() != 1 || model.Nodes[0].Id != "keep") return 5;
    if (!TryReadModel(data, model) || model.RootId != "new" || model.Nodes.size() != 1 || model.Nodes[0].Type != "Action") return 6;
    return 0;
}
""".replace("READ_JSON", definition(editor, "bool TryReadJson("))
    source = source.replace("READ_MODEL", definition(editor, "bool TryReadModel("))
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = subprocess.check_output([str(vswhere), "-latest", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
    vsdev = Path(installation) / "Common7/Tools/VsDevCmd.bat"
    with tempfile.TemporaryDirectory(prefix="bt_load_test_", dir=ROOT) as temporary:
        folder = Path(temporary)
        (folder / "test.cpp").write_text(source, encoding="utf-8-sig")
        for config, option in (("debug", "/Od"), ("optimized", "/O2")):
            run = folder / config
            run.mkdir()
            batch = folder / "build.cmd"
            batch.write_text(f'@call "{vsdev}" -no_logo -arch=x64 -host_arch=x64\n@if errorlevel 1 exit /b %errorlevel%\n'
                f'@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /WX {option} /I"{SOURCE}" /I"{LIBRARY}" /Fe:test.exe test.cpp "{MODEL}"\n'
                '@exit /b %errorlevel%\n', encoding="ascii")
            subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=folder, check=True)
            subprocess.run([str(folder / "test.exe")], cwd=run, check=True)
    print("PASS: missing, malformed, empty, wrong-type and valid data (debug/optimized)")
    print("NOT VERIFIED: ImGui interactions, command history, inaccessible files or concurrent writes")


if __name__ == "__main__":
    main()
