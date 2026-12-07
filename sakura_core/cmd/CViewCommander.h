/*! @file */
/*
	Copyright (C) 2008, kobake
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#ifndef SAKURA_CVIEWCOMMANDER_2790DAD1_148B_4DC5_8BCB_A2CE3D595F50_H_
#define SAKURA_CVIEWCOMMANDER_2790DAD1_148B_4DC5_8BCB_A2CE3D595F50_H_
#pragma once

#include "basis/CEol.h"
#include "cmd/ECopyAndPasteMode.hpp"
#include "env/DLLSHAREDATA.h"
#include "types/CType.h"
#include "util/MessageBoxF.h"

#include <string_view>

class CEditView;
enum EFunctionCode;
class CEditDoc;
struct DLLSHAREDATA;
class COpeBlk;
class CCaret;
class CEditWnd;
class CColorStrategy;
class CColorStrategyPool;
class CSMacroMgr;
class CStringRef;
class CDocLineMgr;

class CViewCommander{
public:
	explicit CViewCommander(CEditView* pEditView);

public:
	//外部依存
	CEditDoc* GetDocument();
	CEditWnd* GetEditWindow();
	HWND GetMainWindow();
	COpeBlk* GetOpeBlk();
	void SetOpeBlk(COpeBlk* p);
	CLayoutRange& GetSelect();
	CCaret& GetCaret();

	HWND GetCommanderViewHwnd(HWND hWnd) const;

private:
	CEditView*		m_pCommanderView;
	CSMacroMgr*		m_pcSMacroMgr;

public:
	/* キーリピート状態 */
	int				m_bPrevCommand = 0;

private:
	enum EIndentType {
		INDENT_NONE,
		INDENT_TAB,
		INDENT_SPACE
	};

	// -- -- -- -- 以下、コマンド処理関数群 -- -- -- -- //
