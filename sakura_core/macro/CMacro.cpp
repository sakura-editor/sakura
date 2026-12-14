/*!	@file
	キーボードマクロ

	@author Norio Nakatani
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2000-2001, jepro
	Copyright (C) 2001, hor
	Copyright (C) 2002, YAZAKI, aroka, genta, Moca, hor
	Copyright (C) 2003, 鬼, ryoji, Moca
	Copyright (C) 2004, genta, zenryaku
	Copyright (C) 2005, MIK, genta, maru, zenryaku, FILE
	Copyright (C) 2006, かろと, ryoji
	Copyright (C) 2007, ryoji, maru
	Copyright (C) 2008, nasukoji, ryoji
	Copyright (C) 2009, ryoji, nasukoji
	Copyright (C) 2011, syat
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/

#include "StdAfx.h"
#include "func/Funccode.h"
#include "CMacro.h"
#include "_main/CControlTray.h"
#include "cmd/CViewCommander_inline.h"
#include "view/CEditView.h" //2002/2/10 aroka
#include "macro/CSMacroMgr.h" //2002/2/10 aroka
#include "doc/CEditDoc.h"	//	2002/5/13 YAZAKI ヘッダー整理
#include "_os/OleTypes.h" //2003-02-21 鬼
#include "io/CTextStream.h"
#include "window/CEditWnd.h"
#include "env/CSakuraEnvironment.h"
#include "dlg/CDlgInput1.h"
#include "dlg/CDlgOpenFile.h"
#include "util/format.h"
#include "util/shell.h"
#include "util/ole_convert.h"
#include "util/os.h"
#include "util/os/User32.hpp"
#include "uiparts/CWaitCursor.h"
#include "CSelectLang.h"
#include "config/app_constants.h"
#include "_os/CClipboard.h"

bool isNumericString(
	std::wstring_view work
)
{
	const auto firstCh = work.front();
	return
		WCODE::Is09(firstCh) ||
		(L'-' == firstCh && 1 < work.length() && WCODE::Is09(work[1]));
}

bool isQuotedString(
	std::wstring_view work
)
{
	const auto firstCh = work.front();
	return
		L'\'' == firstCh ||
		L'\"' == firstCh;
}

/*!
 * @brief 文字列の先頭の空白を削除する
 */
void ltrim(
	std::wstring_view& work
)
{
	if (const auto p0 = work.find_first_not_of(L"\t ");
		std::wstring_view::npos != p0 &&
		p0)
	{
		work.remove_prefix(p0);
	}
}

/* static */ int CMacroParam::ParseIntParam(
	std::wstring_view source,
	size_t& consumed
)
{
	auto work{ source };

	size_t off = L'-' == work.front() ? 1 : 0;
	consumed = work.find_first_not_of(L"0123456789", off);
	if (std::wstring_view::npos == consumed) throw std::system_error(std::make_error_code(std::errc::not_supported), "unexpected.");

	const std::wstring numeric{ work.substr(0, consumed) };
	return std::stoi(numeric);
}

/* static */ std::wstring CMacroParam::ParseStringParam(
	std::wstring_view source,
	size_t& consumed
)
{
	const std::unordered_map<std::wstring_view, wchar_t> map{
		{ LR"(\\')",		L'\'' },
		{ LR"(\\")",		L'\"' },
		{ LR"(\\r)",		L'\r' },
		{ LR"(\\n)",		L'\n' },
		{ LR"(\\t)",		L'\t' },
	};

	auto work{ source };

	const auto& firstCh = work.front();

	const auto found = std::ranges::adjacent_find(
		work,
		[firstCh] (wchar_t prev, wchar_t next) {
		return L'\\' != prev &&
			firstCh == next;
	});
	if (found == work.end()) throw std::system_error(std::make_error_code(std::errc::not_supported), "unexpected.");

	consumed = std::distance(work.begin(), found) + 2;

	work = work.substr(1, consumed - 2);

	std::wstring buffer;

	while (!work.empty()) {
		// エスケープシーケンス以外はそのまま出力する
		if (L'\\' != work.front()) {
			buffer += work.front();
			work.remove_prefix(1);
			continue;
		}

		// "\uXXXX" のような形式のエスケープシーケンスを処理する
		if (6 <= work.length() &&
			work.starts_with(L"\\u"))
		{
			size_t idx = 0;
			auto ch = std::stoi(std::wstring{ work.substr(2, 4) }, &idx, 16);
			buffer += static_cast<wchar_t>(ch);
			work.remove_prefix(6);
			continue;
		}

		// それ以外のエスケープシーケンスは、2文字目までを取り出してマップにあるか確認する
		if (work.length() < 2) throw std::system_error(std::make_error_code(std::errc::not_supported), "unexpected.");

		// マップにある文字
		if (const auto escaped = work.substr(0, 2);
			map.contains(escaped))
		{
			buffer += map.at(escaped);
		}
		// マップにない文字
		else
		{
			buffer.append(work, 0, 2);
		}

		work.remove_prefix(2);
	}

	return buffer;
}

std::wstring CMacroParam::str() const
{
	if (EMacroParamTypeNull == m_eType) return L"";

	if (EMacroParamTypeInt == m_eType)
		return m_Data;

	const std::unordered_map<wchar_t, std::wstring> map{
		{ L'\\',	 LR"(\\)" },
		{ L'\'',	 LR"(\\')" },
		{ L'\r',	 LR"(\\r)" },
		{ L'\n',	 LR"(\\n)" },
		{ L'\t',	 LR"(\\t)" },
		{ L'\u007f', LR"(\\u007f)" },
		{ L'\u0085', LR"(\\u0085)" },
		{ L'\u2028', LR"(\\u2028)" },
		{ L'\u2029', LR"(\\u2029)" },
	};

	std::wstring buffer{};
	buffer.reserve(m_Data.length());

	for (const auto& c : m_Data) {
		if (c <= 0x20) {
			buffer += std::format(L"\\u{:04}", static_cast<int>(c));
		} else if (map.contains(c)) {
			buffer += map.at(c);
		} else {
			buffer += c;
		}
	}

	return std::format(L"'{:s}'", buffer);
}

/* static */ std::unique_ptr<CMacro> CMacro::ParseMacro(
	std::wstring_view source,
	ptrdiff_t& index,
	std::span<WCHAR> szFuncName,
	int& nArgs,
	WCHAR& quoteChar
)
{
	std::wstring argsBuffer(source.length(), L'\0');

	// 関数名と引数を分ける
	if (2 != ::swscanf_s(
		source.data(),
		L"%[^\t (](%[^\n]",
		szFuncName.data(), unsigned(std::size(szFuncName)),
		argsBuffer.data(), unsigned(std::size(argsBuffer))
	))
	{
		// L"Line %d: Column %d: Syntax Error\n"
		throw std::system_error(STR_ERR_DLGKEYMACMGR7, std::iostream_category(), "failed to parse macro.");
	}

	StaticString<256, false> szFuncNameJapanese{};

	/* 関数名→機能ID，機能名日本語 */
	const auto nFuncID = CSMacroMgr::GetFuncInfoByName(nullptr, std::data(szFuncName), szFuncNameJapanese);
	const auto mInfo = CSMacroMgr::GetFuncInfoByID(nFuncID);
	if (!mInfo)
	{
		// L"Line %d: %lsは存在しない関数です．\n"
		throw std::system_error(STR_ERR_DLGKEYMACMGR8, std::iostream_category(), "failed to parse macro.");
	}

	const auto baseOffset = (int)cxx::strnlen(szFuncName.data(), szFuncName.size()) + 1;

	const auto types = mInfo->m_varArguments;

	auto macro = std::make_unique<CMacro>(nFuncID);

	nArgs = 0;

	std::wstring_view work{ argsBuffer };

	while (!work.empty()) {
		// 先頭の空白を読み飛ばす
		ltrim(work);

		// 解析位置を更新する
		index = baseOffset + static_cast<int>(work.data() - argsBuffer.c_str());

		if (std::size(types) <= nArgs){
			// L"Line %d: Column %d: 引数が多すぎます\n"
			throw std::system_error(STR_ERR_DLGKEYMACMGR3, std::iostream_category(), "failed to parse macro.");
		}

		const auto& type = types[nArgs];

		// 引用符で始まるものは文字列
		if (isQuotedString(work))
		{
			quoteChar = work.front();

			if (type != VT_BSTR &&
				type != VT_EMPTY)
			{
				// L"Line %d: Column %d\r\n関数%lsの%d番目の引数に文字列は置けません．"
				throw std::system_error(STR_ERR_DLGKEYMACMGR4, std::iostream_category(), "failed to parse macro.");
			}

			try {
				size_t p1 = 0;
				macro->AddStringParam(CMacroParam::ParseStringParam(work, p1));	//	引数を文字列として追加
				work.remove_prefix(p1);
			}
			catch (const std::system_error&)
			{
				// L"Line %d:\r\n関数%lsの%d番目の引数の終わりに%lcがありません．"
				throw std::system_error(STR_ERR_DLGKEYMACMGR5, std::iostream_category(), "failed to parse macro.");
			}
		}
		// 数字または-で始まるものは数値
		else if (isNumericString(work))
		{
			if (type != VT_I4 &&
				type != VT_EMPTY)
			{
				// L"Line %d: Column %d\r\n関数%lsの%d番目の引数に数値は置けません．"
				throw std::system_error(STR_ERR_DLGKEYMACMGR6, std::iostream_category(), "failed to parse macro.");
			}

			size_t p1 = 0;
			macro->AddIntParam(CMacroParam::ParseIntParam(work, p1));	//	引数を数字として追加
			work.remove_prefix(p1);
		}
		// 閉じ括弧を検出したら解析終了
		else if (!work.empty() &&
			L')' == work.front())
		{
			break;
		}
		// それ以外なら構文エラー
		else
		{
			// L"Line %d: Column %d: Syntax Error\n"
			throw std::system_error(STR_ERR_DLGKEYMACMGR7, std::iostream_category(), "failed to parse macro.");
		}
 
		// 先頭の空白を読み飛ばす
		ltrim(work);

		if (const auto firstCh = work.front();
			L',' == firstCh)
		{
			++nArgs;

			work.remove_prefix(1);
		}
	}

	return macro;
}

CMacro::CMacro(
	EFunctionCode eFuncID
)
	: m_nFuncID(eFuncID)
{
}

CMacro::~CMacro()
{
	return;
}

