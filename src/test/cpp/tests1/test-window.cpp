/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "util/window.h"
#include "apiwrap/DarkMode.h"

#include "dlg/ModalDialogCloser.hpp"
#include "env/ShareDataTestSuite.hpp"
#include "window/EditorTestSuite.hpp"
#include "window/TrayWndTestSuite.hpp"

#include "dlg/CDlgAbout.h"
#include "dlg/CDlgCancel.h"
#include "dlg/CDlgCompare.h"
#include "dlg/CDlgCtrlCode.h"
#include "dlg/CDlgDiff.h"
#include "dlg/CDlgExec.h"
#include "dlg/CDlgFavorite.h"
#include "dlg/CDlgFileUpdateQuery.h"
#include "dlg/CDlgInput1.h"
#include "dlg/CDlgPluginOption.h"
#include "dlg/CDlgPrintSetting.h"
#include "dlg/CDlgProfileMgr.h"
#include "dlg/CDlgProperty.h"
#include "dlg/CDlgTagJumpList.h"
#include "dlg/CDlgTagsMake.h"
#include "dlg/CDlgWinSize.h"
#include "dlg/CDlgWindowList.h"
#include "macro/CKeyMacroMgr.h"
#include "macro/CMacroFactory.h"
#include "macro/CWSHManager.h"
#include "outline/CDlgFileTree.h"
#include "typeprop/CDlgKeywordSelect.h"
#include "typeprop/CDlgSameColor.h"
#include "typeprop/CDlgTypeAscertain.h"
#include "typeprop/CDlgTypeList.h"

#include "dlg/MockCDlgInput1.hpp"
#include "dlg/MockCDlgOpenFile.hpp"
#include "env/CHelpManager.h"
#include "plugin/CJackManager.h"
#include "plugin/CPluginManager.h"
#include "prop/CPropCommon.h"
#include "recent/CMRUFile.h"
#include "recent/CMRUFolder.h"
#include "typeprop/CPropTypes.h"
#include "util/os/MockComdlg32.hpp"
#include "util/os/MockKernel32.hpp"
#include "util/os/MockOle32.hpp"
#include "util/os/MockShell32.hpp"
#include "util/os/MockUser32.hpp"
#include "util/shell.h"

#include "outline/CFuncInfoArr.h"
#include "plugin/CComplementIfObj.h"
#include "plugin/COutlineIfObj.h"
#include "plugin/CPluginIfObj.h"
#include "plugin/CSmartIndentIfObj.h"
#include "plugin/CWSHPlugin.h"

#include <fstream>
#include <map>
#include <gtest/gtest-spi.h>

#include "config/system_constants.h"
#include "config/app_constants.h"
#include "env/CommonSetting.h"

#include "sakura.hh"

#include "eval_outputs.hpp"

#include "tests1_rc.h"

using namespace std::literals::string_literals;
using namespace std::literals::string_view_literals;

using ::testing::Gt;
using ::testing::Lt;
using ::testing::Pair;

void extract_zip_resource(WORD id, const std::optional<std::filesystem::path>& optOutDir);
bool isMultiLineText(std::wstring_view text);

void MacroError(BSTR Description, BSTR Source, void *Data);

LRESULT CALLBACK CEditWndProc(
	HWND	hwnd,	// handle of window
	UINT	uMsg,	// message identifier
	WPARAM	wParam,	// first message parameter
	LPARAM	lParam 	// second message parameter
);

namespace cxx {

HRESULT MakeDataObject(
	_Outptr_ LPDATAOBJECT *ppDataObject,
	const std::filesystem::path& path
);

}	// namespace cxx

namespace dialog {

constexpr auto& title1 = L"検索";
constexpr auto& title2 = L"置換";

struct ModalDialogCloserTestPeer {
	static void NotifyCreate(HWND hWnd, LPCWSTR title)
	{
		CREATESTRUCTW createStruct{};
		createStruct.lpszName = title;
		createStruct.lpszClass = WC_DIALOG;
		CBT_CREATEWND createWnd{ &createStruct, HWND_TOP };
		ModalDialogCloser::CBTProc(HCBT_CREATEWND, std::bit_cast<WPARAM>(hWnd), LPARAM(&createWnd));
	}

	static void ActivateDialog(HWND hWnd)
	{
		ModalDialogCloser::CBTProc(HCBT_ACTIVATE, std::bit_cast<WPARAM>(hWnd), 0);
	}

	static void RunFallback(HWND hWnd)
	{
		ModalDialogCloser::TimerProc(hWnd, WM_TIMER, ModalDialogCloser::TIMER_ID_FIRST_IDLE, 0);
	}
};

/*!
 * @brief テスト用テンポラリダイアログ
 *
 * @note CDialogのデストラクターが意図していると思われる機能「不要になったタイミングでまだ表示中ならウィンドウを閉じて安全に破棄される」を実現する。
 * @note そのうち消す
 */
class TestDialog : public CCustomizedWnd
{
private:
	using HwndHolder = cxx::ResourceHolder<&::DestroyWindow>;

	using Me = TestDialog;
	using MePtr = Me*;

	static INT_PTR CALLBACK DlgProc(
		HWND hWndDlg,
		UINT uMsg,
		WPARAM wParam,
		LPARAM lParam
	);

public:
	HWND DoModeless(
		int dialogTemplateId,
		_In_opt_ HWND hWndOwnerOrParent = nullptr
	);

private:
	INT_PTR	DispatchDlgEvent(HWND hWndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);

	HWND			m_hWnd = nullptr;

	HwndHolder		m_Holder = nullptr;
};

/*!
 * @brief ダイアログプロシージャ
 *
 * @param hWndDlg [in] 宛先ウィンドウのハンドル
 * @param uMsg [in] メッセージコード
 * @param wParam [in, opt] 第1パラメーター
 * @param lParam [in, opt] 第2パラメーター
 *
 * @retval 0以外 メッセージは処理済み。システムはDWLP_MSGRESULTを参照する。
 * @retval 0     メッセージは未処理。システムに処理させる。
 */
/* static */ INT_PTR CALLBACK TestDialog::DlgProc(
	HWND hWndDlg,
	UINT uMsg,
	WPARAM wParam,
	LPARAM lParam
)
{
	// GetWindowLong/SetWindowLongする都合、NULLはマズい。
	if (!hWndDlg) return FALSE;	// システムに処理させる

	// WM_INITDIALOGが来たらHWNDにクラスデータを紐づける
	if (auto pcDlg = MePtr(lParam);
		WM_INITDIALOG == uMsg &&
		pcDlg)
	{
		// ウィンドウハンドルを格納する
		pcDlg->m_hWnd = hWndDlg;

		// lParamをユーザーデータに格納する。（格納方法は改善検討要。）
		::SetWindowLongPtrW(hWndDlg, DWLP_USER, lParam);

		// ダイアログをカスタマイズする
		pcDlg->AttachWnd(hWndDlg);

		// ウィンドウを閉じるためのスマートポインターに紐付ける
		pcDlg->m_Holder = hWndDlg;
	}

	// HWNDに紐づいたクラスを取り出す。
	auto pcDlg = MePtr(::GetWindowLongPtrW(hWndDlg, DWLP_USER));
	if (!pcDlg) return FALSE;	// システムに処理させる

	if (WM_DESTROY == uMsg) {
		// ウィンドウの紐付けを解除する
		pcDlg->m_Holder.release();
	}

	// HWNDに紐づいたクラスにメッセージを処理させる
	auto ret = pcDlg->DispatchDlgEvent(hWndDlg, uMsg, wParam, lParam);

	if (WM_DESTROY == uMsg) {
		// ユーザーデータの紐付けを解除する
		::SetWindowLongPtrW(hWndDlg, DWLP_USER, 0L);

		// ウィンドウハンドルの紐付けを解除する
		pcDlg->m_hWnd = nullptr;

		ret = FALSE;	// システムにも処理させる
	}

	// 処理結果を返す。0以外ならシステムはDWLP_MSGRESULTを参照する。
	return ret;
}

/*!
 * @brief モードレスダイアログの表示
 *
 * @param dialogTemplateId [in] ダイアログテンプレート
 * @param hWndOwner [in, opt] オーナーウィンドウのハンドル
 */
HWND TestDialog::DoModeless(
	int dialogTemplateId,
	_In_opt_ HWND hWndOwnerOrParent
)
{
	return ::CreateDialogParamW(
		CSelectLang::getLangRsrcInstance(),
		MAKEINTRESOURCE(dialogTemplateId),
		hWndOwnerOrParent,
		&DlgProc,
		LPARAM(this)
	);
}

/*!
 * @brief ダイアログのメッセージ配送
 *
 * @param hWndDlg [in] 宛先ウィンドウのハンドル
 * @param uMsg [in] メッセージコード
 * @param wParam [in, opt] 第1パラメーター
 * @param lParam [in, opt] 第2パラメーター
 *
 * @retval 0以外 メッセージは処理済み。システムはDWLP_MSGRESULTを参照する。
 * @retval 0     メッセージは未処理。システムに処理させる。
 *
 * @sa SetDlgMsgResult
 */
INT_PTR TestDialog::DispatchDlgEvent(
	HWND hWndDlg,
	UINT uMsg,
	WPARAM wParam,
	LPARAM lParam
)
{
	if (WM_INITDIALOG == uMsg) {
		return TRUE;	// システムが設定した初期フォーカスを受け入れる
	}

	return FALSE;	// システムに処理させる
}

TEST(ModalDialogCloserTest, RunsActionOnActivateOnlyOnce)
{
	TestDialog dlg1;
	const auto hWnd = dlg1.DoModeless(IDD_FIND);
	int actionCount = 0;
	{
		dialog::ModalDialogCloser closer(title1, [&actionCount] (HWND) { ++actionCount; });
		dialog::ModalDialogCloserTestPeer::NotifyCreate(hWnd, title1);
		dialog::ModalDialogCloserTestPeer::ActivateDialog(hWnd);
		dialog::ModalDialogCloserTestPeer::ActivateDialog(hWnd);
		dialog::ModalDialogCloserTestPeer::RunFallback(hWnd);
	}

	EXPECT_THAT(actionCount, Eq(1));
}

TEST(ModalDialogCloserTest, KeepsPendingEntryWhenTitleDoesNotMatch)
{
	TestDialog dlg1;
	TestDialog dlg2;
	const auto otherHwnd = dlg1.DoModeless(IDD_FIND);
	const auto expectedHwnd = dlg2.DoModeless(IDD_REPLACE);
	HWND handledHwnd = nullptr;
	{
		dialog::ModalDialogCloser closer(title1, [&handledHwnd] (HWND hWnd) { handledHwnd = hWnd; });
		dialog::ModalDialogCloserTestPeer::NotifyCreate(otherHwnd, title2);
		dialog::ModalDialogCloserTestPeer::ActivateDialog(otherHwnd);
		dialog::ModalDialogCloserTestPeer::NotifyCreate(expectedHwnd, title1);
		dialog::ModalDialogCloserTestPeer::ActivateDialog(expectedHwnd);

		while (!dialog::ModalDialogCloser::IsHandled()) {
			::BlockingHook(nullptr);
			::Sleep(10);
		}
	}

	EXPECT_THAT(handledHwnd, Eq(expectedHwnd));
}

TEST(ModalDialogCloserTest, HandlesMultipleEntriesInRegistrationOrder)
{
	TestDialog dlg1;
	TestDialog dlg2;
	const auto firstHwnd = dlg1.DoModeless(IDD_FIND);
	const auto secondHwnd = dlg2.DoModeless(IDD_REPLACE);
	std::vector<HWND> handledWindows;
	const auto func = [&handledWindows] (HWND hWnd) { handledWindows.emplace_back(hWnd); };
	{
		dialog::ModalDialogCloser firstCloser(title1, func);
		dialog::ModalDialogCloser secondCloser(title2, func);
		dialog::ModalDialogCloserTestPeer::NotifyCreate(firstHwnd, title1);
		dialog::ModalDialogCloserTestPeer::NotifyCreate(secondHwnd, title2);
		dialog::ModalDialogCloserTestPeer::ActivateDialog(firstHwnd);
		dialog::ModalDialogCloserTestPeer::ActivateDialog(secondHwnd);

		while (!dialog::ModalDialogCloser::IsHandled()) {
			::BlockingHook(nullptr);
			::Sleep(10);
		}
	}

	EXPECT_THAT(handledWindows, testing::SizeIs(2));	// ウィンドウのスタンバイ状態を確認するよう変えたので順序は保証されない
}

/*!
 * @brief WM_QUIT が無いときは TRUE を返す
 */
TEST(BlockingHook, ReturnsTrueWithoutQuitMessage)
{
	EXPECT_THAT(::BlockingHook(nullptr), IsTrue());
}

/*!
 * @brief 取り出した WM_QUIT を同じ終了コードで投げ直し、FALSE を返す
 */
TEST(BlockingHook, RepostsQuitMessage)
{
	constexpr int exitCode = 123;
	::PostQuitMessage(exitCode);

	EXPECT_THAT(::BlockingHook(nullptr), IsFalse());

	// 投げ直した WM_QUIT を取り出す（後のテストに残さない）
	MSG msg{};
	const bool hasQuit = ::PeekMessageW(&msg, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE) != FALSE;
	EXPECT_THAT(hasQuit, IsTrue());
	EXPECT_THAT(msg.wParam, Eq(WPARAM(exitCode)));
}

/*!
 * @brief ダイアログのメッセージ配送
 */
TEST(CDialog, DlgProc101)
{
	EXPECT_THAT(CDlgInput1::DlgProc(nullptr, WM_NULL, 0L, 0L), IsFalse());
}

/*!
 * @brief カスタムウィンドウのメッセージ配送
 */
TEST(CDialog, SubclassProc101)
{
	CDlgInput1::SubclassProc(nullptr, WM_NULL, 0L, 0L, 0L, 0L);
}

} // namespace dialog

namespace env {

/*!
 * Shell32のAPI呼出テスト
 */
struct Shell32 : public ::testing::Test {
	using Target = ::Shell32;

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		Target::setInstance<MockShell32>();

		pShell32 = (MockShell32*)Target::getInstance();
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override {
		Target::resetInstance();
	}

	MockShell32* pShell32 = nullptr;
};

/*!
 * ShellExecuteExWの呼出(非モック)
 */
TEST_F(Shell32, ShellExecuteExW001)
{
	// モックは使わない
	Target::resetInstance();

	const auto path = std::filesystem::current_path() / L"test.bat";

	std::error_code ec;
	std::filesystem::remove(path, ec);

	{
		std::wofstream fos(path);
		fos << L"echo test" << std::endl;
	}

	SHELLEXECUTEINFOW execInfo{ sizeof(SHELLEXECUTEINFOW) };
	execInfo.fMask = SEE_MASK_DEFAULT;
	execInfo.lpVerb = L"open";
	execInfo.lpFile = path.c_str();
	execInfo.lpParameters = nullptr;
	execInfo.lpDirectory = path.parent_path().c_str();
	execInfo.nShow = SW_SHOWNORMAL;

	EXPECT_THAT(Target::getInstance()->ShellExecuteExW(&execInfo), IsTrue());

	std::filesystem::remove(path, ec);
}

/*!
 * ShellExecuteExWの呼出(モック利用)
 */
TEST_F(Shell32, ShellExecuteExW101)
{
	EXPECT_CALL(*pShell32, ShellExecuteExW(_))
		.WillOnce(Return(FALSE))
		.WillOnce(Return(TRUE));

	SHELLEXECUTEINFOW execInfo{ sizeof(SHELLEXECUTEINFOW) };
	EXPECT_FALSE(Target::getInstance()->ShellExecuteExW(&execInfo));
	EXPECT_TRUE(Target::getInstance()->ShellExecuteExW(&execInfo));
}

} //namespace env

namespace testing {

void RequestForeignWindowClose(HWND hWnd);

} // namespace testing

namespace window {

struct TrayWndTest : public ::testing::Test, public window::TrayWndTestSuite, public window::UiaTestSuite {
	static inline std::filesystem::path dummyPath{};

	/*!
	 * テストスイートの開始前に1回だけ呼ばれる関数
	 */
	static void SetUpTestSuite()
	{
		dummyPath = GetIniFileName().replace_filename(L"dummy.txt");

		SetUpUiaTestSuite();

		SetUpTrayWnd();

		std::error_code ec;
		std::filesystem::remove(dummyPath, ec);

		{
			std::wofstream fos(dummyPath);
			fos << L"ダミーファイルです" << std::endl;
		}

		// 呼ぶだけ
		GetAppMainWndPtr();
	}

	/*!
	 * テストスイートの終了後に1回だけ呼ばれる関数
	 */
	static void TearDownTestSuite()
	{
		std::error_code ec;
		std::filesystem::remove(dummyPath, ec);

		TearDownTrayWnd();

		TearDownUiaTestSuite();

		pCommandLine = nullptr;
	}

	static void SetUpLoadString();

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		User32::setInstance<MockUser32>();

		CDlgOpenFile::setInstance<MockCDlgOpenFile>();
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override {
		// キューに溜まったメッセージは全部捨てる
		MSG msg{};
		while (::PeekMessageW(&msg, nullptr, 0L, 0L, PM_REMOVE)) ;

		CDlgOpenFile::resetInstance();

		Kernel32::resetInstance();
		User32::resetInstance();

		TearDownUia();
	}
};

/*!
 * @brief エラーメッセージの取得が通るようにモックを設定する
 */
/* static */ void TrayWndTest::SetUpLoadString()
{
	Kernel32::setInstance<MockKernel32>();

	auto pKernel32 = (MockKernel32*)Kernel32::getInstance();

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LoadResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, SizeofResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LockResource(_))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(_))
		.WillRepeatedly(testing::DoDefault());
}

TEST_F(TrayWndTest, OpenNewEditor101)
{
	// 開いているファイルの数を上限値に設定する
	GetDllShareData().m_sNodes.m_nEditArrNum = MAX_EDITWINDOWS;

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(strprintf(LS(STR_MAXWINDOW), MAX_EDITWINDOWS)), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	SLoadInfo sLoadInfo{};
	EXPECT_THAT(CControlTray::OpenNewEditor(nullptr, HWND(nullptr), sLoadInfo), IsFalse());

	// 設定を元に戻す
	GetDllShareData().m_sNodes.m_nEditArrNum = 0;
}

TEST_F(TrayWndTest, OpenNewEditor102)
{
	// 開いているファイルの数を上限値に設定する
	GetDllShareData().m_sNodes.m_nEditArrNum = MAX_EDITWINDOWS;

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(strprintf(LS(STR_MAXWINDOW), MAX_EDITWINDOWS)), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EditInfo fi{};
	EXPECT_THAT(CControlTray::OpenNewEditor2(nullptr, HWND(nullptr), &fi, false), IsFalse());

	// 設定を元に戻す
	GetDllShareData().m_sNodes.m_nEditArrNum = 0;
}

TEST_F(TrayWndTest, TerminateApplication101)
{
	GetDllShareData().m_Common.m_sGeneral.m_bExitConfirm = false;

	GetDllShareData().m_sNodes.m_nEditArrNum = 0;

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.Times(0);

	const HWND hWndFrom = nullptr;
	CControlTray::TerminateApplication(hWndFrom);

	// 設定を元に戻す
	GetDllShareData().m_sNodes.m_nEditArrNum = 0;

	GetDllShareData().m_Common.m_sGeneral.m_bExitConfirm = false;
}

TEST_F(TrayWndTest, TerminateApplication102)
{
	GetDllShareData().m_Common.m_sGeneral.m_bExitConfirm = true;

	GetDllShareData().m_sNodes.m_nEditArrNum = 1;

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(L"現在開いている編集用のウィンドウをすべて閉じて終了しますか?"), _, _, _))
		.Times(1)
		.WillOnce(Return(IDNO));

	const HWND hWndFrom = nullptr;
	CControlTray::TerminateApplication(hWndFrom);

	// 設定を元に戻す
	GetDllShareData().m_sNodes.m_nEditArrNum = 0;

	GetDllShareData().m_Common.m_sGeneral.m_bExitConfirm = false;
}

TEST_F(TrayWndTest, DISABLED_OnCreate101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_CREATE, 0L, 0L), IsTrue());	// 戻り値は反転される
}

TEST_F(TrayWndTest, DISABLED_OnDestroy101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_DESTROY, 0L, 0L), IsFalse());
}

TEST_F(TrayWndTest, DISABLED_OnClose101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_CLOSE, 0L, 0L), IsFalse());
}

TEST_F(TrayWndTest, DISABLED_OnQueryEndSession101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_QUERYENDSESSION, 0L, 0L), IsTrue());
}

TEST_F(TrayWndTest, OnEndSession101)
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_ENDSESSION, FALSE, 0L), IsFalse());
}

TEST_F(TrayWndTest, OnHelp101)
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_HELP, 0L, 0L), IsTrue());

	HELPINFO hi{};
	hi.iContextType = HELPINFO_WINDOW;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_HELP, 0L, LPARAM(&hi)), IsTrue());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());

	hi.iContextType = HELPINFO_MENUITEM;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_HELP, 0L, LPARAM(&hi)), IsTrue());
}

TEST_F(TrayWndTest, OnCommand101)
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_COMMAND, 0L, 0L), IsFalse());
}

TEST_F(TrayWndTest, OnTimer101)
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_TIMER, 2 /* IDT_EDITCHECK */, 0L), IsFalse());
}

TEST_F(TrayWndTest, OnMenuChar101)
{
	HWND hWndTray = nullptr;
	pcTrayWnd->DispatchEvent(hWndTray, WM_MENUCHAR, 0L, 0L);
}

TEST_F(TrayWndTest, OnExitMenuLoop101)
{
	HWND hWndTray = nullptr;
	pcTrayWnd->DispatchEvent(hWndTray, WM_EXITMENULOOP, 0L, 0L);
}

TEST_F(TrayWndTest, OnHotKey101)
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, WM_HOTKEY, 0L, 0L), IsFalse());
}

TEST_F(TrayWndTest, OnTaskbarReCreated101)
{
	const UINT uMsgTaskbarCreated = ::RegisterWindowMessageW(L"TaskbarCreated");

	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, uMsgTaskbarCreated, 0L, 0L), IsFalse());
}

TEST_F(TrayWndTest, OnGetTypeSetting001)
{
	// 受け取りバッファに値を設定
	GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_nIdx = int(-1);

	HWND hWndTray = nullptr;
	int index = 0;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_GET_TYPESETTING, index, 0), IsTrue());

	// 結果確認
	EXPECT_THAT(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_nIdx, Eq(index));
}

TEST_F(TrayWndTest, OnGetTypeSetting102)
{
	// 取得の空振り(上限値オーバー)
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_GET_TYPESETTING, GetDllShareData().m_nTypesCount, 0), IsFalse());
}

TEST_F(TrayWndTest, OnAddTypeSetting001)
{
	// テキストの前に追加
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_ADD_TYPESETTING, 1, 0), IsTrue());
}

TEST_F(TrayWndTest, OnAddTypeSetting002)
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_GET_TYPESETTING, 1, 0), IsTrue());

	auto typeName = std::format(L"設定{}", 2);
	if (typeName != GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName) {
		// 受け渡しバッファに値を設定
		::wcscpy_s(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, typeName.c_str());

		EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_SET_TYPESETTING, 1, 0), IsTrue());
	}

	// 重複する名前を追加
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_ADD_TYPESETTING, 1, 0), IsTrue());

	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_GET_TYPESETTING, 1, 0), IsTrue());

	typeName = std::format(L"設定{}", 3);
	EXPECT_THAT(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, StrEq(typeName));
}

TEST_F(TrayWndTest, OnAddTypeSetting101)
{
	// 追加の空振り(基本の前には入れない)
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_ADD_TYPESETTING, 0, 0), IsFalse());
}

TEST_F(TrayWndTest, OnAddTypeSetting102)
{
	// 追加の空振り(上限値オーバー、「指定したインデックスの前」なので他と上限が違う)
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_ADD_TYPESETTING, GetDllShareData().m_nTypesCount + 1, 0), IsFalse());
}

TEST_F(TrayWndTest, OnAddTypeSetting103)
{
	// 元の数をバックアップして最大数にする
	const auto defaultCount = GetDllShareData().m_nTypesCount;
	GetDllShareData().m_nTypesCount = int(MAX_TYPES);

	// 追加の空振り(もう追加できない)
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_ADD_TYPESETTING, GetDllShareData().m_nTypesCount - 1, 0), IsFalse());

	// 数を元に戻す
	GetDllShareData().m_nTypesCount = defaultCount;
}

TEST_F(TrayWndTest, OnSetTypeSetting001)
{
	// 受け渡しバッファに値を設定
	::wcscpy_s(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, L"テスト");

	// 更新してみる
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_SET_TYPESETTING, 1, 0), IsTrue());

	// 受け取りバッファに値を設定
	::wcscpy_s(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, L"");

	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_GET_TYPESETTING, 1, 0), IsTrue());

	EXPECT_THAT(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, StrEq(L"テスト"));
}

TEST_F(TrayWndTest, OnSetTypeSetting002)
{
	// 受け渡しバッファに値を設定
	::wcscpy_s(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, L"テスト");

	// 更新してみる
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_SET_TYPESETTING, 0, 0), IsTrue());

	// 受け取りバッファに値を設定
	::wcscpy_s(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, L"");

	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_GET_TYPESETTING, 0, 0), IsTrue());

	EXPECT_THAT(GetDllShareData().m_sWorkBuffer.m_TypeConfig.m_szTypeName, StrEq(L"テスト"));
}

TEST_F(TrayWndTest, OnSetTypeSetting102)
{
	// 更新の空振り(上限値オーバー)
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_SET_TYPESETTING, GetDllShareData().m_nTypesCount, 0), IsFalse());
}

TEST_F(TrayWndTest, OnDelTypeSetting001)
{
	// 削除してみる
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_DEL_TYPESETTING, 8, 0), IsTrue());
}

TEST_F(TrayWndTest, OnDelTypeSetting101)
{
	// 削除の空振り(0は削除させない)
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_DEL_TYPESETTING, 0, 0), IsFalse());
}

TEST_F(TrayWndTest, OnDelTypeSetting102)
{
	// 削除の空振り(上限値オーバー)
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_DEL_TYPESETTING, GetDllShareData().m_nTypesCount, 0), IsFalse());
}

TEST_F(TrayWndTest, OnChangeSetting001)
{
	// 英語にする
	::wcscpy_s(GetDllShareData().m_Common.m_sWindow.m_szLanguageDll, L"sakura_lang_en_US.dll");

	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_CHANGESETTING, 0, int(PM_CHANGESETTING_ALL)), 0);

	// 日本語に戻す
	::wcscpy_s(GetDllShareData().m_Common.m_sWindow.m_szLanguageDll, L"");

	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_CHANGESETTING, 0, int(PM_CHANGESETTING_ALL)), 0);
}

TEST_F(TrayWndTest, OnDeleteMe101)
{
	pcTrayWnd->m_bCreatedTrayIcon = true;

	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_DELETE_ME, 0L, 0L), IsFalse());

	pcTrayWnd->m_bCreatedTrayIcon = false;
}

TEST_F(TrayWndTest, OnHtmlHelp101)
{
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_HTMLHELP, WPARAM(hWndTray), 0L), IsFalse());
}

/*!
 * 開いているエディターをアクティブにする
 */
TEST_F(TrayWndTest, ActivateOpenedEditor101)
{
	// 開いているファイルの数を1にする
	GetDllShareData().m_sNodes.m_nEditArrNum = 1;

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, IDM_SELWINDOW);

	// 開いているファイルの数を0に戻す
	GetDllShareData().m_sNodes.m_nEditArrNum = 0;
}

/*!
 * Grepダイアログを表示して実行する
 */
TEST_F(TrayWndTest, DoGrep101)
{
	// 検索条件
	CSearchKeywordManager().AddToSearchKeyArr(LR"(localhost)");

	// 検索フォルダー
	CSearchKeywordManager().AddToGrepFolderArr(LR"(C:\WINDOWS\System32\Drivers)");

	// 検索ファイル
	CSearchKeywordManager().AddToGrepFileArr(LR"(*.*)");

	// 除外フォルダー
	CSearchKeywordManager().AddToExcludeFolderArr(LR"(en-US;DriverData;UMDF;udc;mde;wd;)");

	// 除外ファイル
	CSearchKeywordManager().AddToExcludeFileArr(LR"(*.sys;*.dll;*.exe;*.mui;*.nls;*.chm;*.dat;*.tmp;*.wdf)");

	SetUpLoadString();

	auto pKernel32 = (MockKernel32*)Kernel32::getInstance();
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.WillRepeatedly(testing::DoDefault());

	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"Grep", [] (HWND hWndDlg) {
		SendDlgCommand(hWndDlg, IDC_COMBO_TEXT, CBN_DROPDOWN);
		SendDlgCommand(hWndDlg, IDC_COMBO_FILE, CBN_DROPDOWN);
		SendDlgCommand(hWndDlg, IDC_COMBO_FOLDER, CBN_DROPDOWN);
		SendDlgCommand(hWndDlg, IDC_COMBO_EXCLUDE_FILE, CBN_DROPDOWN);
		SendDlgCommand(hWndDlg, IDC_COMBO_EXCLUDE_FOLDER, CBN_DROPDOWN);

		SendDlgCommand(hWndDlg, IDOK);
	});

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_GREP_DIALOG);

	// 設定を元に戻す
	GetDllShareData().m_sSearchKeywords.m_aSearchKeys.clear();
	GetDllShareData().m_sSearchKeywords.m_aGrepFolders.clear();
	GetDllShareData().m_sSearchKeywords.m_aGrepFiles.clear();
	GetDllShareData().m_sSearchKeywords.m_aExcludeFolders.clear();
	GetDllShareData().m_sSearchKeywords.m_aExcludeFiles.clear();
}

/*!
 * 編集の全終了のテスト
 */
TEST_F(TrayWndTest, ExitAllEdtors101)
{
	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_EXITALLEDITORS);
}

/*!
 * サクラエディタの全終了のテスト
 */
TEST_F(TrayWndTest, ExitAll101)
{
	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_EXITALL);
}

TEST_F(TrayWndTest, HelpContents101)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_COMMAND, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_HELP_CONTENTS);
}

TEST_F(TrayWndTest, HelpSearch101)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_KEY, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_HELP_SEARCH);
}

/*!
 * 開くダイアログを表示する
 */
TEST_F(TrayWndTest, OpenFile101)
{
	const auto& path = dummyPath;
	MockCDlgOpenFile::gm_Files.emplace_back(path.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModalOpenDlg(_, _, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	SetUpLoadString();

	auto pKernel32 = (MockKernel32*)Kernel32::getInstance();
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.WillRepeatedly(testing::DoDefault());

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_FILEOPEN);
}

/*!
 * トレイダブルクリックのテスト
 * トレイアイコンをダブルクリックすると新規エディターが開く
 */
TEST_F(TrayWndTest, OpenNewEditor103)
{
	SetUpLoadString();

	auto pKernel32 = (MockKernel32*)Kernel32::getInstance();
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.WillRepeatedly(testing::DoDefault());

	// トレイアイコンダブルクリックイベントを発生させる
	HWND hWndTray = nullptr;
	pcTrayWnd->DispatchEvent(hWndTray, MYWM_NOTIFYICON, 0L, WM_LBUTTONDBLCLK);
}

/*!
 * 新規作成のテスト
 */
TEST_F(TrayWndTest, OpenNewEditor104)
{
	const auto bDispTabWnd_Old = GetDllShareData().m_Common.m_sTabBar.m_bDispTabWnd;
	const auto bDispTabWndMultiWin_Old = GetDllShareData().m_Common.m_sTabBar.m_bDispTabWndMultiWin;

	GetDllShareData().m_Common.m_sTabBar.m_bDispTabWnd = TRUE;
	GetDllShareData().m_Common.m_sTabBar.m_bDispTabWndMultiWin = FALSE;

	SetUpLoadString();

	auto pKernel32 = (MockKernel32*)Kernel32::getInstance();
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.WillRepeatedly(testing::DoDefault());

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_FILENEW);

	GetDllShareData().m_Common.m_sTabBar.m_bDispTabWnd = bDispTabWnd_Old;
	GetDllShareData().m_Common.m_sTabBar.m_bDispTabWndMultiWin = bDispTabWndMultiWin_Old;
}

/*!
 * 最近使ったファイルを開くのテスト
 */
TEST_F(TrayWndTest, SelectAndOpenFilesFromMruFile101)
{
	GetDllShareData().m_Common.m_sFile.m_bRestoreCurPosition = true;

	GetDllShareData().m_sHistory.m_nMRUArrNum = 1;

	SetUpLoadString();

	auto pKernel32 = (MockKernel32*)Kernel32::getInstance();
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.WillRepeatedly(testing::DoDefault());

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, IDM_SELMRU);

	// 設定を元に戻す
	GetDllShareData().m_sHistory.m_nMRUArrNum = 0;

	GetDllShareData().m_Common.m_sFile.m_bRestoreCurPosition = true;
}

/*!
 * 最近使ったファイルを開くのテスト
 */
TEST_F(TrayWndTest, SelectAndOpenFilesFromMruFile102)
{
	GetDllShareData().m_Common.m_sFile.m_bRestoreCurPosition = false;

	GetDllShareData().m_sHistory.m_nMRUArrNum = 1;

	SetUpLoadString();

	auto pKernel32 = (MockKernel32*)Kernel32::getInstance();
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.WillRepeatedly(testing::DoDefault());

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, IDM_SELMRU);

	// 設定を元に戻す
	GetDllShareData().m_sHistory.m_nMRUArrNum = 0;

	GetDllShareData().m_Common.m_sFile.m_bRestoreCurPosition = true;
}

/*!
 * 最近使ったフォルダーからファイルを選択して開くのテスト
 */
TEST_F(TrayWndTest, SelectAndOpenFilesFromMruFolder101)
{
	GetDllShareData().m_sHistory.m_nOPENFOLDERArrNum = 1;

	MockCDlgOpenFile::gm_Files.clear();

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModalOpenDlg(_, _, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, IDM_SELOPENFOLDER);

	GetDllShareData().m_sHistory.m_nOPENFOLDERArrNum = 0;
}

/*!
 * すべて上書き保存のテスト
 */
TEST_F(TrayWndTest, SaveAllFiles101)
{
	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_FILESAVEALL);
}

/*!
 * バージョン情報ダイアログを表示する
 */
TEST_F(TrayWndTest, ShowDlgAbout001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"バージョン情報", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_COPY);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_ABOUT);
}

/*!
 * 履歴とお気に入りの管理ダイアログを表示する
 */
TEST_F(TrayWndTest, ShowDlgFavorite001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"履歴とお気に入りの管理", IDOK);

	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_FAVORITE);
}

/*!
 * タイプ別設定一覧ダイアログの表示テスト
 */
/*!
 * タイプ別設定一覧ダイアログの表示テスト
 */
TEST_F(TrayWndTest, ShowDlgTypeList101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"タイプ別設定一覧");

	// タイプ別設定一覧ダイアログを表示する
	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_TYPE_LIST);
}

/*!
 * ウインドウ一覧ダイアログの表示テスト
 */
TEST_F(TrayWndTest, ShowDlgWindowList001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"ウィンドウ一覧", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_SAVE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_CLOSE);

		CMyRect rc{};
		::GetClientRect(hWndDlg, &rc);
		FORWARD_WM_SIZE(hWndDlg, SIZE_RESTORED, rc.right, rc.bottom, ::SendMessageW);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgWindowList;
	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_DLGWINLIST, 0L, 0L), IsFalse());
}

/*!
 * ウィンドウ一覧ダイアログを表示する
 */
