/*!	@file
	@brief Drag & Drop

	@author Norio Nakatani
*/
/*
	Copyright (C) 1998-2001, Norio Nakatani, Yebisuya Sugoroku
	Copyright (C) 2002, aroka
	Copyright (C) 2008, ryoji
	Copyright (C) 2009, ryoji
	Copyright (C) 2018-2026, Sakura Editor Organization

	This source code is designed for sakura editor.
	Please contact the copyright holders to use this code for other purpose.
*/

#include "StdAfx.h"
#include "_os/CDropTarget.h"

#include "basis/primitive.h"
#include "charset/CCodeFactory.h"
#include "util/os/Ole32.hpp"

#include "window/CEditWnd.h"	// 2008.06.20 ryoji
#include "view/CEditView.h"// 2002/2/3 aroka
#include "_main/global.h"
#include "CClipboard.h"
#include "CSelectLang.h"

CDropTarget::CDropTarget(CEditView* pCEditView)
	: m_pcEditView{ pCEditView }
{
	return;
}

CDropTarget::~CDropTarget()
{
	return;
}

IFACEMETHODIMP CDropTarget::DragEnter(
	LPDATAOBJECT pDataObject,
	DWORD dwKeyState,
	POINTL pt,
	LPDWORD pdwEffect
)
{
	DEBUG_TRACE( L"CDropTarget::DragEnter()\n" );
	return m_pcEditView->DragEnter( pDataObject, dwKeyState, pt, pdwEffect );
}

IFACEMETHODIMP CDropTarget::DragOver(
	DWORD dwKeyState,
	POINTL pt,
	LPDWORD pdwEffect
)
{
	return m_pcEditView->DragOver( dwKeyState, pt, pdwEffect );
}

IFACEMETHODIMP CDropTarget::DragLeave()
{
	return m_pcEditView->DragLeave();
}

IFACEMETHODIMP CDropTarget::Drop(
	LPDATAOBJECT pDataObject,
	DWORD dwKeyState,
	POINTL pt,
	LPDWORD pdwEffect
)
{
	return m_pcEditView->Drop( pDataObject, dwKeyState, pt, pdwEffect );
}

/* static */ DWORD CDropSource::DoDragDrop(
	LPDATAOBJECT pDataObject,
	DWORD dwDesiredEffects,
	bool bLeft
)
{
	DWORD dwEffects;

	const auto dropSource = Base::make_instance<Me>(bLeft);

	if (FAILED(Ole32::getInstance()->DoDragDrop(
			pDataObject,
			dropSource,
			dwDesiredEffects,
			&dwEffects
		)))
	{
		dwEffects = DROPEFFECT_NONE;
	}

	return dwEffects;
}

IFACEMETHODIMP CDropSource::QueryContinueDrag(
	BOOL bEscapePressed,
	DWORD dwKeyState
)
{
	if (const auto altButtonPressed = dwKeyState & (m_bLeft ? MK_RBUTTON : MK_LBUTTON);
		bEscapePressed || altButtonPressed)
		return DRAGDROP_S_CANCEL;

	if (const auto targetButtonPressed = dwKeyState & (m_bLeft ? MK_LBUTTON : MK_RBUTTON);
		!targetButtonPressed)
		return DRAGDROP_S_DROP;

	return S_OK;
}

IFACEMETHODIMP CDropSource::GiveFeedback(
	DWORD dropEffect [[maybe_unused]]
)
{
	return DRAGDROP_S_USEDEFAULTCURSORS;
}

/* static */ CLIPFORMAT CDataObject::cfColumnSelect	= (CLIPFORMAT)::RegisterClipboardFormatW(L"MSDEVColumnSelect");
/* static */ CLIPFORMAT CDataObject::cfLineSelect1	= (CLIPFORMAT)::RegisterClipboardFormatW(L"MSDEVLineSelect");
/* static */ CLIPFORMAT CDataObject::cfLineSelect2	= (CLIPFORMAT)::RegisterClipboardFormatW(L"VisualStudioEditorOperationsLineCutCopyClipboardTag");
/* static */ CLIPFORMAT CDataObject::cfSakuraClip	= (CLIPFORMAT)::RegisterClipboardFormatW(L"SAKURAClipW");

