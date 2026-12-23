/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "grep/GrepTestSuite.hpp"

#include "dlg/CDlgGrep.h"
#include "dlg/CDlgGrepReplace.h"
#include "util/os/MockOle32.hpp"	// 行コピーを OleGetClipboard() のモックで渡す
#include "func/Funccode.h"
#include "env/DLLSHAREDATA.h"
#include "util/os/MockUser32.hpp"

#include "config/app_constants.h"

#include <algorithm>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <tuple>
#include <vector>

namespace grep_test {

/*!
	@brief GUI(Grep ダイアログ・Grep 置換ダイアログ)の経路のテスト

	編集ウィンドウに F_GREP_DIALOG / F_GREP_REPLACE_DLG を送り、ダイアログに値を入れて OK を押す。
	文書が無題・未編集なので、Grep は同じウィンドウで実行される(新しいプロセスを起動しない)。
*/
struct GrepDialogTest : public GrepTestSuite {
	TempFolder folder;
	CurrentDirectoryGuard currentDirectoryGuard;

	//! 基本のテストデータ(GrepCommandLineTest と同じ)
	void AddBasicFiles() const
	{
		folder.AddFile(L"a.txt", "HIT x HIT\r\nnone\r\nHIT\r\n");
		folder.AddFile(L"b.txt", "none\r\n");
		folder.AddFile(L"c.log", "HIT\r\n");
		folder.AddFile(LR"(sub\d.txt)", "HIT\r\n");
	}

	static void SetText(HWND hDlg, int id, std::wstring_view text)
	{
		::SetDlgItemTextW(hDlg, id, std::wstring(text).c_str());
	}

	static std::wstring GetText(HWND hDlg, int id)
	{
		std::wstring text(4096, L'\0');
		text.resize(::GetDlgItemTextW(hDlg, id, text.data(), int(text.size())));
		return text;
	}

	static void Check(HWND hDlg, int id, bool checked)
	{
		::CheckDlgButton(hDlg, id, checked ? BST_CHECKED : BST_UNCHECKED);
	}

	//! ラジオボタンのグループから 1 つを選ぶ
	static void SelectRadio(HWND hDlg, int id, std::initializer_list<int> group)
	{
		for (const auto item : group) {
			Check(hDlg, item, item == id);
		}
	}

	static void SelectOutputLineType(HWND hDlg, int id)
	{
		SelectRadio(hDlg, id, { IDC_RADIO_OUTPUTLINE, IDC_RADIO_OUTPUTMARKED, IDC_RADIO_NOHIT });
	}

	static void SelectOutputStyle(HWND hDlg, int id)
	{
		SelectRadio(hDlg, id, { IDC_RADIO_OUTPUTSTYLE1, IDC_RADIO_OUTPUTSTYLE2, IDC_RADIO_OUTPUTSTYLE3 });
	}

	//! 文字コードセットのコンボボックスで、項目データが code のものを選ぶ
	static void SelectCharset(HWND hDlg, ECodeType code)
	{
		const HWND hCombo = ::GetDlgItem(hDlg, IDC_COMBO_CHARSET);
		const auto count = int(::SendMessageW(hCombo, CB_GETCOUNT, 0, 0));
		for (int i = 0; i < count; ++i) {
			if (ECodeType(::SendMessageW(hCombo, CB_GETITEMDATA, i, 0)) == code) {
				::SendMessageW(hCombo, CB_SETCURSEL, i, 0);
				return;
			}
		}
		ADD_FAILURE() << "charset not found";
	}

	/*!
		共通の入力。前のテストの履歴・設定が残っていても結果が変わらないよう、すべての項目を明示する。
		出力は「該当部分」(一致した箇所ごとに数える)。
	*/
	void SetConditions(HWND hDlg, std::wstring_view key, std::wstring_view file) const
	{
		SetText(hDlg, IDC_COMBO_TEXT, key);
		SetText(hDlg, IDC_COMBO_FILE, file);
		SetText(hDlg, IDC_COMBO_FOLDER, folder.Path().native());
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, L"");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER, L"");
		Check(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP, false);
		Check(hDlg, IDC_CHK_WORD, false);
		Check(hDlg, IDC_CHK_LOHICASE, false);
		Check(hDlg, IDC_CHK_REGULAREXP, false);
		Check(hDlg, IDC_CHK_SUBFOLDER, true);
		SelectOutputLineType(hDlg, IDC_RADIO_OUTPUTMARKED);
		SelectOutputStyle(hDlg, IDC_RADIO_OUTPUTSTYLE1);
		Check(hDlg, IDC_CHECK_FILE_ONLY, false);
		Check(hDlg, IDC_CHECK_SEP_FOLDER, false);
		Check(hDlg, IDC_CHECK_BASE_PATH, false);
		SelectCharset(hDlg, CODE_AUTODETECT);
	}

	//! Grep ダイアログを開き、setup の後に OK を押す(受け付けられる前提)
	void AcceptGrepDialog(const std::function<void(HWND)>& setup)
	{
		dialog::ModalDialogCloser closer(L"Grep", [&setup](HWND hDlg) {
			setup(hDlg);
			SendDlgCommand(hDlg, IDOK);
		});
		FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_DIALOG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
	}

	/*!
		Grep ダイアログを開き、setup の後に OK を押す(入力エラーで受け付けられない前提)。
		表示されたメッセージの本文を返す。OK が拒否された後にキャンセルで閉じる。
	*/
	std::wstring RejectGrepDialog(const std::function<void(HWND)>& setup)
	{
		std::wstring shown;
		auto pUser32 = (MockUser32*)User32::getInstance();
		EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
			shown = text ? text : L"";
			return IDOK;
		}));
		dialog::ModalDialogCloser closer(L"Grep", [&setup](HWND hDlg) {
			setup(hDlg);
			SendDlgCommand(hDlg, IDOK);
			SendDlgCommand(hDlg, IDCANCEL);
		});
		FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_DIALOG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
		return shown;
	}

	//! Grep ダイアログを開き、setup の後にキャンセルで閉じる(ボタンの動作の確認用)
	void CancelGrepDialog(const std::function<void(HWND)>& setup)
	{
		dialog::ModalDialogCloser closer(L"Grep", [&setup](HWND hDlg) {
			setup(hDlg);
			SendDlgCommand(hDlg, IDCANCEL);
		});
		FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_DIALOG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
	}

	//! キーマクロの記録を始める(記録中のウィンドウをこの編集ウィンドウにし、記録を空にする)
	static void StartRecordingKeyMacro()
	{
		auto& flags = GetDllShareData().m_sFlags;
		flags.m_bRecordingKeyMacro = TRUE;
		flags.m_hwndRecordingKeyMacro = pcEditWnd->GetHwnd();
		pcSMacroMgr->Clear(STAND_KEYMACRO);
	}

	//! キーマクロの記録を終え、記録した内容を保存したファイルの中身を返す(何も記録していなければ空)
	std::string StopRecordingKeyMacro() const
	{
		auto& flags = GetDllShareData().m_sFlags;
		flags.m_bRecordingKeyMacro = FALSE;
		flags.m_hwndRecordingKeyMacro = nullptr;
		const auto path = folder.Path() / L"record.mac";
		EXPECT_THAT(pcSMacroMgr->Save(STAND_KEYMACRO, nullptr, path.c_str()), IsTrue());
		std::ifstream fs(path, std::ios::binary);
		return std::string((std::istreambuf_iterator<char>(fs)), std::istreambuf_iterator<char>());
	}
};

// ---------------------------------------------------------------------------
// OK で Grep が実行される
// ---------------------------------------------------------------------------

//! 基本: サブフォルダーを含めて一致した箇所ごとに数える
TEST_F(GrepDialogTest, Basic)
{
	AddBasicFiles();
	AcceptGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"HIT", L"*.txt"); });
	const auto text = GetDocumentText();
	EXPECT_THAT(Contains(text, MatchCountText(4)), IsTrue());
	EXPECT_THAT(Contains(text, L"d.txt"), IsTrue());
	EXPECT_THAT(Contains(text, L"c.log"), IsFalse());
}

//! 結果出力: 該当行 / 否該当行
TEST_F(GrepDialogTest, OutputLineTypes)
{
	AddBasicFiles();
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SelectOutputLineType(hDlg, IDC_RADIO_OUTPUTLINE);
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(3)), IsTrue());

	ResetDocument();
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SelectOutputLineType(hDlg, IDC_RADIO_NOHIT);
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(2)), IsTrue());
}

//! ファイル毎最初のみ・出力形式・フォルダー毎・ベースフォルダー
TEST_F(GrepDialogTest, OutputOptions)
{
	AddBasicFiles();
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		Check(hDlg, IDC_CHECK_FILE_ONLY, true);
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(2)), IsTrue());

	for (const auto style : { IDC_RADIO_OUTPUTSTYLE2, IDC_RADIO_OUTPUTSTYLE3 }) {
		ResetDocument();
		AcceptGrepDialog([this, style](HWND hDlg) {
			SetConditions(hDlg, L"HIT", L"*.txt");
			SelectOutputStyle(hDlg, style);
			Check(hDlg, IDC_CHECK_SEP_FOLDER, true);
			Check(hDlg, IDC_CHECK_BASE_PATH, true);
		});
		EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(4)), IsTrue()) << style;
	}
}

//! 単語単位・大文字小文字・正規表現(チェックボックスの操作を含む)
TEST_F(GrepDialogTest, SearchOptions)
{
	folder.AddFile(L"w.txt", "HIT HITS xHIT HIT. hit\r\n");
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		Check(hDlg, IDC_CHK_WORD, true);
		Check(hDlg, IDC_CHK_LOHICASE, true);
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(2)), IsTrue());

	ResetDocument();
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"H.T", L"*.txt");
		Check(hDlg, IDC_CHK_REGULAREXP, true);
		SendDlgCommand(hDlg, IDC_CHK_REGULAREXP);	// 正規表現のバージョン表示と「単語単位」の無効化
		Check(hDlg, IDC_CHK_LOHICASE, true);
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(4)), IsTrue());
}

