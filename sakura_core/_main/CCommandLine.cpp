/*!	@file
	@brief コマンドラインパーサ

	@author aroka
	@date	2002/01/08 作成
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2000-2001, genta
	Copyright (C) 2002, aroka CControlTrayより分離
	Copyright (C) 2002, genta, Moca
	Copyright (C) 2005, D.S.Koba, genta, susu
	Copyright (C) 2006, ryoji
	Copyright (C) 2007, ryoji
	Copyright (C) 2018-2026, Sakura Editor Organization

	This source code is designed for sakura editor.
	Please contact the copyright holder to use this code for other purpose.
*/

#include "StdAfx.h"
#include "_main/CCommandLine.h"

#include "basis/primitive.h"

#include "mem/CMemory.h"
#include <tchar.h>
#include <string.h>
#include "debug/CRunningTimer.h"
#include "dlg/CDlgProfileMgr.h"
#include "charset/charcode.h"  // 2006.06.28 rastiv
#include "io/CTextStream.h"
#include "util/exec/ParseArg.hpp"
#include "util/shell.h"
#include "util/file.h"
#include "env/CSakuraEnvironment.h"
#include "CSelectLang.h"
#include "util/string_ex.h"

bool isNumericString(
	std::wstring_view work
);

bool isQuotedString(
	std::wstring_view work
);

void ltrim(
	std::wstring_view& work
);

std::wstring ParseStrOption(
	const std::wstring_view arg,
	std::optional<size_t> optMaxChars,
	bool unquoted
);

/* コマンドラインオプション用定数 */
enum class _CommandLineOptions : uint16_t {
	OPT_R			= 1002,		//!< ビューモード
	OPT_NOWIN		= 1003,		//!< タスクトレイのみ起動
	OPT_GREPMODE	= 1100,		//!< Grep実行モードで起動
	OPT_GREPDLG		= 1101,		//!< サクラエディタが起動すると同時にGrepダイアログを表示
	OPT_DEBUGMODE	= 1999,		//!< アウトプット用のウィンドウとして起動
	OPT_NOMOREOPT	= 1998,		//!< これ以降引数無効
	OPT_AT			= 11,		//!< レスポンスファイルを指定
	OPT_X			= 1,		//!< ファイルを開いたときのカーソルの桁位置を指定
	OPT_Y			= 2,		//!< ファイルを開いたときのカーソルの行位置を指定
	OPT_VX			= 3,		//!< スクロール：ウィンドウ左端の桁位置
	OPT_VY			= 4,		//!< スクロール：ウィンドウ上端の行位置
	OPT_TYPE		= 5,		//!< タイプ別設定
	OPT_CODE		= 6,		//!< 文字コード種別
	OPT_SX			= 7,		//!< ウィンドウの幅
	OPT_SY			= 8,		//!< ウィンドウの高さ
	OPT_WX			= 9,		//!< ウィンドウ左上のX座標
	OPT_WY			= 10,		//!< ウィンドウ左上のY座標
	OPT_GKEY		= 101,		//!< Grepの検索文字列
	OPT_GFILE		= 102,		//!< Grepの検索対象のファイル
	OPT_GFOLDER		= 103,		//!< Grepの検索対象のフォルダー
	OPT_GOPT		= 104,		//!< Grepの条件
	OPT_GCODE		= 105,		//!< Grepでの文字コードを指定
	OPT_M			= 106,		//!< 起動時に実行するマクロのファイル名を指定
	OPT_MTYPE		= 107,		//!< マクロの種類を拡張子名で指定
	OPT_GREPR		= 108,		//!< Grepの置換文字列
	OPT_GROUP		= 500,		//!< タブモードのグループを指定して開く
	OPT_PROF		= 501,		//!< プロファイルを選択
	OPT_PROFMGR		= 502,		//!< プロファイルマネージャを起動時に表示
};

std::wstring LoadArgsFromFile(
	std::wstring_view path
)
{
	std::wstring args;

	CTextInputStream input(path.data());
	if (!input) return {};

	std::wstring line;

	while (input) {
		input.ReadLineW(line);
		args += line;
		args += L' ';
	}

	if (!args.empty()) {
		args.pop_back();
	}

	return args;
}

