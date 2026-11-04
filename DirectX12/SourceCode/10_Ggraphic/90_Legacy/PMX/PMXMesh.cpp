#include "PMXMesh.h"

#include "10_Ggraphic/90_Legacy/PMX/PMXActor.h"
#include "10_Ggraphic/90_Legacy/PMX/AnimationClipTable.h"
#include "99_Utility/Transform/Transform.h"

// 初期化.
PMXMesh::PMXMesh(const std::string& FilePath, MmdlRenderer& Renderer)
	: m_pActor { std::make_unique<PMXActor>(FilePath.c_str(), Renderer) }
{
}

// 解放.
PMXMesh::~PMXMesh() = default;

// 更新.
void PMXMesh::Update()
{
	m_pActor->Update();
}

// 描画.
void PMXMesh::Draw()
{
	m_pActor->Draw();
}

// ワールド変換を設定する.
void PMXMesh::SetWorldTransform(const Transform& InTransform)
{
	m_pActor->SetWorldMatrix(InTransform.GetMatrix());
}

// 名前からアニメーションを再生する.
void PMXMesh::PlayNamedClip(const std::string& ClipName)
{
	AnimationClipTable clip_table;
	clip_table.Load(AnimationClipTable::DEFAULT_FILE_PATH);

	if (const AnimationClipData* p_clip = clip_table.Find(ClipName.c_str()))
	{
		ApplyAnimationClip(p_clip->StartFrame, p_clip->EndFrame, p_clip->Speed);
	}
}

// 再生フレームを設定する.
void PMXMesh::SetCurrentFrame(float ActionFrame)
{
	m_pActor->SetCurrentFrame(ActionFrame);
}

// 再生時刻を取得する.
float PMXMesh::GetCurrentAnimationSeconds() const
{
	return m_pActor->GetCurrentAnimationTime() / 30.0f;
}

// モーションを読み込んで再生する.
void PMXMesh::LoadMotion(const std::string& VmdFilePath)
{
	m_pActor->LoadVMDFile(VmdFilePath);
	m_pActor->PlayAnimation();
}

// モーションを再生する.
void PMXMesh::Play()
{
	m_pActor->PlayAnimation();
}

// 再生範囲と速度を設定する.
void PMXMesh::ApplyAnimationClip(float StartFrame, float EndFrame, float Speed)
{
	m_pActor->SetPlaybackRange(StartFrame, EndFrame);
	m_pActor->SetAnimationSpeed(Speed);
}

#if _DEBUG
// モデルの高さを取得する.
float PMXMesh::GetLocalHeight() const
{
	return m_pActor->GetLocalHeight();
}
#endif
