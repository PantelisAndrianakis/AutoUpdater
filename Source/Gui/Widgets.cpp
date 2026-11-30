#include "Widgets.h"

#include <cmath>

static bool hot = false;
static bool blocked = false;
static int cursor = MOUSE_CURSOR_DEFAULT;
static int appliedCursor = MOUSE_CURSOR_DEFAULT;
static Vector2 pressOrigin = {-1.0f, -1.0f};
static bool dragging = false;
static Vector2 dragOffset = {0.0f, 0.0f};

static bool hovered(Rectangle rect)
{
	return !blocked && CheckCollisionPointRec(GetMousePosition(), rect);
}

static void markHot(int requestedCursor)
{
	hot = true;
	cursor = requestedCursor;
}

static Color mix(Color from, Color to, float amount)
{
	return Color{static_cast<unsigned char>(from.r + (to.r - from.r) * amount), static_cast<unsigned char>(from.g + (to.g - from.g) * amount), static_cast<unsigned char>(from.b + (to.b - from.b) * amount), static_cast<unsigned char>(from.a + (to.a - from.a) * amount)};
}

static void removeLastCodepoint(std::string& text)
{
	while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
	{
		text.pop_back();
	}

	if (!text.empty())
	{
		text.pop_back();
	}
}

static size_t countCodepoints(const std::string& text)
{
	size_t count = 0;
	for (char c : text)
	{
		if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
		{
			count++;
		}
	}

	return count;
}

static std::string bullets(size_t count)
{
	std::string result;
	result.reserve(count * 3);
	for (size_t i = 0; i < count; i++)
	{
		result += "\xE2\x80\xA2";
	}

	return result;
}

void Ui::beginFrame()
{
	hot = false;
	cursor = MOUSE_CURSOR_DEFAULT;
	if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
	{
		pressOrigin = GetMousePosition();
	}
}

void Ui::endFrame()
{
	if (cursor != appliedCursor)
	{
		SetMouseCursor(cursor);
		appliedCursor = cursor;
	}
}

bool Ui::isHot()
{
	return hot;
}

void Ui::setBlocked(bool value)
{
	blocked = value;
}

void Ui::fillRounded(Rectangle rect, float radius, Color color)
{
	const float shortest = rect.width < rect.height ? rect.width : rect.height;
	if (radius <= 0.0f || shortest <= 0.0f)
	{
		DrawRectangleRec(rect, color);
		return;
	}

	const float roundness = radius * 2.0f / shortest;
	DrawRectangleRounded(rect, roundness > 1.0f ? 1.0f : roundness, 12, color);
}

void Ui::strokeRounded(Rectangle rect, float radius, float thickness, Color color)
{
	const float shortest = rect.width < rect.height ? rect.width : rect.height;
	if (shortest <= 0.0f)
	{
		return;
	}

	const float roundness = radius * 2.0f / shortest;
	DrawRectangleRoundedLinesEx(rect, roundness > 1.0f ? 1.0f : roundness, 12, thickness, color);
}

void Ui::drawImage(const Texture2D& texture, Rectangle rect, Color tint)
{
	const Rectangle source = {0.0f, 0.0f, static_cast<float>(texture.width), static_cast<float>(texture.height)};
	DrawTexturePro(texture, source, rect, Vector2{0.0f, 0.0f}, 0.0f, tint);
}

void Ui::drawText(Skin& skin, const std::string& text, Vector2 position, int size, Color color)
{
	DrawTextEx(skin.font(size), text.c_str(), Vector2{std::floor(position.x), std::floor(position.y)}, static_cast<float>(size), 0.0f, color);
}

Vector2 Ui::measureText(Skin& skin, const std::string& text, int size)
{
	return MeasureTextEx(skin.font(size), text.c_str(), static_cast<float>(size), 0.0f);
}

void Ui::drawTextCentered(Skin& skin, const std::string& text, Rectangle rect, int size, Color color)
{
	const Vector2 measured = measureText(skin, text, size);
	drawText(skin, text, Vector2{rect.x + (rect.width - measured.x) / 2.0f, rect.y + (rect.height - measured.y) / 2.0f}, size, color);
}

