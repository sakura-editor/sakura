/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
 */

#include "StdAfx.h"
#include "util/exec/QuoteArg.hpp"

namespace cxx {

/*!
 * @brief コマンドライン引数を引用符で囲む（内部向け）
 *
 * 引用符ルール
 * ・空白を含む引数は引用符で囲む。
 * ・引用符を含む引数は、引用符を二重化して引用符で囲む。
 * ・引用符の直前にある \ は、2倍にして偶数個にする。引数の末尾にある \ も同じ（閉じ引用符の直前になる）。
 *
 * @param arg [in] コマンドライン引数
 * @return 引用符で囲まれたコマンドライン引数
 */
std::wstring QuoteArg(const std::wstring_view arg)
{
	std::wstring buffer{};
	buffer.reserve(arg.length() * 2);

	size_t backSlashCount = 0;

	for (const auto& ch : arg)
	{
		// エスケープを検出したらカウントアップする
		if (L'\\' == ch)
		{
			++backSlashCount;
		}
		// 引用符を検出したら、直前の \ を2倍にして、" を二重化する
		else if (L'"' == ch)
		{
			buffer.append(backSlashCount, L'\\');
			buffer += L'"';

			backSlashCount = 0;
		}
		else
		{
			backSlashCount = 0;
		}

		buffer += ch;
	}

	// 引数の末尾が \ で終わる場合
	if (const size_t c = backSlashCount;
		0 < c &&
		L'\\' == buffer.back())
	{
		buffer.append(c, L'\\');
	}

	return std::format(LR"("{:s}")", buffer);
}

/*!
 * @brief コマンドライン引数を必要があれば引用符で囲む
 *
 * @param arg [in] コマンドライン引数
 * @return 引用符で囲まれたコマンドライン引数
 */
std::wstring QuoteArgIfNeeded(const std::wstring_view arg)
{
	std::wstring quoted{};

	const auto endsWithQuote = arg.ends_with(LR"(")");
	const auto containsQuotes = std::wstring_view::npos != arg.find_first_of(LR"(")");
	if (const auto needsEscape = std::wstring_view::npos != arg.find_first_of(L"\t ");
		!endsWithQuote &&
		(containsQuotes || needsEscape))
	{
		quoted = QuoteArg(arg);
	}
	else
	{
		quoted = arg;
	}

	return quoted;
}

} // namespace cxx
