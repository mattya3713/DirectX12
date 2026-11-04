from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
EDITOR = ROOT / "DirectX12/SourceCode/99_Utility/Debug/Imgui/BTTreeEditor.cpp"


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
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#define IMGUI_JP(x) x
using ImGuiTreeNodeFlags = int;
constexpr int ImGuiTreeNodeFlags_OpenOnArrow = 1, ImGuiTreeNodeFlags_SpanAvailWidth = 2;
constexpr int ImGuiTreeNodeFlags_Leaf = 4, ImGuiTreeNodeFlags_Selected = 8, ImGuiCond_FirstUseEver = 0;
namespace ImGui {
int warnings = 0, nodes = 0, pops = 0;
void TextUnformatted(const char*) { ++warnings; }
void SetNextItemOpen(bool, int) {}
bool TreeNodeEx(const char*, int, const char*, ...) { ++nodes; return true; }
bool IsItemClicked() { return false; }
void TreePop() { ++pops; }
}
struct BTNodeDesc { std::string Id, Type, Name; std::vector<std::string> Children; };
struct Model {
    std::vector<BTNodeDesc> Nodes;
    const BTNodeDesc* Find(const std::string& id) const {
        for (const auto& node : Nodes) if (node.Id == id) return &node;
        return nullptr;
    }
};
class BTTreeEditor {
public:
    Model m_Model;
    std::string m_SelectedId;
    void DrawNodeTree(const std::string&, int, std::vector<std::string_view>&);
};
DRAW_METHOD
int main() {
    BTTreeEditor editor;
    std::vector<std::string_view> path{};
    editor.m_Model.Nodes = {{"a", "Selector", "a", {"a", "b"}}, {"b", "Action", "b", {}}};
    editor.DrawNodeTree("a", 0, path);
    if (ImGui::nodes != 2 || ImGui::warnings != 1 || ImGui::pops != 2 || !path.empty()) return 1;
    ImGui::nodes = ImGui::warnings = ImGui::pops = 0;
    editor.m_Model.Nodes = {{"a", "Selector", "a", {"b", "c"}}, {"b", "Selector", "b", {"d"}},
                            {"c", "Selector", "c", {"d"}}, {"d", "Action", "d", {}}};
    editor.DrawNodeTree("a", 0, path);
    if (ImGui::nodes != 5 || ImGui::warnings != 0 || ImGui::pops != 5 || !path.empty()) return 2;
    return 0;
}
""".replace("DRAW_METHOD", definition(editor, "void BTTreeEditor::DrawNodeTree("))
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = subprocess.check_output([str(vswhere), "-latest", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
    vsdev = Path(installation) / "Common7/Tools/VsDevCmd.bat"
    with tempfile.TemporaryDirectory(prefix="bt_draw_test_", dir=ROOT) as temporary:
        folder = Path(temporary)
        (folder / "test.cpp").write_text(source, encoding="utf-8-sig")
        for option in ("/Od", "/O2"):
            batch = folder / "build.cmd"
            batch.write_text(f'@call "{vsdev}" -no_logo -arch=x64 -host_arch=x64\n@if errorlevel 1 exit /b %errorlevel%\n'
                f'@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /WX {option} /Fe:test.exe test.cpp\n'
                '@exit /b %errorlevel%\n', encoding="ascii")
            subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=folder, check=True)
            subprocess.run([str(folder / "test.exe")], cwd=folder, check=True)
    print("PASS: cycle stops, sibling and shared branch render; stacks balanced (debug/optimized)")
    print("NOT VERIFIED: real ImGui interaction or unusually deep valid trees")


if __name__ == "__main__":
    main()
