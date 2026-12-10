/*! @file */
/*
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#ifndef SAKURA_CUTF32_5E1B7C42_8D3A_4F60_A7C9_2B6E91D04F83_H_
#define SAKURA_CUTF32_5E1B7C42_8D3A_4F60_A7C9_2B6E91D04F83_H_
#pragma once

#include "CUnicode.h"

/*!
	UTF-32 の文字コード変換。UTF-32LE・UTF-32BE で共通の処理。

	Windows のコードページ変換は UTF-32 に対応していないので、独自に変換する。
	バイト順は派生クラスが決める。
*/
class CUtf32 : public CUnicode{
public:
	using CCodeBase::UnicodeToCode;	//!< CStringRef を受ける版を隠さない

	//CCodeBaseインターフェース
	EConvertResult CodeToUnicode(const CMemory& cSrc, CNativeW* pDst) override;	//!< 特定コード → UNICODE    変換
	EConvertResult UnicodeToCode(const CNativeW& cSrc, CMemory* pDst) override;	//!< UNICODE    → 特定コード 変換

protected:
	explicit CUtf32(bool bBigEndian) noexcept : m_bBigEndian(bBigEndian) {}

private:
	bool m_bBigEndian;	//!< ビッグエンディアンなら true
};

/*!
	UTF-32LE（コードページ 12000）の文字コード変換。
*/
class CUtf32Le : public CUtf32{
public:
	CUtf32Le() noexcept : CUtf32(false) {}
};

/*!
	UTF-32BE（コードページ 12001）の文字コード変換。
*/
class CUtf32Be : public CUtf32{
public:
	CUtf32Be() noexcept : CUtf32(true) {}
};
#endif /* SAKURA_CUTF32_5E1B7C42_8D3A_4F60_A7C9_2B6E91D04F83_H_ */
