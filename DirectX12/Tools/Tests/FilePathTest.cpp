#include "99_Utility/String/FilePath/FilePath.h"

int main()
{
	if (MyFilePath::GetTexPath("models/hero.pmx", "body.png") != "models/body.png") { return 1; }
	if (MyFilePath::GetTexPath("models\\hero.pmx", "body.png") != "models\\body.png") { return 2; }
	if (MyFilePath::GetTexPath("models\\sub/hero.pmx", "body.png") != "models\\sub/body.png") { return 3; }
	if (MyFilePath::GetTexPath("hero.pmx", "body.png") != "hero.pmxbody.png") { return 4; }
	if (MyFilePath::SplitFileName("base.png*sphere.sph").second != "sphere.sph") { return 5; }
	if (MyFilePath::GetExtension("base.png") != "png") { return 6; }
	std::string path{ "a/b/c" };
	MyFilePath::ReplaceSlashWithBackslash(&path);
	if (path != "a\\b\\c") { return 7; }
	if (MyFilePath::SplitFileName("name").first != "name" || !MyFilePath::SplitFileName("name").second.empty()) { return 8; }
	if (MyFilePath::SplitFileName("*tail").first != "" || MyFilePath::SplitFileName("head*").second != "") { return 9; }
	if (MyFilePath::SplitFileName("a|b|c", '|').second != "b|c") { return 10; }
	if (!MyFilePath::GetExtension("no_extension").empty() || !MyFilePath::GetExtension("name.").empty()) { return 11; }
	if (MyFilePath::GetExtension(L"model.PMX") != L"PMX") { return 12; }
	if (MyFilePath::GetTexPath("models/", "body.png") != "models/body.png") { return 13; }
	MyFilePath::ReplaceSlashWithBackslash(nullptr);
	return 0;
}