public:
	/*!
	 * @brief コマンドが現在利用できない状態か調べる
	 */
	bool IsCommandUnavailable(
		EFunctionCode	nCommand
	) const;

	BOOL HandleCommand(
		EFunctionCode	nCommand,
		bool			bRedraw,
		LPARAM			lparam1,
		LPARAM			lparam2,
		LPARAM			lparam3,
		LPARAM			lparam4
	);

	/* ファイル操作系 */
	void Command_FILENEW( void );				/* 新規作成 */
	void Command_FILENEW_NEWWINDOW( void );		/* 新規作成（タブで開く版） */
	/* ファイルを開く */
	// Oct. 2, 2001 genta マクロ用に機能拡張
	// Mar. 30, 2003 genta 引数追加
	void Command_FILEOPEN(
		const WCHAR*	filename		= nullptr,
		ECodeType		nCharCode		= CODE_AUTODETECT,
		bool			bViewMode	= false,
		const WCHAR*	defaultName		= nullptr
	);

	/* 上書き保存 */ // Feb. 28, 2004 genta 引数追加, Jan. 24, 2005 genta 引数追加
	bool Command_FILESAVE( bool warnbeep = true, bool askname = true );
	bool Command_FILESAVEAS_DIALOG(const WCHAR*, ECodeType, EEolType);		/* 名前を付けて保存 */
	BOOL Command_FILESAVEAS( const WCHAR* filename, EEolType eEolType);	/* 名前を付けて保存 */
	BOOL Command_FILESAVEALL( void );					/* 全て上書き保存 */ // Jan. 23, 2005 genta
	void Command_FILECLOSE( void );						/* 開じて(無題) */	//Oct. 17, 2000 jepro 「ファイルを閉じる」というキャプションを変更
	/* 閉じて開く*/
	// Mar. 30, 2003 genta 引数追加
	void Command_FILECLOSE_OPEN( LPCWSTR filename = nullptr,
		ECodeType nCharCode = CODE_AUTODETECT, bool bViewMode = false );

	void Command_FILE_REOPEN( ECodeType nCharCode, bool bNoConfirm );		/* 再オープン */	//Dec. 4, 2002 genta 引数追加

	void Command_PRINT( void );					/* 印刷*/
	void Command_PRINT_PREVIEW( void );			/* 印刷プレビュー*/
	void Command_PRINT_PAGESETUP( void );		/* 印刷ページ設定 */	//Sept. 14, 2000 jepro 「印刷のページレイアウトの設定」から変更
	BOOL Command_OPEN_HfromtoC(BOOL bCheckOnly);			/* 同名のC/C++ヘッダー(ソース)を開く */	//Feb. 7, 2001 JEPRO 追加
	BOOL Command_OPEN_HHPP( BOOL bCheckOnly, BOOL bBeepWhenMiss );				/* 同名のC/C++ヘッダーファイルを開く */	//Feb. 9, 2001 jepro「.cまたは.cppと同名の.hを開く」から変更
	BOOL Command_OPEN_CCPP( BOOL bCheckOnly, BOOL bBeepWhenMiss );				/* 同名のC/C++ソースファイルを開く */	//Feb. 9, 2001 jepro「.hと同名の.c(なければ.cpp)を開く」から変更
	void Command_ACTIVATE_SQLPLUS( void );		/* Oracle SQL*Plusをアクティブ表示 */
	void Command_PLSQL_COMPILE_ON_SQLPLUS( void );/* Oracle SQL*Plusで実行 */
	void Command_BROWSE( void );				/* ブラウズ */
	void Command_VIEWMODE( void );				/* ビューモード */
	void Command_PROPERTY_FILE( void );			/* ファイルのプロパティ */
	void Command_OPEN_FOLDER_IN_EXPLORER( void );	/* ファイルの場所を開く */
	void Command_OPEN_COMMAND_PROMPT( BOOL isAdmin );	/* コマンドプロンプトを開く */
	void Command_OPEN_POWERSHELL( BOOL isAdmin );	/* PowerShellを開く */
	void Command_PROFILEMGR( void );			// プロファイルマネージャ
	void Command_EXITALLEDITORS( void );		/* 編集の全終了 */	// 2007.02.13 ryoji 追加
	void Command_EXITALL( void );				/* サクラエディタの全終了 */	//Dec. 27, 2000 JEPRO 追加
	BOOL Command_PUTFILE(LPCWSTR filename, ECodeType nCharCode, int nFlgOpt);	/* 作業中ファイルの一時出力 maru 2006.12.10 */
	BOOL Command_INSFILE(LPCWSTR filename, ECodeType nCharCode, int nFlgOpt);	/* キャレット位置にファイル挿入 maru 2006.12.10 */

	/* 編集系 */
	void Command_WCHAR(wchar_t wcChar, bool bConvertEOL = true );			/* 文字入力 */ //2007.09.02 kobake Command_CHAR(char)→Command_WCHAR(wchar_t)に変更
	void Command_IME_CHAR(WORD wChar);			/* 全角文字入力 */
	void Command_UNDO( void );				/* 元に戻す(Undo) */
	void Command_REDO( void );				/* やり直し(Redo) */
	void Command_DELETE( void );			/* カーソル位置または選択エリアを削除 */
	void Command_DELETE_BACK( void );		/* カーソル前を削除 */
	void Command_WordDeleteToStart( void );	/* 単語の左端まで削除 */
	void Command_WordDeleteToEnd( void );	/* 単語の右端まで削除 */
	void Command_WordCut( void );			/* 単語切り取り */
	void Command_WordDelete( void );		/* 単語削除 */
	void Command_LineCutToStart( void );	//行頭まで切り取り(改行単位)
	void Command_LineCutToEnd( void );		//行末まで切り取り(改行単位)
	void Command_LineDeleteToStart( void );	/* 行頭まで削除(改行単位) */
	void Command_LineDeleteToEnd( void );  	//行末まで削除(改行単位)
	void Command_CUT_LINE( void );			/* 行切り取り(折り返し単位) */
	void Command_DELETE_LINE( void );		/* 行削除(折り返し単位) */
	void Command_DUPLICATELINE( void );		/* 行の二重化(折り返し単位) */
	void Command_MOVELINE( bool bUp );		/* 行を上下に移動(改行単位) */
	void Command_INDENT( wchar_t cChar, EIndentType = INDENT_NONE ); /* インデント ver 1 */
// From Here 2001.12.03 hor
//	void Command_INDENT( const char*, int );/* インデント ver0 */
	void Command_INDENT(const wchar_t* pData, CLogicInt nDataLen, EIndentType = INDENT_NONE );/* インデント ver0 */
// To Here 2001.12.03 hor
	void Command_UNINDENT( wchar_t wcChar );	/* 逆インデント */
