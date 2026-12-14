/*!	@file
	@brief キーボードマクロ

	@author Norio Nakatani

	@date 20011229 aroka バグ修正、コメント追加
	YAZAKI 組替え
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2001, aroka
	Copyright (C) 2002, YAZAKI, aroka, genta
	Copyright (C) 2004, genta
	Copyright (C) 2018-2026, Sakura Editor Organization

	This source code is designed for sakura editor.
	Please contact the copyright holder to use this code for other purpose.
*/

#include "StdAfx.h"
#include "macro/CKeyMacroMgr.h"

#include "macro/CMacro.h"
#include "macro/CSMacroMgr.h"// 2002/2/10 aroka
#include "charset/charcode.h"
#include "mem/CMemory.h"
#include "CMacroFactory.h"
#include "io/CTextStream.h"
#include "util/file.h"
#include "CSelectLang.h"
#include "mem/CNativeW.h"

CKeyMacroMgr::CKeyMacroMgr()
{
	return;
}

CKeyMacroMgr::~CKeyMacroMgr()
{
	return;
}

/*! キーマクロのバッファにデータ追加
	機能番号と、引数ひとつを追加版。
	@date 2002.2.2 YAZAKI pcEditViewも渡すようにした。
*/
void CKeyMacroMgr::Append(
	EFunctionCode	nFuncID,
	const LPARAM*	lParams,
	CEditView*		pcEditView
)
{
	auto macro = std::make_unique<CMacro>(nFuncID);
	macro->AddLParam( lParams, pcEditView );
	m_Buffer.emplace_back(std::move(macro));
}

/*! キーボードマクロの保存
	エラーメッセージは出しません。呼び出し側でよきにはからってください。
*/
BOOL CKeyMacroMgr::SaveKeyMacro( HINSTANCE hInstance, const WCHAR* pszPath ) const
{
	CTextOutputStream out(pszPath);
	if(!out){
		return FALSE;
	}

	//最初のコメント
	out.WriteF(LS(STR_ERR_DLGKEYMACMGR1));

	//マクロ内容
	for (const auto& macro : m_Buffer) {
		macro->Save(hInstance, out);
	}

	out.Close();
	return TRUE;
}

/** キーボードマクロの実行
	CMacroに委譲。
	
	@date 2007.07.20 genta flags追加．CMacro::Exec()に
		FA_FROMMACROを含めた値を渡す．
*/
bool CKeyMacroMgr::ExecKeyMacro( CEditView* pcEditView, int flags ) const
{
	const auto macroflag = UINT(flags) | FA_FROMMACRO;

	bool bRet = true;
	for (const auto& macro : m_Buffer) {
		if (!macro->Exec(pcEditView, int(macroflag))) {
			bRet = false;
			break;
		}
	}
	return bRet;
}

/*!
 * @brief キーボードマクロの読み込み
 *
 * 「エラーメッセージは出しません。」
 * 「呼び出し側でよきにはからってください。」
 * とコメント振られていたが、実際はエラーメッセージを表示する実装になっている。
 */
