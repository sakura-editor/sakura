/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "window/FakeEditWindow.hpp"

#include "cmd/CViewCommander.h"
#include "config/maxdata.h"
#include "config/system_constants.h"
#include "doc/logic/CDocLineMgr.h"
#include "env/CTagJumpManager.h"
#include "grep/GrepMessageFormat.h"
#include "util/file.h"
#include "util/os/MockKernel32.hpp"
#include "util/sync/HandleHolder.hpp"

namespace {

//! cmd::tagjump::GetTagJumpTarget() の結果
struct STagJumpResult {
	bool			bFound = false;
	std::wstring	strFile;
	int				nLine = 0;
	int				nColumn = 0;
};

} // namespace

/*!
 * @brief cmd::tagjump::GetTagJumpTarget のテストのためのフィクスチャクラス
 *
 * ジャンプ先のファイルがあるかを見るので、一時フォルダーにファイルを作る。
 * base\a.py、base\(1)memo.txt、base\sub\a.txt
 */
class TagJumpTargetTest : public ::testing::Test {
protected:
	static inline std::filesystem::path base{};

	static void SetUpTestSuite()
	{
		base = std::filesystem::temp_directory_path() / L"sakura_test_tagjump";
		std::filesystem::create_directories(base / L"sub");
		for (const auto name : { L"a.py", L"(1)memo.txt", L"sub\\a.txt" }) {
			std::ofstream(base / name) << "x";
		}
	}

	static void TearDownTestSuite()
	{
		std::error_code ec;
		std::filesystem::remove_all(base, ec);
	}

	//! base の下のパス
	static std::wstring Path(std::wstring_view relPath)
	{
		return (base / relPath).native();
	}

	/*!
	 * text(行末は CRLF)を文書の行にして、nLineY 行目(0開始。負なら最後の行)を読む
	 */
	static STagJumpResult Read(std::wstring_view text, int nLineY = -1)
	{
		CDocLineMgr cDocLineMgr;
		while (!text.empty()) {
			const auto pos = text.find(L'\n');
			const auto len = pos == std::wstring_view::npos ? text.length() : pos + 1;
			cDocLineMgr.AddNewLine()->SetDocLineString(text.substr(0, len), false);
			text.remove_prefix(len);
		}
		if (nLineY < 0) {
			nLineY = cDocLineMgr.GetLineCount() + nLineY;
		}

		STagJumpResult result;
		if (const auto target = cmd::tagjump::GetTagJumpTarget(cDocLineMgr, CLogicInt(nLineY), false)) {
			result = { true, target.strFile, target.nLine, target.nColumn };
		}
		return result;
	}

	/*!
	 * base の下の subFolder\fileName(subFolder が空なら base の直下)の 12 行 3 桁の一致を、gi の形式で書いた Grep の結果
	 *
	 * Grep と同じ CGrepResultWriter で書く。フォルダー名・相対パスは CGrepAgent と同じ決め方にする。
	 */
	static std::wstring GrepResult(const GrepInfo& gi, const wchar_t* pszCodeName, std::wstring_view subFolder, std::wstring_view fileName, std::wstring_view line)
	{
		const std::wstring baseFolder = base.native();
		const std::wstring relPath = subFolder.empty() ? std::wstring(fileName) : std::format(L"{}\\{}", subFolder, fileName);
		const std::wstring fullPath = Path(relPath);
		std::wstring folder = subFolder.empty() ? baseFolder : Path(subFolder);
		if (gi.bGrepSeparateFolder && gi.bGrepOutputBaseFolder) {
			folder = subFolder;
		}
		const std::wstring dispRelPath = gi.bGrepSeparateFolder ? std::wstring(fileName) : relPath;

		CNativeW cmemMessage(L"");
		bool bOutputBaseFolder = false;
		bool bOutputFolderName = false;
		CGrepResultWriter writer(cmemMessage, gi,
			{ .pszFullPath = fullPath.c_str(), .pszBaseFolder = baseFolder.c_str(), .pszFolder = folder.c_str(), .pszRelPath = dispRelPath.c_str(), .pszCodeName = pszCodeName },
			bOutputBaseFolder, bOutputFolderName);
		writer.AddMatch({
			.nLine = 12, .nColumn = 3,
			.pLine = line.data(), .nLineLen = static_cast<int>(line.length()), .nEolLen = 2,
			.pMatch = line.data(), .nMatchLen = 1
		});
		return cmemMessage.GetStringPtr();
	}

