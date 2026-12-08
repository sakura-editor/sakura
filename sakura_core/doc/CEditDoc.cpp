/*!	@file
	@brief 文書関連情報の管理

	@author Norio Nakatani
	@date	1998/03/13 作成
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2000, genta
	Copyright (C) 2001, genta, YAZAKI, jepro, novice, asa-o, MIK,
	Copyright (C) 2002, YAZAKI, hor, genta, aroka, frozen, Moca, MIK
	Copyright (C) 2003, MIK, genta, ryoji, Moca, zenryaku, naoh, wmlhq
	Copyright (C) 2004, genta, novice, Moca, MIK, zenryaku
	Copyright (C) 2005, genta, naoh, FILE, Moca, ryoji, D.S.Koba, aroka
	Copyright (C) 2006, genta, ryoji, aroka
	Copyright (C) 2007, ryoji, maru
	Copyright (C) 2008, ryoji, nasukoji
	Copyright (C) 2009, nasukoji
	Copyright (C) 2011, ryoji
	Copyright (C) 2013, Uchi
	Copyright (C) 2018-2022, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/

#include "StdAfx.h"
#include <wincodec.h>
#include "doc/CEditDoc.h"

#include "cxx/com_pointer.hpp"
#include "doc/logic/CDocLine.h" /// 2002/2/3 aroka
#include "doc/layout/CLayout.h"	// 2007.08.22 ryoji 追加
#include "docplus/CModifyManager.h"
#include "_main/global.h"
#include "_main/CAppMode.h"
#include "_main/CControlTray.h"
#include "_main/CNormalProcess.h"
#include "window/CEditWnd.h"
#include "_os/CClipboard.h"
#include "env/CCodeChecker.h"
#include "CEditApp.h"
#include "agent/CGrepAgent.h"
#include "print/CPrintPreview.h"
#include "uiparts/CVisualProgress.h"
#include "charset/CCodeMediator.h"
#include "charset/charcode.h"
#include "debug/CRunningTimer.h"
#include "env/CSakuraEnvironment.h"
#include "env/CShareData.h"
#include "env/DLLSHAREDATA.h"
#include "func/Funccode.h"
#include "outline/CFuncInfoArr.h" /// 2002/2/3 aroka
#include "macro/CSMacroMgr.h"
#include "recent/CMRUFolder.h"
#include "util/file.h"
#include "util/format.h"
#include "util/module.h"
#include "util/string_ex2.h"
#include "util/window.h"
#include "sakura_rc.h"
#include "config/app_constants.h"

#pragma comment(lib, "windowscodecs.lib")

#define IDT_ROLLMOUSE	1

//! 編集禁止コマンド
static const EFunctionCode EIsModificationForbidden[] = {
	F_WCHAR,
	F_IME_CHAR,
	F_UNDO,		// 2007.10.12 genta
	F_REDO,		// 2007.10.12 genta
	F_DELETE,
	F_DELETE_BACK,
	F_WordDeleteToStart,
	F_WordDeleteToEnd,
	F_WordCut,
	F_WordDelete,
	F_LineCutToStart,
	F_LineCutToEnd,
	F_LineDeleteToStart,
	F_LineDeleteToEnd,
	F_CUT_LINE,
	F_DELETE_LINE,
	F_DUPLICATELINE,
	F_MOVELINE_UP,
	F_MOVELINE_DOWN,
	F_INDENT_TAB,
	F_UNINDENT_TAB,
	F_INDENT_SPACE,
	F_UNINDENT_SPACE,
	F_LTRIM,		// 2001.12.03 hor
	F_RTRIM,		// 2001.12.03 hor
	F_SORT_ASC,	// 2001.12.11 hor
	F_SORT_DESC,	// 2001.12.11 hor
	F_MERGE,		// 2001.12.11 hor
	F_CUT,
	F_PASTE,
	F_PASTEBOX,
	F_INSTEXT_W,
	F_ADDTAIL_W,
	F_INS_DATE,
	F_INS_TIME,
	F_CTRL_CODE_DIALOG,	//@@@ 2002.06.02 MIK
	F_INS_FILE_USED_RECENTLY,
	F_INS_FOLDER_USED_RECENTLY,
	F_TOLOWER,
	F_TOUPPER,
	F_TOHANKAKU,
	F_TOZENKAKUKATA,
	F_TOZENKAKUHIRA,
	F_HANKATATOZENKATA,
	F_HANKATATOZENHIRA,
	F_TOZENEI,					// 2001/07/30 Misaka
	F_TOHANEI,
	F_TOHANKATA,				// 2002/08/29 ai
	F_TABTOSPACE,
	F_SPACETOTAB,  //---- Stonee, 2001/05/27
	F_CODECNV_AUTO2SJIS,
	F_CODECNV_EMAIL,
	F_CODECNV_EUC2SJIS,
	F_CODECNV_UNICODE2SJIS,
	F_CODECNV_UTF82SJIS,
	F_CODECNV_UTF72SJIS,
	F_CODECNV_UNICODEBE2SJIS,
	F_CODECNV_SJIS2JIS,
	F_CODECNV_SJIS2EUC,
	F_CODECNV_SJIS2UTF8,
	F_CODECNV_SJIS2UTF7,
	F_REPLACE_DIALOG,
	F_REPLACE,
	F_REPLACE_ALL,
	F_CHGMOD_INS,
	F_HOKAN,
};

/*!
 * ドキュメントのアドレスを取得する
 */
CEditDoc* GetDocument() noexcept
{
	return CEditDoc::getInstance();
}

/*!
 * ドキュメントの参照を取得する
 *
 * @throws CEditDocが生成されていない
 */
CEditDoc& GetEditDoc()
{
	auto doc = GetDocument();
	if (!doc) {
		throw std::domain_error("CEditDoc is not initialized");
	}
	return *doc;
}

/*!
 * @brief 行データマネージャーの参照を取得する
 *
 * @throws CEditDocが生成されていない
 */
CDocLineMgr& GetDocLineMgr()
{
	return GetEditDoc().m_cDocLineMgr;
}

