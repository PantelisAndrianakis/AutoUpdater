#include "Utility.h"

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <iterator>

bool readFile(const std::filesystem::path& path, std::string& bytes)
{
	std::ifstream input(path, std::ios::binary);
	if (!input)
	{
		return false;
	}

	bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	return true;
}

static void appendUtf8(std::string& output, uint32_t codepoint)
{
	if (codepoint < 0x80)
	{
		output += static_cast<char>(codepoint);
	}
	else if (codepoint < 0x800)
	{
		output += static_cast<char>(0xC0 | (codepoint >> 6));
		output += static_cast<char>(0x80 | (codepoint & 0x3F));
	}
	else if (codepoint < 0x10000)
	{
		output += static_cast<char>(0xE0 | (codepoint >> 12));
		output += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
		output += static_cast<char>(0x80 | (codepoint & 0x3F));
	}
	else
	{
		output += static_cast<char>(0xF0 | (codepoint >> 18));
		output += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
		output += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
		output += static_cast<char>(0x80 | (codepoint & 0x3F));
	}
}

std::string decodeText(const std::string& bytes)
{
	const unsigned char* data = reinterpret_cast<const unsigned char*>(bytes.data());
	const size_t size = bytes.size();
	if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF)
	{
		return bytes.substr(3);
	}

	const bool littleEndian = size >= 2 && data[0] == 0xFF && data[1] == 0xFE;
	const bool bigEndian = size >= 2 && data[0] == 0xFE && data[1] == 0xFF;
	if (!littleEndian && !bigEndian)
	{
		return bytes;
	}

	std::string result;
	result.reserve(size / 2);
	for (size_t i = 2; i + 1 < size; i += 2)
	{
		uint32_t unit = littleEndian ? (data[i] | (data[i + 1] << 8)) : ((data[i] << 8) | data[i + 1]);
		if (unit >= 0xD800 && unit <= 0xDBFF && i + 3 < size)
		{
			const uint32_t low = littleEndian ? (data[i + 2] | (data[i + 3] << 8)) : ((data[i + 2] << 8) | data[i + 3]);
			if (low >= 0xDC00 && low <= 0xDFFF)
			{
				unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
				i += 2;
			}
		}

		appendUtf8(result, unit);
	}

	return result;
}

std::string readTextFile(const std::filesystem::path& path)
{
	std::string bytes;
	if (!readFile(path, bytes))
	{
		return std::string();
	}

	return decodeText(bytes);
}

std::string trim(const std::string& text)
{
	const size_t first = text.find_first_not_of(" \t\r\n");
	if (first == std::string::npos)
	{
		return std::string();
	}

	const size_t last = text.find_last_not_of(" \t\r\n");
	return text.substr(first, last - first + 1);
}

std::string toLower(const std::string& text)
{
	std::string result = text;
	for (char& c : result)
	{
		if (c >= 'A' && c <= 'Z')
		{
			c = static_cast<char>(c - 'A' + 'a');
		}
	}

	return result;
}

std::vector<std::string> splitLines(const std::string& text)
{
	std::vector<std::string> lines;
	size_t start = 0;
	while (start <= text.size())
	{
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
		{
			end = text.size();
		}

		std::string line = text.substr(start, end - start);
		if (!line.empty() && line.back() == '\r')
		{
			line.pop_back();
		}

		lines.push_back(line);
		start = end + 1;
	}

	return lines;
}

bool parseInt(const std::string& text, int& value)
{
	const std::string trimmed = trim(text);
	if (trimmed.empty())
	{
		return false;
	}

	char* end = nullptr;
	errno = 0;
	const long long parsed = std::strtoll(trimmed.c_str(), &end, 10);
	if (errno != 0 || *end != '\0' || parsed < INT32_MIN || parsed > INT32_MAX)
	{
		return false;
	}

	value = static_cast<int>(parsed);
	return true;
}

std::vector<std::string> splitArguments(const std::string& text)
{
	std::vector<std::string> arguments;
	std::string current;
	bool quoted = false;
	bool hasToken = false;
	for (char c : text)
	{
		if (c == '"')
		{
			quoted = !quoted;
			hasToken = true;
		}
		else if ((c == ' ' || c == '\t') && !quoted)
		{
			if (hasToken)
			{
				arguments.push_back(current);
				current.clear();
				hasToken = false;
			}
		}
		else
		{
			current += c;
			hasToken = true;
		}
	}

	if (hasToken)
	{
		arguments.push_back(current);
	}

	return arguments;
}

std::string replaceAll(const std::string& text, const std::string& placeholder, const std::string& value)
{
	std::string result;
	size_t start = 0;
	size_t found = text.find(placeholder);
	while (found != std::string::npos)
	{
		result.append(text, start, found - start);
		result += value;
		start = found + placeholder.size();
		found = text.find(placeholder, start);
	}

	result.append(text, start, std::string::npos);
	return result;
}

std::string quoteWindowsArgument(const std::string& argument)
{
	if (!argument.empty() && argument.find_first_of(" \t\"") == std::string::npos)
	{
		return argument;
	}

	// Backslashes are literal unless they precede a quote, so they are only doubled there and at the closing quote.
	std::string result = "\"";
	size_t backslashes = 0;
	for (char c : argument)
	{
		if (c == '\\')
		{
			backslashes++;
		}
		else if (c == '"')
		{
			result.append(backslashes * 2 + 1, '\\');
			result += '"';
			backslashes = 0;
		}
		else
		{
			result.append(backslashes, '\\');
			result += c;
			backslashes = 0;
		}
	}

	result.append(backslashes * 2, '\\');
	result += '"';
	return result;
}

std::string toHex(const std::string& bytes)
{
	static const char DIGITS[] = "0123456789abcdef";
	std::string result;
	result.reserve(bytes.size() * 2);
	for (char c : bytes)
	{
		const unsigned char value = static_cast<unsigned char>(c);
		result += DIGITS[value >> 4];
		result += DIGITS[value & 0x0F];
	}

	return result;
}

static int hexValue(char c)
{
	if (c >= '0' && c <= '9')
	{
		return c - '0';
	}

	if (c >= 'a' && c <= 'f')
	{
		return c - 'a' + 10;
	}

	if (c >= 'A' && c <= 'F')
	{
		return c - 'A' + 10;
	}

	return -1;
}

bool fromHex(const std::string& text, std::string& bytes)
{
	if (text.size() % 2 != 0)
	{
		return false;
	}

	bytes.clear();
	bytes.reserve(text.size() / 2);
	for (size_t i = 0; i < text.size(); i += 2)
	{
		const int high = hexValue(text[i]);
		const int low = hexValue(text[i + 1]);
		if (high < 0 || low < 0)
		{
			return false;
		}

		bytes += static_cast<char>((high << 4) | low);
	}

	return true;
}
