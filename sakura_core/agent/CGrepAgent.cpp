/*! @file */
/*
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "StdAfx.h"
#include "agent/CGrepAgent.h"
#include "CEditApp.h"
#include "basis/GrepInfo.h"
#include "grep/CGrepEnumKeys.h"
#include "grep/CGrepEnumFilterFiles.h"
#include "grep/CGrepExceptFileRegexps.h"
#include "grep/CGrepEnumFilterFolders.h"
#include "agent/CSearchAgent.h"
#include "cmd/CViewCommander_inline.h"	//GetOpeBlk
#include "dlg/CDlgCancel.h"
#include "_main/CAppMode.h"
#include "_main/CMutex.h"
#include "env/CShareData.h"
#include "env/CSakuraEnvironment.h"
#include "env/CAppNodeManager.h"
#include "cmd/COpeBlk.h"
#include "window/CEditWnd.h"
#include "charset/CCodeMediator.h"
#include "extmodule/CUchardet.h"
#include "view/colors/CColorStrategy.h"
#include "charset/CCodeFactory.h"
#include "charset/CCodeBase.h"
#include "charset/CCodePage.h"
#include "io/CFileLoad.h"
#include "io/CBinaryStream.h"
#include "util/window.h"
#include "util/module.h"
#include "util/string_ex2.h"
#include "util/file.h"
#include "util/file/FileHandle.hpp"
#include "grep/GrepMessageFormat.h"
#include "debug/CRunningTimer.h"
#include "apiwrap/StdApi.h"
#include "apiwrap/StdControl.h"
#include "CSelectLang.h"
#include "sakura_rc.h"
#include "config/system_constants.h"

#include <array>
#include <filesystem>
#include <numeric>
#include <memory>
#include <ranges>

#define UICHECK_INTERVAL_MILLISEC 100	// UI確認の時間間隔
#define ADDTAIL_INTERVAL_MILLISEC 50	// 結果出力の時間間隔
#define UIFILENAME_INTERVAL_MILLISEC 15	// Cancelダイアログのファイル名表示更新間隔

namespace grep {

/*!
	@brief 「Grep実行中」のダイアログ。中断を受け付けて進み具合を表示する

	DoModeless() で出し、初期表示は OnInitDialog() で行う。
*/
class CDlgGrepRunning : public CDlgCancel, public IGrepProgress {
public:
	bool IsCheckTime() override
	{
		return IsIntervalPassed( m_nextCheckTime, UICHECK_INTERVAL_MILLISEC );
	}

	bool IsFileNameTime() override
	{
		return IsIntervalPassed( m_nextFileNameTime, UIFILENAME_INTERVAL_MILLISEC );
	}

	bool IsCancelRequested() override
	{
		/* 処理中のユーザー操作を可能にする */
		/* 中断ボタン押下チェック */
		return !::BlockingHook( GetHwnd() ) || IsCanceled();
	}

	void ApplyRealTimeView() override
	{
		CEditWnd::getInstance()->SetDrawSwitchOfAllViews(
			0 != ::IsDlgButtonChecked( GetHwnd(), IDC_CHECK_REALTIMEVIEW )
		);
	}

	void SetHitCount( int nHitCount ) override
	{
		ApiWrap::DlgItem_SetText( GetHwnd(), IDC_STATIC_HITCOUNT, std::to_wstring( nHitCount ).c_str() );
	}

	void SetFileName( std::wstring_view fileName ) override
	{
		ApiWrap::DlgItem_SetText( GetHwnd(), IDC_STATIC_CURFILE, std::wstring( fileName ).c_str() );
	}

	void SetFolder( std::wstring_view folder ) override
	{
		ApiWrap::DlgItem_SetText( GetHwnd(), IDC_STATIC_CURPATH, std::wstring( folder ).c_str() );
	}

protected:
	BOOL OnInitDialog( HWND hwndDlg, WPARAM wParam, LPARAM lParam ) override
	{
		const BOOL bRet = CDlgCancel::OnInitDialog( hwndDlg, wParam, lParam );
		SetHitCount( 0 );
		SetFileName( L" " );	// 2002/09/09 Moca add
		::CheckDlgButton( GetHwnd(), IDC_CHECK_REALTIMEVIEW, GetDllShareData().m_Common.m_sSearch.m_bGrepRealTimeView );	// 2003.06.23 Moca
		return bRet;
	}

private:
	//! 前回の時機から nInterval ミリ秒を過ぎたかを返す(過ぎていれば、次の時機を今から nInterval ミリ秒後にする)
	static bool IsIntervalPassed( ULONGLONG& nNextTime, ULONGLONG nInterval )
	{
		const ULONGLONG nNow = ::GetTickCount64();
		if( nNow <= nNextTime ){
			return false;
		}
		nNextTime = nNow + nInterval;
		return true;
	}

	ULONGLONG	m_nextCheckTime = 0;		//!< この時刻を過ぎたら、処理中にユーザーによるUI操作が行われていないか確認する
	ULONGLONG	m_nextFileNameTime = 0;		//!< この時刻を過ぎたら、Cancelダイアログのファイル名表示を更新する
};

/*!
	@brief Grep の結果を、結果の文書に足す(-GOPT=U なら、文書の文字コードで標準出力に書く)
*/
class CGrepOutputToView : public IGrepOutputTarget {
public:
	CGrepOutputToView( CEditView* pcEditView, bool bStdout )
		: m_pcEditView( pcEditView )
		, m_bStdout( bStdout )
	{
	}

	void Append( const CNativeW& cmem ) override
	{
		if( m_bStdout ){
			if( m_bFailed ){
				return;
			}
			HANDLE out = ::GetStdHandle(STD_OUTPUT_HANDLE);
			if( out && out != INVALID_HANDLE_VALUE ){
				CMemory cmemOut;
				std::unique_ptr<CCodeBase> pcCodeBase( CCodeFactory::CreateCodeBase(
						m_pcEditView->GetDocument()->GetDocumentEncoding(), 0) );
				pcCodeBase->UnicodeToCode( cmem, &cmemOut );
				DWORD dwWrite = 0;
				const DWORD dwLength = cmemOut.GetRawLength();
				// ディスクがいっぱい・パイプの受け側が先に終わったなど
				m_bFailed = !::WriteFile(out, cmemOut.GetRawPtr(), dwLength, &dwWrite, nullptr) || dwWrite != dwLength;
			}
		}else{
			m_pcEditView->CancelMouseSelect();	// マウスによる範囲選択中は足せない
			m_pcEditView->GetCommander().Command_ADDTAIL( cmem.GetStringPtr(), cmem.GetStringLength() );
			m_pcEditView->GetCommander().Command_GOFILEEND( false );
			if( !CEditWnd::getInstance()->UpdateTextWrap() ){	// 折り返し方法関連の更新
				CEditWnd::getInstance()->RedrawAllViews( m_pcEditView );	//	他のペインの表示を更新
			}
		}
	}

	bool IsDrawing() const override
	{
		return m_pcEditView->GetDrawSwitch();
	}

	bool IsFailed() const override
	{
		return m_bFailed;
	}

private:
	CEditView*	m_pcEditView;	//!< 結果の文書のビュー
	bool		m_bStdout;		//!< 標準出力に書くか(-GOPT=U)
	bool		m_bFailed = false;	//!< 標準出力に書けなかったか
};

//! 大きいファイルの読んだ割合を、前回の表示から 5% 以上進んだら表示する
void ShowReadPercent( IGrepProgress* pProgress, const wchar_t* pszFile, int nPercent, int& nOldPercent )
{
	if( nPercent - nOldPercent < 5 ){
		return;
	}
	nOldPercent = nPercent;
	pProgress->SetFileName( std::format( L"{} ({:3d}%)", pszFile, nPercent ) );
}

/*!
	@brief 処理中のユーザー操作を受け付け、中断されたかを返す

	確かめる時機(IGrepProgress::IsCheckTime())でなければ何もしない。
	時機なら、メッセージを処理し、中断ボタンとリアルタイム表示のチェックボックスを確かめる。

	@param[in]	pProgress	中断の確認と進み具合の表示
	@retval true	中断する
*/
bool IsGrepCanceled( IGrepProgress* pProgress )
{
	if( !pProgress->IsCheckTime() ){
		return false;
	}
	/* 処理中のユーザー操作を可能にする */
	if( pProgress->IsCancelRequested() ){
		return true;
	}
	/* 表示設定をチェック */
	pProgress->ApplyRealTimeView();
	return false;
}

//! 中断されたか、結果を出力先に書けなくなったかを返す(どちらでも、次のファイルに進まない)
bool IsGrepStopped( IGrepProgress* pProgress, const IGrepOutputTarget* pOutput )
{
	return IsGrepCanceled( pProgress ) || pOutput->IsFailed();
}

/*!
	@brief スコープを抜けるときに、中断のフラグを立てる

	ワーカーの終わりを待つ前に立てて、ワーカーを早く止める。
*/
class CCancelOnExit {
public:
	/*!
		@param[in,out]	bCancel	スコープを抜けるときに立てる中断のフラグ(このオブジェクトより長く残す)
	*/
	explicit CCancelOnExit( std::atomic<bool>& bCancel )
		: m_bCancel( bCancel )
	{
	}

	CCancelOnExit( const CCancelOnExit& ) = delete;
	CCancelOnExit& operator = ( const CCancelOnExit& ) = delete;

	//! 中断のフラグを立てる
	~CCancelOnExit()
	{
		m_bCancel = true;
	}

private:
	std::atomic<bool>&	m_bCancel;	//!< 中断のフラグ
};

/*!
	@brief DoGrep() が始めに変えた状態を、戻るときに戻す

	Grep 実行中のフラグ、出力先のビューの「元に戻すを記録しない」のフラグと操作ブロック(AddRef() した分)、
	表示処理の ON/OFF(切り替えた後だけ)を戻す。
	エラーで戻るときは、メッセージを出す前に Restore() を呼ぶ。例外で抜けるときは、デストラクターで戻す。
*/
class CGrepRunningRestorer {
public:
	/*!
		@param[in,out]	bGrepRunning	Grep 実行中のフラグ(立てた後に作る。このオブジェクトより長く残す)
		@param[in,out]	pcViewDst		出力先のビュー(m_bDoing_UndoRedo を立て、操作ブロックを AddRef() した後に作る)
	*/
	CGrepRunningRestorer( bool& bGrepRunning, CEditView* pcViewDst ) noexcept
		: m_bGrepRunning( bGrepRunning )
		, m_pcViewDst( pcViewDst )
	{
	}

	CGrepRunningRestorer( const CGrepRunningRestorer& ) = delete;
	CGrepRunningRestorer& operator = ( const CGrepRunningRestorer& ) = delete;

	//! まだ戻していなければ戻す
	~CGrepRunningRestorer()
	{
		Restore();
	}

	//! 表示処理の ON/OFF を切り替えたときに、切り替える前の値を渡す(戻すときは、すべてのビューをこの値にする)
	void SetDrawSwitchOld( bool bDrawSwitchOld ) noexcept
	{
		m_optDrawSwitchOld = bDrawSwitchOld;
	}

	//! 状態を戻す(2 回目からは何もしない)
	void Restore()
	{
		if( m_bRestored ){
			return;
		}
		m_bRestored = true;
		m_pcViewDst->SetUndoBuffer();
		m_bGrepRunning = false;
		m_pcViewDst->m_bDoing_UndoRedo = false;
		if( m_optDrawSwitchOld.has_value() ){
			CEditWnd::getInstance()->SetDrawSwitchOfAllViews( *m_optDrawSwitchOld );
		}
	}

private:
	bool&				m_bGrepRunning;		//!< Grep 実行中のフラグ
	CEditView*			m_pcViewDst;		//!< 出力先のビュー
	std::optional<bool>	m_optDrawSwitchOld;	//!< 表示処理の ON/OFF を切り替える前の値(切り替えるまでは空)
	bool				m_bRestored = false;	//!< 戻したか
};

/*!
	@brief 1 つのフォルダーの中のファイルを並列に検索するときの、ワーカーごとの正規表現を作る

	編集中のテキストの検索(:HWND:)・Grep置換・単語単位は直列のままにする(空を返す)。
	単語単位は、文字の種類の判定が文字幅のキャッシュ(スレッドセーフでない)を使うため。
	正規表現でなければコンパイルはしない(数だけ作る)。

	@param[in]	pattern		検索パターン(SetPattern() でコンパイル済み)
	@param[in]	gi			Grep実行の入力一式
	@param[in]	bHwnd		編集中のテキストを検索するか
	@param[in]	nMaxThreads	スレッドの数の上限(コア数でも抑える。コアが 1 つか、数が取れないときは 2 とみなす。1 なら直列)
	@return ワーカーごとの正規表現。並列にしないとき・作れなかったときは空
*/
std::vector<std::unique_ptr<CBregexp>> CreateWorkerRegexps( const CSearchStringPattern& pattern, const GrepInfo& gi, bool bHwnd, size_t nMaxThreads )
{
	std::vector<std::unique_ptr<CBregexp>> vRegexps;
	if( bHwnd || gi.bGrepReplace || gi.sGrepSearchOption.bWordOnly ){
		return vRegexps;
	}
	// コアが 1 つ(または数が取れずに 0)の環境でも、2 スレッドで並列に検索する(上限が 1 なら直列のまま)
	const size_t nThreads = std::min<size_t>( nMaxThreads, std::max<size_t>( 2, std::thread::hardware_concurrency() ) );
	for( size_t i = 0; 1 < nThreads && i < nThreads; ++i ){
		auto pRegexp = std::make_unique<CBregexp>();
		if( !pattern.CompileRegexp( *pRegexp ) ){
			vRegexps.clear();
			break;
		}
		vRegexps.push_back( std::move( pRegexp ) );
	}
	return vRegexps;
}

/*!
	@brief 検索したファイルの合計(KB)に、ファイル 1 つの大きさを足す

	1KB に満たない端数は切り上げる。足すと上限(10000KB、約 10MB)を超えるなら足さずに、false を返す。
	ファイルの大きさは 64 ビットのまま比べるので、2TB を超えるファイルでも合計は負にならず、あふれない。

	@param[in,out]	nWorkKB		今までの合計(KB。0 以上、上限以下)。足せたときだけ、足した後の合計にする
	@param[in]		nFileSize	足すファイルの大きさ(バイト)
	@retval true	足した
	@retval false	足すと上限を超えるので、足さなかった(nWorkKB は変えない)
*/
bool AddFileSizeKB( int& nWorkKB, ULONGLONG nFileSize )
{
	constexpr ULONGLONG LIMIT_KB = 10000;
	const ULONGLONG nFileSizeKB = nFileSize / 1024 + ( 0 != nFileSize % 1024 ? 1 : 0 );
	const ULONGLONG nSumKB = static_cast<ULONGLONG>( nWorkKB ) + nFileSizeKB;
	if( LIMIT_KB < nSumKB ){
		return false;
	}
	nWorkKB = static_cast<int>( nSumKB );
	return true;
}

/*!
	@brief 結果に出す、ファイル・フォルダーのエラーの行を作る

	理由が取れたときは、文言の末尾の改行の前に、空白を挟んで Windows のメッセージを付ける。
	メッセージは OS の言語で出る。理由が取れないとき(0、またはメッセージの無いコード)は付けない。

	@param[in]	pszFormat	文言(%s にパスが入る。末尾に改行がある)
	@param[in]	pszPath		ファイル・フォルダーのパス
	@param[in]	dwError		理由(Windows のエラーコード。取れなかったときは 0)
	@return	結果に足す 1 行(末尾の改行を含む)
*/
static std::wstring FormatPathError( const WCHAR* pszFormat, const WCHAR* pszPath, DWORD dwError )
{
	CNativeW cmemLine( pszFormat );
	cmemLine.Replace( L"%s", pszPath );
	std::wstring strLine( cmemLine.GetStringPtr(), cmemLine.GetStringLength() );

	std::array<WCHAR, 512> szReason{};
	DWORD nReasonLen = 0;
	if( dwError != 0 ){
		nReasonLen = ::FormatMessageW( FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, dwError,
			MAKELANGID( LANG_NEUTRAL, SUBLANG_DEFAULT ), szReason.data(), DWORD( szReason.size() ), nullptr );
	}
	// メッセージの末尾の改行と空白は落とす
	std::wstring_view reason( szReason.data(), nReasonLen );
	reason = reason.substr( 0, reason.find_last_not_of( L"\r\n " ) + 1 );
	if( reason.empty() ){
		return strLine;
	}
	strLine.insert( strLine.find_last_not_of( L"\r\n" ) + 1, std::wstring( L" " ).append( reason ) );
	return strLine;
}

