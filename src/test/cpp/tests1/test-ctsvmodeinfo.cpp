/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "doc/layout/CTsvModeInfo.h"

#include "doc/logic/CDocLineMgr.h"

namespace {

void CalcTabLengthOf(CTsvModeInfo& info, CDocLineMgr& lines, int nTsvMode, std::wstring_view line)
{
	lines.AddNewLine()->SetDocLineString(line, false);
	info.m_nTsvMode = nTsvMode;
	info.CalcTabLength(&lines);
}

const CLayoutInt px(1);

} // namespace

TEST(CTsvModeInfo, GetActualTabLength_AlignsToTabStop)
{
	CDocLineMgr lines;
	CTsvModeInfo info;
	CalcTabLengthOf(info, lines, TSV_MODE_TSV, L"aaaaaaaaaaaaaaaaaaa\tb\r\n");

	EXPECT_EQ(CLayoutInt(21), info.GetActualTabLength(CLayoutInt(0), px, CLayoutXInt(100), CLayoutXInt(0)));
	EXPECT_EQ(CLayoutInt(2), info.GetActualTabLength(CLayoutInt(19), px, CLayoutXInt(100), CLayoutXInt(0)));
	EXPECT_EQ(CLayoutInt(3), info.GetActualTabLength(CLayoutInt(21), px, CLayoutXInt(100), CLayoutXInt(0)));
	EXPECT_EQ(CLayoutInt(2), info.GetActualTabLength(CLayoutInt(24), px, CLayoutXInt(100), CLayoutXInt(0)));
}

TEST(CTsvModeInfo, GetActualTabLength_KeepsWidthBeyondLineInsideLine)
{
	CDocLineMgr lines;
	CTsvModeInfo info;
	CalcTabLengthOf(info, lines, TSV_MODE_TSV, L"aaaaaaaaaaaaaaaaaaa\tb\r\n");

	EXPECT_EQ(CLayoutInt(2), info.GetActualTabLength(CLayoutInt(19), px, CLayoutXInt(20), CLayoutXInt(0)));
	EXPECT_EQ(CLayoutInt(16), info.GetActualTabLength(CLayoutInt(5), px, CLayoutXInt(20), CLayoutXInt(0)));
}

TEST(CTsvModeInfo, GetActualTabLength_UsesDefaultWidthBeyondLineAtLineHead)
{
	CDocLineMgr lines;
	CTsvModeInfo info;
	CalcTabLengthOf(info, lines, TSV_MODE_TSV, L"aaaaaaaaaaaaaaaaaaa\tb\r\n");

	EXPECT_EQ(CLayoutInt(2), info.GetActualTabLength(CLayoutInt(0), px, CLayoutXInt(20), CLayoutXInt(0)));
	EXPECT_EQ(CLayoutInt(2), info.GetActualTabLength(CLayoutInt(4), px, CLayoutXInt(20), CLayoutXInt(4)));
	EXPECT_EQ(CLayoutInt(21), info.GetActualTabLength(CLayoutInt(0), px, CLayoutXInt(21), CLayoutXInt(0)));
}

TEST(CTsvModeInfo, GetActualTabLength_CsvCommaUsesDefaultWidthBeyondLineAtLineHead)
{
	CDocLineMgr lines;
	CTsvModeInfo info;
	CalcTabLengthOf(info, lines, TSV_MODE_CSV, L"aaaaaaaaaaaaaaaaaaa,b\r\n");

	EXPECT_EQ(CLayoutInt(2), info.GetActualTabLength(CLayoutInt(19), px, CLayoutXInt(20), CLayoutXInt(0)));
	EXPECT_EQ(CLayoutInt(2), info.GetActualTabLength(CLayoutInt(0), px, CLayoutXInt(20), CLayoutXInt(0)));
}
