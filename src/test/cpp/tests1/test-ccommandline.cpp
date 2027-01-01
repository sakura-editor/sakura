/*! @file */
/*
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "_main/CCommandLine.h"

#include "env/CSakuraEnvironment.h"
#include "util/exec/ParseArg.hpp"
#include "util/exec/QuoteArg.hpp"
#include "util/os/MockUser32.hpp"
#include "util/string_ex.h"

#include "CSelectLang.h"

#include <cstdlib>
#include <fstream>

#include "eval_outputs.hpp"

#include "sakura_rc.h"

using namespace std::literals::string_view_literals;

std::vector<std::wstring_view> SplitLegacyCommandLine(std::wstring_view s);

bool operator == (const EditInfo& lhs, const EditInfo& rhs) noexcept;
bool operator != (const EditInfo& lhs, const EditInfo& rhs) noexcept;

bool operator == (const GrepInfo& lhs, const GrepInfo& rhs) noexcept;
bool operator != (const GrepInfo& lhs, const GrepInfo& rhs) noexcept;

/*!
 * ローカルパスをフルパスに変換する
 *
 * コマンドラインで指定されたパスは、フルパスに変換して格納される。
 * フルパスに変換するルールが特殊なので、実際に利用する関数を使って変換する。
 */
std::wstring GetLocalPath(const std::wstring_view& filename)
{
	constexpr size_t cchBufSize = 4096;
	auto pathBuf = std::make_unique<WCHAR[]>(cchBufSize);
	if (!pathBuf) throw std::bad_alloc();

	LPWSTR pszResolvedPath = pathBuf.get();
	::wcscpy_s(pszResolvedPath, cchBufSize, filename.data());
	CSakuraEnvironment::ResolvePath(std::span{ pszResolvedPath, cchBufSize });
	return pszResolvedPath;
}

namespace winmain {

using namespace cxx;

/*!
 * @brief コマンドライン文字列を分割する関数のテスト
 */
TEST(SplitLegacyCommandLine, test001)
{
	const auto args1 = SplitLegacyCommandLine(LR"(test.exe arg1 -arg2="test arg" "the ""3rd"" arg" finalArg)");
	EXPECT_THAT(args1[0], StrEq(LR"(test.exe)"));
	EXPECT_THAT(args1[1], StrEq(LR"(arg1)"));
	EXPECT_THAT(args1[2], StrEq(LR"(-arg2="test arg")"));
	EXPECT_THAT(args1[3], StrEq(LR"("the ""3rd"" arg")"));
	EXPECT_THAT(args1[4], StrEq(LR"(finalArg)"));

	const auto args2 = SplitLegacyCommandLine(L"arg1 arg2 ");
	EXPECT_THAT(args2, ::testing::SizeIs(2));
	EXPECT_THAT(args2[0], StrEq(L"arg1"));
	EXPECT_THAT(args2[1], StrEq(L"arg2"));

	const auto args3 = SplitLegacyCommandLine(L"   ");
	EXPECT_THAT(args3, ::testing::IsEmpty());

	// "C:\path\to\file" の \ はリテラルとして扱われ、トークン全体が1引数になる
	const auto args4 = SplitLegacyCommandLine(LR"(exe "C:\path\to\file")");
	EXPECT_THAT(args4, ::testing::SizeIs(2));
	EXPECT_THAT(args4[0], StrEq(L"exe"));
	EXPECT_THAT(args4[1], StrEq(LR"("C:\path\to\file")"));

	// \" はエスケープとして扱わない。（直後が空白でないと閉じ引用符と扱われない）
	const auto args5 = SplitLegacyCommandLine(LR"(exe "te\"st" "tes\" "te")");
	EXPECT_THAT(args5, ::testing::SizeIs(3));
	EXPECT_THAT(args5[0], StrEq(L"exe"));
	EXPECT_THAT(args5[1], StrEq(LR"("te\"st")"));
	EXPECT_THAT(args5[2], StrEq(LR"("tes\" "te")"));

	// 閉じ引用符なし → 残り全部を最後の引数として扱う
	const auto args6 = SplitLegacyCommandLine(L"arg1 \"open here arg3");
	EXPECT_THAT(args6, ::testing::SizeIs(2));
	EXPECT_THAT(args6[0], StrEq(L"arg1"));
	EXPECT_THAT(args6[1], StrEq(L"\"open here arg3"));

	EXPECT_THAT( cxx::iequals(L"abc", L"abc"), IsTrue());	// ケース含め一致
	EXPECT_THAT( cxx::iequals(L"ABC", L"ABC"), IsTrue());	// ケース含め一致
	EXPECT_THAT( cxx::iequals(L"abc", L"ABC"), IsTrue());	// ケース違い
	EXPECT_THAT( cxx::iequals(L"ABC", L"abc"), IsTrue());	// ケース違い
	EXPECT_THAT( cxx::iequals(L"AbC", L"aBc"), IsTrue());	// ケース違い

	EXPECT_THAT( cxx::iequals(L"AbC", L"def"), IsFalse());
	EXPECT_THAT( cxx::iequals(L"AbC", L"ab"), IsFalse());
	EXPECT_THAT( cxx::iequals(L"AbC", std::wstring_view{ L"abc", 2 }), IsFalse());
}

/*!
 * @brief コンストラクタ(パラメータなし)の仕様
 * @remark パラメータを何も指定しなかった状態になる
 */
TEST(CCommandLine, ConstructWithoutParam)
{
	CCommandLine cCommandLine;
	EXPECT_FALSE(cCommandLine.IsNoWindow());
	EXPECT_FALSE(cCommandLine.IsGrepMode());
	EXPECT_FALSE(cCommandLine.IsGrepDlg());
	EXPECT_FALSE(cCommandLine.IsDebugMode());
	EXPECT_FALSE(cCommandLine.IsViewMode());

	// 解析前の値はEditInfoの構築直後の値と一致する
	EXPECT_EQ(EditInfo(), cCommandLine.GetEditInfoRef());

	// 解析前の値はGrepInfoの構築直後の値と一致する
	EXPECT_EQ(GrepInfo(), cCommandLine.GetGrepInfoRef());

	EXPECT_EQ(-1, cCommandLine.GetGroupId());
	EXPECT_EQ(NULL, cCommandLine.GetMacro());
	EXPECT_EQ(NULL, cCommandLine.GetMacroType());
	EXPECT_STREQ(L"", cCommandLine.GetProfileName());	//不自然
	EXPECT_FALSE(cCommandLine.IsSetProfile());
	EXPECT_FALSE(cCommandLine.IsProfileMgr());
	EXPECT_EQ(0, cCommandLine.GetFileNum());
	EXPECT_EQ(NULL, cCommandLine.GetFileName(0));

	// 呼ぶだけ
	cCommandLine.ParseOptionArg(0, L"");
}

/*!
 * @brief パラメータ解析(-NOWIN)の仕様
 * @remark -NOWINが指定されていなければFALSE
 * @remark -NOWINが指定されていたらTRUE
 */
TEST(CCommandLine, ParseNoWin)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.IsNoWindow());
	cCommandLine.ParseCommandLine(L"-NOWIN", false);
	ASSERT_TRUE(cCommandLine.IsNoWindow());
}