/*	引数の型振り分け
	機能IDによって、期待する型は異なります。
	そこで、引数の型を機能IDによって振り分けて、AddParamしましょう。
	たとえば、F_INSTEXT_Wの1つめ、2つめの引数は文字列、3つめの引数はintだったりするのも、ここでうまく振り分けられることを期待しています。

	lParamは、HandleCommandのparamに値を渡しているコマンドの場合にのみ使います。
*/
void CMacro::AddLParam( const LPARAM* lParams, const CEditView* pcEditView )
{
	int nOption = 0;
	LPARAM lParam = lParams[0];
	switch( m_nFuncID ){
	case F_GOLOGICALLINETOP_BOX:
	case F_GOLINETOP_BOX:
	case F_GOLINEEND_BOX:
	case F_HalfPageUp_BOX:
	case F_HalfPageDown_BOX:
	case F_1PageUp_BOX:
	case F_1PageDown_BOX:
		nOption = 1;
	case F_UP_BOX:
	case F_DOWN_BOX:
	case F_LEFT_BOX:
	case F_RIGHT_BOX:
	case F_UP2_BOX:
	case F_DOWN2_BOX:
	case F_WORDLEFT_BOX:
	case F_WORDRIGHT_BOX:
	case F_GOFILETOP_BOX:
	case F_GOFILEEND_BOX:
		{
			if( nOption == 1 ){
				switch( m_nFuncID ){
				case F_HalfPageUp_BOX:
				case F_HalfPageDown_BOX:
					if( lParam == 0 ){
						AddIntParam( (Int)pcEditView->GetTextArea().m_nViewRowNum / 2 );
					}else{
						AddIntParam( lParam );
					}
					break;
				case F_1PageUp_BOX:
				case F_1PageDown_BOX:
					if( lParam == 0 ){
						AddIntParam( (Int)pcEditView->GetTextArea().m_nViewRowNum - 1 );
					}else{
						AddIntParam( lParam );
					}
					break;
				default:
					AddIntParam( lParam );
					break;
				}
			}
			int nParamOption;
			if( nOption == 1 ){
				nParamOption = (int)lParams[1];
			}else{
				nParamOption = (int)lParam;
			}
			if( nParamOption == 0 ){
				if( GetDllShareData().m_Common.m_sEdit.m_bBoxSelectLock ){
					nParamOption = 0x01;
				}else{
					nParamOption = 0x02;
				}
			}
			AddIntParam( nParamOption );
		}
		break;
	case F_INSTEXT_W:
	case F_FILEOPEN:
	case F_EXECEXTMACRO:
		{
			AddStringParam( (const wchar_t*)lParam );	//	lParamを追加。
		}
		break;

	case F_EXECMD:
		{
			AddStringParam( (const wchar_t*)lParam );	//	lParamを追加。
			AddIntParam( (int)lParams[1] );
			if( lParams[2] != 0 ){
				AddStringParam( (const wchar_t*)lParams[2] );
			}
		}
		break;

	case F_JUMP:	//	指定行へジャンプ（ただしPL/SQLコンパイルエラー行へのジャンプは未対応）
		{
			AddIntParam( GetEditWnd().m_cDlgJump.m_nLineNum );
			LPARAM lFlag = 0x00;
			lFlag |= GetDllShareData().m_bLineNumIsCRLF_ForJump		? 0x01 : 0x00;
			lFlag |= GetEditWnd().m_cDlgJump.m_bPLSQL	? 0x02 : 0x00;
			AddIntParam( lFlag );
		}
		break;

	case F_BOOKMARK_PATTERN:	//2002.02.08 hor
	case F_SEARCH_NEXT:
	case F_SEARCH_PREV:
		{
			AddStringParam( pcEditView->m_strCurSearchKey.c_str() );	//	lParamを追加。

			LPARAM lFlag = 0x00;
			lFlag |= pcEditView->m_sCurSearchOption.bWordOnly		? 0x01 : 0x00;
			lFlag |= pcEditView->m_sCurSearchOption.bLoHiCase		? 0x02 : 0x00;
			lFlag |= pcEditView->m_sCurSearchOption.bRegularExp		? 0x04 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bNOTIFYNOTFOUND				? 0x08 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bAutoCloseDlgFind				? 0x10 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bSearchAll					? 0x20 : 0x00;
			AddIntParam( lFlag );
		}
		break;
	case F_REPLACE:
	case F_REPLACE_ALL:
		{
			AddStringParam( pcEditView->m_strCurSearchKey.c_str() );	//	lParamを追加。
			AddStringParam( GetEditWnd().m_cDlgReplace.m_strText2.c_str() );	//	lParamを追加。

			LPARAM lFlag = 0x00;
			lFlag |= pcEditView->m_sCurSearchOption.bWordOnly		? 0x01 : 0x00;
			lFlag |= pcEditView->m_sCurSearchOption.bLoHiCase		? 0x02 : 0x00;
			lFlag |= pcEditView->m_sCurSearchOption.bRegularExp	? 0x04 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bNOTIFYNOTFOUND				? 0x08 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bAutoCloseDlgFind				? 0x10 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bSearchAll					? 0x20 : 0x00;
			lFlag |= GetEditWnd().m_cDlgReplace.m_nPaste					? 0x40 : 0x00;	//	CShareDataに入れなくていいの？
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bSelectedArea					? 0x80 : 0x00;	//	置換する時は選べない
			lFlag |= GetEditWnd().m_cDlgReplace.m_nReplaceTarget << 8;	//	8bitシフト（0x100で掛け算）
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bConsecutiveAll				? 0x0400: 0x00;	// 2007.01.16 ryoji
			AddIntParam( lFlag );
		}
		break;
	case F_GREP_REPLACE:
	case F_GREP:
		{
			CDlgGrep* pcDlgGrep;
			CDlgGrepReplace* pcDlgGrepRep;
			if( F_GREP == m_nFuncID ){
				pcDlgGrep = &GetEditWnd().m_cDlgGrep;
				pcDlgGrepRep = nullptr;
				AddStringParam( pcDlgGrep->m_strText.c_str() );
			}else{
				pcDlgGrep = pcDlgGrepRep = &GetEditWnd().m_cDlgGrepReplace;
				AddStringParam( pcDlgGrep->m_strText.c_str() );
				AddStringParam( GetEditWnd().m_cDlgGrepReplace.m_strText2.c_str() );
			}
			AddStringParam( GetDllShareData().m_sSearchKeywords.m_aGrepFiles[0] );	//	lParamを追加。
			AddStringParam( GetDllShareData().m_sSearchKeywords.m_aGrepFolders[0] );	//	lParamを追加。

			LPARAM lFlag = 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bGrepSubFolder				? 0x01 : 0x00;
			//			この編集中のテキストから検索する(0x02.未実装)
			lFlag |= pcDlgGrep->m_sSearchOption.bLoHiCase		? 0x04 : 0x00;
			lFlag |= pcDlgGrep->m_sSearchOption.bRegularExp	? 0x08 : 0x00;
			lFlag |= (GetDllShareData().m_Common.m_sSearch.m_nGrepCharSet == CODE_AUTODETECT) ? 0x10 : 0x00;	//	2002/09/21 Moca 下位互換性のための処理
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_nGrepOutputLineType == 1	? 0x20 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_nGrepOutputLineType == 2	? 0x400000 : 0x00;	// 2014.09.23 否ヒット行
			lFlag |= (GetDllShareData().m_Common.m_sSearch.m_nGrepOutputStyle == 2)		? 0x40 : 0x00;	//	CShareDataに入れなくていいの？
			lFlag |= (GetDllShareData().m_Common.m_sSearch.m_nGrepOutputStyle == 3)		? 0x80 : 0x00;
			ECodeType code = GetDllShareData().m_Common.m_sSearch.m_nGrepCharSet;
			if( IsValidCodeType(code) || CODE_AUTODETECT == code ){
				lFlag |= code << 8;
			}
			lFlag |= pcDlgGrep->m_sSearchOption.bWordOnly								? 0x10000 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bGrepOutputFileOnly			? 0x20000 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bGrepOutputBaseFolder		? 0x40000 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bGrepSeparateFolder			? 0x80000 : 0x00;
			lFlag |= GetDllShareData().m_Common.m_sSearch.m_bGrepExceptFileRegexp		? 0x800000 : 0x00;
			if( F_GREP_REPLACE == m_nFuncID ){
				lFlag |= pcDlgGrepRep->m_bPaste											? 0x100000 : 0x00;
				lFlag |= GetDllShareData().m_Common.m_sSearch.m_bGrepBackup				? 0x200000 : 0x00;
			}
			AddIntParam( lFlag );
			AddIntParam( code );
		}
		break;
	/*	数値パラメータを追加 */
	case F_WCHAR:
	case F_CTRL_CODE:
		AddIntParam( lParam ); //※文字コードが渡される
		break;
	case F_CHGMOD_EOL:
		{
			// EOLタイプ値をマクロ引数値に変換する	// 2009.08.18 ryoji
			int nFlag;
			switch( static_cast<EEolType>(lParam) ){
			case EEolType::cr_and_lf:			nFlag = 1; break;
			case EEolType::line_feed:			nFlag = 3; break;
			case EEolType::carriage_return:		nFlag = 4; break;
			case EEolType::next_line:			nFlag = 5; break;
			case EEolType::line_separator:		nFlag = 6; break;
			case EEolType::paragraph_separator:	nFlag = 7; break;
			default:							nFlag = 0; break;
			}
			AddIntParam( nFlag );
		}
		break;
	case F_SETFONTSIZE:
		{
			AddIntParam( lParam );
			AddIntParam( lParams[1] );
			AddIntParam( lParams[2] );
		}
		break;
	// 2014.01.15 PageUp/Down系追加
	case F_HalfPageUp:
	case F_HalfPageUp_Sel:
	case F_HalfPageDown:
	case F_HalfPageDown_Sel:
		if( lParam == 0 ){
			AddIntParam( (Int)pcEditView->GetTextArea().m_nViewRowNum / 2 );
		}else{
			AddIntParam( lParam );
		}
		break;
	case F_1PageUp:
	case F_1PageUp_Sel:
	case F_1PageDown:
	case F_1PageDown_Sel:
		if( lParam == 0 ){
			AddIntParam( (Int)pcEditView->GetTextArea().m_nViewRowNum - 1 );
		}else{
			AddIntParam( lParam );
		}
		break;

	/*	標準もパラメータを追加 */
	default:
		AddIntParam( lParam );
		break;
	}
}

/*	引数に文字列を追加。
*/
void CMacro::AddStringParam(std::wstring_view szParam)
{
	m_Params.emplace_back(szParam);
}

/*	引数に数値を追加。
*/
void CMacro::AddIntParam( const LPARAM lParam )
{
	m_Params.emplace_back(lParam);
}

/**	コマンドを実行する（pcEditView->GetCommander().HandleCommandを発行する）
	m_nFuncIDによって、引数の型を正確に渡してあげましょう。
	
	@note
	paramArrは何かのポインタ（アドレス）をLONGであらわした値になります。
	引数がchar*のときは、paramArr[i]をそのままHandleCommandに渡してかまいません。
	引数がintのときは、*((int*)paramArr[i])として渡しましょう。
	
	たとえば、F_INSTEXT_Wの1つめ、2つめの引数は文字列、3つめの引数はint、4つめの引数が無し。だったりする場合は、次のようにしましょう。
	pcEditView->GetCommander().HandleCommand( m_nFuncID, true, paramArr[0], paramArr[1], *((int*)paramArr[2]), 0);
	
	@date 2007.07.20 genta : flags追加．FA_FROMMACROはflagsに含めて渡すものとする．
		(1コマンド発行毎に毎回演算する必要はないので)
*/
bool CMacro::Exec( CEditView* pcEditView, int flags ) const
{
	const int maxArg = 8;
	const WCHAR* paramArr[maxArg] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
	int paramLenArr[maxArg] = {0, 0, 0, 0, 0, 0, 0, 0};

	int i = 0;
	for (auto it = m_Params.begin(); it != m_Params.end(); ++it, ++i) {
		paramArr[i] = it->m_Data.c_str();
		paramLenArr[i] = (int)it->m_Data.length();
	}

	return CMacro::HandleCommand(pcEditView, (EFunctionCode)(m_nFuncID | flags), paramArr, paramLenArr, i);
}

static inline int wtoi_def( const WCHAR* arg, int def_val )
{
	return (arg == nullptr ? def_val: _wtoi(arg));
}

static inline const WCHAR* wtow_def( const WCHAR* arg, const WCHAR* def_val )
{
	return (arg == nullptr ? def_val: arg);
}

/*	CMacroを再現するための情報をhFileに書き出します。

	InsText("なんとか");
	のように。
	AddLParam以外にCKeyMacroMgr::LoadKeyMacroによってもCMacroが作成される点に注意
*/
void CMacro::Save(
	HINSTANCE hInstance [[maybe_unused]],
	CTextOutputStream& out
) const
{
	StaticString<1024> szFuncName;
	StaticString<500> szFuncNameJapanese;

	if (!CSMacroMgr::GetFuncInfoByID(
		nullptr,
		static_cast<int>(m_nFuncID),
		szFuncName,
		szFuncNameJapanese))
	{
		// L"CMacro::GetFuncInfoByID()に、バグがあるのでエラーが出ましたぁぁぁぁぁぁあああ\r\n"
		out.WriteF(LS(STR_ERR_DLGMACRO01));
		return;
	}

	std::wstring buffer;

	for (const auto& param : m_Params) {
		// 無効なパラメーターを検出したらループ脱出
		if (EMacroParamTypeNull == param.m_eType) break;

		// 引数をバッファに出力する
		buffer += param.str();
		buffer += L", ";
	}

	// 1つ以上出力していたら最後が ", " になってるので削る
	if (!buffer.empty()) {
		buffer.resize(buffer.length() - 2);	// 最後の", "を削除
	}

	out.WriteF(L"%s(%s);\t// %s\r\n",
		szFuncName.c_str(),
		buffer.c_str(),
		szFuncNameJapanese.c_str()
	);
}