/*!
 * @brief エディターの参照を取得する
 *
 * @throws CEditDocが生成されていない
 */
CDocEditor& GetDocEditor()
{
	return GetEditDoc().m_cDocEditor;
}

/*!
 * @brief レイアウトマネージャーの参照を取得する
 *
 * @throws CEditDocが生成されていない
 */
CLayoutMgr& GetLayoutMgr()
{
	return GetEditDoc().m_cLayoutMgr;
}

// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //
//                        生成と破棄                           //
// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //
/*!
	@note
		m_pcEditWnd はコンストラクタ内では使用しないこと．

	@date 2000.05.12 genta 初期化方法変更
	@date 2002.2.17 YAZAKI CShareDataのインスタンスは、CProcessにひとつあるのみ。
	@date 2002.01.14 YAZAKI 印刷プレビューをCPrintPreviewに独立させたことによる変更
	@date 2004.06.21 novice タグジャンプ機能追加
*/
CEditDoc::CEditDoc([[maybe_unused]] CEditApp* pcApp)
: m_cDocFile(this)					// warning C4355: 'this' : ベース メンバー初期化子リストで使用されました。
, m_cDocFileOperation(this)			// warning C4355: 'this' : ベース メンバー初期化子リストで使用されました。
, m_cDocEditor(this)				// warning C4355: 'this' : ベース メンバー初期化子リストで使用されました。
, m_cDocType(this)					// warning C4355: 'this' : ベース メンバー初期化子リストで使用されました。
, m_cDocOutline(this)				// warning C4355: 'this' : ベース メンバー初期化子リストで使用されました。
{
	MY_RUNNINGTIMER( cRunningTimer, L"CEditDoc::CEditDoc" );

	// レイアウト管理情報の初期化
	m_cLayoutMgr.Create( this, &m_cDocLineMgr );

	// レイアウト情報の変更
	// 2008.06.07 nasukoji	折り返し方法の追加に対応
	// 「指定桁で折り返す」以外の時は折り返し幅をMAXLINEKETASで初期化する
	// 「右端で折り返す」は、この後のOnSize()で再設定される
	const STypeConfig& ref = m_cDocType.GetDocumentAttribute();
	CKetaXInt nMaxLineKetas = ref.m_nMaxLineKetas;
	if( ref.m_nTextWrapMethod != WRAP_SETTING_WIDTH ){
		nMaxLineKetas = CKetaXInt(MAXLINEKETAS);
	}
	m_cLayoutMgr.SetLayoutInfo( true, false, ref, ref.m_nTabSpace, ref.m_nTsvMode, nMaxLineKetas, CLayoutXInt(1), nullptr );

	//	自動保存の設定	//	Aug, 21, 2000 genta
	m_cAutoSaveAgent.ReloadAutoSaveParam();

	//$$ CModifyManager インスタンスを生成
	CModifyManager::getInstance();

	//$$ CCodeChecker インスタンスを生成
	CCodeChecker::getInstance();

	// 2008.06.07 nasukoji	テキストの折り返し方法を初期化
	m_nTextWrapMethodCur = m_cDocType.GetDocumentAttribute().m_nTextWrapMethod;	// 折り返し方法

	// 文字コード種別を初期化
	m_cDocFile.SetCodeSet( ref.m_encoding.m_eDefaultCodetype, ref.m_encoding.m_bDefaultBom );
	m_cDocEditor.m_cNewLineCode = ref.m_encoding.m_eDefaultEoltype;

	// 排他制御オプションを初期化
	m_cDocFile.SetShareMode( GetDllShareData().m_Common.m_sFile.m_nFileShareMode );

#ifdef _DEBUG
	{
		// 編集禁止コマンドの並びをチェック
		for (auto i = 0; i < int(std::size(EIsModificationForbidden)) - 1; i++){
			assert( EIsModificationForbidden[i] <  EIsModificationForbidden[i+1] );
		}
	}
#endif
}

CEditDoc::~CEditDoc()
{
	CModifyManager::resetInstance();
	CCodeChecker::resetInstance();
	CAppMode::resetInstance();

	if( m_hBackImg ){
		::DeleteObject( m_hBackImg );
	}
}

// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //
//                        生成と破棄                           //
// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //

void CEditDoc::Clear()
{
	// ファイルの排他ロック解除
	m_cDocFileOperation.DoFileUnlock();

	// 書込み禁止のクリア
	m_cDocLocker.Clear();

	// アンドゥ・リドゥバッファのクリア
	m_cDocEditor.m_cOpeBuf.ClearAll();

	// テキストデータのクリア
	m_cDocLineMgr.DeleteAllLine();

	// ファイルパスとアイコンのクリア
	SetFilePathAndIcon( L"" );

	// ファイルのタイムスタンプのクリア
	m_cDocFile.ClearFileTime();

	// 「基本」のタイプ別設定を適用
	m_cDocType.SetDocumentType( CDocTypeManager().GetDocumentTypeOfPath( m_cDocFile.GetFilePath() ), true );
	m_blfCurTemp = false;
	GetEditWnd().m_pcViewFontMiniMap->UpdateFont(&GetEditWnd().GetLogfont());
	InitCharWidthCache( GetEditWnd().m_pcViewFontMiniMap->GetLogfont(), CWM_FONT_MINIMAP );
	SelectCharWidthCache( CWM_FONT_EDIT, GetEditWnd().GetLogfontCacheMode() );
	InitCharWidthCache( GetEditWnd().GetLogfont() );
	GetEditWnd().m_pcViewFont->UpdateFont(&GetEditWnd().GetLogfont());

	// 2008.06.07 nasukoji	折り返し方法の追加に対応
	const STypeConfig& ref = m_cDocType.GetDocumentAttribute();
	CKetaXInt nMaxLineKetas = ref.m_nMaxLineKetas;
	if( ref.m_nTextWrapMethod != WRAP_SETTING_WIDTH ){
		nMaxLineKetas = CKetaXInt(MAXLINEKETAS);
	}
	m_cLayoutMgr.SetLayoutInfo( true, false, ref, ref.m_nTabSpace, ref.m_nTsvMode, nMaxLineKetas, CLayoutXInt(-1), &GetEditWnd().GetLogfont() );
	GetEditWnd().ClearViewCaretPosInfo();
}

