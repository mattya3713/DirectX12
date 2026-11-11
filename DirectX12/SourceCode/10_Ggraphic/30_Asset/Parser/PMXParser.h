#pragma once

#include <cstdio>
#include "IModelParser.h"
#include "../../90_Legacy/PMX/PMXStructHeader.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/03.
* @brief     : PMXファイル(.pmx)をModel::ModelDataへ変換するパーサー.
**********************************************************************************/

class PMXParser final : public IModelParser
{
public:
	PMXParser() noexcept;

	/**********************************************************
	* @brief      : PMXファイルを読み込む.
	* @param[in]  : FilePath 読み込むファイル.
	* @param[out] : OutData  読み込んだモデルデータ.
	* @return     : 読込に成功した場合はtrue.
	**********************************************************/
	bool Load(const std::string& FilePath, Model::ModelData& OutData) override;
	// 直前に読み込んだモデルでSDEF頂点を検出したか返す.
	bool HasUnsupportedSdef() const noexcept { return m_HasUnsupportedSdef; }

private:
	/**********************************************************
	* @brief      : ヘッダーを読み込む.
	* @param[in]  : fp        読込中のファイル.
	* @param[out] : OutHeader 読み込んだヘッダー.
	**********************************************************/
	void ReadHeader(FILE* fp, PMX::Header& OutHeader);
	/**********************************************************
	* @brief      : モデル情報を読み飛ばす.
	* @param[in]  : fp     読込中のファイル.
	* @param[in]  : Header PMXヘッダー.
	**********************************************************/
	void ReadModelInfo(FILE* fp, const PMX::Header& Header);
	/**********************************************************
	* @brief      : 頂点を読み込む.
	* @param[in]  : fp         読込中のファイル.
	* @param[in]  : Header     PMXヘッダー.
	* @param[out] : OutData    モデルデータ.
	* @param[out] : OutHasSdef SDEF頂点が含まれる場合はtrue.
	**********************************************************/
	void ReadVertices(FILE* fp, const PMX::Header& Header, Model::ModelData& OutData, bool& OutHasSdef);
	/**********************************************************
	* @brief      : 面のインデックスを読み込む.
	* @param[in]  : fp      読込中のファイル.
	* @param[in]  : Header  PMXヘッダー.
	* @param[out] : OutData モデルデータ.
	**********************************************************/
	void ReadFaces(FILE* fp, const PMX::Header& Header, Model::ModelData& OutData);
	/**********************************************************
	* @brief      : テクスチャのパスを読み込む.
	* @param[in]  : fp              読込中のファイル.
	* @param[in]  : Header          PMXヘッダー.
	* @param[out] : OutTexturePaths テクスチャのパス.
	**********************************************************/
	void ReadTextures(FILE* fp, const PMX::Header& Header, std::vector<std::string>& OutTexturePaths);
	/**********************************************************
	* @brief      : 材質のテクスチャパスを解決する.
	* @param[in]  : TextureIndex       ベーステクスチャの番号.
	* @param[in]  : SphereTextureIndex スフィアテクスチャの番号.
	* @param[in]  : SphereMode         スフィアマップの種類.
	* @param[in]  : TexturePaths       テクスチャのパス一覧.
	* @param[out] : OutBasePath        ベーステクスチャのパス.
	* @param[out] : OutSpherePath      スフィアテクスチャのパス.
	**********************************************************/
	void ResolveMaterialTextures(
		uint32_t TextureIndex, uint32_t SphereTextureIndex, uint8_t SphereMode,
		const std::vector<std::string>& TexturePaths,
		std::string& OutBasePath, std::string& OutSpherePath);
	/**********************************************************
	* @brief      : 材質を読み込む.
	* @param[in]  : fp           読込中のファイル.
	* @param[in]  : Header       PMXヘッダー.
	* @param[in]  : TexturePaths テクスチャのパス一覧.
	* @param[out] : OutData      モデルデータ.
	**********************************************************/
	void ReadMaterials(FILE* fp, const PMX::Header& Header, const std::vector<std::string>& TexturePaths, Model::ModelData& OutData);
	/**********************************************************
	* @brief      : ボーンを読み込む.
	* @param[in]  : fp      読込中のファイル.
	* @param[in]  : Header  PMXヘッダー.
	* @param[out] : OutData モデルデータ.
	**********************************************************/
	void ReadBones(FILE* fp, const PMX::Header& Header, Model::ModelData& OutData);

	/**********************************************************
	* @brief      : 符号なしインデックスを読み込む.
	* @param[in]  : fp        読込中のファイル.
	* @param[in]  : IndexSize インデックスのバイト数.
	* @return     : 読み込んだインデックス.
	**********************************************************/
	uint32_t ReadAndCastIndices(FILE* fp, uint8_t IndexSize);
	/**********************************************************
	* @brief      : 符号ありインデックスを読み込む.
	* @param[in]  : fp        読込中のファイル.
	* @param[in]  : IndexSize インデックスのバイト数.
	* @return     : 読み込んだインデックス. 未指定は0xFFFFFFFF.
	**********************************************************/
	uint32_t ReadAndCastSignedIndices(FILE* fp, uint8_t IndexSize);
	/**********************************************************
	* @brief      : 文字列を読み込み変換する.
	* @param[in]  : fp           読込中のファイル.
	* @param[out] : OutString    読み込んだ文字列.
	* @param[in]  : EncodingType ファイル内の文字コード.
	* @param[in]  : BoneName     ボーン名をUTF-8へ変換する場合はtrue.
	**********************************************************/
	void ReadString(FILE* fp, std::string& OutString, PMX::TextEncodingType EncodingType, bool BoneName = false);

private:
	bool m_HasUnsupportedSdef; // SDEF頂点を検出したか.
};