std::string Ui::fitText(Skin& skin, const std::string& text, int size, float maxWidth)
{
	if (measureText(skin, text, size).x <= maxWidth)
	{
		return text;
	}

	std::string result = text;
	while (!result.empty() && measureText(skin, result + "\xE2\x80\xA6", size).x > maxWidth)
	{
		removeLastCodepoint(result);
	}

	return result + "\xE2\x80\xA6";
}

std::vector<std::string> Ui::wrapText(Skin& skin, const std::string& text, int size, float maxWidth)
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

		std::string paragraph = text.substr(start, end - start);
		if (!paragraph.empty() && paragraph.back() == '\r')
		{
			paragraph.pop_back();
		}

		std::string line;
		size_t wordStart = 0;
		while (wordStart <= paragraph.size())
		{
			size_t wordEnd = paragraph.find(' ', wordStart);
			if (wordEnd == std::string::npos)
			{
				wordEnd = paragraph.size();
			}

			const std::string word = paragraph.substr(wordStart, wordEnd - wordStart);
			const std::string candidate = line.empty() ? word : line + " " + word;
			if (!line.empty() && measureText(skin, candidate, size).x > maxWidth)
			{
				lines.push_back(line);
				line = word;
			}
			else
			{
				line = candidate;
			}

			wordStart = wordEnd + 1;
		}

		lines.push_back(line);
		start = end + 1;
	}

	return lines;
}

void Ui::panel(Skin& skin, const std::string& name, Rectangle rect)
{
	if (rect.width <= 0.0f)
	{
		return;
	}

	const Texture2D* image = skin.texture(name);
	if (image != nullptr)
	{
		drawImage(*image, rect, WHITE);
		return;
	}

	fillRounded(rect, 10.0f, skin.theme.panel);
	strokeRounded(rect, 10.0f, 1.0f, skin.theme.border);
}

static void drawGlyph(const std::string& glyph, Rectangle rect, Color color, Color background)
{
	const Vector2 center = {rect.x + rect.width / 2.0f, rect.y + rect.height / 2.0f};
	if (glyph == "close")
	{
		DrawLineEx(Vector2{center.x - 5.0f, center.y - 5.0f}, Vector2{center.x + 5.0f, center.y + 5.0f}, 1.8f, color);
		DrawLineEx(Vector2{center.x + 5.0f, center.y - 5.0f}, Vector2{center.x - 5.0f, center.y + 5.0f}, 1.8f, color);
	}
	else if (glyph == "minimize")
	{
		DrawLineEx(Vector2{center.x - 6.0f, center.y + 1.0f}, Vector2{center.x + 6.0f, center.y + 1.0f}, 1.6f, color);
	}
	else if (glyph == "sun")
	{
		DrawPolyLinesEx(center, 4, 5.0f, 0.0f, 1.4f, color);
		for (int i = 0; i < 8; i++)
		{
			const float angle = static_cast<float>(i) * PI / 4.0f;
			DrawLineEx(Vector2{center.x + std::cos(angle) * 7.5f, center.y + std::sin(angle) * 7.5f}, Vector2{center.x + std::cos(angle) * 10.0f, center.y + std::sin(angle) * 10.0f}, 1.5f, color);
		}
	}
	else if (glyph == "moon")
	{
		DrawCircleV(center, 7.0f, color);
		DrawCircleV(Vector2{center.x + 4.0f, center.y - 3.0f}, 6.0f, background);
	}
}

