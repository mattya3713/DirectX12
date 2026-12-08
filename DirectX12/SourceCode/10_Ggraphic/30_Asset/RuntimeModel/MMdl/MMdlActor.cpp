#include "MMdlActor.h"

#include "SwordArmPose.h"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstring>
#include <cstdio>
#include <set>
#include "AnimationPlayback.h"
#include "MotionDatabase.h"
#include "StopSoleSelection.h"

#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormatIO.h"
#include "10_Ggraphic/30_Asset/Parser/MaterialUpload.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "99_Utility/Asset/AssetManager.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Profiling/Profiler.h"

namespace {
	class UnplantedStopCpuTrace final
	{
	public:
		struct Sample
		{
			const void* Actor = nullptr;
			int Clip = -1;
			int ComparisonEnabled = 0;
			uint32_t TimeBits = 0;
			int PendingBefore = 0;
			int ActiveBefore = 0;
			int SupportBefore = -1;
			uint32_t ElapsedBeforeBits = 0;
			int PendingAfter = 0;
			int ActiveAfter = 0;
			int SupportAfter = -1;
			uint32_t ElapsedAfterBits = 0;
			long long BeginTick = 0;
			long long EndTick = 0;
		};
		UnplantedStopCpuTrace()
		{
			char path[1024]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_UNPLANTED_STOP_CPU_TRACE", path, sizeof(path));
			if (length == 0) { return; }
			if (length >= sizeof(path)) { throw std::runtime_error("Unplanted stop CPU trace path too long"); }
			LARGE_INTEGER frequency{};
			if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0) { m_Frequency = frequency.QuadPart; }
			m_File = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (m_File == INVALID_HANDLE_VALUE) { throw std::runtime_error("Unplanted stop CPU trace create failed"); }
		}
		~UnplantedStopCpuTrace() noexcept
		{
			if (!IsEnabled()) { return; }
			const char* header = "index,actor,clip,comparison_enabled,time_bits,pending_before,active_before,support_before,elapsed_before_bits,pending_after,active_after,support_after,elapsed_after_bits,qpc_begin,qpc_end,qpc_frequency,clock_valid\n";
			bool success = Write(header, std::strlen(header));
			for (size_t i = 0; i < m_Count && success; ++i)
			{
				const Sample& sample = m_Samples[i];
				char row[1024]{};
				const int valid = m_Frequency > 0 && sample.BeginTick > 0 && sample.EndTick >= sample.BeginTick ? 1 : 0;
				const int length = std::snprintf(row, sizeof(row), "%zu,%p,%d,%d,%u,%d,%d,%d,%u,%d,%d,%d,%u,%lld,%lld,%lld,%d\n",
					i, sample.Actor, sample.Clip, sample.ComparisonEnabled, sample.TimeBits,
					sample.PendingBefore, sample.ActiveBefore, sample.SupportBefore, sample.ElapsedBeforeBits,
					sample.PendingAfter, sample.ActiveAfter, sample.SupportAfter, sample.ElapsedAfterBits,
					sample.BeginTick, sample.EndTick, m_Frequency, valid);
				if (length <= 0 || static_cast<size_t>(length) >= sizeof(row)) { ++m_Errors; success = false; }
				else { success = Write(row, static_cast<size_t>(length)); }
			}
			char footer[128]{};
			const int length = std::snprintf(footer, sizeof(footer), "#rows=%zu,capacity=%zu,dropped=%zu,error=%zu\n",
				m_Count, m_Samples.size(), m_Dropped, m_Errors);
			if (length <= 0 || static_cast<size_t>(length) >= sizeof(footer)) { ++m_Errors; }
			else { Write(footer, static_cast<size_t>(length)); }
			if (m_Errors != 0)
			{
				OutputDebugStringA("Unplanted stop CPU trace failed.\n");
				std::fprintf(stderr, "Unplanted stop CPU trace failed.\n");
			}
			CloseHandle(m_File);
		}
		UnplantedStopCpuTrace(const UnplantedStopCpuTrace&) = delete;
		UnplantedStopCpuTrace& operator=(const UnplantedStopCpuTrace&) = delete;
		bool IsEnabled() const noexcept { return m_File != INVALID_HANDLE_VALUE; }
		long long GetTick() const noexcept
		{
			LARGE_INTEGER tick{};
			return m_Frequency > 0 && QueryPerformanceCounter(&tick) && tick.QuadPart > 0 ? tick.QuadPart : 0;
		}
		void Record(const Sample& Value) noexcept
		{
			if (!IsEnabled()) { return; }
			if (m_Count >= m_Samples.size()) { ++m_Dropped; return; }
			if (m_Frequency <= 0 || Value.BeginTick <= 0 || Value.EndTick < Value.BeginTick) { ++m_Errors; }
			m_Samples[m_Count++] = Value;
		}
		// 小数点のロケールに依存させず、元のfloat値を保存する.
		static uint32_t FloatBits(float Value) noexcept
		{
			uint32_t bits = 0;
			std::memcpy(&bits, &Value, sizeof(bits));
			return bits;
		}
	private:
		bool Write(const char* pData, size_t Length) noexcept
		{
			DWORD written = 0;
			if (!WriteFile(m_File, pData, static_cast<DWORD>(Length), &written, nullptr) || written != Length)
			{
				++m_Errors;
				return false;
			}
			return true;
		}
		HANDLE m_File = INVALID_HANDLE_VALUE;
		long long m_Frequency = 0;
		std::array<Sample, 1024> m_Samples{};
		size_t m_Count = 0;
		size_t m_Dropped = 0;
		size_t m_Errors = 0;
	};
	UnplantedStopCpuTrace& GetUnplantedStopCpuTrace()
	{
		static UnplantedStopCpuTrace trace;
		return trace;
	}
}

#if _DEBUG
#include <fstream>
#include <iomanip>
#include <locale>
#include <cstdlib>
#include <chrono>
#include <share.h>
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"

namespace {
	class BlendFootTrace final
	{
	public:
		BlendFootTrace()
		{
			char stop_value[8]{};
			const DWORD stop_length = GetEnvironmentVariableA("SENZAN_STOP_CONTACT_TRACE", stop_value, sizeof(stop_value));
			if (stop_length >= sizeof(stop_value) || stop_length > 1 ||
				(stop_length == 1 && stop_value[0] != '0' && stop_value[0] != '1'))
			{
				throw std::runtime_error("SENZAN_STOP_CONTACT_TRACEは0か1で指定する.");
			}
			m_StopContactRequested = stop_length == 1 && stop_value[0] == '1';
			char path[1024]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_BLEND_FOOT_TRACE", path, sizeof(path));
			if (length == 0)
			{
				if (m_StopContactRequested) { throw std::runtime_error("Stop contact trace requires SENZAN_BLEND_FOOT_TRACE"); }
				return;
			}
			if (length >= sizeof(path)) { throw std::runtime_error("Blend foot trace path too long"); }
			m_File = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (m_File == INVALID_HANDLE_VALUE) { throw std::runtime_error("Blend foot trace create failed"); }
			const int reach_length = std::snprintf(m_ReachPath, sizeof(m_ReachPath), "%s.reach.csv", path);
			m_ReachPathReady = reach_length > 0 && static_cast<size_t>(reach_length) < sizeof(m_ReachPath);
			try {
				const char* header = "actor,clip,time_ticks,blend_alpha,side,source_x,source_y,source_z,target_x,target_y,target_z,blended_x,blended_y,blended_z,actor_y\n";
				Write(header, static_cast<DWORD>(std::strlen(header)));
				if (m_StopContactRequested)
				{
					const int gate_length = std::snprintf(m_StopGatePath, sizeof(m_StopGatePath), "%s.stop_gate.csv", path);
					const int pose_length = std::snprintf(m_StopPosePath, sizeof(m_StopPosePath), "%s.stop_pose.csv", path);
					if (gate_length <= 0 || static_cast<size_t>(gate_length) >= sizeof(m_StopGatePath) ||
						pose_length <= 0 || static_cast<size_t>(pose_length) >= sizeof(m_StopPosePath))
					{
						throw std::runtime_error("Stop contact trace path too long");
					}
					m_StopContactEnabled = true;
					m_pStopLocale = _create_locale(LC_NUMERIC, "C");
					if (!m_pStopLocale) { throw std::runtime_error("Stop contact trace locale failed"); }
				}
			}
			catch (...) {
				CloseHandle(m_File); m_File = INVALID_HANDLE_VALUE;
				if (m_pStopLocale) { _free_locale(m_pStopLocale); m_pStopLocale = nullptr; }
				throw;
			}
		}
		~BlendFootTrace()
		{
			if (m_File != INVALID_HANDLE_VALUE) { CloseHandle(m_File); }
			if (m_ReachFile != INVALID_HANDLE_VALUE) { CloseHandle(m_ReachFile); }
			if (m_StopGateFile != INVALID_HANDLE_VALUE) { CloseHandle(m_StopGateFile); }
			if (m_StopPoseFile != INVALID_HANDLE_VALUE) { CloseHandle(m_StopPoseFile); }
			if (m_pStopLocale) { _free_locale(m_pStopLocale); }
		}
		BlendFootTrace(const BlendFootTrace&) = delete;
		BlendFootTrace& operator=(const BlendFootTrace&) = delete;
		bool IsEnabled() const noexcept { return m_File != INVALID_HANDLE_VALUE; }
		bool IsStopContactEnabled() const noexcept { return m_StopContactEnabled; }
		void WriteRow(const void* pActor, int Clip, float Time, float Alpha, char Side,
			const DirectX::XMFLOAT3& Source, const DirectX::XMFLOAT3& Target, const DirectX::XMFLOAT3& Blended, float ActorY)
		{
			if (m_Rows >= 12000u) { throw std::runtime_error("Blend foot trace row limit reached"); }
			char row[1024]{};
			const int length = std::snprintf(row, sizeof(row), "%p,%d,%.9g,%.9g,%c,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",
				pActor, Clip, Time, Alpha, Side, Source.x, Source.y, Source.z, Target.x, Target.y, Target.z, Blended.x, Blended.y, Blended.z, ActorY);
			if (length <= 0 || static_cast<size_t>(length) >= sizeof(row)) { throw std::runtime_error("Blend foot trace row overflow"); }
			Write(row, static_cast<DWORD>(length));
			++m_Rows;
		}
		// 停止判定の入力と、その時点の実際の判定結果を残す.
		void WriteStopGateRow(const void* pActor, int SourceClip, float SourceTime, char Side,
			bool FeatureValid, bool HasPrevious, bool HasVelocity, float RawToeY, float BindY,
			float VerticalVelocity, float HeightTolerance, float SpeedTolerance, bool Candidate)
		{
			if (!m_StopContactEnabled) { return; }
			if (m_StopGateRows >= 12000u) { throw std::runtime_error("Stop contact gate trace row limit reached"); }
			EnsureStopGateFile();
			char row[MAX_ROW_LENGTH]{};
			const int length = _snprintf_s_l(row, sizeof(row), _TRUNCATE, "%p,%d,%.9g,%c,%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%d\n",
				m_pStopLocale, pActor, SourceClip, SourceTime, Side, FeatureValid ? 1 : 0,
				HasPrevious ? 1 : 0, HasVelocity ? 1 : 0, RawToeY, BindY, VerticalVelocity,
				HeightTolerance, SpeedTolerance, Candidate ? 1 : 0);
			if (length <= 0 || static_cast<size_t>(length) >= sizeof(row)) { throw std::runtime_error("Stop contact gate trace row overflow"); }
			WriteHandle(m_StopGateFile, row, static_cast<DWORD>(length));
			++m_StopGateRows;
		}
		// 補正後の全身姿勢. 外部でスキニングし直すため、行列はそのまま残す.
		void WriteStopPoseRow(const void* pActor, int Clip, float Time, float BlendElapsed, int Bone, int BoneCount,
			const DirectX::XMMATRIX& Model, const DirectX::XMMATRIX& World)
		{
			if (!m_StopContactEnabled) { return; }
			if (m_StopPoseRows >= 12000u) { throw std::runtime_error("Stop contact pose trace row limit reached"); }
			EnsureStopPoseFile();
			DirectX::XMFLOAT4X4 model{};
			DirectX::XMFLOAT4X4 world{};
			DirectX::XMStoreFloat4x4(&model, Model);
			DirectX::XMStoreFloat4x4(&world, World);
			char row[MAX_ROW_LENGTH]{};
			int length = _snprintf_s_l(row, sizeof(row), _TRUNCATE, "%p,%d,%.9g,%.9g,%d,%d",
				m_pStopLocale, pActor, Clip, Time, BlendElapsed, Bone, BoneCount);
			if (length <= 0 || static_cast<size_t>(length) >= sizeof(row)) { throw std::runtime_error("Stop contact pose trace row overflow"); }
			const auto append_value = [&](float Value) {
				const size_t remaining = sizeof(row) - static_cast<size_t>(length);
				const int added = _snprintf_s_l(row + length, remaining, _TRUNCATE, ",%.9g", m_pStopLocale, Value);
				if (added <= 0 || static_cast<size_t>(added) >= remaining) { throw std::runtime_error("Stop contact pose trace row overflow"); }
				length += added;
			};
			for (int r = 0; r < 4; ++r) { for (int c = 0; c < 4; ++c) { append_value(model.m[r][c]); } }
			for (int r = 0; r < 4; ++r) { for (int c = 0; c < 4; ++c) { append_value(world.m[r][c]); } }
			if (static_cast<size_t>(length) + 1 >= sizeof(row)) { throw std::runtime_error("Stop contact pose trace row overflow"); }
			row[length++] = '\n';
			WriteHandle(m_StopPoseFile, row, static_cast<DWORD>(length));
			++m_StopPoseRows;
		}
		// 届く範囲の比較用. 既存CSVとは別ファイルへ遅延生成する.
		void WriteReachRow(int Clip, float Time, char Side, const DirectX::XMFLOAT3& Hip,
			float UpperLength, float LowerLength, const DirectX::XMFLOAT3& Base,
			const DirectX::XMFLOAT3& Proposed, const DirectX::XMFLOAT3& Bounded,
			const DirectX::XMFLOAT3& ActualAnkle, float Fraction)
		{
			if (m_ReachRows >= 12000u) { throw std::runtime_error("Blend foot reach trace row limit reached"); }
			if (m_ReachFile == INVALID_HANDLE_VALUE)
			{
				if (!m_ReachPathReady) { throw std::runtime_error("Blend foot reach trace path too long"); }
				m_ReachFile = CreateFileA(m_ReachPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
				if (m_ReachFile == INVALID_HANDLE_VALUE) { throw std::runtime_error("Blend foot reach trace create failed"); }
				try {
					const char* header = "clip,time_ticks,side,hip_x,hip_y,hip_z,upper_length,lower_length,base_x,base_y,base_z,proposed_x,proposed_y,proposed_z,bounded_x,bounded_y,bounded_z,actual_ankle_x,actual_ankle_y,actual_ankle_z,fraction\n";
					WriteHandle(m_ReachFile, header, static_cast<DWORD>(std::strlen(header)));
				}
				catch (...) { CloseHandle(m_ReachFile); m_ReachFile = INVALID_HANDLE_VALUE; throw; }
			}
			char row[2048]{};
			const int length = std::snprintf(row, sizeof(row), "%d,%.9g,%c,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",
				Clip, Time, Side, Hip.x, Hip.y, Hip.z, UpperLength, LowerLength,
				Base.x, Base.y, Base.z, Proposed.x, Proposed.y, Proposed.z,
				Bounded.x, Bounded.y, Bounded.z, ActualAnkle.x, ActualAnkle.y, ActualAnkle.z, Fraction);
			if (length <= 0 || static_cast<size_t>(length) >= sizeof(row)) { throw std::runtime_error("Blend foot reach trace row overflow"); }
			WriteHandle(m_ReachFile, row, static_cast<DWORD>(length));
			++m_ReachRows;
		}
	private:
		static void WriteHandle(HANDLE File, const char* pData, DWORD Length)
		{
			DWORD written = 0;
			if (!WriteFile(File, pData, Length, &written, nullptr) || written != Length) { throw std::runtime_error("Blend foot trace write failed"); }
		}
		void Write(const char* pData, DWORD Length) { WriteHandle(m_File, pData, Length); }
		void EnsureStopGateFile()
		{
			if (m_StopGateFile != INVALID_HANDLE_VALUE) { return; }
			m_StopGateFile = CreateFileA(m_StopGatePath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (m_StopGateFile == INVALID_HANDLE_VALUE) { throw std::runtime_error("Stop contact gate trace create failed"); }
			try {
				const char* header = "actor,source_clip,source_time_ticks,side,feature_valid,has_previous,has_velocity,raw_toe_y,bind_y,vertical_velocity,height_tolerance,speed_tolerance,candidate\n";
				WriteHandle(m_StopGateFile, header, static_cast<DWORD>(std::strlen(header)));
			}
			catch (...) { CloseHandle(m_StopGateFile); m_StopGateFile = INVALID_HANDLE_VALUE; throw; }
		}
		void EnsureStopPoseFile()
		{
			if (m_StopPoseFile != INVALID_HANDLE_VALUE) { return; }
			m_StopPoseFile = CreateFileA(m_StopPosePath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (m_StopPoseFile == INVALID_HANDLE_VALUE) { throw std::runtime_error("Stop contact pose trace create failed"); }
			try {
				const char* header = "actor,clip,time_ticks,blend_elapsed,bone,bone_count,model_00,model_01,model_02,model_03,model_10,model_11,model_12,model_13,model_20,model_21,model_22,model_23,model_30,model_31,model_32,model_33,world_00,world_01,world_02,world_03,world_10,world_11,world_12,world_13,world_20,world_21,world_22,world_23,world_30,world_31,world_32,world_33\n";
				WriteHandle(m_StopPoseFile, header, static_cast<DWORD>(std::strlen(header)));
			}
			catch (...) { CloseHandle(m_StopPoseFile); m_StopPoseFile = INVALID_HANDLE_VALUE; throw; }
		}
		static constexpr size_t MAX_ROW_LENGTH = 4096;
		HANDLE m_File = INVALID_HANDLE_VALUE;
		unsigned int m_Rows = 0;
		char m_ReachPath[1040]{};
		bool m_ReachPathReady = false;
		HANDLE m_ReachFile = INVALID_HANDLE_VALUE;
		unsigned int m_ReachRows = 0;
		bool m_StopContactRequested = false;
		bool m_StopContactEnabled = false;
		_locale_t m_pStopLocale = nullptr;
		char m_StopGatePath[1040]{};
		char m_StopPosePath[1040]{};
		HANDLE m_StopGateFile = INVALID_HANDLE_VALUE;
		HANDLE m_StopPoseFile = INVALID_HANDLE_VALUE;
		unsigned int m_StopGateRows = 0;
		unsigned int m_StopPoseRows = 0;
	};

	BlendFootTrace& GetBlendFootTrace()
	{
		static BlendFootTrace s_Trace;
		return s_Trace;
	}

	// 明示した診断起動だけ記録する. 通常起動ではファイルを作らない.
	void TraceFacingUpload(const void* pActor, const char* pPhase, DirectX12& Dx12, UINT Slot,
		const DirectX::XMMATRIX& World, const DirectX::XMMATRIX& Uploaded, int Clip, float Time,
		bool IsBlending, float RootYaw = 0.0f, float PoseStep = 0.0f, float PoseAngle = 0.0f, int PoseBone = -1)
	{
		static FILE* s_file = []() -> FILE* {
			char path[1024]{};
			if (GetEnvironmentVariableA("SENZAN_FACING_TRACE", path, sizeof(path)) == 0) { return nullptr; }
			FILE* p_file = nullptr;
			p_file = _fsopen(path, "w", _SH_DENYNO);
			if (!p_file) { return nullptr; }
			std::fprintf(p_file, "sample,actor,phase,submitted,slot,required,completed,world_yaw,uploaded_yaw,root_yaw,clip,time,blend,player_yaw,move_x,move_z,state,pos_x,pos_z,utc_filetime,dt_s,time_scale,pose_step,pose_angle,pose_bone\n");
			return p_file;
		}();
		static unsigned int s_sample = 0;
		if (!s_file || s_sample >= 20000) { return; }
		const UINT64 required = Dx12.GetUploadRequiredFence(Slot);
		const UINT64 completed = Dx12.GetUploadCompletedFence();
		const float world_yaw = std::atan2(DirectX::XMVectorGetX(World.r[2]), DirectX::XMVectorGetZ(World.r[2]));
		const float uploaded_yaw = std::atan2(DirectX::XMVectorGetX(Uploaded.r[2]), DirectX::XMVectorGetZ(Uploaded.r[2]));
		const Player* p_player = ServiceLocator::Get<Player>();
		const DirectX::XMFLOAT3 move = p_player ? p_player->GetMoveVec() : DirectX::XMFLOAT3{};
		const float player_yaw = p_player ? p_player->GetTransform().Rotation.y : 0.0f;
		const int state = p_player ? static_cast<int>(p_player->GetCurrentStateID()) : -1;
		FILETIME utc{};
		GetSystemTimePreciseAsFileTime(&utc);
		ULARGE_INTEGER utc_ticks{};
		utc_ticks.LowPart = utc.dwLowDateTime;
		utc_ticks.HighPart = utc.dwHighDateTime;
		std::fprintf(s_file, "%u,%p,%s,%llu,%u,%llu,%llu,%.6f,%.6f,%.6f,%d,%.6f,%d,%.6f,%.6f,%.6f,%d,%.6f,%.6f,%llu,%.6f,%.6f,%.6f,%.6f,%d\n",
			++s_sample, pActor, pPhase, Dx12.GetSubmittedFrameFence(), Slot, required, completed,
			world_yaw, uploaded_yaw, RootYaw, Clip, Time, IsBlending ? 1 : 0, player_yaw, move.x, move.z, state,
			DirectX::XMVectorGetX(World.r[3]), DirectX::XMVectorGetZ(World.r[3]), utc_ticks.QuadPart,
			GameTime::GetDeltaTime(), GameTime::GetTimeScale(), PoseStep, PoseAngle, PoseBone);
		if (s_sample % 120 == 0 || s_sample == 20000) { std::fflush(s_file); }
	}

	void AppendCpuCopyTrace(const char* pPath, double ModelMs, double SkeletonMs, double MetadataMs,
		const Model::ModelData& Model, const XSkeleton::SkeletalData& Skeleton)
	{
		size_t tracks = 0;
		size_t pos_keys = 0;
		size_t rot_keys = 0;
		size_t scale_keys = 0;
		for (const XSkeleton::AnimationClip& clip : Skeleton.Clips)
		{
			tracks += clip.BoneAnimations.size();
			for (const XSkeleton::BoneAnimation& anim : clip.BoneAnimations)
			{
				pos_keys += anim.PositionKeys.size();
				rot_keys += anim.RotationKeys.size();
				scale_keys += anim.ScaleKeys.size();
			}
		}
		bool needs_header = true;
		WIN32_FILE_ATTRIBUTE_DATA attr{};
		if (GetFileAttributesExA(pPath, GetFileExInfoStandard, &attr) != 0)
		{
			ULARGE_INTEGER size{};
			size.LowPart = attr.nFileSizeLow;
			size.HighPart = attr.nFileSizeHigh;
			if (size.QuadPart > 0) { needs_header = false; }
		}
		std::ofstream out;
		out.imbue(std::locale::classic());
		out.open(pPath, std::ios::app);
		if (!out)
		{
			if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_CPU_COPY_TRACEへ書けなかった.")); }
			return;
		}
		static unsigned int s_index = 0;
		const unsigned int index = s_index++;
		if (needs_header)
		{
			out << "actor_index,model_data_ms,skeleton_ms,metadata_ms,vertices,indices,materials,model_bones,skeleton_bones,skin_slots,clips,tracks,position_keys,rotation_keys,scale_keys\n";
		}
		out << index << ',' << std::fixed << std::setprecision(6) << ModelMs << ',' << SkeletonMs << ',' << MetadataMs << ','
			<< static_cast<unsigned long long>(Model.Vertices.size()) << ','
			<< static_cast<unsigned long long>(Model.Indices.size()) << ','
			<< static_cast<unsigned long long>(Model.Materials.size()) << ','
			<< static_cast<unsigned long long>(Model.Bones.size()) << ','
			<< static_cast<unsigned long long>(Skeleton.Bones.size()) << ','
			<< static_cast<unsigned long long>(Skeleton.SkinSlots.size()) << ','
			<< static_cast<unsigned long long>(Skeleton.Clips.size()) << ','
			<< static_cast<unsigned long long>(tracks) << ','
			<< static_cast<unsigned long long>(pos_keys) << ','
			<< static_cast<unsigned long long>(rot_keys) << ','
			<< static_cast<unsigned long long>(scale_keys) << '\n';
		out.flush();
		out.close();
		if (out.fail())
		{
			if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_CPU_COPY_TRACEへ書けなかった.")); }
		}
	}

	// Attach内訳だけ測る. 有効時のみ呼ぶ.
	void AppendResourceAttachTrace(const char* pPath, double TotalMs, double GeometryMs, double FrameBuffersMs,
		double DescriptorSetupMs, double MaterialSetupMs, double MaterialLoopMs, double TextureCallsMs,
		unsigned int TextureCalls, double FinalizeMs,
		size_t Vertices, size_t Indices, size_t Materials, size_t SkinSlots, bool SharedGeometry) noexcept
	{
		const auto warn_once = []() noexcept {
			static bool warned = false;
			if (warned) { return; }
			warned = true;
			try
			{
				if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_RESOURCE_ATTACH_TRACEへ書けなかった.")); }
			}
			catch (...) {}
		};
		// 計測の書き込み失敗でゲームを止めない.
		try
		{
			if (!(TotalMs >= 0.0) || !std::isfinite(TotalMs)) { TotalMs = 0.0; }
			if (!(GeometryMs >= 0.0) || !std::isfinite(GeometryMs)) { GeometryMs = 0.0; }
			if (!(FrameBuffersMs >= 0.0) || !std::isfinite(FrameBuffersMs)) { FrameBuffersMs = 0.0; }
			if (!(DescriptorSetupMs >= 0.0) || !std::isfinite(DescriptorSetupMs)) { DescriptorSetupMs = 0.0; }
			if (!(MaterialSetupMs >= 0.0) || !std::isfinite(MaterialSetupMs)) { MaterialSetupMs = 0.0; }
			if (!(MaterialLoopMs >= 0.0) || !std::isfinite(MaterialLoopMs)) { MaterialLoopMs = 0.0; }
			if (!(TextureCallsMs >= 0.0) || !std::isfinite(TextureCallsMs)) { TextureCallsMs = 0.0; }
			if (!(FinalizeMs >= 0.0) || !std::isfinite(FinalizeMs)) { FinalizeMs = 0.0; }
			bool needs_header = true;
			WIN32_FILE_ATTRIBUTE_DATA attr{};
			if (GetFileAttributesExA(pPath, GetFileExInfoStandard, &attr) != 0)
			{
				ULARGE_INTEGER size{};
				size.LowPart = attr.nFileSizeLow;
				size.HighPart = attr.nFileSizeHigh;
				if (size.QuadPart > 0) { needs_header = false; }
			}
			std::ofstream out;
			out.imbue(std::locale::classic());
			out.open(pPath, std::ios::app);
			if (!out)
			{
				warn_once();
				return;
			}
			static unsigned int s_index = 0;
			const unsigned int index = s_index++;
			if (needs_header)
			{
				out << "actor_index,total_ms,geometry_ms,frame_buffers_ms,descriptor_setup_ms,material_setup_ms,material_loop_ms,texture_calls_ms,texture_calls,finalize_ms,vertices,indices,materials,skin_slots,shared_geometry\n";
			}
			out << index << ',' << std::fixed << std::setprecision(3) << TotalMs << ',' << GeometryMs << ',' << FrameBuffersMs << ','
				<< DescriptorSetupMs << ',' << MaterialSetupMs << ',' << MaterialLoopMs << ',' << TextureCallsMs << ','
				<< TextureCalls << ',' << FinalizeMs << ','
				<< static_cast<unsigned long long>(Vertices) << ','
				<< static_cast<unsigned long long>(Indices) << ','
				<< static_cast<unsigned long long>(Materials) << ','
				<< static_cast<unsigned long long>(SkinSlots) << ','
				<< (SharedGeometry ? 1 : 0) << '\n';
			out.flush();
			out.close();
			if (out.fail()) { warn_once(); }
		}
		catch (...) { warn_once(); }
	}
}
#endif
#include "..\\..\\..\\Data\\Library\\DirectXTex\\Common\\d3dx12.h"
#if _DEBUG
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#endif

namespace {
	void RebuildLegWorlds(const XSkeleton::SkeletalData& Skeleton,
		const std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds, int Start)
	{
		for (size_t i = static_cast<size_t>(Start); i < Worlds.size(); ++i)
		{
			const int parent = Skeleton.Bones[i].ParentIndex;
			Worlds[i] = parent >= 0 ? DirectX::XMMatrixMultiply(Locals[i], Worlds[parent]) : Locals[i];
		}
	}

	void RotateLegJoint(const XSkeleton::SkeletalData& Skeleton, std::vector<DirectX::XMMATRIX>& Locals,
		std::vector<DirectX::XMMATRIX>& Worlds, int Joint, DirectX::XMVECTOR From, DirectX::XMVECTOR To)
	{
		const float from_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(From));
		const float to_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(To));
		if (from_length < 0.0001f || to_length < 0.0001f) { return; }
		From = DirectX::XMVectorScale(From, 1.0f / from_length);
		To = DirectX::XMVectorScale(To, 1.0f / to_length);
		const float dot = std::clamp(DirectX::XMVectorGetX(DirectX::XMVector3Dot(From, To)), -1.0f, 1.0f);
		DirectX::XMVECTOR axis = DirectX::XMVector3Cross(From, To);
		const float axis_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(axis));
		if (axis_length < 0.0001f) { return; }
		axis = DirectX::XMVectorScale(axis, 1.0f / axis_length);
		const DirectX::XMVECTOR position = Worlds[Joint].r[3];
		DirectX::XMMATRIX rotated = DirectX::XMMatrixMultiply(Worlds[Joint], DirectX::XMMatrixRotationAxis(axis, std::acos(dot)));
		rotated.r[3] = position;
		const int parent = Skeleton.Bones[Joint].ParentIndex;
		Locals[Joint] = parent >= 0
			? DirectX::XMMatrixMultiply(rotated, DirectX::XMMatrixInverse(nullptr, Worlds[parent])) : rotated;
		RebuildLegWorlds(Skeleton, Locals, Worlds, Joint);
	}

	void SolveLeg(const XSkeleton::SkeletalData& Skeleton, std::vector<DirectX::XMMATRIX>& Locals,
		std::vector<DirectX::XMMATRIX>& Worlds, int Upper, int Lower, int Ankle, DirectX::XMVECTOR Target)
	{
		const DirectX::XMVECTOR hip = Worlds[Upper].r[3];
		const DirectX::XMVECTOR knee = Worlds[Lower].r[3];
		const DirectX::XMVECTOR foot = Worlds[Ankle].r[3];
		const float upper_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(knee, hip)));
		const float lower_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(foot, knee)));
		if (upper_length < 0.0001f || lower_length < 0.0001f) { return; }
		const DirectX::XMVECTOR offset = DirectX::XMVectorSubtract(Target, hip);
		const float raw_distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(offset));
		if (raw_distance < 0.0001f) { return; }
		const DirectX::XMVECTOR direction = DirectX::XMVectorScale(offset, 1.0f / raw_distance);
		const float distance = std::clamp(raw_distance,
			std::fabs(upper_length - lower_length) + 0.001f, upper_length + lower_length - 0.001f);
		const DirectX::XMVECTOR reachable = DirectX::XMVectorAdd(hip, DirectX::XMVectorScale(direction, distance));
		DirectX::XMVECTOR pole = DirectX::XMVectorSubtract(knee, hip);
		pole = DirectX::XMVectorSubtract(pole, DirectX::XMVectorScale(direction,
			DirectX::XMVectorGetX(DirectX::XMVector3Dot(pole, direction))));
		if (DirectX::XMVectorGetX(DirectX::XMVector3Length(pole)) < 0.0001f)
		{
			pole = DirectX::XMVector3Cross(direction, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
			if (DirectX::XMVectorGetX(DirectX::XMVector3Length(pole)) < 0.0001f)
			{
				pole = DirectX::XMVector3Cross(direction, DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f));
			}
		}
		pole = DirectX::XMVector3Normalize(pole);
		const float along = (upper_length * upper_length - lower_length * lower_length + distance * distance) / (2.0f * distance);
		const float bend = std::sqrt(std::max(0.0f, upper_length * upper_length - along * along));
		const DirectX::XMVECTOR desired_knee = DirectX::XMVectorAdd(
			DirectX::XMVectorAdd(hip, DirectX::XMVectorScale(direction, along)), DirectX::XMVectorScale(pole, bend));
		const DirectX::XMMATRIX original_ankle = Worlds[Ankle];
		RotateLegJoint(Skeleton, Locals, Worlds, Upper,
			DirectX::XMVectorSubtract(knee, hip), DirectX::XMVectorSubtract(desired_knee, hip));
		RotateLegJoint(Skeleton, Locals, Worlds, Lower,
			DirectX::XMVectorSubtract(Worlds[Ankle].r[3], Worlds[Lower].r[3]),
			DirectX::XMVectorSubtract(reachable, Worlds[Lower].r[3]));
		DirectX::XMMATRIX corrected_ankle = original_ankle;
		corrected_ankle.r[3] = Worlds[Ankle].r[3];
		Locals[Ankle] = DirectX::XMMatrixMultiply(corrected_ankle, DirectX::XMMatrixInverse(nullptr, Worlds[Lower]));
		RebuildLegWorlds(Skeleton, Locals, Worlds, Ankle);
	}

	// MmdlResourceのプロセス共通キャッシュ(同じmsknパスの二重ロード防止用).
	AssetManager<MmdlResource>& GetResourceCache()
	{
		static AssetManager<MmdlResource> s_Cache;
		return s_Cache;
	}

	// キャッシュにあれば再利用し、無ければ空リソースを新規生成する(ロード自体は呼び出し側).
	std::shared_ptr<MmdlResource> AcquireResource(const std::filesystem::path& FilePath)
	{
		if (std::shared_ptr<MmdlResource> cached = GetResourceCache().Find(FilePath))
		{
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogInfo("MmdlResource reusing cache: " + FilePath.generic_string());
			}
			return cached;
		}

		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogInfo("MmdlResource loaded: " + FilePath.generic_string());
		}
		return std::make_shared<MmdlResource>(FilePath);
	}

	// 問題の切り分け用にコピー方式も残す.
	const XSkeleton::SkeletalData& SelectSkeletonForCompare(const MmdlResource* Resource, const XSkeleton::SkeletalData& Owned) noexcept
	{
		if (Resource == nullptr) { return Owned; }
#if _DEBUG
		char value[2]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_SHARE_SKELETON_COMPARE", value, sizeof(value));
		if (length == 0) { return Resource->GetSkeleton(); }
		if (length == 1 && value[0] == '1') { return Resource->GetSkeleton(); }
		if (length == 1 && value[0] == '0') { return Owned; }
		return Owned;
#else
		return Resource->GetSkeleton();
#endif
	}

}

