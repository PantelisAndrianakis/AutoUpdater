#include <iostream>
#include <string>
#include <vector>

#include "Sha256.h"
#include "Updater.h"
#include "Utility.h"

static int failures = 0;

static void check(bool condition, const char* description)
{
	if (!condition)
	{
		std::cerr << "FAIL: " << description << "\n";
		failures++;
	}
}

int main()
{
	check(Sha256::ofString("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 of empty string");
	check(Sha256::ofString("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 of abc");
	check(Sha256::ofString("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "sha256 of two block message");

	check(decodeText(std::string("\xFF\xFE" "1\0" "2\0", 6)) == "12", "utf16 little endian");
	check(decodeText(std::string("\xFE\xFF\x03\xA9", 4)) == "\xCE\xA9", "utf16 big endian greek omega");
	check(decodeText("\xEF\xBB\xBFok") == "ok", "utf8 bom removed");

	check(isSafeRelativePath("bin/Game.exe"), "safe nested path");
	check(!isSafeRelativePath("../evil.dll"), "parent segment rejected");
	check(!isSafeRelativePath("system/../../evil.dll"), "inner parent segment rejected");
	check(!isSafeRelativePath("/etc/passwd"), "absolute path rejected");
	check(!isSafeRelativePath("C:/Windows/evil.dll"), "drive letter rejected");
	check(!isSafeRelativePath(std::string("bin/") + "/Game.exe"), "empty segment rejected");

	check(urlEncodePath("system/My File+.dat") == "system/My%20File%2B.dat", "url encoding");

	int rejected = 0;
	const std::vector<FileEntry> entries = parseFileList("ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef0123456789\tbin\\Game.exe\r\nbroken line\r\n0000000000000000000000000000000000000000000000000000000000000000\t..\\evil.dll\r\n\r\n", rejected);
	check(entries.size() == 1 && entries[0].path == "bin/Game.exe", "file list path converted");
	check(entries.size() == 1 && entries[0].hash == "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789", "file list hash lowercased");
	check(rejected == 2, "file list bad lines rejected");

	const std::vector<std::string> arguments = splitArguments("IP=127.0.0.1  account={account} \"password={password}\"");
	check(arguments.size() == 3 && arguments[2] == "password={password}", "argument template split");
	check(replaceAll(arguments[1], "{account}", "Hero") == "account=Hero", "placeholder replaced");

	check(quoteWindowsArgument("plain") == "plain", "plain argument unquoted");
	check(quoteWindowsArgument("two words") == "\"two words\"", "spaces quoted");
	check(quoteWindowsArgument("say \"hi\"") == "\"say \\\"hi\\\"\"", "quotes escaped");
	check(quoteWindowsArgument("dir with space\\") == "\"dir with space\\\\\"", "trailing backslash doubled");
	check(quoteWindowsArgument("") == "\"\"", "empty argument quoted");

	int number = 0;
	check(parseInt(" 42\r\n", number) && number == 42, "integer parsed");
	check(!parseInt("42a", number), "integer garbage rejected");

	std::string bytes;
	check(fromHex(toHex("\x01\xFFz"), bytes) && bytes == "\x01\xFFz", "hex round trip");

	if (failures > 0)
	{
		std::cerr << failures << " test(s) failed.\n";
		return 1;
	}

	std::cout << "All tests passed.\n";
	return 0;
}