/*!
 * @brief パラメータ解析(-GREPMODE)の仕様
 * @remark -GREPMODEが指定されていなければFALSE
 * @remark -GREPMODEが指定されていたらTRUE
 * @remark Grepモード時は文書タイプが"grepmode"になる
 */
TEST(CCommandLine, ParseGrepMode)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.IsGrepMode());
	cCommandLine.ParseCommandLine(L"-GREPMODE", false);
	ASSERT_TRUE(cCommandLine.IsGrepMode());

	//Grepモード時は文書タイプが"grepout"になる
	ASSERT_STREQ(L"grepout", cCommandLine.GetDocType());
}

/*!
 * @brief パラメータ解析(-GREPDLG)の仕様
 * @remark -GREPDLGが指定されていなければFALSE
 * @remark -GREPDLGが指定されていたらTRUE
 */
TEST(CCommandLine, ParseGrepDialog)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.IsGrepDlg());
	cCommandLine.ParseCommandLine(L"-GREPDLG", false);
	ASSERT_TRUE(cCommandLine.IsGrepDlg());
	//FIXME: Grepダイアログ指定時にGrepモードにならないのは不自然な気がする
}

/*!
 * @brief パラメータ解析(-DEBUGMODE)の仕様
 * @remark -DEBUGMODEが指定されていなければFALSE
 * @remark -DEBUGMODEが指定されていたらTRUE
 * @remark Debugモード時は文書タイプが"output"になる
 */
TEST(CCommandLine, ParseDebugMode)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.IsDebugMode());
	cCommandLine.ParseCommandLine(L"-DEBUGMODE", false);
	ASSERT_TRUE(cCommandLine.IsDebugMode());

	//Debugモード時は文書タイプが"output"になる
	ASSERT_STREQ(L"output", cCommandLine.GetDocType());
}

/*!
 * @brief パラメータ解析(-R)の仕様
 * @remark -Rが指定されていなければFALSE
 * @remark -Rが指定されていたらTRUE
 */
TEST(CCommandLine, ParseViewMode)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.IsViewMode());
	cCommandLine.ParseCommandLine(L"-R", false);
	ASSERT_TRUE(cCommandLine.IsViewMode());
}

/*!
 * @brief パラメータ解析(-GROUP)の仕様
 * @remark -GROUPが指定されていなければ-1
 * @remark -GROUPが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseGroup)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(-1, cCommandLine.GetGroupId());
	cCommandLine.ParseCommandLine(L"-GROUP=2", false);
	EXPECT_EQ(2, cCommandLine.GetGroupId());
}

/*!
 * @brief パラメータ解析(-M)の仕様
 * @remark -Mが指定されていなければNULL
 * @remark -Mが指定されていたら指定された文字列
 */
TEST(CCommandLine, ParseMacroFileName)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(NULL, cCommandLine.GetMacro());
#define TESTLOCAL_MACRO_NAME L"真っ黒.mac"
	cCommandLine.ParseCommandLine(L"-M=" TESTLOCAL_MACRO_NAME, false);
	ASSERT_STREQ(TESTLOCAL_MACRO_NAME, cCommandLine.GetMacro());
#undef TESTLOCAL_MACRO_NAME
}

/*!
 * @brief パラメータ解析(-MTYPE)の仕様
 * @remark -MTYPEが指定されていなければNULL
 * @remark -MTYPEが指定されていたら指定された文字列
 * @remark MacroTypeには任意の文字列を指定できる
 */
TEST(CCommandLine, ParseMacroType)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(NULL, cCommandLine.GetMacroType());
#define TESTLOCAL_MACRO_TYPE L"PascalScript"
	cCommandLine.ParseCommandLine(L"-MTYPE=" TESTLOCAL_MACRO_TYPE, false);
	ASSERT_STREQ(TESTLOCAL_MACRO_TYPE, cCommandLine.GetMacroType());
