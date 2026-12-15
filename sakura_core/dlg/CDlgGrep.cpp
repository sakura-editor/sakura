/*!	@file
	@brief GREPダイアログボックス

	@author Norio Nakatani
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2001, Stonee, genta
	Copyright (C) 2002, MIK, genta, Moca, YAZAKI
	Copyright (C) 2003, Moca
	Copyright (C) 2006, ryoji
	Copyright (C) 2010, ryoji
	Copyright (C) 2012, Uchi
	Copyright (C) 2018-2026, Sakura Editor Organization

	This source code is designed for sakura editor.
	Please contact the copyright holder to use this code for other purpose.
*/
#include "StdAfx.h"
#include "dlg/CDlgGrep.h"
#include "basis/GrepInfo.h"
#include "agent/CGrepAgent.h"
#include "grep/CGrepEnumKeys.h"
#include "func/Funccode.h"		// Stonee, 2001/03/12
#include "charset/CCodePage.h"
#include "util/module.h"
#include "util/shell.h"
#include "util/os.h"
#include "util/window.h"
#include "env/DLLSHAREDATA.h"
#include "env/CSakuraEnvironment.h"
#include "apiwrap/StdApi.h"
#include "apiwrap/StdControl.h"
#include "CSelectLang.h"
#include "sakura_rc.h"
#include "sakura.hh"
#include "config/system_constants.h"

//GREP CDlgGrep.cpp	//@@@ 2002.01.07 add start MIK
const DWORD p_helpids[] = {	//12000
	IDC_BUTTON_FOLDER,				HIDC_GREP_BUTTON_FOLDER,			//フォルダー
	IDC_BUTTON_CURRENTFOLDER,		HIDC_GREP_BUTTON_CURRENTFOLDER,		//現フォルダー
	IDOK,							HIDOK_GREP,							//検索
	IDCANCEL,						HIDCANCEL_GREP,						//キャンセル
	IDC_BUTTON_HELP,				HIDC_GREP_BUTTON_HELP,				//ヘルプ
	IDC_CHK_WORD,					HIDC_GREP_CHK_WORD,					//単語単位
	IDC_CHK_SUBFOLDER,				HIDC_GREP_CHK_SUBFOLDER,			//サブフォルダーも検索
	IDC_CHK_FROMTHISTEXT,			HIDC_GREP_CHK_FROMTHISTEXT,			//編集中のテキストから検索
	IDC_CHK_LOHICASE,				HIDC_GREP_CHK_LOHICASE,				//大文字小文字
	IDC_CHK_REGULAREXP,				HIDC_GREP_CHK_REGULAREXP,			//正規表現
	IDC_COMBO_CHARSET,				HIDC_GREP_COMBO_CHARSET,			//文字コードセット
	IDC_CHECK_CP,					HIDC_GREP_CHECK_CP,					//コードページ
	IDC_COMBO_TEXT,					HIDC_GREP_COMBO_TEXT,				//条件
	IDC_COMBO_FILE,					HIDC_GREP_COMBO_FILE,				//ファイル
	IDC_COMBO_FOLDER,				HIDC_GREP_COMBO_FOLDER,				//フォルダー
	IDC_COMBO_EXCLUDE_FILE,			HIDC_GREP_COMBO_EXCLUDE_FILE,		//除外ファイル
	IDC_COMBO_EXCLUDE_FOLDER,		HIDC_GREP_COMBO_EXCLUDE_FOLDER,		//除外フォルダー
	IDC_CHK_EXCLUDE_FILE_REGEXP,	HIDC_GREP_CHK_EXCLUDE_FILE_REGEXP,	//除外ファイルの正規表現
	IDC_BUTTON_FOLDER_UP,			HIDC_GREP_BUTTON_FOLDER_UP,			//上
	IDC_RADIO_OUTPUTLINE,			HIDC_GREP_RADIO_OUTPUTLINE,			//結果出力：行単位
	IDC_RADIO_OUTPUTMARKED,			HIDC_GREP_RADIO_OUTPUTMARKED,		//結果出力：該当部分
	IDC_RADIO_OUTPUTSTYLE1,			HIDC_GREP_RADIO_OUTPUTSTYLE1,		//結果出力形式：ノーマル
	IDC_RADIO_OUTPUTSTYLE2,			HIDC_GREP_RADIO_OUTPUTSTYLE2,		//結果出力形式：ファイル毎
	IDC_RADIO_OUTPUTSTYLE3,			HIDC_RADIO_OUTPUTSTYLE3,			//結果出力形式：結果のみ
	IDC_STATIC_JRE32VER,			HIDC_GREP_STATIC_JRE32VER,			//正規表現バージョン
	IDC_CHK_DEFAULTFOLDER,			HIDC_GREP_CHK_DEFAULTFOLDER,		//フォルダーの初期値をカレントフォルダーにする
	IDC_CHECK_FILE_ONLY,			HIDC_CHECK_FILE_ONLY,				//ファイル毎最初のみ検索
	IDC_CHECK_BASE_PATH,			HIDC_CHECK_BASE_PATH,				//ベースフォルダー表示
	IDC_CHECK_SEP_FOLDER,			HIDC_CHECK_SEP_FOLDER,				//フォルダー毎に表示
//	IDC_STATIC,						-1,
	0, 0
};	//@@@ 2002.01.07 add end MIK

static void SetGrepFolder( HWND hwndCtrl, LPCWSTR folder );
static void SetJoinedGrepFolders( HWND hwndCtrl, const std::vector<std::wstring>& vPaths );

CDlgGrep::CDlgGrep()
{
	m_bEnableThisText = true;
	m_bSelectOnceThisText = false;
	m_bSubFolder = FALSE;				// サブフォルダーからも検索する
	m_bFromThisText = FALSE;			// この編集中のテキストから検索する
	m_sSearchOption.Reset();			// 検索オプション
	m_nGrepCharSet = CODE_SJIS;			// 文字コードセット
	m_nGrepOutputLineType = 1;			// 行を出力/該当部分/否マッチ行 を出力
	m_nGrepOutputStyle = 1;				// Grep: 出力形式
	m_bGrepOutputFileOnly = false;
	m_bGrepOutputBaseFolder = false;
	m_bGrepSeparateFolder = false;

	m_bSetText = false;
	m_szFile[0] = 0;
	m_szFolder[0] = 0;
	m_szExcludeFile[0] = 0;
	m_szExcludeFolder[0] = 0;
	return;
}

/*
	@brief フォルダーの除外パターンを詰める
	@param[in,out] cFilePattern        "-GFILE=" に指定する引数用のバッファ (このバッファの末尾に追加する)
	@param[in]     cmWorkExcludeFolder Grep ダイアログで指定されたフォルダーの除外パターン
	@note 引用符で囲み直さず、入力されたまま '#' の後ろに連結する (例: "a,b" → ;#"a,b")
	@author m-tmatma
*/
static void AppendExcludeFolderPatterns(CNativeW& cFilePattern, const CNativeW& cmWorkExcludeFolder)
{
	for (const auto& pattern : CGrepEnumKeys::SplitPatternKeepQuotes(cmWorkExcludeFolder.GetStringPtr()))
	{
		cFilePattern.AppendString(L";#");
		cFilePattern.AppendString(pattern.data(), pattern.size());
	}
}

