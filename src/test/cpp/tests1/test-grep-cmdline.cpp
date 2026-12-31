/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "grep/GrepTestSuite.hpp"

#include "grep/CGrepEnumKeys.h"
#include "agent/CSearchAgent.h"
#include "_main/CAppMode.h"
#include "cmd/CViewCommander_inline.h"	// GetOpeBlk
#include "func/Funccode.h"	// IsFuncEnable
#include "types/CType.h"
#include "charset/CCodeBase.h"
#include "charset/CCodeFactory.h"
#include "mem/CMemory.h"
#include "mem/CNativeW.h"
#include "basis/EditInfo.h"
#include "doc/logic/CDocLineMgr.h"
#include "config/system_constants.h"
#include "util/os/MockKernel32.hpp"
#include "util/os/MockOle32.hpp"
#include "util/os/MockUser32.hpp"
#include "extmodule/CBregexp.h"
#include "TExtModule.hpp"	// 正規表現ライブラリを読み込めない CBregexp を作る

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <sstream>
#include <vector>

namespace grep_test {

/*!
	@brief コマンドライン(-GREPMODE)の経路のテスト

	-GREPMODE で起動すると CCommandLine が引数を GrepInfo に解析し、
	CNormalProcess が編集ウィンドウを作って CGrepAgent::DoGrep() を呼ぶ。
	ここではプロセスの起動を省き、同じ解析結果で同じ DoGrep() を呼ぶ。
*/
struct GrepCommandLineTest : public GrepTestSuite {
	TempFolder folder;
	CurrentDirectoryGuard currentDirectoryGuard;

	/*!
		基本のテストデータ

		| ファイル | HIT の数 | HIT を含む行 | HIT を含まない行 |
		|---|---|---|---|
		| a.txt | 3 | 2 | 1 |
		| b.txt | 0 | 0 | 1 |
		| c.log | 1(対象外) | | |
		| sub\d.txt | 1 | 1 | 0 |
	*/
	void AddBasicFiles() const
	{
		folder.AddFile(L"a.txt", "HIT x HIT\r\nnone\r\nHIT\r\n");
		folder.AddFile(L"b.txt", "none\r\n");
		folder.AddFile(L"c.log", "HIT\r\n");
		folder.AddFile(LR"(sub\d.txt)", "HIT\r\n");
	}

	//! -GREPMODE の引数を組み立てる
	std::wstring Args(std::wstring_view key, std::wstring_view file, std::wstring_view opt, std::wstring_view extra = L"") const
	{
		return std::format(LR"(-GREPMODE -GKEY="{}" -GFILE="{}" -GFOLDER="{}" -GOPT={} {})", key, file, folder.Path().native(), opt, extra);
	}

	//! 引数を解析して Grep を実行する
	DWORD Grep(std::wstring_view key, std::wstring_view file, std::wstring_view opt, std::wstring_view extra = L"") const
	{
		return RunGrep(ParseGrepCommandLine(Args(key, file, opt, extra)));
	}
};

// ---------------------------------------------------------------------------
// 検索条件
// ---------------------------------------------------------------------------

//! 既定(該当部分): 一致した箇所ごとに数える。サブフォルダーは探さない
TEST_F(GrepCommandLineTest, CountsEachMatch)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"X"), Eq(3u));
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, L"a.txt"), IsTrue());
	EXPECT_THAT(Contains(text, L"d.txt"), IsFalse());
	EXPECT_THAT(Contains(text, L"c.log"), IsFalse());
	EXPECT_THAT(Contains(text, MatchCountText(3)), IsTrue());
}

//! S: サブフォルダーも探す
TEST_F(GrepCommandLineTest, SubFolder)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XS"), Eq(4u));
	EXPECT_THAT(Contains(GetDocumentText(), L"d.txt"), IsTrue());
}

//! P: 行単位で数える
TEST_F(GrepCommandLineTest, OutputLine)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XSP"), Eq(3u));
}

//! N: 一致しなかった行を数える
TEST_F(GrepCommandLineTest, OutputNoHitLine)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XSN"), Eq(2u));
	EXPECT_THAT(Contains(GetDocumentText(), L"none"), IsTrue());
}

//! F: ファイルごとに最初の 1 件だけ
TEST_F(GrepCommandLineTest, FileOnly)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XSF"), Eq(2u));
}

//! L: 英大文字小文字を区別する
TEST_F(GrepCommandLineTest, CaseSensitive)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"hit", L"*.txt", L"X"), Eq(3u));
	ResetDocument();
	EXPECT_THAT(Grep(L"hit", L"*.txt", L"XL"), Eq(0u));
}

//! W: 単語単位
TEST_F(GrepCommandLineTest, WordOnly)
{
	folder.AddFile(L"w.txt", "HIT HITS xHIT HIT.\r\n");
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"X"), Eq(4u));
	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XW"), Eq(2u));
}

//! R: 正規表現(該当部分・行単位・否該当行)
TEST_F(GrepCommandLineTest, RegularExpression)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"H.T", L"*.txt", L"XR"), Eq(3u));
	ResetDocument();
	EXPECT_THAT(Grep(L"H.T", L"*.txt", L"XRP"), Eq(2u));
	ResetDocument();
	EXPECT_THAT(Grep(L"H.T", L"*.txt", L"XRN"), Eq(2u));
}

//! R: 正しくない正規表現では何もしない(CSearchStringPattern::SetPattern() はメッセージを出さない)
TEST_F(GrepCommandLineTest, InvalidRegularExpression)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"(", L"*.txt", L"XR"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), L"a.txt"), IsFalse());
}

//! 空の検索キー: ファイル名の一覧になる
TEST_F(GrepCommandLineTest, EmptyKeyListsFiles)
{
	AddBasicFiles();
	Grep(L"", L"*.txt", L"XS");
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, L"a.txt"), IsTrue());
	EXPECT_THAT(Contains(text, L"b.txt"), IsTrue());
	EXPECT_THAT(Contains(text, L"d.txt"), IsTrue());
	EXPECT_THAT(Contains(text, L"c.log"), IsFalse());
}

// ---------------------------------------------------------------------------
// 出力形式
// ---------------------------------------------------------------------------

//! 1 / 2 / 3: 出力形式が変わってもヒット数は同じ
TEST_F(GrepCommandLineTest, OutputStyles)
{
	AddBasicFiles();
	for (const auto opt : { L"XS1", L"XS2", L"XS3", L"XS2B", L"XS2D", L"XS1BD", L"XS3BD" }) {
		ResetDocument();
		EXPECT_THAT(Grep(L"HIT", L"*.txt", opt), Eq(4u)) << opt;
	}
}

//! 空の検索キー: ベースフォルダー名・フォルダー名の見出しは、出力形式3(結果のみ)では出さない
TEST_F(GrepCommandLineTest, EmptyKeyFolderHeadings)
{
	AddBasicFiles();
	// 見出しの行(「◎」「■」で始まる行)を、印と何の見出しか(base・sub・空)にして、出た順に返す
	const auto headings = [this](std::wstring_view opt) {
		ResetDocument();
		Grep(L"", L"*.txt", opt);
		std::vector<std::wstring> result;
		std::wistringstream lines(GetDocumentText());
		for (std::wstring line; std::getline(lines, line); ) {
			if (line.ends_with(L'\r')) {
				line.pop_back();
			}
			if (!line.starts_with(L"◎") && !line.starts_with(L"■")) {
				continue;
			}
			// 引用符を含む文字列はマクロの外で作る(C2017 の回避)
			const std::wstring subEnd = LR"(sub")";
			std::wstring kind = line.substr(0, 1);
			if (1 < line.size()) {
				kind += line.ends_with(subEnd) ? L"sub" : L"base";
			}
			result.push_back(kind);
		}
		return result;
	};
	EXPECT_THAT(headings(L"XS1B"), ::testing::ElementsAre(L"■base"));
	EXPECT_THAT(headings(L"XS1BD"), ::testing::ElementsAre(L"◎base", L"■", L"■sub"));
	EXPECT_THAT(headings(L"XS1D"), ::testing::ElementsAre(L"■base", L"■sub"));
	for (const auto opt : { L"XS3B", L"XS3BD", L"XS3D" }) {
		EXPECT_THAT(headings(opt), IsEmpty()) << opt;
	}
}

//! 出力形式と行単位・ファイル名のみの組み合わせ
TEST_F(GrepCommandLineTest, OutputStylesWithEmptyKey)
{
	AddBasicFiles();
	for (const auto opt : { L"XS1", L"XS2", L"XS3", L"XS2B", L"XS2D", L"XS3BD" }) {
		ResetDocument();
		Grep(L"", L"*.txt", opt);
		EXPECT_THAT(Contains(GetDocumentText(), L"d.txt"), IsTrue()) << opt;
	}
}

//! H: ヘッダー・フッターを出さない
TEST_F(GrepCommandLineTest, NoHeader)
{
	AddBasicFiles();
	Grep(L"HIT", L"*.txt", L"X");
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_EXCLUDE_FILE)), IsTrue());
	ResetDocument();
	Grep(L"HIT", L"*.txt", L"XH");
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, LS(STR_GREP_EXCLUDE_FILE)), IsFalse());
	EXPECT_THAT(Contains(text, MatchCountText(3)), IsFalse());
	EXPECT_THAT(Contains(text, FileCountText(STR_GREP_MATCH_FILES, 1, 2)), IsFalse());
	EXPECT_THAT(Contains(text, ResourcePrefix(STR_GREP_TIMER)), IsFalse());
	EXPECT_THAT(Contains(text, L"a.txt"), IsTrue());
}

//! 件数の行の次に、一致したファイルと対象のファイルの数(検索キーが空なら出さない)、最後に処理時間を出す
TEST_F(GrepCommandLineTest, FileCountAndTimeAfterMatchCount)
{
	AddBasicFiles();
	Grep(L"HIT", L"*.txt", L"XS");
	auto text = GetDocumentText();
	EXPECT_THAT(LineContaining(text, ResourcePrefix(STR_GREP_TIMER)), ::testing::Not(IsEmpty()));
	EXPECT_THAT(text, ::testing::EndsWith(LineContaining(text, ResourcePrefix(STR_GREP_TIMER)) + L"\n"));
	EXPECT_THAT(RemoveTimerLine(text), ::testing::EndsWith(MatchCountText(4) + FileCountText(STR_GREP_MATCH_FILES, 2, 3)));

	ResetDocument();
	Grep(L"", L"*.txt", L"XS");
	text = GetDocumentText();
	EXPECT_THAT(LineContaining(text, ResourcePrefix(STR_GREP_TIMER)), ::testing::Not(IsEmpty()));
	EXPECT_THAT(RemoveTimerLine(text), ::testing::EndsWith(MatchCountText(3)));
}

//! U: 標準出力に出し、文書には出さない
TEST_F(GrepCommandLineTest, Stdout)
{
	AddBasicFiles();
	StdoutCapture capture(folder.Path() / L"out.stdout");	// *.txt に一致しない名前にする
	ASSERT_THAT(capture.IsOpen(), IsTrue());
	Grep(L"HIT", L"*.txt", L"XU");
	const auto output = capture.Read();
	EXPECT_THAT(output.find("a.txt"), Ne(std::string::npos));
	EXPECT_THAT(output.find("HIT"), Ne(std::string::npos));
	EXPECT_THAT(Contains(GetDocumentText(), L"a.txt"), IsFalse());
}

/*!
	U: 標準出力を、検索するフォルダーの中の *.txt に一致するファイルに受けても、そのファイルは検索しない

	受けたファイルを検索すると、それまでに書いた見出し・結果の行(検索キーを含む)を見つけてしまう。
*/
TEST_F(GrepCommandLineTest, StdoutFileIsNotSearched)
{
	AddBasicFiles();
	StdoutCapture capture(folder.Path() / L"result.txt");
	ASSERT_THAT(capture.IsOpen(), IsTrue());
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XU"), Eq(3u));
	const auto output = capture.Read();
	EXPECT_THAT(output.find("a.txt"), Ne(std::string::npos));
	EXPECT_THAT(output.find("result.txt"), Eq(std::string::npos));
}

//! U: Grep 置換でも、標準出力を受けるファイルは置換しない
TEST_F(GrepCommandLineTest, StdoutFileIsNotReplaced)
{
	AddBasicFiles();
	StdoutCapture capture(folder.Path() / L"result.txt");
	ASSERT_THAT(capture.IsOpen(), IsTrue());
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XU", LR"(-GREPR="REP")"), Eq(3u));
	const auto output = capture.Read();
	EXPECT_THAT(output.find("result.txt"), Eq(std::string::npos));
	EXPECT_THAT(folder.Exists(L"result.txt.skrnew"), IsFalse());
}

/*!
	標準出力を受けるファイルと名前が同じでも、開けないファイル(列挙の後で消えたなど)は、標準出力を受けるファイルとしない

	名前は大文字・小文字を区別せずに比べるので、開いて確かめるところまで進む。
*/
TEST_F(GrepCommandLineTest, StdoutFileCheckSkipsUnopenableFile)
{
	const grep::SGrepStdoutFile stdoutFile{ L"result.txt", 0, 0 };
	EXPECT_THAT(grep::IsStdoutFile(folder.Path().native(), L"RESULT.TXT", stdoutFile), IsFalse());
}

//! 10 件ごとにまとめて出力する経路(同じファイルで 12 件)
TEST_F(GrepCommandLineTest, ManyHits)
{
	std::string lines;
	for (int i = 0; i < 12; ++i) {
		lines += "HIT\r\n";
	}
	folder.AddFile(L"many.txt", lines);
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XP"), Eq(12u));
}

//! リアルタイム表示: 結果を早めに出す経路を通っても、件数と結果は変わらない
TEST_F(GrepCommandLineTest, RealTimeView)
{
	AddBasicFiles();
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto saved = search.m_bGrepRealTimeView;
	search.m_bGrepRealTimeView = TRUE;
	const auto hitCount = Grep(L"HIT", L"*.txt", L"XS");
	search.m_bGrepRealTimeView = saved;	// 後続のテストのために戻す

	EXPECT_THAT(hitCount, Eq(4u));
	EXPECT_THAT(Contains(GetDocumentText(), L"d.txt"), IsTrue());
}

// ---------------------------------------------------------------------------
// 対象ファイル・フォルダー
// ---------------------------------------------------------------------------

//! 除外ファイル・除外フォルダー
TEST_F(GrepCommandLineTest, ExcludeFileAndFolder)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", L"*.txt;!a.txt", L"XS"), Eq(1u));
	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", L"*.txt;#sub", L"XS"), Eq(3u));
}

/*!
	「,」を含む除外(ダイアログが C0 の修正後に組み立てる形 `#"obj,old";!"a,b.txt"`)

	Grep 実行側の解析の回帰テスト。ダイアログ側の連結の不具合(Issue #2677)は GrepDialogTest.ExcludePatternsWithComma で検出する。
*/
TEST_F(GrepCommandLineTest, ExcludePatternsWithComma)
{
	for (const auto name : { L"a,b.txt", L"b.txt", L"keep.txt", LR"(obj,old\x.txt)", LR"(obj\x.txt)", LR"(old\x.txt)" }) {
		folder.AddFile(name, "HIT\r\n");
	}
	EXPECT_THAT(Grep(L"HIT", LR"(*.txt;#""obj,old"";!""a,b.txt"")", L"XS"), Eq(4u));
	const auto text = GetDocumentText();
	EXPECT_THAT(LineContaining(text, L"a,b.txt(").empty(), IsTrue());
	EXPECT_THAT(LineContaining(text, LR"(obj,old\x.txt()").empty(), IsTrue());
	EXPECT_THAT(LineContaining(text, LR"(\obj\x.txt()").empty(), IsFalse());
}

//! 除外フォルダーの末尾に \ が付いていても除外する
TEST_F(GrepCommandLineTest, ExcludeFolderWithTrailingBackslash)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", LR"(#sub\;*.txt)", L"XS"), Eq(3u));
	EXPECT_THAT(Contains(GetDocumentText(), L"d.txt"), IsFalse());
}

//! フォルダー部分のある除外ファイル・除外フォルダーは、サブフォルダーも検索するときに効く。どのフォルダーの下の sub でも同じ
TEST_F(GrepCommandLineTest, ExcludeWithSubFolder)
{
	for (const auto name : { L"d.txt", LR"(sub\d.txt)", LR"(sub\e.txt)", LR"(sub\obj\f.txt)", LR"(obj\f.txt)", LR"(other\sub\d.txt)" }) {
		folder.AddFile(name, "HIT\r\n");
	}
	EXPECT_THAT(Grep(L"HIT", LR"(*.txt;!sub\d.txt;#sub\obj)", L"XS"), Eq(3u));
	const auto text = GetDocumentText();
	EXPECT_THAT(LineContaining(text, LR"(sub\d.txt()"), IsEmpty());
	EXPECT_THAT(LineContaining(text, LR"(sub\obj\f.txt()"), IsEmpty());
	EXPECT_THAT(LineContaining(text, LR"(sub\e.txt()"), ::testing::Not(IsEmpty()));
}

//! サブフォルダーの名前の大文字・小文字がファイルの指定と違っても、同じファイルを 2 回検索しない
TEST_F(GrepCommandLineTest, KeyWithFolderCaseSearchesOnce)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", LR"(*.txt;SUB\*.txt)", L"XS"), Eq(4u));
}

//! フォルダーを重ねて指定しても、同じファイルは 1 回だけ検索する(指定の順と、大文字・小文字によらない)
TEST_F(GrepCommandLineTest, OverlappedFoldersSearchOnce)
{
	folder.AddFile(LR"(p\x.txt)", "HIT\r\n");
	folder.AddFile(LR"(p\q\y.txt)", "HIT\r\n");
	const auto outer = (folder.Path() / L"p").native();
	const auto inner = (folder.Path() / LR"(P\Q)").native();
	for (const auto& folders : { outer + L";" + inner, inner + L";" + outer, outer + L";" + outer }) {
		ResetDocument();
		const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT=XS)", folders);
		EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(2u)) << folders;
	}
}

