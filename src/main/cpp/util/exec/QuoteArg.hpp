/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
 */

#include "basis/primitive.h"

#include <string>
#include <string_view>

namespace cxx {

/*!
 * @brief コマンドライン引数を引用符で囲む
 *
 * 引用符ルール
 * ・空白を含む引数は引用符で囲む。
 * ・引用符を含む引数は、引用符を二重化して引用符で囲む。
 * ・引用符の直前に \ がある場合、\ の数を調整する。
 * 　・引数の途中に現われる場合、直前の \ は奇数個でなければならない。
 * 　・引数の末尾に現われる場合、直前の \ は偶数個でなければならない。
 *
 * @param arg [in] コマンドライン引数
 * @return 引用符で囲まれたコマンドライン引数
 */
std::wstring QuoteArg(
	std::wstring_view arg
);

/*!
 * @brief コマンドライン引数を引用符で囲む
 *
 * 引用符ルール
 * ・空白を含む引数は引用符で囲む。
 * ・引用符を含む引数は、引用符を二重化して引用符で囲む。
 * ・引用符の直前に \ がある場合、\ の数を調整する。
 * 　・引数の途中に現われる場合、直前の \ は奇数個でなければならない。
 * 　・引数の末尾に現われる場合、直前の \ は偶数個でなければならない。
 *
 * @param arg [in] コマンドライン引数
 * @return 引用符で囲まれたコマンドライン引数
 */
template <basis::NullTerminatedStringConstructible<WCHAR> A>
	requires (!std::is_same_v<A, std::wstring_view>)
std::wstring QuoteArg(
	const A& arg
)
{
	// 入力元をNUL終端文字列とみなす
	const auto _Arg = cxx::NullTerminatedString<WCHAR>{ arg };

	// 文字列バージョンを呼び出す
	return QuoteArg(_Arg.str());
}

/*!
 * @brief コマンドライン引数を必要があれば引用符で囲む
 *
 * @param arg [in] コマンドライン引数
 * @return 引用符で囲まれたコマンドライン引数
 */
std::wstring QuoteArgIfNeeded(
	std::wstring_view arg
);

} // namespace cxx