//! 結果に出す「ファイルを開けなかった」行を作る(理由の付け方は FormatPathError() を参照)
std::wstring FormatFileOpenError( const WCHAR* pszFullPath, DWORD dwError )
{
	return FormatPathError( LS(STR_GREP_ERR_FILEOPEN), pszFullPath, dwError );
}

//! 結果に出す「フォルダーを読めなかった」行を作る(理由の付け方は FormatPathError() を参照)
std::wstring FormatFolderReadError( const WCHAR* pszFolder, DWORD dwError )
{
	return FormatPathError( LS(STR_GREP_ERR_FOLDERREAD), pszFolder, dwError );
}

/*!
	@brief 編集中のテキストの検索(:HWND:)で、対象が自分のウィンドウなら、自分の文書の今の行数を返す

	対象が自分のウィンドウ(結果のウィンドウで「編集中のテキストから検索」をしたとき)は、
	対象と出力先が同じ文書になる。行数はメッセージで聞かず、自分の文書から直接取る。

	@param[in]	hWndTarget	対象のウィンドウ。nullptr(ファイルを検索する)なら空を返す
	@param[in]	hWndSelf	自分のウィンドウ
	@param[in]	cDocLineMgr	自分の文書の行
	@return	行数。対象がほかのウィンドウ・ファイルなら空(今の行数まで読む)
*/
std::optional<int> GetTargetLineCount( const HWND__* hWndTarget, const HWND__* hWndSelf, const CDocLineMgr& cDocLineMgr )
{
	if( !hWndTarget || hWndTarget != hWndSelf ){
		return std::nullopt;
	}
	return int( cDocLineMgr.GetLineCount() );
}

/*!
	@brief Grep の文字コードセットの指定が使える値かを返す

	ダイアログは一覧から選ぶが、マクロの 5 番目の引数と -GCODE は値を確かめずに渡ってくる。
	UTF-16 のコードページ番号(1200・1201)は、CFileLoad::FileOpen() が UTF-16 として読むので使える値とする。

	@param[in]	nCharSet	文字コードセットの指定
	@retval true	使える(自動判別・文字コードセット・使えるコードページ)
	@retval false	使えない
*/
bool IsValidGrepCharSet( ECodeType nCharSet )
{
	return CODE_AUTODETECT == nCharSet
		|| 1200 == nCharSet
		|| 1201 == nCharSet
		|| IsValidCodeOrCPType( nCharSet );
}

/*!
	@brief 開いているファイル・フォルダーの、実際のパスを返す

	@param[in]	hFile	ファイル・フォルダーのハンドル
	@param[in]	dwFlags	パスの形(GetFinalPathNameByHandleW() の dwFlags)
	@return	実際のパス。取れないときは空
*/
static std::wstring GetFinalPath( HANDLE hFile, DWORD dwFlags )
{
	const DWORD cchPath = ::GetFinalPathNameByHandleW( hFile, nullptr, 0, dwFlags );
	if( 0 == cchPath ){
		return {};
	}
	std::wstring strPath( cchPath, L'\0' );
	const DWORD cchCopied = ::GetFinalPathNameByHandleW( hFile, strPath.data(), cchPath, dwFlags );
	if( 0 == cchCopied || cchPath <= cchCopied ){
		return {};
	}
	strPath.resize( cchCopied );
	return strPath;
}

/*!
	@brief 標準出力がディスクのファイルなら、そのファイルの名前とボリューム・ファイルの番号を返す

	-GOPT=U の結果を、検索するフォルダーの中のファイルに受けると、書いている結果をそのファイルから読んで検索する。
	そのファイルを検索・置換の対象から外すのに使う。

	@param[in]	bStdout	標準出力に書くか(-GOPT=U)
	@return	標準出力を受けるファイル。bStdout が false のとき・標準出力がディスクのファイルでない(コンソール・パイプ)とき・情報を取れないときは空
*/
std::optional<SGrepStdoutFile> GetStdoutFile( bool bStdout )
{
	if( !bStdout ){
		return std::nullopt;
	}
	HANDLE hOut = ::GetStdHandle( STD_OUTPUT_HANDLE );
	if( !hOut || INVALID_HANDLE_VALUE == hOut || FILE_TYPE_DISK != ::GetFileType( hOut ) ){
		return std::nullopt;
	}
	BY_HANDLE_FILE_INFORMATION info{};
	if( !::GetFileInformationByHandle( hOut, &info ) ){
		return std::nullopt;
	}
	// ファイル名は、対象のファイルを開いて比べる前の絞り込みに使う
	const std::wstring strPath = GetFinalPath( hOut, FILE_NAME_NORMALIZED );
	if( strPath.empty() ){
		return std::nullopt;
	}
	return SGrepStdoutFile{
		strPath.substr( strPath.find_last_of( L'\\' ) + 1 ),
		info.dwVolumeSerialNumber,
		( static_cast<ULONGLONG>( info.nFileIndexHigh ) << 32 ) | info.nFileIndexLow
	};
}

/*!
	@brief フォルダーの中のファイルが、標準出力を受けるファイルかを返す

	名前が同じときだけファイルを開き、ボリュームとファイルの番号で比べる。
	パスの書き方(大文字・小文字、短い名前など)が違っても、同じファイルなら同じとする。

	@param[in]	folder		検索するフォルダー(末尾の \ は無い)
	@param[in]	file		フォルダーからの相対のファイル名(検索キーにフォルダーを含むと sub\a.txt の形)
	@param[in]	stdoutFile	標準出力を受けるファイル(GetStdoutFile() の結果)
*/
bool IsStdoutFile( std::wstring_view folder, std::wstring_view file, const SGrepStdoutFile& stdoutFile )
{
	// 名前が違えば開かない(対象のファイルをすべて開き直すと遅くなるため)
	if( const auto name = file.substr( file.find_last_of( L"\\/" ) + 1 );
		CSTR_EQUAL != ::CompareStringOrdinal( name.data(), int( name.length() ), stdoutFile.strName.c_str(), int( stdoutFile.strName.length() ), TRUE ) ){
		return false;
	}
	// 属性だけを読む(書き込み中のファイルでも、共有の指定によらず開ける)
	const std::wstring strPath = std::format( L"{}\\{}", folder, file );
	HANDLE hFile = ::CreateFileW( strPath.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr );
	if( INVALID_HANDLE_VALUE == hFile ){
		return false;
	}
	BY_HANDLE_FILE_INFORMATION info{};
	const bool bGotInfo = ::GetFileInformationByHandle( hFile, &info ) != FALSE;
	::CloseHandle( hFile );
	return bGotInfo
		&& info.dwVolumeSerialNumber == stdoutFile.dwVolumeSerialNumber
		&& ( ( static_cast<ULONGLONG>( info.nFileIndexHigh ) << 32 ) | info.nFileIndexLow ) == stdoutFile.nFileIndex;
}

/*!
	@brief フォルダーの実際のパスを返す(ジャンクション・シンボリックリンクは、たどった先のパスになる)

	IsSameOrUpperFolder() で比べるためのもので、表示には使わない。
	ドライブ文字の無いボリュームでも取れるように、\Device\ で始まる形で取る。

	@param[in]	strFolder	フォルダー(末尾の \ は無い)
	@return	実際のパス。取れないときは空
*/
static std::wstring GetRealFolderPath( const std::wstring& strFolder )
{
	// 末尾に \ を付ける(C: だけだと、C ドライブのカレントフォルダーになるため)
	try{
		const auto hFolder = cxx::FileHandle::CreateFileW( strFolder + L"\\", FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr );
		return GetFinalPath( hFolder.get(), FILE_NAME_NORMALIZED | VOLUME_NAME_NT );
	}catch( const std::system_error& ){
		// 開けない(先のフォルダーが無い、アクセス拒否、パスが長すぎるなど)
		return {};
	}
}

/*!
	@brief upper が folder と同じフォルダーか、その上のフォルダーかを返す

	@param[in]	upper	フォルダーの実際のパス。空なら false を返す
	@param[in]	folder	フォルダーの実際のパス
*/
bool IsSameOrUpperFolder( std::wstring_view upper, std::wstring_view folder )
{
	// ボリュームのルートだけは、末尾に \ が付く
	if( upper.ends_with( L'\\' ) ){
		upper.remove_suffix( 1 );
	}
	if( upper.empty() || folder.length() < upper.length() ){
		return false;
	}
	const auto nLength = int( upper.length() );
	return ( folder.length() == upper.length() || L'\\' == folder[upper.length()] )
		&& CSTR_EQUAL == ::CompareStringOrdinal( upper.data(), nLength, folder.data(), nLength, TRUE );
}

} // namespace grep

/*!
 * 指定された文字列をタイプ別設定に従ってエスケープする
 */
inline CNativeW EscapeStringLiteral( const STypeConfig& type, const CNativeW& cmemString )
{
	CNativeW cmemWork2( cmemString );
	if( FALSE == type.m_ColorInfoArr[COLORIDX_WSTRING].m_bDisp ){
		// 2011.11.28 色指定が無効ならエスケープしない
	}else
	if( type.m_nStringType == STRING_LITERAL_CPP || type.m_nStringType == STRING_LITERAL_CSHARP
		|| type.m_nStringType == STRING_LITERAL_PYTHON ){	/* 文字列区切り記号エスケープ方法 */
		cmemWork2.Replace( L"\\", L"\\\\" );
		cmemWork2.Replace( L"\'", L"\\\'" );
		cmemWork2.Replace( L"\"", L"\\\"" );
	}else if( type.m_nStringType == STRING_LITERAL_PLSQL ){
		cmemWork2.Replace( L"\'", L"\'\'" );
		cmemWork2.Replace( L"\"", L"\"\"" );
	}
	return cmemWork2;
}

/*!
 * パスリストを文字列化する
 */
template<class ContainerType>
std::wstring FormatPathList( const ContainerType& containter )
{
	std::wstring strPatterns;
	bool firstItem = true;
	for( const auto& pattern : containter ){
		// パスリストは ':' で区切る(2つ目以降の前に付加する)
		if( firstItem ){
			firstItem = false;
		}else {
			strPatterns += L';';
		}

		// ';' を含むパス名は引用符で囲む
		if( std::wstring::npos != std::wstring_view( pattern ).find( L';' ) ){
			strPatterns += L'"';
			strPatterns += pattern;
			strPatterns += L'"';
		}else{
			strPatterns += pattern;
		}
	}
	return strPatterns;
}

class CFileLoadOrWnd{
	CFileLoad m_cfl;
	HWND m_hWnd;
	int m_nLineCurrent;
	int m_nLineNum;
	std::optional<int> m_optMaxLineNum;	//!< 編集中のテキストを読む行数の上限(空なら今の行数まで)
public:
	CFileLoadOrWnd(const SEncodingConfig& encode, HWND hWnd, std::optional<int> optMaxLineNum = std::nullopt)
		: m_cfl(encode)
		, m_hWnd(hWnd)
		, m_nLineCurrent(0)
		, m_nLineNum(0)
		, m_optMaxLineNum(optMaxLineNum)
	{
	}
	~CFileLoadOrWnd() = default;
	ECodeType FileOpen(const WCHAR* pszFile, bool bBigFile, ECodeType charCode, int nFlag)
	{
		if( m_hWnd ){
			DWORD_PTR dwMsgResult = 0;
			if( 0 == ::SendMessageTimeout(m_hWnd, MYWM_GETLINECOUNT, 0, 0, SMTO_NORMAL, 10000, &dwMsgResult) ){
				// エラーかタイムアウト(理由は GetLastError() で取れる。タイムアウトなら ERROR_TIMEOUT)
				throw CError_FileOpen( ::GetLastError() );
			}
			m_nLineCurrent = 0;
			m_nLineNum = (int)dwMsgResult;
			m_nLineNum = std::min( m_nLineNum, m_optMaxLineNum.value_or( m_nLineNum ) );
			::SendMessageAny(m_hWnd, MYWM_GETFILEINFO, 0, 0);
			const EditInfo* editInfo = &GetDllShareData().m_sWorkBuffer.m_EditInfo_MYWM_GETFILEINFO;
			return editInfo->m_nCharCode;
		}
		return m_cfl.FileOpen(pszFile, bBigFile, charCode, nFlag);
	}
	EConvertResult ReadLine(CNativeW* buffer, CEol* pcEol){
		if( m_hWnd ){
			const int max_size = (int)GetDllShareData().m_sWorkBuffer.GetWorkBufferCount<const WCHAR>();
			const WCHAR* pLineData = GetDllShareData().m_sWorkBuffer.GetWorkBuffer<const WCHAR>();
			buffer->SetStringHoldBuffer(L"", 0);
			if( m_nLineNum <= m_nLineCurrent ){
				return RESULT_FAILURE;
			}
			int nLineOffset = 0;
			int nLineLen = 0; //初回用仮値
			do{
				// m_sWorkBuffer#m_Workの排他制御。外部コマンド出力/TraceOut/Diffが対象
				LockGuard<CMutex> guard( CShareData::GetMutexShareWork() );
				{
					nLineLen = (int)::SendMessageAny(m_hWnd, MYWM_GETLINEDATA, m_nLineCurrent, nLineOffset);
					if( nLineLen == 0 ){ return RESULT_FAILURE; } // EOF => 正常終了
					if( nLineLen < 0 ){ return RESULT_FAILURE; } // 何かエラー
					buffer->AllocStringBuffer(max_size);
					buffer->AppendString(pLineData, t_min(nLineLen, max_size));
				}
				nLineOffset += max_size;
			}while(max_size < nLineLen);
			if( 0 < nLineLen ){
				if( 1 < nLineLen && (*buffer)[nLineLen - 2] == WCODE::CR &&
						(*buffer)[nLineLen - 1] == WCODE::LF){
					pcEol->SetType(EEolType::cr_and_lf);
				}else{
					pcEol->SetTypeByString(buffer->GetStringPtr() + nLineLen - 1, 1);
				}
			}
			m_nLineCurrent++;
			return RESULT_COMPLETE;
		}
		return m_cfl.ReadLine(buffer, pcEol);
	}
	LONGLONG GetFileSize(){
		if( m_hWnd ){
			return 0;
		}
		return m_cfl.GetFileSize();
	}
	int GetPercent() const{
		if( m_hWnd ){
			return (int)(m_nLineCurrent * 100.0 / m_nLineNum);
		}
		return m_cfl.GetPercent();
	}
	
	void FileClose(){
		if( m_hWnd ){
			return;
		}
		m_cfl.FileClose();
	}
};

CGrepAgent::CGrepAgent()
{
}

ECallbackResult CGrepAgent::OnBeforeClose()
{
	//GREP処理中は終了できない
	if( m_bGrepRunning ){
		// アクティブにする
		ActivateFrameWindow( CEditWnd::getInstance()->GetHwnd() );	//@@@ 2003.06.25 MIK
		TopInfoMessage(
			CEditWnd::getInstance()->GetHwnd(),
			LS(STR_GREP_RUNNINNG)
		);
		return CALLBACK_INTERRUPT;
	}
	return CALLBACK_CONTINUE;
}

bool CGrepAgent::IsRunning()
{
	const auto pcGrepAgent = CEditApp::getInstance()->m_pcGrepAgent;
	return pcGrepAgent && pcGrepAgent->m_bGrepRunning;
}

//! Grep の実行中は保存しない(途中までの結果がファイルになり、Grep モードも外れるため)
ECallbackResult CGrepAgent::OnCheckSave([[maybe_unused]] SSaveInfo* pSaveInfo)
{
	if( m_bGrepRunning ){
		TopInfoMessage( CEditWnd::getInstance()->GetHwnd(), LS(STR_GREP_RUNNINNG) );
		return CALLBACK_INTERRUPT;
	}
	return CALLBACK_CONTINUE;
}