// ファイル名から初期化する.
MmdlActor::MmdlActor(const char* FilePath, MmdlRenderer& Renderer)
	: MmdlActor(std::filesystem::path{ FilePath }, Renderer)
{
}

// ファイルを読み込み、キャッシュへ登録する.
MmdlActor::MmdlActor(const std::filesystem::path& FilePath, MmdlRenderer& Renderer)
	: MmdlActor(Renderer, &FilePath, {})
{
}

// 共有リソースから初期化する.
MmdlActor::MmdlActor(std::shared_ptr<MmdlResource> Resource, MmdlRenderer& Renderer)
	: MmdlActor(Renderer, nullptr, std::move(Resource))
{
}

// 読み込み元に応じたリソースを選び、Actorを初期化する.
MmdlActor::MmdlActor(MmdlRenderer& Renderer, const std::filesystem::path* FilePath, std::shared_ptr<MmdlResource> Resource)
	: m_Renderer                            { Renderer }
	, m_Dx12                                { Renderer.GetDirectX12() }
	, m_spResource                          { FilePath ? AcquireResource(*FilePath) : std::move(Resource) }
	, m_Afterimages                         {}
	, m_AfterimageCurrentPalette            {}
	, m_IsAfterimagePreparationAttempted    { false }
	, m_IsAfterimagePrepared                { false }
	, m_IsAfterimagePending                 { false }
	, m_IsFinisherAfterimage                { false }
	, m_IsFinisherAfterimageEmissionEnabled { true }
	, m_AfterimageEmitterRemaining          { 0.0f }
	, m_AfterimageSpawnElapsed              { 0.0f }
	, m_AfterimageUpdateDelta               { 0.0f }
	, m_AfterimageNextCell                  { 0 }
	, m_AfterimageDescriptorBase            { 0 }
	, m_AfterimageSerial                    { 0 }
#if _DEBUG
	, m_EditorClip                            {}
	, m_PreviewPoseModifier                   { nullptr }
	, m_pPreviewPoseContext                   { nullptr }
#endif
	, m_WorldMatrix                         { DirectX::XMMatrixIdentity() }
	, m_Opacity                             { 1.0f }
	, m_pMappedTransformCB                  {}
	, m_pMappedBoneTransforms               {}
	, m_CbvSrvUavDescriptorSize             { 0 }
	, m_Skeleton                            { SelectSkeletonForCompare(m_spResource.get(), m_OwnedSkeleton) }
	, m_AnimationByBone                     {}
	, m_BlendFirstByBone                    {}
	, m_BlendSecondByBone                   {}
	, m_PoseWorldTransforms                 {}
	, m_LocalHeight                         { 0.0f }
	, m_FrontCompositeOpacity               { 1.0f }
	, m_FrontCompositeMaxDistance           { 0.0f }
	, m_CurrentClipIndex                    { -1 }
	, m_IsAnimationLooping                  { true }
	, m_AnimationBlendFirst                 { -1 }
	, m_AnimationBlendSecond                { -1 }
	, m_AnimationBlendWeight                { 0.0f }
	, m_CurrentTime                         { 0.0f }
	, m_IsExternallyDriven                  { false }
	, m_PlaybackSpeed                       { 1.0f }
	, m_IsAnimationAdvanceSkipped           { false }
	, m_IsFootIKEnabled                     { false }
	, m_IsFootIKInitialized                 { false }
	, m_IsFootMatchedStopEnabled            { false }
	, m_IsFootStopResolved                  { false }
	, m_IsFootStopValid                     { false }
	, m_FootStopToe                         {-1, -1}
	, m_FootStopBindY                       {0.0f, 0.0f}
	, m_FootStopToeY                        {0.0f, 0.0f}
	, m_FootStopVelocity                    {0.0f, 0.0f}
	, m_IsFootStopPreviousSampleAvailable   {false, false}
	, m_IsFootStopVelocityAvailable         {false, false}
	, m_IsFootStopActive                    { false }
	, m_IsFootStopTarget                    {false, false}
	, m_IsBlendFootClearanceEnabled         { false }
	, m_BlendFootClearanceGroundY           { 0.0f }
	, m_IsBlendFootClearanceValid           { false }
	, m_pMotionDatabase                     { nullptr }
	, m_MotionJoints                        {-1, -1, -1}
	, m_MotionPose                          {}
	, m_PreviousMotionPose                  {}
	, m_MotionWorldVelocity                 {}
	, m_LastSearchVelocity                  {}
	, m_MotionClip                          { -1 }
	, m_UpperBodyClip                       { -1 }
	, m_MotionSearchElapsed                 { 0.0f }
	, m_IsMotionMatchingEnabled             { false }
	, m_IsMotionPoseAvailable               { false }
	, m_IsMotionVelocityAvailable           { false }
	, m_IsBlending                          { false }
	, m_BlendElapsed                        { 0.0f }
	, m_BlendDuration                       { BLEND_DURATION }
	, m_NextAnimationBlendDuration          { -1.0f }
	, m_NextUpperBodyBlendDuration          { -1.0f }
	, m_UpperBodyBlendDuration              { -1.0f }
	, m_IsUpperBodyBlendMaskResolved        { false }
	, m_IsUpperBodyBlendMaskValid           { false }
	, m_IsRunEntryEffectorCompare           { false }
#if _DEBUG
	, m_IsDeadBlendingEnabled               { false }
	, m_IsDeadBlendDiagnosticsEnabled       { false }
	, m_IsDeadBlendingActive                { false }
	, m_IsDeadBlendPreviousPoseAvailable    { false }
	, m_IsDeadBlendVelocityAvailable        { false }
	, m_DeadVelocityClip                    { -1 }
	, m_LastMaxLocalAngleChange             { 0.0f }
	, m_LastMaxLocalPositionChange          { 0.0f }
#endif
	, m_IsStopPlantActive                   { false }
	, m_StopPlantSide                       { -1 }
	, m_StopPlantElapsed                    { 0.0f }
	, m_StopPlantAnchor                     {}
	, m_StopPlantLanding                    {}
	, m_IsStopPlantLandingAvailable         { false }
	, m_StopPlantUpper                      {-1, -1}
	, m_StopPlantLower                      {-1, -1}
	, m_StopPlantAnkle                      {-1, -1}
	, m_TurnPlantUpper                      {-1, -1}
	, m_TurnPlantLower                      {-1, -1}
	, m_TurnPlantAnkle                      {-1, -1}
	, m_TurnPlantToe                        {-1, -1}
	, m_IsTurnPlantResolved                 { false }
	, m_IsTurnPlantValid                    { false }
	, m_IsTurnPlantPreviousSampleAvailable  { false }
	, m_TurnPlantPrevClip                   { -1 }
	, m_TurnPlantPrevYaw                    { 0.0f }
	, m_TurnPlantPrevSec                    { 0.0f }
	, m_TurnPlantPrevRawToe                 {}
	, m_TurnPlantLeg                        {}
	, m_IsStopSoleCompareValid              { false }
	, m_StopSoleUpper                       {-1, -1}
	, m_StopSoleLower                       {-1, -1}
	, m_StopSoleAnkle                       {-1, -1}
	, m_StopSoleToe                         {-1, -1}
	, m_IsIdleFootPlantArmed                { false }
	, m_IsIdleFootPlantWorldAvailable       { false }
	, m_IsIdleFootPlantAnchored             { false, false }
	, m_IdleFootPlantAnchor                 {}
	, m_IdleFootPlantActorWorld             { DirectX::XMMatrixIdentity() }
	, m_IsUnplantedStopPending              { false }
	, m_IsUnplantedStopActive               { false }
	, m_UnplantedStopElapsed                { 0.0f }
	, m_UnplantedStopSupportSide            { -1 }
	, m_UnplantedStopActorWorld             { DirectX::XMMatrixIdentity() }
{
	if (!m_spResource) { throw std::invalid_argument("MmdlResourceがnullです"); }
	if (!m_spResource->HasCpuData())
	{
		m_spResource->LoadFromFiles();
		// パスから新規に読み込んだリソースを共有する.
		if (FilePath) { GetResourceCache().Register(*FilePath, m_spResource); }
	}
	InitializeLoadedResource();
}

MmdlActor::~MmdlActor()
{
	for (AfterimageCell& cell : m_Afterimages) {
		for (UINT frame = 0; frame < FRAME_BUFFER_COUNT; ++frame) {
			if (cell.MappedTransform[frame] && cell.TransformBuffer[frame]) {
				cell.TransformBuffer[frame]->Unmap(0, nullptr);
				cell.MappedTransform[frame] = nullptr;
			}
			if (cell.MappedBones[frame] && cell.BoneBuffer[frame]) {
				cell.BoneBuffer[frame]->Unmap(0, nullptr);
				cell.MappedBones[frame] = nullptr;
			}
		}
	}
	for (UINT i = 0; i < FRAME_BUFFER_COUNT; ++i)
	{
		if (m_pMappedTransformCB[i] && m_cpTransformConstantBuffers[i]) {
			m_cpTransformConstantBuffers[i]->Unmap(0, nullptr);
			m_pMappedTransformCB[i] = nullptr;
		}
		if (m_pMappedBoneTransforms[i] && m_cpBoneTransformBuffers[i]) {
			m_cpBoneTransformBuffers[i]->Unmap(0, nullptr);
			m_pMappedBoneTransforms[i] = nullptr;
		}
	}
}

void MmdlActor::PrepareAfterimages()
{
	if (m_IsAfterimagePreparationAttempted) { return; }
	m_IsAfterimagePreparationAttempted = true;
	if (!m_cpCbvSrvUavHeap) { return; }
	const UINT bone_count = static_cast<UINT>(std::max<size_t>(m_Skeleton.SkinSlots.size(), 1));
	m_AfterimageCurrentPalette.resize(bone_count, DirectX::XMMatrixIdentity());
	const auto heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
	const UINT cb_size = (sizeof(PMX::TransformConstantBuffer) + 255) & ~255;
	const auto transform_desc = CD3DX12_RESOURCE_DESC::Buffer(cb_size);
	const auto bone_desc = CD3DX12_RESOURCE_DESC::Buffer(static_cast<UINT64>(bone_count) * sizeof(DirectX::XMMATRIX));
	ID3D12Device* p_device = m_Dx12.GetDevice().Get();
	for (UINT g = 0; g < AFTERIMAGE_COUNT; ++g) {
		AfterimageCell& cell = m_Afterimages[g];
		cell.Palette.resize(bone_count, DirectX::XMMatrixIdentity());
		for (UINT frame = 0; frame < FRAME_BUFFER_COUNT; ++frame) {
			// 途中で失敗しても、生成済みの資源はActorが保持する.
			if (FAILED(p_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &transform_desc,
				D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(cell.TransformBuffer[frame].ReleaseAndGetAddressOf())))) { return; }
			if (FAILED(cell.TransformBuffer[frame]->Map(0, nullptr, reinterpret_cast<void**>(&cell.MappedTransform[frame])))) { return; }
			cell.MappedTransform[frame]->World = DirectX::XMMatrixIdentity();
			cell.MappedTransform[frame]->BoneCount = bone_count;
			cell.MappedTransform[frame]->Padding = {};
			if (FAILED(p_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bone_desc,
				D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(cell.BoneBuffer[frame].ReleaseAndGetAddressOf())))) { return; }
			if (FAILED(cell.BoneBuffer[frame]->Map(0, nullptr, reinterpret_cast<void**>(&cell.MappedBones[frame])))) { return; }
			std::copy(cell.Palette.begin(), cell.Palette.end(), cell.MappedBones[frame]);
			D3D12_CPU_DESCRIPTOR_HANDLE handle = m_cpCbvSrvUavHeap->GetCPUDescriptorHandleForHeapStart();
			handle.ptr += static_cast<SIZE_T>(m_AfterimageDescriptorBase +
				(g * FRAME_BUFFER_COUNT + frame) * AFTERIMAGE_DESCRIPTOR_COUNT) * m_CbvSrvUavDescriptorSize;
			D3D12_CONSTANT_BUFFER_VIEW_DESC cbv{};
			cbv.BufferLocation = cell.TransformBuffer[frame]->GetGPUVirtualAddress();
			cbv.SizeInBytes = cb_size;
			p_device->CreateConstantBufferView(&cbv, handle);
			handle.ptr += m_CbvSrvUavDescriptorSize;
			D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
			srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
			srv.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
			srv.Format = DXGI_FORMAT_UNKNOWN;
			srv.Buffer.NumElements = bone_count;
			srv.Buffer.StructureByteStride = sizeof(DirectX::XMMATRIX);
			p_device->CreateShaderResourceView(cell.BoneBuffer[frame].Get(), &srv, handle);
		}
	}
	m_IsAfterimagePrepared = true;
}

void MmdlActor::StartAfterimages(float Duration) noexcept
{
	if (!m_IsAfterimagePrepared) { return; }
	ClearAfterimages();
	if (std::isfinite(Duration) && Duration > 0.0f) { m_AfterimageEmitterRemaining = Duration; }
}

void MmdlActor::StartFinisherAfterimages(float Duration) noexcept
{
	ClearAfterimages();
	if (!m_IsAfterimagePrepared || !std::isfinite(Duration) || Duration <= 0.0f) { return; }
	m_IsFinisherAfterimage = true;
	m_AfterimageEmitterRemaining = Duration;
}

void MmdlActor::SetFinisherAfterimageEmission(bool Enabled) noexcept
{
	if (!m_IsFinisherAfterimage) { return; }
	m_IsFinisherAfterimageEmissionEnabled = Enabled;
	// 未描画の接近姿勢を、後の決めポーズで生成しない.
	if (!Enabled) { m_IsAfterimagePending = false; }
}

void MmdlActor::ClearAfterimages() noexcept
{
	for (AfterimageCell& cell : m_Afterimages) { cell.Remaining = 0.0f; }
	m_AfterimageEmitterRemaining = 0.0f;
	m_AfterimageSpawnElapsed = 0.0f;
	m_AfterimageUpdateDelta = 0.0f;
	m_IsAfterimagePending = false;
	m_IsFinisherAfterimage = false;
	m_IsFinisherAfterimageEmissionEnabled = true;
	m_AfterimageNextCell = 0;
}

#if _DEBUG
bool MmdlActor::TryGetAfterimageDebugSample(size_t Slot, unsigned int& Serial, DirectX::XMFLOAT3& Position,
	float& Alpha, std::uint64_t& CpuPoseHash, std::uint64_t& UploadPoseHash) const noexcept
{
	if (!m_IsAfterimagePrepared || Slot >= m_Afterimages.size()) { return false; }
	const AfterimageCell& cell = m_Afterimages[Slot];
	if (cell.Remaining <= 0.0f) { return false; }
	const UINT frame = m_Dx12.GetFrameIndex() % FRAME_BUFFER_COUNT;
	const PMX::TransformConstantBuffer* p_transform = cell.MappedTransform[frame];
	if (!p_transform || !cell.MappedBones[frame]) { return false; }
	Serial = cell.Serial;
	DirectX::XMStoreFloat3(&Position, p_transform->World.r[3]);
	Alpha = -p_transform->Padding.x;
	auto hash_palette = [](const DirectX::XMMATRIX* p_palette, size_t Count) noexcept {
		const unsigned char* p_bytes = reinterpret_cast<const unsigned char*>(p_palette);
		std::uint64_t hash = 14695981039346656037ull;
		for (size_t i = 0; i < Count * sizeof(DirectX::XMMATRIX); ++i) {
			hash = (hash ^ p_bytes[i]) * 1099511628211ull;
		}
		return hash;
	};
	CpuPoseHash = hash_palette(cell.Palette.data(), cell.Palette.size());
	UploadPoseHash = hash_palette(cell.MappedBones[frame], cell.Palette.size());
	return true;
}
#endif

void MmdlActor::SetOpacity(float Opacity) noexcept
{
	if (std::isfinite(Opacity)) { m_Opacity = std::clamp(Opacity, 0.0f, 1.0f); }
}

void MmdlActor::SetWorldMatrix(const DirectX::XMMATRIX& World) noexcept
{
	m_WorldMatrix = World;
	const UINT slot = m_Dx12.GetCurrentBackBufferIndex() % FRAME_BUFFER_COUNT;
	#if _DEBUG
	if (m_pMappedTransformCB[slot]) {
		TraceFacingUpload(this, "world_set", m_Dx12, slot, World, m_pMappedTransformCB[slot]->World,
			m_CurrentClipIndex, m_CurrentTime, m_IsBlending);
	}
#endif
	if (m_pMappedTransformCB[slot]) { m_pMappedTransformCB[slot]->World = World; }
}

void MmdlActor::SetFootIKEnabled(bool Enabled) noexcept
{
	if (m_IsFootIKEnabled == Enabled) { return; }
	m_IsFootIKEnabled = Enabled;
	for (FootIKState& foot : m_FootIK)
	{
		foot.Locked = false;
		foot.HasPrevious = false;
		foot.HasAnchor = false;
		foot.CanRelock = true;
		foot.Weight = 0.0f;
		foot.MinToeHeight = FLT_MAX;
	}
}

void MmdlActor::SetBlendFootClearance(bool Enabled, float GroundY) noexcept
{
	if (!Enabled || !std::isfinite(GroundY))
	{
		m_IsBlendFootClearanceEnabled = false;
		return;
	}
	m_IsBlendFootClearanceEnabled = true;
	m_BlendFootClearanceGroundY = GroundY;
}

void MmdlActor::InvalidateFootMatchedStop() noexcept
{
	m_IsFootStopActive = false;
	m_IsFootStopTarget[0] = false;
	m_IsFootStopTarget[1] = false;
	m_IsFootStopPreviousSampleAvailable[0] = false;
	m_IsFootStopPreviousSampleAvailable[1] = false;
	m_IsFootStopVelocityAvailable[0] = false;
	m_IsFootStopVelocityAvailable[1] = false;
	ClearStopPlantCompare();
	ClearTurnPlantCompare();
	ClearUnplantedStopCompare();
	ClearIdleFootPlant();
}

void MmdlActor::DiscardFootMatchedStopBlend() noexcept
{
	m_IsFootStopActive = false;
	m_IsFootStopTarget[0] = false;
	m_IsFootStopTarget[1] = false;
	// 停止ブレンドが終わっても踏み替えは続く.
}

namespace {
	bool IsStopPlantCompareEnabled()
	{
#if _DEBUG
		char value[8]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_STOP_PLANT_COMPARE", value, sizeof(value));
		if (length == 0) { return true; }
		if (length >= sizeof(value)) { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		return false;
#else
		return true;
#endif
	}
}

namespace {
	// 既定ON. 0を明示した起動だけ靴底補正を切る.
	bool IsStopSoleCompareEnabled()
	{
		static const bool s_Enabled = []() -> bool {
			char value[2]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_STOP_SOLE_COMPARE", value, sizeof(value));
			if (length == 0) { return true; }
			if (length == 1 && value[0] == '1') { return true; }
			if (length == 1 && value[0] == '0') { return false; }
			if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_STOP_SOLE_COMPAREは0か1で指定する.")); }
			return false;
		}();
		return s_Enabled;
	}
}

namespace {
	// 既定ON. 0を明示した起動だけ二足踏み替え比較を切る.
	bool IsUnplantedStopCompareEnabled()
	{
		static const bool s_Enabled = []() -> bool {
			char value[2]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_UNPLANTED_STOP_COMPARE", value, sizeof(value));
			if (length == 0) { return true; }
			if (length == 1 && value[0] == '1') { return true; }
			if (length == 1 && value[0] == '0') { return false; }
			if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_UNPLANTED_STOP_COMPAREは0か1で指定する.")); }
			return false;
		}();
		return s_Enabled;
	}
}

namespace {
	bool IsFootStopDescendant(const XSkeleton::SkeletalData& Skeleton, int Bone, int Ancestor)
	{
		if (Bone < 0 || Ancestor < 0) { return false; }
		int current = Bone;
		for (size_t step = 0; step < Skeleton.Bones.size() && current >= 0 &&
			current < static_cast<int>(Skeleton.Bones.size()); ++step)
		{
			if (current == Ancestor) { return true; }
			current = Skeleton.Bones[static_cast<size_t>(current)].ParentIndex;
		}
		return false;
	}
}

void MmdlActor::SetFootMatchedStopEnabled(bool Enabled)
{
	m_IsFootMatchedStopEnabled = Enabled;
	if (!Enabled)
	{
		InvalidateFootMatchedStop();
		return;
	}
	if (m_IsFootStopResolved)
	{
		InvalidateFootMatchedStop();
		return;
	}
	m_IsFootStopResolved = true;
	m_IsFootStopValid = false;
	InvalidateFootMatchedStop();
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0) { return; }
	for (size_t i = 0; i < bone_count; ++i) {
		const int parent = m_Skeleton.Bones[i].ParentIndex;
		if (parent < -1 || (parent >= 0 && static_cast<size_t>(parent) >= i)) { return; }
	}
	const int upper_l = m_Skeleton.FindBoneIndex("player_UpperLeg_L");
	const int upper_r = m_Skeleton.FindBoneIndex("player_UpperLeg_R");
	const int foot_l = m_Skeleton.FindBoneIndex("player_Foot_L");
	const int foot_r = m_Skeleton.FindBoneIndex("player_Foot_R");
	const int toe_l = m_Skeleton.FindBoneIndex("player_Toe_L");
	const int toe_r = m_Skeleton.FindBoneIndex("player_Toe_R");
	if (upper_l < 0 || upper_r < 0 || foot_l < 0 || foot_r < 0 || toe_l < 0 || toe_r < 0) { return; }
	if (!IsFootStopDescendant(m_Skeleton, foot_l, upper_l) ||
		!IsFootStopDescendant(m_Skeleton, toe_l, upper_l) ||
		!IsFootStopDescendant(m_Skeleton, foot_r, upper_r) ||
		!IsFootStopDescendant(m_Skeleton, toe_r, upper_r)) { return; }
	// 有効化時に脚マスクと基準高さを1回だけ作る.
	m_FootStopMask.assign(bone_count, 0);
	for (size_t i = 0; i < bone_count; ++i)
	{
		const int bone = static_cast<int>(i);
		if (IsFootStopDescendant(m_Skeleton, bone, upper_l)) { m_FootStopMask[i] = 1; }
		else if (IsFootStopDescendant(m_Skeleton, bone, upper_r)) { m_FootStopMask[i] = 2; }
	}
	std::vector<DirectX::XMMATRIX> bind_worlds(bone_count, DirectX::XMMatrixIdentity());
	for (size_t i = 0; i < bone_count; ++i)
	{
		const DirectX::XMMATRIX local = DirectX::XMLoadFloat4x4(&m_Skeleton.Bones[i].LocalBindMatrix);
		const int parent = m_Skeleton.Bones[i].ParentIndex;
		bind_worlds[i] = (parent >= 0 && static_cast<size_t>(parent) < i)
			? DirectX::XMMatrixMultiply(local, bind_worlds[static_cast<size_t>(parent)]) : local;
	}
	const float bind_l = DirectX::XMVectorGetY(bind_worlds[static_cast<size_t>(toe_l)].r[3]);
	const float bind_r = DirectX::XMVectorGetY(bind_worlds[static_cast<size_t>(toe_r)].r[3]);
	if (!std::isfinite(bind_l) || !std::isfinite(bind_r)) { m_FootStopMask.clear(); return; }
	m_FootStopToe[0] = toe_l;
	m_FootStopToe[1] = toe_r;
	m_FootStopBindY[0] = bind_l;
	m_FootStopBindY[1] = bind_r;
	m_StopPlantUpper[0] = m_StopPlantUpper[1] = -1;
	m_StopPlantLower[0] = m_StopPlantLower[1] = -1;
	m_StopPlantAnkle[0] = m_StopPlantAnkle[1] = -1;
	{
		const int upper[2] = {upper_l, upper_r};
		const int ankle[2] = {foot_l, foot_r};
		const int toe[2] = {toe_l, toe_r};
		const char* lower_name[2] = {"player_Foreleg_L", "player_Foreleg_R"};
		for (int side = 0; side < 2; ++side)
		{
			const int lower = m_Skeleton.FindBoneIndex(lower_name[side]);
			if (lower < 0 || upper[side] < 0 || ankle[side] < 0 || toe[side] < 0) { continue; }
			if (m_Skeleton.Bones[static_cast<size_t>(lower)].ParentIndex != upper[side]) { continue; }
			if (m_Skeleton.Bones[static_cast<size_t>(ankle[side])].ParentIndex != lower) { continue; }
			if (m_Skeleton.Bones[static_cast<size_t>(toe[side])].ParentIndex != ankle[side]) { continue; }
			m_StopPlantUpper[side] = upper[side];
			m_StopPlantLower[side] = lower;
			m_StopPlantAnkle[side] = ankle[side];
		}
	}
	m_IsFootStopValid = true;
	if (IsStopSoleCompareEnabled()) { InitializeStopSoleCompare(); }
}

void MmdlActor::InitializeStopSoleCompare()
{
	m_IsStopSoleCompareValid = false;
	m_StopSoleVertices[0].clear();
	m_StopSoleVertices[1].clear();
	m_StopSolePalette.clear();
	ClearUnplantedStopCompare();
	m_UnplantedStopSourceWorlds.clear();
	m_UnplantedStopTargetLocals.clear();
	m_UnplantedStopTargetWorlds.clear();
	for (int side = 0; side < 2; ++side)
	{
		m_StopSoleUpper[side] = m_StopPlantUpper[side];
		m_StopSoleLower[side] = m_StopPlantLower[side];
		m_StopSoleAnkle[side] = m_StopPlantAnkle[side];
		m_StopSoleToe[side] = m_FootStopToe[side];
	}
	if (!IsStopSoleCompareEnabled()) { return; }
	if (!m_IsFootMatchedStopEnabled || !m_IsFootStopValid) { return; }
	const size_t bone_count = m_Skeleton.Bones.size();
	const size_t slot_count = m_Skeleton.SkinSlots.size();
	if (bone_count == 0 || slot_count == 0) { return; }
	for (int side = 0; side < 2; ++side)
	{
		const int upper = m_StopSoleUpper[side];
		const int lower = m_StopSoleLower[side];
		const int ankle = m_StopSoleAnkle[side];
		const int toe = m_StopSoleToe[side];
		if (upper < 0 || lower < 0 || ankle < 0 || toe < 0) { return; }
		if (static_cast<size_t>(upper) >= bone_count || static_cast<size_t>(lower) >= bone_count ||
			static_cast<size_t>(ankle) >= bone_count || static_cast<size_t>(toe) >= bone_count) { return; }
		if (m_Skeleton.Bones[static_cast<size_t>(lower)].ParentIndex != upper ||
			m_Skeleton.Bones[static_cast<size_t>(ankle)].ParentIndex != lower ||
			m_Skeleton.Bones[static_cast<size_t>(toe)].ParentIndex != ankle) { return; }
	}
	if (!m_spResource) { return; }
	// CPU公開前に選んだ結果は共有骨格のときだけ使う. 所有コピーは従来どおり選び直す.
	std::vector<int> vertices[2];
	const std::vector<int>* prepared[2] = { nullptr, nullptr };
	if (&m_Skeleton == &m_spResource->GetSkeleton())
	{
		prepared[0] = m_spResource->FindPreparedStopSoleVertices(0, m_StopSoleAnkle[0], m_StopSoleToe[0]);
		prepared[1] = m_spResource->FindPreparedStopSoleVertices(1, m_StopSoleAnkle[1], m_StopSoleToe[1]);
	}
	if (prepared[0] != nullptr && prepared[1] != nullptr)
	{
		vertices[0] = *prepared[0];
		vertices[1] = *prepared[1];
	}
	else if (!StopSoleSelection::Build(m_spResource->GetModelData(), m_Skeleton,
		m_StopSoleAnkle[0], m_StopSoleToe[0], m_StopSoleAnkle[1], m_StopSoleToe[1], vertices)) { return; }
	m_StopSoleVertices[0] = std::move(vertices[0]);
	m_StopSoleVertices[1] = std::move(vertices[1]);
	m_StopSolePalette.assign(slot_count, DirectX::XMMatrixIdentity());
	m_IsStopSoleCompareValid = true;
	// 踏み替え比較用の作業領域. 毎フレームは確保しない.
	if (IsUnplantedStopCompareEnabled())
	{
		m_UnplantedStopSourceWorlds.assign(bone_count, DirectX::XMMatrixIdentity());
		m_UnplantedStopTargetLocals.assign(bone_count, DirectX::XMMatrixIdentity());
		m_UnplantedStopTargetWorlds.assign(bone_count, DirectX::XMMatrixIdentity());
	}
}

bool MmdlActor::MeasureStopSoleHeight(int Side, const std::vector<DirectX::XMMATRIX>& Worlds, float& OutWorldY)
{
	OutWorldY = 0.0f;
	if (!m_IsStopSoleCompareValid || Side < 0 || Side > 1 || !m_spResource) { return false; }
	const size_t bone_count = m_Skeleton.Bones.size();
	const size_t slot_count = m_Skeleton.SkinSlots.size();
	if (Worlds.size() != bone_count || m_StopSolePalette.size() != slot_count) { return false; }
	for (size_t i = 0; i < slot_count; ++i)
	{
		const XSkeleton::SkinSlot& skin_slot = m_Skeleton.SkinSlots[i];
		if (skin_slot.BoneIndex < 0 || static_cast<size_t>(skin_slot.BoneIndex) >= bone_count) { return false; }
		m_StopSolePalette[i] = DirectX::XMMatrixMultiply(
			DirectX::XMLoadFloat4x4(&skin_slot.OffsetMatrix), Worlds[static_cast<size_t>(skin_slot.BoneIndex)]);
	}
	const Model::ModelData& model = m_spResource->GetModelData();
	const std::vector<int>& vertices = m_StopSoleVertices[Side];
	if (vertices.empty()) { return false; }
	float minimum = FLT_MAX;
	for (const int id : vertices)
	{
		if (id < 0 || static_cast<size_t>(id) >= model.Vertices.size()) { return false; }
		const Model::Vertex& vertex = model.Vertices[static_cast<size_t>(id)];
		DirectX::XMVECTOR position = DirectX::XMVectorZero();
		float sum = 0.0f;
		for (int k = 0; k < 4; ++k)
		{
			const float influence = vertex.BoneWeights[k];
			if (!std::isfinite(influence) || influence < 0.0f) { return false; }
			if (influence <= 0.0f) { continue; }
			const uint32_t skin_slot = vertex.BoneIndices[k];
			if (skin_slot >= slot_count) { return false; }
			const int bone = m_Skeleton.SkinSlots[skin_slot].BoneIndex;
			if (bone < 0 || static_cast<size_t>(bone) >= bone_count) { return false; }
			position = DirectX::XMVectorAdd(position, DirectX::XMVectorScale(
				DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&vertex.Position), m_StopSolePalette[skin_slot]), influence));
			sum += influence;
		}
		if (!std::isfinite(sum) || sum <= 0.0001f) { return false; }
		DirectX::XMFLOAT3 world{};
		DirectX::XMStoreFloat3(&world, DirectX::XMVector3TransformCoord(
			DirectX::XMVectorScale(position, 1.0f / sum), m_WorldMatrix));
		if (!std::isfinite(world.x) || !std::isfinite(world.y) || !std::isfinite(world.z)) { return false; }
		if (world.y < minimum) { minimum = world.y; }
	}
	if (!std::isfinite(minimum)) { return false; }
	OutWorldY = minimum;
	return true;
}

void MmdlActor::ApplyStopSoleCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!IsStopSoleCompareEnabled()) { return; }
	if (!m_IsStopSoleCompareValid || !m_IsFootMatchedStopEnabled || !m_IsFootStopValid) { return; }
	if (m_IsFootIKEnabled) { return; }
#if _DEBUG
	if (m_IsDeadBlendingEnabled || m_IsDeadBlendingActive) { return; }
