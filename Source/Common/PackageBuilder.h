#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

// Creates update packages on worker threads: version.txt, filelist.txt and one zip per file in the zips folder.
class PackageBuilder
{
public:
	PackageBuilder();
	~PackageBuilder();
	PackageBuilder(const PackageBuilder&) = delete;
	PackageBuilder& operator=(const PackageBuilder&) = delete;

	// Validates the input and starts packaging. Returns an error message, or an empty string when packaging started.
	std::string start(const std::filesystem::path& source, const std::filesystem::path& output, const std::string& version);
	void cancel();
	bool busy() const;
	bool succeeded() const;
	int totalFiles() const;
	int doneFiles() const;
	std::string currentFile() const;
	std::string lastError() const;

	static const char* PACKAGE_FOLDER;
	static const char* PACKAGE_EXTENSION;

private:
	void run(std::filesystem::path source, std::filesystem::path output, std::string version);
	void fail(const std::string& message);

	std::thread worker;
	std::atomic<bool> running;
	std::atomic<bool> success;
	std::atomic<bool> cancelled;
	std::atomic<int> total;
	std::atomic<int> done;
	mutable std::mutex textMutex;
	std::string current;
	std::string error;
};
