/*!	@file
	@brief コードページ

	@author Sakura-Editor collaborators
*/
/*
	Copyright (C) 2010-2012 Moca
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "StdAfx.h"
#include "CCodePage.h"
#include "charcode.h"
#include "codechecker.h"
#include "dlg/CDialog.h"
#include "util/tchar_convert.h"
#include <algorithm>
#include "apiwrap/StdControl.h"

typedef BOOL (WINAPI *pfn_GetCPInfoExT_t)(UINT, DWORD, CPINFOEX*);

const DWORD nToWideCharFlags  = 0;
const DWORD nToMultiByteFlags = WC_SEPCHARS;

// 特定コードでは0を指定しないとエラーになる
DWORD GetMultiByteFlgas(UINT codepage){
	switch(codepage){
	case 4:
	case 50220:
	case 50221:
	case 50222:
	case 50225:
	case 50227:
	case 50229:
	case 57002:
	case 57003:
	case 57004:
	case 57005:
	case 57006:
	case 57007:
	case 57008:
	case 57009:
	case 57010:
	case 57011:
	case 65000:
	case 65001:
	case 54936:
		return 0;
	default:
		break;
	}
	return nToMultiByteFlags;
}

// 表記：
// ECodeTypeとCP_ACPは値が衝突している。CODE_CPACP != CP_ACP
// charcodeEx: ECodeType + CODE_CPACP + CODE_CPOEM + コードページ
// codepageEx: CODE_CPACP + CODE_CPOEM + コードページ
// codepage: コードページ + CP_ACP, CP_OEMCP
inline UINT CodePageExToMSCP(int codepageEx)
{
	if( codepageEx == CODE_CPACP ){
		return CP_ACP;
	}else if( codepageEx == CODE_CPOEM ){
		return CP_OEMCP;
	}
	return codepageEx;
}

/*!
	CODEPAGE → Unicode 変換関数
	@param pbError NULL許容
	@return 変換した文字列の長さ(WCHAR単位)
*/
EConvertResult CCodePage::CPToUni(const char* pSrc, const int nSrcLen, wchar_t* pDst, int nDstCchLen, int& nRetLen, UINT codepage)
{
	if( nSrcLen < 1 ){
		nRetLen = 0;
		return RESULT_COMPLETE;
	}
	nRetLen = ::MultiByteToWideChar(codepage, nToWideCharFlags, pSrc, nSrcLen, pDst, nDstCchLen);
	if( nRetLen == 0 ){
		// ERROR_INSUFFICIENT_BUFFER
		// ERROR_INVALID_FLAGS
		// ERROR_INVALID_PARAMETER
		// ERROR_NO_UNICODE_TRANSLATION
		return RESULT_FAILURE;
	}
	return RESULT_COMPLETE;
}

/*!	CODEPAGE→Unicodeコード変換
*/
EConvertResult CCodePage::CPToUnicode(const CMemory& cSrc, CNativeW* pDst, int codepageEx)
{
	// ソース取得
	int nSrcLen = cSrc.GetRawLength();
	const char* pSrc = reinterpret_cast<const char*>( cSrc.GetRawPtr() );

	UINT codepage = CodePageExToMSCP(codepageEx);
	int nDstCch = ::MultiByteToWideChar(codepage, nToWideCharFlags, pSrc, nSrcLen, nullptr, 0);
	// 変換先バッファサイズとその確保
	wchar_t* pDstBuffer = new (std::nothrow) wchar_t[nDstCch];
	if( pDstBuffer == nullptr ){
		return RESULT_FAILURE;
	}

	// 変換
	int nDstLen; // cch
	EConvertResult ret = CPToUni(pSrc, nSrcLen, pDstBuffer, nDstCch, nDstLen, codepage);

	pDst->_GetMemory()->SetRawDataHoldBuffer( pDstBuffer, nDstLen*sizeof(wchar_t) );
	delete [] pDstBuffer;

	return ret;
}