static void drawActionLabel(Skin& skin, const std::string& name, const std::string& caption, Rectangle rect, int size, Color color)
{
	const bool play = name == "Start";
	if ((!play && name != "Repair") || rect.width < 64.0f || rect.height < 24.0f)
	{
		Ui::drawTextCentered(skin, Ui::fitText(skin, caption, size, rect.width - 12.0f), rect, size, color);
		return;
	}

	const std::string label = Ui::fitText(skin, caption, size, rect.width - 48.0f);
	const Vector2 labelSize = Ui::measureText(skin, label, size);
	const float labelX = rect.x + (rect.width - labelSize.x + 24.0f) / 2.0f;
	const Vector2 icon = {labelX - 16.0f, rect.y + rect.height / 2.0f};
	if (play)
	{
		DrawTriangle(Vector2{icon.x - 5.0f, icon.y - 7.0f}, Vector2{icon.x - 5.0f, icon.y + 7.0f}, Vector2{icon.x + 7.0f, icon.y}, color);
	}
	else
	{
		DrawRing(icon, 5.0f, 6.5f, 0.0f, 315.0f, 18, color);
		DrawLineEx(Vector2{icon.x + 5.0f, icon.y - 8.0f}, Vector2{icon.x + 5.0f, icon.y - 4.0f}, 1.5f, color);
		DrawLineEx(Vector2{icon.x + 1.0f, icon.y - 4.0f}, Vector2{icon.x + 5.0f, icon.y - 4.0f}, 1.5f, color);
	}

	Ui::drawText(skin, label, Vector2{labelX, rect.y + (rect.height - labelSize.y) / 2.0f}, size, color);
}

bool Ui::button(Skin& skin, const std::string& name, Rectangle rect, const std::string& caption, ButtonStyle style, bool enabled)
{
	if (rect.width <= 0.0f)
	{
		return false;
	}

	const bool hover = enabled && hovered(rect);
	if (hover)
	{
		markHot(MOUSE_CURSOR_POINTING_HAND);
	}

	const bool pressed = hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
	const bool clicked = hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(pressOrigin, rect);
	const Theme& theme = skin.theme;

	const Texture2D* normal = skin.texture(name + "Normal");
	if (normal != nullptr)
	{
		const Texture2D* image = normal;
		Color tint = WHITE;
		if (!enabled)
		{
			const Texture2D* disabled = skin.texture(name + "Disabled");
			if (disabled != nullptr)
			{
				image = disabled;
			}
			else
			{
				tint = Color{160, 160, 160, 200};
			}
		}
		else if (pressed)
		{
			const Texture2D* down = skin.texture(name + "Pressed");
			const Texture2D* over = skin.texture(name + "Over");
			image = down != nullptr ? down : (over != nullptr ? over : normal);
		}
		else if (hover)
		{
			const Texture2D* over = skin.texture(name + "Over");
			image = over != nullptr ? over : normal;
		}

		drawImage(*image, rect, tint);
		return clicked;
	}

	switch (style)
	{
		case ButtonStyle::Primary:
		{
			Color fill = enabled ? theme.accent : theme.border;
			if (pressed)
			{
				fill = mix(fill, BLACK, 0.15f);
			}
			else if (hover)
			{
				fill = mix(fill, WHITE, 0.12f);
			}

			fillRounded(rect, 8.0f, fill);
			const Color ink = enabled ? theme.accentText : theme.textDim;
			const bool play = name == "Start" && rect.width >= 64.0f && rect.height >= 24.0f;
			if (play)
			{
				const Rectangle trim = {rect.x + 5.0f, rect.y + 5.0f, rect.width - 10.0f, rect.height - 10.0f};
				strokeRounded(trim, 5.0f, 1.0f, mix(fill, ink, 0.36f));
			}

			const int size = static_cast<int>(rect.height * (play ? 0.64f : 0.45f));
			drawActionLabel(skin, name, caption, rect, size < 14 ? 14 : (size > 30 ? 30 : size), ink);
			break;
		}
		case ButtonStyle::Secondary:
		{
			Color fill = theme.panel;
			if (pressed)
			{
				fill = mix(theme.panel, theme.border, 0.9f);
			}
			else if (hover)
			{
				fill = mix(theme.panel, theme.border, 0.5f);
			}

			fillRounded(rect, 8.0f, fill);
			strokeRounded(rect, 8.0f, 1.0f, hover ? theme.accent : theme.border);
			const int size = static_cast<int>(rect.height * 0.66f);
			drawActionLabel(skin, name, caption, rect, size < 14 ? 14 : (size > 20 ? 20 : size), enabled ? theme.text : theme.textDim);
			break;
		}
		case ButtonStyle::Icon:
		{
			const bool danger = caption == "close";
			Color fill = theme.background;
			if (hover)
			{
				fill = danger ? mix(theme.background, theme.error, 0.15f) : mix(theme.background, theme.border, 0.8f);
			}

			fillRounded(rect, 6.0f, fill);
			strokeRounded(rect, 6.0f, 1.0f, hover ? (danger ? theme.error : theme.accent) : theme.border);
			const Color glyphColor = hover ? (danger ? theme.error : theme.accent) : theme.textDim;
			drawGlyph(caption, rect, glyphColor, fill);
			break;
		}
		case ButtonStyle::Link:
		{
			const Color color = hover ? theme.accent : theme.textDim;
			const Vector2 measured = measureText(skin, caption, 14);
			const Vector2 position = {rect.x + (rect.width - measured.x) / 2.0f, rect.y + (rect.height - measured.y) / 2.0f};
			drawText(skin, caption, position, 14, color);
			if (hover)
			{
				DrawLineEx(Vector2{position.x, position.y + measured.y}, Vector2{position.x + measured.x, position.y + measured.y}, 1.0f, color);
			}

			break;
		}
		default:
		{
			break;
		}
	}

	return clicked;
}

