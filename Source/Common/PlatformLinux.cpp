#ifndef _WIN32

#include "Platform.h"

#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

#include <curl/curl.h>

#include "Utility.h"

static size_t writeCallback(char* data, size_t size, size_t count, void* userData)
{
	const std::function<bool(const char*, size_t)>* sink = static_cast<const std::function<bool(const char*, size_t)>*>(userData);
	const size_t total = size * count;
	return (*sink)(data, total) ? total : 0;
}

void Platform::initialize()
{
	curl_global_init(CURL_GLOBAL_DEFAULT);

	// Children are never waited for, so let the kernel reap them.
	std::signal(SIGCHLD, SIG_IGN);
}

std::filesystem::path Platform::executablePath()
{
	std::error_code error;
	return std::filesystem::read_symlink("/proc/self/exe", error);
}

bool Platform::httpGet(const std::string& url, const std::function<bool(const char*, size_t)>& sink)
{
	CURL* curl = curl_easy_init();
	if (curl == nullptr)
	{
		return false;
	}

	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "Launcher/2.0");
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
	const CURLcode result = curl_easy_perform(curl);

	long status = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_cleanup(curl);
	return result == CURLE_OK && status == 200;
}

bool Platform::launch(const std::filesystem::path& executable, const std::vector<std::string>& arguments, const std::filesystem::path& workingDirectory)
{
	std::vector<std::string> values;
	values.reserve(arguments.size() + 1);
	values.push_back(executable.string());
	for (const std::string& argument : arguments)
	{
		values.push_back(argument);
	}

	std::vector<char*> argv;
	argv.reserve(values.size() + 1);
	for (std::string& value : values)
	{
		argv.push_back(value.data());
	}

	argv.push_back(nullptr);

	const pid_t pid = fork();
	if (pid < 0)
	{
		return false;
	}

	if (pid == 0)
	{
		if (!workingDirectory.empty() && chdir(workingDirectory.c_str()) != 0)
		{
			_exit(127);
		}

		execvp(argv[0], argv.data());
		_exit(127);
	}

	return true;
}

void Platform::openUrl(const std::string& url)
{
	launch("xdg-open", {url}, std::filesystem::path());
}

FILE* Platform::openFile(const std::filesystem::path& path, const char* mode)
{
	return std::fopen(path.c_str(), mode);
}

// ponytail: Linux has no DPAPI equivalent without libsecret, so the secret is only hex encoded and the settings file is made owner-only by the caller. Switch to libsecret if players share accounts on one machine.
std::string Platform::protect(const std::string& secret)
{
	return toHex(secret);
}

std::string Platform::unprotect(const std::string& data)
{
	std::string secret;
	if (!fromHex(data, secret))
	{
		return std::string();
	}

	return secret;
}

std::string Platform::pickFolder(const std::string& title)
{
	// The title is a constant from our own code, never user input, so it is safe inside the shell command.
	const std::string commands[2] = {"zenity --file-selection --directory --title=\"" + title + "\" 2>/dev/null", "kdialog --getexistingdirectory . --title \"" + title + "\" 2>/dev/null"};
	for (const std::string& command : commands)
	{
		FILE* pipe = popen(command.c_str(), "r");
		if (pipe == nullptr)
		{
			continue;
		}

		std::string output;
		char buffer[512];
		while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr)
		{
			output += buffer;
		}

		const int status = pclose(pipe);
		const std::string path = trim(output);
		if (status == 0 && !path.empty())
		{
			return path;
		}

		// Exit code 1 means the user cancelled, 127 means the tool is missing and the next one is tried.
		if (status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 1)
		{
			return std::string();
		}
	}

	return std::string();
}

void Platform::attachConsole()
{
}

#endif