template <basis::WritableBuffer<WCHAR> A>
bool ParseFileName(
	A& buffer,
	std::wstring_view arg
)
{
	if (arg.empty()) return false;

	std::wstring work = ParseStrOption(arg, std::nullopt, true);

	// Nov. 11, 2005 susu
	// 不正なファイル名のままだとファイル保存時ダイアログが出なくなるので
	// 簡単なファイルチェックを行うように修正
	if (const std::wstring_view prefix{ L"file:///" };
		work.starts_with(prefix))
	{
		work = work.substr(prefix.length());
	}

	if (std::size(buffer) <= work.length())
	{
		return false;
	}

	wcscpy_s(buffer, work);

	return true;
}

int ParseIntOption(
	const std::wstring_view arg
)
{
	if (!isNumericString(arg)) return 0;

	const std::wstring numeric{ arg };
	return std::stoi(numeric);
}

std::wstring ParseStrOption(
	const std::wstring_view arg,
	std::optional<size_t> optMaxChars,
	bool unquoted
)
{
	auto buffer = cxx::ParseArg(arg, unquoted);

	if (optMaxChars.has_value() &&
		optMaxChars.value() <= buffer.length())
	{
		return std::wstring{};
	}

	return buffer;
}

/*!
 * @brief コマンドライン文字列を引数リストに分割する
 *
 * 分割ルール
 * ・区切り文字は \x20（半角スペース）または \x09（水平タブ）。
 * ・引用符は \x22（半角ダブルクォート）のみ。シングルクォートには対応しない。
 * ・引用符に囲まれた範囲では区切り文字を無視する。
 * ・引用符に囲まれた範囲で引用符を使う場合は、2つ続けて書く。\ によるエスケープには対応しない。
 * ・閉じ引用符の直後は「空白」か「コマンドライン末尾」でなければならない。
 */
std::vector<std::wstring_view> SplitLegacyCommandLine(std::wstring_view s)
{
	std::vector<std::wstring_view> args;

	while (!s.empty()) {
		// 先頭の空白を読み飛ばす
		ltrim(s);

		// 空白を読み飛ばして空になったら終了
		if (s.empty()) continue;

		// 次の区切り文字を探す
		const auto p1 = s.find_first_of(L"\t \"");

		// 次の区切り文字が見付からない場合
		if (std::wstring_view::npos == p1)
		{
			args.emplace_back( s );	// 残り全部を1つの引数とみなす
			break;
		}

		// 見付かったものが区切り文字である場合
		if (const auto s1 = s.substr(p1);
			0 == s1.find_first_of(L"\t "))
		{
			args.emplace_back(s.substr(0, p1));
			s.remove_prefix(p1 + 1);
			continue;
		}

		// 開き引用符の直後から始まる部分文字列
		const auto s2 = s.substr(p1 + 1);

		size_t backSlashCount = 0;
		size_t doubleQuoteCount = 0;

		// 閉じ引用符を検出する
		auto found = std::ranges::adjacent_find(
			s2,
			[&backSlashCount, &doubleQuoteCount] (wchar_t prev, wchar_t next) {
			// 引用符に続けて空白、を検出した場合
			if (L'\"' == prev &&
				(L' ' == next || L'\t' == next))
			{
				return
					!(doubleQuoteCount % 2) &&
					!(backSlashCount % 2);
			}

			if (L'\"' == prev) { backSlashCount = 0; ++doubleQuoteCount; return false; }
			if (L'\\' == prev) { doubleQuoteCount = 0; ++backSlashCount; return false; }

			backSlashCount = 0;
			doubleQuoteCount = 0;

			return false;
		});

		// 閉じ引用符を検出できなかった場合、残り全部を1つの引数とみなす
		if (found == s2.end()) {
			args.emplace_back(s);
			s = std::wstring_view{};
			continue;
		}

		// 閉じ引用符までを切り取って引数にする
		const auto p2 = p1 + 1 + std::distance(s2.begin(), found) + 1;
		const auto s3 = s.substr(0, p2);
		args.emplace_back(s3);
		s.remove_prefix(p2 + 1);
	}

	return args;
}