void Ui::textField(Skin& skin, TextField& field, Rectangle rect, const std::string& placeholder)
{
	if (rect.width <= 0.0f)
	{
		field.focused = false;
		return;
	}

	const bool hover = hovered(rect);
	if (hover)
	{
		markHot(MOUSE_CURSOR_IBEAM);
	}

	if (!blocked && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
	{
		field.focused = hover;
	}

	if (field.focused && !blocked)
	{
		int codepoint = GetCharPressed();
		while (codepoint > 0)
		{
			if (codepoint >= 32 && field.text.size() < 512)
			{
				int length = 0;
				const char* encoded = CodepointToUTF8(codepoint, &length);
				field.text.append(encoded, static_cast<size_t>(length));
			}

			codepoint = GetCharPressed();
		}

		if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE))
		{
			removeLastCodepoint(field.text);
		}

		const bool control = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
		if (control && IsKeyPressed(KEY_V))
		{
			const char* clipboard = GetClipboardText();
			if (clipboard != nullptr)
			{
				for (const char* c = clipboard; *c != '\0' && field.text.size() < 512; c++)
				{
					if (static_cast<unsigned char>(*c) >= 32)
					{
						field.text += *c;
					}
				}
			}
		}
	}

	const Theme& theme = skin.theme;
	const Texture2D* focusedImage = skin.texture("TextBoxFocused");
	const Texture2D* image = skin.texture("TextBox");
	if (field.focused && focusedImage != nullptr)
	{
		drawImage(*focusedImage, rect, WHITE);
	}
	else if (image != nullptr)
	{
		drawImage(*image, rect, WHITE);
	}
	else
	{
		fillRounded(rect, 8.0f, mix(theme.panel, theme.background, 0.5f));
		strokeRounded(rect, 8.0f, field.focused ? 1.5f : 1.0f, field.focused ? theme.accent : (hover ? theme.textDim : theme.border));
	}

	const int size = 16;
	const float padding = 12.0f;
	const std::string display = field.masked ? bullets(countCodepoints(field.text)) : field.text;

	const float innerWidth = rect.width - padding * 2.0f;
	const float textWidth = measureText(skin, display, size).x;
	const float offset = textWidth > innerWidth ? innerWidth - textWidth : 0.0f;
	const float textY = rect.y + (rect.height - static_cast<float>(size)) / 2.0f;

	BeginScissorMode(static_cast<int>(rect.x + padding), static_cast<int>(rect.y), static_cast<int>(innerWidth + 2.0f), static_cast<int>(rect.height));
	if (display.empty())
	{
		drawText(skin, placeholder, Vector2{rect.x + padding, textY}, size, theme.textDim);
	}
	else
	{
		drawText(skin, display, Vector2{rect.x + padding + offset, textY}, size, theme.text);
	}

	if (field.focused && std::fmod(GetTime(), 1.0) < 0.55)
	{
		const float caretX = rect.x + padding + offset + (display.empty() ? 0.0f : textWidth) + 1.0f;
		DrawLineEx(Vector2{caretX, textY - 1.0f}, Vector2{caretX, textY + static_cast<float>(size) + 1.0f}, 1.5f, theme.accent);
	}

	EndScissorMode();
}

