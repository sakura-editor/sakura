/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
 */

#include "StdAfx.h"
#include "util/exec/ParseArg.hpp"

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
	bool unquoted
)
{
	auto work{ arg };

	// 引用符を外してなければ除去を試みる
	if (!unquoted &&
		2 <= work.length() &&
		work.front() == work.back() &&
		L'"' == work.front())
	{
		work.remove_prefix(1);
		work.remove_suffix(1);
	}

	const auto replaceTrailingBackSlashes = [] (std::wstring& buffer) {
		if (buffer.empty()) return;
		if (L'\\' != buffer.back()) return;

		// 末尾に続く \ を除いた長さ。npos + 1 の桁あふれを避ける
		const auto p0 = buffer.find_last_not_of(L'\\');
		const auto length = std::wstring::npos == p0 ? 0 : p0 + 1;
		const auto p1 = buffer.length() - length;

		buffer.resize(length);

		buffer.append(size_t(p1 / 2), L'\\');
	};

	std::wstring buffer;

	while (!work.empty()) {
		if (const auto p0 = work.find_first_of(LR"("\)");
			std::wstring_view::npos != p0 &&
			0 < p0)
		{
			buffer += work.substr(0, p0);
			work.remove_prefix(p0);
		}

		if (work.starts_with(LR"("")"))
		{
			buffer += L'\"';
			work.remove_prefix(2);
			continue;
		}

		// \ でない最初の文字を探す
		const auto p1 = work.find_first_not_of(L'\\');
		if (std::wstring_view::npos == p1 ||
			!p1)
		{
			buffer.append(work);
			break;
		}

		if (L'\"' != work[p1])
		{
			buffer.append(work.substr(0, p1));
			work.remove_prefix(p1);
			continue;
		}

		buffer.append(work.substr(0, p1));
		replaceTrailingBackSlashes(buffer);
		buffer += L'\"';

		// \ が偶数個のときは、続く "" が1つの引用符を表す
		const auto isDoubled = !(p1 % 2) && work.substr(p1).starts_with(LR"("")");
		work.remove_prefix(p1 + (isDoubled ? 2 : 1));
	}

	replaceTrailingBackSlashes(buffer);

	return buffer;
}

} // namespace cxx