#undef TESTLOCAL_MACRO_TYPE
}

/*!
 * @brief パラメータ解析(-PROF)の仕様
 * @remark -PROFが指定されていなければ空文字列
 * @remark -PROFが指定されていたら指定された文字列
 */
TEST(CCommandLine, ParseProfileName)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_STREQ(L"", cCommandLine.GetProfileName());
	EXPECT_FALSE(cCommandLine.IsSetProfile());
#define TESTLOCAL_PROFILE_NAME L"執筆用"
	cCommandLine.ParseCommandLine(L"-PROF=" TESTLOCAL_PROFILE_NAME, false);
	ASSERT_STREQ(TESTLOCAL_PROFILE_NAME, cCommandLine.GetProfileName());
	EXPECT_TRUE(cCommandLine.IsSetProfile());
#undef TESTLOCAL_PROFILE_NAME
}

/*!
 * @brief パラメータ解析(-PROFMGR)の仕様
 * @remark -PROFMGRが指定されていなければFALSE
 * @remark -PROFMGRが指定されていたらTRUE
 */
TEST(CCommandLine, ParseProfileManager)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.IsProfileMgr());
	cCommandLine.ParseCommandLine(L"-PROFMGR", false);
	ASSERT_TRUE(cCommandLine.IsProfileMgr());
}

/*!
 * @brief パラメータ解析(-X)の仕様
 * @remark -Xが指定されていなければ-1
 * @remark -Xが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseCaretLocationX)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(-1, cCommandLine.GetCaretLocation().x);
	cCommandLine.ParseCommandLine(L"-X=123", false);
	ASSERT_EQ(122, cCommandLine.GetCaretLocation().x);
}

/*!
 * @brief パラメータ解析(-Y)の仕様
 * @remark -Yが指定されていなければ-1
 * @remark -Yが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseCaretLocationY)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(-1, cCommandLine.GetCaretLocation().y);
	cCommandLine.ParseCommandLine(L"-Y=123", false);
	ASSERT_EQ(122, cCommandLine.GetCaretLocation().y);
}

/*!
 * @brief パラメータ解析(-VX)の仕様
 * @remark -VXが指定されていなければ-1
 * @remark -VXが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseViewLeftCol)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(-1, (Int)cCommandLine.GetViewLocation().x);
	cCommandLine.ParseCommandLine(L"-VX=123", false);
	ASSERT_EQ(122, (Int)cCommandLine.GetViewLocation().x);
}

/*!
 * @brief パラメータ解析(-VY)の仕様
 * @remark -VYが指定されていなければ-1
 * @remark -VYが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseViewTopLine)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(-1, (Int)cCommandLine.GetViewLocation().y);
	cCommandLine.ParseCommandLine(L"-VY=123", false);
	ASSERT_EQ(122, (Int)cCommandLine.GetViewLocation().y);
}

/*!
 * @brief パラメータ解析(-SX)の仕様
 * @remark -SXが指定されていなければ-1
 * @remark -SXが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseWindowSizeX)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(-1, cCommandLine.GetWindowSize().cx);
	cCommandLine.ParseCommandLine(L"-SX=123", false);
	ASSERT_THAT(cCommandLine.GetWindowSize().cx, Eq(123));
}

/*!
 * @brief パラメータ解析(-SY)の仕様
 * @remark -SYが指定されていなければ-1
 * @remark -SYが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseWindowSizeY)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(-1, cCommandLine.GetWindowSize().cy);
	cCommandLine.ParseCommandLine(L"-SY=123", false);
	ASSERT_THAT(cCommandLine.GetWindowSize().cy, Eq(123));
}

/*!
 * @brief パラメータ解析(-WX)の仕様
 * @remark -WXが指定されていなければCW_USEDEFAULT
 * @remark -WXが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseWindowOriginX)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(CW_USEDEFAULT, cCommandLine.GetWindowOrigin().x);
	cCommandLine.ParseCommandLine(L"-WX=123", false);
	ASSERT_EQ(123, cCommandLine.GetWindowOrigin().x);
}

/*!
 * @brief パラメータ解析(-WY)の仕様
 * @remark -WYが指定されていなければCW_USEDEFAULT
 * @remark -WYが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseWindowOriginY)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	ASSERT_EQ(CW_USEDEFAULT, cCommandLine.GetWindowOrigin().y);
	cCommandLine.ParseCommandLine(L"-WY=123", false);
	ASSERT_EQ(123, cCommandLine.GetWindowOrigin().y);
}

/*!
 * @brief パラメータ解析(-TYPE)の仕様
 * @remark -TYPEが指定されていなければNULL
 * @remark -TYPEが指定されていたら指定された文字列
 * @remark DocTypeには任意の文字列を指定できる
 * @remark DocTypeにMAX_DOCTYPE_LENを超える文字列を指定した場合、切り捨てられる
 */
TEST(CCommandLine, ParseDocType)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_STREQ(L"", cCommandLine.GetDocType());
#define TESTLOCAL_DOC_TYPE L"C/C++"
	cCommandLine.ParseCommandLine(L"-TYPE=" TESTLOCAL_DOC_TYPE, false);
	ASSERT_STREQ(TESTLOCAL_DOC_TYPE, cCommandLine.GetDocType());
