#include "10_Ggraphic/30_Asset/Parser/XParser.h"

#include <fstream>
#include <stdexcept>
#include <string>
#include <type_traits>

static_assert(std::is_nothrow_move_assignable_v<Model::ModelData>);
static_assert(std::is_nothrow_move_assignable_v<XSkeleton::SkeletalData>);

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	const std::string path{ argv[1] };
	{
		std::ofstream file{ path };
		if (!file) { return 2; }
		file << "xof 0303txt 0032\nMesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; }\n";
		file.close();
		if (file.fail()) { return 3; }
	}
	XParser parser{};
	Model::ModelData model{};
	XSkeleton::SkeletalData skeleton{};
	if (!parser.LoadSkeletal(path, model, skeleton) || model.Vertices.size() != 3) { return 4; }
	if (!parser.LoadSkeletal(path, model, skeleton) || model.Vertices.size() != 3 || model.Indices.size() != 3) { return 5; }
	try {
		parser.LoadSkeletal(path + ".missing", model, skeleton);
		return 6;
	}
	catch (const std::runtime_error&) {
		if (model.Vertices.size() != 3 || model.Indices.size() != 3) { return 7; }
	}
	return 0;
}
