#include "stdafx.h"
#include "VMDLoader.h"
#include <Windows.h>

namespace {
    std::string BoneNameToUtf8(const char* name)
    {
        const std::string source{ name };
        if (source.empty()) { return {}; }
        const int size = static_cast<int>(source.size());
        const int wide_size = MultiByteToWideChar(932, MB_ERR_INVALID_CHARS, source.data(), size, nullptr, 0);
        if (wide_size <= 0) { throw std::runtime_error("Invalid VMD bone name"); }
        std::wstring wide(static_cast<size_t>(wide_size), L'\0');
        if (MultiByteToWideChar(932, MB_ERR_INVALID_CHARS, source.data(), size, wide.data(), wide_size) != wide_size) {
            throw std::runtime_error("Cannot decode VMD bone name");
        }
        const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), wide_size, nullptr, 0, nullptr, nullptr);
        if (bytes <= 0) { throw std::runtime_error("Cannot convert VMD bone name"); }
        std::string utf8(static_cast<size_t>(bytes), '\0');
        if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), wide_size, utf8.data(), bytes, nullptr, nullptr) != bytes) {
            throw std::runtime_error("Cannot convert VMD bone name");
        }
        return utf8;
    }

    void ReadExact(std::ifstream& ifs, void* buffer, std::streamsize size, const char* error)
    {
        if (!ifs.read(static_cast<char*>(buffer), size)) {
            throw std::runtime_error(error);
        }
    }
}

// VMDファイルの読み込み.
VMD::MotionData VMDLoader::Load(const std::string& filepath)
{
    VMD::MotionData motionData{};
    std::ifstream ifs(filepath, std::ios::binary); // バイナリモードでファイルを開く

    if (!ifs.is_open()) {
        throw std::runtime_error("Failed to open VMD file: " + filepath);
    }

    try {
        // ヘッダーを読み込み.
        ReadExact(ifs, motionData.header.VMDHeader, 30, "Failed to read VMD header VMDHeader.");
        motionData.header.VMDHeader[30] = '\0';

        ReadExact(ifs, motionData.header.ModelName, 20, "Failed to read VMD header ModelName.");
        motionData.header.ModelName[20] = '\0';

        // ボーンフレームの数を読み込み.
        uint32_t numBoneFrames{};
        ReadExact(ifs, &numBoneFrames, sizeof(numBoneFrames), "Failed to read number of bone frames.");

        // 各ボーンフレームを読み込み.
        for (uint32_t i = 0; i < numBoneFrames; ++i) {
            VMD::BoneFrame boneFrame{};

            ReadString(ifs, boneFrame.BoneName, 15); // ボーン名.

            ReadExact(ifs, &boneFrame.FrameNo, sizeof(boneFrame.FrameNo), "Failed to read bone frame number.");
            ReadExact(ifs, &boneFrame.Position, sizeof(boneFrame.Position), "Failed to read bone position.");
            ReadExact(ifs, &boneFrame.Rotation, sizeof(boneFrame.Rotation), "Failed to read bone rotation.");
            ReadExact(ifs, boneFrame.Interpolation, sizeof(boneFrame.Interpolation), "Failed to read bone interpolation data.");

            // ボーン名を使ってマップに格納.
            motionData.BoneKeyFrames[BoneNameToUtf8(boneFrame.BoneName)].push_back(boneFrame);
        }

        // モーフフレームの数を読み込み.
        uint32_t numMorphFrames{};
        ReadExact(ifs, &numMorphFrames, sizeof(numMorphFrames), "Failed to read number of morph frames.");

        // 各モーフフレームを読み込み.
        for (uint32_t i = 0; i < numMorphFrames; ++i) {
            VMD::MorphFrame morphFrame{};
            ReadString(ifs, morphFrame.MorphName, 15);

            ReadExact(ifs, &morphFrame.FrameNo, sizeof(morphFrame.FrameNo), "Failed to read morph frame number.");
            ReadExact(ifs, &morphFrame.Value, sizeof(morphFrame.Value), "Failed to read morph value.");
            motionData.MorphKeyFrames[std::string(morphFrame.MorphName)].push_back(morphFrame);
        }

        // MEMO : 以降、IKフレーム、カメラフレーム、照明フレームは必要ないので読み込まない.

        ifs.close();
        return motionData;

    }
    catch (const std::runtime_error& e) { 
        throw std::runtime_error( e.what() + std::string("Failed to VMDData."));
    }
}

// 固定長の文字列を読み込む.
void VMDLoader::ReadString(std::ifstream& ifs, char* buffer, size_t bufferSize)
{
    ReadExact(ifs, buffer, static_cast<std::streamsize>(bufferSize), "Failed to read string data from VMD file.");
    buffer[bufferSize] = '\0';
}
