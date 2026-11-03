#include "99_Utility/Ragdoll/RagdollDefinition.h"

#include <filesystem>
#include <fstream>

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	const std::filesystem::path file{ std::filesystem::path{ argv[1] } / "ragdoll.json" };
	RagdollDefinition definition{};
	definition.Name = "existing";
	definition.Bones.push_back(RagdollBoneDesc{ "old" });
	{
		std::ofstream out{ file };
		out << R"({"name":"new","bones":{}})";
	}
	if (definition.LoadJson(file)) { return 2; }
	if (definition.Name != "existing" || definition.Bones.size() != 1 || definition.Bones[0].BoneName != "old") { return 3; }
	{
		std::ofstream out{ file };
		out << R"({"name":"new","bones":[{"bone_name":"hip"},{"mass":"invalid"}]})";
	}
	try {
		if (definition.LoadJson(file)) { return 4; }
	}
	catch (...) { return 5; }
	if (definition.Name != "existing" || definition.Bones.size() != 1 || definition.Bones[0].BoneName != "old") { return 6; }
	{
		std::ofstream out{ file };
		out << R"({"name":"new","bones":[{"bone_name":"hip","mass":2.5}]})";
	}
	if (!definition.LoadJson(file) || definition.Name != "new" || definition.Bones.size() != 1 ||
		definition.Bones[0].BoneName != "hip" || definition.Bones[0].Mass != 2.5f) { return 7; }
	return 0;
}
