#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

#include <raylib.h>

#include "PackageBuilder.h"
#include "Platform.h"
#include "Skin.h"
#include "Utility.h"
#include "Widgets.h"

static const char* UPLOAD_HINT = "Upload version.txt, filelist.txt and the zips folder to the update URL.";

static int runCommandLine(const char* source, const char* output, const char* version)
{
	PackageBuilder builder;
	const std::string error = builder.start(std::filesystem::path(source), std::filesystem::path(output), version);
	if (!error.empty())
	{
		std::cerr << error << "\n";
		return 1;
	}

	int reported = -1;
	while (builder.busy())
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		const int done = builder.doneFiles();
		if (done != reported)
		{
			std::cout << "\r" << done << " / " << builder.totalFiles() << std::flush;
			reported = done;
		}
	}

	std::cout << "\n";
	if (!builder.succeeded())
	{
		std::cerr << builder.lastError() << "\n";
		return 1;
	}

	std::cout << "Done. " << UPLOAD_HINT << "\n";
	return 0;
}

static void keepDigits(std::string& text)
{
	std::string digits;
	for (char c : text)
	{
		if (c >= '0' && c <= '9')
		{
			digits += c;
		}
	}

	text = digits;
}

static int runWindow()
{
	Skin skin;
	skin.load(Platform::executablePath().parent_path() / "Skins" / "Default");
	bool dark = skin.darkByDefault;
	skin.applyTheme(dark);

	const float width = 640.0f;
	const float height = 372.0f;
	SetTraceLogLevel(LOG_WARNING);
	unsigned int flags = FLAG_WINDOW_UNDECORATED | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT;
	if (skin.transparent)
	{
		flags |= FLAG_WINDOW_TRANSPARENT;
	}

	SetConfigFlags(flags);
	InitWindow(static_cast<int>(width), static_cast<int>(height), "Package Creator");
	SetExitKey(KEY_NULL);
	SetTargetFPS(60);
	const Image icon = skin.icon();
	if (icon.data != nullptr)
	{
		SetWindowIcon(icon);
		UnloadImage(icon);
	}

	const float radius = skin.transparent ? skin.cornerRadius : 0.0f;
	const Rectangle sourceRect = {24, 86, 480, 40};
	const Rectangle outputRect = {24, 162, 480, 40};
	const Rectangle versionRect = {24, 238, 160, 40};
	TextField source;
	TextField output;
	TextField version;
	source.focused = true;
	PackageBuilder builder;
	std::string status = "Select the game folder and an empty output folder, or drop folders on the fields.";
	bool statusError = false;
	bool wasBusy = false;
	std::filesystem::path lastOutput;
	bool quit = false;

	while (!quit)
	{
		if (WindowShouldClose())
		{
			quit = true;
		}

		const bool busy = builder.busy();
		if (wasBusy && !busy)
		{
			statusError = !builder.succeeded();
			status = statusError ? builder.lastError() : "Done: " + std::to_string(builder.totalFiles()) + " files. " + UPLOAD_HINT;
		}

		wasBusy = busy;

		if (IsFileDropped())
		{
			const FilePathList dropped = LoadDroppedFiles();
			if (dropped.count > 0 && !busy)
			{
				const Vector2 mouse = GetMousePosition();
				TextField& target = mouse.y >= outputRect.y - 30.0f && mouse.y <= outputRect.y + outputRect.height ? output : source;
				target.text = dropped.paths[0];
			}

			UnloadDroppedFiles(dropped);
		}

		if (IsKeyPressed(KEY_TAB))
		{
			const bool toOutput = source.focused;
			const bool toVersion = output.focused;
			source.focused = !toOutput && !toVersion;
			output.focused = toOutput;
			version.focused = toVersion;
		}

		const Theme& theme = skin.theme;
		BeginDrawing();
		ClearBackground(BLANK);
		Ui::beginFrame();
		Ui::fillRounded(Rectangle{0, 0, width, height}, radius, theme.background);
		Ui::strokeRounded(Rectangle{0.5f, 0.5f, width - 1.0f, height - 1.0f}, radius, 1.0f, theme.border);
		Ui::fillRounded(Rectangle{28, 19, 4, 20}, 2.0f, theme.accent);
		Ui::drawText(skin, "Package Creator", Vector2{42, 17}, 20, theme.text);

		if (Ui::button(skin, "Theme", Rectangle{width - 132, 12, 36, 30}, dark ? "sun" : "moon", ButtonStyle::Icon, true))
		{
			dark = !dark;
			skin.applyTheme(dark);
		}

		if (Ui::button(skin, "Minimize", Rectangle{width - 92, 12, 36, 30}, "minimize", ButtonStyle::Icon, true))
		{
			MinimizeWindow();
		}

		if (Ui::button(skin, "Close", Rectangle{width - 52, 12, 36, 30}, "close", ButtonStyle::Icon, true))
		{
			builder.cancel();
			quit = true;
		}

		Ui::drawText(skin, "Game folder", Vector2{sourceRect.x, sourceRect.y - 22}, 14, theme.textDim);
		Ui::textField(skin, source, sourceRect, "Folder with the game files");
		if (Ui::button(skin, "Browse", Rectangle{514, sourceRect.y, 102, 40}, "Browse...", ButtonStyle::Secondary, !busy))
		{
			const std::string picked = Platform::pickFolder("Select the game folder");
			source.text = picked.empty() ? source.text : picked;
		}

		Ui::drawText(skin, "Output folder", Vector2{outputRect.x, outputRect.y - 22}, 14, theme.textDim);
		Ui::textField(skin, output, outputRect, "Empty folder for the update files");
		if (Ui::button(skin, "Browse", Rectangle{514, outputRect.y, 102, 40}, "Browse...", ButtonStyle::Secondary, !busy))
		{
			const std::string picked = Platform::pickFolder("Select an empty output folder");
			output.text = picked.empty() ? output.text : picked;
		}

		Ui::drawText(skin, "Version", Vector2{versionRect.x, versionRect.y - 22}, 14, theme.textDim);
		Ui::textField(skin, version, versionRect, "1");
		keepDigits(version.text);

		const bool generateClicked = Ui::button(skin, "Generate", Rectangle{456, versionRect.y, 160, 40}, "Generate", ButtonStyle::Primary, !busy);
		const bool enterPressed = !busy && IsKeyPressed(KEY_ENTER);
		if (generateClicked || enterPressed)
		{
			lastOutput = std::filesystem::u8path(trim(output.text));
			status = builder.start(std::filesystem::u8path(trim(source.text)), lastOutput, version.text);
			statusError = !status.empty();
		}

		if (!busy && builder.succeeded() && Ui::button(skin, "Link", Rectangle{196, versionRect.y, 120, 40}, "Open output folder", ButtonStyle::Link, true))
		{
			Platform::openUrl(std::filesystem::absolute(lastOutput).u8string());
		}

		float progress = 0.0f;
		std::string detail;
		std::string line = status;
		Color lineColor = statusError ? theme.error : (builder.succeeded() ? theme.success : theme.textDim);
		if (busy)
		{
			const int total = builder.totalFiles();
			const int done = builder.doneFiles();
			progress = total > 0 ? static_cast<float>(done) / static_cast<float>(total) : 0.0f;
			line = "Packaging  " + builder.currentFile();
			lineColor = theme.textDim;
			detail = std::to_string(done) + " / " + std::to_string(total);
		}
		else if (builder.succeeded())
		{
			progress = 1.0f;
		}

		const float detailWidth = detail.empty() ? 0.0f : Ui::measureText(skin, detail, 14).x;
		Ui::drawText(skin, Ui::fitText(skin, line, 14, 592.0f - detailWidth - 16.0f), Vector2{24, 304}, 14, lineColor);
		if (!detail.empty())
		{
			Ui::drawText(skin, detail, Vector2{616.0f - detailWidth, 304}, 14, theme.textDim);
		}

		Ui::progressBar(skin, Rectangle{24, 332, 592, 10}, progress);
		Ui::windowDrag(true);
		Ui::endFrame();
		EndDrawing();
	}

	skin.unload();
	CloseWindow();
	return 0;
}

int main(int argc, char** argv)
{
	Platform::initialize();
	if (argc == 1)
	{
		return runWindow();
	}

	Platform::attachConsole();
	if (argc != 4)
	{
		std::cout << "Usage: PackageCreator [<game folder> <empty output folder> <version>]\n";
		std::cout << "Without arguments the window opens.\n";
		return 1;
	}

	return runCommandLine(argv[1], argv[2], argv[3]);
}