/*
	@brief ファイルの除外パターンを詰める
	@param[in,out] cFilePattern        "-GFILE=" に指定する引数用のバッファ (このバッファの末尾に追加する)
	@param[in]     cmWorkExcludeFile Grep ダイアログで指定されたファイルの除外パターン
	@note 引用符で囲み直さず、入力されたまま '!' の後ろに連結する (例: "a,b.txt" → ;!"a,b.txt")
	@author m-tmatma
*/
static void AppendExcludeFilePatterns(CNativeW& cFilePattern, const CNativeW& cmWorkExcludeFile)
{
	for (const auto& pattern : CGrepEnumKeys::SplitPatternKeepQuotes(cmWorkExcludeFile.GetStringPtr()))
	{
		cFilePattern.AppendString(L";!");
		cFilePattern.AppendString(pattern.data(), pattern.size());
	}
}

/*!
 * 除外ファイル、除外フォルダーの設定を "-GFILE=" の設定に pack する
 */
CNativeW CDlgGrep::GetPackedGFileString() const
{
	// ダイアログデータを取得
	CNativeW cmFilePattern( m_szFile );
	CNativeW cmExcludeFiles( m_szExcludeFile );
	CNativeW cmExcludeFolders( m_szExcludeFolder );

	// 除外ファイル、除外フォルダーの設定を "-GFILE=" の設定に pack するためにデータを作る。
	CNativeW cmGFileString( std::move( cmFilePattern ) );
	AppendExcludeFolderPatterns( cmGFileString, cmExcludeFolders );
	AppendExcludeFilePatterns( cmGFileString, cmExcludeFiles );

	return cmGFileString;
}

/*!
 * ダイアログの設定内容から Grep 実行の入力一式を作る
 *
 * @return Grep を1回実行するのに必要な入力の全体
 * @note 置換に固有の項目は CDlgGrepReplace::MakeGrepInfo() で足す。
 */
GrepInfo CDlgGrep::MakeGrepInfo() const
{
	GrepInfo gi;
	gi.cmGrepKey.SetString( m_strText.c_str() );
	gi.cmGrepFile = GetPackedGFileString();
	gi.cmGrepFolder.SetString( m_szFolder );
	gi.sGrepSearchOption = m_sSearchOption;
	gi.bGrepCurFolder = false;
	gi.bGrepStdout = false;
	gi.bGrepHeader = true;
	gi.bGrepSubFolder = ( FALSE != m_bSubFolder );
	gi.nGrepCharSet = m_nGrepCharSet;
	gi.nGrepOutputStyle = m_nGrepOutputStyle;
	gi.nGrepOutputLineType = m_nGrepOutputLineType;
	gi.bGrepOutputFileOnly = m_bGrepOutputFileOnly;
	gi.bGrepOutputBaseFolder = m_bGrepOutputBaseFolder;
	gi.bGrepSeparateFolder = m_bGrepSeparateFolder;
	gi.bGrepExceptFileRegexp = m_bGrepExceptFileRegexp;
	return gi;
}

/*!
	コンボボックスのドロップダウンメッセージを捕捉する

	@date 2013.03.24 novice 新規作成
*/
BOOL CDlgGrep::OnCbnDropDown( HWND hwndCtl, int wID )
{
	switch( wID ){
	case IDC_COMBO_TEXT:
		if ( ::SendMessage(hwndCtl, CB_GETCOUNT, 0L, 0L) == 0) {
			int nSize = m_pShareData->m_sSearchKeywords.m_aSearchKeys.size();
			for( int i = 0; i < nSize; ++i ){
				ApiWrap::Combo_AddString( hwndCtl, m_pShareData->m_sSearchKeywords.m_aSearchKeys[i] );
			}
		}
		break;
	case IDC_COMBO_FILE:
		if ( ::SendMessage(hwndCtl, CB_GETCOUNT, 0L, 0L) == 0) {
			int nSize = m_pShareData->m_sSearchKeywords.m_aGrepFiles.size();
			for( int i = 0; i < nSize; ++i ){
				ApiWrap::Combo_AddString( hwndCtl, m_pShareData->m_sSearchKeywords.m_aGrepFiles[i] );
			}
		}
		break;
	case IDC_COMBO_FOLDER:
		if ( ::SendMessage(hwndCtl, CB_GETCOUNT, 0L, 0L) == 0) {
			int nSize = m_pShareData->m_sSearchKeywords.m_aGrepFolders.size();
			for( int i = 0; i < nSize; ++i ){
				ApiWrap::Combo_AddString( hwndCtl, m_pShareData->m_sSearchKeywords.m_aGrepFolders[i] );
			}
		}
		break;
	case IDC_COMBO_EXCLUDE_FILE:
		if (::SendMessage(hwndCtl, CB_GETCOUNT, 0L, 0L) == 0) {
			int nSize = m_pShareData->m_sSearchKeywords.m_aExcludeFiles.size();
			for (int i = 0; i < nSize; ++i) {
				ApiWrap::Combo_AddString(hwndCtl, m_pShareData->m_sSearchKeywords.m_aExcludeFiles[i]);
			}
		}
		break;
	case IDC_COMBO_EXCLUDE_FOLDER:
		if (::SendMessage(hwndCtl, CB_GETCOUNT, 0L, 0L) == 0) {
			int nSize = m_pShareData->m_sSearchKeywords.m_aExcludeFolders.size();
			for (int i = 0; i < nSize; ++i) {
				ApiWrap::Combo_AddString(hwndCtl, m_pShareData->m_sSearchKeywords.m_aExcludeFolders[i]);
			}
		}
		break;
	default:
		break;
	}
	return CDialog::OnCbnDropDown( hwndCtl, wID );
}

/*!
	次の DoModal() だけ、検索の条件(サブフォルダー・検索オプション・文字コード・結果の出力・出力形式・
	出力のオプション(-GOPT の F・B・D・E))を、共有設定ではなく gi の値で始める(コマンドラインの -GREPDLG)。
	共有設定には書かない。共有設定に書くのは、OK で入力の確認がすべて通ったとき(GetData())だけ
*/
void CDlgGrep::SetInitialOptions( const GrepInfo& gi )
{
	m_bSubFolder = gi.bGrepSubFolder ? TRUE : FALSE;
	m_sSearchOption = gi.sGrepSearchOption;
	m_nGrepCharSet = gi.nGrepCharSet;
	m_nGrepOutputLineType = gi.nGrepOutputLineType;
	m_nGrepOutputStyle = gi.nGrepOutputStyle;
	m_bGrepOutputFileOnly = gi.bGrepOutputFileOnly;		// -GOPT=F
	m_bGrepOutputBaseFolder = gi.bGrepOutputBaseFolder;	// -GOPT=B
	m_bGrepSeparateFolder = gi.bGrepSeparateFolder;		// -GOPT=D
	m_bGrepExceptFileRegexp = gi.bGrepExceptFileRegexp;	// -GOPT=E
	m_bSetOptions = true;
}