//	void Command_WORDSREFERENCE( void );	/* 単語リファレンス */
	void Command_TRIM(BOOL bLeft);				// 2001.12.03 hor
	void Command_SORT(BOOL bAsc);				// 2001.12.06 hor
	void Command_MERGE(void);				// 2001.12.06 hor
	void Command_Reconvert(void);			/* メニューからの再変換対応 minfu 2002.04.09 */

	/* カーソル移動系 */
	//	Oct. 24, 2001 genta 機能拡張のため引数追加
	void Command_MOVECURSOR(CLogicPoint pos, int option);
	void Command_MOVECURSORLAYOUT(CLayoutPoint pos, int option);
	int Command_UP( bool bSelect, bool bRepeat, LPARAM lparam1 = 0 );			/* カーソル上移動 */
	int Command_DOWN( bool bSelect, bool bRepeat );			/* カーソル下移動 */
	int  Command_LEFT(bool bSelect, bool bRepeat);			/* カーソル左移動 */
	void Command_RIGHT( bool bSelect, bool bIgnoreCurrentSelection, bool bRepeat );	/* カーソル右移動 */
	void Command_UP2( bool bSelect );				/* カーソル上移動（２行づつ） */
	void Command_DOWN2( bool bSelect );				/* カーソル下移動（２行づつ） */
	void Command_WORDLEFT( bool bSelect );			/* 単語の左端に移動 */
	void Command_WORDRIGHT( bool bSelect );			/* 単語の右端に移動 */
	//	Oct. 29, 2001 genta マクロ向け機能拡張
	void Command_GOLINETOP( bool bSelect, LPARAM lparam );	/* 行頭に移動（折り返し単位） */
	void Command_GOLINEEND(bool bSelect, int bIgnoreCurrentSelection, LPARAM nOption);		/* 行末に移動（折り返し単位） */
//	void Command_ROLLDOWN( int );			/* スクロールダウン */
//	void Command_ROLLUP( int );				/* スクロールアップ */
	void Command_HalfPageUp( bool bSelect, CLayoutYInt );			//半ページアップ	//Oct. 6, 2000 JEPRO 名称をPC-AT互換機系に変更(ROLL→PAGE) //Oct. 10, 2000 JEPRO 名称変更
	void Command_HalfPageDown( bool bSelect, CLayoutYInt );		//半ページダウン	//Oct. 6, 2000 JEPRO 名称をPC-AT互換機系に変更(ROLL→PAGE) //Oct. 10, 2000 JEPRO 名称変更
	void Command_1PageUp( bool bSelect, CLayoutYInt );			//１ページアップ	//Oct. 10, 2000 JEPRO 従来のページアップを半ページアップと名称変更し１ページアップを追加
	void Command_1PageDown( bool bSelect, CLayoutYInt );			//１ページダウン	//Oct. 10, 2000 JEPRO 従来のページダウンを半ページダウンと名称変更し１ページダウンを追加
	void Command_GOFILETOP( bool bSelect );			/* ファイルの先頭に移動 */
	void Command_GOFILEEND( bool bSelect );			/* ファイルの最後に移動 */
	void Command_CURLINECENTER( void );		/* カーソル行をウィンドウ中央へ */
	void Command_CURLINETOP( void );		/* カーソル行をウィンドウ上部へ */
	void Command_CURLINEBOTTOM( void );		/* カーソル行をウィンドウ下部へ */
	void Command_JUMPHIST_PREV(void);		// 移動履歴: 前へ
	void Command_JUMPHIST_NEXT(void);		// 移動履歴: 次へ
	void Command_JUMPHIST_SET(void);		// 現在位置を移動履歴に登録
	void Command_WndScrollDown(void);		// テキストを１行下へスクロール	// 2001/06/20 asa-o
	void Command_WndScrollUp(void);			// テキストを１行上へスクロール	// 2001/06/20 asa-o
	void Command_GONEXTPARAGRAPH( bool bSelect );	// 次の段落へ進む
	void Command_GOPREVPARAGRAPH( bool bSelect );	// 前の段落へ戻る
	void Command_AUTOSCROLL();		// オートスクロール
	void Command_WHEELUP(LPARAM zDelta);
	void Command_WHEELDOWN(LPARAM zDelta);
	void Command_WHEELLEFT(LPARAM zDelta);
	void Command_WHEELRIGHT(LPARAM zDelta);
	void Command_WHEELPAGEUP(LPARAM zDelta);
	void Command_WHEELPAGEDOWN(LPARAM zDelta);
	void Command_WHEELPAGELEFT(LPARAM zDelta);
	void Command_WHEELPAGERIGHT(LPARAM zDelta);
	void Command_MODIFYLINE_NEXT( bool bSelect );	// 次の変更行へ
	void Command_MODIFYLINE_PREV( bool bSelect );	// 前の変更行へ

	/* 選択系 */
	bool Command_SELECTWORD( CLayoutPoint* pptCaretPos = nullptr );		/* 現在位置の単語選択 */
	void Command_SELECTALL( void );			/* すべて選択 */
	void Command_SELECTLINE(LPARAM lparam1);	/* 1行選択 */	// 2007.10.13 nasukoji
	void Command_BEGIN_SELECT( void );		/* 範囲選択開始 */

	/* 矩形選択系 */
