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
#include <cstddef>
#include <cstdint>
#include <new>
#include <span>
#include <string>
#include <vector>

// UTF-32 ⇔ UTF-16 の変換。
// 変換できないデータは U+DC00〜U+DCFF（バイナリ1バイト）として扱う。
namespace {

//! 4 バイトを UTF-32 の値として読む
uint32_t ReadUtf32(const std::byte* pSrc, bool bBigEndian)
{
	uint32_t c = 0;
	for (int k = 0; k < 4; ++k) {
		const int nShift = bBigEndian ? (3 - k) * 8 : k * 8;
		c |= std::to_integer<uint32_t>(pSrc[k]) << nShift;
	}
	return c;
}

//! UTF-32 の値を 4 バイトで書く
void WriteUtf32(std::byte* pDst, uint32_t c, bool bBigEndian)
{
	for (int k = 0; k < 4; ++k) {
		const int nShift = bBigEndian ? (3 - k) * 8 : k * 8;
		pDst[k] = static_cast<std::byte>(c >> nShift);
	}
}

/*!
	UTF-32 の 1 文字を UTF-16 にしたときの長さ。

	サロゲートの断片と U+10FFFF より大きい値は変換できないので、4 バイトをバイナリにする（長さは 4）。
*/
int GetUtf16Length(uint32_t c)
{
	if (c <= 0xFFFF) {
		const auto wc = static_cast<wchar_t>(c);
		return IsUtf16SurrogHi(wc) || IsUtf16SurrogLow(wc) ? 4 : 1;
	}
	return c <= 0x10FFFF ? 2 : 4;
}

//! バイナリを U+DC00〜U+DCFF にする（CCodeBase::BinToText と同じ対応付け）
void BinToUtf16(std::span<const std::byte> bin, wchar_t* pDst)
{
	for (size_t k = 0; k < bin.size(); ++k) {
		pDst[k] = static_cast<wchar_t>(0xDC00 + std::to_integer<int>(bin[k]));
	}
}

/*!
	UTF-32 → UTF-16 の変換。

	@param pDst nullptr のときは、必要な長さ（wchar_t の数）を返す
	@retval 0 pDst の長さが足りない
*/
int Utf32ToUtf16(const std::byte* pSrc, int nSrcLen, wchar_t* pDst, int nDstLen, bool bBigEndian)
{
	int nDstUseLen = 0;
	for (int i = 0; i < nSrcLen; i += 4) {
		const std::byte* p = pSrc + i;
		// 末尾の 4 バイトに満たない部分は、バイナリにする
		const bool bTail = nSrcLen - i < 4;
		const uint32_t c = bTail ? 0 : ReadUtf32(p, bBigEndian);
		const int nLen = bTail ? nSrcLen - i : GetUtf16Length(c);
		if (pDst == nullptr) {
			nDstUseLen += nLen;
			continue;
		}
		if (nDstLen - nDstUseLen < nLen) {
			return 0;
		}
		wchar_t* q = pDst + nDstUseLen;
		if (bTail || nLen == 4) {
			BinToUtf16(std::span{ p, static_cast<size_t>(nLen) }, q);
		} else if (nLen == 2) {
			const uint32_t x = c - 0x10000;
			q[0] = static_cast<wchar_t>(0xD800 | (x >> 10));
			q[1] = static_cast<wchar_t>(0xDC00 | (x & 0x3FF));
		} else {
			q[0] = static_cast<wchar_t>(c);
		}
		nDstUseLen += nLen;
	}
	return nDstUseLen;
}

/*!
	ためたバイナリ（U+DC00〜U+DCFF）を 4 バイトにして書く。4 つに満たないときは 0 で埋める。

	@param pDst nullptr のときは、長さだけを数える
	@retval false pDst の長さが足りない
*/
bool PutBinary(std::span<const wchar_t> binary, std::byte* pDst, int nDstLen, int& nDstUseLen)
{
	if (pDst != nullptr) {
		if (nDstLen - nDstUseLen < 4) {
			return false;
		}
		for (size_t k = 0; k < 4; ++k) {
			pDst[nDstUseLen + k] = k < binary.size() ? static_cast<std::byte>(CCodeBase::TextToBin(binary[k])) : std::byte{ 0 };
		}
	}
	nDstUseLen += 4;
	return true;
}

/*!
	1 文字を UTF-32 の 4 バイトにして書く。

	@param pDst nullptr のときは、長さだけを数える
	@retval false pDst の長さが足りない
*/
bool PutChar(uint32_t c, std::byte* pDst, int nDstLen, int& nDstUseLen, bool bBigEndian)
{
	if (pDst != nullptr) {
		if (nDstLen - nDstUseLen < 4) {
			return false;
		}
		WriteUtf32(pDst + nDstUseLen, c, bBigEndian);
	}
	nDstUseLen += 4;
	return true;
}

/*!
	末尾に残った、4 つに満たないバイナリを書く。

	変換前の処理と同じにしている。書くのは最初のバイナリの繰り返しで、
	書いたバイトを長さに入れていないので、出力には残らない（数えるときだけ長さに入る）。

	@param pDst nullptr のときは、長さだけを数える
	@return 書いた後の長さ。pDst の長さが足りないときは 0
*/
int PutTailBinary(const wchar_t* pBinary, int nBinaryLen, std::byte* pDst, int nDstLen, int nDstUseLen)
{
	if (pDst == nullptr) {
		return nDstUseLen + nBinaryLen;
	}
	if (nDstLen - nDstUseLen < nBinaryLen) {
		return 0;
	}
	for (int k = 0; k < nBinaryLen; ++k) {
		pDst[nDstUseLen + k] = static_cast<std::byte>(CCodeBase::TextToBin(pBinary[0]));
	}
	return nDstUseLen;
}

/*!
	UTF-16 → UTF-32 の変換。

	バイナリ（U+DC00〜U+DCFF）は 4 つずつ 4 バイトにまとめる。
	5 つ目のバイナリは、ためた 4 つを書いたうえで捨てる（変換前の処理と同じ）。

	@param pDst nullptr のときは、必要な長さ（バイト数）を返す
	@retval 0 pDst の長さが足りない
*/
int Utf16ToUtf32(const wchar_t* pSrc, int nSrcLen, std::byte* pDst, int nDstLen, bool bBigEndian)
{
	int nDstUseLen = 0;
	int nBinaryLen = 0;	// ためているバイナリの数。ためたバイナリは pSrc[i - nBinaryLen] から並ぶ
	for (int i = 0; i < nSrcLen; ) {
		if (IsBinaryOnSurrogate(pSrc[i])) {
			if (nBinaryLen < 4) {
				++nBinaryLen;
			} else if (PutBinary(std::span{ pSrc + i - nBinaryLen, static_cast<size_t>(nBinaryLen) }, pDst, nDstLen, nDstUseLen)) {
				nBinaryLen = 0;
			} else {
				return 0;
			}
			++i;
			continue;
		}
		if (nBinaryLen != 0 && !PutBinary(std::span{ pSrc + i - nBinaryLen, static_cast<size_t>(nBinaryLen) }, pDst, nDstLen, nDstUseLen)) {
			return 0;
		}
		nBinaryLen = 0;
		const bool bPair = i + 1 < nSrcLen && IsUtf16SurrogHi(pSrc[i]) && IsUtf16SurrogLow(pSrc[i + 1]);
		if (const uint32_t c = bPair ? static_cast<uint32_t>(DecodeUtf16Surrog(pSrc[i], pSrc[i + 1])) : static_cast<uint16_t>(pSrc[i]);
			!PutChar(c, pDst, nDstLen, nDstUseLen, bBigEndian)) {
			return 0;
		}
		i += bPair ? 2 : 1;
	}
	return PutTailBinary(pSrc + nSrcLen - nBinaryLen, nBinaryLen, pDst, nDstLen, nDstUseLen);
}

} // namespace

