#pragma once

#include <string>
#include <vector>
#include <ctime>
#include <windows.h>

namespace myutils
{

	inline std::wstring C_TO_W(const std::string &str)
	{
		if (str.empty())
		{
			return std::wstring();
		}

		int size_needed = MultiByteToWideChar(CP_ACP, 0, str.c_str(), (int)str.size(), NULL, 0);
		std::wstring wstr_to(size_needed, 0);

		MultiByteToWideChar(CP_ACP, 0, str.c_str(), (int)str.size(), &wstr_to[0], size_needed);
		return wstr_to;
	}

	inline std::string W_TO_C(const std::wstring &wstr)
	{
		if (wstr.empty())
		{
			return std::string();
		}

		int size_needed = WideCharToMultiByte(CP_ACP, 0, wstr.c_str(), (int)wstr.size(), NULL, 0, NULL, NULL);
		std::string str_to(size_needed, 0);

		WideCharToMultiByte(CP_ACP, 0, wstr.c_str(), (int)wstr.size(), &str_to[0], size_needed, NULL, NULL);
		return str_to;
	}

	inline std::string UNIX_TO_String(__int64 unix_time)
	{

		char str_buffer[64];
		time_t raw_time = static_cast<time_t>(unix_time);
		tm time_info;
		if (localtime_s(&time_info, &raw_time) == 0)
		{
			strftime(str_buffer, sizeof(str_buffer), "%Y-%m-%d %H:%M:%S", &time_info);
			return std::string(str_buffer);
		}
		return "Invalid Time";
	}

#ifdef _MSC_VER

	inline void Console_Out_Put(const std::string &str)
	{
		OutputDebugStringA(str.c_str());
	}

	inline void Console_Out_Put(const std::wstring &str)
	{
		OutputDebugStringW(str.c_str());
	}
#endif
}