//	void Command_BOXSELECTALL( void );		/* 矩形ですべて選択 */
	void Command_BEGIN_BOXSELECT( bool bSelectingLock = false );	/* 矩形範囲選択開始 */
//	int Command_UP_BOX( BOOL );				/* (矩形選択)カーソル上移動 */

	/* クリップボード系 */
	void Command_CUT(LPARAM option = 0);						/* 切り取り（選択範囲をクリップボードにコピーして削除）*/
	bool Command_COPY(LPARAM option, std::optional<EEolType> optNewEol = std::nullopt);
	void Command_PASTE( int option );						/* 貼り付け（クリップボードから貼り付け）*/

	//<< 2002/03/29 Azumaiya
	/* 矩形貼り付け（引数渡しでの張り付け）*/
	void Command_PASTEBOX( const wchar_t *szPaste, size_t nPasteSize );
	//>> 2002/03/29 Azumaiya
	void Command_INSBOXTEXT(const wchar_t *pszPaste, int nPasteSize); // 矩形貼り付け

	/*!
	 * @brief テキストを貼り付け
	 *
	 * 現在のキャレット位置に指定したテキストを挿入します。
	 * Windows標準 EM_REPLACESEL に相当します。
	 */
	void Command_INSTEXT(
		bool bRedraw,										//!< [in] 再描画するかどうか。🌟常にtrueとすべきです。
		const wchar_t* pszText,								//!< [in] 貼り付ける文字列。
		ptrdiff_t nTextLen,									//!< [in] pszTextの長さ。-1を指定すると、pszTextをNUL終端文字列とみなして長さを自動計算する。🌟自動計算の仕様はそのうち削除します。
		bool bNoWaitCursor [[maybe_unused]],				//!< [in] 🌟そのうち削除します。
		bool bLinePaste = false,							//!< [in, opt] ラインモード貼り付け。🌟そのうち削除します。
		bool bFastMode = false,								//!< [in, opt] 高速モード🌟そのうち削除します。
		const CLogicRange*	psDelRangeLogicFast = nullptr	//!< [out, opt] 高速モードのときの削除範囲ロジック単位。🌟そのうち削除します。
	);

	void Command_ADDTAIL(const wchar_t* pszData, size_t cchData);
	void Command_COPYFILENAME( void );				/* このファイル名をクリップボードにコピー */ //2002/2/3 aroka
	void Command_COPYPATH( void );					/* このファイルのパス名をクリップボードにコピー */
	void Command_COPYDIRPATH( void );				/* このファイルのフォルダー名をクリップボードにコピー */
	void Command_COPYTAG( void );					/* このファイルのパス名とカーソル位置をコピー */
	void Command_COPYLINES( void );					/* 選択範囲内全行コピー */
	void Command_COPYLINESASPASSAGE( void );		/* 選択範囲内全行引用符付きコピー */
	void Command_COPYLINESWITHLINENUMBER( void );	/* 選択範囲内全行行番号付きコピー */
	void Command_COPY_COLOR_HTML(bool bLineNumber = false);	//選択範囲内全行行番号付きコピー
	void Command_COPY_COLOR_HTML_LINENUMBER( void );		//選択範囲内色付きHTMLコピー
	CColorStrategy* GetColorStrategyHTML(const CStringRef&	cStringLine, int iLogic, const CColorStrategyPool*	pool, CColorStrategy**	ppStrategy, CColorStrategy** pStrategyFound, bool& bChange);
	void Command_CREATEKEYBINDLIST( void );			// キー割り当て一覧をコピー //Sept. 15, 2000 JEPRO	Command_の作り方がわからないので殺してある

	/* 挿入系 */
	void Command_INS_DATE( void );	//日付挿入
	void Command_INS_TIME( void );	//時刻挿入
	void Command_CtrlCode_Dialog(void);		/* コントロールコードの入力(ダイアログ) */	//@@@ 2002.06.02 MIK
	void Command_INS_FILE_USED_RECENTLY( void );	//最近使ったファイル挿入
	void Command_INS_FOLDER_USED_RECENTLY( void );	//最近使ったフォルダー挿入

	/* 変換系 */
	void Command_TOLOWER( void );				/* 小文字 */
	void Command_TOUPPER( void );				/* 大文字 */
	void Command_TOZENKAKUKATA( void );			/* 半角＋全ひら→全角・カタカナ */	//Sept. 17, 2000 jepro 説明を「半角→全角カタカナ」から変更
	void Command_TOZENKAKUHIRA( void );			/* 半角＋全カタ→全角・ひらがな */	//Sept. 17, 2000 jepro 説明を「半角→全角ひらがな」から変更
	void Command_TOHANKAKU( void );				/* 全角→半角 */
	void Command_TOHANKATA( void );				/* 全角カタカナ→半角カタカナ */	//Aug. 29, 2002 ai
	void Command_TOZENEI( void );				/* 半角英数→全角英数 */ //July. 30, 2001 Misaka
	void Command_TOHANEI( void );				/* 全角英数→半角英数 */ //@@@ 2002.2.11 YAZAKI
	void Command_HANKATATOZENKAKUKATA( void );	/* 半角カタカナ→全角カタカナ */
	void Command_HANKATATOZENKAKUHIRA( void );	/* 半角カタカナ→全角ひらがな */
	void Command_TABTOSPACE( void );			/* TAB→空白 */
	void Command_SPACETOTAB( void );			/* 空白→TAB */  //---- Stonee, 2001/05/27
	void Command_CODECNV_AUTO2SJIS( void );		/* 自動判別→SJISコード変換 */
	void Command_CODECNV_EMAIL( void );			/* E-Mail(JIS→SJIS)コード変換 */
	void Command_CODECNV_EUC2SJIS( void );		/* EUC→SJISコード変換 */
	void Command_CODECNV_UNICODE2SJIS( void );	/* Unicode→SJISコード変換 */
	void Command_CODECNV_UNICODEBE2SJIS( void );	/* UnicodeBE→SJISコード変換 */
	void Command_CODECNV_UTF82SJIS( void );		/* UTF-8→SJISコード変換 */
	void Command_CODECNV_UTF72SJIS( void );		/* UTF-7→SJISコード変換 */
	void Command_CODECNV_SJIS2JIS( void );		/* SJIS→JISコード変換 */
	void Command_CODECNV_SJIS2EUC( void );		/* SJIS→EUCコード変換 */
	void Command_CODECNV_SJIS2UTF8( void );		/* SJIS→UTF-8コード変換 */
	void Command_CODECNV_SJIS2UTF7( void );		/* SJIS→UTF-7コード変換 */
	void Command_BASE64DECODE( void );			/* Base64デコードして保存 */
	void Command_UUDECODE( void );				/* uudecodeして保存 */	//Oct. 17, 2000 jepro 説明を「選択部分をUUENCODEデコード」から変更

	/* 検索系 */
	void Command_SEARCH_BOX( void );					/* 検索(ボックス) */	// 2006.06.04 yukihane
	void Command_SEARCH_DIALOG( void );					/* 検索(単語検索ダイアログ) */
	void Command_SEARCH_NEXT(bool bChangeCurRegexp, bool bRedraw, bool bReplaceAll, HWND hwndParent, const WCHAR* pszNotFoundMessage, CLogicRange*	pcSelectLogic = nullptr); /* 次を検索 */
	void Command_SEARCH_PREV(bool bReDraw, HWND hwndParent);		/* 前を検索 */
	void Command_REPLACE_DIALOG( void );				/* 置換(置換ダイアログ) */
	void Command_REPLACE( HWND hwndParent );			/* 置換(実行) 2002/04/08 YAZAKI 親ウィンドウを指定するように変更 */
	void Command_REPLACE_ALL();							/* すべて置換(実行) */
	void Command_SEARCH_CLEARMARK( void );				/* 検索マークのクリア */
	void Command_JUMP_SRCHSTARTPOS( void );				/* 検索開始位置へ戻る */	// 02/06/26 ai

	void Command_GREP_DIALOG( void );					/* Grepダイアログの表示 */
	void Command_GREP( void );							/* Grep */
	void Command_GREP_REPLACE_DLG( void );				/* Grep置換ダイアログの表示 */
	void Command_GREP_REPLACE( void );					/* Grep置換 */
	void Command_JUMP_DIALOG( void );					/* 指定行ヘジャンプダイアログの表示 */
	void Command_JUMP( void );							/* 指定行ヘジャンプ */