/*!
 * @brief コンストラクター
 * 
 * @param[in] text クリップボードに格納する文字列
 * @param[in] bColumnSelect 矩形選択か
 * @param[in] bLineSelect 行選択か
 * @param[in] eCharset 文字コード種別
 * 
 * @date 2008/03/26 ryoji 複数フォーマット対応
*/
CDataObject::CDataObject(
	std::wstring_view text,
	bool bColumnSelect,
	bool bLineSelect,
	ECodeType eCharset
)
	: m_Text(text)
	, m_eCodeType(eCharset)
{
	// UNICODETEXTはデフォルトで作成する

	// 独自形式もできるだけ作成する
	using size_type = CClipboard::SAKURAClipW_LengthFieldType;
	if (m_Text.length() <= size_t(std::numeric_limits<size_type>::max())) {
		// 長さフィールドで表せない長さのときは独自形式では受け渡さない
		m_Formats.emplace(cfSakuraClip);
	}

	// 矩形選択が指定されている場合
	if (bColumnSelect) {
		m_Formats.emplace(cfColumnSelect);
	}

	// 行選択が指定されている場合
	if (bLineSelect) {
		m_Formats.emplace(cfLineSelect1);
		m_Formats.emplace(cfLineSelect2);
	}

	// 文字コードがSJISの場合
	if (ECodeType::CODE_SJIS == m_eCodeType) {
		m_Formats.emplace(CF_TEXT);
		m_Formats.emplace(CF_LOCALE);
	}
}

/** IDataObject::GetData
	@date 2008.03.26 ryoji 複数フォーマット対応
*/
STDMETHODIMP CDataObject::GetData(
	LPFORMATETC lpfe,
	LPSTGMEDIUM lpsm
)
{
	// OLE_E_NOTRUNNING は返さない

	// 内部データは変更不可。

	if (!lpfe || !lpsm)
		return E_INVALIDARG;

	if (const auto hr = QueryGetData(lpfe); FAILED(hr)) return hr;

	auto fe = *lpfe;
	if (const auto hr = GetCanonicalFormatEtc(lpfe, &fe); FAILED(hr)) return hr;

	const auto cbSize = _CalcSize(fe.cfFormat);
	if (!cbSize) return DATA_E_FORMATETC;

	auto memory = cxx::GlobalData<BYTE>{ cbSize };

	lpsm->tymed = TYMED_HGLOBAL;
	lpsm->hGlobal = memory.release();
	lpsm->pUnkForRelease = nullptr;

	return GetDataHere(lpfe, lpsm);
}

