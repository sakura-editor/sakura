/*! @file */
/*
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "StdAfx.h"
#include "util/string_ex2.h"

#include "basis/CEol.h"
#include "charset/charcode.h"
#include "mem/CNativeW.h"
#include "util/string_ex.h"

/*!
 * @brief 文字列バッファに値を詰める
 *
 * 処理内容は wcscpy_s の独自拡張と似た感じ。
 * ・コピー元データを指定した長さだけコピーする。
 * ・出力先末尾は必ずNUL終端する。
 * ・入り切らないときは切り詰める。
 *
 * @param[in,out] dst 文字列バッファのポインター。
 * @param[in] dst_size 文字列バッファの要素数。NUL終端の分を含んだ値を指定する。
 * @param[in] src 設定する文字列。NUL文字を含んでいてもよい。
 * @return 文字列バッファの末尾を指すポインター。
 */
wchar_t* wcs_pushW(
	wchar_t* dst,
	size_t dst_size,
	std::wstring_view src
)
{
	// 出力先を固定長バッファとして扱う
	auto buffer = std::span{ dst, dst_size };

	// 出力先にコピーする
	wcscpy_s(buffer, src);

	// 出力先の末尾を指すポインターを返す
	const auto addLength = std::min(src.length(), dst_size - 1);
	return &buffer[addLength];
}

/*!
 * @brief 文字列バッファに値を詰める
 *
 * @param[in,out] dst 文字列バッファのポインター。
 * @param[in] dst_size 文字列バッファの要素数。NUL終端の分を含んだ値を指定する。
 * @param[in] src 設定する文字列。NUL文字を含んでいてもよい。
 * @param[in] src_length 設定する文字列の長さ。NUL終端の分は含まない値を指定する。
 * @return 文字列バッファの末尾を指すポインター。
 */
wchar_t* wcs_pushW(
	wchar_t* dst,
	size_t dst_size,
	const wchar_t* src,
	size_t src_length
)
{
	return wcs_pushW(
		dst,
		dst_size,
		std::wstring_view{ src, src_length }
	);
}

/*! 文字のエスケープ

	@param org [in] 変換したい文字列
	@param buf [out] 変換後の文字列を入れるバッファ
	@param cesc  [in] エスケープしないといけない文字
	@param cwith [in] エスケープに使う文字
	
	@retval 出力したバイト数 (Unicodeの場合は文字数)

	文字列中にそのまま使うとまずい文字がある場合にその文字の前に
	エスケープキャラクタを挿入するために使う．

	@note 変換後のデータは最大で元の文字列の2倍になる
	@note この関数は2バイト文字の考慮を行っていない

	@author genta
	@date 2002/01/04 新規作成
	@date 2002/01/30 genta &専用(dupamp)から一般の文字を扱えるように拡張．
		dupampはinline関数にした．
	@date 2002/02/01 genta bugfix エスケープする文字とされる文字の出力順序が逆だった
	@date 2004/06/19 genta Generic mapping対応
*/
int cescape(const WCHAR* org, WCHAR* buf, WCHAR cesc, WCHAR cwith)
{
	WCHAR *out = buf;
	for( ; *org != L'\0'; ++org, ++out ){
		if( *org == cesc ){
			*out = cwith;
			++out;
		}
		*out = *org;
	}
	*out = L'\0';
	return int(out - buf);
}

/*!	文字列が指定された文字で終わっていなかった場合には
	末尾にその文字を付加する．

	@param pszPath [i/o]操作する文字列
	@param nMaxLen [in]バッファ長
	@param c [in]追加したい文字
	@retval  0 \が元から付いていた
	@retval  1 \を付加した
	@retval -1 バッファが足りず、\を付加できなかった
	@date 2003.06.24 Moca 新規作成
*/
int AddLastChar( WCHAR* pszPath, int nMaxLen, WCHAR c ){
	auto pos = int(wcslen(pszPath));
	// 何もないときは\を付加
	if( 0 == pos ){
		if( nMaxLen <= pos + 1 ){
			return -1;
		}
		pszPath[0] = c;
		pszPath[1] = L'\0';
		return 1;
	}
	// 最後が\でないときも\を付加(日本語を考慮)
	else if( *::CharPrev( pszPath, &pszPath[pos] ) != c ){
		if( nMaxLen <= pos + 1 ){
			return -1;
		}
		pszPath[pos] = c;
		pszPath[pos + 1] = L'\0';
		return 1;
	}
	return 0;
}

/* CR0LF0,CRLF,LF,CRで区切られる「行」を返す。改行コードは行長に加えない */
const char* GetNextLine(
	const char*		pData,
	int				nDataLen,
	int*			pnLineLen,
	int*			pnBgn,
	CEol*			pcEol
)
{
	int		i;
	int		nBgn;
	nBgn = *pnBgn;

	//	May 15, 2000 genta
	pcEol->SetType( EEolType::none );
	if( *pnBgn >= nDataLen ){
		return nullptr;
	}
	for( i = *pnBgn; i < nDataLen; ++i ){
		/* 改行コードがあった */
		if( pData[i] == '\n' || pData[i] == '\r' ){
			/* 行終端子の種類を調べる */
			pcEol->SetTypeByString( &pData[i], nDataLen - i );
			break;
		}
	}
	*pnBgn = i + pcEol->GetLen();
	*pnLineLen = i - nBgn;
	return &pData[nBgn];
}