#endif
	if (m_IsMotionMatchingEnabled || m_IsExternallyDriven) { return; }
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0 || Locals.size() != bone_count || Worlds.size() != bone_count) { return; }
	if (m_CurrentClipIndex < 0 || static_cast<size_t>(m_CurrentClipIndex) >= m_Skeleton.Clips.size()) { return; }
	if (m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)].Name != "dual_sword_ue_idle_fk_v1") { return; }
	// 平地のアイドルだけを対象にする. 傾きや非一様スケールでは測り方が変わる.
	DirectX::XMVECTOR scale{}, rotation{}, translation{};
	if (!DirectX::XMMatrixDecompose(&scale, &rotation, &translation, m_WorldMatrix)) { return; }
	const float scale_x = DirectX::XMVectorGetX(scale);
	const float scale_y = DirectX::XMVectorGetY(scale);
	const float scale_z = DirectX::XMVectorGetZ(scale);
	if (!std::isfinite(scale_x) || !std::isfinite(scale_y) || !std::isfinite(scale_z) ||
		scale_x <= 0.0f || scale_y <= 0.0f || scale_z <= 0.0f) { return; }
	const float scale_tolerance = std::max(1.0e-4f, std::max(scale_x, std::max(scale_y, scale_z)) * 1.0e-3f);
	if (std::fabs(scale_x - scale_y) > scale_tolerance || std::fabs(scale_x - scale_z) > scale_tolerance) { return; }
	if (!std::isfinite(DirectX::XMVectorGetY(translation)) ||
		std::fabs(DirectX::XMVectorGetY(translation)) > 1.0e-4f) { return; }
	const DirectX::XMVECTOR y_axis = DirectX::XMVector3Normalize(m_WorldMatrix.r[1]);
	const float y_axis_x = DirectX::XMVectorGetX(y_axis);
	const float y_axis_y = DirectX::XMVectorGetY(y_axis);
	const float y_axis_z = DirectX::XMVectorGetZ(y_axis);
	if (!std::isfinite(y_axis_x) || !std::isfinite(y_axis_y) || !std::isfinite(y_axis_z) ||
		std::fabs(y_axis_x) > 1.0e-4f || std::fabs(y_axis_z) > 1.0e-4f || y_axis_y <= 0.0f) { return; }
	const float determinant = DirectX::XMVectorGetX(DirectX::XMMatrixDeterminant(m_WorldMatrix));
	if (!std::isfinite(determinant) || determinant <= 0.0f) { return; }
	const DirectX::XMMATRIX inverse_world = DirectX::XMMatrixInverse(nullptr, m_WorldMatrix);
	for (int r = 0; r < 4; ++r)
	{
		DirectX::XMFLOAT4 row{};
		DirectX::XMStoreFloat4(&row, inverse_world.r[r]);
		if (!std::isfinite(row.x) || !std::isfinite(row.y) || !std::isfinite(row.z) || !std::isfinite(row.w)) { return; }
	}
	const float floor_y = 0.0f;
	for (int side = 0; side < 2; ++side)
	{
		const int upper = m_StopSoleUpper[side];
		const int lower = m_StopSoleLower[side];
		const int ankle = m_StopSoleAnkle[side];
		const int toe = m_StopSoleToe[side];
		if (upper < 0 || lower < 0 || ankle < 0 || toe < 0) { continue; }
		if (static_cast<size_t>(upper) >= bone_count || static_cast<size_t>(lower) >= bone_count ||
			static_cast<size_t>(ankle) >= bone_count || static_cast<size_t>(toe) >= bone_count) { continue; }
		if (m_Skeleton.Bones[static_cast<size_t>(lower)].ParentIndex != upper ||
			m_Skeleton.Bones[static_cast<size_t>(ankle)].ParentIndex != lower ||
			m_Skeleton.Bones[static_cast<size_t>(toe)].ParentIndex != ankle) { continue; }
		if (m_StopSoleVertices[side].empty()) { continue; }
		for (int pass = 0; pass < 3; ++pass)
		{
			float height = 0.0f;
			if (!MeasureStopSoleHeight(side, Worlds, height)) { break; }
			const float penetration = floor_y - height;
			if (!std::isfinite(penetration) || penetration <= 0.0f) { break; }
			DirectX::XMFLOAT3 ankle_world{};
			DirectX::XMStoreFloat3(&ankle_world,
				DirectX::XMVector3TransformCoord(Worlds[static_cast<size_t>(ankle)].r[3], m_WorldMatrix));
			if (!std::isfinite(ankle_world.x) || !std::isfinite(ankle_world.y) || !std::isfinite(ankle_world.z)) { break; }
			DirectX::XMFLOAT3 target_world = ankle_world;
			target_world.y += penetration + STOP_SOLE_CLEARANCE_MARGIN;
			if (!std::isfinite(target_world.x) || !std::isfinite(target_world.y) || !std::isfinite(target_world.z)) { break; }
			DirectX::XMFLOAT3 target_local{};
			DirectX::XMStoreFloat3(&target_local,
				DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&target_world), inverse_world));
			if (!std::isfinite(target_local.x) || !std::isfinite(target_local.y) || !std::isfinite(target_local.z)) { break; }
			const DirectX::XMVECTOR hip = Worlds[static_cast<size_t>(upper)].r[3];
			const DirectX::XMVECTOR knee = Worlds[static_cast<size_t>(lower)].r[3];
			const DirectX::XMVECTOR foot = Worlds[static_cast<size_t>(ankle)].r[3];
			const float upper_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(knee, hip)));
			const float lower_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(foot, knee)));
			if (!std::isfinite(upper_length) || !std::isfinite(lower_length) ||
				upper_length < 0.0001f || lower_length < 0.0001f) { break; }
			const DirectX::XMVECTOR offset = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&target_local), hip);
			const float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(offset));
			const float min_reach = std::fabs(upper_length - lower_length) + 0.001f;
			const float max_reach = upper_length + lower_length - 0.001f;
			// 届かない目標をクランプするとXZが動くため、そのまま諦める.
			if (!std::isfinite(distance) || !std::isfinite(min_reach) || !std::isfinite(max_reach) ||
				max_reach <= min_reach || distance < min_reach || distance > max_reach) { break; }
			const DirectX::XMMATRIX saved_upper = Locals[static_cast<size_t>(upper)];
			const DirectX::XMMATRIX saved_lower = Locals[static_cast<size_t>(lower)];
			const DirectX::XMMATRIX saved_ankle = Locals[static_cast<size_t>(ankle)];
			SolveLeg(m_Skeleton, Locals, Worlds, upper, lower, ankle,
				DirectX::XMVectorSet(target_local.x, target_local.y, target_local.z, 0.0f));
			float corrected = 0.0f;
			if (!MeasureStopSoleHeight(side, Worlds, corrected) || !(corrected > height))
			{
				Locals[static_cast<size_t>(upper)] = saved_upper;
				Locals[static_cast<size_t>(lower)] = saved_lower;
				Locals[static_cast<size_t>(ankle)] = saved_ankle;
				RebuildLegWorlds(m_Skeleton, Locals, Worlds, upper);
				break;
			}
			if (corrected >= floor_y) { break; }
		}
	}
}

namespace {
	bool IsFiniteUnplantedStopMatrix(const DirectX::XMMATRIX& Matrix)
	{
		for (int row = 0; row < 4; ++row)
		{
			DirectX::XMFLOAT4 value{};
			DirectX::XMStoreFloat4(&value, Matrix.r[row]);
			if (!std::isfinite(value.x) || !std::isfinite(value.y) ||
				!std::isfinite(value.z) || !std::isfinite(value.w)) { return false; }
		}
		return true;
	}

	// 脚は正の一様スケールだけを扱う. 崩れていたら補正せず諦める.
	bool DecomposeUnplantedStopTransform(const DirectX::XMMATRIX& Matrix,
		DirectX::XMVECTOR& OutScale, DirectX::XMVECTOR& OutRotation, DirectX::XMVECTOR& OutTranslation)
	{
		if (!IsFiniteUnplantedStopMatrix(Matrix)) { return false; }
		if (!DirectX::XMMatrixDecompose(&OutScale, &OutRotation, &OutTranslation, Matrix)) { return false; }
		const float scale_x = DirectX::XMVectorGetX(OutScale);
		const float scale_y = DirectX::XMVectorGetY(OutScale);
		const float scale_z = DirectX::XMVectorGetZ(OutScale);
		if (!std::isfinite(scale_x) || !std::isfinite(scale_y) || !std::isfinite(scale_z) ||
			scale_x <= 0.0f || scale_y <= 0.0f || scale_z <= 0.0f) { return false; }
		const float scale_tolerance = std::max(1.0e-4f, std::max(scale_x, std::max(scale_y, scale_z)) * 1.0e-3f);
		if (std::fabs(scale_x - scale_y) > scale_tolerance || std::fabs(scale_x - scale_z) > scale_tolerance) { return false; }
		OutRotation = DirectX::XMQuaternionNormalize(OutRotation);
		DirectX::XMFLOAT4 rotation{};
		DirectX::XMFLOAT3 translation{};
		DirectX::XMStoreFloat4(&rotation, OutRotation);
		DirectX::XMStoreFloat3(&translation, OutTranslation);
		if (!std::isfinite(rotation.x) || !std::isfinite(rotation.y) ||
			!std::isfinite(rotation.z) || !std::isfinite(rotation.w) ||
			!std::isfinite(translation.x) || !std::isfinite(translation.y) || !std::isfinite(translation.z)) { return false; }
		return true;
	}

	// 平地・直立・正の一様スケールのときだけ、Actor空間との往復を許す.
	bool ValidateUnplantedStopActorWorld(const DirectX::XMMATRIX& World,
		DirectX::XMMATRIX& OutInverse, DirectX::XMVECTOR& OutRotation, float& OutScale)
	{
		DirectX::XMVECTOR scale{}, rotation{}, translation{};
		if (!DirectX::XMMatrixDecompose(&scale, &rotation, &translation, World)) { return false; }
		const float scale_x = DirectX::XMVectorGetX(scale);
		const float scale_y = DirectX::XMVectorGetY(scale);
		const float scale_z = DirectX::XMVectorGetZ(scale);
		if (!std::isfinite(scale_x) || !std::isfinite(scale_y) || !std::isfinite(scale_z) ||
			scale_x <= 0.0f || scale_y <= 0.0f || scale_z <= 0.0f) { return false; }
		const float scale_tolerance = std::max(1.0e-4f, std::max(scale_x, std::max(scale_y, scale_z)) * 1.0e-3f);
		if (std::fabs(scale_x - scale_y) > scale_tolerance || std::fabs(scale_x - scale_z) > scale_tolerance) { return false; }
		if (!std::isfinite(DirectX::XMVectorGetY(translation)) ||
			std::fabs(DirectX::XMVectorGetY(translation)) > 1.0e-4f) { return false; }
		const DirectX::XMVECTOR y_axis = DirectX::XMVector3Normalize(World.r[1]);
		if (!std::isfinite(DirectX::XMVectorGetX(y_axis)) || !std::isfinite(DirectX::XMVectorGetY(y_axis)) ||
			!std::isfinite(DirectX::XMVectorGetZ(y_axis)) ||
			std::fabs(DirectX::XMVectorGetX(y_axis)) > 1.0e-4f ||
			std::fabs(DirectX::XMVectorGetZ(y_axis)) > 1.0e-4f ||
			DirectX::XMVectorGetY(y_axis) <= 0.0f) { return false; }
		const float determinant = DirectX::XMVectorGetX(DirectX::XMMatrixDeterminant(World));
		if (!std::isfinite(determinant) || determinant <= 0.0f) { return false; }
		OutInverse = DirectX::XMMatrixInverse(nullptr, World);
		if (!IsFiniteUnplantedStopMatrix(OutInverse)) { return false; }
		OutRotation = DirectX::XMQuaternionNormalize(rotation);
		DirectX::XMFLOAT4 rotation_value{};
		DirectX::XMStoreFloat4(&rotation_value, OutRotation);
		if (!std::isfinite(rotation_value.x) || !std::isfinite(rotation_value.y) ||
			!std::isfinite(rotation_value.z) || !std::isfinite(rotation_value.w)) { return false; }
		OutScale = scale_x;
		return true;
	}

	// 踏み替え中にActorが動いたら即座に止める.
	bool IsSameUnplantedStopActorWorld(const DirectX::XMMATRIX& Left, const DirectX::XMMATRIX& Right)
	{
		for (int row = 0; row < 4; ++row)
		{
			DirectX::XMFLOAT4 left{};
			DirectX::XMFLOAT4 right{};
			DirectX::XMStoreFloat4(&left, Left.r[row]);
			DirectX::XMStoreFloat4(&right, Right.r[row]);
			if (left.x != right.x || left.y != right.y || left.z != right.z || left.w != right.w) { return false; }
		}
		return true;
	}

	bool AreUnplantedStopChainsValid(const XSkeleton::SkeletalData& Skeleton,
		const int (&Upper)[2], const int (&Lower)[2], const int (&Ankle)[2], const int (&Toe)[2])
	{
		const size_t bone_count = Skeleton.Bones.size();
		if (bone_count == 0) { return false; }
		for (size_t i = 0; i < bone_count; ++i)
		{
			const int parent = Skeleton.Bones[i].ParentIndex;
			if (parent < -1 || (parent >= 0 && static_cast<size_t>(parent) >= i)) { return false; }
		}
		for (int side = 0; side < 2; ++side)
		{
			const int upper = Upper[side];
			const int lower = Lower[side];
			const int ankle = Ankle[side];
			const int toe = Toe[side];
			if (upper < 0 || lower < 0 || ankle < 0 || toe < 0) { return false; }
			if (static_cast<size_t>(upper) >= bone_count || static_cast<size_t>(lower) >= bone_count ||
				static_cast<size_t>(ankle) >= bone_count || static_cast<size_t>(toe) >= bone_count) { return false; }
			if (Skeleton.Bones[static_cast<size_t>(lower)].ParentIndex != upper ||
				Skeleton.Bones[static_cast<size_t>(ankle)].ParentIndex != lower ||
				Skeleton.Bones[static_cast<size_t>(toe)].ParentIndex != ankle) { return false; }
		}
		return true;
	}

	bool BuildUnplantedStopWorlds(const XSkeleton::SkeletalData& Skeleton,
		const std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
	{
		const size_t bone_count = Skeleton.Bones.size();
		if (bone_count == 0 || Locals.size() != bone_count || Worlds.size() != bone_count) { return false; }
		for (size_t i = 0; i < bone_count; ++i)
		{
			if (!IsFiniteUnplantedStopMatrix(Locals[i])) { return false; }
			const int parent = Skeleton.Bones[i].ParentIndex;
			if (parent < -1 || (parent >= 0 && static_cast<size_t>(parent) >= i)) { return false; }
			Worlds[i] = parent >= 0
				? DirectX::XMMatrixMultiply(Locals[i], Worlds[static_cast<size_t>(parent)]) : Locals[i];
			if (!IsFiniteUnplantedStopMatrix(Worlds[i])) { return false; }
		}
		return true;
	}

	// 通常の姿勢評価と同じ補間とルート水平移動の打ち消しを使う.
	bool EvaluateUnplantedStopClipLocals(const XSkeleton::SkeletalData& Skeleton,
		const XSkeleton::AnimationClip& Clip, float Time, std::vector<DirectX::XMMATRIX>& OutLocals)
	{
		const size_t bone_count = Skeleton.Bones.size();
		if (bone_count == 0 || OutLocals.size() != bone_count) { return false; }
		for (size_t i = 0; i < bone_count; ++i)
		{
			const XSkeleton::Bone& bone = Skeleton.Bones[i];
			const XSkeleton::BoneAnimation* p_animation = nullptr;
			for (const XSkeleton::BoneAnimation& animation : Clip.BoneAnimations)
			{
				if (animation.BoneIndex == static_cast<int>(i)) { p_animation = &animation; break; }
			}
			DirectX::XMMATRIX local = MmdlPlayback::SampleBoneLocalTransform(bone, p_animation, Time);
			if (bone.ParentIndex < 0)
			{
				local.r[3] = DirectX::XMVectorSet(
					bone.LocalBindMatrix.m[3][0],
					DirectX::XMVectorGetY(local.r[3]),
					bone.LocalBindMatrix.m[3][2],
					1.0f);
			}
			if (!IsFiniteUnplantedStopMatrix(local)) { return false; }
			OutLocals[i] = local;
		}
		return true;
	}

	// 既存SolveLegのクランプに任せず、届かない計画はここで弾く.
	bool CheckUnplantedStopReach(const DirectX::XMMATRIX& UpperWorld, const DirectX::XMMATRIX& LowerWorld,
		const DirectX::XMMATRIX& AnkleWorld, DirectX::FXMVECTOR Target)
	{
		const DirectX::XMVECTOR hip = UpperWorld.r[3];
		const DirectX::XMVECTOR knee = LowerWorld.r[3];
		const DirectX::XMVECTOR foot = AnkleWorld.r[3];
		const float upper_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(knee, hip)));
		const float lower_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(foot, knee)));
		if (!std::isfinite(upper_length) || !std::isfinite(lower_length) ||
			upper_length < 0.0001f || lower_length < 0.0001f) { return false; }
		const float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(Target, hip)));
		const float min_reach = std::fabs(upper_length - lower_length) + 0.001f;
		const float max_reach = upper_length + lower_length - 0.001f;
		if (!std::isfinite(distance) || !std::isfinite(min_reach) || !std::isfinite(max_reach) ||
			max_reach <= min_reach || distance < min_reach || distance > max_reach) { return false; }
		return true;
	}
}

void MmdlActor::ClearUnplantedStopCompare() noexcept
{
	m_IsUnplantedStopPending = false;
	m_IsUnplantedStopActive = false;
	m_UnplantedStopElapsed = 0.0f;
	m_UnplantedStopSupportSide = -1;
	m_UnplantedStopActorWorld = DirectX::XMMatrixIdentity();
	for (UnplantedStopLeg& leg : m_UnplantedStopLeg) { leg = UnplantedStopLeg{}; }
}

bool MmdlActor::InitializeUnplantedStopCompare(const std::vector<DirectX::XMMATRIX>& Locals,
	const std::vector<DirectX::XMMATRIX>& Worlds)
{
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0 || Locals.size() != bone_count || Worlds.size() != bone_count) { return false; }
	if (m_UnplantedStopSourceWorlds.size() != bone_count ||
		m_UnplantedStopTargetLocals.size() != bone_count ||
		m_UnplantedStopTargetWorlds.size() != bone_count) { return false; }
	if (m_BlendSourceLocals.size() != bone_count) { return false; }
	if (!AreUnplantedStopChainsValid(m_Skeleton, m_StopSoleUpper, m_StopSoleLower, m_StopSoleAnkle, m_StopSoleToe)) { return false; }
	if (m_CurrentClipIndex < 0 || static_cast<size_t>(m_CurrentClipIndex) >= m_Skeleton.Clips.size()) { return false; }
	const XSkeleton::AnimationClip& clip = m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)];
	if (clip.Name != "dual_sword_ue_idle_fk_v1" || clip.MaxTime == 0) { return false; }
	const float ticks = static_cast<float>(m_Skeleton.TicksPerSecond);
	if (!std::isfinite(ticks) || ticks <= 0.0f) { return false; }
	if (!std::isfinite(m_CurrentTime) || !std::isfinite(m_PlaybackSpeed) || m_PlaybackSpeed < 0.0f) { return false; }
	DirectX::XMMATRIX inverse_world{};
	DirectX::XMVECTOR actor_rotation{};
	float actor_scale = 0.0f;
	if (!ValidateUnplantedStopActorWorld(m_WorldMatrix, inverse_world, actor_rotation, actor_scale)) { return false; }

	// 遷移前の素の姿勢から支持足を選ぶ. 接地候補の高さ判定は広げない.
	if (!BuildUnplantedStopWorlds(m_Skeleton, m_BlendSourceLocals, m_UnplantedStopSourceWorlds)) { return false; }
	int support = -1;
	float support_height = FLT_MAX;
	for (int side = 0; side < 2; ++side)
	{
		float height = 0.0f;
		if (!MeasureStopSoleHeight(side, m_UnplantedStopSourceWorlds, height) || !std::isfinite(height)) { return false; }
		if (height <= STOP_SOLE_CLEARANCE_MARGIN && height < support_height)
		{
			support_height = height;
			support = side;
		}
	}
	if (support < 0) { return false; }

	// 開始姿勢は今フレームの補正済み出力をそのまま使う.
	for (int side = 0; side < 2; ++side)
	{
		const int ankle = m_StopSoleAnkle[side];
		const int toe = m_StopSoleToe[side];
		UnplantedStopLeg& leg = m_UnplantedStopLeg[side];
		leg.StartAnkleModel = Worlds[static_cast<size_t>(ankle)];
		const DirectX::XMMATRIX ankle_world = DirectX::XMMatrixMultiply(leg.StartAnkleModel, m_WorldMatrix);
		DirectX::XMVECTOR scale{}, rotation{}, translation{};
		if (!DecomposeUnplantedStopTransform(ankle_world, scale, rotation, translation)) { return false; }
		DirectX::XMStoreFloat3(&leg.StartAnkleWorld, translation);
		DirectX::XMStoreFloat4(&leg.StartAnkleRotation, rotation);
		leg.StartToeLocal = Locals[static_cast<size_t>(toe)];
		if (!DecomposeUnplantedStopTransform(leg.StartToeLocal, scale, rotation, translation)) { return false; }
	}

	const float duration = UNPLANTED_STOP_TOTAL_TIME;
	const float future = MmdlPlayback::AdvanceTime(m_CurrentTime, static_cast<float>(clip.MaxTime),
		duration * ticks * m_PlaybackSpeed, m_IsAnimationLooping);
	if (!std::isfinite(future)) { return false; }
	if (!EvaluateUnplantedStopClipLocals(m_Skeleton, clip, future, m_UnplantedStopTargetLocals)) { return false; }
	if (!BuildUnplantedStopWorlds(m_Skeleton, m_UnplantedStopTargetLocals, m_UnplantedStopTargetWorlds)) { return false; }
	ApplyStopSoleCompare(m_UnplantedStopTargetLocals, m_UnplantedStopTargetWorlds);
	for (int side = 0; side < 2; ++side)
	{
		const int ankle = m_StopSoleAnkle[side];
		const int toe = m_StopSoleToe[side];
		UnplantedStopLeg& leg = m_UnplantedStopLeg[side];
		leg.EndAnkleModel = m_UnplantedStopTargetWorlds[static_cast<size_t>(ankle)];
		const DirectX::XMMATRIX ankle_world = DirectX::XMMatrixMultiply(leg.EndAnkleModel, m_WorldMatrix);
		DirectX::XMVECTOR scale{}, rotation{}, translation{};
		if (!DecomposeUnplantedStopTransform(ankle_world, scale, rotation, translation)) { return false; }
		DirectX::XMStoreFloat3(&leg.EndAnkleWorld, translation);
		DirectX::XMStoreFloat4(&leg.EndAnkleRotation, rotation);
		leg.EndToeLocal = m_UnplantedStopTargetLocals[static_cast<size_t>(toe)];
		if (!DecomposeUnplantedStopTransform(leg.EndToeLocal, scale, rotation, translation)) { return false; }
	}

	// 途中の補間ではなく、両端の脚変換そのものが健全か確認する.
	for (int side = 0; side < 2; ++side)
	{
		const int chain[4] = {m_StopSoleUpper[side], m_StopSoleLower[side], m_StopSoleAnkle[side], m_StopSoleToe[side]};
		for (int bone = 0; bone < 4; ++bone)
		{
			const size_t index = static_cast<size_t>(chain[bone]);
			DirectX::XMVECTOR scale{}, rotation{}, translation{};
			if (!DecomposeUnplantedStopTransform(Locals[index], scale, rotation, translation)) { return false; }
			if (!DecomposeUnplantedStopTransform(Worlds[index], scale, rotation, translation)) { return false; }
			if (!DecomposeUnplantedStopTransform(m_UnplantedStopTargetLocals[index], scale, rotation, translation)) { return false; }
			if (!DecomposeUnplantedStopTransform(m_UnplantedStopTargetWorlds[index], scale, rotation, translation)) { return false; }
		}
	}

	m_UnplantedStopSupportSide = support;
	m_UnplantedStopElapsed = 0.0f;
	m_UnplantedStopActorWorld = m_WorldMatrix;
	m_IsUnplantedStopPending = false;
	m_IsUnplantedStopActive = true;
	return true;
}

void MmdlActor::ClearIdleFootPlant() noexcept
{
	m_IsIdleFootPlantArmed = false;
	m_IsIdleFootPlantWorldAvailable = false;
	m_IsIdleFootPlantAnchored[0] = m_IsIdleFootPlantAnchored[1] = false;
}

void MmdlActor::ApplyIdleFootPlant(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!m_IsIdleFootPlantArmed) { return; }
	if (!m_IsFootMatchedStopEnabled || !m_IsStopSoleCompareValid || m_IsFootIKEnabled ||
		m_IsMotionMatchingEnabled || m_IsExternallyDriven || !IsStopSoleCompareEnabled() ||
		m_CurrentClipIndex < 0 || static_cast<size_t>(m_CurrentClipIndex) >= m_Skeleton.Clips.size() ||
		m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)].Name != "dual_sword_ue_idle_fk_v1") {
		ClearIdleFootPlant(); return;
	}
#if _DEBUG
	if (m_IsDeadBlendingEnabled || m_IsDeadBlendingActive) { ClearIdleFootPlant(); return; }
#endif
	// 踏み替えが終わるまでは、既存の停止軌道を優先する.
	if (m_IsBlending || m_IsFootStopActive || m_IsStopPlantActive || m_IsUnplantedStopPending || m_IsUnplantedStopActive) { return; }
	if (Locals.size() != m_Skeleton.Bones.size() || Worlds.size() != Locals.size() ||
		!AreUnplantedStopChainsValid(m_Skeleton, m_StopSoleUpper, m_StopSoleLower, m_StopSoleAnkle, m_StopSoleToe)) {
		ClearIdleFootPlant(); return;
	}
	DirectX::XMMATRIX inverse_world{};
	DirectX::XMVECTOR actor_rotation{};
	float actor_scale = 0.0f;
	if (!ValidateUnplantedStopActorWorld(m_WorldMatrix, inverse_world, actor_rotation, actor_scale)) { ClearIdleFootPlant(); return; }
	if (!m_IsIdleFootPlantWorldAvailable) {
		m_IdleFootPlantActorWorld = m_WorldMatrix;
		m_IsIdleFootPlantWorldAvailable = true;
	}
	if (!IsSameUnplantedStopActorWorld(m_IdleFootPlantActorWorld, m_WorldMatrix)) { ClearIdleFootPlant(); return; }
	for (int side = 0; side < 2; ++side) {
		float sole_y = 0.0f;
		if (!MeasureStopSoleHeight(side, Worlds, sole_y) || std::fabs(sole_y) > STOP_SOLE_CLEARANCE_MARGIN * 4.0f) {
			m_IsIdleFootPlantAnchored[side] = false;
			continue;
		}
		const int upper = m_StopSoleUpper[side], lower = m_StopSoleLower[side], ankle = m_StopSoleAnkle[side];
		DirectX::XMFLOAT3 ankle_world{};
		DirectX::XMStoreFloat3(&ankle_world, DirectX::XMVector3TransformCoord(Worlds[static_cast<size_t>(ankle)].r[3], m_WorldMatrix));
		if (!std::isfinite(ankle_world.x) || !std::isfinite(ankle_world.y) || !std::isfinite(ankle_world.z)) { ClearIdleFootPlant(); return; }
		if (!m_IsIdleFootPlantAnchored[side]) {
			m_IdleFootPlantAnchor[side] = ankle_world;
			m_IsIdleFootPlantAnchored[side] = true;
			continue;
		}
		// 待機の呼吸で足を横滑りさせない. 高さと足首の向きは元の姿勢を残す.
		const DirectX::XMFLOAT3 target_world{ m_IdleFootPlantAnchor[side].x, ankle_world.y, m_IdleFootPlantAnchor[side].z };
		const DirectX::XMVECTOR target = DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&target_world), inverse_world);
		if (!CheckUnplantedStopReach(Worlds[static_cast<size_t>(upper)], Worlds[static_cast<size_t>(lower)], Worlds[static_cast<size_t>(ankle)], target)) {
			m_IsIdleFootPlantAnchored[side] = false;
			continue;
		}
		DirectX::XMVECTOR scale{}, rotation{}, translation{};
		if (!DecomposeUnplantedStopTransform(Worlds[static_cast<size_t>(ankle)], scale, rotation, translation)) { ClearIdleFootPlant(); return; }
		const std::array<DirectX::XMMATRIX, 3> saved{ Locals[static_cast<size_t>(upper)], Locals[static_cast<size_t>(lower)], Locals[static_cast<size_t>(ankle)] };
		SolveLeg(m_Skeleton, Locals, Worlds, upper, lower, ankle, target);
		const DirectX::XMVECTOR solved_position = Worlds[static_cast<size_t>(ankle)].r[3];
		const float target_error = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(solved_position, target))) * actor_scale;
		const DirectX::XMMATRIX oriented = DirectX::XMMatrixAffineTransformation(scale, DirectX::XMVectorZero(), rotation, solved_position);
		Locals[static_cast<size_t>(ankle)] = DirectX::XMMatrixMultiply(oriented, DirectX::XMMatrixInverse(nullptr, Worlds[static_cast<size_t>(lower)]));
		RebuildLegWorlds(m_Skeleton, Locals, Worlds, ankle);
		float corrected_sole = 0.0f;
		if (!std::isfinite(target_error) || target_error > STOP_SOLE_CLEARANCE_MARGIN * 4.0f ||
			!IsFiniteUnplantedStopMatrix(Locals[static_cast<size_t>(ankle)]) ||
			!MeasureStopSoleHeight(side, Worlds, corrected_sole) ||
			std::fabs(corrected_sole - sole_y) > STOP_SOLE_CLEARANCE_MARGIN * 4.0f) {
			Locals[static_cast<size_t>(upper)] = saved[0];
			Locals[static_cast<size_t>(lower)] = saved[1];
			Locals[static_cast<size_t>(ankle)] = saved[2];
			RebuildLegWorlds(m_Skeleton, Locals, Worlds, upper);
			m_IsIdleFootPlantAnchored[side] = false;
		}
	}
}

void MmdlActor::ApplyUnplantedStopCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!IsUnplantedStopCompareEnabled()) { return; }
	if (!m_IsUnplantedStopPending && !m_IsUnplantedStopActive) { return; }
	if (!m_IsFootMatchedStopEnabled || !m_IsFootStopValid || !m_IsStopSoleCompareValid) { ClearUnplantedStopCompare(); return; }
	if (m_IsFootStopActive || m_IsStopPlantActive) { ClearUnplantedStopCompare(); return; }
	if (m_IsFootIKEnabled) { ClearUnplantedStopCompare(); return; }
	if (m_IsMotionMatchingEnabled || m_IsExternallyDriven) { ClearUnplantedStopCompare(); return; }
#if _DEBUG
	if (m_IsDeadBlendingEnabled || m_IsDeadBlendingActive) { ClearUnplantedStopCompare(); return; }
