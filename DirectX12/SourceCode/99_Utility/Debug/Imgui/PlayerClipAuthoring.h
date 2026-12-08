#pragma once

#if _DEBUG
#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlSkeletonData.h"
#include "EditorFramework/EditorCommandStack.h"

class DirectX12;
class MmdlActor;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/12/08.
* @brief     : Playerのボーン回転キーを編集し、プレビュー用MCLPへ書き出す.
**********************************************************************************/
class PlayerClipAuthoring final
{
public:
	explicit PlayerClipAuthoring(std::filesystem::path OutputDirectory);
	PlayerClipAuthoring(const PlayerClipAuthoring&) = delete;
	PlayerClipAuthoring& operator=(const PlayerClipAuthoring&) = delete;

	// 編集画面へ入る.
	void Open(MmdlActor& Actor);

	// 作成クリップを通常のステート編集から外す.
	void Close(MmdlActor& Actor);

	// 編集UIと再生位置を更新する.
	void Update(MmdlActor& Actor);

	/**********************************************************
	* @brief     : スキニング済みの姿勢上へ骨格を表示する.
	* @param[in] : Actor  編集対象.
	* @param[in] : Device プレビューのカメラ.
	**********************************************************/
	void DrawSkeleton(const MmdlActor& Actor, const DirectX12& Device);

	// 実機QAで操作と書き出し前後の姿勢を確認する.
	/**********************************************************
	* @brief     : 実機QAで編集と書き出し前後の姿勢を比較する.
	* @param[in] : Actor     編集対象.
	* @param[in] : Directory QAの出力先.
	**********************************************************/
	void RunProbe(MmdlActor& Actor, const std::filesystem::path& Directory);

	/**********************************************************
	* @brief     : 実機QAの比較フレームを表示する.
	* @param[in] : Actor 編集対象.
	* @param[in] : Frame 60fps換算のコマ番号.
	**********************************************************/
	void ShowProbeFrame(MmdlActor& Actor, int Frame);

	bool IsOpen() const noexcept { return m_IsOpen; }

private:
	using RotationKey = XSkeleton::TimedKey<DirectX::XMFLOAT4>;
	using Tracks = std::map<int, std::vector<RotationKey>>;
	class EditKeysCommand;

	void SelectBone(int Index) noexcept;
	void Seek(float Frame) noexcept;
	void InsertKey(const XSkeleton::SkeletalData& Skeleton);
	void MoveKey(const XSkeleton::SkeletalData& Skeleton);
	void DeleteKey(const XSkeleton::SkeletalData& Skeleton);
	void CommitKeys(Tracks Next);
	void DrawTimeline(const XSkeleton::SkeletalData& Skeleton);
	void DrawFiles(MmdlActor& Actor);
	bool Export(const MmdlActor& Actor);
	bool Load(MmdlActor& Actor, const std::filesystem::path& Path);
	void ApplyPlayback(MmdlActor& Actor);
	DirectX::XMVECTOR SampleRotation(const XSkeleton::SkeletalData& Skeleton, int Index) const noexcept;
	static void ApplyDraft(void* pContext, const XSkeleton::SkeletalData& Skeleton,
		std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Models);

private:
	std::filesystem::path m_OutputDirectory; // 隔離した保存先.
	Tracks m_Tracks;                         // ボーン番号ごとの回転キー.
	EditorCommandStack m_Commands;            // クリップ編集の操作履歴.
	std::array<char, 48> m_Name;               // 新規ファイル名.
	std::string m_Status;                     // 最後の保存・読込結果.
	std::string m_LoadedName;                 // 読み戻したクリップ名.
	DirectX::XMFLOAT4X4 m_EntryWorld;          // ステート編集へ戻すモデル行列.
	DirectX::XMFLOAT3 m_Adjustment;            // サンプル姿勢に加える調整角度(度).
	float m_Frame;                           // 60fps換算の再生位置.
	float m_LoadedLastFrame;                 // 読み戻したクリップの終端.
	int m_Bone;                              // 選択中のボーン番号.
	int m_SelectedKey;                       // 選択したキーのフレーム. -1なら未選択.
	int m_MoveFrame;                         // キー移動を確定する前のフレーム.
	int m_PickedBone;                         // 前回描画でクリックしたボーン.
	bool m_IsOpen;                            // 制作画面を表示中か.
	bool m_IsPlaying;                         // 再生中か.
	bool m_ShowSkeleton;                      // 骨格を表示中か.
};
#endif
