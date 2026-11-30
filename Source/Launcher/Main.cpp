#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <raylib.h>

#include "Ini.h"
#include "Platform.h"
#include "Skin.h"
#include "Updater.h"
#include "Utility.h"
#include "Widgets.h"

struct Link
{
	std::string caption;
	std::string url;
};

struct NewsFeed
{
	std::mutex mutex;
	std::string text;
	bool ready = false;
};

struct GameSettings
{
	std::string executable;
	std::string workingDirectory;
	std::string arguments;
	std::string linuxRunner;
};

static std::vector<Link> readLinks(const Ini& config)
{
	std::vector<Link> links;
	for (int i = 1; i <= 9; i++)
	{
		const std::string value = config.get("Links", "Link" + std::to_string(i), "");
		const size_t separator = value.find('|');
		if (separator == std::string::npos)
		{
			continue;
		}

		const std::string url = trim(value.substr(separator + 1));
		if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0)
		{
			continue;
		}

		links.push_back(Link{trim(value.substr(0, separator)), url});
	}

	return links;
}

static void startNewsDownload(const std::shared_ptr<NewsFeed>& news, const std::string& url)
{
	std::thread([news, url]()
	{
		std::string body;
		const bool success = Platform::httpGet(url, [&body](const char* data, size_t size)
		{
			body.append(data, size);
			return body.size() < 1024 * 1024;
		});
		std::lock_guard<std::mutex> lock(news->mutex);
		news->text = success ? decodeText(body) : std::string();
		news->ready = true;
	}).detach();
}

// Returns an error message, or an empty string when the game started.
static std::string launchGame(const std::filesystem::path& installDirectory, const GameSettings& game, const std::string& account, const std::string& password, const Ini& config)
{
	// Native separators: some programs (cmd.exe for one) misread forward slashes in their own path as switches.
	const std::filesystem::path executable = (installDirectory / std::filesystem::u8path(game.executable)).make_preferred();
	const std::filesystem::path workingDirectory = (game.workingDirectory.empty() ? executable.parent_path() : installDirectory / std::filesystem::u8path(game.workingDirectory)).make_preferred();
	std::error_code ignored;
	if (!std::filesystem::is_regular_file(executable, ignored))
	{
		return config.get("Text", "GameMissing", "Game executable not found:") + " " + game.executable;
	}

	// Placeholders are replaced per argument, so a password with spaces stays one argument.
	std::vector<std::string> arguments;
	const std::vector<std::string> tokens = splitArguments(game.arguments);
	for (const std::string& token : tokens)
	{
		arguments.push_back(replaceAll(replaceAll(token, "{account}", account), "{password}", password));
	}

	std::filesystem::path program = executable;
#ifndef _WIN32
	if (!game.linuxRunner.empty())
	{
		arguments.insert(arguments.begin(), executable.string());
		program = game.linuxRunner;
	}

#endif

	if (!Platform::launch(program, arguments, workingDirectory))
	{
		return config.get("Text", "GameFailed", "Could not start the game.");
	}

	return std::string();
}

static void saveSettings(Ini& settings, const std::filesystem::path& path, bool remember, bool savePassword, const std::string& account, const std::string& password, bool dark)
{
	settings.set("Player", "Remember", remember ? "true" : "false");
	settings.set("Player", "Account", remember ? account : "");
	settings.set("Player", "Password", remember && savePassword && !password.empty() ? Platform::protect(password) : "");
	settings.set("Player", "Theme", dark ? "Dark" : "Light");
	if (settings.save(path))
	{
		std::error_code ignored;
		std::filesystem::permissions(path, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, std::filesystem::perm_options::replace, ignored);
	}
}

static std::string formatSize(uint64_t bytes)
{
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
	return buffer;
}