void CGrepAgent::OnAfterSave([[maybe_unused]] const SSaveInfo& sSaveInfo)
{
	// 名前を付けて保存から再ロードが除去された分の不足処理を追加（ANSI版との差異）	// 2009.08.12 ryoji
	m_bGrepMode = false;	// grepウィンドウは通常ウィンドウ化
	CAppMode::getInstance()->m_szGrepKey[0] = L'\0';
}

/*!
	@date 2014.03.09 novice 最後の\\を取り除くのをやめる(d:\\ -> d:になる)
*/
void CGrepAgent::CreateFolders( const WCHAR* pszPath, std::vector<std::wstring>& vPaths )
{
	std::wstring strPath( pszPath );
	const int nPathLen = static_cast<int>( strPath.length() );

	WCHAR* token;
	int nPathPos = 0;
	while( nullptr != (token = my_strtok<WCHAR>( strPath.data(), nPathLen, &nPathPos, L";")) ){
		std::wstring strTemp( token );
		// パスに含まれる '"' を削除する
		strTemp.erase( std::remove( strTemp.begin(), strTemp.end(), L'"' ), strTemp.end() );
		/* ロングファイル名を取得する */
		WCHAR szTmp2[_MAX_PATH];
		if( ::GetLongFileName( strTemp.c_str(), szTmp2 ) ){
			vPaths.push_back( szTmp2 );
		}else{
			vPaths.emplace_back( strTemp );
		}
	}
}

/*! 最後の\\を取り除く
	@date 2014.03.09 novice 新規作成
*/
std::wstring CGrepAgent::ChopYen( const std::wstring& str )
{
	std::wstring dst = str;
	size_t nPathLen = dst.length();

	// 最後のフォルダー区切り記号を削除する
	// [A:\]などのルートであっても削除
	for(size_t i = 0; i < nPathLen; i++ ){
		if( L'\\' == dst[i] && i == nPathLen - 1 ){
			dst.resize( nPathLen - 1 );
			break;
		}
	}

	return dst;
}

/*!
	@brief 結果を出力先に足す

	足す直前の時刻を覚える(途中の結果を足す間隔を測るのに使う)。
*/
void CGrepAgent::AppendResult( IGrepOutputTarget& output, const CNativeW& cmem )
{
	m_lastAddTailTime = ::GetTickCount64();
	output.Append( cmem );
}

/*!
	@brief 読めなかったフォルダーを、出力していない結果の末尾に足す

	同じフォルダーでも、ファイルの指定ごとに失敗し、サブフォルダーの列挙でも失敗する。
	1 回の Grep で、フォルダー 1 つに 1 行だけ出す(理由は初めのもの)。

	@param[in,out]	cmemMessage	出力していない結果
	@param[in]		vErrors		読めなかったフォルダー(CGrepEnumFileBase::GetErrors() の結果)
*/
void CGrepAgent::AppendFolderErrors( CNativeW& cmemMessage, const std::vector<SGrepEnumError>& vErrors )
{
	for( const auto& [strFolder, dwError] : vErrors ){
		if( m_reportedFolders.insert( strFolder ).second ){
			const std::wstring strLine = grep::FormatFolderReadError( strFolder.c_str(), dwError );
			cmemMessage.AppendString( strLine.c_str(), strLine.length() );
		}
	}
}

/*!
	@brief ジャンクション・シンボリックリンクをたどってよいかを返す

	先が、今いるフォルダーと同じかその上のフォルダーなら、たどらない(同じファイルを何度も検索し、終わらなくなるため)。
	リンクを続けてたどっているときは、それぞれのリンクの元のフォルダーとも比べる(2 つのフォルダーが互いを指すとき)。
	先の実際のパスを取れないときは、たどる(中を読めなければ、読めなかったフォルダーとして結果に出る)。

	@param[in]	strParent	リンクのあるフォルダー
	@param[in]	strLink		リンクのパス
	@retval true	たどってよい。元のフォルダーを m_linkParents に足した(たどり終えたら、呼び出し元が取り除く)
	@retval false	たどらない(m_linkParents は変えない)
*/
bool CGrepAgent::EnterLinkFolder( const std::wstring& strParent, const std::wstring& strLink )
{
	const std::wstring strTarget = grep::GetRealFolderPath( strLink );
	m_linkParents.emplace_back( grep::GetRealFolderPath( strParent ) );
	if( std::ranges::any_of( m_linkParents, [&strTarget]( const std::wstring& strFolder ){ return grep::IsSameOrUpperFolder( strTarget, strFolder ); } ) ){
		m_linkParents.pop_back();
		return false;
	}
	return true;
}

/*!
	検索対象のフォルダーがすべて存在するフォルダーか

	末尾の \ やルート(C:\)を含むパスでも判定できるよう、FindFirstFile 系の IsDirectory() ではなく
	std::filesystem::is_directory() を使う。フォルダーが空のリストは true(空でよいかは、呼び出し元で確かめる)。
*/
static bool AllFoldersExist( const std::vector<std::wstring>& vPaths )
{
	return std::ranges::all_of( vPaths, []( const std::wstring& path ) {
		std::error_code ec;
		return std::filesystem::is_directory( path, ec );
	} );
}

//! Grep の対象ファイルの指定が、編集中のテキスト(:HWND:)の指定か(ウィンドウがあるかは確かめない)
static bool IsHwndTargetFile( const CNativeW& cmGrepFile )
{
	return cmGrepFile.str().starts_with( L":HWND:" );
}

//! Grep の対象ファイルの指定を、編集中のテキスト(:HWND:)の指定として読んだ結果
enum class EGrepHwndTarget {
	NotHwnd,	//!< :HWND: の指定ではない(ファイルを検索する)
	Invalid,	//!< :HWND: の指定だが、対象のウィンドウが無い
	Valid,		//!< :HWND: の指定で、対象のウィンドウがある
};

/*!
	@brief Grep の対象ファイルの指定が編集中のテキスト(:HWND:)なら、対象のウィンドウと、結果に出す名前・フォルダーを取る

	@param[out]	hWndTarget	対象のウィンドウ
	@param[out]	pmemTitle	見出しの検索対象に出す文字列(「Window:[名前]」)。要らなければ nullptr
	@param[out]	windowName	結果に出すファイル名。パスが空のウィンドウ(無題・Grep の結果など)では「:HWND:[ハンドル]名前」。
							入りきらないときは後ろを切る(先頭のハンドルは残るので、タグジャンプはできる)
	@param[out]	windowPath	結果に出すフォルダー。パスが空のウィンドウでは空
	@param[in]	pszFile		Grep の対象ファイルの指定

	@note windowName と windowPath を _MAX_PATH に固定するのは、SplitPath_FolderAndFile() が出力先の大きさを確かめないため。
	      これより小さい配列を渡すと、コンパイルエラーになる
*/
EGrepHwndTarget GetHwndTitle(HWND& hWndTarget, CNativeW* pmemTitle, std::span<WCHAR, _MAX_PATH> windowName, std::span<WCHAR, _MAX_PATH> windowPath, const WCHAR* pszFile)
{
	hWndTarget = nullptr;	//out引数をクリアする

	constexpr auto& szTargetPrefix = L":HWND:";
	constexpr auto cchTargetPrefix = int(std::size(szTargetPrefix)) - 1;
	if( 0 != wcsncmp(pszFile, szTargetPrefix, cchTargetPrefix) ){
		return EGrepHwndTarget::NotHwnd; // ハンドルGrepではない
	}
	if( 0 >= ::swscanf_s(pszFile + cchTargetPrefix, L"%zx", (size_t*)&hWndTarget) || !IsSakuraMainWindow(hWndTarget) ){
		return EGrepHwndTarget::Invalid; // ハンドルを読み取れなかった、または、対象ウインドウハンドルが存在しない
	}
	if( pmemTitle ){
		const wchar_t* p = L"Window:[";
		pmemTitle->SetStringHoldBuffer(p, 8);
	}
	::SendMessageAny(hWndTarget, MYWM_GETFILEINFO, 0, 0);
	if( EditInfo* editInfo = &(GetDllShareData().m_sWorkBuffer.m_EditInfo_MYWM_GETFILEINFO); '\0' == editInfo->m_szPath[0] ){
		// Grepかアウトプットか無題
		WCHAR szTitle[_MAX_PATH];
		WCHAR szGrep[100];
		editInfo->m_bIsModified = false;
		const EditNode* node = CAppNodeManager::getInstance()->GetEditNode(hWndTarget);
		if( nullptr == node ){
			return EGrepHwndTarget::Invalid; // 編集ウィンドウの一覧に無い(起動中・終了中のウィンドウなど)
		}
		WCHAR* pszTagName = szTitle;
		if( editInfo->m_bIsGrep ){
			// Grepは検索キーとタグがぶつかることがあるので単に(Grep)と表示
			pszTagName = szGrep;
			wcsncpy_s(pszTagName, std::size(szGrep), L"(Grep)", _TRUNCATE);
		}
		CFileNameManager::getInstance()->GetMenuFullLabel_WinListNoEscape(szTitle, int(std::size(szTitle)), editInfo, node->m_nId, -1, nullptr );
#ifdef _WIN64
		auto_sprintf_s(windowName, L":HWND:[%016I64x]%s", hWndTarget, pszTagName);
#else
		auto_sprintf_s(windowName, L":HWND:[%08x]%s", hWndTarget, pszTagName);
#endif
		if( pmemTitle ){
			pmemTitle->AppendString(szTitle);
		}
		windowPath[0] = L'\0';
	}else{
		SplitPath_FolderAndFile(editInfo->m_szPath, windowPath.data(), windowName.data());
		if( pmemTitle ){
			pmemTitle->AppendString(windowName.data());
		}
	}
	if( pmemTitle ){
		pmemTitle->AppendString(L"]");
	}
	return EGrepHwndTarget::Valid;
}


/*!
	@brief 編集中のテキスト(:HWND:)の Grep を始められないときの、エラーの文言を返す

	@param[in]	eHwndTarget		GetHwndTitle() の戻り値
	@param[in]	bGrepReplace	Grep 置換か
	@return エラーの文言(改行は付かない)。始められるとき・:HWND: の指定でないときは nullptr
*/
static const wchar_t* GetHwndTargetError( EGrepHwndTarget eHwndTarget, bool bGrepReplace )
{
	if( EGrepHwndTarget::Invalid == eHwndTarget ){
		return L"HWND handle error.";
	}
	// Grep 置換ダイアログと同じく、編集中のテキストの Grep 置換は受け付けない。
	// 編集中のテキストは書き換えないので、検索だけをして「置換しました」と出すことになるため
	if( EGrepHwndTarget::Valid == eHwndTarget && bGrepReplace ){
		return LS(STR_DLGGREP_THISDOC_ERROR);	//L"対象ファイルに:HWND:は入力できません"
	}
	return nullptr;
}