/*!
	除外ファイル・除外フォルダーに「,」を含む名前(Issue #2677 の再現手順そのもの)

	修正前は除外欄の連結で「,」の位置で分割され、除外が a / obj になり、b.txt / old が検索対象に加わっていた。
	そのため a,b.txt と obj,old\x.txt がヒットし、obj\x.txt が除外されていた(ヒット 5 件)。
*/
TEST_F(GrepDialogTest, ExcludePatternsWithComma)
{
	for (const auto name : { L"a,b.txt", L"b.txt", L"keep.txt", LR"(obj,old\x.txt)", LR"(obj\x.txt)", LR"(old\x.txt)" }) {
		folder.AddFile(name, "HIT\r\n");
	}
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, LR"("a,b.txt")");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER, LR"("obj,old")");
	});
	const auto text = GetDocumentText();

	// 結果: 除外したものがヒットせず、除外していない obj\x.txt はヒットする
	EXPECT_THAT(Contains(text, MatchCountText(4)), IsTrue());
	EXPECT_THAT(LineContaining(text, L"a,b.txt(").empty(), IsTrue());
	EXPECT_THAT(LineContaining(text, LR"(obj,old\x.txt()").empty(), IsTrue());
	EXPECT_THAT(LineContaining(text, LR"(\obj\x.txt()").empty(), IsFalse());
	EXPECT_THAT(LineContaining(text, LR"(\old\x.txt()").empty(), IsFalse());

	// 条件の表示: 除外が分割されずに 1 つずつ表示される
	EXPECT_THAT(Contains(LineContaining(text, LS(STR_GREP_EXCLUDE_FILE)), L"a,b.txt"), IsTrue());
	EXPECT_THAT(Contains(LineContaining(text, LS(STR_GREP_EXCLUDE_FOLDER)), L"obj,old"), IsTrue());
}

/*!
	除外ファイルの欄の複数指定(引用符なし・引用符付きの混在)
*/
TEST_F(GrepDialogTest, ExcludeFields)
{
	AddBasicFiles();
	folder.AddFile(L"a,b.txt", "HIT\r\n");
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, LR"(a.txt "a,b.txt")");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER, L"sub");
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(0)), IsTrue());
}

//! ファイルの欄が空なら「*.*」になる
TEST_F(GrepDialogTest, EmptyFileMeansAll)
{
	AddBasicFiles();
	AcceptGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"HIT", L""); });
	EXPECT_THAT(Contains(GetDocumentText(), L"c.log"), IsTrue());
}

//! 複数のフォルダー
TEST_F(GrepDialogTest, MultipleFolders)
{
	folder.AddFile(LR"(p\x.txt)", "HIT\r\n");
	folder.AddFile(LR"(q\y.txt)", "HIT\r\n");
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, std::format(L"{};{}", (folder.Path() / L"p").native(), (folder.Path() / L"q").native()));
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(2)), IsTrue());
}

//! 入力した条件が履歴に残る
TEST_F(GrepDialogTest, History)
{
	AddBasicFiles();
	AcceptGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"HISTORY_KEY", L"*.hist.txt"); });
	const auto& keywords = GetDllShareData().m_sSearchKeywords;
	ASSERT_THAT(int(keywords.m_aGrepFiles.size()), Gt(0));
	EXPECT_THAT(keywords.m_aGrepFiles[0], StrEq(L"*.hist.txt"));
	ASSERT_THAT(int(keywords.m_aGrepFolders.size()), Gt(0));

	// %TEMP% が 8.3 形式の短い名前(CI の C:\Users\RUNNER~1\...)だと、表記が履歴と違うことがあるので、
	// 両方を長い名前に直して比べる
	const auto longPath = [](LPCWSTR path) {
		std::wstring buf(MAX_PATH, L'\0');
		buf.resize(::GetLongPathNameW(path, buf.data(), DWORD(buf.size())));
		return buf;
	};
	const std::wstring expected = longPath(folder.Path().c_str());
	const std::wstring actual = longPath(keywords.m_aGrepFolders[0]);
	ASSERT_THAT(expected.empty(), IsFalse());
	EXPECT_THAT(actual, Eq(expected));
}

// ---------------------------------------------------------------------------
// 入力エラー
// ---------------------------------------------------------------------------

//! フォルダーが空
TEST_F(GrepDialogTest, RejectsEmptyFolder)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, L"");
	});
	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGGREP4))));
}

//! フォルダーが存在しない
TEST_F(GrepDialogTest, RejectsNonexistentFolder)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, (folder.Path() / L"none").native());
	});
	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGGREP5))));
}

//! ファイルの欄: フォルダー部分のワイルドカード
TEST_F(GrepDialogTest, RejectsWildcardInFolderPart)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"HIT", LR"(sub*\a.txt)"); });
	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGGREP2))));
}

//! ファイルの欄: 絶対パス
TEST_F(GrepDialogTest, RejectsAbsoluteFile)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"HIT", LR"(C:\x\*.txt)"); });
	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGGREP3))));
}

//! 引用符の閉じ忘れ(C0 で追加した入力チェック)
TEST_F(GrepDialogTest, RejectsUnclosedQuote)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, LR"("a,b.txt)");
	});
	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGGREP_QUOTE_ERROR))));
}

//! 除外ファイルの欄: フォルダー部分のワイルドカード(ファイルの欄と同じメッセージで止める)
TEST_F(GrepDialogTest, RejectsWildcardInExcludeFileFolderPart)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, LR"(sub*\a.txt)");
	});
	EXPECT_THAT(shown, StrEq(LS(STR_DLGGREP2)));
}

//! 除外フォルダーの欄: フォルダー部分のワイルドカード(ファイルの欄と同じメッセージで止める)
TEST_F(GrepDialogTest, RejectsWildcardInExcludeFolderFolderPart)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER, LR"(sub*\d)");
	});
	EXPECT_THAT(shown, StrEq(LS(STR_DLGGREP2)));
}

//! 除外ファイルを正規表現で指定するときは、* の後に \ があってもパスとしては確かめない
TEST_F(GrepDialogTest, AcceptsRegexpExcludeFileWithWildcard)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"README", "HIT\r\n");
	auto& search = GetDllShareData().m_Common.m_sSearch;
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, LR"(.*\\README$)");
		Check(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP, true);
	});
	const auto text = GetDocumentText();
	search.m_bGrepExceptFileRegexp = false;	// 後続のテストのために戻す

	// README を除いた a.txt の 1 件だけが一致する(条件の表示に除外のパターンが出るので、件数で確かめる)
	EXPECT_THAT(Contains(text, MatchCountText(1)), IsTrue());
}

