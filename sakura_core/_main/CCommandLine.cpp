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
#include "util/shell.h"
#include "util/file.h"
#include "env/CSakuraEnvironment.h"
#include "CSelectLang.h"
#include "util/string_ex.h"

/* コマンドラインオプション用定数 */
#define CMDLINEOPT_R			1002 //!< ビューモード
#define CMDLINEOPT_NOWIN		1003 //!< タスクトレイのみ起動
#define CMDLINEOPT_GREPMODE		1100 //!< Grep実行モードで起動
#define CMDLINEOPT_GREPDLG		1101 //!< サクラエディタが起動すると同時にGrepダイアログを表示
#define CMDLINEOPT_DEBUGMODE	1999 //!< アウトプット用のウィンドウとして起動
#define CMDLINEOPT_NOMOREOPT	1998 //!< これ以降引数無効
#define CMDLINEOPT_AT			11   //!< レスポンスファイルを指定
#define CMDLINEOPT_X			1    //!< ファイルを開いたときのカーソルの桁位置を指定
#define CMDLINEOPT_Y			2    //!< ファイルを開いたときのカーソルの行位置を指定
#define CMDLINEOPT_VX			3    //!< スクロール：ウィンドウ左端の桁位置
#define CMDLINEOPT_VY			4    //!< スクロール：ウィンドウ上端の行位置
#define CMDLINEOPT_TYPE			5    //!< タイプ別設定
#define CMDLINEOPT_CODE			6    //!< 文字コード種別
#define CMDLINEOPT_SX			7    //!< ウィンドウの幅
#define CMDLINEOPT_SY			8    //!< ウィンドウの高さ
#define CMDLINEOPT_WX			9    //!< ウィンドウ左上のX座標
#define CMDLINEOPT_WY			10   //!< ウィンドウ左上のY座標
#define CMDLINEOPT_GKEY			101  //!< Grepの検索文字列
#define CMDLINEOPT_GFILE		102  //!< Grepの検索対象のファイル
#define CMDLINEOPT_GFOLDER		103  //!< Grepの検索対象のフォルダー
#define CMDLINEOPT_GOPT			104  //!< Grepの条件
#define CMDLINEOPT_GCODE		105  //!< Grepでの文字コードを指定
#define CMDLINEOPT_M			106  //!< 起動時に実行するマクロのファイル名を指定
#define CMDLINEOPT_MTYPE		107  //!< マクロの種類を拡張子名で指定
#define CMDLINEOPT_GREPR		108  //!< Grepの置換文字列
#define CMDLINEOPT_GROUP		500  //!< タブモードのグループを指定して開く
#define CMDLINEOPT_PROF			501  //!< プロファイルを選択
#define CMDLINEOPT_PROFMGR		502  //!< プロファイルマネージャを起動時に表示

/*!
 * @brief コマンドライン文字列を引数リストに分割する
 *
 * 既存コード互換用。
 *
 * プログラム内で組み立ててしまったコマンドラインを引数リストに分解する。
 *
 * 引数リストの組み立ては起動関数の役割としたいが、
 * 「追加のコマンドライン」を呼び出し側で書式化して渡すようになっているので
 * 暫定的に作成したもの。
 *
 * 分割ルール
 * ・区切り文字は \x20（半角スペース）のみ。水平タブには対応しない。
 * ・引用符は \x22（半角ダブルクォート）のみ。シングルクォートには対応しない。
 * ・引用符に囲まれた範囲では区切り文字を無視する。
 * ・引用符に囲まれた範囲で引用符を使う場合は、2つ続けて書く。\ によるエスケープには対応しない。
 * ・閉じ引用符の直後は「空白」か「コマンドライン末尾」でなければならない。
 */
