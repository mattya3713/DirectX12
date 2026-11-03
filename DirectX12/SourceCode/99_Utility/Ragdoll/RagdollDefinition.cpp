#include "RagdollDefinition.h"

#include <utility>

#include "99_Utility/FileManager/FileManager.h"

// JSONへ保存する.
bool RagdollDefinition::SaveJson(const std::filesystem::path& FilePath) const
{
	nlohmann::json bones = nlohmann::json::array();
	for (const RagdollBoneDesc& bone : Bones)
	{
		bones.push_back({
			{"bone_name",    bone.BoneName},
			{"parent_index", bone.ParentIndex},
			{"mass",         bone.Mass},
			{"collider_half", { bone.ColliderHalf.x, bone.ColliderHalf.y, bone.ColliderHalf.z }},
			{"local_offset",  { bone.LocalOffset.x, bone.LocalOffset.y, bone.LocalOffset.z }},
		});
	}

	nlohmann::json out{};
	out["name"]  = Name;
	out["bones"] = std::move(bones);

	return FileManager::JsonSave(FilePath, out);
}

// JSONから読み込む.
bool RagdollDefinition::LoadJson(const std::filesystem::path& FilePath)
{
	const nlohmann::json data = FileManager::JsonLoad(FilePath);
	if (!data.is_object() || data.empty()) { return false; }

	if (!data.contains("bones") || !data["bones"].is_array()) { return false; }

	// 全ボーンを読み込んでから現在の定義を更新する.
	RagdollDefinition loaded{};
	try
	{
		loaded.Name = data.value("name", "");
		for (const nlohmann::json& entry : data["bones"])
		{
			RagdollBoneDesc bone{};
			bone.BoneName = entry.value("bone_name", "");

			if (entry.contains("parent_index")) { bone.ParentIndex = entry.value("parent_index", -1); }
			bone.Mass = entry.value("mass", 1.0f);

			if (entry.contains("collider_half") && entry["collider_half"].is_array() && entry["collider_half"].size() >= 3)
			{
				bone.ColliderHalf = { entry["collider_half"][0], entry["collider_half"][1], entry["collider_half"][2] };
			}
			if (entry.contains("local_offset") && entry["local_offset"].is_array() && entry["local_offset"].size() >= 3)
			{
				bone.LocalOffset = { entry["local_offset"][0], entry["local_offset"][1], entry["local_offset"][2] };
			}

			loaded.Bones.push_back(std::move(bone));
		}
	}
	catch (const nlohmann::json::exception&)
	{
		return false;
	}
	if (loaded.Bones.empty()) { return false; }

	Name = std::move(loaded.Name);
	Bones = std::move(loaded.Bones);
	return true;
}

// Boss撃破用のサンプル定義(ボーン名は実機骨格確認後に調整).
RagdollDefinition RagdollDefinition::CreateBossDefault()
{
	RagdollDefinition definition{};
	definition.Name = "boss_default";

	const auto add_bone = [&definition](int ParentIndex, const char* pName, float Mass) {
		RagdollBoneDesc bone{};
		bone.BoneName    = pName;
		bone.ParentIndex = ParentIndex;
		bone.Mass        = Mass;
		definition.Bones.push_back(std::move(bone));
	};

	add_bone(-1, "hips",  8.0f);
	add_bone(0,   "spine", 5.0f);
	add_bone(1,   "head",  3.0f);
	add_bone(1,   "arm_l", 1.5f);
	add_bone(1,   "arm_r", 1.5f);
	add_bone(0,   "leg_l", 2.5f);
	add_bone(0,   "leg_r", 2.5f);

	return definition;
}
