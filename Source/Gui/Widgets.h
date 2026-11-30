#pragma once

#include <string>
#include <vector>

#include <raylib.h>

#include "Skin.h"

struct TextField
{
	std::string text;
	bool masked = false;
	bool focused = false;
};

enum class ButtonStyle
{
	Primary,
	Secondary,
	Icon,
	Link
};

// Immediate mode widgets. Each widget uses the skin images <Name>Normal/Over/Pressed/Disabled.png when present and the theme colors otherwise.
namespace Ui
{
	void beginFrame();
	void endFrame();

	// True when the mouse is over an interactive widget drawn this frame.
	bool isHot();

	// Blocks all input, used while a dialog is open.
	void setBlocked(bool blocked);
	void fillRounded(Rectangle rect, float radius, Color color);
	void strokeRounded(Rectangle rect, float radius, float thickness, Color color);
	void drawImage(const Texture2D& texture, Rectangle rect, Color tint);
	void drawText(Skin& skin, const std::string& text, Vector2 position, int size, Color color);
	Vector2 measureText(Skin& skin, const std::string& text, int size);
	void drawTextCentered(Skin& skin, const std::string& text, Rectangle rect, int size, Color color);

	// Cuts the text with an ellipsis so it fits the width.
	std::string fitText(Skin& skin, const std::string& text, int size, float maxWidth);
	std::vector<std::string> wrapText(Skin& skin, const std::string& text, int size, float maxWidth);
	void panel(Skin& skin, const std::string& name, Rectangle rect);

	// Returns true when clicked. For ButtonStyle::Icon the caption selects the glyph: close, minimize, sun or moon.
	bool button(Skin& skin, const std::string& name, Rectangle rect, const std::string& caption, ButtonStyle style, bool enabled);
	void textField(Skin& skin, TextField& field, Rectangle rect, const std::string& placeholder);

	// Returns true when the value changed.
	bool checkBox(Skin& skin, Rectangle rect, const std::string& label, bool& value);
	void progressBar(Skin& skin, Rectangle rect, float fraction);

	// Moves the frameless window while a press that started outside every widget is held. Call after all widgets.
	void windowDrag(bool enabled);
}