/* モーダルダイアログの表示 */
int CDlgGrep::DoModal( HINSTANCE hInstance, HWND hwndParent, const WCHAR* pszCurrentFilePath )
{
	// SetInitialOptions() で設定した検索の条件は、今回だけ使う
	if( !m_bSetOptions ){
		m_bSubFolder = m_pShareData->m_Common.m_sSearch.m_bGrepSubFolder;			// Grep: サブフォルダーも検索
		m_sSearchOption = m_pShareData->m_Common.m_sSearch.m_sSearchOption;		// 検索オプション
		m_nGrepCharSet = m_pShareData->m_Common.m_sSearch.m_nGrepCharSet;			// 文字コードセット
		m_nGrepOutputLineType = m_pShareData->m_Common.m_sSearch.m_nGrepOutputLineType;	// 行を出力/該当部分/否マッチ行 を出力
		m_nGrepOutputStyle = m_pShareData->m_Common.m_sSearch.m_nGrepOutputStyle;	// Grep: 出力形式
		m_bGrepOutputFileOnly = m_pShareData->m_Common.m_sSearch.m_bGrepOutputFileOnly;
		m_bGrepOutputBaseFolder = m_pShareData->m_Common.m_sSearch.m_bGrepOutputBaseFolder;
		m_bGrepSeparateFolder = m_pShareData->m_Common.m_sSearch.m_bGrepSeparateFolder;
		m_bGrepExceptFileRegexp = m_pShareData->m_Common.m_sSearch.m_bGrepExceptFileRegexp;
	}
	m_bSetOptions = false;

	// 2013.05.21 コンストラクタからDoModalに移動
	// m_strText は呼び出し元で設定済み
	if( m_szFile[0] == L'\0' && m_pShareData->m_sSearchKeywords.m_aGrepFiles.size() ){
		wcscpy( m_szFile, m_pShareData->m_sSearchKeywords.m_aGrepFiles[0] );		/* 検索ファイル */
	}
	if( m_szFolder[0] == L'\0' && m_pShareData->m_sSearchKeywords.m_aGrepFolders.size() ){
		wcscpy( m_szFolder, m_pShareData->m_sSearchKeywords.m_aGrepFolders[0] );	/* 検索フォルダー */
	}
	
	/* 除外ファイル */
	if (m_szExcludeFile[0] == L'\0') {
		if (m_pShareData->m_sSearchKeywords.m_aExcludeFiles.size()) {
			wcscpy(m_szExcludeFile, m_pShareData->m_sSearchKeywords.m_aExcludeFiles[0]);
		}
		else {
			/* ユーザーの利便性向上のために除外ファイルに対して初期値を設定する */
			wcscpy(m_szExcludeFile, DEFAULT_EXCLUDE_FILE_PATTERN);	/* 除外ファイル */

			/* 履歴に残して後で選択できるようにする */
			m_pShareData->m_sSearchKeywords.m_aExcludeFiles.push_back(DEFAULT_EXCLUDE_FILE_PATTERN);
		}
	}

	/* 除外フォルダー */
	if (m_szExcludeFolder[0] == L'\0') {
		if (m_pShareData->m_sSearchKeywords.m_aExcludeFolders.size()) {
			wcscpy(m_szExcludeFolder, m_pShareData->m_sSearchKeywords.m_aExcludeFolders[0]);
		}
		else {
			/* ユーザーの利便性向上のために除外フォルダーに対して初期値を設定する */
			wcscpy(m_szExcludeFolder, DEFAULT_EXCLUDE_FOLDER_PATTERN);	/* 除外フォルダー */
			
			/* 履歴に残して後で選択できるようにする */
			m_pShareData->m_sSearchKeywords.m_aExcludeFolders.push_back(DEFAULT_EXCLUDE_FOLDER_PATTERN);
		}
	}

	if( pszCurrentFilePath ){	// 2010.01.10 ryoji
		wcscpy(m_szCurrentFilePath, pszCurrentFilePath);
	}

	return (int)CDialog::DoModal( hInstance, hwndParent, IDD_GREP, (LPARAM)nullptr );
}

BOOL CDlgGrep::OnInitDialog( HWND hwndDlg, WPARAM wParam, LPARAM lParam )
{
	_SetHwnd( hwndDlg );

	/* カレントフォルダーが初期値 */
	if((m_szFolder[0] == L'\0' || m_pShareData->m_Common.m_sSearch.m_bGrepDefaultFolder) &&
		m_szCurrentFilePath[0] != L'\0'
	){
		SplitPath_FolderAndFile( m_szCurrentFilePath, m_szFolder, nullptr );
	}

	/* ユーザーがコンボボックスのエディット コントロールに入力できるテキストの長さを制限する */
	//	Combo_LimitText( GetItemHwnd( IDC_COMBO_TEXT ), _MAX_PATH - 1 );
	ApiWrap::Combo_LimitText( GetItemHwnd( IDC_COMBO_FILE ), std::size(m_szFile) - 1 );
	ApiWrap::Combo_LimitText( GetItemHwnd( IDC_COMBO_FOLDER ), std::size(m_szFolder) - 1 );
	ApiWrap::Combo_LimitText( GetItemHwnd( IDC_COMBO_EXCLUDE_FILE ), std::size(m_szExcludeFile) - 1);
	ApiWrap::Combo_LimitText( GetItemHwnd( IDC_COMBO_EXCLUDE_FOLDER ), std::size(m_szExcludeFolder) - 1);

	/* コンボボックスのユーザー インターフェースを拡張インターフェースにする */
	ApiWrap::Combo_SetExtendedUI( GetItemHwnd( IDC_COMBO_TEXT ), TRUE );
	ApiWrap::Combo_SetExtendedUI( GetItemHwnd( IDC_COMBO_FILE ), TRUE );
	ApiWrap::Combo_SetExtendedUI( GetItemHwnd( IDC_COMBO_FOLDER ), TRUE );
	ApiWrap::Combo_SetExtendedUI( GetItemHwnd( IDC_COMBO_EXCLUDE_FILE ), TRUE );
	ApiWrap::Combo_SetExtendedUI( GetItemHwnd( IDC_COMBO_EXCLUDE_FOLDER ), TRUE );

	/* 入力補完を機能させる */
	ApiWrap::Combo_SHAutoComplete(GetItemHwnd( IDC_COMBO_FOLDER ), SHACF_FILESYS_DIRS|SHACF_AUTOAPPEND_FORCE_ON);

	/* ダイアログのアイコン */
//2002.02.08 Grepアイコンも大きいアイコンと小さいアイコンを別々にする。
	HICON	hIconBig, hIconSmall;
	//	Dec, 2, 2002 genta アイコン読み込み方法変更
	hIconBig   = GetAppIcon( m_hInstance, ICON_DEFAULT_GREP, FN_GREP_ICON, false );
	hIconSmall = GetAppIcon( m_hInstance, ICON_DEFAULT_GREP, FN_GREP_ICON, true );
	::SendMessageAny( GetHwnd(), WM_SETICON, ICON_SMALL, (LPARAM)hIconSmall );
	::SendMessageAny( GetHwnd(), WM_SETICON, ICON_BIG, (LPARAM)hIconBig );

	// 2002/09/22 Moca Add
	int i;
	/* 文字コードセット選択コンボボックス初期化 */
	CCodeTypesForCombobox cCodeTypes;
	for( i = 0; i < cCodeTypes.GetCount(); ++i ){
		int idx = ApiWrap::Combo_AddString( GetItemHwnd( IDC_COMBO_CHARSET ), cCodeTypes.GetName(i) );
		ApiWrap::Combo_SetItemData( GetItemHwnd( IDC_COMBO_CHARSET ), idx, cCodeTypes.GetCode(i) );
	}
	//	2007.02.09 bosagami
	HWND hFolder = GetItemHwnd( IDC_COMBO_FOLDER );
	DragAcceptFiles(hFolder, true);
	::SetWindowSubclass(hFolder, &OnFolderProc, 0, 0);

	SetComboBoxDeleter(GetItemHwnd(IDC_COMBO_TEXT), &m_cRecentSearch);
	SetComboBoxDeleter(GetItemHwnd(IDC_COMBO_FILE), &m_cRecentGrepFile);
	SetComboBoxDeleter(GetItemHwnd(IDC_COMBO_FOLDER), &m_cRecentGrepFolder);

	SetComboBoxDeleter(GetItemHwnd(IDC_COMBO_EXCLUDE_FILE), &m_cRecentExcludeFile);
	SetComboBoxDeleter(GetItemHwnd(IDC_COMBO_EXCLUDE_FOLDER), &m_cRecentExcludeFolder);

	BOOL bRet = CDialog::OnInitDialog( hwndDlg, wParam, lParam );
	if( !bRet ) return bRet;

	// フォント設定	2012/11/27 Uchi
	const int nItemIds[] = { IDC_COMBO_TEXT, IDC_COMBO_FILE, IDC_COMBO_FOLDER, IDC_COMBO_EXCLUDE_FILE, IDC_COMBO_EXCLUDE_FOLDER };
	m_cFontDeleters.resize( int(std::size(nItemIds)) );
	for( size_t i2 = 0; i2 < int(std::size(nItemIds)); ++i2 ){
		HWND hwndItem = GetItemHwnd( nItemIds[i2] );
		HFONT hFontOld = (HFONT)::SendMessageAny( hwndItem, WM_GETFONT, 0, 0 );
		HFONT hFont = SetMainFont( hwndItem );
		m_cFontDeleters[i2].SetFont( hFontOld, hFont, hwndItem );
	}

	return bRet;
}

