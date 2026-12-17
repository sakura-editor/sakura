/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "grep/GrepTestSuite.hpp"

#include "_main/CControlTray.h"
#include "config/maxdata.h"
#include "config/system_constants.h"
#include "macro/CMacro.h"
#include "util/os/MockKernel32.hpp"
#include "util/os/MockUser32.hpp"
#include "util/sync/HandleHolder.hpp"

#include <format>
#include <future>
#include <string>
#include <thread>
#include <utility>

namespace grep_test {

/*!
	@brief 新しいウィンドウのプロセスの代わりをするスレッド

	MockKernel32 の CreateProcessW から Start() を呼ぶと、このスレッドの ID を、起動したプロセスのメインスレッドの ID として返す。
	ProcessHolder::CreateEditorProcess() は、この ID から起動完了イベントと Grep 完了イベントの名前を作る。
	このスレッドが 2 つのイベントを順にシグナルにし、その間に呼び出し元が戻ったかを見る。
*/
class FakeEditorProcess {
public:
	enum class EBehavior {
		Normal,				//!< 起動を終え、Grep を終える
		ExitBeforeStartup,	//!< 起動を終える前にプロセスが終わる
		ExitDuringGrep,		//!< Grep の途中でプロセスが終わる
	};

	/*!
		@param behavior  プロセスのふるまい
		@param hwndSend  待っている間にメッセージを送る相手。null なら送らない
	*/
	explicit FakeEditorProcess(EBehavior behavior = EBehavior::Normal, HWND hwndSend = nullptr)
		: m_behavior(behavior)
		, m_hwndSend(hwndSend)
	{
		std::promise<DWORD> threadId;
		auto result = threadId.get_future();
		m_thread = std::jthread([this, threadId = std::move(threadId)]() mutable {
			const auto id = ::GetCurrentThreadId();
			threadId.set_value(id);
			Run(id);
		});
		m_threadId = result.get();
	}

	~FakeEditorProcess()
	{
		NotifyReturned();
	}

	FakeEditorProcess(const FakeEditorProcess&) = delete;
	FakeEditorProcess& operator=(const FakeEditorProcess&) = delete;

	//! CreateProcessW の代わり。ハンドルは呼び出し元が閉じるので、複製を渡す
	BOOL Start(LPCWSTR commandLine, LPPROCESS_INFORMATION pi)
	{
		m_commandLine = commandLine;
		const auto hSelf = ::GetCurrentProcess();
		pi->dwProcessId = ::GetCurrentProcessId();
		pi->dwThreadId = m_threadId;
		return ::DuplicateHandle(hSelf, m_process.get(), hSelf, &pi->hProcess, 0, FALSE, DUPLICATE_SAME_ACCESS)
			&& ::DuplicateHandle(hSelf, m_process.get(), hSelf, &pi->hThread, 0, FALSE, DUPLICATE_SAME_ACCESS);
	}

	//! 呼び出し元が戻ったことを知らせて、スレッドの終わりを待つ。下の値はこの後で読む
	void NotifyReturned()
	{
		::SetEvent(m_returned.get());
		if (m_thread.joinable()) {
			m_thread.join();
		}
	}

	const std::wstring& CommandLine() const noexcept { return m_commandLine; }

	//! 起動の完了を待ったか
	bool WaitedForStartup() const noexcept { return m_waitedForStartup; }

	//! Grep が終わる前に戻ったか
	bool ReturnedBeforeGrepEnd() const noexcept { return m_returnedBeforeGrepEnd; }

	//! 起動を待つ間に送ったメッセージが処理されたか
	bool HandledMessageInStartup() const noexcept { return m_handledMessageInStartup; }

	//! Grep を待つ間に送ったメッセージが処理されたか
	bool HandledMessageInGrep() const noexcept { return m_handledMessageInGrep; }

private:
	//! 呼び出し元が戻るのを、決めた時間だけ待つ
	bool WaitReturned(DWORD milliseconds) const
	{
		return WAIT_OBJECT_0 == ::WaitForSingleObject(m_returned.get(), milliseconds);
	}

	//! 待っているスレッドのウィンドウにメッセージを送り、処理されたかを返す
	bool SendTestMessage() const
	{
		DWORD_PTR result = 0;
		return m_hwndSend && 0 != ::SendMessageTimeoutW(m_hwndSend, WM_NULL, 0, 0, SMTO_NORMAL, 3000, &result);
	}

