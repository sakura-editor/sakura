/*! @file */
/*
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include <tchar.h>
#include <Windows.h>

#include "basis/GrepInfo.h"
#include "_main/CCommandLine.h"
#include "dlg/CDlgGrepReplace.h"
#include "env/CDataProfile.h"
#include "env/CShareData_IO.h"
#include "grep/CGrepEnumKeys.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "window/EditorTestSuite.hpp"

/*!
 * 同型との等価比較
 *
 * @param rhs 比較対象
 * @retval true 等しい
 * @retval false 等しくない
 */
bool operator == (const GrepInfo& lhs, const GrepInfo& rhs) noexcept {
	if (&lhs == &rhs) return true;
	return lhs.cmGrepKey == rhs.cmGrepKey
		&& lhs.cmGrepRep == rhs.cmGrepRep
		&& lhs.cmGrepFile == rhs.cmGrepFile
		&& lhs.cmGrepFolder == rhs.cmGrepFolder
		&& lhs.sGrepSearchOption == rhs.sGrepSearchOption
		&& lhs.bGrepCurFolder == rhs.bGrepCurFolder
		&& lhs.bGrepStdout == rhs.bGrepStdout
		&& lhs.bGrepHeader == rhs.bGrepHeader
		&& lhs.bGrepSubFolder == rhs.bGrepSubFolder
		&& lhs.nGrepCharSet == rhs.nGrepCharSet
		&& lhs.nGrepOutputStyle == rhs.nGrepOutputStyle
		&& lhs.nGrepOutputLineType == rhs.nGrepOutputLineType
		&& lhs.bGrepOutputFileOnly == rhs.bGrepOutputFileOnly
		&& lhs.bGrepOutputBaseFolder == rhs.bGrepOutputBaseFolder
		&& lhs.bGrepSeparateFolder == rhs.bGrepSeparateFolder
		&& lhs.bGrepReplace == rhs.bGrepReplace
		&& lhs.bGrepPaste == rhs.bGrepPaste
		&& lhs.bGrepBackup == rhs.bGrepBackup
		&& lhs.bGrepExceptFileRegexp == rhs.bGrepExceptFileRegexp;
}

/*!
 * 同型との否定の等価比較
 *
 * @param rhs 比較対象
 * @retval true 等しくない
 * @retval false 等しい
 */
bool operator != (const GrepInfo& lhs, const GrepInfo& rhs) noexcept
{
	return !(lhs == rhs);
}

/*!
 * @brief 等価比較演算子のテスト
 *  初期値同士の等価比較を行う
 */
TEST(GrepInfo, operatorEqualSame)
{
	GrepInfo value, other;
	ASSERT_THAT(value, Eq(std::ref(other)));
}

/*!
 * @brief 等価比較演算子のテスト
 *  自分自身との等価比較を行う
 */
TEST(GrepInfo, operatorEqualBySelf)
{
	GrepInfo value;
	ASSERT_THAT(value, Eq(std::ref(value)));	// 写しではなく同じオブジェクトと比べる
}

/*!
 * @brief 否定の等価比較演算子のテスト
 *  メンバの値を変えて、等価比較を行う
 *
 *  合格条件：メンバの値が1つでも違ったら不一致を検出できること。
 */
