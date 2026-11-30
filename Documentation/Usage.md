# AutoUpdater usage

## Build

On Windows, install CMake 3.20 or later and Visual Studio 2022 or later, or put MinGW `g++` and Make on `PATH`. Run `Build.bat` from the project root.

On Debian or Ubuntu, install the build dependencies and run the Linux build script from the project root.

```sh
sudo apt install build-essential cmake libcurl4-openssl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
./Build.sh
```

The first build fetches raylib 5.5 and miniz 3.0.2. Both scripts write the executables to `Bin` and run `Tests`. On Windows the executable names end in `.exe`.

## Launcher

Place `Launcher`, `Launcher.ini` and the `Skins` folder beside the game files. Configure the game and update server in `Launcher.ini`.

```ini
[Game]
Executable = bin/Game.exe
WorkingDirectory = bin
Arguments = IP=127.0.0.1
ShowCredentials = false

[Update]
Url = https://example.com/updates/
NewsUrl = https://example.com/updates/news.txt
```

Paths are relative to the launcher folder. An empty `WorkingDirectory` uses the game executable’s folder. On Linux, set `LinuxRunner = wine` for a Windows game or leave it empty for a native game. Match the case of file and folder names on Linux.

Open the launcher to check for updates. Select **Play** to start the game or **Repair files** to verify and restore game files against the server manifest. To open the launcher in repair mode, run `Launcher.exe --repair` on Windows or `./Launcher --repair` on Linux. An empty `[Update] Url` disables updates and hides Repair.

Set `ShowCredentials = true` under `[Game]` to show Username and Password even with empty `Arguments`. To pass credentials to a game that accepts them, set `Arguments = account={account} password={password}`. Each placeholder displays and requires its corresponding field. Quote a literal argument containing spaces. Other programs on the same computer can inspect command-line arguments.

Select **Remember me** to save the username and, when `AllowSavePassword` is enabled, the password. The launcher uses Windows Data Protection API encryption on Windows and limits access to the settings file to its owner on Linux.

The launcher reads links from `[Links]` and captions from `[Text]`. Select a skin with `[Launcher] Skin`. Each skin uses a `Skin.ini` and can supply PNG assets. The [default skin](../Resources/Skins/Default/Skin.ini) documents the layout, colors and asset names.

## PackageCreator

1. Open `PackageCreator` and select the game folder and an empty output folder. Type the paths, browse for them or drop the folders on their fields. On Linux, the Browse button uses `zenity` or `kdialog` when installed.
2. Enter a whole-number version greater than the one already published.
3. Select **Generate**. After it finishes, select **Open output folder** to inspect the result.
4. Upload `version.txt`, `filelist.txt` and the `zips` folder to the web directory in `[Update] Url`. Include the launcher executable in the source folder if you want the launcher to update itself with `SelfUpdate = true`.

From PowerShell or a Linux shell, run the same operation without a window. These examples run from the project root and use version `42`.

```powershell
& .\Bin\PackageCreator.exe 'C:\Games\My Game' 'C:\Updates\Build 42' 42
```

```sh
./Bin/PackageCreator '/opt/my game' '/tmp/build 42' 42
```

The command returns `0` on success and `1` for invalid arguments or a packaging error. To publish news, upload a UTF-8 `news.txt` and set its URL in `[Update] NewsUrl`. Prefix a heading with `# `.

## Tests

Run `Tests` directly to repeat the build’s self-checks. It takes no arguments and checks hashing, text encoding, relative paths, manifest parsing and command-line quoting.

```powershell
& .\Bin\Tests.exe
```

```sh
./Bin/Tests
```

A successful run prints `All tests passed.` and returns `0`. A failed run prints the failed checks and returns `1`.