/*!
	正しくない正規表現

	CheckRegexpSyntax() の ::MessageBox も、テストでは MockUser32::MessageBoxExW() に届く。
*/
TEST_F(GrepDialogTest, RejectsInvalidRegularExpression)
{
	AddBasicFiles();
	std::wstring shownText;
	std::wstring shownCaption;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shownText, &shownCaption](HWND, LPCWSTR text, LPCWSTR caption, UINT, WORD) {
		shownText = text ? text : L"";
		shownCaption = caption ? caption : L"";
		return IDOK;
	}));
	dialog::ModalDialogCloser closer(L"Grep", [this](HWND hDlg) {
		SetConditions(hDlg, L"(", L"*.txt");
		Check(hDlg, IDC_CHK_REGULAREXP, true);
		SendDlgCommand(hDlg, IDOK);
		SendDlgCommand(hDlg, IDCANCEL);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_DIALOG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(shownCaption, Eq(std::wstring(LS(STR_BREGONIG_TITLE))));
	EXPECT_THAT(shownText.starts_with(LS(STR_REGEX_COMPILE_ERR_PREAMBLE)), IsTrue());
	EXPECT_THAT(Contains(GetDocumentText(), L"a.txt"), IsFalse());
}

// ---------------------------------------------------------------------------
// ボタン・チェックボックスの動作(キャンセルで閉じる)
// ---------------------------------------------------------------------------

//! 「上階層へ」: 最後のフォルダーを 1 つ上にする。; を含むフォルダーは引用符で囲み直す
TEST_F(GrepDialogTest, FolderUpButton)
{
	const auto p = (folder.Path() / L"p").native();
	const auto qr = (folder.Path() / L"q;r").native();
	std::wstring single, multiple;
	CancelGrepDialog([&](HWND hDlg) {
		SetText(hDlg, IDC_COMBO_FOLDER, (folder.Path() / L"sub").native());
		SendDlgCommand(hDlg, IDC_BUTTON_FOLDER_UP);
		single = GetText(hDlg, IDC_COMBO_FOLDER);

		SetText(hDlg, IDC_COMBO_FOLDER, std::format(LR"({};"{}\s")", p, qr));
		SendDlgCommand(hDlg, IDC_BUTTON_FOLDER_UP);
		multiple = GetText(hDlg, IDC_COMBO_FOLDER);
	});
	EXPECT_THAT(single, Eq(folder.Path().native()));
	EXPECT_THAT(multiple, Eq(std::format(LR"({};"{}")", p, qr)));
}

//! 「上階層へ」: 絶対パスにしてつないだ結果がフォルダー欄に収まらないときは、フォルダー欄を変えない(落ちない)
TEST_F(GrepDialogTest, FolderUpButtonKeepsTooLongFolderList)
{
	std::filesystem::current_path(folder.Path());
	// 「.」は絶対パス(このテストのフォルダー)になる。1 つ上にしても、つないだ長さが MAX_GREP_PATH を超える数だけ並べる
	const size_t count = MAX_GREP_PATH / folder.Path().native().size() + 2;
	std::wstring folders = L".";
	for (size_t i = 1; i < count; ++i) {
		folders += L";.";
	}
	std::wstring after;
	CancelGrepDialog([&folders, &after](HWND hDlg) {
		SetText(hDlg, IDC_COMBO_FOLDER, folders);
		SendDlgCommand(hDlg, IDC_BUTTON_FOLDER_UP);
		after = GetText(hDlg, IDC_COMBO_FOLDER);
	});
	EXPECT_THAT(after, Eq(folders));
}

//! 「現フォルダー」: 無題ならカレントディレクトリ、ファイルを開いていればそのフォルダー
TEST_F(GrepDialogTest, CurrentFolderButton)
{
	AddBasicFiles();
	std::filesystem::current_path(folder.Path() / L"sub");
	std::wstring untitled;
	CancelGrepDialog([&](HWND hDlg) {
		SendDlgCommand(hDlg, IDC_BUTTON_CURRENTFOLDER);
		untitled = GetText(hDlg, IDC_COMBO_FOLDER);
	});
	EXPECT_THAT(untitled, Eq((folder.Path() / L"sub").native()));

	pcEditDoc->m_cDocFile.SetFilePath((folder.Path() / L"a.txt").c_str());
	std::wstring opened;
	CancelGrepDialog([&](HWND hDlg) {
		SendDlgCommand(hDlg, IDC_BUTTON_CURRENTFOLDER);
		opened = GetText(hDlg, IDC_COMBO_FOLDER);
	});
	EXPECT_THAT(opened, Eq(folder.Path().native()));
}

//! 「編集中のテキストから検索」: オン・オフで入力欄が切り替わる(ファイルを開いているときだけ有効)
TEST_F(GrepDialogTest, FromThisTextCheckbox)
{
	AddBasicFiles();
	pcEditDoc->m_cDocFile.SetFilePath((folder.Path() / L"a.txt").c_str());
	bool enabled = false;
	bool folderEnabledWhenOn = true;
	bool folderEnabledWhenOff = false;
	CancelGrepDialog([&](HWND hDlg) {
		enabled = ::IsWindowEnabled(::GetDlgItem(hDlg, IDC_CHK_FROMTHISTEXT)) != FALSE;
		Check(hDlg, IDC_CHK_FROMTHISTEXT, true);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		folderEnabledWhenOn = ::IsWindowEnabled(::GetDlgItem(hDlg, IDC_COMBO_FOLDER)) != FALSE;
		Check(hDlg, IDC_CHK_FROMTHISTEXT, false);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		folderEnabledWhenOff = ::IsWindowEnabled(::GetDlgItem(hDlg, IDC_COMBO_FOLDER)) != FALSE;
	});
	EXPECT_THAT(enabled, IsTrue());
	EXPECT_THAT(folderEnabledWhenOn, IsFalse());
	EXPECT_THAT(folderEnabledWhenOff, IsTrue());
}

//! 「現在編集中のファイルから検索」では、除外ファイルの正規表現のチェックボックスも使えない
TEST_F(GrepDialogTest, ExceptFileRegexpCheckboxFollowsFromThisText)
{
	AddBasicFiles();
	pcEditDoc->m_cDocFile.SetFilePath((folder.Path() / L"a.txt").c_str());
	bool enabledWhenOn = true;
	bool enabledWhenOff = false;
	CancelGrepDialog([&](HWND hDlg) {
		Check(hDlg, IDC_CHK_FROMTHISTEXT, true);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		enabledWhenOn = ::IsWindowEnabled(::GetDlgItem(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP)) != FALSE;
		Check(hDlg, IDC_CHK_FROMTHISTEXT, false);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		enabledWhenOff = ::IsWindowEnabled(::GetDlgItem(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP)) != FALSE;
	});
	EXPECT_THAT(enabledWhenOn, IsFalse());
	EXPECT_THAT(enabledWhenOff, IsTrue());
}

//! 「CP」: 文字コードセットの一覧にコードページが加わる
TEST_F(GrepDialogTest, CodePageCheckbox)
{
	int before = 0;
	int after = 0;
	CancelGrepDialog([&](HWND hDlg) {
		const HWND hCombo = ::GetDlgItem(hDlg, IDC_COMBO_CHARSET);
		before = int(::SendMessageW(hCombo, CB_GETCOUNT, 0, 0));
		Check(hDlg, IDC_CHECK_CP, true);
		SendDlgCommand(hDlg, IDC_CHECK_CP);
		after = int(::SendMessageW(hCombo, CB_GETCOUNT, 0, 0));
	});
	EXPECT_THAT(before, Lt(after));
}

// ---------------------------------------------------------------------------
// 同じウィンドウで実行できないとき
// ---------------------------------------------------------------------------

/*!
	編集済みの文書では新しいウィンドウで Grep しようとする。
	ウィンドウ数が上限なら、メッセージを出して何もしない(新しいプロセスは起動しない)。
*/
TEST_F(GrepDialogTest, MaxWindowsWhenDocumentModified)
{
	AddBasicFiles();
	auto& nodes = GetDllShareData().m_sNodes;
	const auto savedCount = nodes.m_nEditArrNum;

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));
	// 上限にしてから F_GREP_DIALOG を送ると、IsFuncEnable() が無効にしてダイアログ自体が開かない。
	// ダイアログが開いた後に上限にして、OK の後の Command_GREP() の上限チェックを通す。
	AcceptGrepDialog([this, &nodes](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		nodes.m_nEditArrNum = MAX_EDITWINDOWS;
		pcEditDoc->m_cDocEditor.m_bIsDocModified = true;
	});

	nodes.m_nEditArrNum = savedCount;
	EXPECT_THAT(Contains(GetDocumentText(), L"a.txt"), IsFalse());
}

// ---------------------------------------------------------------------------
// Grep 置換ダイアログ
// ---------------------------------------------------------------------------

//! 置換してバックアップを作る
TEST_F(GrepDialogTest, ReplaceWithBackup)
{
	AddBasicFiles();
	dialog::ModalDialogCloser closer(L"Grep置換", [this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"a.txt");
		SetText(hDlg, IDC_COMBO_TEXT2, L"REP");
		Check(hDlg, IDC_CHK_PASTE, false);
		Check(hDlg, IDC_CHK_BACKUP, true);
		SendDlgCommand(hDlg, IDOK);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
	EXPECT_THAT(folder.ReadFile(L"a.txt.skrold"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
}

//! 置換後の欄には、検索語の履歴ではなく、置換後の履歴の先頭が入る(#3057)
TEST_F(GrepDialogTest, ReplaceTextComesFromReplaceHistory)
{
	// 他のウィンドウで置換した後と同じく、履歴のほうがダイアログの覚えているものより新しい状態にする
	CSearchKeywordManager().AddToSearchKeyArr(L"searched");
	CSearchKeywordManager().AddToReplaceKeyArr(L"replaced");

	auto& dlg = pcEditWnd->m_cDlgGrepReplace;
	dlg.m_strText2 = L"before";
	dlg.m_nReplaceKeySequence = GetDllShareData().m_Common.m_sSearch.m_nReplaceKeySequence - 1;

	std::wstring shown;
	dialog::ModalDialogCloser closer(L"Grep置換", [&shown](HWND hDlg) {
		shown = GetText(hDlg, IDC_COMBO_TEXT2);
		SendDlgCommand(hDlg, IDCANCEL);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(shown, StrEq(L"replaced"));

	// 他のテストに影響しないよう、履歴を消す
	GetDllShareData().m_sSearchKeywords.m_aSearchKeys.clear();
	GetDllShareData().m_sSearchKeywords.m_aReplaceKeys.clear();
}

/*!
	無題・未編集の文書で Grep 置換をすると、Grep と同じく文書タイプを Grep の結果用にして固定する(#2889)
	(テストの環境に grepout の文書タイプが無くても、固定したかは確かめられる)
*/
TEST_F(GrepDialogTest, ReplaceLocksDocumentType)
{
	AddBasicFiles();
	ASSERT_THAT(pcEditDoc->m_cDocType.GetDocumentLockState(), IsFalse());

	dialog::ModalDialogCloser closer(L"Grep置換", [this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"a.txt");
		SetText(hDlg, IDC_COMBO_TEXT2, L"REP");
		Check(hDlg, IDC_CHK_PASTE, false);
		Check(hDlg, IDC_CHK_BACKUP, false);
		SendDlgCommand(hDlg, IDOK);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("REP x REP\r\nnone\r\nREP\r\n"));
	EXPECT_THAT(pcEditDoc->m_cDocType.GetDocumentLockState(), IsTrue());
}

// ---------------------------------------------------------------------------
// 文字コード・そのほかのイレギュラーケース
// ---------------------------------------------------------------------------

//! 自動判別(ダイアログの既定): 結果の行に文字コード名が付く
TEST_F(GrepDialogTest, CharsetAutoDetect)
{
	const auto text = JapaneseLines();
	folder.AddFile(L"sjis.txt", Encode(text, 932));
	folder.AddFile(L"utf8.txt", Encode(text, CP_UTF8));
	AcceptGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"テスト", L"*.txt"); });
	const auto result = GetDocumentText();
	EXPECT_THAT(Contains(result, MatchCountText(6)), IsTrue());
	EXPECT_THAT(Contains(LineContaining(result, L"sjis.txt"), CodeBracket(CODE_SJIS)), IsTrue());
	EXPECT_THAT(Contains(LineContaining(result, L"utf8.txt"), CodeBracket(CODE_UTF8)), IsTrue());
}

//! 文字コードを固定する(UTF-8 なら SJIS のファイルは見つからない)
TEST_F(GrepDialogTest, CharsetFixed)
{
	const auto text = JapaneseLines();
	folder.AddFile(L"sjis.txt", Encode(text, 932));
	folder.AddFile(L"utf8.txt", Encode(text, CP_UTF8));
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"テスト", L"*.txt");
		SelectCharset(hDlg, CODE_UTF8);
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(3)), IsTrue());
}

//! 「CP」をオンにしてコードページ(932)を選ぶ
TEST_F(GrepDialogTest, CharsetCodePage)
{
	folder.AddFile(L"sjis.txt", Encode(JapaneseLines(), 932));
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"テスト", L"*.txt");
		Check(hDlg, IDC_CHECK_CP, true);
		SendDlgCommand(hDlg, IDC_CHECK_CP);
		SelectCharset(hDlg, ECodeType(932));
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(3)), IsTrue());
}

//! 検索文字列が空: ファイル名の一覧(自動判別の文字コード名付き)
TEST_F(GrepDialogTest, EmptyKeyListsFiles)
{
	AddBasicFiles();
	AcceptGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"", L"*.txt"); });
	const auto result = GetDocumentText();
	EXPECT_THAT(LineContaining(result, L"d.txt").empty(), IsFalse());
	EXPECT_THAT(LineContaining(result, L"c.log").empty(), IsTrue());
}

