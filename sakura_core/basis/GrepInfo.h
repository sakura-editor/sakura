/*! @file */
/*
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#ifndef SAKURA_GREPINFO_9A59ABAF_04F9_4D29_B216_0B0784DD2290_H_
#define SAKURA_GREPINFO_9A59ABAF_04F9_4D29_B216_0B0784DD2290_H_
#pragma once

#include "_main/global.h"	//SSearchOption
#include "charset/charcode.h"	//ECodeType
#include "mem/CNativeW.h"	//CNativeW

#include <string>

/*!
 * Grep 検索オプション
 *
 * @date 2002/01/18 aroka
 *
 * @note この構造体は CNativeW をメンバに含むため、
 *   memcmp による比較を行ってはならない。
 */
struct GrepInfo {
	CNativeW		cmGrepKey = {};					//!< 検索キー
	CNativeW		cmGrepRep = {};					//!< 置換キー
	CNativeW		cmGrepFile = {};				//!< 検索対象ファイル
	CNativeW		cmGrepFolder = {};				//!< 検索対象フォルダー
	SSearchOption	sGrepSearchOption = {};			//!< 検索オプション
	bool			bGrepCurFolder = false;			//!< カレントディレクトリを維持
	bool			bGrepStdout = false;			//!< 標準出力モード
	bool			bGrepHeader = true;				//!< ヘッダー情報表示
	bool			bGrepSubFolder = false;			//!< サブフォルダーを検索する
	ECodeType		nGrepCharSet = CODE_SJIS;		//!< 文字コードセット
	int				nGrepOutputStyle = 1;			//!< 結果出力形式
	int				nGrepOutputLineType = 0;		//!< 結果出力：行を出力/該当部分/否マッチ行
	bool			bGrepOutputFileOnly = false;	//!< ファイル毎最初のみ検索
	bool			bGrepOutputBaseFolder = false;	//!< ベースフォルダー表示
	bool			bGrepSeparateFolder = false;	//!< フォルダー毎に表示
	bool			bGrepReplace = false;			//!< Grep置換
	bool			bGrepPaste = false;				//!< クリップボードから貼り付け
	bool			bGrepBackup = false;			//!< 置換でバックアップを保存
	bool			bGrepExceptFileRegexp = false;	//!< 除外ファイルを正規表現で指定する

	// コンストラクタ
	GrepInfo() noexcept;

	//! 出力・置換の挙動が矛盾しないよう補正した複製を返す
	GrepInfo Normalized() const;

	//! Grep を新しいウィンドウで実行するためのコマンドラインを作る(CCommandLine::ParseCommandLine() の逆)
	std::wstring MakeCommandLine() const;

	//! -GOPT に指定する文字列を作る
	std::wstring MakeCommandLineOptions() const;

	void ParseGOpts(
		const std::wstring_view gopt
	);
};

#endif /* SAKURA_GREPINFO_9A59ABAF_04F9_4D29_B216_0B0784DD2290_H_ */