/*!
	コマンドラインのチェックを行って、オプション番号と
	引数がある場合はその先頭アドレスを返す。
	CCommandLine::ParseCommandLine()で使われる。

	@return オプションの番号。どれにも該当しないときは0を返す。

	@author genta
	@date Apr. 6, 2001
	@date 2006.10.25 ryoji オプション文字列の大文字小文字を区別しない
*/
int CCommandLine::CheckOptionArg(
	std::wstring_view str,		//!< [in] 検証する文字列（先頭の-は含まない）
	bool unquoted,
	std::wstring_view& arg		//!< [out] 引数がある場合はその先頭へのポインタ
)
{
	using enum _CommandLineOptions;

	// コマンドラインオプション解析用構造体
	struct _OptDef {
		std::wstring_view	opt;			//!< オプション文字列
		_CommandLineOptions	value;			//!< 変換後の値

		VARTYPE				vt = VT_EMPTY;
	};

	// コマンドラインオプション解析用配列
	constexpr std::array defs = {
		_OptDef{ L"@",			OPT_AT,			VT_BSTR },
		_OptDef{ L"CODE",		OPT_CODE,		VT_I4},
		_OptDef{ L"GCODE",		OPT_GCODE,		VT_I4},
		_OptDef{ L"GFILE",		OPT_GFILE,		VT_BSTR},
		_OptDef{ L"GFOLDER",	OPT_GFOLDER,	VT_BSTR},
		_OptDef{ L"GKEY",		OPT_GKEY,		VT_BSTR},
		_OptDef{ L"GOPT",		OPT_GOPT,		VT_BSTR},
		_OptDef{ L"GREPR",		OPT_GREPR,		VT_BSTR},
		_OptDef{ L"GROUP",		OPT_GROUP,		VT_I4},
		_OptDef{ L"M",			OPT_M,			VT_BSTR},
		_OptDef{ L"MTYPE",		OPT_MTYPE,		VT_BSTR},
		_OptDef{ L"PROF",		OPT_PROF,		VT_BSTR},
		_OptDef{ L"SX",			OPT_SX,			VT_I4},
		_OptDef{ L"SY",			OPT_SY,			VT_I4},
		_OptDef{ L"TYPE",		OPT_TYPE,		VT_BSTR},
		_OptDef{ L"VX",			OPT_VX,			VT_I4},
		_OptDef{ L"VY",			OPT_VY,			VT_I4},
		_OptDef{ L"WX",			OPT_WX,			VT_I4},
		_OptDef{ L"WY",			OPT_WY,			VT_I4},
		_OptDef{ L"X",			OPT_X,			VT_I4},
		_OptDef{ L"Y",			OPT_Y,			VT_I4},

		_OptDef{ L"DEBUGMODE",	OPT_DEBUGMODE },
		_OptDef{ L"GREPDLG",	OPT_GREPDLG },
		_OptDef{ L"GREPMODE",	OPT_GREPMODE },
		_OptDef{ L"NOWIN",		OPT_NOWIN },
		_OptDef{ L"PROFMGR",	OPT_PROFMGR },
		_OptDef{ L"R",			OPT_R },

		_OptDef{ L"-",			OPT_NOMOREOPT },
	};

	const auto found = std::ranges::find_if(
		defs,
		[str, unquoted, &arg] (const auto& def)
	{
		// 値なしオプションは先頭一致してたら有効
		if (def.vt == VT_EMPTY) return str.starts_with(def.opt);

		// 値ありオプションで、値がないっぽいものは無効
		const auto pos = def.opt.length();
		if (str.length() < pos + 1 ||
			L'=' != str[pos] && L':' != str[pos] ||
			!str.starts_with(def.opt)) return false;

		// 値部分を切り出す作業変数
		auto work = str.substr(pos + 1);

		// 引数全体の引用符を外していない場合
		if (!unquoted &&
			2 <= work.length() &&
			work.front() == work.back() &&
			(L'"' == work.front() || L'\'' == work.front()))
		{
			work.remove_prefix( 1 );
			work.remove_suffix( 1 );
		}

		// 数値オプションは値を伴わなければ無効
		if (def.vt == VT_I4 && work.empty()) return false;

		// 数値または文字列オプションの値部分を呼び元に返す
		arg = work;

		return true;
	});

	if (found == defs.end())
	{
		return 0;	//	該当無し
	}

	return static_cast<int>(found->value);
}