#endif
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0 || Locals.size() != bone_count || Worlds.size() != bone_count ||
		m_UnplantedStopSourceWorlds.size() != bone_count ||
		m_UnplantedStopTargetLocals.size() != bone_count ||
		m_UnplantedStopTargetWorlds.size() != bone_count) { ClearUnplantedStopCompare(); return; }
	if (!AreUnplantedStopChainsValid(m_Skeleton, m_StopSoleUpper, m_StopSoleLower, m_StopSoleAnkle, m_StopSoleToe)) { ClearUnplantedStopCompare(); return; }
	if (m_CurrentClipIndex < 0 || static_cast<size_t>(m_CurrentClipIndex) >= m_Skeleton.Clips.size()) { ClearUnplantedStopCompare(); return; }
	if (m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)].Name != "dual_sword_ue_idle_fk_v1") { ClearUnplantedStopCompare(); return; }
	DirectX::XMMATRIX inverse_world{};
	DirectX::XMVECTOR actor_rotation{};
	float actor_scale = 0.0f;
	if (!ValidateUnplantedStopActorWorld(m_WorldMatrix, inverse_world, actor_rotation, actor_scale)) { ClearUnplantedStopCompare(); return; }
	if (!std::isfinite(m_LocalHeight) || m_LocalHeight <= 0.000001f) { ClearUnplantedStopCompare(); return; }
	const float world_visual_height = m_LocalHeight * actor_scale;
	if (!std::isfinite(world_visual_height) || world_visual_height <= 0.0f) { ClearUnplantedStopCompare(); return; }
	const float dt = GameTime::GetDeltaTime();
	if (!std::isfinite(dt) || dt < 0.0f || dt > 0.25f) { ClearUnplantedStopCompare(); return; }

	if (m_IsUnplantedStopPending)
	{
		if (!InitializeUnplantedStopCompare(Locals, Worlds)) { ClearUnplantedStopCompare(); }
		return;
	}
	if (!IsSameUnplantedStopActorWorld(m_UnplantedStopActorWorld, m_WorldMatrix)) { ClearUnplantedStopCompare(); return; }
	const int support = m_UnplantedStopSupportSide;
	if (support < 0 || support > 1) { ClearUnplantedStopCompare(); return; }
	if (dt != 0.0f)
	{
		const float elapsed = m_UnplantedStopElapsed + dt;
		if (!std::isfinite(elapsed)) { ClearUnplantedStopCompare(); return; }
		m_UnplantedStopElapsed = elapsed;
	}
	if (m_UnplantedStopElapsed >= UNPLANTED_STOP_TOTAL_TIME) { ClearUnplantedStopCompare(); return; }

	int chain[2][4]{};
	DirectX::XMMATRIX saved[2][4]{};
	for (int side = 0; side < 2; ++side)
	{
		chain[side][0] = m_StopSoleUpper[side];
		chain[side][1] = m_StopSoleLower[side];
		chain[side][2] = m_StopSoleAnkle[side];
		chain[side][3] = m_StopSoleToe[side];
		for (int bone = 0; bone < 4; ++bone) { saved[side][bone] = Locals[static_cast<size_t>(chain[side][bone])]; }
	}
	const auto rollback = [&]() {
		for (int side = 0; side < 2; ++side)
		{
			for (int bone = 0; bone < 4; ++bone) { Locals[static_cast<size_t>(chain[side][bone])] = saved[side][bone]; }
		}
		RebuildLegWorlds(m_Skeleton, Locals, Worlds, std::min(chain[0][0], chain[1][0]));
		ClearUnplantedStopCompare();
	};

	bool stepped[2] = {false, false};
	DirectX::XMFLOAT4 desired_world_rotation[2]{};
	DirectX::XMFLOAT3 desired_world_position[2]{};
	for (int side = 0; side < 2; ++side)
	{
		const float step_start = side == support ? UNPLANTED_STOP_STEP_TIME : 0.0f;
		const float u = std::clamp((m_UnplantedStopElapsed - step_start) / UNPLANTED_STOP_STEP_TIME, 0.0f, 1.0f);
		if (!std::isfinite(u)) { rollback(); return; }
		const float s = u * u * u * (10.0f - 15.0f * u + 6.0f * u * u);
		if (!std::isfinite(s)) { rollback(); return; }
		const UnplantedStopLeg& leg = m_UnplantedStopLeg[side];
		DirectX::XMFLOAT3 target_world{};
		target_world.x = leg.StartAnkleWorld.x + (leg.EndAnkleWorld.x - leg.StartAnkleWorld.x) * s;
		target_world.y = leg.StartAnkleWorld.y + (leg.EndAnkleWorld.y - leg.StartAnkleWorld.y) * s;
		target_world.z = leg.StartAnkleWorld.z + (leg.EndAnkleWorld.z - leg.StartAnkleWorld.z) * s;
		target_world.y += world_visual_height * 0.06f * 16.0f * u * u * (1.0f - u) * (1.0f - u);
		if (!std::isfinite(target_world.x) || !std::isfinite(target_world.y) || !std::isfinite(target_world.z)) { rollback(); return; }
		DirectX::XMVECTOR world_rotation = DirectX::XMQuaternionSlerp(
			DirectX::XMLoadFloat4(&leg.StartAnkleRotation), DirectX::XMLoadFloat4(&leg.EndAnkleRotation), s);
		world_rotation = DirectX::XMQuaternionNormalize(world_rotation);
		DirectX::XMFLOAT4 world_rotation_value{};
		DirectX::XMStoreFloat4(&world_rotation_value, world_rotation);
		if (!std::isfinite(world_rotation_value.x) || !std::isfinite(world_rotation_value.y) ||
			!std::isfinite(world_rotation_value.z) || !std::isfinite(world_rotation_value.w)) { rollback(); return; }
		DirectX::XMFLOAT3 target_model{};
		DirectX::XMStoreFloat3(&target_model,
			DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&target_world), inverse_world));
		if (!std::isfinite(target_model.x) || !std::isfinite(target_model.y) || !std::isfinite(target_model.z)) { rollback(); return; }
		const int upper = chain[side][0];
		const int lower = chain[side][1];
		const int ankle = chain[side][2];
		const int toe = chain[side][3];
		if (!CheckUnplantedStopReach(Worlds[static_cast<size_t>(upper)], Worlds[static_cast<size_t>(lower)],
			Worlds[static_cast<size_t>(ankle)], DirectX::XMLoadFloat3(&target_model))) { rollback(); return; }
		SolveLeg(m_Skeleton, Locals, Worlds, upper, lower, ankle, DirectX::XMLoadFloat3(&target_model));
		DirectX::XMVECTOR solved_scale{}, solved_rotation{}, solved_translation{};
		if (!DecomposeUnplantedStopTransform(Worlds[static_cast<size_t>(ankle)], solved_scale, solved_rotation, solved_translation)) { rollback(); return; }
		DirectX::XMVECTOR desired_model_rotation = DirectX::XMQuaternionMultiply(world_rotation,
			DirectX::XMQuaternionInverse(actor_rotation));
		desired_model_rotation = DirectX::XMQuaternionNormalize(desired_model_rotation);
		DirectX::XMFLOAT4 desired_model_rotation_value{};
		DirectX::XMStoreFloat4(&desired_model_rotation_value, desired_model_rotation);
		if (!std::isfinite(desired_model_rotation_value.x) || !std::isfinite(desired_model_rotation_value.y) ||
			!std::isfinite(desired_model_rotation_value.z) || !std::isfinite(desired_model_rotation_value.w)) { rollback(); return; }
		// 足首の向きだけ補間回転へ揃え、位置とスケールは解いた結果を残す.
		const DirectX::XMMATRIX oriented = DirectX::XMMatrixAffineTransformation(
			solved_scale, DirectX::XMVectorZero(), desired_model_rotation, solved_translation);
		const DirectX::XMMATRIX inverse_lower = DirectX::XMMatrixInverse(nullptr, Worlds[static_cast<size_t>(lower)]);
		Locals[static_cast<size_t>(ankle)] = DirectX::XMMatrixMultiply(oriented, inverse_lower);
		if (!IsFiniteUnplantedStopMatrix(Locals[static_cast<size_t>(ankle)])) { rollback(); return; }
		RebuildLegWorlds(m_Skeleton, Locals, Worlds, ankle);
		DirectX::XMVECTOR start_toe_scale{}, start_toe_rotation{}, start_toe_translation{};
		DirectX::XMVECTOR end_toe_scale{}, end_toe_rotation{}, end_toe_translation{};
		if (!DecomposeUnplantedStopTransform(leg.StartToeLocal, start_toe_scale, start_toe_rotation, start_toe_translation)) { rollback(); return; }
		if (!DecomposeUnplantedStopTransform(leg.EndToeLocal, end_toe_scale, end_toe_rotation, end_toe_translation)) { rollback(); return; }
		const DirectX::XMMATRIX toe_local = DirectX::XMMatrixAffineTransformation(
			DirectX::XMVectorLerp(start_toe_scale, end_toe_scale, s), DirectX::XMVectorZero(),
			DirectX::XMQuaternionSlerp(start_toe_rotation, end_toe_rotation, s),
			DirectX::XMVectorLerp(start_toe_translation, end_toe_translation, s));
		if (!IsFiniteUnplantedStopMatrix(toe_local)) { rollback(); return; }
		Locals[static_cast<size_t>(toe)] = toe_local;
		RebuildLegWorlds(m_Skeleton, Locals, Worlds, toe);
		stepped[side] = true;
		desired_world_rotation[side] = world_rotation_value;
		desired_world_position[side] = target_world;
	}
	if (!stepped[0] && !stepped[1]) { return; }

	// 靴底だけ床へ戻す. XZは意図した踏み位置を保つ.
	ApplyStopSoleCompare(Locals, Worlds);
	const float xz_tolerance = std::max(1.0e-3f, world_visual_height * 1.0e-3f);
	bool valid = true;
	for (int side = 0; side < 2 && valid; ++side)
	{
		if (!stepped[side]) { continue; }
		const DirectX::XMMATRIX actual_world = DirectX::XMMatrixMultiply(
			Worlds[static_cast<size_t>(chain[side][2])], m_WorldMatrix);
		DirectX::XMVECTOR scale{}, rotation{}, translation{};
		if (!DecomposeUnplantedStopTransform(actual_world, scale, rotation, translation)) { valid = false; break; }
		const float dot = std::fabs(DirectX::XMVectorGetX(DirectX::XMVector4Dot(
			rotation, DirectX::XMLoadFloat4(&desired_world_rotation[side]))));
		if (!std::isfinite(dot) || dot < 0.999f) { valid = false; break; }
		DirectX::XMFLOAT3 actual_position{};
		DirectX::XMStoreFloat3(&actual_position, translation);
		if (std::fabs(actual_position.x - desired_world_position[side].x) > xz_tolerance ||
			std::fabs(actual_position.z - desired_world_position[side].z) > xz_tolerance) { valid = false; break; }
	}
	for (int side = 0; side < 2 && valid; ++side)
	{
		float height = 0.0f;
		if (!MeasureStopSoleHeight(side, Worlds, height) || !std::isfinite(height) ||
			height < -STOP_SOLE_CLEARANCE_MARGIN) { valid = false; }
	}
	for (int side = 0; side < 2 && valid; ++side)
	{
		for (int bone = 0; bone < 4; ++bone)
		{
			if (!IsFiniteUnplantedStopMatrix(Worlds[static_cast<size_t>(chain[side][bone])])) { valid = false; break; }
		}
	}
	if (!valid) { rollback(); }
}

void MmdlActor::ResolveBlendFootClearance()
{
	m_IsBlendFootClearanceValid = false;
	for (BlendFootClearanceLeg& leg : m_BlendFootClearanceLeg) { leg = BlendFootClearanceLeg{}; }
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0) { return; }
	for (size_t i = 0; i < bone_count; ++i)
	{
		const int parent = m_Skeleton.Bones[i].ParentIndex;
		if (parent < -1 || (parent >= 0 && static_cast<size_t>(parent) >= i)) { return; }
	}
	const int upper[2] = {m_Skeleton.FindBoneIndex("player_UpperLeg_L"), m_Skeleton.FindBoneIndex("player_UpperLeg_R")};
	const int lower[2] = {m_Skeleton.FindBoneIndex("player_Foreleg_L"), m_Skeleton.FindBoneIndex("player_Foreleg_R")};
	const int ankle[2] = {m_Skeleton.FindBoneIndex("player_Foot_L"), m_Skeleton.FindBoneIndex("player_Foot_R")};
	const int toe[2] = {m_Skeleton.FindBoneIndex("player_Toe_L"), m_Skeleton.FindBoneIndex("player_Toe_R")};
	for (int side = 0; side < 2; ++side)
	{
		if (upper[side] < 0 || lower[side] < 0 || ankle[side] < 0 || toe[side] < 0) { return; }
		if (m_Skeleton.Bones[static_cast<size_t>(lower[side])].ParentIndex != upper[side]) { return; }
		if (m_Skeleton.Bones[static_cast<size_t>(ankle[side])].ParentIndex != lower[side]) { return; }
		if (m_Skeleton.Bones[static_cast<size_t>(toe[side])].ParentIndex != ankle[side]) { return; }
	}
	for (int side = 0; side < 2; ++side)
	{
		m_BlendFootClearanceLeg[side].Upper = upper[side];
		m_BlendFootClearanceLeg[side].Lower = lower[side];
		m_BlendFootClearanceLeg[side].Ankle = ankle[side];
		m_BlendFootClearanceLeg[side].Toe = toe[side];
	}
	// 毎フレーム作り直さないよう、ここで一度だけ確保する.
	m_BlendFootClearanceSource.assign(bone_count, DirectX::XMMatrixIdentity());
	m_BlendFootClearanceTarget.assign(bone_count, DirectX::XMMatrixIdentity());
	m_IsBlendFootClearanceValid = true;
}

#if _DEBUG
void MmdlActor::EnsureDeadBlendingCapacity()
{
	const size_t count = m_Skeleton.Bones.size();
	if (count == 0) { return; }
	if (m_DeadPreviousLocals.size() != count)
	{
		m_DeadPreviousLocals.assign(count, DirectX::XMMatrixIdentity());
		m_DeadLinearVelocities.assign(count, DirectX::XMFLOAT3{});
		m_DeadAngularVelocities.assign(count, DirectX::XMFLOAT3{});
		m_DeadSourceLocals.reserve(count);
		m_DeadSourceLinear.reserve(count);
		m_DeadSourceAngular.reserve(count);
		m_IsDeadBlendPreviousPoseAvailable = false;
		m_IsDeadBlendVelocityAvailable = false;
	}
}

void MmdlActor::ResetDeadBlendingHistory() noexcept
{
	m_IsDeadBlendPreviousPoseAvailable = false;
	m_IsDeadBlendVelocityAvailable = false;
	m_IsDeadBlendingActive = false;
	m_DeadVelocityClip = -1;
}

void MmdlActor::SetDeadBlendingEnabled(bool Enabled)
{
	m_IsDeadBlendDiagnosticsEnabled = true;
	if (m_IsDeadBlendingEnabled == Enabled && m_DeadPreviousLocals.size() == m_Skeleton.Bones.size()) { return; }
	m_IsDeadBlendingEnabled = Enabled;
	EnsureDeadBlendingCapacity();
	ResetDeadBlendingHistory();
}
#endif

void MmdlActor::ClearStopPlantCompare() noexcept
{
	m_IsStopPlantActive = false;
	m_StopPlantSide = -1;
	m_StopPlantElapsed = 0.0f;
	m_StopPlantAnchor = DirectX::XMFLOAT3{};
	m_StopPlantLanding = DirectX::XMFLOAT3{};
	m_IsStopPlantLandingAvailable = false;
}

namespace {
	bool IsTurnPlantCompareEnabled()
	{
#if _DEBUG
		char value[8]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_TURN_PLANT_COMPARE", value, sizeof(value));
		if (length == 0) { return true; }
		if (length >= sizeof(value)) { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		return false;
#else
		return true;
#endif
	}
}

namespace {
	// 比較は既定で有効. 止めたい時だけ環境変数で0を明示する. 走行中は読み直さない.
	bool IsRunEntryEffectorCompareEnabled()
	{
		static const bool s_Enabled = []() -> bool {
			char value[2]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_RUN_ENTRY_EFFECTOR_COMPARE", value, sizeof(value));
			if (length == 0) { return true; }
			if (length >= sizeof(value))
			{
				if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_RUN_ENTRY_EFFECTOR_COMPAREが長すぎる.")); }
				return false;
			}
			if (length == 1 && value[0] == '1') { return true; }
			if (length == 1 && value[0] == '0') { return false; }
			if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_RUN_ENTRY_EFFECTOR_COMPAREは0か1で指定する.")); }
			return false;
		}();
		return s_Enabled;
	}

	struct RunEntryReachTarget
	{
		DirectX::XMFLOAT3 Target{};
		float Fraction = 0.0f;
	};

	bool IsFiniteRunEntryPoint(const DirectX::XMFLOAT3& Value)
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}

	// 足先の高さを変えず、脚の届く範囲までXZ補正を弱める.
	RunEntryReachTarget BoundRunEntryReachTarget(const DirectX::XMFLOAT3& Hip, float UpperLength, float LowerLength,
		const DirectX::XMFLOAT3& Base, const DirectX::XMFLOAT3& Proposed)
	{
		RunEntryReachTarget result{};
		result.Target = Base;
		if (!IsFiniteRunEntryPoint(Hip) || !IsFiniteRunEntryPoint(Base) || !IsFiniteRunEntryPoint(Proposed)) { return result; }
		if (!std::isfinite(UpperLength) || !std::isfinite(LowerLength) ||
			UpperLength < 0.0001f || LowerLength < 0.0001f) { return result; }
		const float min_reach = std::fabs(UpperLength - LowerLength) + 0.001f;
		const float max_reach = UpperLength + LowerLength - 0.001f;
		if (!std::isfinite(min_reach) || !std::isfinite(max_reach) ||
			max_reach <= 0.0f || max_reach <= min_reach) { return result; }
		const double bx = static_cast<double>(Base.x) - static_cast<double>(Hip.x);
		const double by = static_cast<double>(Base.y) - static_cast<double>(Hip.y);
		const double bz = static_cast<double>(Base.z) - static_cast<double>(Hip.z);
		const double base_distance_sq = bx * bx + by * by + bz * bz;
		const double min_reach_sq = static_cast<double>(min_reach) * static_cast<double>(min_reach);
		const double max_reach_sq = static_cast<double>(max_reach) * static_cast<double>(max_reach);
		if (!std::isfinite(base_distance_sq) || base_distance_sq < min_reach_sq || base_distance_sq > max_reach_sq) { return result; }
		const double px = static_cast<double>(Proposed.x) - static_cast<double>(Hip.x);
		const double py = static_cast<double>(Proposed.y) - static_cast<double>(Hip.y);
		const double pz = static_cast<double>(Proposed.z) - static_cast<double>(Hip.z);
		const double proposed_distance_sq = px * px + py * py + pz * pz;
		if (!std::isfinite(proposed_distance_sq)) { return result; }
		if (proposed_distance_sq >= min_reach_sq && proposed_distance_sq <= max_reach_sq)
		{
			result.Target = Proposed;
			result.Fraction = 1.0f;
			return result;
		}
		const double dx = px - bx;
		const double dy = py - by;
		const double dz = pz - bz;
		const double a = dx * dx + dy * dy + dz * dz;
		if (!std::isfinite(a) || a <= 0.0) { return result; }
		const double b = 2.0 * (bx * dx + by * dy + bz * dz);
		const double target_distance_sq = proposed_distance_sq > max_reach_sq ? max_reach_sq : min_reach_sq;
		const double c = base_distance_sq - target_distance_sq;
		const double discriminant = b * b - 4.0 * a * c;
		if (!std::isfinite(discriminant) || discriminant < 0.0) { return result; }
		// 外側は抜ける根、内側は入る根が線分上の最初の境界.
		const double root = proposed_distance_sq > max_reach_sq
			? (-b + std::sqrt(discriminant)) / (2.0 * a)
			: (-b - std::sqrt(discriminant)) / (2.0 * a);
		if (!std::isfinite(root)) { return result; }
		const float fraction = std::clamp(static_cast<float>(root), 0.0f, 1.0f);
		if (!std::isfinite(fraction)) { return result; }
		result.Target = DirectX::XMFLOAT3{
			static_cast<float>(static_cast<double>(Base.x) + (static_cast<double>(Proposed.x) - static_cast<double>(Base.x)) * fraction),
			static_cast<float>(static_cast<double>(Base.y) + (static_cast<double>(Proposed.y) - static_cast<double>(Base.y)) * fraction),
			static_cast<float>(static_cast<double>(Base.z) + (static_cast<double>(Proposed.z) - static_cast<double>(Base.z)) * fraction) };
		result.Fraction = fraction;
		if (!IsFiniteRunEntryPoint(result.Target))
		{
			result.Target = Base;
			result.Fraction = 0.0f;
		}
		return result;
	}
}

void MmdlActor::ClearTurnPlantCompare() noexcept
{
	m_IsTurnPlantPreviousSampleAvailable = false;
	m_TurnPlantPrevClip = -1;
	m_TurnPlantPrevYaw = 0.0f;
	m_TurnPlantPrevSec = 0.0f;
	m_TurnPlantPrevRawToe[0] = DirectX::XMFLOAT3{};
	m_TurnPlantPrevRawToe[1] = DirectX::XMFLOAT3{};
	for (TurnPlantLeg& leg : m_TurnPlantLeg) { leg = TurnPlantLeg{}; }
}

void MmdlActor::ApplyTurnPlantCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!IsTurnPlantCompareEnabled()) { ClearTurnPlantCompare(); return; }
	if (!m_IsFootMatchedStopEnabled) { ClearTurnPlantCompare(); return; }
	if (m_IsBlending) { ClearTurnPlantCompare(); return; }
	if (m_AnimationBlendFirst >= 0 || m_AnimationBlendSecond >= 0) { ClearTurnPlantCompare(); return; }
	if (m_IsFootIKEnabled) { ClearTurnPlantCompare(); return; }
	if (m_IsStopPlantActive) { ClearTurnPlantCompare(); return; }
#if _DEBUG
	if (m_IsDeadBlendingEnabled || m_IsDeadBlendingActive) { ClearTurnPlantCompare(); return; }
#endif
	if (m_IsMotionMatchingEnabled) { ClearTurnPlantCompare(); return; }
	if (m_IsExternallyDriven) { ClearTurnPlantCompare(); return; }
	if (!m_IsAnimationLooping) { ClearTurnPlantCompare(); return; }
	const float dt = GameTime::GetDeltaTime();
	if (!std::isfinite(dt) || dt <= 0.0f || dt > 0.25f) { ClearTurnPlantCompare(); return; }
	if (m_CurrentClipIndex < 0 || static_cast<size_t>(m_CurrentClipIndex) >= m_Skeleton.Clips.size()) { ClearTurnPlantCompare(); return; }
	const XSkeleton::AnimationClip& clip = m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)];
	if (clip.Name != "player_run_speed8_stride_v4") { ClearTurnPlantCompare(); return; }
	if (clip.MaxTime <= 0) { ClearTurnPlantCompare(); return; }
	const float ticks = static_cast<float>(m_Skeleton.TicksPerSecond);
	if (!std::isfinite(ticks) || ticks <= 0.0f) { ClearTurnPlantCompare(); return; }
	if (!std::isfinite(m_CurrentTime)) { ClearTurnPlantCompare(); return; }
	const float curr_sec = m_CurrentTime / ticks;
	if (!std::isfinite(curr_sec)) { ClearTurnPlantCompare(); return; }
	for (int r = 0; r < 4; ++r)
	{
		DirectX::XMFLOAT4 row{};
		DirectX::XMStoreFloat4(&row, m_WorldMatrix.r[r]);
		if (!std::isfinite(row.x) || !std::isfinite(row.y) || !std::isfinite(row.z) || !std::isfinite(row.w)) { ClearTurnPlantCompare(); return; }
	}
	DirectX::XMVECTOR det = DirectX::XMMatrixDeterminant(m_WorldMatrix);
	if (!std::isfinite(DirectX::XMVectorGetX(det)) || std::fabs(DirectX::XMVectorGetX(det)) < 1e-8f) { ClearTurnPlantCompare(); return; }
	const float curr_yaw = std::atan2(DirectX::XMVectorGetX(m_WorldMatrix.r[2]), DirectX::XMVectorGetZ(m_WorldMatrix.r[2]));
	if (!std::isfinite(curr_yaw)) { ClearTurnPlantCompare(); return; }
	if (!m_IsTurnPlantResolved)
	{
		m_IsTurnPlantResolved = true;
		m_IsTurnPlantValid = false;
		m_TurnPlantUpper[0] = m_TurnPlantUpper[1] = -1;
		m_TurnPlantLower[0] = m_TurnPlantLower[1] = -1;
		m_TurnPlantAnkle[0] = m_TurnPlantAnkle[1] = -1;
		m_TurnPlantToe[0] = m_TurnPlantToe[1] = -1;
		const int upper[2] = {m_Skeleton.FindBoneIndex("player_UpperLeg_L"), m_Skeleton.FindBoneIndex("player_UpperLeg_R")};
		const int lower[2] = {m_Skeleton.FindBoneIndex("player_Foreleg_L"), m_Skeleton.FindBoneIndex("player_Foreleg_R")};
		const int ankle[2] = {m_Skeleton.FindBoneIndex("player_Foot_L"), m_Skeleton.FindBoneIndex("player_Foot_R")};
		const int toe[2] = {m_Skeleton.FindBoneIndex("player_Toe_L"), m_Skeleton.FindBoneIndex("player_Toe_R")};
		bool ok = true;
		for (int side = 0; side < 2; ++side)
		{
			if (upper[side] < 0 || lower[side] < 0 || ankle[side] < 0 || toe[side] < 0) { ok = false; break; }
			if (m_Skeleton.Bones[static_cast<size_t>(lower[side])].ParentIndex != upper[side]) { ok = false; break; }
			if (m_Skeleton.Bones[static_cast<size_t>(ankle[side])].ParentIndex != lower[side]) { ok = false; break; }
			if (m_Skeleton.Bones[static_cast<size_t>(toe[side])].ParentIndex != ankle[side]) { ok = false; break; }
		}
		if (ok)
		{
			for (int side = 0; side < 2; ++side)
			{
				m_TurnPlantUpper[side] = upper[side];
				m_TurnPlantLower[side] = lower[side];
				m_TurnPlantAnkle[side] = ankle[side];
				m_TurnPlantToe[side] = toe[side];
			}
			m_IsTurnPlantValid = true;
		}
	}
	if (!m_IsTurnPlantValid) { ClearTurnPlantCompare(); return; }
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0 || Locals.size() != bone_count || Worlds.size() != bone_count) { ClearTurnPlantCompare(); return; }
	for (int side = 0; side < 2; ++side)
	{
		const int upper = m_TurnPlantUpper[side];
		const int lower = m_TurnPlantLower[side];
		const int ankle = m_TurnPlantAnkle[side];
		const int toe = m_TurnPlantToe[side];
		if (upper < 0 || lower < 0 || ankle < 0 || toe < 0) { ClearTurnPlantCompare(); return; }
		if (static_cast<size_t>(upper) >= bone_count || static_cast<size_t>(lower) >= bone_count ||
			static_cast<size_t>(ankle) >= bone_count || static_cast<size_t>(toe) >= bone_count) { ClearTurnPlantCompare(); return; }
	}
	DirectX::XMFLOAT3 raw_toe_local[2]{};
	DirectX::XMFLOAT3 raw_ankle_local[2]{};
	DirectX::XMFLOAT3 raw_toe_world[2]{};
	for (int side = 0; side < 2; ++side)
	{
		const int toe = m_TurnPlantToe[side];
		const int ankle = m_TurnPlantAnkle[side];
		DirectX::XMFLOAT3 toe_local{};
		DirectX::XMFLOAT3 ankle_local{};
		DirectX::XMStoreFloat3(&toe_local, Worlds[static_cast<size_t>(toe)].r[3]);
		DirectX::XMStoreFloat3(&ankle_local, Worlds[static_cast<size_t>(ankle)].r[3]);
		if (!std::isfinite(toe_local.x) || !std::isfinite(toe_local.y) || !std::isfinite(toe_local.z) ||
			!std::isfinite(ankle_local.x) || !std::isfinite(ankle_local.y) || !std::isfinite(ankle_local.z)) { ClearTurnPlantCompare(); return; }
		raw_toe_local[side] = toe_local;
		raw_ankle_local[side] = ankle_local;
		DirectX::XMFLOAT3 toe_world{};
		DirectX::XMStoreFloat3(&toe_world, DirectX::XMVector3TransformCoord(Worlds[static_cast<size_t>(toe)].r[3], m_WorldMatrix));
		if (!std::isfinite(toe_world.x) || !std::isfinite(toe_world.y) || !std::isfinite(toe_world.z)) { ClearTurnPlantCompare(); return; }
		raw_toe_world[side] = toe_world;
	}
	if (!m_IsTurnPlantPreviousSampleAvailable)
	{
		m_TurnPlantPrevYaw = curr_yaw;
		m_TurnPlantPrevSec = curr_sec;
		m_TurnPlantPrevClip = m_CurrentClipIndex;
		m_TurnPlantPrevRawToe[0] = raw_toe_world[0];
		m_TurnPlantPrevRawToe[1] = raw_toe_world[1];
		m_IsTurnPlantPreviousSampleAvailable = true;
		return;
	}
	const float duration = static_cast<float>(clip.MaxTime) / ticks;
	const float expected_step = dt * m_PlaybackSpeed;
	float actual_step = curr_sec - m_TurnPlantPrevSec;
	if (actual_step < 0.0f) { actual_step += duration; }
	// 通常のループ境界では離地の補間を途切れさせない.
	if (m_CurrentClipIndex != m_TurnPlantPrevClip || !std::isfinite(expected_step) ||
		expected_step < 0.0f || expected_step >= duration ||
		std::fabs(actual_step - expected_step) > std::max(0.0001f, expected_step * 0.001f))
	{
		ClearTurnPlantCompare();
		m_TurnPlantPrevYaw = curr_yaw;
		m_TurnPlantPrevSec = curr_sec;
		m_TurnPlantPrevClip = m_CurrentClipIndex;
		m_TurnPlantPrevRawToe[0] = raw_toe_world[0];
		m_TurnPlantPrevRawToe[1] = raw_toe_world[1];
		m_IsTurnPlantPreviousSampleAvailable = true;
		return;
	}
	const float yaw_delta = curr_yaw - m_TurnPlantPrevYaw;
	const float yaw_step = std::atan2(std::sin(yaw_delta), std::cos(yaw_delta));
	if (!std::isfinite(yaw_step)) { ClearTurnPlantCompare(); return; }
	const bool turning = std::fabs(yaw_step) > 0.001f;
	// 採用走りの実測接地窓だけに使う(他clipへ広げない).
	const float l_begin = (1.347499993443489f + 0.008f) / 2.8f;
	const float l_end = (1.592499992251396f - 0.008f) / 2.8f;
	const float r_begin = (0.4831944420933723f + 0.008f) / 2.8f;
	const float r_end = (0.7349999964237213f - 0.008f) / 2.8f;
	const bool prev_in_l = m_TurnPlantPrevSec >= l_begin && m_TurnPlantPrevSec <= l_end;
	const bool curr_in_l = curr_sec >= l_begin && curr_sec <= l_end;
	const bool prev_in_r = m_TurnPlantPrevSec >= r_begin && m_TurnPlantPrevSec <= r_end;
	const bool curr_in_r = curr_sec >= r_begin && curr_sec <= r_end;
	for (int side = 0; side < 2; ++side)
	{
		if (m_TurnPlantLeg[side].Holding || m_TurnPlantLeg[side].Releasing) { continue; }
		const bool in_core = (side == 0) ? (prev_in_l && curr_in_l) : (prev_in_r && curr_in_r);
		if (in_core && turning)
		{
			m_TurnPlantLeg[side].Holding = true;
			m_TurnPlantLeg[side].Releasing = false;
			m_TurnPlantLeg[side].AnchorWorld = m_TurnPlantPrevRawToe[side];
			m_TurnPlantLeg[side].HoldOffset = DirectX::XMFLOAT3{};
			m_TurnPlantLeg[side].ReleaseElapsed = 0.0f;
		}
	}
	for (int side = 0; side < 2; ++side)
	{
		if (!m_TurnPlantLeg[side].Holding) { continue; }
		const bool curr_in = (side == 0) ? curr_in_l : curr_in_r;
		if (curr_in) { continue; }
		const DirectX::XMFLOAT3& offset = m_TurnPlantLeg[side].HoldOffset;
		const float len2 = offset.x * offset.x + offset.y * offset.y + offset.z * offset.z;
		if (!std::isfinite(len2) || len2 < 1e-12f)
		{
			m_TurnPlantLeg[side].Holding = false;
			m_TurnPlantLeg[side].Releasing = false;
			m_TurnPlantLeg[side].HoldOffset = DirectX::XMFLOAT3{};
		}
		else
		{
			m_TurnPlantLeg[side].Holding = false;
			m_TurnPlantLeg[side].Releasing = true;
			m_TurnPlantLeg[side].ReleaseStart = offset;
			m_TurnPlantLeg[side].ReleaseElapsed = 0.0f;
		}
	}
	const DirectX::XMMATRIX inverse_world = DirectX::XMMatrixInverse(nullptr, m_WorldMatrix);
	for (int side = 0; side < 2; ++side)
	{
		const bool holding = m_TurnPlantLeg[side].Holding;
		const bool releasing = m_TurnPlantLeg[side].Releasing;
		if (!holding && !releasing) { continue; }
		DirectX::XMFLOAT3 desired_world{};
		if (holding)
		{
			desired_world = m_TurnPlantLeg[side].AnchorWorld;
		}
		else
		{
			m_TurnPlantLeg[side].ReleaseElapsed += dt;
			if (!std::isfinite(m_TurnPlantLeg[side].ReleaseElapsed) ||
				m_TurnPlantLeg[side].ReleaseElapsed >= 0.1f)
			{
				m_TurnPlantLeg[side].Holding = false;
				m_TurnPlantLeg[side].Releasing = false;
				m_TurnPlantLeg[side].HoldOffset = DirectX::XMFLOAT3{};
				m_TurnPlantLeg[side].ReleaseStart = DirectX::XMFLOAT3{};
				m_TurnPlantLeg[side].ReleaseElapsed = 0.0f;
				continue;
			}
			float u = m_TurnPlantLeg[side].ReleaseElapsed / 0.1f;
			u = std::clamp(u, 0.0f, 1.0f);
			const float s = u * u * (3.0f - 2.0f * u);
			const float k = 1.0f - s;
			if (!std::isfinite(k)) { continue; }
			desired_world.x = raw_toe_world[side].x + m_TurnPlantLeg[side].ReleaseStart.x * k;
			desired_world.y = raw_toe_world[side].y + m_TurnPlantLeg[side].ReleaseStart.y * k;
			desired_world.z = raw_toe_world[side].z + m_TurnPlantLeg[side].ReleaseStart.z * k;
		}
		if (!std::isfinite(desired_world.x) || !std::isfinite(desired_world.y) || !std::isfinite(desired_world.z)) { continue; }
		const int upper = m_TurnPlantUpper[side];
		const int lower = m_TurnPlantLower[side];
		const int ankle = m_TurnPlantAnkle[side];
		const int toe = m_TurnPlantToe[side];
		DirectX::XMFLOAT3 hip_pos{};
		DirectX::XMFLOAT3 knee_pos{};
		DirectX::XMStoreFloat3(&hip_pos, Worlds[static_cast<size_t>(upper)].r[3]);
		DirectX::XMStoreFloat3(&knee_pos, Worlds[static_cast<size_t>(lower)].r[3]);
		if (!std::isfinite(hip_pos.x) || !std::isfinite(hip_pos.y) || !std::isfinite(hip_pos.z) ||
			!std::isfinite(knee_pos.x) || !std::isfinite(knee_pos.y) || !std::isfinite(knee_pos.z)) { continue; }
		const float dx1 = knee_pos.x - hip_pos.x;
		const float dy1 = knee_pos.y - hip_pos.y;
		const float dz1 = knee_pos.z - hip_pos.z;
		const float dx2 = raw_ankle_local[side].x - knee_pos.x;
		const float dy2 = raw_ankle_local[side].y - knee_pos.y;
		const float dz2 = raw_ankle_local[side].z - knee_pos.z;
		const float len1 = std::sqrt(dx1 * dx1 + dy1 * dy1 + dz1 * dz1);
		const float len2 = std::sqrt(dx2 * dx2 + dy2 * dy2 + dz2 * dz2);
		if (!std::isfinite(len1) || !std::isfinite(len2) || len1 < 0.0001f || len2 < 0.0001f) { continue; }
		DirectX::XMFLOAT3 desired_local{};
		DirectX::XMStoreFloat3(&desired_local,
			DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&desired_world), inverse_world));
		if (!std::isfinite(desired_local.x) || !std::isfinite(desired_local.y) || !std::isfinite(desired_local.z)) { continue; }
		const float ox = raw_toe_local[side].x - raw_ankle_local[side].x;
		const float oy = raw_toe_local[side].y - raw_ankle_local[side].y;
		const float oz = raw_toe_local[side].z - raw_ankle_local[side].z;
		if (!std::isfinite(ox) || !std::isfinite(oy) || !std::isfinite(oz)) { continue; }
		float target_x = desired_local.x - ox;
		float target_y = desired_local.y - oy;
		float target_z = desired_local.z - oz;
		if (!std::isfinite(target_x) || !std::isfinite(target_y) || !std::isfinite(target_z)) { continue; }
		const float rx = target_x - hip_pos.x;
		const float ry = target_y - hip_pos.y;
		const float rz = target_z - hip_pos.z;
		const float reach = std::sqrt(rx * rx + ry * ry + rz * rz);
		if (!std::isfinite(reach) || reach < 0.0001f) { continue; }
		const float min_reach = std::fabs(len1 - len2) + 0.001f;
		const float max_reach = len1 + len2 - 0.001f;
		if (!std::isfinite(min_reach) || !std::isfinite(max_reach) || max_reach <= 0.0001f || max_reach <= min_reach) { continue; }
		if (reach < min_reach || reach > max_reach)
		{
			const float clamped = std::clamp(reach, min_reach, max_reach);
			const float scale = clamped / reach;
			if (!std::isfinite(scale)) { continue; }
			target_x = hip_pos.x + rx * scale;
			target_y = hip_pos.y + ry * scale;
			target_z = hip_pos.z + rz * scale;
		}
		SolveLeg(m_Skeleton, Locals, Worlds, upper, lower, ankle,
			DirectX::XMVectorSet(target_x, target_y, target_z, 0.0f));
		if (holding)
		{
			DirectX::XMFLOAT3 corrected{};
			DirectX::XMStoreFloat3(&corrected,
				DirectX::XMVector3TransformCoord(Worlds[static_cast<size_t>(toe)].r[3], m_WorldMatrix));
			if (!std::isfinite(corrected.x) || !std::isfinite(corrected.y) || !std::isfinite(corrected.z)) { continue; }
			m_TurnPlantLeg[side].HoldOffset.x = corrected.x - raw_toe_world[side].x;
			m_TurnPlantLeg[side].HoldOffset.y = corrected.y - raw_toe_world[side].y;
			m_TurnPlantLeg[side].HoldOffset.z = corrected.z - raw_toe_world[side].z;
		}
	}
	m_TurnPlantPrevYaw = curr_yaw;
	m_TurnPlantPrevSec = curr_sec;
	m_TurnPlantPrevClip = m_CurrentClipIndex;
	m_TurnPlantPrevRawToe[0] = raw_toe_world[0];
	m_TurnPlantPrevRawToe[1] = raw_toe_world[1];
	m_IsTurnPlantPreviousSampleAvailable = true;
}