TEST(GrepInfo, operatorNotEqual)
{
	GrepInfo value, other;

	value.cmGrepKey = L"ぐれっぷ";
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.cmGrepKey = other.cmGrepKey;

	value.cmGrepRep = L"ちかん";
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.cmGrepRep = other.cmGrepRep;

	value.cmGrepFile = L"#.git;*.*";
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.cmGrepFile = other.cmGrepFile;

	value.cmGrepFolder = L"C:\\work\\sakura";
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.cmGrepFolder = other.cmGrepFolder;

	value.sGrepSearchOption.bRegularExp = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.sGrepSearchOption = other.sGrepSearchOption;

	value.sGrepSearchOption.bLoHiCase = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.sGrepSearchOption = other.sGrepSearchOption;

	value.sGrepSearchOption.bWordOnly = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.sGrepSearchOption = other.sGrepSearchOption;

	value.bGrepCurFolder = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepCurFolder = other.bGrepCurFolder;

	value.bGrepStdout = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepStdout = other.bGrepStdout;

	value.bGrepHeader = false;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepHeader = other.bGrepHeader;

	value.bGrepSubFolder = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepSubFolder = other.bGrepSubFolder;

	value.nGrepCharSet = CODE_EUC;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.nGrepCharSet = other.nGrepCharSet;

	value.nGrepOutputStyle = 2;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.nGrepOutputStyle = other.nGrepOutputStyle;

	value.nGrepOutputLineType = 2;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.nGrepOutputLineType = other.nGrepOutputLineType;

	value.bGrepOutputFileOnly = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepOutputFileOnly = other.bGrepOutputFileOnly;

	value.bGrepOutputBaseFolder = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepOutputBaseFolder = other.bGrepOutputBaseFolder;

	value.bGrepSeparateFolder = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepSeparateFolder = other.bGrepSeparateFolder;

	value.bGrepReplace = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepReplace = other.bGrepReplace;

	value.bGrepPaste = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepPaste = other.bGrepPaste;

	value.bGrepBackup = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepBackup = other.bGrepBackup;

	value.bGrepExceptFileRegexp = true;
	ASSERT_THAT(value, Ne(std::ref(other)));
	value.bGrepExceptFileRegexp = other.bGrepExceptFileRegexp;
}

/*!
 * @brief 等価比較演算子のテスト
 *  期待結果EQ,期待結果NEでは判定できない、逆条件のテストを行う
 */
TEST(GrepInfo, operatorEqualAndNotEqual)
{
	// 初期値同士の比較(等価になる)
	GrepInfo v1, v2;

	EXPECT_THAT(v1 == v2, IsTrue());
	EXPECT_THAT(v1 != v2, IsFalse());

	// 初期値と値を変えた値の比較(不一致になる)
	v2.bGrepBackup = true;
	EXPECT_THAT(v1 == v2, IsFalse());
	EXPECT_THAT(v1 != v2, IsTrue());
}

/*!
 * @brief GrepInfo::Normalized() のテスト
 *  補正対象以外のメンバがそのまま引き継がれること
 */
TEST(GrepInfo, Normalized_KeepsOtherMembers)
{
	GrepInfo gi;
	gi.bGrepSubFolder = true;
	gi.bGrepStdout = true;
	gi.bGrepHeader = false;
	gi.nGrepCharSet = CODE_EUC;
	gi.nGrepOutputLineType = 1;
	gi.nGrepOutputStyle = 2;
	gi.bGrepOutputFileOnly = true;
	gi.bGrepOutputBaseFolder = true;
	gi.bGrepSeparateFolder = true;
	gi.bGrepReplace = false;
	gi.bGrepPaste = true;
	gi.bGrepBackup = true;

	const GrepInfo normalized = gi.Normalized();

	EXPECT_THAT(normalized.bGrepSubFolder, IsTrue());
	EXPECT_THAT(normalized.bGrepStdout, IsTrue());
	EXPECT_THAT(normalized.bGrepHeader, IsFalse());
	EXPECT_THAT(normalized.nGrepCharSet, Eq(CODE_EUC));
	EXPECT_THAT(normalized.nGrepOutputLineType, Eq(1));
	EXPECT_THAT(normalized.nGrepOutputStyle, Eq(2));
	EXPECT_THAT(normalized.bGrepOutputFileOnly, IsTrue());
	EXPECT_THAT(normalized.bGrepOutputBaseFolder, IsTrue());
	EXPECT_THAT(normalized.bGrepSeparateFolder, IsTrue());
	EXPECT_THAT(normalized.bGrepReplace, IsFalse());
	EXPECT_THAT(normalized.bGrepPaste, IsTrue());
	EXPECT_THAT(normalized.bGrepBackup, IsTrue());
}