/** IDataObject::GetDataHere
	@date 2008.03.26 ryoji 複数フォーマット対応
*/
STDMETHODIMP CDataObject::GetDataHere(
	LPFORMATETC lpfe,
	LPSTGMEDIUM lpsm
)
{
	// OLE_E_NOTRUNNING は返さない

	// 内部データは変更不可。

	if (!lpfe || !lpsm || !lpsm->hGlobal)
		return E_INVALIDARG;

	if (const auto hr = QueryGetData(lpfe); FAILED(hr)) return hr;

	auto fe = *lpfe;
	if (const auto hr = GetCanonicalFormatEtc(lpfe, &fe); FAILED(hr)) return hr;

	const auto cf = fe.cfFormat;

	const auto matches = [cf, this]<typename... Formats>(
		CLIPFORMAT first, Formats... rest)
	{
		const auto matchesOne = [cf, this](CLIPFORMAT format) {
			return cf == format && m_Formats.contains(format);
		};

		return matchesOne(first) || (matchesOne(rest) || ...);
	};

	const auto hGlobal = lpsm->hGlobal;
	
	if (const auto cbSize = ::GlobalSize(hGlobal);
		cbSize < _CalcSize( cf ))
	{
		return STG_E_MEDIUMFULL;
	}

	// 独自形式は無変換で取り込む
	if (matches(cfSakuraClip)) {
		auto memory = cxx::GlobalSakura{ hGlobal };
		memory.SetText(m_Text);
		memory.release();
	}
	// UNICODE形式はUTF-16LEに変換して出力する
	else if (matches(CF_UNICODETEXT)) {
		auto memory = cxx::GlobalWString{ hGlobal };
		auto convResult = CCodeFactory::ConvertToCode(ECodeType::CODE_UTF16LE, m_Text);
		if (RESULT_COMPLETE == convResult.result) {
			auto converted = std::move(convResult.destination);
			memory.SetText(std::wstring_view{ LPCWSTR(converted.c_str()), converted.length() / sizeof(WCHAR) });
		}
		memory.release();
		if (RESULT_COMPLETE != convResult.result) return E_UNEXPECTED;
	}
	// テキスト形式はシフトJISに変換して出力する
	else if (matches(CF_TEXT)) {
		auto memory = cxx::GlobalString{ hGlobal };
		auto convResult = CCodeFactory::ConvertToCode(ECodeType::CODE_SJIS, m_Text);
		if (RESULT_COMPLETE == convResult.result) {
			memory.SetText(convResult.destination);
		}
		memory.release();
		if (RESULT_COMPLETE != convResult.result) return E_UNEXPECTED;
	}
	else if (matches(CF_LOCALE)) {
		auto memory = cxx::GlobalData<LCID>{ hGlobal };
		memory.SetValue(MAKELCID(MAKELANGID(LANG_JAPANESE, SUBLANG_JAPANESE_JAPAN), SORT_DEFAULT));
		memory.release();
	}
	else if (matches(cfColumnSelect)) {
		auto memory = cxx::GlobalData<BYTE>{ hGlobal };
		memory.SetValue(0);
		memory.release();
	}
	else if (matches(cfLineSelect1, cfLineSelect2)) {
		auto memory = cxx::GlobalData<BYTE>{ hGlobal };
		memory.SetValue(0x1);
		memory.release();
	}

	return S_OK;
}

/** IDataObject::QueryGetData
	@date 2008.03.26 ryoji 複数フォーマット対応
*/
STDMETHODIMP CDataObject::QueryGetData(
	LPFORMATETC lpfe
)
{
	// OLE_E_NOTRUNNING は返さない

	// 内部データは変更不可。

	if (!lpfe)
		return E_INVALIDARG;

	if (lpfe->ptd)
		return DATA_E_FORMATETC;

	if (lpfe->dwAspect != DVASPECT_CONTENT)
		return DV_E_DVASPECT;

	if (lpfe->lindex != -1)
		return DV_E_LINDEX;

	if (!(lpfe->tymed & TYMED_HGLOBAL))
		return DV_E_TYMED;

	auto fe = *lpfe;
	if (const auto hr = GetCanonicalFormatEtc(lpfe, &fe); FAILED(hr)) return hr;

	if (const auto found = std::ranges::find(m_Formats, fe.cfFormat); found == m_Formats.end())
		return DATA_E_FORMATETC;

	return S_OK;
}

STDMETHODIMP CDataObject::GetCanonicalFormatEtc( LPFORMATETC, LPFORMATETC )
{
	return DATA_S_SAMEFORMATETC;
}

STDMETHODIMP CDataObject::SetData( LPFORMATETC, LPSTGMEDIUM, BOOL )
{
	return E_NOTIMPL;
}

/** IDataObject::EnumFormatEtc
	@date 2008.03.26 ryoji IEnumFORMATETCをサポート
*/
STDMETHODIMP CDataObject::EnumFormatEtc(
	DWORD dwDirection,
	IEnumFORMATETC** ppenumFormatetc
)
{
	if( dwDirection != DATADIR_GET )
		return S_FALSE;

	cxx::com_pointer<IEnumFORMATETC> pEnum;
	try {
		auto formats = std::vector<UINT>{ m_Formats.begin(), m_Formats.end() };
		pEnum = CEnumFORMATETC::make_instance(formats);

		*ppenumFormatetc = pEnum;

		pEnum->AddRef();
	}
	catch (const std::bad_alloc&) {
		return E_OUTOFMEMORY;
	}

	return S_OK;
}

