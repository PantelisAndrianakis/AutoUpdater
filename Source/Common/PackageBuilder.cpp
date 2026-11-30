#include "PackageBuilder.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <vector>

#include <miniz.h>

#include "Platform.h"
#include "Sha256.h"

const char* PackageBuilder::PACKAGE_FOLDER = "zips";
const char* PackageBuilder::PACKAGE_EXTENSION = ".zip";

static bool isEmptyDirectory(const std::filesystem::path& path)
{
	std::error_code error;
	return std::filesystem::is_empty(path, error) && !error;
}

// Stores one file in its own zip, named by its relative path so the old Visual Basic launcher can extract it too.
static bool createPackage(const std::filesystem::path& source, const std::string& entryName, const std::filesystem::path& target)
{
	std::error_code ignored;
	std::filesystem::create_directories(target.parent_path(), ignored);
	FILE* input = Platform::openFile(source, "rb");
	if (input == nullptr)
	{
		return false;
	}

	FILE* output = Platform::openFile(target, "wb");
	if (output == nullptr)
	{
		std::fclose(input);
		return false;
	}

	mz_zip_archive archive = {};
	bool created = mz_zip_writer_init_cfile(&archive, output, 0);
	if (created)
	{
		const mz_uint64 size = std::filesystem::file_size(source, ignored);
		created = mz_zip_writer_add_cfile(&archive, entryName.c_str(), input, size, nullptr, nullptr, 0, MZ_BEST_COMPRESSION, nullptr, 0, nullptr, 0);
		created = mz_zip_writer_finalize_archive(&archive) && created;
		mz_zip_writer_end(&archive);
	}

	std::fclose(input);
	std::fclose(output);
	return created;
}

PackageBuilder::PackageBuilder() : running(false), success(false), cancelled(false), total(0), done(0)
{
}

PackageBuilder::~PackageBuilder()
{
	cancel();
	if (worker.joinable())
	{
		worker.join();
	}
}

std::string PackageBuilder::start(const std::filesystem::path& source, const std::filesystem::path& output, const std::string& version)
{
	if (running)
	{
		return "Packaging is already running.";
	}

	if (version.empty() || version.find_first_not_of("0123456789") != std::string::npos)
	{
		return "Version must be a number.";
	}

	std::error_code fileError;
	if (source.empty() || !std::filesystem::is_directory(source, fileError) || isEmptyDirectory(source))
	{
		return "Game folder is missing or empty.";
	}

	if (output.empty())
	{
		return "Output folder is not set.";
	}

	std::filesystem::create_directories(output, fileError);
	if (!isEmptyDirectory(output))
	{
		return "Output folder must be empty.";
	}

	if (worker.joinable())
	{
		worker.join();
	}

	cancelled = false;
	success = false;
	total = 0;
	done = 0;
	{
		std::lock_guard<std::mutex> lock(textMutex);
		current.clear();
		error.clear();
	}

	running = true;
	worker = std::thread(&PackageBuilder::run, this, std::filesystem::absolute(source), std::filesystem::absolute(output), version);
	return std::string();
}

void PackageBuilder::cancel()
{
	cancelled = true;
}

bool PackageBuilder::busy() const
{
	return running;
}

bool PackageBuilder::succeeded() const
{
	return success;
}

int PackageBuilder::totalFiles() const
{
	return total;
}

int PackageBuilder::doneFiles() const
{
	return done;
}

std::string PackageBuilder::currentFile() const
{
	std::lock_guard<std::mutex> lock(textMutex);
	return current;
}

std::string PackageBuilder::lastError() const
{
	std::lock_guard<std::mutex> lock(textMutex);
	return error;
}

void PackageBuilder::fail(const std::string& message)
{
	std::lock_guard<std::mutex> lock(textMutex);
	error = message;
}

void PackageBuilder::run(std::filesystem::path source, std::filesystem::path output, std::string version)
{
	std::vector<std::filesystem::path> files;
	std::error_code walkError;
	for (std::filesystem::recursive_directory_iterator it(source, walkError), end; it != end && !walkError; it.increment(walkError))
	{
		if (it->is_regular_file())
		{
			files.push_back(it->path());
		}
	}

	std::sort(files.begin(), files.end());
	std::vector<std::string> relativePaths(files.size());
	std::vector<std::string> hashes(files.size());
	for (size_t i = 0; i < files.size(); i++)
	{
		relativePaths[i] = std::filesystem::relative(files[i], source).generic_u8string();
	}

	total = static_cast<int>(files.size());
	std::atomic<size_t> next(0);
	std::atomic<bool> failed(false);
	const unsigned int hardwareThreads = std::thread::hardware_concurrency();
	const unsigned int threadCount = hardwareThreads > 0 ? hardwareThreads : 4;
	std::vector<std::thread> workers;
	workers.reserve(threadCount);
	for (unsigned int t = 0; t < threadCount; t++)
	{
		workers.emplace_back([&]()
		{
			while (!cancelled)
			{
				const size_t index = next++;
				if (index >= files.size())
				{
					return;
				}

				{
					std::lock_guard<std::mutex> lock(textMutex);
					current = relativePaths[index];
				}

				hashes[index] = Sha256::ofFile(files[index]);
				const std::filesystem::path package = output / PACKAGE_FOLDER / std::filesystem::u8path(relativePaths[index] + PACKAGE_EXTENSION);
				if (hashes[index].empty() || !createPackage(files[index], relativePaths[index], package))
				{
					failed = true;
					fail("Failed: " + relativePaths[index]);
				}

				done++;
			}
		});
	}

	for (std::thread& thread : workers)
	{
		thread.join();
	}

	if (walkError)
	{
		fail("Could not read the game folder.");
		failed = true;
	}

	if (cancelled || failed)
	{
		running = false;
		return;
	}

	// Backslash separators keep the list readable by the old Visual Basic launcher. The new launcher accepts both.
	std::ofstream fileList(output / "filelist.txt", std::ios::binary);
	for (size_t i = 0; i < files.size(); i++)
	{
		std::string windowsPath = relativePaths[i];
		std::replace(windowsPath.begin(), windowsPath.end(), '/', '\\');
		fileList << hashes[i] << "\t" << windowsPath << "\r\n";
	}

	std::ofstream versionFile(output / "version.txt", std::ios::binary);
	versionFile << version;
	fileList.close();
	versionFile.close();
	if (!fileList || !versionFile)
	{
		fail("Could not write filelist.txt or version.txt.");
		running = false;
		return;
	}

	success = true;
	running = false;
}