/*! Grep実行

  @param[in] pcViewDst Grep結果の文書のビュー。出力先を指定しても、アンドゥ・カーソル・描画はこのビューで行う
  @param[in] gi Grep実行の入力一式。検索パターン・検索対象ファイルパターン(!で除外指定)・
                検索対象フォルダー・検索オプション・出力オプションを含む

  @date 2008.12.07 nasukoji	ファイル名パターンのバッファオーバラン対策
  @date 2008.12.13 genta 検索パターンのバッファオーバラン対策
  @date 2012.10.13 novice 検索オプションをクラスごと代入

  @param[in] optProgress 中断の確認と進み具合の表示。指定が無いときは「Grep実行中」のダイアログを出す。nullptr は渡さない
  @param[in] optOutput 結果の出力先。指定が無いときは pcViewDst の文書(-GOPT=U なら標準出力)に足す。nullptr は渡さない。
                       存在しないフォルダーのメッセージは、-GOPT=U のときだけ出力先に足す(それ以外はメッセージボックス)
*/
DWORD CGrepAgent::DoGrep(
	CEditView*				pcViewDst,	//!< [in] Grep結果の文書のビュー
	const GrepInfo&			gi,			//!< [in] Grep実行の入力一式(検索キー・対象・オプション)
	const std::optional<IGrepProgress*>&	optProgress,	//!< [in] 中断の確認と進み具合の表示
	const std::optional<IGrepOutputTarget*>&	optOutput	//!< [in] 結果の出力先
)
{
	MY_RUNNINGTIMER( cRunningTimer, L"CEditView::DoGrep" );
	const auto startTime = std::chrono::steady_clock::now();	// 処理時間の行に使う

	// 再入不可
	if( this->m_bGrepRunning ){
		// かつてはDWORD(-1)を返していた。
		// ・エディタの正常動作中にDoGrepを呼ぶルートはないので例外を投げる動作に変更した。
		// ・例外の種類、メッセージについては今後精査する余地あり。
		// 　・std::runtime_error派生であればなんでもよいと思う。
		// 　・表示機会がないのでメッセージをローカライズする必要はないと思う。
		throw std::domain_error("The DoGrep method is not reentrant");
	}

	this->m_bGrepRunning = true;
	m_replacedFiles.clear();
	m_reportedFolders.clear();
	m_linkParents.clear();	// 中断・例外で抜けると、たどっていた分が残る

	int			nHitCount = 0;
	m_nTargetFiles = 0;
	m_nMatchedFiles = 0;
	//	Jun. 27, 2001 genta	正規表現ライブラリの差し替え
	CBregexp	cRegexp;
	CNativeW	cmemMessage;
	CNativeW	cUnicodeBuffer;
	int			nWork;

	/*
	|| バッファサイズの調整
	*/
	cmemMessage.AllocStringBuffer( 4000 );
	cUnicodeBuffer.AllocStringBuffer( 4000 );

	pcViewDst->m_bDoing_UndoRedo		= true;

	/* アンドゥバッファの処理 */
	if( nullptr != pcViewDst->GetCommander().GetOpeBlk() ){	/* 操作ブロック */
//@@@2002.2.2 YAZAKI NULLじゃないと進まないので、とりあえずコメント。＆NULLのときは、new COpeBlkする。
//		while( NULL != m_pcOpeBlk ){}
//		delete m_pcOpeBlk;
//		m_pcOpeBlk = NULL;
	}
	else {
		pcViewDst->GetCommander().SetOpeBlk(new COpeBlk);
	}
	pcViewDst->GetCommander().GetOpeBlk()->AddRef();

	// 戻るとき(例外で抜けるときも)に、上で変えた状態を戻す
	grep::CGrepRunningRestorer cRestorer( this->m_bGrepRunning, pcViewDst );

	// 文字コードセットの指定を確かめる(マクロ・コマンドラインからは値を確かめずに渡ってくる)
	if( !grep::IsValidGrepCharSet( gi.nGrepCharSet ) ){
		cRestorer.Restore();
		ErrorMessage( pcViewDst->m_hwndParent, LS(STR_GREP_ERR_CHARSET), int(gi.nGrepCharSet) );
		return 0;
	}

	// 置換後文字列の準備
	CNativeW cmemReplace;
	if( gi.bGrepReplace ){
		if( gi.bGrepPaste ){
			// 行データ(行コピー)・矩形選択のデータには対応しない。どちらも普通のテキストとして置換する
			if( !pcViewDst->MyGetClipboardData( cmemReplace ) ){
				cRestorer.Restore();
				ErrorMessage( pcViewDst->m_hwndParent, LS(STR_DLGREPLC_CLIPBOARD) );
				return 0;
			}
			if( GetDllShareData().m_Common.m_sEdit.m_bConvertEOLPaste ){
				CLogicInt len = cmemReplace.GetStringLength();
				wchar_t	*pszConvertedText = new wchar_t[len * 2]; // 全文字\n→\r\n変換で最大の２倍になる
				auto nConvertedTextLen = pcViewDst->m_cCommander.ConvertEol(cmemReplace.GetStringPtr(), len, pszConvertedText);
				cmemReplace.SetString(pszConvertedText, nConvertedTextLen);
				delete [] pszConvertedText;
			}
		}else{
			cmemReplace = gi.cmGrepRep;
		}
	}
	/* 正規表現 */

	//	From Here Jun. 27 genta
	/*
		Grepを行うに当たって検索・画面色分け用正規表現バッファも
		初期化する．これはGrep検索結果の色分けを行うため．

		Note: ここで強調するのは最後の検索文字列であって
		Grep対象パターンではないことに注意
	*/
	//	出力先のビューの検索語・検索オプションは、置換後文字列を用意できてから書き換える。
	//	用意できずに戻ると、検索パターンを作り直さないので、色分けに使う検索パターンと食い違うため。
	pcViewDst->m_bCurSrchKeyMark = true;								/* 検索文字列のマーク */
	pcViewDst->m_strCurSearchKey = gi.cmGrepKey.GetStringPtr();				/* 検索文字列 */
	pcViewDst->m_sCurSearchOption = gi.sGrepSearchOption;						// 検索オプション
	pcViewDst->m_nCurSearchKeySequence = GetDllShareData().m_Common.m_sSearch.m_nSearchKeySequence;
	if (!pcViewDst->RefreshSearchPattern())
	{
		cRestorer.Restore();
		return 0;
	}

	//2014.06.13 別ウィンドウで検索したとき用にGrepダイアログの検索キーを設定
	GetEditWnd().m_cDlgGrep.m_strText = gi.cmGrepKey.GetStringPtr();
	GetEditWnd().m_cDlgGrep.m_bSetText = true;
	GetEditWnd().m_cDlgGrepReplace.m_strText = gi.cmGrepKey.GetStringPtr();
	if( gi.bGrepReplace ){
		GetEditWnd().m_cDlgGrepReplace.m_strText2 = gi.cmGrepRep.GetStringPtr();
	}
	GetEditWnd().m_cDlgGrepReplace.m_bSetText = true;

	// 中断の確認と進み具合の表示。指定が無ければ「Grep実行中」のダイアログを出す
	using CDlgGrepRunningHolder = std::unique_ptr<grep::CDlgGrepRunning>;
	CDlgGrepRunningHolder pcDlgRunning{};
	if( !optProgress.has_value() ){
		pcDlgRunning = std::make_unique<grep::CDlgGrepRunning>();
		if( nullptr == pcDlgRunning->DoModeless( G_AppInstance(), pcViewDst->m_hwndParent, IDD_GREPRUNNING ) ){
			// ダイアログを出せなければ、検索せずに終える
			cRestorer.Restore();
			return 0;
		}
	}
	auto pcProgress = optProgress.value_or( pcDlgRunning.get() );

	//	2007.07.22 genta
	//	バージョン番号取得のため，処理を前の方へ移動した
	CSearchStringPattern pattern;
	{
		/* 検索パターンのコンパイル */
		bool bError;
		if( gi.bGrepReplace && !gi.bGrepPaste ){
			// Grep置換
			// 2015.03.03 Grep置換がoptGlobalじゃないバグを修正
			bError = !pattern.SetPattern(pcViewDst->GetHwnd(), gi.cmGrepKey.GetStringPtr(), gi.cmGrepKey.GetStringLength(),
				cmemReplace.GetStringPtr(), gi.sGrepSearchOption, &cRegexp, true);
		}else{
			bError = !pattern.SetPattern(pcViewDst->GetHwnd(), gi.cmGrepKey.GetStringPtr(), gi.cmGrepKey.GetStringLength(),
				gi.sGrepSearchOption, &cRegexp);
		}
		if( bError ){
			cRestorer.Restore();
			return 0;
		}
	}
	
	// Grepオプションまとめ
	const GrepInfo sGrepOption = gi.Normalized();

	// 結果の出力先。指定が無ければ結果の文書(-GOPT=U なら標準出力)に足す
	using CGrepOutputToViewHolder = std::unique_ptr<grep::CGrepOutputToView>;
	CGrepOutputToViewHolder pcViewOutput{};
	if( !optOutput.has_value() ){
		pcViewOutput = std::make_unique<grep::CGrepOutputToView>( pcViewDst, sGrepOption.bGrepStdout );
	}
	auto pcOutput = optOutput.value_or( pcViewOutput.get() );

	CGrepExceptFileRegexps cExceptFileRegexps;	// 除外ファイル(正規表現)。cGrepEnumKeys の照合関数が参照するので先に宣言する
	CGrepEnumKeys cGrepEnumKeys;
	{
		int nErrorNo = cGrepEnumKeys.SetFileKeys( gi.cmGrepFile.GetStringPtr(), gi.bGrepExceptFileRegexp );
		if( nErrorNo == 0 && !cExceptFileRegexps.Attach( cGrepEnumKeys, GetDllShareData().m_Common.m_sSearch.m_szRegexpLib ) ){
			nErrorNo = 3;
		}
		if( nErrorNo != 0 ){
			cRestorer.Restore();

			const WCHAR* pszErrorMessage = LS(STR_GREP_ERR_ENUMKEYS0);
			if( nErrorNo == 1 ){
				pszErrorMessage = LS(STR_GREP_ERR_ENUMKEYS1);
			}
			else if( nErrorNo == 2 ){
				pszErrorMessage = LS(STR_GREP_ERR_ENUMKEYS2);
			}
			else if( nErrorNo == 3 ){
				pszErrorMessage = cExceptFileRegexps.GetErrorMessage().c_str();
			}
			ErrorMessage( pcViewDst->m_hwndParent, L"%s", pszErrorMessage );
			return 0;
		}
	}

	// 出力対象ビューのタイプ別設定(grepout固定)
	const STypeConfig& type = pcViewDst->m_pcEditDoc->m_cDocType.GetDocumentAttribute();

	std::vector<std::wstring> vPaths;
	CreateFolders( gi.cmGrepFolder.GetStringPtr(), vPaths );

	// フォルダーの指定が無いとき・存在しないフォルダーが含まれるときは、検索・置換を始める前に止める(Issue #2707)
	// 編集中のテキスト(:HWND:)の検索は、フォルダーを使わないので、指定が無くてよい
	if( ( vPaths.empty() && !IsHwndTargetFile( gi.cmGrepFile ) ) || !AllFoldersExist( vPaths ) ){
		cRestorer.Restore();

		const std::wstring strMessage = LS( STR_DLGGREP5 );
		if( sGrepOption.bGrepStdout ){
			// 標準出力のときは、メッセージボックスで止めない(バッチが止まる)
			CNativeW cmemError;
			const std::wstring strLine = strMessage + L"\r\n";
			cmemError.SetString( strLine.c_str(), strLine.length() );
			AppendResult( *pcOutput, cmemError );
		}else{
			ErrorMessage( pcViewDst->m_hwndParent, L"%s", strMessage.c_str() );
		}
		return 0;
	}

	nWork = gi.cmGrepKey.GetStringLength(); // 2003.06.10 Moca あらかじめ長さを計算しておく

	/* 最後にテキストを追加 */
	CNativeW	cmemWork;
	cmemMessage.AppendString( LS( STR_GREP_SEARCH_CONDITION ) );	//L"\r\n□検索条件  "
	if( 0 < nWork ){
		cmemMessage.AppendString( L"\"" );
		cmemMessage += EscapeStringLiteral(type, gi.cmGrepKey);
		cmemMessage.AppendString( L"\"\r\n" );
	}else{
		cmemMessage.AppendString( LS( STR_GREP_SEARCH_FILE ) );	//L"「ファイル検索」\r\n"
	}

	if( gi.bGrepReplace ){
		cmemMessage.AppendString( LS(STR_GREP_REPLACE_TO) );
		if( gi.bGrepPaste ){
			cmemMessage.AppendStringF( L"%s\r\n", LS(STR_GREP_PASTE_CLIPBOAD) );
		}else{
			cmemMessage.AppendString( L"\"" );
			cmemMessage += EscapeStringLiteral(type, cmemReplace);
			cmemMessage.AppendString( L"\"\r\n" );
		}
	}

	HWND hWndTarget = nullptr;
	WCHAR szWindowName[_MAX_PATH];
	WCHAR szWindowPath[_MAX_PATH];
	{
		const auto eHwndTarget = GetHwndTitle(hWndTarget, &cmemWork, szWindowName, szWindowPath, gi.cmGrepFile.GetStringPtr());
		if( const wchar_t* pszHwndError = GetHwndTargetError( eHwndTarget, gi.bGrepReplace ) ){
			cmemMessage.AppendString( pszHwndError );
			cmemMessage.AppendString( L"\r\n" );
			// Grep は始まらないので、エラーの行を足しても、文書の変更の有無は足す前のままにする
			const bool bModified = pcViewDst->m_pcEditDoc->m_cDocEditor.IsModified();
			if( sGrepOption.bGrepHeader ){
				AppendResult( *pcOutput, cmemMessage );
			}
			cRestorer.Restore();
			pcViewDst->m_pcEditDoc->m_cDocEditor.SetModified( bModified, true );
			return 0;
		}else if( EGrepHwndTarget::NotHwnd == eHwndTarget ){
			{
				// 解析済みのファイルパターン配列を取得する
				const auto& vecSearchFileKeys = cGrepEnumKeys.m_vecSearchFileKeys;
				std::wstring strPatterns = FormatPathList( vecSearchFileKeys );
				cmemWork.SetString( strPatterns.c_str(), strPatterns.length() );
			}
		}
	}
	// ここまでの確認がすべて通ってから、Grep モードにする(エラーで戻るときは、ウィンドウの状態を変えない)

	//	2008.12.13 genta パターンが長すぎる場合は登録しない
	//	(正規表現が途中で途切れると困るので)
	//	2011.12.10 Moca 表示の際に...に切り捨てられるので登録するように
	wcsncpy_s( CAppMode::getInstance()->m_szGrepKey, int(std::size(CAppMode::getInstance()->m_szGrepKey)), gi.cmGrepKey.GetStringPtr(), _TRUNCATE );
	this->m_bGrepMode = true;

//2002.02.08 Grepアイコンも大きいアイコンと小さいアイコンを別々にする。
	HICON	hIconBig, hIconSmall;
	//	Dec, 2, 2002 genta アイコン読み込み方法変更
	hIconBig   = GetAppIcon( G_AppInstance(), ICON_DEFAULT_GREP, FN_GREP_ICON, false );
	hIconSmall = GetAppIcon( G_AppInstance(), ICON_DEFAULT_GREP, FN_GREP_ICON, true );

	//	Sep. 10, 2002 genta
	//	CEditWndに新設した関数を使うように
	CEditWnd*	pCEditWnd = CEditWnd::getInstance();	//	Sep. 10, 2002 genta
	pCEditWnd->SetWindowIcon( hIconSmall, ICON_SMALL );
	pCEditWnd->SetWindowIcon( hIconBig, ICON_BIG );

	cmemMessage.AppendString( LS( STR_GREP_SEARCH_TARGET ) );	//L"検索対象   "
	cmemMessage += cmemWork;
	cmemMessage.AppendString( L"\r\n" );

	cmemMessage.AppendString( LS( STR_GREP_SEARCH_FOLDER ) );	//L"フォルダー   "
	{
		// フォルダーリストから末尾のバックスラッシュを削ったパスリストを作る
		std::list<std::wstring> folders;
		std::transform( vPaths.cbegin(), vPaths.cend(), std::back_inserter( folders ), []( const auto& path ) { return ChopYen( path ); } );
		std::wstring strPatterns = FormatPathList( folders );
		cmemMessage.AppendString( strPatterns.c_str(), strPatterns.length() );
	}
	cmemMessage.AppendString( L"\r\n" );

	cmemMessage.AppendString(LS(STR_GREP_EXCLUDE_FILE));	//L"除外ファイル   "
	{
		// 除外ファイルの解析済みリストを取得る
		auto excludeFiles = cGrepEnumKeys.GetExcludeFiles();
		std::wstring strPatterns = FormatPathList( excludeFiles );
		cmemMessage.AppendString( strPatterns.c_str(), strPatterns.length() );
	}
	cmemMessage.AppendString(L"\r\n");

	cmemMessage.AppendString(LS(STR_GREP_EXCLUDE_FOLDER));	//L"除外フォルダー   "
	{
		// 除外フォルダーの解析済みリストを取得する
		auto excludeFolders = cGrepEnumKeys.GetExcludeFolders();
		std::wstring strPatterns = FormatPathList( excludeFolders );
		cmemMessage.AppendString( strPatterns.c_str(), strPatterns.length() );
	}
	cmemMessage.AppendString(L"\r\n");

	const wchar_t*	pszWork;
	if( sGrepOption.bGrepSubFolder ){
		pszWork = LS( STR_GREP_SUBFOLDER_YES );	//L"    (サブフォルダーも検索)\r\n"
	}else{
		pszWork = LS( STR_GREP_SUBFOLDER_NO );	//L"    (サブフォルダーを検索しない)\r\n"
	}
	cmemMessage.AppendString( pszWork );

	if( sGrepOption.bGrepExceptFileRegexp ){
		cmemMessage.AppendString( LS( STR_GREP_EXCLUDE_FILE_REGEXP ) );	//L"    (除外ファイルは正規表現)\r\n"
	}

	if( 0 < nWork ){ // 2003.06.10 Moca ファイル検索の場合は表示しない // 2004.09.26 条件誤り修正
		if( gi.sGrepSearchOption.bWordOnly ){
		/* 単語単位で探す */
			cmemMessage.AppendString( LS( STR_GREP_COMPLETE_WORD ) );	//L"    (単語単位で探す)\r\n"
		}

		if( gi.sGrepSearchOption.bLoHiCase ){
			pszWork = LS( STR_GREP_CASE_SENSITIVE );	//L"    (英大文字小文字を区別する)\r\n"
		}else{
			pszWork = LS( STR_GREP_IGNORE_CASE );	//L"    (英大文字小文字を区別しない)\r\n"
		}
		cmemMessage.AppendString( pszWork );

		if( gi.sGrepSearchOption.bRegularExp ){
			//	2007.07.22 genta : 正規表現ライブラリのバージョンも出力する
			cmemMessage.AppendString( LS( STR_GREP_REGEX_DLL ) );	//L"    (正規表現:"
			cmemMessage.AppendString( cRegexp.GetVersionW() );
			cmemMessage.AppendString( L")\r\n" );
		}
	}

	if( CODE_AUTODETECT == sGrepOption.nGrepCharSet ){
		cmemMessage.AppendString( LS( STR_GREP_CHARSET_AUTODETECT ) );	//L"    (文字コードセットの自動判別)\r\n"
	}else if(IsValidCodeOrCPType(sGrepOption.nGrepCharSet)){
		cmemMessage.AppendString( LS( STR_GREP_CHARSET ) );	//L"    (文字コードセット："
		WCHAR szCpName[100];
		CCodePage::GetNameNormal(szCpName, sGrepOption.nGrepCharSet);
		cmemMessage.AppendString( szCpName );
		cmemMessage.AppendString( L")\r\n" );
	}

	if( 0 < nWork ){ // 2003.06.10 Moca ファイル検索の場合は表示しない // 2004.09.26 条件誤り修正
		if( sGrepOption.nGrepOutputLineType == 1 ){
			/* 該当行 */
			pszWork = LS( STR_GREP_SHOW_MATCH_LINE );	//L"    (一致した行を出力)\r\n"
		}else if( sGrepOption.nGrepOutputLineType == 2 ){
			// 否該当行
			pszWork = LS( STR_GREP_SHOW_MATCH_NOHITLINE );	//L"    (一致しなかった行を出力)\r\n"
		}else{
			if( gi.bGrepReplace && gi.sGrepSearchOption.bRegularExp && !gi.bGrepPaste ){
				pszWork = LS(STR_GREP_SHOW_FIRST_LINE);
			}else{
				pszWork = LS( STR_GREP_SHOW_MATCH_AREA );
			}
		}
		cmemMessage.AppendString( pszWork );

		if( sGrepOption.bGrepOutputFileOnly ){
			pszWork = LS( STR_GREP_SHOW_FIRST_MATCH );	//L"    (ファイル毎最初のみ検索)\r\n"
			cmemMessage.AppendString( pszWork );
		}
	}

	cmemMessage.AppendString( L"\r\n\r\n" );
	nWork = cmemMessage.GetStringLength();

	// 自分のウィンドウの編集中のテキストを検索するときは、見出しを足す前の行までを検索する。
	// 結果のウィンドウで「編集中のテキストから検索」をすると、対象と出力先が同じ文書になり、
	// これから足す見出し(検索キーを含む)を検索してしまうため(#1936)
	const auto optTargetLineCount = grep::GetTargetLineCount( hWndTarget, CEditWnd::getInstance()->GetHwnd(), GetDocLineMgr() );

//@@@ 2002.01.03 YAZAKI Grep直後はカーソルをGrep直前の位置に動かす
	CLayoutInt tmp_PosY_Layout = pcViewDst->m_pcEditDoc->m_cLayoutMgr.GetLineCount();
	if( 0 < nWork && sGrepOption.bGrepHeader ){
		AppendResult( *pcOutput, cmemMessage );
	}
	cmemMessage._SetStringLength(0);
	
	//	2007.07.22 genta バージョンを取得するために，
	//	正規表現の初期化を上へ移動

	/* 表示処理ON/OFF */
	// 2003.06.23 Moca 共通設定で変更できるように
	// 2008.06.08 ryoji 全ビューの表示ON/OFFを同期させる
//	SetDrawSwitch(false);
	if( !CEditWnd::getInstance()->UpdateTextWrap() )	// 折り返し方法関連の更新
		CEditWnd::getInstance()->RedrawAllViews( pcViewDst );	//	他のペインの表示を更新
	cRestorer.SetDrawSwitchOld( pcViewDst->SetDrawSwitch(0 != GetDllShareData().m_Common.m_sSearch.m_bGrepRealTimeView) );

	CGrepEnumOptions cGrepEnumOptions;
	CGrepEnumFiles cGrepExceptAbsFiles;
	cGrepExceptAbsFiles.Enumerates(L"", cGrepEnumKeys.m_vecExceptAbsFileKeys, cGrepEnumOptions);
	CGrepEnumFolders cGrepExceptAbsFolders;
	cGrepExceptAbsFolders.Enumerates(L"", cGrepEnumKeys.m_vecExceptAbsFolderKeys, cGrepEnumOptions);

	// 文字コードの自動判別に使う uchardet.dll を、Grep の間はメインスレッドでも読み込んでおく。
	// ワーカーのスレッドはファイルごとに作られ、終わるときに DLL を解放するので、
	// メインスレッドが持っていないと、ファイルごとに DLL が外れては読み込み直すことになる
	CUchardet cUchardet;
	cUchardet.InitDll();

	// 1 つのフォルダーの中のファイルを並列に検索するときの、ワーカーごとの正規表現(DoGrep() の間、使い回す)
	const auto vWorkerRegexpHolders = grep::CreateWorkerRegexps( pattern, gi, nullptr != hWndTarget, m_nMaxGrepThreads );
	std::vector<CBregexp*> vWorkerRegexps;
	std::ranges::transform( vWorkerRegexpHolders, std::back_inserter( vWorkerRegexps ), []( const auto& pRegexp ){ return pRegexp.get(); } );

	// 検索の条件と列挙の条件(全ファイル・全フォルダーで共通)
	const SGrepSearchCond cond{ gi.cmGrepKey.GetStringPtr(), cmemReplace, gi.sGrepSearchOption, sGrepOption, pattern, vWorkerRegexps };
	// -GOPT=U で標準出力をファイルに受けるときは、そのファイルを検索・置換しない(書いている結果を検索するため)
	const auto optStdoutFile = grep::GetStdoutFile( sGrepOption.bGrepStdout );
	// フォルダーを重ねて指定したとき(C:\a;C:\a\b など)に、同じファイルを何度も検索しない
	const bool bSkipSearched = 1 < vPaths.size();
	const SGrepEnumCond enumCond{ cGrepEnumKeys, cGrepExceptAbsFiles, cGrepExceptAbsFolders, optStdoutFile, bSkipSearched };

	int nGrepTreeResult = 0;

	if( hWndTarget ){
		for( HWND hwnd = hWndTarget; nullptr != hwnd; hwnd = nullptr ){
			SGrepOutput out{ pcOutput, pcProgress, &nHitCount, cmemMessage, cUnicodeBuffer };
			// 複数ウィンドウループ予約
			auto nPathLen = wcsnlen_s(szWindowPath, std::size(szWindowPath));
			std::wstring currentFile = szWindowPath;
			if( currentFile.size() ){
				currentFile += L'\\';
				nPathLen += 1;
			}
			currentFile += szWindowName;
			nHitCount = nGrepTreeResult;
			const SGrepFilePath path{
				szWindowName,
				currentFile.c_str(),
				szWindowPath,
				(sGrepOption.bGrepSeparateFolder && sGrepOption.bGrepOutputBaseFolder ? L"" : szWindowPath),
				(sGrepOption.bGrepSeparateFolder ? szWindowName : currentFile.c_str() + nPathLen)
			};
			// 見出しを出力先に書けなかったら、検索しない(中断は DoGrepFile() の中で確かめる)
			int nTreeRet = pcOutput->IsFailed() ? -1 : DoGrepFile( cond, &cRegexp, out, hwnd, path, optTargetLineCount );
			CountGrepFile( nGrepTreeResult < nHitCount );
			if( nTreeRet == -1 ){
				nGrepTreeResult = -1;
				break;
			}
			nGrepTreeResult += nTreeRet;
		}
		if( 0 < cmemMessage.GetStringLength() ){
			AppendResult( *pcOutput, cmemMessage );
			cmemMessage.Clear();
		}
		// 件数は DoGrepFile() が nHitCount に足している。中断しても(nGrepTreeResult が -1 でも)、見つけた数を返す
	}else{
		for( int nPath = 0; nPath < (int)vPaths.size(); nPath++ ){
			SGrepOutput out{ pcOutput, pcProgress, &nHitCount, cmemMessage, cUnicodeBuffer };
			std::wstring sPath = ChopYen( vPaths[nPath] );
			int nTreeRet = DoGrepTree( cond, &cRegexp, out, enumCond, sPath.c_str(), sPath.c_str(), 0 );
			if( nTreeRet == -1 ){
				nGrepTreeResult = -1;
				break;
			}
			nGrepTreeResult += nTreeRet;
		}
		if( 0 < cmemMessage.GetStringLength() ) {
			AppendResult( *pcOutput, cmemMessage );
			cmemMessage._SetStringLength(0);
		}
	}
	if( -1 == nGrepTreeResult && sGrepOption.bGrepHeader ){
		const wchar_t* p = LS( STR_GREP_SUSPENDED );	//L"中断しました。\r\n"
		CNativeW cmemSuspend;
		cmemSuspend.SetString( p );
		AppendResult( *pcOutput, cmemSuspend );
	}
	if( sGrepOption.bGrepHeader ){
		WCHAR szBuffer[128];
		if( gi.bGrepReplace ){
			auto_sprintf_s( szBuffer, LS(STR_GREP_REPLACE_COUNT), nHitCount );
		}else{
			auto_sprintf_s( szBuffer, LS( STR_GREP_MATCH_COUNT ), nHitCount );
		}
		CNativeW cmemOutput;
		cmemOutput.SetString( szBuffer );
		// 検索キーが空(ファイルの一覧)のときは、件数がファイルの数なので、ファイル数の行は出さない
		if( 0 < gi.cmGrepKey.GetStringLength() ){
			cmemOutput.AppendStringF( LS( gi.bGrepReplace ? STR_GREP_REPLACE_FILES : STR_GREP_MATCH_FILES ), m_nMatchedFiles, m_nTargetFiles );
		}
		const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::steady_clock::now() - startTime );
		cmemOutput.AppendStringF( LS(STR_GREP_TIMER), int( elapsed.count() ) );
		AppendResult( *pcOutput, cmemOutput );
	}
	pcViewDst->GetCaret().MoveCursor( CLayoutPoint(CLayoutInt(0), tmp_PosY_Layout), true );	//	カーソルをGrep直前の位置に戻す。

	// 「Grep実行中」のダイアログを閉じる
	pcDlgRunning.reset();

	/* アクティブにする */
	ActivateFrameWindow( CEditWnd::getInstance()->GetHwnd() );

	/* アンドゥバッファの処理・Grep 実行中のフラグ・表示処理ON/OFF を戻す */
	cRestorer.Restore();

	//	Apr. 13, 2001 genta
	//	Grep実行後はファイルを変更無しの状態にする．
	pcViewDst->m_pcEditDoc->m_cDocEditor.SetModified(false,false);

	/* 再描画 */
	if( !pCEditWnd->UpdateTextWrap() )	// 折り返し方法関連の更新	// 2008.06.10 ryoji
		pCEditWnd->RedrawAllViews( nullptr );

	if (!gi.bGrepCurFolder &&
		!vPaths.empty())
	{
		// 現行フォルダーを検索したフォルダーに変更する。
		// 検索の間にフォルダーが消えた・ネットワークが切れたなどで変えられないときは、変えずにおく
		try{
			cxx::SetCurrentDirectoryW(vPaths.front());
		}
		catch( const std::system_error& e ){
			TRACE( "fail: %hs", e.what() );
		}
	}

	return nHitCount;
}