void MmdlActor::ApplyBlendFootClearance(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!m_IsBlendFootClearanceEnabled || !m_IsBlendFootClearanceValid) { return; }
	if (!std::isfinite(m_BlendFootClearanceGroundY)) { return; }
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0 || Locals.size() != bone_count || Worlds.size() != bone_count ||
		m_BlendFootClearanceSource.size() != bone_count || m_BlendFootClearanceTarget.size() != bone_count) { return; }
	const DirectX::XMVECTOR det = DirectX::XMMatrixDeterminant(m_WorldMatrix);
	if (!std::isfinite(DirectX::XMVectorGetX(det)) || DirectX::XMVectorGetX(det) == 0.0f) { return; }
	const DirectX::XMMATRIX inverse_world = DirectX::XMMatrixInverse(nullptr, m_WorldMatrix);
	for (int r = 0; r < 4; ++r)
	{
		DirectX::XMFLOAT4 row{};
		DirectX::XMStoreFloat4(&row, inverse_world.r[r]);
		if (!std::isfinite(row.x) || !std::isfinite(row.y) || !std::isfinite(row.z) || !std::isfinite(row.w)) { return; }
	}
	// 比較は対象遷移のブレンド中だけ. 条件が崩れたら通常の高さ補正へ戻す.
	const bool run_entry_compare = m_IsRunEntryEffectorCompare && m_IsBlending &&
		m_CurrentClipIndex >= 0 && static_cast<size_t>(m_CurrentClipIndex) < m_Skeleton.Clips.size() &&
		m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)].Name == "player_run_speed8_stride_v4" &&
		!m_IsFootIKEnabled &&
#if _DEBUG
		!m_IsDeadBlendingEnabled && !m_IsDeadBlendingActive &&
#endif
		!m_IsExternallyDriven && !m_IsMotionMatchingEnabled && std::isfinite(m_BlendElapsed);
	for (int side = 0; side < 2; ++side)
	{
		const int upper = m_BlendFootClearanceLeg[side].Upper;
		const int lower = m_BlendFootClearanceLeg[side].Lower;
		const int ankle = m_BlendFootClearanceLeg[side].Ankle;
		const int toe = m_BlendFootClearanceLeg[side].Toe;
		if (upper < 0 || lower < 0 || ankle < 0 || toe < 0) { continue; }
		if (static_cast<size_t>(upper) >= bone_count || static_cast<size_t>(lower) >= bone_count ||
			static_cast<size_t>(ankle) >= bone_count || static_cast<size_t>(toe) >= bone_count) { continue; }
		DirectX::XMFLOAT3 source{};
		DirectX::XMFLOAT3 target{};
		DirectX::XMFLOAT3 blended{};
		DirectX::XMStoreFloat3(&source, DirectX::XMVector3TransformCoord(m_BlendFootClearanceSource[static_cast<size_t>(toe)].r[3], m_WorldMatrix));
		DirectX::XMStoreFloat3(&target, DirectX::XMVector3TransformCoord(m_BlendFootClearanceTarget[static_cast<size_t>(toe)].r[3], m_WorldMatrix));
		DirectX::XMStoreFloat3(&blended, DirectX::XMVector3TransformCoord(Worlds[static_cast<size_t>(toe)].r[3], m_WorldMatrix));
		if (!std::isfinite(source.x) || !std::isfinite(source.y) || !std::isfinite(source.z) ||
			!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z) || !std::isfinite(blended.y) ||
			!std::isfinite(blended.x) || !std::isfinite(blended.z)) { continue; }
		// 源/目標自体が沈んでいる場合は補正せず、そのまま見せる.
		if (source.y < m_BlendFootClearanceGroundY || target.y < m_BlendFootClearanceGroundY) { continue; }
		const float lower_envelope = std::min(source.y, target.y);
		DirectX::XMFLOAT3 desired_world{};
		// 旋回支持が効いている側はXZを触らず、従来のYだけ補正へ任せる.
		const bool side_compare = run_entry_compare &&
			!m_TurnPlantLeg[side].Holding && !m_TurnPlantLeg[side].Releasing;
		if (side_compare)
		{
			// 親と脚を別々に混ぜた足先は単純な軌道にならないため、XZだけ補間目標へ寄せる.
			const float t = std::clamp(m_BlendElapsed / BLEND_DURATION, 0.0f, 1.0f);
			const float w = t * t * t * (t * (6.0f * t - 15.0f) + 10.0f);
			desired_world.x = source.x + (target.x - source.x) * w;
			desired_world.z = source.z + (target.z - source.z) * w;
			desired_world.y = std::max(blended.y, lower_envelope);
		}
		else
		{
			if (blended.y >= lower_envelope) { continue; }
			desired_world = DirectX::XMFLOAT3{ blended.x, lower_envelope, blended.z };
		}
		DirectX::XMFLOAT3 desired_local{};
		DirectX::XMStoreFloat3(&desired_local,
			DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&desired_world), inverse_world));
		if (!std::isfinite(desired_local.x) || !std::isfinite(desired_local.y) || !std::isfinite(desired_local.z)) { continue; }
		// 足首の向きは変えず、つま先-足首オフセットぶんだけ遡って脚を解く.
		const DirectX::XMVECTOR toe_offset = DirectX::XMVectorSubtract(Worlds[static_cast<size_t>(toe)].r[3], Worlds[static_cast<size_t>(ankle)].r[3]);
		const DirectX::XMVECTOR target_local = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&desired_local), toe_offset);
		if (!std::isfinite(DirectX::XMVectorGetX(target_local)) ||
			!std::isfinite(DirectX::XMVectorGetY(target_local)) ||
			!std::isfinite(DirectX::XMVectorGetZ(target_local))) { continue; }
		if (side_compare)
		{
			// 従来のYだけ補正したつま先を基準に、XZの補間目標までを届く範囲で切る.
			const DirectX::XMFLOAT3 base_world{ blended.x, desired_world.y, blended.z };
			DirectX::XMFLOAT3 base_local{};
			DirectX::XMStoreFloat3(&base_local,
				DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&base_world), inverse_world));
			DirectX::XMFLOAT3 base_ankle{};
			DirectX::XMFLOAT3 proposed_ankle{};
			DirectX::XMStoreFloat3(&proposed_ankle, target_local);
			DirectX::XMFLOAT3 hip{};
			DirectX::XMFLOAT3 knee{};
			DirectX::XMFLOAT3 ankle_position{};
			DirectX::XMStoreFloat3(&hip, Worlds[static_cast<size_t>(upper)].r[3]);
			DirectX::XMStoreFloat3(&knee, Worlds[static_cast<size_t>(lower)].r[3]);
			DirectX::XMStoreFloat3(&ankle_position, Worlds[static_cast<size_t>(ankle)].r[3]);
			const float upper_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(
				DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&knee), DirectX::XMLoadFloat3(&hip))));
			const float lower_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(
				DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&ankle_position), DirectX::XMLoadFloat3(&knee))));
			DirectX::XMStoreFloat3(&base_ankle,
				DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&base_local), toe_offset));
			if (!IsFiniteRunEntryPoint(base_local) || !IsFiniteRunEntryPoint(base_ankle) ||
				!IsFiniteRunEntryPoint(proposed_ankle)) { continue; }
			const RunEntryReachTarget reach = BoundRunEntryReachTarget(
				hip, upper_length, lower_length, base_ankle, proposed_ankle);
			if (!IsFiniteRunEntryPoint(reach.Target)) { continue; }
			SolveLeg(m_Skeleton, Locals, Worlds, upper, lower, ankle,
				DirectX::XMVectorSet(reach.Target.x, reach.Target.y, reach.Target.z, 0.0f));
#if _DEBUG
			// 届く範囲の比較は既存CSVとは別に残す.
			if (GetBlendFootTrace().IsEnabled())
			{
				DirectX::XMFLOAT3 actual_ankle{};
				DirectX::XMStoreFloat3(&actual_ankle, Worlds[static_cast<size_t>(ankle)].r[3]);
				if (IsFiniteRunEntryPoint(actual_ankle))
				{
					GetBlendFootTrace().WriteReachRow(m_CurrentClipIndex, m_CurrentTime, side == 0 ? 'L' : 'R',
						hip, upper_length, lower_length, base_ankle, proposed_ankle, reach.Target, actual_ankle, reach.Fraction);
				}
			}
#endif
		}
		else
		{
			SolveLeg(m_Skeleton, Locals, Worlds, upper, lower, ankle, target_local);
		}
	}
}

#if _DEBUG
int MmdlActor::GetDebugStopSupportMask() const noexcept
{
	if (m_IsUnplantedStopActive)
	{
		if (m_UnplantedStopSupportSide == 0) { return 1; }
		if (m_UnplantedStopSupportSide == 1) { return 2; }
		return 0;
	}
	if (m_IsStopPlantActive)
	{
		if (m_StopPlantSide == 0) { return 1; }
		if (m_StopPlantSide == 1) { return 2; }
		return 0;
	}
	if (!m_IsFootStopActive) { return 0; }
	int mask = 0;
	if (m_IsFootStopTarget[0]) { mask |= 1; }
	if (m_IsFootStopTarget[1]) { mask |= 2; }
	return mask;
}

float MmdlActor::GetDebugStopPlacementTime() const noexcept
{
	if (m_IsUnplantedStopActive) { return m_UnplantedStopElapsed; }
	return m_IsStopPlantActive ? m_StopPlantElapsed : -1.0f;
}
#endif

void MmdlActor::ApplyStopPlantCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!m_IsStopPlantActive) { return; }
	if (!m_IsFootMatchedStopEnabled) { ClearStopPlantCompare(); return; }
	if (!IsStopPlantCompareEnabled()) { ClearStopPlantCompare(); return; }
	if (m_IsFootIKEnabled) { ClearStopPlantCompare(); return; }
#if _DEBUG
	if (m_IsDeadBlendingEnabled) { ClearStopPlantCompare(); return; }
#endif
	if (m_IsMotionMatchingEnabled) { ClearStopPlantCompare(); return; }
	if (m_IsExternallyDriven) { ClearStopPlantCompare(); return; }
	const int side = m_StopPlantSide;
	if (side < 0 || side > 1) { ClearStopPlantCompare(); return; }
	const int upper = m_StopPlantUpper[side];
	const int lower = m_StopPlantLower[side];
	const int ankle = m_StopPlantAnkle[side];
	const int toe = m_FootStopToe[side];
	const size_t bone_count = m_Skeleton.Bones.size();
	if (bone_count == 0 || Locals.size() != bone_count || Worlds.size() != bone_count) { ClearStopPlantCompare(); return; }
	if (upper < 0 || lower < 0 || ankle < 0 || toe < 0) { ClearStopPlantCompare(); return; }
	if (static_cast<size_t>(upper) >= bone_count || static_cast<size_t>(lower) >= bone_count ||
		static_cast<size_t>(ankle) >= bone_count || static_cast<size_t>(toe) >= bone_count) { ClearStopPlantCompare(); return; }
	// 直鎖だけ扱う. 別部位には触れない.
	if (m_Skeleton.Bones[static_cast<size_t>(lower)].ParentIndex != upper) { ClearStopPlantCompare(); return; }
	if (m_Skeleton.Bones[static_cast<size_t>(ankle)].ParentIndex != lower) { ClearStopPlantCompare(); return; }
	if (m_Skeleton.Bones[static_cast<size_t>(toe)].ParentIndex != ankle) { ClearStopPlantCompare(); return; }
	if (!std::isfinite(m_StopPlantAnchor.x) || !std::isfinite(m_StopPlantAnchor.y) || !std::isfinite(m_StopPlantAnchor.z)) { ClearStopPlantCompare(); return; }
	if (!std::isfinite(m_StopPlantElapsed)) { ClearStopPlantCompare(); return; }
	DirectX::XMFLOAT3 current{};
	DirectX::XMStoreFloat3(&current, Worlds[static_cast<size_t>(toe)].r[3]);
	if (!std::isfinite(current.x) || !std::isfinite(current.y) || !std::isfinite(current.z)) { ClearStopPlantCompare(); return; }
	// 終端では現在姿勢へ戻して終える. 置き換えは残さない.
	if (m_StopPlantElapsed >= STOP_PLANT_TOTAL_TIME)
	{
		ClearStopPlantCompare();
		return;
	}
	// 動く終点を止める. 補正終了時のIdle側つま先を固定して使う.
	if (!m_IsStopPlantLandingAvailable)
	{
		if (m_CurrentClipIndex < 0 || static_cast<size_t>(m_CurrentClipIndex) >= m_Skeleton.Clips.size()) { ClearStopPlantCompare(); return; }
		const float ticks = static_cast<float>(m_Skeleton.TicksPerSecond);
		if (!std::isfinite(ticks) || ticks <= 0.0f) { ClearStopPlantCompare(); return; }
		if (!std::isfinite(m_CurrentTime) || !std::isfinite(m_PlaybackSpeed) || m_PlaybackSpeed < 0.0f) { ClearStopPlantCompare(); return; }
		const float dest_max = static_cast<float>(m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)].MaxTime);
		if (!std::isfinite(dest_max) || dest_max <= 0.0f) { ClearStopPlantCompare(); return; }
		float remain = STOP_PLANT_TOTAL_TIME - m_StopPlantElapsed;
		if (!std::isfinite(remain)) { ClearStopPlantCompare(); return; }
		if (remain < 0.0f) { remain = 0.0f; }
		const float future = MmdlPlayback::AdvanceTime(m_CurrentTime, dest_max,
			remain * ticks * m_PlaybackSpeed, m_IsAnimationLooping);
		if (!std::isfinite(future)) { ClearStopPlantCompare(); return; }
		const XSkeleton::AnimationClip& dest_clip = m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)];
		DirectX::XMMATRIX landing_world = DirectX::XMMatrixIdentity();
		int chain = toe;
		bool chain_valid = false;
		for (size_t step = 0; step < bone_count; ++step)
		{
			if (chain < 0 || static_cast<size_t>(chain) >= bone_count) { break; }
			const XSkeleton::Bone& chain_bone = m_Skeleton.Bones[static_cast<size_t>(chain)];
			const XSkeleton::BoneAnimation* p_chain_anim = nullptr;
			for (const XSkeleton::BoneAnimation& candidate : dest_clip.BoneAnimations)
			{
				if (candidate.BoneIndex == chain) { p_chain_anim = &candidate; break; }
			}
			DirectX::XMMATRIX chain_local = MmdlPlayback::SampleBoneLocalTransform(chain_bone, p_chain_anim, future);
			if (chain_bone.ParentIndex < 0)
			{
				chain_local.r[3] = DirectX::XMVectorSet(
					chain_bone.LocalBindMatrix.m[3][0],
					DirectX::XMVectorGetY(chain_local.r[3]),
					chain_bone.LocalBindMatrix.m[3][2],
					1.0f);
			}
			landing_world = DirectX::XMMatrixMultiply(landing_world, chain_local);
			const int parent = chain_bone.ParentIndex;
			if (parent < 0) { chain_valid = true; break; }
			chain = parent;
		}
		if (!chain_valid) { ClearStopPlantCompare(); return; }
		DirectX::XMFLOAT3 landing{};
		DirectX::XMStoreFloat3(&landing, landing_world.r[3]);
		if (!std::isfinite(landing.x) || !std::isfinite(landing.y) || !std::isfinite(landing.z)) { ClearStopPlantCompare(); return; }
		m_StopPlantLanding = landing;
		m_IsStopPlantLandingAvailable = true;
	}
	DirectX::XMFLOAT3 target = m_StopPlantAnchor;
	if (m_StopPlantElapsed >= STOP_PLANT_HOLD_TIME)
	{
		float u = (m_StopPlantElapsed - STOP_PLANT_HOLD_TIME) / STOP_PLANT_STEP_TIME;
		u = std::clamp(u, 0.0f, 1.0f);
		const float s = u * u * (3.0f - 2.0f * u);
		DirectX::XMFLOAT3 endpoint = current;
		if (m_IsStopPlantLandingAvailable)
		{
			if (!std::isfinite(m_StopPlantLanding.x) || !std::isfinite(m_StopPlantLanding.y) || !std::isfinite(m_StopPlantLanding.z)) { ClearStopPlantCompare(); return; }
			endpoint = m_StopPlantLanding;
		}
		target.x = m_StopPlantAnchor.x + (endpoint.x - m_StopPlantAnchor.x) * s;
		target.y = m_StopPlantAnchor.y + (endpoint.y - m_StopPlantAnchor.y) * s;
		target.z = m_StopPlantAnchor.z + (endpoint.z - m_StopPlantAnchor.z) * s;
		if (std::isfinite(m_LocalHeight) && m_LocalHeight > 0.000001f)
		{
			const float arch = (m_LocalHeight * 0.06f) * 4.0f * u * (1.0f - u);
			if (std::isfinite(arch)) { target.y += arch; }
		}
	}
	if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z)) { ClearStopPlantCompare(); return; }
	DirectX::XMFLOAT3 ankle_pos{};
	DirectX::XMFLOAT3 toe_pos{};
	DirectX::XMStoreFloat3(&ankle_pos, Worlds[static_cast<size_t>(ankle)].r[3]);
	DirectX::XMStoreFloat3(&toe_pos, Worlds[static_cast<size_t>(toe)].r[3]);
	if (!std::isfinite(ankle_pos.x) || !std::isfinite(ankle_pos.y) || !std::isfinite(ankle_pos.z) ||
		!std::isfinite(toe_pos.x) || !std::isfinite(toe_pos.y) || !std::isfinite(toe_pos.z)) { ClearStopPlantCompare(); return; }
	DirectX::XMFLOAT3 upper_pos{};
	DirectX::XMFLOAT3 lower_pos{};
	DirectX::XMStoreFloat3(&upper_pos, Worlds[static_cast<size_t>(upper)].r[3]);
	DirectX::XMStoreFloat3(&lower_pos, Worlds[static_cast<size_t>(lower)].r[3]);
	const float dx_upper = lower_pos.x - upper_pos.x;
	const float dy_upper = lower_pos.y - upper_pos.y;
	const float dz_upper = lower_pos.z - upper_pos.z;
	const float dx_lower = ankle_pos.x - lower_pos.x;
	const float dy_lower = ankle_pos.y - lower_pos.y;
	const float dz_lower = ankle_pos.z - lower_pos.z;
	const float upper_length = std::sqrt(dx_upper * dx_upper + dy_upper * dy_upper + dz_upper * dz_upper);
	const float lower_length = std::sqrt(dx_lower * dx_lower + dy_lower * dy_lower + dz_lower * dz_lower);
	if (!std::isfinite(upper_length) || !std::isfinite(lower_length) ||
		upper_length < 0.0001f || lower_length < 0.0001f) { ClearStopPlantCompare(); return; }
	const float ankle_x = target.x - (toe_pos.x - ankle_pos.x);
	const float ankle_y = target.y - (toe_pos.y - ankle_pos.y);
	const float ankle_z = target.z - (toe_pos.z - ankle_pos.z);
	if (!std::isfinite(ankle_x) || !std::isfinite(ankle_y) || !std::isfinite(ankle_z)) { ClearStopPlantCompare(); return; }
	const float dx_reach = ankle_x - upper_pos.x;
	const float dy_reach = ankle_y - upper_pos.y;
	const float dz_reach = ankle_z - upper_pos.z;
	const float reach = std::sqrt(dx_reach * dx_reach + dy_reach * dy_reach + dz_reach * dz_reach);
	if (!std::isfinite(reach)) { ClearStopPlantCompare(); return; }
	// 届かない目標は到達球面へ寄せる.
	const float limit = upper_length + lower_length - 0.001f;
	if (!std::isfinite(limit) || limit <= 0.0001f) { ClearStopPlantCompare(); return; }
	float fixed_x = ankle_x;
	float fixed_y = ankle_y;
	float fixed_z = ankle_z;
	if (reach > limit)
	{
		if (reach < 0.0001f) { ClearStopPlantCompare(); return; }
		const float scale = limit / reach;
		if (!std::isfinite(scale)) { ClearStopPlantCompare(); return; }
		fixed_x = upper_pos.x + dx_reach * scale;
		fixed_y = upper_pos.y + dy_reach * scale;
		fixed_z = upper_pos.z + dz_reach * scale;
		if (!std::isfinite(fixed_x) || !std::isfinite(fixed_y) || !std::isfinite(fixed_z)) { ClearStopPlantCompare(); return; }
	}
	SolveLeg(m_Skeleton, Locals, Worlds, upper, lower, ankle,
		DirectX::XMVectorSet(fixed_x, fixed_y, fixed_z, 0.0f));
}

#if _DEBUG
bool MmdlActor::IsFootIKLocked(int Side) const noexcept
{
	return Side >= 0 && Side < 2 && m_FootIK[Side].Locked;
}

float MmdlActor::GetFootIKAnchorError(int Side) const noexcept
{
	if (!IsFootIKLocked(Side)) { return 0.0f; }
	const FootIKState& foot = m_FootIK[Side];
	const float dx = foot.CorrectedToe.x - foot.Anchor.x;
	const float dy = foot.CorrectedToe.y - foot.Anchor.y;
	const float dz = foot.CorrectedToe.z - foot.Anchor.z;
	return std::sqrt(dx * dx + dy * dy + dz * dz);
}

void MmdlActor::DrawFootIKDebug() const
{
	if (!m_IsFootIKEnabled) { return; }
	DebugColliderRenderer* p_renderer = ServiceLocator::Get<DebugColliderRenderer>();
	if (!p_renderer) { return; }
	for (const FootIKState& foot : m_FootIK)
	{
		if (!foot.HasPrevious) { continue; }
		const DirectX::XMFLOAT3 color = foot.Locked ? DirectX::XMFLOAT3{ 0.1f, 1.0f, 0.9f }
			: DirectX::XMFLOAT3{ 1.0f, 0.7f, 0.1f };
		p_renderer->RegisterCapsule(foot.AnimatedToe, foot.AnimatedToe, 0.04f, color);
		if (!foot.Locked && foot.Weight <= 0.0f) { continue; }
		p_renderer->RegisterCapsule(foot.Anchor, foot.Anchor, 0.06f, color);
		p_renderer->RegisterLine(foot.AnimatedToe, foot.Anchor, color);
		p_renderer->RegisterLine(foot.Anchor, foot.CorrectedToe, { 1.0f, 0.2f, 0.2f });
	}
}
#endif

void MmdlActor::ApplyFootIK(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!m_IsFootIKEnabled) { return; }
	if (!m_IsFootIKInitialized)
	{
		m_FootIK[0].Upper = m_Skeleton.FindBoneIndex("player_UpperLeg_L");
		m_FootIK[0].Lower = m_Skeleton.FindBoneIndex("player_Foreleg_L");
		m_FootIK[0].Ankle = m_Skeleton.FindBoneIndex("player_Foot_L");
		m_FootIK[0].Toe = m_Skeleton.FindBoneIndex("player_Toe_L");
		m_FootIK[1].Upper = m_Skeleton.FindBoneIndex("player_UpperLeg_R");
		m_FootIK[1].Lower = m_Skeleton.FindBoneIndex("player_Foreleg_R");
		m_FootIK[1].Ankle = m_Skeleton.FindBoneIndex("player_Foot_R");
		m_FootIK[1].Toe = m_Skeleton.FindBoneIndex("player_Toe_R");
		m_IsFootIKInitialized = true;
	}
	for (const FootIKState& foot : m_FootIK)
	{
		if (foot.Upper < 0 || foot.Lower < 0 || foot.Ankle < 0 || foot.Toe < 0 ||
			m_Skeleton.Bones[foot.Lower].ParentIndex != foot.Upper ||
			m_Skeleton.Bones[foot.Ankle].ParentIndex != foot.Lower ||
			m_Skeleton.Bones[foot.Toe].ParentIndex != foot.Ankle) { return; }
	}
	DirectX::XMVECTOR animated_toes[2];
	for (int i = 0; i < 2; ++i)
	{
		animated_toes[i] = DirectX::XMVector3TransformCoord(Worlds[m_FootIK[i].Toe].r[3], m_WorldMatrix);
		DirectX::XMStoreFloat3(&m_FootIK[i].AnimatedToe, animated_toes[i]);
	}
	const float ground_y = DirectX::XMVectorGetY(m_WorldMatrix.r[3]);
	const float scale_y = DirectX::XMVectorGetX(DirectX::XMVector3Length(m_WorldMatrix.r[1]));
	const float model_height = m_LocalHeight * scale_y;
	const float max_lock_distance = std::max(0.15f, m_LocalHeight * scale_y * 0.2f);
	const float dt = std::clamp(GameTime::GetDeltaTime(), 0.0f, 0.1f);
	const DirectX::XMMATRIX inverse_world = DirectX::XMMatrixInverse(nullptr, m_WorldMatrix);
	for (int i = 0; i < 2; ++i)
	{
		FootIKState& foot = m_FootIK[i];
		const float toe_y = DirectX::XMVectorGetY(animated_toes[i]);
		if (foot.MinToeHeight == FLT_MAX) { foot.MinToeHeight = model_height * 0.05f; }
		foot.MinToeHeight = std::min(foot.MinToeHeight, toe_y - ground_y);
		const float contact_y = ground_y + foot.MinToeHeight + std::max(0.02f, model_height * 0.025f);
		const float release_y = ground_y + foot.MinToeHeight + std::max(0.07f, model_height * 0.065f);
		const float vertical_speed = foot.HasPrevious && dt > 0.0001f ? (toe_y - foot.PreviousToeY) / dt : 0.0f;
		const float anchor_distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(
			DirectX::XMVectorSubtract(animated_toes[i], DirectX::XMLoadFloat3(&foot.Anchor))));
		const bool lifting_off = toe_y > contact_y && vertical_speed > 0.35f;
		if (foot.Locked && (lifting_off || toe_y > release_y || anchor_distance > max_lock_distance))
		{
			foot.Locked = false;
			foot.CanRelock = false;
		}
		if (!foot.Locked && toe_y > release_y)
		{
			foot.CanRelock = true;
		}
		if (!foot.Locked && foot.CanRelock && foot.HasPrevious &&
			toe_y <= contact_y && vertical_speed < 0.35f)
		{
			foot.Locked = true;
			foot.HasAnchor = true;
			foot.Anchor = foot.AnimatedToe;
		}
		const DirectX::XMVECTOR anchor_local = DirectX::XMVector3TransformCoord(
			DirectX::XMLoadFloat3(&foot.Anchor), inverse_world);
		const DirectX::XMVECTOR toe_offset = DirectX::XMVectorSubtract(Worlds[foot.Toe].r[3], Worlds[foot.Ankle].r[3]);
		const DirectX::XMVECTOR target = DirectX::XMVectorSubtract(anchor_local, toe_offset);
		const float upper_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(
			DirectX::XMVectorSubtract(Worlds[foot.Lower].r[3], Worlds[foot.Upper].r[3])));
		const float lower_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(
			DirectX::XMVectorSubtract(Worlds[foot.Ankle].r[3], Worlds[foot.Lower].r[3])));
		const float target_distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(
			DirectX::XMVectorSubtract(target, Worlds[foot.Upper].r[3])));
		// 脚が届かない接地点を保持すると、膝が伸び切って足が滑る.
		if (foot.Locked && target_distance >= upper_length + lower_length - 0.0001f) {
			foot.Locked = false;
			foot.CanRelock = false;
		}
		foot.PreviousToeY = toe_y;
		foot.HasPrevious = true;
		foot.Weight = std::clamp(foot.Weight + (foot.Locked ? 14.0f : -12.0f) * dt, 0.0f, 1.0f);
		if (foot.Weight <= 0.0f) { continue; }
		DirectX::XMVECTOR blended_target = DirectX::XMVectorLerp(Worlds[foot.Ankle].r[3], target, foot.Weight);
		if (foot.Locked) {
			// 接地中の水平補間は足滑りになる。高さだけ徐々に合わせる。
			blended_target = DirectX::XMVectorSetX(blended_target, DirectX::XMVectorGetX(target));
			blended_target = DirectX::XMVectorSetZ(blended_target, DirectX::XMVectorGetZ(target));
		}
		SolveLeg(m_Skeleton, Locals, Worlds, foot.Upper, foot.Lower, foot.Ankle, blended_target);
		DirectX::XMStoreFloat3(&foot.CorrectedToe,
			DirectX::XMVector3TransformCoord(Worlds[foot.Toe].r[3], m_WorldMatrix));
	}
#if _DEBUG
	static std::ofstream foot_trace = []() {
		char path[1024]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_FOOT_TRACE", path, sizeof(path));
		if (length == 0 || length >= sizeof(path)) { return std::ofstream{}; }
		std::ofstream file(path);
		file << "sample,clip_time,x,y,z,yaw,side,locked,weight,animated_x,animated_y,animated_z,corrected_x,corrected_y,corrected_z,anchor_x,anchor_y,anchor_z,blend_first,blend_second,blend_weight,playback_speed\n";
		file << std::setprecision(9);
		return file;
	}();
	static unsigned int foot_sample = 0;
	if (foot_trace.is_open() && foot_sample < 20000) {
		++foot_sample;
		DirectX::XMFLOAT3 position{};
		DirectX::XMStoreFloat3(&position, m_WorldMatrix.r[3]);
		const float yaw = std::atan2(DirectX::XMVectorGetX(m_WorldMatrix.r[2]), DirectX::XMVectorGetZ(m_WorldMatrix.r[2]));
		for (int i = 0; i < 2; ++i) {
			const FootIKState& foot = m_FootIK[i];
			DirectX::XMFLOAT3 corrected{};
			DirectX::XMStoreFloat3(&corrected, DirectX::XMVector3TransformCoord(Worlds[foot.Toe].r[3], m_WorldMatrix));
			foot_trace << foot_sample << ',' << GetCurrentAnimationSeconds() << ',' << position.x << ',' << position.y
				<< ',' << position.z << ',' << yaw << ',' << i << ',' << foot.Locked << ',' << foot.Weight
				<< ',' << foot.AnimatedToe.x << ',' << foot.AnimatedToe.y << ',' << foot.AnimatedToe.z
				<< ',' << corrected.x << ',' << corrected.y << ',' << corrected.z
				<< ',' << foot.Anchor.x << ',' << foot.Anchor.y << ',' << foot.Anchor.z
				<< ',' << m_AnimationBlendFirst << ',' << m_AnimationBlendSecond << ',' << m_AnimationBlendWeight
				<< ',' << m_PlaybackSpeed << '\n';
		}
		foot_trace.flush();
	}
#endif
}

void MmdlActor::InitializeMotionMatching()
{
	m_MotionJoints = {m_Skeleton.FindBoneIndex("player_Wast"),
		m_Skeleton.FindBoneIndex("player_Foot_L"), m_Skeleton.FindBoneIndex("player_Foot_R")};
	if (std::any_of(m_MotionJoints.begin(), m_MotionJoints.end(), [](int Index) { return Index < 0; })) { return; }
	if (!m_spResource) { return; }
	const std::shared_ptr<const MotionDatabase>& prepared = m_spResource->GetMotionDatabase();
	if (!prepared)
	{
		const std::string& error = m_spResource->GetMotionDatabaseError();
		if (!error.empty())
		{
			if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogInfo(std::string("Motion matching unavailable: ") + error); }
		}
		return;
	}
	for (const MotionDatabase::Clip& clip : prepared->GetClips()) {
		int index = -1;
		for (size_t i = 0; i < m_Skeleton.Clips.size(); ++i) {
			if (m_Skeleton.Clips[i].Name == clip.Name) { index = static_cast<int>(i); break; }
		}
		if (index < 0) { m_MotionClips.clear(); return; }
		m_MotionClips.push_back(index);
	}
	for (size_t i = 0; i < m_Skeleton.Clips.size(); ++i) {
		if (m_Skeleton.Clips[i].Name == "player_run") { m_UpperBodyClip = static_cast<int>(i); break; }
	}
	if (m_UpperBodyClip < 0) { return; }
	const int spine = m_Skeleton.FindBoneIndex("player_Spine");
	m_UpperBodyAnimations.resize(m_Skeleton.Bones.size(), nullptr);
	for (const XSkeleton::BoneAnimation& animation : m_Skeleton.Clips[m_UpperBodyClip].BoneAnimations) {
		if (animation.BoneIndex < 0 || static_cast<size_t>(animation.BoneIndex) >= m_Skeleton.Bones.size()) { continue; }
		int ancestor = animation.BoneIndex;
		while (ancestor >= 0 && ancestor != spine) { ancestor = m_Skeleton.Bones[ancestor].ParentIndex; }
		if (ancestor == spine && spine >= 0) { m_UpperBodyAnimations[animation.BoneIndex] = &animation; }
	}
	m_spMotionDatabase = prepared;
	m_pMotionDatabase = m_spMotionDatabase.get();
}

bool MmdlActor::SetMotionMatchingVelocity(const DirectX::XMFLOAT3& WorldVelocity) noexcept
{
	ClearUpperBodyBlend();
	if (!m_pMotionDatabase || !std::isfinite(WorldVelocity.x) || !std::isfinite(WorldVelocity.z)) { return false; }
	if (!m_IsMotionMatchingEnabled)
	{
		m_MotionSearchElapsed = 1.0f; m_MotionClip = -1; m_IsMotionVelocityAvailable = false;
#if _DEBUG
		ResetDeadBlendingHistory();
#endif
	}
	InvalidateFootMatchedStop();
	m_MotionWorldVelocity = {WorldVelocity.x, 0, WorldVelocity.z};
	m_IsMotionMatchingEnabled = true;
	m_IsExternallyDriven = false;
	return true;
}