	//! 出力形式・ベースフォルダー表示・フォルダー毎に表示を決めた GrepInfo(該当行を出す)
	static GrepInfo Style(int nStyle, bool bBaseFolder, bool bSeparateFolder)
	{
		GrepInfo gi;
		gi.nGrepOutputStyle = nStyle;
		gi.nGrepOutputLineType = 1;
		gi.bGrepOutputBaseFolder = bBaseFolder;
		gi.bGrepSeparateFolder = bSeparateFolder;
		return gi;
	}

	//! 出力形式(ノーマル・WZ風)とベースフォルダー表示・フォルダー毎に表示の組み合わせ
	static constexpr std::tuple<int, bool, bool> styles[] = {
		{ 1, false, false }, { 1, true, false }, { 1, false, true }, { 1, true, true },
		{ 2, false, false }, { 2, true, false }, { 2, false, true }, { 2, true, true },
	};
};

/*!
 * @brief Grep の結果の行から、ファイルと行・桁を読む
 *  出力形式・ベースフォルダー表示・フォルダー毎に表示・文字コード名のすべての組み合わせで、一致の行を読む。
 *  本文に「): 」「]: 」があっても、ファイル名の後ろの行・桁を読む
 */
TEST_F(TagJumpTargetTest, GrepResultLine)
{
	for (const auto& [nStyle, bBaseFolder, bSeparateFolder] : styles) {
		for (const auto codeName : { L"", L"  [SJIS]", L"  [UTF-8]" }) {
			for (const auto line : { L"hello\r\n", L"def f(x): pass\r\n", L"a[0]: b\r\n" }) {
				const auto text = GrepResult(Style(nStyle, bBaseFolder, bSeparateFolder), codeName, L"sub", L"a.txt", line);
				SCOPED_TRACE(text);

				const auto result = Read(text);
				EXPECT_THAT(result.bFound, IsTrue());
				EXPECT_THAT(result.strFile, StrEq(Path(L"sub\\a.txt")));
				EXPECT_THAT(result.nLine, Eq(12));
				EXPECT_THAT(result.nColumn, Eq(3));
			}
		}
	}
}

/*!
 * @brief Grep の結果の行から、ファイルと行・桁を読む
 *  フォルダー毎に表示で、ベースフォルダーの直下のファイル(フォルダーの見出しが「■」だけの行)
 */
TEST_F(TagJumpTargetTest, GrepResultLineInBaseFolder)
{
	for (const int nStyle : { 1, 2 }) {
		const auto text = GrepResult(Style(nStyle, true, true), L"", L"", L"a.py", L"hello\r\n");
		SCOPED_TRACE(text);

		const auto result = Read(text);
		EXPECT_THAT(result.bFound, IsTrue());
		EXPECT_THAT(result.strFile, StrEq(Path(L"a.py")));
		EXPECT_THAT(result.nLine, Eq(12));
		EXPECT_THAT(result.nColumn, Eq(3));
	}
}

/*!
 * @brief WZ風のファイル名の見出しの行から、ファイルを読む。行・桁は指定しない
 *  文字コード名の数字([UTF-8] の 8)を行番号として読まない
 */
TEST_F(TagJumpTargetTest, WzStyleFileHeading)
{
	for (const auto& [bBaseFolder, bSeparateFolder] : { std::pair{ false, false }, std::pair{ true, false }, std::pair{ false, true }, std::pair{ true, true } }) {
		for (const auto codeName : { L"", L"  [SJIS]", L"  [UTF-8]" }) {
			const auto text = GrepResult(Style(2, bBaseFolder, bSeparateFolder), codeName, L"sub", L"a.txt", L"hello\r\n");
			SCOPED_TRACE(text);

			// 最後の行(一致の行)の 1 つ上が、ファイル名の見出し
			const auto result = Read(text, -2);
			EXPECT_THAT(result.bFound, IsTrue());
			EXPECT_THAT(result.strFile, StrEq(Path(L"sub\\a.txt")));
			EXPECT_THAT(result.nLine, Eq(0));
			EXPECT_THAT(result.nColumn, Eq(0));
		}
	}
}

