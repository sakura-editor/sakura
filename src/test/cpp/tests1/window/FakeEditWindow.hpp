/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#ifndef SAKURA_TESTS1_WINDOW_FAKEEDITWINDOW_HPP_
#define SAKURA_TESTS1_WINDOW_FAKEEDITWINDOW_HPP_
#pragma once

#include "grep/GrepTestSuite.hpp"

#include "config/system_constants.h"
#include "util/os/MockUser32.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

/*!
	@brief 編集ウィンドウの代わりと、それを使うテストの土台

	タグジャンプ(移り先・戻り先のウィンドウ)と、閉じるときの保存確認(無題の番号)のテストで使う。
*/
namespace window_test {

using grep_test::CurrentDirectoryGuard;
using grep_test::GrepTestSuite;
using grep_test::TempFolder;

/*!
	@brief 編集ウィンドウの代わりをするウィンドウ

	編集ウィンドウと同じクラス名のメッセージ専用ウィンドウを作り、編集ウィンドウの一覧に載せる。
	ファイル名の問い合わせ(MYWM_GETFILEINFO)に答え、カーソルの移動(MYWM_SETCARETPOS)を記録する。
	ウィンドウクラスは WindowClass で登録しておく。
*/
class FakeWindow {
public:
	//! ウィンドウクラスの登録
	class WindowClass {
	public:
		WindowClass()
		{
			WNDCLASSEXW wc{};
			wc.cbSize = sizeof(wc);
			wc.lpfnWndProc = WndProc;
			wc.hInstance = ::GetModuleHandleW(nullptr);
			wc.lpszClassName = GSTR_EDITWINDOWNAME;
			EXPECT_THAT(::RegisterClassExW(&wc), Ne(0));
		}

		~WindowClass()
		{
			::UnregisterClassW(GSTR_EDITWINDOWNAME, ::GetModuleHandleW(nullptr));
		}

		WindowClass(const WindowClass&) = delete;
		WindowClass& operator=(const WindowClass&) = delete;
	};

	//! path は開いているファイル。nId は無題の番号
	explicit FakeWindow(std::wstring path, int nId = 0)
		: m_path(std::move(path))
		, m_hWnd(::CreateWindowExW(0, GSTR_EDITWINDOWNAME, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, ::GetModuleHandleW(nullptr), nullptr))
	{
		EXPECT_THAT(m_hWnd, NotNull());
		::SetWindowLongPtrW(m_hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

		// 編集ウィンドウの一覧に載せる
		auto& nodes = GetDllShareData().m_sNodes;
		EditNode node{};
		node.m_nGroup = 1;
		node.m_hWnd = m_hWnd;
		node.m_nId = nId;
		nodes.m_pEditArr[nodes.m_nEditArrNum] = node;
		++nodes.m_nEditArrNum;
	}

	virtual ~FakeWindow()
	{
		// 一覧から外してから、ウィンドウを閉じる
		auto& nodes = GetDllShareData().m_sNodes;
		const auto first = nodes.m_pEditArr;
		const auto last = std::remove_if(first, first + nodes.m_nEditArrNum, [this](const EditNode& node) { return node.m_hWnd == m_hWnd; });
		nodes.m_nEditArrNum = int(last - first);

		::SetWindowLongPtrW(m_hWnd, GWLP_USERDATA, 0);
		::DestroyWindow(m_hWnd);
	}

	FakeWindow(const FakeWindow&) = delete;
	FakeWindow& operator=(const FakeWindow&) = delete;

	HWND GetHwnd() const noexcept { return m_hWnd; }

	//! 移動するように言われた位置(順に)
	const std::vector<CLogicPoint>& CaretPositions() const noexcept { return m_caretPositions; }

	void ClearCaretPositions() noexcept { m_caretPositions.clear(); }

protected:
	virtual LRESULT OnMessage(UINT uMsg, WPARAM wParam, LPARAM lParam)
	{
		auto& work = GetDllShareData().m_sWorkBuffer;
		switch (uMsg) {
		case MYWM_GETFILEINFO:
			work.m_EditInfo_MYWM_GETFILEINFO = EditInfo();
			work.m_EditInfo_MYWM_GETFILEINFO.m_szPath.Assign(m_path.c_str());
			return 0;
		case MYWM_SETCARETPOS:
			m_caretPositions.push_back(work.m_LogicPoint);
			return 0;
		default:
			return ::DefWindowProcW(m_hWnd, uMsg, wParam, lParam);
		}
	}

private:
	static LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
	{
		if (const auto self = reinterpret_cast<FakeWindow*>(::GetWindowLongPtrW(hWnd, GWLP_USERDATA))) {
			return self->OnMessage(uMsg, wParam, lParam);
		}
		return ::DefWindowProcW(hWnd, uMsg, wParam, lParam);
	}

	std::wstring m_path;
	HWND m_hWnd;
	std::vector<CLogicPoint> m_caretPositions;
};

/*!
	@brief テストの編集ウィンドウ(pcEditWnd)に、ウィンドウを持たせる

	pcEditWnd はウィンドウを作らないので、ハンドルが無い。このオブジェクトがある間だけハンドルを持たせ、
	ファイル名の問い合わせとカーソルの移動は、pcEditWnd の本物の処理に渡す。
*/
class OwnWindow final : public FakeWindow {
public:
	explicit OwnWindow(int nId = 0)
		: FakeWindow(L"", nId)
	{
		GrepTestSuite::pcEditWnd->m_hWnd = GetHwnd();
	}

