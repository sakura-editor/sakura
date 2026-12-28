/*!	@file
	
	@brief GREP support library
	
	@author wakura
	@date 2008/04/28
*/
/*
	Copyright (C) 2008, wakura
	Copyright (C) 2018-2022, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#ifndef SAKURA_CGREPENUMFILEBASE_6B85547E_13E4_4183_AE06_B4D6395ABC88_H_
#define SAKURA_CGREPENUMFILEBASE_6B85547E_13E4_4183_AE06_B4D6395ABC88_H_
#pragma once

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>
#include <windows.h>
#include <string.h>
#include <tchar.h>
#include <Shlwapi.h>
#include "cxx/ResourceHolder.hpp"
#include "grep/CGrepEnumKeys.h"
#include "util/string_ex.h"

//! 列挙した 1 件
struct SGrepEnumItem {
	std::wstring	strName;		//!< 名前
	ULONGLONG		nFileSize = 0;	//!< ファイルの大きさ(バイト)
	bool			bLink = false;	//!< ほかのフォルダー・ファイルを指すもの(ジャンクション・シンボリックリンク)か
};
using VPGrepEnumItem = std::vector< SGrepEnumItem >;

//! 列挙できなかったフォルダー
struct SGrepEnumError {
	std::wstring	strFolder;		//!< フォルダーのパス(末尾に区切りは付かない)
	DWORD			dwError = 0;	//!< 理由(Windows のエラーコード)
};

class CGrepEnumOptions {
public:
	CGrepEnumOptions()
		:m_bIgnoreHidden(false)
		,m_bIgnoreReadOnly(false)
		,m_bIgnoreSystem(false)
	{}
	bool	m_bIgnoreHidden;
	bool	m_bIgnoreReadOnly;
	bool	m_bIgnoreSystem;
};

class CGrepEnumFileBase {
private:
	//! m_compareKeys のハッシュ
	struct SKeyHash {
		using is_transparent = void;
		size_t operator()( std::wstring_view key ) const noexcept
		{
			return std::hash<std::wstring_view>{}( key );
		}
	};

	VPGrepEnumItem m_vpItems;	//!< 列挙した名前(列挙した順)
	std::unordered_set<std::wstring, SKeyHash, std::equal_to<>> m_compareKeys;	//!< IsExist() で探す名前(MakeCompareKey() の形)
	std::vector<SGrepEnumError> m_errors;	//!< 列挙できなかったフォルダー(キーごとに足すので、同じフォルダーが重なることがある)

	using Me = CGrepEnumFileBase;

	/*!
		@brief 同じファイル(フォルダー)かを比べるためのキーを作る

		フォルダー部分は、利用者が書いたままのことがあるので、大文字・小文字の違いと、/ と \ の違いを無くす。
		最後の名前は、FindFirstFile() が返す実際の名前なので、そのまま比べる。
		. や .. は取り除かない(sub1\..\a.txt と sub2\..\a.txt は、別のものとして扱う)。
	*/
	static std::wstring MakeCompareKey( std::wstring_view name )
	{
		std::wstring key( name );
		std::ranges::replace( key, L'/', L'\\' );
		if( const auto nDelimiter = key.rfind( L'\\' ); std::wstring::npos != nDelimiter ){
			::CharUpperBuffW( key.data(), static_cast<DWORD>( nDelimiter + 1 ) );
		}
		return key;
	}

	/*!
		@brief 列挙できなかったフォルダーを、理由と一緒に覚える

		一致するものが無いだけのときと、キーの側の理由(使えない文字がある、キーのフォルダー部分のフォルダーが無い)のときは、覚えない。

		@param[in]	svPath		列挙したパス(フォルダーとキーをつないだもの)
		@param[in]	dwError		FindFirstFile()・FindNextFile() のエラーコード
		@param[in]	bKeyFolder	フォルダー部分のあるキー(sub\*.h など)で、列挙を始められなかったか
	*/
	void AddError( std::wstring_view svPath, DWORD dwError, bool bKeyFolder )
	{
		// 一致するものが無いだけか、キーに使えない文字がある
		if( ERROR_FILE_NOT_FOUND == dwError || ERROR_NO_MORE_FILES == dwError || ERROR_INVALID_NAME == dwError ){
			return;
		}
		// キーのフォルダー部分のフォルダーが無い
		if( bKeyFolder && ( ERROR_PATH_NOT_FOUND == dwError || ERROR_DIRECTORY == dwError ) ){
			return;
		}
		m_errors.emplace_back( std::wstring( svPath.substr( 0, svPath.find_last_of( L"\\/" ) ) ), dwError );
	}