/*!
 * @brief 検索キーが空のときの、ファイル名だけの行から、ファイルを読む。行・桁は指定しない
 *  文字コード名・コードページ名の数字([UTF-8] の 8、[CP932] の 932)を行番号として読まない
 */
TEST_F(TagJumpTargetTest, FileNameOnlyLine)
{
	for (const auto codeName : { L"", L"  [SJIS]", L"  [UTF-8]", L"  [CP932]" }) {
		// ノーマル
		{
			const auto text = Path(L"sub\\a.txt") + codeName + L"\r\n";
			SCOPED_TRACE(text);

			const auto result = Read(text);
			EXPECT_THAT(result.bFound, IsTrue());
			EXPECT_THAT(result.strFile, StrEq(Path(L"sub\\a.txt")));
			EXPECT_THAT(result.nLine, Eq(0));
		}
		// ノーマル・フォルダー毎に表示
		{
			const auto text = std::format(L"■\"{}\"\r\n・\"a.txt\"{}\r\n", Path(L"sub"), codeName);
			SCOPED_TRACE(text);

			const auto result = Read(text);
			EXPECT_THAT(result.bFound, IsTrue());
			EXPECT_THAT(result.strFile, StrEq(Path(L"sub\\a.txt")));
			EXPECT_THAT(result.nLine, Eq(0));
		}
	}
}

/*!
 * @brief 「(」で始まるファイル名の行を、WZ風の行として読まない
 */
TEST_F(TagJumpTargetTest, FileNameStartingWithParen)
{
	for (const auto codeName : { L"", L"  [UTF-8]" }) {
		const auto text = GrepResult(Style(1, true, false), codeName, L"", L"(1)memo.txt", L"x\r\n");
		SCOPED_TRACE(text);

		const auto result = Read(text);
		EXPECT_THAT(result.bFound, IsTrue());
		EXPECT_THAT(result.strFile, StrEq(Path(L"(1)memo.txt")));
		EXPECT_THAT(result.nLine, Eq(12));
		EXPECT_THAT(result.nColumn, Eq(3));
	}
}

/*!
 * @brief 無題のウィンドウを Grep した結果の行から、:HWND: のタグと行・桁を読む
 */
TEST_F(TagJumpTargetTest, HwndTagLine)
{
	// ノーマル・ノーマル(ベースフォルダー表示)・16 進数の大文字・文字コード名と本文の「): 」
	for (const auto& [text, tag] : {
		std::pair{ L":HWND:[0000abcd]無題1(3,1): x\r\n", L":HWND:[0000abcd]" },
		std::pair{ L"・:HWND:[0000abcd]無題1(3,1): x\r\n", L":HWND:[0000abcd]" },
		std::pair{ L":HWND:[0000ABCD]無題1(3,1): x\r\n", L":HWND:[0000ABCD]" },
		std::pair{ L":HWND:[0000abcd]無題1(3,1)  [SJIS]: def f(x): pass\r\n", L":HWND:[0000abcd]" },
	}) {
		SCOPED_TRACE(text);

		const auto result = Read(text);
		EXPECT_THAT(result.bFound, IsTrue());
		EXPECT_THAT(result.strFile, StrEq(tag));
		EXPECT_THAT(result.nLine, Eq(3));
		EXPECT_THAT(result.nColumn, Eq(1));
	}
}

/*!
 * @brief 「[」と「]」の間が 16 進数でないタグを、:HWND: のタグとして読まない
 */
TEST_F(TagJumpTargetTest, HwndTagWithNonHexIsNotTag)
{
	for (const auto text : { L":HWND:[zzzz]無題1(3,1): x\r\n", L":HWND:[]無題1(3,1): x\r\n" }) {
		SCOPED_TRACE(text);

		EXPECT_THAT(Read(text).bFound, IsFalse());
	}
}