/*!
	@brief フォルダー 1 つの中から、Grep の対象ファイルを列挙する
	@param[in]	pszPath				検索するフォルダー
	@param[in]	cGrepEnumKeys		検索対象ファイル・除外のパターン
	@param[in,out]	cGrepExceptAbsFiles	除外ファイル(絶対パス)。もう一度検索しないファイルも足す
	@param[in]	optStdoutFile		標準出力を受けるファイル(-GOPT=U。対象にしない)
	@param[in]	bSkipSearched		true なら、返すファイルを cGrepExceptAbsFiles に足し、次からは返さない
	@param[in,out]	cmemMessage		出力していない結果。読めなかったフォルダーがあれば、末尾に足す
	@return 対象ファイル(列挙した順)
*/
std::vector<CGrepAgent::SGrepTargetFile> CGrepAgent::EnumerateGrepTargetFiles(
	const WCHAR*		pszPath,
	CGrepEnumKeys&		cGrepEnumKeys,
	CGrepEnumFiles&		cGrepExceptAbsFiles,
	const std::optional<grep::SGrepStdoutFile>&	optStdoutFile,
	bool				bSkipSearched,
	CNativeW&			cmemMessage
)
{
	CGrepEnumOptions cGrepEnumOptions;
	CGrepEnumFilterFiles cGrepEnumFilterFiles;
	cGrepEnumFilterFiles.Enumerates( pszPath, cGrepEnumKeys, cGrepEnumOptions, cGrepExceptAbsFiles );
	AppendFolderErrors( cmemMessage, cGrepEnumFilterFiles.GetErrors() );

	std::vector<SGrepTargetFile> vFiles;
	const int count = cGrepEnumFilterFiles.GetCount();
	vFiles.reserve( count );
	for( int i = 0; i < count; i++ ){
		const WCHAR* pszFileName = cGrepEnumFilterFiles.GetFileName( i );
		// 標準出力を受けるファイル(-GOPT=U)は、書いている結果を読むことになるので対象にしない
		if( optStdoutFile && grep::IsStdoutFile( pszPath, pszFileName, *optStdoutFile ) ){
			continue;
		}
		if( bSkipSearched ){
			cGrepExceptAbsFiles.AddExceptPath( std::format( L"{}\\{}", pszPath, pszFileName ) );
		}
		vFiles.emplace_back( pszFileName, cGrepEnumFilterFiles.GetFileSize( i ) );
	}
	return vFiles;
}

/*!
	@brief フォルダー 1 つぶんの対象ファイルを、列挙した順に検索する

	@retval 0	正常
	@retval -1	中断した。出力していない結果は cmemMessage に残っている
*/
int CGrepAgent::DoGrepFiles(
	const SGrepSearchCond&	cond,				//!< [in] 検索の条件(全ファイルで共通)
	CBregexp*				pRegexp,			//!< [in] 正規表現コンパイルデータ。既にコンパイルされている必要がある
	SGrepOutput&			out,				//!< [i/o] 結果の出力先と出力の状態
	const std::vector<SGrepTargetFile>& vFiles,	//!< [in] 対象ファイル(EnumerateGrepTargetFiles() の結果)
	const WCHAR*			pszPath,			//!< [in] 検索するフォルダー
	const WCHAR*			pszBasePath			//!< [in] 検索対象パス(ベースフォルダー)
)
{
	IGrepProgress* const	pProgress = out.pProgress;
	const GrepInfo&			sGrepOption = cond.sGrepOption;
	int			nWork = 0;
	int			nHitCountOld = -100;
	const auto	nBasePathLen = int(std::wstring_view(pszBasePath).size());
	// pszPath はベースフォルダーかその下。ベースフォルダーそのものなら区切りの「\」は無い
	const int	nBasePathLen2 = std::min( nBasePathLen + 1, int(std::wstring_view(pszPath).size()) );
	const WCHAR* pszFolder = (sGrepOption.bGrepSeparateFolder && sGrepOption.bGrepOutputBaseFolder ? pszPath + nBasePathLen2 : pszPath);

	// フォルダー名の見出しは、フォルダーごとに 1 回出す
	out.heading.bFolderName = false;

	// ワーカーごとの正規表現があり、対象ファイルが 2 つ以上なら並列に検索する
	if( 2 <= std::min( cond.workerRegexps.size(), vFiles.size() ) ){
		return DoGrepFilesParallel( cond, pRegexp, out, vFiles, { pszPath, pszBasePath, pszFolder } );
	}

	for( const auto& target : vFiles ){
		if( grep::IsGrepStopped( pProgress, out.pOutput ) ){
			return -1;
		}

		// 定期的に grep 中のファイル名表示を更新
		if( pProgress->IsFileNameTime() ){
			pProgress->SetFileName( target.strFileName );
		}

		const int nRet = DoGrepTargetFile( cond, pRegexp, out, target, { pszPath, pszBasePath, pszFolder } );
		AppendResultIfDue( out, cond.pszKey, target.nFileSize, nWork, nHitCountOld );
		if( -1 == nRet ){
			return -1;
		}
	}
	return 0;
}

//! Grep 置換が作るバックアップ(.skrold)・一時ファイル(.skrnew)の名前か(大文字・小文字は区別しない)
static bool IsGrepReplaceWorkFile( const std::wstring& strFileName )
{
	const std::wstring strExt = std::filesystem::path( strFileName ).extension().wstring();
	return 0 == _wcsicmp( strExt.c_str(), L".skrold" ) || 0 == _wcsicmp( strExt.c_str(), L".skrnew" );
}

/*!
	@brief 対象ファイル 1 つを、このスレッドで検索する(Grep置換なら置換する)

	@param[in]		cond	検索の条件(全ファイルで共通)
	@param[in]		pRegexp	正規表現コンパイルデータ。既にコンパイルされている必要がある
	@param[in,out]	out		結果の出力先と出力の状態
	@param[in]		target	検索するファイル
	@param[in]		folder	検索するフォルダーのパス一式
	@retval -1	中断した
*/
int CGrepAgent::DoGrepTargetFile(
	const SGrepSearchCond&	cond,
	CBregexp*				pRegexp,
	SGrepOutput&			out,
	const SGrepTargetFile&	target,
	const SGrepFolderPath&	folder
)
{
	const GrepInfo&	sGrepOption = cond.sGrepOption;
	const LPCWSTR	lpFileName = target.strFileName.c_str();
	const std::wstring currentFile = std::format( L"{}\\{}", folder.pszPath, target.strFileName );
	const size_t	nBasePathLen = std::wstring_view( folder.pszBasePath ).size();
	const WCHAR* pszRelPath = (sGrepOption.bGrepSeparateFolder ? lpFileName : currentFile.c_str() + nBasePathLen + 1);

	/* ファイル内の検索 */
	const SGrepFilePath path{ lpFileName, currentFile.c_str(), folder.pszBasePath, folder.pszFolder, pszRelPath };
	if( sGrepOption.bGrepReplace ){
		// バックアップを作るときは、バックアップを置換しない。*.* などで見つかった前回のバックアップを置換すると、元に戻せなくなる
		if( sGrepOption.bGrepBackup && IsGrepReplaceWorkFile( target.strFileName ) ){
			return 0;
		}
		// フォルダーを重ねて指定したときなどは、同じファイルが何度も見つかる。
		// もう一度置換すると、置換後の内容を置換し、バックアップの置換前の内容も失うので、1 回の Grep で 1 回だけ置換する
		const std::wstring strNormalPath = std::filesystem::path( currentFile ).lexically_normal().wstring();
		if( m_replacedFiles.contains( strNormalPath ) ){
			return 0;
		}
		const int nHitCountBefore = *out.pnHitCount;
		const int nRet = DoGrepReplaceFile( cond, pRegexp, out, path );
		CountGrepFile( 0 < nRet );	// 書き換えたときだけ、件数が増える
		if( nRet <= 0 ){
			// 書き換えなかったファイル(中断・失敗)の一致は、置換した数に入れない
			*out.pnHitCount = nHitCountBefore;
			return nRet;
		}
		m_replacedFiles.insert( strNormalPath );
		return nRet;
	}
	// 途中で中断すると戻り値は -1 になるので、一致したかは件数が増えたかで見る
	const int nHitCountBefore = *out.pnHitCount;
	const int nRet = DoGrepFile( cond, pRegexp, out, nullptr, path );
	CountGrepFile( nHitCountBefore < *out.pnHitCount );
	return nRet;
}

