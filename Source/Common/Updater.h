#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct FileEntry
{
	std::string hash;
	std::string path;
};

enum class UpdateState
{
	Idle,
	Checking,
	Updating,
	Finished,
	Offline,
	Failed,
	RestartRequired
};

// Rejects absolute paths, drive letters, empty segments and parent directory segments. Expects forward slashes.
bool isSafeRelativePath(const std::string& path);

// Percent-encodes a relative path for use in a URL. Slashes are kept.
std::string urlEncodePath(const std::string& path);

// Parses filelist.txt lines in the form "sha256<TAB>relative\path". Unsafe or malformed lines are skipped and counted in rejected.
std::vector<FileEntry> parseFileList(const std::string& text, int& rejected);

// Compares the local files with the server list and downloads the differences on worker threads.
class Updater
{
public:
	Updater(const std::string& updateUrl, const std::string& packageFolder, const std::string& packageExtension, const std::filesystem::path& installDirectory, const std::filesystem::path& executablePath, int threadCount, bool selfUpdate);
	~Updater();
	Updater(const Updater&) = delete;
	Updater& operator=(const Updater&) = delete;

	// Starts a background check. A repair verifies every file even when the version is current.
	void start(bool repair);
	void cancel();
	bool busy() const;
	UpdateState state() const;
	int totalFiles() const;
	int processedFiles() const;
	int failedFiles() const;
	uint64_t downloadedBytes() const;
	std::string currentFile() const;
	std::string lastError() const;

private:
	void run(bool repair);
	bool updateFile(const FileEntry& entry, size_t index);
	bool updateSelf(const FileEntry& entry);
	bool download(const std::string& url, const std::filesystem::path& target);
	bool fetchText(const std::string& url, std::string& text);
	void fail(const std::string& message);
	void setCurrentFile(const std::string& path);

	const std::string updateUrl;
	const std::string packageFolder;
	const std::string packageExtension;
	const std::filesystem::path installDirectory;
	const std::filesystem::path executablePath;
	const std::filesystem::path temporaryDirectory;
	const int threadCount;
	const bool selfUpdate;

	std::thread worker;
	std::atomic<UpdateState> currentState;
	std::atomic<bool> cancelled;
	std::atomic<int> total;
	std::atomic<int> processed;
	std::atomic<int> failed;
	std::atomic<uint64_t> bytes;
	mutable std::mutex textMutex;
	std::string current;
	std::string error;
};