/*!
 * @brief GrepInfo の既定値と Normalized() で、除外ファイルの正規表現の指定が保たれること
 */
TEST(GrepInfo, ExceptFileRegexp_DefaultAndNormalized)
{
	GrepInfo gi;
	EXPECT_THAT(gi.bGrepExceptFileRegexp, IsFalse());

	gi.bGrepExceptFileRegexp = true;
	gi.bGrepReplace = true;
	gi.nGrepOutputLineType = 2;
	const GrepInfo normalized = gi.Normalized();
	EXPECT_THAT(normalized.bGrepExceptFileRegexp, IsTrue());
}

/*!
 * @brief GrepInfo::Normalized() のテスト
 *  Grep置換では「一致しなかった行を出力」が行単位出力に落ちること
 */
TEST(GrepInfo, Normalized_ReplaceDisablesNoHitLine)
{
	GrepInfo gi;
	gi.bGrepReplace = true;
	gi.nGrepOutputLineType = 2;	// 否ヒット行を出力

	const GrepInfo normalized = gi.Normalized();

	EXPECT_THAT(normalized.bGrepReplace, IsTrue());
	EXPECT_THAT(normalized.nGrepOutputLineType, Eq(1));	// 行単位に落ちる
}

/*!
 * @brief GrepInfo::Normalized() のテスト
 *  Grep置換でなければ「一致しなかった行を出力」がそのまま残ること
 */
TEST(GrepInfo, Normalized_KeepsNoHitLineWhenNotReplace)
{
	GrepInfo gi;
	gi.bGrepReplace = false;
	gi.nGrepOutputLineType = 2;

	const GrepInfo normalized = gi.Normalized();

	EXPECT_THAT(normalized.bGrepReplace, IsFalse());
	EXPECT_THAT(normalized.nGrepOutputLineType, Eq(2));
}

/*!
 * @brief GrepInfo::Normalized() のテスト
 *  結果出力形式が「結果のみ」のときだけ、ベースフォルダー表示・フォルダー毎に表示が外れること
 */
TEST(GrepInfo, Normalized_ResultOnlyDisablesFolderHeadings)
{
	for (const int style : { 1, 2, 3 }) {
		GrepInfo gi;
		gi.nGrepOutputStyle = style;
		gi.bGrepOutputBaseFolder = true;
		gi.bGrepSeparateFolder = true;

		const GrepInfo normalized = gi.Normalized();

		EXPECT_THAT(normalized.nGrepOutputStyle, Eq(style));
		EXPECT_THAT(normalized.bGrepOutputBaseFolder, Eq(style != 3)) << style;
		EXPECT_THAT(normalized.bGrepSeparateFolder, Eq(style != 3)) << style;
	}
}

/*!
 * @brief GrepInfo::Normalized() のテスト
 *  元のオブジェクトが変更されないこと
 */
TEST(GrepInfo, Normalized_DoesNotModifySelf)
{
	GrepInfo gi;
	gi.bGrepReplace = true;
	gi.nGrepOutputLineType = 2;

	const GrepInfo normalized = gi.Normalized();

	EXPECT_THAT(gi.nGrepOutputLineType, Eq(2));
	EXPECT_THAT(normalized.nGrepOutputLineType, Eq(1));
}

/*!
 * @brief GrepInfo::MakeCommandLine() のテスト
 *  既定値では、出力形式だけが -GOPT に付き、-GREPR は付かない
 */
TEST(GrepInfo, MakeCommandLine_Default)
{
	GrepInfo gi;
	gi.cmGrepKey.SetString(L"key");
	gi.cmGrepFile.SetString(L"*.txt");
	gi.cmGrepFolder.SetString(LR"(C:\work)");
	const std::wstring expected = LR"(-GREPMODE -GKEY="key" -GFILE="*.txt" -GFOLDER="C:\work" -GCODE=0 -GOPT=1)";	// 引用符を含むのでマクロの外で作る(C2017 の回避)
	EXPECT_THAT(gi.MakeCommandLine(), StrEq(expected));
}