#undef TESTLOCAL_DOC_TYPE

	// MAX_DOCTYPE_LENより長いタイプ名は切り捨てられる
	cCommandLine.ParseCommandLine(L"-TYPE=TooLongTypeName", false);
	ASSERT_STREQ(L"TooLong", cCommandLine.GetDocType());
}

/*!
 * @brief パラメータ解析(-CODE)の仕様
 * @remark -CODEが指定されていたら指定された数値
 * @remark -CODEが指定されていない場合、実行ファイル名に数字が含まれていなければ99(自動選択)
 */
TEST(CCommandLine, ParseDocCode)
{
	CCommandLine cCommandLine;
	// 初期値は99(自動選択)
	EXPECT_EQ(CODE_AUTODETECT, cCommandLine.GetDocCode());

	// コマンドラインで数値を指定すれば指定した値になる
	cCommandLine.ParseCommandLine(L"-CODE=4", false);
	EXPECT_EQ(CODE_UTF8, cCommandLine.GetDocCode());

	// 実行ファイル名に数値を含まない場合の例
	cCommandLine.ParseKanjiCodeFromFileName(L"sakura.exe");
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(CODE_UTF8, cCommandLine.GetDocCode());

	// 実行ファイル名に1(=JIS)を含む場合の例
	cCommandLine.ParseKanjiCodeFromFileName(L"sakura1.exe");
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(CODE_JIS, cCommandLine.GetDocCode());

	// オプション指定で上書きされる
	cCommandLine.ParseCommandLine(L"-CODE=2", false);
	EXPECT_EQ(CODE_EUC, cCommandLine.GetDocCode());
}

/*!
 * @brief プロファイル指定済みフラグの仕様
 * @remark SetProfileNameを呼び出したらTRUE
 */
TEST(CCommandLine, SetProfileName)
{
	CCommandLine cCommandLine;
	EXPECT_FALSE(cCommandLine.IsSetProfile());
	cCommandLine.SetProfileName(L"");
	ASSERT_TRUE(cCommandLine.IsSetProfile());
}

/*!
 * @brief パラメータ解析(-GKEY)の仕様
 * @remark -GKEYが指定されていなければNULL
 * @remark -GKEYが指定されていたら指定された文字列
 */
TEST(CCommandLine, ParseGrepKey)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(NULL, cCommandLine.GetGrepInfoRef().cmGrepKey.GetStringPtr());
#define TESTLOCAL_GREP_KEY L"\\w+"
	cCommandLine.ParseCommandLine(L"-GKEY=" TESTLOCAL_GREP_KEY, false);
	ASSERT_STREQ(TESTLOCAL_GREP_KEY, cCommandLine.GetGrepInfoRef().cmGrepKey.GetStringPtr());
#undef TESTLOCAL_GREP_KEY
}

/*!
 * @brief パラメータ解析(-GREPR)の仕様
 * @remark -GREPRが指定されていなければNULL
 * @remark -GREPRが指定されていたら指定された文字列
 */
TEST(CCommandLine, ParseGrepReplaceKey)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(NULL, cCommandLine.GetGrepInfoRef().cmGrepRep.GetStringPtr());
#define TESTLOCAL_GREP_REPR L"$1。"
	cCommandLine.ParseCommandLine(L"-GREPR=" TESTLOCAL_GREP_REPR, false);
	ASSERT_STREQ(TESTLOCAL_GREP_REPR, cCommandLine.GetGrepInfoRef().cmGrepRep.GetStringPtr());
#undef TESTLOCAL_GREP_REPR
}

/*!
 * @brief パラメータ解析(-GFILE)の仕様
 * @remark -GFILEが指定されていなければNULL
 * @remark -GFILEが指定されていたら指定された文字列
 */
TEST(CCommandLine, ParseGrepFile)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(NULL, cCommandLine.GetGrepInfoRef().cmGrepFile.GetStringPtr());
#define TESTLOCAL_GREP_FILE L"#.git"
	cCommandLine.ParseCommandLine(L"-GFILE=" TESTLOCAL_GREP_FILE, false);
	ASSERT_STREQ(TESTLOCAL_GREP_FILE, cCommandLine.GetGrepInfoRef().cmGrepFile.GetStringPtr());
#undef TESTLOCAL_GREP_FILE
}

/*!
 * @brief パラメータ解析(-GFOLDER)の仕様
 * @remark -GFOLDERが指定されていなければNULL
 * @remark -GFOLDERが指定されていたら指定された文字列
 */
TEST(CCommandLine, ParseGrepFolder)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(NULL, cCommandLine.GetGrepInfoRef().cmGrepFolder.GetStringPtr());
#define TESTLOCAL_GREP_FOLDER L"C:\\work\\sakura"
	cCommandLine.ParseCommandLine(L"-GFOLDER=" TESTLOCAL_GREP_FOLDER, false);
	ASSERT_STREQ(TESTLOCAL_GREP_FOLDER, cCommandLine.GetGrepInfoRef().cmGrepFolder.GetStringPtr());
#undef TESTLOCAL_GREP_FOLDER
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepCurFolder)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepCurFolder);
	cCommandLine.ParseCommandLine(L"-GOPT=X", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepCurFolder);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepStdout)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepStdout);
	cCommandLine.ParseCommandLine(L"-GOPT=U", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepStdout);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければTRUE
* @remark -GOPTが指定されていたらFALSE
*/
TEST(CCommandLine, ParseGrepHeader)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(!cCommandLine.GetGrepInfoRef().bGrepHeader);
	cCommandLine.ParseCommandLine(L"-GOPT=H", false);
	EXPECT_TRUE(!cCommandLine.GetGrepInfoRef().bGrepHeader);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepSubFolder)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepSubFolder);
	cCommandLine.ParseCommandLine(L"-GOPT=S", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepSubFolder);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepCaseSensitive)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().sGrepSearchOption.bLoHiCase);
	cCommandLine.ParseCommandLine(L"-GOPT=L", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().sGrepSearchOption.bLoHiCase);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepUseRegularExpressions)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().sGrepSearchOption.bRegularExp);
	cCommandLine.ParseCommandLine(L"-GOPT=R", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().sGrepSearchOption.bRegularExp);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければSJIS
* @remark -GOPTが指定されていたら自動検知
* @note このオプションは特殊
*/
TEST(CCommandLine, ParseGrepCodeAutoDetect)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(CODE_SJIS, cCommandLine.GetGrepInfoRef().nGrepCharSet);
	cCommandLine.ParseCommandLine(L"-GOPT=K", false);
	EXPECT_EQ(CODE_AUTODETECT, cCommandLine.GetGrepInfoRef().nGrepCharSet);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @note このオプションは特殊
*/
TEST(CCommandLine, ParseGrepOutputLineType)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(0, cCommandLine.GetGrepInfoRef().nGrepOutputLineType);
	cCommandLine.ParseCommandLine(L"-GOPT=P", false); //Positive?
	EXPECT_EQ(1, cCommandLine.GetGrepInfoRef().nGrepOutputLineType);
	cCommandLine.ParseCommandLine(L"-GOPT=N", false); //Negative?
	EXPECT_EQ(2, cCommandLine.GetGrepInfoRef().nGrepOutputLineType);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepUseWordParse)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().sGrepSearchOption.bWordOnly);
	cCommandLine.ParseCommandLine(L"-GOPT=W", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().sGrepSearchOption.bWordOnly);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @note このオプションは特殊
*/
TEST(CCommandLine, ParseGrepOutputStyle)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(1, cCommandLine.GetGrepInfoRef().nGrepOutputStyle);
	cCommandLine.ParseCommandLine(L"-GOPT=1", false);
	EXPECT_EQ(1, cCommandLine.GetGrepInfoRef().nGrepOutputStyle);
	cCommandLine.ParseCommandLine(L"-GOPT=2", false);
	EXPECT_EQ(2, cCommandLine.GetGrepInfoRef().nGrepOutputStyle);
	cCommandLine.ParseCommandLine(L"-GOPT=3", false);
	EXPECT_EQ(3, cCommandLine.GetGrepInfoRef().nGrepOutputStyle);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepListFileNameOnly)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepOutputFileOnly);
	cCommandLine.ParseCommandLine(L"-GOPT=F", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepOutputFileOnly);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepDisplayRoot)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepOutputBaseFolder);
	cCommandLine.ParseCommandLine(L"-GOPT=B", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepOutputBaseFolder);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepSplitResultPerFolder)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepSeparateFolder);
	cCommandLine.ParseCommandLine(L"-GOPT=D", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepSeparateFolder);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepReplacePasteFromClipBoard)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepPaste);
	cCommandLine.ParseCommandLine(L"-GOPT=C", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepPaste);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepReplaceCreateBackupFiles)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_FALSE(cCommandLine.GetGrepInfoRef().bGrepBackup);
	cCommandLine.ParseCommandLine(L"-GOPT=O", false);
	EXPECT_TRUE(cCommandLine.GetGrepInfoRef().bGrepBackup);
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark -GOPTが指定されていなければFALSE
* @remark -GOPTが指定されていたらTRUE
*/
TEST(CCommandLine, ParseGrepExceptFileRegexp)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_THAT(cCommandLine.GetGrepInfoRef().bGrepExceptFileRegexp, IsFalse());
	cCommandLine.ParseCommandLine(L"-GOPT=E", false);
	EXPECT_THAT(cCommandLine.GetGrepInfoRef().bGrepExceptFileRegexp, IsTrue());
}

/*!
* @brief パラメータ解析(-GOPT)の仕様
* @remark 他の文字と組み合わせても、順序によらず指定できる
* @remark 小文字の e は受け付けない(他の文字と同じく大文字だけ)
*/
TEST(CCommandLine, ParseGrepExceptFileRegexp_Combination)
{
	{
		CCommandLine cCommandLine;
		cCommandLine.ParseCommandLine(L"-GOPT=SE", false);
		EXPECT_THAT(cCommandLine.GetGrepInfoRef().bGrepSubFolder, IsTrue());
		EXPECT_THAT(cCommandLine.GetGrepInfoRef().bGrepExceptFileRegexp, IsTrue());
	}
	{
		CCommandLine cCommandLine;
		cCommandLine.ParseCommandLine(L"-GOPT=ES", false);
		EXPECT_THAT(cCommandLine.GetGrepInfoRef().bGrepSubFolder, IsTrue());
		EXPECT_THAT(cCommandLine.GetGrepInfoRef().bGrepExceptFileRegexp, IsTrue());
	}
	{
		CCommandLine cCommandLine;
		cCommandLine.ParseCommandLine(L"-GOPT=e", false);
		EXPECT_THAT(cCommandLine.GetGrepInfoRef().bGrepExceptFileRegexp, IsFalse());
	}
}

/*!
 * @brief パラメータ解析(-GCODE)の仕様
 * @remark -GCODEが指定されていなければSJIS
 * @remark -GCODEが指定されていたら指定された数値
 */