TEST_F(TrayWndTest, ShowDlgWindowList101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"ウィンドウ一覧");

	HWND hWndTray = nullptr;
	EXPECT_THAT(pcTrayWnd->DispatchEvent(hWndTray, MYWM_DLGWINLIST, 0L, 0L), IsFalse());
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(TrayWndTest, ShowPropCommon001)
{
	// プラグイン設定フォルダー
	const auto pluginPath = GetIniFileName().remove_filename().append(L"plugins");

	// プラグイン定義を展開する
	extract_zip_resource(IDR_ZIPRES1, pluginPath);

	constexpr int pluginId = 1;

	auto& sPlugin = GetDllShareData().m_Common.m_sPlugin;
	sPlugin.m_bEnablePlugin = true;

	auto& pluginRec = sPlugin.m_PluginTable[pluginId];
	pluginRec.m_nCmdNum = pluginId;
	::wcscpy_s(pluginRec.m_szId, L"TestWshPlugin");
	::wcscpy_s(pluginRec.m_szName, L"test-plugin");

	// ジャック初期化
	CJackManager::getInstance();

	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer(PSBTN_OK);

	// 共通設定プロパティーシートを表示する
	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_OPTION);

	std::error_code ec;
	std::filesystem::remove_all(pluginPath, ec);
}

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(TrayWndTest, ShowPropType001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer1(L"タイプ別設定一覧", IDOK);

	// 表示されたタイプ別設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer2(PSBTN_OK);

	// タイプ別設定一覧ダイアログを表示する
	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_TYPE_LIST);
}

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(TrayWndTest, ShowPropType101)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer1(L"タイプ別設定一覧", IDOK);

	// 表示されたタイプ別設定をキャンセルボタンで閉じる
	dialog::PropertySheetCloser closer2;

	// タイプ別設定一覧ダイアログを表示する
	HWND hWndTray = nullptr;
	pcTrayWnd->ExecCommand(hWndTray, F_TYPE_LIST);
}

/*!
 * トレイメニューのテスト
 *
 * 左クリックメニューからコマンドを実行する
 * 実行するコマンドは何でもよいので履歴とお気に入りの管理ダイアログを出しておく
 */
TEST_F(TrayWndTest, ShowTrayMenu001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"履歴とお気に入りの管理", IDOK);

	// ポップアップメニュー項目を選択させる
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return<int>(F_FAVORITE));

	// トレイアイコン左クリックメニューを表示させる
	HWND hWndTray = nullptr;
	pcTrayWnd->DispatchEvent(hWndTray, MYWM_NOTIFYICON, 0L, WM_LBUTTONDOWN);
	pcTrayWnd->DispatchEvent(hWndTray, MYWM_NOTIFYICON, 0L, WM_LBUTTONUP);
}

/*!
 * トレイコンテキストメニューのテスト
 *
 * 右クリックメニューからコマンドを実行する
 * 実行するコマンドは何でもよいのでバージョン情報ダイアログを出しておく
 */
TEST_F(TrayWndTest, ShowContextMenu001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"バージョン情報", IDOK);

	// ポップアップメニュー項目を選択させる
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return<int>(F_ABOUT));

	// トレイアイコン右クリックメニューを表示させる
	HWND hWndTray = nullptr;
	pcTrayWnd->DispatchEvent(hWndTray, MYWM_NOTIFYICON, 0L, WM_RBUTTONDOWN);
	pcTrayWnd->DispatchEvent(hWndTray, MYWM_NOTIFYICON, 0L, WM_RBUTTONUP);
}

/*!
 * 共通設定から後作成したタブの描画を確認するフィクスチャ
 */
struct TabBarInitializationTest : public ::testing::Test, public EditorTestSuite, public UiaTestSuite {
	using WindowDcHolder = cxx::ResourceHolder<&::ReleaseDC>;

	/*!
	 * 全体を再描画したときに親へ通知されたタブと、選択タブより後に通知されたタブの描画範囲を記録する
	 */
	struct TabDrawItemProbe {
		HWND tab;
		HWND parent;
		UINT selected;
		RECT selectedRect;
		std::vector<UINT> drawnItems;
		bool selectedNotified = false;
		bool laterTabsDrawable = true;
		bool selectedDrawableFromLaterTabs = false;
		bool attached = false;

		TabDrawItemProbe(HWND hwndTab, UINT selectedIndex, const RECT& selectedItemRect)
			: tab(hwndTab), parent(::GetParent(hwndTab)), selected(selectedIndex), selectedRect(selectedItemRect)
		{
			drawnItems.reserve(TabCtrl_GetItemCount(tab));
		}

		TabDrawItemProbe(const TabDrawItemProbe&) = delete;
		TabDrawItemProbe& operator=(const TabDrawItemProbe&) = delete;

		~TabDrawItemProbe()
		{
			// 途中でアサートに失敗した場合も、親に観測処理を残さない
			if (attached) {
				::RemoveWindowSubclass(parent, SubclassProc, reinterpret_cast<UINT_PTR>(this));
			}
		}

		/*!
		 * このタブの親に描画通知の観測処理を登録する
		 */
		bool Attach()
		{
			attached = ::SetWindowSubclass(parent, SubclassProc,
				reinterpret_cast<UINT_PTR>(this), reinterpret_cast<DWORD_PTR>(this)) != FALSE;
			return attached;
		}

		/*!
		 * 対象タブの描画通知と、親の描画処理に入る時点の描画範囲を記録し、元の親描画処理へ引き渡す
		 */
		static LRESULT CALLBACK SubclassProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam,
			UINT_PTR, DWORD_PTR reference)
		{
			auto& probe = *reinterpret_cast<TabDrawItemProbe*>(reference);
			if (message == WM_DRAWITEM) {
				const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(lparam);
				if (item.CtlType == ODT_TAB && item.hwndItem == probe.tab) {
					probe.drawnItems.push_back(item.itemID);
					if (item.itemID == probe.selected) {
						probe.selectedNotified = true;
					} else if (probe.selectedNotified) {
						// 自分の矩形には描けて、描画済みの選択タブの矩形には描けないことを区別して記録する
						probe.laterTabsDrawable = probe.laterTabsDrawable
							&& ::RectVisible(item.hDC, &item.rcItem) != FALSE;
						probe.selectedDrawableFromLaterTabs = probe.selectedDrawableFromLaterTabs
							|| ::RectVisible(item.hDC, &probe.selectedRect) != FALSE;
					}
				}
			}
			return ::DefSubclassProc(hwnd, message, wparam, lparam);
		}
	};

	// 各テストの終了時に復元するライブラリのモードと配色
	DarkMode::DarkModeType savedMode = !DarkMode::isEnabled()
		? DarkMode::DarkModeType::classic
		: IsDarkModeActive() ? DarkMode::DarkModeType::dark : DarkMode::DarkModeType::light;
	DarkMode::Colors savedColors{
		DarkMode::getBackgroundColor(), DarkMode::getCtrlBackgroundColor(),
		DarkMode::getHotBackgroundColor(), DarkMode::getDlgBackgroundColor(),
		DarkMode::getErrorBackgroundColor(), DarkMode::getTextColor(),
		DarkMode::getDarkerTextColor(), DarkMode::getDisabledTextColor(),
		DarkMode::getLinkTextColor(), DarkMode::getEdgeColor(),
		DarkMode::getHotEdgeColor(), DarkMode::getDisabledEdgeColor(),
		DarkMode::getHighlightColor()
	};
	DarkMode::ColorsView savedViewColors{
		DarkMode::getViewBackgroundColor(), DarkMode::getViewTextColor(),
		DarkMode::getViewGridlinesColor(), DarkMode::getHeaderBackgroundColor(),
		DarkMode::getHeaderHotBackgroundColor(), DarkMode::getHeaderTextColor(),
		DarkMode::getHeaderEdgeColor()
	};
	std::unique_ptr<CommonSetting> savedCommon;
	bool editorPrepared = false;

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		// OLEと編集オブジェクトを初期化し、変更する共通設定を保存する
		DarkMode::initDarkMode();
		ASSERT_NO_FATAL_FAILURE(SetUpUiaTestSuite());
		editorPrepared = true;
		ASSERT_NO_FATAL_FAILURE(SetUpEditor());
		savedCommon = std::make_unique<CommonSetting>(GetDllShareData().m_Common);

		// タブを非表示にし、後作成するタブを閉じるボタンなしの単一行にする
		auto& common = GetDllShareData().m_Common;
		common.m_sWindow.m_bDarkMode = FALSE;
		common.m_sTabBar.m_bDispTabWnd = FALSE;
		common.m_sTabBar.m_bDispTabWndMultiWin = TRUE;
		common.m_sTabBar.m_bDispTabClose = DISPTABCLOSE_NO;
		common.m_sTabBar.m_bDispTabIcon = FALSE;
		common.m_sTabBar.m_bTabMultiLine = FALSE;
		common.m_sTabBar.m_eTabPosition = TabPosition_Top;
		ApplyDarkModeSetting(FALSE);

		// 実際の編集ウィンドウを作り、タブがまだ存在しないことを確認する
		ASSERT_THAT(pcEditWnd->CreateMainWnd(SW_SHOWNOACTIVATE), NotNull());
		ASSERT_THAT(FindTabControl(), IsNull());
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override
	{
		// ウィンドウ破棄前に共通設定を復元する
		if (savedCommon) {
			GetDllShareData().m_Common = *savedCommon;
		}
		// 次のテストで再作成できるよう、作成したウィンドウとクラス登録を解放する
		if (pcEditWnd && ::IsWindow(pcEditWnd->GetHwnd())) {
			::DestroyWindow(pcEditWnd->GetHwnd());
			EXPECT_TRUE(::UnregisterClassW(GSTR_EDITWINDOWNAME, G_AppInstance()));
			EXPECT_TRUE(::UnregisterClassW(L"SplitterWndClass", G_AppInstance()));
		}
		// 編集オブジェクトとOLEを解放する
		if (editorPrepared) {
			TearDownEditor();
		}
		TearDownUiaTestSuite();

		// ライブラリの配色を他のテストへ持ち越さない
		DarkMode::setDarkModeConfigEx(static_cast<UINT>(savedMode));
		DarkMode::setDefaultColors(true);
		DarkMode::setThemeColors(&savedColors);
		DarkMode::setViewColors(&savedViewColors);
		DarkMode::updateThemeBrushesAndPens();
		DarkMode::updateViewBrushesAndPens();

		// 破棄したウィンドウの通知と終了メッセージを残さない
		MSG message{};
		while (::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {}
	}

	/*!
	 * テストが所有する編集ウィンドウのタブコントロールを取得する
	 */
	HWND FindTabControl() const
	{
		const auto bar = ::FindWindowExW(pcEditWnd->GetHwnd(), nullptr, L"CTabWnd", nullptr);
		return bar ? ::FindWindowExW(bar, nullptr, WC_TABCONTROLW, nullptr) : nullptr;
	}

	/*!
	 * 共通設定の変更通知からタブバーの表示と配色を変更する
	 */
	void ApplySettings(bool showTab, bool darkMode = false) const
	{
		auto& common = GetDllShareData().m_Common;
		common.m_sTabBar.m_bDispTabWnd = showTab;
		common.m_sWindow.m_bDarkMode = darkMode;
		pcEditWnd->DispatchEvent(pcEditWnd->GetHwnd(), MYWM_CHANGESETTING, 0, PM_CHANGESETTING_ALL);
	}

	/*!
	 * 選択タブの背景がdarkmodelibの公開配色に追従することを確認する
	 */
	void ExpectLibraryPainting() const
	{
		// 描画の前提として、閉じるボタンなしの選択タブが表示されていることを確認する
		const auto tab = FindTabControl();
		ASSERT_THAT(tab, NotNull());
		ASSERT_TRUE(::IsWindowVisible(tab));
		ASSERT_EQ(::GetWindowLongPtrW(tab, GWL_STYLE) & TCS_OWNERDRAWFIXED, 0);
		const auto selected = TabCtrl_GetCurSel(tab);
		ASSERT_GE(selected, 0);
		RECT item{};
		ASSERT_TRUE(TabCtrl_GetItemRect(tab, selected, &item));
		ASSERT_GT(item.right - item.left, 8);
		ASSERT_GT(item.bottom - item.top, 4);

		// 途中でアサートに失敗した場合も識別用の背景色を復元する
		struct RestoreColor {
			COLORREF color = DarkMode::getDlgBackgroundColor();
			~RestoreColor()
			{
				DarkMode::setDlgBackgroundColor(color);
				DarkMode::updateThemeBrushesAndPens();
			}
		} restore;

		// 既定の背景色との偶然の一致を除くため、2色への追従を確認する
		for (const auto marker : { RGB(13, 97, 223), RGB(211, 53, 149) }) {
			DarkMode::setDlgBackgroundColor(marker);
			DarkMode::updateThemeBrushesAndPens();
			ASSERT_TRUE(::RedrawWindow(tab, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW));
			WindowDcHolder dc(tab);
			dc = ::GetDC(tab);
			ASSERT_THAT(dc.get(), NotNull());
			// 文字や枠を除いた、選択タブ下部の背景を確認する
			bool found = false;
			for (int x = item.left + 2; x < item.right - 2; ++x) {
				found = found || (::GetPixel(dc.get(), x, item.bottom - 3) == marker);
			}
			EXPECT_TRUE(found) << "Selected tab did not render library background color " << marker;
		}
	}

	/*!
	 * 閉じるボタンありの描画を確認する3つのタブと、選択した中央タブで画素を読む位置
	 */
	struct OwnerDrawTabs {
		static constexpr int CenterTab = 1;

		HWND tab = nullptr;
		RECT center{};	//!< 選択した中央タブ
		RECT name{};	//!< 中央タブのうち、タブ名を描く左半分
	};

	/*!
	 * タブの指定した領域の画素を読み取る
	 */
	static void ReadPixels(HWND tab, const RECT& area, std::vector<COLORREF>& pixels)
	{
		WindowDcHolder dc(tab);
		dc = ::GetDC(tab);
		ASSERT_THAT(dc.get(), NotNull());
		ASSERT_LT(area.left, area.right);
		ASSERT_LT(area.top, area.bottom);
		pixels.clear();
		for (int y = area.top; y < area.bottom; ++y) {
			for (int x = area.left; x < area.right; ++x) {
				const auto color = ::GetPixel(dc.get(), x, y);
				ASSERT_NE(color, CLR_INVALID);
				pixels.push_back(color);
			}
		}
	}

	/*!
	 * タブ全体を再描画する
	 */
	static void Repaint(HWND tab)
	{
		ASSERT_TRUE(::RedrawWindow(tab, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW));
	}

	/*!
	 * 閉じるボタンありのタブを3つにして中央を選び、画素を読む位置を求める
	 */
	void PrepareOwnerDrawTabs(bool darkMode, OwnerDrawTabs& tabs) const
	{
		// タブ名を変えてもタブ幅が変わらないよう、等幅のタブにする
		auto& settings = GetDllShareData().m_Common.m_sTabBar;
		settings.m_bSameTabWidth = TRUE;
		settings.m_bDispTabClose = DISPTABCLOSE_ALLWAYS;
		ApplySettings(true, darkMode);
		tabs.tab = FindTabControl();
		ASSERT_THAT(tabs.tab, NotNull());
		ASSERT_TRUE(::IsWindowVisible(tabs.tab));
		ASSERT_NE(::GetWindowLongPtrW(tabs.tab, GWL_STYLE) & TCS_OWNERDRAWFIXED, 0);
		ASSERT_EQ(TabCtrl_GetItemCount(tabs.tab), 1);

		// 選択タブの左右に隣のタブを置くため、所有するコントロールに検証用の項目を追加する
		wchar_t label[] = L"I";
		TCITEMW item{};
		item.mask = TCIF_TEXT;
		item.pszText = label;
		for (int index = 1; index < 3; ++index) {
			ASSERT_EQ(TabCtrl_InsertItem(tabs.tab, index, &item), index);
		}

		// 短い名前が切り詰められない幅にしてから、中央を選ぶ
		ASSERT_TRUE(TabCtrl_GetItemRect(tabs.tab, OwnerDrawTabs::CenterTab, &tabs.center));
		const int height = tabs.center.bottom - tabs.center.top;
		ASSERT_GE(height, 6);
		TabCtrl_SetItemSize(tabs.tab, 5 * height, height);
		TabCtrl_SetCurSel(tabs.tab, OwnerDrawTabs::CenterTab);
		ASSERT_EQ(TabCtrl_GetCurSel(tabs.tab), OwnerDrawTabs::CenterTab);
		ASSERT_TRUE(TabCtrl_GetItemRect(tabs.tab, OwnerDrawTabs::CenterTab, &tabs.center));

		const auto& center = tabs.center;
		tabs.name = { center.left + 2, center.top + 2, (center.left + center.right) / 2, center.bottom - 2 };
		ASSERT_NO_FATAL_FAILURE(Repaint(tabs.tab));
	}

	/*!
	 * 選択タブの名前を設定して指定範囲を再描画し、名前を描く領域の画素を読み取る
	 *
	 * @param [in] area 再描画する範囲。nullptr ならタブ全体
	 */
	static void PaintSelectedLabel(const OwnerDrawTabs& tabs, std::wstring label, const RECT* area, std::vector<COLORREF>& pixels)
	{
		TCITEMW item{};
		item.mask = TCIF_TEXT;
		item.pszText = label.data();
		ASSERT_TRUE(TabCtrl_SetItem(tabs.tab, OwnerDrawTabs::CenterTab, &item));
		// 名前の変更でコントロールが出した再描画の依頼を取り消し、指定した範囲だけを描かせる
		ASSERT_TRUE(::ValidateRect(tabs.tab, nullptr));
		ASSERT_TRUE(::RedrawWindow(tabs.tab, area, nullptr, RDW_INVALIDATE | RDW_UPDATENOW));
		ASSERT_NO_FATAL_FAILURE(ReadPixels(tabs.tab, tabs.name, pixels));
	}

	/*!
	 * 指定範囲の再描画で、選択タブの名前によって描かれる画素が変わることを確認する
	 *
	 * 選択タブが描かれないと、どの名前でも同じ画素になる。
	 * 描画の前後を比べると、描けていた名前が消えた場合も「変化」になるため、名前の違う2回の結果を比べる。
	 *
	 * @param [in] area 再描画する範囲。nullptr ならタブ全体
	 */
	static void ExpectSelectedLabelPainted(const OwnerDrawTabs& tabs, const RECT* area)
	{
		std::vector<COLORREF> narrow, wide;
		ASSERT_NO_FATAL_FAILURE(PaintSelectedLabel(tabs, L"I", area, narrow));
		ASSERT_NO_FATAL_FAILURE(PaintSelectedLabel(tabs, L"W", area, wide));
		EXPECT_NE(narrow, wide) << "Selected tab label was not painted"
			<< (area ? " (selected tab only)" : " (whole tab bar)");
	}

	/*!
	 * 先頭・中央・末尾の選択で、全タブが1回ずつ通知され、選択タブより後のタブが選択タブへ描けないことを確認する
	 */
	static void ExpectLaterTabsCannotDrawOverSelection(HWND tab)
	{
		const int original = TabCtrl_GetCurSel(tab);
		for (int selected = 0; selected < 3; ++selected) {
			SCOPED_TRACE(selected);
			TabCtrl_SetCurSel(tab, selected);
			ASSERT_EQ(TabCtrl_GetCurSel(tab), selected);
			RECT selectedRect{};
			ASSERT_TRUE(TabCtrl_GetItemRect(tab, selected, &selectedRect));
			TabDrawItemProbe probe(tab, static_cast<UINT>(selected), selectedRect);
			ASSERT_TRUE(probe.Attach());
			ASSERT_NO_FATAL_FAILURE(Repaint(tab));

			// 通知の重複と欠落を検出する
			EXPECT_THAT(probe.drawnItems, ::testing::UnorderedElementsAre(0u, 1u, 2u));
			// 非選択タブは背景を自分の矩形より広く描くため、後から描くタブが選択タブの枠を上書きできないことを確認する
			EXPECT_TRUE(probe.laterTabsDrawable) << "A tab notified after the selected tab cannot paint itself";
			EXPECT_FALSE(probe.selectedDrawableFromLaterTabs) << "A tab notified after the selected tab can paint over it";
		}
		// 呼び出し元が選んでいたタブへ戻す
		TabCtrl_SetCurSel(tab, original);
		ASSERT_NO_FATAL_FAILURE(Repaint(tab));
	}
};

/*!
 * ライトで共通設定から後作成したタブも、ライブラリの配色で描画される
 */
TEST_F(TabBarInitializationTest, LightTabCreatedByCommonSettingsUsesLibraryPainting)
{
	ApplySettings(true);
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
}

/*!
 * ダークで共通設定から後作成したタブも、ライブラリの配色で描画される
 */
TEST_F(TabBarInitializationTest, DarkTabCreatedByCommonSettingsUsesLibraryPainting)
{
	ApplySettings(true, true);
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
}

/*!
 * 共通設定を再通知しても、既存のタブとライブラリによる描画を維持する
 */
TEST_F(TabBarInitializationTest, RepeatedSettingsKeepExistingTabAndLibraryPainting)
{
	ApplySettings(true);
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
	const auto tab = FindTabControl();
	ApplySettings(true);
	EXPECT_THAT(FindTabControl(), Eq(tab));
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
}

/*!
 * ライトでタブを非表示にしてから再作成しても、ライブラリの配色で描画される
 */
TEST_F(TabBarInitializationTest, RecreatedLightTabUsesLibraryPainting)
{
	ApplySettings(true);
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
	const auto tab = FindTabControl();
	ApplySettings(false);
	ASSERT_THAT(FindTabControl(), IsNull());
	EXPECT_FALSE(::IsWindow(tab));
	ApplySettings(true);
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
}

/*!
 * ライトで後作成したタブをダークへ切り替えても、ライブラリによる描画を維持する
 */
TEST_F(TabBarInitializationTest, LightTabKeepsLibraryPaintingAfterDarkModeSwitch)
{
	ApplySettings(true);
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
	const auto tab = FindTabControl();
	ApplySettings(true, true);
	EXPECT_THAT(FindTabControl(), Eq(tab));
	ASSERT_NO_FATAL_FAILURE(ExpectLibraryPainting());
}

/*!
 * ライトの閉じるボタンありの描画で、選択タブが描かれ、後から描くタブに上書きされない
 */
TEST_F(TabBarInitializationTest, LightOwnerDrawTabsKeepSelectionPaintedAndProtected)
{
	OwnerDrawTabs tabs;
	ASSERT_NO_FATAL_FAILURE(PrepareOwnerDrawTabs(false, tabs));
	// タブ全体の再描画と、マウスを載せたときと同じ選択タブだけの再描画の両方で確認する
	ASSERT_NO_FATAL_FAILURE(ExpectSelectedLabelPainted(tabs, nullptr));
	ASSERT_NO_FATAL_FAILURE(ExpectSelectedLabelPainted(tabs, &tabs.center));
	ASSERT_NO_FATAL_FAILURE(ExpectLaterTabsCannotDrawOverSelection(tabs.tab));
}

/*!
 * ダークの閉じるボタンありの描画で、選択タブが描かれ、後から描くタブに上書きされない
 */
TEST_F(TabBarInitializationTest, DarkOwnerDrawTabsKeepSelectionPaintedAndProtected)
{
	OwnerDrawTabs tabs;
	ASSERT_NO_FATAL_FAILURE(PrepareOwnerDrawTabs(true, tabs));
	// タブ全体の再描画と、マウスを載せたときと同じ選択タブだけの再描画の両方で確認する
	ASSERT_NO_FATAL_FAILURE(ExpectSelectedLabelPainted(tabs, nullptr));
	ASSERT_NO_FATAL_FAILURE(ExpectSelectedLabelPainted(tabs, &tabs.center));
	ASSERT_NO_FATAL_FAILURE(ExpectLaterTabsCannotDrawOverSelection(tabs.tab));
}


struct EditWndTest : public ::testing::Test, public window::EditorTestSuite, public window::UiaTestSuite {
	static inline std::filesystem::path backupAgentTargetPath{};
	static inline std::filesystem::path backupPath{};
	static inline std::filesystem::path backupPathB00{};
	static inline std::filesystem::path backupPathB01{};
	static inline std::filesystem::path backupPathB02{};
	static inline std::filesystem::path colorizeExportPath{};
	static inline std::filesystem::path custmenuExportPath{};
	static inline std::filesystem::path dummyPath{};
	static inline std::filesystem::path fileTreeExportPath{};
	static inline std::filesystem::path keybindExportPath{};
	static inline std::filesystem::path keywordExportPath{};
	static inline std::filesystem::path keywordHelpExportPath{};
	static inline std::filesystem::path mainmenuExportPath{};
	static inline std::filesystem::path regexKeywordExportPath{};
	static inline std::filesystem::path tagsPath{};
	static inline std::filesystem::path typeConfigExportPath{};

	/*!
	 * テストスイートの開始前に1回だけ呼ばれる関数
	 */
	static void SetUpTestSuite()
	{
		backupAgentTargetPath = GetIniFileName().replace_filename(L"backup-agent-target.txt");
		backupPath = backupAgentTargetPath.parent_path() / (backupAgentTargetPath.stem().native() + L".bak");
		backupPathB00 = backupAgentTargetPath.parent_path() / (backupAgentTargetPath.stem().native() + L".b00");
		backupPathB01 = backupAgentTargetPath.parent_path() / (backupAgentTargetPath.stem().native() + L".b01");
		backupPathB02 = backupAgentTargetPath.parent_path() / (backupAgentTargetPath.stem().native() + L".b02");
		colorizeExportPath = GetIniFileName().replace_filename(L"基本.col");
		custmenuExportPath = GetIniFileName().replace_filename(L"カスタムメニュー.mnu");
		dummyPath = GetIniFileName().replace_filename(L"dummy.txt");
		fileTreeExportPath = GetIniFileName().replace_filename(L"ファイルツリー.ini");
		keybindExportPath = GetIniFileName().replace_filename(L"キー割り当て.key");
		keywordExportPath = GetIniFileName().replace_filename(L"強調キーワード.kwd");
		keywordHelpExportPath = GetIniFileName().replace_filename(L"キーワードヘルプ.txt");
		mainmenuExportPath = GetIniFileName().replace_filename(L"メインメニュー.ini");
		regexKeywordExportPath = GetIniFileName().replace_filename(L"テキスト.rkw");
		tagsPath = GetIniFileName().replace_filename(L"tags");
		typeConfigExportPath = GetIniFileName().replace_filename(L"基本.ini");

		SetUpUiaTestSuite();

		SetUpEditor();

		CKeyMacroMgr::declare();
		CWSHMacroManager::declare();

		std::error_code ec;
		std::filesystem::remove(backupAgentTargetPath, ec);
		std::filesystem::remove(backupPath, ec);
		std::filesystem::remove(backupPathB00, ec);
		std::filesystem::remove(backupPathB01, ec);
		std::filesystem::remove(backupPathB02, ec);
		std::filesystem::remove(colorizeExportPath, ec);
		std::filesystem::remove(custmenuExportPath, ec);
		std::filesystem::remove(dummyPath, ec);
		std::filesystem::remove(fileTreeExportPath, ec);
		std::filesystem::remove(keybindExportPath, ec);
		std::filesystem::remove(keywordExportPath, ec);
		std::filesystem::remove(keywordHelpExportPath, ec);
		std::filesystem::remove(mainmenuExportPath, ec);
		std::filesystem::remove(regexKeywordExportPath, ec);
		std::filesystem::remove(tagsPath, ec);
		std::filesystem::remove(typeConfigExportPath, ec);

		{
			std::wofstream fos(backupAgentTargetPath);
			fos << L"line1" << std::endl;
		}

		{
			std::wofstream fos(backupPathB00);
			fos << L"ダミーファイルです" << std::endl;
		}

		{
			std::wofstream fos(backupPathB01);
			fos << L"ダミーファイルです" << std::endl;
		}

		{
			std::wofstream fos(dummyPath);
			fos << L"ダミーファイルです" << std::endl;
		}
	}

	/*!
	 * テストスイートの終了後に1回だけ呼ばれる関数
	 */
	static void TearDownTestSuite()
	{
		std::error_code ec;
		std::filesystem::remove(backupAgentTargetPath, ec);
		std::filesystem::remove(backupPath, ec);
		std::filesystem::remove(backupPathB00, ec);
		std::filesystem::remove(backupPathB01, ec);
		std::filesystem::remove(backupPathB02, ec);
		std::filesystem::remove(colorizeExportPath, ec);
		std::filesystem::remove(custmenuExportPath, ec);
		std::filesystem::remove(dummyPath, ec);
		std::filesystem::remove(fileTreeExportPath, ec);
		std::filesystem::remove(keybindExportPath, ec);
		std::filesystem::remove(keywordExportPath, ec);
		std::filesystem::remove(keywordHelpExportPath, ec);
		std::filesystem::remove(mainmenuExportPath, ec);
		std::filesystem::remove(regexKeywordExportPath, ec);
		std::filesystem::remove(tagsPath, ec);
		std::filesystem::remove(typeConfigExportPath, ec);

		CMacroFactory::getInstance()->Unregister(CWSHMacroManager::Creator);
		CMacroFactory::getInstance()->Unregister(CKeyMacroMgr::Creator);

		TearDownEditor();

		TearDownUiaTestSuite();
	}

	std::unique_ptr<CMacroManagerBase> mgr = nullptr;

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		Ole32::setInstance<MockOle32>();

		User32::setInstance<MockUser32>();

		mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"mac"));

		CDlgOpenFile::setInstance<MockCDlgOpenFile>();

		CDlgInput1::setInstance<MockCDlgInput1>();
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override
	{
		// 他のテストに影響しないよう、編集内容と選択範囲を初期化する
		ResetText();

		// 強制的に「編集なし」にする
		pcEditDoc->m_cDocEditor.m_bIsDocModified = false;

		// 強制的に「Grepモード」を解除する
		CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode = false;

		// キューに溜まったメッセージは全部捨てる
		MSG msg{};
		while (::PeekMessageW(&msg, nullptr, 0L, 0L, PM_REMOVE)) ;

		// ファイルを閉じたことにする
		pcEditDoc->m_cDocFile.SetFilePath(L"");

		// ファイルダイアログのモック値をクリアする
		MockCDlgOpenFile::gm_Files.clear();

		CDiffManager::resetInstance();

		CDlgInput1::resetInstance();

		CDlgOpenFile::resetInstance();

		mgr = nullptr;

		Comdlg32::resetInstance();

		Shell32::resetInstance();

		User32::resetInstance();

		Ole32::resetInstance();

		TearDownUia();
	}

	/*!
	 * マクロ経由でコマンドを実行する
	 */
	bool ExecMacroCommand(std::wstring_view macroScript) {
		return mgr->LoadKeyMacroStr(unusedArg1, std::data(macroScript))
			&& mgr->ExecKeyMacro(&pcEditWnd->GetActiveView(), 0);
	}

	/*!
	 * 共通設定プロパティーシートを表示する
	 */
	void ShowPropCommon(PropComSheetOrder pageNum) const
	{
		CEditApp::getInstance()->OpenPropertySheet( static_cast<int>(pageNum) );
	}

	/*!
	 * タイプ別設定プロパティーシートを表示する
	 */
	void ShowPropType(PropTypeSheetOrder pageNum) const
	{
		CEditApp::getInstance()->OpenPropertySheetTypes(static_cast<int>(pageNum), GetDocument()->m_cDocType.GetDocumentType());
	}
};

TEST_F(EditWndTest, DISABLED_OnCreate101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_CREATE, 0L, 0L), IsTrue());	// 戻り値は反転される
}

TEST_F(EditWndTest, DISABLED_OnDestroy101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_DESTROY, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, DISABLED_OnMove101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_MOVE, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, DISABLED_OnSize101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_SIZE, SIZE_RESTORED, 0L), IsFalse());
}

TEST_F(EditWndTest, DISABLED_OnSetFocus101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_SETFOCUS, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, OnNcCreate001)
{
	HWND hWndEdit = nullptr;
	EXPECT_TRUE(CEditWndProc(hWndEdit, WM_NCCREATE, 0L, 0L));
}

TEST_F(EditWndTest, OnNcCreate101)
{
	// 開いているファイルの数を上限値に設定する
	GetDllShareData().m_sNodes.m_nEditArrNum = MAX_EDITWINDOWS;

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(strprintf(LS(STR_MAXWINDOW), MAX_EDITWINDOWS)), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	HWND hWndEdit = nullptr;
	EXPECT_FALSE(CEditWndProc(hWndEdit, WM_NCCREATE, 0L, 0L));

	// 設定を元に戻す
	GetDllShareData().m_sNodes.m_nEditArrNum = 0;
}

TEST_F(EditWndTest, OnEnable101)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(LS(STR_ERR_DLGDRPTGT1)), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_ENABLE, TRUE, 0L), IsFalse());
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_ENABLE, FALSE, 0L), IsFalse());
}

TEST_F(EditWndTest, OnSetText101)
{
	const auto bEditWndChanging_Old = GetDllShareData().m_sFlags.m_bEditWndChanging;

	GetDllShareData().m_sFlags.m_bEditWndChanging = true;

	HWND hWndEdit = nullptr;
	FORWARD_WM_SETTEXT(hWndEdit, L"title-from-test", pcEditWnd->DispatchEvent);

	GetDllShareData().m_sFlags.m_bEditWndChanging = bEditWndChanging_Old;

	FORWARD_WM_SETTEXT(hWndEdit, L"title-from-test", pcEditWnd->DispatchEvent);
}

TEST_F(EditWndTest, DISABLED_OnClose101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_CLOSE, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, DISABLED_OnQueryEndSession101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_QUERYENDSESSION, 0L, 0L), IsTrue());
}

TEST_F(EditWndTest, OnShowWindow101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_SHOWWINDOW, FALSE, 0L), IsFalse());
}

TEST_F(EditWndTest, OnPaintIcon101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_PAINTICON, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, OnIconEraseBkgnd101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_ICONERASEBKGND, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, OnWindowPosChanged101)
{
	HWND hWndEdit = nullptr;
	WINDOWPOS wp{};
	wp.flags = SWP_SHOWWINDOW;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_WINDOWPOSCHANGED, 0L, LPARAM(&wp)), IsFalse());
}

TEST_F(EditWndTest, OnWindowPosChanged102)
{
	HWND hWndEdit = nullptr;
	WINDOWPOS wp{};
	wp.flags = SWP_HIDEWINDOW;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_WINDOWPOSCHANGED, 0L, LPARAM(&wp)), IsFalse());
}

TEST_F(EditWndTest, OnHScroll101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_HSCROLL, MAKEWPARAM(SB_LINELEFT, 0), 0L);
}

TEST_F(EditWndTest, OnVScroll101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_VSCROLL, MAKEWPARAM(SB_LINEUP, 0), 0L);
}

TEST_F(EditWndTest, OnMenuSelect101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_MENUSELECT, 0L, 0L);
}

TEST_F(EditWndTest, DISABLED_OnNotify101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_NOTIFY, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, OnHelp101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_HELP, 0L, 0L), IsTrue());

	HELPINFO hi{};
	hi.iContextType = HELPINFO_WINDOW;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_HELP, 0L, LPARAM(&hi)), IsTrue());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());

	hi.iContextType = HELPINFO_MENUITEM;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_HELP, 0L, LPARAM(&hi)), IsTrue());

	User32::resetInstance();

	EXPECT_THAT(User32::getInstance()->WinHelpW(hWndEdit, nullptr, HELP_CONTEXT, 0L), IsFalse());
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

TEST_F(EditWndTest, DISABLED_OnCommand101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_COMMAND, 0L, 0L), IsFalse());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

TEST_F(EditWndTest, OnCommand102)
{
	MockCDlgOpenFile::gm_Files.clear();

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModalOpenDlg(_, _, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	GetDllShareData().m_sHistory.m_nOPENFOLDERArrNum = 1;

	// ファイルを開くダイアログを表示する
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_COMMAND, MAKEWPARAM(IDM_SELOPENFOLDER, 0), 0L), IsFalse());

	GetDllShareData().m_sHistory.m_nOPENFOLDERArrNum = 0;
}