// From Here 2001.12.03 hor
	BOOL Command_FUNCLIST( int nAction, EOutlineType nOutlineType );	/* アウトライン解析 */ // 20060201 aroka
// To Here 2001.12.03 hor
	// Apr. 03, 2003 genta 引数追加
	bool Command_TAGJUMP( bool bClose = false );		/* タグジャンプ機能 */
	bool Command_TagJumpNoMessage( bool bClose );		// タグジャンプ機能(メッセージ通知なし)
	void Command_TAGJUMPBACK( void );					/* タグジャンプバック機能 */
	bool Command_TagJumpByTagsFileMsg(bool bMsg);				//ダイレクトタグジャンプ(通知つき)
	bool Command_TagJumpByTagsFile(bool bClose);				//ダイレクトタグジャンプ	//@@@ 2003.04.13 MIK

	bool Command_TagsMake( void );						//タグファイルの作成	//@@@ 2003.04.13 MIK
	bool Command_TagJumpByTagsFileKeyword( const wchar_t* keyword );	//	@@ 2005.03.31 MIK
	void Command_COMPARE( void );						/* ファイル内容比較 */
	void Command_Diff_Dialog( void );					/* DIFF差分表示ダイアログ */	//@@@ 2002.05.25 MIK
	void Command_Diff( const WCHAR* szTmpFile2, int nFlgOpt );	/* DIFF差分表示 */	//@@@ 2002.05.25 MIK	// 2005.10.03 maru
	void Command_Diff_Next( void );						/* 次の差分へ */	//@@@ 2002.05.25 MIK
	void Command_Diff_Prev( void );						/* 前の差分へ */	//@@@ 2002.05.25 MIK
	void Command_Diff_Reset( void );					/* 差分の全解除 */	//@@@ 2002.05.25 MIK
	void Command_BRACKETPAIR( void );					/* 対括弧の検索 */
