#pragma once

#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// Operating system services. Implemented in PlatformWindows.cpp and PlatformLinux.cpp.
namespace Platform
{
	// Must be called once before any other thread starts.
	void initialize();

	std::filesystem::path executablePath();

	// Performs an HTTP(S) GET and streams the body to the sink. The sink returns false to abort. Returns false on network errors, HTTP status other than 200 or abort.
	bool httpGet(const std::string& url, const std::function<bool(const char*, size_t)>& sink);

	// Starts a detached process. Returns false when the process cannot be created.
	bool launch(const std::filesystem::path& executable, const std::vector<std::string>& arguments, const std::filesystem::path& workingDirectory);

	// Opens a web page in the default browser.
	void openUrl(const std::string& url);

	// Opens a file with a Unicode safe path, for C libraries that take FILE pointers.
	FILE* openFile(const std::filesystem::path& path, const char* mode);

	// Encrypts a secret for the current user (DPAPI on Windows). Returns hexadecimal text.
	std::string protect(const std::string& secret);

	// Reverses protect. Returns an empty string when the data cannot be decrypted.
	std::string unprotect(const std::string& data);

	// Shows the system folder picker (zenity or kdialog on Linux). Returns a UTF-8 path, or an empty string when cancelled.
	std::string pickFolder(const std::string& title);

	// Lets a windowed program print to the console it was started from (Windows only).
	void attachConsole();
}