	void Run(DWORD threadId)
	{
		// 起動完了イベントは、起動を待つ呼び出し元だけが作る。作らずに戻ったら、何も待たなかったことになる
		const auto initEventName = std::format(GSTR_EVENT_SAKURA_EP_INITIALIZED, threadId);
		HANDLE hInitEvent = nullptr;
		while (!hInitEvent) {
			hInitEvent = ::OpenEventW(EVENT_MODIFY_STATE, FALSE, initEventName.c_str());
			if (!hInitEvent && WaitReturned(5)) {
				m_returnedBeforeGrepEnd = true;
				return;
			}
		}
		const cxx::HandleHolder initEvent{ hInitEvent };

		m_waitedForStartup = !WaitReturned(100);
		m_handledMessageInStartup = SendTestMessage();

		if (m_behavior == EBehavior::ExitBeforeStartup) {
			::SetEvent(m_process.get());
			return;
		}

		// 起動を終える
		::SetEvent(initEvent.get());
		if (m_hwndSend) {
			WaitReturned(50);	// 呼び出し元が Grep の待ちに移ってから送る
		}
		m_handledMessageInGrep = SendTestMessage();

		if (m_behavior == EBehavior::ExitDuringGrep) {
			::SetEvent(m_process.get());
			return;
		}

		// Grep の間に呼び出し元が戻るかを見る
		m_returnedBeforeGrepEnd = WaitReturned(1000);
		if (m_returnedBeforeGrepEnd) {
			return;
		}

		// Grep を終える。イベントを開けないときは、呼び出し元を待たせたままにしないよう、プロセスを終える
		const auto grepEventName = std::format(GSTR_EVENT_SAKURA_GREP_COMPLETED, threadId);
		const cxx::HandleHolder grepEvent{ ::OpenEventW(EVENT_MODIFY_STATE, FALSE, grepEventName.c_str()) };
		::SetEvent(grepEvent.get() ? grepEvent.get() : m_process.get());
	}

	EBehavior m_behavior;
	HWND m_hwndSend;
	cxx::HandleHolder m_process{ ::CreateEventW(nullptr, TRUE, FALSE, nullptr) };	//!< プロセスのハンドルの代わり
	cxx::HandleHolder m_returned{ ::CreateEventW(nullptr, TRUE, FALSE, nullptr) };	//!< 呼び出し元が戻った
	DWORD m_threadId = 0;
	std::wstring m_commandLine;
	bool m_waitedForStartup = false;
	bool m_returnedBeforeGrepEnd = false;
	bool m_handledMessageInStartup = false;
	bool m_handledMessageInGrep = false;
	std::jthread m_thread;
};

/*!
	@brief Grep の結果を新しいウィンドウに出す経路のテスト

	プロセスは起動しない。CreateProcessW をモックにして、FakeEditorProcess に代わりをさせる。
*/
struct GrepNewWindowTest : public GrepTestSuite {
	using EBehavior = FakeEditorProcess::EBehavior;

	CommonSetting_TabBar savedTabBar = GetDllShareData().m_Common.m_sTabBar;
	int savedEditCount = GetDllShareData().m_sNodes.m_nEditArrNum;
	MockKernel32* kernel32 = nullptr;
	MockUser32* user32 = nullptr;

	void SetUp() override
	{
		GrepTestSuite::SetUp();
		user32 = static_cast<MockUser32*>(User32::getInstance());
		EXPECT_CALL(*user32, MsgWaitForMultipleObjects(_, _, _, _, _)).WillRepeatedly(::testing::DoDefault());
		// 個別のテストで期待を足したもの以外のメッセージ表示を検出する
		EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).Times(0);