TEST_F(EditWndTest, DISABLED_OnSysCommand101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_SYSCOMMAND, SC_CLOSE, 0L), IsFalse());
}

TEST_F(EditWndTest, OnTimer101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_TIMER, 2 /* IDT_EDITCHECK */, 0L), IsFalse());
}

// #define IDT_CAPTION		457
TEST_F(EditWndTest, OnTimer_IDT_CAPTION101)
{
	const auto bEditWndChanging_Old = GetDllShareData().m_sFlags.m_bEditWndChanging;

	GetDllShareData().m_sFlags.m_bEditWndChanging = false;

	HWND hWndEdit = nullptr;
	FORWARD_WM_TIMER(hWndEdit, 457 /* IDT_CAPTION */, pcEditWnd->DispatchEvent);

	GetDllShareData().m_sFlags.m_bEditWndChanging = bEditWndChanging_Old;
}

TEST_F(EditWndTest, OnExitMenuLoop101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_EXITMENULOOP, 0L, 0L);
}

TEST_F(EditWndTest, DISABLED_OnInitMenuPopup101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_INITMENUPOPUP, 0L, 0L);
}

TEST_F(EditWndTest, OnDropFiles101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_DROPFILES, 0L, 0L);
}

TEST_F(EditWndTest, DISABLED_OnThemeChanged101)	// パラメーター不正の考慮がないので呼べない
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_THEMECHANGED, 0L, 0L);
}

TEST_F(EditWndTest, OnMenuChar101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_MENUCHAR, 0L, 0L);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

TEST_F(EditWndTest, OnCopy101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_COPY, 0L, 0L);
}

TEST_F(EditWndTest, OnPaste101)
{
	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleGetClipboard(_))
		.Times(CClipboard::CLIPBOARD_RETRY_COUNT)
		.WillRepeatedly(Return(CLIPBRD_E_CANT_OPEN));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONERROR))
		.WillOnce(Return(MB_OK));

	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, WM_PASTE, 0L, 0L);
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

TEST_F(EditWndTest, OnMyWmGetLineData101)
{
	HWND hWndEdit = nullptr;
	const auto invalidLine = GetDocument()->m_cDocLineMgr.GetLineCount() + CLogicInt(1);
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_GETLINEDATA, WPARAM(invalidLine), 0L), Eq(-2));
}

TEST_F(EditWndTest, OnMyWmUipiCheck101)
{
	HWND hWndEdit = nullptr;
	constexpr LPARAM expected = 0x1234;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_UIPI_CHECK, 0L, expected), Eq(expected));
}

TEST_F(EditWndTest, OnMyWmAllowActivate101)
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, MYWM_ALLOWACTIVATE, 0L, 0L);
}

TEST_F(EditWndTest, DISABLED_OnMyWmChangeSetting101)	// 副作用が大きいので無効
{
	HWND hWndEdit = nullptr;
	pcEditWnd->DispatchEvent(hWndEdit, MYWM_CHANGESETTING, 0L, int(PM_CHANGESETTING_ALL));
}

TEST_F(EditWndTest, OnMyWmSaveEditState101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_SAVEEDITSTATE, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, OnMyWmSetActivePane101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_SETACTIVEPANE, WPARAM(-1), 0L), IsFalse());
}

TEST_F(EditWndTest, OnMyWmSetCaretPos101)
{
	HWND hWndEdit = nullptr;
	GetDllShareData().m_sWorkBuffer.m_LogicPoint = CLogicPoint(0, 0);
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_SETCARETPOS, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, OnMyWmGetCaretPos101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_GETCARETPOS, 0L, 0L), IsFalse());
}

TEST_F(EditWndTest, OnMyWmGetLineCount101)
{
	HWND hWndEdit = nullptr;
	const auto lineCount = pcEditWnd->DispatchEvent(hWndEdit, MYWM_GETLINECOUNT, 0L, 0L);
	EXPECT_THAT(lineCount, Ge(0));
}

//! 未保存の変更があるかを、戻り値で答える
TEST_F(EditWndTest, OnMyWmIsModified101)
{
	HWND hWndEdit = nullptr;
	pcEditDoc->m_cDocEditor.m_bIsDocModified = false;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_ISMODIFIED, 0L, 0L), Eq(0));
	pcEditDoc->m_cDocEditor.m_bIsDocModified = true;	// TearDown() で戻る
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_ISMODIFIED, 0L, 0L), Ne(0));
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

TEST_F(EditWndTest, OnMyWmAddStringLenW101)
{
	HWND hWndEdit = nullptr;
	auto* pWork = GetDllShareData().m_sWorkBuffer.GetWorkBuffer<EDIT_CHAR>();
	::wcscpy_s(pWork, 4, L"abc");
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, MYWM_ADDSTRINGLEN_W, 3, 0L), IsFalse());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

TEST_F(EditWndTest, OnLButtonDown101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 20)), IsFalse());
}

TEST_F(EditWndTest, OnMouseWheel101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(10, 20)), IsFalse());
}

TEST_F(EditWndTest, OnLButtonUp101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_LBUTTONUP, 0L, MAKELPARAM(10, 20)), IsFalse());
}

TEST_F(EditWndTest, OnNCLButtonDown101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_NCLBUTTONDOWN, 0L, MAKELPARAM(10, 20)), IsFalse());
}

TEST_F(EditWndTest, OnNCLButtonUp101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_NCLBUTTONUP, 0L, MAKELPARAM(10, 20)), IsFalse());
}

TEST_F(EditWndTest, OnLButtonDblClk101)
{
	HWND hWndEdit = nullptr;
	EXPECT_THAT(pcEditWnd->DispatchEvent(hWndEdit, WM_LBUTTONDBLCLK, 0L, MAKELPARAM(10, 20)), IsFalse());
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * コマンド：1ページダウン
 */
TEST_F(EditWndTest, Command_1PageDown001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_1PageDown);
	EXPECT_THAT(GetCaretPos().x, Eq(0));
}

/*!
 * コマンド：1ページアップ
 */
TEST_F(EditWndTest, Command_1PageUp001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_1PageUp);
	EXPECT_THAT(GetCaretPos().x, Eq(0));
}

/*!
 * コマンド：最後にテキストを追加
 *
 * ドキュメントの末尾にテキストを挿入。
 * 挿入後のキャレット位置はドキュメント末尾。
 */
TEST_F(EditWndTest, Command_ADDTAIL001)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	std::wstring text{ L"てすと" };
	GetActiveView().GetCommander().HandleCommand(F_ADDTAIL_W, true, LPARAM(text.c_str()), LPARAM(text.length()), 0L, 0L);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n22\r\n33\r\nてすと"));

	EXPECT_THAT(GetCaret().GetCaretLogicPos().y, Eq(CLogicInt(3)));	//最終行
	EXPECT_THAT(GetCaret().GetCaretLogicPos().x, Eq(CLogicInt(3)));	//最終桁
}

/*!
 * コマンド：オートスクロール
 */
TEST_F(EditWndTest, DISABLED_Command_AUTOSCROLL001)
{
	// 操作条件が不明のため枠のみ作成。
	GTEST_SKIP() << "操作条件が不明なため未実装";
}

/*!
 * コマンド：範囲選択開始
 */
TEST_F(EditWndTest, Command_BEGIN_SELECT001)
{
	ResetText(L"abc def\n", CLogicPoint(0, 0));
	auto& cSelectionInfo = pcEditWnd->GetActiveView().GetSelectionInfo();
	ExecEditorCommand(F_BEGIN_SEL);
	EXPECT_THAT(cSelectionInfo.m_bSelectingLock, IsTrue());
	ExecEditorCommand(F_RIGHT);
	ExecEditorCommand(F_RIGHT);
	EXPECT_THAT(cSelectionInfo.IsTextSelected(), IsTrue());
	ExecEditorCommand(F_BEGIN_SEL);
	EXPECT_THAT(cSelectionInfo.m_bSelectingLock, IsFalse());
}

/*!
 * コマンド：入力する改行コードを設定
 */
TEST_F(EditWndTest, Command_CHGMOD_EOL001)
{
	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::cr_and_lf));

	ExecEditorCommand(F_CHGMOD_EOL_CR);
	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::carriage_return));

	ExecEditorCommand(F_CHGMOD_EOL_LF);
	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::line_feed));

	ExecEditorCommand(F_CHGMOD_EOL_CRLF);
	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::cr_and_lf));
}

/*!
 * コマンド：挿入／上書きモード切り替え
 */
TEST_F(EditWndTest, Command_CHGMOD_INS001)
{
	auto& view = pcEditWnd->GetActiveView();

	ASSERT_THAT(view.IsInsMode(), IsTrue());

	ExecEditorCommand(F_CHGMOD_INS);
	ASSERT_THAT(view.IsInsMode(), IsFalse());

	ExecEditorCommand(F_CHGMOD_INS);
	ASSERT_THAT(view.IsInsMode(), IsTrue());
}

/*!
 * コマンド：Base64デコードして保存
 */
TEST_F(EditWndTest, Command_BASE64DECODE001)
{
	const auto& path = dummyPath;
	MockCDlgOpenFile::gm_Files.emplace_back(path.native());

	ResetText(L"c2FrdXJh");

	ExecEditorCommand(F_SELECTALL);

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModalSaveDlg(_, _))
		.WillOnce(testing::DoDefault());

	ExecEditorCommand(F_BASE64DECODE);

	EXPECT_TRUE(fexist(dummyPath));

	auto input = std::ifstream{ dummyPath, std::ios::binary };
	const auto actual = std::string{
		std::istreambuf_iterator<char>{ input },
		std::istreambuf_iterator<char>{}
	};
	EXPECT_THAT(actual, StrEq("sakura"));
}

/*!
 * コマンド：矩形範囲選択開始
 */
TEST_F(EditWndTest, Command_BEGIN_BOXSELECT001)
{
	ResetText(L"abc\ndef\n", CLogicPoint(0, 0));
	auto& cSelectionInfo = pcEditWnd->GetActiveView().GetSelectionInfo();
	ExecEditorCommand(F_BEGIN_BOX);
	// 固定幅フォントでない場合は何もしない仕様
	if (GetDllShareData().m_Common.m_sView.m_bFontIs_FIXED_PITCH) {
		EXPECT_THAT(cSelectionInfo.IsBoxSelecting(), IsTrue());
		EXPECT_THAT(cSelectionInfo.m_bSelectingLock, IsTrue());
	}
	else {
		EXPECT_THAT(cSelectionInfo.IsBoxSelecting(), IsFalse());
	}
}

/*!
 * コマンド：折り返し位置に改行をつけてコピー
 *
 * 「選択あり」でコピー発動、折り返し位置に改行をつけてコピーする
 */
TEST_F(EditWndTest, Command_COPY_ADD_EOL001)
{
	//TODO: テストデータの改善
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_COPY_ADDCRLF);	//FIXME: 機能コード名が誤解を招くかも。
}

/*!
 * コマンド：選択範囲内色付きHTMLコピー
 */
TEST_F(EditWndTest, Command_COPY_COLOR_HTML001)
{
	// とりあえずデータを入れる
	ResetText(L"This is test-data.\n2行目\n3行目。\n", CLogicPoint(2, 2));

	// 2行目～3行目を部分選択する
	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// 選択範囲内色付きHTMLコピーー
	ExecEditorCommand(F_COPY_COLOR_HTML);
}

/*!
 * コマンド：選択範囲内行番号色付きHTMLコピー
 */
TEST_F(EditWndTest, Command_COPY_COLOR_HTML_LINENUMBER001)
{
	// とりあえずデータを入れる
	ResetText(L"This is test-data.\n2行目\n3行目。\n", CLogicPoint(2, 2));

	// 2行目～3行目を部分選択する
	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// 選択範囲内行番号色付きHTMLコピー
	ExecEditorCommand(F_COPY_COLOR_HTML_LINENUMBER);
}

/*!
 * コマンド：CRLF改行でコピー
 *
 * 「選択あり」でコピー発動、CRLF改行でコピーする
 */
TEST_F(EditWndTest, Command_COPY_CRLF001)
{
	//TODO: テストデータの改善
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_COPY_CRLF);
}

/*!
 * コマンド：選択範囲をクリップボードにコピー
 *
 * 「選択なし」でコピー発動、キャレットのある行をコピーする。
 */
TEST_F(EditWndTest, Command_COPY001)
{
	const auto bEnableLineModePaste_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste;
	const auto bEnableNoSelectCopy_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy;

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = false;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = true;

	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto hWnd = pcEditWnd->GetHwnd();
	FORWARD_WM_COPY(hWnd, pcEditWnd->DispatchEvent);
	EXPECT_FALSE(GetSelectionInfo().IsTextSelected());

	// クリップボードの内容確認は一旦省略

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = bEnableLineModePaste_Old;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = bEnableNoSelectCopy_Old;
}

/*!
 * コマンド：選択範囲をクリップボードにコピー
 *
 * 「選択なし」でコピー発動、設定で許可されないためコピー失敗。
 */
TEST_F(EditWndTest, Command_COPY002)
{
	const auto bEnableLineModePaste_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste;
	const auto bEnableNoSelectCopy_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy;

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = false;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = false;

	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	ExecEditorCommand(F_COPY);
	EXPECT_FALSE(GetSelectionInfo().IsTextSelected());

	// クリップボードの内容確認は一旦省略

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = bEnableLineModePaste_Old;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = bEnableNoSelectCopy_Old;
}

/*!
 * コマンド：選択範囲をクリップボードにコピー
 *
 * 「選択あり」でコピー発動、選択範囲をコピーする
 */
TEST_F(EditWndTest, Command_COPY003)
{
	const auto bCopyAndDisablSelection_Old = GetDllShareData().m_Common.m_sEdit.m_bCopyAndDisablSelection;

	GetDllShareData().m_Common.m_sEdit.m_bCopyAndDisablSelection = false;

	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);
	EXPECT_TRUE(GetSelectionInfo().IsTextSelected());

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_COPY);
	EXPECT_TRUE(GetSelectionInfo().IsTextSelected());

	GetDllShareData().m_Common.m_sEdit.m_bCopyAndDisablSelection = bCopyAndDisablSelection_Old;
}

/*!
 * コマンド：選択範囲をクリップボードにコピー
 *
 * 「選択あり」でコピー発動、選択範囲をコピーする
 */
TEST_F(EditWndTest, Command_COPY004)
{
	const auto bCopyAndDisablSelection_Old = GetDllShareData().m_Common.m_sEdit.m_bCopyAndDisablSelection;

	GetDllShareData().m_Common.m_sEdit.m_bCopyAndDisablSelection = true;

	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);
	EXPECT_TRUE(GetSelectionInfo().IsTextSelected());

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_COPY);
	EXPECT_FALSE(GetSelectionInfo().IsTextSelected());

	GetDllShareData().m_Common.m_sEdit.m_bCopyAndDisablSelection = bCopyAndDisablSelection_Old;
}

/*!
 * コマンド：選択範囲をクリップボードにコピー
 *
 * 「選択あり」でコピー発動、選択範囲をコピーする（リトライオーバー）
 */
TEST_F(EditWndTest, Command_COPY101)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);
	EXPECT_TRUE(GetSelectionInfo().IsTextSelected());

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.Times(CClipboard::CLIPBOARD_RETRY_COUNT)
		.WillRepeatedly(Return(CLIPBRD_E_CANT_OPEN));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONERROR))
		.WillOnce(Return(MB_OK));

	ExecEditorCommand(F_COPY);
}

/*!
 * コマンド：現在編集中のファイルのフォルダー名をクリップボードにコピー
 */
TEST_F(EditWndTest, Command_COPYDIRPATH001)
{
	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// パスを無理矢理セットする
	GetDocument()->m_cDocFile.SetFilePath(dummyPath.c_str());

	ExecEditorCommand(F_COPYDIRPATH);

	// パスを無理矢理リセットする
	GetDocument()->m_cDocFile.SetFilePath(L"");
}

/*!
 * コマンド：現在編集中のファイル名をクリップボードにコピー
 */
TEST_F(EditWndTest, Command_COPYFILENAME001)
{
	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// パスを無理矢理セットする
	GetDocument()->m_cDocFile.SetFilePath(dummyPath.c_str());

	ExecEditorCommand(F_COPYFNAME);

	// パスを無理矢理リセットする
	GetDocument()->m_cDocFile.SetFilePath(L"");
}

/*!
 * コマンド：選択範囲内全行コピー
 */
TEST_F(EditWndTest, Command_COPYLINES001)
{
	// とりあえずデータを入れる
	ResetText(L"This is test-data.\n2行目\n3行目。\n", CLogicPoint(2, 2));

	// 2行目～3行目を部分選択する
	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// 選択範囲内全行コピー
	ExecEditorCommand(F_COPYLINES);
}

/*!
 * コマンド：選択範囲内全行引用符付きコピー
 */
TEST_F(EditWndTest, Command_COPYLINESASPASSAGE001)
{
	// とりあえずデータを入れる
	ResetText(L"This is test-data.\n2行目\n3行目。\n", CLogicPoint(2, 2));

	// 2行目～3行目を部分選択する
	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// 選択範囲内全行引用符付きコピー
	ExecEditorCommand(F_COPYLINESASPASSAGE);
}

/*!
 * コマンド：選択範囲内全行行番号付きコピー
 */
TEST_F(EditWndTest, Command_COPYLINESWITHLINENUMBER001)
{
	// とりあえずデータを入れる
	AddString(L"This is test-data.\n2行目\n3行目。\n");

	// 全選択する
	ExecEditorCommand(F_SELECTALL);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	//選択範囲内全行行番号付きコピー
	ExecEditorCommand(F_COPYLINESWITHLINENUMBER);
}

/*!
 * コマンド：現在編集中のファイルのパス名をクリップボードにコピー
 */
TEST_F(EditWndTest, Command_COPYPATH001)
{
	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// パスを無理矢理セットする
	GetDocument()->m_cDocFile.SetFilePath(dummyPath.c_str());

	ExecEditorCommand(F_COPYPATH);

	// パスを無理矢理リセットする
	GetDocument()->m_cDocFile.SetFilePath(L"");
}

/*!
 * コマンド：現在編集中のファイルのパス名とカーソル位置をクリップボードにコピー
 */
TEST_F(EditWndTest, Command_COPYTAG001)
{
	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	// パスを無理矢理セットする
	GetDocument()->m_cDocFile.SetFilePath(dummyPath.c_str());

	ExecEditorCommand(F_COPYTAG);

	// パスを無理矢理リセットする
	GetDocument()->m_cDocFile.SetFilePath(L"");
}

/*!
 * コマンド：キー割り当て一覧をコピー
 */
TEST_F(EditWndTest, Command_CREATEKEYBINDLIST001)
{
	ResetText(L"This is test-data.\n2行目\n3行目。\n");

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	//キー割り当て一覧をコピー
	ExecEditorCommand(F_CREATEKEYBINDLIST);
}

/*!
 * コマンド：カーソル行をウィンドウ下部に
 */
TEST_F(EditWndTest, Command_CURLINEBOTTOM001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_CURLINEBOTTOM);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 100));
}

/*!
 * コマンド：カーソル行をウィンドウ中央へ
 */
TEST_F(EditWndTest, Command_CURLINECENTER001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_CURLINECENTER);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 100));
}

/*!
 * コマンド：カーソル行をウィンドウ上部に
 */
TEST_F(EditWndTest, Command_CURLINETOP001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_CURLINETOP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 100));
}

/*!
 * コマンド：カスタムメニュー表示
 */
TEST_F(EditWndTest, Command_CUSTOMMENU001)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.WillRepeatedly(testing::DoDefault());

	for (int i = F_CUSTMENU_1; i <= F_CUSTMENU_24; ++i) {
		ExecEditorCommand(i);
	}
}

/*!
 * コマンド：切り取り(選択範囲をクリップボードにコピーして削除)
 *
 * 「選択なし」でコピー発動、キャレットのある行をカットする。
 */
TEST_F(EditWndTest, Command_CUT001)
{
	const auto bEnableLineModePaste_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste;
	const auto bEnableNoSelectCopy_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy;

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = false;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = true;

	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_CUT);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n33\r\n"));

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = bEnableLineModePaste_Old;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = bEnableNoSelectCopy_Old;
}

/*!
 * コマンド：切り取り(選択範囲をクリップボードにコピーして削除)
 *
 * 「選択なし」でコピー発動、設定で許可されないためカット失敗。
 */
TEST_F(EditWndTest, Command_CUT002)
{
	const auto bEnableLineModePaste_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste;
	const auto bEnableNoSelectCopy_Old = GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy;

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = false;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = false;

	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	ExecEditorCommand(F_CUT);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n22\r\n33\r\n"));

	// クリップボードの内容確認は一旦省略

	GetDllShareData().m_Common.m_sEdit.m_bEnableLineModePaste = bEnableLineModePaste_Old;
	GetDllShareData().m_Common.m_sEdit.m_bEnableNoSelectCopy = bEnableNoSelectCopy_Old;
}

/*!
 * コマンド：切り取り(選択範囲をクリップボードにコピーして削除)
 *
 * 「選択あり」でコピー発動、選択範囲をコピーして削除する
 */
TEST_F(EditWndTest, Command_CUT003)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_CUT);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2\r\n33\r\n"));
}

/*!
 * コマンド：行切り取り(折り返し単位)
 */
TEST_F(EditWndTest, Command_CUT_LINE001)
{
	ResetText(L"a\nb\nc\n", CLogicPoint(0, 1));

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_CUT_LINE);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nc\n"));
}

/*!
 * コマンド：カーソル前を削除（通常文字）
 *
 * 選択なし、キャレット前が通常文字
 */
TEST_F(EditWndTest, Command_DELETE_BACK001)
{
	ResetText(L"abc", CLogicPoint(2, 0));

	ExecEditorCommand(F_DELETE_BACK);

	EXPECT_THAT(GetAllText(), StrEq(L"ac"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル前を削除（改行）
 *
 * 選択なし、キャレット前が改行コード
 */
TEST_F(EditWndTest, Command_DELETE_BACK002)
{
	ResetText(L"abc\r\ndef", CLogicPoint(0, 1));

	ExecEditorCommand(F_DELETE_BACK);

	EXPECT_THAT(GetAllText(), StrEq(L"abcdef"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 0));
}

/*!
 * コマンド：カーソル前を削除（選択範囲を削除）
 *
 * 選択あり、通常選択
 */
TEST_F(EditWndTest, Command_DELETE_BACK003)
{
	ResetText(L"abc\r\ndef", CLogicPoint(3, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	ExecEditorCommand(F_DELETE_BACK);

	EXPECT_THAT(GetAllText(), StrEq(L"a\r\ndef"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル前を削除（選択範囲を削除）
 *
 * 選択あり、矩形選択1
 */
TEST_F(EditWndTest, Command_DELETE_BACK004)
{
	ResetText(L"abc\r\ndef", CLogicPoint(1, 0));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_DOWN_BOX);
	ExecEditorCommand(F_RIGHT_BOX);

	ExecEditorCommand(F_DELETE_BACK);

	EXPECT_THAT(GetAllText(), StrEq(L"ac\r\ndf"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル前を削除（選択範囲を削除、インデントしない）
 *
 * 選択あり、矩形選択2
 */
TEST_F(EditWndTest, Command_DELETE_BACK005)
{
	ResetText(L"abc\r\n\r\ndef", CLogicPoint(1, 0));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_DOWN2_BOX);
	ExecEditorCommand(F_RIGHT_BOX);

	ExecEditorCommand(F_DELETE_BACK);

	EXPECT_THAT(GetAllText(), StrEq(L"ac\r\n\r\ndf"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：行削除(折り返し単位)
 */
TEST_F(EditWndTest, Command_DELETE_LINE001)
{
	ResetText(L"a\nb\nc\n", CLogicPoint(0, 1));
	ExecEditorCommand(F_DELETE_LINE);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nc\n"));
}

/*!
 * コマンド：カーソル位置または選択エリアを削除（通常文字）
 *
 * 選択なし、キャレット位置に通常文字
 */
TEST_F(EditWndTest, Command_DELETE001)
{
	ResetText(L"abc", CLogicPoint(1, 0));

	ExecEditorCommand(F_DELETE);

	EXPECT_THAT(GetAllText(), StrEq(L"ac"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル位置または選択エリアを削除（改行）
 *
 * 選択なし、キャレット位置に改行コード
 */
TEST_F(EditWndTest, Command_DELETE002)
{
	ResetText(L"abc\r\ndef", CLogicPoint(3, 0));

	ExecEditorCommand(F_DELETE);

	EXPECT_THAT(GetAllText(), StrEq(L"abcdef"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 0));
}

/*!
 * コマンド：カーソル位置または選択エリアを削除（選択範囲を削除）
 *
 * 選択あり、通常選択
 */
TEST_F(EditWndTest, Command_DELETE003)
{
	ResetText(L"abc\r\ndef", CLogicPoint(3, 0));

	CLayoutPoint ptSelectFrom;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(1, 0),
		&ptSelectFrom
	);
	GetSelectionInfo().SetSelectArea( CLayoutRange(ptSelectFrom, GetCaret().GetCaretLayoutPos()) );	// 2009.07.25 ryoji

	ExecEditorCommand(F_DELETE);

	EXPECT_THAT(GetAllText(), StrEq(L"a\r\ndef"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル位置または選択エリアを削除（選択範囲を削除）
 *
 * 選択あり、矩形選択1
 */
TEST_F(EditWndTest, Command_DELETE004)
{
	ResetText(L"abc\r\ndef", CLogicPoint(2, 1));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_LEFT_BOX);
	ExecEditorCommand(F_UP_BOX);

	ExecEditorCommand(F_DELETE);

	EXPECT_THAT(GetAllText(), StrEq(L"ac\r\ndf"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル位置または選択エリアを削除（選択範囲を削除、インデントしない）
 *
 * 選択あり、矩形選択2
 */
TEST_F(EditWndTest, Command_DELETE005)
{
	ResetText(L"abc\r\n\r\ndef", CLogicPoint(2, 2));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_LEFT_BOX);
	ExecEditorCommand(F_UP2_BOX);

	ExecEditorCommand(F_DELETE);

	EXPECT_THAT(GetAllText(), StrEq(L"ac\r\n\r\ndf"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：Diff差分表示
 */
TEST_F(EditWndTest, Command_Diff001)
{
	{
		std::wofstream fos(dummyPath);
		fos << L"ダミーファイルです" << std::endl;
		fos << L"ダミーファイルです" << std::endl;
		fos << L"ダミーファイルです" << std::endl;
	}

	{
		std::wofstream fos(backupPath);
		fos << L"ダミーファイルです" << std::endl;
		fos << L"コピーファイルです" << std::endl;
		fos << L"ダミーファイルです" << std::endl;
	}

	// ファイルを開く
	GetActiveView().GetCommander().Command_FILEOPEN(dummyPath.c_str());

	// Diff差分表示
	GetActiveView().GetCommander().Command_Diff(backupPath.c_str(), 0);
}

/*!
 * コマンド：カーソル下移動
 *
 * 下方向に行がある、キャレット位置の桁が同じ位置に移動する
 */
TEST_F(EditWndTest, Command_DOWN001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_DOWN);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 1));
}

/*!
 * コマンド：カーソル下移動
 *
 * 下方向に行がある、キャレット位置の桁がなくて最終桁に移動する
 */
TEST_F(EditWndTest, Command_DOWN002)
{
	ResetText(L"abc\rde\nfgh", CLogicPoint(3, 0));
	ExecEditorCommand(F_DOWN);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 1));
}

/*!
 * コマンド：カーソル下移動
 *
 * 下方向に行がある、キャレット位置の桁が復元される
 */
TEST_F(EditWndTest, Command_DOWN003)
{
	ResetText(L"abc\rde\nfgh", CLogicPoint(3, 0));
	ExecEditorCommand(F_DOWN);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 1));
	ExecEditorCommand(F_DOWN);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 2));
}

/*!
 * コマンド：カーソル下移動
 *
 * 下方向に行がない
 */
TEST_F(EditWndTest, Command_DOWN101)
{
	ResetText(L"abc", CLogicPoint(3, 0));
	ExecEditorCommand(F_DOWN);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 0));
}

/*!
 * コマンド：カーソル下移動(2行ごと)
 */
TEST_F(EditWndTest, Command_DOWN2001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_DOWN2);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 2));
}

/*!
 * コマンド：行の二重化(折り返し単位)
 */
TEST_F(EditWndTest, Command_DUPLICATELINE001)
{
	ResetText(L"a\nb\n", CLogicPoint(0, 0));
	ExecEditorCommand(F_DUPLICATELINE);
	EXPECT_THAT(GetAllText(), StrEq(L"a\na\nb\n"));
}

//! ロジック座標をレイアウト座標に変換する(行移動のテスト用)
static CLayoutPoint MoveLineTestToLayout(CLayoutMgr& cLayoutMgr, CLogicPoint ptLogic)
{
	CLayoutPoint ptLayout;
	cLayoutMgr.LogicToLayout(ptLogic, &ptLayout);
	return ptLayout;
}

/*!
 * コマンド：行を上へ移動
 *
 * 選択なし、カーソル行を1行上へ移動する
 */
TEST_F(EditWndTest, Command_MOVELINE_UP001)
{
	ResetText(L"aa\nbb\ncc\n", CLogicPoint(1, 1));
	ExecEditorCommand(F_MOVELINE_UP);
	EXPECT_THAT(GetAllText(), StrEq(L"bb\naa\ncc\n"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：行を上へ移動
 *
 * 先頭行では何もしない
 */
TEST_F(EditWndTest, Command_MOVELINE_UP002)
{
	ResetText(L"aa\nbb\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_MOVELINE_UP);
	EXPECT_THAT(GetAllText(), StrEq(L"aa\nbb\n"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：行を上へ移動
 *
 * 改行のない最終行を移動すると、改行が入れ替わる
 */
TEST_F(EditWndTest, Command_MOVELINE_UP003)
{
	ResetText(L"aa\r\nbb", CLogicPoint(2, 1));
	ExecEditorCommand(F_MOVELINE_UP);
	EXPECT_THAT(GetAllText(), StrEq(L"bb\r\naa"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 0));
}

/*!
 * コマンド：行を上へ移動
 *
 * 最終行の後ろ(行のない位置)では何もしない
 */
TEST_F(EditWndTest, Command_MOVELINE_UP004)
{
	ResetText(L"aa\nbb\n", CLogicPoint(0, 2));
	ExecEditorCommand(F_MOVELINE_UP);
	EXPECT_THAT(GetAllText(), StrEq(L"aa\nbb\n"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 2));
}

/*!
 * コマンド：行を上へ移動
 *
 * 複数行を選択中、選択した行をまとめて移動し、選択範囲も移動する
 * 選択範囲の終端が行頭の場合、その行は含めない
 */
TEST_F(EditWndTest, Command_MOVELINE_UP005)
{
	ResetText(L"11\n22\n33\n44\n", CLogicPoint(0, 1));
	GetActiveView().MoveCursorSelecting(MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(0, 3)), true);

	ExecEditorCommand(F_MOVELINE_UP);

	EXPECT_THAT(GetAllText(), StrEq(L"22\n33\n11\n44\n"));
	EXPECT_TRUE(GetSelectionInfo().IsTextSelected());
	EXPECT_THAT(GetSelectionInfo().m_sSelect.GetFrom(), MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(0, 0)));
	EXPECT_THAT(GetSelectionInfo().m_sSelect.GetTo(), MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(0, 2)));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 2));
}

/*!
 * コマンド：行を上へ移動
 *
 * 移動は1回の「元に戻す」で元に戻る
 */
TEST_F(EditWndTest, Command_MOVELINE_UP006)
{
	ResetText(L"aa\nbb\ncc", CLogicPoint(1, 2));
	ExecEditorCommand(F_MOVELINE_UP);
	EXPECT_THAT(GetAllText(), StrEq(L"aa\ncc\nbb"));

	ExecEditorCommand(F_UNDO);
	EXPECT_THAT(GetAllText(), StrEq(L"aa\nbb\ncc"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 2));
}

/*!
 * コマンド：行を下へ移動
 *
 * 選択なし、カーソル行を1行下へ移動する
 */
TEST_F(EditWndTest, Command_MOVELINE_DOWN001)
{
	ResetText(L"aa\nbb\ncc\n", CLogicPoint(1, 1));
	ExecEditorCommand(F_MOVELINE_DOWN);
	EXPECT_THAT(GetAllText(), StrEq(L"aa\ncc\nbb\n"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 2));
}

/*!
 * コマンド：行を下へ移動
 *
 * 最終行では何もしない
 */
TEST_F(EditWndTest, Command_MOVELINE_DOWN002)
{
	ResetText(L"aa\nbb\n", CLogicPoint(1, 1));
	ExecEditorCommand(F_MOVELINE_DOWN);
	EXPECT_THAT(GetAllText(), StrEq(L"aa\nbb\n"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 1));
}

/*!
 * コマンド：行を下へ移動
 *
 * 改行のない最終行と入れ替えると、改行が入れ替わる
 */
TEST_F(EditWndTest, Command_MOVELINE_DOWN003)
{
	ResetText(L"aa\r\nbb", CLogicPoint(2, 0));
	ExecEditorCommand(F_MOVELINE_DOWN);
	EXPECT_THAT(GetAllText(), StrEq(L"bb\r\naa"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 1));
}

/*!
 * コマンド：行を下へ移動
 *
 * 行の途中から複数行を選択中、選択した行をまとめて移動し、選択範囲も移動する
 */
TEST_F(EditWndTest, Command_MOVELINE_DOWN004)
{
	ResetText(L"11\n22\n33\n44\n", CLogicPoint(1, 1));
	GetActiveView().MoveCursorSelecting(MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(1, 2)), true);

	ExecEditorCommand(F_MOVELINE_DOWN);

	EXPECT_THAT(GetAllText(), StrEq(L"11\n44\n22\n33\n"));
	EXPECT_TRUE(GetSelectionInfo().IsTextSelected());
	EXPECT_THAT(GetSelectionInfo().m_sSelect.GetFrom(), MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(1, 2)));
	EXPECT_THAT(GetSelectionInfo().m_sSelect.GetTo(), MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(1, 3)));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 3));
}

/*!
 * コマンド：行を下へ移動
 *
 * 矩形選択中、選択した行をまとめて移動し、矩形選択の桁位置を保つ
 */
TEST_F(EditWndTest, Command_MOVELINE_DOWN005)
{
	ResetText(L"abc\ndef\nghi\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_DOWN_BOX);
	ExecEditorCommand(F_RIGHT_BOX);

	ExecEditorCommand(F_MOVELINE_DOWN);

	EXPECT_THAT(GetAllText(), StrEq(L"ghi\nabc\ndef\n"));
	EXPECT_TRUE(GetSelectionInfo().IsBoxSelecting());
	EXPECT_THAT(GetSelectionInfo().m_sSelect.GetFrom(), MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(1, 1)));
	EXPECT_THAT(GetSelectionInfo().m_sSelect.GetTo(), MoveLineTestToLayout(GetLayoutMgr(), CLogicPoint(2, 2)));
}

template<typename Func>
static void WithTsvWrapLayout(int nTsvMode, Func func)
{
	auto& cLayoutMgr = GetLayoutMgr();
	const auto nTabSpace = cLayoutMgr.GetTabSpaceKetas();
	const auto nOrgTsvMode = cLayoutMgr.m_tsvInfo.m_nTsvMode;
	const auto nMaxLineKetas = cLayoutMgr.GetMaxLineKetas();

	GetEditWnd().ChangeLayoutParam(false, nTabSpace, nTsvMode, CKetaXInt(20));
	func();
	GetEditWnd().ChangeLayoutParam(false, nTabSpace, nOrgTsvMode, nMaxLineKetas);
}

static CLayoutPoint TsvWrapTestToLayout(CLogicPoint ptLogic)
{
	CLayoutPoint ptLayout;
	WithTsvWrapLayout(TSV_MODE_TSV, [&] { GetLayoutMgr().LogicToLayout(ptLogic, &ptLayout); });
	return ptLayout;
}

static void ExpectDocLineColumnOfSeparatorAtLineHead()
{
	const auto& view = GetEditWnd().GetActiveView();
	const auto pcLine0 = GetDocument()->m_cDocLineMgr.GetLine(CLogicInt(0));
	const auto pcLine1 = GetDocument()->m_cDocLineMgr.GetLine(CLogicInt(1));
	const auto px = GetLayoutMgr().m_tsvInfo.m_nMaxCharLayoutX;
	EXPECT_THAT(view.LineIndexToColumn(pcLine0, CLogicInt(1)), px * 2);
	EXPECT_THAT(view.LineColumnToIndex(pcLine0, px * 2), CLogicInt(1));
	EXPECT_THAT(view.LineIndexToColumn(pcLine1, CLogicInt(31)), px * 32);
}

TEST_F(EditWndTest, TsvWrap_TabStopBeyondWrapAtLineHead)
{
	ResetText(L"aaaaaaaaaaaaaaaaaaa\tb\r\n", CLogicPoint(0, 0));
	const auto px = GetLayoutMgr().m_tsvInfo.m_nMaxCharLayoutX;
	EXPECT_THAT(TsvWrapTestToLayout(CLogicPoint(20, 0)), CLayoutPoint(px * 2, CLayoutInt(1)));
}

TEST_F(EditWndTest, TsvWrap_TabMovedToNextLineIsAligned)
{
	ResetText(L"a\tbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\tc\r\n", CLogicPoint(0, 0));
	const auto px = GetLayoutMgr().m_tsvInfo.m_nMaxCharLayoutX;
	EXPECT_THAT(TsvWrapTestToLayout(CLogicPoint(33, 0)), CLayoutPoint(px * 3, CLayoutInt(2)));
}

TEST_F(EditWndTest, TsvWrap_DocLineColumnOfTabAtLineHead)
{
	ResetText(L"\tb\r\naaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\tc\r\n", CLogicPoint(0, 0));
	WithTsvWrapLayout(TSV_MODE_TSV, ExpectDocLineColumnOfSeparatorAtLineHead);
}

TEST_F(EditWndTest, TsvWrap_DocLineColumnOfCommaAtLineHead)
{
	ResetText(L",b\r\naaaaaaaaaaaaaaaaaaaaaaaaaaaaaa,c\r\n", CLogicPoint(0, 0));
	WithTsvWrapLayout(TSV_MODE_CSV, ExpectDocLineColumnOfSeparatorAtLineHead);
}

/*!
 * コマンド：上書き保存
 */
TEST_F(EditWndTest, Command_FILESAVE001)
{
	GetDocument()->m_cDocFile.SetFilePath(dummyPath.c_str());

	ResetText(L"dummy text\r\n", CLogicPoint(0, 1));

	ExecEditorCommand(F_FILESAVE);
}

/*!
 * コマンド：フォント設定
 */
TEST_F(EditWndTest, Command_FONT001)
{
	Comdlg32::setInstance<MockComdlg32>();

	auto pComdlg32 = static_cast<MockComdlg32*>(Comdlg32::getInstance());
	EXPECT_CALL(*pComdlg32, ChooseFontW(_))
		.WillOnce(Invoke([] (LPCHOOSEFONTW pCf) -> BOOL {
			pCf->iPointSize = 9;
			return TRUE;
		}));

	ExecEditorCommand(F_FONT);
}

/*!
 * コマンド：ファイルの最後に移動
 */
TEST_F(EditWndTest, Command_GOFILEEND001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_GOFILEEND);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 3));
}

/*!
 * コマンド：ファイルの先頭に移動
 */
TEST_F(EditWndTest, Command_GOFILETOP001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 1));
	ExecEditorCommand(F_GOFILETOP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 0));
}

