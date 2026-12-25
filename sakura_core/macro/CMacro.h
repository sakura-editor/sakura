/*!	@file
	@brief キーボードマクロ

	CMacroのインスタンスひとつが、1コマンドになる。

	@author Norio Nakatani
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2002, YAZAKI
	Copyright (C) 2003, 鬼
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/

#ifndef SAKURA_CMACRO_E1ABA5D8_7ACF_417B_A668_A7AD9714118A_H_
#define SAKURA_CMACRO_E1ABA5D8_7ACF_417B_A668_A7AD9714118A_H_
#pragma once

#include "basis/GrepInfo.h"
#include "basis/primitive.h"
#include "func/Funccode.h"

#include <list>
#include <string>
#include <string_view>

#include <objidl.h>  // VARIANT等
#include <Windows.h>

class CTextOutputStream;
class CEditView;

enum EMacroParamType{
	EMacroParamTypeNull,
	EMacroParamTypeInt,
	EMacroParamTypeStr,
};

struct CMacroParam {
	static int ParseIntParam(
		std::wstring_view source,
		size_t& consumed
	);

	static std::wstring ParseStringParam(
		std::wstring_view source,
		size_t& consumed
	);

	/*!
	 * @brief 空の引数を構築する
	 */
	CMacroParam() = default;

	/*!
	 * @brief 文字列引数を構築する
	 */
	explicit CMacroParam(
		std::wstring_view strParam
	)
		: m_eType{ EMacroParamTypeStr }
		, m_Data{ strParam }
	{
	}

	/*!
	 * @brief 数値引数を構築する
	 *
	 * @note 符号付整数として文字列化して保持する
	 */
	explicit CMacroParam(
		LPARAM lParam
	)
		: m_eType{ EMacroParamTypeInt }
		, m_Data{ std::to_wstring(static_cast<ptrdiff_t>(lParam)) }
	{
	}

	CMacroParam(const CMacroParam&) = default;
	CMacroParam& operator = (const CMacroParam&) = default;

	~CMacroParam() = default;

	std::wstring str() const;

	EMacroParamType m_eType = EMacroParamTypeNull;
	std::wstring	m_Data{};
};

/*! @brief キーボードマクロの1コマンド

	引数をリスト構造にして、いくつでも持てるようにしてみました。
	スタックにするのが通例なのかもしれません（よくわかりません）。
	
	今後、制御構造が入っても困らないようにしようと思ったのですが、挫折しました。
	
	さて、このクラスは次のような前提で動作している。

	@li 引数のリストを、m_pParamTopからのリスト構造で保持。
	@li 引数を新たに追加するには、AddParam()を使用する。
	  AddParamにどんな値が渡されてもよいように準備するコト。
	  渡された値が数値なのか、文字列へのポインタなのかは、m_nFuncID（機能 ID）によって、このクラス内で判別し、よろしくやること。
	@li 引数は、CMacro内部ではすべて文字列で保持すること（数値97は、"97"として保持）（いまのところ）
*/
class CMacro final
{
private:
	using CMacroHolder = std::unique_ptr<CMacro>;
	using ParamsList = std::list<CMacroParam>;

	using Me = CMacro;

public:
	static CMacroHolder ParseMacro(
		std::wstring_view source,
		ptrdiff_t& index,
		std::span<WCHAR> szFuncName,
		int& nArgs,
		WCHAR& quoteChar
	);

	/*
	||  Constructors
	*/
	explicit CMacro(EFunctionCode nFuncID);	//	機能IDを指定して初期化

	CMacro(const Me&) = delete;
	Me& operator = (const Me&) = delete;

	~CMacro();

	// 2007.07.20 genta : flags追加
	bool Exec( CEditView* pcEditView, int flags ) const; //2007.09.30 kobake const追加
	void Save( HINSTANCE hInstance, CTextOutputStream& out ) const; //2007.09.30 kobake const追加
	
	void AddLParam( const LPARAM* lParam, const CEditView* pcEditView  );	//@@@ 2002.2.2 YAZAKI pcEditViewも渡す

	void AddStringParam(std::wstring_view szParam);

	template <basis::NullTerminatedStringConstructible<WCHAR> A>
		requires (!std::is_same_v<A, std::wstring_view>)
	void AddStringParam(
		const A& param
	)
	{
		// 引数はNUL終端文字列として扱う
		cxx::NullTerminatedString<WCHAR> _Param{ param };

		// 文字列を渡すバージョンを呼び出す
		AddStringParam(
			_Param.str()
		);
	}

	//[[deprecated("use string-version instead.")]]
	void AddStringParam(const WCHAR* szParam, int nLength)
	{
		// この例外が出る場合、使い方が誤っているので、呼出元を修正すること。
		if (nLength < 0) throw std::invalid_argument("nSrcLen must be positive.");

		auto s = std::wstring_view{ szParam, size_t(nLength) };
		AddStringParam(s);
	}

	void AddIntParam( const LPARAM nParam );

	static bool HandleCommand( CEditView *View, EFunctionCode ID, const WCHAR* Argument[], const int ArgLengths[], const int ArgSize );
	static bool HandleFunction( CEditView *View, EFunctionCode ID, const VARIANT *Arguments, const int ArgSize, VARIANT &Result);

	//! Grep・Grep置換マクロの引数から、Grep の入力一式を作る
	static GrepInfo MakeGrepInfo( const WCHAR* pszKey, const WCHAR* pszRep, const WCHAR* pszFile, const WCHAR* pszFolder, LPARAM lFlag, ECodeType nCharSet );
	//! Grep の入力一式から、Grep・Grep置換マクロの第 4 引数のフラグを作る(MakeGrepInfo() の逆)
	static LPARAM MakeGrepFlag( const GrepInfo& gi );
	//2009.10.29 syat HandleCommandとHandleFunctionの引数を少しそろえた

	/*
	||  Attributes & Operations
	*/
private:
	/*
	||  実装ヘルパ関数
	*/
	EFunctionCode	m_nFuncID;		//	機能ID
	ParamsList		m_Params{};		//!< 引数リスト
};

#endif /* SAKURA_CMACRO_E1ABA5D8_7ACF_417B_A668_A7AD9714118A_H_ */