static void drawLogo(Skin& skin, Rectangle rect, const std::string& title)
{
	if (rect.width <= 0.0f)
	{
		return;
	}

	const Texture2D* logo = skin.texture("Logo");
	if (logo != nullptr)
	{
		const float scale = rect.height / static_cast<float>(logo->height) < rect.width / static_cast<float>(logo->width) ? rect.height / static_cast<float>(logo->height) : rect.width / static_cast<float>(logo->width);
		Ui::drawImage(*logo, Rectangle{rect.x, rect.y + (rect.height - logo->height * scale) / 2.0f, logo->width * scale, logo->height * scale}, WHITE);
		return;
	}

	const Vector2 center = {rect.x + 16.0f, rect.y + rect.height / 2.0f};
	DrawPolyLinesEx(center, 4, 16.0f, 0.0f, 1.0f, skin.theme.accent);
	DrawPoly(center, 4, 9.0f, 0.0f, skin.theme.accent);
	DrawPoly(center, 4, 4.0f, 0.0f, skin.theme.background);
	const Vector2 measured = Ui::measureText(skin, title, 29);
	Ui::drawText(skin, Ui::fitText(skin, title, 29, rect.width - 44.0f), Vector2{rect.x + 44.0f, rect.y + (rect.height - measured.y) / 2.0f}, 29, skin.theme.text);
}

static void drawArtwork(Skin& skin, const Texture2D& artwork, Rectangle rect)
{
	const float scale = std::max(rect.width / artwork.width, rect.height / artwork.height);
	const Rectangle crop = {(artwork.width - rect.width / scale) / 2.0f, (artwork.height - rect.height / scale) / 2.0f, rect.width / scale, rect.height / scale};
	DrawTexturePro(artwork, crop, rect, Vector2{}, 0.0f, WHITE);
	DrawRectangleLinesEx(rect, 1.0f, Fade(skin.theme.accent, 0.55f));
}

static void drawNews(Skin& skin, Rectangle rect, const Texture2D* artwork, const std::string& heading, const std::vector<std::string>& lines, float& scroll)
{
	if (rect.width <= 0.0f)
	{
		return;
	}

	Ui::panel(skin, "NewsPanel", rect);
	const float lineHeight = 22.0f;
	float headerY = rect.y + 15.0f;
	if (artwork != nullptr && rect.width > 40.0f && rect.height >= 180.0f)
	{
		const float imageWidth = rect.width - 20.0f;
		const float imageHeight = std::min(imageWidth / 3.0f, rect.height - 84.0f - lineHeight);
		const Rectangle image = {rect.x + 10.0f, rect.y + 10.0f, imageWidth, imageHeight};
		drawArtwork(skin, *artwork, image);
		headerY = image.y + image.height + 17.0f;
	}

	Ui::drawText(skin, Ui::fitText(skin, heading, 23, rect.width - 40.0f), Vector2{rect.x + 20.0f, headerY}, 23, skin.theme.text);
	DrawLineEx(Vector2{rect.x + 20.0f, headerY + 31.0f}, Vector2{rect.x + rect.width - 20.0f, headerY + 31.0f}, 1.0f, skin.theme.border);

	const Rectangle area = {rect.x + 20.0f, headerY + 37.0f, rect.width - 40.0f, rect.y + rect.height - headerY - 53.0f};
	if (area.width <= 0.0f || area.height <= 0.0f)
	{
		return;
	}

	const float contentHeight = lineHeight * static_cast<float>(lines.size());
	const float maxScroll = contentHeight > area.height ? contentHeight - area.height : 0.0f;
	if (CheckCollisionPointRec(GetMousePosition(), area))
	{
		scroll -= GetMouseWheelMove() * lineHeight * 3.0f;
	}

	scroll = scroll < 0.0f ? 0.0f : (scroll > maxScroll ? maxScroll : scroll);

	BeginScissorMode(static_cast<int>(area.x), static_cast<int>(area.y), static_cast<int>(area.width), static_cast<int>(area.height));
	float y = area.y - scroll;
	for (const std::string& line : lines)
	{
		if (y + lineHeight >= area.y && y <= area.y + area.height)
		{
			// Lines starting with "# " are headings.
			if (line.rfind("# ", 0) == 0)
			{
				Ui::drawText(skin, line.substr(2), Vector2{area.x, y}, 17, skin.theme.accent);
			}
			else
			{
				Ui::drawText(skin, line, Vector2{area.x, y + 1.0f}, 15, skin.theme.textDim);
			}
		}

		y += lineHeight;
	}

	EndScissorMode();
	if (maxScroll > 0.0f)
	{
		const float thumbHeight = std::clamp(area.height * area.height / contentHeight, std::min(16.0f, area.height), area.height);
		const float thumbY = area.y + (area.height - thumbHeight) * scroll / maxScroll;
		const float trackX = area.x + area.width + 8.0f;
		Ui::fillRounded(Rectangle{trackX, area.y, 3.0f, area.height}, 1.5f, skin.theme.border);
		Ui::fillRounded(Rectangle{trackX, thumbY, 3.0f, thumbHeight}, 1.5f, skin.theme.accent);
	}
}

