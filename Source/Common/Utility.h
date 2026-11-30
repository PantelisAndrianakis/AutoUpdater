#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Reads a whole file. Returns false when the file cannot be opened.
bool readFile(const std::filesystem::path& path, std::string& bytes);

// Converts file content to UTF-8. UTF-16 (LE or BE with BOM) is converted, a UTF-8 BOM is removed.
std::string decodeText(const std::string& bytes);

// Reads a text file as UTF-8. Returns an empty string when the file cannot be read.
std::string readTextFile(const std::filesystem::path& path);

std::string trim(const std::string& text);

std::string toLower(const std::string& text);

// Splits text on line breaks. Carriage returns are removed.
std::vector<std::string> splitLines(const std::string& text);

// Parses a whole string as a base 10 integer. Returns false on any trailing garbage or overflow.
bool parseInt(const std::string& text, int& value);

// Splits a command line template on spaces. Double quotes group words and are removed.
std::vector<std::string> splitArguments(const std::string& text);

// Replaces every occurrence of a placeholder.
std::string replaceAll(const std::string& text, const std::string& placeholder, const std::string& value);

// Quotes one argument for a Windows command line (CommandLineToArgvW rules).
std::string quoteWindowsArgument(const std::string& argument);

std::string toHex(const std::string& bytes);

// Returns false when the text is not valid hexadecimal.
bool fromHex(const std::string& text, std::string& bytes);