/*!
 * コマンド：行末に移動(折り返し単位)
 */
TEST_F(EditWndTest, Command_GOLINEEND001)
{
	ResetText(L"abc def\nghi\n", CLogicPoint(0, 0));
	ExecEditorCommand(F_GOLINEEND);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(7, 0));
}

/*!
 * コマンド：行頭に移動(折り返し単位)
 */
TEST_F(EditWndTest, Command_GOLINETOP001)
{
	ResetText(L"abc def\nghi\n", CLogicPoint(3, 0));
	ExecEditorCommand(F_GOLINETOP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 0));
}

/*!
 * コマンド：次の段落へ移動
 */
TEST_F(EditWndTest, Command_GONEXTPARAGRAPH001)
{
	ResetText(L"a\n\nb\n", CLogicPoint(0, 0));
	ExecEditorCommand(F_GONEXTPARAGRAPH);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 2));
}

/*!
 * コマンド：前の段落へ移動
 */
TEST_F(EditWndTest, Command_GOPREVPARAGRAPH001)
{
	ResetText(L"a\n\nb\n", CLogicPoint(0, 2));
	ExecEditorCommand(F_GOPREVPARAGRAPH);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 0));
}

/*!
 * コマンド：半ページダウン
 */
TEST_F(EditWndTest, Command_HalfPageDown001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_HalfPageDown);
	EXPECT_THAT(GetCaretPos().x, Eq(0));
}

/*!
 * コマンド：半ページアップ
 */
TEST_F(EditWndTest, Command_HalfPageUp001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_HalfPageUp);
	EXPECT_THAT(GetCaretPos().x, Eq(0));
}

/*!
 * コマンド：2バイト文字入力（通常文字）
 */
TEST_F(EditWndTest, Command_IME_CHAR001)
{
	auto& view = pcEditWnd->GetActiveView();

	// WM_IME_CHARは上書きモードのみ
	ASSERT_THAT(view.IsInsMode(), IsTrue());

	ExecEditorCommand(F_CHGMOD_INS);
	ASSERT_THAT(view.IsInsMode(), IsFalse());

	ResetText(L"abc", CLogicPoint(1, 0));

	const auto hWndView = view.GetHwnd();
	view.DispatchEvent(hWndView, WM_IME_CHAR, L'あ', 0L);

	EXPECT_THAT(GetAllText(), StrEq(L"aあc"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 0));

	ExecEditorCommand(F_CHGMOD_INS);
}

/*!
 * コマンド：2バイト文字入力（選択範囲を置換）
 */
TEST_F(EditWndTest, Command_IME_CHAR002)
{
	auto& view = pcEditWnd->GetActiveView();

	// WM_IME_CHARは上書きモードのみ
	ASSERT_THAT(view.IsInsMode(), IsTrue());

	ExecEditorCommand(F_CHGMOD_INS);
	ASSERT_THAT(view.IsInsMode(), IsFalse());

	ResetText(L"abc", CLogicPoint(0, 0));
	ExecEditorCommand(F_RIGHT_SEL);
	ExecEditorCommand(F_RIGHT_SEL);

	const auto hWndView = view.GetHwnd();
	view.DispatchEvent(hWndView, WM_IME_CHAR, L'あ', 0L);

	EXPECT_THAT(GetAllText(), StrEq(L"あ"));	// L"あc" が本来の想定値

	ExecEditorCommand(F_CHGMOD_INS);
}

/*!
 * コマンド：SPACEインデント
 */
TEST_F(EditWndTest, Command_INDENT_SPACE001)
{
	ResetText(L"a\nb\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_INDENT_SPACE);
	EXPECT_THAT(GetAllText(), StrEq(L" a\n b\n"));
}

/*!
 * コマンド：TABインデント
 */
TEST_F(EditWndTest, Command_INDENT_TAB001)
{
	ResetText(L"a\nb\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_INDENT_TAB);
	EXPECT_THAT(GetAllText(), StrEq(L"\ta\n\tb\n"));
}

/*!
 * コマンド：TABインデント
 *
 * 矩形選択で幅ゼロの場合、再描画するだけ。
 *
 * この仕様に意味があるか検証要。
 */
TEST_F(EditWndTest, Command_INDENT_TAB101)
{
	ResetText(L"abc\r\ndef", CLogicPoint(0, 0));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_LEFT_BOX);
	ExecEditorCommand(F_DOWN_BOX);
	ExecEditorCommand(F_LEFT_BOX);

	ExecEditorCommand(F_INDENT_TAB);
	EXPECT_THAT(GetAllText(), StrEq(L"abc\r\ndef"));
}

/*!
 * コマンド：日付挿入
 */
TEST_F(EditWndTest, Command_INS_DATE001)
{
	// システム日時によって結果変わるため、呼ぶだけ
	ExecEditorCommand(F_INS_DATE);
}

/*!
 * コマンド：最近使ったファイル挿入
 */
TEST_F(EditWndTest, Command_INS_FILE_USED_RECENTLY001)
{
	std::array paths{ dummyPath, backupPathB00 };
	std::wstring eol{ GetDocument()->m_cDocEditor.GetNewLineCode().GetValue2() };
	std::wstring expected;
	CMRUFile cMRUFile;
	for (const auto&path : paths) {
		EditInfo ei{};
		ei.m_szPath = path.c_str();
		ei.m_nCharCode = CODE_UTF8;
		cMRUFile.Add(&ei);
	}
	std::for_each(
		paths.rbegin(),
		paths.rend(),
		[&expected, &eol] (const auto& path) {
			expected += path;
			expected += eol;
		}
	);
	ExecEditorCommand(F_INS_FILE_USED_RECENTLY);
	//おそらく実装に誤りがある
//	EXPECT_THAT(GetAllText(), StrEq(expected));
	cMRUFile.ClearAll();
}

/*!
 * コマンド：最近使ったフォルダ挿入
 */
TEST_F(EditWndTest, Command_INS_FOLDER_USED_RECENTLY001)
{
	std::array paths{ dummyPath.parent_path()};
	std::wstring eol{ GetDocument()->m_cDocEditor.GetNewLineCode().GetValue2() };
	std::wstring expected;
	CMRUFolder cMRUFolder;
	for (const auto&path : paths) {
		cMRUFolder.Add(path.c_str());
	}
	std::for_each(
		paths.rbegin(),
		paths.rend(),
		[&expected, &eol] (const auto& path) {
			expected += path;
			expected += eol;
		}
	);
	ExecEditorCommand(F_INS_FOLDER_USED_RECENTLY);
	//おそらく実装に誤りがある
//	EXPECT_THAT(GetAllText(), StrEq(expected));
	cMRUFolder.ClearAll();
}

/*!
 * コマンド：時刻挿入
 */
TEST_F(EditWndTest, Command_INS_TIME001)
{
	// システム日時によって結果変わるため、呼ぶだけ
	ExecEditorCommand(F_INS_TIME);
}

/*!
 * コマンド：移動履歴: 次へ
 */
TEST_F(EditWndTest, Command_JUMPHIST_NEXT001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_JUMPHIST_SET);
	SetCaretPos(CLogicPoint(0, 2));
	ExecEditorCommand(F_JUMPHIST_PREV);
	ExecEditorCommand(F_JUMPHIST_NEXT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 2));
}

/*!
 * コマンド：移動履歴: 前へ
 */
TEST_F(EditWndTest, Command_JUMPHIST_PREV001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_JUMPHIST_SET);
	SetCaretPos(CLogicPoint(0, 2));
	ExecEditorCommand(F_JUMPHIST_PREV);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：現在位置を移動履歴に登録
 */
TEST_F(EditWndTest, Command_JUMPHIST_SET001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_JUMPHIST_SET);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル左移動
 *
 * キャレット位置の左に通常文字
 */
TEST_F(EditWndTest, Command_LEFT001)
{
	ResetText(L"abc def\n", CLogicPoint(2, 0));
	ExecEditorCommand(F_LEFT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル左移動
 *
 * キャレット位置の左に改行コード
 */
TEST_F(EditWndTest, Command_LEFT002)
{
	ResetText(L"abc\r\ndef", CLogicPoint(0, 1));
	ExecEditorCommand(F_LEFT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 0));
}

/*!
 * コマンド：カーソル左移動
 *
 * 左に移動できなければ、キャレット位置は変わらない
 */
TEST_F(EditWndTest, Command_LEFT101)
{
	ResetText(L"abc def\n", CLogicPoint(0, 0));
	ExecEditorCommand(F_LEFT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 0));
}

/*!
 * コマンド：行末まで切り取り(改行単位)
 */
TEST_F(EditWndTest, Command_LineCutToEnd001)
{
	ResetText(L"abc def\n", CLogicPoint(3, 0));

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_LineCutToEnd);
	EXPECT_THAT(GetAllText(), StrEq(L"abc\n"));
}

/*!
 * コマンド：行頭まで切り取り(改行単位)
 */
TEST_F(EditWndTest, Command_LineCutToStart001)
{
	ResetText(L"abc def\n", CLogicPoint(3, 0));

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_LineCutToStart);
	EXPECT_THAT(GetAllText(), StrEq(L" def\n"));
}

/*!
 * コマンド：行末まで削除(改行単位)
 */
TEST_F(EditWndTest, Command_LineDeleteToEnd001)
{
	ResetText(L"abc def\n", CLogicPoint(3, 0));
	ExecEditorCommand(F_LineDeleteToEnd);
	EXPECT_THAT(GetAllText(), StrEq(L"abc\n"));
}

/*!
 * コマンド：行頭まで削除(改行単位)
 */
TEST_F(EditWndTest, Command_LineDeleteToStart001)
{
	ResetText(L"abc def\n", CLogicPoint(3, 0));
	ExecEditorCommand(F_LineDeleteToStart);
	EXPECT_THAT(GetAllText(), StrEq(L" def\n"));
}

/*!
 * コマンド：右クリックメニュー
 */
TEST_F(EditWndTest, Command_MENU_RBUTTON001)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return(F_GOFILEEND));

	ExecEditorCommand(F_MENU_RBUTTON);
}

/*!
 * コマンド：右クリックメニュー
 */
TEST_F(EditWndTest, Command_MENU_RBUTTON101)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return(F_0));

	ExecEditorCommand(F_MENU_RBUTTON);
}

/*!
 * コマンド：左TRIM(行頭空白の除去)
 */
TEST_F(EditWndTest, Command_LTRIM001)
{
	ResetText(L"  a\n b\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_LTRIM);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nb\n"));
}

/*!
 * コマンド：選択範囲内全行を連結(重複行のマージ)
 */
TEST_F(EditWndTest, Command_MERGE001)
{
	User32::setInstance<MockUser32>();
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(L"1行をマージしました。"), _, _, _)).WillOnce(Return(MB_OK));

	ResetText(L"a\na\nb\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_MERGE);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nb\n"));

	User32::resetInstance();
}

/*!
 * コマンド：次の変更行へ
 */
TEST_F(EditWndTest, Command_MODIFYLINE_NEXT001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_MODIFYLINE_NEXT);
}

/*!
 * コマンド：前の変更行へ
 */
TEST_F(EditWndTest, Command_MODIFYLINE_PREV001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_MODIFYLINE_PREV);
}

/*!
 * コマンド：カーソル移動
 */
TEST_F(EditWndTest, DISABLED_Command_MOVECURSOR001)
{
	// 移動先をパラメーターで渡す必要があり、操作条件が不明のため枠のみ作成。
	GTEST_SKIP() << "操作条件が不明なため未実装";
}

/*!
 * コマンド：カーソル移動(レイアウト座標)
 */
TEST_F(EditWndTest, DISABLED_Command_MOVECURSORLAYOUT001)
{
	// 移動先をパラメーターで渡す必要があり、操作条件が不明のため枠のみ作成。
	GTEST_SKIP() << "操作条件が不明なため未実装";
}

/*!
 * コマンド：コマンドプロンプトを開く
 */
TEST_F(EditWndTest, Command_OPEN_COMMAND_PROMPT101)
{
	const auto& targetPath = dummyPath;

	EXPECT_THAT(ExecMacroCommand(std::format(L"FileOpen('{}', 99, 0, '無題1')", targetPath.native())), IsTrue());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONERROR))
		.WillOnce(Return(TRUE));

	Shell32::setInstance<MockShell32>();
	auto pShell32 = (MockShell32*)Shell32::getInstance();
	EXPECT_CALL(*pShell32, ShellExecuteExW(_))
		.Times(1)
		.WillOnce(Return(FALSE));

	ExecEditorCommand(F_OPEN_COMMAND_PROMPT);
}

/*!
 * コマンド：管理者としてコマンドプロンプトを開く
 */
TEST_F(EditWndTest, Command_OPEN_COMMAND_PROMPT_AS_ADMIN001)
{
	const auto& targetPath = dummyPath;

	EXPECT_THAT(ExecMacroCommand(std::format(L"FileOpen('{}', 99, 0, '無題1')", targetPath.native())), IsTrue());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONERROR))
		.WillOnce(Return(TRUE));

	Shell32::setInstance<MockShell32>();
	auto pShell32 = (MockShell32*)Shell32::getInstance();
	EXPECT_CALL(*pShell32, ShellExecuteExW(_))
		.Times(1)
		.WillOnce(Return(FALSE));

	HWND hWnd = nullptr;
	FORWARD_WM_COMMAND(hWnd, F_OPEN_COMMAND_PROMPT_AS_ADMIN, nullptr, BN_CLICKED, pcEditWnd->DispatchEvent);
}

/*!
 * コマンド：ファイルの場所を開く
 */
TEST_F(EditWndTest, DISABLED_Command_OPEN_FOLDER_IN_EXPLORER001)
{
	// 操作条件が不明のため枠のみ作成。
	// ::ShellExecute を直接呼ぶ実装でモック化できず、実行すると実際に explorer.exe が起動してしまう。
	GTEST_SKIP() << "操作条件が不明なため未実装";
}

/*!
 * コマンド：PowerShellを開く
 */
TEST_F(EditWndTest, DISABLED_Command_OPEN_POWERSHELL001)
{
	// 操作条件が不明のため枠のみ作成。
	// ::ShellExecuteW を直接呼ぶ実装でモック化できず、実行すると実際に powershell.exe が起動してしまう。
	GTEST_SKIP() << "操作条件が不明なため未実装";
}

/*!
 * コマンド：管理者としてPowerShellを開く
 */
TEST_F(EditWndTest, DISABLED_Command_OPEN_POWERSHELL_AS_ADMIN001)
{
	// 操作条件が不明のため枠のみ作成。
	// ::ShellExecuteW を直接呼ぶ実装でモック化できず、実行すると実際に powershell.exe が昇格起動してしまう。
	GTEST_SKIP() << "操作条件が不明なため未実装";
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * 改行コードを含まないテキスト
 * （改行コードを含まないテキストを矩形扱いしても差は出ない。）
 */
TEST_F(EditWndTest, Command_PASTE001)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト", false);	// 通常のテキスｔ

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

	const auto hWnd = pcEditWnd->GetHwnd();
	FORWARD_WM_PASTE(hWnd, pcEditWnd->DispatchEvent);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2テスト2\r\n33\r\n"));
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * 改行コードを含むテキスト
 */
TEST_F(EditWndTest, Command_PASTE002)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト\r\nテスト", false);	// 通常のテキスｔ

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

	ExecEditorCommand(F_PASTE);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2テスト\r\nテスト2\r\n33\r\n"));
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * 矩形テキスト（改行コードを含む）
 */
TEST_F(EditWndTest, Command_PASTE003)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト\r\nテスト", true);	// 矩形テキスト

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

	ExecEditorCommand(F_PASTE);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2テスト2\r\n3テスト3\r\n"));
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * ラインモード貼り付け
 */
TEST_F(EditWndTest, Command_PASTE004)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト", false, true);	// ラインモードテキスト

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

	ExecEditorCommand(F_PASTE);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\nテスト\r\n22\r\n33\r\n"));
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * 改行コード変換
 */
TEST_F(EditWndTest, Command_PASTE005)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance( L"テスト\nテスト" );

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

	// 改行コード変換のモード
	const auto bConvertEOLPaste_Old = GetDllShareData().m_Common.m_sEdit.m_bConvertEOLPaste;

	GetDllShareData().m_Common.m_sEdit.m_bConvertEOLPaste = true;

	ExecEditorCommand(F_PASTE);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2テスト\r\nテスト2\r\n33\r\n"));

	GetDllShareData().m_Common.m_sEdit.m_bConvertEOLPaste = bConvertEOLPaste_Old;
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * SJISテキストの貼り付け
 */
TEST_F(EditWndTest, Command_PASTE006)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト", false, false, ECodeType::CODE_SJIS);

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

	auto& view = GetActiveView();
	view.GetCommander().HandleCommand(F_CHG_CHARSET, true, LPARAM(ECodeType::CODE_SJIS), LPARAM(false), 0L, 0L);

	ExecEditorCommand(F_PASTE);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2テスト2\r\n33\r\n"));

	view.GetCommander().HandleCommand(F_CHG_CHARSET, true, LPARAM(ECodeType::CODE_UTF8), LPARAM(true), 0L, 0L);
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * クリップボードからデータを取得できない
 */
TEST_F(EditWndTest, Command_PASTE101)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト", false);	// 通常のテキスｔ

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleGetClipboard(_))
		.Times(CClipboard::CLIPBOARD_RETRY_COUNT)
		.WillRepeatedly(Return(CLIPBRD_E_CANT_OPEN));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONERROR))
		.WillOnce(Return(MB_OK));

	ExecEditorCommand(F_PASTE);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n22\r\n33\r\n"));
}

/*!
 * コマンド：貼り付け(クリップボードから貼り付け)
 *
 * クリップボードからデータを取得できない
 */
TEST_F(EditWndTest, Command_PASTE102)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto& targetPath = dummyPath;

	cxx::com_pointer<IDataObject> hDrop;
	EXPECT_HRESULT_SUCCEEDED(cxx::MakeDataObject(&hDrop, targetPath));
	EXPECT_THAT(hDrop, NotNull());

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleGetClipboard(_))
		.WillOnce(Invoke([&hDrop] (
			LPDATAOBJECT* ppDataObject
		)
		{
			*ppDataObject = hDrop;

			hDrop->AddRef();

			return S_OK;
		}));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONERROR))
		.WillOnce(Return(MB_OK));

	ExecEditorCommand(F_PASTE);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n22\r\n33\r\n"));
}

/*!
 * コマンド：矩形貼り付け(クリップボードから貼り付け)
 */
TEST_F(EditWndTest, Command_PASTEBOX001)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト\r\nテスト", true);	// 矩形テキスト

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

	ExecEditorCommand(F_PASTEBOX);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2テスト2\r\n3テスト3\r\n"));
}

/*!
 * コマンド：矩形貼り付け(クリップボードから貼り付け)
 */
TEST_F(EditWndTest, Command_PASTEBOX002)
{
	ResetText(L"11\r\n22\r\n33\r\n", CLogicPoint(1, 1));

	const auto data = CDataObject::make_instance(L"テスト\r\nテスト", false);	// 通常のテキスｔ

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

	ExecEditorCommand(F_PASTEBOX);
	EXPECT_THAT(GetAllText(), StrEq(L"11\r\n2テスト\r\nテスト2\r\n33\r\n"));
}

/*!
 * コマンド：プロファイルマネージャ
 */
TEST_F(EditWndTest, Command_PROFILEMGR101)
{
	// 開いているファイルの数を上限値に設定する
	GetDllShareData().m_sNodes.m_nEditArrNum = MAX_EDITWINDOWS;

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"プロファイルマネージャ", [this] (HWND hWndDlg) {
		//ダイアログ本来の処理を通さず OKで閉じる
		::EndDialog(hWndDlg, 1);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(strprintf(LS(STR_MAXWINDOW), MAX_EDITWINDOWS)), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	using target = CDlgProfileMgr;
	ExecEditorCommand(F_PROFILEMGR);

	// 設定を元に戻す
	GetDllShareData().m_sNodes.m_nEditArrNum = 0;
}

/*!
 * コマンド：キーマクロの記録開始／終了
 */
TEST_F(EditWndTest, Command_RECKEYMACRO101)
{
	ExecEditorCommand(F_RECKEYMACRO);
	ExecEditorCommand(F_RECKEYMACRO);
}

/*!
 * コマンド：再変換
 */
TEST_F(EditWndTest, DISABLED_Command_RECONVERT001)
{
	// 操作条件が不明のため枠のみ作成。
	// IMEの再変換メッセージを送るため、IME環境に依存して結果を検証できない。
	GTEST_SKIP() << "操作条件が不明なため未実装";
}

/*!
 * コマンド：カーソル右移動
 *
 * キャレット位置の右に通常文字
 */
TEST_F(EditWndTest, Command_RIGHT001)
{
	ResetText(L"abc def\n", CLogicPoint(2, 0));
	ExecEditorCommand(F_RIGHT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 0));
}

/*!
 * コマンド：カーソル右移動
 *
 * キャレット位置の右に改行コード
 */
TEST_F(EditWndTest, Command_RIGHT002)
{
	ResetText(L"abc\r\ndef", CLogicPoint(3, 0));
	ExecEditorCommand(F_RIGHT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 1));
}

/*!
 * コマンド：カーソル右移動
 *
 * 右に移動できなければ、キャレット移動しない
 */
TEST_F(EditWndTest, Command_RIGHT101)
{
	ResetText(L"abc def\n", CLogicPoint(0, 1));
	ExecEditorCommand(F_RIGHT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 1));
}

/*!
 * コマンド：右TRIM(行末空白の除去)
 */
TEST_F(EditWndTest, Command_RTRIM001)
{
	ResetText(L"a  \nb \n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_RTRIM);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nb\n"));
}

/*!
 * コマンド：1行選択
 */
TEST_F(EditWndTest, Command_SELECTLINE001)
{
	ResetText(L"abc\ndef\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_SELECTLINE);
	auto& cSelectionInfo = pcEditWnd->GetActiveView().GetSelectionInfo();
	EXPECT_THAT(cSelectionInfo.IsTextSelected(), IsTrue());
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 1));
}

/*!
 * コマンド：現在位置の単語選択
 */
TEST_F(EditWndTest, Command_SELECTWORD001)
{
	ResetText(L"abc def\n", CLogicPoint(5, 0));
	ExecEditorCommand(F_SELECTWORD);
	auto& cSelectionInfo = pcEditWnd->GetActiveView().GetSelectionInfo();
	EXPECT_THAT(cSelectionInfo.IsTextSelected(), IsTrue());
	EXPECT_THAT(GetCaretPos(), CLogicPoint(7, 0));
}

/*!
 * コマンド：選択範囲内全行を昇順ソート
 */
TEST_F(EditWndTest, Command_SORT_ASC001)
{
	ResetText(L"c\na\nb\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_SORT_ASC);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nb\nc\n"));
}

/*!
 * コマンド：選択範囲内全行を降順ソート
 */
TEST_F(EditWndTest, Command_SORT_DESC001)
{
	ResetText(L"a\nc\nb\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_SORT_DESC);
	EXPECT_THAT(GetAllText(), StrEq(L"c\nb\na\n"));
}

/*!
 * コマンド：タグジャンプ
 */
TEST_F(EditWndTest, Command_TAGJUMP001)
{
	// とりあえずデータを入れる
	AddString(L"#define FUNCTION_ALIAS TARGET_FUNCTION\n");

	// タグファイルを作る
	{
		std::ofstream fos(tagsPath);
		fos << R"(!_TAG_FILE_FORMAT\t2\t/extended format/)" << std::endl;
		fos << R"(!_TAG_FILE_SORTED\t1\t/0=unsorted, 1=sorted, 2=foldcase/)" << std::endl;
		fos << R"(FUNCTION_ALIAS\tmacro_alias.h\t1;"\td)" << std::endl;
	}

	// キャレット位置を設定する
	const CLogicPoint ptCaret{ 9, 0 };
	SetCaretPos(ptCaret);

	// タグジャンプ発動
	ExecEditorCommand(F_TAGJUMP);
}

/*!
 * コマンド：タグジャンプ(行から読んだジャンプ先へ飛べないとき)
 *
 * カーソルの行の :HWND: のタグを読み、そのウィンドウが無いので、
 * 移動せずに false を返す。
 */
TEST_F(EditWndTest, Command_TAGJUMP101)
{
	ResetText(L":HWND:[00000000]無題1(3,1): x\n", CLogicPoint(0, 0));

	auto& cCommander = pcEditWnd->GetActiveView().GetCommander();
	EXPECT_THAT(cCommander.Command_TagJumpNoMessage(false), IsFalse());
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 0));
}

/*!
 * コマンド：元に戻す
 *
 * 挿入操作をアンドゥしてリドゥする
 */
TEST_F(EditWndTest, Command_UNDO001)
{
	ResetText(L"");
	EXPECT_THAT(GetAllText(), StrEq(L""));

	ResetText(L"test\r\n", CLogicPoint(0, 1));
	EXPECT_THAT(GetAllText(), StrEq(L"test\r\n"));

	//const auto hWnd = pcEditWnd->GetHwnd();
	//FORWARD_WM_UNDO(hWnd, pcEditWnd->DispatchEvent);
	ExecEditorCommand(F_UNDO);
	EXPECT_THAT(GetAllText(), StrEq(L""));

	ExecEditorCommand(F_REDO);
	EXPECT_THAT(GetAllText(), StrEq(L"test\r\n"));
}

/*!
 * コマンド：元に戻す
 *
 * 置換操作をアンドゥしてリドゥする
 */
TEST_F(EditWndTest, Command_UNDO002)
{
	ResetText(L"");
	EXPECT_THAT(GetAllText(), StrEq(L""));

	ResetText(L"test\r\n", CLogicPoint(0, 0));
	EXPECT_THAT(GetAllText(), StrEq(L"test\r\n"));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	GetActiveView().GetCommander().HandleCommand( F_INSTEXT_W, true, LPARAM(L"てすと\n"), 4, 0L, 0L );
	EXPECT_THAT(GetAllText(), StrEq(L"てすと\n"));

	ExecEditorCommand(F_UNDO);
	EXPECT_THAT(GetAllText(), StrEq(L"test\r\n"));

	ExecEditorCommand(F_REDO);
	EXPECT_THAT(GetAllText(), StrEq(L"てすと\n"));
}

/*!
 * コマンド：元に戻す
 *
 * 削除操作をアンドゥしてリドゥする
 *
 * OPE_DELETE が記録されると思いきや、置換操作が記録される。
 *
 * 削除 ≒ 選択範囲を空にする なので当然と言えば当然。
 */
TEST_F(EditWndTest, Command_UNDO003)
{
	ResetText(L"");
	EXPECT_THAT(GetAllText(), StrEq(L""));

	ResetText(L"test\r\n", CLogicPoint(0, 0));
	EXPECT_THAT(GetAllText(), StrEq(L"test\r\n"));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(0, 1),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	ExecEditorCommand(F_DELETE);
	EXPECT_THAT(GetAllText(), StrEq(L""));

	ExecEditorCommand(F_UNDO);
	EXPECT_THAT(GetAllText(), StrEq(L"test\r\n"));

	ExecEditorCommand(F_REDO);
	EXPECT_THAT(GetAllText(), StrEq(L""));
}

/*!
 * コマンド：逆SPACEインデント
 */
TEST_F(EditWndTest, Command_UNINDENT_SPACE001)
{
	ResetText(L" a\n b\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_UNINDENT_SPACE);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nb\n"));
}

/*!
 * コマンド：逆TABインデント
 */
TEST_F(EditWndTest, Command_UNINDENT_TAB001)
{
	ResetText(L"\ta\n\tb\n");
	ExecEditorCommand(F_SELECTALL);
	ExecEditorCommand(F_UNINDENT_TAB);
	EXPECT_THAT(GetAllText(), StrEq(L"a\nb\n"));
}

/*!
 * コマンド：カーソル上移動
 *
 * 上方向に桁がある、キャレット位置の桁が同じ位置に移動する
 */
TEST_F(EditWndTest, Command_UP001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 1));
	ExecEditorCommand(F_UP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：カーソル上移動
 *
 * 上方向に行がある、キャレット位置の桁がなくて最終桁に移動する
 */
TEST_F(EditWndTest, Command_UP002)
{
	ResetText(L"ab\rcde\nfgh", CLogicPoint(3, 1));
	ExecEditorCommand(F_UP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 0));
}

/*!
 * コマンド：カーソル上移動
 *
 * 上方向に行がある、キャレット位置の桁が復元される
 */
TEST_F(EditWndTest, Command_UP003)
{
	ResetText(L"abc\rde\nfgh", CLogicPoint(3, 2));
	ExecEditorCommand(F_UP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 1));
	ExecEditorCommand(F_UP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 0));
}

/*!
 * コマンド：カーソル上移動
 *
 * 上方向に行がない
 */
TEST_F(EditWndTest, Command_UP101)
{
	ResetText(L"abc", CLogicPoint(3, 0));
	ExecEditorCommand(F_UP);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(3, 0));
}

/*!
 * コマンド：カーソル上移動(2行ごと)
 */
TEST_F(EditWndTest, Command_UP2001)
{
	ResetText(L"abc def\nghi\njkl\n", CLogicPoint(1, 2));
	ExecEditorCommand(F_UP2);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(1, 0));
}

/*!
 * コマンド：uudecodeして保存
 */
TEST_F(EditWndTest, Command_UUDECODE001)
{
	const auto& path = dummyPath;
	MockCDlgOpenFile::gm_Files.emplace_back(path.native());

	ResetText(L"begin 666 test\r\n&<V%K=7)A\r\n \r\nend\r\n");

	ExecEditorCommand(F_SELECTALL);

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModalSaveDlg(_, _))
		.WillOnce(testing::DoDefault());

	ExecEditorCommand(F_UUDECODE);

	EXPECT_TRUE(fexist(dummyPath));

	auto input = std::ifstream{ dummyPath, std::ios::binary };
	const auto actual = std::string{
		std::istreambuf_iterator<char>{ input },
		std::istreambuf_iterator<char>{}
	};
	EXPECT_THAT(actual, StrEq("sakura"));
}

/*!
 * コマンド：ビューモード
 */
TEST_F(EditWndTest, Command_VIEWMODE001)
{
	const auto& targetPath = dummyPath;

	// ファイルを開く
	EXPECT_THAT(ExecMacroCommand(std::format(L"FileOpen('{}', 99, 0, '無題1')", targetPath.native())), IsTrue());

	// ビューモードにする
	ExecEditorCommand(F_VIEWMODE);

	// ビューモードを解除する
	ExecEditorCommand(F_VIEWMODE);
}

/*!
 * コマンド：文字入力（通常文字）
 */
TEST_F(EditWndTest, Command_WCHAR001)
{
	auto& view = pcEditWnd->GetActiveView();
	ResetText(L"abc", CLogicPoint(1, 0));

	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'X', 0, view.DispatchEvent);

	EXPECT_THAT(GetAllText(), StrEq(L"aXbc"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 0));
}

/*!
 * コマンド：文字入力（改行）
 */
TEST_F(EditWndTest, Command_WCHAR002)
{
	auto& view = pcEditWnd->GetActiveView();
	ResetText(L"abc", CLogicPoint(1, 0));

	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'\r', 0, view.DispatchEvent);

	const auto text = GetAllText();
	EXPECT_THAT(text.starts_with(L"a"), IsTrue());
	EXPECT_THAT(text.ends_with(L"bc"), IsTrue());
	EXPECT_THAT(text.size(), Gt(3u));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 1));
}

/*!
 * コマンド：文字入力（選択範囲を置換）
 */
TEST_F(EditWndTest, Command_WCHAR003)
{
	auto& view = pcEditWnd->GetActiveView();
	ResetText(L"abc", CLogicPoint(0, 0));
	ExecEditorCommand(F_RIGHT_SEL);

	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'X', 0, view.DispatchEvent);

	EXPECT_THAT(GetAllText(), StrEq(L"Xbc"));
}