//! 複数のフォルダー(; 区切り)と、; を含むフォルダー名(引用符付き)
TEST_F(GrepCommandLineTest, MultipleFolders)
{
	folder.AddFile(LR"(p\x.txt)", "HIT\r\n");
	folder.AddFile(LR"(q;r\y.txt)", "HIT\r\n");
	const auto p = (folder.Path() / L"p").native();
	const auto qr = (folder.Path() / L"q;r").native();
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{};""{}""" -GOPT=X)", p, qr);
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(2u));
}

/*!
	存在しないフォルダーを指定すると、メッセージを出して検索しない(Issue #2707)

	-GOPT=X の有無に依らない。X が無いと、検索後に存在しないフォルダーへ移ろうとして std::system_error になっていた。
*/
TEST_F(GrepCommandLineTest, NonexistentFolder)
{
	AddBasicFiles();
	auto pUser32 = (MockUser32*)User32::getInstance();
	const std::wstring message = LS(STR_DLGGREP5);
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(message), _, _, _)).Times(2).WillRepeatedly(Return(IDOK));

	const auto before = std::filesystem::current_path();
	const auto none = (folder.Path() / L"none").native();
	for (const auto opt : { L"X", L"" }) {
		ResetDocument();
		const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT={})", none, opt);
		DWORD hitCount = 1;
		EXPECT_NO_THROW(hitCount = RunGrep(ParseGrepCommandLine(args))) << opt;
		EXPECT_THAT(hitCount, Eq(0u)) << opt;
		EXPECT_THAT(GetDocumentText().empty(), IsTrue()) << opt;
	}
	EXPECT_THAT(std::filesystem::equivalent(std::filesystem::current_path(), before), IsTrue());
}

//! フォルダーの指定に 1 つでも存在しないもの(またはフォルダーでないもの)があれば、全体を検索しない
TEST_F(GrepCommandLineTest, InvalidFolderStopsBeforeSearch)
{
	AddBasicFiles();
	const auto base = folder.Path().native();
	const auto none = (folder.Path() / L"none").native();
	const auto file = (folder.Path() / L"a.txt").native();
	const std::vector<std::wstring> lists{
		std::format(L"{};{}", none, base),	// 先頭が存在しない
		std::format(L"{};{}", base, none),	// 2 つ目が存在しない
		file,								// ファイルはフォルダーではない
	};

	auto pUser32 = (MockUser32*)User32::getInstance();
	const std::wstring message = LS(STR_DLGGREP5);
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(message), _, _, _)).Times(int(lists.size())).WillRepeatedly(Return(IDOK));

	for (const auto& list : lists) {
		ResetDocument();
		const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT=X)", list);
		EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(0u)) << list;
		EXPECT_THAT(GetDocumentText().empty(), IsTrue()) << list;
	}
}

//! フォルダーの指定が無い(-GFOLDER なし・空・; だけ)ときも、メッセージを出して検索しない
TEST_F(GrepCommandLineTest, NoFolderStopsBeforeSearch)
{
	const std::vector<std::wstring> folderArgs{ L"", LR"(-GFOLDER="")", LR"(-GFOLDER=";")" };

	auto pUser32 = (MockUser32*)User32::getInstance();
	const std::wstring message = LS(STR_DLGGREP5);
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(message), _, _, _)).Times(int(folderArgs.size())).WillRepeatedly(Return(IDOK));

	for (const auto& folderArg : folderArgs) {
		ResetDocument();
		const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" {} -GOPT=X)", folderArg);
		EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(0u)) << folderArg;
		EXPECT_THAT(GetDocumentText().empty(), IsTrue()) << folderArg;
	}
}

//! Grep 置換: フォルダーに存在しないものがあれば、ファイルを書き換える前に止まる
TEST_F(GrepCommandLineTest, InvalidFolderDoesNotReplace)
{
	AddBasicFiles();
	auto pUser32 = (MockUser32*)User32::getInstance();
	const std::wstring message = LS(STR_DLGGREP5);
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(message), _, _, _)).WillOnce(Return(IDOK));

	const auto list = std::format(L"{};{}", folder.Path().native(), (folder.Path() / L"none").native());
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="a.txt" -GFOLDER="{}" -GOPT=X -GREPR="REP")", list);
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(0u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq(std::string("HIT x HIT\r\nnone\r\nHIT\r\n")));
	EXPECT_THAT(folder.Exists(L"a.txt.skrnew"), IsFalse());
}

//! 末尾に \ が付いた実在するフォルダーは弾かない(FindFirstFile 系の確認では末尾の \ で失敗するため)
TEST_F(GrepCommandLineTest, FolderWithTrailingBackslash)
{
	AddBasicFiles();
	auto gi = ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"X"));
	const auto withYen = folder.Path().native() + L"\\";
	gi.cmGrepFolder.SetString(withYen.c_str());
	EXPECT_THAT(RunGrep(gi), Eq(3u));
}

//! ファイル指定の誤り: フォルダー部分のワイルドカード、絶対パスの検索対象
TEST_F(GrepCommandLineTest, InvalidFileKeys)
{
	AddBasicFiles();
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).Times(2).WillRepeatedly(Return(IDOK));
	EXPECT_THAT(Grep(L"HIT", LR"(sub*\a.txt)", L"X"), Eq(0u));
	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", LR"(C:\x\*.txt)", L"X"), Eq(0u));
}

//! 開けないファイルはメッセージを結果に出して続ける。メッセージには開けなかった理由(共有違反)を付ける
TEST_F(GrepCommandLineTest, FileOpenError)
{
	AddBasicFiles();
	const auto locked = folder.Path() / L"a.txt";
	HANDLE hLocked = ::CreateFileW(locked.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XS"), Eq(1u));
	::CloseHandle(hLocked);
	const auto prefix = ResourcePrefix(STR_GREP_ERR_FILEOPEN);
	EXPECT_THAT(Contains(GetDocumentText(), prefix), IsTrue());
	// 文言の「%s」から後ろ(ファイル名・理由・改行)が、共有違反で開けなかったときの行と同じ
	const auto expected = grep::FormatFileOpenError(L"a.txt", ERROR_SHARING_VIOLATION).substr(prefix.length());
	EXPECT_THAT(Contains(GetDocumentText(), L"\\" + expected), IsTrue());
}

/*!
	読めなかったフォルダーは、理由を付けて結果に 1 行だけ出し、残りのフォルダーの検索を続ける

	先の無いジャンクションは、フォルダーとして見つかるが、中を読めない。
	ファイルの指定ごと(2 つ)と、サブフォルダーの列挙で失敗しても、出すのは 1 行。
*/
TEST_F(GrepCommandLineTest, FolderReadError)
{
	AddBasicFiles();
	const Junction broken(folder.Path() / L"broken", folder.Path() / L"none");
	ASSERT_THAT(broken.IsCreated(), IsTrue());

	EXPECT_THAT(Grep(L"HIT", L"*.txt;*.none", L"XS"), Eq(4u));

	const auto text = GetDocumentText();
	const auto prefix = ResourcePrefix(STR_GREP_ERR_FOLDERREAD);
	const auto expected = grep::FormatFolderReadError(L"broken", ERROR_PATH_NOT_FOUND).substr(prefix.length());
	EXPECT_THAT(Contains(text, L"\\" + expected), IsTrue());
	EXPECT_THAT(text.find(prefix), Eq(text.rfind(prefix)));	// 1 行だけ
}

//! 上のフォルダーに戻るジャンクションはたどらない(同じファイルを何度も検索しない)。先が、検索するフォルダーより上のときも同じ
TEST_F(GrepCommandLineTest, JunctionToUpperFolderIsSkipped)
{
	folder.AddFile(LR"(top\a.txt)", "HIT\r\n");
	folder.AddFile(LR"(top\sub\b.txt)", "HIT\r\n");
	const Junction upper(folder.Path() / LR"(top\sub\upper)", folder.Path() / L"top");
	ASSERT_THAT(upper.IsCreated(), IsTrue());

	const std::vector<std::pair<std::wstring, DWORD>> cases{ { L"top", 2u }, { LR"(top\sub)", 1u } };
	for (const auto& [name, expected] : cases) {
		ResetDocument();
		const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}\{}" -GOPT=XS)", folder.Path().native(), name);
		EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(expected)) << name;
		// 飛ばしたことは、読めなかったフォルダーとしては出さない
		EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_ERR_FOLDERREAD)), IsFalse()) << name;
	}
}

//! 上のフォルダーに戻らないジャンクションは、たどって検索する
TEST_F(GrepCommandLineTest, JunctionToOtherFolderIsSearched)
{
	folder.AddFile(LR"(top\a.txt)", "HIT\r\n");
	folder.AddFile(LR"(other\deep\b.txt)", "HIT\r\n");
	const Junction link(folder.Path() / LR"(top\link)", folder.Path() / L"other");
	ASSERT_THAT(link.IsCreated(), IsTrue());

	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}\top" -GOPT=XS)", folder.Path().native());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(2u));
	EXPECT_THAT(LineContaining(GetDocumentText(), LR"(top\link\deep\b.txt()"), ::testing::Not(IsEmpty()));
}

//! 2 つのフォルダーが互いをジャンクションで指していても、それぞれを 1 回だけ検索する
TEST_F(GrepCommandLineTest, MutualJunctionsSearchOnce)
{
	folder.AddFile(LR"(p\a.txt)", "HIT\r\n");
	folder.AddFile(LR"(q\b.txt)", "HIT\r\n");
	const Junction toQ(folder.Path() / LR"(p\to_q)", folder.Path() / L"q");
	const Junction toP(folder.Path() / LR"(q\to_p)", folder.Path() / L"p");
	ASSERT_THAT(toQ.IsCreated(), IsTrue());
	ASSERT_THAT(toP.IsCreated(), IsTrue());

	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}\p" -GOPT=XS)", folder.Path().native());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(2u));
}

/*!
	「ファイルを開けなかった」行は、理由が取れたら、文言の末尾の改行の前に空白を挟んで Windows のメッセージを付ける

	メッセージの文は OS の言語で決まるので、文そのものは比べない。
	理由が取れないとき(0、メッセージの無いコード)は、理由を付けない(今までと同じ行)。
*/
TEST_F(GrepCommandLineTest, FileOpenErrorLine)
{
	const std::wstring path = LR"(C:\x\a.txt)";
	std::wstring plain = LS(STR_GREP_ERR_FILEOPEN);
	plain.replace(plain.find(L"%s"), 2, path);
	ASSERT_THAT(plain, ::testing::EndsWith(L"\r\n"));
	const std::wstring head = plain.substr(0, plain.length() - 2) + L" ";

	EXPECT_THAT(grep::FormatFileOpenError(path.c_str(), 0), StrEq(plain));
	EXPECT_THAT(grep::FormatFileOpenError(path.c_str(), 0x2000FFFFu), StrEq(plain));	// システムにメッセージの無いコード

	for (const DWORD dwError : { DWORD(ERROR_FILE_NOT_FOUND), DWORD(ERROR_ACCESS_DENIED), DWORD(ERROR_SHARING_VIOLATION), DWORD(ERROR_TIMEOUT) }) {
		SCOPED_TRACE(dwError);
		const std::wstring line = grep::FormatFileOpenError(path.c_str(), dwError);
		ASSERT_THAT(line, StartsWith(head));
		ASSERT_THAT(line, ::testing::EndsWith(L"\r\n"));
		// 理由は 1 行で、前後に空白や改行が残らない
		const std::wstring reason = line.substr(head.length(), line.length() - head.length() - 2);
		EXPECT_THAT(reason, ::testing::Not(IsEmpty()));
		EXPECT_THAT(reason.find_first_of(L"\r\n"), Eq(std::wstring::npos));
		EXPECT_THAT(reason, ::testing::Not(::testing::EndsWith(L" ")));
	}
	// 理由が違えば、付く文も違う
	EXPECT_THAT(grep::FormatFileOpenError(path.c_str(), ERROR_FILE_NOT_FOUND), StrNe(grep::FormatFileOpenError(path.c_str(), ERROR_ACCESS_DENIED)));
}

//! X が無いと、カレントディレクトリが検索したフォルダーに移る
TEST_F(GrepCommandLineTest, ChangesCurrentDirectoryWithoutX)
{
	AddBasicFiles();
	Grep(L"HIT", L"*.txt", L"");
	EXPECT_THAT(std::filesystem::equivalent(std::filesystem::current_path(), folder.Path()), IsTrue());
}

// ---------------------------------------------------------------------------
// 文字コード
// ---------------------------------------------------------------------------

//! K(自動判別): SJIS と UTF-8 の両方で日本語が見つかる
TEST_F(GrepCommandLineTest, CharsetAutoDetect)
{
	// 「テストの文章です。日本語のファイル」: 判別しやすいよう長めにする
	folder.AddFile(L"sjis.txt", "\x83\x65\x83\x58\x83\x67\x82\xCC\x95\xB6\x8F\xCD\x82\xC5\x82\xB7\x81\x42\x93\xFA\x96\x7B\x8C\xEA\x82\xCC\x83\x74\x83\x40\x83\x43\x83\x8B\r\n");
	folder.AddFile(L"utf8.txt", "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88\xE3\x81\xAE\xE6\x96\x87\xE7\xAB\xA0\xE3\x81\xA7\xE3\x81\x99\xE3\x80\x82\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x81\xAE\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83\xAB\r\n");
	EXPECT_THAT(Grep(L"テスト", L"*.txt", L"XK"), Eq(2u));
}

//! -GCODE で文字コードを固定する(UTF-8 固定なら SJIS のファイルは見つからない)
TEST_F(GrepCommandLineTest, CharsetFixed)
{
	folder.AddFile(L"utf8.txt", "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88\r\n");
	folder.AddFile(L"sjis.txt", "\x83\x65\x83\x58\x83\x67\r\n");
	EXPECT_THAT(Grep(L"テスト", L"*.txt", L"X", std::format(L"-GCODE={}", int(CODE_UTF8))), Eq(1u));
}

// ---------------------------------------------------------------------------
// Grep 置換
// ---------------------------------------------------------------------------

//! 置換: ファイルが書き換わる
TEST_F(GrepCommandLineTest, Replace)
{
	AddBasicFiles();
	Grep(L"HIT", L"a.txt", L"X", LR"(-GREPR="REP")");
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
	EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
	EXPECT_THAT(folder.Exists(L"a.txt.skrnew"), IsFalse());
}

//! 置換: 一致しないファイルは書き換えない
TEST_F(GrepCommandLineTest, ReplaceNoHitKeepsFile)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"HIT", L"b.txt", L"X", LR"(-GREPR="REP")"), Eq(0u));
	EXPECT_THAT(folder.ReadFile(L"b.txt"), Eq("none\r\n"));
}

//! 置換 + O(バックアップ): 元のファイルが .skrold に残る。既存の .skrold は置き換わる
TEST_F(GrepCommandLineTest, ReplaceWithBackup)
{
	AddBasicFiles();
	folder.AddFile(L"a.txt.skrold", "old backup\r\n");
	Grep(L"HIT", L"a.txt", L"XO", LR"(-GREPR="REP")");
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
}

//! 置換 + O: 既存の .skrold を置き換えられないと、結果にメッセージを出し、元のファイルと .skrold は変わらない
TEST_F(GrepCommandLineTest, ReplaceBackupDeleteError)
{
	AddBasicFiles();
	folder.AddFile(L"a.txt.skrold", "old backup\r\n", FILE_ATTRIBUTE_READONLY);
	Grep(L"HIT", L"a.txt", L"XO", LR"(-GREPR="REP")");
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_REP_ERR_REPLACE)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("old backup\r\n"));
}

//! 置換: 読み取り専用のファイルは置き換えられないので、結果にメッセージを出す
TEST_F(GrepCommandLineTest, ReplaceReadOnlyFile)
{
	folder.AddFile(L"ro.txt", "HIT\r\n", FILE_ATTRIBUTE_READONLY);
	Grep(L"HIT", L"ro.txt", L"X", LR"(-GREPR="REP")");
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_REP_ERR_REPLACE)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"ro.txt"), Eq("HIT\r\n"));
}

//! 置換 + 正規表現(後方参照)
TEST_F(GrepCommandLineTest, ReplaceRegularExpression)
{
	folder.AddFile(L"r.txt", "HIT HAT\r\n");
	Grep(L"H(.)T", L"r.txt", L"XR", LR"(-GREPR="Z$1Z")");
	EXPECT_THAT(folder.ReadFile(L"r.txt"), Eq("ZIZ ZAZ\r\n"));
}

//! 置換 + 行単位・ファイルごと最初のみ
TEST_F(GrepCommandLineTest, ReplaceWithOutputOptions)
{
	AddBasicFiles();
	Grep(L"HIT", L"a.txt", L"XP", LR"(-GREPR="REP")");
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
	ResetDocument();
	folder.AddFile(L"a.txt", "HIT x HIT\r\nnone\r\nHIT\r\n");
	Grep(L"HIT", L"a.txt", L"XF", LR"(-GREPR="REP")");
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
}

/*!
	置換 + C(クリップボードから貼り付け): クリップボードの内容で置換する。見出しの「置換後」の行は改行で終わる(#2878)
*/
TEST_F(GrepCommandLineTest, ReplaceWithClipboard)
{
	AddBasicFiles();

	Ole32::setInstance<MockOle32>();

	const auto data = CDataObject::make_instance(L"CLIP");

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleGetClipboard(_))
		.WillOnce(Invoke([&data] (
			LPDATAOBJECT* ppDataObject
		)
		{
			*ppDataObject = data;

			data->AddRef();

			return S_OK;
		}));

	Grep(L"HIT", L"a.txt", L"XC", LR"(-GREPR="unused")");
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("CLIP x CLIP\r\nnone\r\nCLIP\r\n"));

	// 見出しの「置換後」の行は改行で終わり、次の行が「検索対象」になる
	const auto header = std::format(L"{}{}\r\n{}", LS(STR_GREP_REPLACE_TO), LS(STR_GREP_PASTE_CLIPBOAD), LS(STR_GREP_SEARCH_TARGET));
	EXPECT_THAT(Contains(GetDocumentText(), header), IsTrue()) << header;

	Ole32::resetInstance();
}

/*!
	置換 + C(クリップボードから貼り付け): クリップボードが空なら、出力先のビューの検索語・検索オプション・色分けの印を変えない(#2868)

	マクロの GrepReplace(0x100000)・コマンドライン(-GOPT=C)は、Grep 置換ダイアログのクリップボードの確かめを通らない。
	CGrepAgent::DoGrep() はエラーのメッセージを出して 0 を返す。
	他の 0 を返す経路と同じく、操作ブロックも片付ける。
*/
TEST_F(GrepCommandLineTest, ReplaceWithEmptyClipboardKeepsViewSearch)
{
	AddBasicFiles();

	// 出力先のビューの検索語・検索オプション・色分けの印・検索キーシーケンスを、Grep の条件と全部違う値にしておく
	auto& view = pcEditWnd->GetActiveView();
	const SSearchOption viewOption(true, true, true);
	const int viewSequence = GetDllShareData().m_Common.m_sSearch.m_nSearchKeySequence - 1;
	view.m_strCurSearchKey = L"before";
	view.m_sCurSearchOption = viewOption;
	view.m_bCurSrchKeyMark = false;
	view.m_nCurSearchKeySequence = viewSequence;
	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());	// 前提

	Ole32::setInstance<MockOle32>();

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleGetClipboard(_))
		.Times(CClipboard::CLIPBOARD_RETRY_COUNT)
		.WillRepeatedly(Return(CLIPBRD_E_CANT_OPEN));

	std::wstring shown;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
		shown = text ? text : L"";
		return IDOK;
	}));

	EXPECT_THAT(Grep(L"HIT", L"a.txt", L"XC", LR"(-GREPR="unused")"), Eq(0u));

	// クリップボードが取れずに戻る経路を通った
	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGREPLC_CLIPBOARD))));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));

	// 出力先のビューは変わらない
	EXPECT_THAT(view.m_strCurSearchKey, Eq(L"before"));
	EXPECT_THAT(view.m_sCurSearchOption, Eq(viewOption));
	EXPECT_THAT(view.m_bCurSrchKeyMark, IsFalse());
	EXPECT_THAT(view.m_nCurSearchKeySequence, Eq(viewSequence));

	// 操作ブロックは残らない
	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());

	Ole32::resetInstance();
}

// ---------------------------------------------------------------------------
// 状態
// ---------------------------------------------------------------------------

/*!
	Grep 実行中は再入しない

	Debug ビルドでは、再入の分岐の assert_warning が ::DebugBreak() を呼び、
	デバッガーが無いと止まるので飛ばす(Release ビルドで確かめる)。
	　↓
	CGrepAgent::DoGrepの再入防止機構を変更し、ビルド種別に依らずテストできるよう改善済み。
*/
TEST_F(GrepCommandLineTest, RejectsReentry)
{
	// Grep実行中のフラグを立てる
	CEditApp::getInstance()->m_pcGrepAgent->m_bGrepRunning = true;

	EXPECT_THAT(([this] {
			// Grep実行中のフラグが立った状態でGrep開始要求する
			Grep(L"HIT", L"*.txt", L"X");
		}),
		ThrowsMessage<std::domain_error>(Eq("The DoGrep method is not reentrant"))
	);

	// テストで立てたフラグは、ここで戻す(TearDown は残っていたら失敗にする)
	CEditApp::getInstance()->m_pcGrepAgent->m_bGrepRunning = false;
}

//! Grep 実行中は閉じられない。実行後は閉じられる
TEST_F(GrepCommandLineTest, OnBeforeClose)
{
	auto pGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));
	pGrepAgent->m_bGrepRunning = true;
	EXPECT_THAT(pGrepAgent->OnBeforeClose(), Eq(CALLBACK_INTERRUPT));
	pGrepAgent->m_bGrepRunning = false;
	EXPECT_THAT(pGrepAgent->OnBeforeClose(), Eq(CALLBACK_CONTINUE));
}

//! 保存すると Grep モードでなくなる
TEST_F(GrepCommandLineTest, OnAfterSaveLeavesGrepMode)
{
	AddBasicFiles();
	Grep(L"HIT", L"*.txt", L"X");
	auto pGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	EXPECT_THAT(pGrepAgent->m_bGrepMode, IsTrue());
	pGrepAgent->OnAfterSave(SSaveInfo());
	EXPECT_THAT(pGrepAgent->m_bGrepMode, IsFalse());
}

//! Grep の実行中は、編集と保存の機能が使えない。選択はできる(#2884)
TEST_F(GrepCommandLineTest, EditAndSaveDisabledWhileRunning)
{
	auto pGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	const auto isEnabled = [](EFunctionCode nId) { return IsFuncEnable(pcEditDoc.get(), &GetDllShareData(), nId); };
	const std::vector<EFunctionCode> forbidden{
		F_WCHAR, F_IME_CHAR, F_INSTEXT_W, F_UNDO, F_REDO, F_DELETE, F_REPLACE_ALL,
		F_INSFILE, F_INSBOXTEXT, F_CTRL_CODE, F_RECONVERT,
		F_FILESAVE, F_FILESAVEAS_DIALOG, F_FILESAVEAS, F_FILESAVE_QUIET, F_FILESAVECLOSE,
	};

	pGrepAgent->m_bGrepRunning = true;
	for (const auto nId : forbidden) {
		EXPECT_THAT(isEnabled(nId), IsFalse()) << int(nId);
	}
	EXPECT_THAT(isEnabled(F_SELECTALL), IsTrue());
	// Grep の実行中かどうかは文書の特性ではないので、文書の書き換え禁止の判定には入れない
	EXPECT_THAT(pcEditDoc->IsModificationForbidden(F_WCHAR), IsFalse());
	pGrepAgent->m_bGrepRunning = false;

	EXPECT_THAT(isEnabled(F_WCHAR), IsTrue());
	EXPECT_THAT(isEnabled(F_INSFILE), IsTrue());
	EXPECT_THAT(isEnabled(F_FILESAVEAS_DIALOG), IsTrue());
}

//! Grep の実行中は、保存の処理を中断する(#2884)
TEST_F(GrepCommandLineTest, OnCheckSaveInterruptsWhileRunning)
{
	auto pGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));
	SSaveInfo sSaveInfo;
	pGrepAgent->m_bGrepRunning = true;
	EXPECT_THAT(pGrepAgent->OnCheckSave(&sSaveInfo), Eq(CALLBACK_INTERRUPT));
	pGrepAgent->m_bGrepRunning = false;
	EXPECT_THAT(pGrepAgent->OnCheckSave(&sSaveInfo), Eq(CALLBACK_CONTINUE));
}

// ---------------------------------------------------------------------------
// 文字コードの自動判別(イレギュラーケース)
// ---------------------------------------------------------------------------

/*!
	自動判別: 各文字コードのファイルを判別し、結果の行に文字コード名が付くこと

	B3 で書き換えた「文字コード名を結果に付ける」行(DoGrepFile() の自動判別の分岐)もここで通る。
*/
TEST_F(GrepCommandLineTest, CharsetAutoDetectEachEncoding)
{
	struct EncodedFile {
		const wchar_t* name;
		std::string bytes;
		ECodeType expected;
	};
	const auto text = JapaneseLines();
	const std::vector<EncodedFile> files{
		{ L"sjis.txt", Encode(text, 932), CODE_SJIS },
		{ L"euc.txt", Encode(text, 20932), CODE_EUC },
		{ L"jis.txt", Encode(text, 50220), CODE_JIS },
		{ L"utf8.txt", Encode(text, CP_UTF8), CODE_UTF8 },
		{ L"utf8bom.txt", std::string(Utf8Bom) + Encode(text, CP_UTF8), CODE_UTF8 },
		{ L"utf16le.txt", EncodeUtf16(text, false, true), CODE_UNICODE },
		{ L"utf16be.txt", EncodeUtf16(text, true, true), CODE_UNICODEBE },
	};
	for (const auto& file : files) {
		folder.AddFile(file.name, file.bytes);
	}

	EXPECT_THAT(Grep(L"テスト", L"*.txt", L"XK"), Eq(DWORD(files.size() * 3)));
	const auto result = GetDocumentText();
	for (const auto& file : files) {
		SCOPED_TRACE(file.name);
		const auto line = LineContaining(result, file.name);
		ASSERT_THAT(line.empty(), IsFalse());
		EXPECT_THAT(Contains(line, CodeBracket(file.expected)), IsTrue()) << line;
	}
}

/*!
	自動判別: BOM の無い UTF-16

	【要実測】判別できるかは判別処理次第。初回の実行結果を見て、判別できなければ期待値を 0 にし、
	テスト名とコメントに【現状の制限】と書く。
*/
TEST_F(GrepCommandLineTest, CharsetAutoDetectUtf16WithoutBom)
{
	folder.AddFile(L"u16.txt", EncodeUtf16(JapaneseLines(), false, false));
	EXPECT_THAT(Grep(L"テスト", L"*.txt", L"XK"), Eq(3u));
}

/*!
	自動判別: 検索キーが空のファイルの一覧も、検索と同じ長さで判別する

	先頭の約 25KB が ASCII だけで、最後の行だけ SJIS のファイル。
	先頭 16384 バイトだけで判別すると既定の文字コード(UTF-8)になり、32768 バイトなら SJIS になる。
*/
TEST_F(GrepCommandLineTest, CharsetAutoDetectFileListSameAsSearch)
{
	std::string text;
	while (text.size() < 25000) {
		text += std::string(99, 'a') + "\r\n";
	}
	folder.AddFile(L"sj.txt", text + Encode(L"日本語テスト\r\n", 932));

	EXPECT_THAT(Grep(L"テスト", L"*.txt", L"XK"), Eq(1u));
	EXPECT_THAT(Contains(LineContaining(GetDocumentText(), L"sj.txt("), CodeBracket(CODE_SJIS)), IsTrue());

	ResetDocument();
	Grep(L"", L"*.txt", L"XK");
	EXPECT_THAT(Contains(LineContaining(GetDocumentText(), L"sj.txt"), CodeBracket(CODE_SJIS)), IsTrue());
}

//! 自動判別: 検索キーが空のファイルの一覧で、開けないファイルは判別エラーとして出し、1 件と数える
TEST_F(GrepCommandLineTest, CharsetAutoDetectFileListLockedFile)
{
	AddBasicFiles();
	const auto locked = folder.Path() / L"a.txt";
	HANDLE hLocked = ::CreateFileW(locked.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));
	EXPECT_THAT(Grep(L"", L"a.txt", L"XK"), Eq(1u));
	::CloseHandle(hLocked);
	EXPECT_THAT(Contains(GetDocumentText(), L"\\a.txt  [(DetectError)]\r\n"), IsTrue());
}

/*!
	自動判別: ASCII だけ・空・NUL を含むファイルでも止まらずに続けること
*/
TEST_F(GrepCommandLineTest, CharsetAutoDetectEdgeFiles)
{
	folder.AddFile(L"ascii.txt", "HIT\r\n");
	folder.AddFile(L"empty.txt", "");
	folder.AddFile(L"binary.txt", std::string("\x00\x01HIT\x00\xFF\xFE", 8));

	const auto hits = Grep(L"HIT", L"*.txt", L"XK");
	EXPECT_THAT(hits, Ge(1u));	// binary.txt で見つかるかは判別結果による
	const auto result = GetDocumentText();
	EXPECT_THAT(Contains(LineContaining(result, L"ascii.txt"), L"HIT"), IsTrue());
	EXPECT_THAT(LineContaining(result, L"empty.txt").empty(), IsTrue());
	EXPECT_THAT(Contains(result, MatchCountText(int(hits))), IsTrue());
}

/*!
	自動判別 + 空の検索キー(ファイル名の一覧): 一覧にも文字コード名が付くこと

	B3 で集約した DoGrepFile() の「ファイル名のみ出力」の分岐を通す。
*/
TEST_F(GrepCommandLineTest, FileListWithAutoDetect)
{
	const auto text = JapaneseLines();
	folder.AddFile(L"sjis.txt", Encode(text, 932));
	folder.AddFile(L"utf8.txt", Encode(text, CP_UTF8));
	folder.AddFile(L"utf16le.txt", EncodeUtf16(text, false, true));
	Grep(L"", L"*.txt", L"XK");
	const auto result = GetDocumentText();
	EXPECT_THAT(Contains(LineContaining(result, L"sjis.txt"), CodeBracket(CODE_SJIS)), IsTrue());
	EXPECT_THAT(Contains(LineContaining(result, L"utf8.txt"), CodeBracket(CODE_UTF8)), IsTrue());
	EXPECT_THAT(Contains(LineContaining(result, L"utf16le.txt"), CodeBracket(CODE_UNICODE)), IsTrue());
}

//! 文字コードをコードページで指定する(-GCODE=932)
TEST_F(GrepCommandLineTest, CharsetCodePage)
{
	folder.AddFile(L"sjis.txt", Encode(JapaneseLines(), 932));
	folder.AddFile(L"utf8.txt", Encode(JapaneseLines(), CP_UTF8));
	EXPECT_THAT(Grep(L"テスト", L"*.txt", L"X", L"-GCODE=932"), Eq(3u));
}

//! 文字コードを UTF-16 のコードページで指定する(-GCODE=1200・1201)。UTF-16LE・BE として読む
TEST_F(GrepCommandLineTest, CharsetUtf16CodePage)
{
	folder.AddFile(L"le.txt", EncodeUtf16(JapaneseLines(), false, false));
	folder.AddFile(L"be.txt", EncodeUtf16(JapaneseLines(), true, false));
	EXPECT_THAT(Grep(L"テスト", L"le.txt", L"X", L"-GCODE=1200"), Eq(3u));
	ResetDocument();
	EXPECT_THAT(Grep(L"テスト", L"be.txt", L"X", L"-GCODE=1201"), Eq(3u));
}

//! 自動判別で置換しても、文字コードと BOM が保たれること
TEST_F(GrepCommandLineTest, ReplacePreservesEncoding)
{
	const auto text = JapaneseLines();
	std::wstring replaced = text;
	for (size_t pos; (pos = replaced.find(L"テスト")) != std::wstring::npos; ) {
		replaced.replace(pos, 3, L"TEST");
	}
	folder.AddFile(L"sjis.txt", Encode(text, 932));
	folder.AddFile(L"utf8bom.txt", std::string(Utf8Bom) + Encode(text, CP_UTF8));
	folder.AddFile(L"utf16le.txt", EncodeUtf16(text, false, true));
	folder.AddFile(L"utf16be.txt", EncodeUtf16(text, true, true));

	Grep(L"テスト", L"*.txt", L"XK", LR"(-GREPR="TEST")");

	EXPECT_THAT(folder.ReadFile(L"sjis.txt"), Eq(Encode(replaced, 932)));
	EXPECT_THAT(folder.ReadFile(L"utf8bom.txt"), Eq(std::string(Utf8Bom) + Encode(replaced, CP_UTF8)));
	EXPECT_THAT(folder.ReadFile(L"utf16le.txt"), Eq(EncodeUtf16(replaced, false, true)));
	EXPECT_THAT(folder.ReadFile(L"utf16be.txt"), Eq(EncodeUtf16(replaced, true, true)));
}

/*!
	UTF-32LE で、語・U+10FFFF より大きい値の行・語 の 3 行のバイト列

	2 行目の U+110000 は UTF-16 にできない値で、4 バイトのバイナリ(U+DC00〜U+DCFF)として読む。

	@param word 1 行目と 3 行目の文字列
*/
static std::string Utf32LeWithOutOfRangeLine(std::u32string_view word)
{
	std::u32string text(word);
	text += U"\r\n";
	text += char32_t{ 0x110000 };
	text += U"\r\n";
	text += word;
	text += U"\r\n";
	std::string bytes;
	for (const char32_t ch : text) {
		for (int shift = 0; shift < 32; shift += 8) {
			bytes += char((ch >> shift) & 0xFF);
		}
	}
	return bytes;
}

//! UTF-32LE の U+10FFFF より大きい値の行はバイナリとして読み、その後の行も検索する(読み込みのエラーにしない)
TEST_F(GrepCommandLineTest, OutOfRangeUtf32LineIsReadAsBinary)
{
	folder.AddFile(L"u32.txt", Utf32LeWithOutOfRangeLine(U"HIT"));
	EXPECT_THAT(Grep(L"HIT", L"u32.txt", L"X", std::format(L"-GCODE={}", int(CODE_UTF32LE))), Eq(2u));
	EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_ERR_FILEREAD)), IsFalse());
}

//! 置換: UTF-32LE の U+10FFFF より大きい値の行は、元の 4 バイトのまま書き戻す
TEST_F(GrepCommandLineTest, ReplaceKeepsOutOfRangeUtf32Bytes)
{
	folder.AddFile(L"u32.txt", Utf32LeWithOutOfRangeLine(U"HIT"));
	Grep(L"HIT", L"u32.txt", L"X", std::format(LR"(-GCODE={} -GREPR="REP")", int(CODE_UTF32LE)));
	EXPECT_THAT(folder.ReadFile(L"u32.txt"), Eq(Utf32LeWithOutOfRangeLine(U"REP")));
	EXPECT_THAT(folder.Exists(L"u32.txt.skrnew"), IsFalse());
	EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_ERR_FILEREAD)), IsFalse());
}

// ---------------------------------------------------------------------------
// そのほかのイレギュラーケース
// ---------------------------------------------------------------------------

//! 行末が LF だけ・CR だけ・最終行に行末が無い。置換しても行末は元のまま
TEST_F(GrepCommandLineTest, LineEndings)
{
	folder.AddFile(L"lf.txt", "HIT\nx\nHIT\n");
	folder.AddFile(L"cr.txt", "HIT\rx\rHIT\r");
	folder.AddFile(L"noeol.txt", "x\r\nHIT");
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XP"), Eq(5u));

	ResetDocument();
	Grep(L"HIT", L"*.txt", L"X", LR"(-GREPR="REP")");
	EXPECT_THAT(folder.ReadFile(L"lf.txt"), Eq("REP\nx\nREP\n"));
	EXPECT_THAT(folder.ReadFile(L"cr.txt"), Eq("REP\rx\rREP\r"));
	EXPECT_THAT(folder.ReadFile(L"noeol.txt"), Eq("x\r\nREP"));
}

//! サロゲートペアの文字を検索できる
TEST_F(GrepCommandLineTest, SurrogatePair)
{
	folder.AddFile(L"s.txt", Encode(L"\U00020BB7野家 \U00020BB7\r\n", CP_UTF8));	// 𠮷野家 𠮷
	EXPECT_THAT(Grep(L"\U00020BB7", L"*.txt", L"X", std::format(L"-GCODE={}", int(CODE_UTF8))), Eq(2u));	// 𠮷
}

/*!
	全角英字の大文字小文字を区別しない

	【要実測】skr_towlower() が全角英字を変換するかによる。変換しなければ期待値を 0 にし、【現状の制限】と書く。
*/
TEST_F(GrepCommandLineTest, FullWidthIgnoreCase)
{
	folder.AddFile(L"fw.txt", Encode(L"ＡＢＣ\r\n", CP_UTF8));
	EXPECT_THAT(Grep(L"ａｂｃ", L"*.txt", L"X", std::format(L"-GCODE={}", int(CODE_UTF8))), Eq(1u));
}

//! 長さ 0 に一致する正規表現でも無限ループにならない
TEST_F(GrepCommandLineTest, RegexZeroLengthMatchTerminates)
{
	AddBasicFiles();
	EXPECT_THAT(Grep(L"^", L"a.txt", L"XR"), Ge(1u));
	ResetDocument();
	EXPECT_THAT(Grep(L"x*", L"a.txt", L"XR"), Ge(1u));
}

//! 非常に長い行(10 万文字)
TEST_F(GrepCommandLineTest, VeryLongLine)
{
	folder.AddFile(L"long.txt", std::string(100000, 'x') + "HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XP"), Eq(1u));
}

//! 検索キーに「"」を含む(コマンドラインでは "" と書く)
TEST_F(GrepCommandLineTest, KeyWithQuote)
{
	folder.AddFile(L"q.txt", "say \"HIT\"\r\nHIT\r\n");
	EXPECT_THAT(Grep(LR"(""HIT"")", L"*.txt", L"X"), Eq(1u));
}

/*!
	5MB を超えるファイル(進捗表示と UI 更新の間隔の分岐を通す)

	否該当行(N)にして結果の出力を 0 件にし、文書への追加で時間がかからないようにする。
*/
TEST_F(GrepCommandLineTest, LargeFile)
{
	const std::string line = std::string(94, 'x') + " HIT\r\n";	// 100 バイト
	constexpr size_t lineCount = 60000;							// 6MB
	std::string data;
	data.reserve(line.size() * lineCount);
	for (size_t i = 0; i < lineCount; ++i) {
		data += line;
	}
	folder.AddFile(L"large.txt", data);
	EXPECT_THAT(Grep(L"HIT", L"large.txt", L"XN"), Eq(0u));
}

// ---------------------------------------------------------------------------
// 追補: 旧ブランチのテストからの追加
// ---------------------------------------------------------------------------

//! 無効な :HWND: は 0 件で、結果にエラーを出す
TEST_F(GrepCommandLineTest, InvalidHwndTarget)
{
	EXPECT_THAT(Grep(L"HIT", L":HWND:0", L"X"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), L"HWND handle error.\r\n"), IsTrue());	// ほかの見出しの行と同じく CRLF
}

/*!
	無効な :HWND: の後も、同じウィンドウで Grep できること(#2877)

	DoGrep() の :HWND: のエラーの経路も、他の 0 を返す経路と同じく、
	Grep 実行中のフラグ・出力先のビューの m_bDoing_UndoRedo・操作ブロックを片付けてから戻る。
*/
TEST_F(GrepCommandLineTest, InvalidHwndTargetResetsRunningFlag)
{
	AddBasicFiles();
	auto& view = pcEditWnd->GetActiveView();
	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());	// 前提

	EXPECT_THAT(Grep(L"HIT", L":HWND:0", L"X"), Eq(0u));
	EXPECT_THAT(CEditApp::getInstance()->m_pcGrepAgent->m_bGrepRunning, IsFalse());
	EXPECT_THAT(view.m_bDoing_UndoRedo, IsFalse());
	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());

	// 同じウィンドウで、もう一度 Grep できる(再入とみなされない)
	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"X"), Eq(3u));
}

//! 検索を始める前のエラーで戻るときは、Grep モードにせず、検索キーも文書の変更の有無も変えない(#2884)
TEST_F(GrepCommandLineTest, FailedStartDoesNotEnterGrepMode)
{
	AddBasicFiles();
	auto pGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillRepeatedly(Return(IDOK));

	const std::vector<std::wstring> argsList{
		Args(L"HIT", LR"(C:\none\*.txt)", L"X"),	// 対象ファイルに絶対パス
		std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT=X)", (folder.Path() / L"none").native()),	// 存在しないフォルダー
		Args(L"HIT", L":HWND:0", L"X"),	// 無効な :HWND:
	};
	for (const auto& args : argsList) {
		ResetDocument();
		CAppMode::getInstance()->m_szGrepKey[0] = L'\0';

		EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(0u)) << args;

		EXPECT_THAT(pGrepAgent->m_bGrepMode, IsFalse()) << args;
		EXPECT_THAT(CAppMode::getInstance()->m_szGrepKey, StrEq(L"")) << args;
		EXPECT_THAT(pcEditDoc->m_cDocEditor.IsModified(), IsFalse()) << args;
	}
}

//! Grep の結果のウィンドウで次の Grep が始まらなかったときは、前の検索キーが残る(#2884)
TEST_F(GrepCommandLineTest, FailedStartKeepsPreviousGrepKey)
{
	AddBasicFiles();
	auto pGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"X"), Eq(3u));

	EXPECT_THAT(Grep(L"other", LR"(C:\none\*.txt)", L"X"), Eq(0u));

	EXPECT_THAT(pGrepAgent->m_bGrepMode, IsTrue());
	EXPECT_THAT(CAppMode::getInstance()->m_szGrepKey, StrEq(L"HIT"));
}

namespace {

//! 文書のタイプ別設定のうち、文字列の色分けとエスケープ方法を一時的に変える
class StringTypeGuard {
public:
	StringTypeGuard(STypeConfig& type, bool bDisp, EStringLiteralType stringType)
		: m_type(type)
		, m_oldDisp(type.m_ColorInfoArr[COLORIDX_WSTRING].m_bDisp)
		, m_oldStringType(type.m_nStringType)
	{
		m_type.m_ColorInfoArr[COLORIDX_WSTRING].m_bDisp = bDisp;
		m_type.m_nStringType = decltype(m_oldStringType)(stringType);
	}

	~StringTypeGuard()
	{
		m_type.m_ColorInfoArr[COLORIDX_WSTRING].m_bDisp = m_oldDisp;
		m_type.m_nStringType = m_oldStringType;
	}

	StringTypeGuard(const StringTypeGuard&) = delete;
	StringTypeGuard& operator=(const StringTypeGuard&) = delete;

private:
	STypeConfig& m_type;
	decltype(std::declval<STypeConfig&>().m_ColorInfoArr[0].m_bDisp) m_oldDisp;
	decltype(std::declval<STypeConfig&>().m_nStringType) m_oldStringType;
};

} // namespace

/*!
	見出しの検索キーは、出力先の文書のタイプ別設定に従ってエスケープされる(EscapeStringLiteral())

	C++ 風は \ と ' と " の前に \ を付け、PL/SQL 風は ' と " を重ねる。文字列の色分けが無効ならそのまま。
*/
TEST_F(GrepCommandLineTest, HeaderEscapesKeyByStringType)
{
	struct Case {
		bool bDisp;
		EStringLiteralType stringType;
		std::wstring_view expected;
	};
	const Case cases[] = {
		{ true,  STRING_LITERAL_CPP,   LR"(x\\y\'z)" },
		{ true,  STRING_LITERAL_PLSQL, LR"(x\y''z)" },
		{ false, STRING_LITERAL_CPP,   LR"(x\y'z)" },
	};
	for (const auto& c : cases) {
		ResetDocument();
		StringTypeGuard guard(pcEditDoc->m_cDocType.GetDocumentAttributeWrite(), c.bDisp, c.stringType);
		Grep(LR"(x\y'z)", L"*.txt", L"X");
		const std::wstring quoted = std::format(LR"("{}")", c.expected);	// 引用符を含む文字列はマクロの外で作る(C2017 の回避)
		EXPECT_THAT(Contains(GetDocumentText(), quoted), IsTrue()) << quoted;
	}
}

/*!
	複数のフォルダー + ベースフォルダー表示(B): フォルダーごとに見出しが 1 回ずつ出る

	DoGrep() はフォルダーごとに「ベースフォルダーを出力したか」を戻してから DoGrepTree() を呼ぶ。
	D1・D2(出力処理の整理と並列化)の前に、出力の形を固定しておく。
*/
TEST_F(GrepCommandLineTest, MultipleFoldersBaseFolderHeader)
{
	folder.AddFile(LR"(p\x.txt)", "HIT\r\n");
	folder.AddFile(LR"(q\y.txt)", "HIT\r\n");
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{};{}" -GOPT=XB)",
		(folder.Path() / L"p").native(), (folder.Path() / L"q").native());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(2u));

	std::vector<std::wstring> headers;
	std::wistringstream lines(GetDocumentText());
	for (std::wstring line; std::getline(lines, line); ) {
		if (line.ends_with(L'\r')) {
			line.pop_back();
		}
		if (line.starts_with(L"■\"")) {
			headers.push_back(line);
		}
	}
	// 引用符を含む文字列はマクロの外で作る(C2017 の回避)
	const std::wstring pEnd = LR"(\p")";
	const std::wstring qEnd = LR"(\q")";
	ASSERT_THAT(headers.size(), Eq(2u));
	EXPECT_THAT(headers[0].ends_with(pEnd), IsTrue()) << headers[0];
	EXPECT_THAT(headers[1].ends_with(qEnd), IsTrue()) << headers[1];
}

//! 置換: 書き込み用の .skrnew を作れないと、結果にメッセージを出し、元のファイルは変わらない
TEST_F(GrepCommandLineTest, ReplaceWriteOpenError)
{
	AddBasicFiles();
	folder.AddFolder(L"a.txt.skrnew");	// 同じ名前のフォルダーがあるとファイルを作れない
	Grep(L"HIT", L"a.txt", L"X", LR"(-GREPR="REP")");
	ASSERT_THAT(ResourcePrefix(STR_GREP_ERR_FILEWRITE).empty(), IsFalse());
	EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_ERR_FILEWRITE)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
}

//! 置換: 同じ名前の .skrnew が既にあると、結果にメッセージを出し、元のファイルも .skrnew も変わらない(O の有無によらない)
TEST_F(GrepCommandLineTest, ReplaceKeepsExistingNewFile)
{
	for (const auto opt : { L"X", L"XO" }) {
		SCOPED_TRACE(opt);
		ResetDocument();
		folder.AddFile(L"a.txt", "HIT\r\n");
		folder.AddFile(L"a.txt.skrnew", "KEEP ME\r\n");
		EXPECT_THAT(Grep(L"HIT", L"a.txt", opt, LR"(-GREPR="REP")"), Eq(0u));
		EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_ERR_FILEWRITE)), IsTrue());
		EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT\r\n"));
		EXPECT_THAT(folder.ReadFile(L"a.txt.skrnew"), Eq("KEEP ME\r\n"));
		EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
	}
}

/*!
	置換: 開けないファイル(共有なしで開かれている)は、検索と同じく、開けなかった理由(共有違反)を付けたメッセージを結果に出し、ファイルは変わらない

	ファイルを開く前に失敗するので、書き込み用の .skrnew も作らない。
*/
TEST_F(GrepCommandLineTest, ReplaceFileOpenError)
{
	AddBasicFiles();
	const auto locked = folder.Path() / L"a.txt";
	HANDLE hLocked = ::CreateFileW(locked.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));
	Grep(L"HIT", L"a.txt", L"X", LR"(-GREPR="REP")");
	::CloseHandle(hLocked);

	// 文言の「%s」から後ろ(ファイル名・理由・改行)が、共有違反で開けなかったときの行と同じ
	const auto prefix = ResourcePrefix(STR_GREP_ERR_FILEOPEN);
	const auto expected = grep::FormatFileOpenError(L"a.txt", ERROR_SHARING_VIOLATION).substr(prefix.length());
	EXPECT_THAT(Contains(GetDocumentText(), L"\\" + expected), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
	EXPECT_THAT(folder.Exists(L"a.txt.skrnew"), IsFalse());
}

/*!
	置換: 元のファイルが共有読み取りで開かれていると置き換えられないので、結果にメッセージを出し、元のファイルは変わらない

	元のファイルが残っているので、書き出した .skrnew は消す。ファイルを閉じれば、そのままもう一度置換できる。
*/
TEST_F(GrepCommandLineTest, ReplaceLockedFile)
{
	AddBasicFiles();
	const auto path = folder.Path() / L"a.txt";
	const HANDLE hLocked = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));
	Grep(L"HIT", L"a.txt", L"X", LR"(-GREPR="REP")");
	::CloseHandle(hLocked);

	ASSERT_THAT(ResourcePrefix(STR_GREP_REP_ERR_REPLACE).empty(), IsFalse());
	EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_REP_ERR_REPLACE)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
	EXPECT_THAT(folder.Exists(L"a.txt.skrnew"), IsFalse());

	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", L"a.txt", L"X", LR"(-GREPR="REP")"), Eq(3u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
}

/*!
	置換 + O(バックアップ): 元のファイルを .skrold に移せないと、結果にメッセージを出し、元のファイルは変わらない

	元のファイルが残っているので、書き出した .skrnew は消す。
*/
TEST_F(GrepCommandLineTest, ReplaceLockedFileWithBackup)
{
	AddBasicFiles();
	const auto path = folder.Path() / L"a.txt";
	const HANDLE hLocked = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));
	Grep(L"HIT", L"a.txt", L"XO", LR"(-GREPR="REP")");
	::CloseHandle(hLocked);

	ASSERT_THAT(ResourcePrefix(STR_GREP_REP_ERR_REPLACE).empty(), IsFalse());
	EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_REP_ERR_REPLACE)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
	EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
	EXPECT_THAT(folder.Exists(L"a.txt.skrnew"), IsFalse());
}

//! 置換 + O(バックアップ): 元のファイルを置き換えられないときは、前に作った .skrold が残る
TEST_F(GrepCommandLineTest, ReplaceLockedFileKeepsOldBackup)
{
	AddBasicFiles();
	folder.AddFile(L"a.txt.skrold", "old backup\r\n");
	const auto path = folder.Path() / L"a.txt";
	const HANDLE hLocked = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));
	Grep(L"HIT", L"a.txt", L"XO", LR"(-GREPR="REP")");
	::CloseHandle(hLocked);

	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_REP_ERR_REPLACE)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("old backup\r\n"));
}

//! Grep は隠し・読み取り専用・システムのファイルも検索する(除外のオプションはファイルツリーでだけ使われる)
TEST_F(GrepCommandLineTest, SearchesHiddenReadOnlySystemFiles)
{
	folder.AddFile(L"n.txt", "HIT\r\n");
	folder.AddFile(L"h.txt", "HIT\r\n", FILE_ATTRIBUTE_HIDDEN);
	folder.AddFile(L"r.txt", "HIT\r\n", FILE_ATTRIBUTE_READONLY);
	folder.AddFile(L"s.txt", "HIT\r\n", FILE_ATTRIBUTE_SYSTEM);
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"X"), Eq(4u));
}

/*!
	文字コード固定(UTF-8): BOM だけのファイルは 0 件。不正なバイト列を含むファイルも、正しい部分は検索できる

	【要実測】不正なバイト列の変換結果による。初回の結果で期待値を確定する。
*/
TEST_F(GrepCommandLineTest, FixedUtf8BomOnlyAndInvalidBytes)
{
	folder.AddFile(L"bomonly.txt", Utf8Bom);
	folder.AddFile(L"invalid.txt", std::string("abc\xFF\xFE" "def\r\n"));	// "\xFE" と "def" を分けて書く(続けると 16 進の一部になる)
	EXPECT_THAT(Grep(L"def", L"*.txt", L"X", std::format(L"-GCODE={}", int(CODE_UTF8))), Eq(1u));
	EXPECT_THAT(LineContaining(GetDocumentText(), L"bomonly.txt").empty(), IsTrue());
}

/*!
	-GCODE に範囲外の値: CCommandLine はそのまま持ち、Grep はエラーメッセージを出して何もしない
*/
TEST_F(GrepCommandLineTest, CharsetOutOfRange)
{
	AddBasicFiles();
	EXPECT_THAT(ParseGrepCommandLine(Args(L"HIT", L"a.txt", L"X", L"-GCODE=99999")).nGrepCharSet, Eq(ECodeType(99999)));

	std::wstring shown;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
		shown = text ? text : L"";
		return IDOK;
	}));
	EXPECT_THAT(Grep(L"HIT", L"a.txt", L"X", L"-GCODE=99999"), Eq(0u));

	std::wstring expected(LS(STR_GREP_ERR_CHARSET));
	expected.replace(expected.find(L"%d"), 2, L"99999");
	EXPECT_THAT(shown, Eq(expected));
	EXPECT_THAT(LineContaining(GetDocumentText(), L"a.txt("), IsEmpty());
}

//! 文字コードセットの指定: 自動判別・文字コードセット・使えるコードページ・1200・1201 だけを通す
TEST(GrepCharSet, IsValidGrepCharSet)
{
	EXPECT_THAT(grep::IsValidGrepCharSet(CODE_AUTODETECT), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(CODE_SJIS), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(CODE_UTF8), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(CODE_UTF32LE), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(CODE_CPACP), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(ECodeType(932)), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(ECodeType(1200)), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(ECodeType(1201)), IsTrue());
	EXPECT_THAT(grep::IsValidGrepCharSet(CODE_CODEMAX), IsFalse());
	EXPECT_THAT(grep::IsValidGrepCharSet(ECodeType(50)), IsFalse());
	EXPECT_THAT(grep::IsValidGrepCharSet(ECodeType(99999)), IsFalse());
	EXPECT_THAT(grep::IsValidGrepCharSet(CODE_ERROR), IsFalse());
}

// ---------------------------------------------------------------------------
// フォルダーの一覧(CGrepAgent の static 関数)
// ---------------------------------------------------------------------------

//! IsSameOrUpperFolder: 同じフォルダーか、その上のフォルダーなら true。名前の途中までの一致は、上のフォルダーとしない
TEST(GrepFolderList, IsSameOrUpperFolder)
{
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\a)", LR"(\Device\V1\a)"), IsTrue());
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\A)", LR"(\Device\V1\a\b)"), IsTrue());
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\)", LR"(\Device\V1\a)"), IsTrue());	// ルート
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\)", LR"(\Device\V1\)"), IsTrue());
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\)", LR"(\Device\V10\a)"), IsFalse());
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\a)", LR"(\Device\V1\ab)"), IsFalse());
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\a\b)", LR"(\Device\V1\a)"), IsFalse());	// 下のフォルダー
	EXPECT_THAT(grep::IsSameOrUpperFolder(L"", LR"(\Device\V1\a)"), IsFalse());	// 実際のパスを取れなかったとき
	EXPECT_THAT(grep::IsSameOrUpperFolder(LR"(\Device\V1\a)", L""), IsFalse());
}

//! ChopYen: 末尾の \ を 1 つだけ取り除く。ルートの C:\ も C: になる
TEST(GrepFolderList, ChopYen)
{
	EXPECT_THAT(CGrepAgent::ChopYen(L"C:\\"), Eq(L"C:"));
	EXPECT_THAT(CGrepAgent::ChopYen(L"C:\\work\\"), Eq(L"C:\\work"));
	EXPECT_THAT(CGrepAgent::ChopYen(L"C:\\work\\\\"), Eq(L"C:\\work\\"));
	EXPECT_THAT(CGrepAgent::ChopYen(L"C:\\work"), Eq(L"C:\\work"));
	EXPECT_THAT(CGrepAgent::ChopYen(L""), Eq(L""));
}

//! CreateFolders: ; で分け、引用符を取り除く。存在しないフォルダーは長い名前に直せないのでそのまま
TEST(GrepFolderList, CreateFoldersSplitsAndUnquotes)
{
	TempFolder folder;
	const auto a = (folder.Path() / L"none_a").native();
	const auto b = (folder.Path() / L"none;b").native();
	const auto list = std::format(L"{};\"{}\"", a, b);
	std::vector<std::wstring> paths;
	CGrepAgent::CreateFolders(list.c_str(), paths);
	EXPECT_THAT(paths, Eq(std::vector<std::wstring>{ a, b }));
}

//! CreateFolders: 8.3 形式の短い名前を長い名前に直し、. を取り除く
TEST(GrepFolderList, CreateFoldersResolvesShortName)
{
	TempFolder folder;
	const std::wstring longName = L"long_folder_name_for_grep";
	folder.AddFolder(longName);
	const auto longPath = folder.Path() / longName;

	std::wstring shortPath(MAX_PATH, L'\0');
	shortPath.resize(::GetShortPathNameW(longPath.c_str(), shortPath.data(), MAX_PATH));
	ASSERT_THAT(shortPath, ::testing::Not(IsEmpty()));

	// 8.3 形式の名前を作らないボリュームでは長い名前がそのまま返るので、末尾に \. を付けて、
	// パスを直さなかったときに名前が . のまま残るようにする(どのボリュームでも不具合が分かる)
	std::vector<std::wstring> paths;
	CGrepAgent::CreateFolders((shortPath + L"\\.").c_str(), paths);
	ASSERT_THAT(paths.size(), Eq(1u));
	EXPECT_THAT(std::filesystem::path(paths[0]).filename().native(), Eq(longName));
}

// ---------------------------------------------------------------------------
// 出力のスナップショット(旧ブランチのテストから)
// ---------------------------------------------------------------------------

/*!
	@brief Grep の出力をそのまま比べるテスト

	文書の表示のテキストは読まない。-GOPT=U で標準出力に出したバイト列を、
	文書の文字コードで戻して比べる。H でヘッダー・フッターを出さないので、
	出力は結果の行だけになる。
*/
struct GrepOutputSnapshotTest : public GrepCommandLineTest {
	//! 旧テストと同じデータ(1 行目の 7 文字目に needle)
	static constexpr std::string_view SNAPSHOT_TEXT = "alpha needle one\r\nbravo two\r\n";

	//! 長い名前のパス(出力のパスは CreateFolders() で長い名前になる)
	static std::wstring LongPath(const std::filesystem::path& path)
	{
		const DWORD cch = ::GetLongPathNameW(path.c_str(), nullptr, 0);
		if (cch == 0) {
			return path.native();
		}
		std::wstring buf(cch, L'\0');
		buf.resize(::GetLongPathNameW(path.c_str(), buf.data(), cch));
		return buf;
	}

	//! 標準出力のバイト列を文書の文字コードで戻す(結果を標準出力に書くときの逆)
	static std::wstring Decode(const std::string& bytes)
	{
		std::unique_ptr<CCodeBase> pcCodeBase(CCodeFactory::CreateCodeBase(pcEditDoc->GetDocumentEncoding(), 0));
		CMemory cmemSrc(bytes.data(), bytes.size());
		CNativeW cmemDst;
		pcCodeBase->CodeToUnicode(cmemSrc, &cmemDst);
		return std::wstring(cmemDst.GetStringPtr(), cmemDst.GetStringLength());
	}

	//! -GOPT に XHU を足して Grep し、標準出力を返す
	std::wstring GrepStdout(std::wstring_view key, std::wstring_view file, std::wstring_view opt, DWORD* pHitCount = nullptr) const
	{
		StdoutCapture capture(folder.Path() / L"out.stdout");	// 検索対象に一致しない名前にする
		EXPECT_THAT(capture.IsOpen(), IsTrue());
		const auto hitCount = Grep(key, file, std::format(L"XHU{}", opt));
		if (pHitCount) {
			*pHitCount = hitCount;
		}
		return Decode(capture.Read());
	}
};

//! 形式 1(ノーマル): 該当部分・該当行・否該当行
TEST_F(GrepOutputSnapshotTest, Style1LineTypes)
{
	folder.AddFile(L"snap.txt", SNAPSHOT_TEXT);
	const auto path = LongPath(folder.Path() / L"snap.txt");

	const std::wstring area = path + L"(1,7): needle\r\n";
	const std::wstring line = path + L"(1,7): alpha needle one\r\n";
	const std::wstring noHit = path + L"(2,1): bravo two\r\n";
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"1"), Eq(area));
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"1P"), Eq(line));
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"1N"), Eq(noHit));
}

//! 形式 1: 1 行に 2 つ。該当部分なら 2 行、該当行なら 1 行
TEST_F(GrepOutputSnapshotTest, Style1MultipleHitsInLine)
{
	folder.AddFile(L"snap.txt", "needle x needle\r\n");
	const auto path = LongPath(folder.Path() / L"snap.txt");

	const std::wstring area = path + L"(1,1): needle\r\n" + path + L"(1,10): needle\r\n";
	const std::wstring line = path + L"(1,1): needle x needle\r\n";
	DWORD hitCount = 0;
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"1", &hitCount), Eq(area));
	EXPECT_THAT(hitCount, Eq(2u));
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"1P", &hitCount), Eq(line));
	EXPECT_THAT(hitCount, Eq(1u));
}

//! 形式 2(WZ 風): ファイルの見出しは 1 回、位置は (%6d,%-5d)
TEST_F(GrepOutputSnapshotTest, Style2HeaderOncePerFile)
{
	folder.AddFile(L"snap.txt", "needle\r\nx\r\nneedle\r\n");
	const auto path = LongPath(folder.Path() / L"snap.txt");

	const std::wstring expected = std::format(L"■\"{}\"\r\n", path)
		+ L"・(     1,1    ): needle\r\n"
		+ L"・(     3,1    ): needle\r\n";
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"2P"), Eq(expected));
}

//! 形式 3(結果のみ): パスも位置も出さない
TEST_F(GrepOutputSnapshotTest, Style3LineTypes)
{
	folder.AddFile(L"snap.txt", SNAPSHOT_TEXT);

	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"3"), Eq(L"needle\r\n"));
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"3P"), Eq(L"alpha needle one\r\n"));
}

//! 形式 3(結果のみ)で検索キーが空: B・D を付けても見出しを出さず、付けないときと同じフルパスの一覧になる
TEST_F(GrepOutputSnapshotTest, Style3EmptyKeyListsFullPath)
{
	folder.AddFile(L"snap.txt", std::string(Utf8Bom) + std::string(SNAPSHOT_TEXT));
	folder.AddFile(LR"(sub\snap.txt)", std::string(Utf8Bom) + std::string(SNAPSHOT_TEXT));
	const auto path = LongPath(folder.Path() / L"snap.txt");
	const auto subPath = LongPath(folder.Path() / L"sub" / L"snap.txt");

	const std::wstring expected = path + L"\r\n" + subPath + L"\r\n";
	const std::wstring expectedWithCode = path + L"  [UTF-8]\r\n" + subPath + L"  [UTF-8]\r\n";	// K(自動判別)
	for (const std::wstring_view opt : { L"3S", L"3SB", L"3SD", L"3SBD" }) {
		DWORD hitCount = 0;
		EXPECT_THAT(GrepStdout(L"", L"*.txt", opt, &hitCount), Eq(expected));
		EXPECT_THAT(hitCount, Eq(2u));
		EXPECT_THAT(GrepStdout(L"", L"*.txt", std::format(L"{}K", opt)), Eq(expectedWithCode));
	}
}

/*!
	K(文字コードの自動判別): 文字コード名が付いた結果の行の全体

	文字コード名は前に空白 2 つ。BOM 付きの UTF-8 にして、判別の結果を決める。
	タグジャンプは、これらの行からファイル名と行・桁を読む。
*/
TEST_F(GrepOutputSnapshotTest, CharsetNameInEachStyle)
{
	folder.AddFile(L"snap.txt", std::string(Utf8Bom) + std::string(SNAPSHOT_TEXT));
	const auto path = LongPath(folder.Path() / L"snap.txt");
	const auto base = LongPath(folder.Path());

	// 形式 1(ノーマル): 文字コード名は(行,桁)の後ろ
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"1K"), Eq(path + L"(1,7)  [UTF-8]: needle\r\n"));

	// 形式 2(WZ 風): 文字コード名はファイルの見出しに付く
	const std::wstring style2 = std::format(L"■\"{}\"  [UTF-8]\r\n", path) + L"・(     1,7    ): needle\r\n";
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"2K"), Eq(style2));

	// B(ベースフォルダー表示): 結果の行は「・」＋ベースからの相対パス
	const std::wstring baseFolder = std::format(L"■\"{}\"\r\n", base) + L"・snap.txt(1,7)  [UTF-8]: needle\r\n";
	EXPECT_THAT(GrepStdout(L"needle", L"snap.txt", L"1KB"), Eq(baseFolder));
}

//! B(ベースフォルダー表示): 見出しは 1 回、結果は「・」＋ベースからの相対パス。ファイルが先、サブフォルダーが後
TEST_F(GrepOutputSnapshotTest, BaseFolderRelativePath)
{
	folder.AddFile(L"snap.txt", SNAPSHOT_TEXT);
	folder.AddFile(LR"(sub\snap.txt)", SNAPSHOT_TEXT);
	const auto base = LongPath(folder.Path());

	// 形式 1 でも、B のときは結果の行の先頭に「・」が付く
	const std::wstring expected = std::format(L"■\"{}\"\r\n", base)
		+ L"・snap.txt(1,7): alpha needle one\r\n"
		+ LR"(・sub\snap.txt(1,7): alpha needle one)" + L"\r\n";
	EXPECT_THAT(GrepStdout(L"needle", L"*.txt", L"1PSB"), Eq(expected));
}

//! B+D(フォルダー毎に表示): ベースは ◎、フォルダーは ■、結果はファイル名
TEST_F(GrepOutputSnapshotTest, BaseAndSeparateFolderHeaders)
{
	folder.AddFile(L"snap.txt", SNAPSHOT_TEXT);
	folder.AddFile(LR"(sub\snap.txt)", SNAPSHOT_TEXT);
	const auto base = LongPath(folder.Path());

	DWORD hitCount = 0;
	const auto output = GrepStdout(L"needle", L"*.txt", L"2PSBD", &hitCount);
	EXPECT_THAT(hitCount, Eq(2u));

	const std::wstring baseHeader = std::format(L"◎\"{}\"\r\n", base);
	const std::wstring subHeader = L"■\"sub\"\r\n";
	const std::wstring hitLine = L"・(     1,7    ): alpha needle one\r\n";
	EXPECT_THAT(output.starts_with(baseHeader), IsTrue()) << output;
	EXPECT_THAT(Contains(output, subHeader), IsTrue()) << output;
	EXPECT_THAT(output.find(hitLine), Lt(output.rfind(hitLine))) << output;	// 2 回出る
	EXPECT_THAT(output.find(subHeader), Lt(output.rfind(hitLine))) << output;	// サブフォルダーの結果は見出しの後
}

//! 入れ子のフォルダー: フォルダーごとにファイルが先、サブフォルダーが後(深さ優先)
TEST_F(GrepOutputSnapshotTest, NestedFoldersOrder)
{
	for (const auto name : { L"a.txt", L"b.txt", LR"(sub1\x.txt)", LR"(sub1\deep\y.txt)", LR"(sub2\z.txt)" }) {
		folder.AddFile(name, SNAPSHOT_TEXT);
	}
	const auto base = LongPath(folder.Path());

	const std::wstring expected = std::format(L"■\"{}\"\r\n", base)
		+ L"・a.txt(1,7): alpha needle one\r\n"
		+ L"・b.txt(1,7): alpha needle one\r\n"
		+ LR"(・sub1\x.txt(1,7): alpha needle one)" + L"\r\n"
		+ LR"(・sub1\deep\y.txt(1,7): alpha needle one)" + L"\r\n"
		+ LR"(・sub2\z.txt(1,7): alpha needle one)" + L"\r\n";
	EXPECT_THAT(GrepStdout(L"needle", L"*.txt", L"1PSB"), Eq(expected));
}

//! D(フォルダー毎に表示): 見出しはフォルダーごとに 1 回。ヒットの無いフォルダーには出ない
TEST_F(GrepOutputSnapshotTest, SeparateFolderHeaderOncePerFolder)
{
	folder.AddFile(LR"(sub1\a.txt)", SNAPSHOT_TEXT);
	folder.AddFile(LR"(sub1\b.txt)", SNAPSHOT_TEXT);
	folder.AddFile(LR"(nohit\c.txt)", "bravo two\r\n");
	folder.AddFile(LR"(sub2\d.txt)", SNAPSHOT_TEXT);

	DWORD hitCount = 0;
	const auto output = GrepStdout(L"needle", L"*.txt", L"2PSBD", &hitCount);

	const std::wstring sub1Header = L"■\"sub1\"\r\n";
	const std::wstring sub2Header = L"■\"sub2\"\r\n";
	const auto first = output.find(sub1Header);
	EXPECT_THAT(hitCount, Eq(3u));
	ASSERT_THAT(first, Ne(std::wstring::npos)) << output;
	EXPECT_THAT(output.find(sub1Header, first + 1), Eq(std::wstring::npos)) << output;	// 2 つのファイルで 1 回
	EXPECT_THAT(Contains(output, L"■\"nohit\""), IsFalse()) << output;
	EXPECT_THAT(first, Lt(output.find(sub2Header))) << output;
}

//! 検索キーにフォルダーを含む(sub\*.txt): 結果の相対パスにフォルダーが付く
TEST_F(GrepOutputSnapshotTest, KeyWithSubFolderPath)
{
	folder.AddFile(L"snap.txt", SNAPSHOT_TEXT);
	folder.AddFile(LR"(sub\snap.txt)", SNAPSHOT_TEXT);
	const auto base = LongPath(folder.Path());

	const std::wstring expected = std::format(L"■\"{}\"\r\n", base)
		+ LR"(・sub\snap.txt(1,7): alpha needle one)" + L"\r\n";
	EXPECT_THAT(GrepStdout(L"needle", LR"(sub\*.txt)", L"1PB"), Eq(expected));
}

//! 改行が混ざっても行番号がずれない(CRLF・LF・CR・改行なしの最終行)
TEST_F(GrepOutputSnapshotTest, MixedLineEndings)
{
	folder.AddFile(L"mixed.txt", "HIT\r\nx\nHIT\rHIT");
	const auto path = LongPath(folder.Path() / L"mixed.txt");

	const std::wstring expected = path + L"(1,1): HIT\r\n"
		+ path + L"(3,1): HIT\r\n"
		+ path + L"(4,1): HIT\r\n";
	DWORD hitCount = 0;
	EXPECT_THAT(GrepStdout(L"HIT", L"mixed.txt", L"1P", &hitCount), Eq(expected));
	EXPECT_THAT(hitCount, Eq(3u));
}

/*!
	存在しないフォルダー + U(標準出力): メッセージボックスを出さず、同じ文言を標準出力に出す(Issue #2707)

	メッセージボックスだと、ボタンを押すまでバッチが止まる。X を付けないのは Issue の再現条件。
*/
TEST_F(GrepOutputSnapshotTest, NonexistentFolderToStdout)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).Times(0);

	StdoutCapture capture(folder.Path() / L"out.stdout");	// 検索対象に一致しない名前にする
	ASSERT_THAT(capture.IsOpen(), IsTrue());
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT=U)", (folder.Path() / L"none").native());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(0u));

	const std::wstring expected = std::wstring(LS(STR_DLGGREP5)) + L"\r\n";
	EXPECT_THAT(Decode(capture.Read()), Eq(expected));
}

// ---------------------------------------------------------------------------
// Grep 置換の細部
// ---------------------------------------------------------------------------

/*!
	@brief Grep 置換の細部のテスト

	置換した後のファイル、戻り値(置換した数)、標準出力の結果を比べる。
*/
struct GrepReplaceDetailTest : public GrepOutputSnapshotTest {
	//! クリップボードに文字列を置く(C: クリップボードから貼り付け)
	static void SetClipboardText(std::wstring_view text)
	{
		ASSERT_THAT(::OpenClipboard(pcEditWnd->GetHwnd()), IsTrue());
		::EmptyClipboard();
		HGLOBAL hGlobal = ::GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
		auto p = static_cast<wchar_t*>(::GlobalLock(hGlobal));
		std::copy_n(text.data(), text.size(), p);
		p[text.size()] = L'\0';
		::GlobalUnlock(hGlobal);
		::SetClipboardData(CF_UNICODETEXT, hGlobal);
		::CloseClipboard();
	}

	//! -GOPT に XHU を足し、-GREPR を付けて置換し、標準出力を返す
	std::wstring ReplaceStdout(std::wstring_view key, std::wstring_view file, std::wstring_view opt, std::wstring_view replace, DWORD* pHitCount = nullptr) const
	{
		StdoutCapture capture(folder.Path() / L"out.stdout");	// 検索対象に一致しない名前にする
		EXPECT_THAT(capture.IsOpen(), IsTrue());
		const auto hitCount = Grep(key, file, std::format(L"XHU{}", opt), std::format(LR"(-GREPR="{}")", replace));
		if (pHitCount) {
			*pHitCount = hitCount;
		}
		return Decode(capture.Read());
	}
};

//! 単語単位: 1 行に複数の単語を置換し、単語の一部(HITS・xHIT・HIT_X)は置換しない。結果は一致ごとに出す
TEST_F(GrepReplaceDetailTest, WordOnly)
{
	folder.AddFile(L"w.txt", "HIT HITS xHIT HIT.\r\nHIT_X HIT\r\n");
	const auto path = LongPath(folder.Path() / L"w.txt");

	const std::wstring expected = path + L"(1,1): HIT\r\n" + path + L"(1,15): HIT\r\n" + path + L"(2,7): HIT\r\n";
	DWORD hitCount = 0;
	EXPECT_THAT(ReplaceStdout(L"HIT", L"w.txt", L"1W", L"REP", &hitCount), Eq(expected));
	EXPECT_THAT(hitCount, Eq(3u));
	EXPECT_THAT(folder.ReadFile(L"w.txt"), Eq("REP HITS xHIT REP.\r\nHIT_X REP\r\n"));
}

//! 文字列: 1 行に複数・行末の直前・最終行(行末なし)を置換し、置換した数を返す
TEST_F(GrepReplaceDetailTest, StringMultipleInLine)
{
	folder.AddFile(L"s.txt", "aaaa HIT\r\nHITHIT\r\nxHIT");
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"X", LR"(-GREPR="REP")"), Eq(4u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("aaaa REP\r\nREPREP\r\nxREP"));
}

//! 文字列: 一致の後ろから次を探すので、重なる一致は置換しない
TEST_F(GrepReplaceDetailTest, StringDoesNotOverlap)
{
	folder.AddFile(L"s.txt", "aaaaa\r\n");
	EXPECT_THAT(Grep(L"aa", L"s.txt", L"X", LR"(-GREPR="b")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("bba\r\n"));
}

//! 文字列: L が無ければ大文字小文字を区別せずに置換し、L があれば区別する
TEST_F(GrepReplaceDetailTest, StringCase)
{
	folder.AddFile(L"s.txt", "hit Hit HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"X", LR"(-GREPR="REP")"), Eq(3u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("REP REP REP\r\n"));

	ResetDocument();
	folder.AddFile(L"s.txt", "hit Hit HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"XL", LR"(-GREPR="REP")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("hit Hit REP\r\n"));
}

//! 正規表現(普通): 1 行の一致をまとめて置換し、置換した数を足す
TEST_F(GrepReplaceDetailTest, RegexCountsEachMatch)
{
	folder.AddFile(L"r.txt", "HIT HAT\r\nHUT\r\n");
	EXPECT_THAT(Grep(L"H(.)T", L"r.txt", L"XR", LR"(-GREPR="Z$1Z")"), Eq(3u));
	EXPECT_THAT(folder.ReadFile(L"r.txt"), Eq("ZIZ ZAZ\r\nZUZ\r\n"));
}

/*!
	@brief 正規表現の置換後の文字列の、特殊な記号を置換するテスト

	置換後の文字列は、コマンドラインの引用符の扱いを避けるため、解析した後の GrepInfo に入れる。
*/
struct GrepRegexReplacementTest : public GrepReplaceDetailTest {
	//! aHITb の HIT を、正規表現で replace に置換し、ファイルの中身を返す
	std::string ReplaceHit(std::wstring_view replace) const
	{
		folder.AddFile(L"r.txt", "aHITb\r\n");
		auto gi = ParseGrepCommandLine(Args(L"HIT", L"r.txt", L"XR", LR"(-GREPR="unused")"));
		gi.cmGrepRep.SetString(replace.data(), replace.length());
		EXPECT_THAT(RunGrep(gi), Eq(1u));
		ResetDocument();
		return folder.ReadFile(L"r.txt");
	}
};

//! \t・\n・\\ は制御文字と \ に、$& は一致した文字列になる
TEST_F(GrepRegexReplacementTest, Symbols)
{
	EXPECT_THAT(ReplaceHit(LR"([\t])"), Eq("a[\t]b\r\n"));
	EXPECT_THAT(ReplaceHit(LR"([\n])"), Eq("a[\n]b\r\n"));
	EXPECT_THAT(ReplaceHit(LR"([\\])"), Eq("a[\\]b\r\n"));
	EXPECT_THAT(ReplaceHit(L"[$&]"), Eq("a[HIT]b\r\n"));
}

/*!
	$0・$$ は記号にならず、そのまま書く。無いグループ($9)は空になる

	bregonig は、置換後の文字列の $0・$$ を記号として扱わない。一致した文字列は $& で書く。
*/
TEST_F(GrepRegexReplacementTest, EdgeSymbols)
{
	EXPECT_THAT(ReplaceHit(L"[$0]"), Eq("a[$0]b\r\n"));
	EXPECT_THAT(ReplaceHit(L"[$$]"), Eq("a[$$]b\r\n"));
	EXPECT_THAT(ReplaceHit(L"[$9]"), Eq("a[]b\r\n"));
}

//! 正規表現 + C(クリップボードから貼り付け): 一致を探して、前の部分と貼り付ける文字列をつなぐ
TEST_F(GrepReplaceDetailTest, PasteRegexMultipleInLine)
{
	folder.AddFile(L"p.txt", "aXbXc\r\n");
	SetClipboardText(L"Z");
	EXPECT_THAT(Grep(L"X", L"p.txt", L"XRC", LR"(-GREPR="unused")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"p.txt"), Eq("aZbZc\r\n"));
}

//! 正規表現 + C: 行頭(^)の長さ 0 の一致では、一致の次の文字を消さない(#2851)
TEST_F(GrepReplaceDetailTest, PasteRegexLineTopKeepsNextChar)
{
	folder.AddFile(L"p.txt", "HIT\r\nx\r\n");
	SetClipboardText(L"Z");
	EXPECT_THAT(Grep(L"^", L"p.txt", L"XRC", LR"(-GREPR="unused")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"p.txt"), Eq("ZHIT\r\nZx\r\n"));
}

//! 正規表現 + C: 行末($)の長さ 0 の一致では、一致の次の文字(行末の CR)を消さない(#2851)
TEST_F(GrepReplaceDetailTest, PasteRegexLineEndKeepsEol)
{
	folder.AddFile(L"p.txt", "HIT\r\nx\r\n");
	SetClipboardText(L"Z");
	EXPECT_THAT(Grep(L"$", L"p.txt", L"XRC", LR"(-GREPR="unused")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"p.txt"), Eq("HITZ\r\nxZ\r\n"));
}

/*!
	@brief C(クリップボードから貼り付け)の、ラインモード貼り付けと改行コードの変換のテスト

	クリップボードは OleGetClipboard() をモックにして、行コピーの印の有無を選んで渡す。
	共通設定の 2 つ(ラインモード貼り付けを可能にする・改行コードを変換して貼り付ける)は、テストごとに決めて、終わったら戻す。
	文書の改行コードは既定の CRLF。
	Grep置換は行データに対応しないので、ラインモード貼り付けが可能でも、行コピーは普通のテキストとして置換する。
*/
struct GrepReplacePasteModeTest : public GrepReplaceDetailTest {
	CommonSetting_Edit& edit = GetDllShareData().m_Common.m_sEdit;
	const bool savedLineModePaste = edit.m_bEnableLineModePaste;
	const bool savedConvertEol = edit.m_bConvertEOLPaste;

	void TearDown() override
	{
		Ole32::resetInstance();
		edit.m_bEnableLineModePaste = savedLineModePaste;
		edit.m_bConvertEOLPaste = savedConvertEol;
		GrepReplaceDetailTest::TearDown();
	}

	//! 共通設定を決める
	void SetPasteMode(bool bLineModePaste, bool bConvertEol) const
	{
		edit.m_bEnableLineModePaste = bLineModePaste;
		edit.m_bConvertEOLPaste = bConvertEol;
	}

	//! クリップボードの中身を text にする。bLineSelect なら行コピーの印(MSDEVLineSelect など)を付ける
	static void SetClipboardData(std::wstring_view text, bool bLineSelect)
	{
		Ole32::setInstance<MockOle32>();
		auto pOle32 = static_cast<MockOle32*>(Ole32::getInstance());
		EXPECT_CALL(*pOle32, OleGetClipboard(_))
			.WillOnce([clip = std::wstring(text), bLineSelect](LPDATAOBJECT* ppDataObject) {
				const auto data = CDataObject::make_instance(clip, false, bLineSelect);
				*ppDataObject = data;
				data->AddRef();	// 受け取った側が Release する
				return S_OK;
			});
	}

	//! p.txt の HIT を、クリップボードの中身で置換して、置換後のファイルを返す
	std::string ReplaceByClipboard() const
	{
		folder.AddFile(L"p.txt", "aHITb\r\n");
		EXPECT_THAT(Grep(L"HIT", L"p.txt", L"XC", LR"(-GREPR="unused")"), Eq(1u));
		return folder.ReadFile(L"p.txt");
	}
};

//! ラインモード貼り付けが可能でなければ、行コピーでも改行コードを足さない
TEST_F(GrepReplacePasteModeTest, LineModeDisabled)
{
	SetPasteMode(false, false);
	SetClipboardData(L"Z", true);
	EXPECT_THAT(ReplaceByClipboard(), Eq("aZb\r\n"));
}

//! ラインモード貼り付けが可能でも、行コピーは普通のテキストとして置換する(改行コードを足さない)
TEST_F(GrepReplacePasteModeTest, LineModeEnabledPastesAsText)
{
	SetPasteMode(true, false);
	SetClipboardData(L"Z", true);
	EXPECT_THAT(ReplaceByClipboard(), Eq("aZb\r\n"));
}

//! 行コピーの中身が改行で終わっていれば、その改行もそのまま置換する
TEST_F(GrepReplacePasteModeTest, LineModeKeepsTrailingEol)
{
	SetPasteMode(true, false);
	SetClipboardData(L"Z\n", true);
	EXPECT_THAT(ReplaceByClipboard(), Eq("aZ\nb\r\n"));
}

//! 改行コードを変換して貼り付けるなら、中身の改行コード(LF・CR)を文書の改行コードにする
TEST_F(GrepReplacePasteModeTest, ConvertsEol)
{
	SetPasteMode(false, true);
	SetClipboardData(L"Y\nZ\rW", false);
	EXPECT_THAT(ReplaceByClipboard(), Eq("aY\r\nZ\r\nWb\r\n"));
}

//! 両方がオンでも、行コピーには改行コードを足さず、中身の改行コードだけを変換する
TEST_F(GrepReplacePasteModeTest, LineModeAndConvertEol)
{
	SetPasteMode(true, true);
	SetClipboardData(L"Y\nZ", true);
	EXPECT_THAT(ReplaceByClipboard(), Eq("aY\r\nZb\r\n"));
}

//! F(ファイル毎最初のみ): 結果に出すのは最初の 1 件だけで、置換はすべて行い、置換した数を返す
TEST_F(GrepReplaceDetailTest, FileOnlyReplacesAll)
{
	folder.AddFile(L"a.txt", "HIT x HIT\r\nnone\r\nHIT\r\n");
	const auto path = LongPath(folder.Path() / L"a.txt");

	DWORD hitCount = 0;
	EXPECT_THAT(ReplaceStdout(L"HIT", L"a.txt", L"1F", L"REP", &hitCount), Eq(path + L"(1,1): HIT\r\n"));
	EXPECT_THAT(hitCount, Eq(3u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
}

//! P(該当行): 1 行に複数の一致があっても結果は 1 行で、置換はすべて行う
TEST_F(GrepReplaceDetailTest, OutputLineOncePerLine)
{
	folder.AddFile(L"a.txt", "HIT x HIT\r\n");
	const auto path = LongPath(folder.Path() / L"a.txt");

	DWORD hitCount = 0;
	EXPECT_THAT(ReplaceStdout(L"HIT", L"a.txt", L"1P", L"REP", &hitCount), Eq(path + L"(1,1): HIT x HIT\r\n"));
	EXPECT_THAT(hitCount, Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\n"));
}

//! 置換後の文字列が空: 一致を消す。ファイルが空になれば 0 バイトのファイルになる
TEST_F(GrepReplaceDetailTest, EmptyReplacement)
{
	folder.AddFile(L"s.txt", "aHITb HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"X", LR"(-GREPR="")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("ab \r\n"));

	ResetDocument();
	folder.AddFile(L"w.txt", "HIT x HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"w.txt", L"XW", LR"(-GREPR="")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"w.txt"), Eq(" x \r\n"));

	ResetDocument();
	folder.AddFile(L"e.txt", "HIT");
	EXPECT_THAT(Grep(L"HIT", L"e.txt", L"X", LR"(-GREPR="")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"e.txt"), IsEmpty());
	EXPECT_THAT(folder.Exists(L"e.txt.skrnew"), IsFalse());
}

//! 文字列・単語単位: 置換後の文字列の $ や \ や & は、そのままの文字として入る
TEST_F(GrepReplaceDetailTest, ReplacementTakenLiterally)
{
	folder.AddFile(L"s.txt", "HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"X", LR"(-GREPR="a$1\n&b")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("a$1\\n&b\r\n"));
}

//! 置換後の文字列が検索語を含んでも、置換した後ろから次を探すので、もう一度は置換しない
TEST_F(GrepReplaceDetailTest, ReplacementContainsKey)
{
	folder.AddFile(L"s.txt", "HIT HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"X", LR"(-GREPR="HIT!")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("HIT! HIT!\r\n"));

	ResetDocument();
	folder.AddFile(L"w.txt", "HIT HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"w.txt", L"XW", LR"(-GREPR="HIT!")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"w.txt"), Eq("HIT! HIT!\r\n"));
}

//! 置換後も内容が同じ(検索語と同じ文字列で置換): ファイルを書き直し、O ならバックアップも作る
TEST_F(GrepReplaceDetailTest, SameContentStillRewrites)
{
	folder.AddFile(L"s.txt", "HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"XO", LR"(-GREPR="HIT")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("HIT\r\n"));
	EXPECT_THAT(folder.ReadFile(L"s.txt.skrold"), Eq("HIT\r\n"));
}

//! 一致しようがない検索語(空・単語単位で空白だけ)は 0 件で、ファイルを書き換えない
TEST_F(GrepReplaceDetailTest, KeyThatCannotMatch)
{
	folder.AddFile(L"s.txt", "HIT x\r\n");
	EXPECT_THAT(Grep(L"", L"s.txt", L"X", LR"(-GREPR="REP")"), Eq(0u));
	ResetDocument();
	EXPECT_THAT(Grep(L" ", L"s.txt", L"XW", LR"(-GREPR="REP")"), Eq(0u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("HIT x\r\n"));
	EXPECT_THAT(folder.Exists(L"s.txt.skrnew"), IsFalse());
}

//! 正規表現(普通): 行末つきの検索語(HIT$)は、CRLF・LF・CR・行末なしのどれでも、行末を残して置換する
TEST_F(GrepReplaceDetailTest, RegexLineEndKeepsEol)
{
	folder.AddFile(L"crlf.txt", "HIT\r\nx HIT\r\n");
	folder.AddFile(L"lf.txt", "HIT\nx HIT\n");
	folder.AddFile(L"cr.txt", "HIT\rx HIT\r");
	folder.AddFile(L"noeol.txt", "HIT\r\nx HIT");
	EXPECT_THAT(Grep(L"HIT$", L"*.txt", L"XR", LR"(-GREPR="REP")"), Eq(8u));
	EXPECT_THAT(folder.ReadFile(L"crlf.txt"), Eq("REP\r\nx REP\r\n"));
	EXPECT_THAT(folder.ReadFile(L"lf.txt"), Eq("REP\nx REP\n"));
	EXPECT_THAT(folder.ReadFile(L"cr.txt"), Eq("REP\rx REP\r"));
	EXPECT_THAT(folder.ReadFile(L"noeol.txt"), Eq("REP\r\nx REP"));
}

//! N(否該当行)を指定しても、置換では P(該当行)として扱う(GrepInfo::Normalized())
TEST_F(GrepReplaceDetailTest, NoHitLineActsAsOutputLine)
{
	folder.AddFile(L"a.txt", "HIT x HIT\r\nnone\r\n");
	const auto path = LongPath(folder.Path() / L"a.txt");

	DWORD hitCount = 0;
	EXPECT_THAT(ReplaceStdout(L"HIT", L"a.txt", L"1N", L"REP", &hitCount), Eq(path + L"(1,1): HIT x HIT\r\n"));
	EXPECT_THAT(hitCount, Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\n"));
}

//! O(バックアップ): 一致しないファイルは、既にある .skrold を消さず、上書きもしない
TEST_F(GrepReplaceDetailTest, BackupNoHitKeepsOldBackup)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"b.txt", "none\r\n");
	folder.AddFile(L"b.txt.skrold", "keep\r\n");
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XO", LR"(-GREPR="REP")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("HIT\r\n"));
	EXPECT_THAT(folder.ReadFile(L"b.txt"), Eq("none\r\n"));
	EXPECT_THAT(folder.ReadFile(L"b.txt.skrold"), Eq("keep\r\n"));
}

/*!
	O(バックアップ): *.* で見つかっても、前に作った .skrold と、残っている .skrnew は置換しない

	同じ Grep 置換をもう一度実行した場合。元のファイルにはもう一致が無く、置換前の内容は .skrold にしか無い。
*/
TEST_F(GrepReplaceDetailTest, BackupIsNotReplaced)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"*.*", L"XO", LR"(-GREPR="REP")"), Eq(1u));
	folder.AddFile(L"b.txt.SKRNEW", "HIT\r\n");

	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", L"*.*", L"XO", LR"(-GREPR="REP")"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), FileCountText(STR_GREP_REPLACE_FILES, 0, 1)), IsTrue());	// 対象は a.txt だけ
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("HIT\r\n"));
	EXPECT_THAT(folder.Exists(L"a.txt.skrold.skrold"), IsFalse());
	EXPECT_THAT(folder.ReadFile(L"b.txt.SKRNEW"), Eq("HIT\r\n"));
}

//! O が無ければ、.skrold も普通のファイルとして置換する。検索では、O があっても .skrold を検索する
TEST_F(GrepReplaceDetailTest, OldBackupWithoutBackupOption)
{
	folder.AddFile(L"a.txt.skrold", "HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"*.*", L"XO"), Eq(1u));
	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", L"*.*", L"X", LR"(-GREPR="REP")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("REP\r\n"));
}

//! 単語単位: 検索語が 2 つの単語なら、どちらの単語も置換する(つながった語句ではない)
TEST_F(GrepReplaceDetailTest, WordOnlyMultipleWordsKey)
{
	folder.AddFile(L"w.txt", "foo bar baz foobar\r\n");
	EXPECT_THAT(Grep(L"foo bar", L"w.txt", L"XW", LR"(-GREPR="X")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"w.txt"), Eq("X X baz foobar\r\n"));
}

//! S(サブフォルダー) + O: サブフォルダーのファイルも置換してバックアップを作る。一致しないファイルには何も作らない
TEST_F(GrepReplaceDetailTest, SubFoldersWithBackup)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(LR"(sub\b.txt)", "HIT\r\n");
	folder.AddFile(LR"(sub\deep\c.txt)", "none\r\n");
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XSO", LR"(-GREPR="REP")"), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP\r\n"));
	EXPECT_THAT(folder.ReadFile(LR"(sub\b.txt)"), Eq("REP\r\n"));
	EXPECT_THAT(folder.ReadFile(LR"(sub\b.txt.skrold)"), Eq("HIT\r\n"));
	EXPECT_THAT(folder.Exists(LR"(sub\deep\c.txt.skrold)"), IsFalse());
}

//! 同じフォルダーを 2 回指定しても、ファイルは 1 回だけ置換し、バックアップに置換前の内容が残る。作ったバックアップも置換しない
TEST_F(GrepReplaceDetailTest, SameFolderTwiceReplacesOnce)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	const auto path = folder.Path().native();
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.*" -GFOLDER="{}\;{}" -GOPT=XO -GREPR="HIT!")", path, path);
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(1u));
	EXPECT_THAT(Contains(GetDocumentText(), FileCountText(STR_GREP_REPLACE_FILES, 1, 1)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT!\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("HIT\r\n"));
	EXPECT_THAT(folder.Exists(L"a.txt.skrold.skrold"), IsFalse());
}

//! フォルダーとそのサブフォルダーを指定しても(S: サブフォルダーも検索)、サブフォルダーのファイルは 1 回だけ置換する
TEST_F(GrepReplaceDetailTest, NestedFoldersReplaceOnce)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(LR"(sub\b.txt)", "HIT\r\n");
	const auto path = folder.Path().native();
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{};{}\sub" -GOPT=XSO -GREPR="HIT!")", path, path);
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(2u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT!\r\n"));
	EXPECT_THAT(folder.ReadFile(LR"(sub\b.txt)"), Eq("HIT!\r\n"));
	EXPECT_THAT(folder.ReadFile(LR"(sub\b.txt.skrold)"), Eq("HIT\r\n"));
}

//! 同じファイルが違う書き方のパス(sub1\..\a.txt と sub2\..\a.txt)で見つかっても、1 回だけ置換する
TEST_F(GrepReplaceDetailTest, ParentFolderKeyReplacesOnce)
{
	folder.AddFile(LR"(top\a.txt)", "HIT\r\n");
	folder.AddFolder(LR"(top\sub1)");
	folder.AddFolder(LR"(top\sub2)");
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="..\a.txt" -GFOLDER="{}\top" -GOPT=XS -GREPR="HIT!")", folder.Path().native());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(1u));
	EXPECT_THAT(folder.ReadFile(LR"(top\a.txt)"), Eq("HIT!\r\n"));
}

//! ファイルの指定に .. を書くと、検索するフォルダーの外のファイルも置換する(利用者が書いた指定のとおりに扱い、エラーにしない)
TEST_F(GrepReplaceDetailTest, ParentFolderKeyReplacesOutsideFolder)
{
	folder.AddFile(LR"(top\p.txt)", "HIT\r\n");
	folder.AddFile(LR"(top\sub\a.txt)", "HIT\r\n");
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="..\*.txt" -GFOLDER="{}\top\sub" -GOPT=X -GREPR="HIT!")", folder.Path().native());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(1u));
	EXPECT_THAT(folder.ReadFile(LR"(top\p.txt)"), Eq("HIT!\r\n"));
	EXPECT_THAT(folder.ReadFile(LR"(top\sub\a.txt)"), Eq("HIT\r\n"));	// .. のフォルダーだけが対象
}

//! 同じファイルを .\*.txt と *.txt の両方で指定しても、1 回だけ置換し、バックアップに置換前の内容が残る
TEST_F(GrepReplaceDetailTest, CurrentFolderKeyReplacesOnce)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", LR"(.\*.txt;*.txt)", L"XO", LR"(-GREPR="HIT!")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT!\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("HIT\r\n"));
}

//! 検索だけの Grep では、.. の指定で見つかった回数だけ結果に出る(サブフォルダーが 2 つなら、親のファイルは 2 回)
TEST_F(GrepReplaceDetailTest, ParentFolderKeySearchFindsPerSubFolder)
{
	folder.AddFile(LR"(top\q.txt)", "HIT\r\n");
	folder.AddFolder(LR"(top\sub1)");
	folder.AddFolder(LR"(top\sub2)");
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="..\*.txt" -GFOLDER="{}\top" -GOPT=XS)", folder.Path().native());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(2u));
}

//! 文字コード固定の UTF-16LE(BOM なし): BOM を付けずに書き戻す
TEST_F(GrepReplaceDetailTest, Utf16WithoutBom)
{
	folder.AddFile(L"u.txt", std::string("H\0I\0T\0\r\0\n\0", 10));
	EXPECT_THAT(Grep(L"HIT", L"u.txt", L"X", std::format(LR"(-GREPR="REP" -GCODE={})", int(CODE_UNICODE))), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"u.txt"), Eq(std::string("R\0E\0P\0\r\0\n\0", 10)));
}

/*!
	ファイルの文字コード(SJIS)に無い文字で置換すると、「?」になる

	【現状の制限】変換できなかったことは結果に出ない。
 */
TEST_F(GrepReplaceDetailTest, ReplacementNotInCharset)
{
	folder.AddFile(L"s.txt", "HIT\r\n");
	const auto extra = std::format(LR"(-GREPR="{}" -GCODE={})", L"\U0001F600", int(CODE_SJIS));	// 😀
	EXPECT_THAT(Grep(L"HIT", L"s.txt", L"X", extra), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"s.txt"), Eq("?\r\n"));	// 【現状の制限】
}

/*!
	置換しなかった行は、元のバイト列のまま書く

	JIS の行には、読んだ後に書き直すと変わるものを入れる(どれも置換する行の前と後ろに置く)。
	- 旧 JIS のエスケープシーケンス(ESC $ @ と ESC ( J)。書き直すと ESC $ B と ESC ( B になる
	- JIS では使わないバイト(0x80)。書き直すと「?」になる
 */
TEST_F(GrepReplaceDetailTest, KeepsBytesOfLinesWithoutMatch)
{
	const std::string kept = "\x1b" "$@" "F|" "\x1b" "(J" "\r\n" "a\x80" "b\r\n";	// 1 行目は「日」
	folder.AddFile(L"j.txt", kept + "HIT\r\n" + kept);
	EXPECT_THAT(Grep(L"HIT", L"j.txt", L"X", std::format(LR"(-GREPR="REP" -GCODE={})", int(CODE_JIS))), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"j.txt"), Eq(kept + "REP\r\n" + kept));
}

//! BOM のあるファイルの 1 行目に一致が無くても、BOM は 1 つだけ書く
TEST_F(GrepReplaceDetailTest, BomIsWrittenOnceWhenFirstLineHasNoMatch)
{
	folder.AddFile(L"u.txt", std::string(Utf8Bom) + "none\r\nHIT\r\nnone\r\n");
	EXPECT_THAT(Grep(L"HIT", L"u.txt", L"X", LR"(-GREPR="REP")"), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"u.txt"), Eq(std::string(Utf8Bom) + "none\r\nREP\r\nnone\r\n"));
}

//! UTF-7: 置換しない行も変換して書く(1 行ごとの元のバイト列が分からないため)。行は抜けも重なりもしない
TEST_F(GrepReplaceDetailTest, Utf7LinesWithoutMatch)
{
	folder.AddFile(L"u7.txt", "+ZeU-\r\nHIT\r\nnone\r\n");	// 1 行目は「日」
	EXPECT_THAT(Grep(L"HIT", L"u7.txt", L"X", std::format(LR"(-GREPR="REP" -GCODE={})", int(CODE_UTF7))), Eq(1u));
	EXPECT_THAT(folder.ReadFile(L"u7.txt"), Eq("+ZeU-\r\nREP\r\nnone\r\n"));
}

/*!
	置換しても、元のファイルの作成日時と代替データストリームを引き継ぐ(O の有無によらない)

	置き換えに使う ReplaceFileW() の働きによる。一時フォルダーが NTFS にあることが前提。
 */
TEST_F(GrepReplaceDetailTest, KeepsCreationTimeAndNamedStream)
{
	for (const auto opt : { L"X", L"XO" }) {
		SCOPED_TRACE(opt);
		ResetDocument();
		folder.AddFile(L"a.txt", "HIT\r\n");
		folder.AddFile(L"a.txt:memo", "stream");
		const auto path = folder.Path() / L"a.txt";
		const FILETIME created{ 0, 0x01C00000 };	// 2000 年
		const HANDLE hFile = ::CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		ASSERT_THAT(hFile, Ne(INVALID_HANDLE_VALUE));
		const BOOL set = ::SetFileTime(hFile, &created, nullptr, nullptr);
		::CloseHandle(hFile);
		ASSERT_THAT(set, Ne(FALSE));	// 前提

		EXPECT_THAT(Grep(L"HIT", L"a.txt", opt, LR"(-GREPR="REP")"), Eq(1u));

		EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP\r\n"));
		EXPECT_THAT(folder.ReadFile(L"a.txt:memo"), Eq("stream"));
		WIN32_FILE_ATTRIBUTE_DATA data{};
		ASSERT_THAT(::GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data), Ne(FALSE));
		EXPECT_THAT(::CompareFileTime(&data.ftCreationTime, &created), Eq(0));
	}
}

/*!
	10MB を超えるファイル: 最初の一致より前の行が 10MB を超えると、一致の前に書き出し始める

	CWriteData::AppendBuffer() の「10MB 以上だったら出力してしまう」の分岐と、5MB 超の進み具合の表示の分岐を通す。
 */
TEST_F(GrepReplaceDetailTest, LargeFileFlushesBuffer)
{
	const std::string line = std::string(98, 'x') + "\r\n";	// 100 バイト
	constexpr size_t lineCount = 105000;					// 10.5MB
	std::string data;
	data.reserve(line.size() * lineCount + 5);
	for (size_t i = 0; i < lineCount; ++i) {
		data += line;
	}
	folder.AddFile(L"large.txt", data + "HIT\r\n");

	EXPECT_THAT(Grep(L"HIT", L"large.txt", L"X", LR"(-GREPR="REP")"), Eq(1u));
	const auto result = folder.ReadFile(L"large.txt");
	EXPECT_THAT(result.size(), Eq(data.size() + 5));
	EXPECT_THAT(result.ends_with(line + "REP\r\n"), IsTrue());
	EXPECT_THAT(result.compare(0, data.size(), data), Eq(0));	// 失敗したときに 10MB を出さないよう、比べた結果だけを見る
}

/*!
	置換に失敗したファイル(読み取り専用で置き換えられない)は、書き換えないので、置換した数に数えない

	同じ Grep で書き換えたファイルの一致だけを数える。
 */
TEST_F(GrepReplaceDetailTest, FailedReplaceIsNotCounted)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"ro.txt", "HIT HIT\r\n", FILE_ATTRIBUTE_READONLY);
	folder.AddFile(L"z.txt", "HIT\r\n");
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"X", LR"(-GREPR="REP")"), Eq(2u));
	EXPECT_THAT(Contains(GetDocumentText(), FileCountText(STR_GREP_REPLACE_FILES, 2, 3)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP\r\n"));
	EXPECT_THAT(folder.ReadFile(L"ro.txt"), Eq("HIT HIT\r\n"));
	EXPECT_THAT(folder.ReadFile(L"z.txt"), Eq("REP\r\n"));
}

/*!
	O(バックアップ): 読み取り専用のファイルは、O があっても置き換えられないので、結果にメッセージを出し、元のファイルは変わらない

	O が無いときと同じ(ReplaceReadOnlyFile)。
	置き換えに失敗したファイルは、置換した数に数えない(FailedReplaceIsNotCounted)。
 */
TEST_F(GrepReplaceDetailTest, ReadOnlyFileWithBackup)
{
	folder.AddFile(L"ro.txt", "HIT\r\n", FILE_ATTRIBUTE_READONLY);
	EXPECT_THAT(Grep(L"HIT", L"ro.txt", L"XO", LR"(-GREPR="REP")"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_REP_ERR_REPLACE)), IsTrue());
	EXPECT_THAT(folder.ReadFile(L"ro.txt"), Eq("HIT\r\n"));
	EXPECT_THAT(folder.Exists(L"ro.txt.skrold"), IsFalse());
}

// ---------------------------------------------------------------------------
// 除外ファイルの正規表現(-GOPT=E)
// ---------------------------------------------------------------------------

//! E: フルパスで照合し、サブフォルダーにも効き、大文字小文字を区別しない。結果の条件表示に出る
TEST_F(GrepCommandLineTest, ExceptFileRegexp)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"README", "HIT\r\n");
	folder.AddFile(L"app.log", "HIT\r\n");
	folder.AddFile(L"app.20260801.log", "HIT\r\n");
	folder.AddFile(LR"(sub\readme)", "HIT\r\n");
	const std::wstring files = LR"(*;!\\[^.\\]+$;!\\APP\.\d{8}\.log$)";
	EXPECT_THAT(Grep(L"HIT", files, L"XSE"), Eq(2u));
	const auto text = GetDocumentText();
	EXPECT_THAT(LineContaining(text, L"a.txt("), ::testing::Not(IsEmpty()));
	EXPECT_THAT(LineContaining(text, L"app.log("), ::testing::Not(IsEmpty()));
	EXPECT_THAT(LineContaining(text, L"app.20260801.log("), IsEmpty());
	EXPECT_THAT(Contains(text, LS(STR_GREP_EXCLUDE_FILE_REGEXP)), IsTrue());

	// E が無ければワイルドカードとして扱われ、何も除外されない
	ResetDocument();
	const std::wstring filesWithoutE = LR"(*;!\\[^.\\]+$)";
	EXPECT_THAT(Grep(L"HIT", filesWithoutE, L"XS"), Eq(5u));
}

//! E: 区切り文字を含む正規表現は引用符で囲む(コマンドラインでは "" と書く)
TEST_F(GrepCommandLineTest, ExceptFileRegexpQuoted)
{
	folder.AddFile(L"a1.txt", "HIT\r\n");
	folder.AddFile(L"a12.txt", "HIT\r\n");
	folder.AddFile(L"a123.txt", "HIT\r\n");
	const std::wstring files = LR"(*;!""\\a\d{2,3}\.txt$"")";	// 引用符を含むのでマクロの外で作る(C2017 の回避)
	EXPECT_THAT(Grep(L"HIT", files, L"XE"), Eq(1u));
}

//! E: 正しくない正規表現はエラーメッセージを出して何もしない
TEST_F(GrepCommandLineTest, ExceptFileRegexpInvalid)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	std::wstring shown;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
		shown = text ? text : L"";
		return IDOK;
	}));
	EXPECT_THAT(Grep(L"HIT", L"*;!^[a$", L"XE"), Eq(0u));
	EXPECT_THAT(shown, StartsWith(LS(STR_GREP_ERR_EXCLUDE_REGEXP)));
	EXPECT_THAT(LineContaining(GetDocumentText(), L"a.txt("), IsEmpty());
}

// ---------------------------------------------------------------------------
// 正規表現ライブラリを読み込めないとき
// ---------------------------------------------------------------------------

/*!
	@brief bregonig.dll は読み込めるが、初期化に失敗する CBregexp

	DLL 名の候補を読み込めたかどうかは DLL の置き場所で変わるので、読み込みは製品のとおり(実行ファイルのフォルダーの bregonig.dll)にし、
	初期化(関数のアドレスの取得)だけを失敗させる。
*/
class UninitializableRegexp : public CBregexp {
protected:
	bool InitDllImp() override { return false; }
};

/*!
	@brief 正規表現ライブラリの初期化(InitRegexp())に失敗するときのテスト

	DLL 名の候補は、共通設定の DLL 名、クラスが定義している DLL 名(bregonig.dll)の順なので、
	製品の CBregexp では bregonig.dll を読み込めてしまう。
	読み込めないときは DLL 名を差し替えた CBregexp(TExtModule.hpp)を、初期化できないときは UninitializableRegexp を渡す。
	共通設定の DLL 名は空にする(空でないと、先にその名前で読み込む)。
*/
struct RegexpDllTest : public GrepCommandLineTest {
	SFilePath& regexpLib = GetDllShareData().m_Common.m_sSearch.m_szRegexpLib;
	const std::wstring savedRegexpLib{ regexpLib.c_str() };
	std::wstring shownText;
	std::wstring shownCaption;

	void SetUp() override
	{
		GrepCommandLineTest::SetUp();
		regexpLib.Assign(L"");
	}

	void TearDown() override
	{
		regexpLib.Assign(savedRegexpLib.c_str());
		GrepCommandLineTest::TearDown();
	}

	//! メッセージが 1 回だけ出るとして、本文と題を受け取る
	void ExpectMessage()
	{
		auto pUser32 = static_cast<MockUser32*>(User32::getInstance());
		EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([this](HWND, LPCWSTR text, LPCWSTR caption, UINT, WORD) {
			shownText = text ? text : L"";
			shownCaption = caption ? caption : L"";
			return IDOK;
		}));
	}
};

//! DLL が見つからなければ、「読み込めない」のメッセージを出して失敗する
TEST_F(RegexpDllTest, LoadFailure)
{
	TUnresolvedExtModule<CBregexp> regexp;
	ExpectMessage();

	EXPECT_THAT(InitRegexp(nullptr, regexp, true), IsFalse());
	EXPECT_THAT(shownText, Eq(std::wstring(LS(STR_BREGONIG_LOAD))));
	EXPECT_THAT(shownCaption, Eq(std::wstring(LS(STR_BREGONIG_TITLE))));
}

//! DLL は読み込めたが初期化に失敗すれば、「初期化できない」のメッセージを出して失敗する
TEST_F(RegexpDllTest, InitFailure)
{
	UninitializableRegexp regexp;
	ExpectMessage();

	EXPECT_THAT(InitRegexp(nullptr, regexp, true), IsFalse());
	EXPECT_THAT(shownText, Eq(std::wstring(LS(STR_BREGONIG_INIT))));
	EXPECT_THAT(shownCaption, Eq(std::wstring(LS(STR_BREGONIG_TITLE))));
}

//! メッセージを出さない指定なら、失敗するだけ
TEST_F(RegexpDllTest, FailureWithoutMessage)
{
	TUnresolvedExtModule<CBregexp> regexp;
	auto pUser32 = static_cast<MockUser32*>(User32::getInstance());
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).Times(0);

	EXPECT_THAT(InitRegexp(nullptr, regexp, false), IsFalse());
}

// ---------------------------------------------------------------------------
// 編集中のテキストから検索(-GFILE=":HWND:<ウィンドウハンドル>")
// ---------------------------------------------------------------------------

/*!
	@brief 「編集中のテキストから検索」の対象にする、編集ウィンドウの代わり

	テストの編集ウィンドウ(pcEditWnd)はウィンドウを作らないので、:HWND: の対象にできない。
	編集ウィンドウと同じクラス名でメッセージ専用ウィンドウを作り、Grep が対象に送るメッセージ
	(MYWM_GETLINECOUNT・MYWM_GETFILEINFO・MYWM_GETLINEDATA)に CEditWnd と同じ約束で答える。
	IsSakuraMainWindow() はクラス名で判定するので、Grep の対象として受け付けられる。
*/
class FakeEditWindow {
public:
	//! path は文書のファイル名(MYWM_GETFILEINFO で返す)。lines は改行コードを含む各行
	FakeEditWindow(std::wstring path, std::vector<std::wstring> lines, ECodeType charCode = CODE_UTF8)
		: m_path(std::move(path))
		, m_lines(std::move(lines))
		, m_charCode(charCode)
	{
		WNDCLASSEXW wc{};
		wc.cbSize = sizeof(wc);
		wc.lpfnWndProc = WndProc;
		wc.hInstance = ::GetModuleHandleW(nullptr);
		wc.lpszClassName = GSTR_EDITWINDOWNAME;
		if (::RegisterClassExW(&wc)) {
			m_bRegistered = true;
			m_hWnd = ::CreateWindowExW(0, GSTR_EDITWINDOWNAME, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, this);
		}
	}

	~FakeEditWindow()
	{
		Destroy();
		if (m_bRegistered) {
			::UnregisterClassW(GSTR_EDITWINDOWNAME, ::GetModuleHandleW(nullptr));
		}
	}

	FakeEditWindow(const FakeEditWindow&) = delete;
	FakeEditWindow& operator=(const FakeEditWindow&) = delete;

	HWND GetHwnd() const noexcept { return m_hWnd; }

	//! -GFILE に渡す「:HWND:<16 進>」(GetHwndTitle() は %zx で読む)
	std::wstring Target() const { return std::format(L":HWND:{:x}", reinterpret_cast<std::uintptr_t>(m_hWnd)); }

	void Destroy()
	{
		RemoveFromEditNodes();
		if (m_hWnd) {
			::DestroyWindow(m_hWnd);
			m_hWnd = nullptr;
		}
	}

	//! この行(0 始まり)の要求にエラー(-2)を返す
	void SetErrorLine(size_t nLine) noexcept { m_nErrorLine = nLine; }

	//! 文書の情報(MYWM_GETFILEINFO)を返した後に、ウィンドウを閉じる(Grep の途中で文書のウィンドウが閉じられたとき)
	void SetDestroyOnFileInfo() noexcept { m_bDestroyOnFileInfo = true; }

	//! Grep の結果のウィンドウにする(パスは空で作っておく)
	void SetGrep(std::wstring key)
	{
		m_bGrep = true;
		m_grepKey = std::move(key);
	}

	//! 文書に未保存の変更があることにする
	void SetModified() noexcept { m_bModified = true; }

	//! 未保存の変更があるかを聞かれたとき(MYWM_ISMODIFIED)に、答える前に呼ぶ処理
	void SetOnIsModified(std::function<void()> action) { m_onIsModified = std::move(action); }

	//! 未保存の変更があるかを聞かれた回数(MYWM_ISMODIFIED)
	int IsModifiedCount() const noexcept { return m_nIsModifiedCount; }

	//! 文書の情報を聞かれた回数(MYWM_GETFILEINFO)
	int FileInfoCount() const noexcept { return m_nFileInfoCount; }

	//! 編集ウィンドウの一覧に、無題の番号 nId で載せる。ウィンドウを閉じるときに一覧から外す
	void AddToEditNodes(int nId)
	{
		auto& nodes = GetDllShareData().m_sNodes;
		EditNode node{};
		node.m_nGroup = 1;
		node.m_hWnd = m_hWnd;
		node.m_nId = nId;
		node.m_szFilePath.Assign(m_path.c_str());
		nodes.m_pEditArr[nodes.m_nEditArrNum] = node;
		++nodes.m_nEditArrNum;
		m_bInEditNodes = true;
	}

private:
	static LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
	{
		if (uMsg == WM_NCCREATE) {
			const auto pcs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
			::SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pcs->lpCreateParams));
		}
		if (const auto self = reinterpret_cast<FakeEditWindow*>(::GetWindowLongPtrW(hWnd, GWLP_USERDATA))) {
			switch (uMsg) {
			case MYWM_GETLINECOUNT:
				return LRESULT(self->m_lines.size());
			case MYWM_ISMODIFIED:
				++self->m_nIsModifiedCount;
				if (self->m_onIsModified) {
					self->m_onIsModified();
				}
				return self->m_bModified ? TRUE : FALSE;
			case MYWM_GETFILEINFO:
				++self->m_nFileInfoCount;
				self->OnGetFileInfo();
				if (self->m_bDestroyOnFileInfo) {
					self->Destroy();
				}
				return 0;
			case MYWM_GETLINEDATA:
				return self->OnGetLineData(size_t(wParam), int(lParam));
			default:
				break;
			}
		}
		return ::DefWindowProcW(hWnd, uMsg, wParam, lParam);
	}

	void OnGetFileInfo() const
	{
		auto& info = GetDllShareData().m_sWorkBuffer.m_EditInfo_MYWM_GETFILEINFO;
		info = EditInfo();
		info.m_szPath.Assign(m_path.c_str());
		info.m_nCharCode = m_charCode;
		info.m_bIsModified = m_bModified;
		info.m_bIsGrep = m_bGrep;
		info.m_szGrepKey.Assign(m_grepKey.c_str());
	}

	//! 編集ウィンドウの一覧から外す
	void RemoveFromEditNodes()
	{
		if (!m_bInEditNodes) {
			return;
		}
		m_bInEditNodes = false;
		auto& nodes = GetDllShareData().m_sNodes;
		const auto first = nodes.m_pEditArr;
		const auto last = std::remove_if(first, first + nodes.m_nEditArrNum, [this](const EditNode& node) { return node.m_hWnd == m_hWnd; });
		nodes.m_nEditArrNum = int(last - first);
	}

	//! CEditWnd と同じ約束: 0 以上はオフセットより後ろの長さ(0 は EOF)、負はエラー。共有のワークバッファーに入るだけ写す
	LRESULT OnGetLineData(size_t nLine, int nOffset) const
	{
		if (nLine == m_nErrorLine || m_lines.size() < nLine) {
			return -2;
		}
		if (nLine == m_lines.size()) {
			return 0;
		}
		const auto& line = m_lines[nLine];
		if (nOffset < 0 || int(line.size()) < nOffset) {
			return -3;
		}
		const size_t rest = line.size() - size_t(nOffset);
		auto& work = GetDllShareData().m_sWorkBuffer;
		const size_t count = std::min(rest, work.GetWorkBufferCount<WCHAR>());
		::wmemcpy(work.GetWorkBuffer<WCHAR>(), line.data() + nOffset, count);
		return LRESULT(rest);
	}

	std::wstring m_path;
	std::vector<std::wstring> m_lines;
	ECodeType m_charCode;
	size_t m_nErrorLine = SIZE_MAX;
	bool m_bDestroyOnFileInfo = false;
	bool m_bModified = false;
	std::function<void()> m_onIsModified;
	int m_nIsModifiedCount = 0;
	int m_nFileInfoCount = 0;
	bool m_bGrep = false;
	std::wstring m_grepKey;
	bool m_bInEditNodes = false;
	bool m_bRegistered = false;
	HWND m_hWnd = nullptr;
};

/*!
	@brief 編集中のテキストから検索(:HWND:)のテスト

	文書のファイル名はテストのフォルダーの doc.txt にする(ファイルは作らない。作るテストは明記する)。
	結果のパスは、文書のファイル名をフォルダーとファイル名に分けたものから作られる。
*/
struct GrepHwndTargetTest : public GrepOutputSnapshotTest {
	std::wstring DocPath() const { return (folder.Path() / L"doc.txt").native(); }

	//! パスが空の文書の、結果のファイル名(ハンドルは、ポインターの幅まで 0 を詰めた 16 進)
	static std::wstring UntitledName(HWND hWnd, std::wstring_view tag)
	{
		return std::format(L":HWND:[{:0{}x}]{}", reinterpret_cast<std::uintptr_t>(hWnd), sizeof(HWND) * 2, tag);
	}
};

//! 文書の各行を検索する。結果のパスは文書のファイル名
TEST_F(GrepHwndTargetTest, SearchesWindowText)
{
	FakeEditWindow window(DocPath(), { L"alpha HIT one\r\n", L"bravo two\r\n", L"HIT x HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const auto path = DocPath();
	const std::wstring expected = path + L"(1,7): HIT\r\n" + path + L"(3,1): HIT\r\n" + path + L"(3,7): HIT\r\n";
	DWORD hitCount = 0;
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1", &hitCount), StrEq(expected));
	EXPECT_THAT(hitCount, Eq(3u));
}

//! 同じ名前のファイルがあっても、ファイルではなく文書(ウィンドウ)の内容を検索する
TEST_F(GrepHwndTargetTest, ReadsWindowNotFile)
{
	folder.AddFile(L"doc.txt", "none\r\n");
	FakeEditWindow window(DocPath(), { L"alpha HIT one\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const std::wstring expected = DocPath() + L"(1,7): HIT\r\n";
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1"), StrEq(expected));
}

/*!
	パスが空の文書(無題)で、編集ウィンドウの一覧に無いウィンドウは、ハンドルのエラーにする

	GetHwndTitle() は、パスが空のとき、編集ウィンドウの一覧からウィンドウの番号を読む。
	一覧に無いウィンドウ(この偽のウィンドウ・起動中や終了中のウィンドウ)では、番号を読まずにハンドルのエラーにする。
*/
TEST_F(GrepHwndTargetTest, UntitledWindowNotInListIsHandleError)
{
	FakeEditWindow window(L"", { L"alpha HIT one\r\n" });
	EXPECT_THAT(window.GetHwnd(), Ne(nullptr));

	EXPECT_THAT(Grep(L"HIT", window.Target(), L"X"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), L"HWND handle error."), IsTrue());
}

/*!
	パスが空の文書(無題)で、編集ウィンドウの一覧にあるウィンドウは、ハンドルと無題の番号を結果のファイル名にする

	見出しの検索対象は「Window:[無題<番号>]」になる。
	文字コードセットを SJIS にして、名前に文字コードセットが付かないようにする。
*/
TEST_F(GrepHwndTargetTest, UntitledWindowInList)
{
	FakeEditWindow window(L"", { L"alpha HIT one\r\n" }, CODE_SJIS);
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.AddToEditNodes(7);
	const auto title = std::format(L"{}7", LS(STR_NO_TITLE1));

	const auto expected = UntitledName(window.GetHwnd(), title) + L"(1,7): HIT\r\n";
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1"), StrEq(expected));

	ResetDocument();
	EXPECT_THAT(Grep(L"HIT", window.Target(), L"X"), Eq(1u));
	const auto header = std::format(L"{}Window:[{}]", LS(STR_GREP_SEARCH_TARGET), title);
	EXPECT_THAT(Contains(GetDocumentText(), header), IsTrue()) << header;
}

//! Grep の結果のウィンドウは、検索キーではなく「(Grep)」を結果のファイル名にする(検索キーがタグとぶつかることがあるため)
TEST_F(GrepHwndTargetTest, GrepWindowIsNamedGrep)
{
	FakeEditWindow window(L"", { L"alpha HIT one\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.SetGrep(L"(1,1)");
	window.AddToEditNodes(3);

	const auto expected = UntitledName(window.GetHwnd(), L"(Grep)") + L"(1,7): HIT\r\n";
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1"), StrEq(expected));
}

//! 該当行(P): CRLF・LF・CR・改行なし(最後の行)のどれでも、改行コードを除いて出力する
TEST_F(GrepHwndTargetTest, LineEndings)
{
	FakeEditWindow window(DocPath(), { L"a HIT\r\n", L"b HIT\n", L"c HIT\r", L"d HIT" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const auto path = DocPath();
	const std::wstring expected = path + L"(1,3): a HIT\r\n" + path + L"(2,3): b HIT\r\n" + path + L"(3,3): c HIT\r\n" + path + L"(4,3): d HIT\r\n";
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1P"), StrEq(expected));
}

//! ベースフォルダー(B)・フォルダー毎(D)の見出しは、文書のフォルダーで出す
TEST_F(GrepHwndTargetTest, FolderHeaders)
{
	FakeEditWindow window(DocPath(), { L"alpha HIT one\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const auto dir = folder.Path().native();
	const std::wstring line = L"・doc.txt(1,7): alpha HIT one\r\n";
	// B だけ: ベースフォルダーの見出し(■)が文書のフォルダー
	const std::wstring baseOnly = std::format(L"■\"{}\"\r\n", dir) + line;
	// D だけ: フォルダーの見出し(■)が文書のフォルダー(絶対パス)
	const std::wstring separateOnly = std::format(L"■\"{}\"\r\n", dir) + line;
	// B+D: ベース(◎)が文書のフォルダーで、フォルダーの見出しは空(■ だけ)
	const std::wstring baseAndSeparate = std::format(L"◎\"{}\"\r\n■\r\n", dir) + line;
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1PB"), StrEq(baseOnly));
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1PD"), StrEq(separateOnly));
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1PBD"), StrEq(baseAndSeparate));
}

//! 自動判別(K)のときは、文書の文字コードを結果に付ける
TEST_F(GrepHwndTargetTest, CodeNameFromWindow)
{
	FakeEditWindow window(DocPath(), { L"alpha HIT one\r\n" }, CODE_EUC);
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const std::wstring expected = DocPath() + L"(1,7)" + CodeBracket(CODE_EUC) + L": HIT\r\n";
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1K"), StrEq(expected));
}

//! 検索キーが空なら、文書を読まずにファイル名だけを出して 1 件と数える
TEST_F(GrepHwndTargetTest, EmptyKeyListsDocumentName)
{
	FakeEditWindow window(DocPath(), { L"alpha HIT one\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const std::wstring expected = DocPath() + L"\r\n";
	DWORD hitCount = 0;
	EXPECT_THAT(GrepStdout(L"", window.Target(), L"1", &hitCount), StrEq(expected));
	EXPECT_THAT(hitCount, Eq(1u));
	// 結果のみ(3)では、ベースフォルダー表示(B)・フォルダー毎に表示(D)は効かない
	EXPECT_THAT(GrepStdout(L"", window.Target(), L"3BD", &hitCount), StrEq(expected));
	EXPECT_THAT(hitCount, Eq(1u));
}

//! 検索キーが空で自動判別(K)のときも、文書の文字コードを出す(文書のファイルは無いので、ファイルからは判別できない)
TEST_F(GrepHwndTargetTest, EmptyKeyCodeNameFromWindow)
{
	FakeEditWindow window(DocPath(), { L"alpha HIT one\r\n" }, CODE_EUC);
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const std::wstring expected = DocPath() + CodeBracket(CODE_EUC) + L"\r\n";
	DWORD hitCount = 0;
	EXPECT_THAT(GrepStdout(L"", window.Target(), L"1K", &hitCount), StrEq(expected));
	EXPECT_THAT(hitCount, Eq(1u));
}

//! 空の文書(0 行)は 0 件で、何も出さない
TEST_F(GrepHwndTargetTest, EmptyDocument)
{
	FakeEditWindow window(DocPath(), {});
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	DWORD hitCount = 1;
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1", &hitCount), IsEmpty());
	EXPECT_THAT(hitCount, Eq(0u));
}

//! 一致しない文書は 0 件で、何も出さない
TEST_F(GrepHwndTargetTest, NoHit)
{
	FakeEditWindow window(DocPath(), { L"alpha one\r\n", L"bravo two\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	DWORD hitCount = 1;
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1", &hitCount), IsEmpty());
	EXPECT_THAT(hitCount, Eq(0u));
}

/*!
	共有のワークバッファーより長い行: 何回かに分けて読んだものをつないでから検索する

	1 つ目の HIT はワークバッファーの境目をまたぐ。2 つ目は 3 回目に読む部分にある。
*/
TEST_F(GrepHwndTargetTest, KeyAcrossWorkBuffer)
{
	const size_t work = GetDllShareData().m_sWorkBuffer.GetWorkBufferCount<WCHAR>();
	const std::wstring longLine = std::wstring(work - 1, L'x') + L"HIT" + std::wstring(work, L'y') + L"HIT\r\n";
	FakeEditWindow window(DocPath(), { longLine });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const auto path = DocPath();
	const std::wstring expected = std::format(L"{}(1,{}): HIT\r\n{}(1,{}): HIT\r\n", path, work, path, work * 2 + 3);
	DWORD hitCount = 0;
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1", &hitCount), StrEq(expected));
	EXPECT_THAT(hitCount, Eq(2u));
}

//! 行の読み出しがエラーを返すと、そこで打ち切る(エラーは出さず、それまでの結果を残す)
TEST_F(GrepHwndTargetTest, StopsAtLineDataError)
{
	FakeEditWindow window(DocPath(), { L"HIT a\r\n", L"HIT b\r\n", L"HIT c\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.SetErrorLine(1);

	const std::wstring expected = DocPath() + L"(1,1): HIT a\r\n";
	DWORD hitCount = 0;
	EXPECT_THAT(GrepStdout(L"HIT", window.Target(), L"1P", &hitCount), StrEq(expected));
	EXPECT_THAT(hitCount, Eq(1u));
}

/*!
	Grep を始めてから文書のウィンドウが閉じられると、file open error の行に、開けなかった理由(ウィンドウのハンドルが無効)を付ける

	偽のウィンドウは、GetHwndTitle() が送る MYWM_GETFILEINFO に答えた後に閉じる。
	その後の行数の問い合わせ(SendMessageTimeout)が失敗し、理由は ERROR_INVALID_WINDOW_HANDLE になる。
*/
TEST_F(GrepHwndTargetTest, ClosedWindowIsFileOpenError)
{
	FakeEditWindow window(DocPath(), { L"HIT a\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.SetDestroyOnFileInfo();
	const auto target = window.Target();

	EXPECT_THAT(Grep(L"HIT", target, L"X"), Eq(0u));
	EXPECT_THAT(window.GetHwnd(), IsNull());
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, grep::FormatFileOpenError(DocPath().c_str(), ERROR_INVALID_WINDOW_HANDLE)), IsTrue());
	EXPECT_THAT(Contains(text, L"HWND handle error."), IsFalse());
}

//! 編集中のテキストは、1 ファイルと数える。一致しなければ、一致は 0 になる
TEST_F(GrepHwndTargetTest, CountsWindowAsOneFile)
{
	FakeEditWindow window(DocPath(), { L"HIT a\r\n", L"HIT b\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	EXPECT_THAT(Grep(L"HIT", window.Target(), L"X"), Eq(2u));
	EXPECT_THAT(Contains(GetDocumentText(), FileCountText(STR_GREP_MATCH_FILES, 1, 1)), IsTrue());
	ResetDocument();
	EXPECT_THAT(Grep(L"NONE", window.Target(), L"X"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), FileCountText(STR_GREP_MATCH_FILES, 0, 1)), IsTrue());
}

//! 置換(-GREPR)は、:HWND: では受け付けない(Grep 置換ダイアログと同じ)。検索せず、文書と同じ名前のファイルも書き換えない
TEST_F(GrepHwndTargetTest, ReplaceIsRejected)
{
	folder.AddFile(L"doc.txt", "HIT\r\n");
	FakeEditWindow window(DocPath(), { L"HIT a\r\n", L"HIT b\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const auto replace = LR"(-GREPR="REP")";
	EXPECT_THAT(Grep(L"HIT", window.Target(), L"X", replace), Eq(0u));
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, LS(STR_DLGGREP_THISDOC_ERROR)), IsTrue());
	EXPECT_THAT(Contains(text, L"HIT a"), IsFalse());
	const std::wstring replaceCount = LS(STR_GREP_REPLACE_COUNT);	// "%d 個を置換しました。\r\n"
	EXPECT_THAT(Contains(text, replaceCount.substr(replaceCount.find(L"%d") + 2)), IsFalse());
	EXPECT_THAT(folder.ReadFile(L"doc.txt"), StrEq("HIT\r\n"));
	EXPECT_THAT(folder.Exists(L"doc.txt.skrold"), IsFalse());
}

//! 編集中のテキストの検索では、フォルダーの指定が無くてよい
TEST_F(GrepHwndTargetTest, FolderIsNotRequired)
{
	FakeEditWindow window(DocPath(), { L"HIT a\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="{}" -GOPT=X)", window.Target());
	EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(1u));
}

//! :HWND: の後ろが 16 進でなければ、0 件で結果にエラーを出す
TEST_F(GrepHwndTargetTest, NonHexHandle)
{
	EXPECT_THAT(Grep(L"HIT", L":HWND:zz", L"X"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), L"HWND handle error."), IsTrue());
}

//! サクラエディタの編集ウィンドウでないウィンドウ(デスクトップ)は受け付けない
TEST_F(GrepHwndTargetTest, NotEditWindow)
{
	const auto target = std::format(L":HWND:{:x}", reinterpret_cast<std::uintptr_t>(::GetDesktopWindow()));
	EXPECT_THAT(Grep(L"HIT", target, L"X"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), L"HWND handle error."), IsTrue());
}

//! 閉じたウィンドウのハンドルは受け付けない
TEST_F(GrepHwndTargetTest, ClosedWindow)
{
	FakeEditWindow window(DocPath(), { L"HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	const auto target = window.Target();
	window.Destroy();

	EXPECT_THAT(Grep(L"HIT", target, L"X"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), L"HWND handle error."), IsTrue());
}

// ---------------------------------------------------------------------------
// ほかのウィンドウで開いているファイルの置換
// ---------------------------------------------------------------------------

//! 未保存の変更があるファイルは置換せず、結果に理由を出す。ほかのファイルは置換する(O の有無によらない)
TEST_F(GrepReplaceDetailTest, ModifiedInOtherWindowIsNotReplaced)
{
	folder.AddFile(L"a.txt", "HIT HIT\r\n");
	FakeEditWindow window(LongPath(folder.Path() / L"a.txt"), { L"HIT HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.SetModified();
	window.AddToEditNodes(1);
	for (const auto opt : { L"X", L"XO" }) {
		SCOPED_TRACE(opt);
		ResetDocument();
		folder.AddFile(L"b.txt", "HIT\r\n");
		EXPECT_THAT(Grep(L"HIT", L"*.txt", opt, LR"(-GREPR="REP")"), Eq(1u));	// 飛ばしたファイルは数えない
		EXPECT_THAT(Contains(GetDocumentText(), std::wstring(LS(STR_GREP_REP_ERR_MODIFIED)) + L"["), IsTrue());
		EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT HIT\r\n"));
		EXPECT_THAT(folder.Exists(L"a.txt.skrnew"), IsFalse());
		EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
		EXPECT_THAT(folder.ReadFile(L"b.txt"), Eq("REP\r\n"));
	}
}

//! 開いていても、未保存の変更が無いファイルは置換する
TEST_F(GrepReplaceDetailTest, OpenedWithoutChangesIsReplaced)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	FakeEditWindow window(LongPath(folder.Path() / L"a.txt"), { L"HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.AddToEditNodes(1);
	EXPECT_THAT(Grep(L"HIT", L"a.txt", L"X", LR"(-GREPR="REP")"), Eq(1u));
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_REP_ERR_MODIFIED)), IsFalse());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP\r\n"));
}

/*!
	未保存の変更があるかは、置換するファイルを開いているウィンドウにだけ聞く

	関係の無いファイルの置換で聞くと、応答しないウィンドウの待ち時間が、置換するファイルの数だけ重なる。
	文書の情報(MYWM_GETFILEINFO)は、答えを共有のワークバッファーに書くので、使わない。
 */
TEST_F(GrepReplaceDetailTest, AsksOnlyWindowWithSameFile)
{
	for (const auto name : { L"a.txt", L"b.txt", L"c.txt" }) {
		folder.AddFile(name, "HIT\r\n");
	}
	FakeEditWindow window(LongPath(folder.Path() / L"b.txt"), { L"HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.AddToEditNodes(1);
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"X", LR"(-GREPR="REP")"), Eq(3u));
	EXPECT_THAT(window.IsModifiedCount(), Eq(1));
	EXPECT_THAT(window.FileInfoCount(), Eq(0));
}

/*!
	置き換えの直前に元のファイルが無くなったら、置き換えの失敗として結果に出し、置換後の内容の .skrnew を残す(O の有無によらない)

	未保存の変更があるかを聞かれたときに、ほかのアプリの代わりに消す(書き出した後で、置き換える前になる)。
 */
TEST_F(GrepReplaceDetailTest, OriginalRemovedJustBeforeReplace)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	const auto path = folder.Path() / L"a.txt";
	FakeEditWindow window(LongPath(path), { L"HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.AddToEditNodes(1);
	window.SetOnIsModified([&path] {
		std::error_code ec;	// ウィンドウプロシージャーの中なので、例外を投げさせない
		std::filesystem::remove(path, ec);
	});
	for (const auto opt : { L"X", L"XO" }) {
		SCOPED_TRACE(opt);
		ResetDocument();
		folder.AddFile(L"a.txt", "HIT\r\n");
		EXPECT_THAT(Grep(L"HIT", L"a.txt", opt, LR"(-GREPR="REP")"), Eq(0u));
		EXPECT_THAT(Contains(GetDocumentText(), std::wstring(LS(STR_GREP_REP_ERR_REPLACE)) + L"["), IsTrue());
		EXPECT_THAT(folder.Exists(L"a.txt"), IsFalse());
		EXPECT_THAT(folder.ReadFile(L"a.txt.skrnew"), Eq("REP\r\n"));
		EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
		std::filesystem::remove(folder.Path() / L"a.txt.skrnew");	// 残っていると、次の置換が始まらない
	}
}

//! 置き換えの直前に書き出した .skrnew が無くなったら、置き換えの失敗として結果に出し、元のファイルは変わらない(O の有無によらない)
TEST_F(GrepReplaceDetailTest, NewFileRemovedJustBeforeReplace)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	const auto newPath = folder.Path() / L"a.txt.skrnew";
	FakeEditWindow window(LongPath(folder.Path() / L"a.txt"), { L"HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));
	window.AddToEditNodes(1);
	bool removed = false;
	window.SetOnIsModified([&newPath, &removed] {
		std::error_code ec;	// ウィンドウプロシージャーの中なので、例外を投げさせない
		removed = std::filesystem::remove(newPath, ec);
	});
	for (const auto opt : { L"X", L"XO" }) {
		SCOPED_TRACE(opt);
		ResetDocument();
		removed = false;
		EXPECT_THAT(Grep(L"HIT", L"a.txt", opt, LR"(-GREPR="REP")"), Eq(0u));
		EXPECT_THAT(removed, IsTrue());	// 前提
		EXPECT_THAT(Contains(GetDocumentText(), std::wstring(LS(STR_GREP_REP_ERR_REPLACE)) + L"["), IsTrue());
		EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT\r\n"));
		EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
	}
}

// ---------------------------------------------------------------------------
// 中断と進み具合の表示
// ---------------------------------------------------------------------------

/*!
	@brief テスト用の中断の確認と進み具合の表示

	間引かない(IsCheckTime()・IsFileNameTime() はいつも true)。checkTime に false を渡すと、確かめる時機を来させない。
	IsCancelRequested() が cancelAt 回目に呼ばれたときから中断する(0 なら中断しない)。
*/
class FakeGrepProgress : public IGrepProgress {
public:
	explicit FakeGrepProgress(int cancelAt = 0, bool checkTime = true)
		: m_cancelAt(cancelAt)
		, m_checkTime(checkTime)
	{
	}

	bool IsCheckTime() override
	{
		return m_checkTime;
	}

	bool IsFileNameTime() override
	{
		return true;
	}

	bool IsCancelRequested() override
	{
		++checkCount;
		return 0 < m_cancelAt && m_cancelAt <= checkCount;
	}

	void ApplyRealTimeView() override
	{
		++applyCount;
	}

	void SetHitCount(int nHitCount) override
	{
		hitCounts.push_back(nHitCount);
	}

	void SetFileName(std::wstring_view fileName) override
	{
		fileNames.emplace_back(fileName);
	}

	void SetFolder(std::wstring_view folder) override
	{
		folders.emplace_back(folder);
	}

	int checkCount = 0;						//!< IsCancelRequested() が呼ばれた回数
	int applyCount = 0;						//!< ApplyRealTimeView() が呼ばれた回数
	std::vector<int> hitCounts;				//!< 表示したヒット数
	std::vector<std::wstring> fileNames;	//!< 表示したファイル名
	std::vector<std::wstring> folders;		//!< 表示したフォルダー

private:
	const int m_cancelAt;
	const bool m_checkTime;
};

/*!
	@brief 中断と進み具合の表示のテスト

	DoGrep() に FakeGrepProgress を渡し、「Grep実行中」のダイアログの代わりに使う。
	確かめる時機なら、中断の確認(IsCancelRequested())は、ファイルごとに 2 回(検索する前・ファイルを開いた後。検索キーが空なら検索する前の 1 回だけ)、
	Grep はファイルの 32 行ごと、Grep 置換は 1 行ごと、サブフォルダーに入る前に 1 回呼ばれる。
*/
struct GrepProgressTest : public GrepCommandLineTest {
	size_t oldMaxGrepThreads = 0;	//!< 変える前のスレッドの数の上限

	//! FakeGrepProgress が呼ばれる順を確かめるので、直列にする
	void SetUp() override
	{
		GrepCommandLineTest::SetUp();
		oldMaxGrepThreads = std::exchange(CEditApp::getInstance()->m_pcGrepAgent->m_nMaxGrepThreads, 1);
	}

	//! スレッドの数の上限を戻す
	void TearDown() override
	{
		CEditApp::getInstance()->m_pcGrepAgent->m_nMaxGrepThreads = oldMaxGrepThreads;
		GrepCommandLineTest::TearDown();
	}
	//! 引数を解析し、progress を渡して Grep を実行する
	DWORD GrepWith(FakeGrepProgress& progress, std::wstring_view key, std::wstring_view file, std::wstring_view opt, std::wstring_view extra = L"") const
	{
		return CEditApp::getInstance()->m_pcGrepAgent->DoGrep(&pcEditWnd->GetActiveView(), ParseGrepCommandLine(Args(key, file, opt, extra)), &progress);
	}

	//! 1 行に HIT が 1 つの行を lineCount 行並べたファイルを作る
	void AddLinesFile(const std::filesystem::path& relPath, int lineCount) const
	{
		std::string data;
		for (int i = 0; i < lineCount; ++i) {
			data += "HIT\r\n";
		}
		folder.AddFile(relPath, data);
	}
};

//! 中断の確認のたびに、結果の画面で左ボタンが押されたことにする(中断はしない)
class MouseSelectProgress : public FakeGrepProgress {
public:
	explicit MouseSelectProgress(CViewSelect& selectionInfo)
		: m_selectionInfo(selectionInfo)
	{
	}

	bool IsCancelRequested() override
	{
		m_selectionInfo.SelectBeginNazo();
		return FakeGrepProgress::IsCancelRequested();
	}

private:
	CViewSelect& m_selectionInfo;
};

//! 結果の画面で左ボタンが押されていても、選択をやめて結果を最後まで足す
TEST_F(GrepProgressTest, MouseSelectingKeepsResults)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"b.txt", "HIT\r\n");
	auto& selectionInfo = pcEditWnd->GetActiveView().GetSelectionInfo();
	MouseSelectProgress progress(selectionInfo);
	EXPECT_THAT(GrepWith(progress, L"HIT", L"*.txt", L"X"), Eq(2u));
	EXPECT_THAT(progress.checkCount, ::testing::Gt(0));	// 前提
	EXPECT_THAT(selectionInfo.IsMouseSelecting(), IsFalse());
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, L"a.txt"), IsTrue());
	EXPECT_THAT(Contains(text, L"b.txt"), IsTrue());
	EXPECT_THAT(Contains(text, MatchCountText(2)), IsTrue());
}

//! 最初のファイルの前に中断すると、どのファイルも探さず「中断しました」を出す
TEST_F(GrepProgressTest, CancelBeforeFirstFile)
{
	AddBasicFiles();
	FakeGrepProgress progress(1);
	EXPECT_THAT(GrepWith(progress, L"HIT", L"*.txt", L"X"), Eq(0u));
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, LS(STR_GREP_SUSPENDED)), IsTrue());
	EXPECT_THAT(Contains(text, L"a.txt"), IsFalse());
}

//! 2 つ目のファイルの前に中断すると、1 つ目のファイルの結果だけが残る
TEST_F(GrepProgressTest, CancelBetweenFiles)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"b.txt", "HIT\r\n");
	FakeGrepProgress progress(3);
	EXPECT_THAT(GrepWith(progress, L"HIT", L"*.txt", L"X"), Eq(1u));
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, LS(STR_GREP_SUSPENDED)), IsTrue());
	EXPECT_THAT(Contains(text, L"a.txt"), IsTrue());
	EXPECT_THAT(Contains(text, L"b.txt"), IsFalse());
	EXPECT_THAT(progress.checkCount, Eq(3));
}

//! ファイルの途中(32 行目)で中断すると、その前の 31 行の結果が残る
TEST_F(GrepProgressTest, CancelInsideFile)
{
	AddLinesFile(L"many.txt", 64);
	FakeGrepProgress progress(3);
	EXPECT_THAT(GrepWith(progress, L"HIT", L"many.txt", L"X"), Eq(31u));
	EXPECT_THAT(Contains(GetDocumentText(), FileCountText(STR_GREP_MATCH_FILES, 1, 1)), IsTrue());
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_SUSPENDED)), IsTrue());
}

/*!
	編集中のテキスト(:HWND:)の Grep を途中(32 行目)で中断すると、その前の 31 行の数を返し、件数の行にも出す

	:HWND: は DoGrepFiles() を通らないので、中断の確認の 1 回目はファイルを開いた後、2 回目は 32 行目になる。
*/
TEST_F(GrepProgressTest, CancelHwndTargetReturnsFoundCount)
{
	const std::vector<std::wstring> lines(64, L"HIT\r\n");
	FakeEditWindow window((folder.Path() / L"doc.txt").native(), lines);
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	FakeGrepProgress progress(2);
	EXPECT_THAT(GrepWith(progress, L"HIT", window.Target(), L"X"), Eq(31u));
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, LS(STR_GREP_SUSPENDED)), IsTrue());
	EXPECT_THAT(Contains(text, MatchCountText(31)), IsTrue());
	EXPECT_THAT(Contains(text, FileCountText(STR_GREP_MATCH_FILES, 1, 1)), IsTrue());
	EXPECT_THAT(progress.checkCount, Eq(2));
}

//! サブフォルダーに入る前に中断すると、サブフォルダーは探さない
TEST_F(GrepProgressTest, CancelBeforeSubFolder)
{
	AddBasicFiles();
	FakeGrepProgress progress(5);
	EXPECT_THAT(GrepWith(progress, L"HIT", L"*.txt", L"XS"), Eq(3u));
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, LS(STR_GREP_SUSPENDED)), IsTrue());
	EXPECT_THAT(Contains(text, L"d.txt"), IsFalse());
}

//! Grep 置換をファイルの途中(2 行目)で中断すると、ファイルは書き換えず、一時ファイルも残さない
TEST_F(GrepProgressTest, CancelReplaceKeepsFile)
{
	folder.AddFile(L"r.txt", "HIT\r\nHIT\r\n");
	FakeGrepProgress progress(4);
	GrepWith(progress, L"HIT", L"r.txt", L"X", LR"(-GREPR="REP")");	// 置換した数は CancelReplaceIsNotCounted で確かめる
	EXPECT_THAT(folder.ReadFile(L"r.txt"), StrEq("HIT\r\nHIT\r\n"));
	EXPECT_THAT(folder.Exists(L"r.txt.skrnew"), IsFalse());
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_SUSPENDED)), IsTrue());
}

/*!
	@brief 置換の書き出しが始まった後に、1 回だけ action を呼ぶ

	Grep 置換は 1 行ごとに、それまでに置換した数を SetHitCount() で表示する。
	1 行目に一致があれば、2 行目を読んだときには .skrnew ができているので、書き出しの途中の失敗を起こすのに使う。
*/
class ReplaceStartedProgress : public FakeGrepProgress {
public:
	explicit ReplaceStartedProgress(std::function<void()> action)
		: m_action(std::move(action))
	{
	}

	void SetHitCount(int nHitCount) override
	{
		FakeGrepProgress::SetHitCount(nHitCount);
		if (0 < nHitCount && m_action) {
			std::exchange(m_action, nullptr)();
		}
	}

private:
	std::function<void()> m_action;	//!< まだ呼んでいない処理
};

/*!
	置換: .skrnew への書き込みに失敗すると、結果にメッセージを出し、元のファイルは変わらない

	書き出しが始まった後に、別のハンドルで .skrnew の中身の範囲をロックし、書き込みだけを失敗させる。
	短いファイルは閉じる前の書き出しで、長いファイルは書いている途中で失敗する。
	置換した数には数えず、.skrnew も残さない。
*/
TEST_F(GrepProgressTest, ReplaceWriteError)
{
	for (const size_t length : { size_t{ 0 }, size_t{ 100000 } }) {
		SCOPED_TRACE(length);
		ResetDocument();
		const std::string original = "HIT\r\n" + std::string(length, 'x') + "\r\n";
		folder.AddFile(L"w.txt", original);
		const auto path = folder.Path() / L"w.txt.skrnew";
		HANDLE hLocked = INVALID_HANDLE_VALUE;
		BOOL locked = FALSE;
		ReplaceStartedProgress progress([&path, &hLocked, &locked] {
			hLocked = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			OVERLAPPED overlapped{};
			locked = ::LockFileEx(hLocked, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD, 0, &overlapped);
		});
		const DWORD hitCount = GrepWith(progress, L"HIT", L"w.txt", L"X", LR"(-GREPR="REP")");
		if (hLocked != INVALID_HANDLE_VALUE) {
			::CloseHandle(hLocked);	// ロックも外れる
		}

		EXPECT_THAT(locked, Ne(FALSE));	// 前提
		EXPECT_THAT(hitCount, Eq(0u));
		EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_ERR_FILEWRITE)), IsTrue());
		EXPECT_THAT(folder.ReadFile(L"w.txt") == original, IsTrue());	// 失敗したときに長い内容を出さないよう、比べた結果だけを見る
		EXPECT_THAT(folder.Exists(L"w.txt.skrnew"), IsFalse());
	}
}

/*!
	置換: 書き出した .skrnew で元のファイルを置き換えられないと、結果にメッセージを出し、元のファイルは変わらない(O の有無によらない)

	書き出しが始まった後に、.skrnew を、読み書きは共有し、削除(名前の変更)は共有せずに開く。
	開かれている間は消すこともできないので、.skrnew は残る。
*/
TEST_F(GrepProgressTest, ReplaceNewFileLocked)
{
	for (const auto opt : { L"X", L"XO" }) {
		SCOPED_TRACE(opt);
		ResetDocument();
		folder.AddFile(L"a.txt", "HIT\r\nnone\r\n");
		const auto path = folder.Path() / L"a.txt.skrnew";
		HANDLE hLocked = INVALID_HANDLE_VALUE;
		ReplaceStartedProgress progress([&path, &hLocked] {
			hLocked = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		});
		EXPECT_THAT(GrepWith(progress, L"HIT", L"a.txt", opt, LR"(-GREPR="REP")"), Eq(0u));
		EXPECT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));	// 前提
		if (hLocked != INVALID_HANDLE_VALUE) {
			::CloseHandle(hLocked);
		}

		const auto text = GetDocumentText();
		EXPECT_THAT(Contains(text, ResourcePrefix(STR_GREP_REP_ERR_REPLACE)), IsTrue());
		EXPECT_THAT(Contains(text, L"\\a.txt]"), IsTrue());	// 置き換えられなかったのは元のファイル
		EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT\r\nnone\r\n"));
		EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
		EXPECT_THAT(folder.ReadFile(L"a.txt.skrnew"), Eq("REP\r\nnone\r\n"));
		std::filesystem::remove(path);	// 残っていると、次の置換が始まらない
	}
}

/*!
	置換: 置き換えの途中で元の名前のファイルが無くなったときは、置換後の内容の .skrnew を残す

	API のエラーの 2 つ(O 無し: 元のファイルが消えた、O あり: 元のファイルがバックアップの名前になった)を、モックで起こす。
*/
TEST_F(GrepProgressTest, ReplaceKeepsNewFileWhenOriginalIsGone)
{
	for (const auto opt : { L"X", L"XO" }) {
		SCOPED_TRACE(opt);
		ResetDocument();
		folder.AddFile(L"a.txt", "HIT\r\nnone\r\n");
		// 書き出しが始まった後に差し替える(ライブラリの読み込みなどには本物を使わせる)
		ReplaceStartedProgress progress([] {
			Kernel32::setInstance<MockKernel32>();
			auto& kernel32 = static_cast<MockKernel32&>(*Kernel32::getInstance());
			EXPECT_CALL(kernel32, GetModuleFileNameW(_, _, _)).WillRepeatedly(::testing::DoDefault());
			EXPECT_CALL(kernel32, FindResourceG(_, _, _)).WillRepeatedly(::testing::DoDefault());
			EXPECT_CALL(kernel32, LoadResource(_, _)).WillRepeatedly(::testing::DoDefault());
			EXPECT_CALL(kernel32, SizeofResource(_, _)).WillRepeatedly(::testing::DoDefault());
			EXPECT_CALL(kernel32, LockResource(_)).WillRepeatedly(::testing::DoDefault());
			EXPECT_CALL(kernel32, ReplaceFileW(_, _, _, _, _, _))
				.WillOnce([](LPCWSTR lpReplaced, LPCWSTR, LPCWSTR lpBackup, DWORD, LPVOID, LPVOID) -> BOOL {
					if (lpBackup) {
						::MoveFileExW(lpReplaced, lpBackup, MOVEFILE_REPLACE_EXISTING);
						::SetLastError(ERROR_UNABLE_TO_MOVE_REPLACEMENT_2);
					} else {
						::DeleteFileW(lpReplaced);
						::SetLastError(ERROR_UNABLE_TO_MOVE_REPLACEMENT);
					}
					return FALSE;
				});
		});
		const DWORD hitCount = GrepWith(progress, L"HIT", L"a.txt", opt, LR"(-GREPR="REP")");
		Kernel32::resetInstance();

		EXPECT_THAT(hitCount, Eq(0u));
		EXPECT_THAT(Contains(GetDocumentText(), ResourcePrefix(STR_GREP_REP_ERR_REPLACE)), IsTrue());
		EXPECT_THAT(folder.Exists(L"a.txt"), IsFalse());
		EXPECT_THAT(folder.ReadFile(L"a.txt.skrnew"), Eq("REP\r\nnone\r\n"));
		EXPECT_THAT(folder.Exists(L"a.txt.skrold"), Eq(std::wstring_view(opt) == L"XO"));
		std::filesystem::remove(folder.Path() / L"a.txt.skrnew");	// 残っていると、次の置換が始まらない
	}
}

/*!
	Grep 置換をファイルの途中で中断したファイルは、書き換えないので、置換した数に数えない

	置換に失敗したファイルを数えない(FailedReplaceIsNotCounted)のと同じ考え方。
*/
TEST_F(GrepProgressTest, CancelReplaceIsNotCounted)
{
	folder.AddFile(L"r.txt", "HIT\r\nHIT\r\n");
	FakeGrepProgress progress(4);
	EXPECT_THAT(GrepWith(progress, L"HIT", L"r.txt", L"X", LR"(-GREPR="REP")"), Eq(0u));
	EXPECT_THAT(Contains(GetDocumentText(), FileCountText(STR_GREP_REPLACE_FILES, 0, 1)), IsTrue());
}

//! ファイル名だけを返す(検索キーが空)ときは、ファイルごとにヒット数を表示する。最後はファイル名を消す
TEST_F(GrepProgressTest, ShowsHitCountOfFileList)
{
	AddBasicFiles();
	FakeGrepProgress progress;
	EXPECT_THAT(GrepWith(progress, L"", L"*.txt", L"X"), Eq(2u));
	EXPECT_THAT(progress.hitCounts, ::testing::ElementsAre(1, 2));
	ASSERT_THAT(progress.fileNames, ::testing::SizeIs(3));
	EXPECT_THAT(progress.fileNames.back(), StrEq(L" "));
}

//! ファイルの途中では、32 行ごとにリアルタイム表示を反映し、ファイル名・ヒット数・フォルダーを表示する
TEST_F(GrepProgressTest, ShowsProgressInsideFile)
{
	AddLinesFile(L"many.txt", 64);
	FakeGrepProgress progress;
	EXPECT_THAT(GrepWith(progress, L"HIT", L"many.txt", L"X"), Eq(64u));
	EXPECT_THAT(progress.checkCount, Eq(4));
	EXPECT_THAT(progress.applyCount, Eq(3));
	EXPECT_THAT(progress.hitCounts, ::testing::ElementsAre(31, 63));
	EXPECT_THAT(progress.fileNames, ::testing::ElementsAre(StrEq(L"many.txt"), StrEq(L"many.txt"), StrEq(L"many.txt"), StrEq(L" ")));
	EXPECT_THAT(progress.folders, ::testing::SizeIs(2));
}

//! Grep 置換でも、ファイルの途中では、ファイル名・ヒット数・フォルダーを表示する(Grep 置換は 1 行ごと。ヒット数はその行を置換する前の数)
TEST_F(GrepProgressTest, ShowsProgressInsideReplace)
{
	AddLinesFile(L"r.txt", 3);
	FakeGrepProgress progress;
	EXPECT_THAT(GrepWith(progress, L"HIT", L"r.txt", L"X", LR"(-GREPR="REP")"), Eq(3u));
	EXPECT_THAT(progress.hitCounts, ::testing::ElementsAre(0, 1, 2));
	EXPECT_THAT(progress.fileNames, ::testing::ElementsAre(StrEq(L"r.txt"), StrEq(L"r.txt"), StrEq(L"r.txt"), StrEq(L"r.txt"), StrEq(L" ")));
	EXPECT_THAT(progress.folders, ::testing::SizeIs(3));
	EXPECT_THAT(folder.ReadFile(L"r.txt"), StrEq("REP\r\nREP\r\nREP\r\n"));
}

//! 5MB を超えるファイルでは、読んだ割合をファイル名に付けて表示する(Grep・Grep 置換とも)
TEST_F(GrepProgressTest, ShowsReadPercentOfLargeFile)
{
	const std::string line = std::string(94, 'x') + " HIT\r\n";	// 100 バイト
	constexpr size_t lineCount = 60000;							// 6MB
	std::string data;
	data.reserve(line.size() * lineCount);
	for (size_t i = 0; i < lineCount; ++i) {
		data += line;
	}
	folder.AddFile(L"large.txt", data);

	FakeGrepProgress grep;
	EXPECT_THAT(GrepWith(grep, L"HIT", L"large.txt", L"XN"), Eq(0u));
	EXPECT_THAT(grep.fileNames, ::testing::Contains(StartsWith(L"large.txt (")));

	FakeGrepProgress replace;
	EXPECT_THAT(GrepWith(replace, L"NOHIT", L"large.txt", L"X", LR"(-GREPR="REP")"), Eq(0u));
	EXPECT_THAT(replace.fileNames, ::testing::Contains(StartsWith(L"large.txt (")));
}

//! 確かめる時機でなければ、中断の確認もリアルタイム表示の反映も進み具合の表示もしない(Grep 置換のファイルを開いた後だけは時機を見ずに確かめる)
TEST_F(GrepProgressTest, SkipsCheckUntilCheckTime)
{
	AddLinesFile(L"many.txt", 64);

	FakeGrepProgress grep(1, false);
	EXPECT_THAT(GrepWith(grep, L"HIT", L"many.txt", L"X"), Eq(64u));
	EXPECT_THAT(grep.checkCount, Eq(0));
	EXPECT_THAT(grep.applyCount, Eq(0));
	EXPECT_THAT(grep.hitCounts, ::testing::IsEmpty());

	FakeGrepProgress replace(1, false);
	EXPECT_THAT(GrepWith(replace, L"HIT", L"many.txt", L"X", LR"(-GREPR="REP")"), Eq(0u));
	EXPECT_THAT(replace.checkCount, Eq(1));
	EXPECT_THAT(Contains(GetDocumentText(), LS(STR_GREP_SUSPENDED)), IsTrue());
}

//! サブフォルダーから戻ると、元のフォルダーを表示する
TEST_F(GrepProgressTest, ShowsFolderAfterSubFolder)
{
	AddBasicFiles();
	FakeGrepProgress progress;
	EXPECT_THAT(GrepWith(progress, L"HIT", L"*.txt", L"XS"), Eq(4u));
	EXPECT_THAT(progress.folders, ::testing::ElementsAre(::testing::EndsWith(L"GrepProgressTest.ShowsFolderAfterSubFolder")));
}

// ---------------------------------------------------------------------------
// 結果の出力先
// ---------------------------------------------------------------------------

/*!
	@brief テスト用の結果の出力先

	足された文字列を、足された順にためる。
	IsDrawing() は drawing を返す(既定はリアルタイム表示でない)。
	appendDelay を指定すると、足すたびにその時間だけ待つ(結果を出力する間隔を必ず過ぎるようにする)。
*/
class FakeGrepOutput : public IGrepOutputTarget {
public:
	void Append(const CNativeW& cmem) override
	{
		if (onAppend) {
			onAppend(chunks.size());
		}
		chunks.emplace_back(cmem.GetStringPtr(), cmem.GetStringLength());
		std::this_thread::sleep_for(appendDelay);
	}

	bool IsDrawing() const override
	{
		return drawing;
	}

	bool IsFailed() const override
	{
		return 0 < failAt && failAt <= chunks.size();
	}

	//! 足された文字列をつないだもの
	std::wstring Text() const
	{
		std::wstring text;
		for (const auto& chunk : chunks) {
			text += chunk;
		}
		return text;
	}

	/*!
		text を含む最初の文字列が、何回目に足されたものかを返す

		@param[in] text 探す文字列
		@return 0 から数えた番号。どれにも含まれなければ chunks.size()
	*/
	size_t ChunkOf(std::wstring_view text) const
	{
		const auto it = std::ranges::find_if(chunks, [text](const std::wstring& chunk) { return chunk.find(text) != std::wstring::npos; });
		return size_t(it - chunks.cbegin());
	}

	std::vector<std::wstring> chunks;	//!< 足された文字列
	bool drawing = false;				//!< IsDrawing() が返す値
	size_t failAt = 0;					//!< この数だけ足した後は、書けなくなったことにする(0 なら書ける)
	std::chrono::milliseconds appendDelay{ 0 };	//!< 足すたびに待つ時間
	std::function<void(size_t)> onAppend;	//!< 足す前に呼ぶ(引数は、それまでに足した数)。例外を投げると、足さずに DoGrep() から抜ける
};

/*!
	@brief 結果の出力先のテスト

	DoGrep() に FakeGrepOutput を渡し、結果の文書の代わりに使う。
*/
struct GrepOutputTargetTest : public GrepCommandLineTest {
	//! output を渡して Grep を実行する(progress の指定が無ければダイアログを出す)
	DWORD GrepTo(FakeGrepOutput& output, const GrepInfo& gi, const std::optional<IGrepProgress*>& progress = std::nullopt) const
	{
		return CEditApp::getInstance()->m_pcGrepAgent->DoGrep(&pcEditWnd->GetActiveView(), gi, progress, &output);
	}
};

//! 見出し・結果・件数は、すべて出力先に足され、結果の文書には足されない
TEST_F(GrepOutputTargetTest, AppendsAllToTarget)
{
	AddBasicFiles();
	FakeGrepOutput output;
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS"))), Eq(4u));
	EXPECT_THAT(GetDocumentText(), ::testing::IsEmpty());
	const auto text = output.Text();
	EXPECT_THAT(Contains(text, LS(STR_GREP_SEARCH_CONDITION)), IsTrue());
	EXPECT_THAT(Contains(text, L"d.txt"), IsTrue());
	EXPECT_THAT(Contains(text, MatchCountText(4)), IsTrue());
}

//! 出力先に足される文字列は、結果の文書に足される文字列と同じ
TEST_F(GrepOutputTargetTest, SameTextAsDocument)
{
	AddBasicFiles();
	FakeGrepOutput output;
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XSP"))), Eq(3u));
	EXPECT_THAT(Grep(L"HIT", L"*.txt", L"XSP"), Eq(3u));
	EXPECT_THAT(RemoveTimerLine(output.Text()), StrEq(RemoveTimerLine(GetDocumentText())));
}

//! 処理時間は、Grep を始めてから件数の行を足す前までの時間(出力先が、見出しと結果を足すたびに 100ms ずつ待つ)
TEST_F(GrepOutputTargetTest, ShowsElapsedTime)
{
	AddBasicFiles();
	FakeGrepOutput output;
	output.appendDelay = std::chrono::milliseconds(100);
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"X"))), Eq(3u));
	const auto prefix = ResourcePrefix(STR_GREP_TIMER);
	const auto timerLine = LineContaining(output.Text(), prefix);
	ASSERT_THAT(timerLine, StartsWith(prefix));
	EXPECT_THAT(std::stoi(timerLine.substr(prefix.length())), Ge(100));
}

/*!
	リアルタイム表示で、検索したファイルの合計が 10000KB を超えたら、ヒット数によらず早めに出力する。
	出力した後は、ヒット数の基準をその時点の数に戻す(続くファイルは、ヒットが 10 件増えるまで出力しない)。

	ファイルは名前の順に検索する: a1(ヒット 1) → b2(大きく、開けない) → c3(ヒット 1) → d4(ヒット 1)。
	b2 は大きさだけを 10000KB より大きくし、開けないようにしておく(中身を読ませず、時間をかけない)。
	結果を出力する間隔(50ms)を必ず過ぎるよう、出力先は足すたびに 100ms 待つ。
*/
TEST_F(GrepOutputTargetTest, FlushesEarlyAfterLargeFile)
{
	folder.AddFile(L"a1.txt", "HIT\r\n");
	folder.AddFile(L"b2.txt", "HIT\r\n");
	folder.AddFile(L"c3.txt", "HIT\r\n");
	folder.AddFile(L"d4.txt", "HIT\r\n");
	const auto path = folder.Path() / L"b2.txt";
	std::filesystem::resize_file(path, 10001 * 1024);
	const HANDLE hLocked = ::CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hLocked, Ne(INVALID_HANDLE_VALUE));

	const auto gi = ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"X"));
	FakeGrepOutput notDrawing;
	notDrawing.appendDelay = std::chrono::milliseconds(100);
	EXPECT_THAT(GrepTo(notDrawing, gi), Eq(3u));
	FakeGrepOutput drawing;
	drawing.drawing = true;
	drawing.appendDelay = std::chrono::milliseconds(100);
	EXPECT_THAT(GrepTo(drawing, gi), Eq(3u));
	::CloseHandle(hLocked);

	const auto openError = ResourcePrefix(STR_GREP_ERR_FILEOPEN);
	ASSERT_THAT(drawing.ChunkOf(openError), Lt(drawing.chunks.size()));
	// リアルタイム表示でなければ、b2 の後もヒットが 10 件増えるまで出力しない
	EXPECT_THAT(notDrawing.ChunkOf(openError), Eq(notDrawing.ChunkOf(L"c3.txt")));
	// リアルタイム表示なら、b2 の後で早めに出力する
	EXPECT_THAT(drawing.ChunkOf(openError), Lt(drawing.ChunkOf(L"c3.txt")));
	// 出力した後はヒット数の基準を戻すので、c3 と d4 はまとめて出力する
	EXPECT_THAT(drawing.ChunkOf(L"c3.txt"), Eq(drawing.ChunkOf(L"d4.txt")));
	// 出力される文字列は同じ
	EXPECT_THAT(RemoveTimerLine(drawing.Text()), StrEq(RemoveTimerLine(notDrawing.Text())));
}

//! 中断したときの「中断しました」も出力先に足される
TEST_F(GrepOutputTargetTest, SuspendedMessageToTarget)
{
	AddBasicFiles();
	FakeGrepOutput output;
	FakeGrepProgress progress(1);
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"X")), &progress), Eq(0u));
	EXPECT_THAT(Contains(output.Text(), LS(STR_GREP_SUSPENDED)), IsTrue());
	EXPECT_THAT(GetDocumentText(), ::testing::IsEmpty());
}

//! 出力先に書けなくなったら、残りのファイルを検索しない(直列・並列とも)
TEST_F(GrepOutputTargetTest, StopsWhenTargetFails)
{
	AddBasicFiles();
	auto& maxThreads = CEditApp::getInstance()->m_pcGrepAgent->m_nMaxGrepThreads;
	const auto savedMaxThreads = maxThreads;
	for (const size_t threads : { size_t{ 1 }, size_t{ 4 } }) {
		maxThreads = threads;
		FakeGrepOutput output;
		output.failAt = 1;	// 見出しを足した後
		FakeGrepProgress progress;
		EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS")), &progress), Eq(0u)) << threads;
		EXPECT_THAT(Contains(output.Text(), L"a.txt"), IsFalse()) << threads;
	}
	maxThreads = savedMaxThreads;
}

//! 編集中のテキストの検索(:HWND:)でも、見出しを書けなかったら検索しない
TEST_F(GrepOutputTargetTest, StopsHwndTargetWhenTargetFails)
{
	FakeEditWindow window((folder.Path() / L"doc.txt").native(), { L"HIT\r\n" });
	ASSERT_THAT(window.GetHwnd(), Ne(nullptr));

	FakeGrepOutput output;
	output.failAt = 1;	// 見出しを足した後
	FakeGrepProgress progress;
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", window.Target(), L"X")), &progress), Eq(0u));
	EXPECT_THAT(Contains(output.Text(), L"(1,1)"), IsFalse());
}

//! Grep 置換でも、出力先に書けなくなったら、残りのファイルを置換しない(何を置換したかが残らないため)
TEST_F(GrepOutputTargetTest, StopsReplaceWhenTargetFails)
{
	AddBasicFiles();
	FakeGrepOutput output;
	output.failAt = 1;
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"X", LR"(-GREPR="REP")"))), Eq(0u));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
}

//! 標準出力(U)に書けないときは、検索しない(読み取り専用で開いたハンドルを標準出力にして、書き込みを失敗させる)
TEST_F(GrepOutputTargetTest, StopsWhenStdoutFails)
{
	AddBasicFiles();
	folder.AddFile(L"out.stdout", "");
	const auto path = folder.Path() / L"out.stdout";
	const HANDLE hFile = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_THAT(hFile, Ne(INVALID_HANDLE_VALUE));
	const HANDLE hSaved = ::GetStdHandle(STD_OUTPUT_HANDLE);
	::SetStdHandle(STD_OUTPUT_HANDLE, hFile);
	const DWORD hitCount = Grep(L"HIT", L"*.txt", L"XU");
	::SetStdHandle(STD_OUTPUT_HANDLE, hSaved);
	::CloseHandle(hFile);

	EXPECT_THAT(hitCount, Eq(0u));
}

//! 標準出力(U)で存在しないフォルダーを指定すると、メッセージを出力先に足して止まる
TEST_F(GrepOutputTargetTest, NonexistentFolderMessageToTarget)
{
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT=XU)", (folder.Path() / L"none").native());
	FakeGrepOutput output;
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(args)), Eq(0u));
	EXPECT_THAT(output.Text(), StrEq(std::wstring(LS(STR_DLGGREP5)) + L"\r\n"));
}

/*!
	無効な :HWND: のエラーも出力先に足される
*/
TEST_F(GrepOutputTargetTest, HwndErrorToTarget)
{
	FakeGrepOutput output;
	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L":HWND:0", L"X"))), Eq(0u));
	EXPECT_THAT(Contains(output.Text(), L"HWND handle error."), IsTrue());
	EXPECT_THAT(GetDocumentText(), ::testing::IsEmpty());
}

/*!
	編集中のテキストの検索(:HWND:)で、対象が自分のウィンドウなら、自分の文書の今の行数を上限にする(#1936)

	結果のウィンドウで「編集中のテキストから検索」をすると、対象と出力先が同じ文書になる。
	DoGrep() は見出しを足す前にこの行数を取り、足した見出し・結果を検索しない。
*/
TEST(GrepTargetLineCountTest, SelfWindowReturnsDocLineCount)
{
	CDocLineMgr cDocLineMgr;
	cDocLineMgr.AddNewLine();
	cDocLineMgr.AddNewLine();
	const auto hWndSelf = ::GetDesktopWindow();
	EXPECT_THAT(grep::GetTargetLineCount(hWndSelf, hWndSelf, cDocLineMgr), ::testing::Optional(Eq(2)));
}

//! 対象がほかのウィンドウなら上限を付けない(今の行数まで読む)
TEST(GrepTargetLineCountTest, OtherWindowReturnsEmpty)
{
	CDocLineMgr cDocLineMgr;
	cDocLineMgr.AddNewLine();
	EXPECT_THAT(grep::GetTargetLineCount(::GetDesktopWindow(), nullptr, cDocLineMgr), Eq(std::nullopt));
}

//! ファイルを検索するとき(対象のウィンドウが無い)は、自分のウィンドウが無くても上限を付けない
TEST(GrepTargetLineCountTest, NoTargetReturnsEmpty)
{
	CDocLineMgr cDocLineMgr;
	cDocLineMgr.AddNewLine();
	EXPECT_THAT(grep::GetTargetLineCount(nullptr, nullptr, cDocLineMgr), Eq(std::nullopt));
}

/*!
	出力先が例外を投げて DoGrep() から抜けても、Grep 実行中のフラグ・元に戻すを記録しないフラグ・操作ブロック・表示処理の ON/OFF を戻す

	見出しの次に足すとき(表示処理の ON/OFF を切り替えた後)に投げる。
	リアルタイム表示の設定を、今の表示処理の ON/OFF と逆にして、Grep の間に切り替えさせる
	(テストの編集ウィンドウはウィンドウを作らないので、表示処理は初めから OFF のことがある)。
*/
TEST_F(GrepOutputTargetTest, ExceptionFromTargetRestoresState)
{
	AddBasicFiles();
	auto& view = pcEditWnd->GetActiveView();
	const bool bDrawSwitchBefore = view.GetDrawSwitch();
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto saved = search.m_bGrepRealTimeView;
	search.m_bGrepRealTimeView = bDrawSwitchBefore ? FALSE : TRUE;	// Grep の間は、今と逆の値に切り替えさせる

	FakeGrepOutput output;
	output.onAppend = [](size_t count) {
		if (count == 1) {
			throw std::runtime_error("Append failed");
		}
	};
	EXPECT_THAT(([this, &output] { GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS"))); }),
		ThrowsMessage<std::runtime_error>(Eq("Append failed")));
	search.m_bGrepRealTimeView = saved;	// 後続のテストのために戻す

	EXPECT_THAT(output.chunks.size(), Eq(1u));
	EXPECT_THAT(CEditApp::getInstance()->m_pcGrepAgent->m_bGrepRunning, IsFalse());
	EXPECT_THAT(view.m_bDoing_UndoRedo, IsFalse());
	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());
	EXPECT_THAT(view.GetDrawSwitch(), Eq(bDrawSwitchBefore));
}

//! Grep の途中に打った文字は、結果の文書に入らない(#2884)
TEST_F(GrepOutputTargetTest, TypingDuringGrepIsIgnored)
{
	AddBasicFiles();
	auto& view = pcEditWnd->GetActiveView();
	FakeGrepOutput output;
	output.onAppend = [&view](size_t count) {
		if (count == 0) {
			view.GetCommander().HandleCommand(F_WCHAR, true, L'Z', 0, 0, 0);
		}
	};

	EXPECT_THAT(GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"X"))), Eq(3u));

	EXPECT_THAT(GetDocumentText(), ::testing::IsEmpty());
}

/*!
	X が無いとき、Grep の後に検索したフォルダーへ移れなくても(検索の間に消えた)、例外を投げず、カレントディレクトリを変えない

	見出しを足すとき(検索の前)に、検索するフォルダーを消す。
*/
TEST_F(GrepOutputTargetTest, KeepsCurrentDirectoryWhenFolderRemoved)
{
	folder.AddFolder(L"gone");
	const auto target = folder.Path() / L"gone";
	const auto current = std::filesystem::current_path();

	FakeGrepOutput output;
	output.onAppend = [&target](size_t count) {
		if (count == 0) {
			std::error_code ec;
			std::filesystem::remove(target, ec);
		}
	};
	const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT=S)", target.native());
	DWORD hitCount = 1;
	EXPECT_NO_THROW(hitCount = GrepTo(output, ParseGrepCommandLine(args)));

	EXPECT_THAT(std::filesystem::exists(target), IsFalse());
	EXPECT_THAT(hitCount, Eq(0u));
	EXPECT_THAT(std::filesystem::current_path().native(), StrEq(current.native()));
}

/*!
	@brief 1 つのフォルダーの中のファイルを並列に検索するテスト

	スレッドの数の上限を変えて Grep し、出力先に足された文字列を比べる。
	上限 1 は直列。上限が 2 以上なら、コアの数に関係なく並列になる。
*/
struct GrepParallelTest : public GrepOutputTargetTest {
	/*!
		ファイルを 30 個ずつ、フォルダーとサブフォルダーに作る

		HIT を含む行の数は、ファイルごとに 0〜3 行。
	*/
	void AddManyFiles() const
	{
		for (int i = 0; i < 30; ++i) {
			std::string data;
			for (int j = 0; j < i % 4; ++j) {
				data += "HIT\r\n";
			}
			data += "none\r\n";
			folder.AddFile(std::format(L"f{:02d}.txt", i), data);
			folder.AddFile(std::format(LR"(sub\g{:02d}.txt)", i), data);
		}
	}

	/*!
		HIT の行が 64 行のファイル big.txt(320 バイト)を作る

		AddManyFiles() のファイル(21 バイトまで)より大きい。名前の順で、フォルダーの中で最初に検索する。
	*/
	void AddBigFile() const
	{
		std::string data;
		for (int i = 0; i < 64; ++i) {
			data += "HIT\r\n";
		}
		folder.AddFile(L"big.txt", data);
	}

	/*!
		スレッドの数の上限を maxThreads にして Grep し、出力先に足された文字列を返す

		@param[in]	maxThreads	スレッドの数の上限(1 なら直列)
		@param[in]	key			検索キー
		@param[in]	opt			-GOPT の値
		@param[in]	extra		ほかの引数(-GCODE など)
		@return 出力先に足された文字列(処理時間の行は除く)
	*/
	std::wstring GrepText(size_t maxThreads, std::wstring_view key, std::wstring_view opt, std::wstring_view extra = L"") const
	{
		auto& agent = *CEditApp::getInstance()->m_pcGrepAgent;
		const auto oldMaxThreads = std::exchange(agent.m_nMaxGrepThreads, maxThreads);
		FakeGrepProgress progress;
		FakeGrepOutput output;
		GrepTo(output, ParseGrepCommandLine(Args(key, L"*.txt", opt, extra)), &progress);
		agent.m_nMaxGrepThreads = oldMaxThreads;
		return RemoveTimerLine(output.Text());
	}
};

//! 出力形式・見出し・行の出し方が違っても、並列の結果は直列と同じ
TEST_F(GrepParallelTest, SameAsSerial)
{
	AddManyFiles();
	for (const auto opt : { L"XS", L"XS1BD", L"XS2D", L"XS2B", L"XS3BD", L"XSF", L"XSN", L"XSP", L"XSL", L"XSRL" }) {
		EXPECT_THAT(GrepText(4, L"HIT", opt), StrEq(GrepText(1, L"HIT", opt))) << opt;
	}
}

//! 直列でも並列でも、一致したファイルと対象のファイルの数を数える(30 個のうち 22 個に HIT がある。サブフォルダーも同じ)
TEST_F(GrepParallelTest, CountsFiles)
{
	AddManyFiles();
	for (const size_t threads : { size_t{ 1 }, size_t{ 4 } }) {
		EXPECT_THAT(Contains(GrepText(threads, L"HIT", L"XS"), FileCountText(STR_GREP_MATCH_FILES, 44, 60)), IsTrue()) << threads;
	}
}

//! 正規表現(ワーカーごとの正規表現)でも、並列の結果は直列と同じ
TEST_F(GrepParallelTest, RegexpSameAsSerial)
{
	AddManyFiles();
	EXPECT_THAT(GrepText(4, L"H.T", L"XSR"), StrEq(GrepText(1, L"H.T", L"XSR")));
}

//! 単語単位は直列のまま(上限を変えても結果は同じ)
TEST_F(GrepParallelTest, WordOnlyStaysSerial)
{
	AddManyFiles();
	EXPECT_THAT(GrepText(4, L"HIT", L"XSW"), StrEq(GrepText(1, L"HIT", L"XSW")));
}

//! 検索キーが空(ファイルの一覧)でも、並列の結果は直列と同じ
TEST_F(GrepParallelTest, FileListSameAsSerial)
{
	AddManyFiles();
	for (const auto opt : { L"XS", L"XS2BD", L"XS3D" }) {
		EXPECT_THAT(GrepText(4, L"", opt), StrEq(GrepText(1, L"", opt))) << opt;
	}
}

/*!
	大きさの上限を超えるファイルは、メインスレッドで検索する(結果は直列と同じ)

	メインスレッドで検索すると、32 行ごとに進み具合へヒット数を知らせるので、ファイルの途中のヒット数(31)が出る。
	ワーカーで検索すると、メインスレッドが知らせるのはファイルごとの合計だけなので、途中のヒット数は出ない。
*/
TEST_F(GrepParallelTest, LargeFileOnMainThread)
{
	AddManyFiles();
	AddBigFile();
	auto& agent = *CEditApp::getInstance()->m_pcGrepAgent;
	const auto oldMaxFileSize = std::exchange(agent.m_nMaxParallelFileSize, 100);
	const auto oldMaxThreads = std::exchange(agent.m_nMaxGrepThreads, 4);
	FakeGrepProgress progress;
	FakeGrepOutput output;
	GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS")), &progress);
	agent.m_nMaxGrepThreads = oldMaxThreads;
	const auto serialText = GrepText(1, L"HIT", L"XS");
	agent.m_nMaxParallelFileSize = oldMaxFileSize;
	EXPECT_THAT(RemoveTimerLine(output.Text()), StrEq(serialText));
	EXPECT_THAT(Contains(serialText, FileCountText(STR_GREP_MATCH_FILES, 45, 61)), IsTrue());	// big.txt の分だけ増える
	EXPECT_THAT(progress.hitCounts, ::testing::Contains(31));
}

/*!
	メインスレッドで大きいファイルを検索している途中でも、中断できる

	何回目の確認で中断しても、「中断しました」を出し、すべてのファイルの結果は出さない。
*/
TEST_F(GrepParallelTest, CancelWhileSearchingLargeFile)
{
	AddManyFiles();
	AddBigFile();
	auto& agent = *CEditApp::getInstance()->m_pcGrepAgent;
	const auto oldMaxFileSize = std::exchange(agent.m_nMaxParallelFileSize, 100);
	const auto oldMaxThreads = std::exchange(agent.m_nMaxGrepThreads, 4);
	for (int cancelAt = 2; cancelAt <= 5; ++cancelAt) {
		FakeGrepProgress progress(cancelAt);
		FakeGrepOutput output;
		const auto hitCount = GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS")), &progress);
		EXPECT_THAT(hitCount, ::testing::Lt(150u)) << cancelAt;	// 中断しなければ 150 件(big.txt の 64 件と、ほかの 86 件)
		EXPECT_THAT(Contains(output.Text(), LS(STR_GREP_SUSPENDED)), IsTrue()) << cancelAt;
	}
	agent.m_nMaxGrepThreads = oldMaxThreads;
	agent.m_nMaxParallelFileSize = oldMaxFileSize;
}

/*!
	先頭のファイルが長くても、結果は直列と同じ

	先頭のファイルを検索している間に後ろの小さいファイルの検索が終わり、空いた正規表現で次のファイルを検索する。
	先に終わったファイルの結果は、先頭のファイルの結果の後に出す。
*/
TEST_F(GrepParallelTest, LongFirstFileSameAsSerial)
{
	AddManyFiles();
	std::string data;
	for (int i = 0; i < 100000; ++i) {
		data += "none\r\n";
	}
	data += "HIT\r\n";
	folder.AddFile(L"a_long.txt", data);	// 600KB ほど。名前の順で、フォルダーの中で最初に検索する
	EXPECT_THAT(GrepText(2, L"HIT", L"XS"), StrEq(GrepText(1, L"HIT", L"XS")));
}

//! 文字コードを決めて読む(-GCODE)ときも、並列の結果は直列と同じ
TEST_F(GrepParallelTest, FixedCodeSameAsSerial)
{
	AddManyFiles();
	const auto code = std::format(L"-GCODE={}", int(CODE_UTF8));
	EXPECT_THAT(GrepText(4, L"HIT", L"XS", code), StrEq(GrepText(1, L"HIT", L"XS", code)));
}

//! ワーカーの検索が終わった知らせは、待つ前に来ても取りこぼさず、1 回の知らせで 1 回だけ返る
TEST(GrepWorkerSignalTest, WaitsForNotify)
{
	grep::CGrepWorkerSignal signal;
	EXPECT_THAT(signal.WaitFor(std::chrono::milliseconds(0)), IsFalse());
	signal.Notify();
	EXPECT_THAT(signal.WaitFor(std::chrono::milliseconds(0)), IsTrue());
	EXPECT_THAT(signal.WaitFor(std::chrono::milliseconds(0)), IsFalse());
	std::jthread worker([&signal] { signal.Notify(); });
	EXPECT_THAT(signal.WaitFor(std::chrono::seconds(10)), IsTrue());
}

//! 最初の確認で中断すると、どのファイルの結果も出さずに「中断しました」を出す(ワーカーは止まる)
TEST_F(GrepParallelTest, CancelBeforeFirstFile)
{
	AddManyFiles();
	auto& agent = *CEditApp::getInstance()->m_pcGrepAgent;
	const auto oldMaxThreads = std::exchange(agent.m_nMaxGrepThreads, 4);
	FakeGrepProgress progress(1);
	FakeGrepOutput output;
	const auto hitCount = GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS")), &progress);
	agent.m_nMaxGrepThreads = oldMaxThreads;
	EXPECT_THAT(hitCount, Eq(0u));
	EXPECT_THAT(Contains(output.Text(), LS(STR_GREP_SUSPENDED)), IsTrue());
	EXPECT_THAT(Contains(output.Text(), L"f01.txt"), IsFalse());
}

/*!
	検索の途中で中断すると、「中断しました」を出し、すべてのファイルの結果は出さない(ワーカーは止まる)

	メインスレッドは、ファイルごとに、ワーカーに渡す前と、結果を待つ前に中断を確かめる。
	何回目の確認で中断しても同じになることを確かめる(どちらの確認でも中断する)。
*/
TEST_F(GrepParallelTest, CancelWhileSearching)
{
	AddManyFiles();
	auto& agent = *CEditApp::getInstance()->m_pcGrepAgent;
	const auto oldMaxThreads = std::exchange(agent.m_nMaxGrepThreads, 4);
	for (int cancelAt = 2; cancelAt <= 6; ++cancelAt) {
		FakeGrepProgress progress(cancelAt);
		FakeGrepOutput output;
		const auto hitCount = GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS")), &progress);
		EXPECT_THAT(hitCount, ::testing::Lt(86u)) << cancelAt;	// 中断しなければ 86 件(フォルダーとサブフォルダーで 43 件ずつ)
		EXPECT_THAT(Contains(output.Text(), LS(STR_GREP_SUSPENDED)), IsTrue()) << cancelAt;
	}
	agent.m_nMaxGrepThreads = oldMaxThreads;
}

/*!
	並列で検索するときも、検索しているフォルダーを表示する

	ワーカーは表示に触らないので、メインスレッドがフォルダーごとに表示する。
	フォルダー → サブフォルダー → (サブフォルダーから戻って)フォルダー の順になる。
*/
TEST_F(GrepParallelTest, ShowsCurrentFolder)
{
	AddManyFiles();
	auto& agent = *CEditApp::getInstance()->m_pcGrepAgent;
	const auto oldMaxThreads = std::exchange(agent.m_nMaxGrepThreads, 4);
	FakeGrepProgress progress;
	FakeGrepOutput output;
	const auto hitCount = GrepTo(output, ParseGrepCommandLine(Args(L"HIT", L"*.txt", L"XS")), &progress);
	agent.m_nMaxGrepThreads = oldMaxThreads;
	EXPECT_THAT(hitCount, Eq(86u));
	EXPECT_THAT(progress.folders, ::testing::ElementsAre(
		::testing::EndsWith(L"GrepParallelTest.ShowsCurrentFolder"),
		::testing::EndsWith(L"GrepParallelTest.ShowsCurrentFolder\\sub"),
		::testing::EndsWith(L"GrepParallelTest.ShowsCurrentFolder")));
}

//! ワーカー用の進み具合は、毎回確かめる時機で、中断はフラグに従う。ファイル名を表示する時機は来ず、表示の関数は呼んでも何もしない
TEST(GrepWorkerProgressTest, FollowsCancelFlag)
{
	std::atomic<bool> bCancel = false;
	grep::CGrepWorkerProgress progress(bCancel);
	EXPECT_THAT(progress.IsCheckTime(), IsTrue());
	EXPECT_THAT(progress.IsFileNameTime(), IsFalse());
	EXPECT_THAT(progress.IsCancelRequested(), IsFalse());
	progress.ApplyRealTimeView();
	progress.SetHitCount(1);
	progress.SetFileName(L"a.txt");
	progress.SetFolder(L"sub");
	bCancel = true;
	EXPECT_THAT(progress.IsCancelRequested(), IsTrue());
}

//! 検索したファイルの合計(KB)は、1KB に満たない端数を切り上げて足し、10000KB を超えるなら足さずに false を返す
TEST(GrepFileSizeKBTest, AddsUntilLimit)
{
	constexpr ULONGLONG TB = 1024ull * 1024 * 1024 * 1024;
	const auto Add = [](int nWorkKB, ULONGLONG nFileSize) {
		const bool bAdded = grep::AddFileSizeKB(nWorkKB, nFileSize);
		return std::make_pair(nWorkKB, bAdded);
	};
	EXPECT_THAT(Add(0, 0), Eq(std::make_pair(0, true)));
	EXPECT_THAT(Add(0, 1), Eq(std::make_pair(1, true)));
	EXPECT_THAT(Add(5, 1024), Eq(std::make_pair(6, true)));
	EXPECT_THAT(Add(5, 1025), Eq(std::make_pair(7, true)));
	EXPECT_THAT(Add(9999, 1024), Eq(std::make_pair(10000, true)));	// ちょうど上限までは足す
	EXPECT_THAT(Add(10000, 1), Eq(std::make_pair(10000, false)));	// 超えるなら足さない
	EXPECT_THAT(Add(0, 10000 * 1024ull + 1), Eq(std::make_pair(0, false)));
	EXPECT_THAT(Add(0, 2 * TB), Eq(std::make_pair(0, false)));	// int にすると負になる大きさ
	EXPECT_THAT(Add(9999, ~0ull), Eq(std::make_pair(9999, false)));	// 64 ビットの上限でもあふれない
}

//! 編集中のテキストの検索(:HWND:)では、ワーカーごとの正規表現を作らない(直列のまま)
TEST_F(GrepParallelTest, NoWorkerRegexpsForHwnd)
{
	CBregexp regexp;
	const SSearchOption option(true, true, false);
	CSearchStringPattern pattern;
	ASSERT_THAT(pattern.SetPattern(nullptr, L"H.T", 3, option, &regexp), IsTrue());
	EXPECT_THAT(grep::CreateWorkerRegexps(pattern, GrepInfo(), true, 4), ::testing::IsEmpty());
}

//! ワーカーごとの正規表現をコンパイルできなければ、1 つも作らない(直列で検索する)
TEST_F(GrepParallelTest, NoWorkerRegexpsWhenCompileFails)
{
	CBregexp regexp;
	const SSearchOption option(true, true, false);
	CSearchStringPattern pattern;
	ASSERT_THAT(pattern.SetPattern(nullptr, L"(", 1, option, &regexp), IsFalse());	// 正しくない正規表現(キーは覚えている)
	EXPECT_THAT(grep::CreateWorkerRegexps(pattern, GrepInfo(), false, 4), ::testing::IsEmpty());
}

/*!
	ワーカーごとの正規表現は、コアの数に関係なく、上限が 2 以上なら 2 つ以上作る(並列で検索する)

	コアが 1 つ(または数が取れずに 0)と報告される環境でも、2 つ作る。上限が 1 なら作らない(直列)。
*/
TEST_F(GrepParallelTest, WorkerRegexpsRegardlessOfCores)
{
	CBregexp regexp;
	const SSearchOption option(true, true, false);
	CSearchStringPattern pattern;
	ASSERT_THAT(pattern.SetPattern(nullptr, L"H.T", 3, option, &regexp), IsTrue());
	EXPECT_THAT(grep::CreateWorkerRegexps(pattern, GrepInfo(), false, 2), ::testing::SizeIs(2));
	EXPECT_THAT(grep::CreateWorkerRegexps(pattern, GrepInfo(), false, 4), ::testing::SizeIs(::testing::AllOf(::testing::Ge(2u), ::testing::Le(4u))));
	EXPECT_THAT(grep::CreateWorkerRegexps(pattern, GrepInfo(), false, 1), ::testing::IsEmpty());
}

} // namespace grep_test
