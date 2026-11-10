#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeConverter.cpp"

#include <cstring>
#include <string>

int main()
{
	Model::ModelData model{};
	model.Bones.emplace_back();
	model.Bones[0].Name.assign(63, 'a');
	RuntimeFormat::SkinBone bone{};
	if (!MakePmxBone(model, 0, bone)) { return 1; }
	if (std::string(bone.Name) != model.Bones[0].Name) { return 2; }

	model.Bones[0].Name.assign(64, 'b');
	if (MakePmxBone(model, 0, bone)) { return 3; }
	if (bone.Name[0] != 'a') { return 4; }

	model.Bones[0].Name.clear();
	for (int index = 0; index < 32; ++index) { model.Bones[0].Name += "\xC3\xA9"; }
	if (MakePmxBone(model, 0, bone)) { return 5; }
	return 0;
}