/*!
 * @brief GrepInfo::MakeCommandLine() のテスト
 *  すべての項目を既定値以外にしたコマンドラインを解析すると、元と同じになる(引用符を含む値も)
 */
TEST(GrepInfo, MakeCommandLine_RoundTrip)
{
	GrepInfo gi;
	gi.cmGrepKey.SetString(LR"(a"b)");
	gi.cmGrepRep.SetString(LR"(c"d)");
	gi.cmGrepFile.SetString(LR"(*.txt;!"x,y.txt")");
	gi.cmGrepFolder.SetString(LR"(C:\a b)");
	gi.sGrepSearchOption.bLoHiCase = true;
	gi.sGrepSearchOption.bRegularExp = true;
	gi.sGrepSearchOption.bWordOnly = true;
	gi.bGrepCurFolder = true;
	gi.bGrepStdout = true;
	gi.bGrepHeader = false;
	gi.bGrepSubFolder = true;
	gi.nGrepCharSet = CODE_UTF8;
	gi.nGrepOutputStyle = 3;
	gi.nGrepOutputLineType = 2;
	gi.bGrepOutputFileOnly = true;
	gi.bGrepOutputBaseFolder = true;
	gi.bGrepSeparateFolder = true;
	gi.bGrepReplace = true;
	gi.bGrepPaste = true;
	gi.bGrepBackup = true;
	gi.bGrepExceptFileRegexp = true;

	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(gi.MakeCommandLine().c_str(), false);
	EXPECT_THAT(cCommandLine.GetGrepInfoRef() == gi, IsTrue());
}

/*!
 * @brief GrepInfo::MakeCommandLine() のテスト
 *  \ や \" で終わる検索キー・置換後の文字列・フォルダーも、解析で元に戻る(ドライブの直下のフォルダーは \ で終わる)
 */
TEST(GrepInfo, MakeCommandLine_TrailingBackslashRoundTrip)
{
	for (const auto& key : { LR"(key)", LR"(\)", LR"(\\)", LR"(C:\a b\)", LR"(\")", LR"("\")" }) {
		GrepInfo gi;
		gi.cmGrepKey.SetString(key);
		gi.cmGrepRep.SetString(key);
		gi.bGrepReplace = true;
		gi.cmGrepFile.SetString(L"*.txt");
		gi.cmGrepFolder.SetString(LR"(C:\)");
		gi.bGrepSubFolder = true;

		CCommandLine cCommandLine;
		cCommandLine.ParseCommandLine(gi.MakeCommandLine().c_str(), false);
		EXPECT_THAT(cCommandLine.GetGrepInfoRef() == gi, IsTrue()) << gi.MakeCommandLine();
	}
}

/*!
 * @brief GrepInfo::MakeCommandLine() のテスト
 *  結果出力(該当部分・該当行・否ヒット行)と結果出力形式(1〜3)の組み合わせが、解析で元に戻る
 */
TEST(GrepInfo, MakeCommandLine_OutputRoundTrip)
{
	for (const int lineType : { 0, 1, 2 }) {
		for (const int style : { 1, 2, 3 }) {
			GrepInfo gi;
			gi.cmGrepKey.SetString(L"key");
			gi.cmGrepFile.SetString(L"*.txt");
			gi.cmGrepFolder.SetString(LR"(C:\work)");
			gi.nGrepOutputLineType = lineType;
			gi.nGrepOutputStyle = style;

			CCommandLine cCommandLine;
			cCommandLine.ParseCommandLine(gi.MakeCommandLine().c_str(), false);
			EXPECT_THAT(cCommandLine.GetGrepInfoRef() == gi, IsTrue()) << "lineType=" << lineType << " style=" << style;
		}
	}
}

/*!
 * @brief GrepInfo::MakeCommandLineOptions() のテスト
 *  結果出力形式が範囲外なら付けない(解析側の既定値 1 になる)
 */