//! 「;」を含むフォルダー名は引用符で囲めば 1 つのフォルダーとして扱われる
TEST_F(GrepDialogTest, FolderWithSemicolon)
{
	folder.AddFile(LR"(q;r\y.txt)", "HIT\r\n");
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, std::format(LR"("{}")", (folder.Path() / L"q;r").native()));
	});
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(1)), IsTrue());
}

//! キャンセルでは何も実行しない
TEST_F(GrepDialogTest, CancelDoesNothing)
{
	AddBasicFiles();
	CancelGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"HIT", L"*.txt"); });
	EXPECT_THAT(GetDocumentText().empty(), IsTrue());
	EXPECT_THAT(CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode, IsFalse());
}

//! Grep 置換: 「クリップボードから貼り付け」でクリップボードが空なら OK を受け付けない
TEST_F(GrepDialogTest, ReplacePasteWithEmptyClipboard)
{
	AddBasicFiles();
	ASSERT_THAT(::OpenClipboard(pcEditWnd->GetHwnd()), IsTrue());
	::EmptyClipboard();
	::CloseClipboard();

	std::wstring shown;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
		shown = text ? text : L"";
		return IDOK;
	}));

	// 貼り付けできないと OK は受け付けられない(ダイアログは閉じない)ので、キャンセルで閉じる
	dialog::ModalDialogCloser closer(L"Grep置換", [this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"a.txt");
		SetText(hDlg, IDC_COMBO_TEXT2, L"unused");
		Check(hDlg, IDC_CHK_PASTE, true);
		Check(hDlg, IDC_CHK_BACKUP, false);
		SendDlgCommand(hDlg, IDOK);
		SendDlgCommand(hDlg, IDCANCEL);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGREPLC_CLIPBOARD))));
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
}

/*!
	@brief Grep 置換ダイアログの「クリップボードから貼り付け」で、行コピーを受け付けるかのテスト

	行コピーは、OleGetClipboard() をモックにして、行コピーの印(MSDEVLineSelect など)を付けたデータで渡す。
	貼り付けられるかの判定(CClipboard::HasValidData())は実際のクリップボードを見るので、実際のクリップボードには同じ中身を普通のテキストで置く。
	共通設定の「ラインモード貼り付けを可能にする」は、テストごとに決めて、終わったら戻す。
*/
struct GrepDialogLineCopyTest : public GrepDialogTest {
	CommonSetting_Edit& edit = GetDllShareData().m_Common.m_sEdit;
	const bool savedLineModePaste = edit.m_bEnableLineModePaste;

	void TearDown() override
	{
		Ole32::resetInstance();
		edit.m_bEnableLineModePaste = savedLineModePaste;
		GrepDialogTest::TearDown();
	}

	//! クリップボードに、行コピーの印を付けた text を置く
	static void SetLineCopy(std::wstring_view text)
	{
		// 実際のクリップボードには、普通のテキストを置く
		ASSERT_THAT(::OpenClipboard(pcEditWnd->GetHwnd()), IsTrue());
		::EmptyClipboard();
		HGLOBAL hGlobal = ::GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
		auto p = static_cast<wchar_t*>(::GlobalLock(hGlobal));
		std::copy_n(text.data(), text.size(), p);
		p[text.size()] = L'\0';
		::GlobalUnlock(hGlobal);
		::SetClipboardData(CF_UNICODETEXT, hGlobal);
		::CloseClipboard();

		// 中身を読む所(ダイアログの判定と Grep 置換)には、行コピーの印を付けたデータを渡す
		Ole32::setInstance<MockOle32>();
		auto pOle32 = static_cast<MockOle32*>(Ole32::getInstance());
		EXPECT_CALL(*pOle32, OleGetClipboard(_))
			.WillRepeatedly([clip = std::wstring(text)](LPDATAOBJECT* ppDataObject) {
				const auto data = CDataObject::make_instance(clip, false, true);
				*ppDataObject = data;
				data->AddRef();	// 受け取った側が Release する
				return S_OK;
			});
	}
};

//! ラインモード貼り付けが可能なら、行コピーでは OK を受け付けず、「クリップボードから貼り付け」を外す。ファイルは変えない
TEST_F(GrepDialogLineCopyTest, RejectsLineCopy)
{
	AddBasicFiles();
	edit.m_bEnableLineModePaste = true;
	SetLineCopy(L"Z");

	std::wstring shown;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
		shown = text ? text : L"";
		return IDOK;
	}));

	// 行コピーだと OK は受け付けられない(ダイアログは閉じない)ので、キャンセルで閉じる
	bool pasteChecked = true;
	dialog::ModalDialogCloser closer(L"Grep置換", [this, &pasteChecked](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"a.txt");
		SetText(hDlg, IDC_COMBO_TEXT2, L"unused");
		Check(hDlg, IDC_CHK_PASTE, true);
		Check(hDlg, IDC_CHK_BACKUP, false);
		SendDlgCommand(hDlg, IDOK);
		pasteChecked = ::IsDlgButtonChecked(hDlg, IDC_CHK_PASTE) == BST_CHECKED;
		SendDlgCommand(hDlg, IDCANCEL);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_GREP_PASTE_LINECOPY))));
	EXPECT_THAT(pasteChecked, IsFalse());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
}

//! ラインモード貼り付けが可能でなければ、行コピーも普通のテキストとして置換する
TEST_F(GrepDialogLineCopyTest, AcceptsLineCopyWhenLineModeDisabled)
{
	AddBasicFiles();
	edit.m_bEnableLineModePaste = false;
	SetLineCopy(L"Z");

	dialog::ModalDialogCloser closer(L"Grep置換", [this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"a.txt");
		SetText(hDlg, IDC_COMBO_TEXT2, L"unused");
		Check(hDlg, IDC_CHK_PASTE, true);
		Check(hDlg, IDC_CHK_BACKUP, false);
		SendDlgCommand(hDlg, IDOK);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("Z x Z\r\nnone\r\nZ\r\n"));
}

//! Grep 置換: 自動判別で UTF-16(BOM 付き)のファイルを置換しても文字コードが保たれる
TEST_F(GrepDialogTest, ReplaceKeepsUtf16)
{
	const auto text = JapaneseLines();
	std::wstring replaced = text;
	for (size_t pos; (pos = replaced.find(L"テスト")) != std::wstring::npos; ) {
		replaced.replace(pos, 3, L"TEST");
	}
	folder.AddFile(L"u16.txt", EncodeUtf16(text, false, true));

	dialog::ModalDialogCloser closer(L"Grep置換", [this](HWND hDlg) {
		SetConditions(hDlg, L"テスト", L"u16.txt");
		SetText(hDlg, IDC_COMBO_TEXT2, L"TEST");
		Check(hDlg, IDC_CHK_PASTE, false);
		Check(hDlg, IDC_CHK_BACKUP, false);
		SendDlgCommand(hDlg, IDOK);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);

	EXPECT_THAT(folder.ReadFile(L"u16.txt"), Eq(EncodeUtf16(replaced, false, true)));
}

// ---------------------------------------------------------------------------
// 除外ファイルの正規表現(チェックボックス)
// ---------------------------------------------------------------------------

//! チェックボックスをオンにすると除外ファイルが正規表現になり、設定に保存される
TEST_F(GrepDialogTest, ExceptFileRegexpCheckbox)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"README", "HIT\r\n");
	auto& search = GetDllShareData().m_Common.m_sSearch;
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, LR"(\\[^.\\]+$)");
		Check(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP, true);
	});
	const auto text = GetDocumentText();
	const bool saved = search.m_bGrepExceptFileRegexp;
	search.m_bGrepExceptFileRegexp = false;	// 後続のテストのために戻す

	EXPECT_THAT(Contains(text, MatchCountText(1)), IsTrue());
	EXPECT_THAT(Contains(text, LS(STR_GREP_EXCLUDE_FILE_REGEXP)), IsTrue());
	EXPECT_THAT(saved, IsTrue());
}

//! Grep置換ダイアログでも、保存した設定がチェックボックスに読み込まれ、チェックすると除外ファイルが正規表現になる
TEST_F(GrepDialogTest, ReplaceExceptFileRegexpCheckbox)
{
	folder.AddFile(L"a.txt", "HIT\r\n");
	folder.AddFile(L"README", "HIT\r\n");
	auto& search = GetDllShareData().m_Common.m_sSearch;
	search.m_bGrepExceptFileRegexp = true;	// 保存済みの設定(CDlgGrepReplace::DoModal() で読み込む)
	bool checkedOnOpen = false;
	{
		dialog::ModalDialogCloser closer(L"Grep置換", [this, &checkedOnOpen](HWND hDlg) {
			checkedOnOpen = ::IsDlgButtonChecked(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP) == BST_CHECKED;
			SetConditions(hDlg, L"HIT", L"*");
			SetText(hDlg, IDC_COMBO_TEXT2, L"REP");
			SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, LR"(\\[^.\\]+$)");
			Check(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP, true);
			Check(hDlg, IDC_CHK_PASTE, false);
			Check(hDlg, IDC_CHK_BACKUP, false);
			SendDlgCommand(hDlg, IDOK);
		});
		FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
	}
	search.m_bGrepExceptFileRegexp = false;	// 後続のテストのために戻す

	EXPECT_THAT(checkedOnOpen, IsTrue());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), StrEq("REP\r\n"));
	EXPECT_THAT(folder.ReadFile(L"README"), StrEq("HIT\r\n"));
}

// ---------------------------------------------------------------------------
// ダイアログの初期表示・操作(CDlgGrep の分岐)
// ---------------------------------------------------------------------------

//! コントロールが有効か
static bool IsItemEnabled(HWND hDlg, int id)
{
	return ::IsWindowEnabled(::GetDlgItem(hDlg, id)) != FALSE;
}

//! チェックボックス・ラジオボタンがオンか
static bool IsItemChecked(HWND hDlg, int id)
{
	return ::IsDlgButtonChecked(hDlg, id) == BST_CHECKED;
}

//! コンボボックスの一覧の項目数
static int ComboCount(HWND hDlg, int id)
{
	return int(::SendDlgItemMessageW(hDlg, id, CB_GETCOUNT, 0, 0));
}

//! 長い名前のパス(ドロップしたパスは CSakuraEnvironment::ResolvePath() で長い名前になる)
static std::wstring LongPathOf(const std::filesystem::path& path)
{
	std::wstring buf(MAX_PATH, L'\0');
	buf.resize(::GetLongPathNameW(path.c_str(), buf.data(), DWORD(buf.size())));
	return buf;
}

