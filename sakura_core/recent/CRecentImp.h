/*! @file */
// 各CRecent実装クラスのベースクラス
/*
	Copyright (C) 2008, kobake
	Copyright (C) 2018-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#ifndef SAKURA_CRECENTIMP_B18E6196_5684_44E4_91E0_ADB1542BF7E1_H_
#define SAKURA_CRECENTIMP_B18E6196_5684_44E4_91E0_ADB1542BF7E1_H_
#pragma once

#include <type_traits>

#include "recent/CRecent.h"

template < class DATA_TYPE, class RECEIVE_TYPE = const DATA_TYPE* >
class CRecentImp : public CRecent{
	using Me = CRecentImp<DATA_TYPE, RECEIVE_TYPE>;

	typedef DATA_TYPE							DataType;
	typedef RECEIVE_TYPE						ReceiveType;

public:
	CRecentImp(){ Terminate(); }
	CRecentImp(const Me&) = delete;
	Me& operator = (const Me&) = delete;
	CRecentImp(Me&&) noexcept = delete;
	Me& operator = (Me&&) noexcept = delete;
	virtual ~CRecentImp(){ Terminate(); }

protected:
	//生成
	bool Create(
		DataType*		pszItemArray,	//!< アイテム配列へのポインタ
		size_t			nTextMaxLength,	//!< 最大テキスト長(終端含む)
		int*			pnItemCount,	//!< アイテム個数へのポインタ
		bool*			pbItemFavorite,	//!< お気に入りへのポインタ(NULL許可)
		int				nArrayCount,	//!< 最大管理可能なアイテム数
		int*			pnViewCount		//!< 表示個数(NULL許可)
	);
public:
	void Terminate() override;
	bool IsAvailable() const;
	void _Recovery();

	//更新
	bool ChangeViewCount( int nViewCount );	//表示数の変更
	bool UpdateView() override;

	//プロパティ取得系
	int GetArrayCount() const override { return m_nArrayCount; }	//最大要素数
	int GetItemCount() const override { return ( IsAvailable() ? *m_pnUserItemCount : 0); }	//登録アイテム数
	int GetViewCount() const override { return ( IsAvailable() ? (m_pnUserViewCount ? *m_pnUserViewCount : m_nArrayCount) : 0); }	//表示数
	size_t GetTextMaxLength() const override { return m_nTextMaxLength; }

	//お気に入り制御系
	bool SetFavorite( int nIndex, bool bFavorite = true) override;	//お気に入りに設定
	bool ResetFavorite( int nIndex ) { return SetFavorite( nIndex, false ); }	//お気に入りを解除
	void ResetAllFavorite();			//お気に入りをすべて解除
	bool IsFavorite( int nIndex ) const override;			//お気に入りか調べる

	//アイテム制御
	bool AppendItem( ReceiveType pItemData );	//アイテムを先頭に追加
	bool AppendItemText( LPCWSTR pszText ) override;
	bool EditItemText( int nIndex, LPCWSTR pszText ) override;
	bool DeleteItem( int nIndex ) override;				//アイテムをクリア
	bool DeleteItem( ReceiveType pItemData )
	{
		return DeleteItem( FindItem( pItemData ) );
	}
	bool DeleteItemsNoFavorite() override;			//お気に入り以外のアイテムをクリア
	void DeleteAllItem() override;					//アイテムをすべてクリア

	//アイテム取得
	const DataType* GetItem( int nIndex ) const;
	DataType* GetItem( int nIndex ){ return const_cast<DataType*>(static_cast<const Me*>(this)->GetItem(nIndex)); }
	int FindItem( ReceiveType pItemData ) const;

	bool MoveItem( int nSrcIndex, int nDstIndex );	//アイテムを移動

	//オーバーライド用インターフェース
	virtual int CompareItem(const DataType* lhs, ReceiveType rhs) const
	{
		if constexpr (requires { lhs->compare(rhs); }) {
			return lhs->compare(rhs);
		}
		else {
			return 0;
		}
	}

	void CopyItem(
		DataType* dst,
		ReceiveType src
	) const
	{
		if constexpr (std::is_same_v<ReceiveType, LPCWSTR>) {
			wcscpy_s(*dst, src);
		}
		else {
			*dst = *src;
		}
	}

	bool DataToReceiveType(
		ReceiveType* dst,
		const DataType* src
	) const
	{
		if constexpr (std::is_same_v<ReceiveType, LPCWSTR>) {
			*dst = *src;
		}
		else {
			*dst = src;
		}
		return true;
	}

	const WCHAR* GetItemText(int nIndex) const override
	{
		if constexpr (std::convertible_to<const DataType&, const WCHAR*>) {
			// インデックスが範囲外でも0なら空を返す
			if (GetItemCount() <= nIndex && 0 == nIndex) return L"";
			return *GetItem(nIndex);
		}
		else {
			return nullptr;
		}
	}

	virtual bool TextToDataType(
		 DataType* dst [[maybe_unused]],
		 LPCWSTR pszText [[maybe_unused]]
	) const
	{
		if constexpr (std::is_same_v<ReceiveType, LPCWSTR>) {
			if (!ValidateReceiveType(pszText)) {
				return false;
			}
			CopyItem(dst, pszText);
			return true;
		}
		else {
			return false;
		}
	}

	bool ValidateReceiveType( ReceiveType p ) const
	{
		if constexpr( std::is_same_v<ReceiveType, LPCWSTR> ){
			return ::wcsnlen(p, GetTextMaxLength()) < GetTextMaxLength();
		}
		else {
			// CRecentEditNodeの実装（おそらくバグ。）
			return true;
		}
	}

	//実装補助
private:
	const DataType* GetItemPointer(int nIndex) const;
	DataType* GetItemPointer(int nIndex){ return const_cast<DataType*>(static_cast<const Me*>(this)->GetItemPointer(nIndex)); }
	void   ZeroItem( int nIndex );	//アイテムをゼロクリアする
	int    GetOldestItem( int nIndex, bool bFavorite );	//最古のアイテムを探す
	bool   CopyItem( int nSrcIndex, int nDstIndex );

protected:
	//内部フラグ
	bool		m_bCreate;				//!< Create済みか

	//外部参照
	DataType*	m_puUserItemData;		//!< アイテム配列へのポインタ
	int*		m_pnUserItemCount;		//!< アイテム個数へのポインタ
	bool*		m_pbUserItemFavorite;	//!< お気に入りへのポインタ (NULL許可)
	int			m_nArrayCount;			//!< 最大管理可能なアイテム数
	int*		m_pnUserViewCount;		//!< 表示個数 (NULL許可)
	size_t		m_nTextMaxLength;		//!< 最大テキスト長(終端含む)
};

#endif /* SAKURA_CRECENTIMP_B18E6196_5684_44E4_91E0_ADB1542BF7E1_H_ */
