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
	return 0;
}
