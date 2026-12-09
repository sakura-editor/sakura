/*!	@file
	@brief テキストのレイアウト情報

	@author Norio Nakatani
	@date 1998/3/11 新規作成
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani
	Copyright (C) 2002, YAZAKI
	Copyright (C) 2018-2022, Sakura Editor Organization

	This source code is designed for sakura editor.
	Please contact the copyright holder to use this code for other purpose.
*/
#include "StdAfx.h"
#include "CLayout.h"
#include "CLayoutMgr.h"
#include "charset/charcode.h"
#include "extmodule/CBregexp.h" // CLayoutMgrの定義で必要

/*!
 * @brief コンストラクタ
 *
 * @date 2007/08/23 kobake コンストラクタでメンバ変数を初期化するようにした
 */
CLayout::CLayout(
	const CDocLine* pcDocLine,		//!< 実データへの参照
	CLogicPoint		ptLogicPos,		//!< 実データ参照位置
	CLogicInt		nLength,		//!< 実データ内データ長
	EColorIndexType	nTypePrev,
	CLayoutInt		nTypeIndent,
	CLayoutColorInfo* pColorInfo
)
	: m_pCDocLine{ pcDocLine }
	, m_ptLogicPos{ ptLogicPos }	// 実データ参照位置
	, m_nLength{ nLength }			// 実データ内データ長
	, m_nTypePrev{ nTypePrev }		// タイプ 0=通常 1=行コメント 2=ブロックコメント 3=シングルクォーテーション文字列 4=ダブルクォーテーション文字列
	, m_nIndent{ nTypeIndent }		// このレイアウト行のインデント数 @@@ 2002.09.23 YAZAKI
	, m_cExInfo{ pColorInfo }
{
}

CLayout::~CLayout()
{
	return;
}

void CLayout::DUMP( void )
{
#if ENABLE_DEBUG_DUMP

	DEBUG_TRACE( L"\n\n■CLayout::DUMP()======================\n" );
	DEBUG_TRACE( L"m_ptLogicPos.y=%d\t\t対応する論理行番号\n", m_ptLogicPos.y );
	DEBUG_TRACE( L"m_ptLogicPos.x=%d\t\t対応する論理行の先頭からのオフセット\n", m_ptLogicPos.x );
	DEBUG_TRACE( L"m_nLength=%d\t\t対応する論理行のハイト数\n", (int)m_nLength );
	DEBUG_TRACE( L"m_nTypePrev=%d\t\tタイプ 0=通常 1=行コメント 2=ブロックコメント 3=シングルクォーテーション文字列 4=ダブルクォーテーション文字列 \n", m_nTypePrev );
	DEBUG_TRACE( L"======================\n" );

#endif // if ENABLE_DEBUG_DUMP

	return;
}

//!レイアウト幅を計算。改行は含まない。
//2007.10.11 kobake 作成
//2007.11.29 kobake タブ幅が計算されていなかったのを修正
//2011.12.26 Moca インデントは含むように変更(座標変換バグ修正)
CLayoutInt CLayout::CalcLayoutWidth(const CLayoutMgr& cLayoutMgr) const
{
	//ソース
	const wchar_t* pText    = m_pCDocLine->GetPtr();
	CLogicInt      nTextLen = m_pCDocLine->GetLengthWithoutEOL();

	//計算
	CLayoutInt nWidth = GetIndent();
	CLogicInt nLen = GetLogicPos().x + m_nLength; //EOL=0,1
	for(CLogicInt i=m_ptLogicPos.GetX2();i<nLen;){
		if(pText[i]==WCODE::TAB || (pText[i] == L',' && cLayoutMgr.m_tsvInfo.m_nTsvMode == TSV_MODE_CSV)){
			nWidth += cLayoutMgr.GetActualTsvSpace(nWidth, pText[i], GetIndent());
		}
		else{
			nWidth += cLayoutMgr.GetLayoutXOfChar(pText, nTextLen, i);
		}
		i += t_max(CLogicInt(1), CNativeW::GetSizeOfChar(pText, nTextLen, i));
	}
	return nWidth;
}

//! オフセット値をレイアウト単位に変換して取得。2007.10.17 kobake
CLayoutInt CLayout::CalcLayoutOffset(const CLayoutMgr& cLayoutMgr, CLogicInt nStartPos, CLayoutInt nStartOffset) const
{
	CLayoutInt nRet = nStartOffset;
	if(this->GetLogicOffset()){
		const wchar_t* pLine = this->m_pCDocLine->GetPtr();
		int nLineLen = this->m_pCDocLine->GetLengthWithEOL();
		const int nOffset = GetLogicOffset();
		for(int i = (Int)nStartPos; i < nOffset; i++){
			if(pLine[i]==WCODE::TAB || pLine[i] == L','){
				nRet+=cLayoutMgr.GetActualTsvSpace(nRet, pLine[i], nStartOffset);
			}
			else{
				nRet+=CNativeW::GetKetaOfChar(pLine,nLineLen,i);
			}
		}
	}
	return nRet;
}