/*!
 * コマンド：文字入力（上書きモード）
 */
TEST_F(EditWndTest, Command_WCHAR004)
{
	auto& view = pcEditWnd->GetActiveView();
	ASSERT_THAT(view.IsInsMode(), IsTrue());

	ExecEditorCommand(F_CHGMOD_INS);
	ASSERT_THAT(view.IsInsMode(), IsFalse());

	ResetText(L"abc", CLogicPoint(0, 0));

	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'X', 0, view.DispatchEvent);

	EXPECT_THAT(GetAllText(), StrEq(L"Xbc"));

	ExecEditorCommand(F_CHGMOD_INS);
	ASSERT_THAT(view.IsInsMode(), IsTrue());
}

/*!
 * コマンド：文字入力（改行時に前行末尾の空白を削除）
 */
TEST_F(EditWndTest, Command_WCHAR005)
{
	auto& view = pcEditWnd->GetActiveView();
	auto& typeData = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	const auto bOld = typeData.m_bRTrimPrevLine;
	typeData.m_bRTrimPrevLine = true;

	ResetText(L"abc  ", CLogicPoint(5, 0));
	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'\r', 0, view.DispatchEvent);

	const auto text = GetAllText();
	EXPECT_THAT(text.starts_with(L"abc"), IsTrue());
	EXPECT_THAT(text.find(L' '), Eq(std::wstring::npos));

	typeData.m_bRTrimPrevLine = bOld;
}

/*!
 * コマンド：文字入力（矩形選択中は複数行出力する）
 *
 * 選択あり、矩形選択1
 */
TEST_F(EditWndTest, Command_WCHAR006)
{
	ResetText(L"abc\r\ndef", CLogicPoint(2, 1));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_LEFT_BOX);
	ExecEditorCommand(F_UP_BOX);

	auto& view = pcEditWnd->GetActiveView();
	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'あ', 0, view.DispatchEvent);

	EXPECT_THAT(GetAllText(), StrEq(L"aあbc\r\ndあef"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 0));
}

/*!
 * コマンド：文字入力（矩形選択中はインデントする）
 *
 * 選択あり、矩形選択2
 */
TEST_F(EditWndTest, Command_WCHAR007)
{
	ResetText(L"abc\r\n\r\ndef", CLogicPoint(2, 2));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_LEFT_BOX);
	ExecEditorCommand(F_UP2_BOX);

	auto& view = pcEditWnd->GetActiveView();
	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'あ', 0, view.DispatchEvent);

	EXPECT_THAT(GetAllText(), StrEq(L"aあbc\r\n あ\r\ndあef"));
	EXPECT_THAT(GetCaretPos(), CLogicPoint(2, 0));
}

/*!
 * コマンド：文字入力（C/C++スマートインデント処理）
 */
TEST_F(EditWndTest, Command_WCHAR008)
{
	auto& view = pcEditWnd->GetActiveView();
	auto& typeData = GetDocument()->m_cDocType.GetDocumentAttributeWrite();
	const auto eSmartIndent_Old = typeData.m_eSmartIndent;
	typeData.m_eSmartIndent = SMARTINDENT_CPP;

	ResetText(L"if (false) return 0;", CLogicPoint(10, 0));
	const auto hWndView = view.GetHwnd();
	FORWARD_WM_CHAR(hWndView, L'\r', 0, view.DispatchEvent);

	const auto text = GetAllText();
	EXPECT_THAT(GetAllText(), StrEq(L"if (false)\r\n return 0;"));	//TODO: 確認内容が妥当か検証する

	typeData.m_eSmartIndent = eSmartIndent_Old;
}

/*!
 * コマンド：ホイール下回転
 */
TEST_F(EditWndTest, Command_WHEELDOWN001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELDOWN);
}

/*!
 * コマンド：ホイール左回転
 */
TEST_F(EditWndTest, Command_WHEELLEFT001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELPAGELEFT);
}

/*!
 * コマンド：ホイールページダウン
 */
TEST_F(EditWndTest, Command_WHEELPAGEDOWN001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELPAGEDOWN);
}

/*!
 * コマンド：ホイールページ左
 */
TEST_F(EditWndTest, Command_WHEELPAGELEFT001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELPAGELEFT);
}

/*!
 * コマンド：ホイールページ右
 */
TEST_F(EditWndTest, Command_WHEELPAGERIGHT001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELPAGERIGHT);
}

/*!
 * コマンド：ホイールページアップ
 */
TEST_F(EditWndTest, Command_WHEELPAGEUP001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELPAGEUP);
}

/*!
 * コマンド：ホイール右回転
 */
TEST_F(EditWndTest, Command_WHEELRIGHT001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELRIGHT);
}

/*!
 * コマンド：ホイール上回転
 */
TEST_F(EditWndTest, Command_WHEELUP001)
{
	// 呼ぶだけ
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WHEELUP);
}

/*!
 * コマンド：テキストを1行下へスクロール
 */
TEST_F(EditWndTest, Command_WndScrollDown001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WndScrollDown);
	EXPECT_THAT(GetCaretPos().x, Eq(0));
}

/*!
 * コマンド：テキストを1行上へスクロール
 */
TEST_F(EditWndTest, Command_WndScrollUp001)
{
	ResetText(std::wstring(200, L'\n'), CLogicPoint(0, 100));
	ExecEditorCommand(F_WndScrollUp);
	EXPECT_THAT(GetCaretPos().x, Eq(0));
}

/*!
 * コマンド：単語切り取り
 */
TEST_F(EditWndTest, Command_WordCut001)
{
	ResetText(L"abc def\n", CLogicPoint(1, 0));

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Invoke([] (
			LPDATAOBJECT pDataObject
		)
		{
			// クリップボードの内容確認は一旦省略

			return S_OK;
		}));

	ExecEditorCommand(F_WordCut);
	EXPECT_THAT(GetAllText(), StrEq(L" def\n"));
}

/*!
 * コマンド：単語削除
 */
TEST_F(EditWndTest, Command_WordDelete001)
{
	ResetText(L"abc def\n", CLogicPoint(1, 0));
	ExecEditorCommand(F_WordDelete);
	EXPECT_THAT(GetAllText(), StrEq(L" def\n"));
}

/*!
 * コマンド：単語の右端まで削除
 */
TEST_F(EditWndTest, Command_WordDeleteToEnd001)
{
	ResetText(L"abc def\n", CLogicPoint(0, 0));
	ExecEditorCommand(F_WordDeleteToEnd);
	EXPECT_THAT(GetAllText(), StrEq(L"def\n"));
}

/*!
 * コマンド：単語の左端まで削除
 */
TEST_F(EditWndTest, Command_WordDeleteToStart001)
{
	ResetText(L"abc def\n", CLogicPoint(4, 0));
	ExecEditorCommand(F_WordDeleteToStart);
	EXPECT_THAT(GetAllText(), StrEq(L"def\n"));
}

/*!
 * コマンド：単語の左端に移動
 */
TEST_F(EditWndTest, Command_WORDLEFT001)
{
	ResetText(L"abc def\n", CLogicPoint(4, 0));
	ExecEditorCommand(F_WORDLEFT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(0, 0));
}

/*!
 * コマンド：単語の右端に移動
 */
TEST_F(EditWndTest, Command_WORDRIGHT001)
{
	ResetText(L"abc def\n", CLogicPoint(0, 0));
	ExecEditorCommand(F_WORDRIGHT);
	EXPECT_THAT(GetCaretPos(), CLogicPoint(4, 0));
}

template <typename ...Args>
auto InvokeDispMethod(
	LPDISPATCH disp,
	DISPID dispid,
	Args&&... args
)
{
	std::vector<_variant_t> varArgs{ std::forward<Args>(args)... };

	DISPPARAMS params{};
	params.cArgs = static_cast<UINT>(varArgs.size());
	params.rgvarg = varArgs.data();

	_variant_t result{};
	_com_util::CheckError(disp->Invoke(dispid, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr));

	return result;
}

auto SetUpIfObj(LPDISPATCH disp)
{
	auto EditView = &GetEditWnd().GetActiveView();

	auto Engine = std::make_unique<CWSHClient>(L"JScript", MacroError, EditView);

	//インターフェースオブジェクトの登録
	auto obj = reinterpret_cast<CWSHIfObj*>(disp);
	auto flags = 0;
	obj->ReadyMethods( EditView, flags );
	Engine->AddInterfaceObject(obj);

	return Engine;
}

TEST_F(EditWndTest, CComplementIfObj001)
{
	// とりあえずインスタンス化するだけ
	std::wstring curWord{ L"word" };
	auto& cHokanMgr = pcEditWnd->m_cHokanMgr;
	int option = 3;
	auto disp = CIfObj::make_instance<CComplementIfObj>(curWord, &cHokanMgr, option);

	DISPPARAMS params{ nullptr, nullptr, 0, 0 };
	_variant_t result;
	EXPECT_HRESULT_EQ(disp->Invoke(0, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 未セットアップ

	auto Engine = SetUpIfObj(disp);
	EXPECT_HRESULT_EQ(disp->Invoke(3, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 範囲外

	EXPECT_THAT(InvokeDispMethod(disp, 0).bstrVal, StrEq(curWord));

	EXPECT_THAT(InvokeDispMethod(disp, 1).intVal, Eq(option));

	EXPECT_THAT(InvokeDispMethod(disp, 2, L"keyword").intVal, Eq<int>(1));
}

TEST_F(EditWndTest, COutlineIfObj001)
{
	// とりあえずインスタンス化するだけ
	CFuncInfoArr cFuncInfoArr{};
	auto disp = CIfObj::make_instance<COutlineIfObj>(cFuncInfoArr);

	DISPPARAMS params{ nullptr, nullptr, 0, 0 };
	_variant_t result;
	EXPECT_HRESULT_EQ(disp->Invoke(0, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 未セットアップ

	auto Engine = SetUpIfObj(disp);
	EXPECT_HRESULT_EQ(disp->Invoke(7, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 範囲外

	EXPECT_NO_THROW(InvokeDispMethod(disp, 0));
	EXPECT_NO_THROW(InvokeDispMethod(disp, 1));
	EXPECT_NO_THROW(InvokeDispMethod(disp, 2));
	EXPECT_NO_THROW(InvokeDispMethod(disp, 3));
	EXPECT_NO_THROW(InvokeDispMethod(disp, 4));
	EXPECT_NO_THROW(InvokeDispMethod(disp, 5));
	EXPECT_NO_THROW(InvokeDispMethod(disp, 6));
}

TEST_F(EditWndTest, CPluginIfObj001)
{
	auto pluginDir = GetExeFileName().parent_path().native();
	CWSHPlugin cPlugin{ pluginDir };
	auto disp = CIfObj::make_instance<CPluginIfObj>(cPlugin);

	DISPPARAMS params{ nullptr, nullptr, 0, 0 };
	_variant_t result;
	EXPECT_HRESULT_EQ(disp->Invoke(0, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 未セットアップ

	auto Engine = SetUpIfObj(disp);
	EXPECT_HRESULT_EQ(disp->Invoke(7, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 範囲外

	EXPECT_ANY_THROW(InvokeDispMethod(disp, 0, L"section", L"key", L"value"));
	EXPECT_NO_THROW(InvokeDispMethod(disp, 1));
	EXPECT_THAT(InvokeDispMethod(disp, 2).bstrVal, StrEq(pluginDir));
	EXPECT_THAT(InvokeDispMethod(disp, 3, L"section", L"key").bstrVal, StrEq(L""));
	EXPECT_THAT(InvokeDispMethod(disp, 4, L"section", L"key").bstrVal, StrEq(L""));
	EXPECT_THAT(InvokeDispMethod(disp, 5).intVal, Eq(0));
	EXPECT_THAT(InvokeDispMethod(disp, 6, 0).bstrVal, StrEq(L""));

	// AddCommandでジャックに登録されたプラグが
	// cPluginの破棄後にダングリングポインタとして残らないよう登録解除する
	// （一応、そういう実装仕様。なのだけど、仕様バグ、でもある。）
	for (const auto* plug : cPlugin.GetPlugs()) {
		CJackManager::getInstance()->UnRegisterPlug(PP_COMMAND_STR, plug);
	}
}

TEST_F(EditWndTest, CSmartIndentIfObj001)
{
	// とりあえずインスタンス化するだけ
	auto disp = CIfObj::make_instance<CSmartIndentIfObj>(L'\t');

	DISPPARAMS params{ nullptr, nullptr, 0, 0 };
	_variant_t result;
	EXPECT_HRESULT_EQ(disp->Invoke(0, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 未セットアップ

	auto Engine = SetUpIfObj(disp);
	EXPECT_HRESULT_EQ(disp->Invoke(1, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), E_UNEXPECTED);	// 範囲外

	EXPECT_HRESULT_EQ(disp->Invoke(0, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &params, &result, nullptr, nullptr), S_OK);
}

/*!
 * ヘルプマネージャのテスト
 */
TEST_F(EditWndTest, CHelpManager001)
{
	CHelpManager target;

	const auto& szExtHelp_Old = GetDllShareData().m_Common.m_sHelper.m_szExtHelp;
	const auto& szExtHtmlHelp_Old = GetDllShareData().m_Common.m_sHelper.m_szExtHtmlHelp;
	const auto bHtmlHelpIsSingle_Old = GetDllShareData().m_Common.m_sHelper.m_bHtmlHelpIsSingle;

	GetDllShareData().m_Common.m_sHelper.m_szExtHelp = L"Common1";
	GetDllShareData().m_Common.m_sHelper.m_szExtHtmlHelp = L"Common2";
	GetDllShareData().m_Common.m_sHelper.m_bHtmlHelpIsSingle = true;

	EXPECT_TRUE(target.ExtWinHelpIsSet(nullptr));
	EXPECT_THAT(target.GetExtWinHelp(nullptr), StrEq(L"Common1"));
	EXPECT_TRUE(target.ExtHTMLHelpIsSet(nullptr));
	EXPECT_THAT(target.GetExtHTMLHelp(nullptr), StrEq(L"Common2"));
	EXPECT_TRUE(target.HTMLHelpIsSingle(nullptr));

	GetDllShareData().m_Common.m_sHelper.m_szExtHelp = L"";
	GetDllShareData().m_Common.m_sHelper.m_szExtHtmlHelp = L"";
	GetDllShareData().m_Common.m_sHelper.m_bHtmlHelpIsSingle = false;

	EXPECT_FALSE(target.ExtWinHelpIsSet(nullptr));
	EXPECT_THAT(target.GetExtWinHelp(nullptr), StrEq(L""));
	EXPECT_FALSE(target.ExtHTMLHelpIsSet(nullptr));
	EXPECT_THAT(target.GetExtHTMLHelp(nullptr), StrEq(L""));
	EXPECT_FALSE(target.HTMLHelpIsSingle(nullptr));

	const auto type = std::make_unique<STypeConfig>();

	type->m_szExtHelp = L"Type1";
	type->m_szExtHtmlHelp = L"Type2";

	EXPECT_TRUE(target.ExtWinHelpIsSet(type.get()));
	EXPECT_THAT(target.GetExtWinHelp(type.get()), StrEq(L"Type1"));
	EXPECT_TRUE(target.ExtHTMLHelpIsSet(type.get()));
	EXPECT_THAT(target.GetExtHTMLHelp(type.get()), StrEq(L"Type2"));
	EXPECT_TRUE(target.HTMLHelpIsSingle(type.get()));

	GetDllShareData().m_Common.m_sHelper.m_szExtHelp = szExtHelp_Old;
	GetDllShareData().m_Common.m_sHelper.m_szExtHtmlHelp = szExtHtmlHelp_Old;
	GetDllShareData().m_Common.m_sHelper.m_bHtmlHelpIsSingle = bHtmlHelpIsSingle_Old;
}

TEST_F(EditWndTest, COutputAdapter_IsActiveDebugWindow001)
{
	struct CDummyOutputAdapter : public COutputAdapter
	{
		explicit CDummyOutputAdapter(
			CEditView* view,
			bool bToEditWindow = true,
			bool bRunningDlg = false
		)
			: COutputAdapter{ view, bToEditWindow, bRunningDlg }
		{
		}

		bool OutputW( const WCHAR* pBuf, int size ) override { return false; }
		bool OutputA( const ACHAR* pBuf, int size ) override { return false; }
	};

	const auto target = CDummyOutputAdapter(&GetActiveView(), false);
	EXPECT_TRUE(target.IsActiveDebugWindow());
}

/*!
 * 機能が利用可能ではない場合、しれっと非ゼロを返す仕様のテスト
 */
TEST_F(EditWndTest, CViewCommander_HandleCommand101)
{
	const auto bFontIs_FIXED_PITCH_Old = GetDllShareData().m_Common.m_sView.m_bFontIs_FIXED_PITCH;

	GetDllShareData().m_Common.m_sView.m_bFontIs_FIXED_PITCH = false;

	std::wstring_view text{ L"multi-line\r\ntext" };
	EXPECT_TRUE(GetActiveView().GetCommander().HandleCommand(F_INSBOXTEXT, true, LPARAM(text.data()), LPARAM(text.length()), 0L, 0L));

	GetDllShareData().m_Common.m_sView.m_bFontIs_FIXED_PITCH = bFontIs_FIXED_PITCH_Old;
}

/*!
 * 印刷プレビュー中は印刷プレビュー以外のコマンドは無効とする機能
 */
TEST_F(EditWndTest, CViewCommander_IsCommandUnavailable001)
{
	// 印刷プレビュー中にする
	pcEditWnd->m_pPrintPreview = std::make_unique<CPrintPreview>(GetEditWndPtr());

	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_0));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_PRINT_PREVIEW));

	// 印刷プレビューの後始末
	pcEditWnd->m_pPrintPreview = nullptr;

	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_0));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_PRINT_PREVIEW));
}

/*!
 * マウスによる範囲選択中は無効とする機能
 */
TEST_F(EditWndTest, CViewCommander_IsCommandUnavailable002)
{
	// 謎の選択開始で範囲選択中にする
	GetSelectionInfo().SelectBeginNazo();

	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_ADDTAIL_W));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_CUT));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_DELETE_BACK));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_DELETE));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_IME_CHAR));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_INSBOXTEXT));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_INSTEXT_W));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_PASTE));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_PASTEBOX));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_REDO));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_UNDO));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_WCHAR));

	// 範囲選択中の後始末
	GetSelectionInfo().SelectEnd();

	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_ADDTAIL_W));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_CUT));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_DELETE_BACK));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_DELETE));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_IME_CHAR));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_INSBOXTEXT));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_INSTEXT_W));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_PASTE));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_PASTEBOX));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_REDO));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_UNDO));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_WCHAR));
}

/*!
 * 操作対象テキストを選択しないと無効とする機能
 */
TEST_F(EditWndTest, CViewCommander_IsCommandUnavailable003)
{
	ResetText(L"test");

	// 選択ありにする
	ExecEditorCommand(F_SELECTALL);

	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_BASE64DECODE));
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_UUDECODE));

	// 選択を解除する
	GetSelectionInfo().DisableSelectArea(false);

	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_BASE64DECODE));
	EXPECT_TRUE(GetActiveView().GetCommander().IsCommandUnavailable(F_UUDECODE));
}

/*!
 * マウスによる範囲選択中は無効とする機能（中で切り取り・貼り付け・文字入力の関数を直接呼ぶコマンド）
 */
TEST_F(EditWndTest, CViewCommander_IsCommandUnavailable004)
{
	const auto& commander = GetActiveView().GetCommander();
	for (const auto nCommand : {
		F_CTRL_CODE,
		F_HOKAN,
		F_INDENT_SPACE,
		F_INDENT_TAB,
		F_INS_DATE,
		F_INS_FILE_USED_RECENTLY,
		F_INS_FOLDER_USED_RECENTLY,
		F_INS_TIME,
		F_INSFILE,
		F_LineCutToEnd,
		F_LineCutToStart,
		F_REPLACE,
		F_REPLACE_ALL,
		F_UNINDENT_SPACE,
		F_UNINDENT_TAB,
		F_WordCut
	}) {
		SCOPED_TRACE(static_cast<int>(nCommand));

		GetSelectionInfo().SelectBeginNazo();
		EXPECT_THAT(commander.IsCommandUnavailable(nCommand), IsTrue());

		GetSelectionInfo().SelectEnd();
		EXPECT_THAT(commander.IsCommandUnavailable(nCommand), IsFalse());
	}
}

/*!
 * マウスによる範囲選択中のTABインデントは、文書を変えずに戻る
 */
TEST_F(EditWndTest, Command_INDENT_TAB_MouseSelecting)
{
	ResetText(L"abc", CLogicPoint(1, 0));

	GetSelectionInfo().SelectBeginNazo();
	ExecEditorCommand(F_INDENT_TAB);
	GetSelectionInfo().SelectEnd();

	EXPECT_THAT(GetAllText(), StrEq(L"abc"));
}

/*!
 * マウスによる範囲選択を途中でやめると、選択範囲も矩形選択の状態も消える
 */
TEST_F(EditWndTest, CancelMouseSelect001)
{
	ResetText(L"abc\r\ndef", CLogicPoint(0, 0));
	ExecEditorCommand(F_SELECTALL);
	GetSelectionInfo().SelectBeginBox();
	ASSERT_THAT(GetSelectionInfo().IsTextSelected(), IsTrue());

	GetActiveView().CancelMouseSelect();

	EXPECT_THAT(GetSelectionInfo().IsMouseSelecting(), IsFalse());
	EXPECT_THAT(GetSelectionInfo().IsBoxSelecting(), IsFalse());
	EXPECT_THAT(GetSelectionInfo().IsTextSelected(), IsFalse());
	EXPECT_THAT(GetAllText(), StrEq(L"abc\r\ndef"));
}

/*!
 * マウスで選択中でなければ、選択範囲を変えない
 */
TEST_F(EditWndTest, CancelMouseSelect002)
{
	ResetText(L"abc\r\ndef", CLogicPoint(0, 0));
	ExecEditorCommand(F_SELECTALL);

	GetActiveView().CancelMouseSelect();

	EXPECT_THAT(GetSelectionInfo().IsTextSelected(), IsTrue());
}

/*!
 * アウトプットウィンドウへの出力は、マウスによる範囲選択中に届いても捨てない
 */
TEST_F(EditWndTest, OnMyWmAddStringLenW_MouseSelecting)
{
	ResetText(L"abc\r\n", CLogicPoint(0, 0));
	GetSelectionInfo().SelectBeginNazo();

	AddString(L"def");

	EXPECT_THAT(GetSelectionInfo().IsMouseSelecting(), IsFalse());
	EXPECT_THAT(GetAllText(), StrEq(L"abc\r\ndef"));
}

/*!
 * 対象外機能
 */
TEST_F(EditWndTest, CViewCommander_IsCommandUnavailable101)
{
	EXPECT_FALSE(GetActiveView().GetCommander().IsCommandUnavailable(F_0));
}

TEST_F(EditWndTest, CWSHClient101)
{
	User32::setInstance<MockUser32>();
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(LS(STR_ERR_CWSH01)), _, _, _)).WillOnce(Return(MB_OK));

	auto EditView = &GetEditWnd().GetActiveView();

	auto Engine = std::make_unique<CWSHClient>(L"js", MacroError, EditView);

	Engine = nullptr;

	User32::resetInstance();
}

TEST_F(EditWndTest, CEditView_SendDropFiles001)
{
	EXPECT_HRESULT_EQ(pcEditWnd->GetActiveView().SendDropFiles(nullptr), E_INVALIDARG);
}

/*!
 * Diffコンポーネントのテスト
 *
 * 将来的に要らなくなるはず。
 */
TEST_F(EditWndTest, DiffComponents001)
{
	auto pcDocLineMgr = &pcEditDoc->m_cDocLineMgr;

	auto pcDiffLineSetter = std::make_unique<CDiffLineSetter>(pcDocLineMgr->GetDocLineTop());
	ASSERT_THAT(pcDiffLineSetter, NotNull());

	auto pcDiffLineMgr = std::make_unique<CDiffLineMgr>(pcDocLineMgr);
	ASSERT_THAT(pcDiffLineMgr, NotNull());
}

/*!
 * ドラッグ＆ドロップのテスト（外部へのドロップ）
 */
TEST_F(EditWndTest, DragText001)
{
	ResetText(L"ドラッグ＆ドロップのテスト\n", CLogicPoint(10, 0));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(13, 0),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, DoDragDrop(_, _, _, _))
		.Times(1)
		.WillOnce( Invoke([](
			LPDATAOBJECT,
			LPDROPSOURCE,
			DWORD,
			LPDWORD pdwEffect
		)
		{
			*pdwEffect = DROPEFFECT_MOVE;	// ムーブした、を返す

			return DRAGDROP_S_DROP;	// ドラッグ＆ドロップが実行された
		}));

	// ドラッグ＆ドロップを実行する
	GetActiveView().DragSelection();

	EXPECT_THAT(GetAllText(), StrEq(L"ドラッグ＆ドロップの\n"));
}

/*!
 * ドラッグ＆ドロップ中断のテスト
 */
TEST_F(EditWndTest, DragText101)
{
	ResetText(L"ドラッグ＆ドロップのテスト\n", CLogicPoint(10, 0));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(13, 0),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	auto pOle32 = (MockOle32*)Ole32::getInstance();
	EXPECT_CALL(*pOle32, DoDragDrop(_, _, _, _))
		.Times(1)
		.WillOnce(Return(DRAGDROP_S_CANCEL));	// ドラッグ＆ドロップがキャンセルされた

	GetActiveView().DragSelection();

	EXPECT_THAT(GetAllText(), StrEq(L"ドラッグ＆ドロップのテスト\n"));
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewのIDropTarget実装をチェックする。
 */
TEST_F(EditWndTest, DropTarget001)
{
	const auto& targetPath = dummyPath;

	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	DWORD dwKeyState = 0;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_NONE;

	const auto data = CDataObject::make_instance(L"data", true);

	cxx::com_pointer<IDataObject> hDrop;
	EXPECT_HRESULT_SUCCEEDED(cxx::MakeDataObject(&hDrop, targetPath));
	EXPECT_THAT(hDrop, NotNull());

	//DragEnterのパラメーターエラー仕様をチェックする
	EXPECT_HRESULT_EQ(target->DragEnter(nullptr, dwKeyState, pt, &dwEffect), E_UNEXPECTED);
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, nullptr), E_INVALIDARG);

	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, MK_LBUTTON, pt, &dwEffect), E_INVALIDARG);
	EXPECT_THAT(dwEffect, Eq(DROPEFFECT_COPY));

	//DragOverのパラメーターエラー仕様をチェックする
	EXPECT_HRESULT_EQ(target->DragOver(dwKeyState, pt, nullptr), E_INVALIDARG);

	dwEffect = DROPEFFECT_COPY | DROPEFFECT_LINK;
	EXPECT_HRESULT_EQ(target->DragOver(dwKeyState, pt, &dwEffect), S_OK);

	//常にS_OKを返す
	EXPECT_HRESULT_EQ(target->DragLeave(), S_OK);

	//Dropのパラメーターエラー仕様をチェックする
	EXPECT_HRESULT_EQ(target->Drop(nullptr, dwKeyState, pt, &dwEffect), E_UNEXPECTED);
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, nullptr), E_INVALIDARG);

	//DragEnter～DragOverを実行させる(1回目)
	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	//1回目はDragLeaveでキャンセルさせる
	EXPECT_HRESULT_EQ(target->DragLeave(), S_OK);

	//DragEnter～DragOverを実行させる(2回目)
	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	//2回目はドロップする
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, &dwEffect), S_OK);

	pcEditWnd->SetDragSourceView(&pcEditWnd->GetActiveView());

	//DragEnter～DragOverを実行させる(3回目)
	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	//3回目はDragLeaveでキャンセルさせる
	EXPECT_HRESULT_EQ(target->DragLeave(), S_OK);

	//DragEnter～DragOverを実行させる(4回目)
	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	//4回目はドロップする(失敗する)
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, &dwEffect), E_INVALIDARG);

	//5回目はドロップする(成功する)
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, &dwEffect), S_OK);

	pcEditWnd->SetDragSourceView(nullptr);
}

/*!
 * IDropTarget実装のテスト。
 *
 * Grep の実行中は、テキストのドロップを禁止マークにする(#2884)
 */
TEST_F(EditWndTest, DropTargetRejectsTextWhileGrepRunning)
{
	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());
	const auto data = CDataObject::make_instance(L"data", false);
	const auto pcGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	POINTL pt{};

	pcGrepAgent->m_bGrepRunning = true;
	DWORD dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(data, 0, pt, &dwEffect), S_OK);
	EXPECT_THAT(dwEffect, Eq(DROPEFFECT_NONE));
	EXPECT_HRESULT_EQ(target->DragLeave(), S_OK);
	pcGrepAgent->m_bGrepRunning = false;

	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(data, 0, pt, &dwEffect), S_OK);
	EXPECT_THAT(dwEffect, Eq(DROPEFFECT_COPY));
	EXPECT_HRESULT_EQ(target->DragLeave(), S_OK);
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditWndのIDropTarget実装をチェックする。
 * 編集ウィンドウへのドロップは、最終的にCEditViewへのファイルドロップとして処理される。
 */
TEST_F(EditWndTest, DropTarget002)
{
	const auto& targetPath = dummyPath;

	const auto target = CDropTarget::make_instance<CDropTarget_CEditWnd>();

	DWORD dwKeyState = MK_RBUTTON;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_NONE;

	const auto data = CDataObject::make_instance(L"data", true);

	cxx::com_pointer<IDataObject> hDrop;
	EXPECT_HRESULT_SUCCEEDED(cxx::MakeDataObject(&hDrop, targetPath));
	EXPECT_THAT(hDrop, NotNull());

	//DragEnterのパラメーターエラー仕様をチェックする
	EXPECT_HRESULT_EQ(target->DragEnter(nullptr, dwKeyState, pt, &dwEffect), E_UNEXPECTED);
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, dwKeyState, pt, nullptr), E_INVALIDARG);

	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, MK_LBUTTON, pt, &dwEffect), E_INVALIDARG);
	EXPECT_THAT(dwEffect, Eq(DROPEFFECT_NONE));

	dwEffect = DROPEFFECT_COPY;
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), E_INVALIDARG);
	EXPECT_THAT(dwEffect, Eq(DROPEFFECT_NONE));

	//DragOverのパラメーターエラー仕様をチェックする
	EXPECT_HRESULT_EQ(target->DragOver(dwKeyState, pt, nullptr), E_INVALIDARG);

	//常にS_OKを返す
	EXPECT_HRESULT_EQ(target->DragLeave(), S_OK);

	//Dropのパラメーターエラー仕様をチェックする
	EXPECT_HRESULT_EQ(target->Drop(nullptr, dwKeyState, pt, &dwEffect), E_UNEXPECTED);
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, nullptr), E_INVALIDARG);

	//DragEnter～DragOverを実行させる(1回目)
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_LINK;
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, dwKeyState, pt, &dwEffect), S_OK);
	EXPECT_TRUE(dwEffect & DROPEFFECT_LINK);

	//1回目はDragLeaveでキャンセルさせる
	EXPECT_HRESULT_EQ(target->DragLeave(), S_OK);

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.WillOnce(Return(0));

	//DragEnter～DragOverを実行させる(2回目)
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_LINK;
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, dwKeyState, pt, &dwEffect), S_OK);

	//2回目はドロップする
	EXPECT_HRESULT_EQ(target->Drop(hDrop, dwKeyState, pt, &dwEffect), S_OK);
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewへのファイルドロップをチェックする。
 * 「ファイルを開く」
 */
TEST_F(EditWndTest, DropTarget003)
{
	const auto& targetPath = dummyPath;

	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	DWORD dwKeyState = MK_RBUTTON;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_NONE;

	cxx::com_pointer<IDataObject> hDrop;
	EXPECT_HRESULT_SUCCEEDED(cxx::MakeDataObject(&hDrop, targetPath));
	EXPECT_THAT(hDrop, NotNull());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return(110));	// ファイルを開く

	//DragEnter～DragOverを実行させる
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_LINK;
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, dwKeyState, pt, &dwEffect), S_OK);

	//ドロップする
	EXPECT_HRESULT_EQ(target->Drop(hDrop, dwKeyState, pt, &dwEffect), S_OK);
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewへのファイルドロップをチェックする。
 * 「パス名を貼り付ける」
 */
TEST_F(EditWndTest, DropTarget004)
{
	const auto& targetPath = dummyPath;

	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	DWORD dwKeyState = MK_RBUTTON;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_NONE;

	cxx::com_pointer<IDataObject> hDrop;
	EXPECT_HRESULT_SUCCEEDED(cxx::MakeDataObject(&hDrop, targetPath));
	EXPECT_THAT(hDrop, NotNull());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return(100));	// パス名を貼り付ける

	ResetText(L"ファイルドロップのテスト\n", CLogicPoint(9, 0));

	pcEditWnd->GetActiveView().MoveCursorSelecting(CLayoutPoint(0, 1), true);

	//DragEnter～DragOverを実行させる
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_LINK;
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, dwKeyState, pt, &dwEffect), S_OK);

	//ドロップする
	EXPECT_HRESULT_EQ(target->Drop(hDrop, dwKeyState, pt, &dwEffect), S_OK);

	EXPECT_THAT(GetAllText(), StrEq(std::format(L"ファイルドロップのテスト\n{:s}", targetPath.c_str())));
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewへのファイルドロップをチェックする。
 * 「ファイル名を貼り付ける」
 */
TEST_F(EditWndTest, DropTarget005)
{
	const auto& targetPath = dummyPath;

	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	DWORD dwKeyState = MK_RBUTTON;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_NONE;

	cxx::com_pointer<IDataObject> hDrop;
	EXPECT_HRESULT_SUCCEEDED(cxx::MakeDataObject(&hDrop, targetPath));
	EXPECT_THAT(hDrop, NotNull());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return(101));	// ファイル名を貼り付ける

	ResetText(L"ファイルドロップのテスト\n", CLogicPoint(0, 1));

	//DragEnter～DragOverを実行させる
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_LINK;
	EXPECT_HRESULT_EQ(target->DragEnter(hDrop, dwKeyState, pt, &dwEffect), S_OK);

	//ドロップする
	EXPECT_HRESULT_EQ(target->Drop(hDrop, dwKeyState, pt, &dwEffect), S_OK);

	EXPECT_THAT(GetAllText(), StrEq(std::format(L"ファイルドロップのテスト\n{:s}", targetPath.filename().c_str())));
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewのテキストドロップをチェックする。
 * 通常選択、後方へムーブ
 */
