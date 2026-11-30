#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

class Sha256
{
public:
	Sha256();
	void update(const void* data, size_t size);

	// Returns the lowercase hexadecimal digest. The object must not be updated afterwards.
	std::string finish();
	static std::string ofString(const std::string& text);

	// Returns an empty string when the file cannot be read.
	static std::string ofFile(const std::filesystem::path& path);

private:
	void transform(const uint8_t* block);

	uint32_t state[8];
	uint8_t buffer[64];
	uint64_t totalBytes;
	size_t bufferSize;
};
