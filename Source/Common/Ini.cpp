#include "Ini.h"

#include <fstream>
#include <vector>

#include "Utility.h"

bool Ini::load(const std::filesystem::path& path)
{
	std::string bytes;
	if (!readFile(path, bytes))
	{
		return false;
	}

	std::string sectionName;
	const std::vector<std::string> lines = splitLines(decodeText(bytes));
	for (const std::string& rawLine : lines)
	{
		const std::string line = trim(rawLine);
		if (line.empty() || line[0] == ';' || line[0] == '#')
		{
			continue;
		}

		if (line[0] == '[' && line.back() == ']')
		{
			sectionName = trim(line.substr(1, line.size() - 2));
			continue;
		}

		const size_t equals = line.find('=');
		if (equals == std::string::npos)
		{
			continue;
		}

		set(sectionName, trim(line.substr(0, equals)), trim(line.substr(equals + 1)));
	}

	return true;
}

bool Ini::save(const std::filesystem::path& path) const
{
	std::ofstream output(path, std::ios::binary | std::ios::trunc);
	if (!output)
	{
		return false;
	}

	for (const auto& [sectionKey, section] : sections)
	{
		output << "[" << section.name << "]\n";
		for (const auto& [entryKey, entry] : section.entries)
		{
			output << entry.name << " = " << entry.value << "\n";
		}

		output << "\n";
	}

	return static_cast<bool>(output);
}

bool Ini::has(const std::string& section, const std::string& key) const
{
	const std::map<std::string, Section>::const_iterator sectionIt = sections.find(toLower(section));
	return sectionIt != sections.end() && sectionIt->second.entries.count(toLower(key)) > 0;
}

std::string Ini::get(const std::string& section, const std::string& key, const std::string& fallback) const
{
	const std::map<std::string, Section>::const_iterator sectionIt = sections.find(toLower(section));
	if (sectionIt == sections.end())
	{
		return fallback;
	}

	const std::map<std::string, Entry>::const_iterator entryIt = sectionIt->second.entries.find(toLower(key));
	if (entryIt == sectionIt->second.entries.end())
	{
		return fallback;
	}

	return entryIt->second.value;
}

int Ini::getInt(const std::string& section, const std::string& key, int fallback) const
{
	int value = fallback;
	if (!parseInt(get(section, key, ""), value))
	{
		return fallback;
	}

	return value;
}

bool Ini::getBool(const std::string& section, const std::string& key, bool fallback) const
{
	const std::string value = toLower(get(section, key, ""));
	if (value == "true" || value == "1" || value == "yes")
	{
		return true;
	}

	if (value == "false" || value == "0" || value == "no")
	{
		return false;
	}

	return fallback;
}

void Ini::set(const std::string& section, const std::string& key, const std::string& value)
{
	Section& target = sections[toLower(section)];
	target.name = section;
	target.entries[toLower(key)] = Entry{key, value};
}