/*!
	@brief ファイル 1 つを検索した後、たまった結果を出力する時機なら出力する

	ヒット数の合計が前回の出力から 10 以上増え、前回の出力から ADDTAIL_INTERVAL_MILLISEC を過ぎていたら出力する。
	リアルタイム表示のときは、データ検索でファイルの合計が 10MB を超えたら、ヒット数によらず出力する。

	@param[in,out]	out				結果の出力先と出力の状態
	@param[in]		pszKey			検索キー(空ならファイル検索)
	@param[in]		nFileSize		検索したファイルの大きさ(バイト)
	@param[in,out]	nWork			前回の出力から検索したファイルの合計(KB)。出力したら 0 にする
	@param[in,out]	nHitCountOld	前回の出力のときのヒット数の合計。出力したら今の合計にする
*/
void CGrepAgent::AppendResultIfDue( SGrepOutput& out, const wchar_t* pszKey, ULONGLONG nFileSize, int& nWork, int& nHitCountOld )
{
	// 2003.06.23 Moca リアルタイム表示のときは早めに表示
	// データ検索のときファイルの合計が最大10MBを超えたら表示
	if( out.pOutput->IsDrawing() &&
		L'\0' != pszKey[0] &&
		!grep::AddFileSizeKB( nWork, nFileSize ) ){
		// 足すと 10MB を超える、または、ファイルが大きすぎる(足せたときは nWork が増える)
		nHitCountOld = -100; // 即表示
	}
	/* 結果出力 */
	if( 0 < out.cmemMessage.GetStringLength() &&
	   (*out.pnHitCount - nHitCountOld) >= 10 &&
	   (::GetTickCount64() - m_lastAddTailTime) > ADDTAIL_INTERVAL_MILLISEC
	){
		AppendResult( *out.pOutput, out.cmemMessage );
		out.cmemMessage._SetStringLength(0);
		nWork = 0;
		nHitCountOld = *out.pnHitCount;
	}
}

/*!
	@brief フォルダー 1 つぶんの対象ファイルを並列に検索し、列挙した順に出力する

	ワーカーごとの正規表現の数だけ、ファイルをワーカーのスレッドで同時に検索する。
	メインスレッドは列挙した順に結果を待ち、出力していない結果の末尾に足す。
	先頭のファイルの結果を待つ間も、検索が終わったワーカーの正規表現で次のファイルを検索する
	(先に終わったファイルの結果は、受け取るまでためておく。ためる数はワーカーの数の 4 倍まで)。
	中断の確認と進み具合の表示はメインスレッドだけが行い、ファイルの途中の進み具合(大きいファイルの読んだ割合など)は表示しない。
	m_nMaxParallelFileSize を超えるファイルは、前のファイルの結果を全部受け取ってから、メインスレッドで検索する。
	ワーカーはファイル全体をメモリに割り当てて読み、結果もファイルの終わりまでためるので、
	大きいファイルを同時に割り当てない(32 ビット版でアドレス空間が足りなくなる)ためと、途中で結果を出すため。

	@param[in]		cond		検索の条件(全ファイルで共通)
	@param[in]		pRegexp		メインスレッドで検索するときの正規表現コンパイルデータ
	@param[in,out]	out			結果の出力先と出力の状態
	@param[in]		vFiles		対象ファイル(EnumerateGrepTargetFiles() の結果)
	@param[in]		folder		検索するフォルダーのパス一式
	@retval 0	正常
	@retval -1	中断した。出力していない結果は out.cmemMessage に残っている
*/
int CGrepAgent::DoGrepFilesParallel(
	const SGrepSearchCond&	cond,
	CBregexp*				pRegexp,
	SGrepOutput&			out,
	const std::vector<SGrepTargetFile>& vFiles,
	const SGrepFolderPath&	folder
)
{
	IGrepProgress* const	pProgress = out.pProgress;
	pProgress->SetFolder( folder.pszFolder );
	const size_t			nWorkers = std::min( cond.workerRegexps.size(), vFiles.size() );
	int			nWork = 0;
	int			nHitCountOld = -100;

	// 結果を受け取っていないワーカーは、ワーカーの数の 4 倍まで(先に終わったファイルの結果をためすぎない)
	constexpr size_t PENDING_PER_WORKER = 4;

	// 中断のフラグはワーカーより長く残す。抜けるときは、フラグを立ててからワーカーの終わりを待つ(ワーカーを消すときに待つ)
	std::atomic			bCancel{ false };
	SGrepWorkerQueue	queue;
	const grep::CCancelOnExit	cancelOnExit( bCancel );
	queue.freeRegexps.resize( nWorkers );
	std::iota( queue.freeRegexps.begin(), queue.freeRegexps.end(), size_t{ 0 } );
	queue.nMaxPending = nWorkers * PENDING_PER_WORKER;

	for( const auto& target : vFiles ){
		// 中断されたら、新しいファイルはワーカーに渡さない
		if( bCancel || grep::IsGrepStopped( pProgress, out.pOutput ) ){
			return -1;
		}

		LaunchGrepFiles( queue, cond, bCancel, vFiles, folder );
		if( pProgress->IsFileNameTime() ){
			pProgress->SetFileName( target.strFileName );
		}

		// ワーカーに渡さなかったファイル(大きいファイルか、スレッドを作れなかったとき)は、メインスレッドで検索する
		// (前のファイルの結果は受け取り済みで、ワーカーは動いていない)
		if( queue.workers.empty() ){
			const int nRet = DoGrepTargetFile( cond, pRegexp, out, target, folder );
			++queue.nNext;
			AppendResultIfDue( out, cond.pszKey, target.nFileSize, nWork, nHitCountOld );
			if( -1 == nRet ){
				return -1;
			}
			continue;
		}

		// 結果を待つ間も、処理中のユーザー操作を受け付け、検索が終わったワーカーの分だけ次のファイルを渡す(待つ前に 1 回は確かめる)
		do{
			if( grep::IsGrepCanceled( pProgress ) ){
				bCancel = true;
			}
			LaunchGrepFiles( queue, cond, bCancel, vFiles, folder );
		}while( !WaitFrontWorker( queue ) );
		SGrepFileWorker& worker = queue.workers.front();
		const SGrepFileResult result = worker.result.get();
		// 待っている間に終わったときは、正規表現をまだ空けていない
		if( !worker.bReleased ){
			queue.freeRegexps.push_back( worker.nRegexp );
		}
		queue.workers.pop_front();

		MergeGrepFileResult( out, cond.sGrepOption, folder.pszBasePath, folder.pszFolder, result );
		CountGrepFile( 0 < result.nHitCount );
		pProgress->SetHitCount( *out.pnHitCount );
		AppendResultIfDue( out, cond.pszKey, target.nFileSize, nWork, nHitCountOld );
		// ワーカーがやめたら(-1)、直列と同じく次のファイルに進まない(次の確認で抜ける)
		bCancel = bCancel || ( -1 == result.nRet );
	}
	// 最後のファイルを待つ間に中断されたときも、中断したことを返す
	return bCancel ? -1 : 0;
}

/*!
	@brief ファイル 1 つの検索を、ワーカーのスレッドで始める

	ワーカーは、見出しを出していない状態から検索し、結果をファイル 1 つぶんの文字列にためる(途中で出力先には足さない)。
	中断は、メインスレッドが立てるフラグで受け取る。

	@param[in,out]	queue	ワーカーの列(末尾に足す)
	@param[in]	cond		検索の条件(全ファイルで共通。ワーカーは読むだけ)
	@param[in]	nRegexp		このワーカーの正規表現(cond.workerRegexps の添字。ほかのワーカーと同時には使わない)
	@param[in]	bCancel		中断のフラグ(結果を受け取るまで残す)
	@param[in]	target		検索するファイル(結果を受け取るまで残す)
	@param[in]	folder		検索するフォルダーのパス一式(指す文字列は結果を受け取るまで残す)
	@retval false	スレッドを作れなかった(列には足さない。このファイルはメインスレッドで検索する)
*/
bool CGrepAgent::LaunchGrepFile(
	SGrepWorkerQueue&		queue,
	const SGrepSearchCond&	cond,
	size_t					nRegexp,
	const std::atomic<bool>&	bCancel,
	const SGrepTargetFile&	target,
	const SGrepFolderPath&	folder
)
{
	CBregexp* const pRegexp = cond.workerRegexps[nRegexp];
	std::wstring currentFile = std::format( L"{}\\{}", folder.pszPath, target.strFileName );
	const WCHAR* const pszBasePath = folder.pszBasePath;
	const WCHAR* const pszFolder = folder.pszFolder;
	const size_t nBasePathLen = std::wstring_view( pszBasePath ).size();
	std::packaged_task<SGrepFileResult()> task( [this, &cond, pRegexp, &bCancel, &target, currentFile = std::move( currentFile ), pszBasePath, pszFolder, nBasePathLen]{
		const WCHAR* pszRelPath = (cond.sGrepOption.bGrepSeparateFolder ? target.strFileName.c_str() : currentFile.c_str() + nBasePathLen + 1);
		SGrepFileResult result;
		grep::CGrepWorkerProgress progress( bCancel );
		CNativeW cUnicodeBuffer;
		// ワーカーは出力先に足さない(結果は result.cmemMessage にためる)ので、出力先は無い
		SGrepOutput out{ nullptr, &progress, &result.nHitCount, result.cmemMessage, cUnicodeBuffer, {}, true };
		result.nRet = DoGrepFile( cond, pRegexp, out, nullptr, { target.strFileName.c_str(), currentFile.c_str(), pszBasePath, pszFolder, pszRelPath } );
		result.heading = out.heading;
		return result;
	} );
	SGrepFileWorker& worker = queue.workers.emplace_back();
	worker.result = task.get_future();
	worker.nRegexp = nRegexp;
	try{
		// 結果ができてから知らせる(知らせを受けたメインスレッドが、結果を見て次のファイルを渡せるように)
		worker.thread = std::jthread( [fileTask = std::move( task ), &done = queue.done]() mutable {
			fileTask();
			done.Notify();
		} );
	}catch( const std::system_error& ){
		queue.workers.pop_back();
		return false;
	}
	return true;
}

/*!
	@brief 先頭のワーカーの検索が終わったかを返す

	終わっていなければ、どれかのワーカーが終わるか 10ms たつまで待ってから、もう一度確かめる。
	ほかのワーカーが終わったときは、呼び出し元がすぐに次のファイルを渡せる。

	@param[in,out]	queue	ワーカーの列(空でないこと)
	@retval true	先頭のワーカーの検索が終わった
*/
bool CGrepAgent::WaitFrontWorker( SGrepWorkerQueue& queue )
{
	const auto IsFrontReady = [&queue]{
		return std::future_status::ready == queue.workers.front().result.wait_for( std::chrono::seconds( 0 ) );
	};
	if( IsFrontReady() ){
		return true;
	}
	queue.done.WaitFor( std::chrono::milliseconds( 10 ) );
	return IsFrontReady();
}

/*!
	@brief 検索が終わったワーカーの正規表現を空け、空いた数だけ次のファイルをワーカーに渡す

	正規表現は、ワーカーの検索が終わったら、結果を受け取る前でも次のファイルに使ってよい
	(検索が終わった後は、そのワーカーは正規表現を使わない)。
	中断されたとき、結果を受け取っていないワーカーが queue.nMaxPending 個のとき、
	次のファイルが大きいとき(m_nMaxParallelFileSize を超える。メインスレッドで検索する)、
	スレッドを作れなかったとき(そのファイルはメインスレッドで検索する)は渡さない。

	@param[in,out]	queue	ワーカーの列と空いている正規表現
	@param[in]		cond	検索の条件(全ファイルで共通)
	@param[in]		bCancel	中断のフラグ(結果を受け取るまで残す)
	@param[in]		vFiles	対象ファイル(結果を受け取るまで残す)
	@param[in]		folder	検索するフォルダーのパス一式(指す文字列は結果を受け取るまで残す)
*/
void CGrepAgent::LaunchGrepFiles(
	SGrepWorkerQueue&		queue,
	const SGrepSearchCond&	cond,
	const std::atomic<bool>&	bCancel,
	const std::vector<SGrepTargetFile>& vFiles,
	const SGrepFolderPath&	folder
)
{
	for( auto& worker : queue.workers ){
		if( !worker.bReleased && std::future_status::ready == worker.result.wait_for( std::chrono::seconds( 0 ) ) ){
			queue.freeRegexps.push_back( worker.nRegexp );
			worker.bReleased = true;
		}
	}
	while( !bCancel && !queue.freeRegexps.empty() && queue.workers.size() < queue.nMaxPending
		&& queue.nNext < vFiles.size() && vFiles[queue.nNext].nFileSize <= m_nMaxParallelFileSize ){
		if( !LaunchGrepFile( queue, cond, queue.freeRegexps.back(), bCancel, vFiles[queue.nNext], folder ) ){
			return;
		}
		queue.freeRegexps.pop_back();
		++queue.nNext;
	}
}

/*!
	@brief ワーカーが検索したファイル 1 つぶんの結果を、出力していない結果の末尾に足す

	ワーカーは見出しを出していない状態から検索するので、見出しを出していれば結果の先頭にある。
	その見出しを除き、まだ出していない見出しだけを出してから、残りを足す。ヒット数の合計も足す。

	@param[in,out]	out			結果の出力先と出力の状態
	@param[in]		gi			Grep実行の入力一式(正規化済み)
	@param[in]		baseFolder	検索対象パス(ベースフォルダー)
	@param[in]		folder		結果に表示するフォルダー
	@param[in]		result		ワーカーが検索したファイル 1 つぶんの結果(中断していても、途中までの結果を足す)
*/
void CGrepAgent::MergeGrepFileResult(
	SGrepOutput&			out,
	const GrepInfo&			gi,
	std::wstring_view		baseFolder,
	std::wstring_view		folder,
	const SGrepFileResult&	result
)
{
	int nHeadingLen = 0;
	if( result.heading.bBaseFolder || result.heading.bFolderName ){
		// ワーカーが出した見出しの長さ(見出しを出していない状態から出したもの)
		CNativeW cmemHeading;
		SGrepHeading heading;
		AppendFolderHeadings( cmemHeading, gi, baseFolder, folder, heading.bBaseFolder, heading.bFolderName );
		nHeadingLen = cmemHeading.GetStringLength();
		AppendFolderHeadings( out.cmemMessage, gi, baseFolder, folder, out.heading.bBaseFolder, out.heading.bFolderName );
	}
	if( const int nLen = result.cmemMessage.GetStringLength(); nHeadingLen < nLen ){
		out.cmemMessage.AppendString( result.cmemMessage.GetStringPtr() + nHeadingLen, size_t( nLen - nHeadingLen ) );
	}
	*out.pnHitCount += result.nHitCount;
}