/* 既存データのクリア */
void CEditDoc::InitDoc()
{
	CAppMode::getInstance()->SetViewMode(false);	// ビューモード $$ 今後OnClearDocを用意したい
	CAppMode::getInstance()->m_szGrepKey[0] = L'\0';	//$$

	CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode = false;	/* Grepモード */	//$$同上
	m_cAutoReloadAgent.m_eWatchUpdate = WU_QUERY; // Dec. 4, 2002 genta 更新監視方法 $$

	// 2005.06.24 Moca バグ修正
	//	アウトプットウィンドウで「閉じて(無題)」を行ってもアウトプットウィンドウのまま
	if( CAppMode::getInstance()->IsDebugMode() ){
		CAppMode::getInstance()->SetDebugModeOFF();
	}

//	Sep. 10, 2002 genta
//	アイコン設定はファイル名設定と一体化のためここからは削除

	Clear();

	/* 変更フラグ */
	m_cDocEditor.SetModified(false,false);	//	Jan. 22, 2002 genta

	/* 文字コード種別 */
	const STypeConfig& ref = m_cDocType.GetDocumentAttribute();
	m_cDocFile.SetCodeSet( ref.m_encoding.m_eDefaultCodetype, ref.m_encoding.m_bDefaultBom );
	m_cDocEditor.m_cNewLineCode = ref.m_encoding.m_eDefaultEoltype;

	//	Oct. 2, 2005 genta 挿入モード
	m_cDocEditor.SetInsMode( GetDllShareData().m_Common.m_sGeneral.m_bIsINSMode );

	m_cCookie.DeleteAll(L"document");
}

void CEditDoc::SetBackgroundImage()
{
	CFilePath path = m_cDocType.GetDocumentAttribute().m_szBackImgPath.c_str();
	if( m_hBackImg ){
		::DeleteObject( m_hBackImg );
		m_hBackImg = nullptr;
	}
	if( 0 == path[0] ){
		return;
	}
	if( _IS_REL_PATH(path.c_str()) ){
		CFilePath fullPath;
		GetInidirOrExedir( &fullPath[0], &path[0] );
		path = fullPath;
	}

	cxx::com_pointer<IWICImagingFactory> pIWICFactory;
	HRESULT hr;
	hr = pIWICFactory.CreateInstance(
		CLSID_WICImagingFactory,
		nullptr,
		CLSCTX_INPROC_SERVER
	);
	if( FAILED(hr) ) return;
	cxx::com_pointer<IWICBitmapDecoder> pDecoder;
	hr = pIWICFactory->CreateDecoderFromFilename(
		path.c_str(),
		nullptr,
		GENERIC_READ,
		WICDecodeMetadataCacheOnLoad,
		&pDecoder);
	if( FAILED(hr) ) return;
	cxx::com_pointer<IWICBitmapFrameDecode> pFrame;
	hr = pDecoder->GetFrame(0, &pFrame);
	if( FAILED(hr) ) return;
	//WICPixelFormatGUID pixelFormat;
	//hr = pFrame->GetPixelFormat(&pixelFormat);
	//if( FAILED(hr) ) return;
	cxx::com_pointer<IWICFormatConverter> pConverter;
	pIWICFactory->CreateFormatConverter(&pConverter);
	if( FAILED(hr) ) return;
	hr = pConverter->Initialize(
		pFrame,
		GUID_WICPixelFormat32bppPBGRA,
		WICBitmapDitherTypeNone,
		nullptr,
		0.f,
		WICBitmapPaletteTypeCustom);
	if( FAILED(hr) ) return;
	UINT width, height;
	hr = pConverter->GetSize(&width, &height);
	if( FAILED(hr) ) return;
	BITMAPINFO bminfo = {};
	BITMAPINFOHEADER& bmih = bminfo.bmiHeader;
	bmih.biSize	= sizeof(BITMAPINFOHEADER);
	bmih.biWidth = (LONG)width;
	bmih.biHeight = -(LONG)height;
	bmih.biPlanes = 1;
	bmih.biBitCount = 32;
	bmih.biCompression = BI_RGB;
	HDC hdcScreen = GetDC(nullptr);
	if( !hdcScreen ) return;
	void *pvImageBits = nullptr;
	m_hBackImg = CreateDIBSection(hdcScreen, &bminfo, DIB_RGB_COLORS, &pvImageBits, nullptr, 0);
	ReleaseDC(nullptr, hdcScreen);
	if( !m_hBackImg ) return;
	UINT lineStride = 4 * width;
	hr = pConverter->CopyPixels(
		nullptr,
		lineStride,
		lineStride * height, 
		(BYTE*)pvImageBits);
	if( FAILED(hr) ){
		::DeleteObject(m_hBackImg);
		m_hBackImg = nullptr;
	}
	m_nBackImgWidth = (int)width;
	m_nBackImgHeight = (int)height;
}

/* 全ビューの初期化：ファイルオープン/クローズ時等に、ビューを初期化する */
void CEditDoc::InitAllView( void )
{
	m_nCommandExecNum = 0;	/* コマンド実行回数 */

	// 2008.05.30 nasukoji	テキストの折り返し方法を初期化
	m_nTextWrapMethodCur = m_cDocType.GetDocumentAttribute().m_nTextWrapMethod;	// 折り返し方法
	m_bTextWrapMethodCurTemp = false;									// 一時設定適用中を解除
	m_blfCurTemp = false;
	m_bTabSpaceCurTemp = false;

	// 2009.08.28 nasukoji	「折り返さない」ならテキスト最大幅を算出、それ以外は変数をクリア
	if( m_nTextWrapMethodCur == WRAP_NO_TEXT_WRAP )
		m_cLayoutMgr.CalculateTextWidth();		// テキスト最大幅を算出する
	else
		m_cLayoutMgr.ClearLayoutLineWidth();	// 各行のレイアウト行長の記憶をクリアする

	// CEditWndに引越し
	GetEditWnd().InitAllViews();

	return;
}

