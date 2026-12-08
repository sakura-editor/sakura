/*!	@file
	@brief 1行入力ダイアログボックス

	@author Norio Nakatani
	@date	1998/05/31 作成
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2018-2026, Sakura Editor Organization

	This source code is designed for sakura editor.
	Please contact the copyright holder to use this code for other purpose.
*/
#ifndef SAKURA_CDLGINPUT1_43CB765B_D257_4DBC_85E9_D2587B7E9D8E_H_
#define SAKURA_CDLGINPUT1_43CB765B_D257_4DBC_85E9_D2587B7E9D8E_H_
#pragma once

#include "util/design_template.h"
#include "window/CCustomizedWnd.hpp"

#include <span>
#include <string>
#include <string_view>

class CDlgInput1;

/*-----------------------------------------------------------------------
クラスの宣言
-----------------------------------------------------------------------*/
/*!
 * @brief １行入力ダイアログボックス
 */
class CDlgInput1 : public TSakuraSingleton<CDlgInput1>, public CCustomizedWnd
{
private:
	using SBuffer = std::span<WCHAR>;
	using SFuncType = std::function<int(HWND, std::wstring_view, size_t)>;

	using Base = CCustomizedWnd;
	using Me = CDlgInput1;
	using MePtr = Me*;

public:
	static INT_PTR CALLBACK DlgProc(
		HWND hWndDlg,
		UINT uMsg,
		WPARAM wParam,
		LPARAM lParam
	);

	static int NoValidation(HWND hWndDlg, std::wstring_view text, size_t cchBuffer);

	/*!
	 * @brief モーダルダイアログの表示
	 *
	 * @note 移行先実装。
	 *
	 * @param hWndOwner [in, opt] オーナーウィンドウのハンドル
	 * @param title [in] タイトル文字列
	 * @param message [in] メッセージ文字列
	 * @param buffer [out] 入力値を受け取るバッファ
	 */
	BOOL DoModal(
		_In_opt_ HWND hWndOwner,
		std::wstring_view title,
		std::wstring_view message,
		std::span<WCHAR> buffer,
		const std::optional<SFuncType>& optFunc = std::nullopt
	);

	/*!
	 * @brief モーダルダイアログの表示
	 *
	 * @note 移行元実装。
	 *
	 * @param [in, opt] モジュールハンドル。
	 * @param hWndOwner [in, opt] オーナーウィンドウのハンドル
	 * @param pszTitle [in] タイトル文字列
	 * @param pszMessage [in] メッセージ文字列
	 * @param cchMaxTextLength [in] 入力可能文字数
	 * @param pszText [in, out] 入力値を受け取るバッファ
	 *
	 * @note 既存コード互換用に残しておく
	 */
	BOOL DoModal(
		_Reserved_ HINSTANCE unusedArg1 [[maybe_unused]],
		_In_opt_ HWND hWndOwner,
		_In_z_ const WCHAR* pszTitle,
		_In_z_ const WCHAR* pszMessage,
		size_t cchMaxTextLength,
		_Inout_updates_z_(cchMaxTextLength + 1) WCHAR* pszText
	)
	{
		assert(pszTitle);
		assert(pszMessage);
		assert(0 < cchMaxTextLength);

		// 移行先実装を呼び出す
		return DoModal(
			hWndOwner,
			pszTitle,
			pszMessage,
			std::span{ pszText, cchMaxTextLength + 1 }
		);
	}

	/*!
	 * @brief モーダルダイアログの表示
	 *
	 * @note std::wstringをバッファにする版。
	 *
	 * @param hWndOwner [in, opt] オーナーウィンドウのハンドル
	 * @param title [in] タイトル文字列
	 * @param message [in] メッセージ文字列
	 * @param buffer [out] 入力値を受け取るバッファ。呼び出し側で適切なサイズにresizeすること。
	 */
	BOOL DoModal(
		_In_opt_ HWND hWndOwner,
		std::wstring_view title,
		std::wstring_view message,
		std::wstring& buffer,
		const std::optional<SFuncType>& optFunc = std::nullopt
	)
	{
		// 移行先実装を呼び出す
		return DoModal(
			hWndOwner,
			title,
			message,
			std::span{ buffer.data(), buffer.length() + 1 },
			optFunc
		);
	}

	/*!
	 * @brief モーダルダイアログの表示
	 *
	 * @param hWndOwner [in, opt] オーナーウィンドウのハンドル
	 * @param title [in] タイトル文字列
	 * @param message [in] メッセージ文字列
	 * @param buffer [out] 入力値を受け取るバッファ
	 */
	template <basis::NullTerminatedStringConstructible<WCHAR> A1, basis::NullTerminatedStringConstructible<WCHAR> A2, typename A3>
		requires (!std::is_same_v<A1, std::wstring_view> && !std::is_same_v<A2, std::wstring_view>)
	BOOL DoModal(
		_In_opt_ HWND hWndOwner,
		const A1& title,
		const A2& message,
		A3&& buffer,
		const std::optional<SFuncType>& optFunc = std::nullopt
	)
	{
		// 引数はNULL終端文字列として扱う。
		const auto _Title = cxx::NullTerminatedString{ title };
		const auto _Message = cxx::NullTerminatedString{ message };

		// 文字列を受け取る版を呼び出す
		return DoModal(
			hWndOwner,
			_Title.str(),
			_Message.str(),
			std::forward<A3>(buffer),
			optFunc
		);
	}

	/*!
	 * @brief モーダルダイアログの表示
	 *
	 * @param hWndOwner [in, opt] オーナーウィンドウのハンドル
	 * @param pszTitle [in] タイトル文字列
	 * @param pszMessage [in] メッセージ文字列
	 * @param pBuffer [in, out] 入力値を受け取るバッファ
	 * @param cchBuffer [in] 入力値を受け取るバッファのサイズ。NUL終端を含むサイズを指定する。
	 *
	 * @note 直接呼ばないでください。
	 * @note この関数の動作はモックで上書き可能。
	 */
	virtual BOOL DoModal(
		_In_opt_ HWND hWndOwner,
		_In_z_ LPCWSTR pszTitle,
		_In_z_ LPCWSTR pszMessage,
		_Inout_updates_z_(cchBuffer) LPWSTR pBuffer,
		size_t cchBuffer
	);

	INT_PTR	DispatchDlgEvent(HWND hWndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
	LRESULT	DispatchEvent(HWND hWndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) override;

	int		GetDlgData(HWND hWndDlg);
	void	SetDlgData(HWND hWndDlg) const;

	bool	OnInitDialog(HWND hWndDlg, HWND hWndFocus, LPARAM lParam);
	void	OnCommand(HWND hWnd, int id, HWND hWndCtl, UINT notifyCode);

	HWND			m_hWnd;		/* このダイアログのハンドル */

	std::wstring	m_Title;	/* ダイアログタイトル */
	std::wstring	m_Message;	/* メッセージ */
	SBuffer			m_Text;		/* テキスト */

	SFuncType		m_Func = &NoValidation;
};

#endif /* SAKURA_CDLGINPUT1_43CB765B_D257_4DBC_85E9_D2587B7E9D8E_H_ */
