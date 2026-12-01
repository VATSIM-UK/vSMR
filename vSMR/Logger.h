#pragma once
#include "stdafx.h"
#include <string>
#include <sstream>
#include <sstream>
#include <iomanip>
#include <fstream>

using namespace std;

class Logger {
public:
	static bool ENABLED;
	static string DLL_PATH;

	static void info(string message) {
		if (Logger::ENABLED && Logger::DLL_PATH.length() > 0) {
			std::ofstream file;
			file.open(Logger::DLL_PATH + "\\vsmr.log", std::ofstream::out | std::ofstream::app);
			SYSTEMTIME st;
			GetLocalTime(&st);
			char stamp[64];
			sprintf_s(stamp, "%04d-%02d-%02d %02d:%02d:%02d.%03d", st.wYear, st.wMonth,
				st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
			file << stamp << " [clock=" << clock() << "] INFO: " << message << endl;
			file.close();
		}
	}
};