public:
	CGrepEnumFileBase() noexcept = default;
	CGrepEnumFileBase(const Me&) = delete;
	Me& operator = (const Me&) = delete;
	CGrepEnumFileBase(Me&&) noexcept = delete;
	Me& operator = (Me&&) noexcept = delete;
	virtual ~CGrepEnumFileBase() = default;

	void ClearItems( void ){
		m_vpItems.clear();
		m_compareKeys.clear();
		m_errors.clear();
		return;
	}

	//! 列挙した名前か、AddExceptPath() で足したパスか(フォルダー部分だけ、大文字・小文字と、/ と \ の違いを無視する)
	bool IsExist( std::wstring_view svFileName ) const {
		return m_compareKeys.contains( MakeCompareKey( svFileName ) );
	}

	//! 除外の一覧に、フルパスを足す(IsExist() で見つかる。GetCount()・GetFileName() の一覧には入れない)
	void AddExceptPath( std::wstring_view svFullPath ){
		m_compareKeys.insert( MakeCompareKey( svFullPath ) );
	}

	virtual BOOL IsValid( WIN32_FIND_DATA& w32fd, LPCWSTR pFile = nullptr ){
		if( ! IsExist( pFile ? pFile : w32fd.cFileName ) ){
			return TRUE;
		}
		return FALSE;
	}

	//! 列挙できなかったフォルダー(途中で失敗したものも含む)
	const std::vector<SGrepEnumError>& GetErrors() const {
		return m_errors;
	}

	int GetCount( void ) const {
		return (int)m_vpItems.size();
	}

	LPCWSTR GetFileName( int i ) const {
		if( i < 0 || i >= GetCount() ) return nullptr;
		return m_vpItems[ i ].strName.c_str();
	}

	ULONGLONG GetFileSize( int i ) const {
		if( i < 0 || i >= GetCount() ) return 0;
		return m_vpItems[ i ].nFileSize;
	}

	//! ほかのフォルダー・ファイルを指すもの(ジャンクション・シンボリックリンク)か
	bool IsLink( int i ) const {
		return 0 <= i && i < GetCount() && m_vpItems[ i ].bLink;
	}

	int Enumerates( LPCWSTR lpBaseFolder, VGrepEnumKeys& vecKeys, CGrepEnumOptions& option, CGrepEnumFileBase* pExceptItems = nullptr ){
		int found = 0;

		// 基底フォルダーは長さの上限を設けずに扱う(固定長バッファを使わなくなったため上限が不要)
		const std::wstring_view svBaseFolder = lpBaseFolder ? std::wstring_view( lpBaseFolder ) : std::wstring_view();

		// 作業用バッファはループの外に置き、確保済みの領域を使い回す
		std::wstring strPath;
		std::wstring strName;
		std::wstring strFullPath;

		for( const auto& strKey : vecKeys ){
			// 基準フォルダーが空(絶対パスのキー)なら区切りを付けない
			strPath.assign( svBaseFolder );
			if( !svBaseFolder.empty() ){
				strPath.append( L"\\" );
			}
			strPath.append( strKey );

			// strKey ==> "subdir\*.h" 等の場合に後で(ファイル|フォルダー)名に "subdir\" を連結する
			const auto keyDirPos = strKey.find_last_of( L"\\/" );
			const auto nKeyDirLen = ( std::wstring::npos != keyDirPos ) ? keyDirPos + 1 : 0;

			WIN32_FIND_DATA w32fd;
			HANDLE handle = ::FindFirstFile( strPath.c_str(), &w32fd );
			if( INVALID_HANDLE_VALUE == handle ){
				AddError( strPath, ::GetLastError(), 0 < nKeyDirLen );
				continue;
			}
			// 検索ハンドルをスマートポインタに入れる(途中で抜けても確実に閉じる)
			using FindFileHolder = cxx::ResourceHolder<&::FindClose>;
			FindFileHolder handleHolder{ handle };
			do{
				if( !::PathMatchSpec( w32fd.cFileName, strKey.c_str() + nKeyDirLen ) ){
					continue;
				}
				if( option.m_bIgnoreHidden && (w32fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) ){
					continue;
				}
				if( option.m_bIgnoreReadOnly && (w32fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ){
					continue;
				}
				if( option.m_bIgnoreSystem && (w32fd.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM) ){
					continue;
				}
				strName.assign( strKey, 0, nKeyDirLen );
				strName.append( w32fd.cFileName );
				strFullPath.assign( svBaseFolder );
				if( !svBaseFolder.empty() ){
					strFullPath.append( L"\\" );
				}
				strFullPath.append( strName );
				if( !IsValid( w32fd, strName.c_str() ) ){
					continue;
				}
				if( pExceptItems && pExceptItems->IsExist( strFullPath ) ){
					continue;
				}
				// 4GB を超えるファイルもあるので、上位 32 ビットも合わせて持つ
				const ULONGLONG nFileSize = ( static_cast<ULONGLONG>( w32fd.nFileSizeHigh ) << 32 ) | w32fd.nFileSizeLow;
				// OneDrive などの、ほかの場所を指さない再解析ポイントは、リンクとしない(タグは dwReserved0 に入る)
				const bool bLink = ( w32fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ) && IsReparseTagNameSurrogate( w32fd.dwReserved0 );
				m_vpItems.emplace_back( strName, nFileSize, bLink );
				m_compareKeys.insert( MakeCompareKey( strName ) );
				found++; // 2011.11.19
				if( pExceptItems && nKeyDirLen ){
					// フォルダーを含んだパスなら検索済みとして除外指定に追加する
					pExceptItems->AddExceptPath( strFullPath );
				}
			}while( ::FindNextFile( handle, &w32fd ) );
			// 途中で失敗すると(ネットワークの切断など)、見つけた分だけになる。終わりまで列挙したときは、AddError() が覚えない
			AddError( strPath, ::GetLastError(), false );
		}
		return found;
	}
};

#endif /* SAKURA_CGREPENUMFILEBASE_6B85547E_13E4_4183_AE06_B4D6395ABC88_H_ */
