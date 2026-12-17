/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "window/FakeEditWindow.hpp"

#include "_main/CAppMode.h"
#include "dlg/MockCDlgOpenFile.hpp"
#include "util/format.h"

#include <format>
#include <string>

namespace fileclose_test {

using window_test::EditWindowTest;
using window_test::LongPath;
using window_test::OwnWindow;

// ---------------------------------------------------------------------------
// 閉じるときの保存確認
// ---------------------------------------------------------------------------

//! CEditDoc::OnFileClose() のテスト。メッセージと「名前を付けて保存」のダイアログはモックで答える
struct FileCloseConfirmTest : public EditWindowTest {
	BOOL& grepExitConfirm = GetDllShareData().m_Common.m_sSearch.m_bGrepExitConfirm;
	const BOOL savedGrepExitConfirm = grepExitConfirm;
	std::wstring shown;	//!< 最後に出たメッセージ

	void SetUp() override
	{
		EditWindowTest::SetUp();
		CDlgOpenFile::setInstance<MockCDlgOpenFile>();
	}

	void TearDown() override
	{
		CDlgOpenFile::resetInstance();
		grepExitConfirm = savedGrepExitConfirm;
		CAppMode::getInstance()->m_bDebugMode = false;
		pcEditDoc->m_cDocFileOperation.DoFileUnlock();
		pcEditDoc->m_cDocFile.ClearFileTime();
		EditWindowTest::TearDown();
	}

	//! 文書を、編集したファイルにする
	std::wstring SetModifiedFile() const
	{
		folder.AddFile(L"a.txt", "OLD\r\n");
		AddString(L"EDITED\r\n");
		const auto path = LongPath(folder.Path() / L"a.txt");
		pcEditDoc->m_cDocFile.SetFilePath(path.c_str());
		pcEditDoc->m_cDocEditor.m_bIsDocModified = true;
		return path;
	}

	//! 文書を、Grep の結果にする(Grep の直後は未編集)
	static void SetGrepResult(const std::wstring& key)
	{
		CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode = true;
		CAppMode::getInstance()->m_szGrepKey.Assign(key.c_str());
	}

	//! 閉じてよいかを調べる
	static bool Close(bool bGrepNoConfirm = false)
	{
		return pcEditDoc->OnFileClose(bGrepNoConfirm) != FALSE;
	}

	//! メッセージが 1 回だけ出て answer で答えるときに、閉じてよいかを調べる
	bool CloseWithAnswer(int answer)
	{
		shown.clear();
		EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).WillOnce([this, answer](HWND, LPCWSTR lpText, LPCWSTR, UINT, WORD) {
			shown = lpText ? lpText : L"";
			return answer;
		});
		return Close();
	}

	//! 「名前を付けて保存」のダイアログが 1 回だけ出て、キャンセルされるようにする
	static void ExpectSaveDialogCanceled()
	{
		auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
		EXPECT_CALL(cDlgOpenFile, DoModalSaveDlg(_, _)).WillOnce(Return(false));
	}

	//! Grep の結果の文書の名前(rest は、検索キーを切り詰めたときに付くもの)
	static std::wstring GrepTitle(const std::wstring& key, const std::wstring& rest)
	{
		return strprintf(LS(STR_TITLE_GREP), key.c_str(), rest.c_str());
	}

	//! title の付いたメッセージの文言
	static std::wstring MessageText(UINT id, const std::wstring& title)
	{
		return strprintf(LS(id), title.c_str());
	}
};

//! 変更していない文書は、確認しないで閉じる
TEST_F(FileCloseConfirmTest, UnmodifiedDocument)
{
	EXPECT_THAT(Close(), IsTrue());
}

//! アウトプットウィンドウ(デバッグモニター)は、変更していても確認しない
TEST_F(FileCloseConfirmTest, DebugMonitor)
{
	pcEditDoc->m_cDocEditor.m_bIsDocModified = true;
	CAppMode::getInstance()->m_bDebugMode = true;
	EXPECT_THAT(Close(), IsTrue());
}

//! Grep の実行中は閉じない
TEST_F(FileCloseConfirmTest, GrepRunning)
{
	auto& running = CEditApp::getInstance()->m_pcGrepAgent->m_bGrepRunning;
	running = true;
	const auto closed = CloseWithAnswer(IDOK);
	running = false;

	EXPECT_THAT(closed, IsFalse());
	EXPECT_THAT(shown, StrEq(LS(STR_GREP_RUNNINNG)));
}

//! Grep の結果は、呼び出し元が確認しないと指定したときと、設定がオフのときは、編集していても確認しない
TEST_F(FileCloseConfirmTest, GrepResultWithoutConfirm)
{
	SetGrepResult(L"HIT");
	pcEditDoc->m_cDocEditor.m_bIsDocModified = true;

	grepExitConfirm = TRUE;
	EXPECT_THAT(Close(true), IsTrue());

	grepExitConfirm = FALSE;
	EXPECT_THAT(Close(false), IsTrue());
}