// From Here 2001.12.03 hor
	void Command_BOOKMARK_SET( void );					/* ブックマーク設定・解除 */
	void Command_BOOKMARK_NEXT( void );					/* 次のブックマークへ */
	void Command_BOOKMARK_PREV( void );					/* 前のブックマークへ */
	void Command_BOOKMARK_RESET( void );				/* ブックマークの全解除 */
// To Here 2001.12.03 hor
	void Command_BOOKMARK_PATTERN( void );				// 2002.01.16 hor 指定パターンに一致する行をマーク
	void Command_FUNCLIST_NEXT( void );					// 次の関数リストマーク	2014.01.05
	void Command_FUNCLIST_PREV( void );					// 前の関数リストマーク	2014.01.05

	/* モード切り替え系 */
	void Command_CHGMOD_INS( void );	/* 挿入／上書きモード切り替え */
	void Command_CHG_CHARSET(ECodeType	eCharSet, bool bBom); /* 文字コードセット指定 */	// 2010/6/15 Uchi
	void Command_CHGMOD_EOL(EEolType e);	/* 入力する改行コードを設定 2003.06.23 moca */
	void Command_CANCEL_MODE( int whereCursorIs = 0 );	/* 各種モードの取り消し */

	/* 設定系 */
	void Command_SHOWTOOLBAR( void );		/* ツールバーの表示/非表示 */
	void Command_SHOWFUNCKEY( void );		/* ファンクションキーの表示/非表示 */
	void Command_SHOWTAB( void );			/* タブの表示/非表示 */	//@@@ 2003.06.10 MIK
	void Command_SHOWSTATUSBAR( void );		/* ステータスバーの表示/非表示 */
	void Command_SHOWMINIMAP( void );		// ミニマップの表示/非表示
	void Command_TYPE_LIST( void );			/* タイプ別設定一覧 */
	void Command_CHANGETYPE( int nTypePlusOne );	// タイプ別設定一時適用
	void Command_OPTION_TYPE( void );		/* タイプ別設定 */
	void Command_OPTION( void );			/* 共通設定 */
	void Command_FONT( void );				/* フォント設定 */
	void Command_SETFONTSIZE(int fontSize, int shift, int mode);	/* フォントサイズ設定 */
	void Command_WRAPWINDOWWIDTH( void );	/* 現在のウィンドウ幅で折り返し */	//Oct. 7, 2000 JEPRO WRAPWINDIWWIDTH を WRAPWINDOWWIDTH に変更
	void Command_Favorite( void );			//履歴の管理	//@@@ 2003.04.08 MIK
	void Command_SET_QUOTESTRING(const wchar_t* quotestr);	//	Jan. 29, 2005 genta 引用符の設定
	void Command_TEXTWRAPMETHOD(int nWrapMethod);				/* テキストの折り返し方法を変更する */		// 2008.05.30 nasukoji
	void Command_SELECT_COUNT_MODE( int nMode );	/* 文字カウント方法 */	//2009.07.06 syat

	/* マクロ系 */
	void Command_RECKEYMACRO( void );	/* キーマクロの記録開始／終了 */
	void Command_SAVEKEYMACRO( void );	/* キーマクロの保存 */
	void Command_LOADKEYMACRO() const;	/* キーマクロの読み込み */
	void Command_EXECKEYMACRO( void );	/* キーマクロの実行 */
	void Command_EXECEXTMACRO( const WCHAR* path, const WCHAR* type );	/* 名前を指定してマクロ実行 */