EConvertResult CCodePage::UniToCP(const wchar_t* pSrc, const int nSrcLen, char* pDst, int nDstByteLen, int& nRetLen, UINT codepage)
{
	if( nSrcLen < 1 ){
		nRetLen = 0;
		return RESULT_COMPLETE;
	}

	BOOL bDefaultChar = FALSE;
	DWORD flag = GetMultiByteFlgas(codepage);
	nRetLen = WideCharToMultiByte2(codepage, flag, pSrc, nSrcLen, pDst, nDstByteLen);
	if( nRetLen <= 0 ){
#ifdef _DEBUG
		DWORD errorCd = GetLastError();
		switch(errorCd){
		case ERROR_INSUFFICIENT_BUFFER:
			DEBUG_TRACE(L"UniToCP::ERROR_INSUFFICIENT_BUFFER\n"); break;
		case ERROR_INVALID_FLAGS:
			DEBUG_TRACE(L"UniToCP::ERROR_INVALID_FLAGS\n"); break;
		case ERROR_INVALID_PARAMETER:
			DEBUG_TRACE(L"UniToCP::ERROR_INVALID_PARAMETER\n"); break;
//		case ERROR_NO_UNICODE_TRANSLATION:
//			DEBUG_TRACE(L"ERROR_NO_UNICODE_TRANSLATION"); break;
		default:
			DEBUG_TRACE(L"UniToCP %x\n", errorCd); break;
		}
#endif
		return RESULT_FAILURE;
	}
	if( bDefaultChar ){
		return RESULT_LOSESOME;
	}
	return RESULT_COMPLETE;
}

EConvertResult CCodePage::UnicodeToCP(const CNativeW& cSrc, CMemory* pDst, int codepageEx)
{
	const wchar_t* pSrc = cSrc.GetStringPtr();
	int nSrcLen = cSrc.GetStringLength();
	
	if( 0 == nSrcLen ){
		return RESULT_COMPLETE;
	}
	UINT codepage = CodePageExToMSCP(codepageEx);

	// 必要なバッファサイズを調べてメモリを確保
	// なんだけど、Windows 2000では 50220,50221,50222(ISO-2022-JP系)を使うと値がおかしいことがあるとか
	DWORD flag = GetMultiByteFlgas(codepage);
	int nBuffSize = WideCharToMultiByte2(codepage, flag, pSrc, nSrcLen, nullptr, 0);
	if( 0 == nBuffSize ){
#ifdef _DEBUG
		DWORD errorCd = GetLastError();
		switch(errorCd){
		case ERROR_INSUFFICIENT_BUFFER:
			DEBUG_TRACE(L"UnicodeToCP::ERROR_INSUFFICIENT_BUFFER\n"); break;
		case ERROR_INVALID_FLAGS:
			DEBUG_TRACE(L"UnicodeToCP::ERROR_INVALID_FLAGS\n"); break;
		case ERROR_INVALID_PARAMETER:
			DEBUG_TRACE(L"UnicodeToCP::ERROR_INVALID_PARAMETER\n"); break;
//		case ERROR_NO_UNICODE_TRANSLATION:
//			DEBUG_TRACE(L"ERROR_NO_UNICODE_TRANSLATION"); break;
		default:
			DEBUG_TRACE(L"UnicodeToCP::UniToCP %x\n", errorCd); break;
		}
#endif
		return RESULT_FAILURE;
	}
	char* pDstBuffer = new (std::nothrow) char[nBuffSize];
	if( pDstBuffer == nullptr ){
		return RESULT_FAILURE;
	}

	// 変換
	int nDstLen;
	EConvertResult ret = UniToCP(pSrc, nSrcLen, pDstBuffer, nBuffSize, nDstLen, codepage);
	// pMem を更新
	pDst->SetRawDataHoldBuffer(pDstBuffer, nDstLen);
	delete [] pDstBuffer;
	return ret;
}

// 文字コード表示用	UNICODE → Hex 変換
EConvertResult CCodePage::UnicodeToHex(const wchar_t* cSrc, const int iSLen, WCHAR* pDst, const CommonSetting_Statusbar* psStatusbar)
{
	// コードの特性がわからないので何もしない
	return CCodeBase::UnicodeToHex(cSrc, iSLen, pDst, psStatusbar);
}

int CCodePage::GetNameNormal(LPWSTR outName, int charcodeEx)
{
	if( IsValidCodeType(charcodeEx) ){
		wcscpy(outName, CCodeTypeName(static_cast<ECodeType>(charcodeEx)).Normal());
		return 1;
	}
	UINT codepage = CodePageExToMSCP(charcodeEx);
	if( codepage == CP_ACP ){
		wcscpy(outName, L"CP_ACP");
	}else if( codepage == CP_OEMCP ){
		wcscpy(outName, L"CP_OEM");
	}else{
		auto_sprintf(outName, L"CP%d", codepage);
	}
	return 2;
}

int CCodePage::GetNameShort(LPWSTR outName, int charcodeEx)
{
	if( IsValidCodeType(charcodeEx) ){
		wcscpy(outName, CCodeTypeName(static_cast<ECodeType>(charcodeEx)).Short());
		return 1;
	}
	UINT codepage = CodePageExToMSCP(charcodeEx);
	if( codepage == CP_ACP ){
		wcscpy(outName, L"cp_acp");
	}else if( codepage == CP_OEMCP ){
		wcscpy(outName, L"cp_oem");
	}else{
		auto_sprintf(outName, L"cp%d", codepage);
	}
	return 2;
}

