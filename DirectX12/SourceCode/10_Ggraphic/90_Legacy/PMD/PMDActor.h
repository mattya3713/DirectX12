#pragma once

#include<cstdint>
#include<d3d12.h>
#include<map>
#include<unordered_map>
#include<DirectXMath.h>
#include<vector>
#include<string>
#include "99_Utility/ComPtr/ComPtr.h"
#include"30_Asset/Parser/ModelData.h"		// フォーマットを問わないモデルデータ.

// 前方宣言.
class DirectX12;
class PMDRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/04.
* @brief     : PMDモデルとモーションを管理する.
**********************************************************************************/
class PMDActor final
{
	friend class PMDRenderer;
public:
	/**********************************************************
	* @brief     : PMDモデルを読み込む.
	* @param[in] : filepath PMDファイルのパス.
	* @param[in] : renderer 描画用レンダラー.
	**********************************************************/
	PMDActor(const char* filepath, PMDRenderer& renderer);
	~PMDActor();
	PMDActor(const PMDActor&) = delete;
	PMDActor& operator=(const PMDActor&) = delete;
	// 頂点とマテリアルを共有するクローン(未実装).
	PMDActor* Clone();
	void Update();
	void Draw();

	// アニメーション開始.
	void PlayAnimation();

	// アニメーションの更新.
	void MotionUpdate();

	/**********************************************************
	* @brief     : VMDモーションを読み込む.
	* @param[in] : FilePath VMDファイルのパス.
	* @param[in] : Name     モーション名(現在は未使用).
	**********************************************************/
	void LoadVMDFile(const char* FilePath, const char* Name);


private:

	struct Transform {
		// 内部に持ってるXMMATRIXメンバが16バイトアライメントであるため.
		// Transformをnewする際には16バイト境界に確保する.
		void* operator new(size_t size);
		DirectX::XMMATRIX world;
	};

	struct BoneNode {
		int						BoneIndex;	// ボーンインデックス.
		DirectX::XMFLOAT3		StartPos;	// ボーン基準点(回転中心).
		std::vector<BoneNode*>	Children;	// 子ノード.

		BoneNode()
			: BoneIndex (0)
			, StartPos	(0.0f, 0.0f, 0.0f)
			, Children	{}
		{}
	};

	// モーションデータ.
	struct VMDKeyFrame {
		char BoneName[15];				// ボーン名.
		unsigned int FrameNo;			// フレーム番号(読込時は現在のフレーム位置を0とした相対位置).
		DirectX::XMFLOAT3 Location;		// 位置.
		DirectX::XMFLOAT4 Quaternion;	// 回転.
		unsigned char Bezier[64];		// [4][4][4]  ベジェ補完パラメータ.

		VMDKeyFrame()
			: BoneName	{}
			, FrameNo	(0)
			, Location	{}
			, Quaternion{}
			, Bezier    {}
		{}
	};

	// キーフレーム構造体.
	struct KeyFrame {
		unsigned int FrameNo;			// フレーム№(アニメーション開始からの経過時間).
		DirectX::XMVECTOR Quaternion;	// クォータニオン.
		DirectX::XMFLOAT2 p1, p2;		// ベジェの中間コントロールポイント.

		KeyFrame(
			unsigned int FrameNo,
			const DirectX::XMVECTOR& q,
			const DirectX::XMFLOAT2& ip1,
			const DirectX::XMFLOAT2& ip2) :
			FrameNo		(FrameNo),
			Quaternion	(q),
			p1			(ip1),
			p2			(ip2)
		{}
	};

	// モーション構造体.
	struct Motion
	{
		unsigned int Frame;				// アニメーション開始からのフレーム.
		DirectX::XMVECTOR Quaternion;	// クオータニオン.

		Motion()
			: Frame		(0)
			, Quaternion{}
		{}
	};

	// GPU用の頂点/インデックスバッファを作成.
	void CreateVertexIndexBuffers();

	// 読み込んだボーンデータをもとにボーンノードの階層を構築.
	void InitializeBoneNodeTable();

	//読み込んだマテリアルをもとにマテリアルバッファを作成
	void CreateMaterialData();

	//マテリアル＆テクスチャのビューを作成
	void CreateMaterialAndTextureView();

	//座標変換用ビューの生成
	void CreateTransformView();

	/**********************************************************
	* @brief     : 回転行列を子ボーンへ伝える.
	* @param[in] : node 対象ボーン.
	* @param[in] : mat  親までの回転行列.
	**********************************************************/
	void RecursiveMatrixMultipy(BoneNode* node, const DirectX::XMMATRIX& mat);


	/**********************************************************
	* @brief     : ベジェ曲線上のxに対応するyを求める.
	* @param[in] : x 入力値.
	* @param[in] : a 制御点.
	* @param[in] : b 制御点.
	* @param[in] : n 計算回数の上限.
	* @return    : 曲線上のy.
	**********************************************************/
	float GetYFromXOnBezier(
		float x,
		const DirectX::XMFLOAT2& a,
		const DirectX::XMFLOAT2& b, uint8_t n = 12);


private:
	float _angle; // テスト用Y軸回転.
	PMDRenderer& m_pRenderer;
	DirectX12& m_pDx12;

	//頂点関連
	MyComPtr<ID3D12Resource>		m_pVertexBuffer;			// 頂点バッファ.
	MyComPtr<ID3D12Resource>		m_pIndexBuffer;				// インデックスバッファ.
	D3D12_VERTEX_BUFFER_VIEW		m_pVertexBufferView;		// 頂点バッファビュー.
	D3D12_INDEX_BUFFER_VIEW			m_pIndexBufferView;			// インデックスバッファビュー.

	MyComPtr<ID3D12Resource>		m_pTransformMat;			// 座標変換行列(今はワールドのみ).
	MyComPtr<ID3D12DescriptorHeap>	m_pTransformHeap;			// 座標変換ヒープ.

	Transform						m_Transform;				// 座標.
	DirectX::XMMATRIX*				m_MappedMatrices;			// GPUとみる座標.
	MyComPtr<ID3D12Resource>		m_pTransformBuff;			// バッファ.

	// モデルデータ (CPU側、フォーマットを問わない共通データ).
	Model::ModelData m_ModelData;

	//マテリアル関連
	MyComPtr<ID3D12Resource>				m_pMaterialBuff;	// マテリアルバッファ.
	std::vector<MyComPtr<ID3D12Resource>>	m_pTextureResource;	// 画像リソース.
	std::vector<MyComPtr<ID3D12Resource>>	m_pSphResource;		// Sphリソース.
	std::vector<MyComPtr<ID3D12Resource>>	m_pSpaResource;		// Spaリソース.
	std::vector<MyComPtr<ID3D12Resource>>	m_pToonResource;	// トゥーンリソ－ス.

	MyComPtr<ID3D12DescriptorHeap> m_pMaterialHeap;				// マテリアルヒープ(5個ぶん)

	// ボーン関連.
	std::vector<DirectX::XMMATRIX>	m_BoneMatrix;				// ボーン座標.
	std::map<std::string, BoneNode> m_BoneNodeTable;			// ボーンの階層.

	// アニメーション関連.
	std::unordered_map<std::string, std::vector<KeyFrame>> m_MotionData;	// モーションデータ.
	DWORD							m_StartTime;				// アニメーションの開始時間(ミリ秒).
	bool                            m_IsPlaying;                 // アニメーションの再生状態.

};

