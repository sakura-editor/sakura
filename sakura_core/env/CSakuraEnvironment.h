/*! @file */
/*
	Copyright (C) 2008, kobake
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#ifndef SAKURA_CSAKURAENVIRONMENT_4B226B3A_5208_4C29_9D2E_E42DA8EFD875_H_
#define SAKURA_CSAKURAENVIRONMENT_4B226B3A_5208_4C29_9D2E_E42DA8EFD875_H_
#pragma once

#include "basis/primitive.h"

#include <span>
#include <string>

struct DLLSHAREDATA;

class CEditWnd;

DLLSHAREDATA& GetDllShareData();

class CSakuraEnvironment{
public:
	static CEditWnd* GetMainWindow();
	static void ExpandParameter(const wchar_t* pszSource, wchar_t* pszBuffer, int nBufferLen);
	static std::wstring GetDlgInitialDir(bool bControlProcess = false);

	static bool ResolvePath(
		std::span<WCHAR> path
	);

	template <basis::WritableBuffer<WCHAR> A>
		requires (!std::is_same_v<A, std::span<WCHAR>>)
	static bool ResolvePath(
		A& path
	)
	{
		auto buffer = std::span<WCHAR>{ path };
		return ResolvePath(buffer);
	}


private:
	static const wchar_t* _ExParam_SkipCond(const wchar_t* pszSource, int part); // Mar. 31, 2003 genta ExpandParameter補助関数
	static int _ExParam_Evaluate( const wchar_t* pCond );
};

//ウィンドウ管理
/* 指定ウィンドウが、編集ウィンドウのフレームウィンドウかどうか調べる */
BOOL IsSakuraMainWindow( HWND hWnd );

namespace env {

/*!
 * @brief 共有メモリ依存オブジェクトの基底クラス
 *
 * @note 初期化する前に共有メモリを初期化しておく必要がある。
 */
struct ShareDataClient {
	DLLSHAREDATA* m_pShareData = &GetDllShareData();
};

} // namespace env

#endif /* SAKURA_CSAKURAENVIRONMENT_4B226B3A_5208_4C29_9D2E_E42DA8EFD875_H_ */