int CCodePage::GetNameLong(LPWSTR outName, int charcodeEx)
{
	if( IsValidCodeType(charcodeEx) ){
		wcscpy(outName, CCodeTypeName(static_cast<ECodeType>(charcodeEx)).Normal());
		return 1;
	}
	UINT codepage = CodePageExToMSCP(charcodeEx);
	if( codepage == CP_ACP ){
		wcscpy(outName, L"CP_ACP");
	}else if( codepage == CP_OEMCP ){
		wcscpy(outName, L"CP_OEMCP");
	}else{
		CPINFOEX cpInfo;
		cpInfo.CodePageName[0] = L'\0';
		if( ::GetCPInfoEx(codepage, 0, &cpInfo) ){
			wcscpy(outName, cpInfo.CodePageName);
		}else{
			auto_sprintf(outName, L"CP%d", codepage);
		}
	}
	return 2;
}

/*!
	@brief 文字コード名を "  [名前]" の形式で返す

	@param[in] charcodeEx 文字コード種別またはコードページ
*/
std::wstring CCodePage::GetNameBracket(int charcodeEx)
{
	if( IsValidCodeType(charcodeEx) ){
		return CCodeTypeName(static_cast<ECodeType>(charcodeEx)).Bracket();
	}
	const UINT codepage = CodePageExToMSCP(charcodeEx);
	if( codepage == CP_ACP ){
		return L"  [CP_ACP]";
	}else if( codepage == CP_OEMCP ){
		return L"  [CP_OEM]";
	}else{
		return std::format(L"  [CP{}]", charcodeEx);
	}
}

/*!
	@brief 文字コード名を "  [名前]" の形式で outName に書き込む

	@param[out] outName 出力先の固定長バッファ。収まらない分は切り詰める
	@param[in] charcodeEx 文字コード種別またはコードページ
	@retval 1 文字コード種別だった
	@retval 2 コードページ（マルチバイトのコードページ）だった
*/
int CCodePage::GetNameBracket(std::span<WCHAR> outName, int charcodeEx)
{
	if( outName.empty() ){
		throw std::invalid_argument("outName is empty");
	}
	wcscpy_s(outName, GetNameBracket(charcodeEx));
	return IsValidCodeType(charcodeEx) ? 1 : 2;
}

EEncodingTrait CCodePage::GetEncodingTrait(int charcodeEx)
{
	switch(charcodeEx){
	case CODE_SJIS:
	case CODE_JIS:
	case CODE_EUC:
	case CODE_LATIN1:
	case CODE_UTF8:
	case CODE_UTF7:
	case CODE_CESU8:
		return ENCODING_TRAIT_ASCII;
	case CODE_UNICODE:
		return ENCODING_TRAIT_UTF16LE;
	case CODE_UNICODEBE:
		return ENCODING_TRAIT_UTF16BE;
	case CODE_CODEMAX:
	case CODE_AUTODETECT:
	case CODE_ERROR:
		return ENCODING_TRAIT_ERROR;
	default:
		break;
	}

	UINT codepage = CodePageExToMSCP(charcodeEx);

	switch(codepage){
	case 1200:
		return ENCODING_TRAIT_UTF16LE;
	case 1201:
		return ENCODING_TRAIT_UTF16BE;
	case 12000:
		return ENCODING_TRAIT_UTF32LE;
	case 12001:
		return ENCODING_TRAIT_UTF32BE;
	default:
		break;
	}
	CHAR testCrlf[10];
	int nRet = ::WideCharToMultiByte(codepage, 0, L"\r\n", 2, testCrlf, sizeof(testCrlf), nullptr, nullptr);
	switch(nRet){
	case 2:
		if( 0 == memcmp(testCrlf, "\x0d\x25", 2) ){
			WCHAR nel[1] = {0x0085};
			CHAR testNel[10];
			int nRetNel = ::WideCharToMultiByte(codepage, 0, nel, 1, testNel, sizeof(testNel), nullptr, nullptr);
			if( nRetNel && 0 == memcmp(testNel, "\x15", 1) ){
				return ENCODING_TRAIT_EBCDIC;
			}
			return ENCODING_TRAIT_EBCDIC_CRLF;
		}
		if(0 == memcmp(testCrlf, "\r\n", 2)){ return ENCODING_TRAIT_ASCII; }
		return ENCODING_TRAIT_ERROR;
	case 4:
		if(0 == memcmp(testCrlf, "\r\0\n\0", 4)){ return ENCODING_TRAIT_UTF16LE; }
		if(0 == memcmp(testCrlf, "\0\r\0\n", 4)){ return ENCODING_TRAIT_UTF16BE; }
		return ENCODING_TRAIT_ERROR;
	case 8:
		if(0 == memcmp(testCrlf, "\r\0\0\0\n\0\0\0", 8)){ return ENCODING_TRAIT_UTF32LE; }
		if(0 == memcmp(testCrlf, "\0\0\0\r\0\0\0\n", 8)){ return ENCODING_TRAIT_UTF32BE; }
		return ENCODING_TRAIT_ERROR;
	default:
		return ENCODING_TRAIT_ERROR;
	}
}

