// シェーダー資産契約テスト(スタンドアロン. ゲーム本体には含まない).
// ビルド方法: cl /nologo /EHsc /std:c++20 /utf-8 /W4 tests\ShaderAssetContractTest.cpp /Fe:tests\ShaderAssetContractTest.exe
// 実行場所: DirectX12\
//
// 2026-08-24、PostProcess用シェーダー2ファイルが未コミットのまま別チェックアウトで
// 欠け、MainScene生成中のCompileShaderFromFile失敗→MyAssert(std::runtime_error)が
// 未捕捉のまま起動即クラッシュした(smoke-test.ps1新設のきっかけになった事故)。
// 同じ事故を起動前に潰すため、ソースから参照されるData/Shader配下の実在と、
// 資産側のコミット漏れをここで検証する。
//
// 確認内容:
// 1. 事故で欠落したPostProcess 2ファイルが存在する(回帰アンカー)
// 2. SourceCode内のシェーダーパス文字列が全て実ファイルを指す(90_Legacyは死にコードなので警告のみ)
// 3. Data/Shader内の#include "..."がそのファイルのフォルダ基準で解決できる
// 4. Data/Shader配下にgit未追跡ファイルがない(ローカルだけで完結する資産を作らない)

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

	namespace fs = std::filesystem;

	int g_CheckCount = 0;

	void Check(bool Condition, const std::string& Label)
	{
		++g_CheckCount;
		if (!Condition)
		{
			std::cerr << "FAILED: " << Label << '\n';
			std::exit(1);
		}
	}

	// パス文字列を"/"区切りに統一する(ソース中は"Data\\Shader\\X.hlsl"表記ゆれ).
	std::string ToSlash(std::string Path)
	{
		std::replace(Path.begin(), Path.end(), '\\', '/');
		for (std::size_t pos = Path.find("//"); pos != std::string::npos; pos = Path.find("//"))
		{
			Path.erase(pos, 1);
		}
		return Path;
	}

	bool IsShaderPath(const std::string& Normalized)
	{
		return Normalized.rfind("Data/", 0) == 0
			&& Normalized.find("/Shader/") != std::string::npos
			&& (Normalized.ends_with(".hlsl") || Normalized.ends_with(".hlsli"));
	}

	// 1行から"..."リテラルの中身を全部取り出す(パスに\"は出ないので素直な走査で足りる).
	std::vector<std::string> ExtractLiterals(const std::string& Line)
	{
		std::vector<std::string> out;
		std::size_t begin = Line.find('"');
		while (begin != std::string::npos)
		{
			const std::size_t end = Line.find('"', begin + 1);
			if (end == std::string::npos) { break; }
			out.push_back(Line.substr(begin + 1, end - begin - 1));
			begin = Line.find('"', end + 1);
		}
		return out;
	}

	std::string ReadFileText(const fs::path& Path)
	{
		std::ifstream in(Path, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
	}

	std::vector<std::string> CollectFiles(const fs::path& Root, const wchar_t* Extension)
	{
		std::vector<std::string> out;
		if (!fs::exists(Root)) { return out; }
		for (const fs::directory_entry& entry : fs::recursive_directory_iterator(
			Root, fs::directory_options::skip_permission_denied))
		{
			if (entry.is_regular_file() && entry.path().extension() == Extension)
			{
				out.push_back(ToSlash(entry.path().generic_string()));
			}
		}
		return out;
	}

	bool IsLegacySource(const std::string& SourcePath)
	{
		return SourcePath.find("/90_Legacy/") != std::string::npos;
	}

} // namespace

