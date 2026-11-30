#include "Updater.h"

#include <cstdio>
#include <fstream>

#include <miniz.h>

#include "Platform.h"
#include "Sha256.h"
#include "Utility.h"

static const char* LOCAL_VERSION_FILE = "version.ini";

bool isSafeRelativePath(const std::string& path)
{
	if (path.empty() || path[0] == '/' || path.find(':') != std::string::npos)
	{
		return false;
	}

	size_t start = 0;
	while (start <= path.size())
	{
		size_t end = path.find('/', start);
		if (end == std::string::npos)
		{
			end = path.size();
		}

		const std::string segment = path.substr(start, end - start);
		if (segment.empty() || segment == "." || segment == "..")
		{
			return false;
		}

		start = end + 1;
	}

	return true;
}

std::string urlEncodePath(const std::string& path)
{
	static const char DIGITS[] = "0123456789ABCDEF";
	std::string result;
	result.reserve(path.size());
	for (char c : path)
	{
		const unsigned char value = static_cast<unsigned char>(c);
		if ((value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9') || value == '-' || value == '_' || value == '.' || value == '~' || value == '/')
		{
			result += c;
		}
		else
		{
			result += '%';
			result += DIGITS[value >> 4];
			result += DIGITS[value & 0x0F];
		}
	}

	return result;
}

std::vector<FileEntry> parseFileList(const std::string& text, int& rejected)
{
	std::vector<FileEntry> entries;
	rejected = 0;
	const std::vector<std::string> lines = splitLines(text);
	for (const std::string& line : lines)
	{
		if (trim(line).empty())
		{
			continue;
		}

		const size_t tab = line.find('\t');
		if (tab == std::string::npos)
		{
			rejected++;
			continue;
		}

		// Control characters are dropped and Windows separators converted, so lists made by the old Visual Basic creator still work.
		std::string path;
		for (char c : line.substr(tab + 1))
		{
			const unsigned char value = static_cast<unsigned char>(c);
			if (value < 0x20 || value == 0x7F)
			{
				continue;
			}

			path += c == '\\' ? '/' : c;
		}

		const std::string hash = toLower(trim(line.substr(0, tab)));
		path = trim(path);
		if (hash.size() != 64 || !isSafeRelativePath(path))
		{
			rejected++;
			continue;
		}

		entries.push_back(FileEntry{hash, path});
	}

	return entries;
}

static size_t writeToStream(void* opaque, mz_uint64 offset, const void* data, size_t size)
{
	std::ofstream* output = static_cast<std::ofstream*>(opaque);
	output->write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
	return *output ? size : 0;
}

// Every package holds exactly one file, so the first file entry is written to the target and its stored name is ignored (no zip slip).
static bool extractFirstFile(const std::filesystem::path& archivePath, const std::filesystem::path& target)
{
	FILE* file = Platform::openFile(archivePath, "rb");
	if (file == nullptr)
	{
		return false;
	}

	mz_zip_archive archive = {};
	if (!mz_zip_reader_init_cfile(&archive, file, 0, 0))
	{
		std::fclose(file);
		return false;
	}

	bool extracted = false;
	const mz_uint count = mz_zip_reader_get_num_files(&archive);
	for (mz_uint i = 0; i < count; i++)
	{
		if (mz_zip_reader_is_file_a_directory(&archive, i))
		{
			continue;
		}

		std::ofstream output(target, std::ios::binary | std::ios::trunc);
		extracted = output && mz_zip_reader_extract_to_callback(&archive, i, writeToStream, &output, 0);
		break;
	}

	mz_zip_reader_end(&archive);
	std::fclose(file);
	return extracted;
}

Updater::Updater(const std::string& updateUrl, const std::string& packageFolder, const std::string& packageExtension, const std::filesystem::path& installDirectory, const std::filesystem::path& executablePath, int threadCount, bool selfUpdate) : updateUrl(updateUrl.empty() || updateUrl.back() == '/' ? updateUrl : updateUrl + "/"), packageFolder(packageFolder), packageExtension(packageExtension), installDirectory(installDirectory), executablePath(executablePath), temporaryDirectory(installDirectory / "LauncherTemp"), threadCount(threadCount < 1 ? 1 : (threadCount > 16 ? 16 : threadCount)), selfUpdate(selfUpdate), currentState(UpdateState::Idle), cancelled(false), total(0), processed(0), failed(0), bytes(0)
{
}

Updater::~Updater()
{
	cancel();
	if (worker.joinable())
	{
		worker.join();
	}
}

void Updater::start(bool repair)
{
	if (busy())
	{
		return;
	}

	if (worker.joinable())
	{
		worker.join();
	}

	cancelled = false;
	total = 0;
	processed = 0;
	failed = 0;
	bytes = 0;
	setCurrentFile("");
	{
		std::lock_guard<std::mutex> lock(textMutex);
		error.clear();
	}

	currentState = UpdateState::Checking;
	worker = std::thread(&Updater::run, this, repair);
}

void Updater::cancel()
{
	cancelled = true;
}

bool Updater::busy() const
{
	const UpdateState value = currentState;
	return value == UpdateState::Checking || value == UpdateState::Updating;
}

UpdateState Updater::state() const
{
	return currentState;
}

int Updater::totalFiles() const
{
	return total;
}

int Updater::processedFiles() const
{
	return processed;
}

int Updater::failedFiles() const
{
	return failed;
}

uint64_t Updater::downloadedBytes() const
{
	return bytes;
}

std::string Updater::currentFile() const
{
	std::lock_guard<std::mutex> lock(textMutex);
	return current;
}

std::string Updater::lastError() const
{
	std::lock_guard<std::mutex> lock(textMutex);
	return error;
}

void Updater::fail(const std::string& message)
{
	failed++;
	std::lock_guard<std::mutex> lock(textMutex);
	error = message;
}

void Updater::setCurrentFile(const std::string& path)
{
	std::lock_guard<std::mutex> lock(textMutex);
	current = path;
}

bool Updater::fetchText(const std::string& url, std::string& text)
{
	std::string body;
	const bool success = Platform::httpGet(url, [&body](const char* data, size_t size)
	{
		body.append(data, size);
		return body.size() < 64 * 1024 * 1024;
	});
	text = decodeText(body);
	return success;
}

bool Updater::download(const std::string& url, const std::filesystem::path& target)
{
	std::ofstream output(target, std::ios::binary | std::ios::trunc);
	if (!output)
	{
		return false;
	}

	const bool success = Platform::httpGet(url, [this, &output](const char* data, size_t size)
	{
		output.write(data, static_cast<std::streamsize>(size));
		bytes += size;
		return !cancelled && static_cast<bool>(output);
	});
	output.close();
	if (!success || !output)
	{
		std::error_code ignored;
		std::filesystem::remove(target, ignored);
		return false;
	}

	return true;
}

void Updater::run(bool repair)
{
	std::string versionText;
	if (!fetchText(updateUrl + "version.txt", versionText))
	{
		currentState = UpdateState::Offline;
		return;
	}

	int webVersion = 0;
	if (!parseInt(versionText, webVersion))
	{
		fail("The server version.txt is not a number.");
		currentState = UpdateState::Failed;
		return;
	}

	int localVersion = 0;
	parseInt(readTextFile(installDirectory / LOCAL_VERSION_FILE), localVersion);
	if (!repair && localVersion >= webVersion)
	{
		currentState = UpdateState::Finished;
		return;
	}

	std::string listText;
	if (!fetchText(updateUrl + "filelist.txt", listText))
	{
		currentState = UpdateState::Offline;
		return;
	}

	int rejected = 0;
	std::vector<FileEntry> entries = parseFileList(listText, rejected);
	if (rejected > 0)
	{
		fail("The server file list has " + std::to_string(rejected) + " invalid lines.");
	}

	std::error_code ignored;
	std::filesystem::remove_all(temporaryDirectory, ignored);
	std::filesystem::create_directories(temporaryDirectory, ignored);

	// The launcher replaces itself first, then restarts and continues with the new version.
	const std::string selfName = toLower(executablePath.filename().u8string());
	for (size_t i = 0; i < entries.size(); i++)
	{
		if (toLower(entries[i].path) != selfName)
		{
			continue;
		}

		const FileEntry self = entries[i];
		entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
		if (selfUpdate && Sha256::ofFile(executablePath) != self.hash)
		{
			if (updateSelf(self))
			{
				std::filesystem::remove_all(temporaryDirectory, ignored);
				currentState = UpdateState::RestartRequired;
				return;
			}

			fail("Could not update the launcher.");
		}

		break;
	}

	total = static_cast<int>(entries.size());
	currentState = UpdateState::Updating;

	std::atomic<size_t> next(0);
	std::vector<std::thread> workers;
	workers.reserve(static_cast<size_t>(threadCount));
	for (int t = 0; t < threadCount; t++)
	{
		workers.emplace_back([this, &entries, &next]()
		{
			while (!cancelled)
			{
				const size_t index = next++;
				if (index >= entries.size())
				{
					return;
				}

				updateFile(entries[index], index);
				processed++;
			}
		});
	}

	for (std::thread& thread : workers)
	{
		thread.join();
	}

	std::filesystem::remove_all(temporaryDirectory, ignored);
	if (cancelled || failed > 0)
	{
		currentState = UpdateState::Failed;
		return;
	}

	// The version is only stored after a clean run, so a failed update is retried on the next start.
	std::ofstream versionFile(installDirectory / LOCAL_VERSION_FILE, std::ios::binary | std::ios::trunc);
	versionFile << webVersion;
	setCurrentFile("");
	currentState = UpdateState::Finished;
}

bool Updater::updateFile(const FileEntry& entry, size_t index)
{
	const std::filesystem::path target = installDirectory / std::filesystem::u8path(entry.path);
	setCurrentFile(entry.path);

	std::error_code ignored;
	if (std::filesystem::is_regular_file(target, ignored) && Sha256::ofFile(target) == entry.hash)
	{
		return true;
	}

	const std::filesystem::path archive = temporaryDirectory / (std::to_string(index) + ".zip");
	if (!download(updateUrl + packageFolder + "/" + urlEncodePath(entry.path) + packageExtension, archive))
	{
		if (!cancelled)
		{
			fail("Download failed: " + entry.path);
		}

		return false;
	}

	std::filesystem::create_directories(target.parent_path(), ignored);
	std::filesystem::path extracted = target;
	extracted += ".new";
	const bool valid = extractFirstFile(archive, extracted) && Sha256::ofFile(extracted) == entry.hash;
	std::filesystem::remove(archive, ignored);
	if (!valid)
	{
		std::filesystem::remove(extracted, ignored);
		fail("Corrupted package: " + entry.path);
		return false;
	}

	std::error_code renameError;
	std::filesystem::rename(extracted, target, renameError);
	if (renameError)
	{
		std::filesystem::remove(extracted, ignored);
		fail("File is in use: " + entry.path);
		return false;
	}

	return true;
}

bool Updater::updateSelf(const FileEntry& entry)
{
	setCurrentFile(entry.path);
	const std::filesystem::path archive = temporaryDirectory / "Self.zip";
	if (!download(updateUrl + packageFolder + "/" + urlEncodePath(entry.path) + packageExtension, archive))
	{
		return false;
	}

	std::filesystem::path fresh = executablePath;
	fresh += ".new";
	if (!extractFirstFile(archive, fresh) || Sha256::ofFile(fresh) != entry.hash)
	{
		std::error_code ignored;
		std::filesystem::remove(fresh, ignored);
		return false;
	}

	// A running executable cannot be overwritten on Windows, but it can be renamed out of the way. The old copy is deleted on the next start.
	std::filesystem::path old = executablePath;
	old += ".old";
	std::error_code ignored;
	std::filesystem::remove(old, ignored);
	std::error_code renameError;
	std::filesystem::rename(executablePath, old, renameError);
	if (renameError)
	{
		std::filesystem::remove(fresh, ignored);
		return false;
	}

	std::filesystem::rename(fresh, executablePath, renameError);
	if (renameError)
	{
		std::filesystem::rename(old, executablePath, ignored);
		return false;
	}

	std::filesystem::permissions(executablePath, std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec | std::filesystem::perms::others_exec, std::filesystem::perm_options::add, ignored);
	return true;
}