TEST(GrepInfo, MakeCommandLineOptions_OutputStyleOutOfRange)
{
	GrepInfo gi;
	gi.nGrepOutputStyle = 0;
	EXPECT_THAT(gi.MakeCommandLineOptions(), IsEmpty());
}

/*!
 * CDlgGrep を構築するテストのためのフィクスチャクラス
 *
 * CDlgGrep のコンストラクタはウィンドウを作らずメンバを初期化するだけだが、
 * 基底の CDialog が共有データの取得を検証するため、先に用意しておく必要がある。
 */
class CDlgGrepTest : public ::testing::Test, public window::EditorTestSuite {
protected:
	static void SetUpTestSuite() { SetUpEditor(); }
	static void TearDownTestSuite() { TearDownEditor(); }
};

/*!
 * @brief CDlgGrep::MakeGrepInfo() のテスト
 *  ダイアログの設定内容が GrepInfo の対応するメンバへ移されること
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_CopiesDialogSettings)
{
	CDlgGrep dlg;
	dlg.m_strText = L"ぐれっぷ";
	dlg.m_szFile = L"*.cpp";
	dlg.m_szFolder = L"C:\\work\\sakura";
	dlg.m_bSubFolder = TRUE;
	dlg.m_sSearchOption.bRegularExp = true;
	dlg.m_nGrepCharSet = CODE_EUC;
	dlg.m_nGrepOutputStyle = 2;
	dlg.m_nGrepOutputLineType = 2;
	dlg.m_bGrepOutputFileOnly = true;
	dlg.m_bGrepOutputBaseFolder = true;
	dlg.m_bGrepSeparateFolder = true;

	const GrepInfo gi = dlg.MakeGrepInfo();

	EXPECT_THAT(gi.cmGrepKey.GetStringPtr(), StrEq(L"ぐれっぷ"));
	EXPECT_THAT(gi.cmGrepFile.GetStringPtr(), StrEq(L"*.cpp"));
	EXPECT_THAT(gi.cmGrepFolder.GetStringPtr(), StrEq(L"C:\\work\\sakura"));
	EXPECT_THAT(gi.sGrepSearchOption.bRegularExp, IsTrue());
	EXPECT_THAT(gi.bGrepSubFolder, IsTrue());
	EXPECT_THAT(gi.nGrepCharSet, Eq(CODE_EUC));
	EXPECT_THAT(gi.nGrepOutputStyle, Eq(2));
	EXPECT_THAT(gi.nGrepOutputLineType, Eq(2));
	EXPECT_THAT(gi.bGrepOutputFileOnly, IsTrue());
	EXPECT_THAT(gi.bGrepOutputBaseFolder, IsTrue());
	EXPECT_THAT(gi.bGrepSeparateFolder, IsTrue());

	// Grep置換ではないので置換系は落ちている
	EXPECT_THAT(gi.bGrepReplace, IsFalse());
	EXPECT_THAT(gi.bGrepPaste, IsFalse());
	EXPECT_THAT(gi.bGrepBackup, IsFalse());

	// 従来 Command_GREP が直接渡していた既定値
	EXPECT_THAT(gi.bGrepCurFolder, IsFalse());
	EXPECT_THAT(gi.bGrepStdout, IsFalse());
	EXPECT_THAT(gi.bGrepHeader, IsTrue());
}

/*!
 * @brief CDlgGrep::MakeGrepInfo() のテスト
 *  除外ファイル・除外フォルダーがファイルパターンに pack されること
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_PacksExcludePatterns)
{
	CDlgGrep dlg;
	dlg.m_szFile = L"*.cpp";
	dlg.m_szExcludeFile = L"*.bak";
	dlg.m_szExcludeFolder = L"obj";

	const GrepInfo gi = dlg.MakeGrepInfo();

	// 除外フォルダー(#)が先、除外ファイル(!)が後ろに連結される
	EXPECT_THAT(gi.cmGrepFile.GetStringPtr(), StrEq(L"*.cpp;#obj;!*.bak"));
}

/*!
 * @brief CDlgGrep::MakeGrepInfo() のテスト
 *  引用符で囲んだカンマ入りの除外パターンが分割されずに pack されること (#2677)
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_PacksExcludePatternsWithComma)
{
	CDlgGrep dlg;
	dlg.m_szFile = L"*.*";
	dlg.m_szExcludeFile = L"\"a,b.txt\"";
	dlg.m_szExcludeFolder = L"\"obj,old\"";

	const GrepInfo gi = dlg.MakeGrepInfo();

	// 引用符で囲み直さず、接頭辞の後ろにそのまま連結される
	EXPECT_THAT(gi.cmGrepFile.GetStringPtr(), StrEq(L"*.*;#\"obj,old\";!\"a,b.txt\""));

	// Grep 実行側で解析すると、除外パターンが1要素のまま復元される
	CGrepEnumKeys keys;
	EXPECT_THAT(keys.SetFileKeys(gi.cmGrepFile.GetStringPtr()), Eq(0));
	EXPECT_THAT(std::vector<std::wstring>(keys.m_vecSearchFileKeys.cbegin(), keys.m_vecSearchFileKeys.cend()), Eq(std::vector<std::wstring>({ L"*.*" })));
	EXPECT_THAT(std::vector<std::wstring>(keys.m_vecExceptFileKeys.cbegin(), keys.m_vecExceptFileKeys.cend()), Eq(std::vector<std::wstring>({ L"a,b.txt" })));
	EXPECT_THAT(std::vector<std::wstring>(keys.m_vecExceptFolderKeys.cbegin(), keys.m_vecExceptFolderKeys.cend()), Eq(std::vector<std::wstring>({ L"obj,old" })));
}

/*!
 * @brief CDlgGrep::MakeGrepInfo() のテスト
 *  空白入りの除外パターンは、引用符が接頭辞の後ろに付いた形で pack されること
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_PacksExcludePatternsWithSpace)
{
	CDlgGrep dlg;
	dlg.m_szFile = L"*.cpp";
	dlg.m_szExcludeFile = L"\"a b.txt\"";
	dlg.m_szExcludeFolder = L"\"x y\"";

	const GrepInfo gi = dlg.MakeGrepInfo();

	EXPECT_THAT(gi.cmGrepFile.GetStringPtr(), StrEq(L"*.cpp;#\"x y\";!\"a b.txt\""));
}

/*!
 * @brief CDlgGrepReplace::MakeGrepInfo() のテスト
 *  基底の内容に置換固有の項目が足されること
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_ReplaceDialogAddsReplaceFields)
{
	CDlgGrepReplace dlg;
	dlg.m_strText = L"before";
	dlg.m_strText2 = L"after";
	dlg.m_szFile = L"*.cpp";
	dlg.m_szFolder = L"C:\\work";
	dlg.m_bPaste = true;
	dlg.m_bBackup = true;

	const GrepInfo gi = dlg.MakeGrepInfo();

	EXPECT_THAT(gi.cmGrepKey.GetStringPtr(), StrEq(L"before"));
	EXPECT_THAT(gi.cmGrepRep.GetStringPtr(), StrEq(L"after"));
	EXPECT_THAT(gi.cmGrepFile.GetStringPtr(), StrEq(L"*.cpp"));
	EXPECT_THAT(gi.bGrepReplace, IsTrue());
	EXPECT_THAT(gi.bGrepPaste, IsTrue());
	EXPECT_THAT(gi.bGrepBackup, IsTrue());
}

/*!
 * @brief CDlgGrep::MakeGrepInfo() のテスト
 *  除外ファイルの正規表現の指定が GrepInfo に写されること
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_CopiesExceptFileRegexp)
{
	CDlgGrep dlg;
	EXPECT_THAT(dlg.MakeGrepInfo().bGrepExceptFileRegexp, IsFalse());

	dlg.m_bGrepExceptFileRegexp = true;
	EXPECT_THAT(dlg.MakeGrepInfo().bGrepExceptFileRegexp, IsTrue());
}

/*!
 * @brief CDlgGrep::MakeGrepInfo() のテスト
 *  正規表現の除外ファイル(区切り文字を含むものは引用符付き)が、Grep 実行時の解析で正規表現として振り分けられること
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_ExceptFileRegexpRoundTrip)
{
	CDlgGrep dlg;
	dlg.m_szFile = L"*.cpp";
	dlg.m_szExcludeFile = LR"("\d{2,4}" ^a$)";
	dlg.m_bGrepExceptFileRegexp = true;

	const GrepInfo gi = dlg.MakeGrepInfo();
	const std::wstring expectedFile = LR"(*.cpp;!"\d{2,4}";!^a$)";	// 引用符を含むのでマクロの外で作る(C2017 の回避)
	EXPECT_THAT(gi.cmGrepFile.GetStringPtr(), StrEq(expectedFile));

	CGrepEnumKeys keys;
	ASSERT_THAT(keys.SetFileKeys(gi.cmGrepFile.GetStringPtr(), gi.bGrepExceptFileRegexp), Eq(0));
	EXPECT_THAT(keys.m_vecExceptFileRegexKeys, (VGrepEnumKeys{ LR"(\d{2,4})", L"^a$" }));
	EXPECT_THAT(keys.m_vecExceptFileKeys, IsEmpty());
}

/*!
 * @brief 共有データの既定値では、除外ファイルの正規表現はオフであること
 */
