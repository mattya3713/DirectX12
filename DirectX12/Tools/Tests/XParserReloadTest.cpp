#include "10_Ggraphic/30_Asset/Parser/XParser.h"

#include <cmath>
#include <fstream>
#include <initializer_list>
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
		file << "xof 0303txt 0032\n"
			"Frame root { Mesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; "
			"SkinWeights { \"root\"; 3; 0,1,2; 1,1,1; "
			"1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1;; } } }\n"
			"AnimationSet motion { Animation { { root } AnimationKey { 2; 1; 0; 3; 1,2,3;; } } }\n"
			"UnknownBlock { NestedBlock { } }\n";
		file.close();
		if (file.fail()) { return 3; }
	}
	// 初回と再読込でメッシュ・骨格・アニメーションを確認する.
	XParser parser{};
	Model::ModelData model{};
	XSkeleton::SkeletalData skeleton{};
	if (!parser.LoadSkeletal(path, model, skeleton) || model.Vertices.size() != 3 ||
		skeleton.Bones.size() != 1 || skeleton.SkinSlots.size() != 1 || skeleton.Clips.size() != 1 ||
		skeleton.Clips[0].BoneAnimations.size() != 1 ||
		skeleton.Clips[0].BoneAnimations[0].PositionKeys.size() != 1 ||
		model.Vertices[0].BoneWeights[0] != 1.0f ||
		skeleton.Clips[0].BoneAnimations[0].PositionKeys[0].Value.x != 1.0f) { return 4; }
	if (!parser.LoadSkeletal(path, model, skeleton) || model.Vertices.size() != 3 || model.Indices.size() != 3 ||
		skeleton.Bones.size() != 1 || skeleton.SkinSlots.size() != 1 || skeleton.Clips.size() != 1 ||
		skeleton.Clips[0].BoneAnimations.size() != 1 ||
		skeleton.Clips[0].BoneAnimations[0].PositionKeys.size() != 1 ||
		model.Vertices[0].BoneWeights[0] != 1.0f ||
		skeleton.Clips[0].BoneAnimations[0].PositionKeys[0].Value.x != 1.0f) { return 5; }
	// 読み込み失敗時は直前の結果を保持する.
	try {
		parser.LoadSkeletal(path + ".missing", model, skeleton);
		return 6;
	}
	catch (const std::runtime_error&) {
		if (model.Vertices.size() != 3 || model.Indices.size() != 3 ||
			skeleton.Bones.size() != 1 || skeleton.SkinSlots.size() != 1 || skeleton.Clips.size() != 1) { return 7; }
	}
	const std::string invalid_path{ path + ".invalid" };
	{
		std::ofstream file{ invalid_path };
		if (!file) { return 8; }
		file << "xof 0303txt 0032\nMesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; }\n"
			"Material { 1;1;1;1;; 1; 0;0;0;; 0;0;0;; TextureFilename { \"unterminated";
		file.close();
		if (file.fail()) { return 9; }
	}
	try {
		parser.LoadSkeletal(invalid_path, model, skeleton);
		return 10;
	}
	catch (const std::runtime_error&) {
		if (model.Vertices.size() != 3 || model.Indices.size() != 3 ||
			skeleton.Bones.size() != 1 || skeleton.SkinSlots.size() != 1 || skeleton.Clips.size() != 1) { return 11; }
	}
	{
		std::ofstream file{ invalid_path };
		if (!file) { return 12; }
		file << "xof 0303txt 0032\nMesh { 3invalid; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; }\n";
		file.close();
		if (file.fail()) { return 13; }
	}
	try {
		parser.LoadSkeletal(invalid_path, model, skeleton);
		return 14;
	}
	catch (const std::runtime_error&) {
		if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 15; }
	}
	// 不正な個数と座標を拒否する.
	for (const char* count : { "-1", "4294967296" }) {
		{
			std::ofstream file{ invalid_path };
			if (!file) { return 16; }
			file << "xof 0303txt 0032\nMesh { " << count << "; }\n";
			file.close();
			if (file.fail()) { return 17; }
		}
		try {
			parser.LoadSkeletal(invalid_path, model, skeleton);
			return 18;
		}
		catch (const std::runtime_error&) {
			if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 19; }
		}
	}
	for (const char* coordinate : { "0invalid", "nan", "inf" }) {
		{
			std::ofstream file{ invalid_path };
			if (!file) { return 20; }
			file << "xof 0303txt 0032\nMesh { 3; " << coordinate
				<< ";0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; }\n";
			file.close();
			if (file.fail()) { return 21; }
		}
		try {
			parser.LoadSkeletal(invalid_path, model, skeleton);
			return 22;
		}
		catch (const std::runtime_error&) {
			if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 23; }
		}
	}
	{
		std::ofstream file{ invalid_path };
		if (!file) { return 24; }
		file << "xof 0303txt 0032\nMesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; }\n"
			"UnknownBlock { NestedBlock { }";
		file.close();
		if (file.fail()) { return 25; }
	}
	try {
		parser.LoadSkeletal(invalid_path, model, skeleton);
		return 26;
	}
	catch (const std::runtime_error&) {
		if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 27; }
	}
	{
		std::ofstream file{ invalid_path };
		if (!file) { return 28; }
		file << "xof 0303txt 0032\nMesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;;";
		file.close();
		if (file.fail()) { return 29; }
	}
	try {
		parser.LoadSkeletal(invalid_path, model, skeleton);
		return 30;
	}
	catch (const std::runtime_error&) {
		if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 31; }
	}
	// 閉じていないアニメーションとフレームを拒否する.
	for (const char* animation : { "AnimationSet motion {", "AnimationSet motion { Animation { { root }" }) {
		{
			std::ofstream file{ invalid_path };
			if (!file) { return 32; }
			file << "xof 0303txt 0032\nMesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; }\n"
				<< animation;
			file.close();
			if (file.fail()) { return 33; }
		}
		try {
			parser.LoadSkeletal(invalid_path, model, skeleton);
			return 34;
		}
		catch (const std::runtime_error&) {
			if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 35; }
		}
	}
	{
		std::ofstream file{ invalid_path };
		if (!file) { return 36; }
		file << "xof 0303txt 0032\nMesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; "
			"MeshNormals { 0; 0; wrong } }\n";
		file.close();
		if (file.fail()) { return 37; }
	}
	try {
		parser.LoadSkeletal(invalid_path, model, skeleton);
		return 38;
	}
	catch (const std::runtime_error&) {
		if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 39; }
	}
	for (const char* frame : { "Frame root {", "Frame {" }) {
		{
			std::ofstream file{ invalid_path };
			if (!file) { return 40; }
			file << "xof 0303txt 0032\n" << frame
				<< " Mesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 1; 3;0,1,2;; }";
			file.close();
			if (file.fail()) { return 41; }
		}
		try {
			parser.LoadSkeletal(invalid_path, model, skeleton);
			return 42;
		}
		catch (const std::runtime_error&) {
			if (model.Vertices.size() != 3 || skeleton.Clips.size() != 1) { return 43; }
		}
	}
	// 同じ位置を使う2面で、上位4つの重みが同じ順序と比率になる.
	{
		std::ofstream file{ path };
		file << "xof 0303txt 0032\n"
			"Frame root { Mesh { 3; 0;0;0;, 1;0;0;, 0;1;0;; 2; 3;0,1,2;, 3;0,2,1;; ";
		for (float weight : { 0.1f, 0.4f, 0.2f, 0.5f, 0.3f })
		{
			file << "SkinWeights { \"root\"; 1; 0; " << weight
				<< "; 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1;; } ";
		}
		file << "} }\n";
		file.close();
		if (file.fail()) { return 44; }
	}
	if (!parser.LoadSkeletal(path, model, skeleton) || model.Vertices.size() != 6 ||
		skeleton.SkinSlots.size() != 5) { return 45; }
	const std::uint32_t expected_slots[]{ 3, 1, 4, 2 };
	const float expected_weights[]{ 0.5f, 0.4f, 0.3f, 0.2f };
	for (std::size_t corner : { 0U, 3U })
	{
		const Model::Vertex& vertex = model.Vertices[corner];
		for (std::size_t index{ 0 }; index < 4; ++index)
		{
			if (vertex.BoneIndices[index] != expected_slots[index] ||
				std::abs(vertex.BoneWeights[index] - expected_weights[index] / 1.4f) > 0.00001f) { return 46; }
		}
	}
	return 0;
}