/*!
 * @brief 見出しの中の :HWND: のタグ(ファイル名の見出し・ファイル毎の見出し・「・"」の行)から、タグと行・桁を読む
 */
TEST_F(TagJumpTargetTest, HwndTagInHeading)
{
	for (const auto& [text, nLineY, nLine] : {
		std::tuple{ L"◆\":HWND:[0000abcd]無題1\"\r\n", 0, 0 },
		std::tuple{ L"◆\":HWND:[0000abcd]無題1\"  [SJIS]\r\n・(     3,1    ): x\r\n", 1, 3 },
		std::tuple{ L"■\":HWND:[0000abcd]無題1\"  [SJIS]\r\n・(     3,1    ): x\r\n", 1, 3 },
		std::tuple{ L"・\":HWND:[0000abcd]無題1\"\r\n", 0, 0 },
	}) {
		SCOPED_TRACE(text);

		const auto result = Read(text, nLineY);
		EXPECT_THAT(result.bFound, IsTrue());
		EXPECT_THAT(result.strFile, StrEq(L":HWND:[0000abcd]"));
		EXPECT_THAT(result.nLine, Eq(nLine));
	}
}

/*!
 * @brief 読めない見出し(閉じる「"」が無い・パスが長すぎる・ファイルが無い)では、見つからない
 */
TEST_F(TagJumpTargetTest, BrokenHeadingIsNotFound)
{
	const std::wstring baseFolder = base.native();
	const std::wstring longName(250, L'x');
	for (const auto& text : {
		std::wstring(L"◆\"abc\r\n"),
		std::wstring(L"・\"abc\r\n"),
		std::wstring(L"■\"abc\r\n"),
		std::format(L"■\"{}\r\n・sub\\a.txt(1,1): x\r\n", baseFolder),
		std::format(L"◎\"{}\r\n■\"sub\"\r\n・a.txt(1,1): x\r\n", baseFolder),
		std::format(L"・{}(1,1): x\r\n", std::wstring(260, L'x')),
		std::format(L"■\"{}\"\r\n・\"{}\"  [SJIS]\r\n", baseFolder, longName),
		std::format(L"◎\"{}\"\r\n■\"{}\"\r\n・a.txt(1,1): x\r\n", baseFolder, longName),
		std::format(L"◎\"{}\"\r\n■\"sub\"\r\n・nofile.txt(1,1): x\r\n", baseFolder),
	}) {
		SCOPED_TRACE(text);

		EXPECT_THAT(Read(text).bFound, IsFalse());
	}
}

/*!
 * @brief パスの後ろが文字コード名だけでない行(閉じる「]」が無い・「]」の後ろに文字がある)は、文字コード名だけの行として扱わない
 */
TEST_F(TagJumpTargetTest, NotOnlyCodeNameAfterPath)
{
	for (const auto codeName : { L"  [SJIS", L"  [SJIS]x" }) {
		const auto text = std::format(L"■\"{}\"{}\r\n", Path(L"sub\\a.txt"), codeName);
		SCOPED_TRACE(text);

		const auto result = Read(text);
		EXPECT_THAT(result.bFound, IsTrue());
		EXPECT_THAT(result.strFile, StrEq(Path(L"sub\\a.txt")));
		EXPECT_THAT(result.nLine, Eq(0));
	}
}

/*!
 * @brief Borland 形式のメッセージ(ファイル名の後に空白と行番号)から、ファイルと行を読む
 */
TEST_F(TagJumpTargetTest, BorlandMessage)
{
	const auto text = std::format(L"Error E2209 {} 12: Unable to open include file\r\n", Path(L"sub\\a.txt"));
	SCOPED_TRACE(text);

	const auto result = Read(text);
	EXPECT_THAT(result.bFound, IsTrue());
	EXPECT_THAT(result.strFile, StrEq(Path(L"sub\\a.txt")));
	EXPECT_THAT(result.nLine, Eq(12));
	EXPECT_THAT(result.nColumn, Eq(0));
}

