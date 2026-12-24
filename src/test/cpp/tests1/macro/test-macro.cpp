/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"

#include "macro/CKeyMacroMgr.h"
#include "macro/CMacro.h"
#include "macro/CMacroFactory.h"
#include "macro/CPPAMacroMgr.h"
#include "macro/CPythonMacroManager.h"
#include "macro/CWSHManager.h"
#include "io/CTextStream.h"
#include "cmd/CViewCommander.h"

#include "window/EditorTestSuite.hpp"

#include "dlg/MockCDlgOpenFile.hpp"
#include "plugin/CJackManager.h"
#include "plugin/CPluginManager.h"
#include "util/module.h"
#include "util/os/MockUser32.hpp"
#include "sakura_rc.h"

#include <fstream>
#include <iterator>
#include <regex>

std::filesystem::path GetTempFilePathWithExt(std::wstring_view prefix, std::wstring_view extension);

#if defined(_MSC_VER) &&  defined(_DEBUG)

namespace macro {

constexpr auto& erLangScript = LR"ERLANG(
% コメント
Parent = self().
	spawn( fun()->Parent !{ok, 42} end ).
	receive
	{ ok, Value } -> Value
end.)ERLANG";

/*!
 * @brief キーマクロに記録できる機能
 *
 * 本来は本体に入れるべきだが、一旦仮置き。
 */
constexpr std::array g_RecordableFunctions{
	F_FILE_REOPEN,
	F_FILE_REOPEN_SJIS,
	F_FILE_REOPEN_JIS,
	F_FILE_REOPEN_EUC,
	F_FILE_REOPEN_LATIN1,
	F_FILE_REOPEN_UNICODE,
	F_FILE_REOPEN_UNICODEBE,
	F_FILE_REOPEN_UTF8,
	F_FILE_REOPEN_CESU8,
	F_FILE_REOPEN_UTF7,
	F_WCHAR,
	F_IME_CHAR,
	F_UNDO,
	F_REDO,
	F_DELETE,
	F_DELETE_BACK,
	F_WordDeleteToStart,
	F_WordDeleteToEnd,
	F_WordCut,
	F_WordDelete,
	F_LineCutToStart,
	F_LineCutToEnd,
	F_LineDeleteToStart,
	F_LineDeleteToEnd,
	F_CUT_LINE,
	F_DELETE_LINE,
	F_DUPLICATELINE,
	F_MOVELINE_UP,
	F_MOVELINE_DOWN,
	F_INDENT_TAB,
	F_UNINDENT_TAB,
	F_INDENT_SPACE,
	F_UNINDENT_SPACE,
	F_LTRIM,
	F_RTRIM,
	F_SORT_ASC,
	F_SORT_DESC,
	F_MERGE,
	F_UP,
	F_DOWN,
	F_LEFT,
	F_RIGHT,
	F_HalfPageUp,
	F_HalfPageDown,
	F_1PageUp,
	F_1PageDown,
	F_UP2,
	F_DOWN2,
	F_GOLINETOP,
	F_GOLINEEND,
	F_GOFILETOP,
	F_GOFILEEND,
	F_WORDLEFT,
	F_WORDRIGHT,
	F_CURLINECENTER,
	F_CURLINETOP,
	F_CURLINEBOTTOM,
	F_JUMPHIST_PREV,
	F_JUMPHIST_NEXT,
	F_JUMPHIST_SET,
	F_MODIFYLINE_NEXT,
	F_MODIFYLINE_PREV,
	F_SELECTWORD,
	F_SELECTALL,
	F_SELECTLINE,
	F_BEGIN_SEL,
	F_UP_SEL,
	F_DOWN_SEL,
	F_LEFT_SEL,
	F_RIGHT_SEL,
	F_UP2_SEL,
	F_DOWN2_SEL,
	F_WORDLEFT_SEL,
	F_WORDRIGHT_SEL,
	F_GOLINETOP_SEL,
	F_GOLINEEND_SEL,
	F_HalfPageUp_Sel,
	F_HalfPageDown_Sel,
	F_1PageUp_Sel,
	F_1PageDown_Sel,
	F_GOFILETOP_SEL,
	F_GOFILEEND_SEL,
	F_MODIFYLINE_NEXT_SEL,
	F_MODIFYLINE_PREV_SEL,
	F_BEGIN_BOX,
	F_UP_BOX,
	F_DOWN_BOX,
	F_LEFT_BOX,
	F_RIGHT_BOX,
	F_UP2_BOX,
	F_DOWN2_BOX,
	F_WORDLEFT_BOX,
	F_WORDRIGHT_BOX,
	F_GOLOGICALLINETOP_BOX,
	F_GOLINETOP_BOX,
	F_GOLINEEND_BOX,
	F_HalfPageUp_BOX,
	F_HalfPageDown_BOX,
	F_1PageUp_BOX,
	F_1PageDown_BOX,
	F_GOFILETOP_BOX,
	F_GOFILEEND_BOX,
	F_CUT,
	F_COPY,
	F_COPY_ADDCRLF,
	F_COPY_CRLF,
	F_PASTE,
	F_PASTEBOX,
	F_INSTEXT_W,
	F_COPYLINES,
	F_COPYLINESASPASSAGE,
	F_COPYLINESWITHLINENUMBER,
	F_COPY_COLOR_HTML,
	F_COPY_COLOR_HTML_LINENUMBER,
	F_COPYPATH,
	F_COPYDIRPATH,
	F_COPYTAG,
	F_COPYFNAME,
	F_CREATEKEYBINDLIST,
	F_INS_DATE,
	F_INS_TIME,
	F_CTRL_CODE,
	F_INS_FILE_USED_RECENTLY,
	F_INS_FOLDER_USED_RECENTLY,
	F_TOLOWER,
	F_TOUPPER,
	F_TOHANKAKU,
	F_TOHANKATA,
	F_TOZENEI,
	F_TOHANEI,
	F_TOZENKAKUKATA,
	F_TOZENKAKUHIRA,
	F_HANKATATOZENKATA,
	F_HANKATATOZENHIRA,
	F_TABTOSPACE,
	F_SPACETOTAB,
	F_CODECNV_AUTO2SJIS,
	F_CODECNV_EMAIL,
	F_CODECNV_EUC2SJIS,
	F_CODECNV_UNICODE2SJIS,
	F_CODECNV_UNICODEBE2SJIS,
	F_CODECNV_UTF82SJIS,
	F_CODECNV_UTF72SJIS,
	F_CODECNV_SJIS2JIS,
	F_CODECNV_SJIS2EUC,
	F_CODECNV_SJIS2UTF8,
	F_CODECNV_SJIS2UTF7,
	F_SEARCH_NEXT,
	F_SEARCH_PREV,
	F_REPLACE,
	F_REPLACE_ALL,
	F_SEARCH_CLEARMARK,
	F_JUMP_SRCHSTARTPOS,
	F_GREP,
	F_GREP_REPLACE,
	F_JUMP,
	F_TAGJUMP,
	F_TAGJUMPBACK,
	F_BRACKETPAIR,
	F_BOOKMARK_SET,
	F_BOOKMARK_NEXT,
	F_BOOKMARK_PREV,
	F_BOOKMARK_RESET,
	F_BOOKMARK_PATTERN,
	F_FUNCLIST_NEXT,
	F_FUNCLIST_PREV,
	F_CHGMOD_INS,
	F_CHG_CHARSET,
	F_CHGMOD_EOL,
	F_CANCEL_MODE,
	F_EXECEXTMACRO,
	F_SETFONTSIZE,
	F_TEXTWRAPMETHOD,
	F_SELECT_COUNT_MODE,
	F_EXECMD,
	F_REDRAW,
	F_WIN_OUTPUT,
	F_TOPMOST,
};

std::filesystem::path find_dll_in_the_path(const std::filesystem::path& dllname)
{
	std::wstring envPath(std::numeric_limits<short>::max() + 1, L'\0');
	if (const auto ret = ::GetEnvironmentVariableW(L"PATH", std::data(envPath), DWORD(std::size(envPath)))) {
		envPath.resize(ret);
	}

	std::wstringstream ss(envPath);
	std::wstring dir;

	while (std::getline(ss, dir, L';')) {
		const auto p = std::filesystem::path{ dir };
		if (!fexist(p / dllname)) {
			continue;
		}
		std::wcout << L"dll found: '" << (p / dllname) << L"'" << std::endl;

		using DllHolder = cxx::ResourceHolder<&::FreeLibrary>;
		if (DllHolder dllHolder = ::LoadLibraryW((p / dllname).c_str()); !dllHolder) {
			//エラーコード取得
			const auto err = ::GetLastError();

			LPWSTR msg = nullptr;
			::FormatMessageW(
				FORMAT_MESSAGE_ALLOCATE_BUFFER |
				FORMAT_MESSAGE_FROM_SYSTEM |
				FORMAT_MESSAGE_IGNORE_INSERTS,
				nullptr,
				err,
				0,
				LPWSTR(&msg),
				0,
				nullptr
			);

			std::wcout << L"fail to load: '" << (p / dllname) << L"' caused by '" << msg << L"'" << std::endl;

			::LocalFree(msg);

			continue;
		}

		return p;
	}

	return "";
}