int main(int argc, char** argv)
{
	Platform::initialize();
	const std::filesystem::path executable = Platform::executablePath();
	const std::filesystem::path installDirectory = executable.parent_path();
	bool repairRequested = argc > 1 && std::string(argv[1]) == "--repair";

	// Leftover from a self update. The previous process may still be exiting, so retry for a few seconds.
	std::filesystem::path oldExecutable = executable;
	oldExecutable += ".old";
	std::error_code ignored;
	if (std::filesystem::exists(oldExecutable, ignored))
	{
		std::thread([oldExecutable]()
		{
			for (int attempt = 0; attempt < 20; attempt++)
			{
				std::error_code error;
				if (std::filesystem::remove(oldExecutable, error) || !error)
				{
					return;
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(250));
			}

		}).detach();
	}

	Ini config;
	config.load(installDirectory / "Launcher.ini");
	const std::filesystem::path settingsPath = installDirectory / "LauncherSettings.ini";
	Ini settings;
	settings.load(settingsPath);

	const std::string title = config.get("Launcher", "Title", "Game Launcher");
	const bool closeOnLaunch = config.getBool("Launcher", "CloseOnLaunch", true);
	const GameSettings game = {config.get("Game", "Executable", "bin/Game.exe"), config.get("Game", "WorkingDirectory", ""), config.get("Game", "Arguments", ""), config.get("Game", "LinuxRunner", "wine")};
	const bool savePassword = config.getBool("Game", "AllowSavePassword", true);
	const bool needsAccount = game.arguments.find("{account}") != std::string::npos;
	const bool needsPassword = game.arguments.find("{password}") != std::string::npos;
	const bool showCredentials = config.getBool("Game", "ShowCredentials", false);
	const bool showAccount = showCredentials || needsAccount;
	const bool showPassword = showCredentials || needsPassword;
	const std::vector<Link> links = readLinks(config);

	Skin skin;
	skin.load(installDirectory / "Skins" / std::filesystem::u8path(config.get("Launcher", "Skin", "Default")));
	bool dark = skin.darkByDefault;
	if (skin.allowThemeToggle && settings.has("Player", "Theme"))
	{
		dark = toLower(settings.get("Player", "Theme", "Dark")) != "light";
	}

	skin.applyTheme(dark);

	bool remember = settings.getBool("Player", "Remember", false);
	TextField account;
	TextField password;
	password.masked = true;
	if (remember)
	{
		account.text = settings.get("Player", "Account", "");
		password.text = savePassword ? Platform::unprotect(settings.get("Player", "Password", "")) : "";
	}

	account.focused = showAccount && account.text.empty();
	password.focused = showPassword && !account.focused && password.text.empty();

	std::unique_ptr<Updater> updater;
	const std::string updateUrl = config.get("Update", "Url", "");
	if (!updateUrl.empty())
	{
		updater = std::make_unique<Updater>(updateUrl, config.get("Update", "PackageFolder", "zips"), config.get("Update", "PackageExtension", ".zip"), installDirectory, executable, config.getInt("Update", "Threads", 4), config.getBool("Update", "SelfUpdate", true));
		updater->start(repairRequested);
	}

	std::shared_ptr<NewsFeed> news = std::make_shared<NewsFeed>();
	const std::string newsUrl = config.get("Update", "NewsUrl", "");
	if (!newsUrl.empty())
	{
		startNewsDownload(news, newsUrl);
	}

	SetTraceLogLevel(LOG_WARNING);
	unsigned int flags = FLAG_WINDOW_UNDECORATED | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT;
	if (skin.transparent)
	{
		flags |= FLAG_WINDOW_TRANSPARENT;
	}

	SetConfigFlags(flags);
	InitWindow(skin.width, skin.height, title.c_str());
	SetExitKey(KEY_NULL);
	SetTargetFPS(60);
	const Image icon = skin.icon();
	if (icon.data != nullptr)
	{
		SetWindowIcon(icon);
		UnloadImage(icon);
	}

	const float width = static_cast<float>(skin.width);
	const float height = static_cast<float>(skin.height);
	const Rectangle logoRect = skin.rect("Logo", Rectangle{28, 14, 420, 30});
	const Rectangle themeRect = skin.allowThemeToggle ? skin.rect("Theme", Rectangle{width - 132, 12, 36, 30}) : Rectangle{};
	const Rectangle minimizeRect = skin.rect("Minimize", Rectangle{width - 92, 12, 36, 30});
	const Rectangle closeRect = skin.rect("Close", Rectangle{width - 52, 12, 36, 30});
	const Rectangle wideArtworkRect = !showAccount && !showPassword ? skin.rect("WideArtwork", Rectangle{}) : Rectangle{};
	const Texture2D* artwork = skin.texture("NewsArtwork");
	const bool wideLayout = artwork != nullptr && wideArtworkRect.width > 0.0f && wideArtworkRect.height > 0.0f;
	Rectangle newsRect = skin.rect("News", Rectangle{24, 60, 576, 420});
	Rectangle sideRect = skin.rect("SidePanel", Rectangle{616, 60, 320, 420});
	Rectangle sideTitleRect = skin.rect("SideTitle", Rectangle{636, 78, 280, 24});
	const Rectangle accountRect = showAccount ? skin.rect("Account", Rectangle{636, 112, 280, 42}) : Rectangle{};
	const Rectangle passwordRect = showPassword ? skin.rect("Password", Rectangle{636, 166, 280, 42}) : Rectangle{};
	const Rectangle rememberRect = showAccount || showPassword ? skin.rect("Remember", Rectangle{636, 220, 280, 24}) : Rectangle{};
	Rectangle repairRect = updater ? skin.rect("Repair", Rectangle{636, 418, 280, 42}) : Rectangle{};
	const Rectangle statusRect = skin.rect("Status", Rectangle{24, 496, 576, 20});
	const Rectangle progressRect = updater ? skin.rect("Progress", Rectangle{24, 526, 576, 10}) : Rectangle{};
	const Rectangle linksRect = skin.rect("Links", Rectangle{24, 552, 576, 26});
	Rectangle startRect = skin.rect("Start", Rectangle{616, 496, 320, 80});
	if (wideLayout)
	{
		newsRect = skin.rect("WideNews", newsRect);
		sideRect = skin.rect("WideSidePanel", sideRect);
		sideTitleRect = skin.rect("WideSideTitle", sideTitleRect);
		startRect = skin.rect("WideStart", startRect);
		if (updater)
		{
			repairRect = skin.rect("WideRepair", repairRect);
		}
	}

	const std::string sideTitle = needsAccount || needsPassword ? config.get("Text", "SignIn", "Sign in") : (showCredentials ? config.get("Text", "Credentials", "Credentials") : config.get("Text", "SideTitle", ""));
	const std::string sideText = replaceAll(config.get("Text", "SideText", ""), "\\n", "\n");
	std::vector<std::string> newsLines;
	bool newsWrapped = false;
	float newsScroll = 0.0f;
	std::string notice;
	bool confirmExit = false;
	bool quit = false;
	bool restart = false;

	while (!quit)
	{
		if (WindowShouldClose())
		{
			quit = true;
		}

		if (updater && updater->state() == UpdateState::RestartRequired)
		{
			restart = true;
			quit = true;
		}

		if (!newsWrapped && newsRect.width > 0.0f)
		{
			std::lock_guard<std::mutex> lock(news->mutex);
			if (newsUrl.empty() || news->ready)
			{
				const std::string text = news->text.empty() ? config.get("Text", "NoNews", "No news available.") : news->text;
				newsLines = Ui::wrapText(skin, text, 15, newsRect.width - 40.0f);
				newsWrapped = true;
			}
			else
			{
				newsLines = {config.get("Text", "Loading", "Loading...")};
			}
		}

		const bool busy = updater && updater->busy();
		const bool loginFilled = (!needsAccount || !account.text.empty()) && (!needsPassword || !password.text.empty());
		const bool canStart = !busy && loginFilled;
		const Theme& theme = skin.theme;

		BeginDrawing();
		ClearBackground(BLANK);
		Ui::beginFrame();
		Ui::setBlocked(confirmExit);

		const Texture2D* background = skin.texture("Background");
		if (background != nullptr)
		{
			Ui::drawImage(*background, Rectangle{0, 0, width, height}, WHITE);
		}
		else
		{
			Ui::fillRounded(Rectangle{0, 0, width, height}, skin.transparent ? skin.cornerRadius : 0.0f, theme.background);
			Ui::strokeRounded(Rectangle{0.5f, 0.5f, width - 1.0f, height - 1.0f}, skin.transparent ? skin.cornerRadius : 0.0f, 1.0f, theme.border);
		}

		drawLogo(skin, logoRect, title);
		if (Ui::button(skin, "Theme", themeRect, dark ? "sun" : "moon", ButtonStyle::Icon, true))
		{
			dark = !dark;
			skin.applyTheme(dark);
		}

		if (Ui::button(skin, "Minimize", minimizeRect, "minimize", ButtonStyle::Icon, true))
		{
			MinimizeWindow();
		}

		if (Ui::button(skin, "Close", closeRect, "close", ButtonStyle::Icon, true))
		{
			if (busy)
			{
				confirmExit = true;
			}
			else
			{
				quit = true;
			}
		}

		if (wideLayout)
		{
			drawArtwork(skin, *artwork, wideArtworkRect);
		}

		drawNews(skin, newsRect, wideLayout ? nullptr : artwork, config.get("Text", "News", "News"), newsLines, newsScroll);

		Ui::panel(skin, "SidePanel", sideRect);
		if (sideRect.width > 0.0f && !sideTitle.empty())
		{
			Ui::drawText(skin, Ui::fitText(skin, sideTitle, 21, sideTitleRect.width), Vector2{sideTitleRect.x, sideTitleRect.y}, 21, theme.text);
		}

		if (sideRect.width > 0.0f && !showAccount && !showPassword && !sideText.empty())
		{
			float y = sideTitleRect.y + (wideLayout ? 29.0f : 34.0f);
			float bottom = sideRect.y + sideRect.height - 12.0f;
			if (startRect.width > 0.0f)
			{
				bottom = std::min(bottom, startRect.y - 4.0f);
			}

			if (repairRect.width > 0.0f)
			{
				bottom = std::min(bottom, repairRect.y - 4.0f);
			}

			const std::vector<std::string> sideLines = Ui::wrapText(skin, sideText, 15, sideTitleRect.width);
			for (const std::string& line : sideLines)
			{
				if (wideLayout && y + 15.0f > bottom)
				{
					break;
				}

				Ui::drawText(skin, line, Vector2{sideTitleRect.x, y}, 15, theme.textDim);
				y += 22.0f;
			}
		}

		if (!confirmExit && IsKeyPressed(KEY_TAB) && showAccount && showPassword)
		{
			const bool toPassword = account.focused;
			account.focused = !toPassword;
			password.focused = toPassword;
		}

		Ui::textField(skin, account, accountRect, config.get("Text", "Account", "Username"));
		Ui::textField(skin, password, passwordRect, config.get("Text", "Password", "Password"));
		Ui::checkBox(skin, rememberRect, config.get("Text", "Remember", "Remember me"), remember);

		if (Ui::button(skin, "Repair", repairRect, config.get("Text", "Repair", "Repair files"), ButtonStyle::Secondary, !busy))
		{
			notice.clear();
			repairRequested = true;
			updater->start(true);
		}

		std::string status;
		std::string detail;
		Color statusColor = theme.textDim;
		float progress = 0.0f;
		if (updater)
		{
			switch (updater->state())
			{
				case UpdateState::Checking:
				{
					status = config.get("Text", "Checking", "Checking for updates...");
					break;
				}
				case UpdateState::Updating:
				{
					const int total = updater->totalFiles();
					const int done = updater->processedFiles();
					progress = total > 0 ? static_cast<float>(done) / static_cast<float>(total) : 0.0f;
					status = config.get("Text", "Updating", "Updating") + "  " + updater->currentFile();
					detail = std::to_string(done) + " / " + std::to_string(total) + "   " + formatSize(updater->downloadedBytes());
					break;
				}
				case UpdateState::Finished:
				{
					status = config.get("Text", "UpToDate", "Your files are up to date.");
					statusColor = theme.success;
					progress = 1.0f;
					break;
				}
				case UpdateState::Offline:
				{
					status = config.get("Text", "Offline", "Cannot reach the update server.");
					statusColor = theme.error;
					break;
				}
				case UpdateState::Failed:
				{
					status = updater->lastError().empty() ? config.get("Text", "Failed", "Update failed.") : updater->lastError();
					detail = std::to_string(updater->failedFiles()) + " " + config.get("Text", "FailedFiles", "failed");
					statusColor = theme.error;
					break;
				}
				default:
				{
					break;
				}
			}
		}

		if (!notice.empty() && !busy)
		{
			status = notice;
			statusColor = theme.error;
		}

		if (statusRect.width > 0.0f)
		{
			const float detailWidth = detail.empty() ? 0.0f : Ui::measureText(skin, detail, 14).x;
			if (!status.empty())
			{
				DrawCircleV(Vector2{statusRect.x + 4.0f, statusRect.y + 7.0f}, 3.5f, statusColor);
				Ui::drawText(skin, Ui::fitText(skin, status, 14, statusRect.width - detailWidth - 30.0f), Vector2{statusRect.x + 14.0f, statusRect.y}, 14, statusColor);
			}

			if (!detail.empty())
			{
				Ui::drawText(skin, detail, Vector2{statusRect.x + statusRect.width - detailWidth, statusRect.y}, 14, theme.textDim);
			}
		}

		Ui::progressBar(skin, progressRect, progress);

		if (linksRect.width > 0.0f)
		{
			float x = linksRect.x;
			for (const Link& link : links)
			{
				const float linkWidth = Ui::measureText(skin, link.caption, 14).x + 8.0f;
				if (Ui::button(skin, "Link", Rectangle{x, linksRect.y, linkWidth, linksRect.height}, link.caption, ButtonStyle::Link, true))
				{
					Platform::openUrl(link.url);
				}

				x += linkWidth + 18.0f;
			}
		}

		const bool startClicked = Ui::button(skin, "Start", startRect, config.get("Text", "Play", "PLAY"), ButtonStyle::Primary, canStart);
		const bool enterPressed = !confirmExit && canStart && IsKeyPressed(KEY_ENTER);
		if (startClicked || enterPressed)
		{
			saveSettings(settings, settingsPath, remember, savePassword, account.text, password.text, dark);
			notice = launchGame(installDirectory, game, account.text, password.text, config);
			if (notice.empty() && closeOnLaunch)
			{
				quit = true;
			}
		}

		if (confirmExit)
		{
			Ui::setBlocked(false);
			Ui::fillRounded(Rectangle{0, 0, width, height}, skin.transparent ? skin.cornerRadius : 0.0f, Fade(BLACK, 0.55f));
			const Rectangle dialog = {(width - 380.0f) / 2.0f, (height - 170.0f) / 2.0f, 380.0f, 170.0f};
			Ui::fillRounded(dialog, 12.0f, theme.panel);
			Ui::strokeRounded(dialog, 12.0f, 1.0f, theme.border);
			const std::vector<std::string> message = Ui::wrapText(skin, config.get("Text", "ExitConfirm", "An update is in progress. Exit anyway?"), 16, dialog.width - 48.0f);
			float y = dialog.y + 28.0f;
			for (const std::string& line : message)
			{
				Ui::drawText(skin, line, Vector2{dialog.x + 24.0f, y}, 16, theme.text);
				y += 24.0f;
			}

			if (Ui::button(skin, "DialogYes", Rectangle{dialog.x + 24.0f, dialog.y + 110.0f, 158.0f, 40.0f}, config.get("Text", "Yes", "Exit"), ButtonStyle::Primary, true))
			{
				quit = true;
			}

			if (Ui::button(skin, "DialogNo", Rectangle{dialog.x + 198.0f, dialog.y + 110.0f, 158.0f, 40.0f}, config.get("Text", "No", "Cancel"), ButtonStyle::Secondary, true))
			{
				confirmExit = false;
			}
		}

		// The window has no system frame, so any press outside a widget drags it.
		Ui::windowDrag(!confirmExit);

		Ui::endFrame();
		EndDrawing();
	}

	if (showAccount || showPassword || skin.allowThemeToggle)
	{
		saveSettings(settings, settingsPath, remember, savePassword, account.text, password.text, dark);
	}

	skin.unload();
	CloseWindow();

	// Joins the worker. A cancelled download stops at the next received chunk.
	updater.reset();
	if (restart)
	{
		std::vector<std::string> arguments;
		if (repairRequested)
		{
			arguments.push_back("--repair");
		}

		Platform::launch(executable, arguments, installDirectory);
	}

	return 0;
}