/*! ウィンドウの作成等

	@date 2001.09.29 genta マクロクラスを渡すように
	@date 2002.01.03 YAZAKI m_tbMyButtonなどをCShareDataからCMenuDrawerへ移動したことによる修正。
*/
BOOL CEditDoc::Create( void )
{
	MY_RUNNINGTIMER( cRunningTimer, L"CEditDoc::Create" );

	//	Oct. 2, 2001 genta
	m_cFuncLookup.Init( GetDllShareData().m_Common.m_sMacro.m_MacroTable, &GetDllShareData().m_Common );

	SetBackgroundImage();

	MY_TRACETIME( cRunningTimer, L"End: PropSheet" );

	return TRUE;
}

// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //
//                           設定                              //
// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //

/*!
	ファイル名の設定
	
	ファイル名を設定すると同時に，ウィンドウアイコンを適切に設定する．
	
	@param szFile [in] ファイルのパス名
	
	@author genta
	@date 2002.09.09
*/
void CEditDoc::SetFilePathAndIcon(const WCHAR* szFile)
{
	WCHAR szWork[MAX_PATH];
	if( ::GetLongFileName( szFile, szWork ) ){
		szFile = szWork;
	}
	m_cDocFile.SetFilePath(szFile);
	m_cDocType.SetDocumentIcon();
}

// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //
//                           属性                              //
// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //

//! ドキュメントの文字コードを取得
ECodeType CEditDoc::GetDocumentEncoding() const
{
	return m_cDocFile.GetCodeSet();
}

//! ドキュメントのBOM付加を取得
bool CEditDoc::GetDocumentBomExist() const
{
	return m_cDocFile.IsBomExist();
}

//! ドキュメントの文字コードを設定
void CEditDoc::SetDocumentEncoding(ECodeType eCharCode, bool bBom)
{
	if(!IsValidCodeOrCPType(eCharCode))return; //無効な範囲を受け付けない

	m_cDocFile.SetCodeSet( eCharCode, bBom );
}

void CEditDoc::GetSaveInfo(SSaveInfo* pSaveInfo) const
{
	pSaveInfo->cFilePath   = m_cDocFile.GetFilePath();
	pSaveInfo->eCharCode   = m_cDocFile.GetCodeSet();
	pSaveInfo->bBomExist   = m_cDocFile.IsBomExist();
	pSaveInfo->bChgCodeSet = m_cDocFile.IsChgCodeSet();
	pSaveInfo->cEol        = m_cDocEditor.m_cNewLineCode; //編集時改行コードを保存時改行コードとして設定
}

/* 編集ファイル情報を格納 */
void CEditDoc::GetEditInfo(
	EditInfo* pfi	//!< [out]
) const
{
	//ファイルパス
	wcscpy(pfi->m_szPath, m_cDocFile.GetFilePath());

	//表示域
	pfi->m_nViewTopLine = GetEditWnd().GetActiveView().GetTextArea().GetViewTopLine();	/* 表示域の一番上の行(0開始) */
	pfi->m_nViewLeftCol = GetEditWnd().GetActiveView().GetTextArea().GetViewLeftCol();	/* 表示域の一番左の桁(0開始) */

	//キャレット位置
	pfi->m_ptCursor.Set(GetEditWnd().GetActiveView().GetCaret().GetCaretLogicPos());

	//各種状態
	pfi->m_bIsModified = m_cDocEditor.IsModified();			/* 変更フラグ */
	pfi->m_nCharCode = m_cDocFile.GetCodeSet();				/* 文字コード種別 */
	pfi->m_bBom = GetDocumentBomExist();
	pfi->m_nTypeId = m_cDocType.GetDocumentAttribute().m_id;

	//GREPモード
	pfi->m_bIsGrep = CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode;
	wcscpy( pfi->m_szGrepKey, CAppMode::getInstance()->m_szGrepKey );

	//デバッグモニタ (アウトプットウインドウ) モード
	pfi->m_bIsDebug = CAppMode::getInstance()->IsDebugMode();
}

/*! @brief 指定コマンドによる書き換えが禁止されているかどうか

	@retval true  禁止
	@retval false 許可

	@date 2000.08.14 genta 新規作成
*/
bool CEditDoc::IsModificationForbidden( EFunctionCode nCommand ) const
{
	//	編集可能の場合は常に書き換え許可。編集禁止の場合は、文書を書き換えるコマンドを禁止する
	return !IsEditable() && IsModificationCommand( nCommand );
}

/*! @brief 文書を書き換えるコマンド(編集禁止のときに禁止するコマンド)かどうか

	@retval true  文書を書き換えるコマンド
	@retval false それ以外

	@date 2014.07.27 novice 編集禁止の場合の検索方法変更
*/
bool CEditDoc::IsModificationCommand( EFunctionCode nCommand )
{
	//	バイナリサーチ
	int lbound = 0;
	auto ubound = int(std::size(EIsModificationForbidden)) - 1;

	while( lbound <= ubound ){
		int mid = ( lbound + ubound ) / 2;

		if( nCommand < EIsModificationForbidden[mid] ){
			ubound = mid - 1;
		} else if( nCommand > EIsModificationForbidden[mid] ){
			lbound = mid + 1;
		}else{
			return true;
		}
	}

	return false;
}

// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //
//                           状態                              //
// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //

/*! @brief このウィンドウで新しいファイルを開けるか

	新しいウィンドウを開かずに現在のウィンドウを再利用できるかどうかのテストを行う．
	変更済み，ファイルを開いている，Grepウィンドウ，アウトプットウィンドウの場合には
	再利用不可．

	@author Moca
	@date 2005.06.24 Moca
*/
bool CEditDoc::IsAcceptLoad() const
{
	if(m_cDocEditor.IsModified())return false;
	if(m_cDocFile.GetFilePathClass().IsValidPath())return false;
	if(CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode)return false;
	if(CAppMode::getInstance()->IsDebugMode())return false;
	return true;
}

// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //
//                         イベント                            //
// -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- //

/*! コマンドコードによる処理振り分け

	@param[in] nCommand MAKELONG( コマンドコード，送信元識別子 )

	@date 2006.05.19 genta 上位16bitに送信元の識別子が入るように変更
	@date 2007.06.20 ryoji グループ内で巡回するように変更
*/
BOOL CEditDoc::HandleCommand(EFunctionCode nCommand) const
{
	//	May. 19, 2006 genta 上位16bitに送信元の識別子が入るように変更したので
	//	下位16ビットのみを取り出す
	switch( LOWORD( nCommand )){
	case F_PREVWINDOW:	//前のウィンドウ
		{
			int nPane = GetEditWnd().m_cSplitterWnd.GetPrevPane();
			if( -1 != nPane ){
				GetEditWnd().SetActivePane( nPane );
			}else{
				CControlTray::ActiveNextWindow( GetEditWnd().GetHwnd() );
			}
		}
		return TRUE;
	case F_NEXTWINDOW:	//次のウィンドウ
		{
			int nPane = GetEditWnd().m_cSplitterWnd.GetNextPane();
			if( -1 != nPane ){
				GetEditWnd().SetActivePane( nPane );
			}
			else{
				CControlTray::ActivePrevWindow( GetEditWnd().GetHwnd() );
			}
		}
		return TRUE;
	case F_CHG_CHARSET:
		return GetEditWnd().GetActiveView().GetCommander().HandleCommand( nCommand, true, (LPARAM)CODE_NONE, 0, 0, 0 );

	default:
		return GetEditWnd().GetActiveView().GetCommander().HandleCommand( nCommand, true, 0, 0, 0, 0 );
	}
}

/*!	タイプ別設定の適用を変更
	@date 2011.12.15 CViewCommander::Command_TYPE_LISTから移動
*/
void CEditDoc::OnChangeType()
{
	/* 設定変更を反映させる */
	m_bTextWrapMethodCurTemp = false;	// 折り返し方法の一時設定適用中を解除	// 2008.06.08 ryoji
	m_blfCurTemp = false;
	m_bTabSpaceCurTemp = false;
	OnChangeSetting();

	// 新規で無変更ならデフォルト文字コードを適用する	// 2011.01.24 ryoji
	if (!m_cDocFile.GetFilePathClass().IsValidPath() &&
		!m_cDocEditor.IsModified() &&
		0 == m_cDocLineMgr.GetLineCount()) {
			const STypeConfig& types = m_cDocType.GetDocumentAttribute();
			m_cDocFile.SetCodeSet( types.m_encoding.m_eDefaultCodetype, types.m_encoding.m_bDefaultBom );
			m_cDocEditor.m_cNewLineCode = types.m_encoding.m_eDefaultEoltype;
			GetEditWnd().GetActiveView().GetCaret().ShowCaretPosInfo();
	}

	// 2006.09.01 ryoji タイプ変更後自動実行マクロを実行する
	RunAutoMacro( GetDllShareData().m_Common.m_sMacro.m_nMacroOnTypeChanged );
}

