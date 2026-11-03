#include "MmdlMesh.h"

#include <utility>

#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Transform/Transform.h"

// パスから初期化.
MMdlMesh::MMdlMesh(const std::string& FilePath, MmdlRenderer& Renderer)
	: m_upActor { std::make_unique<MmdlActor>(FilePath.c_str(), Renderer) }
{
}

// パスから初期化.
MMdlMesh::MMdlMesh(const std::filesystem::path& FilePath, MmdlRenderer& Renderer)
	: m_upActor { std::make_unique<MmdlActor>(FilePath, Renderer) }
{
}

// 共有リソースから初期化.
MMdlMesh::MMdlMesh(std::shared_ptr<MmdlResource> Resource, MmdlRenderer& Renderer)
	: m_upActor { std::make_unique<MmdlActor>(std::move(Resource), Renderer) }
{
}

// 終了.
MMdlMesh::~MMdlMesh() = default;

// モデルの更新.
void MMdlMesh::Update()
{
	m_upActor->Update();
}

// モデルの描画.
void MMdlMesh::Draw()
{
	m_upActor->Draw();
}

// ワールド変換の設定.
void MMdlMesh::SetWorldTransform(const Transform& InTransform)
{
	m_upActor->SetWorldMatrix(InTransform.GetMatrix());
}

// アニメーションの再生.
void MMdlMesh::PlayNamedClip(const std::string& ClipName)
{
	for (const XSkeleton::AnimationClip& clip : m_upActor->GetClips())
	{
		if (clip.Name == ClipName)
		{
			m_upActor->PlayAnimation(ClipName);
			return;
		}
	}

	// クリップが見つからない場合は現在のアニメーション再生を継続する
	// (StopAnimationするとバインドポーズ固定になり以後一切動かなくなるため).
	if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
		p_debug_log->LogWarning("PlayNamedClip: clip not found = " + ClipName);
	}
}

// 再生位置の設定.
void MMdlMesh::SetCurrentFrame(float ActionFrame)
{
	m_upActor->SetCurrentFrame(ActionFrame);
}

// 再生位置を秒で取得.
float MMdlMesh::GetCurrentAnimationSeconds() const
{
	return m_upActor->GetCurrentAnimationSeconds();
}

// 再生速度の設定.
void MMdlMesh::SetPlaybackSpeed(float Speed)
{
	m_upActor->SetPlaybackSpeed(Speed);
}

// ループ再生の設定.
void MMdlMesh::SetAnimationLooping(bool Loop)
{
	m_upActor->SetAnimationLooping(Loop);
}

// アニメーション合成の設定.
bool MMdlMesh::SetAnimationBlend(const std::string& First, const std::string& Second, float Weight)
{
	return m_upActor->SetAnimationBlend(First, Second, Weight);
}

// 足IKの設定.
void MMdlMesh::SetFootIKEnabled(bool Enabled)
{
	m_upActor->SetFootIKEnabled(Enabled);
}

// モデルの高さを取得.
float MMdlMesh::GetLocalHeight() const
{
	return m_upActor->GetLocalHeight();
}

#if _DEBUG
// 足IKのデバッグ描画.
void MMdlMesh::DrawFootIKDebug() const
{
	m_upActor->DrawFootIKDebug();
}
#endif