bool Ui::checkBox(Skin& skin, Rectangle rect, const std::string& label, bool& value)
{
	if (rect.width <= 0.0f)
	{
		return false;
	}

	const bool hover = hovered(rect);
	if (hover)
	{
		markHot(MOUSE_CURSOR_POINTING_HAND);
	}

	const bool clicked = hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(pressOrigin, rect);
	if (clicked)
	{
		value = !value;
	}

	const Theme& theme = skin.theme;
	const float boxSize = rect.height < 18.0f ? rect.height : 18.0f;
	const Rectangle box = {rect.x, rect.y + (rect.height - boxSize) / 2.0f, boxSize, boxSize};
	const Texture2D* image = skin.texture(value ? "CheckBoxOn" : "CheckBoxOff");
	if (image != nullptr)
	{
		drawImage(*image, box, WHITE);
	}
	else if (value)
	{
		fillRounded(box, 4.0f, theme.accent);
		DrawLineEx(Vector2{box.x + boxSize * 0.24f, box.y + boxSize * 0.52f}, Vector2{box.x + boxSize * 0.43f, box.y + boxSize * 0.70f}, 2.0f, theme.accentText);
		DrawLineEx(Vector2{box.x + boxSize * 0.43f, box.y + boxSize * 0.70f}, Vector2{box.x + boxSize * 0.77f, box.y + boxSize * 0.30f}, 2.0f, theme.accentText);
	}
	else
	{
		strokeRounded(box, 4.0f, 1.5f, hover ? theme.accent : theme.textDim);
	}

	const Vector2 measured = measureText(skin, label, 15);
	drawText(skin, label, Vector2{rect.x + boxSize + 10.0f, rect.y + (rect.height - measured.y) / 2.0f}, 15, hover ? theme.text : theme.textDim);
	return clicked;
}

void Ui::progressBar(Skin& skin, Rectangle rect, float fraction)
{
	if (rect.width <= 0.0f)
	{
		return;
	}

	fraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
	const Theme& theme = skin.theme;
	const Texture2D* back = skin.texture("ProgressBack");
	const Texture2D* fill = skin.texture("ProgressFill");
	const Texture2D* marker = skin.texture("ProgressMarker");
	if (back != nullptr)
	{
		drawImage(*back, rect, WHITE);
	}
	else
	{
		fillRounded(rect, rect.height / 2.0f, mix(theme.panel, theme.border, 0.6f));
	}

	const float filled = rect.width * fraction;
	if (fill != nullptr)
	{
		// The fill image is cropped, not stretched, so its texture stays put while the bar grows.
		const Rectangle source = {0.0f, 0.0f, static_cast<float>(fill->width) * fraction, static_cast<float>(fill->height)};
		DrawTexturePro(*fill, source, Rectangle{rect.x, rect.y, filled, rect.height}, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
	}
	else if (fraction > 0.0f)
	{
		fillRounded(Rectangle{rect.x, rect.y, filled > rect.height ? filled : rect.height, rect.height}, rect.height / 2.0f, theme.accent);
	}

	if (marker != nullptr && fraction > 0.0f && fraction < 1.0f)
	{
		drawImage(*marker, Rectangle{rect.x + filled, rect.y, static_cast<float>(marker->width), rect.height}, WHITE);
	}
}

void Ui::windowDrag(bool enabled)
{
	if (dragging)
	{
		if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
		{
			dragging = false;
			return;
		}

		const Vector2 mouse = GetMousePosition();
		const Vector2 position = GetWindowPosition();
		SetWindowPosition(static_cast<int>(position.x + mouse.x - dragOffset.x), static_cast<int>(position.y + mouse.y - dragOffset.y));
		return;
	}

	if (enabled && !hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
	{
		dragging = true;
		dragOffset = GetMousePosition();
	}
}