/*! ビューに設定変更を反映させる
	@param [in] bDoLayout レイアウト情報の再作成
	@param [in] bBlockingHook 処理中のユーザー操作を可能にする
	@param [in] bFromSetFontSize フォントサイズ設定から呼び出されたかどうか

	@date 2004.06.09 Moca レイアウト再構築中にProgress Barを表示する．
	@date 2008.05.30 nasukoji	テキストの折り返し方法の変更処理を追加
	@date 2013.04.22 novice レイアウト情報の再作成を設定できるようにした
*/
void CEditDoc::OnChangeSetting(
	bool	bDoLayout,
	bool	bBlockingHook,
	bool	bFromSetFontSize
)
{
	int			i;
	HWND		hwndProgress = nullptr;

	CEditWnd*	pCEditWnd = &GetEditWnd();	//	Sep. 10, 2002 genta

	if( nullptr != pCEditWnd ){
		hwndProgress = pCEditWnd->m_cStatusBar.GetProgressHwnd();
		//	Status Barが表示されていないときはm_hwndProgressBar == NULL
	}

	if( hwndProgress ){
		::ShowWindow( hwndProgress, SW_SHOW );
	}

	/* ファイルの排他モード変更 */
	if( m_cDocFile.GetShareMode() != GetDllShareData().m_Common.m_sFile.m_nFileShareMode ){
		m_cDocFile.SetShareMode( GetDllShareData().m_Common.m_sFile.m_nFileShareMode );

		/* ファイルの排他ロック解除 */
		m_cDocFileOperation.DoFileUnlock();

		// ファイル書込可能のチェック処理
		bool bOld = m_cDocLocker.IsDocWritable();
		m_cDocLocker.CheckWritable(bOld && !CAppMode::getInstance()->IsViewMode());	// 書込可から不可に遷移したときだけメッセージを出す（出過ぎると鬱陶しいよね？）

		/* ファイルの排他ロック */
		if( m_cDocLocker.IsDocWritable() ){
			m_cDocFileOperation.DoFileLock();
		}
	}

	if(!bFromSetFontSize ){
		/* 展開済みメタ文字列のキャッシュを作成・更新 */
		CFileNameManager::getInstance()->TransformFileName_MakeCache();
	}

	CLogicPointEx* posSaveAry = nullptr;

	if( GetEditWnd().m_posSaveAry ){
		if( bDoLayout ){
			posSaveAry = GetEditWnd().m_posSaveAry;
			GetEditWnd().m_posSaveAry = nullptr;
		}
	}else{
		if( GetEditWnd().m_pPrintPreview ){
			// 一時的に設定を戻す
			SelectCharWidthCache( CWM_FONT_EDIT, CWM_CACHE_NEUTRAL );
		}
		if( bDoLayout ){
			posSaveAry = GetEditWnd().SavePhysPosOfAllView();
		}
	}

	// 旧情報の保持
	const int nTypeId = m_cDocType.GetDocumentAttribute().m_id;
	const bool bFontTypeOld = m_cDocType.GetDocumentAttribute().m_bUseTypeFont;
	int nFontPointSizeOld = m_nPointSizeOrg;
	if( bFontTypeOld ){
		nFontPointSizeOld = m_cDocType.GetDocumentAttribute().m_nPointSize;
	}
	const CKetaXInt nTabSpaceOld = m_cDocType.GetDocumentAttribute().m_nTabSpace;

	if (!bFromSetFontSize) {
		// 文書種別
		m_cDocType.SetDocumentType( CDocTypeManager().GetDocumentTypeOfPath( m_cDocFile.GetFilePath() ), false );
	}

	const STypeConfig& ref = m_cDocType.GetDocumentAttribute();

	// タイプ別設定の種類が変更されたら、一時適用を元に戻す
	if( nTypeId != ref.m_id ){
		m_blfCurTemp = false;
		if( bDoLayout ){
			m_bTextWrapMethodCurTemp = false;
			m_bTabSpaceCurTemp = false;
		}
	}

	// フォントサイズの一時設定
	if( m_blfCurTemp ){
		if( bFontTypeOld != ref.m_bUseTypeFont ){
			m_blfCurTemp = false;
		}else if( nFontPointSizeOld != pCEditWnd->GetFontPointSize(false) ){
			m_blfCurTemp = false; // フォント設定が変更された。元に戻す
		}else{
			// フォントの種類の変更に追随する
			int lfHeight = m_lfCur.lfHeight;
			m_lfCur = pCEditWnd->GetLogfont(false);
			m_lfCur.lfHeight = lfHeight;
		}
	}

	// フォント更新
	GetEditWnd().m_pcViewFont->UpdateFont(&GetEditWnd().GetLogfont());
	GetEditWnd().m_pcViewFontMiniMap->UpdateFont(&GetEditWnd().GetLogfont());

	InitCharWidthCache( GetEditWnd().m_pcViewFontMiniMap->GetLogfont(), CWM_FONT_MINIMAP );
	SelectCharWidthCache( CWM_FONT_EDIT, GetEditWnd().GetLogfontCacheMode() );
	InitCharWidthCache( GetEditWnd().GetLogfont() );

	CKetaXInt nMaxLineKetas = ref.m_nMaxLineKetas;
	CKetaXInt nTabSpace = ref.m_nTabSpace;
	int nTsvMode = ref.m_nTsvMode;
	if( bDoLayout ){
		// 2008.06.07 nasukoji	折り返し方法の追加に対応
		// 折り返し方法の一時設定とタイプ別設定が一致したら一時設定適用中は解除
		if( m_nTextWrapMethodCur == ref.m_nTextWrapMethod ){
			if( m_nTextWrapMethodCur == WRAP_SETTING_WIDTH
				&& m_cLayoutMgr.GetMaxLineKetas() != ref.m_nMaxLineKetas ){
				// 2013.05.29 折り返し幅が違うのでそのままにする
			}else if( bDoLayout ){
				m_bTextWrapMethodCurTemp = false;		// 一時設定適用中を解除
			}
		}
		// 一時設定適用中でなければ折り返し方法変更
		if( !m_bTextWrapMethodCurTemp )
			m_nTextWrapMethodCur = ref.m_nTextWrapMethod;	// 折り返し方法

		// 指定桁で折り返す：タイプ別設定を使用
		// 右端で折り返す：仮に現在の折り返し幅を使用
		// 上記以外：MAXLINEKETASを使用
		switch( m_nTextWrapMethodCur ){
		case WRAP_NO_TEXT_WRAP:
			nMaxLineKetas = MAXLINEKETAS;
			break;
		case WRAP_SETTING_WIDTH:
			if( m_bTextWrapMethodCurTemp ){
				// 2013.05.29 現在の一時適用の折り返し幅を使うように
				nMaxLineKetas = m_cLayoutMgr.GetMaxLineKetas();
			}
			break;
		case WRAP_WINDOW_WIDTH:
			nMaxLineKetas = m_cLayoutMgr.GetMaxLineKetas();	// 現在の折り返し幅
			break;
		default:
			break;
		}

		if( m_bTabSpaceCurTemp ){
			if( nTabSpaceOld != ref.m_nTabSpace ){
				// タイプ別設定が変更されたので一時適用解除
				m_bTabSpaceCurTemp = false;
			}else{
				// 一時適用継続
				nTabSpace = m_cLayoutMgr.GetTabSpaceKetas();
			}
		}
	}else{
		// レイアウトを再構築しないので元の設定を維持
		nMaxLineKetas = m_cLayoutMgr.GetMaxLineKetas();	// 現在の折り返し幅
		nTabSpace = m_cLayoutMgr.GetTabSpaceKetas();	// 現在のタブ幅
	}
	CProgressSubject* pOld = CEditApp::getInstance()->m_pcVisualProgress->CProgressListener::Listen(&m_cLayoutMgr);
	m_cLayoutMgr.SetLayoutInfo( bDoLayout, bBlockingHook, ref, nTabSpace, nTsvMode, nMaxLineKetas, CLayoutXInt(-1), &GetEditWnd().GetLogfont() );
	CEditApp::getInstance()->m_pcVisualProgress->CProgressListener::Listen(pOld);
	GetEditWnd().ClearViewCaretPosInfo();

	// 2009.08.28 nasukoji	「折り返さない」ならテキスト最大幅を算出、それ以外は変数をクリア
	if( m_nTextWrapMethodCur == WRAP_NO_TEXT_WRAP )
		// レイアウト情報再生成時(bDoLayout=true)はCLayoutMgr::SetLayoutInfo->
		// CLayoutMgr::_DoLayoutにて長さ算出済みなのでbCalLineLen=FALSE指定
		m_cLayoutMgr.CalculateTextWidth(!bDoLayout);		// テキスト最大幅を算出する
	else
		m_cLayoutMgr.ClearLayoutLineWidth();	// 各行のレイアウト行長の記憶をクリアする

	/* ビューに設定変更を反映させる */
	int viewCount = GetEditWnd().GetAllViewCount();
	for( i = 0; i < viewCount; ++i ){
		GetEditWnd().GetView(i).OnChangeSetting();
	}
	GetEditWnd().GetMiniMap().OnChangeSetting();
	if( posSaveAry ){
		GetEditWnd().RestorePhysPosOfAllView( posSaveAry );
	}
	for( i = 0; i < viewCount; i++ ){
		GetEditWnd().GetView(i).AdjustScrollBars();	// 2008.06.18 ryoji
	}
	GetEditWnd().GetMiniMap().AdjustScrollBars();
	if( hwndProgress ){
		::ShowWindow( hwndProgress, SW_HIDE );
	}
	if( GetEditWnd().m_pPrintPreview ){
		// 設定を戻す
		SelectCharWidthCache( CWM_FONT_PRINT, CWM_CACHE_LOCAL );
	}

	if(!bFromSetFontSize ){
		// 親ウィンドウのタイトルを更新
		GetEditWnd().UpdateCaption();
	}
}