volatile CCodePage::CodePageList* s_list = nullptr;

struct sortByCodePage{
	bool operator() (const std::pair<int, std::wstring>& left, const std::pair<int, std::wstring>& right) const {
		return left.first < right.first;
	}
};

// static
CCodePage::CodePageList& CCodePage::GetCodePageList()
{
	static CCodePage::CodePageList result;
	// マルチスレッド:s_listにロックが必要
	if( nullptr != s_list ){
		return result;
	}
	result.clear();
	s_list = &result;
	if( FALSE == ::EnumSystemCodePages(reinterpret_cast<CODEPAGE_ENUMPROC>(CallBackEnumCodePages), CP_INSTALLED) ){
		return result;
	}
	s_list = nullptr;

	// 名前を取得
	CPINFOEX cpInfo;
	for( auto it = result.begin(); it != result.end(); ++it ){
		cpInfo.CodePageName[0] = L'\0';
		if( ::GetCPInfoEx(it->first, 0, &cpInfo) ){
			it->second = cpInfo.CodePageName;
		}else{
			std::wstring code = it->second;
			it->second += L" CP(";
			it->second += code;
			it->second += L")";
		}
	}
	// 独自実装部分を定義
	result.emplace_back( 12000, L"12000 (UTF-32LE)" );
	result.emplace_back( 12001, L"12001 (UTF-32BE)" );

	std::sort(result.begin(),result.end(), sortByCodePage());
	return result;
}

//static
BOOL CALLBACK CCodePage::CallBackEnumCodePages( LPCWSTR pCodePageString )
{
	// pCodePageString は文字列に格納された数字
	CCodePage::CodePageList* pList = const_cast<CCodePage::CodePageList*>(s_list);
	pList->push_back(CCodePage::CodePageList::value_type(_wtoi( pCodePageString ), pCodePageString));
	return TRUE;
}

int CCodePage::AddComboCodePages([[maybe_unused]] HWND hwnd, HWND combo, int nSelCode)
{
	int nSel = -1;
	int nIdx = ApiWrap::Combo_AddString( combo, L"CP_ACP" );
	ApiWrap::Combo_SetItemData( combo, nIdx, CODE_CPACP );
	if( nSelCode == CODE_CPACP ){
		ApiWrap::Combo_SetCurSel(combo, nIdx);
		nSel = nIdx;
	}
	nIdx = ApiWrap::Combo_AddString( combo, L"CP_OEM" );
	if( nSelCode == CODE_CPOEM ){
		ApiWrap::Combo_SetCurSel(combo, nIdx);
		nSel = nIdx;
	}
	ApiWrap::Combo_SetItemData( combo, nIdx, CODE_CPOEM );
	CCodePage::CodePageList& cpList = CCodePage::GetCodePageList();
	for( auto it = cpList.cbegin(); it != cpList.cend(); ++it ){
		nIdx = ApiWrap::Combo_AddString(combo, it->second.c_str());
		ApiWrap::Combo_SetItemData(combo, nIdx, it->first);
		if( nSelCode == it->first ){
			ApiWrap::Combo_SetCurSel(combo, nIdx);
			nSel = nIdx;
		}
	}
	// 幅を変更
	CDialog::OnCbnDropDown(combo, true);

	// CPのチェックボックスがDisableになるのでフォーカスを移動
	::SetFocus(combo);
	return nSel;
}

int CCodePage::WideCharToMultiByte2( UINT codepage, int flags, const wchar_t* pSrc, int nSrcLen, char* pDst, int nDstLen )
{
	int ret = ::WideCharToMultiByte(codepage, flags, pSrc, nSrcLen, pDst, nDstLen, nullptr, nullptr);
	if( ret == 0 && nSrcLen != 0 ){
		DWORD errorCd = GetLastError();
		if( errorCd == ERROR_INVALID_FLAGS ){
			// flagsを0にして再挑戦
			ret = ::WideCharToMultiByte(codepage, 0, pSrc, nSrcLen, pDst, nDstLen, nullptr, nullptr);
		}
	}
	return ret;
}
