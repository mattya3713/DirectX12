#pragma once

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "30_Asset/Parser/ModelData.h"
#include "MMdlSkeletonData.h"
#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormat.h"
#include "99_Utility/ComPtr/ComPtr.h"

struct ID3D12Resource;
class MotionDatabase;
class CpuTextureData;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/15.
* @brief     : mmdlモデルを識別する共有リソース記述.
**********************************************************************************/
class MmdlResource final
{
public:
	explicit MmdlResource(const std::filesystem::path& FilePath);
	MmdlResource(const MmdlResource&) = delete;
	MmdlResource& operator=(const MmdlResource&) = delete;

	// MSKN/MCLPファイルからCPUデータ(頂点/ボーン/クリップ)を読み込む(非同期ロードのワーカーからも呼ばれる).
	void LoadFromFiles();

	// ワーカー専用. CPUデータの読み込み後、要求の公開前に呼ぶ.
	void PrepareTextures();

	// 未準備ならnullptr. 返した画像はStoreGpuResources()まで有効.
	const CpuTextureData* FindPreparedTexture(const std::string& Path) const noexcept;

	/**********************************************************
	* @brief     : 読み込み済みのCPUデータを公開する.
	* @param[in] : ModelData メッシュとマテリアル.
	* @param[in] : Skeleton ボーンとモーション.
	* @param[in] : LocalHeight モデルの基準高さ.
	* @param[in] : SubmeshRoles サブメッシュの描画役割.
	* @param[in] : FrontCompositeOpacity 前景合成の不透明度.
	* @param[in] : FrontCompositeMaxDistance 前景合成の距離.
	**********************************************************/
	void StoreCpuData(Model::ModelData ModelData, XSkeleton::SkeletalData Skeleton,
		float LocalHeight, std::vector<RuntimeFormat::SkinSubmeshRole> SubmeshRoles,
		float FrontCompositeOpacity, float FrontCompositeMaxDistance);

	/**********************************************************
	* @brief     : 共有するGPUリソースを保持する.
	* @param[in] : VertexBuffer 頂点バッファ.
	* @param[in] : IndexBuffer インデックスバッファ.
	* @param[in] : MaterialBuffer マテリアルバッファ.
	* @param[in] : BaseTextureResources ベーステクスチャ.
	* @param[in] : ToonTextureResources トゥーンテクスチャ.
	* @param[in] : SphereTextureResources スフィアテクスチャ.
	**********************************************************/
	void StoreGpuResources(MyComPtr<ID3D12Resource> VertexBuffer, MyComPtr<ID3D12Resource> IndexBuffer,
		MyComPtr<ID3D12Resource> MaterialBuffer, std::vector<MyComPtr<ID3D12Resource>> BaseTextureResources,
		std::vector<MyComPtr<ID3D12Resource>> ToonTextureResources,
		std::vector<MyComPtr<ID3D12Resource>> SphereTextureResources);

	/**********************************************************
	* @brief     : MCLPを実行時のクリップへ変換する.
	* @param[in] : Data      読み取り済みのMCLP.
	* @param[in] : BoneCount 対象モデルのボーン数.
	* @param[out]: OutClip   変換したクリップ.
	* @return    : bool      変換できた場合はtrue.
	**********************************************************/
	static bool TryConvertAnimationClip(const RuntimeFormat::MclpData& Data,
		std::size_t BoneCount, XSkeleton::AnimationClip& OutClip);

	const std::filesystem::path& GetFilePath() const noexcept { return m_FilePath; }
	bool HasCpuData() const noexcept { return m_IsCpuReady.load(std::memory_order_acquire); }

	// CPUデータはHasCpuData()がtrueになってから参照する.
	const Model::ModelData& GetModelData() const noexcept { return m_ModelData; }
	const XSkeleton::SkeletalData& GetSkeleton() const noexcept { return m_Skeleton; }
	float GetLocalHeight() const noexcept { return m_LocalHeight; }
	const std::vector<RuntimeFormat::SkinSubmeshRole>& GetSubmeshRoles() const noexcept { return m_SkinSubmeshRoles; }
	float GetFrontCompositeOpacity() const noexcept { return m_FrontCompositeOpacity; }
	float GetFrontCompositeMaxDistance() const noexcept { return m_FrontCompositeMaxDistance; }
	const std::shared_ptr<const MotionDatabase>& GetMotionDatabase() const noexcept { return m_spMotionDatabase; }
	const std::string& GetMotionDatabaseError() const noexcept { return m_MotionDatabaseError; }
	/**********************************************************
	* @brief     : 公開済みの靴底頂点を取得する.
	* @param[in] : Side 左右の番号.
	* @param[in] : Ankle 足首ボーンの番号.
	* @param[in] : Toe つま先ボーンの番号.
	* @return    : 対応しない場合や未準備ならnullptr.
	**********************************************************/
	const std::vector<int>* FindPreparedStopSoleVertices(int Side, int Ankle, int Toe) const noexcept;

