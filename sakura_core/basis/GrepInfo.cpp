/*! @file */
/*
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/

#include "StdAfx.h"
#include "basis/GrepInfo.h"

#include "util/exec/QuoteArg.hpp"

#include <format>
#include <string_view>

/*!
 * コンストラクタ
 */
GrepInfo::GrepInfo() noexcept
{
	return;
}


/*!	正規化した GrepInfo を返す

	@return 出力・置換の挙動が矛盾しないよう補正した複製
	@note Grep置換では「一致しなかった行を出力」が成立しないため、行単位出力に落とす。
	@note 結果出力形式が「結果のみ」のときは見出しを出さないので、見出しと組で使う
	      「ベースフォルダー表示」「フォルダー毎に表示」を外す。検索キーが空のときのファイル名の一覧は、フルパスになる。
*/
GrepInfo GrepInfo::Normalized() const
{
	GrepInfo gi = *this;
	// Grep否定行はGrep置換では無効
	if( gi.bGrepReplace && gi.nGrepOutputLineType == 2 ){
		gi.nGrepOutputLineType = 1; // 行単位
	}
	// 結果のみでは、見出しも、見出しからの相対パスも出さない
	if( gi.nGrepOutputStyle == 3 ){
		gi.bGrepOutputBaseFolder = false;
		gi.bGrepSeparateFolder = false;
	}
	return gi;
}

namespace {

/*!
	コマンドラインの値を引用符で囲む。値の中の " は "" にする(CCommandLine::ParseCommandLine() が " に戻す)
*/
std::wstring QuoteForCommandLine( const CNativeW& cmValue )
{
	return cxx::QuoteArg(cmValue);
}

} // namespace

/*!	Grep を新しいウィンドウで実行するためのコマンドラインを作る

	@return -GREPMODE から始まるコマンドライン。
		CCommandLine::ParseCommandLine() で解析すると、この GrepInfo と同じ内容になる。
	@note 置換後の文字列(-GREPR)は Grep置換のときだけ付ける。
*/
std::wstring GrepInfo::MakeCommandLine() const
{
	std::wstring cmdLine = L"-GREPMODE -GKEY=" + QuoteForCommandLine( cmGrepKey );
	if( bGrepReplace ){
		cmdLine += L" -GREPR=" + QuoteForCommandLine( cmGrepRep );
	}
	cmdLine += L" -GFILE=" + QuoteForCommandLine( cmGrepFile );
	cmdLine += L" -GFOLDER=" + QuoteForCommandLine( cmGrepFolder );
	cmdLine += std::format( L" -GCODE={}", int( nGrepCharSet ) );
	if( const auto options = MakeCommandLineOptions(); !options.empty() ){
		cmdLine += L" -GOPT=" + options;
	}
	return cmdLine;
}

/*!	-GOPT に指定する文字列を作る

	@return CCommandLine::ParseCommandLine() が解釈する 1 文字のオプションを並べたもの
	@note 結果出力形式は 1〜3 のときだけ付ける(範囲外なら解析側の既定値 1 になる)
*/
std::wstring GrepInfo::MakeCommandLineOptions() const
{
	std::wstring options;
	if( bGrepSubFolder ){ options += L'S'; }						// サブフォルダーからも検索する
	if( sGrepSearchOption.bLoHiCase ){ options += L'L'; }			// 英大文字と英小文字を区別する
	if( sGrepSearchOption.bRegularExp ){ options += L'R'; }			// 正規表現
	if( nGrepOutputLineType == 1 ){ options += L'P'; }				// 行を出力する
	else if( nGrepOutputLineType == 2 ){ options += L'N'; }			// 否ヒット行を出力する
	if( sGrepSearchOption.bWordOnly ){ options += L'W'; }			// 単語単位で探す
	if( nGrepOutputStyle == 1 ){ options += L'1'; }					// 結果出力形式
	else if( nGrepOutputStyle == 2 ){ options += L'2'; }
	else if( nGrepOutputStyle == 3 ){ options += L'3'; }
	if( bGrepOutputFileOnly ){ options += L'F'; }					// ファイル毎最初のみ検索
	if( bGrepOutputBaseFolder ){ options += L'B'; }					// ベースフォルダー表示
	if( bGrepSeparateFolder ){ options += L'D'; }					// フォルダー毎に表示
	if( bGrepExceptFileRegexp ){ options += L'E'; }					// 除外ファイルを正規表現で指定する
	if( bGrepPaste ){ options += L'C'; }							// (置換)クリップボードから貼り付け
	if( bGrepBackup ){ options += L'O'; }							// (置換)バックアップ作成
	if( bGrepCurFolder ){ options += L'X'; }						// カレントディレクトリを移動しない
	if( bGrepStdout ){ options += L'U'; }							// 標準出力
	if( !bGrepHeader ){ options += L'H'; }							// ヘッダー・フッターを出力しない
	return options;
}

/*!
 * @brief Grepオプションの解析
 *
 * @param[in] gopt オプション文字列
 *
 * @note 矛盾するオプションが指定された場合「後勝ち」になる
 */
void GrepInfo::ParseGOpts(
	const std::wstring_view gopt
)
{
	using enum ECodeType;

	bGrepCurFolder = false;
	bGrepStdout = false;
	bGrepHeader = true;
	bGrepSubFolder = false;

	sGrepSearchOption = SSearchOption{};

	nGrepOutputStyle = 1;
	nGrepOutputLineType = 0;
	bGrepOutputFileOnly = false;
	bGrepOutputBaseFolder = false;
	bGrepSeparateFolder = false;

	bGrepPaste = false;
	bGrepBackup = false;
	bGrepExceptFileRegexp = false;

	for(const auto& flagCh : gopt) {
		switch (flagCh) {
		case 'X':
			bGrepCurFolder = true;
			break;

		case 'U':
			bGrepStdout = true;
			break;

		case 'H':
			bGrepHeader = false;
			break;

		case 'S':	// サブフォルダーからも検索する
			bGrepSubFolder = true;
			break;

		case 'L':	// 英大文字と英小文字を区別する
			sGrepSearchOption.bLoHiCase = true;
			break;

		case 'R':	// 正規表現
			sGrepSearchOption.bRegularExp = true;
			break;

		case 'W':	// 単語単位で探す
			sGrepSearchOption.bWordOnly = true;
			break;

		case 'K':	// 文字コード自動判別
			nGrepCharSet = CODE_AUTODETECT;
			break;

		case '1':	// Grep: 出力形式
			nGrepOutputStyle = 1;
			break;

		case '2':	// Grep: 出力形式
			nGrepOutputStyle = 2;
			break;

		case '3':	// Grep: 出力形式
			nGrepOutputStyle = 3;
			break;

		case 'P':	// 結果出力：[行を出力]/該当部分/否マッチ行
			nGrepOutputLineType = 1;
			break;

		case 'N':	// 結果出力：行を出力/該当部分/[否マッチ行]
			nGrepOutputLineType = 2;
			break;

		case 'F':
			bGrepOutputFileOnly = true;
			break;

		case 'B':
			bGrepOutputBaseFolder = true;
			break;

		case 'D':
			bGrepSeparateFolder = true;
			break;

		case 'C':
			bGrepPaste = true;
			break;

		case 'O':
			bGrepBackup = true;
			break;

		case 'E':	// 除外ファイルを正規表現で指定する
			bGrepExceptFileRegexp = true;
			break;

		default:
			break;
		}
	}
}
