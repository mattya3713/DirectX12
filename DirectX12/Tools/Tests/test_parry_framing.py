from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / "DirectX12/SourceCode/00_Game/60_Combat/CombatCoordinator.cpp"


def definition(source, signature):
    start = source.index(signature)
    begin = source.index("{", start)
    depth, end = 1, begin + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    coordinator = SOURCE.read_text(encoding="utf-8-sig")
    functions = [definition(coordinator, signature) for signature in (
        "bool IsValidFramingSphere(",
        "bool MergeFramingSpheres(",
        "bool BuildParryFramingBounds(",
    )]
    source = r"""
#include <cmath>
#include <limits>
#include <initializer_list>
#include <DirectXMath.h>

// Extracted from the anonymous namespace of CombatCoordinator.cpp.
FUNCTIONS
namespace
{
    bool NearlyEqual(const float a, const float b) noexcept
    {
        return std::fabsf(a - b) <= 1e-4f;
    }

    bool NearlyEqualSphere(const DirectX::XMFLOAT4& a, const DirectX::XMFLOAT4& b) noexcept
    {
        return NearlyEqual(a.x, b.x) && NearlyEqual(a.y, b.y) && NearlyEqual(a.z, b.z) && NearlyEqual(a.w, b.w);
    }

    bool Contains(const DirectX::XMFLOAT4& bounds, const DirectX::XMFLOAT4& sphere) noexcept
    {
        const float dx = sphere.x - bounds.x;
        const float dy = sphere.y - bounds.y;
        const float dz = sphere.z - bounds.z;
        return std::sqrtf(dx * dx + dy * dy + dz * dz) + sphere.w <= bounds.w + 1e-4f;
    }
}

int main()
{
    const float nan = (std::numeric_limits<float>::quiet_NaN)();
    const float inf = (std::numeric_limits<float>::infinity)();
    DirectX::XMFLOAT4 result{};

    // Concentric spheres: the larger sphere is returned as-is.
    {
        const DirectX::XMFLOAT4 a{ 1.0f, 2.0f, 3.0f, 2.0f };
        const DirectX::XMFLOAT4 b{ 1.0f, 2.0f, 3.0f, 1.0f };
        if (!MergeFramingSpheres(a, b, result) || !NearlyEqualSphere(result, a)) { return 1; }
        if (!MergeFramingSpheres(b, a, result) || !NearlyEqualSphere(result, a)) { return 2; }
    }

    // Containment: the enclosing sphere is returned as-is.
    {
        const DirectX::XMFLOAT4 a{ 0.0f, 0.0f, 0.0f, 5.0f };
        const DirectX::XMFLOAT4 b{ 2.0f, 0.0f, 0.0f, 1.0f };
        if (!MergeFramingSpheres(a, b, result)) { return 3; }
        // Result must be the same sphere as the input A.
        if (result.x != a.x || result.y != a.y || result.z != a.z || result.w != a.w) { return 4; }
        if (!MergeFramingSpheres(b, a, result) || result.x != a.x || result.y != a.y || result.z != a.z || result.w != a.w) { return 5; }
    }

    // Distant spheres: the minimal sphere enclosing both is produced.
    {
        const DirectX::XMFLOAT4 a{ 0.0f, 0.0f, 0.0f, 1.0f };
        const DirectX::XMFLOAT4 b{ 4.0f, 0.0f, 0.0f, 1.0f };
        if (!MergeFramingSpheres(a, b, result)) { return 6; }
        if (!NearlyEqualSphere(result, DirectX::XMFLOAT4{ 2.0f, 0.0f, 0.0f, 3.0f })) { return 7; }
        if (!Contains(result, a) || !Contains(result, b)) { return 8; }
        DirectX::XMFLOAT4 aliased = a;
        if (!MergeFramingSpheres(aliased, b, aliased) || !NearlyEqualSphere(aliased, result)) { return 19; }
    }

    // Bounds covering the player before and after the parry shift.
    {
        const DirectX::XMFLOAT4 boss{ 0.0f, 0.0f, 0.0f, 2.0f };
        const DirectX::XMFLOAT4 player{ 5.0f, 0.0f, 0.0f, 1.0f };
        const DirectX::XMFLOAT3 position{ 5.0f, 0.0f, 0.0f };
        const DirectX::XMFLOAT3 target{ 8.0f, 0.0f, 0.0f };
        if (!BuildParryFramingBounds(boss, player, position, target, result)) { return 9; }
        if (!NearlyEqualSphere(result, DirectX::XMFLOAT4{ 3.5f, 0.0f, 0.0f, 5.5f })) { return 10; }
        const DirectX::XMFLOAT4 shifted_player{ 8.0f, 0.0f, 0.0f, 1.0f };
        if (!Contains(result, boss) || !Contains(result, player) || !Contains(result, shifted_player)) { return 11; }
        // Without movement the bounds match the plain boss/player merge.
        if (!BuildParryFramingBounds(boss, player, position, position, result)) { return 12; }
        DirectX::XMFLOAT4 merged{};
        if (!MergeFramingSpheres(boss, player, merged) || !NearlyEqualSphere(result, merged)) { return 13; }
    }

    // NaN, infinity and non-positive radii are rejected.
    {
        const DirectX::XMFLOAT4 valid{ 0.0f, 0.0f, 0.0f, 1.0f };
        const DirectX::XMFLOAT4 nan_center{ nan, 0.0f, 0.0f, 1.0f };
        const DirectX::XMFLOAT4 nan_radius{ 0.0f, 0.0f, 0.0f, nan };
        const DirectX::XMFLOAT4 inf_center{ inf, 0.0f, 0.0f, 1.0f };
        const DirectX::XMFLOAT4 zero_radius{ 0.0f, 0.0f, 0.0f, 0.0f };
        const DirectX::XMFLOAT4 negative_radius{ 0.0f, 0.0f, 0.0f, -1.0f };
        for (const auto& bad : { nan_center, nan_radius, inf_center, zero_radius, negative_radius }) {
            if (IsValidFramingSphere(bad)) { return 14; }
            result = DirectX::XMFLOAT4{ -9.0f, -9.0f, -9.0f, -9.0f };
            if (MergeFramingSpheres(valid, bad, result) || result.x != -9.0f || result.w != -9.0f) { return 15; }
            result = DirectX::XMFLOAT4{ -9.0f, -9.0f, -9.0f, -9.0f };
            if (MergeFramingSpheres(bad, valid, result) || result.x != -9.0f || result.w != -9.0f) { return 16; }
        }
        // A NaN shift target fails the bounds build and leaves Result untouched.
        const DirectX::XMFLOAT4 boss{ 0.0f, 0.0f, 0.0f, 2.0f };
        const DirectX::XMFLOAT4 player{ 5.0f, 0.0f, 0.0f, 1.0f };
        const DirectX::XMFLOAT3 position{ 5.0f, 0.0f, 0.0f };
        const DirectX::XMFLOAT3 nan_target{ nan, 0.0f, 0.0f };
        result = DirectX::XMFLOAT4{ -9.0f, -9.0f, -9.0f, -9.0f };
        if (BuildParryFramingBounds(boss, player, position, nan_target, result) || result.x != -9.0f || result.w != -9.0f) { return 17; }
        if (BuildParryFramingBounds(nan_center, player, position, position, result)) { return 18; }
    }
    return 0;
}
""".replace("FUNCTIONS", "\n\n".join(functions))
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = subprocess.check_output([str(vswhere), "-latest", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
    vsdev = Path(installation) / "Common7/Tools/VsDevCmd.bat"
    with tempfile.TemporaryDirectory(prefix="parry_framing_test_", dir=ROOT) as temporary:
        folder = Path(temporary)
        (folder / "test.cpp").write_text(source, encoding="utf-8-sig")
        for config, option in (("unoptimized", "/Od"), ("optimized", "/O2")):
            run = folder / config
            run.mkdir()
            batch = folder / "build.cmd"
            batch.write_text(f'@call "{vsdev}" -no_logo -arch=x64 -host_arch=x64\n@if errorlevel 1 exit /b %errorlevel%\n'
                f'@cl /nologo /utf-8 /std:c++20 /EHsc /W4 /WX {option} /Fe:test.exe test.cpp\n'
                '@exit /b %errorlevel%\n', encoding="ascii")
            subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=folder, check=True)
            subprocess.run([str(folder / "test.exe")], cwd=run, check=True)
    print("PASS: concentric, containment, distant spheres, same-as-input result, pre/post-shift bounds, NaN and negative radius rejection (unoptimized/optimized)")
    print("NOT VERIFIED: camera framing usage of the bounds, runtime integration in CombatCoordinator")


if __name__ == "__main__":
    main()
