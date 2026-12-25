/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "grep/CGrepEnumKeys.h"
#include "grep/CGrepEnumFiles.h"
#include "grep/CGrepEnumFolders.h"
#include "grep/CGrepEnumFilterFiles.h"
#include "grep/CGrepEnumFilterFolders.h"

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>

#include <Shlwapi.h>

namespace {

/*!
	@brief テスト用の一時フォルダー

	%TEMP%\sakura_test_grepenum\<テスト名> に作り、デストラクターで消す。
	読み取り専用などの属性を付けたファイルも消せるよう、削除の前に属性を戻す。
*/
class TempFolder {
public:
	TempFolder()
		: m_path(std::filesystem::temp_directory_path() / L"sakura_test_grepenum" / ::testing::UnitTest::GetInstance()->current_test_info()->name())
	{
		Remove();
		std::filesystem::create_directories(m_path);
	}

	~TempFolder()
	{
		Remove();
	}

	TempFolder(const TempFolder&) = delete;
	TempFolder& operator=(const TempFolder&) = delete;

	//! ファイルを作る(途中のフォルダーも作る)
	void AddFile(const std::filesystem::path& relPath, DWORD attributes = FILE_ATTRIBUTE_NORMAL) const
	{
		const auto path = m_path / relPath;
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path) << "x";
		::SetFileAttributesW(path.c_str(), attributes);
	}

	//! フォルダーを作る
	void AddFolder(const std::filesystem::path& relPath) const
	{
		std::filesystem::create_directories(m_path / relPath);
	}

	const std::filesystem::path& Path() const noexcept { return m_path; }

private:
	void Remove() const
	{
		std::error_code ec;
		if (std::filesystem::exists(m_path, ec)) {
			for (const auto& entry : std::filesystem::recursive_directory_iterator(m_path, ec)) {
				::SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL);
			}
		}
		std::filesystem::remove_all(m_path, ec);
	}

	std::filesystem::path m_path;
};

//! 列挙結果の名前を昇順(符号単位)で返す
std::vector<std::wstring> Names(const CGrepEnumFileBase& items)
{
	std::vector<std::wstring> names;
	for (int i = 0; i < items.GetCount(); ++i) {
		names.emplace_back(items.GetFileName(i));
	}
	std::ranges::sort(names);
	return names;
}

//! キーの配列を作る
VGrepEnumKeys Keys(std::initializer_list<const wchar_t*> keys)
{
	return VGrepEnumKeys(keys.begin(), keys.end());
}

} // namespace

// ---------------------------------------------------------------------------
// CGrepEnumFiles
// ---------------------------------------------------------------------------

/*!
	@brief ワイルドカードは英大文字小文字を区別せずに一致すること
*/
TEST(CGrepEnumFiles, MatchesWildcardIgnoringCase)
{
	TempFolder folder;
	folder.AddFile(L"a.txt");
	folder.AddFile(L"b.log");
	folder.AddFile(L"C.TXT");

	CGrepEnumFiles files;
	auto keys = Keys({ L"*.txt" });
	CGrepEnumOptions options;
	EXPECT_THAT(files.Enumerates(folder.Path().c_str(), keys, options), Eq(2));
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"C.TXT", L"a.txt" }));
}

/*!
	@brief フォルダーはファイルとして列挙されないこと
*/
TEST(CGrepEnumFiles, SkipsFolders)
{
	TempFolder folder;
	folder.AddFolder(L"dir.txt");
	folder.AddFile(L"a.txt");

	CGrepEnumFiles files;
	auto keys = Keys({ L"*.txt" });
	CGrepEnumOptions options;
	files.Enumerates(folder.Path().c_str(), keys, options);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"a.txt" }));
}

/*!
	@brief 複数のキーに一致しても 1 回だけ列挙されること(大文字小文字違いのキーを含む)
*/
TEST(CGrepEnumFiles, NoDuplicatesAcrossKeys)
{
	TempFolder folder;
	folder.AddFile(L"a.txt");

	CGrepEnumFiles files;
	auto keys = Keys({ L"*.txt", L"a.*", L"A.TXT" });
	CGrepEnumOptions options;
	EXPECT_THAT(files.Enumerates(folder.Path().c_str(), keys, options), Eq(1));
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"a.txt" }));
}