/*! @brief フォルダー指定EditBoxのコールバック関数

	@date 2007.02.09 bosagami 新規作成
	@date 2007.09.02 genta ディレクトリチェックを強化
*/
LRESULT CALLBACK CDlgGrep::OnFolderProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, UINT_PTR uIdSubclass, [[maybe_unused]] DWORD_PTR dwRefData)
{
	switch (msg) {
	case WM_DROPFILES:
	{
		//	From Here 2007.09.02 genta 
		SFilePath sPath;
		if( DragQueryFile((HDROP)wparam, 0, nullptr, 0 ) > std::size(sPath) - 1 ){
			// skip if the length of the path exceeds buffer capacity
			::DragFinish((HDROP)wparam);
			return 0;
		}
		DragQueryFile((HDROP)wparam, 0, sPath, std::size(sPath) - 1);
		::DragFinish((HDROP)wparam);

		//ファイルパスの解決
		CSakuraEnvironment::ResolvePath(sPath);
		
		//	ファイルがドロップされた場合はフォルダーを切り出す
		//	フォルダーの場合は最後が失われるのでsplitしてはいけない．
		if( IsFileExists( sPath, true )){	//	第2引数がtrueだとディレクトリは対象外
			SFilePath szWork;
			SplitPath_FolderAndFile( sPath, szWork, nullptr );
			wcscpy( sPath, szWork );
		}

		SetGrepFolder(hwnd, sPath);
		return 0;
	}
	case WM_DESTROY:
		::RemoveWindowSubclass(hwnd, &OnFolderProc, uIdSubclass);
		return 0;
	default:
		break;
	}

	return ::DefSubclassProc(hwnd, msg, wparam, lparam);
}

BOOL CDlgGrep::OnDestroy()
{
	for( size_t i = 0; i < m_cFontDeleters.size(); ++i ){
		m_cFontDeleters[i].ReleaseOnDestroy();
	}
	return CDialog::OnDestroy();
}

BOOL CDlgGrep::OnBnClicked( int wID )
{
	switch( wID ){
	case IDC_BUTTON_HELP:
		/* 「Grep」のヘルプ */
		//Stonee, 2001/03/12 第四引数を、機能番号からヘルプトピック番号を調べるようにした
		MyWinHelp( GetHwnd(), HELP_CONTEXT, ::FuncID_To_HelpContextID(F_GREP_DIALOG) );	// 2006.10.10 ryoji MyWinHelpに変更に変更
		return TRUE;
	case IDC_CHK_FROMTHISTEXT:	/* この編集中のテキストから検索する */
		// 2010.05.30 関数化
		SetDataFromThisText( 0 != ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_FROMTHISTEXT ) );
		return TRUE;
	case IDC_BUTTON_CURRENTFOLDER:	/* 現在編集中のファイルのフォルダー */
		/* ファイルを開いているか */
		if( m_szCurrentFilePath[0] != L'\0' ){
			WCHAR	szWorkFolder[MAX_PATH];
			WCHAR	szWorkFile[MAX_PATH];
			SplitPath_FolderAndFile( m_szCurrentFilePath, szWorkFolder, szWorkFile );
			SetGrepFolder( GetItemHwnd(IDC_COMBO_FOLDER), szWorkFolder );
		}
		else{
			/* 現在のプロセスのカレントディレクトリを取得します */
			WCHAR	szWorkFolder[MAX_PATH];
			::GetCurrentDirectory( int(std::size(szWorkFolder)) - 1, szWorkFolder );
			SetGrepFolder( GetItemHwnd(IDC_COMBO_FOLDER), szWorkFolder );
		}
		return TRUE;
	case IDC_BUTTON_FOLDER_UP:
		{
			HWND hwnd = GetItemHwnd( IDC_COMBO_FOLDER );
			const int nMaxPath = MAX_GREP_PATH;
			WCHAR szFolder[nMaxPath];
			::GetWindowText( hwnd, szFolder, int(std::size(szFolder)) );
			std::vector<std::wstring> vPaths;
			CGrepAgent::CreateFolders( szFolder, vPaths );
			if( 0 < vPaths.size() ){
				// 最後のパスが操作対象
				wcsncpy( szFolder, vPaths.rbegin()->c_str(), nMaxPath );
				szFolder[nMaxPath-1] = L'\0';
				if( DirectoryUp( szFolder ) ){
					*(vPaths.rbegin()) = szFolder;
					// つないだ結果がフォルダー欄に収まらないときは、フォルダー欄を変えない
					SetJoinedGrepFolders( hwnd, vPaths );
				}
			}
		}
		return TRUE;

//	case IDC_CHK_LOHICASE:	/* 英大文字と英小文字を区別する */
//		MYTRACE( L"IDC_CHK_LOHICASE\n" );
//		return TRUE;
	case IDC_CHK_REGULAREXP:	/* 正規表現 */
//		MYTRACE( L"IDC_CHK_REGULAREXP ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_REGULAREXP ) = %d\n", ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_REGULAREXP ) );
		if( ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_REGULAREXP ) ){
			// From Here Jun. 26, 2001 genta
			//	正規表現ライブラリの差し替えに伴う処理の見直し
			if( !CheckRegexpVersion( GetHwnd(), IDC_STATIC_JRE32VER, true ) ){
				::CheckDlgButton( GetHwnd(), IDC_CHK_REGULAREXP, 0 );
			}else{
				//	To Here Jun. 26, 2001 genta
				/* 英大文字と英小文字を区別する */
				//	正規表現のときも選択できるように。
//				::CheckDlgButton( GetHwnd(), IDC_CHK_LOHICASE, 1 );
//				::EnableWindow( GetItemHwnd( IDC_CHK_LOHICASE ), FALSE );

				//2001/06/23 N.Nakatani
				/* 単語単位で検索 */
				::EnableWindow( GetItemHwnd( IDC_CHK_WORD ), FALSE );
			}
		}else{
			/* 英大文字と英小文字を区別する */
			//	正規表現のときも選択できるように。
//			::EnableWindow( GetItemHwnd( IDC_CHK_LOHICASE ), TRUE );
//			::CheckDlgButton( GetHwnd(), IDC_CHK_LOHICASE, 0 );

//2001/06/23 N.Nakatani
//単語単位のgrepが実装されたらコメントを外すと思います
//2002/03/07実装してみた。
			/* 単語単位で検索 */
			::EnableWindow( GetItemHwnd( IDC_CHK_WORD ), TRUE );
		}
		return TRUE;

	case IDC_BUTTON_FOLDER:
		/* フォルダー参照ボタン */
		{
			const int nMaxPath = MAX_GREP_PATH;
			WCHAR	szFolder[nMaxPath];
			/* 検索フォルダー */
			ApiWrap::DlgItem_GetText( GetHwnd(), IDC_COMBO_FOLDER, szFolder, nMaxPath - 1 );
			if( szFolder[0] == L'\0' ){
				::GetCurrentDirectory( nMaxPath, szFolder );
			}
			if( SelectDir( GetHwnd(), LS(STR_DLGGREP1), szFolder, szFolder ) ){
				SetGrepFolder( GetItemHwnd(IDC_COMBO_FOLDER), szFolder );
			}
		}

		return TRUE;
	case IDC_CHECK_CP:
		{
			if( IsDlgButtonChecked( GetHwnd(), IDC_CHECK_CP ) ){
				::EnableWindow( GetItemHwnd( IDC_CHECK_CP ), FALSE );
				HWND combo = GetItemHwnd( IDC_COMBO_CHARSET );
				CCodePage::AddComboCodePages(GetHwnd(), combo, -1);
			}
		}
		return TRUE;
	case IDC_CHK_DEFAULTFOLDER:
		/* フォルダーの初期値をカレントフォルダーにする */
		{
			m_pShareData->m_Common.m_sSearch.m_bGrepDefaultFolder = ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_DEFAULTFOLDER );
		}
		return TRUE;
	case IDC_RADIO_OUTPUTSTYLE3:
		{
			::EnableWindow( GetItemHwnd( IDC_CHECK_BASE_PATH ), FALSE );
			::EnableWindow( GetItemHwnd( IDC_CHECK_SEP_FOLDER ),FALSE );
		}
		break;
	case IDC_RADIO_OUTPUTSTYLE1:
	case IDC_RADIO_OUTPUTSTYLE2:
		{
			::EnableWindow( GetItemHwnd( IDC_CHECK_BASE_PATH ), TRUE );
			::EnableWindow( GetItemHwnd( IDC_CHECK_SEP_FOLDER ),TRUE );
		}
		break;
	case IDOK:
		/* ダイアログデータの取得 */
		if( GetData() ){
//			::EndDialog( hwndDlg, TRUE );
			CloseDialog( TRUE );
		}
		return TRUE;
	case IDCANCEL:
