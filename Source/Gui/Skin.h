#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <raylib.h>

#include "Ini.h"

struct Theme
{
	Color background;
	Color panel;
	Color border;
	Color accent;
	Color accentText;
	Color text;
	Color textDim;
	Color error;
	Color success;
};

// Look of the launcher: Skin.ini, optional PNG images and the font. Every image is optional, missing ones are drawn with the theme colors.
class Skin
{
public:
	// Reads Skin.ini. Works before the window exists.
	void load(const std::filesystem::path& directory);

	// Picks the dark or light palette and applies the color overrides of Skin.ini.
	void applyTheme(bool dark);

	// Releases GPU resources. Must run before the window closes.
	void unload();

	// Returns nullptr when the skin has no such image. Images load on first use.
	const Texture2D* texture(const std::string& name);

	// Returns the layout rectangle from Skin.ini or the fallback. A width of 0 hides the element.
	Rectangle rect(const std::string& name, Rectangle fallback) const;
	Font font(int size);
	Image icon() const;

	int width = 960;
	int height = 600;
	bool transparent = true;
	bool allowThemeToggle = true;
	bool darkByDefault = true;
	float cornerRadius = 14.0f;
	Theme theme = {};

private:
	Ini ini;
	std::filesystem::path directory;
	std::map<std::string, Texture2D> textures;
	std::map<int, Font> fonts;
	std::string fontData;
	std::vector<int> codepoints;
};

Color parseColor(const std::string& text, Color fallback);