/*!
	@brief Grep・Grep置換マクロの引数から、Grep の入力一式を作る
	@param[in]	pszKey		検索文字列
	@param[in]	pszRep		置換後の文字列。Grep(置換しない)なら nullptr
	@param[in]	pszFile		検索対象のファイル
	@param[in]	pszFolder	検索対象のフォルダー
	@param[in]	lFlag		第4引数のフラグ(HandleCommand() の F_GREP の説明を参照)
	@param[in]	nCharSet	文字コードセット
*/
GrepInfo CMacro::MakeGrepInfo( const WCHAR* pszKey, const WCHAR* pszRep, const WCHAR* pszFile, const WCHAR* pszFolder, LPARAM lFlag, ECodeType nCharSet )
{
	GrepInfo gi;
	gi.cmGrepKey.SetString( pszKey );
	gi.cmGrepFile.SetString( pszFile );
	gi.cmGrepFolder.SetString( pszFolder );
	gi.nGrepCharSet = nCharSet;
	gi.bGrepSubFolder = ( lFlag & 0x01 ) != 0;					// サブフォルダーからも検索する
	gi.sGrepSearchOption.bLoHiCase = ( lFlag & 0x04 ) != 0;		// 英大文字と英小文字を区別する
	gi.sGrepSearchOption.bRegularExp = ( lFlag & 0x08 ) != 0;	// 正規表現
	if( 0x20 == ( lFlag & 0x400020 ) ){ gi.nGrepOutputLineType = 1; }			// 行を出力する
	else if( 0x400000 == ( lFlag & 0x400020 ) ){ gi.nGrepOutputLineType = 2; }	// 否ヒット行を出力する
	if( 0x40 == ( lFlag & 0xC0 ) ){ gi.nGrepOutputStyle = 2; }					// 結果出力形式: ファイル毎
	else if( 0x80 == ( lFlag & 0xC0 ) ){ gi.nGrepOutputStyle = 3; }				// 結果出力形式: 結果のみ
	gi.sGrepSearchOption.bWordOnly = ( lFlag & 0x10000 ) != 0;	// 単語単位で探す
	gi.bGrepOutputFileOnly = ( lFlag & 0x20000 ) != 0;			// ファイル毎最初のみ検索
	gi.bGrepOutputBaseFolder = ( lFlag & 0x40000 ) != 0;		// ベースフォルダー表示
	gi.bGrepSeparateFolder = ( lFlag & 0x80000 ) != 0;			// フォルダー毎に表示
	gi.bGrepExceptFileRegexp = ( lFlag & 0x800000 ) != 0;		// 除外ファイルを正規表現で指定する
	if( pszRep ){
		gi.bGrepReplace = true;
		gi.cmGrepRep.SetString( pszRep );
		gi.bGrepPaste = ( lFlag & 0x100000 ) != 0;				// クリップボードから貼り付け
		gi.bGrepBackup = ( lFlag & 0x200000 ) != 0;				// バックアップ作成
	}
	return gi;
}