//	From Here 2006.12.03 maru 引数の拡張．
//	From Here Sept. 20, 2000 JEPRO 名称CMMANDをCOMMANDに変更
//	void Command_EXECCMMAND( void );	/* 外部コマンド実行 */
	//	Oct. 9, 2001 genta マクロ対応のため機能拡張
//	void Command_EXECCOMMAND_DIALOG( const WCHAR* cmd );	/* 外部コマンド実行ダイアログ表示 */
//	void Command_EXECCOMMAND( const WCHAR* cmd );	/* 外部コマンド実行 */
	void Command_EXECCOMMAND_DIALOG( void );	/* 外部コマンド実行ダイアログ表示 */	//	引数使ってないみたいなので
	//	マクロからの呼び出しではオプションを保存させないため、Command_EXECCOMMAND_DIALOG内で処理しておく．
	void Command_EXECCOMMAND(LPCWSTR cmd_string, const int nFlgOpt, LPCWSTR pszCurDir);	/* 外部コマンド実行 */
//	To Here Sept. 20, 2000
//	To Here 2006.12.03 maru 引数の拡張

	/* カスタムメニュー */
	void Command_MENU_RBUTTON( void );	/* 右クリックメニュー */
	int Command_CUSTMENU(int nMenuIdx);		/* カスタムメニュー表示 */

	/* ウィンドウ系 */
	void Command_WINCLOSE( void );		/* ウィンドウを閉じる */
	void Command_FILECLOSEALL( void );	/* すべてのウィンドウを閉じる */	//Oct. 7, 2000 jepro 「編集ウィンドウの全終了」という説明を左記のように変更
	void Command_BIND_WINDOW( void );	/* 結合して表示 */	//2004.07.14 Kazika 新規追加
	void Command_CASCADE( void );		/* 重ねて表示 */
	void Command_TILE_V( void );		/* 上下に並べて表示 */
	void Command_TILE_H( void );		/* 左右に並べて表示 */
	void Command_MAXIMIZE_V( void );	/* 縦方向に最大化 */
	void Command_MAXIMIZE_H( void );	/* 横方向に最大化 */  //2001.02.10 by MIK
	void Command_MINIMIZE_ALL( void );	/* すべて最小化 */
	void Command_REDRAW( void );		/* 再描画 */
	void Command_WIN_OUTPUT( void );	//アウトプットウィンドウ表示
	void Command_TRACEOUT(const wchar_t* outputstr, int nLen, int nFlgOpt);	//マクロ用アウトプットウィンドウに表示 maru 2006.04.26
	void Command_WINTOPMOST(LPARAM lparam);		// 常に手前に表示 2004.09.21 Moca
	void Command_WINLIST( int nCommandFrom );		/* ウィンドウ一覧ポップアップ表示処理 */	// 2006.03.23 fon // 2006.05.19 genta 引数追加
	void Command_DLGWINLIST( void );	// ウィンドウ一覧ダイアログ // 2015.03.07 Moca
	void Command_GROUPCLOSE( void );	/* グループを閉じる */		// 2007.06.20 ryoji
	void Command_NEXTGROUP( void );		/* 次のグループ */			// 2007.06.20 ryoji
	void Command_PREVGROUP( void );		/* 前のグループ */			// 2007.06.20 ryoji
	void Command_TAB_MOVERIGHT( void );	/* タブを右に移動 */		// 2007.06.20 ryoji
	void Command_TAB_MOVELEFT( void );	/* タブを左に移動 */		// 2007.06.20 ryoji
	void Command_TAB_SEPARATE( void );	/* 新規グループ */			// 2007.06.20 ryoji
	void Command_TAB_JOINTNEXT( void );	/* 次のグループに移動 */	// 2007.06.20 ryoji
	void Command_TAB_JOINTPREV( void );	/* 前のグループに移動 */	// 2007.06.20 ryoji
	void Command_TAB_CLOSEOTHER( void );/* このタブ以外を閉じる */	// 2008.11.22 syat
	void Command_TAB_CLOSELEFT( void );	/* 左をすべて閉じる */		// 2008.11.22 syat
	void Command_TAB_CLOSERIGHT( void );/* 右をすべて閉じる */		// 2008.11.22 syat

	void Command_ToggleKeySearch(int option);	/* キャレット位置の単語を辞書検索する機能ON-OFF */	// 2006.03.24 fon

	void Command_HOKAN( void );			/* 入力補完 */
	void Command_HELP_CONTENTS( void );	/* ヘルプ目次 */			//Nov. 25, 2000 JEPRO added
	void Command_HELP_SEARCH( void );	/* ヘルプキーワード検索 */	//Nov. 25, 2000 JEPRO added
	void Command_MENU_ALLFUNC( void );	/* コマンド一覧 */
	void Command_EXTHELP1( void );		/* 外部ヘルプ１ */
	//	Jul. 5, 2002 genta
	void Command_EXTHTMLHELP( const WCHAR* helpfile = nullptr, const WCHAR* kwd = nullptr );	/* 外部HTMLヘルプ */
	void Command_ABOUT( void );			/* バージョン情報 */	//Dec. 24, 2000 JEPRO 追加

	/* その他 */