/*!
 * @brief ジャンプ先が無い行・無い行番号では、見つからない
 */
TEST_F(TagJumpTargetTest, NotFound)
{
	for (const auto& [text, nLineY] : { std::pair{ L"hello world\r\n", 0 }, std::pair{ L"", 0 }, std::pair{ L"hello\r\n", 1 } }) {
		SCOPED_TRACE(text);

		CDocLineMgr cDocLineMgr;
		if (*text) {
			cDocLineMgr.AddNewLine()->SetDocLineString(std::wstring_view(text), false);
		}
		EXPECT_THAT(static_cast<bool>(cmd::tagjump::GetTagJumpTarget(cDocLineMgr, CLogicInt(nLineY), false)), IsFalse());
	}
}

namespace tagjump_test {

using grep_test::Contains;
using window_test::EditWindowTest;
using window_test::FakeWindow;
using window_test::LongPath;
using window_test::OwnWindow;

// ---------------------------------------------------------------------------
// Grep の結果からのタグジャンプ
// ---------------------------------------------------------------------------

/*!
	@brief タグジャンプのテスト

	ジャンプ先のウィンドウは FakeWindow に代わりをさせる。
	新しいウィンドウで開くときも、プロセスは起動しない。CreateProcessW をモックにして、起動を終えたことにする。
*/
struct GrepTagJumpTest : public EditWindowTest {
	SShare_TagJump& history = GetDllShareData().m_sTagJump;
	const int savedHistoryNum = history.m_TagJumpNum;
	const int savedHistoryTop = history.m_TagJumpTop;

	std::unique_ptr<FakeWindow> newWindow;	//!< 新しいプロセスが開いたウィンドウ
	cxx::HandleHolder process;				//!< プロセスのハンドルの代わり
	cxx::HandleHolder initEvent;			//!< 起動完了イベント
	std::wstring commandLine;
	DWORD creationFlags = 0;

	void SetUp() override
	{
		EditWindowTest::SetUp();
		history.m_TagJumpNum = 0;
		history.m_TagJumpTop = 0;
	}

	void TearDown() override
	{
		newWindow.reset();
		Kernel32::resetInstance();
		history.m_TagJumpNum = savedHistoryNum;
		history.m_TagJumpTop = savedHistoryTop;
		EditWindowTest::TearDown();
	}

	//! 2 行 3 桁に一致が 1 つあるファイルを作り、そのパスを返す
	std::wstring AddTarget() const
	{
		folder.AddFile(L"a.txt", "none\r\n  HIT\r\n");
		return LongPath(folder.Path() / L"a.txt");
	}

	//! Grep を実行し、結果の行にカーソルを置いて、その位置を返す
	CLogicPoint GrepAndSelectResult(std::wstring_view opt, int column = 0) const
	{
		const auto args = std::format(LR"(-GREPMODE -GKEY="HIT" -GFILE="*.txt" -GFOLDER="{}" -GOPT={})", folder.Path().native(), opt);
		EXPECT_THAT(RunGrep(ParseGrepCommandLine(args)), Eq(1u));

		// 見出しを出さないので、検索キーを含むのは結果の行だけ
		int resultLine = -1;
		int y = 0;
		for (auto pLine = pcEditDoc->m_cDocLineMgr.GetDocLineTop(); pLine; pLine = pLine->GetNextLine(), ++y) {
			if (Contains(std::wstring_view(pLine->GetPtr(), size_t(int(pLine->GetLengthWithEOL()))), L"HIT")) {
				resultLine = y;
			}
		}
		EXPECT_THAT(resultLine, Ge(0));

		const CLogicPoint pos(column, resultLine);
		SetCaretPos(pos);
		return pos;
	}

	//! カーソルの行からタグジャンプする
	static bool Jump(bool bClose = false)
	{
		return pcEditWnd->GetActiveView().GetCommander().Command_TAGJUMP(bClose);
	}