/*!
 * コンストラクタ
 *
 * @date 2005/08/24 D.S.Koba ParseCommandLine()変更によりメンバ変数に初期値代入
 * @date 2007/06/26 ryoji m_nGroupの初期値に -1 を指定
 */
CCommandLine::CCommandLine() noexcept
	: m_bGrepMode(false)
	, m_bGrepDlg(false)
	, m_bDebugMode(false)
	, m_bNoWindow(false)
	, m_bProfileMgr(false)
	, m_bSetProfile(false)
	, m_fi()
	, m_gi()
	, m_bViewMode(false)
	, m_nGroup(-1)
	, m_cmMacro()
	, m_cmMacroType()
	, m_vFiles()
{
}

void CCommandLine::AddPath(
	SFilePath& szPath
)
{
	// パス解決してロングファイル名にする
	CSakuraEnvironment::ResolvePath(szPath);

	// m_fi.m_szPathに値が入っていない場合
	if (m_fi.m_szPath.empty()) {
		m_fi.m_szPath = szPath;
	}
	// m_fi.m_szPathに値が入っている場合
	else {
		m_vFiles.emplace_back(szPath);
	}
}

/*!
 * 実行ファイル名に含まれる数値により文字コードを決定する．
 *
 * @param pszExeFileName 実行ファイル名
 * @param cchExeFileName 実行ファイル名の長さ
 */
void CCommandLine::ParseKanjiCodeFromFileName(LPWSTR pszExeFileName, int cchExeFileName)
{
	for (int i = cchExeFileName - 1; 0 <= i; i--) {
		if (pszExeFileName[i] == L'.') {
			pszExeFileName[i] = L'\0';
			int k = i - 1;
			for (; 0 < k && WCODE::Is09(pszExeFileName[k]); k--) {}
			if (k < 0 || !WCODE::Is09(pszExeFileName[k])) {
				k++;
			}
			if (WCODE::Is09(pszExeFileName[k])) {
				ECodeType n = (ECodeType)_wtoi(&pszExeFileName[k]);
				if (IsValidCodeOrCPType(n)) {
					m_fi.m_nCharCode = n;
				}
			}
			break;
		}
	}
}