//		::EndDialog( hwndDlg, FALSE );
		if (m_bSelectOnceThisText) {
			if (m_pShareData->m_sSearchKeywords.m_aGrepFiles.size()) {
				wcsncpy_s(m_szFile, std::size(m_szFile), m_pShareData->m_sSearchKeywords.m_aGrepFiles[0], _TRUNCATE);	/* 検索ファイル */
			}
			if (m_pShareData->m_sSearchKeywords.m_aGrepFolders.size()) {
				wcsncpy_s(m_szFolder, std::size(m_szFolder), m_pShareData->m_sSearchKeywords.m_aGrepFolders[0], _TRUNCATE);	/* 検索フォルダー */
			}
			if (m_pShareData->m_sSearchKeywords.m_aExcludeFiles.size()) {
				wcsncpy_s(m_szExcludeFile, std::size(m_szExcludeFile), m_pShareData->m_sSearchKeywords.m_aExcludeFiles[0], _TRUNCATE);	/* 除外ファイル */
			}
			if (m_pShareData->m_sSearchKeywords.m_aExcludeFolders.size()) {
				wcsncpy_s(m_szExcludeFolder, std::size(m_szExcludeFolder), m_pShareData->m_sSearchKeywords.m_aExcludeFolders[0], _TRUNCATE);	/* 除外フォルダー */
			}
		}
		CloseDialog( FALSE );
		return TRUE;
	default:
		break;
	}

	/* 基底クラスメンバ */
	return CDialog::OnBnClicked( wID );
}

/* ダイアログデータの設定 */
void CDlgGrep::SetData( void )
{
	/* 検索文字列 */
	ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_TEXT, m_strText.c_str() );

	/* 検索ファイル */
	ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_FILE, m_szFile );

	/* 検索フォルダー */
	ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_FOLDER, m_szFolder );

	/* 除外ファイル */
	ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_EXCLUDE_FILE, m_szExcludeFile);

	/* 除外フォルダー */
	ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_EXCLUDE_FOLDER, m_szExcludeFolder);

	/* サブフォルダーからも検索する */
	::CheckDlgButton( GetHwnd(), IDC_CHK_SUBFOLDER, m_bSubFolder );

	// この編集中のテキストから検索する
	::CheckDlgButton( GetHwnd(), IDC_CHK_FROMTHISTEXT, m_bFromThisText );
	// 2010.05.30 関数化
	SetDataFromThisText( m_bFromThisText != FALSE );

	/* 英大文字と英小文字を区別する */
	::CheckDlgButton( GetHwnd(), IDC_CHK_LOHICASE, m_sSearchOption.bLoHiCase );

	// 2001/06/23 N.Nakatani 現時点ではGrepでは単語単位の検索はサポートできていません
	// 2002/03/07 テストサポート
	/* 一致する単語のみ検索する */
	::CheckDlgButton( GetHwnd(), IDC_CHK_WORD, m_sSearchOption.bWordOnly );
//	::EnableWindow( GetItemHwnd( IDC_CHK_WORD ) , false );	//チェックボックスを使用不可にすも

	/* 文字コード自動判別 */