private:
	/*!
	 * @brief 現在位置にテキストを挿入する
	 */
	bool _InsText(
		std::wstring_view text,
		bool bRedraw = true
	);

	void MoveViewTopLine(CLayoutInt nViewTopLine);

	/*!
	 * @brief 検索で見つからないときの警告（メッセージボックス／サウンド）
	 *
	 * @date 2010.04.21 ryoji	新規作成（数カ所で用いられていた類似コードの共通化）
	 */
	template <typename... Params>
	void AlertNotFound(
		HWND hwnd,
		bool bReplaceAll,
		_In_z_ _Printf_format_string_ LPCWSTR format,
		const Params&... params
	) const
	{
		if (GetDllShareData().m_Common.m_sSearch.m_bNOTIFYNOTFOUND &&
			!bReplaceAll)
		{
			hwnd = GetCommanderViewHwnd(hwnd);

			// メッセージを表示する
			InfoMessage(hwnd, format, std::as_const(params)...);

		}
		else {
			DefaultBeep();
		}
	}

	void DelCharForOverwrite(const wchar_t* pszInput, int nLen);	// 上書き用の一文字削除	// 2009.04.11 ryoji
	bool Sub_PreProcTagJumpByTagsFile( WCHAR* szCurrentPath, int count ); // タグジャンプの前処理
public:
	ptrdiff_t ConvertEol(const wchar_t* pszText, ptrdiff_t nTextLen, wchar_t* pszConvertedText);
	void Sub_BoxSelectLock(LPARAM flags) noexcept;
};


namespace cmd::window {

void	Command_SPLIT_V();				/* 上下に分割 */
void	Command_SPLIT_H();				/* 左右に分割 */
void	Command_SPLIT_VH();				/* 縦横に分割 */

void	Command_WINMAXIMIZE();			/* ウィンドウを最大化 */
void	Command_WINMINIMIZE();			/* ウィンドウを最小化 */
void	Command_WINRESTORE();			/* ウィンドウを元のサイズに戻す */

} // namespace cmd::window

namespace cmd::tagjump {

//! タグジャンプ先
struct STagJumpTarget {
	std::wstring	strFile;		//!< ジャンプ先のファイル(無題のウィンドウでは :HWND: のタグ)
	int				nLine = 0;		//!< ジャンプ先の行(1開始。0以下は指定なし)
	int				nColumn = 0;	//!< ジャンプ先の桁(1開始。0以下は指定なし)

	//! ジャンプ先を読めたか(ファイルが空なら読めていない)
	explicit operator bool() const noexcept { return !strFile.empty(); }
};

STagJumpTarget GetTagJumpTarget( const CDocLineMgr& cDocLineMgr, CLogicInt nLineY, bool bEnableExtEol );	// 行からタグジャンプ先を読む(tags ファイルは見ない。読めなければファイルが空)

} // namespace cmd::tagjump

#endif /* SAKURA_CVIEWCOMMANDER_2790DAD1_148B_4DC5_8BCB_A2CE3D595F50_H_ */