/*! ファイルを閉じるときのMRU登録 & 保存確認 ＆ 保存実行

	@retval TRUE: 終了して良い / FALSE: 終了しない
*/
BOOL CEditDoc::OnFileClose(bool bGrepNoConfirm)
{
	int			nRet;
	int			nBool;

	//クローズ事前処理
	if (const auto eBeforeCloseResult = NotifyBeforeClose();
		CALLBACK_INTERRUPT == eBeforeCloseResult) return FALSE;

	// デバッグモニタモードのときは保存確認しない
	if(CAppMode::getInstance()->IsDebugMode())return TRUE;

	//GREPモードで、かつ、「GREPモードで保存確認するか」がOFFだったら、保存確認しない
	// 2011.11.13 GrepモードでGrep直後は"未編集"状態になっているが保存確認が必要
	if( CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode ){
		if( bGrepNoConfirm ){ // Grepで保存確認しないモード
			return TRUE;
		}
		if( !GetDllShareData().m_Common.m_sSearch.m_bGrepExitConfirm ){
			return TRUE;
		}
	}else{
		//テキスト,文字コードセットが変更されていない場合は保存確認しない
		if (!m_cDocEditor.IsModified() && !m_cDocFile.IsChgCodeSet()) {
			return TRUE;
		}
	}

	// -- -- 保存確認 -- -- //
	WCHAR szGrepTitle[90];
	LPCWSTR pszTitle = m_cDocFile.GetFilePathClass().IsValidPath() ? m_cDocFile.GetFilePath() : nullptr;
	if( CEditApp::getInstance()->m_pcGrepAgent->m_bGrepMode ){
		LPCWSTR		pszGrepKey = CAppMode::getInstance()->m_szGrepKey;
		int			nLen = (int)wcslen( pszGrepKey );
		CNativeW	cmemDes;
		LimitStringLengthW( pszGrepKey , nLen, 64, cmemDes );
		auto_sprintf( szGrepTitle, LS(STR_TITLE_GREP),
			cmemDes.GetStringPtr(),
			( nLen > cmemDes.GetStringLength() ) ? L"..." : L""
		);
		pszTitle = szGrepTitle;
	}
	if( nullptr == pszTitle ){
		const EditNode* node = CAppNodeManager::getInstance()->GetEditNode( CEditWnd::getInstance()->GetHwnd() );
		auto_sprintf( szGrepTitle, L"%s%d", LS(STR_NO_TITLE1), node->m_nId );	//(無題)
		pszTitle = szGrepTitle;
	}
	/* ウィンドウをアクティブにする */
	HWND	hwndMainFrame = CEditWnd::getInstance()->GetHwnd();
	ActivateFrameWindow( hwndMainFrame );
	if( CAppMode::getInstance()->IsViewMode() ){	/* ビューモード */
		ConfirmBeep();
		nRet = ::MYMESSAGEBOX(
			hwndMainFrame,
			MB_YESNOCANCEL | MB_ICONQUESTION | MB_TOPMOST,
			GSTR_APPNAME,
			LS(STR_ERR_DLGEDITDOC30),
			pszTitle
		);
		switch( nRet ){
		case IDYES:
			nBool = m_cDocFileOperation.FileSaveAs();	// 2006.12.30 ryoji
			return nBool;
		case IDNO:
			return TRUE;
		case IDCANCEL:
		default:
			return FALSE;
		}
	}
	else{
		ConfirmBeep();
		if (m_cDocFile.IsChgCodeSet()) {
			nRet = ::MYMESSAGEBOX(
				hwndMainFrame,
				MB_YESNOCANCEL | MB_ICONQUESTION | MB_TOPMOST,
				GSTR_APPNAME,
				LS(STR_CHANGE_CHARSET),
				pszTitle);
		}
		else {
			nRet = ::MYMESSAGEBOX(
				hwndMainFrame,
				MB_YESNOCANCEL | MB_ICONQUESTION | MB_TOPMOST,
				GSTR_APPNAME,
				LS(STR_ERR_DLGEDITDOC31),
				pszTitle
			);
		}
		switch( nRet ){
		case IDYES:
			if( m_cDocFile.GetFilePathClass().IsValidPath() ){
				nBool = m_cDocFileOperation.FileSave();	// 2006.12.30 ryoji
			}
			else{
				nBool = m_cDocFileOperation.FileSaveAs();	// 2006.12.30 ryoji
			}
			return nBool;
		case IDNO:
			return TRUE;
		case IDCANCEL:
		default:
			if (m_cDocFile.IsChgCodeSet()) {
				m_cDocFile.CancelChgCodeSet();	// 文字コードセットの変更をキャンセルする
				GetEditWnd().GetActiveView().GetCaret().ShowCaretPosInfo();	// ステータス表示
			}
			return FALSE;
		}
	}
}