void MmdlActor::UpdateMotionMatching()
{
	const float dt = GameTime::GetDeltaTime();
	if (dt <= 1e-6f || !std::isfinite(dt)) { return; }
	DirectX::XMVECTOR scale{}, rotation{}, translation{};
	if (!DirectX::XMMatrixDecompose(&scale, &rotation, &translation, m_WorldMatrix)) { return; }
	const DirectX::XMVECTOR velocity = DirectX::XMVector3Rotate(DirectX::XMLoadFloat3(&m_MotionWorldVelocity), DirectX::XMQuaternionInverse(rotation));
	const float x = DirectX::XMVectorGetX(velocity), z = DirectX::XMVectorGetZ(velocity);
	const bool idle = x * x + z * z < 0.01f;
	const float time = GetCurrentAnimationSeconds();
	const bool at_end = m_MotionClip < 0 || time + dt * m_PlaybackSpeed >= m_pMotionDatabase->GetClips()[m_MotionClip].End;
	const float dx = x - m_LastSearchVelocity.x, dz = z - m_LastSearchVelocity.z;
	m_MotionSearchElapsed += dt;
	if (!at_end && m_MotionSearchElapsed < 0.12f && dx * dx + dz * dz < 0.25f) { return; }
	m_MotionSearchElapsed = 0;
	m_LastSearchVelocity = {x, 0, z};
	std::array<float, 32> query = m_pMotionDatabase->GetSamples().front().Values;
	if (m_IsMotionPoseAvailable) {
		for (size_t joint = 0; joint < 3; ++joint) {
			const DirectX::XMFLOAT3& p = m_MotionPose[joint];
			query[joint * 3] = p.x; query[joint * 3 + 1] = p.y; query[joint * 3 + 2] = p.z;
			if (m_IsMotionVelocityAvailable) {
				const DirectX::XMFLOAT3& previous = m_PreviousMotionPose[joint];
				query[9 + joint * 3] = (p.x - previous.x) / dt + x;
				query[10 + joint * 3] = (p.y - previous.y) / dt;
				query[11 + joint * 3] = (p.z - previous.z) / dt + z;
			}
		}
	}
	m_pMotionDatabase->SetTrajectory(query, x, z);
	const MotionDatabase::Sample* p_best = m_pMotionDatabase->Search(query, idle);
	if (!p_best) { return; }
	const MotionDatabase::Sample* p_continue = m_pMotionDatabase->Nearest(m_MotionClip, time);
	if (!at_end && p_continue && m_pMotionDatabase->GetClips()[m_MotionClip].Idle == idle &&
		m_pMotionDatabase->Cost(*p_best, query) >= m_pMotionDatabase->Cost(*p_continue, query) * 0.85f) { return; }
	if (!at_end && p_best->Clip == m_MotionClip && std::fabs(p_best->Time - time) < 0.15f) { return; }
	const int clip = p_best->Clip;
	PlayAnimation(m_pMotionDatabase->GetClips()[clip].Name);
	m_MotionClip = clip;
	m_IsMotionMatchingEnabled = true;
	m_CurrentTime = p_best->Time * static_cast<float>(m_Skeleton.TicksPerSecond);
	m_IsAnimationLooping = idle;
	const float source_speed = std::hypot(p_best->Values[18], p_best->Values[19]);
	m_PlaybackSpeed = idle || source_speed < 0.1f ? 1.0f : std::clamp(std::hypot(x, z) / source_speed, 0.4f, 3.0f);
}

bool MmdlActor::SetAnimationBlend(const std::string& First, const std::string& Second, float Weight)
{
	ClearUpperBodyBlend();
	if (!std::isfinite(Weight)) { return false; }
#if _DEBUG
	if (m_IsDeadBlendingEnabled) { ResetDeadBlendingHistory(); }
#endif
	const auto find_clip = [this](const std::string& Name, int Cached) {
		if (Cached >= 0 && m_Skeleton.Clips[Cached].Name == Name) { return Cached; }
		for (size_t i = 0; i < m_Skeleton.Clips.size(); ++i) {
			if (m_Skeleton.Clips[i].Name == Name) { return static_cast<int>(i); }
		}
		return -1;
	};
	const int first = find_clip(First, m_AnimationBlendFirst);
	const int second = find_clip(Second, m_AnimationBlendSecond);
	if (first < 0 || second < 0 || m_CurrentClipIndex < 0 ||
		m_Skeleton.Clips[first].MaxTime <= 0 || m_Skeleton.Clips[second].MaxTime <= 0) {
		m_AnimationBlendFirst = m_AnimationBlendSecond = -1;
		return false;
	}
	m_AnimationBlendFirst = first;
	m_AnimationBlendSecond = second;
	m_AnimationBlendWeight = std::clamp(Weight, 0.0f, 1.0f);
	return true;
}

void MmdlActor::SetNextAnimationBlendDuration(float Seconds) noexcept
{
	m_NextAnimationBlendDuration = std::isfinite(Seconds) && Seconds > 0.0f ? std::min(Seconds, BLEND_DURATION) : -1.0f;
}

void MmdlActor::SetNextUpperBodyBlendDuration(float Seconds) noexcept
{
	m_NextUpperBodyBlendDuration = std::isfinite(Seconds) && Seconds >= 0.0f ? std::min(Seconds, BLEND_DURATION) : -1.0f;
}

bool MmdlActor::ResolveUpperBodyBlendMask()
{
	const size_t count = m_Skeleton.Bones.size();
	if (m_IsUpperBodyBlendMaskResolved && m_UpperBodyBlendMask.size() == count) { return m_IsUpperBodyBlendMaskValid; }
	m_IsUpperBodyBlendMaskResolved = true;
	m_IsUpperBodyBlendMaskValid = false;
	m_UpperBodyBlendMask.assign(count, 0);
	const int root = m_Skeleton.FindBoneIndex("player_Spine");
	if (root < 0 || static_cast<size_t>(root) >= count) { return false; }
	for (size_t i = 0; i < count; ++i) {
		const int parent = m_Skeleton.Bones[i].ParentIndex;
		if (parent < -1 || (parent >= 0 && static_cast<size_t>(parent) >= i)) { return false; }
		m_UpperBodyBlendMask[i] = static_cast<unsigned char>(i == static_cast<size_t>(root) ||
			(parent >= 0 && m_UpperBodyBlendMask[static_cast<size_t>(parent)] != 0));
	}
	for (const char* name : { "player_Hand_L", "player_Hand_R" }) {
		const int index = m_Skeleton.FindBoneIndex(name);
		if (index < 0 || static_cast<size_t>(index) >= count || !m_UpperBodyBlendMask[static_cast<size_t>(index)]) { return false; }
	}
	// 腰を速めると脚のワールド姿勢まで変わるため、この境界では受け付けない.
	for (const char* name : { "player_Wast", "player_UpperLeg_L", "player_UpperLeg_R" }) {
		const int index = m_Skeleton.FindBoneIndex(name);
		if (index < 0 || static_cast<size_t>(index) >= count || m_UpperBodyBlendMask[static_cast<size_t>(index)]) { return false; }
	}
	m_IsUpperBodyBlendMaskValid = true;
	return true;
}

// 走りから待機へ切り替える前に、支持脚と踏み替えの状態を準備する.
void MmdlActor::PrepareFootMatchedStopBlend(const std::string& ClipName)
{
	// 走り止めだけ支持脚を残す. 二重補正を避けるためDead側がONなら何もしない.
	if (m_IsFootMatchedStopEnabled && m_IsFootStopValid &&
		m_FootStopMask.size() == m_Skeleton.Bones.size() &&
		ClipName == "dual_sword_ue_idle_fk_v1"
#if _DEBUG
		&& !m_IsDeadBlendingEnabled
#endif
		)
	{
		bool is_run = m_CurrentClipIndex >= 0 &&
			static_cast<size_t>(m_CurrentClipIndex) < m_Skeleton.Clips.size() &&
			m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)].Name == "player_run_speed8_stride_v4";
		if (is_run && std::isfinite(m_LocalHeight) && m_LocalHeight > 0.000001f)
		{
			m_IsIdleFootPlantArmed = true;
			const float height_tol = m_LocalHeight * 0.02f;
			const float speed_tol = m_LocalHeight * 0.25f;
			bool candidate[2] = {false, false};
			for (int side = 0; side < 2; ++side)
			{
				if (!m_IsFootStopPreviousSampleAvailable[side] || !m_IsFootStopVelocityAvailable[side]) { continue; }
				const float toe_y = m_FootStopToeY[side];
				const float velocity = m_FootStopVelocity[side];
				if (!std::isfinite(toe_y) || !std::isfinite(velocity) ||
					!std::isfinite(m_FootStopBindY[side])) { continue; }
				if (std::fabs(toe_y - m_FootStopBindY[side]) <= height_tol &&
					std::fabs(velocity) <= speed_tol) { candidate[side] = true; }
			}
#if _DEBUG
			// 履歴を消す前に、この遷移時点の入力をそのまま残す.
			if (GetBlendFootTrace().IsStopContactEnabled())
			{
				for (int side = 0; side < 2; ++side)
				{
					GetBlendFootTrace().WriteStopGateRow(this, m_CurrentClipIndex, m_CurrentTime,
						side == 0 ? 'L' : 'R', m_IsFootStopValid, m_IsFootStopPreviousSampleAvailable[side], m_IsFootStopVelocityAvailable[side],
						m_FootStopToeY[side], m_FootStopBindY[side], m_FootStopVelocity[side], height_tol, speed_tol, candidate[side]);
				}
			}
#endif
			if (candidate[0] || candidate[1])
			{
				m_IsFootStopActive = true;
				m_IsFootStopTarget[0] = candidate[0];
				m_IsFootStopTarget[1] = candidate[1];
				// 振り出し脚を固定しない.
				if (IsStopPlantCompareEnabled() &&
					m_BoneModelPositions.size() == m_Skeleton.Bones.size())
				{
					int plant_side = -1;
					if (candidate[0] && !candidate[1]) { plant_side = 0; }
					else if (!candidate[0] && candidate[1]) { plant_side = 1; }
					else
					{
						const int toe_l = m_FootStopToe[0];
						const int toe_r = m_FootStopToe[1];
						if (toe_l >= 0 && toe_r >= 0 &&
							static_cast<size_t>(toe_l) < m_BoneModelPositions.size() &&
							static_cast<size_t>(toe_r) < m_BoneModelPositions.size() &&
							std::isfinite(m_BoneModelPositions[static_cast<size_t>(toe_l)].y) &&
							std::isfinite(m_BoneModelPositions[static_cast<size_t>(toe_r)].y))
						{
							plant_side = m_BoneModelPositions[static_cast<size_t>(toe_l)].y <=
								m_BoneModelPositions[static_cast<size_t>(toe_r)].y ? 0 : 1;
						}
					}
					if (plant_side == 0 || plant_side == 1)
					{
						const int toe = m_FootStopToe[plant_side];
						const int upper = m_StopPlantUpper[plant_side];
						const int lower = m_StopPlantLower[plant_side];
						const int ankle = m_StopPlantAnkle[plant_side];
						if (toe >= 0 && upper >= 0 && lower >= 0 && ankle >= 0 &&
							static_cast<size_t>(toe) < m_BoneModelPositions.size() &&
							static_cast<size_t>(toe) < m_Skeleton.Bones.size() &&
							m_Skeleton.Bones[static_cast<size_t>(lower)].ParentIndex == upper &&
							m_Skeleton.Bones[static_cast<size_t>(ankle)].ParentIndex == lower &&
							m_Skeleton.Bones[static_cast<size_t>(toe)].ParentIndex == ankle)
						{
							const DirectX::XMFLOAT3& anchor = m_BoneModelPositions[static_cast<size_t>(toe)];
							if (std::isfinite(anchor.x) && std::isfinite(anchor.y) && std::isfinite(anchor.z))
							{
								m_StopPlantAnchor = anchor;
								m_StopPlantSide = plant_side;
								m_StopPlantElapsed = 0.0f;
								m_IsStopPlantActive = true;
							}
						}
					}
				}
			}
			// 既存候補が無い時だけ、二足踏み替えの準備に入る.
			if (!candidate[0] && !candidate[1] && IsUnplantedStopCompareEnabled())
			{
				const size_t bone_count = m_Skeleton.Bones.size();
				if (bone_count != 0 && m_IsStopSoleCompareValid &&
					m_UnplantedStopSourceWorlds.size() == bone_count &&
					m_UnplantedStopTargetLocals.size() == bone_count &&
					m_UnplantedStopTargetWorlds.size() == bone_count)
				{
					m_IsUnplantedStopPending = true;
					m_IsUnplantedStopActive = false;
					m_UnplantedStopElapsed = 0.0f;
					m_UnplantedStopSupportSide = -1;
				}
			}
		}
	}
}

#if _DEBUG
// MCLPを既存の変換経路に通し、アクター固有のクリップとして再生する.
bool MmdlActor::LoadEditorClip(const std::filesystem::path& FilePath)
{
	RuntimeFormat::MclpData data{};
	XSkeleton::AnimationClip clip{};
	if (!RuntimeFormatIO::ReadMclp(FilePath, data) || data.ClipName.empty() ||
		!MmdlResource::TryConvertAnimationClip(data, m_Skeleton.Bones.size(), clip)) { return false; }

	StopAnimation();
	ClearAnimationCrossFade();
	m_AnimationBlendFirst = m_AnimationBlendSecond = -1;
	m_EditorClip = std::move(clip);
	SetEditorClipTime(0.0f);
	return true;
}

// 読み戻したプレビュークリップを解除する.
void MmdlActor::ClearEditorClip() noexcept
{
	m_EditorClip = {};
	m_CurrentTime = 0.0f;
}

// プレビュー中のクリップ時刻を指定する.
void MmdlActor::SetEditorClipTime(float Seconds) noexcept
{
	m_CurrentTime = std::clamp(Seconds * static_cast<float>(m_Skeleton.TicksPerSecond),
		0.0f, static_cast<float>(m_EditorClip.MaxTime));
	m_IsExternallyDriven = true;
}
#endif

void MmdlActor::PlayAnimation(const std::string& ClipName)
{
	for (size_t i = 0; i < m_Skeleton.Clips.size(); ++i)
	{
		if (m_Skeleton.Clips[i].Name == ClipName)
		{
			const float blend_duration = m_NextAnimationBlendDuration;
			m_NextAnimationBlendDuration = -1.0f;
			const float upper_duration = m_NextUpperBodyBlendDuration;
			ClearUpperBodyBlend();
			m_IsMotionMatchingEnabled = false;
			m_MotionClip = -1;
			m_IsRunEntryEffectorCompare = false;
			DiscardFootMatchedStopBlend();
			// 他遷移で残さず、走り止めでだけ作り直す.
			ClearStopPlantCompare();
			ClearUnplantedStopCompare();
			ClearIdleFootPlant();
			m_BlendDuration = blend_duration > 0.0f ? blend_duration : BLEND_DURATION;
			// クロスフェード: 切替直前の各ボーンのローカル変換をブレンド源として保持する
			// (前フレームの計算結果を使うため、呼び出し側APIは一切変更不要).
			if (m_LastLocalTransforms.size() == m_Skeleton.Bones.size())
			{
				m_BlendSourceLocals = m_LastLocalTransforms;
				m_IsBlending   = true;
				m_BlendElapsed = 0.0f;
#if _DEBUG
				// 遷移源の姿勢と速度を残し、次クリップの速度と混ぜない.
				m_IsDeadBlendingActive = false;
				if (m_IsDeadBlendingEnabled && m_IsDeadBlendVelocityAvailable && m_IsDeadBlendPreviousPoseAvailable &&
					m_DeadPreviousLocals.size() == m_Skeleton.Bones.size() &&
					m_DeadLinearVelocities.size() == m_Skeleton.Bones.size() &&
					m_DeadAngularVelocities.size() == m_Skeleton.Bones.size())
				{
					bool valid = true;
					for (size_t bone = 0; bone < m_Skeleton.Bones.size(); ++bone)
					{
						const DirectX::XMFLOAT3& linear = m_DeadLinearVelocities[bone];
						const DirectX::XMFLOAT3& angular = m_DeadAngularVelocities[bone];
						if (!std::isfinite(linear.x) || !std::isfinite(linear.y) || !std::isfinite(linear.z) ||
							!std::isfinite(angular.x) || !std::isfinite(angular.y) || !std::isfinite(angular.z))
						{
							valid = false;
							break;
						}
					}
					if (valid)
					{
						EnsureDeadBlendingCapacity();
						m_DeadSourceLocals = m_LastLocalTransforms;
						m_DeadSourceLinear.assign(m_DeadLinearVelocities.begin(), m_DeadLinearVelocities.end());
						m_DeadSourceAngular.assign(m_DeadAngularVelocities.begin(), m_DeadAngularVelocities.end());
						m_IsDeadBlendingActive = true;
					}
				}
				// 新クリップの速度は次回から測り直す.
				m_IsDeadBlendPreviousPoseAvailable = false;
				m_IsDeadBlendVelocityAvailable = false;
				m_DeadVelocityClip = static_cast<int>(i);
#endif
				PrepareFootMatchedStopBlend(ClipName);
			}

			// 比較は採用済みのアイドル→走り遷移だけに限る.
			m_IsRunEntryEffectorCompare = IsRunEntryEffectorCompareEnabled() &&
				ClipName == "player_run_speed8_stride_v4" &&
				m_CurrentClipIndex >= 0 &&
				static_cast<size_t>(m_CurrentClipIndex) < m_Skeleton.Clips.size() &&
				m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)].Name == "dual_sword_ue_idle_fk_v1";
			m_IsFootStopPreviousSampleAvailable[0] = m_IsFootStopPreviousSampleAvailable[1] = false;
			m_IsFootStopVelocityAvailable[0] = m_IsFootStopVelocityAvailable[1] = false;
			m_CurrentClipIndex = static_cast<int>(i);
			m_CurrentTime = 0.0f;
			m_IsAnimationLooping = true;
			m_AnimationBlendFirst = m_AnimationBlendSecond = -1;
			m_IsExternallyDriven = false;
			if (m_IsBlending && upper_duration >= 0.0f && ResolveUpperBodyBlendMask()
#if _DEBUG
				&& !m_IsDeadBlendingEnabled
#endif
				) { m_UpperBodyBlendDuration = upper_duration; }
			return;
		}
	}
}

void MmdlActor::SkipNextAnimationAdvance() noexcept
{
	m_IsAnimationAdvanceSkipped = true;
}

void MmdlActor::Update()
{
	// 読んだら必ず消す(クリップ未再生や外部駆動でも持ち越さない).
	const bool skip_advance = m_IsAnimationAdvanceSkipped;
	m_IsAnimationAdvanceSkipped = false;

	if (m_IsMotionMatchingEnabled) { UpdateMotionMatching(); }
	if (m_CurrentClipIndex >= 0 && static_cast<size_t>(m_CurrentClipIndex) < m_Skeleton.Clips.size())
	{
		const float max_time = static_cast<float>(m_Skeleton.Clips[m_CurrentClipIndex].MaxTime);

		// キーフレームの時刻はAnimTicksPerSecond単位(秒ではない)なので、実時間から変換する.
		if (!m_IsExternallyDriven && !skip_advance)
		{
			m_CurrentTime = MmdlPlayback::AdvanceTime(m_CurrentTime, max_time,
				GameTime::GetDeltaTime() * static_cast<float>(m_Skeleton.TicksPerSecond) * m_PlaybackSpeed, m_IsAnimationLooping);
		}
	}

	// クロスフェード進行(完了したら通常再生へ戻る).
	if (m_IsBlending)
	{
		m_BlendElapsed += GameTime::GetDeltaTime();
		if (m_BlendElapsed >= m_BlendDuration)
		{
			m_IsBlending = false;
			DiscardFootMatchedStopBlend();
#if _DEBUG
			m_IsDeadBlendingActive = false;
#endif
		}
	}
	if (m_IsStopPlantActive)
	{
		if (!m_IsFootMatchedStopEnabled) { ClearStopPlantCompare(); }
		else if (!IsStopPlantCompareEnabled()) { ClearStopPlantCompare(); }
		else
		{
			const float plant_dt = GameTime::GetDeltaTime();
			if (!std::isfinite(plant_dt) || plant_dt < 0.0f || plant_dt > 0.25f) { ClearStopPlantCompare(); }
			else if (plant_dt != 0.0f) { m_StopPlantElapsed += plant_dt; }
		}
	}

	// 今フレームの書き込み先スロットは、GPUが前フレームの描画で読んでいるスロットとは別になる.
	const UINT slot = m_Dx12.GetCurrentBackBufferIndex() % FRAME_BUFFER_COUNT;
	if (m_pMappedTransformCB[slot]) { m_pMappedTransformCB[slot]->World = m_WorldMatrix; }
	UpdateBoneMatrices(slot);
	UpdateAfterimages();
}

// 残像の寿命を進め、次の描画で生成する残像を予約する.
void MmdlActor::UpdateAfterimages() noexcept
{
	if (!m_IsAfterimagePrepared || !(m_AfterimageEmitterRemaining > 0.0f)) { return; }

	const float dt{ GameTime::GetDeltaTime() };
	if (!std::isfinite(dt) || dt <= 0.0f) { return; }

	m_AfterimageUpdateDelta = dt;
	m_AfterimageEmitterRemaining = std::max(0.0f, m_AfterimageEmitterRemaining - dt);
	if (m_AfterimageEmitterRemaining <= 0.0f) {
		ClearAfterimages();
		return;
	}

	// 発生を止めている間も、表示済みの残像は寿命で消す.
	for (AfterimageCell& cell : m_Afterimages) { cell.Remaining = std::max(0.0f, cell.Remaining - dt); }
	if (m_IsFinisherAfterimage && !m_IsFinisherAfterimageEmissionEnabled) { return; }

	constexpr float DEFAULT_INTERVAL{ 0.1f };
	constexpr float FINISHER_INTERVAL{ 0.05f };
	const float interval{ m_IsFinisherAfterimage ? FINISHER_INTERVAL : DEFAULT_INTERVAL };
	m_AfterimageSpawnElapsed += dt;
	if (m_AfterimageSpawnElapsed >= interval) {
		m_AfterimageSpawnElapsed = 0.0f;
		m_IsAfterimagePending = true;
	}
}

void MmdlActor::UpdateBoneMatrices(UINT FrameSlot, PreviewPoseModifier Modifier, void* pContext)
{
	if (!m_pMappedBoneTransforms[FrameSlot] || m_Skeleton.Bones.empty()) { return; }

	const XSkeleton::AnimationClip* p_clip =
		(m_CurrentClipIndex >= 0 && static_cast<size_t>(m_CurrentClipIndex) < m_Skeleton.Clips.size())
		? &m_Skeleton.Clips[m_CurrentClipIndex] : nullptr;
#if _DEBUG
	if (!m_EditorClip.Name.empty()) { p_clip = &m_EditorClip; }
#endif

	// クリップのトラック索引と階層変換の作業領域をフレーム間で再利用する.
	const std::size_t bone_count{ m_Skeleton.Bones.size() };
	m_AnimationByBone.resize(bone_count);
	MmdlPlayback::FillBoneAnimationIndex(p_clip, m_AnimationByBone);

	float first_time{}, second_time{};
	const bool directional_blend = p_clip && p_clip->MaxTime > 0 && m_AnimationBlendFirst >= 0 && m_AnimationBlendSecond >= 0;
	if (directional_blend)
	{
		const XSkeleton::AnimationClip& first = m_Skeleton.Clips[m_AnimationBlendFirst];
		const XSkeleton::AnimationClip& second = m_Skeleton.Clips[m_AnimationBlendSecond];
		m_BlendFirstByBone.resize(bone_count);
		m_BlendSecondByBone.resize(bone_count);
		MmdlPlayback::FillBoneAnimationIndex(&first, m_BlendFirstByBone);
		MmdlPlayback::FillBoneAnimationIndex(&second, m_BlendSecondByBone);
		const float phase = m_CurrentTime / static_cast<float>(p_clip->MaxTime);
		first_time = phase * static_cast<float>(first.MaxTime);
		second_time = phase * static_cast<float>(second.MaxTime);
	}

	// 親ボーンを先に計算するため、前フレームの行列を読み取らず全要素を上書きできる.
	auto& world_transforms = m_PoseWorldTransforms;
	world_transforms.resize(bone_count);

	// クロスフェード用の補間率(ブレンド中は旧ポーズ→新ポーズへ線形に近づく).
	const bool is_blending = m_IsBlending && m_BlendSourceLocals.size() == m_Skeleton.Bones.size();
	const float blend_alpha = is_blending ? std::min(m_BlendElapsed / m_BlendDuration, 1.0f) : 1.0f;
	bool capture_clearance = m_IsBlendFootClearanceEnabled && m_IsBlendFootClearanceValid && is_blending &&
		blend_alpha < 1.0f &&
		m_BlendFootClearanceSource.size() == m_Skeleton.Bones.size() &&
		m_BlendFootClearanceTarget.size() == m_Skeleton.Bones.size() &&
		!m_IsExternallyDriven && !m_IsMotionMatchingEnabled && !m_IsFootIKEnabled;
#if _DEBUG
	if (capture_clearance && (m_IsDeadBlendingEnabled || m_IsDeadBlendingActive)) { capture_clearance = false; }
#endif
#if _DEBUG
	BlendFootTrace& blend_foot_trace = GetBlendFootTrace();
	int trace_toes[2] = { -1, -1 };
	bool trace_blend_feet = false;
	if (blend_foot_trace.IsEnabled() && is_blending) {
		trace_toes[0] = m_Skeleton.FindBoneIndex("player_Toe_L");
		trace_toes[1] = m_Skeleton.FindBoneIndex("player_Toe_R");
		trace_blend_feet = trace_toes[0] >= 0 && trace_toes[1] >= 0;
	}
	std::vector<DirectX::XMMATRIX> trace_source_worlds;
	std::vector<DirectX::XMMATRIX> trace_target_worlds;
	if (trace_blend_feet) {
		trace_source_worlds.resize(m_Skeleton.Bones.size());
		trace_target_worlds.resize(m_Skeleton.Bones.size());
	}
#endif
	const bool foot_stop_ready = m_IsFootMatchedStopEnabled && m_IsFootStopValid && m_IsFootStopActive &&
		m_FootStopMask.size() == m_Skeleton.Bones.size() &&
		(m_IsFootStopTarget[0] || m_IsFootStopTarget[1]);
#if _DEBUG
	const bool dead_enabled = m_IsDeadBlendingEnabled &&
		m_DeadPreviousLocals.size() == m_Skeleton.Bones.size() &&
		m_DeadLinearVelocities.size() == m_Skeleton.Bones.size() &&
		m_DeadAngularVelocities.size() == m_Skeleton.Bones.size();
	bool dead_active = dead_enabled && m_IsDeadBlendingActive && is_blending &&
		m_DeadSourceLocals.size() == m_Skeleton.Bones.size() &&
		m_DeadSourceLinear.size() == m_Skeleton.Bones.size() &&
		m_DeadSourceAngular.size() == m_Skeleton.Bones.size();
	float dead_factor = 0.0f;
	if (dead_active)
	{
		const float decay_k = std::log(2.0f) / DEAD_BLEND_HALF_LIFE;
		const float time = m_BlendElapsed;
		if (!std::isfinite(time) || time < 0.0f)
		{
			dead_active = false;
			m_IsDeadBlendingActive = false;
		}
		else
		{
			dead_factor = (1.0f - std::exp(-decay_k * time)) / decay_k;
			if (!std::isfinite(dead_factor)) { dead_active = false; m_IsDeadBlendingActive = false; }
		}
	}
	float max_local_angle = 0.0f;
	float max_local_step = 0.0f;
#endif

#if _DEBUG
	static const bool trace_pose = GetEnvironmentVariableA("SENZAN_FACING_TRACE", nullptr, 0) != 0;
	const bool has_previous_pose = m_LastLocalTransforms.size() == m_Skeleton.Bones.size();
	float max_pose_angle = 0.0f;
#endif

	for (size_t i = 0; i < m_Skeleton.Bones.size(); ++i)
	{
		const XSkeleton::Bone& bone = m_Skeleton.Bones[i];

		DirectX::XMMATRIX local = MmdlPlayback::SampleBoneLocalTransform(bone, m_AnimationByBone[i], m_CurrentTime);

		if (directional_blend) {
			local = DirectX::XMLoadFloat4x4(&bone.LocalBindMatrix);
			if (m_BlendFirstByBone[i] || m_BlendSecondByBone[i]) {
				DirectX::XMVECTOR first_scale{}, first_rotation{}, first_translation{};
				DirectX::XMVECTOR second_scale{}, second_rotation{}, second_translation{};
				DirectX::XMMatrixDecompose(&first_scale, &first_rotation, &first_translation,
					MmdlPlayback::SampleBoneLocalTransform(bone, m_BlendFirstByBone[i], first_time));
				DirectX::XMMatrixDecompose(&second_scale, &second_rotation, &second_translation,
					MmdlPlayback::SampleBoneLocalTransform(bone, m_BlendSecondByBone[i], second_time));
				local = DirectX::XMMatrixAffineTransformation(DirectX::XMVectorLerp(first_scale, second_scale, m_AnimationBlendWeight),
					DirectX::XMVectorZero(), DirectX::XMQuaternionSlerp(first_rotation, second_rotation, m_AnimationBlendWeight),
					DirectX::XMVectorLerp(first_translation, second_translation, m_AnimationBlendWeight));
			}
		}

		if (m_IsMotionMatchingEnabled && m_MotionClip >= 0 && !m_pMotionDatabase->GetClips()[m_MotionClip].Idle) {
			if (const XSkeleton::BoneAnimation* p_upper = m_UpperBodyAnimations[i]) {
				const float phase = p_clip && p_clip->MaxTime > 0 ? m_CurrentTime / static_cast<float>(p_clip->MaxTime) : 0;
				const float upper_time = phase * static_cast<float>(m_Skeleton.Clips[m_UpperBodyClip].MaxTime);
				local = MmdlPlayback::SampleBoneLocalTransform(bone, p_upper, upper_time);
			}
		}

#if _DEBUG
		if (trace_blend_feet) {
			DirectX::XMMATRIX source_local = m_BlendSourceLocals[i];
			DirectX::XMMATRIX target_local = local;
			// 比較側も通常姿勢と同じルート移動除去を通す.
			if (bone.ParentIndex < 0) {
				source_local.r[3] = DirectX::XMVectorSet(bone.LocalBindMatrix.m[3][0], DirectX::XMVectorGetY(source_local.r[3]), bone.LocalBindMatrix.m[3][2], 1.0f);
				target_local.r[3] = DirectX::XMVectorSet(bone.LocalBindMatrix.m[3][0], DirectX::XMVectorGetY(target_local.r[3]), bone.LocalBindMatrix.m[3][2], 1.0f);
			}
			const bool has_parent = bone.ParentIndex >= 0 && static_cast<size_t>(bone.ParentIndex) < i;
			trace_source_worlds[i] = has_parent ? DirectX::XMMatrixMultiply(source_local, trace_source_worlds[bone.ParentIndex]) : source_local;
			trace_target_worlds[i] = has_parent ? DirectX::XMMatrixMultiply(target_local, trace_target_worlds[bone.ParentIndex]) : target_local;
		}
#endif
		if (capture_clearance)
		{
			DirectX::XMMATRIX source_local = m_BlendSourceLocals[i];
			DirectX::XMMATRIX target_local = local;
			// 比較側も通常姿勢と同じルート移動除去を通す.
			if (bone.ParentIndex < 0) {
				source_local.r[3] = DirectX::XMVectorSet(bone.LocalBindMatrix.m[3][0], DirectX::XMVectorGetY(source_local.r[3]), bone.LocalBindMatrix.m[3][2], 1.0f);
				target_local.r[3] = DirectX::XMVectorSet(bone.LocalBindMatrix.m[3][0], DirectX::XMVectorGetY(target_local.r[3]), bone.LocalBindMatrix.m[3][2], 1.0f);
			}
			const bool has_parent = bone.ParentIndex >= 0 && static_cast<size_t>(bone.ParentIndex) < i;
			m_BlendFootClearanceSource[i] = has_parent ? DirectX::XMMatrixMultiply(source_local, m_BlendFootClearanceSource[bone.ParentIndex]) : source_local;
			m_BlendFootClearanceTarget[i] = has_parent ? DirectX::XMMatrixMultiply(target_local, m_BlendFootClearanceTarget[bone.ParentIndex]) : target_local;
		}
		// クロスフェード: 切替直前の姿勢→新クリップの姿勢へボーンごとに補間する
		// (位置/スケールはLerp、回転はSlerp. 親の補間結果を子が継承するため階層全体が滑らかに動く).
		if (is_blending && blend_alpha < 1.0f)
		{
			// 支持脚だけ立ち上がりを遅らせる.
			float bone_alpha = blend_alpha;
			if (m_UpperBodyBlendDuration >= 0.0f && m_IsUpperBodyBlendMaskValid &&
				i < m_UpperBodyBlendMask.size() && m_UpperBodyBlendMask[i] &&
				!m_IsExternallyDriven && !m_IsMotionMatchingEnabled && m_AnimationBlendFirst < 0
#if _DEBUG
				&& !m_IsDeadBlendingEnabled && !dead_active
#endif
				) {
				bone_alpha = m_UpperBodyBlendDuration == 0.0f ? 1.0f : std::clamp(m_BlendElapsed / m_UpperBodyBlendDuration, 0.0f, 1.0f);
			}
			if (foot_stop_ready && i < m_FootStopMask.size())
			{
				const char mask = m_FootStopMask[i];
				const bool is_target = (mask == 1 && m_IsFootStopTarget[0]) || (mask == 2 && m_IsFootStopTarget[1]);
#if _DEBUG
				if (is_target && !m_IsDeadBlendingEnabled && !dead_active) { bone_alpha = blend_alpha * blend_alpha * (3.0f - 2.0f * blend_alpha); }
#else
				if (is_target) { bone_alpha = blend_alpha * blend_alpha * (3.0f - 2.0f * blend_alpha); }
#endif
			}
			DirectX::XMVECTOR src_scale{}, src_rot{}, src_trans{};
			DirectX::XMVECTOR dst_scale{}, dst_rot{}, dst_trans{};
			DirectX::XMMatrixDecompose(&src_scale, &src_rot, &src_trans, m_BlendSourceLocals[i]);
			DirectX::XMMatrixDecompose(&dst_scale, &dst_rot, &dst_trans, local);

#if _DEBUG
			// ON時だけ遷移源の速度を減衰外挿し、新クリップと混ぜる. 不正なら既存へ戻す.
			bool use_dead = dead_active;
			DirectX::XMVECTOR predicted_trans = src_trans;
			DirectX::XMVECTOR predicted_rot = src_rot;
			if (use_dead)
			{
				DirectX::XMVECTOR dead_src_scale{}, dead_src_rot{}, dead_src_trans{};
				if (!DirectX::XMMatrixDecompose(&dead_src_scale, &dead_src_rot, &dead_src_trans, m_DeadSourceLocals[i]))
				{
					use_dead = false;
				}
				else
				{
					const DirectX::XMFLOAT3& linear = m_DeadSourceLinear[i];
					const DirectX::XMFLOAT3& angular = m_DeadSourceAngular[i];
					if (!std::isfinite(linear.x) || !std::isfinite(linear.y) || !std::isfinite(linear.z) ||
						!std::isfinite(angular.x) || !std::isfinite(angular.y) || !std::isfinite(angular.z))
					{
						use_dead = false;
					}
					else
					{
						dead_src_rot = DirectX::XMQuaternionNormalize(dead_src_rot);
						if (!std::isfinite(DirectX::XMVectorGetX(dead_src_rot)))
						{
							use_dead = false;
						}
						else
						{
							predicted_trans = DirectX::XMVectorAdd(dead_src_trans,
								DirectX::XMVectorScale(DirectX::XMLoadFloat3(&linear), dead_factor));
							const float speed = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMLoadFloat3(&angular)));
							if (speed > 0.0001f && std::isfinite(speed))
							{
								const DirectX::XMVECTOR axis = DirectX::XMVectorScale(DirectX::XMLoadFloat3(&angular), 1.0f / speed);
								const float angle = speed * dead_factor;
								if (std::isfinite(angle) && std::fabs(angle) > 0.00001f)
								{
									// DirectXMathは右掛けで前ポーズへ差分を足す.
									predicted_rot = DirectX::XMQuaternionMultiply(dead_src_rot,
										DirectX::XMQuaternionRotationAxis(axis, angle));
								}
								else
								{
									predicted_rot = dead_src_rot;
								}
							}
							else
							{
								predicted_rot = dead_src_rot;
							}
							if (!std::isfinite(DirectX::XMVectorGetX(predicted_trans)) ||
								!std::isfinite(DirectX::XMVectorGetX(predicted_rot)))
							{
								use_dead = false;
							}
						}
					}
				}
			}
			if (use_dead)
			{
				const DirectX::XMVECTOR blended_scale = DirectX::XMVectorLerp(src_scale, dst_scale, bone_alpha);
				const DirectX::XMVECTOR blended_trans = DirectX::XMVectorLerp(predicted_trans, dst_trans, bone_alpha);
				const DirectX::XMVECTOR blended_rot = DirectX::XMQuaternionSlerp(
					DirectX::XMQuaternionNormalize(predicted_rot), DirectX::XMQuaternionNormalize(dst_rot), bone_alpha);
				local = DirectX::XMMatrixAffineTransformation(blended_scale, DirectX::XMVectorZero(), blended_rot, blended_trans);
			}
			else
			{
				const DirectX::XMVECTOR blended_scale = DirectX::XMVectorLerp(src_scale, dst_scale, bone_alpha);
				const DirectX::XMVECTOR blended_trans = DirectX::XMVectorLerp(src_trans, dst_trans, bone_alpha);
				const DirectX::XMVECTOR blended_rot = DirectX::XMQuaternionSlerp(
					DirectX::XMQuaternionNormalize(src_rot), DirectX::XMQuaternionNormalize(dst_rot), bone_alpha);
				local = DirectX::XMMatrixAffineTransformation(blended_scale, DirectX::XMVectorZero(), blended_rot, blended_trans);
			}
#else
			const DirectX::XMVECTOR blended_scale = DirectX::XMVectorLerp(src_scale, dst_scale, bone_alpha);
			const DirectX::XMVECTOR blended_trans = DirectX::XMVectorLerp(src_trans, dst_trans, bone_alpha);
			const DirectX::XMVECTOR blended_rot = DirectX::XMQuaternionSlerp(
				DirectX::XMQuaternionNormalize(src_rot), DirectX::XMQuaternionNormalize(dst_rot), bone_alpha);

			local = DirectX::XMMatrixAffineTransformation(blended_scale, DirectX::XMVectorZero(), blended_rot, blended_trans);
#endif
		}

		// 水平移動はキャラクター側で扱うため、ルートのXZだけバインド位置に戻す.
		if (bone.ParentIndex < 0)
		{
			local.r[3] = DirectX::XMVectorSet(
				bone.LocalBindMatrix.m[3][0],
				DirectX::XMVectorGetY(local.r[3]),
				bone.LocalBindMatrix.m[3][2],
				1.0f);
		}

		// 次回のPlayAnimation切替時にブレンド源となるよう現フレームの姿勢を保持する.
		if (m_LastLocalTransforms.size() != m_Skeleton.Bones.size()) { m_LastLocalTransforms.resize(m_Skeleton.Bones.size()); }