//! パスを 1 つ持つ HDROP(WM_DROPFILES の wParam)を作る。受け取った側の DragFinish() で解放される
static HDROP MakeDropFiles(const std::wstring& path)
{
	const size_t bytes = sizeof(DROPFILES) + (path.size() + 2) * sizeof(WCHAR);	// 末尾は L'\0' 2 つ
	const HGLOBAL hGlobal = ::GlobalAlloc(GHND, bytes);
	auto pDropFiles = static_cast<DROPFILES*>(::GlobalLock(hGlobal));
	pDropFiles->pFiles = sizeof(DROPFILES);
	pDropFiles->fWide = TRUE;
	::CopyMemory(pDropFiles + 1, path.c_str(), path.size() * sizeof(WCHAR));
	::GlobalUnlock(hGlobal);
	return static_cast<HDROP>(hGlobal);
}

/*!
	コンボボックスを開くと履歴が一覧に入る。2 回目に開いても重ねて足さない

	ダイアログを開いた直後の一覧は 0 件の前提(開いた直後の件数も確かめる)。
*/
TEST_F(GrepDialogTest, DropDownListsHistory)
{
	CSearchKeywordManager().AddToSearchKeyArr(L"DROP_KEY");
	CSearchKeywordManager().AddToGrepFileArr(L"*.drop");
	CSearchKeywordManager().AddToGrepFolderArr(LR"(C:\drop\folder)");
	CSearchKeywordManager().AddToExcludeFileArr(L"drop.exclude");
	CSearchKeywordManager().AddToExcludeFolderArr(L"dropdir");
	const auto& keywords = GetDllShareData().m_sSearchKeywords;

	std::vector<int> expected;
	std::vector<int> countsOnOpen;
	std::vector<int> counts;
	std::vector<int> countsAgain;
	std::wstring firstKey(_MAX_PATH, L'\0');
	CancelGrepDialog([&](HWND hDlg) {
		const std::pair<int, int> combos[] = {
			{ IDC_COMBO_TEXT, keywords.m_aSearchKeys.size() },
			{ IDC_COMBO_FILE, keywords.m_aGrepFiles.size() },
			{ IDC_COMBO_FOLDER, keywords.m_aGrepFolders.size() },
			{ IDC_COMBO_EXCLUDE_FILE, keywords.m_aExcludeFiles.size() },
			{ IDC_COMBO_EXCLUDE_FOLDER, keywords.m_aExcludeFolders.size() },
		};
		for (const auto& [id, size] : combos) {
			expected.push_back(size);
			countsOnOpen.push_back(ComboCount(hDlg, id));
			SendDlgCommand(hDlg, id, CBN_DROPDOWN);
			counts.push_back(ComboCount(hDlg, id));
			SendDlgCommand(hDlg, id, CBN_DROPDOWN);
			countsAgain.push_back(ComboCount(hDlg, id));
		}
		firstKey.resize(size_t(::SendDlgItemMessageW(hDlg, IDC_COMBO_TEXT, CB_GETLBTEXT, 0, LPARAM(firstKey.data()))));
	});
	EXPECT_THAT(countsOnOpen, Eq(std::vector<int>(expected.size(), 0)));
	EXPECT_THAT(counts, Eq(expected));
	EXPECT_THAT(countsAgain, Eq(expected));
	EXPECT_THAT(firstKey, StrEq(L"DROP_KEY"));
}

/*!
	フォルダーの欄へのドロップ: ファイルならそのフォルダー、フォルダーならそのまま(「;」を含めば引用符で囲む)。
	バッファーに入らない長さのパスは無視する
*/
TEST_F(GrepDialogTest, DropToFolderField)
{
	AddBasicFiles();
	folder.AddFolder(L"q;r");
	const std::wstring tooLong = LR"(C:\)" + std::wstring(MAX_PATH, L'x');
	std::wstring droppedFile;
	std::wstring droppedFolder;
	std::wstring droppedTooLong;
	CancelGrepDialog([&](HWND hDlg) {
		const HWND hFolder = ::GetDlgItem(hDlg, IDC_COMBO_FOLDER);
		::SendMessageW(hFolder, WM_DROPFILES, WPARAM(MakeDropFiles((folder.Path() / L"a.txt").native())), 0);
		droppedFile = GetText(hDlg, IDC_COMBO_FOLDER);
		::SendMessageW(hFolder, WM_DROPFILES, WPARAM(MakeDropFiles((folder.Path() / L"q;r").native())), 0);
		droppedFolder = GetText(hDlg, IDC_COMBO_FOLDER);
		SetText(hDlg, IDC_COMBO_FOLDER, L"unchanged");
		::SendMessageW(hFolder, WM_DROPFILES, WPARAM(MakeDropFiles(tooLong)), 0);
		droppedTooLong = GetText(hDlg, IDC_COMBO_FOLDER);
	});
	EXPECT_THAT(droppedFile, StrEq(LongPathOf(folder.Path())));
	EXPECT_THAT(droppedFolder, StrEq(std::format(LR"("{}")", LongPathOf(folder.Path() / L"q;r"))));
	EXPECT_THAT(droppedTooLong, StrEq(L"unchanged"));
}

//! 「正規表現」をオフにすると「単語単位」が使えるようになる
TEST_F(GrepDialogTest, RegularExpressionCheckboxOff)
{
	bool wordEnabledWhenOn = true;
	bool wordEnabledWhenOff = false;
	CancelGrepDialog([&](HWND hDlg) {
		Check(hDlg, IDC_CHK_REGULAREXP, true);
		SendDlgCommand(hDlg, IDC_CHK_REGULAREXP);
		wordEnabledWhenOn = IsItemEnabled(hDlg, IDC_CHK_WORD);
		Check(hDlg, IDC_CHK_REGULAREXP, false);
		SendDlgCommand(hDlg, IDC_CHK_REGULAREXP);
		wordEnabledWhenOff = IsItemEnabled(hDlg, IDC_CHK_WORD);
	});
	EXPECT_THAT(wordEnabledWhenOn, IsFalse());
	EXPECT_THAT(wordEnabledWhenOff, IsTrue());
}

//! 「フォルダーの初期値をカレントフォルダーにする」: クリックすると共通設定に保存される(キャンセルしても残る)
TEST_F(GrepDialogTest, DefaultFolderCheckbox)
{
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto saved = search.m_bGrepDefaultFolder;
	search.m_bGrepDefaultFolder = FALSE;
	bool checkedOnOpen = true;
	CancelGrepDialog([&](HWND hDlg) {
		checkedOnOpen = IsItemChecked(hDlg, IDC_CHK_DEFAULTFOLDER);
		Check(hDlg, IDC_CHK_DEFAULTFOLDER, true);
		SendDlgCommand(hDlg, IDC_CHK_DEFAULTFOLDER);
	});
	const auto savedByClick = search.m_bGrepDefaultFolder;
	search.m_bGrepDefaultFolder = saved;	// 後続のテストのために戻す

	EXPECT_THAT(checkedOnOpen, IsFalse());
	EXPECT_THAT(savedByClick, IsTrue());
}

//! 出力形式「結果のみ」ではベースフォルダー表示・フォルダー毎表示が使えない。ほかの形式に戻すと使える
TEST_F(GrepDialogTest, OutputStyleRadioButtons)
{
	std::vector<bool> enabled;
	CancelGrepDialog([&](HWND hDlg) {
		for (const auto style : { IDC_RADIO_OUTPUTSTYLE3, IDC_RADIO_OUTPUTSTYLE1, IDC_RADIO_OUTPUTSTYLE3, IDC_RADIO_OUTPUTSTYLE2 }) {
			SelectOutputStyle(hDlg, style);
			SendDlgCommand(hDlg, style);
			enabled.push_back(IsItemEnabled(hDlg, IDC_CHECK_BASE_PATH));
			enabled.push_back(IsItemEnabled(hDlg, IDC_CHECK_SEP_FOLDER));
		}
	});
	EXPECT_THAT(enabled, Eq(std::vector<bool>{ false, false, true, true, false, false, true, true }));
}

/*!
	保存した設定がダイアログに読み込まれる(結果出力・出力形式・正規表現)

	出力形式が 1〜3 以外なら「ノーマル」になる。
*/
TEST_F(GrepDialogTest, RestoresSavedOutputOptions)
{
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto savedLineType = search.m_nGrepOutputLineType;
	const auto savedStyle = search.m_nGrepOutputStyle;
	const auto savedOption = search.m_sSearchOption;

	search.m_nGrepOutputLineType = 2;
	search.m_nGrepOutputStyle = 3;
	search.m_sSearchOption.bRegularExp = true;
	bool noHit = false;
	bool style3 = false;
	bool basePathEnabled = true;
	bool regularExp = false;
	bool wordEnabled = true;
	CancelGrepDialog([&](HWND hDlg) {
		noHit = IsItemChecked(hDlg, IDC_RADIO_NOHIT);
		style3 = IsItemChecked(hDlg, IDC_RADIO_OUTPUTSTYLE3);
		basePathEnabled = IsItemEnabled(hDlg, IDC_CHECK_BASE_PATH);
		regularExp = IsItemChecked(hDlg, IDC_CHK_REGULAREXP);
		wordEnabled = IsItemEnabled(hDlg, IDC_CHK_WORD);
	});

	search.m_nGrepOutputLineType = 0;
	search.m_nGrepOutputStyle = 0;
	search.m_sSearchOption.bRegularExp = false;
	bool marked = false;
	bool style1 = false;
	CancelGrepDialog([&](HWND hDlg) {
		marked = IsItemChecked(hDlg, IDC_RADIO_OUTPUTMARKED);
		style1 = IsItemChecked(hDlg, IDC_RADIO_OUTPUTSTYLE1);
	});

	search.m_nGrepOutputLineType = savedLineType;	// 後続のテストのために戻す
	search.m_nGrepOutputStyle = savedStyle;
	search.m_sSearchOption = savedOption;

	EXPECT_THAT(noHit, IsTrue());
	EXPECT_THAT(style3, IsTrue());
	EXPECT_THAT(basePathEnabled, IsFalse());
	EXPECT_THAT(regularExp, IsTrue());
	EXPECT_THAT(wordEnabled, IsFalse());
	EXPECT_THAT(marked, IsTrue());
	EXPECT_THAT(style1, IsTrue());
}