STDMETHODIMP CDataObject::DAdvise( LPFORMATETC, DWORD, LPADVISESINK, LPDWORD )
{
	return OLE_E_ADVISENOTSUPPORTED;
}

STDMETHODIMP CDataObject::DUnadvise( DWORD )
{
	return OLE_E_ADVISENOTSUPPORTED;
}

STDMETHODIMP CDataObject::EnumDAdvise( LPENUMSTATDATA* )
{
	return OLE_E_ADVISENOTSUPPORTED;
}

SIZE_T CDataObject::_CalcSize(CLIPFORMAT cf) const noexcept
{
	if (cfSakuraClip == cf) {
		return cxx::GlobalSakura::CalcSize(m_Text);
	}

	switch (cf) {
	case CF_UNICODETEXT:
		if (auto convResult = CCodeFactory::ConvertToCode(ECodeType::CODE_UTF16LE, m_Text);
			RESULT_COMPLETE == convResult.result)
		{
			return (convResult.destination.length() + 1) * sizeof(WCHAR);
		}
		return 0;

	case CF_TEXT:
		if (auto convResult = CCodeFactory::ConvertToCode(ECodeType::CODE_SJIS, m_Text);
			RESULT_COMPLETE == convResult.result)
		{
			return convResult.destination.length() + 1;
		}
		return 0;

	case CF_LOCALE:
		return sizeof(LCID);

	default:
		return 1;
	}
}

/*!
 * @brief IEnumFORMATETC::Next
 *
 * @param[in] celt 取得する要素の数
 * @param[out] rgelt 取得した要素を格納する配列
 * @param[out, opt] pceltFetched 取得した要素数の格納先。（celtが1の場合のみ省略可。）
 * @refval S_OK      要求された数（celt）の要素をすべて正常に取得できた。
 * @refval S_FALSE   要求された数より少ない要素しか取得できなかった（列挙の末尾に達した）。
 * @refval E_POINTER rgelt が無効なポインタである（または celt > 1 なのに pceltFetched が NULL である）。
 *
 * @date 2008.03.26 ryoji 新規作成
 */
IFACEMETHODIMP CEnumFORMATETC::Next(
	ULONG celt,
	FORMATETC* rgelt,
	ULONG* pceltFetched
)
{
	if (0 < celt && !rgelt ||
		celt != 1 && !pceltFetched)
	{
		return E_POINTER;
	}

	if (0 == celt ||
		std::size(m_Data) <= m_nIndex)
	{
		return S_FALSE;
	}

	ULONG i = celt;
	while (m_nIndex < std::size(m_Data) &&
		0 < i)
	{
		(*rgelt).cfFormat = static_cast<CLIPFORMAT>(m_Data[m_nIndex]);
		(*rgelt).ptd = nullptr;
		(*rgelt).dwAspect = DVASPECT_CONTENT;
		(*rgelt).lindex = -1;
		(*rgelt).tymed = TYMED_HGLOBAL;
		rgelt++;
		m_nIndex++;
		i--;
	}
	if( pceltFetched != nullptr )
		*pceltFetched = celt - i;

	return (i == 0)? S_OK : S_FALSE;
}

/** IEnumFORMATETC::Skip
	@date 2008.03.26 ryoji 新規作成
*/
IFACEMETHODIMP CEnumFORMATETC::Skip(
	ULONG celt
)
{
	while (m_nIndex < std::size(m_Data) &&
		0 < celt)
	{
		++m_nIndex;
		--celt;
	}

	return (celt == 0)? S_OK : S_FALSE;
}

/** IEnumFORMATETC::Reset
	@date 2008.03.26 ryoji 新規作成
*/
IFACEMETHODIMP CEnumFORMATETC::Reset()
{
	m_nIndex = 0;
	return S_OK;
}

/** IEnumFORMATETC::Clone
	@date 2008.03.26 ryoji 新規作成
*/
IFACEMETHODIMP CEnumFORMATETC::Clone(
	IEnumFORMATETC** ppenum [[maybe_unused]]
)
{
	return E_NOTIMPL;
}