#if _DEBUG
		if (m_IsDeadBlendDiagnosticsEnabled && has_previous_pose)
		{
			DirectX::XMVECTOR previous_scale{}, previous_rotation{}, previous_translation{};
			DirectX::XMVECTOR current_scale{}, current_rotation{}, current_translation{};
			if (DirectX::XMMatrixDecompose(&previous_scale, &previous_rotation, &previous_translation, m_LastLocalTransforms[i]) &&
				DirectX::XMMatrixDecompose(&current_scale, &current_rotation, &current_translation, local))
			{
				const DirectX::XMVECTOR step = DirectX::XMVectorSubtract(current_translation, previous_translation);
				const float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(step));
				if (std::isfinite(distance)) { max_local_step = std::max(max_local_step, distance); }
				DirectX::XMVECTOR previous_normalized = DirectX::XMQuaternionNormalize(previous_rotation);
				DirectX::XMVECTOR current_normalized = DirectX::XMQuaternionNormalize(current_rotation);
				if (std::isfinite(DirectX::XMVectorGetX(previous_normalized)) &&
					std::isfinite(DirectX::XMVectorGetX(current_normalized)))
				{
					const float dot = std::clamp(std::fabs(DirectX::XMVectorGetX(DirectX::XMVector4Dot(
						previous_normalized, current_normalized))), 0.0f, 1.0f);
					const float angle = 2.0f * std::acos(dot);
					if (std::isfinite(angle)) { max_local_angle = std::max(max_local_angle, angle); }
				}
			}
		}
		if (trace_pose && has_previous_pose) {
			DirectX::XMVECTOR previous_scale{}, previous_rotation{}, previous_translation{};
			DirectX::XMVECTOR current_scale{}, current_rotation{}, current_translation{};
			if (DirectX::XMMatrixDecompose(&previous_scale, &previous_rotation, &previous_translation, m_LastLocalTransforms[i]) &&
				DirectX::XMMatrixDecompose(&current_scale, &current_rotation, &current_translation, local)) {
				const float dot = std::clamp(std::fabs(DirectX::XMVectorGetX(DirectX::XMVector4Dot(
					DirectX::XMQuaternionNormalize(previous_rotation), DirectX::XMQuaternionNormalize(current_rotation)))), 0.0f, 1.0f);
				max_pose_angle = std::max(max_pose_angle, 2.0f * std::acos(dot));
			}
		}
#endif
		m_LastLocalTransforms[i] = local;
#if _DEBUG
		if (bone.ParentIndex < 0 && m_pMappedTransformCB[FrameSlot]) {
			const float root_yaw = std::atan2(DirectX::XMVectorGetX(local.r[2]), DirectX::XMVectorGetZ(local.r[2]));
			TraceFacingUpload(this, "root_pose", m_Dx12, FrameSlot, m_WorldMatrix,
				m_pMappedTransformCB[FrameSlot]->World, m_CurrentClipIndex, m_CurrentTime, m_IsBlending, root_yaw);
		}
#endif

		world_transforms[i] = (bone.ParentIndex >= 0 && static_cast<size_t>(bone.ParentIndex) < i)
			? DirectX::XMMatrixMultiply(local, world_transforms[bone.ParentIndex])
			: local;
	}
#if _DEBUG
	if (trace_blend_feet) {
		for (int side = 0; side < 2; ++side) {
			const int toe = trace_toes[side];
			DirectX::XMFLOAT3 source{};
			DirectX::XMFLOAT3 target{};
			DirectX::XMFLOAT3 blended{};
			DirectX::XMStoreFloat3(&source, DirectX::XMVector3TransformCoord(trace_source_worlds[toe].r[3], m_WorldMatrix));
			DirectX::XMStoreFloat3(&target, DirectX::XMVector3TransformCoord(trace_target_worlds[toe].r[3], m_WorldMatrix));
			DirectX::XMStoreFloat3(&blended, DirectX::XMVector3TransformCoord(world_transforms[toe].r[3], m_WorldMatrix));
			blend_foot_trace.WriteRow(this, m_CurrentClipIndex, m_CurrentTime, blend_alpha, side == 0 ? 'L' : 'R', source, target, blended, DirectX::XMVectorGetY(m_WorldMatrix.r[3]));
		}
	}
#endif
	// 停止判定用の足先高さだけ毎フレーム残す. 全身IKは起こさない.
	if (m_IsFootMatchedStopEnabled && m_IsFootStopValid)
	{
		const float stop_dt = GameTime::GetDeltaTime();
		if (!std::isfinite(stop_dt) || stop_dt < 0.0f || stop_dt > 0.25f)
		{
			m_IsFootStopPreviousSampleAvailable[0] = false;
			m_IsFootStopPreviousSampleAvailable[1] = false;
			m_IsFootStopVelocityAvailable[0] = false;
			m_IsFootStopVelocityAvailable[1] = false;
		}
		else if (stop_dt > 0.000001f)
		{
			for (int side = 0; side < 2; ++side)
			{
				const int toe = m_FootStopToe[side];
				if (toe < 0 || static_cast<size_t>(toe) >= world_transforms.size())
				{
					m_IsFootStopPreviousSampleAvailable[side] = false;
					m_IsFootStopVelocityAvailable[side] = false;
					continue;
				}
				const float toe_y = DirectX::XMVectorGetY(world_transforms[static_cast<size_t>(toe)].r[3]);
				if (!std::isfinite(toe_y))
				{
					m_IsFootStopPreviousSampleAvailable[side] = false;
					m_IsFootStopVelocityAvailable[side] = false;
					continue;
				}
				if (m_IsFootStopPreviousSampleAvailable[side])
				{
					const float velocity = (toe_y - m_FootStopToeY[side]) / stop_dt;
					if (std::isfinite(velocity))
					{
						m_FootStopVelocity[side] = velocity;
						m_IsFootStopVelocityAvailable[side] = true;
					}
					else
					{
						m_IsFootStopVelocityAvailable[side] = false;
					}
				}
				else
				{
					m_IsFootStopVelocityAvailable[side] = false;
				}
				m_FootStopToeY[side] = toe_y;
				m_IsFootStopPreviousSampleAvailable[side] = true;
			}
		}
	}
#if _DEBUG
	m_LastMaxLocalAngleChange = std::isfinite(max_local_angle) ? max_local_angle : 0.0f;
	m_LastMaxLocalPositionChange = std::isfinite(max_local_step) ? max_local_step : 0.0f;
	// 出力姿勢の差から速度を測る. 再生倍率は時刻へ反映済みのため掛け直さない.
	if (dead_enabled && !m_IsExternallyDriven && !m_IsMotionMatchingEnabled)
	{
		const float frame_dt = GameTime::GetDeltaTime();
		if (!std::isfinite(frame_dt) || frame_dt > 0.25f)
		{
			// 大きいdtで不連続を隠さず、履歴を作り直す.
			m_DeadPreviousLocals = m_LastLocalTransforms;
			m_IsDeadBlendPreviousPoseAvailable = true;
			m_IsDeadBlendVelocityAvailable = false;
			m_DeadVelocityClip = m_CurrentClipIndex;
			m_IsDeadBlendingActive = false;
		}
		else if (frame_dt <= 0.000001f)
		{
			// dt=0では姿勢を凍結し、履歴を壊さない.
		}
		else if (!m_IsDeadBlendPreviousPoseAvailable || m_DeadVelocityClip != m_CurrentClipIndex)
		{
			m_DeadPreviousLocals = m_LastLocalTransforms;
			m_IsDeadBlendPreviousPoseAvailable = true;
			m_IsDeadBlendVelocityAvailable = false;
			m_DeadVelocityClip = m_CurrentClipIndex;
		}
		else
		{
			bool valid = true;
			for (size_t bone = 0; bone < m_Skeleton.Bones.size(); ++bone)
			{
				DirectX::XMVECTOR previous_scale{}, previous_rotation{}, previous_translation{};
				DirectX::XMVECTOR current_scale{}, current_rotation{}, current_translation{};
				if (!DirectX::XMMatrixDecompose(&previous_scale, &previous_rotation, &previous_translation, m_DeadPreviousLocals[bone]) ||
					!DirectX::XMMatrixDecompose(&current_scale, &current_rotation, &current_translation, m_LastLocalTransforms[bone]))
				{
					valid = false;
					break;
				}
				previous_rotation = DirectX::XMQuaternionNormalize(previous_rotation);
				current_rotation = DirectX::XMQuaternionNormalize(current_rotation);
				if (!std::isfinite(DirectX::XMVectorGetX(previous_rotation)) ||
					!std::isfinite(DirectX::XMVectorGetX(current_rotation)) ||
					!std::isfinite(DirectX::XMVectorGetX(previous_translation)) ||
					!std::isfinite(DirectX::XMVectorGetX(current_translation)))
				{
					valid = false;
					break;
				}
				// q/-qは同じ姿勢のため、最短側へ揃える.
				if (DirectX::XMVectorGetX(DirectX::XMVector4Dot(previous_rotation, current_rotation)) < 0.0f)
				{
					current_rotation = DirectX::XMVectorNegate(current_rotation);
				}
				const DirectX::XMVECTOR linear = DirectX::XMVectorScale(
					DirectX::XMVectorSubtract(current_translation, previous_translation), 1.0f / frame_dt);
				// 親座標での相対回転から角速度を作る. 右掛けと対になる順序で戻す.
				DirectX::XMVECTOR relative = DirectX::XMQuaternionMultiply(
					DirectX::XMQuaternionInverse(previous_rotation), current_rotation);
				relative = DirectX::XMQuaternionNormalize(relative);
				DirectX::XMFLOAT4 relative_value{};
				DirectX::XMStoreFloat4(&relative_value, relative);
				DirectX::XMFLOAT3 linear_value{}, angular_value{};
				DirectX::XMStoreFloat3(&linear_value, linear);
				if (!std::isfinite(linear_value.x) || !std::isfinite(linear_value.y) || !std::isfinite(linear_value.z))
				{
					valid = false;
					break;
				}
				const float w = std::clamp(relative_value.w, -1.0f, 1.0f);
				const float angle = 2.0f * std::acos(w);
				if (!std::isfinite(angle))
				{
					valid = false;
					break;
				}
				if (angle < 0.0001f)
				{
					angular_value = DirectX::XMFLOAT3{};
				}
				else
				{
					const float sine = std::sqrt(std::max(0.0f, 1.0f - w * w));
					if (sine < 0.0001f)
					{
						valid = false;
						break;
					}
					const float speed = angle / frame_dt;
					angular_value = DirectX::XMFLOAT3{
						relative_value.x / sine * speed,
						relative_value.y / sine * speed,
						relative_value.z / sine * speed };
				}
				if (!std::isfinite(angular_value.x) || !std::isfinite(angular_value.y) || !std::isfinite(angular_value.z))
				{
					valid = false;
					break;
				}
				m_DeadLinearVelocities[bone] = linear_value;
				m_DeadAngularVelocities[bone] = angular_value;
			}
			if (valid)
			{
				m_DeadPreviousLocals = m_LastLocalTransforms;
				m_IsDeadBlendPreviousPoseAvailable = true;
				m_IsDeadBlendVelocityAvailable = true;
				m_DeadVelocityClip = m_CurrentClipIndex;
			}
			else
			{
				// 不正なサンプルは既存へ戻して作り直す.
				m_DeadPreviousLocals = m_LastLocalTransforms;
				m_IsDeadBlendPreviousPoseAvailable = true;
				m_IsDeadBlendVelocityAvailable = false;
				m_DeadVelocityClip = m_CurrentClipIndex;
				m_IsDeadBlendingActive = false;
			}
		}
	}
	else if (dead_enabled)
	{
		// 停止/外部駆動/MM中は履歴を残さない.
		m_IsDeadBlendPreviousPoseAvailable = false;
		m_IsDeadBlendVelocityAvailable = false;
	}
#endif
	if (m_pMotionDatabase) {
		m_PreviousMotionPose = m_MotionPose;
		m_IsMotionVelocityAvailable = m_IsMotionPoseAvailable;
		for (size_t joint = 0; joint < 3; ++joint) {
			DirectX::XMStoreFloat3(&m_MotionPose[joint], DirectX::XMVectorScale(world_transforms[m_MotionJoints[joint]].r[3], m_pMotionDatabase->GetPlayerScale()));
		}
		m_IsMotionPoseAvailable = true;
	}
	if (m_IsFootIKEnabled)
	{
		std::vector<DirectX::XMMATRIX> ik_locals = m_LastLocalTransforms;
		ApplyFootIK(ik_locals, world_transforms);
	}
	// 通常姿勢の後、送出の前だけ補正する.
	if (m_IsStopPlantActive) { ApplyStopPlantCompare(m_LastLocalTransforms, world_transforms); }
	ApplyTurnPlantCompare(m_LastLocalTransforms, world_transforms);
	if (capture_clearance) { ApplyBlendFootClearance(m_LastLocalTransforms, world_transforms); }
	ApplyStopSoleCompare(m_LastLocalTransforms, world_transforms);
	auto& stop_cpu_trace = GetUnplantedStopCpuTrace();
	if (stop_cpu_trace.IsEnabled() && m_IsFootMatchedStopEnabled && m_IsFootStopValid &&
		p_clip && p_clip->Name == "dual_sword_ue_idle_fk_v1")
	{
		UnplantedStopCpuTrace::Sample sample{};
		sample.Actor = this;
		sample.Clip = m_CurrentClipIndex;
		sample.ComparisonEnabled = IsUnplantedStopCompareEnabled() ? 1 : 0;
		sample.TimeBits = UnplantedStopCpuTrace::FloatBits(m_CurrentTime);
		sample.PendingBefore = m_IsUnplantedStopPending ? 1 : 0;
		sample.ActiveBefore = m_IsUnplantedStopActive ? 1 : 0;
		sample.SupportBefore = m_UnplantedStopSupportSide;
		sample.ElapsedBeforeBits = UnplantedStopCpuTrace::FloatBits(m_UnplantedStopElapsed);
		sample.BeginTick = stop_cpu_trace.GetTick();
		ApplyUnplantedStopCompare(m_LastLocalTransforms, world_transforms);
		sample.EndTick = stop_cpu_trace.GetTick();
		sample.PendingAfter = m_IsUnplantedStopPending ? 1 : 0;
		sample.ActiveAfter = m_IsUnplantedStopActive ? 1 : 0;
		sample.SupportAfter = m_UnplantedStopSupportSide;
		sample.ElapsedAfterBits = UnplantedStopCpuTrace::FloatBits(m_UnplantedStopElapsed);
		stop_cpu_trace.Record(sample);
	}
	else { ApplyUnplantedStopCompare(m_LastLocalTransforms, world_transforms); }
	ApplyIdleFootPlant(m_LastLocalTransforms, world_transforms);
	if (Modifier) { Modifier(pContext, m_Skeleton, m_LastLocalTransforms, world_transforms); }
#if _DEBUG
	else if (m_PreviewPoseModifier) {
		m_PreviewPoseModifier(m_pPreviewPoseContext, m_Skeleton, m_LastLocalTransforms, world_transforms);
	}
	// GPUへ送る前の最終姿勢. 補正後のモデル空間行列をそのまま残す.
	if (blend_foot_trace.IsStopContactEnabled())
	{
		const bool stop_pose_idle = p_clip && p_clip->Name == "dual_sword_ue_idle_fk_v1";
		if (stop_pose_idle && (IsStopSoleCompareEnabled() || is_blending || m_IsStopPlantActive))
		{
			const int stop_pose_bone_count = static_cast<int>(world_transforms.size());
			for (size_t i = 0; i < world_transforms.size(); ++i)
			{
				blend_foot_trace.WriteStopPoseRow(this, m_CurrentClipIndex, m_CurrentTime, m_BlendElapsed,
					static_cast<int>(i), stop_pose_bone_count, world_transforms[i], m_WorldMatrix);
			}
		}
	}
#endif

	// GPUへ送るのはボーンではなくSkinSlot単位(SkinWeights.matrixOffsetは実際には
	// (メッシュ,ボーン)の組ごとに値が異なりうるため. 詳細はMMdlSkeletonData.h参照).
	for (size_t i = 0; i < m_Skeleton.SkinSlots.size(); ++i)
	{
		const XSkeleton::SkinSlot& slot = m_Skeleton.SkinSlots[i];
		const DirectX::XMMATRIX offset = DirectX::XMLoadFloat4x4(&slot.OffsetMatrix);
		const DirectX::XMMATRIX world = (slot.BoneIndex >= 0 && static_cast<size_t>(slot.BoneIndex) < world_transforms.size())
			? world_transforms[slot.BoneIndex]
			: DirectX::XMMatrixIdentity();

		// スキニング行列 = オフセット行列(メッシュ座標系→バインド時のボーン座標系) *
		// ボーンの現在のワールド変換(行ベクトル規約のためオフセットを先に掛ける).
		m_pMappedBoneTransforms[FrameSlot][i] = DirectX::XMMatrixMultiply(offset, world);
		if (m_IsAfterimagePrepared) {
			m_AfterimageCurrentPalette[i] = DirectX::XMMatrixMultiply(offset, world);
		}
	}

#if _DEBUG
	if (trace_pose && m_pMappedTransformCB[FrameSlot]) {
		float max_pose_step = 0.0f;
		int max_pose_bone = -1;
		if (m_BoneModelPositions.size() == world_transforms.size()) {
			for (size_t i = 0; i < world_transforms.size(); ++i) {
				const float step = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(
					world_transforms[i].r[3], DirectX::XMLoadFloat3(&m_BoneModelPositions[i]))));
				if (step > max_pose_step) { max_pose_step = step; max_pose_bone = static_cast<int>(i); }
			}
		}
		TraceFacingUpload(this, "pose_complete", m_Dx12, FrameSlot, m_WorldMatrix,
			m_pMappedTransformCB[FrameSlot]->World, m_CurrentClipIndex, m_CurrentTime, m_IsBlending,
			0.0f, max_pose_step, max_pose_angle, max_pose_bone);
	}
#endif

	// モデル座標のボーン位置を記録する.
	m_BoneModelPositions.assign(world_transforms.size(), DirectX::XMFLOAT3{});
	m_BoneModelTransforms.resize(world_transforms.size());
	for (size_t i = 0; i < world_transforms.size(); ++i)
	{
		DirectX::XMStoreFloat3(&m_BoneModelPositions[i], world_transforms[i].r[3]);
		DirectX::XMStoreFloat4x4(&m_BoneModelTransforms[i], world_transforms[i]);
	}
}

void MmdlActor::Draw()
{
	DrawInternal(false);
}

void MmdlActor::DrawAfterimages()
{
	if (!m_IsAfterimagePrepared || m_Renderer.IsShadowPassActive()) { return; }
	DrawInternal(true);
}

void MmdlActor::DrawInternal(bool AfterimagesOnly)
{
	if (!AfterimagesOnly && m_Opacity <= 0.0f) { return; }
	auto command_list = m_Dx12.GetCommandList();
	const UINT descriptor_size = m_CbvSrvUavDescriptorSize;

	command_list->IASetVertexBuffers(0, 1, &m_VertexBufferView);
	command_list->IASetIndexBuffer(&m_IndexBufferView);
	command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	ID3D12DescriptorHeap* pp_heaps[] = { m_cpCbvSrvUavHeap.Get() };
	command_list->SetDescriptorHeaps(_countof(pp_heaps), pp_heaps);

	// Update()/SetWorldMatrix()が書いたスロットと同じもの(Present()を挟まないので一致する).
	const UINT frame_slot = m_Dx12.GetCurrentBackBufferIndex() % FRAME_BUFFER_COUNT;
	const UINT scene_slot = frame_slot + (m_Dx12.IsDrawingEditorPass() ? FRAME_BUFFER_COUNT : 0);
	if (!AfterimagesOnly && m_pMappedTransformCB[frame_slot]) {
		m_pMappedTransformCB[frame_slot]->Padding.x = m_Opacity < 1.0f ? -m_Opacity : 0.0f;
	}
	D3D12_GPU_DESCRIPTOR_HANDLE scene_cbv_handle = m_cpCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
	scene_cbv_handle.ptr += static_cast<UINT64>(scene_slot) * descriptor_size;
	command_list->SetGraphicsRootDescriptorTable(RP_SCENE_CBV, scene_cbv_handle);

	D3D12_GPU_DESCRIPTOR_HANDLE transform_cbv_handle = m_cpCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
	transform_cbv_handle.ptr += static_cast<UINT64>(SCENE_DESCRIPTOR_COUNT + frame_slot) * descriptor_size; // Scene CBV分 + フレームスロット分.
	command_list->SetGraphicsRootDescriptorTable(RP_TRANSFORM_CBV, transform_cbv_handle);

	// 材質テーブルの後ろに、フレームごとのボーンSRVと共通のシャドウSRVが並ぶ.
	D3D12_GPU_DESCRIPTOR_HANDLE material_base = m_cpCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
	material_base.ptr += static_cast<UINT64>(SCENE_DESCRIPTOR_COUNT + FRAME_BUFFER_COUNT) * descriptor_size;
	D3D12_GPU_DESCRIPTOR_HANDLE bone_base = material_base;
	bone_base.ptr += static_cast<UINT64>(m_ModelData.Materials.size()) * MATERIAL_DESCRIPTOR_COUNT * descriptor_size;
	D3D12_GPU_DESCRIPTOR_HANDLE bone_srv_handle = bone_base;
	bone_srv_handle.ptr += static_cast<UINT64>(frame_slot) * descriptor_size;
	command_list->SetGraphicsRootDescriptorTable(RP_BONE_SRV, bone_srv_handle);

	D3D12_GPU_DESCRIPTOR_HANDLE shadow_srv_handle = bone_base;
	shadow_srv_handle.ptr += static_cast<UINT64>(FRAME_BUFFER_COUNT) * descriptor_size;
	command_list->SetGraphicsRootDescriptorTable(RP_SHADOW_SRV, shadow_srv_handle);

	auto draw_materials = [&]() {
		unsigned int index_offset = 0;
		for (size_t i = 0; i < m_ModelData.Materials.size(); ++i)
		{
			const unsigned int num_face_indices = m_ModelData.Materials[i].NumFaceCount;

			D3D12_GPU_DESCRIPTOR_HANDLE material_table_handle = material_base;
			material_table_handle.ptr += static_cast<UINT64>(i) * MATERIAL_DESCRIPTOR_COUNT * descriptor_size;
			command_list->SetGraphicsRootDescriptorTable(RP_MATERIAL_TABLE_CBV_SRV, material_table_handle);

			command_list->DrawIndexedInstanced(num_face_indices, 1, index_offset, 0, 0);
			index_offset += num_face_indices;
		}
	};

	const UINT afterimage_count = m_IsFinisherAfterimage ? AFTERIMAGE_COUNT : JUST_DODGE_AFTERIMAGE_COUNT;
	if (!AfterimagesOnly) {
		if (m_IsAfterimagePrepared && !m_Renderer.IsShadowPassActive() && m_IsAfterimagePending && !m_Dx12.IsDrawingEditorPass()) {
			m_IsAfterimagePending = false;
			AfterimageCell& cell = m_Afterimages[m_AfterimageNextCell];
			cell.World = m_WorldMatrix;
			std::copy(m_AfterimageCurrentPalette.begin(), m_AfterimageCurrentPalette.end(), cell.Palette.begin());
			cell.Remaining = m_IsFinisherAfterimage ? 0.6f : std::max(0.0f, 0.4f - m_AfterimageUpdateDelta);
			cell.Serial = ++m_AfterimageSerial;
			m_AfterimageNextCell = (m_AfterimageNextCell + 1) % afterimage_count;
		}
		const bool transparent = m_Opacity < 1.0f && !m_Renderer.IsShadowPassActive();
		if (transparent) { command_list->SetPipelineState(m_Renderer.GetTransparentPipelineState()); }
		draw_materials();
		if (transparent) { command_list->SetPipelineState(m_Renderer.GetPipelineState()); }
		return;
	}

	if (m_IsAfterimagePrepared && !m_Renderer.IsShadowPassActive()) {
		bool drew_afterimages = false;
		// 次に上書きするcellから巡ると、古い姿勢から順に描ける.
		for (UINT i = 0; i < afterimage_count; ++i) {
			const UINT g = (m_AfterimageNextCell + i) % afterimage_count;
			AfterimageCell& cell = m_Afterimages[g];
			const float alpha = m_IsFinisherAfterimage ? 0.4f * (cell.Remaining / 0.6f) : 0.51f * (cell.Remaining / 0.4f);
			if (alpha <= 0.0f) { continue; }
			// BeginDrawで待機した現フレームだけを書き換える.
			std::copy(cell.Palette.begin(), cell.Palette.end(), cell.MappedBones[frame_slot]);
			cell.MappedTransform[frame_slot]->World = cell.World;
			cell.MappedTransform[frame_slot]->Padding = { -alpha, 0.0f, 0.0f };
			D3D12_GPU_DESCRIPTOR_HANDLE ghost_transform = m_cpCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
			ghost_transform.ptr += static_cast<UINT64>(m_AfterimageDescriptorBase +
				(g * FRAME_BUFFER_COUNT + frame_slot) * AFTERIMAGE_DESCRIPTOR_COUNT) * descriptor_size;
			D3D12_GPU_DESCRIPTOR_HANDLE ghost_bone = ghost_transform;
			ghost_bone.ptr += descriptor_size;
			command_list->SetPipelineState(m_Renderer.GetTransparentPipelineState());
			command_list->SetGraphicsRootDescriptorTable(RP_TRANSFORM_CBV, ghost_transform);
			command_list->SetGraphicsRootDescriptorTable(RP_BONE_SRV, ghost_bone);
			draw_materials();
			drew_afterimages = true;
		}
		if (drew_afterimages) {
			command_list->SetPipelineState(m_Renderer.GetPipelineState());
			command_list->SetGraphicsRootDescriptorTable(RP_TRANSFORM_CBV, transform_cbv_handle);
			command_list->SetGraphicsRootDescriptorTable(RP_BONE_SRV, bone_srv_handle);
		}
	}
}

// 読み込み済みモデルから再生と描画の初期状態を作る.
void MmdlActor::InitializeLoadedResource()
{
#if _DEBUG
	char cpu_copy_path[1024]{};
	const DWORD cpu_copy_len = GetEnvironmentVariableA("SENZAN_CPU_COPY_TRACE", cpu_copy_path, sizeof(cpu_copy_path));
	const bool cpu_copy_on = (cpu_copy_len != 0 && cpu_copy_len < sizeof(cpu_copy_path) && cpu_copy_path[0] != '\0');
	if (cpu_copy_len >= sizeof(cpu_copy_path))
	{
		if (DebugLog* p_log = ServiceLocator::Get<DebugLog>()) { p_log->LogWarning(std::string("SENZAN_CPU_COPY_TRACEが長すぎる.")); }
	}
	std::chrono::steady_clock::time_point cpu_t0{};
	std::chrono::steady_clock::time_point cpu_t1{};
	std::chrono::steady_clock::time_point cpu_t2{};
	std::chrono::steady_clock::time_point cpu_t3{};
#endif
	{
		Profiler::TraceScope trace(Profiler::eTraceStage::AttachCpuCopy);
#if _DEBUG
		if (cpu_copy_on) { cpu_t0 = std::chrono::steady_clock::now(); }
#endif
		m_ModelData = m_spResource->GetModelData();
#if _DEBUG
		if (cpu_copy_on) { cpu_t1 = std::chrono::steady_clock::now(); }
#endif
		if (&m_Skeleton == &m_OwnedSkeleton) { m_OwnedSkeleton = m_spResource->GetSkeleton(); }
#if _DEBUG
		if (cpu_copy_on) { cpu_t2 = std::chrono::steady_clock::now(); }
#endif
		m_LocalHeight = m_spResource->GetLocalHeight();
		m_SkinSubmeshRoles = m_spResource->GetSubmeshRoles();
		m_FrontCompositeOpacity = m_spResource->GetFrontCompositeOpacity();
		m_FrontCompositeMaxDistance = m_spResource->GetFrontCompositeMaxDistance();
#if _DEBUG
		if (cpu_copy_on) { cpu_t3 = std::chrono::steady_clock::now(); }
#endif
	}
#if _DEBUG
	if (cpu_copy_on)
	{
		const double cpu_model_ms = std::chrono::duration<double, std::milli>(cpu_t1 - cpu_t0).count();
		const double cpu_skeleton_ms = std::chrono::duration<double, std::milli>(cpu_t2 - cpu_t1).count();
		const double cpu_metadata_ms = std::chrono::duration<double, std::milli>(cpu_t3 - cpu_t2).count();
		AppendCpuCopyTrace(cpu_copy_path, cpu_model_ms, cpu_skeleton_ms, cpu_metadata_ms, m_ModelData, m_Skeleton);
	}
#endif
	{
		Profiler::TraceScope trace(Profiler::eTraceStage::AttachMotionInit);
		InitializeMotionMatching();
	}
	{
		Profiler::TraceScope trace(Profiler::eTraceStage::AttachResources);
		CreateResources();
	}
}