		Kernel32::setInstance<MockKernel32>();
		kernel32 = static_cast<MockKernel32*>(Kernel32::getInstance());
		EXPECT_CALL(*kernel32, GetModuleFileNameW(_, _, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(*kernel32, FindResourceG(_, _, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(*kernel32, LoadResource(_, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(*kernel32, SizeofResource(_, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(*kernel32, LockResource(_)).WillRepeatedly(::testing::DoDefault());
		// 個別のテストで期待を足したもの以外のプロセスの起動を検出する
		EXPECT_CALL(*kernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _)).Times(0);

		SetGrouping(false);
	}

	void TearDown() override
	{
		Kernel32::resetInstance();
		GetDllShareData().m_Common.m_sTabBar = savedTabBar;
		GetDllShareData().m_sNodes.m_nEditArrNum = savedEditCount;
		GrepTestSuite::TearDown();
	}

	//! タブバーを表示し、「ウィンドウをまとめてグループ化する」を切り替える
	static void SetGrouping(bool grouping)
	{
		auto& sTabBar = GetDllShareData().m_Common.m_sTabBar;
		sTabBar.m_bDispTabWnd = TRUE;
		sTabBar.m_bDispTabWndMultiWin = grouping ? FALSE : TRUE;
		sTabBar.m_bNewWindow = FALSE;
	}

	//! プロセスの起動を ep に代わらせて action を実行し、その戻り値を返す
	template<class TAction>
	auto RunWith(FakeEditorProcess& ep, TAction action)
	{
		EXPECT_CALL(*kernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
			.WillOnce([&ep](LPCWSTR, LPWSTR lpCommandLine, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION pi) {
				return ep.Start(lpCommandLine, pi);
			});
		const auto result = action();
		ep.NotifyReturned();
		return result;
	}

	//! Grep・GrepReplace のマクロを実行する
	static bool RunMacro(EFunctionCode code, const std::wstring& key = L"HIT")
	{
		auto& view = pcEditWnd->GetActiveView();
		if (code == F_GREP_REPLACE) {
			const WCHAR* args[] = { key.c_str(), L"REP", L"*.txt", LR"(C:\work)", L"0" };
			const int lengths[] = { int(key.length()), 3, 5, 7, 1 };
			return CMacro::HandleCommand(&view, code, args, lengths, 5);
		}
		const WCHAR* args[] = { key.c_str(), L"*.txt", LR"(C:\work)", L"0" };
		const int lengths[] = { int(key.length()), 5, 7, 1 };
		return CMacro::HandleCommand(&view, code, args, lengths, 4);
	}

	//! ダイアログを OK で閉じた後と同じコマンドを、編集済みの文書で実行する(結果は新しいウィンドウに出る)
	static bool RunCommand(EFunctionCode code)
	{
		auto& dlg = (code == F_GREP_REPLACE) ? static_cast<CDlgGrep&>(pcEditWnd->m_cDlgGrepReplace) : pcEditWnd->m_cDlgGrep;
		dlg.m_strText = L"HIT";
		dlg.m_szFile = L"*.txt";
		dlg.m_szFolder = LR"(C:\work)";
		pcEditWnd->m_cDlgGrepReplace.m_strText2 = L"REP";
		pcEditDoc->m_cDocEditor.m_bIsDocModified = true;
		return pcEditWnd->GetActiveView().GetCommander().HandleCommand(code, true, 0, 0, 0, 0) != FALSE;
	}

	//! 呼び出し元が同期を指定して、新しいウィンドウで Grep する
	static bool OpenSyncGrepWindow()
	{
		SLoadInfo sLoadInfo;
		sLoadInfo.eCharCode = CODE_NONE;
		const std::wstring options = LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="C:\work" -GCODE=0)";
		return CControlTray::OpenNewEditor(nullptr, pcEditWnd->GetHwnd(), sLoadInfo, options.c_str(), true);
	}

	//! 起動のコマンドラインに、Grep の条件が入っているかを確かめる
	static void ExpectGrepConditions(const std::wstring& commandLine, EFunctionCode code)
	{
		const std::wstring key = LR"(-GKEY="HIT")";
		const std::wstring file = LR"(-GFILE="*.txt)";
		const std::wstring folder = LR"(-GFOLDER="C:\work")";
		const std::wstring replace = LR"(-GREPR="REP")";
		EXPECT_THAT(commandLine, ::testing::HasSubstr(L" -GREPMODE "));
		EXPECT_THAT(commandLine, ::testing::HasSubstr(key));
		EXPECT_THAT(commandLine, ::testing::HasSubstr(file));
		EXPECT_THAT(commandLine, ::testing::HasSubstr(folder));
		EXPECT_THAT(Contains(commandLine, replace), Eq(code == F_GREP_REPLACE));
	}
};

//! Grep と Grep 置換で同じ動きを確かめる
struct GrepNewWindowCommandTest : public GrepNewWindowTest, public ::testing::WithParamInterface<EFunctionCode> {
};

INSTANTIATE_TEST_SUITE_P(Commands, GrepNewWindowCommandTest,
	::testing::Values(F_GREP, F_GREP_REPLACE),
	[](const auto& info) { return std::string(info.param == F_GREP ? "Grep" : "GrepReplace"); });

// ---------------------------------------------------------------------------
// マクロの Grep・GrepReplace
// ---------------------------------------------------------------------------

//! グループ化オフ: 起動も Grep も待たずに戻る
TEST_P(GrepNewWindowCommandTest, MacroReturnsAtOnceWhenNotGrouped)
{
	FakeEditorProcess ep;
	EXPECT_THAT(RunWith(ep, [this] { return RunMacro(GetParam()); }), IsTrue());

	EXPECT_THAT(ep.WaitedForStartup(), IsFalse());
	EXPECT_THAT(ep.ReturnedBeforeGrepEnd(), IsTrue());
	ExpectGrepConditions(ep.CommandLine(), GetParam());
}

/*!
	【現状の制限】グループ化オン: 起動の完了に加えて、Grep の終わりまで待つ(#3028)

	グループ化オフと同じく、Grep の終わりは待たないのが正しい。起動の完了を待つのは変えない。
	#3028 を直したら、ReturnedBeforeGrepEnd() の期待値を IsTrue() に変える。
*/
TEST_P(GrepNewWindowCommandTest, MacroWaitsForGrepEndWhenGrouped)
{
	SetGrouping(true);

	FakeEditorProcess ep;
	EXPECT_THAT(RunWith(ep, [this] { return RunMacro(GetParam()); }), IsTrue());

	EXPECT_THAT(ep.WaitedForStartup(), IsTrue());
	EXPECT_THAT(ep.ReturnedBeforeGrepEnd(), IsFalse());
	ExpectGrepConditions(ep.CommandLine(), GetParam());
}

/*!
	条件が長くてレスポンスファイルで渡すときは、グループ化オフでも起動の完了を待つ。Grep の終わりは待たない

	レスポンスファイルは OpenNewEditor() が戻るときに消すので、起動の完了は待つ必要がある。
	-GREPMODE はレスポンスファイルの中にあり、CreateEditorProcess() の引数には無いので、Grep の終わりを待つ対象にならない。
*/
TEST_F(GrepNewWindowTest, MacroWaitsOnlyForStartupWithResponseFile)
{
	const std::wstring longKey(MAX_CMDLEN, L'a');

	FakeEditorProcess ep;
	EXPECT_THAT(RunWith(ep, [&longKey] { return RunMacro(F_GREP, longKey); }), IsTrue());

	EXPECT_THAT(ep.CommandLine(), ::testing::HasSubstr(L"-@="));
	EXPECT_THAT(ep.WaitedForStartup(), IsTrue());
	EXPECT_THAT(ep.ReturnedBeforeGrepEnd(), IsTrue());
}

//! プロセスを起動できなかったら、メッセージを出してマクロを止める
TEST_P(GrepNewWindowCommandTest, MacroStopsWhenProcessFails)
{
	EXPECT_CALL(*kernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _)).WillOnce(Return(FALSE));
	EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));

	EXPECT_THAT(RunMacro(GetParam()), IsFalse());
}

// ---------------------------------------------------------------------------
// 編集ウィンドウの Grep・Grep 置換
// ---------------------------------------------------------------------------

//! 編集済みの文書では、新しいウィンドウで実行する。グループ化オフなら待たずに戻る
TEST_P(GrepNewWindowCommandTest, CommandOpensNewWindowWhenModified)
{
	FakeEditorProcess ep;
	RunWith(ep, [this] { return RunCommand(GetParam()); });

	EXPECT_THAT(ep.WaitedForStartup(), IsFalse());
	EXPECT_THAT(ep.ReturnedBeforeGrepEnd(), IsTrue());
	ExpectGrepConditions(ep.CommandLine(), GetParam());
	EXPECT_THAT(Contains(ep.CommandLine(), L"-GROUP="), IsFalse());
}

/*!
	【現状の制限】グループ化オン: マクロと同じく、Grep の終わりまで待つ(#3028)

	「新しいウィンドウで開く」もオンにして、新しいグループの番号が渡ることも確かめる。
	#3028 を直したら、ReturnedBeforeGrepEnd() の期待値を IsTrue() に変える。
*/
TEST_P(GrepNewWindowCommandTest, CommandWaitsForGrepEndWhenGrouped)
{
	SetGrouping(true);
	GetDllShareData().m_Common.m_sTabBar.m_bNewWindow = TRUE;

	FakeEditorProcess ep;
	RunWith(ep, [this] { return RunCommand(GetParam()); });

	EXPECT_THAT(ep.WaitedForStartup(), IsTrue());
	EXPECT_THAT(ep.ReturnedBeforeGrepEnd(), IsFalse());
	EXPECT_THAT(ep.CommandLine(), ::testing::HasSubstr(L" -GROUP="));
}

//! ウィンドウ数が上限なら、メッセージを出し、プロセスを起動しない
TEST_P(GrepNewWindowCommandTest, CommandStopsAtMaxWindows)
{
	GetDllShareData().m_sNodes.m_nEditArrNum = MAX_EDITWINDOWS;
	EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));