/*!	@brief マクロ自動実行

	@param type [in] 自動実行マクロ番号
	@return

	@author ryoji
	@date 2006.09.01 ryoji 作成
	@date 2007.07.20 genta HandleCommandに追加情報を渡す．
		自動実行マクロで発行したコマンドはキーマクロに保存しない
*/
void CEditDoc::RunAutoMacro( int idx, LPCWSTR pszSaveFilePath )
{
	// 開ファイル／タイプ変更時はアウトラインを再解析する
	if( pszSaveFilePath == nullptr ){
		GetEditWnd().m_cDlgFuncList.Refresh();
	}

	static bool bRunning = false;
	if( bRunning )
		return;	// 再入り実行はしない

	bRunning = true;
	if (CEditApp::getInstance()->m_pcSMacroMgr->IsEnabled(idx) &&
		!(::GetAsyncKeyState(VK_SHIFT) & 0x8000)) {	// Shift キーが押されていなければ実行
			if( nullptr != pszSaveFilePath )
				m_cDocFile.SetSaveFilePath(pszSaveFilePath);
			//	2007.07.20 genta 自動実行マクロで発行したコマンドはキーマクロに保存しない
			HandleCommand((EFunctionCode)(( F_USERMACRO_0 + idx ) | FA_NONRECORD) );
			m_cDocFile.SetSaveFilePath(L"");
	}
	bRunning = false;
}

/*! (無題)の時のカレントディレクトリを設定する
*/
void CEditDoc::SetCurDirNotitle() const
{
	if( m_cDocFile.GetFilePathClass().IsValidPath() ){
		return; // ファイルがあるときは何もしない
	}

	// 設定に従い初期フォルダーを決定する
	const auto eOpenDialogDir = GetDllShareData().m_Common.m_sEdit.m_eOpenDialogDir;

	// カレントディレクトリの移動先パス（設定されなければ移動しない）
	LPCWSTR pszDir = nullptr;

	// 指定フォルダーを格納するためのバッファ。
	SFilePath szSelDir{};

	if( eOpenDialogDir == OPENDIALOGDIR_MRU ){
		const CMRUFolder cMRU;
		std::vector<LPCWSTR> vMRU = cMRU.GetPathList();
		int nCount = cMRU.Length();
		for( int i = 0; i < nCount ; i++ ){
			DWORD attr = ::GetFileAttributes( vMRU[i] );
			if( ( attr != -1 ) && ( attr & FILE_ATTRIBUTE_DIRECTORY ) != 0 ){
				pszDir = vMRU[i];
				break;
			}
		}
	}else if( eOpenDialogDir == OPENDIALOGDIR_SEL ){
		CFileNameManager::ExpandMetaToFolder( GetDllShareData().m_Common.m_sEdit.m_OpenDialogSelDir, szSelDir, int(std::size(szSelDir)) );
		pszDir = szSelDir;
	}

	// 移動先が設定された場合
	if (pszDir != nullptr) {
		cxx::SetCurrentDirectoryW(pszDir);
	}
}

namespace cxx {

/*!
 * @brief 指定したファイルパスのIDataObjectを作成する
 *
 * Windowsシステムにファイルパスを表すIDataObjectを作ってもらう。
 */
HRESULT MakeDataObject(_Outptr_ LPDATAOBJECT *ppDataObject, const std::filesystem::path& path)
{
	// 出力値をクリアする
	*ppDataObject = nullptr;

	cxx::com_pointer<IShellFolder> pDesktop;
	if (const auto hr = ::SHGetDesktopFolder(&pDesktop); FAILED(hr)) return hr;

	std::wstring directory{ path.parent_path() };

	const auto unusedArg1 = nullptr;

	LPITEMIDLIST PathID;
	DWORD Attribs = 0;
	if (const auto hr = pDesktop->ParseDisplayName(nullptr, nullptr, std::data(directory), unusedArg1, &PathID, &Attribs); FAILED(hr)) return hr;

	cxx::com_pointer<IShellFolder> pFolder;
	if (const auto hr = pDesktop->BindToObject(PathID, nullptr, IID_PPV_ARGS(&pFolder)); FAILED(hr)) return hr;
	::CoTaskMemFree(PathID);

	std::wstring title = path.filename();
	LPITEMIDLIST ItemID = nullptr;
	if (const auto hr = pFolder->ParseDisplayName(nullptr, nullptr, std::data(title), unusedArg1, &ItemID, &Attribs); FAILED(hr)) return hr;

	std::array idList = {
		LPCITEMIDLIST(ItemID)
	};

	// ここで IDataObject を取得する
	if (const auto hr = pFolder->GetUIObjectOf(nullptr, UINT(std::size(idList)), std::data(idList), IID_IDataObject, nullptr, (void**)ppDataObject); FAILED(hr)) return hr;
	::CoTaskMemFree(ItemID);

	return S_OK;
}

} // namespace cxx

/*!
 * @brief ドキュメントのIDataObjectを取得する
 *
 * Windowsシステムからドキュメントのファイルパスを表すIDataObjectを取得する。
 *
 * 独自に CF_UNICODETEXT 形式でファイルパスを格納するようになっている。
 */
HRESULT CEditDoc::GetDataObject(LPDATAOBJECT *ppDataObject) const
{
	// 出力値をクリアする
	*ppDataObject = nullptr;

	const auto cFilePath = m_cDocFile.GetFilePathClass();
	if (!cFilePath.IsValidPath()) {
		return S_FALSE;
	}

	const auto path = std::filesystem::path(cFilePath);
	if (const auto hr = cxx::MakeDataObject(ppDataObject, path); FAILED(hr)) return hr;

	// UNICODETEXT 形式のデータを作って追加する
	cxx::GlobalWString hGlobal{ path.native() };

	FORMATETC format{};
	format.cfFormat = CF_UNICODETEXT;
	format.dwAspect = DVASPECT_CONTENT;
	format.lindex   = -1;
	format.tymed    = TYMED_HGLOBAL;

	STGMEDIUM medium{};
	medium.tymed	= TYMED_HGLOBAL;
	medium.hGlobal	= hGlobal.release();

	return (*ppDataObject)->SetData(&format, &medium, TRUE);
}