struct MacroMgrTest : public ::testing::Test, public window::EditorTestSuite, public window::UiaTestSuite {
	/*!
	 * テストスイートの開始前に1回だけ呼ばれる関数
	 */
	static void SetUpTestSuite()
	{
		SetUpUiaTestSuite();

		SetUpEditor();
	}

	/*!
	 * テストスイートの終了後に1回だけ呼ばれる関数
	 */
	static void TearDownTestSuite()
	{
		TearDownEditor();

		TearDownUiaTestSuite();
	}

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		ResetText();

		User32::setInstance<MockUser32>();
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override
	{
		// 他のテストに影響しないよう、編集内容と選択範囲を初期化する
		ResetText();

		User32::resetInstance();

		CDlgOpenFile::resetInstance();
	}
};

/*!
 * キーマクロマネージャーのテスト
 */
TEST_F(MacroMgrTest, CKeyMacroMgr001)
{
	EXPECT_THAT(CKeyMacroMgr::Creator(L"ppa"), IsNull());

	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L""), IsTrue());

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	const auto path = GetTempFilePathWithExt(L"tes", L"mac");
	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsFalse());

	std::wofstream fs(path);
	fs << L" \t" << std::endl;
	fs << L"// comment." << std::endl;
	fs << L"\t// indented comment." << std::endl;
	fs.close();

	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsTrue());

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	std::error_code ec;

	std::filesystem::remove(path, ec);

	// 保存するだけ
	EXPECT_THAT(((CKeyMacroMgr*)mgr.get())->SaveKeyMacro(unusedArg1, path.c_str()), IsTrue());

	std::filesystem::remove(path, ec);

	// 引数が足りなくてHandleCommandがfalseを返すケースの確認
	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Char()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_CharIme()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_CtrlCode()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_ChgmodEOL()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_SetMsgQuoteStr()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_InsText()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_AddTail()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0 ), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_InsBoxText()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Jump()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_BookmarkPattern()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Diff()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_ExecCommand()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_TraceOut()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_PutFile()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_InsFile()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Replace()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_ReplaceAll()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Replace('置換文字列がなくて失敗')"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_ReplaceAll('置換文字列がなくて失敗')"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_GrepReplace()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Grep()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_GrepReplace('置換文字列がなくて失敗')"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_GrepReplace('検索キー', 'ファイル種別が未指定')"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Grep('ファイル種別が未指定')"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_GrepReplace('検索キー', '置換文字列', 'フォルダーが未指定')"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_Grep('検索キー', 'フォルダーが未指定')"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_FileOpen()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_FileSaveAs()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_MoveCursorLayout()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_MoveCursor()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_StatusMsg()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_SetViewTop()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_SetViewLeft()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_SetViewTop(-1)"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"S_SetViewLeft(-1)"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);

	std::array<LPARAM, 4> lparams = {};
	for (const auto& eFunc : g_RecordableFunctions) {
		EXPECT_NO_THROW(pcSMacroMgr->Append(STAND_KEYMACRO, eFunc, std::data(lparams), &GetActiveView()))  << L"unexpected: " << ::testing::PrintToString(eFunc);
	}

	const auto eFunc = F_EXECMD;
	lparams[0] = LPARAM(LR"(C:\Windows\System32\notepad.exe)");
	lparams[1] = LPARAM(1);
	lparams[2] = LPARAM(LR"(C:\Windows)");
	EXPECT_NO_THROW(pcSMacroMgr->Append(STAND_KEYMACRO, eFunc, std::data(lparams), &GetActiveView()))  << L"unexpected: " << ::testing::PrintToString(eFunc);
}

/*!
 * @brief キーマクロマネージャーのテスト
 */
TEST_F(MacroMgrTest, CKeyMacroMgr_LoadKeyMacro001)
{
	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	// 引数が足りない
	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"S_Char()"));
	EXPECT_FALSE(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
}

/*!
 * @brief キーマクロ読み込みのテスト（構文エラー：括弧がない）
 */