	~OwnWindow() override
	{
		GrepTestSuite::pcEditWnd->m_hWnd = nullptr;
	}

protected:
	LRESULT OnMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) override
	{
		if (uMsg == MYWM_GETFILEINFO || uMsg == MYWM_SETCARETPOS) {
			return GrepTestSuite::pcEditWnd->DispatchEvent(GetHwnd(), uMsg, wParam, lParam);
		}
		return ::DefWindowProcW(GetHwnd(), uMsg, wParam, lParam);
	}
};

//! 製品のコードがウィンドウを探すときと同じ、長い名前のパスにする(CI の一時フォルダーは短い名前)
inline std::wstring LongPath(const std::filesystem::path& path)
{
	std::wstring buffer(MAX_PATH, L'\0');
	const auto length = ::GetLongPathNameW(path.c_str(), buffer.data(), DWORD(buffer.size()));
	if (length == 0 || buffer.size() <= length) {
		return path.native();	// ファイルが無いときは、そのまま
	}
	buffer.resize(length);
	return buffer;
}

//! タグジャンプと、閉じるときの保存確認のテストの共通部分
struct EditWindowTest : public GrepTestSuite {
	TempFolder folder;
	CurrentDirectoryGuard currentDirectoryGuard;
	FakeWindow::WindowClass windowClass;
	CommonSetting_TabBar savedTabBar = GetDllShareData().m_Common.m_sTabBar;
	MockUser32* user32 = nullptr;

	void SetUp() override
	{
		GrepTestSuite::SetUp();
		user32 = static_cast<MockUser32*>(User32::getInstance());
		EXPECT_CALL(*user32, MessageBeep(_)).WillRepeatedly(Return(TRUE));
		EXPECT_CALL(*user32, MsgWaitForMultipleObjects(_, _, _, _, _)).WillRepeatedly(::testing::DoDefault());
		// 個別のテストで期待を足したもの以外のメッセージ表示を検出する
		EXPECT_CALL(*user32, MessageBoxExW(_, _, _, _, _)).Times(0);

		GetDllShareData().m_Common.m_sTabBar.m_bDispTabWnd = FALSE;
	}

	void TearDown() override
	{
		GetDllShareData().m_Common.m_sTabBar = savedTabBar;
		GrepTestSuite::TearDown();
	}
};

} // namespace window_test

#endif /* SAKURA_TESTS1_WINDOW_FAKEEDITWINDOW_HPP_ */
