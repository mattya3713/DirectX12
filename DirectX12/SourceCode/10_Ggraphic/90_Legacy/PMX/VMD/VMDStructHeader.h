#pragma once

#include <DirectXMath.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace VMD {
    /**********************************************************************************
    * @author    : mattya3713.
    * @date      : 2026/08/04.
    * @brief     : VMDヘッダーの読込結果.
    **********************************************************************************/
    struct Header
    {
        char VMDHeader[31];     // ヘッダー文字列 (30バイトと終端).
        char ModelName[21];     // モデル名 (20バイトと終端).
        uint8_t Version;        // バージョン (現在は未使用).
    };
    
    /**********************************************************************************
    * @author    : mattya3713.
    * @date      : 2026/08/04.
    * @brief     : ボーンのキーフレーム.
    **********************************************************************************/
    struct BoneFrame
    {
        char BoneName[16];          // ファイル内のボーン名 (15バイトと終端).
        uint32_t FrameNo;           // フレーム番号.
        DirectX::XMFLOAT3 Position; // 移動 (x, y, z).
        DirectX::XMFLOAT4 Rotation; // 回転クォータニオン.
        uint8_t Interpolation[64];  // X、Y、Z、回転の補間曲線 (各16バイト).
    };

    /**********************************************************************************
    * @author    : mattya3713.
    * @date      : 2026/08/04.
    * @brief     : モーフのキーフレーム.
    **********************************************************************************/
    struct MorphFrame
    {
        char MorphName[16];     // ファイル内のモーフ名 (15バイトと終端).
        uint32_t FrameNo;       // フレーム番号.
        float Value;            // モーフの値.
    };

    /**********************************************************************************
    * @author    : mattya3713.
    * @date      : 2026/08/04.
    * @brief     : VMDモーションの読込結果.
    **********************************************************************************/
    struct MotionData
    {
        Header header; // ヘッダー.
        std::map<std::string, std::vector<BoneFrame>> BoneKeyFrames;   // UTF-8ボーン名とキーフレーム.
        std::map<std::string, std::vector<MorphFrame>> MorphKeyFrames; // ファイル内のモーフ名とキーフレーム.
    };
}
