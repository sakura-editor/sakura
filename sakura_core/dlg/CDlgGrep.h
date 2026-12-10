/*!	@file
	@brief GREPダイアログボックス

	@author Norio Nakatani
	@date 1998.09/07  新規作成
	@date 1999.12/05 再作成
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2002, Moca
	Copyright (C) 2018-2026, Sakura Editor Organization

	This source code is designed for sakura editor.
	Please contact the copyright holder to use this code for other purpose.
*/
#ifndef SAKURA_CDLGGREP_01A0D5CB_326B_4C56_A527_C811F84FD8D8_H_
#define SAKURA_CDLGGREP_01A0D5CB_326B_4C56_A527_C811F84FD8D8_H_
#pragma once

#include "dlg/CDialog.h"
#include "util/window.h"
#include "recent/CRecentSearch.h"
#include "recent/CRecentGrepFile.h"
#include "recent/CRecentGrepFolder.h"
#include "recent/CRecentExcludeFile.h"
#include "recent/CRecentExcludeFolder.h"

struct GrepInfo;

#define DEFAULT_EXCLUDE_FILE_PATTERN    L"*.msi;*.exe;*.obj;*.pdb;*.ilk;*.res;*.pch;*.iobj;*.ipdb"
#define DEFAULT_EXCLUDE_FOLDER_PATTERN  L".git;.svn;.vs"

//! GREPダイアログボックス
class CDlgGrep : public CDialog
{
public:
	/*
	||  Constructors
	*/
	CDlgGrep();
	/*
	||  Attributes & Operations
	*/
	CNativeW GetPackedGFileString() const;	//!< 除外ファイル、除外フォルダーの設定を "-GFILE=" の設定に pack する
	//! ダイアログの設定内容から Grep 実行の入力一式を作る
	virtual GrepInfo MakeGrepInfo() const;
	BOOL OnCbnDropDown( HWND hwndCtl, int wID ) override;
	int DoModal( HINSTANCE, HWND, const WCHAR* );	/* モーダルダイアログの表示 */
	//! 次の DoModal() だけ、検索の条件を共有設定ではなく gi の値で始める
	void SetInitialOptions( const GrepInfo& gi );
//	HWND DoModeless( HINSTANCE, HWND, const char* );	/* モードレスダイアログの表示 */

	bool		m_bEnableThisText;
	bool		m_bSelectOnceThisText;
	BOOL		m_bSubFolder;/*!< サブフォルダーからも検索する */
	BOOL		m_bFromThisText;/*!< この編集中のテキストから検索する */

	SSearchOption	m_sSearchOption;	//!< 検索オプション

	ECodeType	m_nGrepCharSet;			/*!< 文字コードセット */
	int			m_nGrepOutputStyle;		/*!< Grep: 出力形式 */
	int			m_nGrepOutputLineType;		//!< 結果出力：行を出力/該当部分/否マッチ行
	bool		m_bGrepOutputFileOnly;		/*!< ファイル毎最初のみ検索 */
	bool		m_bGrepOutputBaseFolder;	/*!< ベースフォルダー表示 */
	bool		m_bGrepSeparateFolder;		/*!< フォルダー毎に表示 */
	bool		m_bGrepExceptFileRegexp = false;	/*!< 除外ファイルを正規表現で指定 */

	std::wstring	m_strText;				/*!< 検索文字列 */
	bool			m_bSetText;				//!< 検索文字列を設定したか
	SFilePathLong	m_szFile;				//!< 検索ファイル
	SFilePathLong	m_szFolder;				//!< 検索フォルダー
	SFilePathLong	m_szExcludeFile;		//!< 除外ファイル
	SFilePathLong	m_szExcludeFolder;		//!< 除外フォルダー
	SFilePath	m_szCurrentFilePath;
protected:
	CRecentSearch			m_cRecentSearch;
	CRecentGrepFile			m_cRecentGrepFile;
	CRecentGrepFolder		m_cRecentGrepFolder;
	CRecentExcludeFile		m_cRecentExcludeFile;
	CRecentExcludeFolder	m_cRecentExcludeFolder;

	std::vector<CFontAutoDeleter>	m_cFontDeleters;

	bool	m_bSetOptions = false;	//!< SetInitialOptions() で検索の条件を設定したか(次の DoModal() で使い、戻す)

	/*
	||  実装ヘルパ関数
	*/
	BOOL OnInitDialog(HWND hwndDlg, WPARAM wParam, LPARAM lParam) override;
	BOOL OnDestroy() override;
	BOOL OnBnClicked(int wID) override;
	LPVOID GetHelpIdTable(void) override;	//@@@ 2002.01.18 add

	void SetData( void ) override;	/* ダイアログデータの設定 */
	int GetData( void ) override;	/* ダイアログデータの取得 */
	void SetDataFromThisText(bool bChecked);	/* 現在編集中ファイルから検索チェックでの設定 */
	static LRESULT CALLBACK OnFolderProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
};
#endif /* SAKURA_CDLGGREP_01A0D5CB_326B_4C56_A527_C811F84FD8D8_H_ */
