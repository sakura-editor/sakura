/*!	@file
	@brief WSH Manager

	@date 2009.10.29 syat CWSH.cppから切り出し
*/
/*
	Copyright (C) 2002, 鬼, genta
	Copyright (C) 2003, FILE
	Copyright (C) 2004, genta
	Copyright (C) 2005, FILE, zenryaku
	Copyright (C) 2009, syat
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/

#include "StdAfx.h"
#include "macro/CWSHManager.h"
#include "macro/CWSH.h"
#include "macro/CEditorIfObj.h"
#include "view/CEditView.h"
#include "io/CTextStream.h"
#include "util/os.h"
#include "macro/CMacroFactory.h"

void MacroError(BSTR Description, BSTR Source, void *Data)
{
	CEditView *View = reinterpret_cast<CEditView*>(Data);
	MessageBox(View->GetHwnd(), Description, Source, MB_ICONERROR);
}

CWSHMacroManager::CWSHMacroManager(std::wstring const AEngineName) : m_EngineName(AEngineName)
{
	return;
}

CWSHMacroManager::~CWSHMacroManager()
{
	return;
}

/** WSHマクロの実行

	@param EditView [in] 操作対象EditView
	
	@date 2007.07.20 genta : flags追加
*/
bool CWSHMacroManager::ExecKeyMacro(CEditView *EditView, int flags) const
{
	auto Engine = std::make_unique<CWSHClient>(m_EngineName.c_str(), MacroError, EditView);
	bool bRet = false;
	if(Engine->m_Valid)
	{
		//インターフェースオブジェクトの登録
		auto disp = CIfObj::make_instance<CEditorIfObj>();
		using CWSHIfObjPtr = CWSHIfObj*;
		auto objEditor = CWSHIfObjPtr(static_cast<LPDISPATCH>(disp));

		objEditor->ReadyMethods( EditView, flags );
		Engine->AddInterfaceObject( objEditor );
		for( CWSHIfObj::ListIter it = m_Params.begin(); it != m_Params.end(); it++ ) {
			(*it)->ReadyMethods( EditView, flags );
			Engine->AddInterfaceObject(*it);
		}

		bRet = Engine->Execute(m_Source);
	}
	return bRet;
}

/*!
 * @brief WSHマクロの読み込み（ファイルから）
 *
 * @param[in] hInstance インスタンスハンドル(未使用)
 * @param[in] pszPath   ファイルのパス
 */
BOOL CWSHMacroManager::LoadKeyMacro(
	HINSTANCE hInstance [[maybe_unused]],
	const WCHAR* pszPath
)
{
	//ソース読み込み -> m_Source
	m_Source.clear();
	
	CTextInputStream in(pszPath);
	if (!in) {
		ResetReady();
		return FALSE;
	}

	while(in){
		m_Source+=in.ReadLineW()+L"\r\n";
	}

	SetReady();

	return TRUE;
}

/*!
 * @brief WSHマクロの読み込み（文字列から）
 *
 * @param[in] hInstance インスタンスハンドル(未使用)
 * @param[in] pszCode   マクロコード
 */
BOOL CWSHMacroManager::LoadKeyMacroStr(
	HINSTANCE hInstance [[maybe_unused]],
	const WCHAR* pszCode
)
{
	//ソース読み込み -> m_Source
	m_Source = pszCode;

	SetReady();

	return TRUE;
}

CMacroManagerBase* CWSHMacroManager::Creator(const WCHAR* FileExt)
{
	WCHAR FileExtWithDot[1024], FileType[1024], EngineName[1024]; //1024を超えたら後は知りません
	
	wcscpy( FileExtWithDot, L"." );
	wcscat( FileExtWithDot, FileExt );

	if(ReadRegistry(HKEY_CLASSES_ROOT, FileExtWithDot, nullptr, FileType, 1024))
	{
		::wcsncat_s(FileType, L"\\ScriptEngine", _TRUNCATE);
		if(ReadRegistry(HKEY_CLASSES_ROOT, FileType, nullptr, EngineName, 1024))
		{
			return new CWSHMacroManager(EngineName);
		}
	}
	return nullptr;
}

void CWSHMacroManager::declare()
{
	//暫定
	CMacroFactory::getInstance()->RegisterCreator(Creator);
}

//インターフェースオブジェクトを追加する
void CWSHMacroManager::AddParam( CWSHIfObj* param )
{
	m_Params.push_back( param );
}

//インターフェースオブジェクト達を追加する
void CWSHMacroManager::AddParam( CWSHIfObj::List& params )
{
	m_Params.insert( m_Params.end(), params.begin(), params.end() );
}

//インターフェースオブジェクトを削除する
void CWSHMacroManager::ClearParam()
{
	m_Params.clear();
}