	const MyComPtr<ID3D12Resource>& GetVertexBuffer() const noexcept { return m_pVertexBuffer; }
	const MyComPtr<ID3D12Resource>& GetIndexBuffer() const noexcept { return m_pIndexBuffer; }
	const MyComPtr<ID3D12Resource>& GetMaterialBuffer() const noexcept { return m_pMaterialBuffer; }
	const std::vector<MyComPtr<ID3D12Resource>>& GetBaseTextureResources() const noexcept { return m_pBaseTextureResources; }
	const std::vector<MyComPtr<ID3D12Resource>>& GetToonTextureResources() const noexcept { return m_pToonTextureResources; }
	const std::vector<MyComPtr<ID3D12Resource>>& GetSphereTextureResources() const noexcept { return m_pSphereTextureResources; }


private:
	void LoadCpuDataFromFiles(); // 一時側でパースだけ行う(公開側では呼ばない).
	void PublishCpuData(MmdlResource& Source) noexcept; // 一時側のCPU結果を公開側へ移す.
	void PrepareMotionDatabase(); // 対応骨格だけJSONを読む(失敗してもモデルは使う).
	void PrepareStopSoleSelection() noexcept; // 靴底頂点をCPU公開前に選ぶ(比較用).

private:
	std::filesystem::path m_FilePath;					// 同一モデルを識別する入力パス.
	Model::ModelData m_ModelData;						// 頂点・インデックス・マテリアルの共有CPUデータ.
	XSkeleton::SkeletalData m_Skeleton;					// ボーン階層とクリップの共有CPUデータ.
	float m_LocalHeight;							// モデルの共有基準高さ.
	std::vector<RuntimeFormat::SkinSubmeshRole> m_SkinSubmeshRoles; // サブメッシュの共有描画役割.
	float m_FrontCompositeOpacity;				// 前景合成の共有不透明度.
	float m_FrontCompositeMaxDistance;			// 前景合成の共有距離.
	MyComPtr<ID3D12Resource> m_pVertexBuffer;			// 全インスタンスが参照する頂点バッファ.
	MyComPtr<ID3D12Resource> m_pIndexBuffer;			// 全インスタンスが参照するインデックスバッファ.
	MyComPtr<ID3D12Resource> m_pMaterialBuffer;			// 全インスタンスが参照するマテリアル定数バッファ.
	std::vector<MyComPtr<ID3D12Resource>> m_pBaseTextureResources; // 全インスタンスが参照するベーステクスチャ.
	std::vector<MyComPtr<ID3D12Resource>> m_pToonTextureResources; // 全インスタンスが参照するトゥーンテクスチャ.
	std::vector<MyComPtr<ID3D12Resource>> m_pSphereTextureResources; // 全インスタンスが参照するスフィアテクスチャ.
	std::map<std::string, std::shared_ptr<const CpuTextureData>> m_PreparedTextures; // ワーカーでデコード済みの画像(初回アップロードを使い切ったら消す).
	std::shared_ptr<const MotionDatabase> m_spMotionDatabase; // CPUロード時に準備したモーションDB(任意).
	std::string m_MotionDatabaseError; // DB準備失敗時の理由(空なら非対象か未試行).
	std::vector<int> m_StopSoleVertices[2]; // CPU公開前に確定させた靴底補正用の頂点.
	int m_StopSoleAnkle[2]; // 選んだときの足首ボーン.
	int m_StopSoleToe[2]; // 選んだときのつま先ボーン.
	bool m_StopSoleValid; // 公開済みの頂点が使えるならtrue.
	std::atomic<bool> m_IsCpuReady; // 公開済みならtrue(最後にreleaseで立てる).
	std::mutex m_CpuMutex; // CPU公開の書き込み直列化用.
};