BOOL CKeyMacroMgr::LoadKeyMacro(
	HINSTANCE hInstance [[maybe_unused]],
	const WCHAR* pszPath
)
{
	// 「準備完了」状態をクリアする
	ResetReady();

	// キーマクロのバッファをクリアする
	m_Buffer.clear();

	ptrdiff_t lineNumber = 0;
	ptrdiff_t index = 0;

	StaticString<100, false> szFuncName{};

	size_t baseOffset = 0;
	int nArgs = 0;

	WCHAR quoteChar = L'\x22';

	bool bRet = false;

	try
	{
		CTextInputStream in{ pszPath };
		if (!in) return FALSE;

		std::wstring line{};
		line.reserve(1024);

		while (in.Good()) {
			in.ReadLineW(line);

			++lineNumber;

			// 行頭の空白を検出する
			baseOffset = line.find_first_not_of(L"\t ");

			// 空行は無視する
			if (line.empty() ||
				std::wstring_view::npos == baseOffset)
			{
				continue;
			}

			// 行頭の空白を検出していたら取り除く
			if (baseOffset)
			{
				line.erase(0, baseOffset);
			}

			// コメント行の検出
			// 先頭が // の行はコメントとみなして無視する
			if (line.starts_with(L"//"))
			{
				continue;
			}

			// キーマクロのバッファにデータ追加
			m_Buffer.emplace_back(CMacro::ParseMacro(line, index, szFuncName, nArgs, quoteChar));
		}

		// 「準備完了」状態をマークする
		SetReady();

		// ファイルを閉じる（RAIIなので必須ではない）
		in.Close();

		bRet = true;
	}
	catch (const std::system_error& se) {
		const std::wstring MACRO_ERROR_TITLE{ LS(STR_ERR_DLGKEYMACMGR2) };

		switch (se.code().value()) {
		case STR_ERR_DLGKEYMACMGR8:
			// L"Line %d: %lsは存在しない関数です．\n"
			MessageBoxS(
				strprintf(LS(STR_ERR_DLGKEYMACMGR8), lineNumber, szFuncName),
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				nullptr,
				MACRO_ERROR_TITLE
			);
			break;

		case STR_ERR_DLGKEYMACMGR3:
			// L"Line %d: Column %d: 引数が多すぎます\n"
			MessageBoxS(
				strprintf(LS(STR_ERR_DLGKEYMACMGR3),
					lineNumber,
					baseOffset + index + 1
				),
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				nullptr,
				MACRO_ERROR_TITLE
			);
			break;

		case STR_ERR_DLGKEYMACMGR4:
			// L"Line %d: Column %d\r\n関数%lsの%d番目の引数に文字列は置けません．"
			MessageBoxS(
				strprintf(LS(STR_ERR_DLGKEYMACMGR4),
					lineNumber,
					baseOffset + index + 1,
					szFuncName,
					nArgs + 1
				),
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				nullptr,
				MACRO_ERROR_TITLE
			);
			break;

		case STR_ERR_DLGKEYMACMGR5:
			// "Line %d:\r\n関数%lsの%d番目の引数の終わりに%lcがありません．"
			MessageBoxS(
				strprintf(LS(STR_ERR_DLGKEYMACMGR5),
					lineNumber,
					szFuncName,
					nArgs + 1,
					quoteChar
				),
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				nullptr,
				MACRO_ERROR_TITLE
			);
			break;

		case STR_ERR_DLGKEYMACMGR6:
			// L"Line %d: Column %d\r\n関数%lsの%d番目の引数に数値は置けません．"
			MessageBoxS(
				strprintf(LS(STR_ERR_DLGKEYMACMGR6),
					lineNumber,
					baseOffset + index + 1,
					szFuncName,
					nArgs + 1
				),
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				nullptr,
				MACRO_ERROR_TITLE
			);
			break;

		default:
			// L"Line %d: Column %d: Syntax Error\n"
			MessageBoxS(
				strprintf(LS(STR_ERR_DLGKEYMACMGR7),
					lineNumber,
					baseOffset + index + 1
				),
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				nullptr,
				MACRO_ERROR_TITLE
			);
			break;
		}
	}

	return bRet;
}

/*! キーボードマクロを文字列から読み込み */
BOOL CKeyMacroMgr::LoadKeyMacroStr(
	HINSTANCE hInstance [[maybe_unused]],
	const WCHAR* pszCode
)
{
	// 一時ファイル名を作成
	SFilePath szTempFile;
	szTempFile = GetTempFilePath(L"mac");

	// 一時ファイルに書き込む
	CTextOutputStream out = CTextOutputStream( szTempFile );
	out.WriteString( pszCode );
	out.Close();

	// マクロ読み込み
	BOOL bRet = LoadKeyMacro( hInstance, szTempFile );

	::DeleteFile( szTempFile );			// 一時ファイル削除

	return bRet;
}

//	From Here Apr. 29, 2002 genta
/*!
	Factory

	@param ext [in] オブジェクト生成の判定に使う拡張子(小文字)

	@date 2004-01-31 genta RegisterExtの廃止のためRegisterCreatorに置き換え
		そのため，過ったオブジェクト生成を行わないために拡張子チェックは必須．
*/
CMacroManagerBase* CKeyMacroMgr::Creator(const WCHAR* ext)
{
	if( wcscmp( ext, L"mac" ) == 0 ){
		return new CKeyMacroMgr;
	}
	return nullptr;
}

/*!	CKeyMacroManagerの登録

	@date 2004.01.31 genta RegisterExtの廃止のためRegisterCreatorに置き換え
*/
void CKeyMacroMgr::declare (void)
{
	//	常に実行
	CMacroFactory::getInstance()->RegisterCreator( Creator );
}
//	To Here Apr. 29, 2002 genta