/*!
	@brief フォルダー部分を含むキーでは、名前にフォルダー部分が付くこと
*/
TEST(CGrepEnumFiles, KeyWithSubFolder)
{
	TempFolder folder;
	folder.AddFile(L"x.txt");
	folder.AddFile(LR"(sub\x.txt)");

	CGrepEnumFiles files;
	auto keys = Keys({ LR"(sub\*.txt)" });
	CGrepEnumOptions options;
	files.Enumerates(folder.Path().c_str(), keys, options);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ LR"(sub\x.txt)" }));
}

/*!
	@brief 存在しないフォルダーでは何も列挙されず、列挙できなかったフォルダーとして覚えること
*/
TEST(CGrepEnumFiles, NonexistentFolder)
{
	TempFolder folder;
	const auto none = folder.Path() / L"none";

	CGrepEnumFiles files;
	auto keys = Keys({ L"*" });
	CGrepEnumOptions options;
	EXPECT_THAT(files.Enumerates(none.c_str(), keys, options), Eq(0));
	EXPECT_THAT(files.GetCount(), Eq(0));
	ASSERT_THAT(files.GetErrors().size(), Eq(1u));
	EXPECT_THAT(files.GetErrors()[0].strFolder, StrEq(none.native()));
	EXPECT_THAT(files.GetErrors()[0].dwError, Eq(DWORD(ERROR_PATH_NOT_FOUND)));

	files.ClearItems();
	EXPECT_THAT(files.GetErrors().size(), Eq(0u));
}

/*!
	@brief 終わりまで列挙したとき・一致するものが無いだけのとき・キーのフォルダー部分がフォルダーでないときは、列挙できなかったことにしないこと
*/
TEST(CGrepEnumFiles, NoErrorWhenNothingMatches)
{
	TempFolder folder;
	folder.AddFile(L"a.txt");

	CGrepEnumFiles files;
	auto keys = Keys({ L"*.txt", L"*.none", LR"(none\*)", LR"(a.txt\*)" });
	CGrepEnumOptions options;
	EXPECT_THAT(files.Enumerates(folder.Path().c_str(), keys, options), Eq(1));
	EXPECT_THAT(files.GetErrors().size(), Eq(0u));
}

/*!
	@brief 区切り文字や接頭辞と同じ文字、日本語を含むファイル名も列挙されること
*/
TEST(CGrepEnumFiles, SpecialCharactersInFileName)
{
	TempFolder folder;
	for (const auto name : { L"a b.txt", L"a,b.txt", L"a;b.txt", L"#x.txt", L"!y.txt", L"テスト.txt", L"x.txt.bak" }) {
		folder.AddFile(name);
	}

	CGrepEnumFiles files;
	auto keys = Keys({ L"*.txt" });
	CGrepEnumOptions options;
	files.Enumerates(folder.Path().c_str(), keys, options);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"!y.txt", L"#x.txt", L"a b.txt", L"a,b.txt", L"a;b.txt", L"テスト.txt" }));
}

/*!
	@brief 短いファイル名(8.3形式)で一致しても、長いファイル名で一致しなければ列挙されないこと

	FindFirstFile は短いファイル名にも一致するが、PathMatchSpec で長いファイル名を確かめ直している。
	短いファイル名を作らないドライブでは確かめたい状況にならないので、結果の XML に記録して、確かめずに終える。
	(GTEST_SKIP() は Visual Studio のテスト エクスプローラーで失敗の扱いになるので使わない)
*/
TEST(CGrepEnumFiles, ShortNameDoesNotMatch)
{
	TempFolder folder;
	folder.AddFile(L"a.html");

	// 短いファイル名(A~1.HTM など)が *.htm に一致するかを先に確かめる
	const auto path = folder.Path() / L"a.html";
	std::wstring shortPath(MAX_PATH, L'\0');
	shortPath.resize(::GetShortPathNameW(path.c_str(), shortPath.data(), DWORD(shortPath.size())));
	if (!::PathMatchSpecW(shortPath.c_str(), L"*.htm")) {
		RecordProperty("ShortName", "not created");
		return;
	}

	CGrepEnumFiles files;
	auto keys = Keys({ L"*.htm" });
	CGrepEnumOptions options;
	files.Enumerates(folder.Path().c_str(), keys, options);
	EXPECT_THAT(files.GetCount(), Eq(0));
}

