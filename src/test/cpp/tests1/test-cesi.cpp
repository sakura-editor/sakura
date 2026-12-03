/*! @file */
/*
	Copyright (C) 2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"

#include <string_view>

#include "charset/CESI.h"
#include "types/CType.h"

namespace {

//! 文字コードを自動判別する
ECodeType Detect(std::string_view bytes)
{
	SEncodingConfig config;	// デフォルトの文字コードは UTF-8
	CESI cesi(config);
	return cesi.CheckKanjiCode(bytes.data(), bytes.size());
}

struct Sample {
	const char* name;
	std::string_view bytes;
};
//! BOM なしの UTF-8
constexpr Sample kUtf8Samples[] = {
	{ "角括弧で囲んだプレースホルダー (#2900 の 01)", "[\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x94\xE3\x83\xA5\xE3\x83\xBC\xE3\x82\xBF\xE5\x90\x8D].local\x0D\x0A" },	// [コンピュータ名].local
	{ "長音を含む (#2900 の 02)", "[\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x94\xE3\x83\xA5\xE3\x83\xBC\xE3\x82\xBF\xE3\x83\xBC\xE5\x90\x8D].local\x0D\x0A" },	// [コンピューター名].local
	{ "波括弧で囲んだプレースホルダー (#2900 の 03)", "{\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x94\xE3\x83\xA5\xE3\x83\xBC\xE3\x82\xBF\xE3\x83\xBC\xE5\x90\x8D}.local\x0D\x0A" },	// {コンピューター名}.local
	{ "#2900 の YAML", "RDP:\x0D\x0A  full address:s:[\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x94\xE3\x83\xA5\xE3\x83\xBC\xE3\x82\xBF\xE5\x90\x8D].local\x0D\x0AVNC:\x0D\x0A  host=[\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x94\xE3\x83\xA5\xE3\x83\xBC\xE3\x82\xBF\xE5\x90\x8D].local\x0D\x0A" },	// RDP: /   full address:s:[コンピュータ名].local / VNC: /   host=[コンピュータ名].local
	{ "山括弧(今も UTF-8 と判定される)", "<\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x94\xE3\x83\xA5\xE3\x83\xBC\xE3\x82\xBF\xE3\x83\xBC\xE5\x90\x8D>.local\x0D\x0A" },	// <コンピューター名>.local
	{ "ふつうの日本語", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x81\xAE\xE3\x83\x86\xE3\x82\xAD\xE3\x82\xB9\xE3\x83\x88\xE3\x81\xA7\xE3\x81\x99\xE3\x80\x82\x0D\x0A" },	// 日本語のテキストです。
};
//! SJIS
constexpr Sample kSjisSamples[] = {
	{ "ふつうの日本語", "\x93\xFA\x96{\x8C\xEA\x82\xCC\x83" "e\x83L\x83X\x83g\x82\xC5\x82\xB7\x81" "B\x0D\x0A" },	// 日本語のテキストです。
	{ "角括弧で囲んだプレースホルダー", "[\x83R\x83\x93\x83s\x83\x85\x81[\x83^\x96\xBC].local\x0D\x0A" },	// [コンピュータ名].local
	{ "2バイト目が 0x5C の文字", "\x95\x5C\x8E\xA6\x82\xB7\x82\xE9\x94\x5C\x97\xCD\x82\xC6\x83\x5C\x83t\x83g\x0D\x0A" },	// 表示する能力とソフト
	{ "半角カナ", "\xB1\xB2\xB3\xB4\xB5 \xC3\xBD\xC4\x0D\x0A" },	// ｱｲｳｴｵ ﾃｽﾄ
	{ "半角カナと漢字", "\xC3\xBD\xC4\x97p\x82\xCC\x90\xDD\x92\xE8\xCC\xA7\xB2\xD9\x0D\x0A" },	// ﾃｽﾄ用の設定ﾌｧｲﾙ
};
//! EUC-JP
constexpr Sample kEucSamples[] = {
	{ "ふつうの日本語", "\xC6\xFC\xCB\xDC\xB8\xEC\xA4\xCE\xA5\xC6\xA5\xAD\xA5\xB9\xA5\xC8\xA4\xC7\xA4\xB9\xA1\xA3\xA4\xD2\xA4\xE9\xA4\xAC\xA4\xCA\xA4\xC8\xA5\xAB\xA5\xBF\xA5\xAB\xA5\xCA\xA1\xA3\x0D\x0A" },	// 日本語のテキストです。ひらがなとカタカナ。
};

} // namespace

/*!
	BOM なしの UTF-8 は UTF-8 と判別する。
	UTF-8 の 3 バイト目と直後の ASCII (] や }) が SJIS の 1 文字として成り立つと、
	SJIS のポイントが 1 つ多くなり、SJIS と判別されていた。(#2900)
*/
TEST(CESI, DetectsUtf8WithoutBom)
{
	for (const auto& s : kUtf8Samples) {
		EXPECT_EQ(CODE_UTF8, Detect(s.bytes)) << s.name;
	}
}

/*!
	SJIS は今までどおり SJIS と判別する。
*/
TEST(CESI, DetectsSjis)
{
	for (const auto& s : kSjisSamples) {
		EXPECT_EQ(CODE_SJIS, Detect(s.bytes)) << s.name;
	}
}

/*!
	EUC-JP は今までどおり EUC-JP と判別する。
*/
TEST(CESI, DetectsEucJp)
{
	for (const auto& s : kEucSamples) {
		EXPECT_EQ(CODE_EUC, Detect(s.bytes)) << s.name;
	}
}
