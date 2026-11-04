#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "10_Ggraphic/30_Asset/Parser/PMXParser.h"
#include "10_Ggraphic/90_Legacy/PMX/VMD/VMDLoader.h"

int main(int argc, char** argv)
{
	if (argc != 3) { return 1; }
	try {
		Model::ModelData model{};
		PMXParser parser{};
		if (!parser.Load(argv[1], model)) { return 2; }
		const VMD::MotionData motion{ VMDLoader::Load(argv[2]) };
		if (model.Bones.size() != 1 || motion.BoneKeyFrames.size() != 1) { return 3; }
		if (motion.BoneKeyFrames.count(model.Bones[0].Name) != 1) { return 4; }
	}
	catch (const std::exception&) { return 5; }
	return 0;
}