TEST(CCommandLine, ParseGrepCode)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"", false);
	EXPECT_EQ(CODE_SJIS, cCommandLine.GetGrepInfoRef().nGrepCharSet);
	cCommandLine.ParseCommandLine(L"-GCODE=99", false);
	EXPECT_EQ(CODE_AUTODETECT, cCommandLine.GetGrepInfoRef().nGrepCharSet);
}

/*!
 * @brief パラメータ解析(-@)の仕様
 * @remark -@が指定されていなければ何もしない
 * @remark -@が指定されていたら指定されたファイルを読み込む
 */
TEST(CCommandLine, ParseFromResponseFile)
{
	// レスポンスファイルを作る
	{
		std::ofstream resp("test.response");
		resp << "-R" << std::endl;
	}

	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-@=test.response", true);
	EXPECT_TRUE(cCommandLine.IsViewMode());

	// ついで。存在するファイル名を指定した場合の挙動チェック
	cCommandLine.ParseCommandLine(L"test.response", false);

	std::remove("test.response");
}

/*!
 * @brief パラメータ解析(-@)の仕様
 * @remark レスポンスファイルの行の間は、空白で区切ったものとして扱う(#2889)
 */
TEST(CCommandLine, ParseFromResponseFileLines)
{
	// レスポンスファイルを作る(1 行に 1 つずつ)
	{
		std::ofstream resp("test.response");
		resp << "-R" << std::endl;
		resp << "-GKEY=abc" << std::endl;
	}

	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-@=test.response", true);
	EXPECT_THAT(cCommandLine.IsViewMode(), IsTrue());
	EXPECT_THAT(cCommandLine.GetGrepInfoRef().cmGrepKey.GetStringPtr(), StrEq(L"abc"));

	std::remove("test.response");
}

/*!
 * @brief パラメータ解析(-@)の仕様
 * @remark -@に指定されたレスポンスファイルが見付からなかった場合、何もしない
 */
TEST(CCommandLine, ParseFromResponseFile101)
{
	// レスポンスファイルのパス
	const auto path = std::filesystem::path{ "test.response" };

	// パスが存在しなかった場合をテストしたいので削除しておく
	std::error_code ec;
	std::filesystem::remove(path, ec);

	// 指定されたレスポンスファイルが存在しない場合、何もしない（おそらくバグ。）
	CCommandLine cCommandLine;
	auto strCmdLine = std::format(L"-@={}", path.filename().c_str());
	cCommandLine.ParseCommandLine(strCmdLine.c_str(), true);
}

/*!
 * @brief パラメータ解析(-@)の仕様
 * @remark -@に指定するレスポンスファイルは _MAX_PATH より短いパスでなければならない
 */
TEST(CCommandLine, ParseFromResponseFile102)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(std::format(L"-@={}", std::wstring(size_t(SFilePath::size()), L'a')));
}

/*!
 * @brief オプションの仕様
 * @remark オプションはダブルクォートで囲んでもよい
 */
TEST(CCommandLine, QuotedOption)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"\"-GROUP=1\"", false);
	ASSERT_EQ(1, cCommandLine.GetGroupId());
}

/*!
 * @brief オプションの仕様
 * @remark ダブルクォートは終端記号がなくてもよい
 */
TEST(CCommandLine, QuotedOptionWithMissingEndQuote)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"\"-GROUP=1", false);
	ASSERT_EQ(1, cCommandLine.GetGroupId());
}

/*!
 * @brief 引数付きパラメータの仕様
 * @remark '='または':'に続けて指定する
 */
TEST(CCommandLine, OptionWithArgumentAssign)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-GROUP=1", false);
	ASSERT_EQ(1, cCommandLine.GetGroupId());
}

/*!
 * @brief 引数付きパラメータの仕様
 * @remark '='または':'に続けて指定する
 */
TEST(CCommandLine, OptionWithArgumentColon)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-GROUP:1", false);
	ASSERT_EQ(1, cCommandLine.GetGroupId());
}

/*!
 * @brief 引数付きパラメータの仕様
 * @remark 引数はダブルクォートまたはシングルクォートで囲ってもよい
 */
TEST(CCommandLine, OptionWithDoubleQuotedArgument)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-GROUP=\"1\"", false);
	ASSERT_EQ(1, cCommandLine.GetGroupId());
}

/*!
 * @brief 引数付きパラメータの仕様
 * @remark 引数はダブルクォートまたはシングルクォートで囲ってもよい
 */
TEST(CCommandLine, OptionWithSingleQuotedArgument)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-GROUP=\'1\'", false);
	ASSERT_EQ(1, cCommandLine.GetGroupId());
}

/*!
 * @brief 引数付きパラメータの仕様
 * @remark 引数を指定しなかった場合、無視される
 */
TEST(CCommandLine, OptionWithoutNeededArgument)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-GROUP", false);
	EXPECT_EQ(-1, cCommandLine.GetGroupId());
}

/*!
 * @brief 引数付きパラメータの仕様
 * @remark 無効な引数を指定した場合、無視される
 */
TEST(CCommandLine, OptionWithInvalidArgumentEmpty)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-GROUP=", false);
	EXPECT_EQ(-1, cCommandLine.GetGroupId());
	cCommandLine.ParseCommandLine(L"-GROUP:", false);
	EXPECT_EQ(-1, cCommandLine.GetGroupId());
}

/*!
 * @brief 引数付きパラメータの仕様
 * @remark 数値引数に非数を指定した場合、0を指定したものと看做される
 */