//	::CheckDlgButton( GetHwnd(), IDC_CHK_KANJICODEAUTODETECT, m_bKanjiCode_AutoDetect );

	// 2002/09/22 Moca Add
	/* 文字コードセット */
	{
		int		nIdx, nCurIdx = -1;
		ECodeType nCharSet;
		HWND	hWndCombo = GetItemHwnd( IDC_COMBO_CHARSET );
		nCurIdx = ApiWrap::Combo_GetCurSel( hWndCombo );
		CCodeTypesForCombobox cCodeTypes;
		for( nIdx = 0; nIdx < cCodeTypes.GetCount(); nIdx++ ){
			nCharSet = (ECodeType)ApiWrap::Combo_GetItemData( hWndCombo, nIdx );
			if( nCharSet == m_nGrepCharSet ){
				nCurIdx = nIdx;
			}
		}
		if( nCurIdx != -1 ){
			ApiWrap::Combo_SetCurSel( hWndCombo, nCurIdx );
		}else{
			::CheckDlgButton( GetHwnd(), IDC_CHECK_CP, TRUE );
			::EnableWindow( GetItemHwnd( IDC_CHECK_CP ), FALSE );
			nCurIdx = CCodePage::AddComboCodePages(GetHwnd(), hWndCombo, m_nGrepCharSet);
			if( nCurIdx == -1 ){
				ApiWrap::Combo_SetCurSel( hWndCombo, 0 );
			}
		}
	}

	/* 行を出力するか該当部分だけ出力するか */
	if( m_nGrepOutputLineType == 1 ){
		::CheckDlgButton( GetHwnd(), IDC_RADIO_OUTPUTLINE, TRUE );
	}else if( m_nGrepOutputLineType == 2 ){
		::CheckDlgButton( GetHwnd(), IDC_RADIO_NOHIT, TRUE );
	}else{
		::CheckDlgButton( GetHwnd(), IDC_RADIO_OUTPUTMARKED, TRUE );
	}

	::EnableWindow( GetItemHwnd( IDC_CHECK_BASE_PATH ), TRUE );
	::EnableWindow( GetItemHwnd( IDC_CHECK_SEP_FOLDER ),TRUE );
	/* Grep: 出力形式 */
	if( 1 == m_nGrepOutputStyle ){
		::CheckDlgButton( GetHwnd(), IDC_RADIO_OUTPUTSTYLE1, TRUE );
	}else
	if( 2 == m_nGrepOutputStyle ){
		::CheckDlgButton( GetHwnd(), IDC_RADIO_OUTPUTSTYLE2, TRUE );
	}else
	if( 3 == m_nGrepOutputStyle ){
		::CheckDlgButton( GetHwnd(), IDC_RADIO_OUTPUTSTYLE3, TRUE );
		::EnableWindow( GetItemHwnd( IDC_CHECK_BASE_PATH ), FALSE );
		::EnableWindow( GetItemHwnd( IDC_CHECK_SEP_FOLDER ),FALSE );
	}else{
		::CheckDlgButton( GetHwnd(), IDC_RADIO_OUTPUTSTYLE1, TRUE );
	}

	// From Here Jun. 29, 2001 genta
	// 正規表現ライブラリの差し替えに伴う処理の見直し
	// 処理フロー及び判定条件の見直し。必ず正規表現のチェックと
	// 無関係にCheckRegexpVersionを通過するようにした。
	if( CheckRegexpVersion( GetHwnd(), IDC_STATIC_JRE32VER, false )
		&& m_sSearchOption.bRegularExp){
		/* 英大文字と英小文字を区別する */
		::CheckDlgButton( GetHwnd(), IDC_CHK_REGULAREXP, 1 );
		//	正規表現のときも選択できるように。
//		::CheckDlgButton( GetHwnd(), IDC_CHK_LOHICASE, 1 );
//		::EnableWindow( GetItemHwnd( IDC_CHK_LOHICASE ), FALSE );

		// 2001/06/23 N.Nakatani
		/* 単語単位で探す */
		::EnableWindow( GetItemHwnd( IDC_CHK_WORD ), FALSE );
	}
	else {
		::CheckDlgButton( GetHwnd(), IDC_CHK_REGULAREXP, 0 );
	}
	// To Here Jun. 29, 2001 genta

	if( m_bEnableThisText ){
		::EnableWindow( GetItemHwnd( IDC_CHK_FROMTHISTEXT ), TRUE );
	}else{
		::EnableWindow( GetItemHwnd( IDC_CHK_FROMTHISTEXT ), FALSE );
	}

	CheckDlgButtonBool( GetHwnd(), IDC_CHECK_FILE_ONLY, m_bGrepOutputFileOnly );
	CheckDlgButtonBool( GetHwnd(), IDC_CHECK_BASE_PATH, m_bGrepOutputBaseFolder );
	CheckDlgButtonBool( GetHwnd(), IDC_CHECK_SEP_FOLDER, m_bGrepSeparateFolder );
	CheckDlgButtonBool( GetHwnd(), IDC_CHK_EXCLUDE_FILE_REGEXP, m_bGrepExceptFileRegexp );

	// フォルダーの初期値をカレントフォルダーにする
	::CheckDlgButton( GetHwnd(), IDC_CHK_DEFAULTFOLDER, m_pShareData->m_Common.m_sSearch.m_bGrepDefaultFolder );

	return;
}

/*!
	現在編集中ファイルから検索チェックでの設定
*/
void CDlgGrep::SetDataFromThisText( bool bChecked )
{
	BOOL bEnableControls = TRUE;
	if( bChecked ){
		ApiWrap::DlgItem_GetText(GetHwnd(), IDC_COMBO_FILE, m_szFile, std::size(m_szFile));
		ApiWrap::DlgItem_GetText(GetHwnd(), IDC_COMBO_FOLDER, m_szFolder, std::size(m_szFolder));
		ApiWrap::DlgItem_GetText(GetHwnd(), IDC_COMBO_EXCLUDE_FILE, m_szExcludeFile, std::size(m_szExcludeFile));
		ApiWrap::DlgItem_GetText(GetHwnd(), IDC_COMBO_EXCLUDE_FOLDER, m_szExcludeFolder, std::size(m_szExcludeFolder));

		ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_FILE, LS(STR_DLGGREP_THISDOC) );
		SetGrepFolder( GetItemHwnd(IDC_COMBO_FOLDER), LS(STR_DLGGREP_THISDOC) );
		ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_EXCLUDE_FILE, L"" );
		ApiWrap::DlgItem_SetText( GetHwnd(), IDC_COMBO_EXCLUDE_FOLDER, L"" );
		bEnableControls = FALSE;
	}else{
		std::wstring strFile(m_szFile);
		if (strFile.substr(0, 6) == L":HWND:") {
			wcsncpy_s(m_szFile, std::size(m_szFile), L"*.*", _TRUNCATE);
		}
		ApiWrap::DlgItem_SetText(GetHwnd(), IDC_COMBO_FILE, m_szFile);
		ApiWrap::DlgItem_SetText(GetHwnd(), IDC_COMBO_FOLDER, m_szFolder);
		ApiWrap::DlgItem_SetText(GetHwnd(), IDC_COMBO_EXCLUDE_FILE, m_szExcludeFile);
		ApiWrap::DlgItem_SetText(GetHwnd(), IDC_COMBO_EXCLUDE_FOLDER, m_szExcludeFolder);
	}
	::EnableWindow( GetItemHwnd( IDC_COMBO_FILE ),    bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_COMBO_FOLDER ),  bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_BUTTON_FOLDER ), bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_CHK_SUBFOLDER ), bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_BUTTON_FILEOPENDIR ),    bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_COMBO_EXCLUDE_FILE ),    bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_CHK_EXCLUDE_FILE_REGEXP ), bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_COMBO_EXCLUDE_FOLDER ),  bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_BUTTON_FOLDER_UP ),      bEnableControls );
	::EnableWindow( GetItemHwnd( IDC_BUTTON_CURRENTFOLDER ),  bEnableControls );
	m_bSelectOnceThisText = true;
	return;
}

namespace {

/*!
	入力の確認で戻るとき、ファイル・フォルダー・除外の値を GetData() に入る前の値に戻す

	「編集中のテキストから検索」のチェックを入れたとき、欄の値をこれらに退避している。
	GetData() はこれらを :HWND: などで上書きするので、戻さないと、チェックを外しても元の値が欄に戻らない。
*/
class CGrepDialogPathsRestorer {
public:
	explicit CGrepDialogPathsRestorer( CDlgGrep& dlg ) noexcept
		: m_dlg( dlg )
		, m_szFile( dlg.m_szFile )
		, m_szFolder( dlg.m_szFolder )
		, m_szExcludeFile( dlg.m_szExcludeFile )
		, m_szExcludeFolder( dlg.m_szExcludeFolder )
	{
	}
	CGrepDialogPathsRestorer( const CGrepDialogPathsRestorer& ) = delete;
	CGrepDialogPathsRestorer& operator = ( const CGrepDialogPathsRestorer& ) = delete;
	CGrepDialogPathsRestorer( CGrepDialogPathsRestorer&& ) = delete;
	CGrepDialogPathsRestorer& operator = ( CGrepDialogPathsRestorer&& ) = delete;
	~CGrepDialogPathsRestorer() noexcept
	{
		if( !m_bAccepted ){
			m_dlg.m_szFile = m_szFile;
			m_dlg.m_szFolder = m_szFolder;
			m_dlg.m_szExcludeFile = m_szExcludeFile;
			m_dlg.m_szExcludeFolder = m_szExcludeFolder;
		}
	}

