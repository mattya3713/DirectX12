#include "MstcMesh.h"

#include <filesystem>

#include "MstcActor.h"
#include "99_Utility/Transform/Transform.h"

// 初期化.
MstcMesh::MstcMesh(const std::filesystem::path& FilePath, MstcRenderer& Renderer)
	: m_upActor { std::make_unique<MstcActor>(FilePath, Renderer) }
{
}

// 終了.
MstcMesh::~MstcMesh() = default;

// 更新.
void MstcMesh::Update()
{
	// ワールド行列は設定時に反映する.
}

// 描画.
void MstcMesh::Draw()
{
	m_upActor->Draw();
}

// ワールド変換を設定.
void MstcMesh::SetWorldTransform(const Transform& InTransform)
{
	m_upActor->SetWorldMatrix(InTransform.GetMatrix());
}