/*! コマンドラインの解析

	WinMain()から呼び出される。
	
	@date 2005-08-24 D.S.Koba 関数のstaticをやめ，メンバ変数を引数で渡すのをやめる
	@date 2007.09.09 genta Visual Studioが各々の引数をお節介にも""で囲む問題に対応．
		オプションが""で囲まれた場合に対応する．
		そうすると-で始まるファイル名を指定できなくなるので，
		それ以降オプション解析をしないという "--" オプションを新設する．
	@date 2012.02.25 novice 複数ファイル読み込み

	@note
	これが呼び出された時点では共有メモリの初期化が完了していないため，
	共有メモリにアクセスしてはならない．
*/
void CCommandLine::ParseCommandLine(
	std::wstring_view cmdline,
	bool bResponse
)
{
	MY_RUNNINGTIMER( cRunningTimer, L"CCommandLine::Parse" );

	SalvageUnquotedPath(cmdline);

	for (const auto& token : SplitLegacyCommandLine(cmdline))
	{
		DEBUG_TRACE( L"OPT=[%s]\n", token.data() );

				//	Nov. 3, 2005 genta
				//	末尾のクォーテーションが無い場合を考慮して，
				//	最後がダブルクォートの場合のみ取り除く
				//	ファイル名には使えない文字なのでファイル名に含まれている場合は考慮不要
				//	またSHIFT-JISの2バイト目の考慮も不要
				//	Nov. 27, 2005 genta
				//	引数がダブルクォート1つの場合に，その1つを最初と最後の1つずつと
				//	見間違えて，インデックス-1にアクセスしてしまうのを防ぐために長さをチェックする
				//	ファイル名の後ろにあるOptionを解析するため，ループは継続

		auto work{ token };

		bool unquoted = false;

		if (work.starts_with(L'"'))
		{
			if (2 <= work.length() &&
				work.front() == work.back())
			{
				work.remove_suffix(1);
			}

			work.remove_prefix(1);

			unquoted = true;
		}

		// オプション解析
		if (!m_ParseOptDisabled &&
			work.starts_with(L'-'))
		{
			// 先頭の '-' を除去して解析をカンタンにする
			work.remove_prefix(1);

			std::wstring_view arg{};
			const auto opt = CheckOptionArg(work, unquoted, arg);
			ParseOptionArg(opt, arg);

			continue;
		}

		if (IsInvalidFilenameChars(work)) {
			// "%ls\r\n上記のファイル名は不正です。ファイル名に \\ / : * ? "" < > | の文字は使えません。 "
			MessageBoxS(
				strprintf(LS(STR_CMDLINE_PARSECMD1), work),
				MB_OK,
				nullptr,
				L"FileNameError"
			);

			continue;
		}

		decltype(m_fi.m_szPath) szPath{};

		if (!ParseFileName(szPath, work))
		{
			// "%ls\nというファイルを開けません。\nファイルのパスが長すぎます。"
			MessageBoxS(
				strprintf(LS(STR_ERR_FILEPATH_TOO_LONG), work),
				MB_OK,
				nullptr,
				L"FileNameError"
			);

			continue;
		}

		AddPath(szPath);
	}

	// レスポンスファイル解析
	if (bResponse &&
		!m_ResponseFile.empty())
	{
		const auto argsFromFile = LoadArgsFromFile(m_ResponseFile.native());
		ParseCommandLine(argsFromFile, false);
	}

	return;
}

/*!
 * @brief コマンドライン先頭にある引用符で囲まれていないファイルパスを救済する
 *
 * @param[in, out] cmdline コマンドライン文字列
 */
void CCommandLine::SalvageUnquotedPath(
	std::wstring_view& cmdline
)
{
	if (cmdline.empty()) return;

	if (L'-' == cmdline.front()) return;

	size_t nPos = 0;

	decltype(m_fi.m_szPath) szPath{};

	bool bFound = false;				// ファイル名発見フラグ

	while (!bFound && nPos < cmdline.length())
	{
		if (!nPos)
		{
			nPos = cmdline.find_first_of(L' ');
		}
		else
		{
			nPos = cmdline.find_first_of(L' ', nPos + 1);
		}

		if (std::wstring_view::npos == nPos)
		{
			nPos = cmdline.length();
		}

		if (STRUNCATE != wcsncpy_s(szPath, cmdline, nPos))
		{
			bFound = fexist(szPath);
		}
	}

	// パスが見付からなければコマンドライン全体を返す
	if (!bFound) return;

	AddPath(szPath);

	cmdline.remove_prefix(nPos);

	if (!cmdline.empty() &&
		0 == cmdline.find_first_of(L' '))
	{
		cmdline.remove_prefix(1);
	}
}

/*!
 * @brief コマンドオプションの解析
 *
 * @param[in] opt オプション番号
 * @param[in] arg オプションの引数
 */