/*!
	@brief 隠し・読み取り専用・システムの各属性を、オプションに従って除外すること
*/
TEST(CGrepEnumFiles, AttributeOptions)
{
	TempFolder folder;
	folder.AddFile(L"n.txt");
	folder.AddFile(L"h.txt", FILE_ATTRIBUTE_HIDDEN);
	folder.AddFile(L"r.txt", FILE_ATTRIBUTE_READONLY);
	folder.AddFile(L"s.txt", FILE_ATTRIBUTE_SYSTEM);
	auto keys = Keys({ L"*.txt" });

	{
		CGrepEnumFiles files;
		CGrepEnumOptions options;
		files.Enumerates(folder.Path().c_str(), keys, options);
		EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"h.txt", L"n.txt", L"r.txt", L"s.txt" }));
	}
	{
		CGrepEnumFiles files;
		CGrepEnumOptions options;
		options.m_bIgnoreHidden = true;
		options.m_bIgnoreReadOnly = true;
		options.m_bIgnoreSystem = true;
		files.Enumerates(folder.Path().c_str(), keys, options);
		EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"n.txt" }));
	}
}

/*!
	@brief フォルダー部分の大文字・小文字や区切りだけが違うキーに一致しても、1 回だけ列挙されること
*/
TEST(CGrepEnumFiles, NoDuplicatesAcrossFolderSpellings)
{
	TempFolder folder;
	folder.AddFile(LR"(sub\x.txt)");

	CGrepEnumFiles files;
	auto keys = Keys({ LR"(sub\*.txt)", LR"(SUB\*.txt)", L"sub/*.txt" });
	CGrepEnumOptions options;
	EXPECT_THAT(files.Enumerates(folder.Path().c_str(), keys, options), Eq(1));
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ LR"(sub\x.txt)" }));
}

/*!
	@brief IsExist() は、フォルダー部分だけ大文字・小文字と区切りの違いを無視し、ファイル名は完全一致で比べること
*/
TEST(CGrepEnumFiles, IsExistComparesFileNameExactly)
{
	CGrepEnumFiles files;
	files.AddExceptPath(LR"(C:\work\a.txt)");
	EXPECT_THAT(files.IsExist(LR"(C:\work\a.txt)"), IsTrue());
	EXPECT_THAT(files.IsExist(L"c:/WORK/a.txt"), IsTrue());
	EXPECT_THAT(files.IsExist(LR"(C:\work\A.txt)"), IsFalse());
	EXPECT_THAT(files.IsExist(LR"(C:\work\sub\..\a.txt)"), IsFalse());	// .. は取り除かない
	EXPECT_THAT(files.IsExist(L"a.txt"), IsFalse());
	EXPECT_THAT(files.GetCount(), Eq(0));	// 列挙した一覧には入らない

	files.ClearItems();
	EXPECT_THAT(files.IsExist(LR"(C:\work\a.txt)"), IsFalse());
}

// ---------------------------------------------------------------------------
// CGrepEnumFolders
// ---------------------------------------------------------------------------

/*!
	@brief ファイルと「.」「..」はフォルダーとして列挙されないこと
*/
TEST(CGrepEnumFolders, SkipsFilesAndDots)
{
	TempFolder folder;
	folder.AddFolder(L"a");
	folder.AddFolder(L"b");
	folder.AddFile(L"c");

	CGrepEnumFolders folders;
	auto keys = Keys({ L"*" });
	CGrepEnumOptions options;
	folders.Enumerates(folder.Path().c_str(), keys, options);
	EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"a", L"b" }));
}

/*!
	@brief 既定のキー「*.*」は「.」を含まない名前のフォルダーにも一致すること

	SetFileKeys() はフォルダーのキーが無いとき「*.*」を入れる。サブフォルダー検索はこれに依存する。
*/
TEST(CGrepEnumFolders, DefaultKeyMatchesNamesWithoutDot)
{
	TempFolder folder;
	folder.AddFolder(L"src");
	folder.AddFolder(L"a.b");

	CGrepEnumFolders folders;
	auto keys = Keys({ L"*.*" });
	CGrepEnumOptions options;
	folders.Enumerates(folder.Path().c_str(), keys, options);
	EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"a.b", L"src" }));
}

// ---------------------------------------------------------------------------
// CGrepEnumFilterFiles / CGrepEnumFilterFolders(除外の組み合わせ)
// ---------------------------------------------------------------------------

/*!
	@brief 除外ファイルのワイルドカードは英大文字小文字を区別しないこと
*/
TEST(CGrepEnumFilterFiles, ExceptWildcardIgnoringCase)
{
	TempFolder folder;
	folder.AddFile(L"a.txt");
	folder.AddFile(L"a.bak");
	folder.AddFile(L"b.BAK");

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(L"*;!*.bak"), Eq(0));
	CGrepEnumFilterFiles files;
	CGrepEnumFiles absExcept;
	files.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"a.txt" }));
}

