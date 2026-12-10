/*! @file */
/*
	Copyright (C) 2010-2012 Moca
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "StdAfx.h"
#include "CUtf32.h"
#include "charcode.h"
#include "codechecker.h"
#include "codeutil.h"
#include <memory>
#include <new>

// UTF-32 ⇔ UTF-16 の変換関数。
// 変換できないデータは U+DC00〜U+DCFF（バイナリ1バイト）として扱う。
// CCodePage にあった実装を、処理を変えずに移したもの。
namespace {

int S_UTF32LEToUnicode( const char* pSrc, int nSrcLen, wchar_t* pDst, int nDstLen )
{
	const unsigned char* pSrcByte = reinterpret_cast<const unsigned char*>(pSrc);
	if( pDst == nullptr ){
		int nDstUseLen = 0;
		int i = 0;
		for(; i < nSrcLen; ){
			if( i + 3 < nSrcLen ){
				if( pSrcByte[i+3] == 0x00 && pSrcByte[i+2] == 0x00 ){
					wchar_t c = static_cast<wchar_t>(pSrcByte[i+1] << 8 | pSrcByte[i]);
					if( IsUtf16SurrogHi(c) || IsUtf16SurrogLow(c) ){
						// サロゲート断片。バイトごとに出力する)
						nDstUseLen += 4;
					}else{
						nDstUseLen++;
					}
				}else if( pSrcByte[i+3] == 0x00 && pSrcByte[i+2] <= 0x10 ){
					nDstUseLen += 2;
				}else{
					// UCS-4(UTF-16範囲外。バイトごとに出力する)
					nDstUseLen += 4;
				}
				i+=4;
			}else{
				nDstUseLen += nSrcLen - i;
				i += nSrcLen - i;
			}
		}
		return nDstUseLen;
	}
	int nDstUseLen = 0;
	int nDstUseCharLen;
	int i = 0;
	unsigned short* pDstShort = reinterpret_cast<unsigned short*>(pDst);
	for(; i < nSrcLen; ){
		if( i + 3 < nSrcLen ){
			if( pSrcByte[i+3] == 0x00 && pSrcByte[i+2] == 0x00 ){
				wchar_t c = static_cast<wchar_t>(pSrcByte[i+1] << 8 | pSrcByte[i]);
				if( IsUtf16SurrogHi(c) || IsUtf16SurrogLow(c) ){
					nDstUseCharLen = 4;
					if( nDstUseLen + nDstUseCharLen <= nDstLen ){
						CCodeBase::BinToText(pSrcByte + i, nDstUseCharLen, pDstShort + nDstUseLen);
					}else{
						return 0;
					}
				}else{
					nDstUseCharLen = 1;
					if( nDstUseLen + nDstUseCharLen <= nDstLen ){
						pDst[nDstUseLen] = c;
					}else{
						return 0;
					}
				}
				nDstUseLen += nDstUseCharLen;
				i+=4;
			}else if( pSrcByte[i+3] == 0x00 && pSrcByte[i+2] <= 0x10 ){
				nDstUseCharLen = 2;
				if( nDstUseLen + nDstUseCharLen <= nDstLen ){
					UINT c = (pSrcByte[i+2] << 16) | (pSrcByte[i+1] << 8) | pSrcByte[i];
					UINT x = c - 0x10000;
					pDst[nDstUseLen]   = static_cast<wchar_t>(0xd800 | (x >> 10));
					pDst[nDstUseLen+1] = static_cast<wchar_t>(0xdc00 | (x & 0x3ff));
					nDstUseLen += nDstUseCharLen;
				}else{
					return 0;
				}
				i+=4;
			}else{
				// UCS-4(UTF-16範囲外。バイトごとに出力する)
				nDstUseCharLen = 4;
				if( nDstUseLen + nDstUseCharLen <= nDstLen ){
					CCodeBase::BinToText(pSrcByte +i, nDstUseCharLen, pDstShort + nDstUseLen);
					nDstUseLen += nDstUseCharLen;
				}else{
					return 0;
				}
			}
		}else{
			nDstUseCharLen = nSrcLen - i;
			if( nDstUseLen + nDstUseCharLen <= nDstLen ){
				CCodeBase::BinToText(pSrcByte + i, nDstUseCharLen, pDstShort + nDstUseLen);
				nDstUseLen += nDstUseCharLen;
			}else{
				return 0;
			}
			i += nSrcLen - i;
		}
	}
	return nDstUseLen;
}

int S_UTF32BEToUnicode( const char* pSrc, int nSrcLen, wchar_t* pDst, int nDstLen )
{
	const unsigned char* pSrcByte = reinterpret_cast<const unsigned char*>(pSrc);
	if( pDst == nullptr ){
		int nDstUseLen = 0;
		int i = 0;
		for(; i < nSrcLen; ){
			if( i + 3 < nSrcLen ){
				if( pSrcByte[i+1] == 0x00 && pSrcByte[i] == 0x00 ){
					wchar_t c = static_cast<wchar_t>(pSrcByte[i+2] << 8 | pSrcByte[i+3]);
					if( IsUtf16SurrogHi(c) || IsUtf16SurrogLow(c) ){
						// サロゲート断片。バイトごとに出力する)
						nDstUseLen += 4;
					}else{
						nDstUseLen++;
					}
				}else if( pSrcByte[i+1] <= 0x10 && pSrcByte[i] == 0x00 ){
					nDstUseLen += 2;
				}else{
					// UCS-4(UTF-16範囲外。バイトごとに出力する)
					nDstUseLen += 4;
				}
				i+=4;
			}else{
				nDstUseLen += nSrcLen - i;
				i += nSrcLen - i;
			}
		}
		return nDstUseLen;
	}
	int nDstUseLen = 0;
	int nDstUseCharLen;
	int i = 0;
	unsigned short* pDstShort = reinterpret_cast<unsigned short*>(pDst);
	for(; i < nSrcLen; ){
		if( i + 3 < nSrcLen ){
			if( pSrcByte[i] == 0x00 && pSrcByte[i+1] == 0x00 ){
				wchar_t c = static_cast<wchar_t>(pSrcByte[i+2] << 8 | pSrcByte[i+3]);
				if( IsUtf16SurrogHi(c) || IsUtf16SurrogLow(c) ){
					nDstUseCharLen = 4;
					if( nDstUseLen + nDstUseCharLen <= nDstLen ){
						CCodeBase::BinToText(pSrcByte +i, nDstUseCharLen, pDstShort + nDstUseLen);
					}else{
						return 0;
					}
				}else{
					nDstUseCharLen = 1;
					if( nDstUseLen + nDstUseCharLen <= nDstLen ){
						pDst[nDstUseLen] = c;
					}else{
						return 0;
					}
				}
				nDstUseLen += nDstUseCharLen;
			}else if( pSrcByte[i] == 0x00 && pSrcByte[i+1] <= 0x10 ){
				nDstUseCharLen = 2;
				if( nDstUseLen + nDstUseCharLen <= nDstLen ){
					UINT c = (pSrcByte[i+1] << 16) | (pSrcByte[i+2] << 8) | pSrcByte[i+3];
					UINT x = c - 0x10000;
					pDst[nDstUseLen]   = static_cast<wchar_t>(0xd800 | (x >> 10));
					pDst[nDstUseLen+1] = static_cast<wchar_t>(0xdc00 | (x & 0x3ff));
					nDstUseLen += nDstUseCharLen;
				}else{
					return 0;
				}
			}else{
				// UCS-4(UTF-16範囲外。バイトごとに出力する)
				nDstUseCharLen = 4;
				if( nDstUseLen + nDstUseCharLen <= nDstLen ){
					CCodeBase::BinToText(pSrcByte + i, nDstUseCharLen, pDstShort + nDstUseLen);
					nDstUseLen += nDstUseCharLen;
				}else{
					return 0;
				}
			}
			i+=4;
		}else{
			nDstUseCharLen = nSrcLen - i;
			if( nDstUseLen + nDstUseCharLen <= nDstLen ){
				CCodeBase::BinToText(pSrcByte + i, nDstUseCharLen, pDstShort + nDstUseLen);
				nDstUseLen += nDstUseCharLen;
			}else{
				return 0;
			}
			i += nSrcLen - i;
		}
	}
	return nDstUseLen;
}

bool BinToUTF32( const unsigned short* pSrc, int Len, char* pDst, int nDstLen )
{
	if( 4 <= nDstLen ){
		for( int i = 0; i < Len; i++ ){
			pDst[i] = char(CCodeBase::TextToBin(pSrc[i]));
		}
		for( int k = Len; k < 4; k++ ){
			pDst[k] = 0;
		}
	}else{
		return false;
	}
	return true;
}

int S_UnicodeToUTF32LE( const wchar_t* pSrc, int nSrcLen, char* pDst, int nDstLen )
{
	if( pDst == nullptr ){
		int nDstUseLen = 0;
		int nBinaryLen = 0;
		int i = 0;
		for(; i < nSrcLen; ){
			// 4Byteに満たないバイナリデータは4Byte単位で出力
			if( i + 1 < nSrcLen && IsUtf16SurrogHi( pSrc[i] ) && IsUtf16SurrogLow( pSrc[i+1] ) ){
				if( nBinaryLen != 0 ){
					nDstUseLen += 4;
					nBinaryLen = 0;
				}
				nDstUseLen += 4;
				i += 2;
			}else if( IsBinaryOnSurrogate( pSrc[i] ) ){
				if( nBinaryLen == 4 ){
					nDstUseLen += 4;
					nBinaryLen = 0;
				}else{
					nBinaryLen++;
				}
				i++;
			}else{
				if( nBinaryLen != 0 ){
					nDstUseLen += 4;
					nBinaryLen = 0;
				}
				nDstUseLen += 4;
				i++;
			}
		}
		if( nBinaryLen != 0 ){
			// 末尾のあまりは、そのバイト数のみ出力
			nDstUseLen += nBinaryLen;
		}
		return nDstUseLen;
	}
	int nDstUseLen = 0;
	int nDstUseCharLen;
	int nBinaryPos = 0;
	int nBinaryLen = 0;
	int i = 0;
	const unsigned short* pSrcShort = reinterpret_cast<const unsigned short*>(pSrc);
	unsigned char* pDstByte = reinterpret_cast<unsigned char*>(pDst);
	for(; i < nSrcLen; ){
		if( i + 1 < nSrcLen && IsUtf16SurrogHi( pSrc[i] ) && IsUtf16SurrogLow( pSrc[i+1] ) ){
			if( nBinaryLen != 0 ){
				if( !BinToUTF32(pSrcShort + nBinaryPos, nBinaryLen, pDst + nDstUseLen, nDstLen - nDstUseLen) ){
					return 0;
				}
				nBinaryLen = 0;
				nDstUseLen += 4;
			}
			wchar32_t c = DecodeUtf16Surrog( pSrcShort[i], pSrcShort[i+1] );
			nDstUseCharLen = 4;
			if( nDstUseLen + nDstUseCharLen <= nDstLen ){
				pDstByte[nDstUseLen+3] = 0;
				pDstByte[nDstUseLen+2] = static_cast<unsigned char>(c >> 16);
				pDstByte[nDstUseLen+1] = static_cast<unsigned char>(c >> 8);
				pDstByte[nDstUseLen]   = static_cast<unsigned char>(c);
			}else{
				return 0;
			}
			nDstUseLen += nDstUseCharLen;
			i += 2;
		}else if( IsBinaryOnSurrogate( pSrc[i] ) ){
			if( nBinaryLen == 4 ){
				if( !BinToUTF32(pSrcShort + nBinaryPos, nBinaryLen, pDst + nDstUseLen, nDstLen - nDstUseLen) ){
					return 0;
				}
				nBinaryLen = 0;
				nDstUseLen += 4;
			}else if( nBinaryLen == 0 ){
				nBinaryPos = i;
				nBinaryLen++;
			}else{
				nBinaryLen++;
			}
			i++;
		}else{
			if( nBinaryLen != 0 ){
				if( !BinToUTF32(pSrcShort + nBinaryPos, nBinaryLen, pDst + nDstUseLen, nDstLen - nDstUseLen) ){
					return 0;
				}
				nBinaryLen = 0;
				nDstUseLen += 4;
			}
			nDstUseCharLen = 4;
			if( nDstUseLen + nDstUseCharLen <= nDstLen ){
				pDstByte[nDstUseLen+3] = 0;
				pDstByte[nDstUseLen+2] = 0;
				pDstByte[nDstUseLen+1] = static_cast<unsigned char>(pSrc[i] >> 8);
				pDstByte[nDstUseLen]   = static_cast<unsigned char>(pSrc[i]);
			}
			nDstUseLen += nDstUseCharLen;
			i++;
		}
	}
	// ファイル末尾の端数は、そのままの長さで出力
	if( nBinaryLen != 0 ){
		if( nDstUseLen + nBinaryLen <= nDstLen ){
			for( int k = 0; k < nBinaryLen; k++ ){
				pDstByte[nDstUseLen + k] = (BYTE)CCodeBase::TextToBin(pSrcShort[nBinaryPos]);
			}
		}else{
			return 0;
		}
		nBinaryLen = 0;
		nDstUseLen += nBinaryLen;
	}
	return nDstUseLen;
}

int S_UnicodeToUTF32BE( const wchar_t* pSrc, int nSrcLen, char* pDst, int nDstLen )
{
	if( pDst == nullptr ){
		int nDstUseLen = 0;
		int nBinaryLen = 0;
		int i = 0;
		for(; i < nSrcLen; ){
			// 4Byteに満たないバイナリデータは4Byte単位で出力
			if( i + 1 < nSrcLen && IsUtf16SurrogHi( pSrc[i] ) && IsUtf16SurrogLow( pSrc[i+1] ) ){
				if( nBinaryLen != 0 ){
					nDstUseLen += 4;
					nBinaryLen = 0;
				}
				nDstUseLen += 4;
				i += 2;
			}else if( IsBinaryOnSurrogate( pSrc[i] ) ){
				if( nBinaryLen == 4 ){
					nDstUseLen += 4;
					nBinaryLen = 0;
				}else{
					nBinaryLen++;
				}
				i++;
			}else{
				if( nBinaryLen != 0 ){
					nDstUseLen += 4;
					nBinaryLen = 0;
				}
				nDstUseLen += 4;
				i++;
			}
		}
		if( nBinaryLen != 0 ){
			// 末尾のあまりは、そのバイト数のみ出力
			nDstUseLen += nBinaryLen;
		}
		return nDstUseLen;
	}
	int nDstUseLen = 0;
	int nDstUseCharLen;
	int nBinaryPos = 0;
	int nBinaryLen = 0;
	int i = 0;
	const unsigned short* pSrcShort = reinterpret_cast<const unsigned short*>(pSrc);
	unsigned char* pDstByte = reinterpret_cast<unsigned char*>(pDst);
	for(; i < nSrcLen; ){
		if( i + 1 < nSrcLen && IsUtf16SurrogHi( pSrc[i] ) && IsUtf16SurrogLow( pSrc[i+1] ) ){
			if( nBinaryLen != 0 ){
				if( !BinToUTF32(pSrcShort + nBinaryPos, nBinaryLen, pDst + nDstUseLen, nDstLen - nDstUseLen) ){
					return 0;
				}
				nBinaryLen = 0;
				nDstUseLen += 4;
			}
			wchar32_t c = DecodeUtf16Surrog( pSrcShort[i], pSrcShort[i+1] );
			nDstUseCharLen = 4;
			if( nDstUseLen + nDstUseCharLen <= nDstLen ){
				pDstByte[nDstUseLen] = 0;
				pDstByte[nDstUseLen+1] = static_cast<unsigned char>(c >> 16);
				pDstByte[nDstUseLen+2] = static_cast<unsigned char>(c >> 8);
				pDstByte[nDstUseLen+3] = static_cast<unsigned char>(c);
			}else{
				return 0;
			}
			nDstUseLen += nDstUseCharLen;
			i += 2;
		}else if( IsBinaryOnSurrogate( pSrc[i] ) ){
			if( nBinaryLen == 4 ){
				if( !BinToUTF32(pSrcShort + nBinaryPos, nBinaryLen, pDst + nDstUseLen, nDstLen - nDstUseLen) ){
					return 0;
				}
				nBinaryLen = 0;
				nDstUseLen += 4;
			}else if( nBinaryLen == 0 ){
				nBinaryPos = i;
				nBinaryLen++;
			}else{
				nBinaryLen++;
			}
			i++;
		}else{
			if( nBinaryLen != 0 ){
				if( !BinToUTF32(pSrcShort + nBinaryPos, nBinaryLen, pDst + nDstUseLen, nDstLen - nDstUseLen) ){
					return 0;
				}
				nBinaryLen = 0;
				nDstUseLen += 4;
			}
			nDstUseCharLen = 4;
			if( nDstUseLen + nDstUseCharLen <= nDstLen ){
				pDstByte[nDstUseLen] = 0;
				pDstByte[nDstUseLen+1] = 0;
				pDstByte[nDstUseLen+2] = static_cast<unsigned char>(pSrc[i] >> 8);
				pDstByte[nDstUseLen+3]   = static_cast<unsigned char>(pSrc[i]);
			}
			nDstUseLen += nDstUseCharLen;
			i++;
		}
	}
	// ファイル末尾の端数は、そのままの長さで出力
	if( nBinaryLen != 0 ){
		if( nDstUseLen + nBinaryLen <= nDstLen ){
			for( int k = 0; k < nBinaryLen; k++ ){
				pDstByte[nDstUseLen + k] = (BYTE)CCodeBase::TextToBin(pSrcShort[nBinaryPos]);
			}
		}else{
			return 0;
		}
		nBinaryLen = 0;
		nDstUseLen += nBinaryLen;
	}
	return nDstUseLen;
}

//! 変換関数（UTF-32 → UTF-16）の型。pDst が nullptr のときは必要な長さを返す。
using TUtf32ToUnicode = int(const char* pSrc, int nSrcLen, wchar_t* pDst, int nDstLen);

//! 変換関数（UTF-16 → UTF-32）の型。pDst が nullptr のときは必要な長さを返す。
using TUnicodeToUtf32 = int(const wchar_t* pSrc, int nSrcLen, char* pDst, int nDstLen);

//! UTF-32 → UNICODE 変換
EConvertResult Utf32ToUnicode(const CMemory& cSrc, CNativeW* pDst, TUtf32ToUnicode* pfnConvert)
{
	// ソース取得
	const int nSrcLen = cSrc.GetRawLength();
	const char* pSrc = reinterpret_cast<const char*>(cSrc.GetRawPtr());

	// 変換先バッファサイズとその確保
	const int nDstCch = pfnConvert(pSrc, nSrcLen, nullptr, 0);
	std::unique_ptr<wchar_t[]> pDstBuffer(new (std::nothrow) wchar_t[nDstCch]);
	if (!pDstBuffer) {
		return RESULT_FAILURE;
	}

	// 変換
	int nDstLen = 0;
	EConvertResult ret = RESULT_COMPLETE;
	if (0 < nSrcLen) {
		nDstLen = pfnConvert(pSrc, nSrcLen, pDstBuffer.get(), nDstCch);
		if (nDstLen == 0) {
			ret = RESULT_FAILURE;
		}
	}

	pDst->_GetMemory()->SetRawDataHoldBuffer(pDstBuffer.get(), nDstLen * sizeof(wchar_t));
	return ret;
}

//! UNICODE → UTF-32 変換
EConvertResult UnicodeToUtf32(const CNativeW& cSrc, CMemory* pDst, TUnicodeToUtf32* pfnConvert)
{
	const wchar_t* pSrc = cSrc.GetStringPtr();
	const int nSrcLen = cSrc.GetStringLength();
	if (0 == nSrcLen) {
		return RESULT_COMPLETE;
	}

	// 必要なバッファサイズを調べてメモリを確保
	const int nBuffSize = pfnConvert(pSrc, nSrcLen, nullptr, 0);
	if (0 == nBuffSize) {
		return RESULT_FAILURE;
	}
	std::unique_ptr<char[]> pDstBuffer(new (std::nothrow) char[nBuffSize]);
	if (!pDstBuffer) {
		return RESULT_FAILURE;
	}

	// 変換
	const int nDstLen = pfnConvert(pSrc, nSrcLen, pDstBuffer.get(), nBuffSize);
	if (nDstLen <= 0) {
		return RESULT_FAILURE;
	}

	pDst->SetRawDataHoldBuffer(pDstBuffer.get(), nDstLen);
	return RESULT_COMPLETE;
}

} // namespace

EConvertResult CUtf32Le::CodeToUnicode(const CMemory& cSrc, CNativeW* pDst)
{
	return Utf32ToUnicode(cSrc, pDst, S_UTF32LEToUnicode);
}

EConvertResult CUtf32Le::UnicodeToCode(const CNativeW& cSrc, CMemory* pDst)
{
	return UnicodeToUtf32(cSrc, pDst, S_UnicodeToUTF32LE);
}

EConvertResult CUtf32Be::CodeToUnicode(const CMemory& cSrc, CNativeW* pDst)
{
	return Utf32ToUnicode(cSrc, pDst, S_UTF32BEToUnicode);
}

EConvertResult CUtf32Be::UnicodeToCode(const CNativeW& cSrc, CMemory* pDst)
{
	return UnicodeToUtf32(cSrc, pDst, S_UnicodeToUTF32BE);
}
