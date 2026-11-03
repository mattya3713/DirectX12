#include "DebugLog.h"

#include <iostream>

// 初期化.
DebugLog::DebugLog()
	: m_Entries{}
{
}

// 情報ログを追加.
void DebugLog::LogInfo(const std::string& Message)
{
	AddEntry(LogLevel::Info, Message);
}

// 警告ログを追加.
void DebugLog::LogWarning(const std::string& Message)
{
	AddEntry(LogLevel::Warning, Message);
}

// エラーログを追加.
void DebugLog::LogError(const std::string& Message)
{
	AddEntry(LogLevel::Error, Message);
}

// ログを保持して出力.
void DebugLog::AddEntry(LogLevel Level, const std::string& Message)
{
	m_Entries.push_back({ Level, Message });
	while (m_Entries.size() > MAX_ENTRIES)
	{
		m_Entries.pop_front();
	}

	if (Level == LogLevel::Error)
	{
		std::cerr << "[ERROR] " << Message << '\n';
	}
	else if (Level == LogLevel::Warning)
	{
		std::cout << "[WARNING] " << Message << '\n';
	}
	else
	{
		std::cout << "[INFO] " << Message << '\n';
	}
}