/*! @brief Grep実行

	@date 2001.06.27 genta	正規表現ライブラリの差し替え
	@date 2003.06.23 Moca   サブフォルダー→ファイルだったのをファイル→サブフォルダーの順に変更
	@date 2003.06.23 Moca   ファイル名から""を取り除くように
	@date 2003.03.27 みく   除外ファイル指定の導入と重複検索防止の追加．
		大部分が変更されたため，個別の変更点記入は無し．
*/
int CGrepAgent::DoGrepTree(
	const SGrepSearchCond&	cond,				//!< [in] 検索の条件(全ファイルで共通)
	CBregexp*				pRegexp,			//!< [in] 正規表現コンパイルデータ。既にコンパイルされている必要がある
	SGrepOutput&			out,				//!< [i/o] 結果の出力先と出力の状態
	const SGrepEnumCond&	enumCond,			//!< [in] フォルダーの列挙の条件
	const WCHAR*			pszPath,			//!< [in] 検索対象パス
	const WCHAR*			pszBasePath,		//!< [in] 検索対象パス(ベースフォルダー)
	int						nNest				//!< [in] ネストレベル
)
{
	IGrepOutputTarget* const	pOutput = out.pOutput;
	IGrepProgress* const	pProgress = out.pProgress;
	const GrepInfo&			sGrepOption = cond.sGrepOption;
	CNativeW&				cmemMessage = out.cmemMessage;
	int			count;
	LPCWSTR		lpFileName;

	/*
	 * カレントフォルダーのファイルを探索する。
	 */
	if( const std::vector<SGrepTargetFile> vFiles = EnumerateGrepTargetFiles( pszPath, enumCond.cGrepEnumKeys, enumCond.cGrepExceptAbsFiles, enumCond.optStdoutFile, enumCond.bSkipSearched, cmemMessage );
		-1 == DoGrepFiles( cond, pRegexp, out, vFiles, pszPath, pszBasePath ) ){
		goto cancel_return;
	}

	/*
	 * サブフォルダーを検索する。
	 */
	if( sGrepOption.bGrepSubFolder ){
		CGrepEnumOptions cGrepEnumOptionsDir;
		CGrepEnumFilterFolders cGrepEnumFilterFolders;
		cGrepEnumFilterFolders.Enumerates( pszPath, enumCond.cGrepEnumKeys, cGrepEnumOptionsDir, enumCond.cGrepExceptAbsFolders );
		AppendFolderErrors( cmemMessage, cGrepEnumFilterFolders.GetErrors() );

		count = cGrepEnumFilterFolders.GetCount();
		for( int i = 0; i < count; i++ ){
			lpFileName = cGrepEnumFilterFolders.GetFileName( i );

			//フォルダー名を作成する。
			// 2010.08.01 キャンセルでメモリリークしてました
			std::wstring currentPath  = pszPath;
			currentPath += L"\\";
			currentPath += lpFileName;

			// 上のフォルダーに戻るジャンクション・シンボリックリンクは、たどらない
			const bool bLink = cGrepEnumFilterFolders.IsLink( i );
			if( bLink && !EnterLinkFolder( pszPath, currentPath ) ){
				continue;
			}

			//サブフォルダーの探索を再帰呼び出し。中断されたら呼ばない
			if( grep::IsGrepStopped( pProgress, pOutput )
			 || -1 == DoGrepTree( cond, pRegexp, out, enumCond, currentPath.c_str(), pszBasePath, nNest + 1 ) ){
				goto cancel_return;
			}
			if( bLink ){
				m_linkParents.pop_back();
			}
			pProgress->SetFolder( pszPath );	//@@@ 2002.01.10 add サブフォルダーから戻ってきたら...
		}
	}

	pProgress->SetFileName( L" " );	// 2002/09/09 Moca add

	return 0;

cancel_return:;
	/* 結果出力 */
	if( 0 < cmemMessage.GetStringLength() ){
		AppendResult( *pOutput, cmemMessage );
		cmemMessage._SetStringLength(0);
	}

	return -1;
}

/*!
	Grep実行 (CFileLoadを使ったテスト版)

	@retval -1 GREPのキャンセル
	@retval それ以外 ヒット数(ファイル検索時はファイル数)

	@date 2001/06/27 genta	正規表現ライブラリの差し替え
	@date 2002/08/30 Moca CFileLoadを使ったテスト版
	@date 2004/03/28 genta 不要な引数nNest, bGrepSubFolder, pszPathを削除
*/
int CGrepAgent::DoGrepFile(
	const SGrepSearchCond&	cond,				//!< [in] 検索の条件(全ファイルで共通)
	CBregexp*				pRegexp,			//!< [in] 正規表現コンパイルデータ。既にコンパイルされている必要がある
	SGrepOutput&			out,				//!< [i/o] 結果の出力先と出力の状態
	HWND					hWndTarget,			//!< [in] 対象Windows(NULLでファイル)
	const SGrepFilePath&	path,				//!< [in] 検索するファイルの名前とパス
	std::optional<int>		optTargetLineCount	//!< [in] 編集中のテキストを読む行数の上限(空なら今の行数まで)
)
{
	// 構造体にまとめた引数を、本体で使ってきた名前で受ける(置換後文字列は使わない)
	[[maybe_unused]] const auto& [pszKey, cmGrepReplace, sSearchOption, sGrepOption, pattern, workerRegexps] = cond;
	auto& [pOutput, pProgress, pnHitCount, cmemMessage, cUnicodeBuffer, heading, bWorker] = out;
	const auto& [pszFile, pszFullPath, pszBaseFolder, pszFolder, pszRelPath] = path;
	int		nHitCount;
	LONGLONG	nLine;
	ECodeType	nCharCode;
	CEol	cEol;
	int		nEolCodeLen;
	const STypeConfigMini* type = nullptr;
	if( !CDocTypeManager().GetTypeConfigMini( CDocTypeManager().GetDocumentTypeOfPath( pszFile ), &type ) ){
		return -1;
	}
	CFileLoadOrWnd	cfl( type->m_encoding, hWndTarget, optTargetLineCount );	// 2012/12/18 Uchi 検査するファイルのデフォルトの文字コードを取得する様に
	int		nOldPercent = 0;

	auto nKeyLen = int(wcslen(pszKey));
	// ファイル名表示
	const WCHAR* pszDispFilePath = ( sGrepOption.bGrepSeparateFolder || sGrepOption.bGrepOutputBaseFolder ) ? pszRelPath : pszFullPath;

	//	ここでは正規表現コンパイルデータの初期化は不要

	const WCHAR*	pszCodeName; // 2002/08/29 const付加
	pszCodeName = L"";
	nHitCount = 0;
	nLine = 0;

	/* 検索条件が長さゼロの場合はファイル名だけ返す */
	// 2002/08/29 行ループの前からここに移動
	if( 0 == nKeyLen ){
		WCHAR szCpName[100];
		if( CODE_AUTODETECT == sGrepOption.nGrepCharSet ){
			// 2003.06.10 Moca コード判別処理をここに移動．
			// 判別エラーでもファイル数にカウントするため
			// ファイルの日本語コードセット判別
			// 2014.06.19 Moca ファイル名のタイプ別のm_encodingに変更
			// 検索するときと同じく、CFileLoadOrWnd で判別する(判別に使う長さが揃い、:HWND: ならウィンドウの文字コードになる)
			try{
				nCharCode = cfl.FileOpen( pszFullPath, true, CODE_AUTODETECT, GetDllShareData().m_Common.m_sFile.GetAutoMIMEdecode() );
				cfl.FileClose();
			}
			catch( const CError_FileOpen& ){
				nCharCode = CODE_ERROR;
			}
			if( !IsValidCodeOrCPType(nCharCode) ){
				pszCodeName = L"  [(DetectError)]";
			}else{
				CCodePage::GetNameBracket(szCpName, nCharCode);
				pszCodeName = szCpName;
			}
		}
		{
			const wchar_t* pszFormatFullPath = L"";
			const wchar_t* pszFormatFilePath = L"";
			const wchar_t* pszFormatFilePath2 = L"";
			if( 1 == sGrepOption.nGrepOutputStyle ){
				// ノーマル
				pszFormatFullPath   = L"%s%s\r\n";
				pszFormatFilePath   = L"・\"%s\"%s\r\n";
				pszFormatFilePath2  = L"・\"%s\"%s\r\n";
			}else if( 2 == sGrepOption.nGrepOutputStyle ){
				/* WZ風 */
				pszFormatFullPath   = L"■\"%s\"%s\r\n";
				pszFormatFilePath   = L"◆\"%s\"%s\r\n";
				pszFormatFilePath2  = L"■\"%s\"%s\r\n";
			}else if( 3 == sGrepOption.nGrepOutputStyle ){
				// 結果のみ
				pszFormatFullPath   = L"%s%s\r\n";
				pszFormatFilePath   = L"%s\r\n";
				pszFormatFilePath2  = L"%s\r\n";
			}
/*
			Base/Sep
			O / O  : (A)BaseFolder -> (C)Folder(Rel) -> (E)RelPath(File)
			O / X  : (B)BaseFolder ->                   (F)RelPath(RelFolder/File)
			X / O  :                  (D)Folder(Abs) -> (G)RelPath(File)
			X / X  : (H)FullPath
*/
			// 表示するパスはフルパスより長くならない。10 は、書式の記号・改行・終端の分(多くて 6 文字)より大きい
			std::vector<wchar_t> vWork( std::wstring_view( pszFullPath ).size() + std::wstring_view( pszCodeName ).size() + 10 );
			if( sGrepOption.bGrepOutputBaseFolder || sGrepOption.bGrepSeparateFolder ){
				// (A), (B) ベースフォルダー名、(C), (D) フォルダー名
				AppendFolderHeadings( cmemMessage, sGrepOption, pszBaseFolder, pszFolder, heading.bBaseFolder, heading.bFolderName );
				auto_sprintf_s( vWork,
					(sGrepOption.bGrepSeparateFolder ? pszFormatFilePath // (E)
						: pszFormatFilePath2),	// (F), (G)
					pszDispFilePath, pszCodeName );
			}else{
				auto_sprintf_s( vWork, pszFormatFullPath, pszFullPath, pszCodeName );	// (H)
			}
			cmemMessage.AppendString( vWork.data() );
		}
		++(*pnHitCount);
		pProgress->SetHitCount( *pnHitCount );
		return 1;
	}

	try{
		// ファイルを開く
		// FileCloseで明示的に閉じるが、閉じていないときはデストラクタで閉じる
		// 2003.06.10 Moca 文字コード判定処理もFileOpenで行う
		nCharCode = cfl.FileOpen( pszFullPath, true, sGrepOption.nGrepCharSet, GetDllShareData().m_Common.m_sFile.GetAutoMIMEdecode() );
		WCHAR szCpName[100];
		{
			if( CODE_AUTODETECT == sGrepOption.nGrepCharSet ){
				if( IsValidCodeType(nCharCode) ){
					wcscpy_s( szCpName, CCodeTypeName(nCharCode).Bracket() );
					pszCodeName = szCpName;
				}else{
					CCodePage::GetNameBracket(szCpName, nCharCode);
					pszCodeName = szCpName;
				}
			}
		}

		/* 処理中のユーザー操作を可能にし、中断ボタン押下をチェックする */
		if( pProgress->IsCheckTime() && pProgress->IsCancelRequested() ){
			return -1;
		}
		int nOutputHitCount = 0;
		CGrepResultWriter cResultWriter(
			cmemMessage, sGrepOption,
			{ .pszFullPath = pszFullPath, .pszBaseFolder = pszBaseFolder, .pszFolder = pszFolder, .pszRelPath = pszRelPath, .pszCodeName = pszCodeName },
			heading.bBaseFolder, heading.bFolderName
		);

		/* 検索条件が長さゼロの場合はファイル名だけ返す */
		// 2002/08/29 ファイルオープンの手前へ移動
	
		const CLineMatchFinder finder( pattern, pRegexp );

		// 注意 : cfl.ReadLine が throw する可能性がある
		while( RESULT_FAILURE != cfl.ReadLine( &cUnicodeBuffer, &cEol ) )
		{
			const wchar_t*	pLine = cUnicodeBuffer.GetStringPtr();
			const int	nLineLen = cUnicodeBuffer.GetStringLength();

			nEolCodeLen = cEol.GetLen();
			++nLine;

			/* 処理中のユーザー操作を可能にする */
			// 2010.08.31 間隔を1/32にする
			if( 0 == nLine % 32 && pProgress->IsCheckTime() ){
				/* 中断ボタン押下チェック */
				if( pProgress->IsCancelRequested() ){
					return -1;
				}
				//	2003.06.23 Moca 表示設定をチェック
				pProgress->ApplyRealTimeView();
				// 2002/08/30 Moca 進行状態を表示する(5MB以上)
				if( 5000000 < cfl.GetFileSize() ){
					grep::ShowReadPercent( pProgress, pszFile, cfl.GetPercent(), nOldPercent );
				}else{
					pProgress->SetFileName( pszFile );
				}
				pProgress->SetHitCount( *pnHitCount );
				pProgress->SetFolder( pszFolder );
			}
			int nHitOldLine = nHitCount;
			int nHitCountOldLine = *pnHitCount;

			/* 一致を探す(正規表現・単語単位・文字列) */
			//	Jun. 21, 2003 genta ループ条件見直し
			//	マッチ箇所を1行から複数検出するケースを標準に，
			//	マッチ箇所を1行から1つだけ検出する場合を例外ケースととらえ，
			//	ループ継続・打ち切り条件(nGrepOutputLineType)を逆にした．
			int nStart = 0;
			while( const auto match = finder.Find( pLine, nLineLen, nStart ) ){
				++nHitCount;
				++(*pnHitCount);
				if( sGrepOption.nGrepOutputLineType != 2 ){
					//	Jun. 25, 2002 genta 桁位置は1始まりなので1を足す
					cResultWriter.AddMatch( {
						.nLine = nLine, .nColumn = match->nIndex + 1,
						.pLine = pLine, .nLineLen = nLineLen, .nEolLen = nEolCodeLen,
						.pMatch = pLine + match->nIndex, .nMatchLen = match->nLength
					} );
				}
				//	Jun. 21, 2003 genta 行単位で出力する場合は1つ見つかれば十分
				if ( sGrepOption.nGrepOutputLineType != 0 || sGrepOption.bGrepOutputFileOnly ) {
					break;
				}
				//	2003.06.10 Moca マッチした文字列の後ろから次の検索を開始する
				nStart = CLineMatchFinder::GetNextStart( pLine, nLineLen, *match );
			}
			// 2014.09.23 否ヒット行を出力
			if( sGrepOption.nGrepOutputLineType == 2 ){
				bool bNoHit = nHitOldLine == nHitCount;
				// ヒット数を戻す
				nHitCount = nHitOldLine;
				*pnHitCount = nHitCountOldLine;
				// 否ヒット行だった
				if( bNoHit ){
					nHitCount++;
					(*pnHitCount)++;
					cResultWriter.AddMatch( {
						.nLine = nLine, .nColumn = 1,
						.pLine = pLine, .nLineLen = nLineLen, .nEolLen = nEolCodeLen,
						.pMatch = pLine, .nMatchLen = nLineLen
					} );
				}
			}
			if( !bWorker && 0 < cmemMessage.GetStringLength() &&
				(nHitCount - nOutputHitCount >= 10) &&
				(::GetTickCount64() - m_lastAddTailTime) >= ADDTAIL_INTERVAL_MILLISEC
			){
				nOutputHitCount = nHitCount;
				AppendResult( *pOutput, cmemMessage );
				cmemMessage._SetStringLength(0);
			}

			// ファイル検索の場合は、1つ見つかったら終了
			if( sGrepOption.bGrepOutputFileOnly && 1 <= nHitCount ){
				break;
			}
		}

		// ファイルを明示的に閉じるが、ここで閉じないときはデストラクタで閉じている
		cfl.FileClose();
	} // try
	catch( const CError_FileOpen& ex ){
		const std::wstring strLine = grep::FormatFileOpenError( pszFullPath, ex.ErrorCode() );
		cmemMessage.AppendString( strLine.c_str(), strLine.length() );
		return 0;
	}
	catch( const CError_FileRead& ){
		CNativeW str(LS(STR_GREP_ERR_FILEREAD));
		str.Replace(L"%s", pszFullPath);
		cmemMessage.AppendNativeData( str );
	} // 例外処理終わり

	return nHitCount;
}