TEST_F(MacroMgrTest, CKeyMacroMgr_LoadKeyMacro101)
{
	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	// 構文エラー（括弧がない）
	EXPECT_FALSE(mgr->LoadKeyMacroStr(unusedArg1, L"S_Char 53"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
}

/*!
 * @brief キーマクロ読み込みのテスト（構文エラー：引数がない）
 */
TEST_F(MacroMgrTest, CKeyMacroMgr_LoadKeyMacro102)
{
	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	// 構文エラー
	EXPECT_FALSE(mgr->LoadKeyMacroStr(unusedArg1, L"S_ChgmodINS( , )"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
}

/*!
 * @brief キーマクロ読み込みのテスト（型エラー：数値に文字列）
 */
TEST_F(MacroMgrTest, CKeyMacroMgr_LoadKeyMacro103)
{
	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	// 数値引数に文字列が指定された
	EXPECT_FALSE(mgr->LoadKeyMacroStr(unusedArg1, L"S_Char('A')"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
}

/*!
 * @brief キーマクロ読み込みのテスト（型エラー：文字列に数値）
 */
TEST_F(MacroMgrTest, CKeyMacroMgr_LoadKeyMacro104)
{
	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	// 文字列引数に数値が指定された
	EXPECT_FALSE(mgr->LoadKeyMacroStr(unusedArg1, L"S_InsText(4649)"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
}

/*!
 * @brief キーマクロ読み込みのテスト（文字列が終端されていない）
 */
TEST_F(MacroMgrTest, CKeyMacroMgr_LoadKeyMacro105)
{
	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	// 文字列引数の「閉じ引用符」が欠落
	EXPECT_FALSE(mgr->LoadKeyMacroStr(unusedArg1, LR"(S_InputBox('test\u000d\\n', 'test\', 0))"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
}

/*!
 * @brief キーマクロ読み込みのテスト（未定義のマクロコマンド）
 */
TEST_F(MacroMgrTest, CKeyMacroMgr_LoadKeyMacro106)
{
	CKeyMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

	// 未定義のマクロコマンド
	EXPECT_FALSE(mgr->LoadKeyMacroStr(unusedArg1, L"UnDefinedCommand()"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
}

/*!
 * マクロコマンド：SPACEの挿入を設定する
 */
TEST_F(MacroMgrTest, Command_CHGINSSPACE001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeInsertSpace(1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeInsertSpace(0);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：入力する改行コードを設定
 */
TEST_F(MacroMgrTest, Command_CHGMOD_EOL001)
{
	// 初期状態はCRLF
	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::cr_and_lf));

	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"ChgmodEOL(3);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::line_feed));

	// 後続に影響しないよう元に戻しておく
	ExecEditorCommand(F_CHGMOD_EOL_CRLF);
	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::cr_and_lf));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：タブサイズを取得する
 */
TEST_F(MacroMgrTest, Command_CHGTABWIDTH001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeTabWidth(8)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeTabWidth(4)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：折り返し桁を設定する
 */
TEST_F(MacroMgrTest, Command_CHGWRAPCOLUMN001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	const auto nTextWrapMethodCur_Old = GetDocument()->m_nTextWrapMethodCur;

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeWrapColumn(9)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeWrapColumn(80)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	GetDocument()->m_nTextWrapMethodCur = nTextWrapMethodCur_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：COOKIE関連
 */
TEST_F(MacroMgrTest, Command_COOKIES001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetCookieDefault('window', 'myCookie', 'None');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"SetCookie('window', 'myCookie', 'Some');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetCookieNames('window');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetCookie('window', 'myCookie');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"DeleteCookie('window', 'myCookie');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ファイルダイアログの表示
 */
TEST_F(MacroMgrTest, Command_FILEOPENDIALOG001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	CDlgOpenFile::setInstance<MockCDlgOpenFile>();

	MockCDlgOpenFile::gm_Files.emplace_back(L"test.txt");

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"FileOpenDialog('test.txt', '.txt')"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ファイルダイアログの表示
 */
TEST_F(MacroMgrTest, Command_FILEOPENDIALOG002)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	CDlgOpenFile::setInstance<MockCDlgOpenFile>();

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(Return(false));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"FileOpenDialog('test.txt', '.txt')"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ファイルダイアログの表示
 */
TEST_F(MacroMgrTest, Command_FILESAVEDIALOG001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	CDlgOpenFile::setInstance<MockCDlgOpenFile>();

	MockCDlgOpenFile::gm_Files.emplace_back(L"test.txt");

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"FileSaveDialog('test.txt', '.txt')"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：フォルダー選択ダイアログの表示
 */
TEST_F(MacroMgrTest, Command_FOLDERDIALOG101)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	const auto script = std::format(L"FolderDialog('test.txt', '{}');", std::wstring(_MAX_PATH, L'a'));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, script.c_str()));
	EXPECT_FALSE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：アウトライン解析(OUTLINE_WZTXT)
 */
TEST_F(MacroMgrTest, Command_FUNCLIST001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& typeConfig = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	auto& view = pcEditWnd->GetActiveView();

	const auto eDefaultOutline_Old = typeConfig.m_eDefaultOutline;

	typeConfig.m_eDefaultOutline = OUTLINE_WZTXT;

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Outline(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	typeConfig.m_eDefaultOutline = eDefaultOutline_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：アウトライン解析(OUTLINE_BOOKMARK)
 */
TEST_F(MacroMgrTest, Command_FUNCLIST002)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& typeConfig = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	auto& view = pcEditWnd->GetActiveView();

	const auto eDefaultOutline_Old = typeConfig.m_eDefaultOutline;

	typeConfig.m_eDefaultOutline = OUTLINE_BOOKMARK;

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Outline(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	typeConfig.m_eDefaultOutline = eDefaultOutline_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：アウトライン解析(OUTLINE_ERLANG)
 */
TEST_F(MacroMgrTest, Command_FUNCLIST003)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& typeConfig = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	auto& view = pcEditWnd->GetActiveView();

	const auto eDefaultOutline_Old = typeConfig.m_eDefaultOutline;

	typeConfig.m_eDefaultOutline = OUTLINE_ERLANG;

	ResetText(erLangScript, CLogicPoint( 1, 1 ) );

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Outline(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	typeConfig.m_eDefaultOutline = eDefaultOutline_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：アウトライン解析(OUTLINE_XML)
 */
TEST_F(MacroMgrTest, Command_FUNCLIST004)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& typeConfig = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	auto& view = pcEditWnd->GetActiveView();

	const auto eDefaultOutline_Old = typeConfig.m_eDefaultOutline;

	typeConfig.m_eDefaultOutline = OUTLINE_XML;

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Outline(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	typeConfig.m_eDefaultOutline = eDefaultOutline_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：アウトライン解析(OUTLINE_FILETREE)
 */
TEST_F(MacroMgrTest, Command_FUNCLIST005)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& typeConfig = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	auto& view = pcEditWnd->GetActiveView();

	const auto eDefaultOutline_Old = typeConfig.m_eDefaultOutline;

	typeConfig.m_eDefaultOutline = OUTLINE_FILETREE;

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Outline(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	typeConfig.m_eDefaultOutline = eDefaultOutline_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：アウトライン解析(プラグイン)
 */
TEST_F(MacroMgrTest, Command_FUNCLIST006)
{
	std::error_code ec;

	// プラグイン設定フォルダー
	const auto pluginPath = GetIniFileName().remove_filename().append(L"plugins");

	// プラグイン名
	std::wstring_view pluginName = L"test-plugin";

	std::filesystem::create_directories(pluginPath / pluginName, ec);

	{
		std::ofstream fos(pluginPath / pluginName / L"plugin.def");
		fos << "[Plugin]" << std::endl;
		fos << "Id=TestWshPlugin" << std::endl;
		fos << "Name=Test WSH Plugin" << std::endl;
		fos << "Type=wsh" << std::endl;
		fos << "[Plug]" << std::endl;
		fos << "Outline=noop.js" << std::endl;
		fos << "Outline.Label=No-op outline" << std::endl;
	}

	{
		std::ofstream fos(pluginPath / pluginName / L"noop.js");
		fos << std::endl;
	}

	auto& sPlugin = GetDllShareData().m_Common.m_sPlugin;
	sPlugin.m_bEnablePlugin = true;

	auto& pluginRec = sPlugin.m_PluginTable[0];
	pluginRec.m_nCmdNum = 1;
	pluginRec.m_szId = L"TestWshPlugin";
	pluginRec.m_szName = L"test-plugin";

	// ジャック初期化
	CJackManager::getInstance();

	// プラグイン読み込み
	CPluginManager::getInstance()->LoadAllPlugin();

	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& typeConfig = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	auto& view = pcEditWnd->GetActiveView();

	const auto eDefaultOutline_Old = typeConfig.m_eDefaultOutline;

	typeConfig.m_eDefaultOutline = CPlug::GetOutlineType(CPlug::GetPluginFunctionCode(0, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Outline(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	typeConfig.m_eDefaultOutline = eDefaultOutline_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);

	std::filesystem::remove_all(pluginPath, ec);
}

/*!
 * マクロコマンド：メニュー作成
 */
TEST_F(MacroMgrTest, Command_CREATEMENU001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return<int>(0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"CreateMenu(0, '[C]チェック項目(&A),[S]サブメニュー(&B),サブメニュー1, [E]サブメニュー2,-,[D]非活性');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return<int>(0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"CreateMenu(1, '[C]チェック項目(&A),[S]サブメニュー(&B),サブメニュー1, [E]サブメニュー2,-,[D]非活性');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：行属性を取得する
 */
TEST_F(MacroMgrTest, Command_GETLINEATTRIBUTE001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineAttribute(1, 0);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineAttribute(1, 1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineAttribute(1, 2);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineAttribute(1, 3);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineAttribute(1, 4);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineAttribute(1, 5);"));
	EXPECT_FALSE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：指定行論理データを取得する
 */
TEST_F(MacroMgrTest, Command_GETLINESTR001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineStr(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：文字列のレイアウト幅を取得する
 */
TEST_F(MacroMgrTest, Command_GETSTRLAYOUTLENGTH001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetStrLayoutLength('test');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetStrLayoutLength('test', 4);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：選択した文字列を取得
 */
TEST_F(MacroMgrTest, Command_GETSELECTED001)
{
	CWSHMacroManager::declare();

	ResetText(L"This is dummy string.\r\n", CLogicPoint(13, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(8, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"GetSelectedString(0)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：カーソル位置にファイルを挿入
 */
TEST_F(MacroMgrTest, Command_INSFILE001)
{
	auto iniPath = GetIniFileName();
	const auto path = iniPath.replace_filename(L"dummy.txt");

	{
		std::ofstream fos(path);
		fos << "This is dummy file." << std::endl;
	}

	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	std::wstring script{ L"InsFile('" };
	for (const auto& c : path.native()) {
		if (L'\\' == c || L'\'' == c) script += L'\\';
		script += c;
	}
	script += std::format(L"', {})", static_cast<int>(ECodeType::CODE_AUTODETECT));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, script.c_str()));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_THAT(GetAllText(), StrEq(L"This is dummy file.\r\n"));

	EXPECT_THAT(GetCaret().GetCaretLogicPos().y, Eq(CLogicInt(1)));	//最終行
	EXPECT_THAT(GetCaret().GetCaretLogicPos().x, Eq(CLogicInt(0)));	//最終桁

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);

	std::error_code ec;
	std::filesystem::remove(path, ec);
}

/*!
 * マクロコマンド：選択状態のロックを取得
 */
TEST_F(MacroMgrTest, Command_ISTEXTSELECTINGLOCK001)
{
	CWSHMacroManager::declare();

	ResetText(L"abc\r\ndef", CLogicPoint(3, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	const auto bSelectingLock_Old = GetSelectionInfo().m_bSelectingLock;

	GetSelectionInfo().m_bSelectingLock = false;

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"IsTextSelectingLock()"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	GetSelectionInfo().m_bSelectingLock = true;

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"IsTextSelectingLock()"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	GetSelectionInfo().SetBoxSelect(true);

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"IsTextSelectingLock()"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	GetSelectionInfo().SetBoxSelect(false);

	GetSelectionInfo().m_bSelectingLock = bSelectingLock_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：選択状態を取得
 *
 * 選択あり、通常選択
 */
TEST_F(MacroMgrTest, Command_ISTEXTSELECTED001)
{
	CWSHMacroManager::declare();

	ResetText(L"abc\r\ndef", CLogicPoint(3, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"IsTextSelected()"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：選択状態を取得
 *
 * 選択あり、矩形選択
 */
TEST_F(MacroMgrTest, Command_ISTEXTSELECTED002)
{
	CWSHMacroManager::declare();

	ResetText(L"abc\r\ndef", CLogicPoint(1, 0));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_DOWN_BOX);
	ExecEditorCommand(F_RIGHT_BOX);

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"IsTextSelected()"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ロジック行番号を取得する
 */
TEST_F(MacroMgrTest, Command_LAYOUTTOLOGICLINENUM001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"LayoutToLogicLineNum(1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ロジック桁番号を取得する
 */
TEST_F(MacroMgrTest, Command_LINECOLUMNTOINDEX001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"LineColumnToIndex(1, 1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：レイアウト桁番号を取得する
 */
TEST_F(MacroMgrTest, Command_LINEINDEXTOCOLUMN001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"LineIndexToColumn(1, 1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：スリープ
 */
TEST_F(MacroMgrTest, Command_MACROSLEEP001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Sleep(10);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：メッセージボックスを出す
 */
TEST_F(MacroMgrTest, Command_MESSAGEBOX001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.Times(2)
		.WillRepeatedly(Return(MB_OK));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"MessageBox('test', 0x20); WarnMsg('test');"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ビープを鳴らす
 */
TEST_F(MacroMgrTest, Command_MSGBEEP001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	struct SParam {
		int nArg;
		UINT uType;
	};

	constexpr std::array params = {
		SParam{ 0, MB_OK },
		SParam{ 1, MB_ICONERROR },
		SParam{ 2, MB_ICONQUESTION },
		SParam{ 3, MB_ICONWARNING },
		SParam{ 4, MB_ICONINFORMATION },
		SParam{ 5, MB_OK },
		SParam{ -1, static_cast<UINT>(-1) },	// 謎仕様
	};

	for (const auto& param : params) {
		User32::setInstance<MockUser32>();

		auto pUser32 = (MockUser32*)User32::getInstance();
		EXPECT_CALL(*pUser32, MessageBeep(param.uType))
			.WillOnce(Return(MB_OK));

		auto script = std::format(L"MsgBeep({})", param.nArg);
		EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, script.c_str()));
		EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

		User32::resetInstance();
	}

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：編集中の内容を別名保存
 *
 * オプションを指定しない場合、ファイル全体を出力
 */
TEST_F(MacroMgrTest, Command_PUTFILE001)
{
	auto iniPath = GetIniFileName();
	const auto path = iniPath.replace_filename(L"dummy.txt");

	CWSHMacroManager::declare();

	ResetText(L"This is dummy file.\r\n");

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	std::wstring script{ L"PutFile('" };
	for (const auto& c : path.native()) {
		if (L'\\' == c || L'\'' == c) script += L'\\';
		script += c;
	}
	script += std::format(L"', {})", static_cast<int>(ECodeType::CODE_AUTODETECT));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, script.c_str()));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(fexist(path));

	auto input = std::ifstream{ path, std::ios::binary };
	const auto actual = std::string{
		std::istreambuf_iterator<char>{ input },
		std::istreambuf_iterator<char>{}
	};
	EXPECT_THAT(actual, StrEq("This is dummy file.\r\n"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：編集中の内容を別名保存
 *
 * オプションを指定した場合、選択範囲のみ出力
 */
TEST_F(MacroMgrTest, Command_PUTFILE002)
{
	auto iniPath = GetIniFileName();
	const auto path = iniPath.replace_filename(L"dummy.txt");

	CWSHMacroManager::declare();

	ResetText(L"This is dummy file.\r\n", CLogicPoint(4, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	std::wstring script{ L"PutFile('" };
	for (const auto& c : path.native()) {
		if (L'\\' == c || L'\'' == c) script += L'\\';
		script += c;
	}
	script += std::format(L"', {}, 1)", static_cast<int>(ECodeType::CODE_UTF8));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, script.c_str()));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(fexist(path));

	auto input = std::ifstream{ path, std::ios::binary };
	const auto actual = std::string{
		std::istreambuf_iterator<char>{ input },
		std::istreambuf_iterator<char>{}
	};
	EXPECT_THAT(actual, StrEq("This"));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：再描画スイッチを設定する
 */
TEST_F(MacroMgrTest, Command_SETDRAWSWITCH001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"SetDrawSwitch(0);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"SetDrawSwitch(1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ビューの左端の桁数をを設定する
 */
TEST_F(MacroMgrTest, Command_SETVIEWLEFT001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"SetViewLeft(1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"SetDrawSwitch(1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：ビューの上の行数を設定する
 */
TEST_F(MacroMgrTest, Command_SETVIEWTOP001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"SetViewTop(1);"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：アンドゥバッファを操作する
 */
TEST_F(MacroMgrTest, Command_UNDOBUFFER001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& view = pcEditWnd->GetActiveView();

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"AddRefUndoBuffer(); AppendUndoBufferCursor(); CommitUndoBuffer(); SetUndoBuffer();"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * マクロコマンド：文字入力
 *
 * スマートインデント(プラグイン)を発動する
 */
TEST_F(MacroMgrTest, Command_WCHAR009)
{
	std::error_code ec;

	// プラグイン設定フォルダー
	const auto pluginPath = GetIniFileName().remove_filename().append(L"plugins");

	// プラグイン名
	std::wstring_view pluginName = L"test-plugin";

	std::filesystem::create_directories(pluginPath / pluginName, ec);

	{
		std::ofstream fos(pluginPath / pluginName / L"plugin.def");
		fos << "[Plugin]" << std::endl;
		fos << "Id=TestWshPlugin" << std::endl;
		fos << "Name=Test WSH Plugin" << std::endl;
		fos << "Type=wsh" << std::endl;
		fos << "[Plug]" << std::endl;
		fos << "SmartIndent=noop.js" << std::endl;
		fos << "SmartIndent.Label=No-op smart indent" << std::endl;
	}

	{
		std::ofstream fos(pluginPath / pluginName / L"noop.js");
		fos << std::endl;
	}

	auto& sPlugin = GetDllShareData().m_Common.m_sPlugin;
	sPlugin.m_bEnablePlugin = true;

	auto& pluginRec = sPlugin.m_PluginTable[0];
	pluginRec.m_nCmdNum = 1;
	pluginRec.m_szId = L"TestWshPlugin";
	pluginRec.m_szName = L"test-plugin";

	// ジャック初期化
	CJackManager::getInstance();

	// プラグイン読み込み
	CPluginManager::getInstance()->LoadAllPlugin();

	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	auto& typeConfig = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	auto& view = pcEditWnd->GetActiveView();

	const auto eSmartIndent_Old = typeConfig.m_eSmartIndent;

	typeConfig.m_eSmartIndent = CPlug::GetSmartIndentType(CPlug::GetPluginFunctionCode(0, 0));

	EXPECT_TRUE(mgr->LoadKeyMacroStr(unusedArg1, L"Char(75)"));
	EXPECT_TRUE(mgr->ExecKeyMacro(&view, 0));

	typeConfig.m_eSmartIndent = eSmartIndent_Old;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);

	std::filesystem::remove_all(pluginPath, ec);
}

/*!
 * CPPAマクロマネージャーのテスト
 */
TEST_F(MacroMgrTest, CPPAMacroMgr001)
{
	EXPECT_THAT(CPPAMacroMgr::Creator(L"mac"), IsNull());

	// スタブDLLを読み込む
	CPPAMacroMgr::m_cPPA.InitDll(L"ppa_stub.dll");

	CPPAMacroMgr::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"ppa"));

	const HINSTANCE unusedArg1 = nullptr;

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"macro str;"), IsTrue());

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	const auto path = GetTempFilePathWithExt(L"tes", L"ppa");
	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsFalse());

	std::wofstream fs(path);
	fs << L"macro str1;" << std::endl;
	fs << L"macro str2;" << std::endl;
	fs << L"macro str3;" << std::endl;
	fs.close();

	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsTrue());

	std::error_code ec;

	std::filesystem::remove(path, ec);

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CPPAMacroMgr::Creator);
}

/*!
 * Pythonマクロマネージャーのテスト
 */
TEST_F(MacroMgrTest, CPythonMacroManager001)
{
	EXPECT_THAT(CPythonMacroManager::Creator(L"mac"), IsNull());

	CPythonMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"py"));

	// DLLパスをバックアップする
	const auto pathOld = GetDllShareData().m_Common.m_sMacro.m_szPythonDirectory;

	std::wcout << L"dll path is '" << pathOld.c_str() << L"'" << std::endl;

	// 不正なDLLのパスを作る
	const auto badDllPath = GetExeFileName().replace_filename(L"python3.dll");

	// 不正なDLLなDLLを作る
	std::wofstream fs(badDllPath);
	fs << L"dummy dll file" << std::endl;
	fs.close();

	// DLLパスに不正なDLLのパスを入れる
	GetDllShareData().m_Common.m_sMacro.m_szPythonDirectory = badDllPath.parent_path();

	const HINSTANCE unusedArg1 = nullptr;

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L""), IsTrue());

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	std::error_code ec;

	std::filesystem::remove(badDllPath, ec);

	// DLLを解放する
	CPythonMacroManager::s_hModule = nullptr;

	// python3.dllの名前は環境別で固定
	constexpr auto& dllName =
#ifdef __MINGW32__
		L"libpython3.dll"
#else
		L"python3.dll"
#endif
	;

	// PATH環境変数からDLLを探す
	const auto python3Path = find_dll_in_the_path(dllName);
	GetDllShareData().m_Common.m_sMacro.m_szPythonDirectory = python3Path;

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L""), IsTrue());

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	const auto path = GetTempFilePathWithExt(L"tes", L"py");
	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsFalse());

	fs = std::wofstream(path);
	fs << L"import SakuraEditor" << std::endl;
	fs << L"# comment." << std::endl;
	fs << L"SakuraEditor.ExpandParameter('$i')" << std::endl;
	fs << L"SakuraEditor.ChgmodINS()" << std::endl;
	fs.close();

	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsTrue());

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	std::filesystem::remove(path, ec);

	// DLLパスを元に戻す
	GetDllShareData().m_Common.m_sMacro.m_szPythonDirectory = pathOld;

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CPythonMacroManager::Creator);
}

/*!
 * WSHマクロマネージャーのテスト
 */
TEST_F(MacroMgrTest, CWSHMacroManager001)
{
	EXPECT_THAT(CWSHMacroManager::Creator(L"mac"), IsNull());

	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L""), IsTrue());

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	const auto path = GetTempFilePathWithExt(L"tes", L"js");
	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsFalse());

	std::wofstream fs(path);
	fs << L"" << std::endl;
	fs << L"// comment." << std::endl;
	fs << L"ChgmodINS(8);" << std::endl;
	fs.close();

	EXPECT_THAT(mgr->LoadKeyMacro(unusedArg1, path.c_str()), IsTrue());

	std::error_code ec;

	std::filesystem::remove(path, ec);

	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsTrue());

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * BOMなしUTF-8で保存されたマクロファイルの読み込み
 *
 * BOMのないファイルはShift_JISとして読み込まれる。
 * UTF-8の日本語の行末バイトがShift_JISの先頭バイトになると不完全なシーケンスとなり、
 * CTextInputStream::ReadLineW は CError_TextEncoding を投げる。
 * CSMacroMgr::Load はこれを捕まえて文字コード変換エラーを返す。
 */
TEST_F(MacroMgrTest, CWSHMacroManagerUtf8NoBom001)
{
	CWSHMacroManager::declare();

	const HINSTANCE unusedArg1 = nullptr;
	const auto path = GetTempFilePathWithExt(L"tes", L"js");

	// "// 日本語コメント" + "Editor.InsText("ASCII");"
	// 行末の「ト」(E3 83 88) の 0x88 がShift_JISの先頭バイトとして孤立する
	constexpr auto macroBody =
		"// \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x82\xB3\xE3\x83\xA1\xE3\x83\xB3\xE3\x83\x88\r\n"
		"Editor.InsText(\"ASCII\");\r\n";

	// BOMなしUTF-8で書き込む
	{
		std::ofstream fs(path, std::ios::binary);
		fs << macroBody;
	}

	// エンジン単体では例外が上がる
	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));
	EXPECT_THROW(mgr->LoadKeyMacro(unusedArg1, path.c_str()), CError_TextEncoding);
	mgr = nullptr;

	// CSMacroMgr::Load は例外を止めて文字コード変換エラーを返す
	EXPECT_THAT(pcSMacroMgr->Load(TEMP_KEYMACRO, unusedArg1, path.c_str(), nullptr), Eq(EMacroResult::EncodingError));

	// 読み込みに失敗したマクロオブジェクトは残らない
	EXPECT_THAT(pcSMacroMgr->SetTempMacro(nullptr), IsNull());

	// BOM付きUTF-8で書き込むと読み込める
	{
		std::ofstream fs(path, std::ios::binary);
		fs << "\xEF\xBB\xBF" << macroBody;
	}

	EXPECT_THAT(pcSMacroMgr->Load(TEMP_KEYMACRO, unusedArg1, path.c_str(), nullptr), Eq(EMacroResult::Success));

	pcSMacroMgr->Clear(TEMP_KEYMACRO);

	std::error_code ec;
	std::filesystem::remove(path, ec);

	// 文字コード以外の理由(ファイルがない)で失敗したときは文字コードエラー扱いにならない
	EXPECT_THAT(pcSMacroMgr->Load(TEMP_KEYMACRO, unusedArg1, path.c_str(), nullptr), Eq(EMacroResult::Failure));

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

/*!
 * @brief マクロ引数テストのためのパラメータ型
 *
 * @param inner マクロ引数の内部表現
 * @param outer マクロ引数の外部表現（実際には '' で囲まれるが、省略して登録する）
 */
using  CMacroParamTestParam = std::tuple<std::wstring, std::wstring>;

//! マクロ引数テストのためのフィクスチャクラス
class CMacroParamTest : public ::testing::TestWithParam<CMacroParamTestParam> {};

/*!
 * @brief マクロ引数テスト：文字列パラメータの書き出し
 *
 * エスケープが必要な文字はエスケープし、シングルクォートで囲む
 */
TEST_P(CMacroParamTest, write001)
{
	const auto& inner = std::get<0>(GetParam());
	const auto& outer = std::get<1>(GetParam());

	const auto data = std::format(L"'{}'", outer);

	CMacroParam p{ inner };
	ASSERT_THAT(p.str(), StrEq(data));
}

/*!
 * @brief マクロ引数テスト：文字列パラメータの読み取り
 *
 * シングルクォートの囲みを外し、エスケープされた文字の復元を行う
 */
TEST_P(CMacroParamTest, read001)
{
	const auto& inner = std::get<0>(GetParam());
	const auto& outer = std::get<1>(GetParam());

	const auto data = std::format(L"'{}'", outer);

	size_t consumed = 0;
	ASSERT_THAT(CMacroParam::ParseStringParam(data, consumed), StrEq(inner));
}

/*!
 * @brief パラメータテストをインスタンス化する
 */
INSTANTIATE_TEST_SUITE_P(CMacroParamCases
	, CMacroParamTest
	, ::testing::Values(
		CMacroParamTestParam{ L"foo bar",	LR"(foo bar)" },
		CMacroParamTestParam{ L"\\d+",		LR"(\\d+)" },
		CMacroParamTestParam{ L"C:\\src",	LR"(C:\\src)" },
		CMacroParamTestParam{ L"C:\\",		LR"(C:\\)" },
		CMacroParamTestParam{ L"it's",		LR"(it\'s)" },
		CMacroParamTestParam{ L"\n",		LR"(\n)" },
		CMacroParamTestParam{ L"\u2028",	LR"(\u2028)" },
		CMacroParamTestParam{ L"\x1b",		LR"(\u001b)" }
	)
);

/*!
 * マクロの処理結果とメッセージ表示を検証する共通フィクスチャ。
 * 各テストで変更する設定と実行中のマクロ番号を退避・復元する。
 */
struct MacroResultTest : public MacroMgrTest {
	// スイート初期化後、各テストのSetUpが変更する前の状態を退避する。
	decltype(GetDllShareData().m_Common.m_sMacro) savedMacroSettings = GetDllShareData().m_Common.m_sMacro;
	BOOL savedRecording = GetDllShareData().m_sFlags.m_bRecordingKeyMacro;
	HWND savedRecordingWindow = GetDllShareData().m_sFlags.m_hwndRecordingKeyMacro;
	int savedCurrentIdx = pcSMacroMgr->GetCurrentIdx();
	std::filesystem::path path;
	MockUser32* user32 = nullptr;

	void SetUp() override
	{
		pcSMacroMgr->ClearAll();
		pcSMacroMgr->SetCurrentIdx(INVALID_MACRO_IDX);
		CKeyMacroMgr::declare();
		GetDllShareData().m_sFlags.m_bRecordingKeyMacro = FALSE;
		GetDllShareData().m_sFlags.m_hwndRecordingKeyMacro = nullptr;
		GetDllShareData().m_Common.m_sMacro.m_MacroTable[0] = {};
		path = GetTempFilePathWithExt(L"tes", L"mac");
		User32::setInstance<MockUser32>();
		user32 = static_cast<MockUser32*>(User32::getInstance());
		// 個別テストで期待を追加したもの以外のメッセージ表示を検出する。
		EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).Times(0);
	}

	void TearDown() override
	{
		pcSMacroMgr->ClearAll();
		pcSMacroMgr->SetCurrentIdx(savedCurrentIdx);
		GetDllShareData().m_Common.m_sMacro = savedMacroSettings;
		GetDllShareData().m_sFlags.m_bRecordingKeyMacro = savedRecording;
		GetDllShareData().m_sFlags.m_hwndRecordingKeyMacro = savedRecordingWindow;
		User32::resetInstance();
		CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);
		std::error_code ec;
		std::filesystem::remove(path, ec);
		EXPECT_FALSE(ec) << ec.message();
	}

	bool WriteMacro(bool encodingError)
	{
		std::ofstream fs(path, std::ios::binary);
		// コメント末尾の孤立したCP932第1バイト(\x88)と改行の組み合わせで文字コード変換エラーになる。
		fs << (encodingError ? "// \x88\r\n" : "// ASCII comment\r\n");
		fs.close();
		return bool(fs);
	}

	void RegisterMacro(const std::filesystem::path& macroPath)
	{
		auto& entry = GetDllShareData().m_Common.m_sMacro.m_MacroTable[0];
		wcscpy_s(entry.m_szFile, macroPath.c_str());
		entry.m_bReloadWhenExecute = true;
	}
};

/*!
 * Grep・GrepReplace は、新しいウィンドウを開けなかったら(ウィンドウ数の上限)、マクロを止める(#2889)
 */
TEST_F(MacroResultTest, GrepStopsWhenNewWindowFails)
{
	auto& nodes = GetDllShareData().m_sNodes;
	const auto savedCount = nodes.m_nEditArrNum;

	// 上限のメッセージが Grep・GrepReplace で 1 回ずつ出る
	EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).Times(2).WillRepeatedly(Return(IDOK));

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));
	ASSERT_THAT(mgr, NotNull());

	const std::wstring grepMacro = L"S_Grep('a', '*.txt', 'C:', 0)";
	const std::wstring replaceMacro = L"S_GrepReplace('a', 'b', '*.txt', 'C:', 0)";

	nodes.m_nEditArrNum = MAX_EDITWINDOWS;
	EXPECT_THAT(mgr->LoadKeyMacroStr(nullptr, grepMacro.c_str()), IsTrue());
	const bool grepResult = mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0);
	EXPECT_THAT(mgr->LoadKeyMacroStr(nullptr, replaceMacro.c_str()), IsTrue());
	const bool replaceResult = mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0);
	nodes.m_nEditArrNum = savedCount;

	EXPECT_THAT(grepResult, IsFalse());
	EXPECT_THAT(replaceResult, IsFalse());
}

/*!
 * 未読み込み・範囲外・未登録のマクロは通常の失敗として返る。
 */
TEST_F(MacroResultTest, ExecUnavailable)
{
	auto* view = &pcEditWnd->GetActiveView();
	for (const int idx : { STAND_KEYMACRO, TEMP_KEYMACRO, INVALID_MACRO_IDX, int(MAX_CUSTMACRO), 0 }) {
		SCOPED_TRACE(idx);
		EXPECT_THAT(pcSMacroMgr->Exec(idx, nullptr, view, 0), Eq(EMacroResult::Failure));
	}
}

/*!
 * 標準・一時・登録マクロの正常実行では成功を返し、現在のマクロ番号を復元する。
 */
TEST_F(MacroResultTest, ExecSuccess)
{
	ASSERT_TRUE(WriteMacro(false));
	RegisterMacro(path);
	auto* view = &pcEditWnd->GetActiveView();
	const auto previousIdx = pcSMacroMgr->GetCurrentIdx();
	for (const int idx : { STAND_KEYMACRO, TEMP_KEYMACRO, 0 }) {
		SCOPED_TRACE(idx);
		if (idx != 0) {
			ASSERT_THAT(pcSMacroMgr->Load(idx, nullptr, path.c_str(), nullptr), Eq(EMacroResult::Success));
		}
		EXPECT_THAT(pcSMacroMgr->Exec(idx, nullptr, view, 0), Eq(EMacroResult::Success));
		EXPECT_THAT(pcSMacroMgr->GetCurrentIdx(), Eq(previousIdx));
	}
}

/*!
 * 登録マクロの読み込み失敗理由がExecまで伝わり、失敗後も正常に読み直せる。
 */
TEST_F(MacroResultTest, ExecLoadFailureAndRecovery)
{
	auto* view = &pcEditWnd->GetActiveView();
	const auto missingPath = std::filesystem::path(path.wstring() + L".missing.mac");
	ASSERT_FALSE(std::filesystem::exists(missingPath));
	RegisterMacro(missingPath);
	EXPECT_THAT(pcSMacroMgr->Exec(0, nullptr, view, 0), Eq(EMacroResult::Failure));

	ASSERT_TRUE(WriteMacro(true));
	RegisterMacro(path);
	EXPECT_THAT(pcSMacroMgr->Exec(0, nullptr, view, 0), Eq(EMacroResult::EncodingError));
	// 読み込み失敗時にマクロが実行中扱いにならないことを確認する。
	EXPECT_THAT(pcSMacroMgr->GetCurrentIdx(), Eq(INVALID_MACRO_IDX));

	ASSERT_TRUE(WriteMacro(false));
	EXPECT_THAT(pcSMacroMgr->Exec(0, nullptr, view, 0), Eq(EMacroResult::Success));
}

/*!
 * 対応するエンジンがない形式では通常の失敗となり、一時マクロは残らない。
 */
TEST_F(MacroResultTest, LoadUnsupportedType)
{
	EXPECT_THAT(pcSMacroMgr->Load(TEMP_KEYMACRO, nullptr, L"", L"sakura-test-unsupported"), Eq(EMacroResult::Failure));
	EXPECT_THAT(pcSMacroMgr->SetTempMacro(nullptr), IsNull());
}

/*!
 * 検証対象のマクロ実行入口。
 * 末尾のValuesの指定順に、テスト結果の/0・/1・/2が次の入口に対応する。
 * /0: Registered - 登録マクロ（HandleCommandのF_USERMACRO_0）
 * /1: Key - キーマクロ（Command_EXECKEYMACRO）
 * /2: External - 名前を指定して実行（Command_EXECEXTMACRO）
 */
enum class MacroEntry { Registered, Key, External };

/*!
 * 3つの実行入口に同じ入力条件を与え、メッセージの出し分けと表示回数を検証する。
 */
struct MacroCommandResultTest : public MacroResultTest, public ::testing::WithParamInterface<MacroEntry> {
	void Execute(const std::filesystem::path& macroPath)
	{
		auto& commander = pcEditWnd->GetActiveView().GetCommander();
		switch (GetParam()) {
		case MacroEntry::Registered:
			RegisterMacro(macroPath);
			commander.HandleCommand(F_USERMACRO_0, false, 0, 0, 0, 0);
			break;
		case MacroEntry::Key:
			wcscpy_s(GetDllShareData().m_Common.m_sMacro.m_szKeyMacroFileName, macroPath.c_str());
			commander.Command_EXECKEYMACRO();
			break;
		case MacroEntry::External:
			commander.Command_EXECEXTMACRO(macroPath.c_str(), nullptr);
			break;
		}
	}
};

/*!
 * どの入口でも文字コードエラーの文言と対象パスを1回だけ表示する。
 */
TEST_P(MacroCommandResultTest, EncodingErrorMessage)
{
	ASSERT_TRUE(WriteMacro(true));
	WCHAR expected[2048];
	ASSERT_GT(swprintf_s(expected, LS(STR_ERR_MACRO_ENCODING), path.c_str()), 0);
	EXPECT_CALL(*user32, MessageBoxExW(_, StrEq(expected), _, Eq(UINT(MB_OK | MB_ICONSTOP)), _))
		.WillOnce(Return(IDOK));
	Execute(path);
}

/*!
 * ファイルがない場合は各入口の従来のメッセージを1回だけ表示する。
 */
TEST_P(MacroCommandResultTest, MissingFileMessage)
{
	const auto missingPath = std::filesystem::path(path.wstring() + L".missing.mac");
	ASSERT_FALSE(std::filesystem::exists(missingPath));
	WCHAR expected[2048];
	UINT style = MB_OK | MB_ICONSTOP;
	if (GetParam() == MacroEntry::Registered) {
		ASSERT_GT(swprintf_s(expected, LS(STR_ERR_MACRO1), 0, missingPath.c_str()), 0);
		style = MB_OK | MB_ICONINFORMATION;
	}
	else {
		const auto resource = GetParam() == MacroEntry::Key ? STR_ERR_CEDITVIEW_CMD28 : STR_ERR_MACROERR1;
		ASSERT_GT(swprintf_s(expected, LS(resource), missingPath.c_str()), 0);
	}
	EXPECT_CALL(*user32, MessageBoxExW(_, StrEq(expected), _, Eq(style), _)).WillOnce(Return(IDOK));
	Execute(missingPath);
}

/*!
 * コメントだけの正常なマクロは、どの入口でもメッセージを表示せずに実行できる。
 */
TEST_P(MacroCommandResultTest, SuccessWithoutMessage)
{
	ASSERT_TRUE(WriteMacro(false));
	Execute(path);
	EXPECT_THAT(pcSMacroMgr->GetCurrentIdx(), Eq(INVALID_MACRO_IDX));
}

INSTANTIATE_TEST_SUITE_P(MacroEntries, MacroCommandResultTest,
	::testing::Values(MacroEntry::Registered, MacroEntry::Key, MacroEntry::External));

/*!
 * 引数が足りないのテスト
 */
TEST_F(MacroMgrTest, MissingArgs001)
{
	CWSHMacroManager::declare();

	auto mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	const HINSTANCE unusedArg1 = nullptr;

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"ExpandParameter()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineStr()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineCount()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeTabWidth()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeWrapColm()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"IsCurTypeExt()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"IsSameTypeExt()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"InputBox()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"MessageBox()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"ErrorMsg()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"WarnMsg()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"InfoMsg()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"OkCancelBox()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"YesNoBox()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"CompareVersion()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"Sleep()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"LayoutToLogicLineNum()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"LineColumnToIndex()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"LogicToLayoutLineNum()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"LineIndexToColumn()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetCookie()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetCookieDefault()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"SetCookie()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"DeleteCookie()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetCookieNames()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"SetDrawSwitch()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetStrWidth()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetStrLayoutLength()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"IsIncludeClipboardFormat()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetClipboardByFormat()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"SetClipboardByFormat()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"GetLineAttribute()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"CreateMenu()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	EXPECT_THAT(mgr->LoadKeyMacroStr(unusedArg1, L"ChangeInsertSpace()"), IsTrue());
	EXPECT_THAT(mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0), IsFalse());

	mgr = nullptr;

	CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
}

TEST(CSMacroMgr, GetFuncInfoByID001)
{
	EXPECT_THAT(CSMacroMgr::GetFuncInfoByID(F_FILENEW), NotNull());
}

TEST(CSMacroMgr, GetFuncInfoByID101)
{
	EXPECT_THAT(CSMacroMgr::GetFuncInfoByID(F_INVALID), IsNull());
}

TEST(CSMacroMgr, GetFuncInfoByID102)
{
	EXPECT_THAT(CSMacroMgr::GetFuncInfoByID(F_0), IsNull());
}

TEST(CSMacroMgr, GetFuncInfoByName001)
{
	EXPECT_THAT(CSMacroMgr::GetFuncInfoByName(nullptr, L"S_FileNew", nullptr), F_FILENEW);
}

TEST(CSMacroMgr, GetFuncInfoByName002)
{
	EXPECT_THAT(CSMacroMgr::GetFuncInfoByName(nullptr, L"ChangeInsertSpace", nullptr), F_CHGINSSPACE);
}

TEST(CSMacroMgr, GetFuncInfoByName101)
{
	EXPECT_THAT(CSMacroMgr::GetFuncInfoByName(nullptr, nullptr, nullptr), F_INVALID);
}

//! Grep マクロの引数から GrepInfo を作る: フラグが無ければ既定値(該当部分・ノーマル)
TEST(CMacro, MakeGrepInfoDefault)
{
	const GrepInfo gi = CMacro::MakeGrepInfo(L"key", nullptr, L"*.txt", LR"(C:\work)", 0x00, CODE_SJIS);
	EXPECT_THAT(gi.cmGrepKey.GetStringPtr(), StrEq(L"key"));
	EXPECT_THAT(gi.cmGrepFile.GetStringPtr(), StrEq(L"*.txt"));
	EXPECT_THAT(gi.cmGrepFolder.GetStringPtr(), StrEq(LR"(C:\work)"));
	EXPECT_THAT(gi.nGrepCharSet, Eq(CODE_SJIS));
	EXPECT_THAT(gi.bGrepReplace, IsFalse());
	EXPECT_THAT(gi.bGrepSubFolder, IsFalse());
	EXPECT_THAT(gi.nGrepOutputLineType, Eq(0));
	EXPECT_THAT(gi.nGrepOutputStyle, Eq(1));
	EXPECT_THAT(gi.bGrepCurFolder, IsFalse());
	EXPECT_THAT(gi.bGrepHeader, IsTrue());
}

//! 検索・出力のフラグがそれぞれの項目になる
TEST(CMacro, MakeGrepInfoSearchFlags)
{
	const LPARAM all = 0x01 | 0x04 | 0x08 | 0x20 | 0x10000 | 0x20000 | 0x40000 | 0x80000;
	const GrepInfo gi = CMacro::MakeGrepInfo(L"key", nullptr, L"*", LR"(C:\work)", all, CODE_UTF8);
	EXPECT_THAT(gi.bGrepSubFolder, IsTrue());
	EXPECT_THAT(gi.sGrepSearchOption.bLoHiCase, IsTrue());
	EXPECT_THAT(gi.sGrepSearchOption.bRegularExp, IsTrue());
	EXPECT_THAT(gi.nGrepOutputLineType, Eq(1));
	EXPECT_THAT(gi.sGrepSearchOption.bWordOnly, IsTrue());
	EXPECT_THAT(gi.bGrepOutputFileOnly, IsTrue());
	EXPECT_THAT(gi.bGrepOutputBaseFolder, IsTrue());
	EXPECT_THAT(gi.bGrepSeparateFolder, IsTrue());
	EXPECT_THAT(gi.nGrepCharSet, Eq(CODE_UTF8));
}

//! 結果出力: 0x400000 は否ヒット行、0x400020(両方)はどちらでもない(該当部分)
TEST(CMacro, MakeGrepInfoOutputLine)
{
	EXPECT_THAT(CMacro::MakeGrepInfo(L"k", nullptr, L"*", L"C:", 0x400000, CODE_SJIS).nGrepOutputLineType, Eq(2));
	EXPECT_THAT(CMacro::MakeGrepInfo(L"k", nullptr, L"*", L"C:", 0x400020, CODE_SJIS).nGrepOutputLineType, Eq(0));
}

//! 結果出力形式: 0x40 はファイル毎、0x80 は結果のみ、0xC0(両方)はノーマル
TEST(CMacro, MakeGrepInfoOutputStyle)
{
	EXPECT_THAT(CMacro::MakeGrepInfo(L"k", nullptr, L"*", L"C:", 0x40, CODE_SJIS).nGrepOutputStyle, Eq(2));
	EXPECT_THAT(CMacro::MakeGrepInfo(L"k", nullptr, L"*", L"C:", 0x80, CODE_SJIS).nGrepOutputStyle, Eq(3));
	EXPECT_THAT(CMacro::MakeGrepInfo(L"k", nullptr, L"*", L"C:", 0xC0, CODE_SJIS).nGrepOutputStyle, Eq(1));
}

//! 置換: 置換後の文字列があるときだけ Grep置換になり、C・O のフラグが効く
TEST(CMacro, MakeGrepInfoReplace)
{
	const LPARAM flags = 0x100000 | 0x200000;
	const GrepInfo replace = CMacro::MakeGrepInfo(L"key", L"rep", L"*", L"C:", flags, CODE_SJIS);
	EXPECT_THAT(replace.bGrepReplace, IsTrue());
	EXPECT_THAT(replace.cmGrepRep.GetStringPtr(), StrEq(L"rep"));
	EXPECT_THAT(replace.bGrepPaste, IsTrue());
	EXPECT_THAT(replace.bGrepBackup, IsTrue());

	const GrepInfo search = CMacro::MakeGrepInfo(L"key", nullptr, L"*", L"C:", flags, CODE_SJIS);
	EXPECT_THAT(search.bGrepReplace, IsFalse());
	EXPECT_THAT(search.bGrepPaste, IsFalse());
	EXPECT_THAT(search.bGrepBackup, IsFalse());
}

//! 除外ファイルの正規表現(0x800000)は bGrepExceptFileRegexp になり、コマンドラインの -GOPT に E が付く
TEST(CMacro, MakeGrepInfoExceptFileRegexp)
{
	const GrepInfo on = CMacro::MakeGrepInfo(L"key", nullptr, L"*", L"C:", 0x800000, CODE_SJIS);
	EXPECT_THAT(on.bGrepExceptFileRegexp, IsTrue());
	EXPECT_THAT(on.MakeCommandLineOptions(), StrEq(L"1E"));

	const GrepInfo off = CMacro::MakeGrepInfo(L"key", nullptr, L"*", L"C:", 0x00, CODE_SJIS);
	EXPECT_THAT(off.bGrepExceptFileRegexp, IsFalse());
}

//! GrepInfo から作ったフラグを MakeGrepInfo() に渡すと、元の項目に戻る
TEST(CMacro, MakeGrepFlagRoundTrip)
{
	GrepInfo gi;
	gi.bGrepSubFolder = true;
	gi.sGrepSearchOption.bLoHiCase = true;
	gi.sGrepSearchOption.bRegularExp = true;
	gi.sGrepSearchOption.bWordOnly = true;
	gi.nGrepCharSet = CODE_UTF8;
	gi.nGrepOutputLineType = 2;
	gi.nGrepOutputStyle = 3;
	gi.bGrepOutputFileOnly = true;
	gi.bGrepOutputBaseFolder = true;
	gi.bGrepSeparateFolder = true;
	gi.bGrepExceptFileRegexp = true;
	gi.bGrepReplace = true;
	gi.bGrepPaste = true;
	gi.bGrepBackup = true;

	const GrepInfo back = CMacro::MakeGrepInfo(L"key", L"rep", L"*", L"C:", CMacro::MakeGrepFlag(gi), gi.nGrepCharSet);
	EXPECT_THAT(back.bGrepSubFolder, IsTrue());
	EXPECT_THAT(back.sGrepSearchOption.bLoHiCase, IsTrue());
	EXPECT_THAT(back.sGrepSearchOption.bRegularExp, IsTrue());
	EXPECT_THAT(back.sGrepSearchOption.bWordOnly, IsTrue());
	EXPECT_THAT(back.nGrepOutputLineType, Eq(2));
	EXPECT_THAT(back.nGrepOutputStyle, Eq(3));
	EXPECT_THAT(back.bGrepOutputFileOnly, IsTrue());
	EXPECT_THAT(back.bGrepOutputBaseFolder, IsTrue());
	EXPECT_THAT(back.bGrepSeparateFolder, IsTrue());
	EXPECT_THAT(back.bGrepExceptFileRegexp, IsTrue());
	EXPECT_THAT(back.bGrepPaste, IsTrue());
	EXPECT_THAT(back.bGrepBackup, IsTrue());
}

//! フラグの値: 既定値は 0、自動判別は 0x10 と文字コード 99 * 0x100、置換でなければ貼り付け・バックアップを入れない
TEST(CMacro, MakeGrepFlagValues)
{
	const GrepInfo defaults;
	EXPECT_THAT(CMacro::MakeGrepFlag(defaults), Eq(0x00));

	GrepInfo autodetect;
	autodetect.nGrepCharSet = CODE_AUTODETECT;
	EXPECT_THAT(CMacro::MakeGrepFlag(autodetect), Eq(0x10 | (CODE_AUTODETECT << 8)));

	GrepInfo search;
	search.bGrepPaste = true;
	search.bGrepBackup = true;
	EXPECT_THAT(CMacro::MakeGrepFlag(search), Eq(0x00));
}

namespace {

/*!
 * Grep を 1 件記録したキーマクロを保存し、Grep の行(関数名から ; まで)を返す
 */
std::string RecordGrepLine(CEditView& view)
{
	CKeyMacroMgr mgr;
	const LPARAM lParams[4] = {};
	mgr.Append(F_GREP, lParams, &view);
	const auto path = GetTempFilePathWithExt(L"tes", L"mac");
	EXPECT_THAT(mgr.SaveKeyMacro(nullptr, path.c_str()), IsTrue());
	std::ifstream fs(path, std::ios::binary);
	const std::string text((std::istreambuf_iterator<char>(fs)), std::istreambuf_iterator<char>());
	fs.close();
	std::error_code ec;
	std::filesystem::remove(path, ec);
	std::smatch m;
	const std::regex re(R"(Grep\(.*\);)");
	if (!std::regex_search(text, m, re)) {
		ADD_FAILURE() << "Grep not found: " << text;
		return {};
	}
	return m[0].str();
}

} // namespace

//! Grep の記録: ダイアログの「除外ファイルを正規表現で指定する」が、第 4 引数のフラグ 0x800000 になる
TEST_F(MacroMgrTest, RecordGrepExceptFileRegexp)
{
	auto& dlg = pcEditWnd->m_cDlgGrep;

	// 記録したキーマクロの Grep の第 4 引数(フラグ)を取り出す
	const auto recordFlag = [this, &dlg](bool exceptFileRegexp) {
		dlg.m_bGrepExceptFileRegexp = exceptFileRegexp;
		const std::string line = RecordGrepLine(pcEditWnd->GetActiveView());
		std::smatch m;
		const std::regex re(R"(, (\d+), -?\d+\);$)");
		if (!std::regex_search(line, m, re)) {
			ADD_FAILURE() << "flag not found: " << line;
			return LPARAM(0);
		}
		return LPARAM(std::stoll(m[1].str()));
	};
	const LPARAM flagOn = recordFlag(true);
	const LPARAM flagOff = recordFlag(false);

	EXPECT_THAT(flagOn & 0x800000, Ne(0));
	EXPECT_THAT(flagOff & 0x800000, Eq(0));
}

//! Grep の記録: 共有設定ではなく、実行する Grep と同じダイアログの条件から作り、除外を対象ファイルに詰めて記録する
TEST_F(MacroMgrTest, RecordGrepFromDialog)
{
	// 共有設定はダイアログと違う値にして、記録に使われないことを確かめる
	auto& search = GetDllShareData().m_Common.m_sSearch;
	const auto savedSubFolder = search.m_bGrepSubFolder;
	const auto savedCharSet = search.m_nGrepCharSet;
	search.m_bGrepSubFolder = FALSE;
	search.m_nGrepCharSet = CODE_SJIS;

	auto& dlg = pcEditWnd->m_cDlgGrep;
	dlg.m_strText = L"key";
	dlg.m_szFile = L"*.txt";
	dlg.m_szFolder = LR"(C:\work)";
	dlg.m_szExcludeFile = L"*.exe";
	dlg.m_szExcludeFolder = L".git";
	dlg.m_bSubFolder = TRUE;
	dlg.m_sSearchOption = {};
	dlg.m_nGrepCharSet = CODE_AUTODETECT;
	dlg.m_nGrepOutputLineType = 1;
	dlg.m_nGrepOutputStyle = 1;
	dlg.m_bGrepOutputFileOnly = false;
	dlg.m_bGrepOutputBaseFolder = false;
	dlg.m_bGrepSeparateFolder = false;
	dlg.m_bGrepExceptFileRegexp = false;

	const std::string line = RecordGrepLine(pcEditWnd->GetActiveView());

	search.m_bGrepSubFolder = savedSubFolder;	// 後続のテストのために戻す
	search.m_nGrepCharSet = savedCharSet;

	// 25393(0x6331) = サブフォルダー 0x01 | 自動判別 0x10 | 結果の出力 0x20 | 文字コード 99 * 0x100
	EXPECT_THAT(line, StrEq(R"(Grep('key', '*.txt;#.git;!*.exe', 'C:\\work', 25393, 99);)"));
}

/*!
 * @brief キーマクロに記録可能な機能をチェックする
 */
TEST(CMacro, RecordableFunctions)
{
	const auto isRecordableFunc = [](int nFuncID) {
		return CSMacroMgr::CanFuncIsKeyMacro(nFuncID);
	};

	for (const auto eFunc : g_RecordableFunctions) {
		EXPECT_TRUE(isRecordableFunc(eFunc)) << L"unexpected unrecordable: " << eFunc;
	}
}

} // namespace macro

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)