TEST_F(CDlgGrepTest, ShareDataDefault_ExceptFileRegexpIsOff)
{
	EXPECT_THAT(GetDllShareData().m_Common.m_sSearch.m_bGrepExceptFileRegexp, IsFalse());
}

/*!
 * @brief 共有データの Grep セクションの入出力のテスト
 *  履歴 4 種(対象ファイル・フォルダー・除外ファイル・除外フォルダー)を ini に書いて読み直すと、同じになること。
 *  区切り文字・引用符・=・日本語・上限の長さの値も、そのまま戻る
 */
TEST_F(CDlgGrepTest, ShareDataIoGrep_RoundTrip)
{
	//! protected の入出力の関数を呼ぶための派生クラス
	struct ShareDataIo : CShareData_IO {
		using CShareData_IO::ShareData_IO_Grep;
	};
	//! 履歴を文字列の配列にする
	const auto toVector = [](const auto& history) {
		std::vector<std::wstring> values;
		for (int i = 0; i < history.size(); ++i) {
			values.emplace_back(history[size_t(i)].c_str());
		}
		return values;
	};

	auto& keywords = GetDllShareData().m_sSearchKeywords;
	const auto saved = std::make_unique<SShare_SearchKeywords>(keywords);	// 後のテストに残さないよう、最後に戻す(大きいのでヒープに置く)

	const std::vector<std::wstring> files{ L"*.cpp;*.h", LR"(*.*;#"obj,old";!"a b.txt")", L"テスト*.txt", std::wstring(MAX_GREP_PATH - 1, L'x') };
	const std::vector<std::wstring> folders{ LR"(C:\a b)", LR"(C:\x;"C:\y;z")" };
	const std::vector<std::wstring> excludeFiles{ L"a=b.txt", L"*.bak *.tmp" };
	const std::vector<std::wstring> excludeFolders{ L".git;.svn", L"日本語" };
	keywords.m_aGrepFiles.clear();
	keywords.m_aGrepFolders.clear();
	keywords.m_aExcludeFiles.clear();
	keywords.m_aExcludeFolders.clear();
	for (const auto& value : files) { keywords.m_aGrepFiles.push_back(value.c_str()); }
	for (const auto& value : folders) { keywords.m_aGrepFolders.push_back(value.c_str()); }
	for (const auto& value : excludeFiles) { keywords.m_aExcludeFiles.push_back(value.c_str()); }
	for (const auto& value : excludeFolders) { keywords.m_aExcludeFolders.push_back(value.c_str()); }

	const auto iniPath = std::filesystem::temp_directory_path() / L"sakura_test_grepinfo_io.ini";
	{
		CDataProfile cProfile;
		cProfile.SetWritingMode();
		ShareDataIo::ShareData_IO_Grep(cProfile);
		EXPECT_THAT(cProfile.WriteProfile(iniPath), IsTrue());
	}

	keywords.m_aGrepFiles.clear();
	keywords.m_aGrepFolders.clear();
	keywords.m_aExcludeFiles.clear();
	keywords.m_aExcludeFolders.clear();
	{
		CDataProfile cProfile;
		cProfile.SetReadingMode();
		EXPECT_THAT(cProfile.ReadProfile(iniPath), IsTrue());
		ShareDataIo::ShareData_IO_Grep(cProfile);
	}
	EXPECT_THAT(toVector(keywords.m_aGrepFiles), Eq(files));
	EXPECT_THAT(toVector(keywords.m_aGrepFolders), Eq(folders));
	EXPECT_THAT(toVector(keywords.m_aExcludeFiles), Eq(excludeFiles));
	EXPECT_THAT(toVector(keywords.m_aExcludeFolders), Eq(excludeFolders));

	keywords = *saved;
	std::error_code ec;
	std::filesystem::remove(iniPath, ec);
}