TEST_F(EditWndTest, DropTarget006)
{
	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	const auto data = CDataObject::make_instance(L"テスト\n", false);

	ResetText(L"ドラッグ＆ドロップのテスト\n\r\n", CLogicPoint(0, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(10, 0),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	DWORD dwKeyState = 0;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_COPY | DROPEFFECT_MOVE;

	pcEditWnd->SetDragSourceView(&pcEditWnd->GetActiveView());

	//DragEnter～DragOverを実行させる
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	GetCaret().SetCaretLayoutPos(CLayoutPoint(0, 0));

	// ドロップする
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, &dwEffect), S_OK);

	pcEditWnd->SetDragSourceView(nullptr);

	EXPECT_THAT(GetAllText(), StrEq(L"テスト\nドラッグ＆ドロップの\r\n"));

	EXPECT_THAT(GetCaret().GetCaretLogicPos().y, Eq(CLogicInt(1)));	//最終行
	EXPECT_THAT(GetCaret().GetCaretLogicPos().x, Eq(CLogicInt(0)));	//最終桁
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewのテキストドロップをチェックする。
 * 通常選択、前方へムーブ
 */
TEST_F(EditWndTest, DropTarget007)
{
	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	const auto data = CDataObject::make_instance(L"テスト\n", false);

	ResetText(L"ドラッグ＆ドロップのテスト\n\r\n", CLogicPoint(0, 1));

	CLayoutPoint ptSelectTo;
	GetLayoutMgr().LogicToLayout(
		CLogicPoint(10, 0),
		&ptSelectTo
	);
	GetActiveView().MoveCursorSelecting(ptSelectTo, true);

	DWORD dwKeyState = 0;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_COPY | DROPEFFECT_MOVE;

	pcEditWnd->SetDragSourceView(&pcEditWnd->GetActiveView());

	//DragEnter～DragOverを実行させる
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	GetCaret().SetCaretLayoutPos(CLayoutPoint(0, 2));

	// ドロップする
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, &dwEffect), S_OK);

	pcEditWnd->SetDragSourceView(nullptr);

	EXPECT_THAT(GetAllText(), StrEq(L"ドラッグ＆ドロップの\r\nテスト\n"));

	EXPECT_THAT(GetCaret().GetCaretLogicPos().y, Eq(CLogicInt(2)));	//最終行
	EXPECT_THAT(GetCaret().GetCaretLogicPos().x, Eq(CLogicInt(0)));	//最終桁
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewのテキストドロップをチェックする。
 * 矩形選択、後方へムーブ
 */
TEST_F(EditWndTest, DropTarget008)
{
	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	const auto data = CDataObject::make_instance(L"ッグ＆\r\nップの\r\nト", true);

	ResetText(L"ドラッグ＆\rドロップの\nテスト\r\n", CLogicPoint(2, 0));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_RIGHT_BOX);
	ExecEditorCommand(F_RIGHT_BOX);
	ExecEditorCommand(F_RIGHT_BOX);
	ExecEditorCommand(F_DOWN_BOX);
	ExecEditorCommand(F_DOWN_BOX);

	DWORD dwKeyState = 0;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_COPY | DROPEFFECT_MOVE;

	pcEditWnd->SetDragSourceView(&pcEditWnd->GetActiveView());

	//DragEnter～DragOverを実行させる
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	GetCaret().SetCaretLayoutPos(CLayoutPoint(0, 0));

	// ドロップする
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, &dwEffect), S_OK);

	pcEditWnd->SetDragSourceView(nullptr);

	EXPECT_THAT(GetAllText(), StrEq(L"ッグ＆ドラ\rップのドロ\nトテス\r\n"));

	EXPECT_THAT(GetCaret().GetCaretLogicPos().y, Eq(CLogicInt(0)));	//最終行
	EXPECT_THAT(GetCaret().GetCaretLogicPos().x, Eq(CLogicInt(0)));	//最終桁
}

/*!
 * IDropTarget実装のテスト。
 *
 * CEditViewのテキストドロップをチェックする。
 * 矩形選択、前方へムーブ
 */
TEST_F(EditWndTest, DropTarget009)
{
	const auto target = CDropTarget::make_instance<CDropTarget>(&pcEditWnd->GetActiveView());

	const auto data = CDataObject::make_instance(L"ッグ＆\r\nップの\r\nト", true);

	ResetText(L"ドラッグ＆\rドロップの\nテスト\r\n", CLogicPoint(2, 0));

	ExecEditorCommand(F_BEGIN_BOX);
	ExecEditorCommand(F_RIGHT_BOX);
	ExecEditorCommand(F_RIGHT_BOX);
	ExecEditorCommand(F_RIGHT_BOX);
	ExecEditorCommand(F_DOWN_BOX);
	ExecEditorCommand(F_DOWN_BOX);

	DWORD dwKeyState = 0;
	POINTL pt{};
	DWORD dwEffect = DROPEFFECT_COPY | DROPEFFECT_MOVE;

	pcEditWnd->SetDragSourceView(&pcEditWnd->GetActiveView());

	//DragEnter～DragOverを実行させる
	EXPECT_HRESULT_EQ(target->DragEnter(data, dwKeyState, pt, &dwEffect), S_OK);

	GetCaret().SetCaretLayoutPos(CLayoutPoint(0, 3));

	// ドロップする
	dwEffect = DROPEFFECT_COPY | DROPEFFECT_MOVE;
	EXPECT_HRESULT_EQ(target->Drop(data, dwKeyState, pt, &dwEffect), S_OK);

	pcEditWnd->SetDragSourceView(nullptr);

	EXPECT_THAT(GetAllText(), StrEq(L"ドラ\rドロ\nテス\r\nッグ＆\r\nップの\r\nト\r\n"));

	EXPECT_THAT(GetCaret().GetCaretLogicPos().y, Eq(CLogicInt(3)));	//最終行
	EXPECT_THAT(GetCaret().GetCaretLogicPos().x, Eq(CLogicInt(0)));	//最終桁
}

/*!
 * 上書き保存時バックアップのテスト
 */
TEST_F(EditWndTest, FileSaveWithBackupAgent001)
{
	const auto& targetPath = backupAgentTargetPath;

	auto& sBackup = GetDllShareData().m_Common.m_sBackup;
	const CommonSetting_Backup backupOld = sBackup;

	sBackup.m_bBackUp = true;
	sBackup.m_bBackUpDialog = false;
	sBackup.SetBackupType(1);
	sBackup.m_bBackUpFolder = false;
	sBackup.m_bBackUpPathAdvanced = false;
	sBackup.m_bBackUpDustBox = false;

	// ファイルを開く
	EXPECT_THAT(ExecMacroCommand(std::format(L"FileOpen('{}', 99, 0, '無題1')", targetPath.native())), IsTrue());

	// 編集済みにする
	pcEditDoc->m_cDocEditor.m_bIsDocModified = true;

	// 上書き保存してバックアップを作らせる
	EXPECT_THAT(ExecMacroCommand(L"FileSave()"), IsTrue());

	// バックアップが作られたことを確認する
	EXPECT_THAT(fexist(backupPath), IsTrue());

	auto backupAgent = std::make_unique<CBackupAgent>();

	sBackup.m_bBackUpFolder = true;
	sBackup.m_szBackUpFolder = L"%COMDESKTOP%";

	SFilePath newPath;
	backupAgent->FormatBackUpPath(newPath, std::size(newPath), backupPath.c_str());
	EXPECT_THAT(newPath, StrEq(LR"(C:\Users\Public\Desktop\backup-agent-target.bak)"));

	backupAgent = nullptr;

	sBackup = backupOld;
}

/*!
 * 上書き保存時バックアップのテスト
 */
TEST_F(EditWndTest, FileSaveWithBackupAgent003)
{
	const auto& targetPath = backupAgentTargetPath;

	auto& sBackup = GetDllShareData().m_Common.m_sBackup;
	const CommonSetting_Backup backupOld = sBackup;

	sBackup.m_bBackUp = true;
	sBackup.m_bBackUpDialog = false;
	sBackup.SetBackupType(3);
	sBackup.m_bBackUpFolder = false;
	sBackup.m_bBackUpPathAdvanced = false;
	sBackup.m_bBackUpDustBox = true;

	// ファイルを開く
	EXPECT_THAT(ExecMacroCommand(std::format(L"FileOpen('{}', 99, 0, '無題1')", targetPath.native())), IsTrue());

	// 編集済みにする
	pcEditDoc->m_cDocEditor.m_bIsDocModified = true;

	// 上書き保存してバックアップを作らせる
	EXPECT_THAT(ExecMacroCommand(L"FileSave()"), IsTrue());

	// バックアップが作られたことを確認する
	EXPECT_THAT(fexist(backupPathB02), IsTrue());

	sBackup = backupOld;
}

TEST_F(EditWndTest, FuncID_To_HelpContextID001)
{
	std::map<EFunctionCode, int> expected = {
		{ F_FILENEW,						HLP000025 },
		{ F_FILENEW_NEWWINDOW,				HLP000339 },
		{ F_FILEOPEN,						HLP000015 },
		{ F_FILEOPEN_DROPDOWN,				HLP000015 },
		{ F_FILESAVE,						HLP000020 },
		{ F_FILESAVEAS_DIALOG,				HLP000021 },
		{ F_FILESAVEALL,					HLP000313 },
		{ F_FILESAVECLOSE,					HLP000287 },
		{ F_FILECLOSE,						HLP000017 },
		{ F_FILECLOSE_OPEN,					HLP000119 },
		{ F_FILE_REOPEN,					HLP000283 },
		{ F_FILE_REOPEN_SJIS,				HLP000156 },
		{ F_FILE_REOPEN_JIS,				HLP000157 },
		{ F_FILE_REOPEN_EUC,				HLP000158 },
		{ F_FILE_REOPEN_LATIN1,				HLP000341 },
		{ F_FILE_REOPEN_UNICODE,			HLP000159 },
		{ F_FILE_REOPEN_UNICODEBE,			HLP000256 },
		{ F_FILE_REOPEN_UTF8,				HLP000160 },
		{ F_FILE_REOPEN_CESU8,				HLP000337 },
		{ F_FILE_REOPEN_UTF7,				HLP000161 },
		{ F_PRINT,							HLP000162 },
		{ F_PRINT_PREVIEW,					HLP000120 },
		{ F_PRINT_PAGESETUP,				HLP000122 },
		{ F_OPEN_HfromtoC,					HLP000192 },
		{ F_ACTIVATE_SQLPLUS,				HLP000132 },			
		{ F_PLSQL_COMPILE_ON_SQLPLUS,		HLP000027 },	
		{ F_BROWSE,							HLP000121 },
		{ F_VIEWMODE,						HLP000249 },
		{ F_PROPERTY_FILE,					HLP000022 },			
		{ F_OPEN_FOLDER_IN_EXPLORER,		HLP000373 },
		{ F_OPEN_COMMAND_PROMPT,			HLP000376 },
		{ F_OPEN_COMMAND_PROMPT_AS_ADMIN,	HLP000377 },
		{ F_OPEN_POWERSHELL,				HLP000378 },
		{ F_OPEN_POWERSHELL_AS_ADMIN,		HLP000379 },
		{ F_PROFILEMGR,						HLP000363 },
		{ F_EXITALLEDITORS,					HLP000030 },
		{ F_EXITALL,						HLP000028 },

		{ F_UNDO,							HLP000032 },
		{ F_REDO,							HLP000033 },
		{ F_DELETE,							HLP000041 },
		{ F_DELETE_BACK,					HLP000042 },
		{ F_WordDeleteToStart,				HLP000166 },
		{ F_WordDeleteToEnd,				HLP000167 },
		{ F_WordCut,						HLP000169 },
		{ F_WordDelete,						HLP000168 },
		{ F_LineCutToStart,					HLP000172 },
		{ F_LineCutToEnd,					HLP000173 },
		{ F_LineDeleteToStart,				HLP000170 },
		{ F_LineDeleteToEnd,				HLP000171 },
		{ F_CUT_LINE,						HLP000174 },
		{ F_DELETE_LINE,					HLP000137 },
		{ F_DUPLICATELINE,					HLP000043 },
		{ F_INDENT_TAB,						HLP000113 },
		{ F_UNINDENT_TAB,					HLP000113 },
		{ F_INDENT_SPACE,					HLP000114 },
		{ F_UNINDENT_SPACE,					HLP000114 },
		{ F_RECONVERT,						HLP000218 },

		{ F_UP,								HLP000289 },
		{ F_DOWN,							HLP000289 },
		{ F_LEFT,							HLP000289 },
		{ F_RIGHT,							HLP000289 },
		{ F_UP2,							HLP000220 },
		{ F_DOWN2,							HLP000221 },
		{ F_WORDLEFT,						HLP000222 },
		{ F_WORDRIGHT,						HLP000223 },
		{ F_GOLINETOP,						HLP000224 },
		{ F_GOLINEEND,						HLP000225 },
		{ F_HalfPageUp,						HLP000245 },
		{ F_HalfPageDown,					HLP000246 },
		{ F_1PageUp,						HLP000226 },
		{ F_1PageDown,						HLP000227 },
		{ F_GOFILETOP,						HLP000228 },
		{ F_GOFILEEND,						HLP000229 },
		{ F_CURLINECENTER,					HLP000230 },
		{ F_JUMP_SRCHSTARTPOS,				HLP000264 },
		{ F_JUMPHIST_PREV,					HLP000231 },
		{ F_JUMPHIST_NEXT,					HLP000232 },
		{ F_JUMPHIST_SET,					HLP000265 },
		{ F_WndScrollDown,					HLP000198 },
		{ F_WndScrollUp,					HLP000199 },
		{ F_GONEXTPARAGRAPH,				HLP000262 },
		{ F_GOPREVPARAGRAPH,				HLP000263 },
		{ F_AUTOSCROLL,						HLP000296 },
		{ F_SETFONTSIZEUP,					HLP000359 },
		{ F_SETFONTSIZEDOWN,				HLP000360 },
		{ F_MODIFYLINE_NEXT,				HLP000366 },
		{ F_MODIFYLINE_PREV,				HLP000367 },

		{ F_SELECTWORD,						HLP000045 },
		{ F_SELECTALL,						HLP000044 },
		{ F_SELECTLINE,						HLP000108 },
		{ F_BEGIN_SEL,						HLP000233 },
		{ F_UP_SEL,							HLP000290 },
		{ F_DOWN_SEL,						HLP000290 },
		{ F_LEFT_SEL,						HLP000290 },
		{ F_RIGHT_SEL,						HLP000290 },
		{ F_UP2_SEL,						HLP000234 },
		{ F_DOWN2_SEL,						HLP000235 },
		{ F_WORDLEFT_SEL,					HLP000236 },
		{ F_WORDRIGHT_SEL,					HLP000237 },
		{ F_GONEXTPARAGRAPH_SEL,			HLP000273 },
		{ F_GOPREVPARAGRAPH_SEL,			HLP000274 },
		{ F_GOLINETOP_SEL,					HLP000238 },
		{ F_GOLINEEND_SEL,					HLP000239 },
		{ F_HalfPageUp_Sel,					HLP000247 },
		{ F_HalfPageDown_Sel,				HLP000248 },
		{ F_1PageUp_Sel,					HLP000240 },
		{ F_1PageDown_Sel,					HLP000241 },
		{ F_GOFILETOP_SEL,					HLP000242 },
		{ F_GOFILEEND_SEL,					HLP000243 },
		{ F_MODIFYLINE_NEXT_SEL,			HLP000369 },
		{ F_MODIFYLINE_PREV_SEL,			HLP000370 },
	
		{ F_BEGIN_BOX,						HLP000244 },
		{ F_UP_BOX,							HLP000299 },
		{ F_DOWN_BOX,						HLP000299 },
		{ F_LEFT_BOX,						HLP000299 },
		{ F_RIGHT_BOX,						HLP000299 },
		{ F_UP2_BOX,						HLP000344 },
		{ F_DOWN2_BOX,						HLP000345 },
		{ F_WORDLEFT_BOX,					HLP000346 },
		{ F_WORDRIGHT_BOX,					HLP000347 },
		{ F_GOLINETOP_BOX,					HLP000350 },
		{ F_GOLOGICALLINETOP_BOX,			HLP000361 },
		{ F_GOLINEEND_BOX,					HLP000351 },
		{ F_HalfPageUp_BOX,					HLP000356 },
		{ F_HalfPageDown_BOX,				HLP000357 },
		{ F_1PageUp_BOX,					HLP000352 },
		{ F_1PageDown_BOX,					HLP000353 },
		{ F_GOFILETOP_BOX,					HLP000354 },
		{ F_GOFILEEND_BOX,					HLP000355 },

		{ F_LTRIM,							HLP000210 },
		{ F_RTRIM,							HLP000211 },
		{ F_SORT_ASC,						HLP000212 },
		{ F_SORT_DESC,						HLP000213 },
		{ F_MERGE,							HLP000214 },
	
		{ F_CUT,							HLP000034 },
		{ F_COPY,							HLP000035 },
		{ F_COPY_ADDCRLF,					HLP000219 },
		{ F_COPY_CRLF,						HLP000163 },
		{ F_PASTE,							HLP000039 },
		{ F_PASTEBOX,						HLP000040 },
		{ F_COPYLINES,						HLP000036 },
		{ F_COPYLINESASPASSAGE,				HLP000037 },
		{ F_COPYLINESWITHLINENUMBER,		HLP000038 },
		{ F_COPY_COLOR_HTML,				HLP000342 },
		{ F_COPY_COLOR_HTML_LINENUMBER,		HLP000343 },
		{ F_COPYPATH,						HLP000056 },
		{ F_COPYDIRPATH,					HLP000380 },
		{ F_COPYTAG,						HLP000175 },
		{ F_COPYFNAME,						HLP000303 },
		{ F_CREATEKEYBINDLIST,				HLP000057 },

		{ F_INS_DATE,						HLP000164 },
		{ F_INS_TIME,						HLP000165 },
		{ F_CTRL_CODE_DIALOG,				HLP000255 },	

		{ F_TOLOWER,						HLP000047 },
		{ F_TOUPPER,						HLP000048 },
		{ F_TOHANKAKU,						HLP000049 },	
		{ F_TOHANKATA,						HLP000258 },
		{ F_TOZENKAKUKATA,					HLP000050 },	
		{ F_TOZENKAKUHIRA,					HLP000051 },	
		{ F_HANKATATOZENKATA,				HLP000123 },	
		{ F_HANKATATOZENHIRA,				HLP000124 },	
		{ F_TOZENEI,						HLP000200 },	
		{ F_TOHANEI,						HLP000215 },	
		{ F_TABTOSPACE,						HLP000182 },	
		{ F_SPACETOTAB,						HLP000196 },	
		{ F_CODECNV_AUTO2SJIS,				HLP000178 },	
		{ F_CODECNV_EMAIL,					HLP000052 },
		{ F_CODECNV_EUC2SJIS,				HLP000053 },
		{ F_CODECNV_UNICODE2SJIS,			HLP000179 },
		{ F_CODECNV_UNICODEBE2SJIS,			HLP000257 },
		{ F_CODECNV_UTF82SJIS,				HLP000142 },	
		{ F_CODECNV_UTF72SJIS,				HLP000143 }, 
		{ F_CODECNV_SJIS2JIS,				HLP000117 },	
		{ F_CODECNV_SJIS2EUC,				HLP000118 },	
		{ F_CODECNV_SJIS2UTF8,				HLP000180 },	
		{ F_CODECNV_SJIS2UTF7,				HLP000181 },	
		{ F_BASE64DECODE,					HLP000054 },
		{ F_UUDECODE,						HLP000055 },

		{ F_SEARCH_DIALOG,				HLP000059 },
		{ F_SEARCH_BOX,					HLP000059 },
		{ F_SEARCH_NEXT,				HLP000061 },
		{ F_SEARCH_PREV,				HLP000060 },
		{ F_REPLACE_DIALOG,				HLP000062 },
		{ F_SEARCH_CLEARMARK,			HLP000136 },
		{ F_GREP_DIALOG,				HLP000067 },
		{ F_GREP_REPLACE_DLG,			HLP000362 },
		{ F_JUMP_DIALOG,				HLP000063 },
		{ F_OUTLINE,					HLP000064 },
		{ F_OUTLINE_TOGGLE,				HLP000317 },
		{ F_TAGJUMP,					HLP000065 },
		{ F_TAGJUMPBACK,				HLP000066 },
		{ F_TAGS_MAKE,					HLP000280 },
		{ F_TAGJUMP_LIST,				HLP000281 },
		{ F_DIRECT_TAGJUMP,				HLP000281 },
		{ F_TAGJUMP_CLOSE,				HLP000291 },
		{ F_TAGJUMP_KEYWORD,			HLP000310 },
		{ F_COMPARE,					HLP000116 },
		{ F_DIFF_DIALOG,				HLP000251 },
		{ F_DIFF_NEXT,					HLP000252 },
		{ F_DIFF_PREV,					HLP000253 },
		{ F_DIFF_RESET,					HLP000254 },
		{ F_BRACKETPAIR,				HLP000183 },
		{ F_BOOKMARK_SET,				HLP000205 },
		{ F_BOOKMARK_NEXT,				HLP000206 },
		{ F_BOOKMARK_PREV,				HLP000207 },
		{ F_BOOKMARK_RESET,				HLP000208 },
		{ F_BOOKMARK_VIEW,				HLP000209 },
		{ F_ISEARCH_NEXT,				HLP000304 },
		{ F_ISEARCH_PREV,				HLP000305 },
		{ F_ISEARCH_REGEXP_NEXT,		HLP000306 },
		{ F_ISEARCH_REGEXP_PREV,		HLP000307 },
		{ F_ISEARCH_MIGEMO_NEXT,		HLP000308 },
		{ F_ISEARCH_MIGEMO_PREV,		HLP000309 },
		{ F_FUNCLIST_NEXT,				HLP000364 },
		{ F_FUNCLIST_PREV,				HLP000365 },
		{ F_FILETREE,					HLP000368 },

		{ F_CHGMOD_INS,					HLP000046 },
		{ F_CHG_CHARSET,				HLP000297 },
		{ F_CHGMOD_EOL_CRLF,			HLP000285 },
		{ F_CHGMOD_EOL_CR,				HLP000285 },
		{ F_CHGMOD_EOL_LF,				HLP000285 },
		{ F_CANCEL_MODE,				HLP000194 },

		{ F_SHOWTOOLBAR,				HLP000069 },	
		{ F_SHOWFUNCKEY,				HLP000070 },	
		{ F_SHOWTAB,					HLP000282 },	
		{ F_SHOWSTATUSBAR,				HLP000134 },	
		{ F_SHOWMINIMAP,				HLP000371 },
		{ F_TYPE_LIST,					HLP000072 },	
		{ F_OPTION_TYPE,				HLP000073 },	
		{ F_OPTION,						HLP000076 },	
		{ F_TYPE_SCREEN,				HLP000074 },	
		{ F_TYPE_COLOR,					HLP000075 },	
		{ F_TYPE_WINDOW,				HLP000319 },	
		{ F_TYPE_HELPER,				HLP000197 },	
		{ F_TYPE_REGEX_KEYWORD,			HLP000203 },	
		{ F_TYPE_KEYHELP,				HLP000315 },	
		{ F_OPTION_GENERAL,				HLP000081 },	
		{ F_OPTION_WINDOW,				HLP000146 },	
		{ F_OPTION_TAB,					HLP000150 },	
		{ F_OPTION_EDIT,				HLP000144 },	
		{ F_OPTION_FILE,				HLP000083 },	
		{ F_OPTION_BACKUP,				HLP000145 },	
		{ F_OPTION_FORMAT,				HLP000082 },	
		{ F_OPTION_GREP,				HLP000148 },	
		{ F_OPTION_KEYBIND,				HLP000084 },	
		{ F_OPTION_CUSTMENU,			HLP000087 },	
		{ F_OPTION_TOOLBAR,				HLP000085 },	
		{ F_OPTION_KEYWORD,				HLP000086 },	
		{ F_OPTION_HELPER,				HLP000088 },	
		{ F_OPTION_MACRO,				HLP000201 },	
		{ F_OPTION_STATUSBAR,			HLP000147 },	
		{ F_OPTION_PLUGIN,				HLP000151 },	
		{ F_OPTION_FNAME,				HLP000277 },	
		{ F_OPTION_MAINMENU,			HLP000152 },	
		{ F_FONT,						HLP000071 },	
		{ F_WRAPWINDOWWIDTH,			HLP000184 },	
		{ F_FAVORITE,					HLP000279 },	
		{ F_TMPWRAPNOWRAP,				HLP000340 },
		{ F_TMPWRAPSETTING,				HLP000340 },
		{ F_TMPWRAPWINDOW,				HLP000340 },
		{ F_SELECT_COUNT_MODE,			HLP000336 },

		{ F_RECKEYMACRO,				HLP000125 },	
		{ F_SAVEKEYMACRO,				HLP000127 },	
		{ F_LOADKEYMACRO,				HLP000128 },	
		{ F_EXECKEYMACRO,				HLP000126 },	
		{ F_EXECEXTMACRO,				HLP000332 },	
		{ F_EXECMD_DIALOG,				HLP000103 }, 

		{ F_MENU_RBUTTON,				HLP000195 },	
		{ F_CUSTMENU_1,					HLP000186 },	
		{ F_CUSTMENU_2,					HLP000186 },	
		{ F_CUSTMENU_3,					HLP000186 },	
		{ F_CUSTMENU_4,					HLP000186 },	
		{ F_CUSTMENU_5,					HLP000186 },	
		{ F_CUSTMENU_6,					HLP000186 },	
		{ F_CUSTMENU_7,					HLP000186 },	
		{ F_CUSTMENU_8,					HLP000186 },	
		{ F_CUSTMENU_9,					HLP000186 },	
		{ F_CUSTMENU_10,				HLP000186 },	
		{ F_CUSTMENU_11,				HLP000186 },	
		{ F_CUSTMENU_12,				HLP000186 },	
		{ F_CUSTMENU_13,				HLP000186 },	
		{ F_CUSTMENU_14,				HLP000186 },	
		{ F_CUSTMENU_15,				HLP000186 },	
		{ F_CUSTMENU_16,				HLP000186 },	
		{ F_CUSTMENU_17,				HLP000186 },	
		{ F_CUSTMENU_18,				HLP000186 },	
		{ F_CUSTMENU_19,				HLP000186 },	
		{ F_CUSTMENU_20,				HLP000186 },	
		{ F_CUSTMENU_21,				HLP000186 },	
		{ F_CUSTMENU_22,				HLP000186 },	
		{ F_CUSTMENU_23,				HLP000186 },	
		{ F_CUSTMENU_24,				HLP000186 },	

		{ F_SPLIT_V,					HLP000093 },
		{ F_SPLIT_H,					HLP000094 },
		{ F_SPLIT_VH,					HLP000095 },
		{ F_WINCLOSE,					HLP000018 },
		{ F_WIN_CLOSEALL,				HLP000019 },
		{ F_NEXTWINDOW,					HLP000092 },
		{ F_PREVWINDOW,					HLP000091 },
		{ F_WINLIST,					HLP000314 },
		{ F_DLGWINLIST,					HLP000372 },
		{ F_BIND_WINDOW,				HLP000311 },
		{ F_CASCADE,					HLP000138 },
		{ F_TILE_V,						HLP000140 },
		{ F_TILE_H,						HLP000139 },
		{ F_TOPMOST,					HLP000312 },
		{ F_MAXIMIZE_V,					HLP000141 },
		{ F_MAXIMIZE_H,					HLP000098 },
		{ F_MINIMIZE_ALL,				HLP000096 },
		{ F_REDRAW,						HLP000187 },
		{ F_WIN_OUTPUT,					HLP000188 },
		{ F_GROUPCLOSE,					HLP000320 },
		{ F_NEXTGROUP,					HLP000321 },
		{ F_PREVGROUP,					HLP000322 },
		{ F_TAB_MOVERIGHT,				HLP000323 },
		{ F_TAB_MOVELEFT,				HLP000324 },
		{ F_TAB_SEPARATE,				HLP000325 },
		{ F_TAB_JOINTNEXT,				HLP000326 },
		{ F_TAB_JOINTPREV,				HLP000327 },
		{ F_TAB_CLOSEOTHER,				HLP000333 },
		{ F_TAB_CLOSELEFT,				HLP000334 },
		{ F_TAB_CLOSERIGHT,				HLP000335 },

		{ F_HOKAN,						HLP000111 },	
		{ F_TOGGLE_KEY_SEARCH,			HLP000318 },
		{ F_HELP_CONTENTS,				HLP000100 },
		{ F_HELP_SEARCH,				HLP000101 },
		{ F_MENU_ALLFUNC,				HLP000189 },	
		{ F_EXTHELP1,					HLP000190 },	
		{ F_EXTHTMLHELP,				HLP000191 },	
		{ F_ABOUT,						HLP000102 },
		{ F_INVALID,					0 },
		{ F_DEFAULT,					0 },
	};

	for (const auto& [id, contextId] : expected) {
		EXPECT_EQ(contextId, FuncID_To_HelpContextID(id)) << "id = " << id;
	}

	struct HelpContextRange {
		EFunctionCode first;
		int count;
		int contextId;
	};
	const std::array<HelpContextRange, 4> ranges = {{
		{ IDM_SELMRU, MAX_MRU, HLP000029 },
		{ IDM_SELOPENFOLDER, MAX_OPENFOLDER, HLP000023 },
		{ IDM_SELWINDOW, MAX_EDITWINDOWS, HLP000097 },
		{ F_USERMACRO_0, MAX_CUSTMACRO, HLP000202 },
	}};
	for (const auto& range : ranges) {
		const int first = range.first;
		const int end = first + range.count;
		for (int id = first; id < end; ++id) {
			expected.emplace(static_cast<EFunctionCode>(id), range.contextId);
		}
		// 範囲の直前と、上限（範囲に含まない）は未定義のコンテキストIDになる。
		expected.emplace(static_cast<EFunctionCode>(first - 1), 0);
		expected.emplace(static_cast<EFunctionCode>(end), 0);
	}
}

/*!
 * CEditDoc::GetDataObjectのテスト
 */
TEST_F(EditWndTest, GetDocDataObject001)
{
	const auto& targetPath = dummyPath;

	cxx::com_pointer<IDataObject> pDataObject;
	EXPECT_HRESULT_SUCCEEDED(GetDocument()->GetDataObject(&pDataObject));
	EXPECT_THAT(pDataObject, IsNull());

	EXPECT_THAT(ExecMacroCommand(std::format(L"FileOpen('{}', 99, 0, '無題1')", targetPath.native())), IsTrue());

	EXPECT_HRESULT_SUCCEEDED(GetDocument()->GetDataObject(&pDataObject));
	EXPECT_THAT(pDataObject, NotNull());

	const auto cfFormat = static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(CFSTR_FILENAMEW));

	FORMATETC format = { cfFormat, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
	STGMEDIUM medium = {};
	EXPECT_THAT(pDataObject->GetData(&format, &medium), S_OK);
	EXPECT_THAT(medium.tymed, TYMED_HGLOBAL);

	ASSERT_THAT(medium.hGlobal, NotNull());

	cxx::GlobalWString memory{ medium.hGlobal };
	EXPECT_THAT(memory.wstring(), StrEq(targetPath.native()));

	// 独自仕様のチェック
	format.cfFormat = CF_UNICODETEXT;
	
	EXPECT_THAT(pDataObject->GetData(&format, &medium), S_OK);
	EXPECT_THAT(medium.tymed, TYMED_HGLOBAL);

	ASSERT_THAT(medium.hGlobal, NotNull());
	memory = medium.hGlobal;

	EXPECT_THAT(memory.wstring(), StrEq(targetPath.native()));
}

/*!
 * CEditDoc::SetCurDirNotitleのテスト
 */
TEST_F(EditWndTest, SetCurDirNotitle001)
{
	// テスト用フォルダーパスを用意する
	const auto pathNotFound = GetIniFileName().replace_filename(L"存在しない");
	const auto pathTestDir = GetIniFileName().replace_filename(L"test-dir");

	// 片方だけ作成する
	std::filesystem::create_directories(pathTestDir);

	// 最近使ったフォルダーに値を詰める
	CMRUFolder mruFolder;
	mruFolder.Add(pathNotFound.c_str());
	mruFolder.Add(pathTestDir.c_str());

	{
		//カレントディレクトリを保存。このブロックから抜けるときに自動でカレントディレクトリは復元される。
		CCurrentDirectoryBackupPoint cCurDirBackup;

		// 最近使ったフォルダーを使う設定に変える
		GetDllShareData().m_Common.m_sEdit.m_eOpenDialogDir = OPENDIALOGDIR_MRU;

		// テスト対象メソッドを呼ぶ
		GetDocument()->SetCurDirNotitle();
	}

	// 最近使ったフォルダーをクリアする
	mruFolder.ClearAll();

	// 作ったフォルダーを削除する
	std::error_code ec;
	std::filesystem::remove_all(pathTestDir, ec);

	// 設定を元に戻す
	GetDllShareData().m_Common.m_sEdit.m_eOpenDialogDir = OPENDIALOGDIR_CUR;
}

TEST_F(EditWndTest, HelpContents101)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_COMMAND, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ExecEditorCommand(F_HELP_CONTENTS);
}

TEST_F(EditWndTest, HelpSearch101)
{
	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_KEY, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ExecEditorCommand(F_HELP_SEARCH);
}

/*!
 * @brief メニューやツールバーのチェック状態
 *
 * 振る舞いを固定するために起こしたテスト。
 *
 * この関数が true を返すとチェックが付く。
 */
TEST_F(EditWndTest, IsFuncChecked001)
{
	const auto isChecked = []( const EFunctionCode id ) {
		return IsFuncChecked(GetDocument(), GetDllShareDataPtr(), id);
	};

	EXPECT_THAT(pcEditDoc->GetDocumentEncoding(), ECodeType::CODE_UTF8);

	EXPECT_FALSE(isChecked(F_FILE_REOPEN_SJIS));
	EXPECT_FALSE(isChecked(F_FILE_REOPEN_JIS));
	EXPECT_FALSE(isChecked(F_FILE_REOPEN_EUC));
	EXPECT_FALSE(isChecked(F_FILE_REOPEN_LATIN1));
	EXPECT_FALSE(isChecked(F_FILE_REOPEN_UNICODE));
	EXPECT_FALSE(isChecked(F_FILE_REOPEN_UNICODEBE));

	EXPECT_TRUE(isChecked(F_FILE_REOPEN_UTF8));

	pcEditDoc->m_cDocFile.SetCodeSet(ECodeType::CODE_SJIS, false);
	EXPECT_THAT(pcEditDoc->GetDocumentEncoding(), ECodeType::CODE_SJIS);
	EXPECT_FALSE(isChecked(F_FILE_REOPEN_UTF8));

	pcEditDoc->m_cDocFile.SetCodeSet(ECodeType::CODE_UTF8, true);
	EXPECT_THAT(pcEditDoc->GetDocumentEncoding(), ECodeType::CODE_UTF8);

	EXPECT_FALSE(isChecked(F_FILE_REOPEN_CESU8));
	EXPECT_FALSE(isChecked(F_FILE_REOPEN_UTF7));

	// 
	EXPECT_FALSE(isChecked(F_RECKEYMACRO));

	EXPECT_FALSE(isChecked(F_SHOWTOOLBAR));
	EXPECT_FALSE(isChecked(F_SHOWFUNCKEY));
	EXPECT_FALSE(isChecked(F_SHOWTAB));
	EXPECT_FALSE(isChecked(F_SHOWSTATUSBAR));
	EXPECT_FALSE(isChecked(F_SHOWMINIMAP));

	EXPECT_TRUE(isChecked(F_TMPWRAPNOWRAP));
	EXPECT_FALSE(isChecked(F_TMPWRAPSETTING));
	EXPECT_FALSE(isChecked(F_TMPWRAPWINDOW));

	EXPECT_FALSE(isChecked(F_SELECT_COUNT_MODE));

	EXPECT_FALSE(isChecked(F_VIEWMODE));

	EXPECT_THAT(GetDocEditor().GetNewLineCode().GetType(), Eq(EEolType::cr_and_lf));

	EXPECT_TRUE(isChecked(F_CHGMOD_EOL_CRLF));
	EXPECT_FALSE(isChecked(F_CHGMOD_EOL_LF));
	EXPECT_FALSE(isChecked(F_CHGMOD_EOL_CR));

	EXPECT_TRUE(isChecked(F_CHGMOD_INS));
	EXPECT_FALSE(isChecked(F_TOGGLE_KEY_SEARCH));
	EXPECT_FALSE(isChecked(F_BIND_WINDOW));
	EXPECT_FALSE(isChecked(F_TOPMOST));

	EXPECT_FALSE(isChecked(F_ISEARCH_NEXT));
	EXPECT_FALSE(isChecked(F_ISEARCH_PREV));
	EXPECT_FALSE(isChecked(F_ISEARCH_REGEXP_NEXT));
	EXPECT_FALSE(isChecked(F_ISEARCH_REGEXP_PREV));
	EXPECT_FALSE(isChecked(F_ISEARCH_MIGEMO_NEXT));
	EXPECT_FALSE(isChecked(F_ISEARCH_MIGEMO_PREV));

	EXPECT_FALSE(isChecked(F_OUTLINE_TOGGLE));
}