EConvertResult CUtf32::CodeToUnicode(const CMemory& cSrc, CNativeW* pDst)
{
	// ソース取得
	const int nSrcLen = cSrc.GetRawLength();
	const std::byte* pSrc = cSrc.GetRawPtr();

	// 変換先バッファサイズとその確保
	const int nDstCch = Utf32ToUtf16(pSrc, nSrcLen, nullptr, 0, m_bBigEndian);
	std::wstring dstBuffer;
	try {
		dstBuffer.resize(static_cast<size_t>(nDstCch));
	} catch (const std::bad_alloc&) {
		return RESULT_FAILURE;
	}

	// 変換
	int nDstLen = 0;
	EConvertResult ret = RESULT_COMPLETE;
	if (0 < nSrcLen) {
		nDstLen = Utf32ToUtf16(pSrc, nSrcLen, dstBuffer.data(), nDstCch, m_bBigEndian);
		if (nDstLen == 0) {
			ret = RESULT_FAILURE;
		}
	}

	pDst->_GetMemory()->SetRawDataHoldBuffer(dstBuffer.data(), nDstLen * sizeof(wchar_t));
	return ret;
}

EConvertResult CUtf32::UnicodeToCode(const CNativeW& cSrc, CMemory* pDst)
{
	const wchar_t* pSrc = cSrc.GetStringPtr();
	const int nSrcLen = cSrc.GetStringLength();
	if (0 == nSrcLen) {
		return RESULT_COMPLETE;
	}

	// 必要なバッファサイズを調べてメモリを確保
	const int nBuffSize = Utf16ToUtf32(pSrc, nSrcLen, nullptr, 0, m_bBigEndian);
	std::vector<std::byte> dstBuffer;
	try {
		dstBuffer.resize(static_cast<size_t>(nBuffSize));
	} catch (const std::bad_alloc&) {
		return RESULT_FAILURE;
	}

	// 変換
	const int nDstLen = Utf16ToUtf32(pSrc, nSrcLen, dstBuffer.data(), nBuffSize, m_bBigEndian);
	if (nDstLen <= 0) {
		return RESULT_FAILURE;
	}

	pDst->SetRawDataHoldBuffer(dstBuffer.data(), nDstLen);
	return RESULT_COMPLETE;
}