/**	マクロ引数変換

	MacroコマンドをpcEditView->GetCommander().HandleCommandに引き渡す．
	引数がないマクロを除き，マクロとHandleCommandでの対応をここで定義する必要がある．

	@param pcEditView	[in]	操作対象EditView
	@param Index	[in] 下位16bit: 機能ID, 上位ワードはそのままCMacro::HandleCommand()に渡す．
	@param Argument [in] 引数
	@param ArgSize	[in] 引数の数
	
	@date 2007.07.08 genta Indexのコマンド番号を下位ワードに制限
*/
bool CMacro::HandleCommand(
	CEditView*			pcEditView,
	const EFunctionCode	Index,
	const WCHAR*		Argument[],
	const int			ArgLengths[],
	const int			ArgSize
)
{
	std::wstring EXEC_ERROR_TITLE_string = LS(STR_ERR_DLGMACRO02);
	const WCHAR* EXEC_ERROR_TITLE = EXEC_ERROR_TITLE_string.c_str();
	int nOptions = 0;

	switch ( LOWORD(Index) ) 
	{
	case F_WCHAR:		//	文字入力。数値は文字コード
	case F_IME_CHAR:	//	日本語入力
	case F_CTRL_CODE:
		//	Jun. 16, 2002 genta
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO03)
			);
			return false;
		}
	case F_PASTE:	// 2011.06.26 Moca
	case F_PASTEBOX:	// 2011.06.26 Moca
	case F_TEXTWRAPMETHOD:	//	テキストの折り返し方法の指定。数値は、0x0（折り返さない）、0x1（指定桁で折り返す）、0x2（右端で折り返す）	// 2008.05.30 nasukoji
	case F_GOLINETOP:	//	行頭に移動。数値は、0x0（デフォルト）、0x1（空白を無視して先頭に移動）、0x2（未定義）、0x4（選択して移動）、0x8（改行単位で先頭に移動）
	case F_GOLINETOP_SEL:
	case F_GOLINEEND:	//	行末に移動
	case F_GOLINEEND_SEL:
	case F_SELECT_COUNT_MODE:	//	文字カウントの方法を指定。数値は、0x0（変更せず取得のみ）、0x1（文字数）、0x2（バイト数）、0x3（文字数⇔バイト数トグル）	// 2009.07.06 syat
	case F_OUTLINE:	//	アウトライン解析のアクションを指定。数値は、0x0（画面表示）、0x1（画面表示＆再解析）、0x2（画面表示トグル）
	case F_CHANGETYPE:
	case F_TOGGLE_KEY_SEARCH:
		//	一つ目の引数が数値。
	case F_WHEELUP:
	case F_WHEELDOWN:
	case F_WHEELLEFT:
	case F_WHEELRIGHT:
	case F_WHEELPAGEUP:
	case F_WHEELPAGEDOWN:
	case F_WHEELPAGELEFT:
	case F_WHEELPAGERIGHT:
	case F_HalfPageUp:
	case F_HalfPageDown:
	case F_HalfPageUp_Sel:
	case F_HalfPageDown_Sel:
	case F_1PageUp:
	case F_1PageDown:
	case F_1PageUp_Sel:
	case F_1PageDown_Sel:
		pcEditView->GetCommander().HandleCommand( Index, true, (Argument[0] != nullptr ? _wtoi(Argument[0]) : 0 ), 0, 0, 0 );
		break;
	case F_UP_BOX:
	case F_DOWN_BOX:
	case F_LEFT_BOX:
	case F_RIGHT_BOX:
	case F_UP2_BOX:
	case F_DOWN2_BOX:
	case F_WORDLEFT_BOX:
	case F_WORDRIGHT_BOX:
	case F_GOFILETOP_BOX:
	case F_GOFILEEND_BOX:
		nOptions = 1;
	case F_GOLOGICALLINETOP_BOX:
	case F_GOLINETOP_BOX:
	case F_GOLINEEND_BOX:
	case F_HalfPageUp_BOX:
	case F_HalfPageDown_BOX:
	case F_1PageUp_BOX:
	case F_1PageDown_BOX:
		{
			// 0: 共通設定
			// 1: true(マクロのデフォルト値)
			// 2: false
			// マクロのデフォルト値はtrue(1)だが、CEditView側のデフォルトは共通設定(0)
			int nBoxLock = wtoi_def(Argument[nOptions == 1 ? 0 : 1], 1);
			if( nOptions == 1 ){
				pcEditView->GetCommander().HandleCommand( Index, true, nBoxLock, 0, 0, 0 );
			}else{
				pcEditView->GetCommander().HandleCommand( Index, true, wtoi_def(Argument[0], 0), nBoxLock, 0, 0 );
			}
		}
		break;
	case F_CHGMOD_EOL:	//	入力改行コード指定。EEolTypeの数値を指定。2003.06.23 Moca
		//	Jun. 16, 2002 genta
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO03_1)
			);
			return false;
		}
		{
			// マクロ引数値をEOLタイプ値に変換する	// 2009.08.18 ryoji
			EEolType nEol;
			switch( Argument[0] != nullptr ? _wtoi(Argument[0]) : 0 ){
			case 1:		nEol = EEolType::cr_and_lf; break;
			case 3:		nEol = EEolType::line_feed; break;
			case 4:		nEol = EEolType::carriage_return; break;
			case 5:		nEol = EEolType::next_line; break;
			case 6:		nEol = EEolType::line_separator; break;
			case 7:		nEol = EEolType::paragraph_separator; break;
			default:	nEol = EEolType::none; break;
			}
			if( !CEol::IsNone( nEol ) ){
				pcEditView->GetCommander().HandleCommand( Index, true, static_cast<LPARAM>(nEol), 0, 0, 0 );
			}
		}
		break;
	case F_SET_QUOTESTRING:	// Jan. 29, 2005 genta 追加 テキスト引数1つを取るマクロはここに統合していこう．
		{
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO04)
			);
			return false;
		}
		{
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], 0, 0, 0 );	//	標準
		}
		}
		break;
	case F_INSTEXT_W:		//	テキスト挿入
	case F_ADDTAIL_W:		//	この操作はキーボード操作では存在しないので保存することができない？
	case F_INSBOXTEXT:
		//	一つ目の引数が文字列。
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO04)
			);
			return false;
		}
		{
			int len = ArgLengths[0];
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], len, 0, 0 );	//	標準
		}
		break;
	/* 一つ目、二つ目とも引数は数値 */
	case F_CHG_CHARSET:
		{
			int		nCharSet = ( Argument[0] == nullptr || Argument[0][0] == '\0' ) ? CODE_NONE : _wtoi(Argument[0]);
			BOOL	bBOM = ( Argument[1] == nullptr ) ? FALSE : (_wtoi(Argument[1]) != 0);
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)nCharSet, (LPARAM)bBOM, 0, 0 );
		}
		break;
	case F_JUMP:		//	指定行へジャンプ（ただしPL/SQLコンパイルエラー行へのジャンプは未対応）
		//	Argument[0]へジャンプ。オプションはArgument[1]に。
		//		******** 以下「行番号の単位」 ********
		//		0x00	折り返し単位の行番号
		//		0x01	改行単位の行番号
		//		**************************************
		//		0x02	PL/SQLコンパイルエラー行を処理する
		//		未定義	テキストの□行目をブロックの1行目とする
		//		未定義	検出されたPL/SQLパッケージのブロックから選択
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO05)
			);
			return false;
		}
		{
			GetEditWnd().m_cDlgJump.m_nLineNum = _wtoi(Argument[0]);	//ジャンプ先
			LPARAM lFlag = Argument[1] != nullptr ? _wtoi(Argument[1]) : 1; // デフォルト1
			GetDllShareData().m_bLineNumIsCRLF_ForJump = ((lFlag & 0x01)!=0);
			GetEditWnd().m_cDlgJump.m_bPLSQL = lFlag & 0x02 ? 1 : 0;
			pcEditView->GetCommander().HandleCommand( Index, true, 0, 0, 0, 0 );	//	標準
		}
		break;
	/*	一つ目の引数は文字列、二つ目の引数は数値	*/
	case F_BOOKMARK_PATTERN:	//2002.02.08 hor
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO06)
			);
			return false;
		}
		/* NO BREAK */
	case F_SEARCH_NEXT:
	case F_SEARCH_PREV:
		//	Argument[0] を検索。(省略時、元の検索文字列・オプションを使う)
		//	Argument[1]:オプション (省略時、0のみなす)
		//		0x01	単語単位で探す
		//		0x02	英大文字と小文字を区別する
		//		0x04	正規表現
		//		0x08	見つからないときにメッセージを表示
		//		0x10	検索ダイアログを自動的に閉じる
		//		0x20	先頭（末尾）から再検索する
		//		0x800	(マクロ専用)検索キーを履歴に登録しない
		//		0x1000	(マクロ専用)検索オプションを元に戻す
		{
			LPARAM lFlag = Argument[1] != nullptr ? _wtoi(Argument[1]) : 0;
			SSearchOption sSearchOption;
			sSearchOption.bWordOnly			= (0 != (lFlag & 0x01));
			sSearchOption.bLoHiCase			= (0 != (lFlag & 0x02));
			sSearchOption.bRegularExp		= (0 != (lFlag & 0x04));
			bool bAddHistory = (0 == (lFlag & 0x800));
			bool bBackupFlag = (0 != (lFlag & 0x1000));
			CommonSetting_Search backupFlags;
			SSearchOption backupLocalFlags;
			std::wstring backupStr;
			bool backupKeyMark = false;
			int nBackupSearchKeySequence = 0;
			if( bBackupFlag ){
				backupFlags = GetDllShareData().m_Common.m_sSearch;
				backupLocalFlags = pcEditView->m_sCurSearchOption;
				backupStr = pcEditView->m_strCurSearchKey;
				backupKeyMark = pcEditView->m_bCurSrchKeyMark;
				nBackupSearchKeySequence = pcEditView->m_nCurSearchKeySequence;
				bAddHistory = false;
			}
			const WCHAR* pszSearchKey = wtow_def(Argument[0], L"");
			auto nLen = int(wcslen(pszSearchKey));
			if( 0 < nLen ){
				/* 正規表現 */
				if( lFlag & 0x04
					&& !CheckRegexpSyntax( Argument[0], nullptr, true )
				)
				{
					break;
				}

				/* 検索文字列 */
				if( nLen < _MAX_PATH && bAddHistory ){
					CSearchKeywordManager().AddToSearchKeyArr( Argument[0] );
					GetDllShareData().m_Common.m_sSearch.m_sSearchOption = sSearchOption;
				}
				pcEditView->m_strCurSearchKey = Argument[0];
				pcEditView->m_sCurSearchOption = sSearchOption;
				pcEditView->m_bCurSearchUpdate = true;
				pcEditView->m_nCurSearchKeySequence = GetDllShareData().m_Common.m_sSearch.m_nSearchKeySequence;
			}
			//	設定値バックアップ
			//	マクロパラメータ→設定値変換
			GetDllShareData().m_Common.m_sSearch.m_bNOTIFYNOTFOUND	= lFlag & 0x08 ? 1 : 0;
			GetDllShareData().m_Common.m_sSearch.m_bAutoCloseDlgFind	= lFlag & 0x10 ? 1 : 0;
			GetDllShareData().m_Common.m_sSearch.m_bSearchAll			= lFlag & 0x20 ? 1 : 0;

			//	コマンド発行
			pcEditView->GetCommander().HandleCommand( Index, true, 0, 0, 0, 0);
			if( bBackupFlag ){
				GetDllShareData().m_Common.m_sSearch = backupFlags;
				pcEditView->m_sCurSearchOption = backupLocalFlags;
				pcEditView->m_strCurSearchKey = std::move(backupStr);
				pcEditView->m_bCurSearchUpdate = true;
				pcEditView->m_nCurSearchKeySequence = GetDllShareData().m_Common.m_sSearch.m_nSearchKeySequence;
				pcEditView->ChangeCurRegexp( backupKeyMark );
				pcEditView->m_bCurSrchKeyMark = backupKeyMark;
				if( !backupKeyMark ){
					pcEditView->Redraw();
				}
				pcEditView->m_nCurSearchKeySequence = nBackupSearchKeySequence;
			}
		}
		break;
	case F_DIFF:
		//	Argument[0]とDiff差分表示。オプションはArgument[1]に。
		//	Argument[1]:
		//		次の数値の和。
		//		0x0001 -i ignore-case         大文字小文字同一視
		//		0x0002 -w ignore-all-space    空白無視
		//		0x0004 -b ignore-space-change 空白変更無視
		//		0x0008 -B ignore-blank-lines  空行無視
		//		0x0010 -t expand-tabs         TAB-SPACE変換
		//		0x0020    (編集中のファイルが旧ファイル)
		//		0x0040    (DIFF差分がないときにメッセージ表示)
		/* NO BREAK */

	case F_EXECMD:
		//	Argument[0]を実行。オプションはArgument[1]に。
		//	Argument[1]:
		//		次の数値の和。
		//		0x01	標準出力を得る
		//		0x02	標準出力をキャレット位置に	//	2007.01.02 maru 引数の拡張
		//		0x04	編集中ファイルを標準入力へ	//	2007.01.02 maru 引数の拡張
		//	Argument[2]:カレントディレクトリ
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO07)
			);
			return false;
		}
		{
			int nOpt = wtoi_def(Argument[1], 0);
			const wchar_t* pDir = wtow_def(Argument[2], nullptr);
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], nOpt, (LPARAM)pDir, 0 );
		}
		break;

	case F_TRACEOUT:		// 2006.05.01 マクロ用アウトプットウインドウに出力
		//	Argument[0]を出力。オプションはArgument[1]に。
		//	Argument[1]:
		//		次の数値の和。
		//		0x01	ExpandParameterによる文字列展開を行う
		//		0x02	テキスト末尾に改行コードを付加しない
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX(
				nullptr,
				MB_OK | MB_ICONSTOP | MB_TOPMOST,
				EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO07)
			);
			return false;
		}
		{
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], ArgLengths[0], (LPARAM)(Argument[1] != nullptr ? _wtoi(Argument[1]) : 0 ), 0);
		}
		break;

	/* はじめの引数は文字列。２つ目と３つ目は数値 */
	case F_PUTFILE:		// 2006.12.10 作業中ファイルの一時出力
		//	Argument[0]に出力。Argument[1]に文字コード。オプションはArgument[2]に。
		//	Argument[2]:
		//		次の値の和
		//		0x01	選択範囲を出力（非選択状態なら空ファイルを生成）
		// no break

	case F_INSFILE:		// 2006.12.10 キャレット位置にファイル挿入
		//	Argument[0]に出力。Argument[1]に文字コード。オプションはArgument[2]に。
		//	Argument[2]:
		//		現在は特になし
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO08));
			return false;
		}
		{
			pcEditView->GetCommander().HandleCommand(
				Index,
				true,
				(LPARAM)Argument[0], 
				(LPARAM)(Argument[1] != nullptr ? _wtoi(Argument[1]) : 0 ),
				(LPARAM)(Argument[2] != nullptr ? _wtoi(Argument[2]) : 0 ),
				0
			);
		}
		break;

	/* はじめの2つの引数は文字列。3つ目は数値 */
	case F_REPLACE:
	case F_REPLACE_ALL:
		//	Argument[0]を、Argument[1]に置換。オプションはArgument[2]に（入れる予定）
		//	Argument[2]:
		//		次の数値の和。
		//		0x001	単語単位で探す
		//		0x002	英大文字と小文字を区別する
		//		0x004	正規表現
		//		0x008	見つからないときにメッセージを表示
		//		0x010	検索ダイアログを自動的に閉じる
		//		0x020	先頭（末尾）から再検索する
		//		0x040	クリップボードから貼り付ける
		//		******** 以下「置換範囲」 ********
		//		0x000	ファイル全体
		//		0x080	選択範囲
		//		**********************************
		//		******** 以下「置換対象」 ********
		//		0x000	見つかった文字列と置換
		//		0x100	見つかった文字列の前に挿入
		//		0x200	見つかった文字列の後に追加
		//		**********************************
		//		0x400	「すべて置換」は置換の繰返し（ON:連続置換, OFF:一括置換）
		//		0x800	(マクロ専用)検索キーを履歴に登録しない
		//		0x1000	(マクロ専用)検索オプションを元に戻す
		if( Argument[0] == nullptr || Argument[0][0] == L'\0' ){
			::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO09));
			return false;
		}
		if( Argument[1] == nullptr ){
			::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO10));
			return false;
		}
		{
			CDlgReplace& cDlgReplace = GetEditWnd().m_cDlgReplace;
			LPARAM lFlag = Argument[2] != nullptr ? _wtoi(Argument[2]) : 0;
			SSearchOption sSearchOption;
			sSearchOption.bWordOnly			= (0 != (lFlag & 0x01));
			sSearchOption.bLoHiCase			= (0 != (lFlag & 0x02));
			sSearchOption.bRegularExp		= (0 != (lFlag & 0x04));
			bool bAddHistory = (0 == (lFlag & 0x800));
			bool bBackupFlag = (0 != (lFlag & 0x1000));
			CommonSetting_Search backupFlags;
			SSearchOption backupLocalFlags;
			std::wstring backupStr;
			std::wstring backupStrRep;
			int nBackupSearchKeySequence = 0;
			bool backupKeyMark = 0;
			if( bBackupFlag ){
				backupFlags = GetDllShareData().m_Common.m_sSearch;
				backupLocalFlags = pcEditView->m_sCurSearchOption;
				backupStr = pcEditView->m_strCurSearchKey;
				backupStrRep = cDlgReplace.m_strText2;
				backupKeyMark = pcEditView->m_bCurSrchKeyMark;
				nBackupSearchKeySequence = pcEditView->m_nCurSearchKeySequence;
				bAddHistory = false;
			}
			/* 正規表現 */
			if( lFlag & 0x04
				&& !CheckRegexpSyntax( Argument[0], nullptr, true )
			)
			{
				break;
			}

			/* 検索文字列 */
			if( wcslen(Argument[0]) < _MAX_PATH && bAddHistory ){
				CSearchKeywordManager().AddToSearchKeyArr( Argument[0] );
				GetDllShareData().m_Common.m_sSearch.m_sSearchOption = sSearchOption;
			}
			pcEditView->m_strCurSearchKey = Argument[0];
			pcEditView->m_sCurSearchOption = sSearchOption;
			pcEditView->m_bCurSearchUpdate = true;
			pcEditView->m_nCurSearchKeySequence = GetDllShareData().m_Common.m_sSearch.m_nSearchKeySequence;

			/* 置換後文字列 */
			if( wcslen(Argument[1]) < _MAX_PATH && bAddHistory ){
				CSearchKeywordManager().AddToReplaceKeyArr( Argument[1] );
			}
			cDlgReplace.m_strText2 = Argument[1];

			GetDllShareData().m_Common.m_sSearch.m_bNOTIFYNOTFOUND	= lFlag & 0x08 ? 1 : 0;
			GetDllShareData().m_Common.m_sSearch.m_bAutoCloseDlgFind	= lFlag & 0x10 ? 1 : 0;
			GetDllShareData().m_Common.m_sSearch.m_bSearchAll			= lFlag & 0x20 ? 1 : 0;
			cDlgReplace.m_nPaste			= lFlag & 0x40 ? 1 : 0;	//	CShareDataに入れなくていいの？
			cDlgReplace.m_bConsecutiveAll = lFlag & 0x0400 ? 1 : 0;	// 2007.01.16 ryoji
			if (LOWORD(Index) == F_REPLACE) {	// 2007.07.08 genta コマンドは下位ワード
				//	置換する時は選べない
				cDlgReplace.m_bSelectedArea = 0;
			}
			else if (LOWORD(Index) == F_REPLACE_ALL) {	// 2007.07.08 genta コマンドは下位ワード
				//	全置換の時は選べる？
				cDlgReplace.m_bSelectedArea	= lFlag & 0x80 ? 1 : 0;
			}
			cDlgReplace.m_nReplaceTarget	= (lFlag >> 8) & 0x03;	//	8bitシフト（0x100で割り算）	// 2007.01.16 ryoji 下位 2bitだけ取り出す
			if( bAddHistory ){
				GetDllShareData().m_Common.m_sSearch.m_bConsecutiveAll = cDlgReplace.m_bConsecutiveAll;
				GetDllShareData().m_Common.m_sSearch.m_bSelectedArea = cDlgReplace.m_bSelectedArea;
			}
			//	コマンド発行
			pcEditView->GetCommander().HandleCommand( Index, true, 0, 0, 0, 0);
			if( bBackupFlag ){
				GetDllShareData().m_Common.m_sSearch = backupFlags;
				pcEditView->m_sCurSearchOption = backupLocalFlags;
				pcEditView->m_strCurSearchKey = std::move(backupStr);
				pcEditView->m_bCurSearchUpdate = true;
				cDlgReplace.m_strText2 = std::move(backupStrRep);
				pcEditView->m_nCurSearchKeySequence = GetDllShareData().m_Common.m_sSearch.m_nSearchKeySequence;
				pcEditView->ChangeCurRegexp( backupKeyMark );
				pcEditView->m_bCurSrchKeyMark = backupKeyMark;
				if( !backupKeyMark ){
					pcEditView->Redraw();
				}
				pcEditView->m_nCurSearchKeySequence = nBackupSearchKeySequence;
			}
		}
		break;
	case F_GREP_REPLACE:
	case F_GREP:
		//	Argument[0]	検索文字列
		//	Argument[1]	検索対象にするファイル名
		//	Argument[2]	検索対象にするフォルダー名
		//	Argument[3]:
		//		次の数値の和。
		//		0x01	サブフォルダーからも検索する
		//		0x02	この編集中のテキストから検索する（未実装）
		//		0x04	英大文字と英小文字を区別する
		//		0x08	正規表現
		//		0x10	文字コード自動判別
		//		******** 以下「結果出力」 ********
		//		0x00	該当行
		//		0x20	該当部分
		//		0x400000	否ヒット行	// 2014.09.23
		//		0x400020	(未使用)	// 2014.09.23
		//		**********************************
		//		******** 以下「出力形式」 ********
		//		0x00	ノーマル
		//		0x40	ファイル毎
		//		0x80	結果のみ // 2011.11.24
		//		0xC0	(未使用) // 2011.11.24
		//		**********************************
		//		0x0100 ～ 0xff00	文字コードセット番号 * 0x100
		//		0x010000	単語単位で探す
		//		0x020000	ファイル毎最初のみ検索
		//		0x040000	ベースフォルダー表示
		//		0x080000	フォルダー毎に表示
		//		0x800000	除外ファイルを正規表現で指定する
		{
			if( Argument[0] == nullptr ){
				// L"GREPパターンが指定されていません．"
				::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
					LS(STR_ERR_DLGMACRO11));
				return false;
			}
 			const auto bGrepReplace = LOWORD(Index) == F_GREP_REPLACE;
			const auto ArgIndex = bGrepReplace ? 1 :0;
			if (bGrepReplace &&
				Argument[1] == nullptr)
			{
					// L"GREP置換後が指定されていません．"
					::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
						LS(STR_ERR_DLGMACRO17));
					return false;
			}
			if( Argument[ArgIndex+1] == nullptr ){
				// L"ファイル種別が指定されていません．"
				::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
					LS(STR_ERR_DLGMACRO12));
				return false;
			}
			if( Argument[ArgIndex+2] == nullptr ){
				// L"検索先フォルダーが指定されていません．"
				::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
					LS(STR_ERR_DLGMACRO13));
				return false;
			}
			//	常に外部ウィンドウに。
			/*======= Grepの実行 =============*/
			/* Grep結果ウィンドウの表示 */
			LPARAM lFlag = wtoi_def(Argument[ArgIndex+3], 5);

			// 2002/09/21 Moca 文字コードセット
			ECodeType	nCharSet;
			{
				nCharSet = CODE_SJIS;
				if( lFlag & 0x10 ){	// 文字コード自動判別(下位互換用)
					nCharSet = CODE_AUTODETECT;
				}
				int nCode = (lFlag >> 8) & 0xff; // 下から 7-15 ビット目(0開始)を使う
				if( IsValidCodeTypeExceptSJIS(nCode) || CODE_AUTODETECT == nCode ){
					nCharSet = (ECodeType)nCode;
				}
				// 2013.06.11 5番目の引き数を文字コードにする
				if( ArgIndex + 5 <= ArgSize ){
					nCharSet = (ECodeType)_wtoi(Argument[ArgIndex + 4]);
				}
			}

			const GrepInfo gi = MakeGrepInfo( Argument[0], bGrepReplace ? Argument[1] : nullptr, Argument[ArgIndex+1], Argument[ArgIndex+2], lFlag, nCharSet );
			const std::wstring cmdLine = gi.MakeCommandLine();

			/* 新規編集ウィンドウの追加 ver 0 */
			SLoadInfo sLoadInfo;
			sLoadInfo.cFilePath = L"";
			sLoadInfo.eCharCode = CODE_NONE;
			sLoadInfo.bViewMode = false;
			// 開けなかったとき(ウィンドウ数の上限など)は、OpenNewEditor() がメッセージを出している。
			// 引数の誤りと同じく、マクロを止める
			if( !CControlTray::OpenNewEditor(
				G_AppInstance(),
				pcEditView->GetHwnd(),
				sLoadInfo,
				cmdLine.c_str()
			) ){
				return false;
			}
			/*======= Grepの実行 =============*/
			/* Grep結果ウィンドウの表示 */
		}
		break;
	case F_FILEOPEN2:
		//	Argument[0]を開く。
		if( Argument[0] == nullptr ){
			::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO14));
			return false;
		}
		{
			int  nCharCode = wtoi_def( Argument[1], CODE_AUTODETECT );
			BOOL nViewMode = wtoi_def( Argument[2], FALSE );
			const WCHAR* pDefFileName = wtow_def( Argument[3], L"" );
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], (LPARAM)nCharCode, (LPARAM)nViewMode, (LPARAM)pDefFileName );
		}
		break;
	case F_FILESAVEAS_DIALOG:
	case F_FILESAVEAS:
		//	Argument[0]を別名で保存。
		if( LOWORD(Index) == F_FILESAVEAS && (Argument[0] == nullptr ||  L'\0' == Argument[0][0]) ){
			// F_FILESAVEAS_DIALOGの場合は空文字列を許容
			::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO15));
			return false;
		}
		{
			// 文字コードセット
			//	Sep. 11, 2004 genta 文字コード設定の範囲チェック
			ECodeType nCharCode = CODE_NONE;	//デフォルト値
			if (Argument[1] != nullptr){
				nCharCode = (ECodeType)_wtoi( Argument[1] );
			}
			if (LOWORD(Index) == F_FILESAVEAS && IsValidCodeOrCPType(nCharCode) && nCharCode != pcEditView->m_pcEditDoc->GetDocumentEncoding()) {
				//	From Here Jul. 26, 2003 ryoji BOM状態を初期化
				pcEditView->m_pcEditDoc->SetDocumentEncoding(nCharCode, CCodeTypeName(pcEditView->m_pcEditDoc->GetDocumentEncoding()).IsBomDefOn() );
				//	To Here Jul. 26, 2003 ryoji BOM状態を初期化
			}

			// 改行コード
			int nSaveLineCode = 0;	//デフォルト値	//Sep. 11, 2004 genta 初期値を「変更しない」に
			if (Argument[2] != nullptr){
				nSaveLineCode = _wtoi( Argument[2] );
			}
			EEolType eEol;
			switch (nSaveLineCode){
			case 0:		eEol = EEolType::none;	break;
			case 1:		eEol = EEolType::cr_and_lf;	break;
			case 2:		eEol = EEolType::line_feed;		break;
			case 3:		eEol = EEolType::carriage_return;		break;
			default:	eEol = EEolType::none;	break;
			}
			
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], (LPARAM)nCharCode, (LPARAM)eEol, 0);
		}
		break;
	/* 2つの引数が文字列 */
	// Jul. 5, 2002 genta
	case F_EXTHTMLHELP:
	case F_EXECEXTMACRO:				// 2009.06.14 syat
		pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], (LPARAM)Argument[1], 0, 0);
		break;
	//	From Here Dec. 4, 2002 genta
	case F_FILE_REOPEN				://開き直す
	case F_FILE_REOPEN_SJIS			://SJISで開き直す
	case F_FILE_REOPEN_JIS			://JISで開き直す
	case F_FILE_REOPEN_EUC			://EUCで開き直す
	case F_FILE_REOPEN_UNICODE		://Unicodeで開き直す
	case F_FILE_REOPEN_UNICODEBE	://UnicodeBEで開き直す
	case F_FILE_REOPEN_UTF8			://UTF-8で開き直す
	case F_FILE_REOPEN_UTF7			://UTF-7で開き直す
		{
			int noconfirm = 0;
			if (Argument[0] != nullptr){
				noconfirm = ( _wtoi( Argument[0] ) != 0 );
			}
			pcEditView->GetCommander().HandleCommand( Index, true, noconfirm, 0, 0, 0 );
		}
		break;
	//	To Here Dec. 4, 2002 genta
	case F_TOPMOST:
		{
			int lparam1;
			if( Argument[0] != nullptr ){
				lparam1 = _wtoi( Argument[0] );
				pcEditView->GetCommander().HandleCommand( Index, true, lparam1, 0, 0, 0 );
			}
		}
		break;	//	Jan. 29, 2005 genta 抜けていた
	case F_TAGJUMP_KEYWORD:	// @@ 2005.03.31 MIK
		{
			//引数はNULLでもOK
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)Argument[0], 0, 0, 0);
		}
		break;
	case F_NEXTWINDOW:
	case F_PREVWINDOW:
		pcEditView->GetDocument()->HandleCommand( Index );	// 2009.04.11 ryoji F_NEXTWINDOW/F_PREVWINDOWが動作しなかったのを修正
		break;
	case F_MOVECURSORLAYOUT:
	case F_MOVECURSOR:
		{
			if( Argument[0] != nullptr && Argument[1] != nullptr && Argument[2] != nullptr ){
				int lparam1 = _wtoi( Argument[0] ) - 1;
				int lparam2 = _wtoi( Argument[1] ) - 1;
				int lparam3 = _wtoi( Argument[2] );
				pcEditView->GetCommander().HandleCommand( Index, true, lparam1, lparam2, lparam3, 0);
			}else{
				::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
				LS(STR_ERR_DLGMACRO16));
				return false;
			}
		}
		break;
	case F_CHGTABWIDTH:		//  タブサイズを取得、設定する（キーマクロでは取得は無意味）
	case F_CHGWRAPCOLUMN:		//  折り返し桁を取得、設定する（キーマクロでは取得は無意味）
	case F_MACROSLEEP:
	case F_SETDRAWSWITCH:	//  再描画スイッチを取得、設定する
	case F_CHGINSSPACE:		// SPACEの挿入を取得、設定する
		{
			VARIANT vArg[1];			// HandleFunctionに渡す引数
			VARIANT vResult;			// HandleFunctionから返る値
			//	一つ目の引数が数値。
			vArg[0].vt = VT_I4;
			vArg[0].intVal = (Argument[0] != nullptr ? _wtoi(Argument[0]) : 0 );
			return HandleFunction( pcEditView, Index, vArg, 1, vResult );
		}
	case F_SETFONTSIZE:
		{
			int val0 = Argument[0] != nullptr ? _wtoi(Argument[0]) : 0;
			int val1 = Argument[1] != nullptr ? _wtoi(Argument[1]) : 0;
			int val2 = Argument[2] != nullptr ? _wtoi(Argument[2]) : 0;
			pcEditView->GetCommander().HandleCommand( Index, true, (LPARAM)val0, (LPARAM)val1, (LPARAM)val2, 0 );
		}
		break;
	case F_STATUSMSG:
		{
			if( Argument[0] == nullptr ){
				::MYMESSAGEBOX( nullptr, MB_OK | MB_ICONSTOP | MB_TOPMOST, EXEC_ERROR_TITLE,
					LS(STR_ERR_DLGMACRO07) );
				return false;
			}
			std::wstring val0 = Argument[0];
			int val1 = Argument[1] != nullptr ? _wtoi(Argument[1]) : 0;
			if( (val1 & 0x03) == 0 ){
				pcEditView->SendStatusMessage( val0.c_str() );
			}else if( (val1 & 0x03) == 1 ){
				if( nullptr != GetEditWnd().m_cStatusBar.GetStatusHwnd() ){
					pcEditView->SendStatusMessage( val0.c_str() );
				}else{
					InfoMessage( pcEditView->GetHwnd(), L"%s", val0.c_str() );
				}
			}else if( (val1 & 0x03) == 2 ){
				GetEditWnd().m_cStatusBar.SendStatusMessage2( val0.c_str() );
			}
		}
		break;
	case F_MSGBEEP:
		{
			int val0 = Argument[0] != nullptr ? _wtoi(Argument[0]) : 0;
			switch( val0 ){
			case 1: ErrorBeep(); break;
			case 2: ConfirmBeep(); break;
			case 3: WarningBeep(); break;
			case 4: InfoBeep(); break;

			case -1:	//謎仕様
				User32::getInstance()->MessageBeep(val0);
				break;

			case 0:
				[[fallthrough]];

			default:
				DefaultBeep();
				break;
			}
		}
		break;
	case F_COMMITUNDOBUFFER:
		{
			COpeBlk* opeBlk = pcEditView->m_cCommander.GetOpeBlk();
			if( opeBlk ){
				int nCount = opeBlk->GetRefCount();
				opeBlk->SetRefCount(1); // 強制的にリセットするため1を指定
				pcEditView->SetUndoBuffer();
				if( pcEditView->m_cCommander.GetOpeBlk() == nullptr && 0 < nCount ){
					pcEditView->m_cCommander.SetOpeBlk(new COpeBlk());
					pcEditView->m_cCommander.GetOpeBlk()->SetRefCount( nCount );
				}
			}
		}
		break;
	case F_ADDREFUNDOBUFFER:
		{
			COpeBlk* opeBlk = pcEditView->m_cCommander.GetOpeBlk();
			if( opeBlk == nullptr ){
				pcEditView->m_cCommander.SetOpeBlk(new COpeBlk());
			}
			pcEditView->m_cCommander.GetOpeBlk()->AddRef();
		}
		break;
	case F_SETUNDOBUFFER:
		{
			pcEditView->SetUndoBuffer();
		}
		break;
	case F_APPENDUNDOBUFFERCURSOR:
		{
			COpeBlk* opeBlk = pcEditView->m_cCommander.GetOpeBlk();
			if( opeBlk == nullptr ){
				pcEditView->m_cCommander.SetOpeBlk(new COpeBlk());
			}
			opeBlk = pcEditView->m_cCommander.GetOpeBlk();
			opeBlk->AddRef();
			opeBlk->AppendOpe(
				new CMoveCaretOpe(
					pcEditView->GetCaret().GetCaretLogicPos()	// 操作前後のキャレット位置
				)
			);
			pcEditView->SetUndoBuffer();
		}
		break;
	case F_CLIPBOARDEMPTY:
		{
			CClipboard cClipboard(pcEditView->GetHwnd());
			cClipboard.Empty();
		}
		break;
	case F_SETVIEWTOP:
		{
			if( ArgSize <= 0 ){
				return false;
			}
			if( ArgLengths[0] <= 0 ){
				return false;
			}
			if( !WCODE::Is09( Argument[0][0] ) ){
				return false;
			}
			CLayoutYInt nLineNum = CLayoutYInt(_wtoi(Argument[0]) - 1);
			if( nLineNum < 0 ){
				nLineNum = CLayoutYInt(0);
			}
			pcEditView->SyncScrollV( pcEditView->ScrollAtV( nLineNum ));
		}
		break;
	case F_SETVIEWLEFT:
		{
			if( ArgSize <= 0 ){
				return false;
			}
			if( ArgLengths[0] <= 0 ){
				return false;
			}
			if( !WCODE::Is09( Argument[0][0] ) ){
				return false;
			}
			CLayoutXInt nColumn = CLayoutXInt(_wtoi(Argument[0]) - 1);
			if( nColumn < 0 ){
				nColumn = CLayoutXInt(0);
			}
			pcEditView->SyncScrollH( pcEditView->ScrollAtH( nColumn ) );
		}
		break;
	default:
		//	引数なし。
		pcEditView->GetCommander().HandleCommand( Index, true, 0, 0, 0, 0 );	//	標準
		break;
	}
	return true;
}