int main()
{
	// ===== 1. 回帰アンカー: 2026-08-24の起動クラッシュで欠落していた2ファイル =====
	Check(fs::exists("Data/Shader/PostProcess/Vertex.hlsl"), "PostProcess/Vertex.hlsl exists");
	Check(fs::exists("Data/Shader/PostProcess/BrightExtract_PS.hlsl"), "PostProcess/BrightExtract_PS.hlsl exists");

	// ===== 2. ソース参照 → 実ファイル対応 =====
	int live_ref_count = 0;
	for (const std::string& source : CollectFiles("SourceCode", L".cpp"))
	{
		if (IsLegacySource(source)) { continue; }
		std::ifstream in(source);
		std::string line;
		while (std::getline(in, line))
		{
			for (const std::string& literal : ExtractLiterals(line))
			{
				const std::string normalized = ToSlash(literal);
				if (!IsShaderPath(normalized)) { continue; }
				++live_ref_count;
				Check(fs::exists(normalized), source + " -> " + normalized);
			}
		}
	}
	// 参照ゼロは走り方のミス(フォルダ構造変更等)を隠すので失敗扱い.
	Check(live_ref_count > 0, "shader path literals found in SourceCode");

	// 死にコード(90_Legacy)は実在しないData\Shader\Basicを参照し続けているが、
	// どこからも呼ばれないため警告に留める. 生きた参照に昇格したらここはFAILにする.
	int legacy_missing = 0;
	for (const std::string& source : CollectFiles("SourceCode", L".cpp"))
	{
		if (!IsLegacySource(source)) { continue; }
		std::ifstream in(source);
		std::string line;
		while (std::getline(in, line))
		{
			for (const std::string& literal : ExtractLiterals(line))
			{
				const std::string normalized = ToSlash(literal);
				if (!IsShaderPath(normalized)) { continue; }
				if (!fs::exists(normalized))
				{
					++legacy_missing;
					std::cout << "WARN(dead code): " << source << " -> " << normalized << '\n';
				}
			}
		}
	}

	// ===== 3. Data/Shader内の#include解決 =====
	int include_count = 0;
	for (const std::string& shader : CollectFiles("Data/Shader", L".hlsl"))
	{
		std::ifstream in(shader);
		std::string line;
		while (std::getline(in, line))
		{
			std::size_t pos = line.find("#include");
			if (pos == std::string::npos) { continue; }
			pos = line.find('"', pos);
			if (pos == std::string::npos) { continue; }
			const std::size_t end = line.find('"', pos + 1);
			if (end == std::string::npos) { continue; }
			const std::string target = ToSlash(line.substr(pos + 1, end - pos - 1));
			if (target.empty()) { continue; }
			const fs::path resolved = fs::path(shader).parent_path() / fs::path(target);
			++include_count;
			Check(fs::exists(resolved), shader + " include " + target);
		}
	}

	// ===== 4. git未追跡ファイルがないか =====
	// 2026-08-24の事故の直接原因は「ローカルにはあるがコミットされていなかった」こと。
	// 他のチェックアウトで欠ける前にここで弾く。gitが使えない環境ではスキップのみ通知。
	FILE* pipe = _popen("git ls-files -o --exclude-standard Data/Shader", "r");
	if (pipe == nullptr)
	{
		std::cout << "SKIP: git not available, untracked check skipped\n";
	}
	else
	{
		std::vector<std::string> untracked;
		char buf[512] = {};
		while (fgets(buf, sizeof(buf), pipe) != nullptr)
		{
			std::string line(buf);
			while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) { line.pop_back(); }
			if (!line.empty()) { untracked.push_back(ToSlash(line)); }
		}
		const int close_result = _pclose(pipe);
		if (close_result == 0)
		{
			std::string label = "no untracked files under Data/Shader";
			for (const std::string& path : untracked) { label += "\n  untracked: " + path; }
			Check(untracked.empty(), label);
		}
		else
		{
			std::cout << "SKIP: not a git work tree, untracked check skipped\n";
		}
	}

	std::cout << "PASS: ShaderAssetContract (" << g_CheckCount << " checks"
		<< ", refs=" << live_ref_count
		<< ", includes=" << include_count
		<< ", dead_code_warns=" << legacy_missing << ")\n";
	return 0;
}
