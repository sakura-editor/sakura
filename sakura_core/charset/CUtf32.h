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
	UTF-32LE（コードページ 12000）の文字コード変換。

	Windows のコードページ変換は UTF-32 に対応していないので、独自に変換する。
*/
class CUtf32Le : public CUnicode{
public:
	//CCodeBaseインターフェース
	EConvertResult CodeToUnicode(const CMemory& cSrc, CNativeW* pDst) override;	//!< 特定コード → UNICODE    変換
	EConvertResult UnicodeToCode(const CNativeW& cSrc, CMemory* pDst) override;	//!< UNICODE    → 特定コード 変換
};

/*!
	UTF-32BE（コードページ 12001）の文字コード変換。

	Windows のコードページ変換は UTF-32 に対応していないので、独自に変換する。
*/
class CUtf32Be : public CUnicode{
public:
	//CCodeBaseインターフェース
	EConvertResult CodeToUnicode(const CMemory& cSrc, CNativeW* pDst) override;	//!< 特定コード → UNICODE    変換
	EConvertResult UnicodeToCode(const CNativeW& cSrc, CMemory* pDst) override;	//!< UNICODE    → 特定コード 変換
};
#endif /* SAKURA_CUTF32_5E1B7C42_8D3A_4F60_A7C9_2B6E91D04F83_H_ */