	//! 入力の確認がすべて通った。値を戻さない
	void Accept() noexcept { m_bAccepted = true; }

private:
	CDlgGrep&		m_dlg;
	SFilePathLong	m_szFile;
	SFilePathLong	m_szFolder;
	SFilePathLong	m_szExcludeFile;
	SFilePathLong	m_szExcludeFolder;
	bool			m_bAccepted = false;
};

/*!
	Grep ダイアログの入力を共有設定と履歴に書く。入力の確認がすべて通った後に呼ぶ
*/
void SaveGrepDialogToShareData( const CDlgGrep& dlg, CommonSetting_Search& sSearch )
{
	sSearch.m_nGrepCharSet = dlg.m_nGrepCharSet;			// 文字コード自動判別
	sSearch.m_nGrepOutputLineType = dlg.m_nGrepOutputLineType;	// 行を出力/該当部分/否マッチ行 を出力
	sSearch.m_nGrepOutputStyle = dlg.m_nGrepOutputStyle;	// Grep: 出力形式
	sSearch.m_bGrepOutputFileOnly = dlg.m_bGrepOutputFileOnly;
	sSearch.m_bGrepOutputBaseFolder = dlg.m_bGrepOutputBaseFolder;
	sSearch.m_bGrepSeparateFolder = dlg.m_bGrepSeparateFolder;
	sSearch.m_bGrepExceptFileRegexp = dlg.m_bGrepExceptFileRegexp;

//@@@ 2002.2.2 YAZAKI CShareData.AddToSearchKeyArr()追加に伴う変更
	/* 検索文字列 */
	if( 0 < dlg.m_strText.size() ){
		if( dlg.m_strText.size() < _MAX_PATH ){
			CSearchKeywordManager().AddToSearchKeyArr( dlg.m_strText.c_str() );
			sSearch.m_sSearchOption = dlg.m_sSearchOption;		// 検索オプション
		}
	}else{
		// 2014.07.01 空キーも登録する
		CSearchKeywordManager().AddToSearchKeyArr( L"" );
	}

	// この編集中のテキストから検索する場合、履歴に残さない	Uchi 2008/5/23
	// 2016.03.08 Moca 「このファイルから検索」の場合はサブフォルダー共通設定を更新しない
	if (!dlg.m_bFromThisText) {
		/* 検索ファイル */
		CSearchKeywordManager().AddToGrepFileArr( dlg.m_szFile );

		/* 検索フォルダー */
		CSearchKeywordManager().AddToGrepFolderArr( dlg.m_szFolder );

		/* 除外ファイル */
		CSearchKeywordManager().AddToExcludeFileArr(dlg.m_szExcludeFile);

		/* 除外フォルダー */
		CSearchKeywordManager().AddToExcludeFolderArr(dlg.m_szExcludeFolder);

		// Grep：サブフォルダーも検索
		sSearch.m_bGrepSubFolder = dlg.m_bSubFolder;
	}
}

} // namespace

/*! ダイアログデータの取得
	@retval TRUE  正常
	@retval FALSE 入力エラー
*/
int CDlgGrep::GetData( void )
{
	/* サブフォルダーからも検索する*/
	m_bSubFolder = ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_SUBFOLDER );

	/* この編集中のテキストから検索する */
	m_bFromThisText = ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_FROMTHISTEXT );

	/* 英大文字と英小文字を区別する */
	m_sSearchOption.bLoHiCase = (0!=::IsDlgButtonChecked( GetHwnd(), IDC_CHK_LOHICASE ));

	//2001/06/23 N.Nakatani
	/* 単語単位で検索 */
	m_sSearchOption.bWordOnly = (0!=::IsDlgButtonChecked( GetHwnd(), IDC_CHK_WORD ));

	/* 正規表現 */
	m_sSearchOption.bRegularExp = (0!=::IsDlgButtonChecked( GetHwnd(), IDC_CHK_REGULAREXP ));

	/* 文字コード自動判別 */