/*!
	@brief 空白を含む除外ファイルは引用符で囲めば除外されること
*/
TEST(CGrepEnumFilterFiles, ExceptQuotedNameWithSpace)
{
	TempFolder folder;
	folder.AddFile(L"a b.txt");
	folder.AddFile(L"c.txt");

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(LR"(*;!"a b.txt")"), Eq(0));
	CGrepEnumFilterFiles files;
	CGrepEnumFiles absExcept;
	files.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"c.txt" }));
}

/*!
	@brief 引用符で囲んだ「,」を含む除外ファイル・除外フォルダー(ダイアログが組み立てる形)

	Issue #2677 の修正後に Grep ダイアログが渡す「#"obj,old";!"a,b.txt"」を、列挙が正しく扱うこと。
*/
TEST(CGrepEnumFilterFiles, ExceptQuotedNamesWithComma)
{
	TempFolder folder;
	folder.AddFile(L"a,b.txt");
	folder.AddFile(L"b.txt");
	folder.AddFolder(L"obj,old");
	folder.AddFolder(L"obj");

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(LR"(*.txt;#"obj,old";!"a,b.txt")"), Eq(0));
	{
		CGrepEnumFilterFiles files;
		CGrepEnumFiles absExcept;
		files.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
		EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"b.txt" }));
	}
	{
		CGrepEnumFilterFolders folders;
		CGrepEnumFolders absExcept;
		folders.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
		EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"obj" }));
	}
}

/*!
	@brief フォルダー部分のある除外ファイルが、そのサブフォルダーに入ってからも効くこと

	CGrepAgent::DoGrepTree() と同じく、絶対パスの除外の一覧を、フォルダーごとの列挙で使い回す。
*/
TEST(CGrepEnumFilterFiles, ExceptWithSubFolderAppliesInSubFolder)
{
	TempFolder folder;
	folder.AddFile(L"x.bak");
	folder.AddFile(LR"(sub\a.txt)");
	folder.AddFile(LR"(sub\x.bak)");

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(L"*;!SUB/*.bak"), Eq(0));
	CGrepEnumFiles absExcept;
	{
		CGrepEnumFilterFiles files;
		files.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
		EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"x.bak" }));
	}
	{
		CGrepEnumFilterFiles files;
		files.Enumerates((folder.Path() / L"sub").c_str(), keys, CGrepEnumOptions(), absExcept);
		EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"a.txt" }));
	}
}

/*!
	@brief 【現状の制限】除外ファイルは基準フォルダー直下で列挙されるので、フォルダー部分を含む検索キーで見つかったファイルには効かない
*/
TEST(CGrepEnumFilterFiles, ExceptDoesNotApplyToKeyWithSubFolder)
{
	TempFolder folder;
	folder.AddFile(LR"(sub\x.bak)");

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(LR"(sub\*;!*.bak)"), Eq(0));
	CGrepEnumFilterFiles files;
	CGrepEnumFiles absExcept;
	files.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ LR"(sub\x.bak)" }));
}

/*!
	@brief 絶対パスの除外ファイルが除外されること

	CGrepAgent::DoGrep() と同じく、絶対パスの除外は基準フォルダー無し(L"")で列挙してから渡す。
	パスに空白が含まれうるので引用符で囲む。
*/
TEST(CGrepEnumFilterFiles, ExceptAbsolutePath)
{
	TempFolder folder;
	folder.AddFile(L"a.txt");
	folder.AddFile(L"b.txt");

	CGrepEnumKeys keys;
	const auto excludePath = (folder.Path() / L"a.txt").wstring();
	const std::wstring fileKeys = L"*;!\"" + excludePath + L"\"";
	ASSERT_THAT(keys.SetFileKeys(fileKeys.c_str()), Eq(0));
	ASSERT_THAT(std::vector<std::wstring>(keys.m_vecExceptAbsFileKeys.cbegin(), keys.m_vecExceptAbsFileKeys.cend()), Eq(std::vector<std::wstring>{ excludePath }));

	CGrepEnumOptions options;
	CGrepEnumFiles absExcept;
	absExcept.Enumerates(L"", keys.m_vecExceptAbsFileKeys, options);
	EXPECT_THAT(absExcept.GetCount(), Eq(1));

	CGrepEnumFilterFiles files;
	files.Enumerates(folder.Path().c_str(), keys, options, absExcept);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"b.txt" }));
}