void MmdlActor::CreateResources()
{
	static_assert(FRAME_BUFFER_COUNT == DirectX12::FrameBufferCount);

#if _DEBUG
	char resource_attach_path[1024]{};
	DWORD resource_attach_len = GetEnvironmentVariableA("SENZAN_RESOURCE_ATTACH_TRACE", resource_attach_path, sizeof(resource_attach_path));
	const bool resource_attach_enabled = (resource_attach_len > 0 && resource_attach_len < sizeof(resource_attach_path) && resource_attach_path[0] != '\0');
	const bool resource_attach_shared = resource_attach_enabled && static_cast<bool>(m_spResource->GetVertexBuffer());
	std::chrono::steady_clock::time_point resource_attach_begin{};
	std::chrono::steady_clock::time_point resource_attach_geometry_end{};
	std::chrono::steady_clock::time_point resource_attach_frame_end{};
	std::chrono::steady_clock::time_point resource_attach_descriptor_end{};
	std::chrono::steady_clock::time_point resource_attach_material_setup_end{};
	std::chrono::steady_clock::time_point resource_attach_material_loop_end{};
	double resource_attach_texture_ms = 0.0;
	unsigned int resource_attach_texture_calls = 0;
	if (resource_attach_enabled) { resource_attach_begin = std::chrono::steady_clock::now(); }
#endif
	D3D12_HEAP_PROPERTIES upload_heap_properties = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);

	// ===== 頂点バッファ =====
	if (m_spResource->GetVertexBuffer())
	{
		m_cpVertexBuffer = m_spResource->GetVertexBuffer();
	}
	else
	{
		D3D12_RESOURCE_DESC vertex_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(m_ModelData.Vertices.size() * Model::GPU_VERTEX_SIZE);
		MyAssert::IsFailed(_T("MmdlActor: 頂点バッファの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &vertex_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_cpVertexBuffer.ReleaseAndGetAddressOf()));

		Model::Vertex* p_mapped_vertex = nullptr;
		MyAssert::IsFailed(_T("MmdlActor: 頂点バッファをマップ"), &ID3D12Resource::Map, m_cpVertexBuffer.Get(),
			0, nullptr, (void**)&p_mapped_vertex);
		std::copy(m_ModelData.Vertices.begin(), m_ModelData.Vertices.end(), p_mapped_vertex);
		m_cpVertexBuffer->Unmap(0, nullptr);
	}

	m_VertexBufferView.BufferLocation = m_cpVertexBuffer->GetGPUVirtualAddress();
	m_VertexBufferView.SizeInBytes    = static_cast<UINT>(m_ModelData.Vertices.size()) * Model::GPU_VERTEX_SIZE;
	m_VertexBufferView.StrideInBytes  = Model::GPU_VERTEX_SIZE;

	// ===== インデックスバッファ =====
	if (m_spResource->GetIndexBuffer())
	{
		m_cpIndexBuffer = m_spResource->GetIndexBuffer();
	}
	else
	{
		D3D12_RESOURCE_DESC index_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(static_cast<UINT64>(m_ModelData.Indices.size()) * Model::GPU_INDEX_SIZE);
		MyAssert::IsFailed(_T("MmdlActor: インデックスバッファの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &index_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_cpIndexBuffer.ReleaseAndGetAddressOf()));

		uint32_t* p_mapped_index = nullptr;
		MyAssert::IsFailed(_T("MmdlActor: インデックスバッファをマップ"), &ID3D12Resource::Map, m_cpIndexBuffer.Get(),
			0, nullptr, (void**)&p_mapped_index);
		std::copy(m_ModelData.Indices.begin(), m_ModelData.Indices.end(), p_mapped_index);
		m_cpIndexBuffer->Unmap(0, nullptr);
	}

	m_IndexBufferView.BufferLocation = m_cpIndexBuffer->GetGPUVirtualAddress();
	m_IndexBufferView.Format         = DXGI_FORMAT_R32_UINT;
	m_IndexBufferView.SizeInBytes    = static_cast<UINT>(m_ModelData.Indices.size()) * Model::GPU_INDEX_SIZE;
#if _DEBUG
	if (resource_attach_enabled) { resource_attach_geometry_end = std::chrono::steady_clock::now(); }
#endif

	// ===== Transform Constant Buffer (b1). CPUがUpdate()中に直接上書きし、GPUはDraw()で
	// 即参照する常時マップ済みバッファのため、FRAME_BUFFER_COUNT 本作ってフレームごとに
	// 書き分ける(CPU/GPUのパイプライニング競合を避けるため. ヘッダのコメント参照) =====
	const UINT transform_cbv_size_aligned = (sizeof(PMX::TransformConstantBuffer) + 255) & ~255;
	D3D12_RESOURCE_DESC transform_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(transform_cbv_size_aligned);
	for (UINT i = 0; i < FRAME_BUFFER_COUNT; ++i)
	{
		MyAssert::IsFailed(_T("MmdlActor: Transform Constant Bufferの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &transform_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_cpTransformConstantBuffers[i].ReleaseAndGetAddressOf()));
		MyAssert::IsFailed(_T("MmdlActor: Transform Constant Bufferをマップ"), &ID3D12Resource::Map, m_cpTransformConstantBuffers[i].Get(),
			0, nullptr, (void**)&m_pMappedTransformCB[i]);
	}

	// ボーン行列バッファはSkinSlot単位(SkinWeights.matrixOffsetは(メッシュ,ボーン)の組ごとに
	// 異なりうるため、ボーン数ではなくSkinSlot数で確保する. 詳細はMMdlSkeletonData.h参照).
	const UINT bone_count = static_cast<UINT>(std::max<size_t>(m_Skeleton.SkinSlots.size(), 1));
	for (UINT i = 0; i < FRAME_BUFFER_COUNT; ++i)
	{
		m_pMappedTransformCB[i]->World     = DirectX::XMMatrixIdentity();
		m_pMappedTransformCB[i]->BoneCount = bone_count;
		m_pMappedTransformCB[i]->Padding = {};
	}

	// ===== Bone StructuredBuffer (t3、実SkinSlot数ぶん. スキニングされないファイルでも
	// ダミーの単位行列1要素を確保しておく(ルートシグネチャ上、有効なSRVが必要なため)).
	// Transform CBと同じ理由でFRAME_BUFFER_COUNT 本作る =====
	D3D12_RESOURCE_DESC bone_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(static_cast<UINT64>(bone_count) * sizeof(DirectX::XMMATRIX));
	for (UINT i = 0; i < FRAME_BUFFER_COUNT; ++i)
	{
		MyAssert::IsFailed(_T("MmdlActor: Bone StructuredBufferの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &bone_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_cpBoneTransformBuffers[i].ReleaseAndGetAddressOf()));
		MyAssert::IsFailed(_T("MmdlActor: Bone StructuredBufferをマップ"), &ID3D12Resource::Map, m_cpBoneTransformBuffers[i].Get(),
			0, nullptr, (void**)&m_pMappedBoneTransforms[i]);

		if (m_Skeleton.SkinSlots.empty())
		{
			m_pMappedBoneTransforms[i][0] = DirectX::XMMatrixIdentity();
		}
		else
		{
			UpdateBoneMatrices(i); // バインドポーズ(未再生状態)を全フレームスロットへ初期値として書き込む.
		}
	}
#if _DEBUG
	if (resource_attach_enabled) { resource_attach_frame_end = std::chrono::steady_clock::now(); }
#endif

	// ===== CBV/SRV/UAV ディスクリプタヒープ =====
	UINT total_descriptors = 0;
	total_descriptors += SCENE_DESCRIPTOR_COUNT; // RP_SCENE_CBV (b0). フレーム・描画パスごとに分ける.
	total_descriptors += FRAME_BUFFER_COUNT; // RP_TRANSFORM_CBV (b1). フレームごとに実体を分けるため複数持つ.
	total_descriptors += MATERIAL_DESCRIPTOR_COUNT * static_cast<UINT>(m_ModelData.Materials.size());
	total_descriptors += FRAME_BUFFER_COUNT; // RP_BONE_SRV (t3). 同上.
	total_descriptors += 1; // RP_SHADOW_SRV (ピクセルシェーダーt3. MmdlRenderer共有のシャドウマップ).
	m_AfterimageDescriptorBase = total_descriptors;
	total_descriptors += AFTERIMAGE_COUNT * FRAME_BUFFER_COUNT * AFTERIMAGE_DESCRIPTOR_COUNT;

	D3D12_DESCRIPTOR_HEAP_DESC heap_desc = {};
	heap_desc.NumDescriptors = total_descriptors;
	heap_desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	heap_desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	heap_desc.NodeMask       = 0;
	MyAssert::IsFailed(_T("MmdlActor: CBV/SRV/UAV ディスクリプタヒープの作成"), &ID3D12Device::CreateDescriptorHeap, m_Dx12.GetDevice(),
		&heap_desc, IID_PPV_ARGS(m_cpCbvSrvUavHeap.ReleaseAndGetAddressOf()));

	m_CbvSrvUavDescriptorSize = m_Dx12.GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	D3D12_CPU_DESCRIPTOR_HANDLE current_cpu_handle = m_cpCbvSrvUavHeap->GetCPUDescriptorHandleForHeapStart();

	// Scene CBVはGPUが使い終えるまで書き換えない.
	for (UINT pass = 0; pass < 2; ++pass)
	{
		for (UINT frame = 0; frame < FRAME_BUFFER_COUNT; ++frame)
		{
			if (ID3D12Resource* p_scene_cb = m_Dx12.GetSceneConstantBufferForFrame(frame, pass != 0)) {
				D3D12_CONSTANT_BUFFER_VIEW_DESC scene_cbv_desc = {};
				scene_cbv_desc.BufferLocation = p_scene_cb->GetGPUVirtualAddress();
				scene_cbv_desc.SizeInBytes = static_cast<UINT>(p_scene_cb->GetDesc().Width);
				m_Dx12.GetDevice()->CreateConstantBufferView(&scene_cbv_desc, current_cpu_handle);
			}
			current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
		}
	}

	// --- RP_TRANSFORM_CBV (b1). FRAME_BUFFER_COUNT 本分並べて作る(Draw()側でフレームIndex分だけ
	// オフセットして選ぶ. 詳細はヘッダのコメント参照) ---
	for (UINT i = 0; i < FRAME_BUFFER_COUNT; ++i)
	{
		D3D12_CONSTANT_BUFFER_VIEW_DESC transform_cbv_desc = {};
		transform_cbv_desc.BufferLocation = m_cpTransformConstantBuffers[i]->GetGPUVirtualAddress();
		transform_cbv_desc.SizeInBytes    = transform_cbv_size_aligned;
		m_Dx12.GetDevice()->CreateConstantBufferView(&transform_cbv_desc, current_cpu_handle);
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
	}
#if _DEBUG
	if (resource_attach_enabled) { resource_attach_descriptor_end = std::chrono::steady_clock::now(); }
#endif

	// --- マテリアルごとの (CBV + BaseTex SRV + ToonTex SRV + SphTex SRV) ---
	const int material_buffer_size_aligned = (Model::GPU_MATERIAL_SIZE + 255) & ~255;
	const UINT material_upload_buffer_size = static_cast<UINT>(static_cast<UINT64>(m_ModelData.Materials.size()) * material_buffer_size_aligned);

	MyComPtr<ID3D12Resource> p_material_upload_buffer = m_spResource->GetMaterialBuffer();
	D3D12_RESOURCE_DESC material_upload_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(material_upload_buffer_size);
	if (!p_material_upload_buffer)
	{
		MyAssert::IsFailed(_T("MmdlActor: マテリアルアップロードバッファの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &material_upload_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(p_material_upload_buffer.ReleaseAndGetAddressOf()));
	}

	char* p_mapped_material_upload = nullptr;
	if (!m_spResource->GetMaterialBuffer())
	{
		MyAssert::IsFailed(_T("MmdlActor: マテリアルアップロードバッファをマップ"), &ID3D12Resource::Map, p_material_upload_buffer.Get(),
			0, nullptr, (void**)&p_mapped_material_upload);
	}

	m_TextureResources = m_spResource->GetBaseTextureResources();
	m_ToonResources = m_spResource->GetToonTextureResources();
	m_SphereResources = m_spResource->GetSphereTextureResources();
	if (m_TextureResources.empty()) { m_TextureResources.resize(m_ModelData.Materials.size()); }
	if (m_ToonResources.empty()) { m_ToonResources.resize(m_ModelData.Materials.size()); }
	if (m_SphereResources.empty()) { m_SphereResources.resize(m_ModelData.Materials.size()); }
#if _DEBUG
	if (resource_attach_enabled) { resource_attach_material_setup_end = std::chrono::steady_clock::now(); }
#endif

	for (size_t i = 0; i < m_ModelData.Materials.size(); ++i)
	{
		const Model::Material& material = m_ModelData.Materials[i];

		Model::MaterialForHLSL gpu_material{};
		gpu_material.Diffuse       = material.Diffuse;
		gpu_material.Specular      = material.Specular;
		gpu_material.SpecularPower = material.SpecularPower;
		gpu_material.Ambient       = material.Ambient;
		gpu_material.UseSphereMap  = material.Textures.UseSphereMap ? 1.0f : 0.0f;
		gpu_material.UseToonMap    = material.Textures.UseToonMap ? 1.0f : 0.0f;
		if (p_mapped_material_upload)
		{
			Model::WriteMaterialBuffer(p_mapped_material_upload + i * material_buffer_size_aligned, gpu_material);
		}

		if (!m_TextureResources[i])
		{
#if _DEBUG
			std::chrono::steady_clock::time_point resource_attach_tex_begin{};
			if (resource_attach_enabled) { resource_attach_tex_begin = std::chrono::steady_clock::now(); }
#endif
			m_TextureResources[i] = LoadTexture(material.Textures.BaseTexture.string());
#if _DEBUG
			if (resource_attach_enabled)
			{
				resource_attach_texture_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - resource_attach_tex_begin).count();
				++resource_attach_texture_calls;
			}
#endif
		}
		if (!m_ToonResources[i])
		{
			if (material.Textures.ToonTexture.empty())
			{
				m_ToonResources[i] = m_Renderer.GetWhiteTex();
			}
			else
			{
#if _DEBUG
				std::chrono::steady_clock::time_point resource_attach_tex_begin{};
				if (resource_attach_enabled) { resource_attach_tex_begin = std::chrono::steady_clock::now(); }
#endif
				m_ToonResources[i] = LoadTexture(material.Textures.ToonTexture.string());
#if _DEBUG
				if (resource_attach_enabled)
				{
					resource_attach_texture_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - resource_attach_tex_begin).count();
					++resource_attach_texture_calls;
				}
#endif
			}
		}
		if (!m_SphereResources[i])
		{
			if (material.Textures.SphereTexture.empty())
			{
				m_SphereResources[i] = m_Renderer.GetWhiteTex();
			}
			else
			{
#if _DEBUG
				std::chrono::steady_clock::time_point resource_attach_tex_begin{};
				if (resource_attach_enabled) { resource_attach_tex_begin = std::chrono::steady_clock::now(); }
#endif
				m_SphereResources[i] = LoadTexture(material.Textures.SphereTexture.string());
#if _DEBUG
				if (resource_attach_enabled)
				{
					resource_attach_texture_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - resource_attach_tex_begin).count();
					++resource_attach_texture_calls;
				}
#endif
			}
		}

		// --- マテリアルCBV (b2) ---
		D3D12_CONSTANT_BUFFER_VIEW_DESC material_cbv_desc = {};
		material_cbv_desc.BufferLocation = p_material_upload_buffer->GetGPUVirtualAddress() + static_cast<UINT64>(i) * material_buffer_size_aligned;
		material_cbv_desc.SizeInBytes    = material_buffer_size_aligned;
		m_Dx12.GetDevice()->CreateConstantBufferView(&material_cbv_desc, current_cpu_handle);
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;

		D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
		srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srv_desc.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
		srv_desc.Texture2D.MipLevels     = 1;

		// --- ベーステクスチャSRV (t0) ---
		if (ID3D12Resource* p_base_tex = m_TextureResources[i].Get())
		{
			srv_desc.Format               = p_base_tex->GetDesc().Format;
			srv_desc.Texture2D.MipLevels  = p_base_tex->GetDesc().MipLevels;
			m_Dx12.GetDevice()->CreateShaderResourceView(p_base_tex, &srv_desc, current_cpu_handle);
		}
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;

		// --- トゥーンテクスチャSRV (t1) ---
		if (ID3D12Resource* p_toon_tex = m_ToonResources[i].Get())
		{
			srv_desc.Format               = p_toon_tex->GetDesc().Format;
			srv_desc.Texture2D.MipLevels  = p_toon_tex->GetDesc().MipLevels;
			m_Dx12.GetDevice()->CreateShaderResourceView(p_toon_tex, &srv_desc, current_cpu_handle);
		}
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;

		// --- スフィアテクスチャSRV (t2) ---
		if (ID3D12Resource* p_sph_tex = m_SphereResources[i].Get())
		{
			srv_desc.Format               = p_sph_tex->GetDesc().Format;
			srv_desc.Texture2D.MipLevels  = p_sph_tex->GetDesc().MipLevels;
			m_Dx12.GetDevice()->CreateShaderResourceView(p_sph_tex, &srv_desc, current_cpu_handle);
		}
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
	}
#if _DEBUG
	if (resource_attach_enabled) { resource_attach_material_loop_end = std::chrono::steady_clock::now(); }
#endif
	if (p_mapped_material_upload) { p_material_upload_buffer->Unmap(0, nullptr); }

	// --- RP_BONE_SRV (t3). FRAME_BUFFER_COUNT 本分並べて作る(TransformCBVと同じ理由) ---
	for (UINT i = 0; i < FRAME_BUFFER_COUNT; ++i)
	{
		D3D12_SHADER_RESOURCE_VIEW_DESC bone_srv_desc = {};
		bone_srv_desc.Shader4ComponentMapping   = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		bone_srv_desc.Format                    = DXGI_FORMAT_UNKNOWN;
		bone_srv_desc.ViewDimension              = D3D12_SRV_DIMENSION_BUFFER;
		bone_srv_desc.Buffer.FirstElement        = 0;
		bone_srv_desc.Buffer.NumElements         = bone_count;
		bone_srv_desc.Buffer.StructureByteStride = sizeof(DirectX::XMMATRIX);
		bone_srv_desc.Buffer.Flags               = D3D12_BUFFER_SRV_FLAG_NONE;
		m_Dx12.GetDevice()->CreateShaderResourceView(m_cpBoneTransformBuffers[i].Get(), &bone_srv_desc, current_cpu_handle);
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
	}

	// --- RP_SHADOW_SRV (ピクセルシェーダーt3. MmdlRenderer共有のシャドウ深度バッファを参照するだけ) ---
	if (ID3D12Resource* p_shadow_map = m_Renderer.GetShadowMapResource())
	{
		D3D12_SHADER_RESOURCE_VIEW_DESC shadow_srv_desc = {};
		shadow_srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		shadow_srv_desc.Format                  = DXGI_FORMAT_R32_FLOAT; // 深度リソース(D32_FLOAT)をSRVとして読む際の形式.
		shadow_srv_desc.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
		shadow_srv_desc.Texture2D.MipLevels     = 1;
		m_Dx12.GetDevice()->CreateShaderResourceView(p_shadow_map, &shadow_srv_desc, current_cpu_handle);
	}

	// 静的な頂点・インデックス・ベーステクスチャはResourceが所有し、同じResourceを
	// 渡された次のActorでは再生成せず参照カウントだけを共有する.
	if (!m_spResource->GetVertexBuffer())
	{
		m_spResource->StoreGpuResources(std::move(m_cpVertexBuffer), std::move(m_cpIndexBuffer),
			std::move(p_material_upload_buffer), std::move(m_TextureResources), std::move(m_ToonResources),
			std::move(m_SphereResources));
		m_cpVertexBuffer = m_spResource->GetVertexBuffer();
		m_cpIndexBuffer = m_spResource->GetIndexBuffer();
		m_TextureResources = m_spResource->GetBaseTextureResources();
		m_ToonResources = m_spResource->GetToonTextureResources();
		m_SphereResources = m_spResource->GetSphereTextureResources();
	}
#if _DEBUG
	if (resource_attach_enabled)
	{
		const std::chrono::steady_clock::time_point resource_attach_end = std::chrono::steady_clock::now();
		auto to_attach_ms = [](const std::chrono::steady_clock::time_point& Begin, const std::chrono::steady_clock::time_point& End) -> double
		{
			double v = std::chrono::duration<double, std::milli>(End - Begin).count();
			if (!(v >= 0.0) || !std::isfinite(v)) { v = 0.0; }
			return v;
		};
		double resource_attach_texture_clamped = resource_attach_texture_ms;
		if (!(resource_attach_texture_clamped >= 0.0) || !std::isfinite(resource_attach_texture_clamped)) { resource_attach_texture_clamped = 0.0; }
		AppendResourceAttachTrace(resource_attach_path,
			to_attach_ms(resource_attach_begin, resource_attach_end),
			to_attach_ms(resource_attach_begin, resource_attach_geometry_end),
			to_attach_ms(resource_attach_geometry_end, resource_attach_frame_end),
			to_attach_ms(resource_attach_frame_end, resource_attach_descriptor_end),
			to_attach_ms(resource_attach_descriptor_end, resource_attach_material_setup_end),
			to_attach_ms(resource_attach_material_setup_end, resource_attach_material_loop_end),
			resource_attach_texture_clamped, resource_attach_texture_calls,
			to_attach_ms(resource_attach_material_loop_end, resource_attach_end),
			m_ModelData.Vertices.size(), m_ModelData.Indices.size(), m_ModelData.Materials.size(),
			m_Skeleton.SkinSlots.size(), resource_attach_shared);
	}
#endif
	ResolveBlendFootClearance();
}

// 現在のボーンからモデルへの変換を参照する.
const DirectX::XMFLOAT4X4* MmdlActor::FindBoneModelTransform(std::string_view BoneName) const noexcept
{
	if (m_BoneModelTransforms.size() != m_Skeleton.Bones.size()) { return nullptr; }
	for (std::size_t i{ 0 }; i < m_Skeleton.Bones.size(); ++i)
	{
		if (m_Skeleton.Bones[i].Name == BoneName) { return &m_BoneModelTransforms[i]; }
	}
	return nullptr;
}


// 姿勢の向きを保ったまま、刀身の指定点を候補位置まで運べるか.
bool MmdlActor::CanAimSwordAt(const std::string& Hand, const DirectX::XMFLOAT3& BladePoint,
	const DirectX::XMFLOAT3& Contact, float MaxTravel) const noexcept
{
	const int wrist{ m_Skeleton.FindBoneIndex(Hand) };
	if (wrist < 0 || m_BoneModelTransforms.size() != m_Skeleton.Bones.size()) { return false; }
	const int elbow{ m_Skeleton.Bones[wrist].ParentIndex };
	const int upper{ elbow >= 0 ? m_Skeleton.Bones[elbow].ParentIndex : -1 };
	if (upper < 0) { return false; }
	const auto hand{ DirectX::XMLoadFloat4x4(&m_BoneModelTransforms[wrist]) };
	const auto current{ DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&BladePoint), hand) };
	const auto target{ DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&Contact),
		DirectX::XMMatrixInverse(nullptr, m_WorldMatrix)) };
	const auto change{ DirectX::XMVectorSubtract(target, current) };
	const auto goal{ DirectX::XMVectorAdd(hand.r[3], change) };
	const auto shoulder_pos{ DirectX::XMLoadFloat4x4(&m_BoneModelTransforms[upper]).r[3] };
	const auto elbow_pos{ DirectX::XMLoadFloat4x4(&m_BoneModelTransforms[elbow]).r[3] };
	const float a{ SwordArmPose::Length(DirectX::XMVectorSubtract(elbow_pos, shoulder_pos)) };
	const float b{ SwordArmPose::Length(DirectX::XMVectorSubtract(hand.r[3], elbow_pos)) };
	const float reach{ SwordArmPose::Length(DirectX::XMVectorSubtract(goal, shoulder_pos)) };
	const float travel{ SwordArmPose::Length(DirectX::XMVector3TransformNormal(change, m_WorldMatrix)) };
	constexpr float EXTENSION_MARGIN{ 0.005f };
	return travel <= MaxTravel && reach > std::abs(a - b) + EXTENSION_MARGIN && reach < a + b - EXTENSION_MARGIN;
}

// クリップを進めず、今描くフレームの腕と刀身だけを更新する.
void MmdlActor::AimSwordAt(const std::string& Hand, const DirectX::XMFLOAT3& BladePoint,
	const DirectX::XMFLOAT3& Contact, float YawRadians, const SwordRecoil* pRecoil)
{
	struct Request final
	{
		const std::string& Hand;
		const DirectX::XMFLOAT3& LocalPoint;
		DirectX::XMVECTOR Target;
		float Yaw;
		const SwordRecoil* pRecoil;
		DirectX::XMVECTOR TiltAxis;
		float TiltRadians;
	};
	const auto inverse_world{ DirectX::XMMatrixInverse(nullptr, m_WorldMatrix) };
	const auto tilt{ pRecoil ? DirectX::XMLoadFloat3(&pRecoil->TorsoTilt) : DirectX::XMVectorZero() };
	Request request{ Hand, BladePoint, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&Contact), inverse_world),
		YawRadians, pRecoil, DirectX::XMVector3TransformNormal(tilt, inverse_world), SwordArmPose::Length(tilt) };
	const auto solve = [](void* pContext, const XSkeleton::SkeletalData& Skeleton,
		std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds) {
		const auto& data{ *static_cast<const Request*>(pContext) };
		const SwordArmPose::Pose pose{ Skeleton, Locals, Worlds };
		const auto arm{ SwordArmPose::FindArm(pose, data.Hand) };
		if (!arm.IsValid()) { return; }
		const auto grip{ Worlds[arm.Wrist] };
		auto target{ grip * DirectX::XMMatrixRotationY(data.Yaw) };
		if (const auto* p_recoil = data.pRecoil)
		{
			const auto blade{ DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&p_recoil->Tip),
				DirectX::XMLoadFloat3(&data.LocalPoint)) };
			const auto axis{ DirectX::XMVector3Cross(DirectX::XMVector3TransformNormal(blade, target),
				DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)) };
			if (SwordArmPose::Length(axis) > SwordArmPose::BONE_EPSILON) {
				target *= DirectX::XMMatrixRotationAxis(axis, p_recoil->LiftRadians);
			}
		}
		const auto point{ DirectX::XMVector3TransformNormal(DirectX::XMLoadFloat3(&data.LocalPoint), target) };
		target.r[3] = DirectX::XMVectorSetW(DirectX::XMVectorSubtract(data.Target, point), 1.0f);
		if (const auto* p_recoil = data.pRecoil)
		{
			// 上体で衝撃を受け、腕が伸び切るときは傾きを抑えて接点を優先する.
			const int shoulder{ pose.Parent(arm.Upper) };
			const int torso{ p_recoil->pTorsoBone ? Skeleton.FindBoneIndex(*p_recoil->pTorsoBone) :
				(shoulder >= 0 ? pose.Parent(shoulder) : -1) };
			if (torso >= 0)
			{
				const auto base{ Worlds[torso] };
				const auto held{ base * DirectX::XMMatrixRotationY(p_recoil->TorsoRadians) };
				if (data.TiltRadians > SwordArmPose::BONE_EPSILON)
				{
					for (const float weight : { 1.0f, 0.65f, 0.3f })
					{
						auto chest{ held * DirectX::XMMatrixRotationAxis(data.TiltAxis, data.TiltRadians * weight) };
						chest.r[3] = base.r[3];
						pose.SetWorld(torso, chest);
						const auto upper{ Worlds[arm.Upper].r[3] }, elbow{ Worlds[arm.Elbow].r[3] };
						const float a{ SwordArmPose::Length(DirectX::XMVectorSubtract(elbow, upper)) };
						const float b{ SwordArmPose::Length(DirectX::XMVectorSubtract(Worlds[arm.Wrist].r[3], elbow)) };
						const float distance{ SwordArmPose::Length(DirectX::XMVectorSubtract(target.r[3], upper)) };
						if (distance > std::abs(a - b) + 0.001f && distance < a + b - 0.001f)
						{
							SwordArmPose::SolveArm(pose, arm, target);
							return;
						}
					}
				}
				auto chest{ held };
				chest.r[3] = base.r[3];
				pose.SetWorld(torso, chest);
			}
		}
		SwordArmPose::SolveArm(pose, arm, target);
	};
	const UINT slot{ m_Dx12.GetCurrentBackBufferIndex() % FRAME_BUFFER_COUNT };
	UpdateBoneMatrices(slot, solve, &request);
}

// 現在時刻のクリップ姿勢を再評価する.
void MmdlActor::RefreshBonePose()
{
	UpdateBoneMatrices(m_Dx12.GetCurrentBackBufferIndex() % FRAME_BUFFER_COUNT);
}

// ボーン上の点をモデル座標へ変換する.
bool MmdlActor::TryGetBoneModelPoint(const std::string& BoneName, const DirectX::XMFLOAT3& LocalPoint, DirectX::XMFLOAT3& Out) const
{
	const DirectX::XMFLOAT4X4* cp_transform{ FindBoneModelTransform(BoneName) };
	if (!cp_transform) { return false; }
	DirectX::XMFLOAT3 point{};
	DirectX::XMStoreFloat3(&point, DirectX::XMVector3TransformCoord(
		DirectX::XMLoadFloat3(&LocalPoint), DirectX::XMLoadFloat4x4(cp_transform)));
	if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) { return false; }
	Out = point;
	return true;
}

// 両端を同じボーン姿勢でモデル座標へ変換する.
bool MmdlActor::TryGetBoneModelSegment(std::string_view BoneName, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const noexcept
{
	const DirectX::XMFLOAT4X4* cp_transform{ FindBoneModelTransform(BoneName) };
	if (!cp_transform) { return false; }
	const DirectX::XMMATRIX transform{ DirectX::XMLoadFloat4x4(cp_transform) };
	DirectX::XMFLOAT3 start{};
	DirectX::XMFLOAT3 end{};
	DirectX::XMStoreFloat3(&start, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&Start), transform));
	DirectX::XMStoreFloat3(&end, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&End), transform));
	if (!std::isfinite(start.x) || !std::isfinite(start.y) || !std::isfinite(start.z) ||
		!std::isfinite(end.x) || !std::isfinite(end.y) || !std::isfinite(end.z)) { return false; }
	OutStart = start;
	OutEnd = end;
	return true;
}

bool MmdlActor::TrySampleUnblendedBoneSegment(const std::string& ClipName, const std::string& BoneName, float Seconds,
	const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const noexcept
{
	if (!std::isfinite(Seconds) || Seconds < 0.0f || m_Skeleton.TicksPerSecond == 0) { return false; }
	const int bone_index = m_Skeleton.FindBoneIndex(BoneName);
	if (bone_index < 0) { return false; }
	for (const XSkeleton::AnimationClip& clip : m_Skeleton.Clips)
	{
		if (clip.Name != ClipName) { continue; }
		return MmdlPlayback::TrySampleUnblendedBoneSegment(m_Skeleton, clip, bone_index,
			Seconds * static_cast<float>(m_Skeleton.TicksPerSecond), Start, End, OutStart, OutEnd);
	}
	return false;
}

bool MmdlActor::TrySampleCrossFadedBoneSegment(const std::string& ClipName, const std::string& BoneName,
	float Seconds, float BlendOffsetSeconds, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const noexcept
{
	if (!std::isfinite(Seconds) || Seconds < 0.0f || !std::isfinite(BlendOffsetSeconds) || BlendOffsetSeconds < 0.0f ||
		m_Skeleton.TicksPerSecond == 0 || m_CurrentClipIndex < 0 ||
		static_cast<size_t>(m_CurrentClipIndex) >= m_Skeleton.Clips.size() || m_IsExternallyDriven ||
		m_IsMotionMatchingEnabled || m_AnimationBlendFirst >= 0 || m_AnimationBlendSecond >= 0 ||
		m_IsFootIKEnabled || m_IsFootStopActive || m_IsStopPlantActive || m_IsUnplantedStopActive ||
		ClipName == "player_run_speed8_stride_v4") { return false; }
#if _DEBUG
	if (m_IsDeadBlendingEnabled || m_IsDeadBlendingActive) { return false; }
#endif
	const XSkeleton::AnimationClip& clip = m_Skeleton.Clips[static_cast<size_t>(m_CurrentClipIndex)];
	if (clip.Name != ClipName) { return false; }
	const int bone_index = m_Skeleton.FindBoneIndex(BoneName);
	if (bone_index < 0) { return false; }
	int ancestor = bone_index;
	for (size_t depth = 0; depth < m_Skeleton.Bones.size(); ++depth)
	{
		if (m_IsBlendFootClearanceEnabled && m_IsBlendFootClearanceValid)
		{
			for (const BlendFootClearanceLeg& leg : m_BlendFootClearanceLeg)
			{
				if (ancestor == leg.Upper || ancestor == leg.Lower) { return false; }
			}
		}
		const int parent = m_Skeleton.Bones[static_cast<size_t>(ancestor)].ParentIndex;
		if (parent == XSkeleton::NoParentIndex) { break; }
		if (parent < 0 || parent >= ancestor) { return false; }
		ancestor = parent;
	}
	MmdlPlayback::LocalPoseBlend blend{};
	const bool is_blending = m_IsBlending && m_BlendSourceLocals.size() == m_Skeleton.Bones.size();
	if (is_blending)
	{
		blend.SourceLocals = m_BlendSourceLocals;
		blend.Elapsed = m_BlendElapsed + BlendOffsetSeconds;
		blend.Duration = m_BlendDuration;
		if (m_IsUpperBodyBlendMaskValid && m_UpperBodyBlendDuration >= 0.0f)
		{
			blend.UpperMask = m_UpperBodyBlendMask;
			blend.UpperDuration = m_UpperBodyBlendDuration;
		}
	}
	return MmdlPlayback::TrySampleBoneSegment(m_Skeleton, clip, bone_index,
		Seconds * static_cast<float>(m_Skeleton.TicksPerSecond), Start, End, OutStart, OutEnd, is_blending ? &blend : nullptr);
}

bool MmdlActor::TryGetBoneModelPosition(const std::string& BoneName, DirectX::XMFLOAT3& Out) const
{
	if (m_BoneModelPositions.size() != m_Skeleton.Bones.size()) { return false; }

	for (size_t i = 0; i < m_Skeleton.Bones.size(); ++i)
	{
		if (m_Skeleton.Bones[i].Name == BoneName)
		{
			Out = m_BoneModelPositions[i];
			return true;
		}
	}
	return false;
}

MyComPtr<ID3D12Resource> MmdlActor::LoadTexture(const std::string& Path)
{
	if (Path.empty()) { return m_Renderer.GetWhiteTex(); }

	const CpuTextureData* p_prepared = m_spResource->FindPreparedTexture(Path);
	MyComPtr<ID3D12Resource> texture = m_Dx12.GetTextureByPath(Path.c_str(), p_prepared);
	// 読み込み失敗(ファイル欠損等)時もnullptrのまま返さず、白テクスチャへフォールバックする.
	return texture ? texture : m_Renderer.GetWhiteTex();
}