/*!
	保存した文字コードセットが一覧に無い(コードページ)とき、「CP」をオンにしてコードページを一覧に加え、それを選ぶ。
	一覧に無いコードページなら先頭を選ぶ
*/
TEST_F(GrepDialogTest, RestoresSavedCodePage)
{
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto saved = search.m_nGrepCharSet;
	const auto selection = [](HWND hDlg) {
		const HWND hCombo = ::GetDlgItem(hDlg, IDC_COMBO_CHARSET);
		const auto index = ::SendMessageW(hCombo, CB_GETCURSEL, 0, 0);
		return std::make_pair(int(index), ECodeType(::SendMessageW(hCombo, CB_GETITEMDATA, index, 0)));
	};

	search.m_nGrepCharSet = ECodeType(932);
	bool cpChecked = false;
	bool cpEnabled = true;
	ECodeType selectedCode = CODE_NONE;
	CancelGrepDialog([&](HWND hDlg) {
		cpChecked = IsItemChecked(hDlg, IDC_CHECK_CP);
		cpEnabled = IsItemEnabled(hDlg, IDC_CHECK_CP);
		selectedCode = selection(hDlg).second;
	});

	search.m_nGrepCharSet = ECodeType(99999);	// どのコードページにも当たらない値
	int selectedIndex = -1;
	CancelGrepDialog([&](HWND hDlg) { selectedIndex = selection(hDlg).first; });

	search.m_nGrepCharSet = saved;	// 後続のテストのために戻す

	EXPECT_THAT(cpChecked, IsTrue());
	EXPECT_THAT(cpEnabled, IsFalse());
	EXPECT_THAT(selectedCode, Eq(ECodeType(932)));
	EXPECT_THAT(selectedIndex, Eq(0));
}

//! 「編集中のテキストから検索」を使わない呼び出し元(m_bEnableThisText が false)では、チェックボックスが無効
TEST_F(GrepDialogTest, FromThisTextDisabled)
{
	auto& dlg = pcEditWnd->m_cDlgGrep;
	dlg.m_bEnableThisText = false;
	bool enabled = true;
	CancelGrepDialog([&enabled](HWND hDlg) { enabled = IsItemEnabled(hDlg, IDC_CHK_FROMTHISTEXT); });
	dlg.m_bEnableThisText = true;	// 後続のテストのために戻す

	EXPECT_THAT(enabled, IsFalse());
}

/*!
	ファイル・フォルダー・除外の欄が空なら、履歴の先頭を入れる。
	除外の履歴も無ければ既定の除外パターンを入れ、履歴にも加える
*/
TEST_F(GrepDialogTest, InitialValuesFromHistory)
{
	auto& dlg = pcEditWnd->m_cDlgGrep;
	auto& keywords = GetDllShareData().m_sSearchKeywords;
	CSearchKeywordManager().AddToGrepFileArr(L"*.initial");
	CSearchKeywordManager().AddToGrepFolderArr(folder.Path().c_str());
	keywords.m_aExcludeFiles.clear();
	keywords.m_aExcludeFolders.clear();
	dlg.m_szFile = L"";
	dlg.m_szFolder = L"";
	dlg.m_szExcludeFile = L"";
	dlg.m_szExcludeFolder = L"";
	std::wstring file;
	std::wstring folderText;
	std::wstring excludeFile;
	std::wstring excludeFolder;
	CancelGrepDialog([&](HWND hDlg) {
		file = GetText(hDlg, IDC_COMBO_FILE);
		folderText = GetText(hDlg, IDC_COMBO_FOLDER);
		excludeFile = GetText(hDlg, IDC_COMBO_EXCLUDE_FILE);
		excludeFolder = GetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER);
	});
	const int excludeFileHistory = keywords.m_aExcludeFiles.size();
	const int excludeFolderHistory = keywords.m_aExcludeFolders.size();

	// 除外の履歴があれば、その先頭を入れる
	CSearchKeywordManager().AddToExcludeFileArr(L"*.bak");
	CSearchKeywordManager().AddToExcludeFolderArr(L"tmp");
	dlg.m_szExcludeFile = L"";
	dlg.m_szExcludeFolder = L"";
	std::wstring excludeFileFromHistory;
	std::wstring excludeFolderFromHistory;
	CancelGrepDialog([&](HWND hDlg) {
		excludeFileFromHistory = GetText(hDlg, IDC_COMBO_EXCLUDE_FILE);
		excludeFolderFromHistory = GetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER);
	});

	EXPECT_THAT(file, StrEq(L"*.initial"));
	EXPECT_THAT(folderText, StrEq(folder.Path().native()));
	EXPECT_THAT(excludeFile, StrEq(DEFAULT_EXCLUDE_FILE_PATTERN));
	EXPECT_THAT(excludeFolder, StrEq(DEFAULT_EXCLUDE_FOLDER_PATTERN));
	EXPECT_THAT(excludeFileHistory, Eq(1));
	EXPECT_THAT(excludeFolderHistory, Eq(1));
	EXPECT_THAT(excludeFileFromHistory, StrEq(L"*.bak"));
	EXPECT_THAT(excludeFolderFromHistory, StrEq(L"tmp"));
}

//! ファイルの欄に手で「:HWND:」で始まる値を入れると受け付けない(「編集中のテキストから検索」だけが使う形式)
TEST_F(GrepDialogTest, RejectsHwndInFileField)
{
	const auto shown = RejectGrepDialog([this](HWND hDlg) { SetConditions(hDlg, L"HIT", L":HWND:0000000000000000"); });
	EXPECT_THAT(shown, StrEq(LS(STR_DLGGREP_THISDOC_ERROR)));
}

//! 複数のフォルダーを絶対パスにした結果が長すぎると受け付けない
TEST_F(GrepDialogTest, RejectsTooLongFolderList)
{
	std::filesystem::current_path(folder.Path());
	// 「.」は絶対パス(このテストのフォルダー)になる。つないだ長さが MAX_GREP_PATH を超える数だけ並べる
	const size_t count = MAX_GREP_PATH / folder.Path().native().size() + 2;
	std::wstring folders = L".";
	for (size_t i = 1; i < count; ++i) {
		folders += L";.";
	}
	const auto shown = RejectGrepDialog([this, &folders](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, folders);
	});
	EXPECT_THAT(shown, StrEq(LS(STR_DLGGREP6)));
}

/*!
	長い名前の絶対パスがちょうど length 文字になるフォルダーを作る

	@return 作ったフォルダー。テストのフォルダーのパスが長くて作れないときは空
*/
static std::filesystem::path AddFolderOfLength(const TempFolder& folder, size_t length)
{
	const size_t baseLength = LongPathOf(folder.Path()).size();
	if (baseLength == 0 || length < baseLength + 2) {
		return {};
	}
	const std::wstring name(length - baseLength - 1, L'x');
	folder.AddFolder(name);
	return folder.Path() / name;
}

//! 「.」を count 個、; でつなぐ
static std::wstring RepeatCurrentFolder(size_t count)
{
	std::wstring folders = L".";
	for (size_t i = 1; i < count; ++i) {
		folders += L";.";
	}
	return folders;
}

//! 2 件目からは区切りの ; も数える。; を含めて MAX_GREP_PATH 文字になると受け付けない
TEST_F(GrepDialogTest, RejectsFolderListCountingSeparators)
{
	// 170 文字のフォルダーを 3 件: 170 * 3 + 2 = 512 文字
	const auto path = AddFolderOfLength(folder, 170);
	if (path.empty()) {
		GTEST_SKIP() << "the test folder path is too long";
	}
	ASSERT_THAT(LongPathOf(path).size(), Eq(size_t(170)));
	std::filesystem::current_path(path);
	const auto folders = RepeatCurrentFolder(3);
	const auto shown = RejectGrepDialog([this, &folders](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, folders);
	});
	EXPECT_THAT(shown, StrEq(LS(STR_DLGGREP6)));
}

//! ; を含めて MAX_GREP_PATH - 1 文字なら受け付ける
TEST_F(GrepDialogTest, AcceptsFolderListOfMaxLength)
{
	// 127 文字のフォルダーを 4 件: 127 * 4 + 3 = 511 文字
	const auto path = AddFolderOfLength(folder, 127);
	if (path.empty()) {
		GTEST_SKIP() << "the test folder path is too long";
	}
	ASSERT_THAT(LongPathOf(path).size(), Eq(size_t(127)));
	folder.AddFile(path.filename() / L"a.txt", "HIT\r\n");
	std::filesystem::current_path(path);
	const auto folders = RepeatCurrentFolder(4);
	AcceptGrepDialog([this, &folders](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, folders);
	});
	EXPECT_THAT(Contains(GetDocumentText(), L"a.txt"), IsTrue());
}

//! 検索文字列が _MAX_PATH 文字以上なら、Grep はするが、検索文字列の履歴と検索オプションを保存しない
TEST_F(GrepDialogTest, LongKeyIsNotSavedToHistory)
{
	AddBasicFiles();
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto savedOption = search.m_sSearchOption;
	search.m_sSearchOption.bLoHiCase = false;
	CSearchKeywordManager().AddToSearchKeyArr(L"SHORT_KEY");
	const std::wstring longKey(_MAX_PATH, L'Z');
	AcceptGrepDialog([this, &longKey](HWND hDlg) {
		SetConditions(hDlg, longKey, L"*.txt");
		Check(hDlg, IDC_CHK_LOHICASE, true);
	});
	const bool loHiCaseSaved = search.m_sSearchOption.bLoHiCase;
	search.m_sSearchOption = savedOption;	// 後続のテストのために戻す

	const auto& keywords = GetDllShareData().m_sSearchKeywords;
	ASSERT_THAT(keywords.m_aSearchKeys.size(), Gt(0));
	const LPCWSTR topKey = keywords.m_aSearchKeys[0];
	EXPECT_THAT(topKey, StrEq(L"SHORT_KEY"));
	EXPECT_THAT(loHiCaseSaved, IsFalse());
	EXPECT_THAT(Contains(GetDocumentText(), MatchCountText(0)), IsTrue());
}