	/*!
		新しいウィンドウのプロセスの起動を代わる

		呼び出し元は、起動した後に起動完了イベントを作って待つ。同じ名前のイベントを先にシグナルの状態で作っておくと、
		呼び出し元はそれを開いて、すぐに「起動を終えた」とみなす。スレッドも待ち時間も要らない。

		@param path 起動したウィンドウが開くファイル。空なら、ウィンドウを開かない
	*/
	void ExpectProcessStart(const std::wstring& path)
	{
		InstallKernel32([this, path](LPWSTR lpCommandLine, DWORD dwCreationFlags, LPPROCESS_INFORMATION pi) {
			commandLine = lpCommandLine;
			creationFlags = dwCreationFlags;

			const auto threadId = ::GetCurrentThreadId();
			const auto eventName = std::format(GSTR_EVENT_SAKURA_EP_INITIALIZED, threadId);
			initEvent = ::CreateEventW(nullptr, TRUE, TRUE, eventName.c_str());
			process = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
			if (!path.empty()) {
				newWindow = std::make_unique<FakeWindow>(path);
			}

			// ハンドルは呼び出し元が閉じるので、複製を渡す
			const auto hSelf = ::GetCurrentProcess();
			pi->dwProcessId = ::GetCurrentProcessId();
			pi->dwThreadId = threadId;
			return ::DuplicateHandle(hSelf, process.get(), hSelf, &pi->hProcess, 0, FALSE, DUPLICATE_SAME_ACCESS)
				&& ::DuplicateHandle(hSelf, process.get(), hSelf, &pi->hThread, 0, FALSE, DUPLICATE_SAME_ACCESS);
		});
	}

	//! プロセスの起動が失敗するようにする
	void ExpectProcessFailure()
	{
		InstallKernel32([](LPWSTR, DWORD, LPPROCESS_INFORMATION) { return false; });
	}