//	m_bKanjiCode_AutoDetect = ::IsDlgButtonChecked( GetHwnd(), IDC_CHK_KANJICODEAUTODETECT );

	/* 文字コードセット */
	{
		int		nIdx;
		HWND	hWndCombo = GetItemHwnd( IDC_COMBO_CHARSET );
		nIdx = ApiWrap::Combo_GetCurSel( hWndCombo );
		m_nGrepCharSet = (ECodeType)ApiWrap::Combo_GetItemData( hWndCombo, nIdx );
	}

	/* 行を出力/該当部分/否マッチ行 を出力 */
	if( ::IsDlgButtonChecked( GetHwnd(), IDC_RADIO_OUTPUTLINE ) ){
		m_nGrepOutputLineType = 1;
	}else if( ::IsDlgButtonChecked( GetHwnd(), IDC_RADIO_NOHIT ) ){
		m_nGrepOutputLineType = 2;
	}else{
		m_nGrepOutputLineType = 0;
	}

	/* Grep: 出力形式 */
	if( FALSE != ::IsDlgButtonChecked( GetHwnd(), IDC_RADIO_OUTPUTSTYLE1 ) ){
		m_nGrepOutputStyle = 1;				/* Grep: 出力形式 */
	}
	if( FALSE != ::IsDlgButtonChecked( GetHwnd(), IDC_RADIO_OUTPUTSTYLE2 ) ){
		m_nGrepOutputStyle = 2;				/* Grep: 出力形式 */
	}
	if( FALSE != ::IsDlgButtonChecked( GetHwnd(), IDC_RADIO_OUTPUTSTYLE3 ) ){
		m_nGrepOutputStyle = 3;
	}

	m_bGrepOutputFileOnly = IsDlgButtonCheckedBool( GetHwnd(), IDC_CHECK_FILE_ONLY );
	m_bGrepOutputBaseFolder = IsDlgButtonCheckedBool( GetHwnd(), IDC_CHECK_BASE_PATH );
	m_bGrepSeparateFolder = IsDlgButtonCheckedBool( GetHwnd(), IDC_CHECK_SEP_FOLDER );
	m_bGrepExceptFileRegexp = IsDlgButtonCheckedBool( GetHwnd(), IDC_CHK_EXCLUDE_FILE_REGEXP );

	/* 検索文字列 */
	m_bSetText = ApiWrap::DlgItem_GetText( GetHwnd(), IDC_COMBO_TEXT, m_strText );;

	// 入力の確認で戻るときは、ファイル・フォルダー・除外の値をここでの値に戻す
	CGrepDialogPathsRestorer cPathsRestorer( *this );

	/* 検索ファイル */
	ApiWrap::DlgItem_GetText( GetHwnd(), IDC_COMBO_FILE, m_szFile, std::size(m_szFile) );
	bool bFromThisText = IsDlgButtonCheckedBool(GetHwnd(), IDC_CHK_FROMTHISTEXT);
	if( bFromThisText ){
		WCHAR szHwnd[_MAX_PATH];
#ifdef _WIN64
		auto_sprintf(szHwnd, L":HWND:%016I64x", ::GetParent(GetHwnd()));
#else
		auto_sprintf(szHwnd, L":HWND:%08x", ::GetParent(GetHwnd()));
#endif
		m_szFile = szHwnd;
	}else{
		std::wstring strFile(m_szFile);
		if (strFile.substr(0, 6) == L":HWND:") {
			ErrorMessage(GetHwnd(), LS(STR_DLGGREP_THISDOC_ERROR));
			return FALSE;
		}
	}
	/* 検索フォルダー */
	ApiWrap::DlgItem_GetText( GetHwnd(), IDC_COMBO_FOLDER, m_szFolder, std::size(m_szFolder) );
	/* 除外ファイル */
	ApiWrap::DlgItem_GetText( GetHwnd(), IDC_COMBO_EXCLUDE_FILE, m_szExcludeFile, std::size(m_szExcludeFile));
	/* 除外フォルダー */
	ApiWrap::DlgItem_GetText( GetHwnd(), IDC_COMBO_EXCLUDE_FOLDER, m_szExcludeFolder, std::size(m_szExcludeFolder));

	// 引用符の閉じ忘れがあると、後ろに連結する除外パターンまで引用符の中に入ってしまう
	if( CGrepEnumKeys::HasUnclosedQuote( m_szFile )
	 || CGrepEnumKeys::HasUnclosedQuote( m_szExcludeFile )
	 || CGrepEnumKeys::HasUnclosedQuote( m_szExcludeFolder ) ){
		WarningMessage(	GetHwnd(), LS(STR_DLGGREP_QUOTE_ERROR) );
		return FALSE;
	}

	{
		// 除外ファイル・除外フォルダーの欄も、Grep の実行時(CGrepAgent::DoGrep())と同じく、まとめた形で確かめる
		CGrepEnumKeys enumKeys;
		const int nErrorNo = enumKeys.SetFileKeys( GetPackedGFileString().GetStringPtr(), m_bGrepExceptFileRegexp );
		if( 1 == nErrorNo ){
			WarningMessage(	GetHwnd(), LS(STR_DLGGREP2) );
			return FALSE;
		}else if( nErrorNo == 2 ){
			WarningMessage(	GetHwnd(), LS(STR_DLGGREP3) );
			return FALSE;
		}
	}
	/* この編集中のテキストから検索する */
	if( m_szFile[0] == L'\0' ){
		//	Jun. 16, 2003 Moca
		//	検索パターンが指定されていない場合のメッセージ表示をやめ、
		//	「*.*」が指定されたものと見なす．
		wcscpy( m_szFile, L"*.*" );
	}
	if( m_szFolder[0] == L'\0' ){
		WarningMessage(	GetHwnd(), LS(STR_DLGGREP4) );
		return FALSE;
	}

	if( bFromThisText ){
		m_szFolder[0] = L'\0';
	}else{
		//カレントディレクトリを保存。このブロックから抜けるときに自動でカレントディレクトリは復元される。
		CCurrentDirectoryBackupPoint cCurDirBackup;

		// 2011.11.24 Moca 複数フォルダー指定
		std::vector<std::wstring> vPaths;
		CGrepAgent::CreateFolders( m_szFolder, vPaths );
		int nFolderLen = 0;
		const int nMaxPath = MAX_GREP_PATH;
		WCHAR szFolder[nMaxPath];
		szFolder[0] = L'\0';
		for( int i = 0 ; i < (int)vPaths.size(); i ++ ){
			// 相対パス→絶対パス
			if( !::SetCurrentDirectory( vPaths[i].c_str() ) ){
				WarningMessage(	GetHwnd(), LS(STR_DLGGREP5) );
				return FALSE;
			}
			WCHAR szFolderItem[nMaxPath];
			::GetCurrentDirectory( nMaxPath, szFolderItem );
			// ;がフォルダー名に含まれていたら""で囲う
			if( wcschr( szFolderItem, L';' ) ){
				szFolderItem[0] = L'"';
				::GetCurrentDirectory( nMaxPath, szFolderItem + 1 );
				wcscat(szFolderItem, L"\"");
			}
			auto nFolderItemLen = int(wcslen(szFolderItem));
			if( nMaxPath < nFolderLen + nFolderItemLen + 1 ){
				WarningMessage(	GetHwnd(), LS(STR_DLGGREP6) );
				return FALSE;
			}
			if( i ){
				wcscat( szFolder, L";" );
			}
			wcscat( szFolder, szFolderItem );
			// つないだ長さに、次のフォルダーの前に入れる ; の 1 文字を足しておく(上の確認で、つないだ後の長さを見るため)
			nFolderLen += nFolderItemLen + 1;
		}
		wcscpy( m_szFolder, szFolder );
	}

	/* 検索文字列 */
	if( 0 < m_strText.size() ){
		// From Here Jun. 26, 2001 genta
		//	正規表現ライブラリの差し替えに伴う処理の見直し
		int nFlag = 0;
		nFlag |= m_sSearchOption.bLoHiCase ? 0x01 : 0x00;
		if( m_sSearchOption.bRegularExp  && !CheckRegexpSyntax( m_strText.c_str(), GetHwnd(), true, nFlag) ){
			return FALSE;
		}
		// To Here Jun. 26, 2001 genta 正規表現ライブラリ差し替え
	}

	// 入力の確認がすべて通った。共有設定と履歴に書くのは、ここまで来てからにする
	cPathsRestorer.Accept();
	SaveGrepDialogToShareData( *this, m_pShareData->m_Common.m_sSearch );

	return TRUE;
}

//@@@ 2002.01.18 add start
LPVOID CDlgGrep::GetHelpIdTable(void)
{
	return (LPVOID)p_helpids;
}
//@@@ 2002.01.18 add end

static void SetGrepFolder( HWND hwndCtrl, LPCWSTR folder )
{
	if( wcschr( folder, L';') ){
		std::wstring strQuoteFolder;
		strQuoteFolder = std::wstring(L"\"") + folder + std::wstring(L"\"");
		::SetWindowText( hwndCtrl, strQuoteFolder.c_str() );
	}else{
		::SetWindowText( hwndCtrl, folder );
	}
}

/*!
	フォルダーを ; でつないで、フォルダー欄に設定する。; を含むフォルダーは "" で囲う

	@param[in]	hwndCtrl	フォルダー欄
	@param[in]	vPaths		フォルダーの一覧
	@note つないだ結果がフォルダー欄(MAX_GREP_PATH 文字)に収まらないときは、フォルダー欄を変えない
*/
static void SetJoinedGrepFolders( HWND hwndCtrl, const std::vector<std::wstring>& vPaths )
{
	std::wstring strFolders;
	for( size_t i = 0; i < vPaths.size(); i++ ){
		const std::wstring& strPath = vPaths[i];
		if( 0 < i ){
			strFolders += L';';
		}
		if( strPath.find( L';' ) != std::wstring::npos ){
			strFolders += L'"';
			strFolders += strPath;
			strFolders += L'"';
		}else{
			strFolders += strPath;
		}
	}
	if( strFolders.length() < size_t(MAX_GREP_PATH) ){
		::SetWindowText( hwndCtrl, strFolders.c_str() );
	}
}