	RunCommand(GetParam());
}

// ---------------------------------------------------------------------------
// 呼び出し元が同期を指定したときの待ち
// ---------------------------------------------------------------------------

//! 起動の完了と Grep の終わりを待つ
TEST_F(GrepNewWindowTest, SyncWaitsForGrepEnd)
{
	FakeEditorProcess ep;
	EXPECT_THAT(RunWith(ep, &OpenSyncGrepWindow), IsTrue());

	EXPECT_THAT(ep.WaitedForStartup(), IsTrue());
	EXPECT_THAT(ep.ReturnedBeforeGrepEnd(), IsFalse());
}

//! 待っている間も、送られてきたメッセージを処理する
TEST_F(GrepNewWindowTest, SyncHandlesSentMessages)
{
	const HWND hWnd = ::CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
	ASSERT_THAT(hWnd, NotNull());

	FakeEditorProcess ep{ EBehavior::ExitDuringGrep, hWnd };
	EXPECT_THAT(RunWith(ep, &OpenSyncGrepWindow), IsTrue());
	::DestroyWindow(hWnd);

	EXPECT_THAT(ep.HandledMessageInStartup(), IsTrue());
	EXPECT_THAT(ep.HandledMessageInGrep(), IsTrue());
}

//! 起動の途中でプロセスが終わったら、待つのをやめて戻る
TEST_F(GrepNewWindowTest, SyncReturnsWhenProcessExitsBeforeStartup)
{
	FakeEditorProcess ep{ EBehavior::ExitBeforeStartup };
	EXPECT_THAT(RunWith(ep, &OpenSyncGrepWindow), IsTrue());

	EXPECT_THAT(ep.WaitedForStartup(), IsTrue());
}

//! Grep の途中でプロセスが終わったら、待つのをやめて戻る
TEST_F(GrepNewWindowTest, SyncReturnsWhenProcessExitsDuringGrep)
{
	FakeEditorProcess ep{ EBehavior::ExitDuringGrep };
	EXPECT_THAT(RunWith(ep, &OpenSyncGrepWindow), IsTrue());

	EXPECT_THAT(ep.WaitedForStartup(), IsTrue());
}

// ---------------------------------------------------------------------------
// Grep の結果のウィンドウでのキー入力
// ---------------------------------------------------------------------------

//! Enter をタグジャンプに変えるのは、Grep の結果のウィンドウで、設定がオンのときだけ
TEST_F(GrepNewWindowTest, EnterKeyBecomesTagJump)
{
	auto& grepMode = CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode;
	auto& returnKey = GetDllShareData().m_Common.m_sSearch.m_bGTJW_RETURN;
	const auto savedReturnKey = returnKey;

	const auto translate = [](wchar_t ch) {
		EFunctionCode code = F_WCHAR;
		bool redraw = true;
		LPARAM param1 = ch;
		LPARAM param2 = 0;
		LPARAM param3 = 0;
		LPARAM param4 = 0;
		pcEditWnd->GetActiveView().TranslateCommand_grep(code, redraw, param1, param2, param3, param4);
		return code;
	};

	returnKey = TRUE;
	grepMode = false;
	EXPECT_THAT(translate(L'\r'), Eq(F_WCHAR));

	grepMode = true;
	EXPECT_THAT(translate(L'\r'), Eq(F_TAGJUMP));
	EXPECT_THAT(translate(L'a'), Eq(F_WCHAR));

	returnKey = FALSE;
	EXPECT_THAT(translate(L'\r'), Eq(F_WCHAR));

	returnKey = savedReturnKey;
}

} // namespace grep_test