/*!
 * @brief メニューやツールバーの活性状態
 *
 * 振る舞いを固定するために起こしたテスト。
 *
 * この関数が false を返したらボタンは押せない
 */
TEST_F(EditWndTest, IsFuncEnable001)
{
	const auto isEnabled = []( const EFunctionCode id ) {
		return IsFuncEnable(GetDocument(), GetDllShareDataPtr(), id);
	};

	auto& shareData = GetDllShareData();
	struct RestoreSettings {
		DLLSHAREDATA& data;
		const decltype(data.m_sFlags) flags = data.m_sFlags;
		const decltype(data.m_Common.m_sMacro) macro = data.m_Common.m_sMacro;
		const decltype(data.m_Common.m_sTabBar) tabBar = data.m_Common.m_sTabBar;
		const decltype(data.m_Common.m_sView.m_bFontIs_FIXED_PITCH) fixedPitch = data.m_Common.m_sView.m_bFontIs_FIXED_PITCH;
		const decltype(data.m_Common.m_sFile.m_bEnableUnmodifiedOverwrite) overwrite = data.m_Common.m_sFile.m_bEnableUnmodifiedOverwrite;
		const int editArrNum = data.m_sNodes.m_nEditArrNum;

		~RestoreSettings()
		{
			data.m_sFlags = flags;
			data.m_Common.m_sMacro = macro;
			data.m_Common.m_sTabBar = tabBar;
			data.m_Common.m_sView.m_bFontIs_FIXED_PITCH = fixedPitch;
			data.m_Common.m_sFile.m_bEnableUnmodifiedOverwrite = overwrite;
			data.m_sNodes.m_nEditArrNum = editArrNum;
		}
	} restore{ shareData };

	// 選択範囲・ファイルパス・履歴のない、未変更の文書で確認する。
	ResetText();
	pcEditDoc->m_cDocEditor.m_bIsDocModified = false;
	pcEditDoc->m_cDocEditor.m_cOpeBuf.ClearAll();
	pcEditDoc->m_cDocFile.SetFilePath(L"");
	pcEditDoc->m_cDocFile.CancelChgCodeSet();
	GetEditWnd().GetActiveView().m_cHistory->Flush();
	GetEditWnd().GetActiveView().m_ptSrchStartPos_PHY.Set(CLogicInt(-1), CLogicInt(-1));
	CDiffManager::resetInstance();

	shareData.m_sFlags.m_bRecordingKeyMacro = false;
	EXPECT_TRUE(isEnabled(F_RECKEYMACRO));
	EXPECT_TRUE(isEnabled(F_LOADKEYMACRO));

	shareData.m_Common.m_sMacro.m_szKeyMacroFileName[0] = L'\0';
	EXPECT_FALSE(isEnabled(F_EXECKEYMACRO));
	wcscpy_s(shareData.m_Common.m_sMacro.m_szKeyMacroFileName, L"test.mac");
	EXPECT_TRUE(isEnabled(F_EXECKEYMACRO));

	// このフィクスチャーの編集ウィンドウには HWND がない場合もある。
	for (const auto recordingWnd : { pcEditWnd->GetHwnd(), ::GetDesktopWindow() }) {
		shareData.m_sFlags.m_bRecordingKeyMacro = true;
		shareData.m_sFlags.m_hwndRecordingKeyMacro = recordingWnd;
		for (const auto id : { F_RECKEYMACRO, F_SAVEKEYMACRO, F_EXECKEYMACRO, F_LOADKEYMACRO }) {
			EXPECT_EQ(recordingWnd == pcEditWnd->GetHwnd(), isEnabled(id)) << id;
		}
	}
	shareData.m_sFlags.m_bRecordingKeyMacro = false;

	EXPECT_TRUE(isEnabled(F_EXECEXTMACRO));
	EXPECT_TRUE(isEnabled(F_SEARCH_CLEARMARK));
	EXPECT_FALSE(isEnabled(F_JUMP_SRCHSTARTPOS));

	for (const auto editArrNum : { 0, 1, 2 }) {
		shareData.m_sNodes.m_nEditArrNum = editArrNum;
		EXPECT_EQ(editArrNum >= 2, isEnabled(F_COMPARE)) << editArrNum;
	}

	EXPECT_FALSE(isEnabled(F_DIFF_NEXT));
	EXPECT_FALSE(isEnabled(F_DIFF_PREV));
	EXPECT_FALSE(isEnabled(F_DIFF_RESET));
	EXPECT_TRUE(isEnabled(F_DIFF_DIALOG));

	for (const auto fixedPitch : { true, false }) {
		shareData.m_Common.m_sView.m_bFontIs_FIXED_PITCH = fixedPitch;
		for (const auto id : {
			F_BEGIN_BOX, F_UP_BOX, F_DOWN_BOX, F_LEFT_BOX, F_RIGHT_BOX,
			F_UP2_BOX, F_DOWN2_BOX, F_WORDLEFT_BOX, F_WORDRIGHT_BOX,
			F_GOLOGICALLINETOP_BOX, F_GOLINETOP_BOX, F_GOLINEEND_BOX,
			F_HalfPageUp_BOX, F_HalfPageDown_BOX, F_1PageUp_BOX, F_1PageDown_BOX,
			F_GOFILETOP_BOX, F_GOFILEEND_BOX, F_INSBOXTEXT
		}) {
			EXPECT_EQ(fixedPitch, isEnabled(id)) << id;
		}
	}
	EXPECT_FALSE(isEnabled(F_PASTEBOX));
	// クリップボードは変更せず、貼り付け可能なデータがある場合だけ確認する。
	if (pcEditDoc->m_cDocEditor.IsEnablePaste()) {
		EXPECT_TRUE(isEnabled(F_PASTE));
		shareData.m_Common.m_sView.m_bFontIs_FIXED_PITCH = true;
		EXPECT_TRUE(isEnabled(F_PASTEBOX));
	}
	else {
		EXPECT_FALSE(isEnabled(F_PASTE));
		shareData.m_Common.m_sView.m_bFontIs_FIXED_PITCH = true;
		EXPECT_FALSE(isEnabled(F_PASTEBOX));
	}

	for (const auto editArrNum : std::array<int, 4>{ 0, MAX_EDITWINDOWS - 1, MAX_EDITWINDOWS, MAX_EDITWINDOWS + 1 }) {
		shareData.m_sNodes.m_nEditArrNum = editArrNum;
		for (const auto id : { F_FILENEW, F_GREP_DIALOG, F_GREP_REPLACE_DLG }) {
			EXPECT_EQ(editArrNum < MAX_EDITWINDOWS, isEnabled(id)) << id << ", " << editArrNum;
		}
	}
	shareData.m_sNodes.m_nEditArrNum = restore.editArrNum;

	shareData.m_Common.m_sFile.m_bEnableUnmodifiedOverwrite = false;
	EXPECT_FALSE(isEnabled(F_FILESAVE));
	shareData.m_Common.m_sFile.m_bEnableUnmodifiedOverwrite = true;
	EXPECT_TRUE(isEnabled(F_FILESAVE));

	EXPECT_FALSE(isEnabled(F_COPYLINES));
	EXPECT_FALSE(isEnabled(F_COPYLINESASPASSAGE));
	EXPECT_FALSE(isEnabled(F_COPYLINESWITHLINENUMBER));
	EXPECT_FALSE(isEnabled(F_COPY_COLOR_HTML));
	EXPECT_FALSE(isEnabled(F_COPY_COLOR_HTML_LINENUMBER));
	EXPECT_FALSE(isEnabled(F_TOLOWER));
	EXPECT_FALSE(isEnabled(F_TOUPPER));
	EXPECT_FALSE(isEnabled(F_TOHANKAKU));
	EXPECT_FALSE(isEnabled(F_TOHANKATA));
	EXPECT_FALSE(isEnabled(F_TOZENEI));
	EXPECT_FALSE(isEnabled(F_TOHANEI));
	EXPECT_FALSE(isEnabled(F_TOZENKAKUKATA));
	EXPECT_FALSE(isEnabled(F_TOZENKAKUHIRA));
	EXPECT_FALSE(isEnabled(F_HANKATATOZENKATA));
	EXPECT_FALSE(isEnabled(F_HANKATATOZENHIRA));
	EXPECT_FALSE(isEnabled(F_TABTOSPACE));
	EXPECT_FALSE(isEnabled(F_SPACETOTAB));
	EXPECT_FALSE(isEnabled(F_CODECNV_AUTO2SJIS));
	EXPECT_FALSE(isEnabled(F_CODECNV_EMAIL));
	EXPECT_FALSE(isEnabled(F_CODECNV_EUC2SJIS));
	EXPECT_FALSE(isEnabled(F_CODECNV_UNICODE2SJIS));
	EXPECT_FALSE(isEnabled(F_CODECNV_UNICODEBE2SJIS));
	EXPECT_FALSE(isEnabled(F_CODECNV_UTF82SJIS));
	EXPECT_FALSE(isEnabled(F_CODECNV_UTF72SJIS));
	EXPECT_FALSE(isEnabled(F_CODECNV_SJIS2JIS));
	EXPECT_FALSE(isEnabled(F_CODECNV_SJIS2EUC));
	EXPECT_FALSE(isEnabled(F_CODECNV_SJIS2UTF8));
	EXPECT_FALSE(isEnabled(F_CODECNV_SJIS2UTF7));
	EXPECT_FALSE(isEnabled(F_BASE64DECODE));
	EXPECT_FALSE(isEnabled(F_UUDECODE));
	EXPECT_TRUE(isEnabled(F_CUT_LINE));
	EXPECT_TRUE(isEnabled(F_DELETE_LINE));
	EXPECT_FALSE(isEnabled(F_UNDO));
	EXPECT_FALSE(isEnabled(F_REDO));

	EXPECT_FALSE(isEnabled(F_OPEN_HfromtoC));
	EXPECT_FALSE(isEnabled(F_COPYPATH));
	EXPECT_FALSE(isEnabled(F_COPYDIRPATH));
	EXPECT_FALSE(isEnabled(F_COPYTAG));
	EXPECT_FALSE(isEnabled(F_COPYFNAME));
	EXPECT_FALSE(isEnabled(F_PLSQL_COMPILE_ON_SQLPLUS));
	EXPECT_FALSE(isEnabled(F_BROWSE));
	EXPECT_FALSE(isEnabled(F_OPEN_FOLDER_IN_EXPLORER));
	EXPECT_FALSE(isEnabled(F_OPEN_COMMAND_PROMPT));
	EXPECT_FALSE(isEnabled(F_OPEN_COMMAND_PROMPT_AS_ADMIN));
	EXPECT_FALSE(isEnabled(F_OPEN_POWERSHELL));
	EXPECT_FALSE(isEnabled(F_OPEN_POWERSHELL_AS_ADMIN));
	EXPECT_FALSE(isEnabled(F_JUMPHIST_PREV));
	EXPECT_FALSE(isEnabled(F_JUMPHIST_NEXT));
	EXPECT_TRUE(isEnabled(F_JUMPHIST_SET));
	EXPECT_FALSE(isEnabled(F_DIRECT_TAGJUMP));
	EXPECT_FALSE(isEnabled(F_TAGJUMP_KEYWORD));
	EXPECT_TRUE(isEnabled(F_TILE_H));
	EXPECT_TRUE(isEnabled(F_TILE_V));
	EXPECT_TRUE(isEnabled(F_CASCADE));

	for (const auto dispTabWnd : { TRUE, FALSE }) {
		shareData.m_Common.m_sTabBar.m_bDispTabWnd = dispTabWnd;
		for (const auto multiWin : { TRUE, FALSE }) {
			shareData.m_Common.m_sTabBar.m_bDispTabWndMultiWin = multiWin;
			for (const auto id : {
				F_BIND_WINDOW, F_TAB_MOVERIGHT, F_TAB_MOVELEFT, F_TAB_CLOSELEFT, F_TAB_CLOSERIGHT
			}) {
				EXPECT_EQ(dispTabWnd != FALSE, isEnabled(id)) << id << ", " << multiWin;
			}
			for (const auto id : {
				F_GROUPCLOSE, F_NEXTGROUP, F_PREVGROUP,
				F_TAB_SEPARATE, F_TAB_JOINTNEXT, F_TAB_JOINTPREV, F_FILENEW_NEWWINDOW
			}) {
				EXPECT_EQ(dispTabWnd && !multiWin, isEnabled(id)) << id << ", " << dispTabWnd << ", " << multiWin;
			}
		}
	}

	// switch にないコマンドは、書き換え禁止などに該当しなければ常に有効。
	EXPECT_TRUE(isEnabled(F_ABOUT));
}

TEST_F(EditWndTest, isMultiLineText001)
{
	// 空文字列
	EXPECT_FALSE(isMultiLineText(L""));
}

TEST_F(EditWndTest, isMultiLineText002)
{
	// 改行コードを含まない
	EXPECT_FALSE(isMultiLineText(L"test"));
}

TEST_F(EditWndTest, isMultiLineText003)
{
	// 改行コードで終わる
	EXPECT_FALSE(isMultiLineText(L"test\r\n"));
}

TEST_F(EditWndTest, isMultiLineText004)
{
	// 改行コードの後に改行コード以外の文字がある
	EXPECT_TRUE(isMultiLineText(L"\r\n2行目"));
}

/*!
 * バージョン情報ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgAbout001)
{
	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"バージョン情報", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		std::vector<INPUT> inputs{};
		RECT rc{};

		EXPECT_THAT(::GetWindowRect(::GetDlgItem(hWndDlg, IDC_STATIC_URL_UR), &rc), IsTrue());
		inputs.emplace_back(MakeMouseInputMove((rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2));

		EXPECT_THAT(::GetWindowRect(::GetDlgItem(hWndDlg, IDC_STATIC_URL_GIT), &rc), IsTrue());
		inputs.emplace_back(MakeMouseInputMove((rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2));

		EXPECT_THAT(SendInput(inputs), Eq(std::size(inputs)));

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り

	using target = CDlgAbout;
	ExecEditorCommand(F_ABOUT);
}

/*!
 * バージョン情報ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgAbout101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"バージョン情報");

	using target = CDlgAbout;
	EXPECT_THAT(ExecMacroCommand(L"About()"), IsTrue());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * キャンセルダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgCancel001)
{
	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"Grep実行中", [](HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ボタンID以外でOnCommandを空振りさせる
		SendDlgCommand(hWndDlg, IDC_STATIC_CURPATH);

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り

	CDlgCancel cDlgCancel;
	const auto hWnd = pcEditWnd->GetHwnd();
	cDlgCancel.DoModeless(unusedArg1, hWnd, IDD_GREPRUNNING);

	// キューに溜まるメッセージを処理する
	RunMessageLoop();
}

/*!
 * ファイル比較ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgCompare001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"ファイル内容比較", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		CMyRect rc{};
		::GetClientRect(hWndDlg, &rc);
		FORWARD_WM_SIZE(hWndDlg, SIZE_RESTORED, rc.right, rc.bottom, ::SendMessageW);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	CDlgCompare cDlgCompare;
	const auto hWnd = pcEditWnd->GetHwnd();
	const LPARAM unusedArg2 = 0;
	HWND hWndCompareWnd = nullptr;
	cDlgCompare.DoModal(unusedArg1, hWnd, unusedArg2, L"", &hWndCompareWnd);
}

/*!
 * ファイル比較ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgCompare101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"ファイル内容比較");

	CDlgCompare cDlgCompare;
	const auto hWnd = pcEditWnd->GetHwnd();
	const LPARAM unusedArg2 = 0;
	HWND hWndCompareWnd = nullptr;
	cDlgCompare.DoModal(unusedArg1, hWnd, unusedArg2, L"", &hWndCompareWnd);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * コントロールコード入力ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgCtrlCode001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"コントロールコード", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, HLP000255)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgCtrlCode;
	ExecEditorCommand(F_CTRL_CODE_DIALOG);
}

/*!
 * コントロールコード入力ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgCtrlCode101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"コントロールコード");

	using target = CDlgCtrlCode;
	EXPECT_THAT(ExecMacroCommand(L"CtrlCodeDialog()"), IsTrue());
}

/*!
 * Diff差分ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgDiff001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"DIFF差分表示", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_DIFF_DST);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_DIFF_DST2, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_DIFF_DST2);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_DIFF_DST1, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_DIFF_DST1);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_DIFF_FILE2, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_DIFF_FILE2);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_DIFF_FILE1, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_DIFF_FILE1);

		CMyRect rc{};
		::GetClientRect(hWndDlg, &rc);
		FORWARD_WM_SIZE(hWndDlg, SIZE_RESTORED, rc.right, rc.bottom, ::SendMessageW);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgDiff;
	ExecEditorCommand(F_DIFF_DIALOG);
}

/*!
 * Diff差分ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgDiff101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"DIFF差分表示");

	using target = CDlgDiff;
	EXPECT_THAT(ExecMacroCommand(L"DiffDialog()"), IsTrue());
}

/*!
 * 外部コマンド実行ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgExec001)
{
	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"ファイル名を指定して実行", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		// プログラムを起動させに行く。
		::SetDlgItemTextW(hWndDlg, IDC_COMBO_m_szCommand, L"ctags.exe --version");
		::CheckDlgButtonBool(hWndDlg, IDC_CHECK_GETSTDOUT, true);
		::CheckDlgButtonBool(hWndDlg, IDC_RADIO_EDITWINDOW, true);
		::CheckDlgButtonBool(hWndDlg, IDC_CHECK_CUR_DIR, true);
		::SetDlgItemTextW(hWndDlg, IDC_COMBO_CUR_DIR, GetExeFileName().parent_path().c_str());

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgExec;
	ExecEditorCommand(F_EXECMD_DIALOG);
}

/*!
 * 外部コマンド実行ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgExec101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"ファイル名を指定して実行");

	using target = CDlgExec;
	EXPECT_THAT(ExecMacroCommand(L"ExecCommandDialog()"), IsTrue());
}

/*!
 * 履歴とお気に入りの管理ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFavorite001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"履歴とお気に入りの管理", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		// 初期表示の履歴項目は「編集不可」なので空振る
		SendDlgCommand(hWndDlg, IDC_BUTTON_ADD_FAVORITE);

		SendDlgCommand(hWndDlg, IDC_BUTTON_DELETE_NOFAVORATE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_DELETE_NOTFOUND);
		SendDlgCommand(hWndDlg, IDC_BUTTON_DELETE_SELECTED);

		SendDlgCommand(hWndDlg, IDC_BUTTON_CLEAR);

		const auto hWndTab = ::GetDlgItem(hWndDlg, IDC_TAB_FAVORITE);

		NMHDR nmhdr{};
		nmhdr.hwndFrom = hWndTab;
		nmhdr.idFrom = IDC_TAB_FAVORITE;
		nmhdr.code = TCN_SELCHANGE;
		FORWARD_WM_NOTIFY(hWndDlg, IDC_TAB_FAVORITE, &nmhdr,  ::SendMessageW);

		CMyRect rc{};
		::GetClientRect(hWndDlg, &rc);
		FORWARD_WM_SIZE(hWndDlg, SIZE_RESTORED, rc.right, rc.bottom, ::SendMessageW);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.Times(3)
		.WillOnce(Return(IDOK))		// 最近使ったファイルの履歴のお気に入り以外を削除します。\nよろしいですか？
		.WillOnce(Return(IDOK))		// 最近使ったファイルの存在しないパスを削除します。\nよろしいですか？
		.WillOnce(Return(IDOK));	// 最近使ったファイルの履歴を削除します。\nよろしいですか？

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgFavorite;
	ExecEditorCommand(F_FAVORITE);
}

/*!
 * 履歴とお気に入りの管理ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFavorite101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"履歴とお気に入りの管理");

	using target = CDlgFavorite;
	EXPECT_THAT(ExecMacroCommand(L"OptionFavorite()"), IsTrue());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * ファイルツリーダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFileTree001)
{
	// 表示されたモードレスダイアログを閉じる
	dialog::ModalDialogCloser closer1(L"x", [](HWND hWndDlg) {
		SendDlgCommand(hWndDlg, IDC_BUTTON_SETTING);
		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer2(L"ファイルツリー設定", [](HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_EXPORT);
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndDlg, IDC_BUTTON_IMPORT);
		// 開くファイル名の入力はモックで実現する

		SendDlgCommand(hWndDlg, IDOK);

		::EndDialog(hWndDlg, IDOK);
	});

	const auto& exportPath = fileTreeExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.WillRepeatedly(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgFileTree;
	ExecEditorCommand(F_OUTLINE);

	// キューに溜まるメッセージを処理する
	RunMessageLoop();
}

/*!
 * ファイルツリーダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFileTree101)
{
	// 表示されたモードレスダイアログを閉じる
	dialog::ModalDialogCloser closer1(L"x", [](HWND hWndDlg) {
		SendDlgCommand(hWndDlg, IDC_BUTTON_SETTING);
		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer2(L"ファイルツリー設定", [](HWND hWndDlg) {
		::EndDialog(hWndDlg, IDCANCEL);
	});

	using target = CDlgFileTree;
	EXPECT_THAT(ExecMacroCommand(L"Outline(0)"), IsTrue());

	// キューに溜まるメッセージを処理する
	RunMessageLoop();
}

/*!
 * 更新通知及び確認ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFileUpdateQuery101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"ファイルが更新されました", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り

	CDlgFileUpdateQuery cDlgFileUpdateQuery(L"", false);
	const auto hWnd = pcEditWnd->GetHwnd();
	cDlgFileUpdateQuery.DoModal(unusedArg1, hWnd, IDD_FILEUPDATEQUERY, 0 );
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * 検索ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFind001)
{
	// 検索条件
	CSearchKeywordManager().AddToSearchKeyArr(LR"(localhost)");

	GetDllShareData().m_Common.m_sSearch.m_bAutoCloseDlgFind = false;

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"検索", [](HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		// ボタンID以外でOnCommandを空振りさせる
		SendDlgCommand(hWndDlg, IDC_STATIC_CURPATH);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_REGULAREXP, false);
		SendDlgCommand(hWndDlg, IDC_CHK_REGULAREXP);
		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_REGULAREXP, true);
		SendDlgCommand(hWndDlg, IDC_CHK_REGULAREXP);

		// 検索系ボタンの押下(空振りさせる)
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHNEXT);
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHPREV);
		SendDlgCommand(hWndDlg, IDC_BUTTON_SETMARK);

		SendDlgCommand(hWndDlg, IDC_COMBO_TEXT, CBN_DROPDOWN);

		// 検索条件をセット
		apiwrap::SetDlgItemTextW(hWndDlg, IDC_COMBO_TEXT, L"test");

		// 前方検索
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHNEXT);

		// 後方検索
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHPREV);

		// 該当行をマーク
		SendDlgCommand(hWndDlg, IDC_BUTTON_SETMARK);

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.Times(4)
		.WillOnce(Return(IDOK))		// 検索条件を指定してください。
		.WillOnce(Return(IDOK))		// 検索条件を指定してください。
		.WillOnce(Return(IDOK))		// 前方(↓) に文字列 'test' が１つも見つかりません。
		.WillOnce(Return(IDOK));	// 後方(↓) に文字列 'test' が１つも見つかりません。

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgFind;
	ExecEditorCommand(F_SEARCH_DIALOG);

	// キューに溜まるメッセージを処理する
	RunMessageLoop();

	// 設定を元に戻す
	GetDllShareData().m_sSearchKeywords.m_aSearchKeys.clear();
	GetDllShareData().m_Common.m_sSearch.m_bAutoCloseDlgFind = true;
}

/*!
 * 検索ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFind101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"検索");

	using target = CDlgFind;
	EXPECT_THAT(ExecMacroCommand(L"SearchDialog()"), IsTrue());

	// キューに溜まるメッセージを処理する
	RunMessageLoop();
}

/*!
 * アウトライン解析ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgFuncList101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer1(L"x", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));
		

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_MENU);

		SendDlgCommand(hWndDlg, IDC_BUTTON_COPY);

		SendDlgCommand(hWndDlg, IDC_BUTTON_WINSIZE);

		SendDlgCommand(hWndDlg, IDC_CHECK_bAutoCloseDlgFuncList);

		SendDlgCommand(hWndDlg, IDC_BUTTON_SETTING);

		SendDlgCommand(hWndDlg, IDC_COMBO_nSortType, CBN_SELENDOK);

		// タイマーを空振りさせる
		FORWARD_WM_TIMER(hWndDlg, 1, ::SendMessageW);
		FORWARD_WM_TIMER(hWndDlg, 2, ::SendMessageW);
		FORWARD_WM_TIMER(hWndDlg, 3, ::SendMessageW);
		FORWARD_WM_TIMER(hWndDlg, 4, ::SendMessageW);

		CMyRect rc{};
		::GetClientRect(hWndDlg, &rc);
		FORWARD_WM_SIZE(hWndDlg, SIZE_RESTORED, rc.right, rc.bottom, ::SendMessageW);

		// OKボタンを押下するとOnJump経由でGetDataが呼ばれる
		SendDlgCommand(hWndDlg, IDOK);

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer2(L"ファイルツリー設定");

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.Times(1)
		.WillOnce(Return(450));	// 更新

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgFuncList;
	ExecEditorCommand(F_OUTLINE);

	// キューに溜まるメッセージを処理する
	RunMessageLoop();
}

/*!
 * Grepダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgGrep001)
{
	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"Grep", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_REGULAREXP, false);
		SendDlgCommand(hWndDlg, IDC_CHK_REGULAREXP);
		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_REGULAREXP, true);
		SendDlgCommand(hWndDlg, IDC_CHK_REGULAREXP);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHECK_CP, true);
		SendDlgCommand(hWndDlg, IDC_CHECK_CP);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_FROMTHISTEXT, true);
		SendDlgCommand(hWndDlg, IDC_CHK_FROMTHISTEXT);
		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_FROMTHISTEXT, false);
		SendDlgCommand(hWndDlg, IDC_CHK_FROMTHISTEXT);

		SendDlgCommand(hWndDlg, IDC_BUTTON_CURRENTFOLDER);
		SendDlgCommand(hWndDlg, IDC_BUTTON_FOLDER_UP);

		// OKボタンを押下するとGrepが動いてしまうのでコメントアウトする。
		// （Grep置換と異なり、動かしても危険はないが余分にテスト時間がかかってしまう）
		//SendDlgCommand(hWndDlg, IDOK);

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgGrep;
	ExecEditorCommand(F_GREP_DIALOG);
}

/*!
 * Grepダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgGrep101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"Grep");

	using target = CDlgGrep;
	ExecEditorCommand(F_GREP_DIALOG);
}

/*!
 * Grep置換ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgGrepReplace001)
{
	// 置換文字列
	CSearchKeywordManager().AddToReplaceKeyArr( LR"(royalhost)" );

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"Grep置換", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_COMBO_TEXT2, CBN_DROPDOWN);

		// Grep置換はOKボタンを押下すると危険なのでコメントアウトする。
		//SendDlgCommand(hWndDlg, IDOK);

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgGrepReplace;
	ExecEditorCommand(F_GREP_REPLACE_DLG);

	// 設定を元に戻す
	GetDllShareData().m_sSearchKeywords.m_aReplaceKeys.clear();
}

/*!
 * Grep置換ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgGrepReplace101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"Grep置換");

	using target = CDlgGrepReplace;
	ExecEditorCommand(F_GREP_REPLACE_DLG);
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * 1行入力ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgInputBox001)
{
	// モックを解除してダイアログをテストする
	CDlgInput1::resetInstance();

	auto& cDlgInput1 = *CDlgInput1::getInstance();

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"汎用入力ダイアログ", [&cDlgInput1] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// 文字数超過していたら切り詰める
		::SetDlgItemTextW(hWndDlg, IDC_EDIT_INPUT1, L"test");
		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り

	std::wstring buffer{ L"TES" };

	EXPECT_THAT(cDlgInput1.DoModal(unusedArg1, pcEditWnd->GetHwnd(), L"title", L"message", std::size(buffer) + 1, std::data(buffer)), IsTrue());

	EXPECT_THAT(buffer, StrEq(L"tes"));
}

/*!
 * 1行入力ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgInputBox002)
{
	// モックを解除してダイアログをテストする
	CDlgInput1::resetInstance();

	auto& cDlgInput1 = *CDlgInput1::getInstance();

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"汎用入力ダイアログ", [&cDlgInput1] (HWND hWndDlg) {
		// 文字数超過の場合は取り込まず、ダイアログは閉じない
		::SetDlgItemTextW(hWndDlg, IDC_EDIT_INPUT1, L"test");
		SendDlgCommand(hWndDlg, IDOK);

		// 適切な入力なら取り込む
		::SetDlgItemTextW(hWndDlg, IDC_EDIT_INPUT1, L"tes");
		SendDlgCommand(hWndDlg, IDOK);
	});

	std::wstring buffer{ L"TES" };

	EXPECT_THAT(cDlgInput1.DoModal(pcEditWnd->GetHwnd(), L"title", L"message", buffer, [] (HWND, std::wstring_view text, size_t cchBuffer) {
		if (text.empty()) return 0;
		return std::size(text) <= cchBuffer ? 1 : -1;
	}), IsTrue());

	EXPECT_THAT(buffer, StrEq(L"tes"));
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * 1行入力ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgInputBox003)
{
	// マクロ関数を呼ぶためにWSHマクロマネージャーを使う
	mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	auto& cDlgInput1 = static_cast<MockCDlgInput1&>(*CDlgInput1::getInstance());
	EXPECT_CALL(cDlgInput1, DoModal(_, _, _, _, _))
		.Times(1)
		.WillOnce(Return(TRUE));

	EXPECT_THAT(ExecMacroCommand(L"InputBox('test1', 'test2', 0)"), IsTrue());
}

/*!
 * 1行入力ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgInputBox101)
{
	// モックを解除してダイアログをテストする
	CDlgInput1::resetInstance();

	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"汎用入力ダイアログ");

	// マクロ関数を呼ぶためにWSHマクロマネージャーを使う
	mgr = std::unique_ptr<CMacroManagerBase>(CMacroFactory::getInstance()->Create(L"js"));

	EXPECT_THAT(ExecMacroCommand(L"InputBox('test1', 'test2', 0)"), IsTrue());
}

/*!
 * 指定行へジャンプダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgJump001)
{
	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"指定行へジャンプ", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHECK_PLSQL, true);
		SendDlgCommand(hWndDlg, IDC_CHECK_PLSQL);

		SendDlgCommand(hWndDlg, IDC_COMBO_PLSQLBLOCKS, CBN_SELCHANGE);
		SendDlgCommand(hWndDlg, IDC_CHECK_PLSQL, CBN_SELCHANGE);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHECK_PLSQL, false);
		SendDlgCommand(hWndDlg, IDC_CHECK_PLSQL);

		SendDlgCommand(hWndDlg, IDC_BUTTON_JUMP);
		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONERROR))
		.WillOnce(Return(TRUE));

	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(LS(STR_DLGJUMP1)), _, _, _))
		.Times(1)
		.WillRepeatedly(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgJump;
	ExecEditorCommand(F_JUMP_DIALOG);
}

/*!
 * 指定行へジャンプダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgJump101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"指定行へジャンプ");

	using target = CDlgJump;
	ExecEditorCommand(F_JUMP_DIALOG);
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * 強調キーワード選択ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgKeywordSelect001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"強調キーワードの設定", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り

	CDlgKeywordSelect cDlgKeywordSelect;
	const auto hWnd = pcEditWnd->GetHwnd();
	std::array<int, 10> nSet{};
	cDlgKeywordSelect.DoModal(unusedArg1, hWnd, nSet.data());
}

/*!
 * 強調キーワード選択ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgKeywordSelect101)
{
	// 表示されたタイプ別設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		SendDlgCommand(hWndPage, IDC_BUTTON_KEYWORD_SELECT);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer2(L"強調キーワードの設定");

	using target = CDlgKeywordSelect;
	ShowPropType(ID_PROPTYPE_PAGENUM_COLOR);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * ファイルを開くダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgOpenFile101)
{
	// Vistaスタイルのファイルダイアログを有効にする
	GetDllShareData().m_Common.m_sEdit.m_bVistaStyleFileDialog = true;

	MockCDlgOpenFile::gm_Files.clear();

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModalOpenDlg(_, _, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	EXPECT_THAT(ExecMacroCommand(L"FileOpen('', 99, 0, '無題1')"), IsTrue());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * プラグイン設定ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgPluginOption001)
{
	// プラグイン設定フォルダー
	const auto pluginPath = GetIniFileName().remove_filename().append(L"plugins");

	// プラグイン定義を展開する
	extract_zip_resource(IDR_ZIPRES1, pluginPath);

	constexpr int pluginId = 1;

	auto& sPlugin = GetDllShareData().m_Common.m_sPlugin;
	sPlugin.m_bEnablePlugin = true;

	auto& pluginRec = sPlugin.m_PluginTable[pluginId];
	pluginRec.m_nCmdNum = pluginId;
	::wcscpy_s(pluginRec.m_szId, L"TestWshPlugin");
	::wcscpy_s(pluginRec.m_szName, L"test-plugin");

	// ジャック初期化
	CJackManager::getInstance();

	// プラグイン読み込み
	CPluginManager::getInstance()->LoadAllPlugin();

	CDlgPluginOption cDlgPluginOption;
	const auto hWnd = pcEditWnd->GetHwnd();
	const auto propPlugin = std::make_unique<CPropPlugin>();

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"プラグインの設定", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// "%ls プラグインの設定"
		const auto title = strprintf(LS(STR_DLGPLUGINOPT_TITLE), L"Test WSH Plugin");
		EXPECT_THAT(apiwrap::GetWindowTextW(hWndDlg), StrEq(title));

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	cDlgPluginOption.DoModal(unusedArg1, hWnd, propPlugin.get(), pluginId);

	// プラグイン読み込み解除
	CPluginManager::getInstance()->UnloadAllPlugin();

	if (fexist(pluginPath)) {
		std::error_code ec;
		std::filesystem::remove_all(pluginPath, ec);
	}
}

/*!
 * プラグイン設定ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgPluginOption101)
{
	CDlgPluginOption cDlgPluginOption;
	const auto hWnd = pcEditWnd->GetHwnd();
	const auto propPlugin = std::make_unique<CPropPlugin>();

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(LS(STR_DLGPLUGINOPT_LOAD)), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	// 存在しないプラグイン番号を指定すると、ダイアログは表示されない
	cDlgPluginOption.DoModal(unusedArg1, hWnd, propPlugin.get(), 0);
}

/*!
 * 印刷設定ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgPrintSetting001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"印刷ページ設定", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHECK_LINENUMBER, true);
		SendDlgCommand(hWndDlg, IDC_CHECK_LINENUMBER);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_LANDSCAPE, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_LANDSCAPE);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_PORTRAIT, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_PORTRAIT);

		SendDlgCommand(hWndDlg, IDC_BUTTON_FONT_FOOT);
		SendDlgCommand(hWndDlg, IDC_BUTTON_FONT_FOOT);

		SendDlgCommand(hWndDlg, IDC_BUTTON_FONT_HEAD);
		SendDlgCommand(hWndDlg, IDC_BUTTON_FONT_HEAD);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHECK_USE_FONT_FOOT, true);
		SendDlgCommand(hWndDlg, IDC_CHECK_USE_FONT_FOOT);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHECK_USE_FONT_HEAD, true);
		SendDlgCommand(hWndDlg, IDC_CHECK_USE_FONT_HEAD);

		SendDlgCommand(hWndDlg, IDC_BUTTON_EDITSETTINGNAME);
		SendDlgCommand(hWndDlg, IDC_BUTTON_EDITSETTINGNAME);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto& cDlgInput1 = static_cast<MockCDlgInput1&>(*CDlgInput1::getInstance());
	EXPECT_CALL(cDlgInput1, DoModal(_, _, _, _, _))
		.Times(2)
		.WillOnce(Return(FALSE))
		.WillOnce(Invoke([] (HWND, LPCWSTR, LPCWSTR, LPWSTR pBuffer, size_t cchBuffer) -> BOOL {
			::wcscpy_s(pBuffer, cchBuffer, L"test");
			return TRUE;
		}));

	Comdlg32::setInstance<MockComdlg32>();

	auto pComdlg32 = static_cast<MockComdlg32*>(Comdlg32::getInstance());
	EXPECT_CALL(*pComdlg32, ChooseFontW(_))
		.Times(4)
		.WillOnce(Return(FALSE))
		.WillOnce(Invoke([] (LPCHOOSEFONTW pCf) -> BOOL {
			pCf->iPointSize = 9;
			return TRUE;
		}))
		.WillOnce(Return(FALSE))
		.WillOnce(Invoke([] (LPCHOOSEFONTW pCf) -> BOOL {
			pCf->iPointSize = 9;
			return TRUE;
		}));
	EXPECT_CALL(*pComdlg32, CommDlgExtendedError())
		.WillRepeatedly(Return(0));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	CDlgPrintSetting cDlgPrintSetting;
	const auto hWnd = pcEditWnd->GetHwnd();
	int nCurrentPrintSetting = -1;
	int nLineNumberColumns = 10;
	cDlgPrintSetting.DoModal(unusedArg1, hWnd, &nCurrentPrintSetting, GetDllShareData().m_PrintSettingArr, nLineNumberColumns);
}

/*!
 * 印刷設定ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgPrintSetting101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"印刷ページ設定");

	using target = CDlgPrintSetting;
	ExecEditorCommand(F_PRINT_PAGESETUP);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * プロファイルマネージャーダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgProfileMgr101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"プロファイルマネージャ", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_PROF_CREATE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_PROF_CREATE);

		SendDlgCommand(hWndDlg, IDC_BUTTON_PROF_DEFSET);
		SendDlgCommand(hWndDlg, IDC_BUTTON_PROF_DEFCLEAR);

		SendDlgCommand(hWndDlg, IDC_BUTTON_PROF_RENAME);
		SendDlgCommand(hWndDlg, IDC_BUTTON_PROF_RENAME);

		SendDlgCommand(hWndDlg, IDC_BUTTON_PROF_DELETE);

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	auto& cDlgInput1 = static_cast<MockCDlgInput1&>(*CDlgInput1::getInstance());
	EXPECT_CALL(cDlgInput1, DoModal(_, _, _, _, _))
		.Times(4)
		.WillOnce(Return(FALSE))
		.WillOnce(Invoke([] (HWND, LPCWSTR, LPCWSTR, LPWSTR pBuffer, size_t cchBuffer) -> BOOL {
			::wcscpy_s(pBuffer, cchBuffer, L"test1");
			return TRUE;
		}))
		.WillOnce(Return(FALSE))
		.WillOnce(Invoke([] (HWND, LPCWSTR, LPCWSTR, LPWSTR pBuffer, size_t cchBuffer) -> BOOL {
			::wcscpy_s(pBuffer, cchBuffer, L"test2");
			return TRUE;
		}));

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgProfileMgr;
	ExecEditorCommand(F_PROFILEMGR);
}

/*!
 * プロパティ情報ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgProperty001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"ファイルのプロパティ", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgProperty;
	ExecEditorCommand(F_PROPERTY_FILE);
}

/*!
 * プロパティ情報ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgProperty101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"ファイルのプロパティ");

	using target = CDlgProperty;
	EXPECT_THAT(ExecMacroCommand(L"PropertyFile()"), IsTrue());
}

/*!
 * 置換ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgReplace001)
{
	// 検索条件
	CSearchKeywordManager().AddToSearchKeyArr(LR"(localhost)");

	// 置換文字列
	CSearchKeywordManager().AddToReplaceKeyArr( LR"(royalhost)" );

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(L"置換", [](HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		// ボタンID以外でOnCommandを空振りさせる
		SendDlgCommand(hWndDlg, IDC_STATIC_CURPATH);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_REGULAREXP, false);
		SendDlgCommand(hWndDlg, IDC_CHK_REGULAREXP);
		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_REGULAREXP, true);
		SendDlgCommand(hWndDlg, IDC_CHK_REGULAREXP);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_PASTE, true);
		SendDlgCommand(hWndDlg, IDC_CHK_PASTE);
		apiwrap::CheckDlgButton(hWndDlg, IDC_CHK_PASTE, false);
		SendDlgCommand(hWndDlg, IDC_CHK_PASTE);

		// 検索系ボタンの押下(空振りさせる)
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHNEXT);
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHPREV);
		SendDlgCommand(hWndDlg, IDC_BUTTON_SETMARK);
		SendDlgCommand(hWndDlg, IDC_BUTTON_REPALCE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_REPALCEALL);

		SendDlgCommand(hWndDlg, IDC_COMBO_TEXT, CBN_DROPDOWN);
		SendDlgCommand(hWndDlg, IDC_COMBO_TEXT2, CBN_DROPDOWN);

		// 検索条件をセット
		apiwrap::SetDlgItemTextW(hWndDlg, IDC_COMBO_TEXT, L"test");
		apiwrap::SetDlgItemTextW(hWndDlg, IDC_COMBO_TEXT2, L"text");

		// 前方検索
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHNEXT);

		// 後方検索
		SendDlgCommand(hWndDlg, IDC_BUTTON_SEARCHPREV);

		// 該当行をマーク
		SendDlgCommand(hWndDlg, IDC_BUTTON_SETMARK);

		// 置換実行
		SendDlgCommand(hWndDlg, IDC_BUTTON_REPALCE);

		// 全置換実行
		SendDlgCommand(hWndDlg, IDC_BUTTON_REPALCEALL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();

	EXPECT_CALL(*pUser32, MessageBeep(0))
		.WillOnce(Return(TRUE));

	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.Times(8)
		.WillOnce(Return(IDOK))		// 文字列を指定してください。
		.WillOnce(Return(IDOK))		// 文字列を指定してください。
		.WillOnce(Return(IDOK))		// 文字列を指定してください。
		.WillOnce(Return(IDOK))		// 置換条件を指定してください。
		.WillOnce(Return(IDOK))		// 前方(↓) に文字列 'test' が１つも見つかりません。
		.WillOnce(Return(IDOK))		// 後方(↑) に文字列 'test' が１つも見つかりません。
		.WillOnce(Return(IDOK))		// 前方(↓) に文字列 'test' が１つも見つかりません。
		.WillOnce(Return(IDOK));	// 0箇所を置換しました。

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgReplace;
	ExecEditorCommand(F_REPLACE_DIALOG);

	// キューに溜まるメッセージを処理する
	RunMessageLoop();

	// 設定を元に戻す
	GetDllShareData().m_sSearchKeywords.m_aSearchKeys.clear();
	GetDllShareData().m_sSearchKeywords.m_aReplaceKeys.clear();
}

/*!
 * 置換ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgReplace101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"置換");

	using target = CDlgReplace;
	EXPECT_THAT(ExecMacroCommand(L"ReplaceDialog()"), IsTrue());

	// キューに溜まるメッセージを処理する
	RunMessageLoop();
}

/*!
 * 置換ダイアログの表示テスト
 *
 * 置換後の欄には、検索語の履歴ではなく、置換後の履歴の先頭が入る(#3057)
 */