//! Grep の結果は、設定がオンなら、編集していなくても検索キーを見せて確認する
TEST_F(FileCloseConfirmTest, GrepResultWithConfirm)
{
	grepExitConfirm = TRUE;
	SetGrepResult(L"HIT");
	const auto title = GrepTitle(L"HIT", L"");

	EXPECT_THAT(CloseWithAnswer(IDNO), IsTrue());
	EXPECT_THAT(shown, StrEq(MessageText(STR_ERR_DLGEDITDOC31, title)));
	EXPECT_THAT(CloseWithAnswer(IDCANCEL), IsFalse());
}

//! 長い検索キーは、64 文字までにして「...」を付ける
TEST_F(FileCloseConfirmTest, LongGrepKeyIsShortened)
{
	grepExitConfirm = TRUE;
	SetGrepResult(std::wstring(100, L'a'));
	const auto title = GrepTitle(std::wstring(64, L'a'), L"...");

	EXPECT_THAT(CloseWithAnswer(IDNO), IsTrue());
	EXPECT_THAT(shown, StrEq(MessageText(STR_ERR_DLGEDITDOC31, title)));
}

//! 変更したファイルは、パスを見せて確認する。「いいえ」は保存しないで閉じ、「キャンセル」は閉じない
TEST_F(FileCloseConfirmTest, ModifiedFile)
{
	const auto path = SetModifiedFile();

	EXPECT_THAT(CloseWithAnswer(IDNO), IsTrue());
	EXPECT_THAT(shown, StrEq(MessageText(STR_ERR_DLGEDITDOC31, path)));
	EXPECT_THAT(CloseWithAnswer(IDCANCEL), IsFalse());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), StrEq("OLD\r\n"));
}

//! 変更したファイルで「はい」なら、上書き保存して閉じる
TEST_F(FileCloseConfirmTest, SavesModifiedFile)
{
	SetModifiedFile();

	EXPECT_THAT(CloseWithAnswer(IDYES), IsTrue());
	EXPECT_THAT(pcEditDoc->m_cDocEditor.IsModified(), IsFalse());
	pcEditDoc->m_cDocFileOperation.DoFileUnlock();
	EXPECT_THAT(folder.ReadFile(L"a.txt"), ::testing::HasSubstr("EDITED\r\n"));
}

//! 無題の文書は、番号を見せて確認する。「はい」の後のダイアログをキャンセルしたら閉じない
TEST_F(FileCloseConfirmTest, UntitledDocument)
{
	OwnWindow own(7);
	pcEditDoc->m_cDocEditor.m_bIsDocModified = true;
	const auto title = std::format(L"{}7", LS(STR_NO_TITLE1));
	ExpectSaveDialogCanceled();

	EXPECT_THAT(CloseWithAnswer(IDYES), IsFalse());
	EXPECT_THAT(shown, StrEq(MessageText(STR_ERR_DLGEDITDOC31, title)));
}

//! ビューモードでは、上書きではなく「名前を付けて保存」になる
TEST_F(FileCloseConfirmTest, ViewMode)
{
	const auto path = SetModifiedFile();
	CAppMode::getInstance()->SetViewMode(true);
	ExpectSaveDialogCanceled();

	EXPECT_THAT(CloseWithAnswer(IDYES), IsFalse());
	EXPECT_THAT(shown, StrEq(MessageText(STR_ERR_DLGEDITDOC30, path)));
	EXPECT_THAT(CloseWithAnswer(IDNO), IsTrue());
	EXPECT_THAT(CloseWithAnswer(IDCANCEL), IsFalse());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), StrEq("OLD\r\n"));
}

//! 文字コードセットだけを変えたときも確認する。「キャンセル」なら、変えた文字コードセットを元に戻す
TEST_F(FileCloseConfirmTest, CharCodeSetChanged)
{
	const auto path = SetModifiedFile();
	pcEditDoc->m_cDocEditor.m_bIsDocModified = false;
	auto& docFile = pcEditDoc->m_cDocFile;
	FILETIME fileTime{ 1, 1 };	// 0 なら新しい文書とみなされ、文字コードセットの変更を調べない
	docFile.SetFileTime(fileTime);
	docFile.SetCodeSet(CODE_UTF8, false);
	docFile.SetCodeSetChg(CODE_EUC, false);

	EXPECT_THAT(CloseWithAnswer(IDNO), IsTrue());
	EXPECT_THAT(shown, StrEq(MessageText(STR_CHANGE_CHARSET, path)));
	EXPECT_THAT(docFile.GetCodeSet(), Eq(CODE_EUC));

	EXPECT_THAT(CloseWithAnswer(IDCANCEL), IsFalse());
	EXPECT_THAT(docFile.GetCodeSet(), Eq(CODE_UTF8));
	EXPECT_THAT(docFile.IsChgCodeSet(), IsFalse());
}

} // namespace fileclose_test