TEST(CCommandLine, OptionWithInvalidArgumentNAN)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-GROUP=Admin", false);
	EXPECT_EQ(0, cCommandLine.GetGroupId());
	cCommandLine.ParseCommandLine(L"-GROUP:Admin", false);
	EXPECT_EQ(0, cCommandLine.GetGroupId());
}

/*!
 * @brief パラメータ終端指定の仕様
 * @remark "-" で始まるファイルを扱うための仕様
 * @remark コマンドラインに "--" を含めると、
 *   以降の"-"で始まる文字列をオプション指定と看做さなくなる。
 */
TEST(CCommandLine, EndOfOptionMark)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"-- -GROUP=2", false);
	EXPECT_EQ(-1, cCommandLine.GetGroupId());
	EXPECT_STREQ(GetLocalPath(L"-GROUP=2").data(), cCommandLine.GetOpenFile());
	EXPECT_EQ(NULL, cCommandLine.GetFileName(0));
	EXPECT_EQ(0, cCommandLine.GetFileNum());
}

/*!
 * @brief ファイル名の指定に関する仕様
 * @remark オプションでない引数はファイル名と解釈する
 * @remark ファイル名を複数指定した場合、1つ目のファイル名をオープン対象とする
 */
TEST(CCommandLine, ParseOpenFile)
{
	CCommandLine cCommandLine1;
	std::wstring strCmdLine1 = L"test.txt";
	cCommandLine1.ParseCommandLine(strCmdLine1.data(), false);
	EXPECT_STREQ(GetLocalPath(L"test.txt").data(), cCommandLine1.GetOpenFile());
	EXPECT_EQ(NULL, cCommandLine1.GetFileName(0));
	EXPECT_EQ(0, cCommandLine1.GetFileNum());

	CCommandLine cCommandLine2;
	std::wstring strCmdLine2 = L"test1.txt test2.txt";
	cCommandLine2.ParseCommandLine(strCmdLine2.data(), false);
	EXPECT_STREQ(GetLocalPath(L"test1.txt").data(), cCommandLine2.GetOpenFile());
	EXPECT_STREQ(GetLocalPath(L"test2.txt").data(), cCommandLine2.GetFileName(0));
	EXPECT_EQ(NULL, cCommandLine1.GetFileName(1));
	EXPECT_EQ(1, cCommandLine2.GetFileNum());
}

/*!
 * @brief 終端されない二重引用符の仕様
 */
TEST(CCommandLine, UnterminatedQuotedFilename)
{
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(L"\"", false);
	EXPECT_STREQ(L"", cCommandLine.GetOpenFile());
	EXPECT_EQ(NULL, cCommandLine.GetFileName(0));
	EXPECT_EQ(0, cCommandLine.GetFileNum());
}

/*!
 * @brief ファイルパスに「ファイルに使えない文字」を含めた場合の仕様
 * @remark 無視される
 */
TEST(CCommandLine, ParseFileNameIncludesInvalidFilenameChars)
{
	// ファイル名に使えない文字 = "\\/:*?\"<>|"
	// このうち、\\と/はパス区切りのため実質対象外になる。
	// このうち、:は代替データストリーム(ADS)の識別記号のため対象外とする。
	const std::array badNames = {
		L"test*.txt"sv,
		L"test?.txt"sv,
		L"test\".txt"sv,
		L"test<.txt"sv,
		L"test>.txt"sv,
		L"test|.txt"sv,
	};

	User32::setInstance<MockUser32>();
	auto pUser32 = (MockUser32*)User32::getInstance();

	// ファイル名に使えない文字を含んでいたら、ファイル名としては認識されない。
	CCommandLine cCommandLine;
	for (const auto& badName : badNames) {
		// "%ls\r\n上記のファイル名は不正です。ファイル名に \\ / : * ? "" < > | の文字は使えません。 "
		const auto expectedMessage = strprintf(LS(STR_CMDLINE_PARSECMD1), std::data(badName));
		EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(expectedMessage), StrEq(L"FileNameError"), _, _)).WillOnce(Return(MB_OK));
		cCommandLine.ParseCommandLine( badName.data(), false );
		EXPECT_STREQ(L"", cCommandLine.GetOpenFile());
		EXPECT_EQ(NULL, cCommandLine.GetFileName(0));
		EXPECT_EQ(0, cCommandLine.GetFileNum());
	}

	User32::resetInstance();
}

/*!
 * @brief ファイルパスが「file:///」で始まっている場合の仕様
 * @remark 先頭の「file:///」が除去され、パス解決される(相対パスはカレントディレクトリが基準)
 */
TEST(CCommandLine, ParseFileNameStartsWithFileProtocol)
{
	constexpr auto& fileName = L"test.txt";
	const auto path = GetLocalPath(fileName);

	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(std::data(std::format(L"file:///{:s}", fileName)), false);
	EXPECT_THAT(cCommandLine.GetOpenFile(), StrEq(path));
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * @brief 長過ぎるファイルパスに関する仕様
 * @remark _MAX_PATH - 1を超えるファイル名は利用できない
 */
TEST(CCommandLine, ParseTooLongFilePath)
{
	User32::setInstance<MockUser32>();
	auto pUser32 = (MockUser32*)User32::getInstance();

	// _MAX_PATH - 1を超えるパスは無視される
	CCommandLine cCommandLine;
	std::wstring strPath(_MAX_PATH, L'a');
	// "%ls\nというファイルを開けません。\nファイルのパスが長すぎます。"
	const auto expectedMessage = strprintf(LS(STR_ERR_FILEPATH_TOO_LONG), std::data(strPath));
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(expectedMessage), StrEq(L"FileNameError"), _, _))
		.Times(2)
		.WillOnce(Return(MB_OK))
		.WillOnce(Return(MB_OK));
	const auto strCmdLine = std::format(L"{:s} \"{:s}\" test.txt", strPath, strPath);
	cCommandLine.ParseCommandLine(strCmdLine.data(), false);
	EXPECT_THAT(cCommandLine.GetOpenFile(), StrEq(GetLocalPath(L"test.txt")));
	EXPECT_THAT(cCommandLine.GetFileName(0), IsNull());
	EXPECT_THAT(cCommandLine.GetFileNum(), Eq(0));

	User32::resetInstance();
}