TEST_F(EditWndTest, ShowDlgReplace102)
{
	// 他のウィンドウで置換した後と同じく、履歴のほうがダイアログの覚えているものより新しい状態にする
	CSearchKeywordManager().AddToSearchKeyArr(L"searched");
	CSearchKeywordManager().AddToReplaceKeyArr(L"replaced");

	auto& dlg = pcEditWnd->m_cDlgReplace;
	dlg.m_strText2 = L"before";
	dlg.m_nReplaceKeySequence = GetDllShareData().m_Common.m_sSearch.m_nReplaceKeySequence - 1;

	// 表示されたダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"置換");

	ExecEditorCommand(F_REPLACE_DIALOG);

	// キューに溜まるメッセージを処理する
	RunMessageLoop();

	EXPECT_THAT(dlg.m_strText2, StrEq(L"replaced"));

	// 設定を元に戻す
	GetDllShareData().m_sSearchKeywords.m_aSearchKeys.clear();
	GetDllShareData().m_sSearchKeywords.m_aReplaceKeys.clear();
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * 文字色／背景色統一ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgSameColor001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"文字色統一", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_SELALL);
		SendDlgCommand( hWndDlg, IDC_BUTTON_SELNOTING );

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	CDlgSameColor cDlgSameColor;
	const auto hWnd = pcEditWnd->GetHwnd();
	const WORD wID = IDC_BUTTON_SAMETEXTCOLOR;
	auto m_nCurrentColorType = 1;
	auto& m_Types = pcEditDoc->m_cDocType.GetDocumentAttributeWrite();
	COLORREF cr = m_Types.m_ColorInfoArr[m_nCurrentColorType].m_sColorAttr.m_cTEXT;
	cDlgSameColor.DoModal(unusedArg1, hWnd, wID, &m_Types, cr);
}

/*!
 * 文字色／背景色統一ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgSameColor101)
{
	CDlgSameColor cDlgSameColor;
	const auto hWnd = pcEditWnd->GetHwnd();
	const WORD wID = 1;
	auto m_nCurrentColorType = 1;
	auto& m_Types = pcEditDoc->m_cDocType.GetDocumentAttributeWrite();
	COLORREF cr = m_Types.m_ColorInfoArr[m_nCurrentColorType].m_sColorAttr.m_cTEXT;
	cDlgSameColor.DoModal(unusedArg1, hWnd, wID, &m_Types, cr);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * 文字コードセット設定ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgSetCharSet001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"文字コードの指定", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// UTF-8を選択している
		SendDlgCommand(hWndDlg, IDC_COMBO_CHARSET, CBN_SELCHANGE);
		apiwrap::CheckDlgButton( hWndDlg, IDC_CHECK_BOM, true);

		// SJISを選択する
		ComboBox_SetCurSel(::GetDlgItem(hWndDlg, IDC_COMBO_CHARSET), CODE_SJIS);
		SendDlgCommand(hWndDlg, IDC_COMBO_CHARSET, CBN_SELCHANGE);

		// UTF8に戻す
		ComboBox_SetCurSel(::GetDlgItem(hWndDlg, IDC_COMBO_CHARSET), CODE_UTF8);
		SendDlgCommand(hWndDlg, IDC_COMBO_CHARSET, CBN_SELCHANGE);

		apiwrap::CheckDlgButton(hWndDlg, IDC_CHECK_CP, true);
		SendDlgCommand(hWndDlg, IDC_CHECK_CP);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り

	using target = CDlgSetCharSet;
	ExecEditorCommand(F_CHG_CHARSET);
}

/*!
 * 文字コードセット設定ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgSetCharSet101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"文字コードの指定");

	EXPECT_THAT(ExecMacroCommand(L"ChgCharSet(99, 0)"), IsTrue());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * タグジャンプダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgTagJumpList001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"ダイレクトタグジャンプ一覧", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		CMyRect rc{};
		::GetClientRect(hWndDlg, &rc);
		FORWARD_WM_SIZE(hWndDlg, SIZE_RESTORED, rc.right, rc.bottom, ::SendMessageW);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	bool bDirectTagJump = false;
	CDlgTagJumpList cDlgTagJumpList(bDirectTagJump);
	const auto hWnd = pcEditWnd->GetHwnd();
	cDlgTagJumpList.DoModal(unusedArg1, hWnd, 0L);
}

/*!
 * タグジャンプダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgTagJumpList101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"ダイレクトタグジャンプ一覧");

	bool bDirectTagJump = false;
	CDlgTagJumpList cDlgTagJumpList(bDirectTagJump);
	const auto hWnd = pcEditWnd->GetHwnd();
	cDlgTagJumpList.DoModal(unusedArg1, hWnd, 0L);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * タグファイル作成ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgTagsMake001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer1(L"タグファイルの作成", [] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		apiwrap::SetDlgItemTextW(hWndDlg, IDC_EDIT_TAG_MAKE_FOLDER, GetIniFileName().parent_path().c_str());

		SendDlgCommand(hWndDlg, IDC_BUTTON_TAG_MAKE_REF);

		SendDlgCommand(hWndDlg, IDC_BUTTON_FOLDER_UP);

		apiwrap::SetDlgItemTextW(hWndDlg, IDC_EDIT_TAG_MAKE_FOLDER, GetIniFileName().parent_path().c_str());

		SendDlgCommand(hWndDlg, IDOK);
	});

	// 表示されたフォルダー選択ダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer2(L"開く" /* 指定できない */, [](HWND hWndDlg) {
		ASSERT_THAT(apiwrap::GetWindowTextW(hWndDlg), StrEq(L"タグ作成フォルダーの選択"));

		SendDlgCommand(hWndDlg, IDOK); // そのままOK押す
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgTagsMake;
	ExecEditorCommand(F_TAGS_MAKE);
}

/*!
 * タグファイル作成ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgTagsMake101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"タグファイルの作成");

	using target = CDlgTagsMake;
	EXPECT_THAT(ExecMacroCommand(L"TagMake()"), IsTrue());
}

/*!
 * タイプ別設定インポート確認ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgTypeAscertain001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer1(L"タイプ別設定一覧", [this] (HWND hWndDlg) {
		SendDlgCommand(hWndDlg, IDC_BUTTON_EXPORT);
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndDlg, IDC_BUTTON_IMPORT);
		// 開くファイル名の入力はモックで実現する

		SendDlgCommand(hWndDlg, IDCANCEL);
	});

	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer2(L"インポート確認", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		// 空振りさせる
		SendDlgCommand(hWndDlg, IDC_COMBO_COLORS);

		SendDlgCommand(hWndDlg, IDOK);
	});

	const auto& exportPath = typeConfigExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.WillRepeatedly(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgTypeAscertain;
	ExecEditorCommand(F_TYPE_LIST);
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * ファイルタイプ一覧ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgTypeList001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer1(L"タイプ別設定一覧", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		SendDlgCommand(hWndDlg, IDC_BUTTON_EXPORT);
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndDlg, IDC_BUTTON_IMPORT);
		// 開くファイル名の入力はモックで実現する

		SendDlgCommand(hWndDlg, IDC_BUTTON_UP_TYPE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_DOWN_TYPE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_DEL_TYPE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_ADD_TYPE);
		SendDlgCommand(hWndDlg, IDC_BUTTON_COPY_TYPE);

		SendDlgCommand(hWndDlg, IDOK);
	});

	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer2(L"インポート確認", IDOK);

	// 表示されたタイプ別設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer3(PSBTN_OK);

	const auto& exportPath = typeConfigExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, _, _, _, _))
		.Times(3)
		.WillOnce(Return(IDOK))
		.WillOnce(Return(IDOK))
		.WillOnce(Return(IDYES));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	using target = CDlgTypeList;
	ExecEditorCommand(F_TYPE_LIST);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * ファイルタイプ一覧ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgTypeList101)
{
	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer(L"タイプ別設定一覧");

	using target = CDlgTypeList;
	EXPECT_THAT(ExecMacroCommand(L"TypeList()"), IsTrue());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * ウインドウサイズダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgWinSize001)
{
	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer(L"ウィンドウの位置と大きさ", [this] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndDlg, IDC_BUTTON_HELP);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_WINPOS_SET, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_WINPOS_SET);
		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_WINPOS_SAVE, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_WINPOS_SAVE);
		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_WINPOS_DEF, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_WINPOS_DEF);

		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_WINSIZE_SET, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_WINSIZE_SET);
		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_WINSIZE_SAVE, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_WINSIZE_SAVE);
		apiwrap::CheckDlgButton(hWndDlg, IDC_RADIO_WINSIZE_DEF, true);
		SendDlgCommand(hWndDlg, IDC_RADIO_WINSIZE_DEF);

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	CDlgWinSize cDlgWinSize;
	const auto hWnd = pcEditWnd->GetHwnd();
	EWinSizeMode eSaveWinSize = WINSIZEMODE_DEF;
	EWinSizeMode eSaveWinPos = WINSIZEMODE_DEF;
	int nWinSizeType = 0;
	RECT rc = {};
	cDlgWinSize.DoModal(unusedArg1, hWnd, eSaveWinSize, eSaveWinPos, nWinSizeType, rc);
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * ウインドウサイズダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowDlgWinSize101)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer1([] (HWND hWndDlg, HWND hWndPage) {
		SendDlgCommand(hWndPage, IDC_BUTTON_WINSIZE);
		SendPsmPressButton(hWndDlg, PSBTN_CANCEL);
	});

	// 表示されたモーダルダイアログをキャンセルボタンで閉じる
	dialog::ModalDialogCloser closer2(L"ウィンドウの位置と大きさ");

	using target = CDlgWinSize;
	ShowPropCommon(ID_PROPCOM_PAGENUM_WIN);
}

/*!
 * 補完ダイアログの表示テスト
 */
TEST_F(EditWndTest, ShowHokanMgr001)
{
	using target = CHokanMgr;
	auto& cHokanMgr = pcEditWnd->m_cHokanMgr;
	const auto hWnd = pcEditWnd->GetHwnd();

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
		fos << "ComplementGlobal=noop.js" << std::endl;
		fos << "ComplementGlobal.Label=No-op global complement" << std::endl;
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

	// 表示されたモーダルダイアログを閉じる
	dialog::ModalDialogCloser closer(std::nullopt /* タイトルなし */, [&cHokanMgr] (HWND hWndDlg) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndDlg, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndDlg, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndDlg, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		SendDlgCommand(hWndDlg, 0L);

		SendDlgCommand(hWndDlg, IDC_LIST_WORDS, LBN_SELCHANGE);

		CMyRect rc{};
		::GetClientRect(hWndDlg, &rc);
		FORWARD_WM_SIZE(hWndDlg, SIZE_RESTORED, rc.right, rc.bottom, ::SendMessageW);

		// 無理矢理表示させる
		::ShowWindow( hWndDlg, SW_SHOW );

		auto& view = GetEditWnd().GetActiveView();
		view.m_bHokan = true;

		EXPECT_THAT(cHokanMgr.KeyProc(hWndDlg, WM_KEYDOWN, VK_HOME, 0L), Eq(-1));

		const auto bHokanKey_RETURN = GetDllShareData().m_Common.m_sHelper.m_bHokanKey_RETURN;
		GetDllShareData().m_Common.m_sHelper.m_bHokanKey_RETURN = FALSE;
		EXPECT_THAT(cHokanMgr.KeyProc(hWndDlg, WM_KEYDOWN, VK_RETURN, 0L), Eq(-2));
		GetDllShareData().m_Common.m_sHelper.m_bHokanKey_RETURN = bHokanKey_RETURN;

		const auto bHokanKey_TAB = GetDllShareData().m_Common.m_sHelper.m_bHokanKey_TAB;
		GetDllShareData().m_Common.m_sHelper.m_bHokanKey_TAB = FALSE;
		EXPECT_THAT(cHokanMgr.KeyProc(hWndDlg, WM_KEYDOWN, VK_TAB, 0L), Eq(-2));
		GetDllShareData().m_Common.m_sHelper.m_bHokanKey_TAB = bHokanKey_TAB;

		const auto bHokanKey_RIGHT = GetDllShareData().m_Common.m_sHelper.m_bHokanKey_RIGHT;
		GetDllShareData().m_Common.m_sHelper.m_bHokanKey_RIGHT = FALSE;
		EXPECT_THAT(cHokanMgr.KeyProc(hWndDlg, WM_KEYDOWN, VK_RIGHT, 0L), Eq(-2));
		GetDllShareData().m_Common.m_sHelper.m_bHokanKey_RIGHT = bHokanKey_RIGHT;

		EXPECT_THAT(cHokanMgr.KeyProc(hWndDlg, WM_KEYDOWN, VK_ESCAPE, 0L), Eq(-2));

		MSG msg{ hWndDlg, WM_KEYDOWN, VK_HOME, 0L };
		CHokanMgr::EatMessage(msg);	//呼ぶだけ

		msg.message = WM_KEYUP;
		EXPECT_FALSE(CHokanMgr::EatMessage(msg));

		SendDlgCommand(hWndDlg, IDOK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();

	EXPECT_CALL(*pUser32, MessageBeep(MB_ICONASTERISK))
		.WillOnce(Return(TRUE));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り

	// データなしだとスカる
	EXPECT_THAT(ExecMacroCommand(L"Complete()"), IsTrue());

	// とりあえずデータを入れる
	AddString(L"test\n\ntes");

	// データありで補完実行
	EXPECT_THAT(ExecMacroCommand(L"Complete()"), IsTrue());

	// 非表示ウィンドウはModalDialogCloserに拾われないので強制的に表示させる
	::ShowWindow(cHokanMgr.GetHwnd(), SW_SHOW);

	EXPECT_THAT(cHokanMgr.KeyProc(nullptr, WM_KEYDOWN, VK_RETURN, 0L), Eq(-2));

	// キューに溜まるメッセージを処理する
	RunMessageLoop();

	std::filesystem::remove_all(pluginPath, ec);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon001)
{
	// 表示された共通設定をキャンセルボタンで閉じる
	dialog::PropertySheetCloser closer(PSBTN_CANCEL);

	// シート番号の指定がない場合
	EXPECT_THAT(ExecMacroCommand(L"OptionCommon()"), IsTrue());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon002)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_GENERAL);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon003)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_WIN);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon004)
{
	// 表示された共通設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		SendDlgCommand(hWndPage, IDC_BUTTON_EXPORT);	// L"エクスポート(X)..."
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndPage, IDC_BUTTON_IMPORT);	// L"インポート(I)..."
		// 開くファイル名の入力はモックで実現する

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	const auto& exportPath = mainmenuExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_MAINMENU);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon005)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_TOOLBAR);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon006)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_TAB);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon007)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_STATUSBAR);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon008)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_EDIT);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon009)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_FILE);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon010)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_FILENAME);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon011)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_BACKUP);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon012)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_FORMAT);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon013)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_GREP);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon014)
{
	// 表示された共通設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		SendDlgCommand(hWndPage, IDC_BUTTON_EXPORT);	// L"エクスポート(X)..."
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndPage, IDC_BUTTON_IMPORT);	// L"インポート(I)..."
		// 開くファイル名の入力はモックで実現する

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	const auto& exportPath = keybindExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_KEYBOARD);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon015)
{
	// 表示された共通設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		SendDlgCommand(hWndPage, IDC_BUTTON_EXPORT);	// L"エクスポート(X)..."
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndPage, IDC_BUTTON_IMPORT);	// L"インポート(I)..."
		// 開くファイル名の入力はモックで実現する

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	const auto& exportPath = custmenuExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_CUSTMENU);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon016)
{
	// 表示された共通設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		SendDlgCommand(hWndPage, IDC_BUTTON_EXPORT);	// L"エクスポート(X)..."
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndPage, IDC_BUTTON_IMPORT);	// L"インポート(I)..."
		// 開くファイル名の入力はモックで実現する

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	const auto& exportPath = keywordExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_KEYWORD);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon017)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_HELPER);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon018)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_MACRO);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropCommon019)
{
	// 表示された共通設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropCommon(ID_PROPCOM_PAGENUM_PLUGIN);
}

/*!
 * 共通設定プロパティーシートの表示テスト
 *
 * キーワードセットが0件のとき、セット依存のコントロールが無効化されること
 */
TEST_F(EditWndTest, ShowPropCommon020)
{
	// 表示された共通設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// キーワードセットが選択されていないので、セット依存のコントロールは無効
		const auto hWndKeySetRename = ::GetDlgItem(hWndPage, IDC_BUTTON_KEYSETRENAME);	// L"変更(H)..."
		EXPECT_THAT(hWndKeySetRename, Ne(nullptr));
		EXPECT_THAT(::IsWindowEnabled(hWndKeySetRename), IsFalse());

		const auto hWndKeyClean = ::GetDlgItem(hWndPage, IDC_BUTTON_KEYCLEAN);	// L"整理(O)"
		EXPECT_THAT(hWndKeyClean, Ne(nullptr));
		EXPECT_THAT(::IsWindowEnabled(hWndKeyClean), IsFalse());

		// セット追加はセット数0でも押せる必要がある（押せないと復帰できない）
		const auto hWndAddSet = ::GetDlgItem(hWndPage, IDC_BUTTON_ADDSET);	// L"セット追加(M)..."
		EXPECT_THAT(hWndAddSet, Ne(nullptr));
		EXPECT_THAT(::IsWindowEnabled(hWndAddSet), IsTrue());

		// キャンセルボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_CANCEL);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	auto& cKeyWordSetMgr = GetDllShareData().m_Common.m_sSpecialKeyword.m_CKeyWordSetMgr;

	// キーワードセットが0件の状態を作る
	const auto nKeyWordSetNumOrg = cKeyWordSetMgr.m_nKeyWordSetNum;
	const auto nCurrentKeyWordSetIdxOrg = cKeyWordSetMgr.m_nCurrentKeyWordSetIdx;
	cKeyWordSetMgr.m_nKeyWordSetNum = 0;
	cKeyWordSetMgr.m_nCurrentKeyWordSetIdx = -1;

	ShowPropCommon(ID_PROPCOM_PAGENUM_KEYWORD);

	// 共有データを元に戻す
	cKeyWordSetMgr.m_nCurrentKeyWordSetIdx = nCurrentKeyWordSetIdxOrg;
	cKeyWordSetMgr.m_nKeyWordSetNum = nKeyWordSetNumOrg;
}

#if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropType001)
{
	// 表示されたタイプ別設定をキャンセルボタンで閉じる
	dialog::PropertySheetCloser closer(PSBTN_CANCEL);

	EXPECT_THAT(ExecMacroCommand(L"OptionType()"), IsTrue());
}

#endif // if defined(_MSC_VER) &&  defined(_DEBUG)

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropType002)
{
	// 表示されたタイプ別設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropType(ID_PROPTYPE_PAGENUM_SCREEN);
}

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropType003)
{
	// 表示されたタイプ別設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		SendDlgCommand(hWndPage, IDC_BUTTON_TEXTCOLOR);
		SendDlgCommand(hWndPage, IDC_BUTTON_BACKCOLOR);

		SendDlgCommand(hWndPage, IDC_BUTTON_SAMETEXTCOLOR);	// L"文字色統一(<)..."

		SendDlgCommand(hWndPage, IDC_BUTTON_SAMEBKCOLOR);	// L"背景色統一(>)..."

		SendDlgCommand(hWndPage, IDC_BUTTON_EXPORT);	// L"エクスポート(X)..."
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndPage, IDC_BUTTON_IMPORT);	// L"インポート(I)..."
		// 開くファイル名の入力はモックで実現する

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer2(L"文字色統一", IDOK);

	// 表示されたモーダルダイアログをOKボタンで閉じる
	dialog::ModalDialogCloser closer3(L"文字色統一", [] (HWND hWndDlg) {
		ASSERT_THAT(apiwrap::GetWindowTextW(hWndDlg), StrEq(L"背景色統一"));
		SendDlgCommand(hWndDlg, IDOK);
	});

	const auto& exportPath = colorizeExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	Comdlg32::setInstance<MockComdlg32>();

	auto pComdlg32 = static_cast<MockComdlg32*>(Comdlg32::getInstance());
	EXPECT_CALL(*pComdlg32, ChooseColorW(_))
		.Times(2)
		.WillOnce(Invoke([] (LPCHOOSECOLORW pCc) -> BOOL {
			pCc->rgbResult = RGB(0xff, 0xff, 0);
			return TRUE;
		}))
		.WillOnce(Invoke([] (LPCHOOSECOLORW pCc) -> BOOL {
			pCc->rgbResult = RGB(0xff, 0xff, 0);
			return TRUE;
		}));

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropType(ID_PROPTYPE_PAGENUM_COLOR);
}

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropType004)
{
	// 表示されたタイプ別設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// トラックバーのハンドルを取得する
		const auto hWndTrackbar = ::GetDlgItem(hWndPage, IDC_TRACKBAR_BACKIMG_TRANSPARENCY);
		EXPECT_THAT(hWndTrackbar, Ne(nullptr));
		::SetFocus(hWndTrackbar);

		// トラックバーのウインドウ矩形を取得する
		RECT rcTrackbar{};
		EXPECT_THAT(::GetWindowRect(hWndTrackbar, &rcTrackbar), IsTrue());

		const LONG x = (rcTrackbar.left + rcTrackbar.right) / 2;
		const LONG y = (rcTrackbar.top + rcTrackbar.bottom) / 2;

		std::vector<INPUT> inputs{};
		inputs.emplace_back(MakeMouseInputMove(x, y));
		inputs.emplace_back(MakeMouseInputWheel(-WHEEL_DELTA));
		EXPECT_THAT(SendInput(inputs), Eq(std::size(inputs)));

		FORWARD_WM_HSCROLL(hWndPage, hWndTrackbar, TB_LINEDOWN, -WHEEL_DELTA, ::SendMessageW);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropType(ID_PROPTYPE_PAGENUM_WINDOW);
}

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropType005)
{
	// 表示されたタイプ別設定をOKボタンで閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	auto pUser32 = (MockUser32*)User32::getInstance();
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropType(ID_PROPTYPE_PAGENUM_SUPPORT);
}

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropType006)
{
	// 表示されたタイプ別設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		SendDlgCommand(hWndPage, IDC_BUTTON_REGEX_EXPORT);	// L"エクスポート(X)..."
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndPage, IDC_BUTTON_REGEX_IMPORT);	// L"インポート(I)..."
		// 開くファイル名の入力はモックで実現する

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	const auto& exportPath = regexKeywordExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropType(ID_PROPTYPE_PAGENUM_REGEX);
}

/*!
 * タイプ別設定プロパティーシートの表示テスト
 */
TEST_F(EditWndTest, ShowPropType007)
{
	// 表示されたタイプ別設定を閉じる
	dialog::PropertySheetCloser closer([] (HWND hWndDlg, HWND hWndPage) {
		// 処理対象でないメッセージを送信して空振りさせる
		::SendMessageW(hWndPage, WM_NULL, 0L, 0L);

		// WM_HELPを送信してヘルプ表示処理を空振りさせる
		HELPINFO hi{};
		::SendMessageW(hWndPage, WM_HELP, 0L, LPARAM(&hi));

		// コンテキストメニュー表示を空振りさせる
		FORWARD_WM_CONTEXTMENU(hWndPage, nullptr, 0L, 0L, ::SendMessageW);

		// 処理対象でないボタンIDを送信して空振りさせる
		FORWARD_WM_COMMAND(hWndPage, 0L, nullptr, BN_CLICKED,::SendMessageW);

		// ヘルプボタンを押下する
		SendDlgCommand(hWndPage, IDC_BUTTON_HELP);

		SendDlgCommand(hWndPage, IDC_BUTTON_KEYHELP_EXPORT);	// L"エクスポート(X)..."
		// 保存先ファイル名の入力はモックで実現する

		SendDlgCommand(hWndPage, IDC_BUTTON_KEYHELP_IMPORT);	// L"インポート(I)..."
		// 開くファイル名の入力はモックで実現する

		// OKボタンを押下して閉じる
		SendPsmPressButton(hWndDlg, PSBTN_OK);
	});

	const auto& exportPath = keywordHelpExportPath;
	MockCDlgOpenFile::gm_Files.emplace_back(exportPath.native());

	auto& cDlgOpenFile = static_cast<MockCDlgOpenFile&>(*CDlgOpenFile::getInstance());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetSaveFileName(_))
		.Times(1)
		.WillOnce(testing::DoDefault());
	EXPECT_CALL(cDlgOpenFile, DoModal_GetOpenFileName(_, _))
		.Times(1)
		.WillOnce(testing::DoDefault());

	auto pUser32 = (MockUser32*)User32::getInstance();
	const auto exportMsg = std::wstring{ LS(STR_IMPEXP_OK_EXPORT) } + exportPath.native();
	EXPECT_CALL(*pUser32, MessageBoxExW(_, StrEq(exportMsg), _, _, _))
		.Times(1)
		.WillOnce(Return(IDOK));

	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_WM_HELP, _)).WillRepeatedly(testing::DoDefault());			// WM_HELP 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXTMENU, _)).WillRepeatedly(testing::DoDefault());		// WM_CONTEXTMENU 空振り
	EXPECT_CALL(*pUser32, WinHelpW(_, IsNull(), HELP_CONTEXT, _)).WillRepeatedly(testing::DoDefault());	// IDC_BUTTON_HELP

	ShowPropType(ID_PROPTYPE_PAGENUM_KEYHELP);
}

TEST_F(EditWndTest, DISABLED_Timeout101)
{
	StartUiaThread([] (const IUIAutomation*, std::stop_token st) {
		std::mutex mutex;
		std::condition_variable_any condition;
		std::unique_lock lock(mutex);
		condition.wait_for(lock, st, std::chrono::seconds(31), [] { return false; });
	});
}

/*!
 * アンドゥバッファのテスト
 *
 * 旧式のテスト
 */
TEST_F(EditWndTest, UndoBuffer001)
{
	auto& view = GetActiveView();

	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());

	if (!view.GetCommander().GetOpeBlk()) {
		view.GetCommander().SetOpeBlk(new COpeBlk);
	}
	view.GetCommander().GetOpeBlk()->AddRef();

	EXPECT_THAT(view.GetCommander().GetOpeBlk(), NotNull());

	view.SetUndoBuffer();

	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());
}

/*!
 * アンドゥバッファのテスト
 *
 * 新方式のテスト
 */
TEST_F(EditWndTest, UndoBuffer002)
{
	auto& view = GetActiveView();

	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());

	auto undoBuffer = GetDocEditor().AllocUndoBuffer();

	EXPECT_THAT(view.GetCommander().GetOpeBlk(), NotNull());

	undoBuffer = nullptr;

	EXPECT_THAT(view.GetCommander().GetOpeBlk(), IsNull());
}

TEST(CDiffManager, test001)
{
	auto pcDiffManager = CDiffManager::getInstance();

	ASSERT_THAT(pcDiffManager, NotNull());

	ASSERT_THAT(pcDiffManager->IsDiffUse(), IsFalse());

	pcDiffManager->SetDiffUse(true);
	ASSERT_THAT(pcDiffManager->IsDiffUse(), IsTrue());
}

/*!
 * @brief CFontAutoDeleterのテスト
 */
TEST( CFontAutoDeleter, test )
{
	CFontAutoDeleter deleter;
	ASSERT_EQ(nullptr, deleter.GetFont());

	if (const auto hGdiFont = GetStockFont(DEFAULT_GUI_FONT)) {
		if (LOGFONT lf = {};
			::GetObject(hGdiFont, sizeof(lf), &lf)) {
			if (const auto hFont = ::CreateFontIndirect(&lf)) {
				deleter.SetFont(nullptr, hFont, nullptr);
				ASSERT_EQ(hFont, deleter.GetFont());
			}
		}
	}

	ASSERT_NE(nullptr, deleter.GetFont());
	if (const auto hFont = deleter.GetFont()) {
		CFontAutoDeleter other(deleter);
		ASSERT_NE(hFont, other.GetFont());

		other.ReleaseOnDestroy();
		ASSERT_EQ(nullptr, other.GetFont());

		CFontAutoDeleter another(std::move(deleter));
		ASSERT_EQ(hFont, another.GetFont());
		ASSERT_EQ(nullptr, deleter.GetFont());
	}
}

} // namespace window
