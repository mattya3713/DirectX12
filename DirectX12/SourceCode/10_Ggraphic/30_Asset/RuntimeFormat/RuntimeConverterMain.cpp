#include "RuntimeConverter.h"

#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

	void PrintUsage()
	{
		std::cerr << "Usage:\n"
			"  RuntimeConverter.exe x <input.x> <output-directory>\n"
			"  RuntimeConverter.exe pmx <input.pmx> <input.vmd> <output-directory>\n"
			"  RuntimeConverter.exe xstatic <input.x> <output-directory> [material-directory]\n";
	}

	int PrintFailure(const std::string& Message)
	{
		std::cerr << "Error: " << Message << '\n';
		return 1;
	}

	// 実行ファイルの配置からプロジェクトのモデルディレクトリを探す.
	std::filesystem::path FindModelDirectory(const char* p_Executable)
	{
		std::vector<std::filesystem::path> starts;
		std::filesystem::path fallback_model_directory;
		std::error_code error;
		const std::filesystem::path executable_path = std::filesystem::absolute(p_Executable, error);
		if (!error)
		{
			starts.push_back(executable_path.parent_path());
		}
		starts.push_back(std::filesystem::current_path(error));
		for (const std::filesystem::path& start : starts)
		{
			std::filesystem::path directory = start;
			while (!directory.empty())
			{
				const std::filesystem::path model_directory = directory / "Data" / "Model";
				if (std::filesystem::is_regular_file(directory / "RuntimeConverter.vcxproj", error) &&
					std::filesystem::is_directory(model_directory, error))
				{
					return model_directory;
				}
				if (std::filesystem::is_directory(model_directory, error))
				{
					if (fallback_model_directory.empty())
					{
						fallback_model_directory = model_directory;
					}
				}
				const std::filesystem::path parent = directory.parent_path();
				if (parent == directory)
				{
					break;
				}
				directory = parent;
			}
		}
		return fallback_model_directory;
	}

	/**********************************************************
	* @brief     : 指定した拡張子の入力ファイルを再帰的に探す.
	* @param[in] : Directory 探索するディレクトリ.
	* @param[in] : Extension 対象の拡張子.
	* @param[out]: Error     探索に失敗した理由.
	* @return    : std::vector<std::filesystem::path> 見つかったファイル.
	**********************************************************/
	std::vector<std::filesystem::path> FindFiles(const std::filesystem::path& Directory,
		const std::string& Extension, std::error_code& Error)
	{
		const auto status = std::filesystem::status(Directory, Error);
		if (status.type() == std::filesystem::file_type::not_found)
		{
			// XまたはPMXの入力ディレクトリが無い構成も扱う.
			Error.clear();
			return {};
		}
		if (Error) { return {}; }
		if (!std::filesystem::is_directory(status))
		{
			Error = std::make_error_code(std::errc::not_a_directory);
			return {};
		}

		std::vector<std::filesystem::path> files{};
		const auto lowercase = [](unsigned char Character) {
			return static_cast<char>(std::tolower(Character));
		};
		std::string expected_extension{ Extension };
		std::transform(expected_extension.begin(), expected_extension.end(), expected_extension.begin(), lowercase);

		std::filesystem::recursive_directory_iterator it{ Directory, Error };
		const std::filesystem::recursive_directory_iterator end{};
		for (; !Error && it != end; it.increment(Error))
		{
			const bool is_file = it->is_regular_file(Error);
			if (Error) { return {}; }
			if (!is_file) { continue; }

			std::string actual_extension{ it->path().extension().string() };
			std::transform(actual_extension.begin(), actual_extension.end(), actual_extension.begin(), lowercase);
			if (actual_extension == expected_extension) { files.push_back(it->path()); }
		}
		if (Error) { return {}; }
		return files;
	}

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/11.
	* @brief     : 一括変換の作業ディレクトリを管理する.
	**********************************************************************************/
	class ConversionWorkspace final
	{
	public:
		/**********************************************************
		* @brief     : 出力先と同じボリュームに作業ディレクトリを作る.
		* @param[in] : Directory 出力先の親ディレクトリ.
		* @param[out]: Error     作成に失敗した理由.
		**********************************************************/
		ConversionWorkspace(const std::filesystem::path& Directory, std::error_code& Error)
			: m_Path         {}
			, m_RemoveOnExit { true }
		{
			const auto time = std::chrono::steady_clock::now().time_since_epoch().count();
			auto candidate = Directory / (".runtime-converter-" + std::to_string(GetCurrentProcessId()) +
				"-" + std::to_string(time));
			if (std::filesystem::create_directory(candidate, Error))
			{
				m_Path = std::move(candidate);
			}
			else if (!Error)
			{
				Error = std::make_error_code(std::errc::file_exists);
			}
		}

		~ConversionWorkspace() noexcept
		{
			if (!m_RemoveOnExit || m_Path.empty()) { return; }
			std::error_code error{};
			std::filesystem::remove_all(m_Path, error);
		}

		ConversionWorkspace(const ConversionWorkspace&) = delete;
		ConversionWorkspace& operator=(const ConversionWorkspace&) = delete;

		// 復元できなかった出力を作業先に残す.
		void KeepFiles() noexcept { m_RemoveOnExit = false; }

		// 変換の作業先を取得する.
		const std::filesystem::path& GetPath() const noexcept { return m_Path; }

	private:
		std::filesystem::path m_Path;         // この変換だけが使う作業ディレクトリ.
		bool                  m_RemoveOnExit; // 終了時に作業ディレクトリを削除するか.
	};

	// 出力先の変更と、失敗時に戻すための退避先.
	struct OutputChange
	{
		std::filesystem::path Source;      // 新しいファイル. 空なら旧ファイルの削除.
		std::filesystem::path Destination; // 出力先.
		std::filesystem::path Backup;      // 置き換える既存ファイルの退避先.
		bool BackedUp;                     // 既存ファイルを退避したか.
		bool Published;                    // 新しいファイルを配置したか.
	};

	// 今回生成したファイルと、その出力先を集める.
	bool CollectGeneratedFiles(const std::filesystem::path& Workspace,
		const std::filesystem::path& MaterialDirectory, const std::filesystem::path& SkinDirectory,
		const std::filesystem::path& ClipDirectory, std::vector<OutputChange>& OutChanges)
	{
		std::error_code error{};
		std::filesystem::directory_iterator it{ Workspace, error };
		const std::filesystem::directory_iterator end{};
		for (; !error && it != end; it.increment(error))
		{
			if (!it->is_regular_file(error)) { continue; }

			const auto extension{ it->path().extension() };
			const std::filesystem::path* p_directory{};
			if (extension == ".mmat") { p_directory = &MaterialDirectory; }
			else if (extension == ".mskn") { p_directory = &SkinDirectory; }
			else if (extension == ".mclp") { p_directory = &ClipDirectory; }
			else { continue; }

			auto destination = *p_directory / it->path().filename();
			if (extension == ".mmat" && std::filesystem::is_regular_file(destination, error)) { continue; }
			if (error == std::errc::no_such_file_or_directory) { error.clear(); }
			if (error) { return false; }

			OutChanges.push_back({ it->path(), std::move(destination), {}, false, false });
		}
		return !error;
	}

	// 既存マテリアルを次の変換の共有候補として作業先へ反映する.
	bool CopyMaterialsToConversionDirectory(const std::filesystem::path& MaterialDirectory,
		const std::filesystem::path& ConversionDirectory)
	{
		std::error_code error;
		std::filesystem::directory_iterator it{ MaterialDirectory, error };
		if (error) { return false; }
		const std::filesystem::directory_iterator end{};
		for (; it != end; it.increment(error))
		{
			const auto& entry = *it;
			const bool is_file = entry.is_regular_file(error);
			if (error) { return false; }
			if (is_file && entry.path().extension() == ".mmat")
			{
				const std::filesystem::path destination = ConversionDirectory / entry.path().filename();
				const bool exists = std::filesystem::exists(destination, error);
				if (error) { return false; }
				if (!exists)
				{
					std::filesystem::copy_file(entry.path(), destination, std::filesystem::copy_options::skip_existing, error);
					if (error) return false;
				}
			}
		}
		return !error;
	}

	// 今回生成しなかった旧クリップを削除対象に加える.
	bool CollectObsoleteClips(const std::filesystem::path& Directory, std::vector<OutputChange>& OutChanges)
	{
		std::error_code error{};
		std::filesystem::directory_iterator it{ Directory, error };
		const std::filesystem::directory_iterator end{};
		for (; !error && it != end; it.increment(error))
		{
			if (!it->is_regular_file(error) || it->path().extension() != ".mclp") { continue; }

			const auto& path = it->path();
			const bool generated = std::any_of(OutChanges.begin(), OutChanges.end(),
				[&path](const OutputChange& Change) { return Change.Destination == path; });
			if (!generated) { OutChanges.push_back({ {}, path, {}, false, false }); }
		}
		return !error;
	}

	// 既存ファイルを退避し、出力の更新に失敗したら逆順に戻す.
	bool PublishOutputChanges(ConversionWorkspace& Workspace, std::vector<OutputChange>& Changes)
	{
		std::error_code error{};
		const auto backup_directory = Workspace.GetPath() / "backup";
		if (!std::filesystem::create_directory(backup_directory, error)) { return false; }

		// 出力の変更前に、退避が必要なパスを確定する.
		for (auto& change : Changes)
		{
			const bool exists = std::filesystem::exists(change.Destination, error);
			if (error) { return false; }
			if (!exists) { continue; }
			if (!std::filesystem::is_regular_file(change.Destination, error)) { return false; }

			const auto backup_group = backup_directory / change.Destination.parent_path().filename();
			std::filesystem::create_directories(backup_group, error);
			if (error) { return false; }
			change.Backup = backup_group / change.Destination.filename();
		}

		// 作業先も出力先も同じボリュームにある. 移動先の既存ファイルは上書きしない.
		bool failed{ false };
		for (auto& change : Changes)
		{
			if (!change.Backup.empty())
			{
				if (!MoveFileW(change.Destination.c_str(), change.Backup.c_str())) { failed = true; break; }
				change.BackedUp = true;
			}
			if (!change.Source.empty())
			{
				if (!MoveFileW(change.Source.c_str(), change.Destination.c_str())) { failed = true; break; }
				change.Published = true;
			}
		}
		if (!failed) { return true; }

		bool restored{ true };
		for (auto it = Changes.rbegin(); it != Changes.rend(); ++it)
		{
			if (it->Published && !MoveFileW(it->Destination.c_str(), it->Source.c_str())) { restored = false; }
			if (it->BackedUp && !MoveFileW(it->Backup.c_str(), it->Destination.c_str())) { restored = false; }
		}
		if (!restored)
		{
			// 復元できなかった退避ファイルをデストラクタで削除しない.
			Workspace.KeepFiles();
			std::wcerr << L"Error: some output files could not be restored. Backup: " << Workspace.GetPath().native() << L'\n';
		}
		return false;
	}

	// 指定した出力階層に存在する生成ファイルを標準出力へ列挙する.
	void PrintGeneratedFiles(const std::filesystem::path& OutputDirectory)
	{
		std::error_code error;
		for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(OutputDirectory, error))
		{
			if (entry.is_regular_file(error))
			{
				const std::string extension = entry.path().extension().string();
				if (extension == ".mskn" || extension == ".mclp" || extension == ".mmat")
				{
					std::cout << "  " << entry.path().lexically_relative(OutputDirectory).string() << '\n';
				}
			}
		}
	}

	// プロジェクト内のX/PMX/VMDを走査してランタイム形式へ変換する.
	int ConvertProject(const char* p_Executable)
	{
		const std::filesystem::path model_directory = FindModelDirectory(p_Executable);
		if (model_directory.empty())
		{
			return PrintFailure("Data\\Model directory was not found relative to the executable.");
		}
		const std::filesystem::path x_directory = model_directory / "X";
		const std::filesystem::path pmx_directory = model_directory / "PMX";
		const std::filesystem::path mmdl_directory = model_directory / "mmdl";
		const std::filesystem::path mskin_directory = mmdl_directory / "mskin";
		const std::filesystem::path mstc_directory = mmdl_directory / "mstc";
		const std::filesystem::path mmat_directory = mmdl_directory / "mmat";
		std::error_code error;
		// 入力をすべて確認してから生成済みクリップを削除する.
		const auto x_files = FindFiles(x_directory, ".x", error);
		if (error) { return PrintFailure(x_directory.string() + ": " + error.message()); }
		const auto pmx_files = FindFiles(pmx_directory, ".pmx", error);
		if (error) { return PrintFailure(pmx_directory.string() + ": " + error.message()); }
		if (x_files.empty() && pmx_files.empty())
		{
			return PrintFailure("No usable X or PMX assets were converted.");
		}

		struct PmxInput
		{
			std::filesystem::path Model;
			std::vector<std::filesystem::path> Motions;
		};
		std::vector<PmxInput> pmx_inputs{};
		pmx_inputs.reserve(pmx_files.size());
		for (const auto& input : pmx_files)
		{
			const auto directory = input.parent_path();
			auto motions = FindFiles(directory, ".vmd", error);
			if (error) { return PrintFailure(directory.string() + ": " + error.message()); }
			if (motions.empty()) { motions.emplace_back(); }
			pmx_inputs.push_back({ input, std::move(motions) });
		}

		for (const auto& directory : { mskin_directory, mstc_directory, mmat_directory })
		{
			std::filesystem::create_directories(directory, error);
			if (error) {
				return PrintFailure("runtime output directories could not be created.");
			}
		}
		{
			ConversionWorkspace workspace{ mmdl_directory, error };
			if (error) { return PrintFailure("conversion workspace could not be created: " + error.message()); }

			const std::filesystem::path& work_directory = workspace.GetPath();
			// 既存の共有マテリアルを候補にし、変換結果は作業先へ書く.
			if (!CopyMaterialsToConversionDirectory(mmat_directory, work_directory))
			{
				return PrintFailure("existing material candidates could not be prepared.");
			}

			bool failed = false;
			const auto report_conversion = [&failed](const std::string& Input, const RuntimeConverter::ConversionResult& Result) {
				for (const std::string& warning : Result.Warnings) { std::cerr << "Warning: " << warning << '\n'; }
				if (!Result.Success)
				{
					std::cerr << "Error: " << Input << ": " << Result.Error << '\n';
					failed = true;
					return;
				}
				std::cout << "Converted: " << Input << '\n';
			};

			for (const std::filesystem::path& input : x_files)
			{
				report_conversion(input.string(), RuntimeConverter::ConvertX(input, work_directory));
			}
			for (const PmxInput& pmx : pmx_inputs)
			{
				for (const std::filesystem::path& vmd : pmx.Motions)
				{
					report_conversion(pmx.Model.string() + " + " + vmd.string(),
						RuntimeConverter::ConvertPmx(pmx.Model, vmd, work_directory));
				}
			}
			if (failed) { return 1; }

			// 全入力の変換が済んでから、差し替えと旧クリップの削除をまとめて適用する.
			std::vector<OutputChange> changes{};
			if (!CollectGeneratedFiles(work_directory, mmat_directory, mskin_directory, mstc_directory, changes) ||
				!CollectObsoleteClips(mskin_directory, changes) || !CollectObsoleteClips(mstc_directory, changes) ||
				!PublishOutputChanges(workspace, changes))
			{
				return PrintFailure("generated files could not be placed in mmdl.");
			}
		}

		std::cout << "Generated files:\n";
		PrintGeneratedFiles(mmdl_directory);
		return 0;
	}

}