/*!
 * @brief CDlgGrep::MakeGrepInfo() から、新しいウィンドウのコマンドラインへの往復のテスト
 *  ダイアログの設定から作った GrepInfo をコマンドラインにして解析すると、元と同じになること(空白・;・"・日本語・除外を含む)。
 *  解析した対象ファイルを Grep の実行側で分けると、除外も元のとおりに分かれる
 */
TEST_F(CDlgGrepTest, MakeGrepInfo_CommandLineRoundTrip)
{
	CDlgGrep dlg;
	dlg.m_strText = LR"(日本語 "key";x)";
	dlg.m_szFile = LR"(*.cpp;"a b.h")";
	dlg.m_szFolder = LR"(C:\a b;"C:\c;d")";
	dlg.m_szExcludeFile = LR"("x y.txt" *.bak)";
	dlg.m_szExcludeFolder = L"obj テスト";
	dlg.m_bSubFolder = TRUE;

	const GrepInfo gi = dlg.MakeGrepInfo();
	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(gi.MakeCommandLine().c_str(), false);
	const auto& parsed = cCommandLine.GetGrepInfoRef();
	EXPECT_THAT(parsed == gi, IsTrue());

	CGrepEnumKeys keys;
	EXPECT_THAT(keys.SetFileKeys(parsed.cmGrepFile.GetStringPtr()), Eq(0));
	EXPECT_THAT(keys.m_vecSearchFileKeys, (VGrepEnumKeys{ L"*.cpp", L"a b.h" }));
	EXPECT_THAT(keys.m_vecExceptFileKeys, (VGrepEnumKeys{ L"x y.txt", L"*.bak" }));
	EXPECT_THAT(keys.m_vecExceptFolderKeys, (VGrepEnumKeys{ L"obj", L"テスト" }));
}

/*!
 * @brief GrepInfo::MakeCommandLine() のテスト
 *  長い検索キー(2000 文字)も、コマンドラインにして解析すると元に戻ること
 */
TEST(GrepInfo, MakeCommandLine_LongKeyRoundTrip)
{
	GrepInfo gi;
	gi.cmGrepKey.SetString(std::wstring(2000, L'あ').c_str());
	gi.cmGrepFile.SetString(L"*.txt");
	gi.cmGrepFolder.SetString(LR"(C:\work)");

	CCommandLine cCommandLine;
	cCommandLine.ParseCommandLine(gi.MakeCommandLine().c_str(), false);
	EXPECT_THAT(cCommandLine.GetGrepInfoRef() == gi, IsTrue());
	EXPECT_THAT(cCommandLine.GetGrepInfoRef().cmGrepKey.GetStringLength(), Eq(2000));
}
