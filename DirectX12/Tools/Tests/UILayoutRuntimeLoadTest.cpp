#include <cassert>
#include <filesystem>
#include <fstream>

#include "00_Game/20_UI/UILayoutRuntime.h"

int main(int argc, char** argv)
{
	assert(argc == 2);
	const std::filesystem::path path { argv[1] };
	{
		std::ofstream file { path };
		file << R"({"elements":[{"id":"valid","name":"PlayerHP","width":100}]})";
	}
	UILayoutRuntime runtime {};
	assert(runtime.LoadFromJson(path.string()));
	assert(runtime.IsLoaded() && runtime.GetModel().Find("valid") != nullptr);
	{
		std::ofstream file { path };
		file << R"({"elements":[{"id":"partial"},{"id":"bad","width":"invalid"}]})";
	}
	assert(!runtime.LoadFromJson(path.string()));
	assert(!runtime.IsLoaded() && runtime.GetModel().Elements.empty());
	runtime.LoadDefaultLayout();
	assert(runtime.IsLoaded() && runtime.GetModel().Elements.size() == 2);
	std::filesystem::remove(path);
}