inline bool VariantToBStr(Variant& varCopy, VARIANT& arg)
{
	return VariantChangeType(&varCopy.Data, &(arg), 0, VT_BSTR) == S_OK;
}

inline bool VariantToI4(Variant& varCopy, VARIANT& arg)
{
	return VariantChangeType(&varCopy.Data, &(arg), 0, VT_I4) == S_OK;
}

/**	値を返す関数を処理する

	@param View      [in] 対象となるView
	@param ID        [in] 下位16bit: 関数番号
	@param Arguments [in] 引数の配列
	@param ArgSize   [in] 引数の数(Argument)
	@param Result  [out] 結果の値を返す場所。戻り値がfalseのときは不定。
	
	@return true: 成功, false: 失敗

	@author 鬼
	@date 2003.02.21 鬼
	@date 2003.06.01 Moca 関数追加
	@date 2005.08.05 maru,zenryaku 関数追加
	@date 2005.11.29 FILE VariantChangeType対応
*/
bool CMacro::HandleFunction(CEditView *View, EFunctionCode ID, VARIANT *Arguments, int ArgSize, VARIANT &Result)
{
	Variant varCopy;	// VT_BYREFだと困るのでコピー用

	//2003-02-21 鬼
	switch(LOWORD(ID))
	{
	case F_GETFILENAME:
		{
			const WCHAR* FileName = View->m_pcEditDoc->m_cDocFile.GetFilePath();
			SysString S(FileName, wcslen(FileName));
			Wrap(&Result)->Receive(S);
		}
		return true;
	case F_GETSAVEFILENAME:
		//	2006.09.04 ryoji 保存時のファイルのパス
		{
			const WCHAR* FileName = View->m_pcEditDoc->m_cDocFile.GetSaveFilePath();
			SysString S(FileName, lstrlen(FileName));
			Wrap(&Result)->Receive(S);
		}
		return true;
	case F_GETSELECTED:
		{
			if(View->GetSelectionInfo().IsTextSelected())
			{
				CNativeW cMem;
				if(!View->GetSelectedDataSimple(cMem)) return false;
				SysString S(cMem.GetStringPtr(), cMem.GetStringLength());
				Wrap(&Result)->Receive(S);
			}
			else
			{
				Result.vt = VT_BSTR;
				Result.bstrVal = SysAllocString(L"");
			}
		}
		return true;
	case F_EXPANDPARAMETER:
		// 2003.02.24 Moca
		{
			if(ArgSize != 1) return false;
			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
			//void ExpandParameter(const char* pszSource, char* pszBuffer, int nBufferLen);
			//pszSourceを展開して、pszBufferにコピー
			wchar_t *Source;
			int SourceLength;
			Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
			wchar_t Buffer[2048];
			CSakuraEnvironment::ExpandParameter(Source, Buffer, 2047);
			delete[] Source;
			SysString S(Buffer, wcslen(Buffer));
			Wrap(&Result)->Receive(S);
		}
		return true;
	case F_GETLINESTR:
		//	2003.06.01 Moca マクロ追加
		{
			if( ArgSize != 1 ) return false;
			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
			if( -1 < varCopy.Data.lVal ){
				const wchar_t *Buffer;
				CLogicInt nLength;
				CLogicInt nLine;
				if( 0 == varCopy.Data.lVal ){
					nLine = View->GetCaret().GetCaretLogicPos().GetY2();
				}else{
					nLine = CLogicInt(varCopy.Data.lVal - 1);
				}
				Buffer = View->m_pcEditDoc->m_cDocLineMgr.GetLine(nLine)->GetDocLineStrWithEOL(&nLength);
				if( Buffer != nullptr ){
					SysString S( Buffer, nLength );
					Wrap( &Result )->Receive( S );
				}else{
					Result.vt = VT_BSTR;
					Result.bstrVal = SysAllocString(L"");
				}
			}else{
				return false;
			}
		}
		return true;
	case F_GETLINECOUNT:
		//	2003.06.01 Moca マクロ追加
		{
			if( ArgSize != 1 ) return false;
			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
			if( 0 == varCopy.Data.lVal ){
				int nLineCount;
				nLineCount = View->m_pcEditDoc->m_cDocLineMgr.GetLineCount();
				Wrap( &Result )->Receive( nLineCount );
			}else{
				return false;
			}
		}
		return true;
	case F_CHGTABWIDTH:
		//	2004.03.16 zenryaku マクロ追加
		{
			if( ArgSize != 1 ) return false;
			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
			int nTab = (Int)View->m_pcEditDoc->m_cLayoutMgr.GetTabSpaceKetas();
			Wrap( &Result )->Receive( nTab );
			// 2013.04.30 Moca 条件追加。不要な場合はChangeLayoutParamを呼ばない
			if( 0 < varCopy.Data.iVal && nTab != varCopy.Data.iVal ){
				View->GetDocument()->m_bTabSpaceCurTemp = true;
				GetEditWnd().ChangeLayoutParam(
					false, 
					CKetaXInt(varCopy.Data.iVal),
					View->m_pcEditDoc->m_cLayoutMgr.m_tsvInfo.m_nTsvMode,
					View->m_pcEditDoc->m_cLayoutMgr.GetMaxLineKetas()
				);

				// 2009.08.28 nasukoji	「折り返さない」選択時にTAB幅が変更されたらテキスト最大幅の再算出が必要
				if( View->m_pcEditDoc->m_nTextWrapMethodCur == WRAP_NO_TEXT_WRAP ){
					// CEditWnd::ChangeLayoutParam->CLayoutMgr::ChangeLayoutParam->
					// CLayoutMgr::_DoLayoutにて長さ算出済みなのでbCalLineLen=FALSE指定
					View->m_pcEditDoc->m_cLayoutMgr.CalculateTextWidth(FALSE);
				}
				GetEditWnd().RedrawAllViews( nullptr );		// TAB幅が変わったので再描画が必要
			}
		}
		return true;
	case F_ISTEXTSELECTED:
		//	2005.07.30 maru マクロ追加
		{
			if(View->GetSelectionInfo().IsTextSelected()) {
				if(View->GetSelectionInfo().IsBoxSelecting()) {
					Wrap( &Result )->Receive( 2 );	//矩形選択中
				} else {
					Wrap( &Result )->Receive( 1 );	//選択中
				}
			} else {
				Wrap( &Result )->Receive( 0 );		//非選択中
			}
		}
		return true;
	case F_GETSELLINEFROM:
		//	2005.07.30 maru マクロ追加
		{
			Wrap( &Result )->Receive( (Int)View->GetSelectionInfo().m_sSelect.GetFrom().y + 1 );
		}
		return true;
	case F_GETSELCOLUMNFROM:
		//	2005.07.30 maru マクロ追加
		{
			Wrap( &Result )->Receive( (Int)View->GetSelectionInfo().m_sSelect.GetFrom().x + 1 );
		}
		return true;
	case F_GETSELLINETO:
		//	2005.07.30 maru マクロ追加
		{
			Wrap( &Result )->Receive( (Int)View->GetSelectionInfo().m_sSelect.GetTo().y + 1 );
		}
		return true;
	case F_GETSELCOLUMNTO:
		//	2005.07.30 maru マクロ追加
		{
			Wrap( &Result )->Receive( (Int)View->GetSelectionInfo().m_sSelect.GetTo().x + 1);
		}
		return true;
	case F_ISINSMODE:
		//	2005.07.30 maru マクロ追加
		{
			Wrap( &Result )->Receive(View->IsInsMode() /* Oct. 2, 2005 genta */);
		}
		return true;
	case F_GETCHARCODE:
		//	2005.07.31 maru マクロ追加
		{
			Wrap( &Result )->Receive(View->m_pcEditDoc->GetDocumentEncoding());
		}
		return true;
	case F_GETLINECODE:
		//	2005.08.04 maru マクロ追加
		{
			int n;
			switch( View->m_pcEditDoc->m_cDocEditor.GetNewLineCode().GetType() ){
			case EEolType::cr_and_lf:			n = 0; break;
			case EEolType::carriage_return:		n = 1; break;
			case EEolType::line_feed:			n = 2; break;
			case EEolType::next_line:			n = 3; break;
			case EEolType::line_separator:		n = 4; break;
			case EEolType::paragraph_separator:	n = 5; break;
			default:							n = 0; break;
			}
			Wrap( &Result )->Receive( n );
		}
		return true;
	case F_ISPOSSIBLEUNDO:
		//	2005.08.04 maru マクロ追加
		{
			Wrap( &Result )->Receive( View->m_pcEditDoc->m_cDocEditor.IsEnableUndo() );
		}
		return true;
	case F_ISPOSSIBLEREDO:
		//	2005.08.04 maru マクロ追加
		{
			Wrap( &Result )->Receive( View->m_pcEditDoc->m_cDocEditor.IsEnableRedo() );
		}
		return true;
	case F_CHGWRAPCOLUMN:
		//	2008.06.19 ryoji マクロ追加
		{
			if( ArgSize != 1 ) return false;
			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
			Wrap( &Result )->Receive( (Int)View->m_pcEditDoc->m_cLayoutMgr.GetMaxLineKetas() );
			if( varCopy.Data.iVal < MINLINEKETAS || varCopy.Data.iVal > MAXLINEKETAS )
				return true;
			View->m_pcEditDoc->m_nTextWrapMethodCur = WRAP_SETTING_WIDTH;
			View->m_pcEditDoc->m_bTextWrapMethodCurTemp = !( View->m_pcEditDoc->m_nTextWrapMethodCur == View->m_pcEditDoc->m_cDocType.GetDocumentAttribute().m_nTextWrapMethod );
			GetEditWnd().ChangeLayoutParam(
				false, 
				View->m_pcEditDoc->m_cLayoutMgr.GetTabSpaceKetas(),
				View->m_pcEditDoc->m_cLayoutMgr.m_tsvInfo.m_nTsvMode,
				CKetaXInt(varCopy.Data.iVal)
			);
		}
		return true;
	case F_ISCURTYPEEXT:
		//	2006.09.04 ryoji 指定した拡張子が現在のタイプ別設定に含まれているかどうかを調べる
		{
			if( ArgSize != 1 ) return false;

			WCHAR *Source;
			int SourceLength;

			int nType1 = View->m_pcEditDoc->m_cDocType.GetDocumentType().GetIndex();	// 現在のタイプ

			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
			Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
			int nType2 = CDocTypeManager().GetDocumentTypeOfExt(Source).GetIndex();	// 指定拡張子のタイプ
			delete[] Source;

			Wrap( &Result )->Receive( (nType1 == nType2)? 1: 0 );	// タイプ別設定の一致／不一致
		}
		return true;
	case F_ISSAMETYPEEXT:
		//	2006.09.04 ryoji ２つの拡張子が同じタイプ別設定に含まれているかどうかを調べる
		{
			if( ArgSize != 2 ) return false;

			WCHAR *Source;
			int SourceLength;

			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
			Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
			int nType1 = CDocTypeManager().GetDocumentTypeOfExt(Source).GetIndex();	// 拡張子１のタイプ
			delete[] Source;

			if(VariantChangeType(&varCopy.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
			Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
			int nType2 = CDocTypeManager().GetDocumentTypeOfExt(Source).GetIndex();	// 拡張子２のタイプ
			delete[] Source;

			Wrap( &Result )->Receive( (nType1 == nType2)? 1: 0 );	// タイプ別設定の一致／不一致
		}
		return true;
	case F_INPUTBOX:
		//	2011.03.18 syat テキスト入力ダイアログの表示
		{
			if( ArgSize < 1 ) return false;
			WCHAR *Source;
			int SourceLength;

			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
			Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
			std::wstring sMessage = Source;	// 表示メッセージ
			delete[] Source;

			std::wstring sDefaultValue = L"";
			if( ArgSize >= 2 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
				Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
				sDefaultValue = Source;	// デフォルト値
				delete[] Source;
			}

			int nMaxLen = _MAX_PATH;
			if( ArgSize >= 3 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[2]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
				nMaxLen = varCopy.Data.intVal;	// 最大入力長
				if( nMaxLen <= 0 ){
					nMaxLen = _MAX_PATH;
				}
			}

			WCHAR *Buffer = new WCHAR[ nMaxLen+1 ];
			size_t nLen = t_min( sDefaultValue.length(), (size_t)nMaxLen);
			wmemcpy( Buffer, sDefaultValue.c_str(), nLen );
			Buffer[nLen] = L'\0';
			auto& cDlgInput1 = *CDlgInput1::getInstance();
			if( cDlgInput1.DoModal( G_AppInstance(), View->GetHwnd(), L"sakura macro", sMessage.c_str(), nMaxLen, Buffer ) ) {
				SysString S( Buffer, wcslen(Buffer) );
				Wrap( &Result )->Receive( S );
			}else{
				Result.vt = VT_BSTR;
				Result.bstrVal = SysAllocString(L"");
			}
			delete[] Buffer;
		}
		return true;
	case F_MESSAGEBOX:	// メッセージボックスの表示
	case F_ERRORMSG:	// メッセージボックス（エラー）の表示
	case F_WARNMSG:		// メッセージボックス（警告）の表示
	case F_INFOMSG:		// メッセージボックス（情報）の表示
	case F_OKCANCELBOX:	// メッセージボックス（確認：OK／キャンセル）の表示
	case F_YESNOBOX:	// メッセージボックス（確認：はい／いいえ）の表示
		//	2011.03.18 syat メッセージボックスの表示
		if (ArgSize < 1) return false;
		try
		{
			const auto eFunc = static_cast<EFunctionCode>(LOWORD(ID));

			_variant_t varMsg{ Arguments[0] };
			varMsg.ChangeType( VT_BSTR );
			std::wstring sMessage{ static_cast<_bstr_t>(varMsg) };	// 表示文字列

			UINT uType = MB_OK;		// メッセージボックス種別
			const std::map<EFunctionCode, UINT> types = {
				{ F_ERRORMSG,		MB_OK | MB_ICONSTOP },
				{ F_WARNMSG,		MB_OK | MB_ICONEXCLAMATION },
				{ F_INFOMSG,		MB_OK | MB_ICONINFORMATION },
				{ F_OKCANCELBOX,	MB_OKCANCEL | MB_ICONQUESTION },
				{ F_YESNOBOX,		MB_YESNO | MB_ICONQUESTION },
			};
			if (auto it = types.find(eFunc);
				it != types.end())
			{
				uType = it->second;
			}
			else if (F_MESSAGEBOX == eFunc &&
				2 <= ArgSize)
			{
				_variant_t varType{ Arguments[1] };
				varType.ChangeType(VT_UI4);
				uType = varType;
			}

			auto ret = MessageBoxS(
				sMessage,
				uType,
				View->GetHwnd(),
				L"sakura macro"
			);

			Wrap( &Result )->Receive( ret );
		}
		catch (const _com_error&)
		{
			return false;
		}
		return true;

	case F_COMPAREVERSION:
		//	2011.03.18 syat バージョン番号の比較
		{
			if( ArgSize != 2 ) return false;
			WCHAR *Source;
			int SourceLength;

			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
			Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
			std::wstring sVerA = Source;	// バージョンA
			delete[] Source;

			if(VariantChangeType(&varCopy.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
			Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
			std::wstring sVerB = Source;	// バージョンB
			delete[] Source;

			Wrap( &Result )->Receive( CompareVersion( sVerA.c_str(), sVerB.c_str() ) );
		}
		return true;
	case F_MACROSLEEP:
		//	2011.03.18 syat 指定した時間（ミリ秒）停止する
		{
			if( ArgSize != 1 ) return false;

			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_UI4) != S_OK) return false;	// VT_UI4として解釈
			CWaitCursor cWaitCursor( View->GetHwnd() );	// カーソルを砂時計にする
			::Sleep( varCopy.Data.uintVal );
			Wrap( &Result )->Receive( 0 );	//戻り値は今のところ0固定
		}
		return true;
	case F_FILEOPENDIALOG:
	case F_FILESAVEDIALOG:
		//	2011.03.18 syat ファイルダイアログの表示
		{
			WCHAR *Source;
			int SourceLength;
			std::wstring sDefault;
			std::wstring sFilter;

			if( ArgSize >= 1 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
				Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
				sDefault = Source;	// 既定のファイル名
				delete[] Source;
			}

			if( ArgSize >= 2 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
				Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
				sFilter = Source;	// フィルタ文字列
				delete[] Source;
			}
			// sDefaultの先はSFilePath型
			if (MAX_PATH <= sDefault.length()) {
				return false;
			}

			auto& cDlgOpenFile = *CDlgOpenFile::getInstance();
			cDlgOpenFile.Create(
				G_AppInstance(), View->GetHwnd(),
				sFilter.c_str(),
				sDefault.c_str()
			);
			bool bRet;
			WCHAR szPath[ _MAX_PATH ];
			wcscpy( szPath, sDefault.c_str() );
			if( LOWORD(ID) == F_FILEOPENDIALOG ){
				bRet = cDlgOpenFile.DoModal_GetOpenFileName( szPath );
			}else{
				bRet = cDlgOpenFile.DoModal_GetSaveFileName( szPath );
			}
			if( bRet ){
				SysString S( szPath, wcslen(szPath) );
				Wrap( &Result )->Receive( S );
			}else{
				Result.vt = VT_BSTR;
				Result.bstrVal = SysAllocString(L"");
			}
		}
		return true;
	case F_FOLDERDIALOG:
		//	2011.03.18 syat フォルダーダイアログの表示
		{
			WCHAR *Source;
			int SourceLength;
			std::wstring sMessage;
			std::wstring sDefault;

			if( ArgSize >= 1 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
				Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
				sMessage = Source;	// 表示メッセージ
				delete[] Source;
			}

			if( ArgSize >= 2 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
				Wrap(&varCopy.Data.bstrVal)->GetW(&Source, &SourceLength);
				sDefault = Source;	// 既定のファイル名
				delete[] Source;
			}
			// sDefaultは[MAX_PATH]
			if (MAX_PATH <= sDefault.length()) {
				return false;
			}

			WCHAR szPath[ _MAX_PATH ];
			int nRet = SelectDir( View->GetHwnd(), sMessage.c_str(), sDefault.c_str(), szPath );
			if( nRet == IDOK ){
				SysString S( szPath, wcslen(szPath) );
				Wrap( &Result )->Receive( S );
			}else{
				Result.vt = VT_BSTR;
				Result.bstrVal = SysAllocString(L"");
			}
		}
		return true;
	case F_GETCLIPBOARD:
		//	2011.03.18 syat クリップボードの文字列を取得
		{
			int nOpt = 0;

			if( ArgSize >= 1 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
				nOpt = varCopy.Data.intVal;	// オプション
			}

			CNativeW memBuff;
			bool bColumnSelect = false;
			bool bLineSelect = false;
			bool bRet = View->MyGetClipboardData( memBuff, &bColumnSelect, &bLineSelect );
			if( bRet ){
				SysString S( memBuff.GetStringPtr(), memBuff.GetStringLength() );
				Wrap( &Result )->Receive( S );
			}else{
				Result.vt = VT_BSTR;
				Result.bstrVal = SysAllocString(L"");
			}
		}
		return true;
	case F_SETCLIPBOARD:
		//	2011.03.18 syat クリップボードに文字列を設定
		{
			std::wstring sValue;
			int nOpt = 0;

			if( ArgSize >= 1 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
				nOpt = varCopy.Data.intVal;	// オプション
			}

			if( ArgSize >= 2 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;	// VT_BSTRとして解釈
				Wrap(&varCopy.Data.bstrVal)->GetW(&sValue);
			}

			// 2013.06.12 オプション設定
			bool bColumnSelect = ((nOpt & 0x01) == 0x01);
			bool bLineSelect = ((nOpt & 0x02) == 0x02);
			bool bRet = View->MySetClipboardData( sValue, bColumnSelect, bLineSelect );
			Wrap( &Result )->Receive( bRet );
		}
		return true;

	case F_LAYOUTTOLOGICLINENUM:
		// レイアウト→ロジック行
		{
			if( ArgSize < 1 ){
				return false;
			}
			if( !VariantToI4(varCopy, Arguments[0]) ){
				return false;
			}
			CLayoutInt nLineNum = CLayoutInt(varCopy.Data.lVal - 1);
			int ret = 0;
			if( View->m_pcEditDoc->m_cLayoutMgr.GetLineCount() == nLineNum ){
				ret = (Int)View->m_pcEditDoc->m_cDocLineMgr.GetLineCount() + 1;
			}else{
				const CLayout* pcLayout = View->m_pcEditDoc->m_cLayoutMgr.SearchLineByLayoutY(nLineNum);
				if( pcLayout != nullptr ){
					ret = pcLayout->GetLogicLineNo() + 1;
				}else{
					return false;
				}
			}
			Wrap(&Result)->Receive(ret);
		}
		return true;

	case F_LINECOLUMNTOINDEX:
		// レイアウト→ロジック桁
		{
			if( ArgSize < 2 ){
				return false;
			}
			if( !VariantToI4(varCopy, Arguments[0]) ){
				return false;
			}
			CLayoutInt nLineNum = CLayoutInt(varCopy.Data.lVal - 1);
			if( !VariantToI4(varCopy, Arguments[1]) ){
				return false;
			}
			CLayoutInt nLineCol = CLayoutInt(varCopy.Data.lVal - 1);
			if( nLineNum < 0 ){
				return false;
			}

			CLayoutPoint nLayoutPos(nLineCol, nLineNum);
			CLogicPoint nLogicPos( CLogicInt(0), CLogicInt(0) );
			View->m_pcEditDoc->m_cLayoutMgr.LayoutToLogic(nLayoutPos, &nLogicPos);
			int ret = nLogicPos.GetX() + 1;
			Wrap(&Result)->Receive(ret);
		}
		return true;

	case F_LOGICTOLAYOUTLINENUM:
	case F_LINEINDEXTOCOLUMN:
		// ロジック→レイアウト行/桁
		{
			if( ArgSize < 2 ){
				return false;
			}
			if( !VariantToI4(varCopy, Arguments[0]) ){
				return false;
			}
			CLogicInt nLineNum = CLogicInt(varCopy.Data.lVal - 1);
			if( !VariantToI4(varCopy, Arguments[1]) ){
				return false;
			}
			CLogicInt nLineIdx = CLogicInt(varCopy.Data.lVal - 1);
			if( nLineNum < 0 ){
				return false;
			}

			CLogicPoint nLogicPos(nLineIdx, nLineNum);
			CLayoutPoint nLayoutPos(CLayoutInt(0),CLayoutInt(0));
			View->m_pcEditDoc->m_cLayoutMgr.LogicToLayout(nLogicPos, &nLayoutPos);
			int ret = ((LOWORD(ID) == F_LOGICTOLAYOUTLINENUM) ? (Int)nLayoutPos.GetY2() : (Int)nLayoutPos.GetX2()) + 1;
			Wrap(&Result)->Receive(ret);
		}
		return true;

	case F_GETCOOKIE:
		{
			Variant varCopy2;
			if( ArgSize >= 2 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;
				if(VariantChangeType(&varCopy2.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;
				SysString ret = View->GetDocument()->m_cCookie.GetCookie(varCopy.Data.bstrVal, varCopy2.Data.bstrVal);
				Wrap( &Result )->Receive( ret );
				return true;
			}
			return false;
		}
	case F_GETCOOKIEDEFAULT:
		{
			Variant varCopy2, varCopy3;
			if( ArgSize >= 3 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;
				if(VariantChangeType(&varCopy2.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;
				if(VariantChangeType(&varCopy3.Data, &(Arguments[2]), 0, VT_BSTR) != S_OK) return false;
				SysString ret = View->GetDocument()->m_cCookie.GetCookieDefault(varCopy.Data.bstrVal, varCopy2.Data.bstrVal,
					varCopy3.Data.bstrVal, SysStringLen(varCopy3.Data.bstrVal) );
				Wrap( &Result )->Receive( ret );
				return true;
			}
			return false;
		}
	case F_SETCOOKIE:
		{
			Variant varCopy2, varCopy3;
			if( ArgSize >= 3 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;
				if(VariantChangeType(&varCopy2.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;
				if(VariantChangeType(&varCopy3.Data, &(Arguments[2]), 0, VT_BSTR) != S_OK) return false;
				int ret = View->GetDocument()->m_cCookie.SetCookie(varCopy.Data.bstrVal, varCopy2.Data.bstrVal,
					varCopy3.Data.bstrVal, SysStringLen(varCopy3.Data.bstrVal) );
				Wrap( &Result )->Receive( ret );
				return true;
			}
			return false;
		}
	case F_DELETECOOKIE:
		{
			Variant varCopy2;
			if( ArgSize >= 2 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;
				if(VariantChangeType(&varCopy2.Data, &(Arguments[1]), 0, VT_BSTR) != S_OK) return false;
				int ret = View->GetDocument()->m_cCookie.DeleteCookie(varCopy.Data.bstrVal, varCopy2.Data.bstrVal);
				Wrap( &Result )->Receive( ret );
				return true;
			}
			return false;
		}
	case F_GETCOOKIENAMES:
		{
			if( ArgSize >= 1 ){
				if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_BSTR) != S_OK) return false;
				SysString ret = View->GetDocument()->m_cCookie.GetCookieNames(varCopy.Data.bstrVal);
				Wrap( &Result )->Receive( ret );
				return true;
			}
			return false;
		}
	case F_SETDRAWSWITCH:
		{
			if( 1 <= ArgSize ){
				if( !VariantToI4(varCopy, Arguments[0]) ) return false;
				int ret = (GetEditWnd().SetDrawSwitchOfAllViews(varCopy.Data.iVal != 0) ? 1: 0);
				Wrap( &Result )->Receive( ret );
				return true;
			}
			return false;
		}
	case F_GETDRAWSWITCH:
		{
			int ret = (View->GetDrawSwitch() ? 1: 0);
			Wrap( &Result )->Receive( ret );
			return true;
		}
	case F_ISSHOWNSTATUS:
		{
			int ret = (nullptr != GetEditWnd().m_cStatusBar.GetStatusHwnd() ? 1: 0);
			Wrap( &Result )->Receive( ret );
			return true;
		}
	case F_GETSTRWIDTH:
		{
			Variant varCopy2;
			if( 1 <= ArgSize ){
				if( !VariantToBStr(varCopy, Arguments[0]) ){ return false; }
				if( 2 <= ArgSize ){
					if( !VariantToI4(varCopy2, Arguments[1]) ){ return false; }
				}else{
					varCopy2.Data.lVal = 1;
				}
				const wchar_t* pLine = varCopy.Data.bstrVal;
				int nLen = ::SysStringLen(varCopy.Data.bstrVal);
				if( 2 <= nLen ){
					if( pLine[nLen-2] == WCODE::CR && pLine[nLen-1] == WCODE::LF ){
						nLen--;
					}
				}
				const int nTabWidth = (Int)View->GetDocument()->m_cLayoutMgr.GetTabSpaceKetas();
				int nPosX = varCopy2.Data.lVal - 1;
				for( int i =0; i < nLen; ){
					if( pLine[i] == WCODE::TAB ){
						nPosX += nTabWidth - (nPosX % nTabWidth);
					}else{
						nPosX += (Int)CNativeW::GetKetaOfChar(pLine, nLen, i);
					}
					i += t_max(1, (int)(Int)CNativeW::GetSizeOfChar(pLine, nLen, i));
				}
				nPosX -=  varCopy2.Data.lVal - 1;
				Wrap( &Result )->Receive( nPosX );
				return true;
			}
			return false;
		}
	case F_GETSTRLAYOUTLENGTH:
		{
			Variant varCopy2;
			if( 1 <= ArgSize ){
				if( !VariantToBStr(varCopy, Arguments[0]) ){ return false; }
				if( 2 <= ArgSize ){
					if( !VariantToI4(varCopy2, Arguments[1]) ){ return false; }
				}else{
					varCopy2.Data.lVal = 1;
				}
				CDocLine tmpDocLine;
				tmpDocLine.SetDocLineString(varCopy.Data.bstrVal, ::SysStringLen(varCopy.Data.bstrVal), GetDllShareData().m_Common.m_sEdit.m_bEnableExtEol);
				const int tmpLenWithEol1 = tmpDocLine.GetLengthWithoutEOL() + (0 < tmpDocLine.GetEol().GetLen() ? 1: 0);
				const CLayoutXInt offset(varCopy2.Data.lVal - 1);
				const CLayout tmpLayout(
					&tmpDocLine,
					CLogicPoint(0,0),
					CLogicXInt(tmpLenWithEol1),
					COLORIDX_TEXT,
					offset,
					nullptr
				);
				CLayoutXInt width = View->LineIndexToColumn(&tmpLayout, tmpDocLine.GetLengthWithEOL()) - offset;
				Wrap( &Result )->Receive( (Int)width );
				return true;
			}
			return false;
		}
	case F_GETDEFAULTCHARLENGTH:
		{
			CLayoutXInt width = View->GetTextMetrics().GetLayoutXDefault();
			Wrap( &Result )->Receive( (Int)width );
			return true;
		}
	case F_ISINCLUDECLIPBOARDFORMAT:
		{
			if( 1 <= ArgSize ){
				if( !VariantToBStr(varCopy, Arguments[0]) ) return false;
				CClipboard cClipboard(View->GetHwnd());
				bool bret = cClipboard.IsIncludeClipboardFormat(varCopy.Data.bstrVal);
				Wrap( &Result )->Receive( bret ? 1 : 0 );
				return true;
			}
			return false;
		}
	case F_GETCLIPBOARDBYFORMAT:
		{
			Variant varCopy2, varCopy3;
			if( 2 <= ArgSize ){
				if( !VariantToBStr(varCopy, Arguments[0]) ) return false;
				if( !VariantToI4(varCopy2, Arguments[1]) ) return false;
				if( 3 <= ArgSize ){
					if( !VariantToI4(varCopy3, Arguments[2]) ) return false;
				}else{
					varCopy3.Data.lVal = -1;
				}
				CClipboard cClipboard(View->GetHwnd());
				CNativeW mem;
				CEol cEol = View->m_pcEditDoc->m_cDocEditor.GetNewLineCode();
				cClipboard.GetClipboardByFormat(mem, varCopy.Data.bstrVal, varCopy2.Data.lVal, varCopy3.Data.lVal, cEol);
				SysString ret = SysString(mem.GetStringPtr(), mem.GetStringLength());
				Wrap( &Result )->Receive( ret );
				return true;
			}
			return false;
		}
	case F_SETCLIPBOARDBYFORMAT:
		{
			Variant varCopy2, varCopy3, varCopy4;
			if( 3 <= ArgSize ){
				if( !VariantToBStr(varCopy, Arguments[0]) ) return false;
				if( !VariantToBStr(varCopy2, Arguments[1]) ) return false;
				if( !VariantToI4(varCopy3, Arguments[2]) ) return false;
				if( 3 <= ArgSize ){
					if( !VariantToI4(varCopy4, Arguments[3]) ) return false;
				}else{
					varCopy4.Data.lVal = -1;
				}
				CClipboard cClipboard(View->GetHwnd());
				CStringRef cstr(varCopy.Data.bstrVal, ::SysStringLen(varCopy.Data.bstrVal));
				bool bret = cClipboard.SetClipboardByFormat(cstr, varCopy2.Data.bstrVal, varCopy3.Data.lVal, varCopy4.Data.lVal);
				Wrap( &Result )->Receive( bret ? 1 : 0 );
				return true;
			}
			return false;
		}
	case F_GETLINEATTRIBUTE:
		{
			int nLineNum;
			int nAttType;
			if( ArgSize < 2 ){
				return false;
			}
			if( !variant_to_int(Arguments[0], nLineNum) ) return false;
			if( !variant_to_int(Arguments[1], nAttType) ) return false;
			CLogicInt nLine;
			if( 0 == nLineNum ){
				nLine = View->GetCaret().GetCaretLogicPos().GetY2();
			}else if( nLineNum < 0 ){
				return false;
			}else{
				nLine = CLogicInt(nLineNum - 1); // nLineNumは1開始
			}
			const CDocLine* pcDocLine = View->GetDocument()->m_cDocLineMgr.GetLine(nLine);
			if( pcDocLine == nullptr ){
				return false;
			}
			int nRet;
			switch( nAttType ){
			case 0:
				nRet = (CModifyVisitor().IsLineModified(pcDocLine, View->GetDocument()->m_cDocEditor.m_cOpeBuf.GetNoModifiedSeq()) ? 1: 0);
				break;
			case 1:
				nRet = pcDocLine->m_sMark.m_cModified.GetSeq();
				break;
			case 2:
				nRet = (pcDocLine->m_sMark.m_cBookmarked ? 1: 0);
				break;
			case 3:
				nRet = pcDocLine->m_sMark.m_cDiffmarked;
				break;
			case 4:
				nRet = (pcDocLine->m_sMark.m_cFuncList.GetFuncListMark() ? 1: 0 );
				break;
			default:
				return false;
			}
			Wrap( &Result )->Receive( nRet );
			return true;
		}
	case F_ISTEXTSELECTINGLOCK:
		{
			if( View->GetSelectionInfo().m_bSelectingLock ) {
				if( View->GetSelectionInfo().IsBoxSelecting() ) {
					Wrap( &Result )->Receive( 2 );	//選択ロック+矩形選択中
				}else{
					Wrap( &Result )->Receive( 1 );	//選択ロック中
				}
			}else{
				Wrap( &Result )->Receive( 0 );		//非ロック中
			}
		}
		return true;
	case F_GETVIEWLINES:
		{
			int nLines = (Int)View->GetTextArea().m_nViewRowNum;
			Wrap( &Result )->Receive( nLines );
			return true;
		}
	case F_GETVIEWCOLUMNS:
		{
			int nColumns = (Int)View->GetTextArea().m_nViewColNum;
			Wrap( &Result )->Receive( nColumns );
			return true;
		}
	case F_CREATEMENU:
		{
			Variant varCopy2;
			if( 2 <= ArgSize ){
				if( !VariantToI4(varCopy, Arguments[0]) ) return false;
				if( !VariantToBStr(varCopy2, Arguments[1]) ) return false;
				std::vector<wchar_t> vStrMenu;
				int nLen = (int)wcslen(varCopy2.Data.bstrVal);
				vStrMenu.assign( nLen + 1, L'\0' );
				wcscpy(&vStrMenu[0], varCopy2.Data.bstrVal);
				HMENU hMenu = ::CreatePopupMenu();
				std::vector<HMENU> vHmenu;
				vHmenu.push_back( hMenu );
				HMENU hMenuCurrent = hMenu;
				int nPos = 0;
				wchar_t* p;
				int i = 1;
				while ((p = my_strtok(&vStrMenu[0], nLen, &nPos, L","))) {
					wchar_t* r = p;
					int nFlags = MF_STRING;
					int nFlagBreak = 0;
					bool bSpecial = false;
					bool bRadio = false;
					bool bSubMenu = false;
					int nBreakNum = 0;
					if( p[0] == L'[' ){
						r++;
						while( *r != L']' && *r != L'\0' ){
							switch( *r ){
							case L'S':
								if( !bSubMenu ){
									HMENU hMenuSub = ::CreatePopupMenu();
									vHmenu.push_back( hMenuSub );
									bSubMenu = true;
								}
								break;
							case L'E':
								nBreakNum++;
								break;
							case L'C':
								nFlags |= MF_CHECKED;
								break;
							case L'D':
								nFlags |= MF_GRAYED;
								break;
							case L'R':
								bRadio = true;
								break;
							case L'B':
								nFlagBreak |= MF_MENUBARBREAK;
								break;
							default:
								break;
							}
							r++;
						}
						if( *r == L']' ){
							r++;
						}
					}
					if( p[0] == L'-' && p[1] == L'\0' ){
						nFlags |= MF_SEPARATOR;
						r++;
						bSpecial = true;
					}

					if( bSubMenu ){
						nFlags |= nFlagBreak;
						::InsertMenuW(hMenuCurrent, UINT(-1), nFlags | MF_BYPOSITION | MF_POPUP, UINT_PTR(vHmenu.back()), r);
						hMenuCurrent = vHmenu.back();
					}else if( bSpecial ){
						nFlags |= nFlagBreak;
						::InsertMenuW(hMenuCurrent, UINT(-1), nFlags | MF_BYPOSITION, 0, nullptr);
					}else{
						nFlags |= nFlagBreak;
						::InsertMenuW(hMenuCurrent, UINT(-1), nFlags | MF_BYPOSITION, i, r);
						if( bRadio ){
							::CheckMenuRadioItem( hMenuCurrent, i, i, i, MF_BYCOMMAND );
						}
						i++;
					}
					for( int n = 0; n < nBreakNum; n++ ){
						if( 1 < vHmenu.size() ){
							vHmenu.resize( vHmenu.size() - 1 );
						}
						hMenuCurrent = vHmenu.back();
					}
				}
				POINT pt;
				int nViewPointType = varCopy.Data.lVal;
				if( nViewPointType == 1 ){
					// キャレット位置
					pt = View->GetCaret().CalcCaretDrawPos( View->GetCaret().GetCaretLayoutPos() );
					if ( View->GetTextArea().GetAreaLeft() <= pt.x && View->GetTextArea().GetAreaTop() <= pt.y
						&& pt.x < View->GetTextArea().GetAreaRight() && pt.y < View->GetTextArea().GetAreaBottom() ){
						::ClientToScreen( View->GetHwnd(), &pt );
					}else{
						::GetCursorPos( &pt );
					}
				}else{
					// マウス位置
					::GetCursorPos( &pt );
				}
				RECT rcWork;
				GetMonitorWorkRect( pt, &rcWork );
				int nId = ::TrackPopupMenu( hMenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON | TPM_RETURNCMD,
											( pt.x > rcWork.left )? pt.x: rcWork.left,
											( pt.y < rcWork.bottom )? pt.y: rcWork.bottom,
											0, View->GetHwnd(), nullptr);
				::DestroyMenu( hMenu );
				Wrap( &Result )->Receive( nId );
				return true;
			}
			return false;
		}
	case F_GETVIEWTOP:
		{
			int nLine = (Int)View->GetTextArea().GetViewTopLine();
			Wrap( &Result )->Receive( nLine + 1 );
			return true;
		}
	case F_CHGINSSPACE:
		{
			if( ArgSize != 1 ) return false;
			if(VariantChangeType(&varCopy.Data, &(Arguments[0]), 0, VT_I4) != S_OK) return false;	// VT_I4として解釈
			auto& bInsSpace = View->m_pcEditDoc->m_cDocType.GetDocumentAttributeWrite().m_bInsSpace;
			Wrap( &Result )->Receive( bInsSpace ? 1 : 0 );
			if (varCopy.Data.iVal == 0) bInsSpace = false;
			else if (varCopy.Data.iVal == 1) bInsSpace = true;
			return true;
		}
	default:
		return false;
	}
}