	//! ウィンドウを閉じる要求が出ていたら取り出す(pcEditWnd のビューは親が無いので、スレッドのメッセージになる)
	static bool TakeCloseRequest()
	{
		MSG msg{};
		const auto threadMessage = reinterpret_cast<HWND>(LONG_PTR(-1));
		return ::PeekMessageW(&msg, threadMessage, MYWM_CLOSE, MYWM_CLOSE, PM_REMOVE) != FALSE;
	}

private:
	//! CreateProcessW を 1 回だけ start に代わらせる。Grep には本物の API を使わせたいので、Grep の後に呼ぶ
	template<class TStart>
	static void InstallKernel32(TStart start)
	{
		Kernel32::setInstance<MockKernel32>();
		auto& kernel32 = static_cast<MockKernel32&>(*Kernel32::getInstance());
		EXPECT_CALL(kernel32, GetModuleFileNameW(_, _, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(kernel32, FindResourceG(_, _, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(kernel32, LoadResource(_, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(kernel32, SizeofResource(_, _)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(kernel32, LockResource(_)).WillRepeatedly(::testing::DoDefault());
		EXPECT_CALL(kernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
			.WillOnce([start](LPCWSTR, LPWSTR lpCommandLine, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD dwCreationFlags, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION pi) -> BOOL {
				return start(lpCommandLine, dwCreationFlags, pi) ? TRUE : FALSE;
			});
	}
};

//! 開いているファイルなら、そのウィンドウのカーソルを一致の位置に移す(ノーマル・ファイル毎・ベースフォルダー表示)
TEST_F(GrepTagJumpTest, JumpsToOpenedWindow)
{
	FakeWindow target(AddTarget());
	for (const auto opt : { L"XH1", L"XH2", L"XH1B" }) {
		ResetDocument();
		target.ClearCaretPositions();
		GrepAndSelectResult(opt);
		EXPECT_THAT(Jump(), IsTrue()) << opt;
		EXPECT_THAT(target.CaretPositions(), ::testing::ElementsAre(CLogicPoint(2, 1))) << opt;
	}
	EXPECT_THAT(TakeCloseRequest(), IsFalse());
}

//! 無題のウィンドウの結果の行(:HWND: のタグ)なら、ファイル名ではなく、ハンドルのウィンドウに移る
TEST_F(GrepTagJumpTest, JumpsToWindowOfHwndTag)
{
	FakeWindow target(L"");
	AddString(std::format(L":HWND:[{:08x}]無題1(3,2): x\r\n", reinterpret_cast<std::uintptr_t>(target.GetHwnd())));
	SetCaretPos(CLogicPoint(0, 0));

	EXPECT_THAT(Jump(), IsTrue());
	EXPECT_THAT(target.CaretPositions(), ::testing::ElementsAre(CLogicPoint(1, 2)));
}

//! タグジャンプした後に「タグジャンプバック」をすると、結果のウィンドウの元の位置に戻る
TEST_F(GrepTagJumpTest, JumpBackReturnsToOriginalPosition)
{
	FakeWindow target(AddTarget());
	const auto resultPos = GrepAndSelectResult(L"XH1", 3);
	OwnWindow own;

	ASSERT_THAT(Jump(), IsTrue());
	SetCaretPos(CLogicPoint(0, 0));
	ASSERT_THAT(GetCaretPos(), Eq(CLogicPoint(0, 0)));

	ExecEditorCommand(F_TAGJUMPBACK);
	EXPECT_THAT(GetCaretPos(), Eq(resultPos));
	EXPECT_THAT(history.m_TagJumpNum, Eq(0));
}

//! 自分のウィンドウが開いているファイルなら、自分のカーソルを移し、自分に移ったことを返す
TEST_F(GrepTagJumpTest, JumpToSelf)
{
	const auto path = AddTarget();
	AddString(L"111\r\n222\r\n333\r\n");
	SetCaretPos(CLogicPoint(0, 0));
	pcEditDoc->m_cDocFile.SetFilePath(path.c_str());
	OwnWindow own;

	bool jumpedToSelf = false;
	EXPECT_THAT(pcEditWnd->GetActiveView().TagJumpSub(path.c_str(), CMyPoint(2, 3), false, false, &jumpedToSelf), IsTrue());
	EXPECT_THAT(jumpedToSelf, IsTrue());
	EXPECT_THAT(GetCaretPos(), Eq(CLogicPoint(1, 2)));
}

//! 行の指定が無ければカーソルを移さない。桁の指定だけが無ければ行の先頭に移す
TEST_F(GrepTagJumpTest, PositionIsOptional)
{
	const auto path = AddTarget();
	FakeWindow target(path);
	auto& view = pcEditWnd->GetActiveView();

	bool jumpedToSelf = true;
	EXPECT_THAT(view.TagJumpSub(path.c_str(), CMyPoint(5, 0), false, false, &jumpedToSelf), IsTrue());
	EXPECT_THAT(jumpedToSelf, IsFalse());
	EXPECT_THAT(target.CaretPositions(), IsEmpty());

	EXPECT_THAT(view.TagJumpSub(path.c_str(), CMyPoint(0, 3)), IsTrue());
	EXPECT_THAT(target.CaretPositions(), ::testing::ElementsAre(CLogicPoint(0, 2)));
}

//! 設定ファイルからの相対パス(キーワードヘルプからのジャンプ)は、設定ファイルのフォルダーのファイルとして開く
TEST_F(GrepTagJumpTest, RelativePathFromIniFolder)
{
	constexpr auto fileName = L"sakura_test_tagjump_relative.txt";
	FakeWindow target(LongPath(GetIniFileName().replace_filename(fileName)));

	EXPECT_THAT(pcEditWnd->GetActiveView().TagJumpSub(fileName, CMyPoint(1, 1), false, true), IsTrue());
	EXPECT_THAT(target.CaretPositions(), ::testing::ElementsAre(CLogicPoint(0, 0)));
}

//! 開いていないファイルなら、一致の位置を渡して新しいウィンドウで開き、起動を待つ
TEST_F(GrepTagJumpTest, OpensFileInNewWindow)
{
	const auto path = AddTarget();
	GrepAndSelectResult(L"XH1");
	ExpectProcessStart(path);

	EXPECT_THAT(Jump(), IsTrue());
	EXPECT_THAT(commandLine, ::testing::HasSubstr(path));
	EXPECT_THAT(commandLine, ::testing::HasSubstr(L" -X=3"));
	EXPECT_THAT(commandLine, ::testing::HasSubstr(L" -Y=2"));
	// 止めた状態で起動するのは、起動を待つときだけ
	EXPECT_THAT(creationFlags & CREATE_SUSPENDED, Ne(0u));
	// 位置はコマンドラインで渡したので、メッセージでは移さない
	ASSERT_THAT(newWindow, NotNull());
	EXPECT_THAT(newWindow->CaretPositions(), IsEmpty());
}

//! 新しいウィンドウのプロセスを起動できなければ、メッセージを出して失敗にする
TEST_F(GrepTagJumpTest, FailsWhenProcessDoesNotStart)
{
	AddTarget();
	GrepAndSelectResult(L"XH1");
	ExpectProcessFailure();
	EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).WillOnce(Return(IDOK));

	EXPECT_THAT(Jump(true), IsFalse());
	EXPECT_THAT(TakeCloseRequest(), IsFalse());
}

//! プロセスは起動したが、ファイルを開いたウィンドウが無ければ失敗にし、元のウィンドウは閉じない
TEST_F(GrepTagJumpTest, FailsWhenFileIsNotOpened)
{
	AddTarget();
	GrepAndSelectResult(L"XH1");
	ExpectProcessStart(L"");

	EXPECT_THAT(Jump(true), IsFalse());
	EXPECT_THAT(TakeCloseRequest(), IsFalse());
}

//! 「閉じてタグジャンプ」は、移った後に元のウィンドウを閉じる要求を出す
TEST_F(GrepTagJumpTest, CloseAfterJump)
{
	FakeWindow target(AddTarget());
	GrepAndSelectResult(L"XH1");

	EXPECT_THAT(Jump(true), IsTrue());
	EXPECT_THAT(target.CaretPositions(), ::testing::ElementsAre(CLogicPoint(2, 1)));
	EXPECT_THAT(TakeCloseRequest(), IsTrue());
}

//! タグジャンプをしていなければ、「タグジャンプバック」は何もしない
TEST_F(GrepTagJumpTest, JumpBackWithoutHistory)
{
	AddString(L"111\r\n222\r\n");
	OwnWindow own;
	SetCaretPos(CLogicPoint(1, 1));

	ExecEditorCommand(F_TAGJUMPBACK);
	EXPECT_THAT(GetCaretPos(), Eq(CLogicPoint(1, 1)));
	EXPECT_THAT(history.m_TagJumpNum, Eq(0));
}

//! 元のウィンドウが閉じられていたら、どこにも移らない。その記録は使い終わる
TEST_F(GrepTagJumpTest, JumpBackToClosedWindow)
{
	FakeWindow other(L"");
	TagJump tagJump{};
	{
		const FakeWindow closed(L"");
		tagJump.hwndReferer = closed.GetHwnd();
	}
	CTagJumpManager().PushTagJump(&tagJump);

	ExecEditorCommand(F_TAGJUMPBACK);
	EXPECT_THAT(other.CaretPositions(), IsEmpty());
	EXPECT_THAT(history.m_TagJumpNum, Eq(0));
}

//! 記録が上限を超えたら、古いものから捨てる。取り出す順は新しいものから
TEST_F(GrepTagJumpTest, HistoryKeepsLatest)
{
	CTagJumpManager manager;
	TagJump tagJump{};
	for (int i = 0; i <= MAX_TAGJUMPNUM; ++i) {
		tagJump.point = CLogicPoint(i, 0);
		manager.PushTagJump(&tagJump);
	}
	EXPECT_THAT(history.m_TagJumpNum, Eq(int(MAX_TAGJUMPNUM)));

	for (int i = MAX_TAGJUMPNUM; 0 < i; --i) {
		ASSERT_THAT(manager.PopTagJump(&tagJump), IsTrue()) << i;
		ASSERT_THAT(tagJump.point, Eq(CLogicPoint(i, 0))) << i;
	}
	EXPECT_THAT(manager.PopTagJump(&tagJump), IsFalse());
}

} // namespace tagjump_test