int main(int ArgumentCount, char** p_Arguments)
{
	if (ArgumentCount == 1)
	{
		return ConvertProject(p_Arguments[0]);
	}
	if (std::string(p_Arguments[1]) == "--help" || std::string(p_Arguments[1]) == "-h")
	{
		PrintUsage();
		return 0;
	}

	std::filesystem::path input_path;
	std::filesystem::path output_directory;
	RuntimeConverter::ConversionResult result;
	const std::string mode = p_Arguments[1];
	if (mode == "x" && ArgumentCount == 4)
	{
		input_path = p_Arguments[2];
		output_directory = p_Arguments[3];
		if (!std::filesystem::is_regular_file(input_path)) return PrintFailure("入力Xファイルが存在しません。");
		result = RuntimeConverter::ConvertX(input_path, output_directory);
	}
	else if (mode == "pmx" && ArgumentCount == 5)
	{
		input_path = p_Arguments[2];
		output_directory = p_Arguments[4];
		if (!std::filesystem::is_regular_file(input_path) || !std::filesystem::is_regular_file(p_Arguments[3])) return PrintFailure("入力PMX/VMDファイルが存在しません。");
		result = RuntimeConverter::ConvertPmx(input_path, p_Arguments[3], output_directory);
	}
	else if (mode == "xstatic" && (ArgumentCount == 4 || ArgumentCount == 5))
	{
		input_path = p_Arguments[2];
		output_directory = p_Arguments[3];
		const std::filesystem::path material_directory = (ArgumentCount == 5) ? std::filesystem::path(p_Arguments[4]) : std::filesystem::path{};
		if (!std::filesystem::is_regular_file(input_path)) return PrintFailure("入力Xファイルが存在しません。");
		result = RuntimeConverter::ConvertXStatic(input_path, output_directory, material_directory);
		for (const std::string& warning : result.Warnings)
		{
			std::cerr << "Warning: " << warning << '\n';
		}
		if (!result.Success)
		{
			return PrintFailure(result.Error.empty() ? "変換に失敗しました。" : result.Error);
		}
		std::cout << "Converted(static): " << input_path.string() << '\n';
		for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(output_directory))
		{
			if (entry.is_regular_file() && entry.path().extension() == ".mstc")
			{
				std::cout << "  " << entry.path().filename().string() << '\n';
			}
		}
		return 0;
	}
	else
	{
		PrintUsage();
		return 1;
	}

	for (const std::string& warning : result.Warnings)
	{
		std::cerr << "Warning: " << warning << '\n';
	}
	if (!result.Success)
	{
		return PrintFailure(result.Error.empty() ? "変換に失敗しました。" : result.Error);
	}

	std::cout << "Converted files:\n";
	for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(output_directory))
	{
		if (entry.is_regular_file() && (entry.path().extension() == ".mskn" || entry.path().extension() == ".mmat" || entry.path().extension() == ".mclp"))
		{
			std::cout << "  " << entry.path().filename().string() << '\n';
		}
	}
	return 0;
}