class CError_WriteFileOpen
{
public:
	virtual ~CError_WriteFileOpen(){}
};

/*!
	@brief ファイルをサクラエディタのウィンドウで開いていて、未保存の変更があるか

	置換するファイルごとに呼ぶので、編集ウィンドウの一覧にあるファイル名で絞り、同じファイルを開いているウィンドウにだけ聞く。
	関係の無いウィンドウが応答しなくても、待たない。
	答えは戻り値で受け取る。共有のワークバッファーは、ほかのプロセスの問い合わせで上書きされることがあるので使わない。
	答えないウィンドウ(応答なし)は、未保存の変更が無いものとして扱う。
*/
static bool IsModifiedInEditWindow( LPCWSTR pszPath )
{
	// 一覧のファイル名は長い名前なので、合わせてから比べる
	std::array<WCHAR, _MAX_PATH> szLongPath{};
	const LPCWSTR pszLongPath = ::GetLongFileName( pszPath, szLongPath.data() ) ? szLongPath.data() : pszPath;
	return std::ranges::any_of( CAppNodeManager::GetOpenedWindows(), [pszLongPath]( const EditNode& node ){
		if( 0 != _wcsicmp( node.m_szFilePath.c_str(), pszLongPath ) ){
			return false;
		}
		DWORD_PTR dwModified = 0;
		return 0 != ::SendMessageTimeoutW( node.m_hWnd, MYWM_ISMODIFIED, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &dwModified ) && 0 != dwModified;
	} );
}

class CWriteData{
public:
	CWriteData(int& hit, LPCWSTR name_, ECodeType code_, bool bBom_, bool bOldSave_, CNativeW& message)
		:nHitCount(hit)
		,fileName(name_)
		,name(name_)
		,bBom(bBom_)
		,bOldSave(bOldSave_)
		,bufferSize(0)
		,out(nullptr)
		,pcCodeBase(CCodeFactory::CreateCodeBase(code_,0))
		,memMessage(message)
	{
		name += L".skrnew";
	}
	/*!
		@brief 1 行を書き出す。一致がまだ無ければ、書き出さずにためる
		@param[in] strLine	置換後の行
		@param[in] pRawLine	置換しなかった行の、元のファイルのバイト列。文字コードを変換し直さずに、このまま書く。
							置換した行か、元のバイト列が分からないときは nullptr(strLine を変換して書く)
	*/
	void AppendLine(const CNativeW& strLine, const CMemory* pRawLine)
	{
		CMemory line;
		if( pRawLine ){
			line = *pRawLine;
		}else{
			// 場合によっては改行ごとではないので、JIS/UTF-7での出力が一定でない可能性あり
			pcCodeBase->UnicodeToCode(strLine, &line);
		}
		if( out ){
			Output(line);
			return;
		}
		bufferSize += line.GetRawLength();
		buffer.push_back(std::move(line));
		// 10MB 以上だったら出力してしまう
		if( 0xa00000 <= bufferSize ){
			OutputHead();
		}
	}
	void OutputHead()
	{
		if( !out ){
			// 同じ名前のファイルが既にあれば、この Grep 置換で作ったものではないので、上書きしない
			if( fexist( name ) ){
				throw CError_WriteFileOpen();
			}
			try{
				out = new CBinaryOutputStream(name.c_str(), true);
			}catch( const CError_FileOpen& ){
				throw CError_WriteFileOpen();
			}
			if( bBom ){
				CMemory cBom;
				pcCodeBase->GetBom(&cBom);
				out->Write(cBom.GetRawPtr(), cBom.GetRawLength());
			}
			for( const auto& line : buffer ){
				Output(line);
			}
			std::deque<CMemory>().swap(buffer);
		}
	}
	void Output(const CMemory& line)
	{
		out->Write(line.GetRawPtr(), line.GetRawLength());
	}
	/*!
		@brief 一時ファイルを閉じ、元のファイルと置き換える
		@retval true	置き換えた(一致が無く、置き換えなくてよいときも)
		@retval false	置き換えられなかった(メッセージを足した)
	*/
	bool Close()
	{
		if( nHitCount && out ){
			// 閉じるときに書き出す残りが書けないと、途中までの内容で元のファイルを置き換えてしまうので、先に書き出して確かめる。
			// 例外で抜けると、デストラクターが一時ファイルを消す
			if( 0 != ::fflush( out->GetFp() ) ){
				throw CError_FileWrite();
			}
			out->Close();
			delete out;
			out = nullptr;
			// ほかのウィンドウに未保存の変更があれば、置き換えない。
			// 置き換えると、後でそのウィンドウから保存したときに、置換の結果が失われる
			if( IsModifiedInEditWindow( fileName ) ){
				AbandonReplace( STR_GREP_REP_ERR_MODIFIED );
				return false;
			}
			// バックアップは元のファイルと同じフォルダーに作る。ラッパーにはファイル名だけを渡す(既にあれば置き換わる)
			std::optional<std::wstring> backupName;
			if( bOldSave ){
				backupName = std::filesystem::path{ fileName }.filename().wstring() + L".skrold";
			}
			// 元のファイルと書き出したファイルがあるかは、ラッパーが置き換えの直前に確かめる
			try{
				cxx::ReplaceFileW( fileName, name, backupName );
			}catch( const std::system_error& ){
				AbandonReplace( STR_GREP_REP_ERR_REPLACE );	// API が置き換えに失敗した
				return false;
			}catch( const std::invalid_argument& ){
				AbandonReplace( STR_GREP_REP_ERR_REPLACE );	// 元のファイルか書き出したファイルが無い
				return false;
			}
		}
		return true;
	}
	~CWriteData()
	{
		if( out ){
			out->Close();
			delete out;
			out = nullptr;
			::DeleteFile( name.c_str() );
		}
	}
private:
	//! 置き換えをやめる。理由の文言とファイルのパスを結果に出し、書き出したファイルを消す
	void AbandonReplace( UINT nMessageId )
	{
		memMessage.AppendString( LS(nMessageId) );
		memMessage.AppendStringF( L"[%s]\r\n", fileName );
		// 元の名前のファイルが残っていれば、書き出したファイルは要らないので消す。
		// 元の名前のファイルが無くなったときは、置換後の内容がここにしか無いので残す
		if( fexist( std::filesystem::path{ fileName } ) ){
			::DeleteFile( name.c_str() );
		}
	}

	int& nHitCount;
	LPCWSTR fileName;
	std::wstring name;
	bool bBom;
	bool bOldSave;
	size_t bufferSize;			//!< ためた行の合計のバイト数
	std::deque<CMemory> buffer;	//!< 最初の一致より前の行(書き出すバイト列)
	CBinaryOutputStream* out;
	std::unique_ptr<CCodeBase> pcCodeBase;
	CNativeW&	memMessage;
};

//! 一時ファイル(.skrnew)に書き込めなかったことを結果に足す
static void AppendFileWriteError( CNativeW& cmemMessage, const std::wstring& strFullPath )
{
	const std::wstring file = strFullPath + L".skrnew";
	CNativeW str(LS(STR_GREP_ERR_FILEWRITE));
	str.Replace(L"%s", file.c_str());
	cmemMessage.AppendNativeData( str );
}

/*!
	Grep置換実行

	@retval -1	中断した(ファイルは書き換えていない)
	@retval 0	書き換えなかった(一致が無い・開けない・書き込めない・置き換えられない)
	@return 上のほかは、書き換えたファイルの中で置換した数

	@date 2013.06.12 Moca 新規作成
*/
int CGrepAgent::DoGrepReplaceFile(
	const SGrepSearchCond&	cond,				//!< [in] 検索の条件(全ファイルで共通)
	CBregexp*				pRegexp,			//!< [in] 正規表現コンパイルデータ。既にコンパイルされている必要がある
	SGrepOutput&			out,				//!< [i/o] 結果の出力先と出力の状態
	const SGrepFilePath&	path				//!< [in] 検索するファイルの名前とパス
)
{
	// 構造体にまとめた引数を、本体で使ってきた名前で受ける(検索語は使わない)
	[[maybe_unused]] const auto& [pszKey, cmGrepReplace, sSearchOption, sGrepOption, pattern, workerRegexps] = cond;
	[[maybe_unused]] auto& [pOutput, pProgress, pnHitCount, cmemMessage, cUnicodeBuffer, heading, bWorker] = out;
	const auto& [pszFile, pszFullPath, pszBaseFolder, pszFolder, pszRelPath] = path;
	LONGLONG	nLine = 0;
	int		nHitCount = 0;
	ECodeType	nCharCode;
	CEol	cEol;
	int		nEolCodeLen;
	int		nOldPercent = 0;
	const WCHAR*	pszCodeName = L"";

	const STypeConfigMini* type = nullptr;
	if( !CDocTypeManager().GetTypeConfigMini( CDocTypeManager().GetDocumentTypeOfPath( pszFile ), &type ) ){
		return -1;
	}
	CFileLoad	cfl( type->m_encoding );	// 2012/12/18 Uchi 検査するファイルのデフォルトの文字コードを取得する様に
	bool bBom;

	try{
		// ファイルを開く
		// FileCloseで明示的に閉じるが、閉じていないときはデストラクタで閉じる
		// 2003.06.10 Moca 文字コード判定処理もFileOpenで行う
		nCharCode = cfl.FileOpen( pszFullPath, true, sGrepOption.nGrepCharSet, GetDllShareData().m_Common.m_sFile.GetAutoMIMEdecode(), &bBom );
		CWriteData output(nHitCount, pszFullPath, nCharCode, bBom, sGrepOption.bGrepBackup, cmemMessage );
		WCHAR szCpName[100];
		{
			if( CODE_AUTODETECT == sGrepOption.nGrepCharSet ){
				if( IsValidCodeType(nCharCode) ){
					wcscpy_s( szCpName, CCodeTypeName(nCharCode).Bracket() );
					pszCodeName = szCpName;
				}else{
					CCodePage::GetNameBracket(szCpName, nCharCode);
					pszCodeName = szCpName;
				}
			}
		}
		/* 処理中のユーザー操作を可能にし、中断ボタン押下をチェックする */
		if( pProgress->IsCancelRequested() ){
			return -1;
		}
		CGrepResultWriter cResultWriter(
			cmemMessage, sGrepOption,
			{ .pszFullPath = pszFullPath, .pszBaseFolder = pszBaseFolder, .pszFolder = pszFolder, .pszRelPath = pszRelPath, .pszCodeName = pszCodeName },
			heading.bBaseFolder, heading.bFolderName
		);

		const CLineMatchFinder finder( pattern, pRegexp );

		CNativeW cOutBuffer;
		// 注意 : cfl.ReadLine が throw する可能性がある
		while( RESULT_FAILURE != cfl.ReadLine( &cUnicodeBuffer, &cEol ) )
		{
			const wchar_t*	pLine = cUnicodeBuffer.GetStringPtr();
			int		nLineLen = cUnicodeBuffer.GetStringLength();

			nEolCodeLen = cEol.GetLen();
			++nLine;

			if( pProgress->IsCheckTime() ){
				/* 処理中のユーザー操作を可能にし、中断ボタン押下をチェックする */
				if( pProgress->IsCancelRequested() ){
					return -1;
				}
				//	2003.06.23 Moca 表示設定をチェック
				pProgress->ApplyRealTimeView();
				// 2002/08/30 Moca 進行状態を表示する(5MB以上)
				if( 5000000 < cfl.GetFileSize() ){
					grep::ShowReadPercent( pProgress, pszFile, cfl.GetPercent(), nOldPercent );
				}else{
					pProgress->SetFileName( pszFile );
				}
				// Grep(DoGrepFile())と同じく、ヒット数とフォルダーも表示する
				pProgress->SetHitCount( *pnHitCount );
				pProgress->SetFolder( pszFolder );
			}
			cOutBuffer.SetString( L"", 0 );
			const int nHitCountBefore = nHitCount;	// この行より前で置換した数
			bool bOutput = true;
			if( sGrepOption.bGrepOutputFileOnly && 1 <= nHitCount ){
				bOutput = false;
			}

			/* 正規表現(貼り付けなし) */
			if( sSearchOption.bRegularExp && !sGrepOption.bGrepPaste ){
				// gオプションで行末まで一度に置換する
				if( const int nMatchNum = pRegexp->Replace( pLine, nLineLen, 0 ) ){
					//	パターン発見
					const int nIndex = pRegexp->GetIndex();
					if( bOutput ){
						/* 見出しと結果を cmemMessage に足す */
						cResultWriter.AddMatch( {
							.nLine = nLine, .nColumn = nIndex + 1,
							.pLine = pLine, .nLineLen = nLineLen, .nEolLen = nEolCodeLen,
							.pMatch = pLine + nIndex, .nMatchLen = pRegexp->GetMatchLen()
						} );
					}
					output.OutputHead();
					nHitCount += nMatchNum;
					*pnHitCount += nMatchNum;
					cOutBuffer.AppendString( pRegexp->GetString(), pRegexp->GetStringLen() );
				}else{
					cOutBuffer.AppendString( pLine, nLineLen );
				}
			}
			/* 一致を探して置き換える(正規表現で貼り付け・単語単位・文字列) */
			else{
				int nStart = 0;
				int nCopyFrom = 0;	// 置換後の行に、まだ写していない部分の始まり
				while( const auto match = finder.Find( pLine, nLineLen, nStart ) ){
					if( bOutput ){
						/* 見出しと結果を cmemMessage に足す */
						cResultWriter.AddMatch( {
							.nLine = nLine, .nColumn = match->nIndex + 1,
							.pLine = pLine, .nLineLen = nLineLen, .nEolLen = nEolCodeLen,
							.pMatch = pLine + match->nIndex, .nMatchLen = match->nLength
						} );
						if( sGrepOption.nGrepOutputLineType != 0 || sGrepOption.bGrepOutputFileOnly ){
							bOutput = false;
						}
					}
					output.OutputHead();
					++nHitCount;
					++(*pnHitCount);
					// 一致の前の部分を写す(一致が写し始める位置より前なら写さない)
					cOutBuffer.AppendString( &pLine[nCopyFrom], std::max( 0, match->nIndex - nCopyFrom ) );
					cOutBuffer.AppendNativeData( cmGrepReplace );
					//	2003.06.10 Moca マッチした文字列の後ろから次の検索を開始する
					nStart = CLineMatchFinder::GetNextStart( pLine, nLineLen, *match );
					//	長さ 0 の一致では探し始める位置だけを 1 文字進め、飛ばした文字は次に写す(#2851)
					nCopyFrom = match->nIndex + match->nLength;
				}
				if( nCopyFrom < nLineLen ){
					cOutBuffer.AppendString( &pLine[nCopyFrom], nLineLen - nCopyFrom );
				}
			}
			// 置換しなかった行は、元のバイト列のまま書く
			output.AppendLine( cOutBuffer, nHitCount == nHitCountBefore ? cfl.GetRawLine() : nullptr );

			if( 0 < cmemMessage.GetStringLength() &&
				(::GetTickCount64() - m_lastAddTailTime > ADDTAIL_INTERVAL_MILLISEC)
			){
				AppendResult( *pOutput, cmemMessage );
				cmemMessage._SetStringLength(0);
			}
		}

		// ファイルを明示的に閉じるが、ここで閉じないときはデストラクタで閉じている
		cfl.FileClose();
		if( !output.Close() ){
			return 0;
		}
	} // try
	catch( const CError_FileOpen& ex ){
		const std::wstring strLine = grep::FormatFileOpenError( pszFullPath, ex.ErrorCode() );
		cmemMessage.AppendString( strLine.c_str(), strLine.length() );
		return 0;
	}
	catch( const CError_FileRead& ){
		CNativeW str(LS(STR_GREP_ERR_FILEREAD));
		str.Replace(L"%s", pszFullPath);
		cmemMessage.AppendNativeData( str );
		return 0;
	}
	catch( const CError_WriteFileOpen& ){
		AppendFileWriteError( cmemMessage, pszFullPath );
		return 0;
	}
	catch( const CError_FileWrite& ){
		AppendFileWriteError( cmemMessage, pszFullPath );
		return 0;
	} // 例外処理終わり

	return nHitCount;
}