/*!
	「編集中のテキストから検索」で OK: ファイルの欄は :HWND:(自分のウィンドウ)、フォルダーは空になり、
	ファイルの履歴に残さない。次に開いてチェックを外すと、ファイルの欄は「*.*」になる

	無題の文書でも、編集済みにして Grep を新しいウィンドウで実行させ、ウィンドウ数の上限のメッセージで止める
	(MaxWindowsWhenDocumentModified と同じ。新しいプロセスは起動しない)。
*/
TEST_F(GrepDialogTest, FromThisTextAccepted)
{
	AddBasicFiles();
	auto& dlg = pcEditWnd->m_cDlgGrep;
	auto& nodes = GetDllShareData().m_sNodes;
	const auto savedCount = nodes.m_nEditArrNum;
	CSearchKeywordManager().AddToGrepFileArr(L"*.before");

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));
	AcceptGrepDialog([this, &nodes](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		Check(hDlg, IDC_CHK_FROMTHISTEXT, true);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		nodes.m_nEditArrNum = MAX_EDITWINDOWS;
		pcEditDoc->m_cDocEditor.m_bIsDocModified = true;
	});
	nodes.m_nEditArrNum = savedCount;
	pcEditDoc->m_cDocEditor.m_bIsDocModified = false;
	const std::wstring fileAfterOk = dlg.m_szFile.c_str();
	const std::wstring folderAfterOk = dlg.m_szFolder.c_str();
	const std::wstring fileHistoryTop = CRecentGrepFile().GetItemText(0);

	bool checkedOnOpen = false;
	std::wstring fileAfterUncheck;
	CancelGrepDialog([&](HWND hDlg) {
		checkedOnOpen = IsItemChecked(hDlg, IDC_CHK_FROMTHISTEXT);
		Check(hDlg, IDC_CHK_FROMTHISTEXT, false);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		fileAfterUncheck = GetText(hDlg, IDC_COMBO_FILE);
	});
	dlg.m_bFromThisText = FALSE;	// 後続のテストのために戻す

	EXPECT_THAT(fileAfterOk, StartsWith(L":HWND:"));
	EXPECT_THAT(folderAfterOk, IsEmpty());
	EXPECT_THAT(fileHistoryTop, StrEq(L"*.before"));
	EXPECT_THAT(Contains(GetDocumentText(), L"a.txt"), IsFalse());
	EXPECT_THAT(checkedOnOpen, IsTrue());
	EXPECT_THAT(fileAfterUncheck, StrEq(L"*.*"));
}

/*!
	キーマクロの記録中の Grep は、除外を対象ファイルに詰めて記録する(実行した Grep と同じ条件になる)
*/
TEST_F(GrepDialogTest, RecordedWithExcludes)
{
	AddBasicFiles();
	StartRecordingKeyMacro();
	AcceptGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER, L"sub");
	});
	const std::string recorded = StopRecordingKeyMacro();

	EXPECT_THAT(Contains(GetDocumentText(), L"d.txt"), IsFalse());
	EXPECT_THAT(recorded, ::testing::HasSubstr("Grep('HIT', '*.txt;#sub', "));
}

/*!
	キーマクロの記録中に「編集中のテキストから検索」で Grep すると、記録せず、記録しないことを知らせる

	FromThisTextAccepted と同じく、文書を編集済みにして Grep を新しいウィンドウで実行させ、
	ウィンドウ数の上限のメッセージで止める。
*/
TEST_F(GrepDialogTest, FromThisTextNotRecorded)
{
	AddBasicFiles();
	auto& nodes = GetDllShareData().m_sNodes;
	const auto savedCount = nodes.m_nEditArrNum;

	std::vector<std::wstring> shown;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).Times(2).WillRepeatedly(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
		shown.emplace_back(text ? text : L"");
		return IDOK;
	}));
	StartRecordingKeyMacro();
	AcceptGrepDialog([this, &nodes](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		Check(hDlg, IDC_CHK_FROMTHISTEXT, true);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		nodes.m_nEditArrNum = MAX_EDITWINDOWS;
		pcEditDoc->m_cDocEditor.m_bIsDocModified = true;
	});
	const std::string recorded = StopRecordingKeyMacro();
	nodes.m_nEditArrNum = savedCount;	// 後続のテストのために戻す
	pcEditDoc->m_cDocEditor.m_bIsDocModified = false;
	pcEditWnd->m_cDlgGrep.m_bFromThisText = FALSE;

	ASSERT_THAT(shown, ::testing::SizeIs(2));
	EXPECT_THAT(shown[0], StrEq(LS(STR_GREP_THISTEXT_NOT_RECORDED)));
	EXPECT_THAT(recorded, ::testing::Not(::testing::HasSubstr("Grep(")));
}

/*!
	OK が入力の誤りで拒否されたら、文字コード・結果の出力・出力形式・出力のオプション・除外の正規表現を
	共有設定に書かない(その後キャンセルで閉じても、ダイアログを開いたときの値のまま)
*/
TEST_F(GrepDialogTest, RejectedOkKeepsSavedSettings)
{
	auto& search = GetDllShareData().m_Common.m_sSearch;
	using Settings = std::tuple<ECodeType, int, int, bool, bool, bool, bool>;
	const auto fields = [&search]() {
		return std::tie(search.m_nGrepCharSet, search.m_nGrepOutputLineType, search.m_nGrepOutputStyle,
			search.m_bGrepOutputFileOnly, search.m_bGrepOutputBaseFolder, search.m_bGrepSeparateFolder,
			search.m_bGrepExceptFileRegexp);
	};
	const Settings saved = fields();
	const Settings initial(CODE_AUTODETECT, 1, 1, false, false, false, false);
	fields() = initial;

	const auto shown = RejectGrepDialog([this](HWND hDlg) {
		SetConditions(hDlg, L"HIT", L"*.txt");
		SetText(hDlg, IDC_COMBO_FOLDER, L"");
		SelectCharset(hDlg, CODE_UTF8);
		SelectOutputLineType(hDlg, IDC_RADIO_NOHIT);
		SelectOutputStyle(hDlg, IDC_RADIO_OUTPUTSTYLE2);
		Check(hDlg, IDC_CHECK_FILE_ONLY, true);
		Check(hDlg, IDC_CHECK_BASE_PATH, true);
		Check(hDlg, IDC_CHECK_SEP_FOLDER, true);
		Check(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP, true);
	});
	const Settings after = fields();
	fields() = saved;	// 後続のテストのために戻す

	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGGREP4))));
	EXPECT_THAT(after, Eq(initial));
}

/*!
	「編集中のテキストから検索」で OK が入力の誤り(正しくない正規表現)で拒否されたとき、
	チェックを外すと、チェックを入れる前のファイル・フォルダー・除外の値が欄に戻る
*/
TEST_F(GrepDialogTest, FromThisTextRestoresFieldsAfterRejectedOk)
{
	auto& dlg = pcEditWnd->m_cDlgGrep;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));
	std::wstring file;
	std::wstring folderText;
	std::wstring excludeFile;
	std::wstring excludeFolder;
	dialog::ModalDialogCloser closer(L"Grep", [&](HWND hDlg) {
		SetConditions(hDlg, L"(", L"*.txt");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FILE, L"*.bak");
		SetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER, L"tmp");
		Check(hDlg, IDC_CHK_REGULAREXP, true);
		Check(hDlg, IDC_CHK_FROMTHISTEXT, true);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		SendDlgCommand(hDlg, IDOK);
		Check(hDlg, IDC_CHK_FROMTHISTEXT, false);
		SendDlgCommand(hDlg, IDC_CHK_FROMTHISTEXT);
		file = GetText(hDlg, IDC_COMBO_FILE);
		folderText = GetText(hDlg, IDC_COMBO_FOLDER);
		excludeFile = GetText(hDlg, IDC_COMBO_EXCLUDE_FILE);
		excludeFolder = GetText(hDlg, IDC_COMBO_EXCLUDE_FOLDER);
		SendDlgCommand(hDlg, IDCANCEL);
	});
	FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_DIALOG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
	dlg.m_bFromThisText = FALSE;	// 後続のテストのために戻す

	EXPECT_THAT(file, StrEq(L"*.txt"));
	EXPECT_THAT(folderText, StrEq(folder.Path().native()));
	EXPECT_THAT(excludeFile, StrEq(L"*.bak"));
	EXPECT_THAT(excludeFolder, StrEq(L"tmp"));
}

//! Grep 置換で OK が入力の誤り(空の検索フォルダー)で拒否されたとき、「バックアップを作る」を共有設定に書かない
TEST_F(GrepDialogTest, ReplaceRejectedOkKeepsBackupSetting)
{
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const bool saved = search.m_bGrepBackup;
	search.m_bGrepBackup = true;
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));
	{
		dialog::ModalDialogCloser closer(L"Grep置換", [this](HWND hDlg) {
			SetConditions(hDlg, L"HIT", L"*.txt");
			SetText(hDlg, IDC_COMBO_FOLDER, L"");
			SetText(hDlg, IDC_COMBO_TEXT2, L"REP");
			Check(hDlg, IDC_CHK_PASTE, false);
			Check(hDlg, IDC_CHK_BACKUP, false);
			SendDlgCommand(hDlg, IDOK);
			SendDlgCommand(hDlg, IDCANCEL);
		});
		FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
	}
	const bool after = search.m_bGrepBackup;
	search.m_bGrepBackup = saved;	// 後続のテストのために戻す

	EXPECT_THAT(after, IsTrue());
}