std::vector<std::wstring_view> SplitLegacyCommandLine(std::wstring_view s)
{
	std::vector<std::wstring_view> args;

	while (!s.empty()) {
		// 空白でない最初の文字を探す
		if (const auto p0 = s.find_first_not_of(L' ');
			std::wstring_view::npos == p0)
		{
			s = std::wstring_view{};	// 残余が空白のみ → 処理終了
			continue;
		}
		// 先頭に空白がある場合
		else if (p0)
		{
			// 先頭の空白を読み飛ばす
			s.remove_prefix(p0);
		}

		// 次の区切り文字を探す
		const auto p1 = s.find_first_of(L' ');

		// 区切り文字が見付からない場合
		if (std::wstring_view::npos == p1)
		{
			args.emplace_back(s);	// 残り全部を1つの引数とみなす → 処理終了
			s = std::wstring_view{};
			continue;
		}

		// 次の引用符を探す
		const auto p2 = s.find_first_of(L'"');

		// 区切り文字の方が先に見付かった場合
		if (std::wstring_view::npos == p2 ||
			p1 < p2 ||
			s.length() <= p2 + 1)
		{
			args.emplace_back(s.substr(0, p1));
			s.remove_prefix(p1);
			continue;
		}

		const auto ss = s.substr(p2 + 1);

		bool escaping = false;
	
		// 閉じ引用符を検出する
		auto found = std::ranges::adjacent_find(
			ss,
			[&escaping] (wchar_t prev, wchar_t next) {
			const auto ret =
				!escaping &&
				L'"' == prev &&
				L' ' == next;

			escaping =
				prev == next &&
				L'"' == prev;

			return ret;
		});

		// 閉じ引用符を検出できなかった場合
		if (found == ss.end()) {
			if (L'"' !=ss.back())
			{
				args.emplace_back(s);	// 残り全部を1つの引数とみなす → 処理終了
				s = std::wstring_view{};
				continue;
			}

			// 末尾引用符を閉じ引用符とみなす
			found = std::prev(ss.end());
		}

		// 閉じ引用符までを切り取って引数にする
		const auto p3 = p2 + 1 + std::distance(ss.begin(), found) + 1;
		args.emplace_back(s.substr(0, p3));
		s.remove_prefix(p3);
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
int CCommandLine::CheckCommandLine(
	LPWSTR	str,		//!< [in] 検証する文字列（先頭の-は含まない）
	WCHAR** arg,		//!< [out] 引数がある場合はその先頭へのポインタ
	int*	arglen		//!< [out] 引数の長さ
)
{
	/*!
		コマンドラインオプション解析用構造体配列
	*/
	struct _CmdLineOpt {
		LPCWSTR opt;	//!< オプション文字列
		int len;		//!< オプションの文字列長（計算を省くため）
		int value;		//!< 変換後の値
		bool bLen0;
	};

	/*!
		コマンドラインオプション
		後ろに引数を取らないもの
	*/
	static const _CmdLineOpt _COptWoA[] = {
		{L"R",			1,	CMDLINEOPT_R, false},
		{L"-",			1,	CMDLINEOPT_NOMOREOPT, false},
		{L"NOWIN",		5,	CMDLINEOPT_NOWIN, false},
		{L"GREPMODE",	8,	CMDLINEOPT_GREPMODE, false},
		{L"GREPDLG",		7,	CMDLINEOPT_GREPDLG, false},
		{L"DEBUGMODE",	9,	CMDLINEOPT_DEBUGMODE, false},
		{L"PROFMGR",		7,	CMDLINEOPT_PROFMGR, false},
		{nullptr, 0, 0}
	};

	/*!
		コマンドラインオプション
		後ろに引数を取るもの
	*/
	static const _CmdLineOpt _COptWithA[] = {
		{L"@",		1,			CMDLINEOPT_AT, false},
		{L"X",		1,			CMDLINEOPT_X, false},
		{L"Y",		1,			CMDLINEOPT_Y, false},
		{L"VX",		2,			CMDLINEOPT_VX, false},
		{L"VY",		2,			CMDLINEOPT_VY, false},
		{L"SX",		2,			CMDLINEOPT_SX, false},
		{L"SY",		2,			CMDLINEOPT_SY, false},
		{L"WX",		2,			CMDLINEOPT_WX, false},
		{L"WY",		2,			CMDLINEOPT_WY, false},
		{L"CODE",	4,			CMDLINEOPT_CODE, false},	// 2002/09/20 Moca _COptWoAから移動
		{L"TYPE",	4,			CMDLINEOPT_TYPE, false},	//!< タイプ別設定 Mar. 7, 2002 genta
		{L"GKEY",	4,			CMDLINEOPT_GKEY, false},
		{L"GREPR",	5,			CMDLINEOPT_GREPR, true},
		{L"GFILE",	5,			CMDLINEOPT_GFILE, false},
		{L"GFOLDER",	7,			CMDLINEOPT_GFOLDER, false},
		{L"GOPT",	4,			CMDLINEOPT_GOPT, false},
		{L"GCODE",	5,			CMDLINEOPT_GCODE, false},	// 2002/09/21 Moca 追加
		{L"GROUP",	5,			CMDLINEOPT_GROUP, false},	// 2007.06.26 ryoji
		{L"M",		1,			CMDLINEOPT_M, false},		// 2009.06.14 syat
		{L"MTYPE",	5,			CMDLINEOPT_MTYPE, false},	// 2009.06.14 syat
		{L"PROF",	4,			CMDLINEOPT_PROF, true},	// 2013.12.20 Moca
		{nullptr, 0, 0}
	};

	const _CmdLineOpt *ptr;
	int len = lstrlen( str );

	//	引数がある場合を先に確認
	for( ptr = _COptWithA; ptr->opt != nullptr; ptr++ )
	{
		if( len >= ptr->len &&	//	長さが足りているか
			( str[ptr->len] == '=' || str[ptr->len] == ':' ) &&	//	オプション部分の長さチェック
			wmemicmp( str, ptr->opt, ptr->len ) == 0 )	//	文字列の比較	// 2006.10.25 ryoji memcmp() -> _memicmp()
		{
			*arg = str + ptr->len + 1;				// 引数開始位置
			*arglen = len - ptr->len - 1;
			if (**arg == '"') {						// 引数先頭に"があれば削除
				(*arg)++;
				(*arglen)--;
				if (*arglen > 0 && (*arg)[(*arglen)-1] == '"') {	// 引数末尾に"があれば削除
					(*arg)[(*arglen)-1] = '\0';
					(*arglen)--;
				}
			}
			if (*arglen <= 0 && !(ptr->bLen0)) {
				return 0;		//2010.06.12 syat 値なしはオプションとして認めない
			}
			return ptr->value;
		}
	}

	//	引数がない場合
	for( ptr = _COptWoA; ptr->opt != nullptr; ptr++ )
	{
		if( len == ptr->len &&	//	長さチェック
			wmemicmp( str, ptr->opt, ptr->len ) == 0 )	//	文字列の比較
		{
			*arglen = 0;
			return ptr->value;
		}
	}
	return 0;	//	該当無し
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
void CCommandLine::ParseCommandLine( LPCWSTR pszCmdLineSrc, bool bResponse )
{
	MY_RUNNINGTIMER( cRunningTimer, L"CCommandLine::Parse" );

	SFilePath szPath;

	static_assert(
		decltype(szPath)::size() == decltype(m_fi.m_szPath)::size(),
		"szPath and m_fi.m_szPath should have same size"
	);

	bool	bFind = false;				// ファイル名発見フラグ
	bool	bParseOptDisabled = false;	// 2007.09.09 genta オプション解析を行わなず，ファイル名として扱う
	int		nPos;
	int		i = 0;
	if( pszCmdLineSrc[0] != L'-' ){
		for( i = 0; i < int(std::size(szPath)); ++i ){
			if( pszCmdLineSrc[i] == L' ' || pszCmdLineSrc[i] == L'\0' ){
				/* ファイルの存在をチェック */
				szPath[i] = L'\0';	// 終端文字
				if( fexist(szPath) ){
					bFind = true;
					break;
				}
				if( pszCmdLineSrc[i] == L'\0' ){
					break;
				}
			}
			szPath[i] = pszCmdLineSrc[i];
		}
	}
	if( bFind ){
		CSakuraEnvironment::ResolvePath(szPath);
		m_fi.m_szPath = szPath;
		nPos = i + 1;
	}else{
		m_fi.m_szPath[0] = L'\0';
		nPos = 0;
	}

	CNativeW cmResponseFile = L"";
	std::wstring cmdlineWork{ pszCmdLineSrc };
	auto pszCmdLineWork = std::data(cmdlineWork);
	const auto nCmdLineWorkLen = int(std::size(cmdlineWork));
	LPWSTR pszToken = my_strtok<WCHAR>( pszCmdLineWork, nCmdLineWorkLen, &nPos, L" " );
	while( pszToken != nullptr )
	{
		DEBUG_TRACE( L"OPT=[%s]\n", pszToken );

		//	2007.09.09 genta オプション判定ルール変更．オプション解析停止と""で囲まれたオプションを考慮
		if( ( bParseOptDisabled ||
			! (pszToken[0] == '-' || (pszToken[0] == '"' && pszToken[1] == '-')) )){

			if( pszToken[0] == L'\"' ){
				CNativeW cmWork;
				//	Nov. 3, 2005 genta
				//	末尾のクォーテーションが無い場合を考慮して，
				//	最後がダブルクォートの場合のみ取り除く
				//	ファイル名には使えない文字なのでファイル名に含まれている場合は考慮不要
				//	またSHIFT-JISの2バイト目の考慮も不要
				//	Nov. 27, 2005 genta
				//	引数がダブルクォート1つの場合に，その1つを最初と最後の1つずつと
				//	見間違えて，インデックス-1にアクセスしてしまうのを防ぐために長さをチェックする
				//	ファイル名の後ろにあるOptionを解析するため，ループは継続
				int len = lstrlen( pszToken + 1 );
				if( len > 0 ){
					cmWork.SetString( &pszToken[1], len - ( pszToken[len] == L'"' ? 1 : 0 ));
					cmWork.Replace( L"\"\"", L"\"" );
					if( STRUNCATE == ::wcsncpy_s( szPath, cmWork.GetStringPtr(), _TRUNCATE ) ){
						std::wstring msg;
						// "%ls\nというファイルを開けません。\nファイルのパスが長すぎます。"
						strprintf( msg, LS(STR_ERR_FILEPATH_TOO_LONG), cmWork.GetStringPtr() );
						const WCHAR* msg_str = msg.c_str();
						MessageBox( nullptr, msg_str, L"FileNameError", MB_OK );
						szPath[0] = L'\0';
					}
				}
				else {
					szPath[0] = L'\0';
				}
			}
			else{
				if( STRUNCATE == ::wcsncpy_s( szPath, pszToken, _TRUNCATE ) ){
					std::wstring msg;
					// "%ls\nというファイルを開けません。\nファイルのパスが長すぎます。"
					strprintf( msg, LS(STR_ERR_FILEPATH_TOO_LONG), pszToken );
					const WCHAR* msg_str = msg.c_str();
					MessageBox( nullptr, msg_str, L"FileNameError", MB_OK );
					szPath[0] = L'\0';
				}
			}

			// Nov. 11, 2005 susu
			// 不正なファイル名のままだとファイル保存時ダイアログが出なくなるので
			// 簡単なファイルチェックを行うように修正
			if (const auto path = szPath.str();
				path.starts_with(L"file:///"))
			{
				szPath = path.substr(8);	// 8文字スキップ（先頭を捨てる）
			}

			if ( IsInvalidFilenameChars( szPath ) ){
				std::wstring msg;
				// "%ls\r\n上記のファイル名は不正です。ファイル名に \\ / : * ? "" < > | の文字は使えません。 "
				strprintf( msg, LS(STR_CMDLINE_PARSECMD1), szPath );
				const WCHAR* msg_str = msg.c_str();
				MessageBox( nullptr, msg_str, L"FileNameError", MB_OK);
				szPath[0] = L'\0';
			}

			// szPathに値が入っている場合
			if (szPath[0] != L'\0') {
				// パス解決してロングファイル名にする
				CSakuraEnvironment::ResolvePath(szPath);

				// m_fi.m_szPathに値が入っていない場合
				if (m_fi.m_szPath[0] == L'\0') {
					m_fi.m_szPath = szPath;
				}
				// m_fi.m_szPathに値が入っている場合
				else {
					m_vFiles.emplace_back(szPath);
				}
			}
		}
		else{
			if( *pszToken == '"' ){
				++pszToken;	// 2007.09.09 genta 先頭の"はスキップ
				auto tokenlen = int(wcslen(pszToken));
				if( pszToken[ tokenlen-1 ] == '"' ){	// 2009.06.14 syat 末尾の"を取り除く
					pszToken[ tokenlen-1 ] = '\0';
				}
			}
			++pszToken;	//	先頭の'-'はskip
			WCHAR *arg = nullptr;
			int nArgLen;
			switch( CheckCommandLine( pszToken, &arg, &nArgLen ) ){
			case CMDLINEOPT_AT:
				cmResponseFile.SetString( arg, nArgLen );
				break;
			case CMDLINEOPT_X: //	X
				/* 行桁指定を1開始にした */
				m_fi.m_ptCursor.x = AtoiOptionInt( arg ) - 1;
				break;
			case CMDLINEOPT_Y:	//	Y
				m_fi.m_ptCursor.y = AtoiOptionInt( arg ) - 1;
				break;
			case CMDLINEOPT_VX:	// VX
				/* 行桁指定を1開始にした */
				m_fi.m_nViewLeftCol = CLayoutInt( AtoiOptionInt( arg ) - 1 );
				break;
			case CMDLINEOPT_VY:	//	VY
				/* 行桁指定を1開始にした */
				m_fi.m_nViewTopLine = CLayoutInt( AtoiOptionInt( arg ) - 1 );
				break;
			case CMDLINEOPT_SX: //	SX
				m_fi.m_nWindowSizeX = AtoiOptionInt( arg ) - 1;
				break;
			case CMDLINEOPT_SY:	//	SY
				m_fi.m_nWindowSizeY = AtoiOptionInt( arg ) - 1;
				break;
			case CMDLINEOPT_WX: //	WX
				m_fi.m_nWindowOriginX = AtoiOptionInt( arg );
				break;
			case CMDLINEOPT_WY:	//	WY
				m_fi.m_nWindowOriginY = AtoiOptionInt( arg );
				break;
			case CMDLINEOPT_TYPE:	//	TYPE
				// 無条件に値を入れる
				SetDocType(arg);
				break;
			case CMDLINEOPT_CODE:	//	CODE
				m_fi.m_nCharCode = (ECodeType)AtoiOptionInt( arg );
				break;
			case CMDLINEOPT_R:	//	R
				m_bViewMode = true;
				break;
			case CMDLINEOPT_NOWIN:	//	NOWIN
				m_bNoWindow = true;
				break;
			case CMDLINEOPT_GREPMODE:	//	GREPMODE
				m_bGrepMode = true;
				// 未設定なら値を入れる
				if( L'\0' == m_fi.m_szDocType[0] ){
					SetDocType(L"grepout");
				}
				break;
			case CMDLINEOPT_GREPDLG:	//	GREPDLG
				m_bGrepDlg = true;
				break;
			case CMDLINEOPT_GKEY:	//	GKEY
				//	前後の""を取り除く
				m_gi.cmGrepKey.SetString( arg, nArgLen );
				m_gi.cmGrepKey.Replace( L"\"\"", L"\"" );
				break;
			case CMDLINEOPT_GREPR:	//	GREPR
				//	前後の""を取り除く
				m_gi.cmGrepRep.SetString( arg, nArgLen );
				m_gi.cmGrepRep.Replace( L"\"\"", L"\"" );
				m_gi.bGrepReplace = true;
				break;
			case CMDLINEOPT_GFILE:	//	GFILE
				//	前後の""を取り除く
				m_gi.cmGrepFile.SetString( arg, nArgLen );
				m_gi.cmGrepFile.Replace( L"\"\"", L"\"" );
				break;
			case CMDLINEOPT_GFOLDER:	//	GFOLDER
				m_gi.cmGrepFolder.SetString( arg, nArgLen );
				m_gi.cmGrepFolder.Replace( L"\"\"", L"\"" );
				break;
			case CMDLINEOPT_GOPT:	//	GOPT
				for( ; *arg != '\0' ; ++arg ){
					switch( *arg ){
					case 'X':
						m_gi.bGrepCurFolder = true;	break;
					case 'U':
						m_gi.bGrepStdout = true;	break;
					case 'H':
						m_gi.bGrepHeader = false;	break;
					case 'S':
						// サブフォルダーからも検索する
						m_gi.bGrepSubFolder = true;	break;
					case 'L':
						// 英大文字と英小文字を区別する
						m_gi.sGrepSearchOption.bLoHiCase = true;	break;
					case 'R':
						// 正規表現
						m_gi.sGrepSearchOption.bRegularExp = true;	break;
					case 'K':
						// 文字コード自動判別
						// 2002/09/21 Moca 互換性保持のための処理
						m_gi.nGrepCharSet = CODE_AUTODETECT;	break;
					case 'P':
						// 結果出力：[行を出力]/該当部分/否マッチ行
						m_gi.nGrepOutputLineType = 1;	break;
					case 'N':
						// 結果出力：行を出力/該当部分/[否マッチ行]
						m_gi.nGrepOutputLineType = 2;	break;
					case 'W':
						// 単語単位で探す
						m_gi.sGrepSearchOption.bWordOnly = true;	break;
					case '1':
						// Grep: 出力形式
						m_gi.nGrepOutputStyle = 1;	break;
					case '2':
						// Grep: 出力形式
						m_gi.nGrepOutputStyle = 2;	break;
					case '3':
						// Grep: 出力形式
						m_gi.nGrepOutputStyle = 3;	break;
					case 'F':
						m_gi.bGrepOutputFileOnly = true;	break;
					case 'B':
						m_gi.bGrepOutputBaseFolder = true;	break;
					case 'D':
						m_gi.bGrepSeparateFolder = true;	break;
					case 'C':
						m_gi.bGrepPaste = true;	break;
					case 'O':
						m_gi.bGrepBackup = true;	break;
					case 'E':
						// 除外ファイルを正規表現で指定する
						m_gi.bGrepExceptFileRegexp = true;	break;
					default:
						break;
					}
				}
				break;
			// 2002/09/21 Moca Grepでの文字コードセット 追加
			case CMDLINEOPT_GCODE:
				m_gi.nGrepCharSet = (ECodeType)AtoiOptionInt( arg );	break;
			case CMDLINEOPT_GROUP:	// GROUP	// 2007.06.26 ryoji
				m_nGroup = AtoiOptionInt( arg );
				break;
			case CMDLINEOPT_DEBUGMODE:
				m_bDebugMode = true;
				// 2010.06.16 Moca -TYPE=output 扱いとする
				// 未設定なら値を入れる
				if( L'\0' == m_fi.m_szDocType[0] ){
					SetDocType(L"output");
				}
				break;
			case CMDLINEOPT_NOMOREOPT:	// 2007.09.09 genta これ以降引数無効
				bParseOptDisabled = true;
				break;
			case CMDLINEOPT_M:			// 2009.06.14 syat 追加
				m_cmMacro.SetString( arg, nArgLen );
				m_cmMacro.Replace( L"\"\"", L"\"" );
				break;
			case CMDLINEOPT_MTYPE:		// 2009.06.14 syat 追加
				m_cmMacroType.SetString( arg, nArgLen );
				break;
			case CMDLINEOPT_PROF:		// 2013.12.20 Moca 追加
				SetProfileName(arg);
				break;
			case CMDLINEOPT_PROFMGR:
				m_bProfileMgr = true;
				break;
			default:
				break;
			}
		}
		pszToken = my_strtok<WCHAR>( pszCmdLineWork, nCmdLineWorkLen, &nPos, L" " );
	}

	// レスポンスファイル解析
	if( cmResponseFile.GetStringLength() && bResponse ){
		CTextInputStream input(cmResponseFile.GetStringPtr());
		if( !input.Good() ){
			return;
		}
		std::wstring responseData;
		while(input){
			// 行の間は空白で区切る(1 行に 1 つずつ書いたオプションが、つながって別のものにならないように)
			if( !responseData.empty() ){
				responseData += L' ';
			}
			responseData += input.ReadLineW();
		}
		ParseCommandLine( responseData.c_str(), false );
	}

	return;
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