/*!
	@brief 絶対パスの除外ファイルは、英大文字小文字の違うパスでも除外されること

	ExceptAbsolutePath は、検索するフォルダーと除外のパスを同じ文字列から作るので、この違いを確かめられない。
	フォルダー部分は、利用者が書いたまま除外の一覧に入るので、大文字・小文字を区別せずに比べる。
*/
TEST(CGrepEnumFilterFiles, ExceptAbsolutePathIgnoresCase)
{
	TempFolder folder;
	folder.AddFile(L"a.txt");
	folder.AddFile(L"b.txt");

	CGrepEnumKeys keys;
	auto excludePath = (folder.Path() / L"a.txt").wstring();
	std::ranges::transform(excludePath, excludePath.begin(), [](wchar_t ch) { return wchar_t(std::towupper(ch)); });
	const std::wstring fileKeys = L"*;!\"" + excludePath + L"\"";
	EXPECT_THAT(keys.SetFileKeys(fileKeys.c_str()), Eq(0));

	CGrepEnumOptions options;
	CGrepEnumFiles absExcept;
	absExcept.Enumerates(L"", keys.m_vecExceptAbsFileKeys, options);
	EXPECT_THAT(absExcept.GetCount(), Eq(1));	// 前提: 大文字にしたパスでもファイルは見つかる

	CGrepEnumFilterFiles files;
	files.Enumerates(folder.Path().c_str(), keys, options, absExcept);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"b.txt" }));
}

/*!
	@brief 絶対パスの除外ファイルにワイルドカードを使えること
*/
TEST(CGrepEnumFilterFiles, ExceptAbsolutePathWithWildcard)
{
	TempFolder folder;
	folder.AddFile(L"a.bak");
	folder.AddFile(L"b.bak");
	folder.AddFile(L"c.txt");

	CGrepEnumKeys keys;
	const auto excludePath = (folder.Path() / L"*.bak").wstring();
	const std::wstring fileKeys = L"*;!\"" + excludePath + L"\"";
	ASSERT_THAT(keys.SetFileKeys(fileKeys.c_str()), Eq(0));

	CGrepEnumOptions options;
	CGrepEnumFiles absExcept;
	absExcept.Enumerates(L"", keys.m_vecExceptAbsFileKeys, options);
	EXPECT_THAT(absExcept.GetCount(), Eq(2));

	CGrepEnumFilterFiles files;
	files.Enumerates(folder.Path().c_str(), keys, options, absExcept);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"c.txt" }));
}

/*!
	@brief / で区切った絶対パスの除外ファイルが除外されること
*/
TEST(CGrepEnumFilterFiles, ExceptAbsolutePathWithSlash)
{
	TempFolder folder;
	folder.AddFile(L"a.txt");
	folder.AddFile(L"b.txt");

	CGrepEnumKeys keys;
	const auto excludePath = (folder.Path() / L"a.txt").generic_wstring();	// C:/.../a.txt
	const std::wstring fileKeys = L"*;!\"" + excludePath + L"\"";
	ASSERT_THAT(keys.SetFileKeys(fileKeys.c_str()), Eq(0));
	ASSERT_THAT(keys.m_vecExceptAbsFileKeys.size(), Eq(1u));

	CGrepEnumOptions options;
	CGrepEnumFiles absExcept;
	absExcept.Enumerates(L"", keys.m_vecExceptAbsFileKeys, options);
	EXPECT_THAT(absExcept.GetCount(), Eq(1));

	CGrepEnumFilterFiles files;
	files.Enumerates(folder.Path().c_str(), keys, options, absExcept);
	EXPECT_THAT(Names(files), Eq(std::vector<std::wstring>{ L"b.txt" }));
}

/*!
	@brief 除外フォルダーは名前が一致したものだけ除外され、英大文字小文字を区別しないこと
*/
TEST(CGrepEnumFilterFolders, ExceptFolder)
{
	TempFolder folder;
	for (const auto name : { L"Obj", L"obj2", L"obj,old", L"src" }) {
		folder.AddFolder(name);
	}

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(L"*;#OBJ"), Eq(0));
	CGrepEnumFilterFolders folders;
	CGrepEnumFolders absExcept;
	folders.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
	EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"obj,old", L"obj2", L"src" }));
}