//! Grep 置換: 検索キーが空なら OK を受け付けない(Grep と違い、ファイル名の一覧にはしない)。ファイルも共有の設定も変えない
TEST_F(GrepDialogTest, ReplaceRejectsEmptyKey)
{
	AddBasicFiles();
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const bool saved = search.m_bGrepBackup;
	search.m_bGrepBackup = false;

	std::wstring shown;
	auto pUser32 = static_cast<MockUser32*>(User32::getInstance());
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _)).WillOnce(Invoke([&shown](HWND, LPCWSTR text, LPCWSTR, UINT, WORD) {
		shown = text ? text : L"";
		return IDOK;
	}));
	{
		dialog::ModalDialogCloser closer(L"Grep置換", [this](HWND hDlg) {
			SetConditions(hDlg, L"", L"a.txt");
			SetText(hDlg, IDC_COMBO_TEXT2, L"REP");
			Check(hDlg, IDC_CHK_PASTE, false);
			Check(hDlg, IDC_CHK_BACKUP, true);
			SendDlgCommand(hDlg, IDOK);
			SendDlgCommand(hDlg, IDCANCEL);
		});
		FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
	}
	const bool after = search.m_bGrepBackup;
	search.m_bGrepBackup = saved;	// 後続のテストのために戻す

	EXPECT_THAT(shown, Eq(std::wstring(LS(STR_DLGREPLC_REPSTR))));
	EXPECT_THAT(after, IsFalse());
	EXPECT_THAT(folder.ReadFile(L"a.txt"), Eq("HIT x HIT\r\nnone\r\nHIT\r\n"));
	EXPECT_THAT(folder.Exists(L"a.txt.skrold"), IsFalse());
}

/*!
	Grep 置換ダイアログは、出力のオプション 3 つ(ファイル毎最初のみ・ベースフォルダー表示・フォルダー毎に表示)を
	共有メモリの値で始める。3 つを変えずに OK しても、共有メモリの値は変わらない(#2941)
*/
TEST_F(GrepDialogTest, ReplaceStartsWithSavedOutputOptions)
{
	AddBasicFiles();
	auto& search = GetDllShareData().m_Common.m_sSearch;
	//! ファイル毎最初のみ・ベースフォルダー表示・フォルダー毎に表示
	using Flags = std::tuple<bool, bool, bool>;
	const auto savedOf = [&search]() {
		return Flags(search.m_bGrepOutputFileOnly, search.m_bGrepOutputBaseFolder, search.m_bGrepSeparateFolder);
	};
	const auto save = [&search](const Flags& flags) {
		std::tie(search.m_bGrepOutputFileOnly, search.m_bGrepOutputBaseFolder, search.m_bGrepSeparateFolder) = flags;
	};
	const Flags original = savedOf();

	// 2 回目は 1 回目と逆の値にする(前に開いたときの値が残っていれば失敗する)
	for (const auto& expected : { Flags(true, false, true), Flags(false, true, false) }) {
		ResetDocument();
		save(expected);
		Flags shown;
		{
			dialog::ModalDialogCloser closer(L"Grep置換", [this, &shown](HWND hDlg) {
				shown = Flags(IsItemChecked(hDlg, IDC_CHECK_FILE_ONLY), IsItemChecked(hDlg, IDC_CHECK_BASE_PATH),
					IsItemChecked(hDlg, IDC_CHECK_SEP_FOLDER));
				SetConditions(hDlg, L"HIT", L"a.txt");
				// SetConditions() が外した 3 つを、開いたときの表示に戻す
				Check(hDlg, IDC_CHECK_FILE_ONLY, std::get<0>(shown));
				Check(hDlg, IDC_CHECK_BASE_PATH, std::get<1>(shown));
				Check(hDlg, IDC_CHECK_SEP_FOLDER, std::get<2>(shown));
				SetText(hDlg, IDC_COMBO_TEXT2, L"REP");
				Check(hDlg, IDC_CHK_PASTE, false);
				Check(hDlg, IDC_CHK_BACKUP, false);
				SendDlgCommand(hDlg, IDOK);
			});
			FORWARD_WM_COMMAND(pcEditWnd->GetHwnd(), F_GREP_REPLACE_DLG, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
		}
		EXPECT_THAT(shown, Eq(expected));
		EXPECT_THAT(savedOf(), Eq(expected));
	}
	save(original);	// 後続のテストのために戻す

	// 「ファイル毎最初のみ」がオンでも、置換はファイルの中のすべての一致に行う(結果の行だけが減る)
	EXPECT_THAT(folder.ReadFile(L"a.txt"), StrEq("REP x REP\r\nnone\r\nREP\r\n"));
}

/*!
	SetInitialOptions() の検索の条件(コマンドラインの -GREPDLG)は、次に開くダイアログの初期値にだけ使う。
	キャンセルしたときは共有設定に書かず、その次に開くダイアログは共有設定の値で始まる
*/
TEST_F(GrepDialogTest, InitialOptionsAreUsedOnceAndNotSaved)
{
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto savedSubFolder = search.m_bGrepSubFolder;
	const auto savedOption = search.m_sSearchOption;
	const auto savedCharSet = search.m_nGrepCharSet;
	const auto savedLineType = search.m_nGrepOutputLineType;
	const auto savedStyle = search.m_nGrepOutputStyle;
	search.m_bGrepSubFolder = FALSE;
	search.m_sSearchOption = SSearchOption(false, false, false);
	search.m_nGrepCharSet = CODE_SJIS;
	search.m_nGrepOutputLineType = 1;
	search.m_nGrepOutputStyle = 1;

	GrepInfo gi;
	gi.bGrepSubFolder = true;
	gi.sGrepSearchOption = SSearchOption(false, false, true);
	gi.nGrepCharSet = CODE_UTF8;
	gi.nGrepOutputLineType = 2;
	gi.nGrepOutputStyle = 2;

	//! ダイアログの表示: サブフォルダー・単語単位・文字コード・否ヒット行・出力形式 2
	using Shown = std::tuple<bool, bool, ECodeType, bool, bool>;
	const auto shownOf = [](HWND hDlg) {
		const HWND hCombo = ::GetDlgItem(hDlg, IDC_COMBO_CHARSET);
		const auto index = ::SendMessageW(hCombo, CB_GETCURSEL, 0, 0);
		return Shown(IsItemChecked(hDlg, IDC_CHK_SUBFOLDER), IsItemChecked(hDlg, IDC_CHK_WORD),
			ECodeType(::SendMessageW(hCombo, CB_GETITEMDATA, index, 0)),
			IsItemChecked(hDlg, IDC_RADIO_NOHIT), IsItemChecked(hDlg, IDC_RADIO_OUTPUTSTYLE2));
	};
	//! 共有設定: サブフォルダー・単語単位・文字コード・結果の出力・出力形式
	using Saved = std::tuple<bool, bool, ECodeType, int, int>;
	const auto savedOf = [&search]() {
		return Saved(search.m_bGrepSubFolder != FALSE, search.m_sSearchOption.bWordOnly, search.m_nGrepCharSet,
			search.m_nGrepOutputLineType, search.m_nGrepOutputStyle);
	};

	pcEditWnd->m_cDlgGrep.SetInitialOptions(gi);
	Shown first;
	CancelGrepDialog([&](HWND hDlg) { first = shownOf(hDlg); });
	const Saved afterCancel = savedOf();
	Shown second;
	CancelGrepDialog([&](HWND hDlg) { second = shownOf(hDlg); });

	// 後続のテストのために戻す
	search.m_bGrepSubFolder = savedSubFolder;
	search.m_sSearchOption = savedOption;
	search.m_nGrepCharSet = savedCharSet;
	search.m_nGrepOutputLineType = savedLineType;
	search.m_nGrepOutputStyle = savedStyle;

	EXPECT_THAT(first, Eq(Shown(true, true, CODE_UTF8, true, true)));
	EXPECT_THAT(afterCancel, Eq(Saved(false, false, CODE_SJIS, 1, 1)));
	EXPECT_THAT(second, Eq(Shown(false, false, CODE_SJIS, false, false)));
}

/*!
	SetInitialOptions() は、-GOPT の F・B・D・E(出力のオプション)も、次に開くダイアログの初期値にする(#2889)。
	キャンセルしたときは共有設定に書かず、その次に開くダイアログは共有設定の値で始まる
*/
TEST_F(GrepDialogTest, InitialOptionsIncludeOutputOptions)
{
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto savedFileOnly = search.m_bGrepOutputFileOnly;
	const auto savedBaseFolder = search.m_bGrepOutputBaseFolder;
	const auto savedSeparateFolder = search.m_bGrepSeparateFolder;
	const auto savedExceptRegexp = search.m_bGrepExceptFileRegexp;
	search.m_bGrepOutputFileOnly = false;
	search.m_bGrepOutputBaseFolder = false;
	search.m_bGrepSeparateFolder = false;
	search.m_bGrepExceptFileRegexp = false;

	GrepInfo gi;
	gi.bGrepOutputFileOnly = true;
	gi.bGrepOutputBaseFolder = true;
	gi.bGrepSeparateFolder = true;
	gi.bGrepExceptFileRegexp = true;

	//! ダイアログの表示と共有設定: ファイル毎最初のみ・ベースフォルダー表示・フォルダー毎に表示・除外ファイルを正規表現
	using Flags = std::tuple<bool, bool, bool, bool>;
	const auto shownOf = [](HWND hDlg) {
		return Flags(IsItemChecked(hDlg, IDC_CHECK_FILE_ONLY), IsItemChecked(hDlg, IDC_CHECK_BASE_PATH),
			IsItemChecked(hDlg, IDC_CHECK_SEP_FOLDER), IsItemChecked(hDlg, IDC_CHK_EXCLUDE_FILE_REGEXP));
	};
	const auto savedOf = [&search]() {
		return Flags(search.m_bGrepOutputFileOnly, search.m_bGrepOutputBaseFolder,
			search.m_bGrepSeparateFolder, search.m_bGrepExceptFileRegexp);
	};

	pcEditWnd->m_cDlgGrep.SetInitialOptions(gi);
	Flags first;
	CancelGrepDialog([&](HWND hDlg) { first = shownOf(hDlg); });
	const Flags afterCancel = savedOf();
	Flags second;
	CancelGrepDialog([&](HWND hDlg) { second = shownOf(hDlg); });

	// 後続のテストのために戻す
	search.m_bGrepOutputFileOnly = savedFileOnly;
	search.m_bGrepOutputBaseFolder = savedBaseFolder;
	search.m_bGrepSeparateFolder = savedSeparateFolder;
	search.m_bGrepExceptFileRegexp = savedExceptRegexp;

	EXPECT_THAT(first, Eq(Flags(true, true, true, true)));
	EXPECT_THAT(afterCancel, Eq(Flags(false, false, false, false)));
	EXPECT_THAT(second, Eq(Flags(false, false, false, false)));
}

} // namespace grep_test