/*!
	GetNextLineのwchar_t版
	GetNextLineより作成
	static メンバ関数
*/
const wchar_t* GetNextLineW(
	const wchar_t*	pData,		//!< [in]	検索文字列
	int				nDataLen,	//!< [in]	検索文字列の文字数
	int*			pnLineLen,	//!< [out]	1行の文字数を返すただしEOLは含まない
	int*			pnBgn,		//!< [i/o]	検索文字列のオフセット位置
	CEol*			pcEol,		//!< [out]	EOL
	bool			bExtEol
)
{
	int		i;
	int		nBgn;
	nBgn = *pnBgn;

	pcEol->SetType( EEolType::none );
	if( *pnBgn >= nDataLen ){
		return nullptr;
	}
	for( i = *pnBgn; i < nDataLen; ++i ){
		// 改行コードがあった
		if( WCODE::IsLineDelimiter(pData[i], bExtEol) ){
			// 行終端子の種類を調べる
			pcEol->SetTypeByString(&pData[i], nDataLen - i);
			break;
		}
	}
	*pnBgn = i + pcEol->GetLen();
	*pnLineLen = i - nBgn;
	return &pData[nBgn];
}

//! データを指定「文字数」以内に切り詰める。戻り値は結果の文字数。
size_t LimitStringLengthW(
	LPCWSTR			pszData,		//!< [in]
	size_t			nDataLength,	//!< [in]
	size_t			nLimitLength,	//!< [in]
	CNativeW&		cmemDes			//!< [out]
)
{
	size_t n = nDataLength;
	if(n>nLimitLength){
		size_t i = 0;
		size_t charSize = CNativeW::GetSizeOfChar(pszData, nDataLength, i);
		for(; i + charSize <= nLimitLength;){
			i += charSize;
			charSize = CNativeW::GetSizeOfChar(pszData, nDataLength, i);
		}
		n = i;
	}
	cmemDes.SetString(pszData,n);
	return n;
}

void GetLineColumn( const wchar_t* pLine, int* pnJumpToLine, int* pnJumpToColumn )
{
	int		i;
	int		j;
	int		nLineLen;
	wchar_t	szNumber[32];
	nLineLen = (int)wcslen( pLine );
	i = 0;
	for( ; i < nLineLen; ++i ){
		if( pLine[i] >= L'0' &&
			pLine[i] <= L'9' ){
			break;
		}
	}
	wmemset( szNumber, 0, int(std::size(szNumber)) );
	if( i >= nLineLen ){
	}else{
		/* 行位置 改行単位行番号(1起点)の抽出 */
		j = 0;
		for( ; i < nLineLen && j + 1 < int(std::size(szNumber)); ){
			szNumber[j] = pLine[i];
			j++;
			++i;
			if( pLine[i] >= L'0' &&
				pLine[i] <= L'9' ){
				continue;
			}
			break;
		}
		*pnJumpToLine = _wtoi( szNumber );

		/* 桁位置 改行単位行先頭からのバイト数(1起点)の抽出 */
		if( i < nLineLen && pLine[i] == ',' ){
			wmemset( szNumber, 0, int(std::size(szNumber)) );
			j = 0;
			++i;
			for( ; i < nLineLen && j + 1 < int(std::size(szNumber)); ){
				szNumber[j] = pLine[i];
				j++;
				++i;
				if( pLine[i] >= L'0' &&
					pLine[i] <= L'9' ){
					continue;
				}
				break;
			}
			*pnJumpToColumn = _wtoi( szNumber );
		}
	}
	return;
}

/*
	scanf的安全スキャン

	使用例:
		int a[3];
		scan_ints("1,23,4,5", "%d,%d,%d", a);
		//結果: a[0]=1, a[1]=23, a[2]=4 となる。
*/
int scan_ints(
	const wchar_t*	pszData,	//!< [in]
	const wchar_t*	pszFormat,	//!< [in]
	int*			anBuf		//!< [out]
)
{
	//要素数
	int num = 0;
	const wchar_t* p = pszFormat;
	while(*p){
		if(*p==L'%')num++;
		p++;
	}

	//スキャン
	int dummy[32];
	memset(dummy,0,sizeof(dummy));
	int nRet = swscanf(
		pszData,pszFormat,
		&dummy[ 0],&dummy[ 1],&dummy[ 2],&dummy[ 3],&dummy[ 4],&dummy[ 5],&dummy[ 6],&dummy[ 7],&dummy[ 8],&dummy[ 9],
		&dummy[10],&dummy[11],&dummy[12],&dummy[13],&dummy[14],&dummy[15],&dummy[16],&dummy[17],&dummy[18],&dummy[19],
		&dummy[20],&dummy[21],&dummy[22],&dummy[23],&dummy[24],&dummy[25],&dummy[26],&dummy[27],&dummy[28],&dummy[29]
	);

	//結果コピー
	for(int i=0;i<num;i++){
		anBuf[i]=dummy[i];
	}

	return nRet;
}
