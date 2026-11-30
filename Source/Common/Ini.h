#pragma once

#include <filesystem>
#include <map>
#include <string>

// Minimal INI reader and writer. Section and key lookups ignore case. Only whole lines starting with ; or # are comments, so values may contain # (colors).
class Ini
{
public:
	bool load(const std::filesystem::path& path);
	bool save(const std::filesystem::path& path) const;
	bool has(const std::string& section, const std::string& key) const;
	std::string get(const std::string& section, const std::string& key, const std::string& fallback) const;
	int getInt(const std::string& section, const std::string& key, int fallback) const;
	bool getBool(const std::string& section, const std::string& key, bool fallback) const;
	void set(const std::string& section, const std::string& key, const std::string& value);

private:
	struct Entry
	{
		std::string name;
		std::string value;
	};

	struct Section
	{
		std::string name;
		std::map<std::string, Entry> entries;
	};

	std::map<std::string, Section> sections;
};
