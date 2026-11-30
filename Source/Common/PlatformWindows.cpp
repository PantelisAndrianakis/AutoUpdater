#ifdef _WIN32

#include "Platform.h"

#include <memory>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wincrypt.h>
#include <winhttp.h>

#include "Utility.h"

static std::wstring widen(const std::string& text)
{
	if (text.empty())
	{
		return std::wstring();
	}

	const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
	std::wstring result(static_cast<size_t>(length), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
	return result;
}

static std::string narrow(const wchar_t* text)
{
	const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (length <= 1)
	{
		return std::string();
	}

	std::string result(static_cast<size_t>(length - 1), ' ');
	WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length, nullptr, nullptr);
	return result;
}

struct InternetHandleCloser
{
	void operator()(void* handle) const
	{
		WinHttpCloseHandle(handle);
	}
};

using InternetHandle = std::unique_ptr<void, InternetHandleCloser>;

void Platform::initialize()
{
}

std::filesystem::path Platform::executablePath()
{
	std::wstring buffer(MAX_PATH, L'\0');
	while (true)
	{
		const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
		if (length < buffer.size())
		{
			buffer.resize(length);
			return std::filesystem::path(buffer);
		}

		buffer.resize(buffer.size() * 2);
	}
}

bool Platform::httpGet(const std::string& url, const std::function<bool(const char*, size_t)>& sink)
{
	const std::wstring wideUrl = widen(url);
	URL_COMPONENTS parts = {};
	parts.dwStructSize = sizeof(parts);
	parts.dwHostNameLength = static_cast<DWORD>(-1);
	parts.dwUrlPathLength = static_cast<DWORD>(-1);
	parts.dwExtraInfoLength = static_cast<DWORD>(-1);
	if (!WinHttpCrackUrl(wideUrl.c_str(), 0, 0, &parts))
	{
		return false;
	}

	const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
	std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
	path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);

	const InternetHandle session(WinHttpOpen(L"Launcher/2.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
	if (!session)
	{
		return false;
	}

	WinHttpSetTimeouts(session.get(), 15000, 15000, 30000, 30000);
	const InternetHandle connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
	if (!connection)
	{
		return false;
	}

	const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
	const InternetHandle request(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
	if (!request)
	{
		return false;
	}

	if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), nullptr))
	{
		return false;
	}

	DWORD status = 0;
	DWORD statusSize = sizeof(status);
	if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) || status != 200)
	{
		return false;
	}

	std::unique_ptr<char[]> buffer = std::make_unique<char[]>(65536);
	while (true)
	{
		DWORD received = 0;
		if (!WinHttpReadData(request.get(), buffer.get(), 65536, &received))
		{
			return false;
		}

		if (received == 0)
		{
			return true;
		}

		if (!sink(buffer.get(), received))
		{
			return false;
		}
	}
}

bool Platform::launch(const std::filesystem::path& executable, const std::vector<std::string>& arguments, const std::filesystem::path& workingDirectory)
{
	std::wstring commandLine = widen(quoteWindowsArgument(executable.u8string()));
	for (const std::string& argument : arguments)
	{
		commandLine += L' ';
		commandLine += widen(quoteWindowsArgument(argument));
	}

	STARTUPINFOW startup = {};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process = {};
	const std::wstring directory = workingDirectory.wstring();
	if (!CreateProcessW(executable.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, directory.empty() ? nullptr : directory.c_str(), &startup, &process))
	{
		return false;
	}

	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return true;
}

void Platform::openUrl(const std::string& url)
{
	ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

FILE* Platform::openFile(const std::filesystem::path& path, const char* mode)
{
	return _wfopen(path.c_str(), widen(mode).c_str());
}

std::string Platform::protect(const std::string& secret)
{
	DATA_BLOB input = {static_cast<DWORD>(secret.size()), reinterpret_cast<BYTE*>(const_cast<char*>(secret.data()))};
	DATA_BLOB output = {};
	if (!CryptProtectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
	{
		return std::string();
	}

	const std::string encrypted(reinterpret_cast<const char*>(output.pbData), output.cbData);
	LocalFree(output.pbData);
	return toHex(encrypted);
}

std::string Platform::unprotect(const std::string& data)
{
	std::string encrypted;
	if (!fromHex(data, encrypted) || encrypted.empty())
	{
		return std::string();
	}

	DATA_BLOB input = {static_cast<DWORD>(encrypted.size()), reinterpret_cast<BYTE*>(encrypted.data())};
	DATA_BLOB output = {};
	if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
	{
		return std::string();
	}

	const std::string secret(reinterpret_cast<const char*>(output.pbData), output.cbData);
	SecureZeroMemory(output.pbData, output.cbData);
	LocalFree(output.pbData);
	return secret;
}

std::string Platform::pickFolder(const std::string& title)
{
	std::string result;
	const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	IFileOpenDialog* dialog = nullptr;
	if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
	{
		DWORD options = 0;
		dialog->GetOptions(&options);
		dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
		dialog->SetTitle(widen(title).c_str());
		IShellItem* item = nullptr;
		if (SUCCEEDED(dialog->Show(GetActiveWindow())) && SUCCEEDED(dialog->GetResult(&item)))
		{
			PWSTR path = nullptr;
			if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
			{
				result = narrow(path);
				CoTaskMemFree(path);
			}

			item->Release();
		}

		dialog->Release();
	}

	if (SUCCEEDED(initialized))
	{
		CoUninitialize();
	}

	return result;
}

void Platform::attachConsole()
{
	if (AttachConsole(ATTACH_PARENT_PROCESS))
	{
		std::freopen("CONOUT$", "w", stdout);
		std::freopen("CONOUT$", "w", stderr);
	}
}

#endif