/*!
 * @brief ファイルパスに指定できる上限文字列長に関する仕様
 * @remark _MAX_PATH - 1までのパスは利用できる
 */
TEST(CCommandLine, ParseMaxFilePath)
{
	User32::setInstance<MockUser32>();
	auto pUser32 = (MockUser32*)User32::getInstance();

	// 絶対パスへの変換処理の影響を受けないように、事前に絶対パス化しておく
	std::wstring strPath = GetLocalPath(L"a");
	strPath.resize(_MAX_PATH - 1, L'a');

	// _MAX_PATH - 1までのパスは受け付けられる
	CCommandLine cCommandLine;
	// "%ls\nというファイルを開けません。\nファイルのパスが長すぎます。"
	const auto expectedMessage = strprintf(LS(STR_ERR_FILEPATH_TOO_LONG), std::data(strPath));
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(expectedMessage), StrEq(L"FileNameError"), _, _)).Times(0);	// エラーにならないので0回表示。
	const auto strCmdLine = std::format( L"{:s} test.txt", strPath);
	cCommandLine.ParseCommandLine(strCmdLine.data(), false);
	EXPECT_THAT(cCommandLine.GetOpenFile(), StrEq(strPath.c_str()));
	EXPECT_THAT(cCommandLine.GetFileName(0), StrEq(GetLocalPath(L"test.txt")));
	EXPECT_THAT(cCommandLine.GetFileName(1), IsNull());
	EXPECT_THAT(cCommandLine.GetFileNum(), Eq(1));

	User32::resetInstance();
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * @brief コマンドライン引数テストのためのパラメータ型
 *
 * @param inner コマンドライン引数の内部表現
 * @param outer コマンドライン引数の外部表現（実際には "" で囲まれるが、省略して登録する）
 */
using CommandLineArgTestParam = std::tuple<std::wstring, std::wstring>;

//! コマンドライン引数テストのためのフィクスチャクラス
class CommandLineArgTest : public ::testing::TestWithParam<CommandLineArgTestParam> {};

/*!
 * @brief コマンドライン引数テスト：文字列パラメータの書き出し
 *
 * エスケープが必要な文字はエスケープし、引用符で囲む
 */
TEST_P(CommandLineArgTest, write001)
{
	const auto& inner = std::get<0>(GetParam());
	const auto& outer = std::get<1>(GetParam());

	const auto data = std::format(LR"("{}")", outer);

	ASSERT_THAT(cxx::QuoteArg(inner), StrEq(data));
}

/*!
 * @brief コマンドライン引数テスト：文字列パラメータの読み取り
 *
 * 引用符の囲みを外し、エスケープされた文字の復元を行う
 */
TEST_P(CommandLineArgTest, read001)
{
	const auto& inner = std::get<0>(GetParam());
	const auto& outer = std::get<1>(GetParam());

	const auto data = std::format(LR"("{}")", outer);

	ASSERT_THAT(cxx::ParseArg(data), StrEq(inner));
}

/*!
 * @brief パラメータテストをインスタンス化する
 */
INSTANTIATE_TEST_SUITE_P(CommandLineArgCases
	, CommandLineArgTest
	, ::testing::Values(
		CommandLineArgTestParam{ LR"(途中に"を含む)",	LR"(途中に""を含む)" },
		CommandLineArgTestParam{ LR"(途中に を含む)",	LR"(途中に を含む)" },
		CommandLineArgTestParam{ LR"(途中に\tを含む)",	LR"(途中に\tを含む)" },
		CommandLineArgTestParam{ LR"(途中に\"を含む)",	LR"(途中に\\""を含む)" },
		CommandLineArgTestParam{ LR"(途中に\\"を含む)",	LR"(途中に\\\\""を含む)" },
		CommandLineArgTestParam{ LR"(末尾に\)",			LR"(末尾に\\)" },
		CommandLineArgTestParam{ LR"(末尾に\\)",		LR"(末尾に\\\\)" },
		CommandLineArgTestParam{ LR"(末尾に\")",		LR"(末尾に\\"")" }
	)
);

/*!
 * @brief コマンドライン引数テスト：VCランタイムの書き方の \" の読み取り
 */
TEST(ParseArg, EscapedQuote)
{
	EXPECT_THAT(cxx::ParseArg(LR"("途中に\"を含む")"), StrEq(LR"(途中に"を含む)"));
	EXPECT_THAT(cxx::ParseArg(LR"("途中に\\\"を含む")"), StrEq(LR"(途中に\"を含む)"));
	EXPECT_THAT(cxx::ParseArg(LR"("a\"""b""c")"), StrEq(LR"(a""b"c)"));
}

} // namespace winmain