/*!
	@brief フォルダー部分のある除外フォルダーが、そのサブフォルダーに入ってからも効くこと
*/
TEST(CGrepEnumFilterFolders, ExceptWithSubFolderAppliesInSubFolder)
{
	TempFolder folder;
	folder.AddFolder(L"obj");
	folder.AddFolder(LR"(sub\obj)");
	folder.AddFolder(LR"(sub\src)");

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(LR"(*;#SUB\obj)"), Eq(0));
	CGrepEnumFolders absExcept;
	{
		CGrepEnumFilterFolders folders;
		folders.Enumerates(folder.Path().c_str(), keys, CGrepEnumOptions(), absExcept);
		EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"obj", L"sub" }));
	}
	{
		CGrepEnumFilterFolders folders;
		folders.Enumerates((folder.Path() / L"sub").c_str(), keys, CGrepEnumOptions(), absExcept);
		EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"src" }));
	}
}

/*!
	@brief 絶対パスの除外フォルダーが除外されること

	CGrepAgent::DoGrep() と同じく、絶対パスの除外は基準フォルダー無し(L"")で列挙してから渡す。
*/
TEST(CGrepEnumFilterFolders, ExceptAbsolutePath)
{
	TempFolder folder;
	folder.AddFolder(L"obj");
	folder.AddFolder(L"src");

	CGrepEnumKeys keys;
	const auto excludePath = (folder.Path() / L"obj").wstring();
	const std::wstring fileKeys = L"*;#\"" + excludePath + L"\"";
	ASSERT_THAT(keys.SetFileKeys(fileKeys.c_str()), Eq(0));
	ASSERT_THAT(std::vector<std::wstring>(keys.m_vecExceptAbsFolderKeys.cbegin(), keys.m_vecExceptAbsFolderKeys.cend()), Eq(std::vector<std::wstring>{ excludePath }));

	CGrepEnumOptions options;
	CGrepEnumFolders absExcept;
	absExcept.Enumerates(L"", keys.m_vecExceptAbsFolderKeys, options);
	EXPECT_THAT(absExcept.GetCount(), Eq(1));

	CGrepEnumFilterFolders folders;
	folders.Enumerates(folder.Path().c_str(), keys, options, absExcept);
	EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"src" }));
}

/*!
	@brief 絶対パスの除外フォルダーは、英大文字小文字の違うパスでも除外されること

	フォルダー部分は、大文字・小文字を区別せずに比べる(除外ファイルと同じ)。
*/
TEST(CGrepEnumFilterFolders, ExceptAbsolutePathIgnoresCase)
{
	TempFolder folder;
	folder.AddFolder(L"obj");
	folder.AddFolder(L"src");

	CGrepEnumKeys keys;
	auto excludePath = (folder.Path() / L"obj").wstring();
	std::ranges::transform(excludePath, excludePath.begin(), [](wchar_t ch) { return wchar_t(std::towupper(ch)); });
	const std::wstring fileKeys = L"*;#\"" + excludePath + L"\"";
	EXPECT_THAT(keys.SetFileKeys(fileKeys.c_str()), Eq(0));

	CGrepEnumOptions options;
	CGrepEnumFolders absExcept;
	absExcept.Enumerates(L"", keys.m_vecExceptAbsFolderKeys, options);
	EXPECT_THAT(absExcept.GetCount(), Eq(1));	// 前提: 大文字にしたパスでもフォルダーは見つかる

	CGrepEnumFilterFolders folders;
	folders.Enumerates(folder.Path().c_str(), keys, options, absExcept);
	EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"src" }));
}

/*!
	@brief / で区切った絶対パスの除外フォルダーが除外されること
*/
TEST(CGrepEnumFilterFolders, ExceptAbsolutePathWithSlash)
{
	TempFolder folder;
	folder.AddFolder(L"obj");
	folder.AddFolder(L"src");

	CGrepEnumKeys keys;
	const auto excludePath = (folder.Path() / L"obj").generic_wstring();	// C:/.../obj
	const std::wstring fileKeys = L"*;#\"" + excludePath + L"\"";
	ASSERT_THAT(keys.SetFileKeys(fileKeys.c_str()), Eq(0));
	ASSERT_THAT(keys.m_vecExceptAbsFolderKeys.size(), Eq(1u));

	CGrepEnumOptions options;
	CGrepEnumFolders absExcept;
	absExcept.Enumerates(L"", keys.m_vecExceptAbsFolderKeys, options);
	EXPECT_THAT(absExcept.GetCount(), Eq(1));

	CGrepEnumFilterFolders folders;
	folders.Enumerates(folder.Path().c_str(), keys, options, absExcept);
	EXPECT_THAT(Names(folders), Eq(std::vector<std::wstring>{ L"src" }));
}
