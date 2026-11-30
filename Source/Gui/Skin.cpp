#include "Skin.h"

#include <cstdlib>
#include <sstream>

#include "Utility.h"

static Image loadPng(const std::filesystem::path& path)
{
	// Files are read by the C++ library so non ASCII install folders work on Windows.
	std::string bytes;
	if (!readFile(path, bytes) || bytes.empty())
	{
		return Image{};
	}

	return LoadImageFromMemory(".png", reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size()));
}

Color parseColor(const std::string& text, Color fallback)
{
	const std::string value = trim(text);
	if (value.size() != 7 && value.size() != 9)
	{
		return fallback;
	}

	if (value[0] != '#')
	{
		return fallback;
	}

	std::string bytes;
	if (!fromHex(value.substr(1), bytes))
	{
		return fallback;
	}

	const unsigned char alpha = bytes.size() == 4 ? static_cast<unsigned char>(bytes[3]) : 255;
	return Color{static_cast<unsigned char>(bytes[0]), static_cast<unsigned char>(bytes[1]), static_cast<unsigned char>(bytes[2]), alpha};
}

void Skin::load(const std::filesystem::path& skinDirectory)
{
	directory = skinDirectory;
	ini.load(directory / "Skin.ini");

	const Image background = loadPng(directory / "Background.png");
	width = ini.getInt("Window", "Width", background.width > 0 ? background.width : 960);
	height = ini.getInt("Window", "Height", background.height > 0 ? background.height : 600);
	if (background.data != nullptr)
	{
		UnloadImage(background);
	}

	transparent = ini.getBool("Window", "Transparent", true);
	cornerRadius = static_cast<float>(ini.getInt("Window", "CornerRadius", 14));
	allowThemeToggle = ini.getBool("Theme", "AllowToggle", true);
	darkByDefault = toLower(ini.get("Theme", "Mode", "Dark")) != "light";

	std::vector<std::filesystem::path> fontCandidates;
	const std::string fontFile = ini.get("Font", "File", "");
	if (!fontFile.empty())
	{
		fontCandidates.push_back(directory / std::filesystem::u8path(fontFile));
	}

#ifdef _WIN32
	const char* windowsDirectory = std::getenv("WINDIR");
	const std::filesystem::path systemFonts = std::filesystem::path(windowsDirectory != nullptr ? windowsDirectory : "C:\\Windows") / "Fonts";
	fontCandidates.push_back(systemFonts / "segoeui.ttf");
	fontCandidates.push_back(systemFonts / "arial.ttf");
#else
	fontCandidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
	fontCandidates.push_back("/usr/share/fonts/TTF/DejaVuSans.ttf");
	fontCandidates.push_back("/usr/share/fonts/dejavu/DejaVuSans.ttf");
	fontCandidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
	fontCandidates.push_back("/usr/share/fonts/noto/NotoSans-Regular.ttf");
#endif

	for (const std::filesystem::path& candidate : fontCandidates)
	{
		if (readFile(candidate, fontData) && !fontData.empty())
		{
			break;
		}
	}

	// Latin, Latin-1, Latin Extended, Greek, Cyrillic and the bullet used for passwords.
	codepoints.clear();
	for (int c = 32; c < 127; c++)
	{
		codepoints.push_back(c);
	}

	for (int c = 160; c < 592; c++)
	{
		codepoints.push_back(c);
	}

	for (int c = 880; c < 1120; c++)
	{
		codepoints.push_back(c);
	}

	codepoints.push_back(0x2022);
	codepoints.push_back(0x2026);
}

void Skin::applyTheme(bool dark)
{
	if (dark)
	{
		theme = Theme{Color{18, 20, 24, 255}, Color{27, 30, 36, 255}, Color{48, 53, 62, 255}, Color{200, 164, 92, 255}, Color{20, 18, 14, 255}, Color{230, 232, 235, 255}, Color{138, 145, 156, 255}, Color{229, 72, 77, 255}, Color{70, 167, 88, 255}};
	}
	else
	{
		theme = Theme{Color{241, 242, 245, 255}, Color{255, 255, 255, 255}, Color{214, 218, 224, 255}, Color{170, 128, 47, 255}, Color{255, 255, 255, 255}, Color{27, 30, 36, 255}, Color{107, 114, 128, 255}, Color{205, 43, 49, 255}, Color{40, 130, 60, 255}};
	}

	const std::string sections[2] = {"Theme", dark ? "Dark" : "Light"};
	for (const std::string& section : sections)
	{
		theme.background = parseColor(ini.get(section, "Background", ""), theme.background);
		theme.panel = parseColor(ini.get(section, "Panel", ""), theme.panel);
		theme.border = parseColor(ini.get(section, "Border", ""), theme.border);
		theme.accent = parseColor(ini.get(section, "Accent", ""), theme.accent);
		theme.accentText = parseColor(ini.get(section, "AccentText", ""), theme.accentText);
		theme.text = parseColor(ini.get(section, "Text", ""), theme.text);
		theme.textDim = parseColor(ini.get(section, "TextDim", ""), theme.textDim);
		theme.error = parseColor(ini.get(section, "Error", ""), theme.error);
		theme.success = parseColor(ini.get(section, "Success", ""), theme.success);
	}
}

void Skin::unload()
{
	for (const auto& [name, texture] : textures)
	{
		if (texture.id != 0)
		{
			UnloadTexture(texture);
		}
	}

	for (const auto& [size, loaded] : fonts)
	{
		if (loaded.texture.id != GetFontDefault().texture.id)
		{
			UnloadFont(loaded);
		}
	}

	textures.clear();
	fonts.clear();
}

const Texture2D* Skin::texture(const std::string& name)
{
	std::map<std::string, Texture2D>::iterator found = textures.find(name);
	if (found == textures.end())
	{
		Texture2D loaded = {};
		const Image image = loadPng(directory / (name + ".png"));
		if (image.data != nullptr)
		{
			loaded = LoadTextureFromImage(image);
			SetTextureFilter(loaded, TEXTURE_FILTER_BILINEAR);
			UnloadImage(image);
		}

		found = textures.emplace(name, loaded).first;
	}

	return found->second.id != 0 ? &found->second : nullptr;
}

Rectangle Skin::rect(const std::string& name, Rectangle fallback) const
{
	std::string value = ini.get("Layout", name, "");
	if (value.empty())
	{
		return fallback;
	}

	for (char& c : value)
	{
		if (c == ',')
		{
			c = ' ';
		}
	}

	Rectangle result = {};
	std::istringstream stream(value);
	if (!(stream >> result.x >> result.y >> result.width >> result.height))
	{
		return fallback;
	}

	return result;
}

Font Skin::font(int size)
{
	const std::map<int, Font>::const_iterator found = fonts.find(size);
	if (found != fonts.end())
	{
		return found->second;
	}

	Font loaded = GetFontDefault();
	if (!fontData.empty())
	{
		loaded = LoadFontFromMemory(".ttf", reinterpret_cast<const unsigned char*>(fontData.data()), static_cast<int>(fontData.size()), size, codepoints.data(), static_cast<int>(codepoints.size()));
		SetTextureFilter(loaded.texture, TEXTURE_FILTER_BILINEAR);
	}

	fonts.emplace(size, loaded);
	return loaded;
}

Image Skin::icon() const
{
	return loadPng(directory / "Icon.png");
}
