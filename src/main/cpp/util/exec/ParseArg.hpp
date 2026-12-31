/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
 */

#include <string>
#include <string_view>

namespace cxx {

/*!
 * @brief コマンドライン引数の引用符を外す
 *
 * @param[in] arg コマンドライン引数
 * @param[in] unquoted 引用符を除去したかどうか
 * @return 引用符を外したコマンドライン引数の内部表現
 */
std::wstring ParseArg(
	const std::wstring_view arg,
	bool unquoted = false
);

} // namespace cxx