void CCommandLine::ParseOptionArg(int opt, std::wstring_view arg)
{
	using enum _CommandLineOptions;

	switch (_CommandLineOptions(opt))
	{
	case OPT_AT:
		m_ResponseFile = ParseStrOption(arg, SFilePath::size(), true);
		break;

	case OPT_X: //	X
		m_fi.m_ptCursor.x = ParseIntOption(arg) - 1;
		break;

	case OPT_Y:	//	Y
		m_fi.m_ptCursor.y = ParseIntOption(arg) - 1;
		break;

	case OPT_VX:	// VX
		m_fi.m_nViewLeftCol = CLayoutInt(ParseIntOption(arg)) - 1;
		break;

	case OPT_VY:	//	VY
		/* 行桁指定を1開始にした */
		m_fi.m_nViewTopLine = CLayoutInt(ParseIntOption(arg)) - 1;
		break;

	case OPT_SX:	//	SX
		m_fi.m_nWindowSizeX = ParseIntOption(arg);
		break;

	case OPT_SY:	//	SY
		m_fi.m_nWindowSizeY = ParseIntOption(arg);
		break;

	case OPT_WX:	//	WX
		m_fi.m_nWindowOriginX = ParseIntOption(arg);
		break;

	case OPT_WY:	//	WY
		m_fi.m_nWindowOriginY = ParseIntOption(arg);
		break;

	case OPT_TYPE:	//	TYPE
		// 無条件に値を入れる
		SetDocType(arg);
		break;

	case OPT_CODE:	//	CODE
		m_fi.m_nCharCode = (ECodeType)ParseIntOption(arg);
		break;

	case OPT_R:	//	R
		m_bViewMode = true;
		break;

	case OPT_NOWIN:	//	NOWIN
		m_bNoWindow = true;
		break;

	case OPT_GREPMODE:	//	GREPMODE
		m_bGrepMode = true;
		// 未設定なら値を入れる
		if (m_fi.m_szDocType.empty()) {
			SetDocType(L"grepout");
		}
		break;

	case OPT_GREPDLG:	//	GREPDLG
		m_bGrepDlg = true;
		break;

	case OPT_GKEY:	//	GKEY
		m_gi.cmGrepKey = ParseStrOption(arg, 2048, true);	//要検討
		break;

	case OPT_GREPR:	//	GREPR
		m_gi.bGrepReplace = true;
		m_gi.cmGrepRep = ParseStrOption(arg, 2048, true);	//要検討
		break;

	case OPT_GFILE:	//	GFILE
		m_gi.cmGrepFile = ParseStrOption(arg, MAX_GREP_PATH, true);	//要検討
		break;

	case OPT_GFOLDER:	//	GFOLDER
		m_gi.cmGrepFolder = ParseStrOption(arg, MAX_GREP_PATH, true);	//要検討
		break;

	case OPT_GOPT:	//	GOPT
		m_gi.ParseGOpts(arg);
		break;

	case OPT_GCODE:
		m_gi.nGrepCharSet = (ECodeType)ParseIntOption(arg);
		break;

	case OPT_GROUP:	// GROUP
		m_nGroup = ParseIntOption(arg);
		break;

	case OPT_DEBUGMODE:
		m_bDebugMode = true;
		// 未設定なら値を入れる
		if (m_fi.m_szDocType.empty()) {
			SetDocType(L"output");
		}
		break;

	case OPT_NOMOREOPT:
		m_ParseOptDisabled = true;
		break;

	case OPT_M:
		m_cmMacro = ParseStrOption(arg, std::nullopt, true);
		break;

	case OPT_MTYPE:
		m_cmMacroType = ParseStrOption(arg, MAX_TYPES_EXTS, true);
		break;

	case OPT_PROF:
		SetProfileName(arg);
		break;

	case OPT_PROFMGR:
		m_bProfileMgr = true;
		break;

	default:
		break;
	}
}

void CCommandLine::SetDocType(std::wstring_view newDocType)
{
	static_assert(
		MAX_DOCTYPE_LEN < decltype(m_fi.m_szDocType)::size(),
		"m_szDocType must have room for MAX_DOCTYPE_LEN characters"
	);

	if (MAX_DOCTYPE_LEN < newDocType.length()) {
		newDocType = newDocType.substr(0, MAX_DOCTYPE_LEN);
	}

	m_fi.m_szDocType = newDocType;
}

void CCommandLine::SetProfileName(
	std::wstring_view newProfileName
)
{
	// 入力元をNUL終端文字列とみなす
	const auto _NewProfileName = cxx::NullTerminatedString{ newProfileName };

	if (_NewProfileName.length() < decltype(CDlgProfileMgr::m_ProfileName)::size()) {
		m_bSetProfile = true;
		m_ProfileName = _NewProfileName.c_str();
	}
}
