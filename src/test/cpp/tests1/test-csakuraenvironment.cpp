/*! @file */
/*
	Copyright (C) 2021-2026, Sakura Editor Organization

	SPDX-License-Identifier: Zlib
*/
#include "pch.h"
#include "env/CSakuraEnvironment.h"

#include "_main/CProcessFactory.h"

#include <tchar.h>
#include <Windows.h>
#include <Shlwapi.h>

#include "_main/CControlTray.h"
#include "config/maxdata.h"
#include "basis/primitive.h"
#include "debug/Debug2.h"
#include "basis/CMyString.h"
#include "mem/CNativeW.h"
#include "cxx/com_pointer.hpp"
#include "env/CProfile.h"
#include "io/CFile.h"
#include "io/CFileLoad.h"
#include "util/file/FileMapping.hpp"
#include "util/file/NamedFilePointer.hpp"
#include "util/file.h"
#include "util/module.h"
#include "util/os.h"
#include "util/sync/HandleHolder.hpp"
#include "util/sync/MutexHandle.hpp"
#include "util/sync/ProcessHolder.hpp"
#include "util/tchar_convert.h"
#include "recent/CMRUFolder.h"
#include "version.h"

#include "window/EditorTestSuite.hpp"
#include "util/os/MockBcrypt.hpp"
#include "util/os/MockKernel32.hpp"
#include "util/os/MockOle32.hpp"
#include "util/os/MockUser32.hpp"

#include <fstream>

#include "window/UiaTestSuite.hpp"	//COleInit

using namespace std::literals::string_literals;

std::filesystem::path GetTempFilePathWithExt(std::wstring_view prefix, std::wstring_view extension);

namespace cxx {

uint16_t GenerateRandom16();

HMODULE LoadLibraryExW(
	std::wstring_view fileName,
	_Reserved_ HANDLE hFile,
	_In_ DWORD dwFlags
);

}	// namespace cxx

namespace env {

using namespace cxx;

const std::wstring versionStr{ LTEXT(VERSION_STR) };

/*!
 * @brief 期待値を表す構造体
 *
 * resourceIdが0でないときはresourceIdに対応するリソース文字列を使う
 * resourceIdが0のときはsourceを使う
 */
struct SExpectedStr {
	WORD resourceId = 0;
	std::wstring source{};

	constexpr /* implicit */ SExpectedStr(int expected)
		: resourceId(static_cast<WORD>(expected))
	{
	}

	constexpr /* implicit */ SExpectedStr(const std::wstring& expected)
		: source(expected)
	{
	}

	/* implicit */ SExpectedStr(const std::filesystem::path& expected)
		: SExpectedStr(expected.native())
	{
	}

	/* implicit */ operator std::wstring() const &
	{
		if (!resourceId) {
			return source;
		}
		return std::wstring{ cxx::load_string(resourceId) };
	}
};

/*!
 * googletestにSExpectedStrを出力させる
 * 
 * パラメータテストのパラメータにSExpectedStrを渡した場合に文字列を併記して分かりやすくする。
 */
void PrintTo(SExpectedStr expected, std::ostream* os)
{
	*os << '\"' <<cxx::to_string(static_cast<std::wstring>(expected), CP_UTF8) << '\"';
}

template<typename Base>
struct TSakuraEnvironmentTest : public Base, public window::EditorTestSuite {
	static inline std::filesystem::path exePath{};
	static inline std::filesystem::path dummyDir{};
	static inline std::filesystem::path mru1Dir{};
	static inline std::filesystem::path testDataPath{};

	/*!
	 * テストスイートの開始前に1回だけ呼ばれる関数
	 */
	static void SetUpTestSuite()
	{
		exePath = GetExeFileName();
		dummyDir = exePath.parent_path() / L"dummy_dir";
		mru1Dir = exePath.parent_path() / L"mru1";
		testDataPath = exePath.replace_filename("test_data.txt");

		SetUpEditor();

		if (!exists(dummyDir)) {
			std::filesystem::create_directories(dummyDir);
		}

		if (!exists(mru1Dir)) {
			std::filesystem::create_directories(mru1Dir);
		}

		// ファイル出力ストリームをバイナリモードで開く
		std::ofstream fs(testDataPath, std::ios::binary);

		// UTF-8 BOMを出力
		const std::array bom = { '\xEF', '\xBB', '\xBF' };
		fs.write(bom.data(), bom.size());

		// 各行を書き込む
		fs << "test data.\r\n";

		fs.close();
	}

	/*!
	 * テストスイートの終了後に1回だけ呼ばれる関数
	 */
	static void TearDownTestSuite()
	{
		std::error_code ec;

		if (exists(testDataPath)) {
			std::filesystem::remove(testDataPath, ec);
		}

		if (exists(mru1Dir)) {
			std::filesystem::remove_all(mru1Dir, ec);
		}

		if (exists(dummyDir)) {
			std::filesystem::remove_all(dummyDir, ec);
		}

		TearDownEditor();
	}

	std::wstring ExpandParameter(std::wstring_view source, std::optional<size_t> optBufSize = std::nullopt) const
	{
		// 受け取り用バッファを用意する
		const auto bufSize = optBufSize.value_or(_MAX_PATH);
		std::wstring buffer(bufSize, L'\0');

		CSakuraEnvironment::ExpandParameter(std::data(source), std::data(buffer), int(std::size(buffer)));
		buffer.resize(::wcsnlen(std::data(buffer), std::size(buffer)));

		return buffer;
	}

	std::wstring ResolvePath(const std::filesystem::path& link) const
	{
		// 受け取り用バッファを用意する
		std::wstring buffer{ link.native() };
		buffer.resize(4096, L'\0');

		CSakuraEnvironment::ResolvePath(std::span{ buffer.data(), buffer.size() + 1 });
		buffer.resize(::wcsnlen(std::data(buffer), std::size(buffer)));

		return buffer;
	}
};

using CSakuraEnvironmentTest = TSakuraEnvironmentTest<::testing::Test>;

/*!
 * @brief プロファイル名の取得
 */
TEST_F(CSakuraEnvironmentTest, ExpandParameter_ProfileName)
{
	EXPECT_THAT(ExpandParameter(L"$<profile>"), StrEq(L""));

	// コマンドラインを書き替える
	pCommandLine->ParseCommandLine(LR"(-PROF="profile1")", false);

	EXPECT_THAT(ExpandParameter(L"$<profile>"), StrEq(L"profile1"));

	// コマンドラインを書き替える
	pCommandLine->ParseCommandLine(LR"(-PROF="")", false);

	// バッファを再確保する
	EXPECT_THAT(ExpandParameter(L"$<profile>"), StrEq(L""));
}

/*!
 * @brief 現在日時の取得
 */
TEST_F(CSakuraEnvironmentTest, ExpandParameter_Date)
{
	// 日付の書式 yyyy年MM月dd日
	EXPECT_THAT(cxx::to_string(ExpandParameter(L"$d")), MatchesRegex(R"(2\d+年\d+月\d+日)"));
}

/*!
 * @brief 現在日時の取得
 */
TEST_F(CSakuraEnvironmentTest, ExpandParameter_Time)
{
	// 時刻の書式 HH:mm:ss
	EXPECT_THAT(cxx::to_string(ExpandParameter(L"$t")), MatchesRegex(R"(\d+:\d+:\d+)"));
}

/*!
 * @brief ExpandParameterのテスト
 */
TEST_F(CSakuraEnvironmentTest, ExpandParameter_mixed)
{
	const auto& type = pcEditDoc->m_cDocType.GetDocumentAttribute();

	auto& sFileInfo = pcEditDoc->m_cDocFile.m_sFileInfo;

	pcEditDoc->m_cDocFile.SetFilePath(testDataPath.c_str());

	// ファイルを開く
	CFileLoad cfl(type.m_encoding);
	bool bBigFile = false;
	bool bBom = false;
	cfl.FileOpen(testDataPath.c_str(), bBigFile, CODE_UTF8, GetDllShareData().m_Common.m_sFile.GetAutoMIMEdecode(), &bBom);
	sFileInfo.SetBomExist(bBom);

	// ファイル時刻の取得
	if (FILETIME ft{}; cfl.GetFileTime(nullptr, nullptr, &ft)) {
		sFileInfo.SetFileTime(ft);
	}

	EXPECT_THAT(ExpandParameter(L"$F"), StrEq(testDataPath.c_str()));

	EXPECT_THAT(ExpandParameter(L"$f"), StrEq(testDataPath.filename().c_str()));

	EXPECT_THAT(ExpandParameter(L"$g"), StrEq(testDataPath.stem().c_str()));

	EXPECT_THAT(ExpandParameter(L"$/"), StrEq(std::regex_replace(testDataPath.native(), std::wregex(LR"(\\)"), L"/").c_str()));

	EXPECT_THAT(ExpandParameter(L"$N"), StrEq(testDataPath.c_str()));

	EXPECT_THAT(ExpandParameter(L"$E"), StrEq((testDataPath.parent_path() / "").c_str()));

	EXPECT_THAT(ExpandParameter(L"$e"), StrEq((testDataPath.parent_path() / "").c_str()));

	EXPECT_THAT(ExpandParameter(L"$b"), StrEq(testDataPath.extension().native().substr(1).c_str()));

	// 日付の書式 yyyy年MM月dd日
	EXPECT_THAT(cxx::to_string(ExpandParameter(L"$D")), MatchesRegex(R"(2\d+年\d+月\d+日)"));

	// 時刻の書式 HH:mm:ss
	EXPECT_THAT(cxx::to_string(ExpandParameter(L"$T")), MatchesRegex(R"(\d+:\d+:\d+)"));

	cfl.FileClose();

	pcEditDoc->m_cDocFile.SetFilePath(L"");
}

TEST_F(CSakuraEnvironmentTest, ExpandParameter001)
{
	// 呼ぶだけ
	ExpandParameter(L"${w?$h$:アウトプット$:${I?$f$n$:$N$n$}$}${U?(更新)$} - $A $V ${R?(ビューモード)$:(上書き禁止)$}${M?  【キーマクロの記録中】$} $<profile>");	// STR_ERR_CSHAREDATA17を更新して使うべき。
}

TEST_F(CSakuraEnvironmentTest, ExpandParameter002)
{
	// 呼ぶだけ
	ExpandParameter(L"${w?$h$:アウトプット$:$f$n$}${U?(更新)$} - $A $V ${R?(ビューモード)$:(上書き禁止)$}${M?  【キーマクロの記録中】$} $<profile>");	// STR_ERR_CSHAREDATA18を更新して使うべき。
}

TEST_F(CSakuraEnvironmentTest, ExpandParameter003)
{
	// 呼ぶだけ
	ExpandParameter(L"${w?【Grep】$h$:【アウトプット】$:$f$n$}${U?(更新)$}${R?(ビューモード)$:(上書き禁止)$}${M?【キーマクロの記録中】$}");	// STR_ERR_CSHAREDATA10を更新して使うべき。
}

/*!
 * @brief 初期ディレクトリの取得
 */
TEST_F(CSakuraEnvironmentTest, GetDlgInitialDir001)
{
	// カレントディレクトリーをバックアップする
	CCurrentDirectoryBackupPoint backupPoint;

	// カレントディレクトリーを変更する
	::SetCurrentDirectoryW(dummyDir.c_str());

	bool isControlProcess = true;

	EXPECT_THAT(CSakuraEnvironment::GetDlgInitialDir(isControlProcess), StrEq(dummyDir.c_str()));

	CMRUFolder cMRU;
	cMRU.Add(mru1Dir.c_str());

	EXPECT_THAT(CSakuraEnvironment::GetDlgInitialDir(isControlProcess), StrEq(mru1Dir.c_str()));

	cMRU.ClearAll();

	isControlProcess = false;

	EXPECT_THAT(CSakuraEnvironment::GetDlgInitialDir(isControlProcess), StrEq(dummyDir.c_str()));

	GetDllShareData().m_Common.m_sEdit.m_eOpenDialogDir = OPENDIALOGDIR_SEL;
	GetDllShareData().m_Common.m_sEdit.m_OpenDialogSelDir = exePath.parent_path();
	EXPECT_THAT(CSakuraEnvironment::GetDlgInitialDir(isControlProcess), StrEq(exePath.parent_path().c_str()));

	isControlProcess = true;

	std::filesystem::path path{ LR"(X:\Undefined\NotExists\unsaved.txt)" };
	pcEditDoc->m_cDocFile.SetFilePath(path.c_str());
	EXPECT_THAT(CSakuraEnvironment::GetDlgInitialDir(isControlProcess), StrEq(path.remove_filename().c_str()));

	pcEditDoc->m_cDocFile.SetFilePath(L"");

	// 不正な値を入れて例外発生をチェックする
	GetDllShareData().m_Common.m_sEdit.m_eOpenDialogDir = EOpenDialogDir(3);
	EXPECT_ANY_THROW(CSakuraEnvironment::GetDlgInitialDir(isControlProcess));

	// 設定を元に戻しておく
	GetDllShareData().m_Common.m_sEdit.m_eOpenDialogDir = OPENDIALOGDIR_CUR;
}

/*!
 * @brief ショートカットの解決とロングファイル名へ変換
 *
 * 実際にショートカットを生成して、パス解決できることを確認する
 */
TEST_F(CSakuraEnvironmentTest, ResolvePath001)
{
	// OLEを初期化する
	const auto pcOleInit = std::make_unique<cxx::OleInit>();

	// ショートカットのターゲットとなるファイルを作成する
	const auto target = GetTempFilePathWithExt(L"lnk", L"txt");
	std::wofstream fs(target);
	EXPECT_TRUE(fs.is_open());
	fs << "dummy";
	fs.close();

	// IShellLinkを作成する
	cxx::com_pointer<IShellLink> shellLink;
	EXPECT_HRESULT_SUCCEEDED(shellLink.CreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER));
	EXPECT_HRESULT_SUCCEEDED(shellLink->SetPath(target.c_str()));

	// ショートカットを作成する
	const auto link = GetTempFilePathWithExt(L"tar", L"lnk");
	cxx::com_pointer<IPersistFile> persistFile;
	EXPECT_HRESULT_SUCCEEDED(shellLink->QueryInterface(&persistFile));
	EXPECT_HRESULT_SUCCEEDED(persistFile->Save(link.c_str(), TRUE));

	// ロングファイル名を取得する
	std::wstring targetLongFileName(4096, L'\0');
	if (::GetLongFileName(target.c_str(), std::data(targetLongFileName))) {
		targetLongFileName.resize(::wcsnlen(std::data(targetLongFileName), std::size(targetLongFileName)));
	}

	// パス解決を試みる
	EXPECT_THAT(ResolvePath(link), StrEq(targetLongFileName));

	std::error_code ec;
	std::filesystem::remove(link, ec);
	std::filesystem::remove(target, ec);
}

/*!
 * @brief ExpandParamテストのパラメーター
 *
 * @param source 展開パターンを含む文字列
 * @param expected 展開後の文字列（期待値）
 */
using ExpandParamTestParam = std::tuple<std::wstring_view, SExpectedStr>;

//! GetEolテストのためのフィクスチャクラス
using ExpandParamTest = TSakuraEnvironmentTest<::testing::TestWithParam<ExpandParamTestParam>>;

/*!
 * @brief 環境パラメーターの展開
 */
TEST_P(ExpandParamTest, test)
{
	const auto  source     = std::get<0>(GetParam());
	const auto& expected   = std::get<1>(GetParam());
	EXPECT_THAT(ExpandParameter(std::data(source)), StrEq(expected));
}

/*!
 * @brief パラメータテストをインスタンス化する
 */
INSTANTIATE_TEST_SUITE_P(ExpandParamCases
	, ExpandParamTest
	, ::testing::Values(
		ExpandParamTestParam{ L"$$",           L"$"s                  },
		ExpandParamTestParam{ L"$A",           STR_GSTR_APPNAME       },
		ExpandParamTestParam{ L"$F",           STR_NO_TITLE1          },
		ExpandParamTestParam{ L"$f",           STR_NO_TITLE1          },
		ExpandParamTestParam{ L"$g",           STR_NO_TITLE1          },
		ExpandParamTestParam{ L"$/",           STR_NO_TITLE1          },
		ExpandParamTestParam{ L"$N",           STR_NO_TITLE1          },
		ExpandParamTestParam{ L"$E",           STR_NO_TITLE1          },
		ExpandParamTestParam{ L"$e",           STR_NO_TITLE1          },
		ExpandParamTestParam{ L"$B",           L""s                   },

		//TODO: GitHub Actionsでも動くよう対応する
		//ExpandParamTestParam{ L"$Q",           strprintf(L"%s %d", LS(STR_PRINT_SET_NAME), 1) },

		ExpandParamTestParam{ L"$C",           L""s                   },
		ExpandParamTestParam{ L"$x",           L"1"s                  },
		ExpandParamTestParam{ L"$y",           L"1"s                  },
		ExpandParamTestParam{ L"$P",           STR_PREVIEW_ONLY       },
		ExpandParamTestParam{ L"$p",           STR_PREVIEW_ONLY       },
		ExpandParamTestParam{ L"$D",           STR_NOT_SAVED          },
		ExpandParamTestParam{ L"$T",           STR_NOT_SAVED          },
		ExpandParamTestParam{ L"$V",           versionStr             },
		ExpandParamTestParam{ L"$S",           GetExeFileName()       },
		ExpandParamTestParam{ L"$I",           GetIniFileName()       },
		ExpandParamTestParam{ L"$<profile>",   L""s                   }
	)
);

//! パスを保存する履歴項目をテストするためのダミークラス
struct CRecentPathTest final : public CRecentImp<CPathString, LPCWSTR> {
	explicit CRecentPathTest(size_t cchMaxLength)
	{
		m_nTextMaxLength = cchMaxLength;
	}

	using CRecentImp::TextToDataType;

	int CompareItem(const CPathString*, LPCWSTR) const override { return 0; }
	const WCHAR* GetItemText(int) const override { return L""; }
	bool DataToReceiveType(LPCWSTR*, const CPathString*) const override { return false; }
};

//! 編集情報を保存する履歴項目をテストするためのダミークラス
struct CRecentEditInfoTest final : public CRecentImp<EditInfo> {
	using CRecentImp::TextToDataType;

	int CompareItem(const EditInfo*, const EditInfo*) const override { return 0; }
	const WCHAR* GetItemText(int) const override { return L""; }
	bool DataToReceiveType(const EditInfo**, const EditInfo*) const override { return false; }
};

TEST(CRecentImp, TextToDataType001)
{
	// ダミー型を使ってテストする
	CRecentPathTest recent{ 4 };
	CPathString data{ L"before" };

	EXPECT_FALSE(recent.TextToDataType(&data, L"abcd"));
	EXPECT_THAT(data.c_str(), StrEq(L"before"));

	EXPECT_TRUE(recent.TextToDataType(&data, L"abc"));
	EXPECT_THAT(data.c_str(), StrEq(L"abc"));
}

TEST(CRecentImp, TextToDataType002)
{
	// ダミー型を使ってテストする
	CRecentEditInfoTest recent;

	// 固定値 false を返す
	EXPECT_FALSE(recent.TextToDataType(nullptr, L"text"));
}

TEST(CAppExitException, test101)
{
	EXPECT_THAT(([] {
			throw CAppExitException();
		}),
		ThrowsMessage<CAppExitException>(Eq("CAppExitException"))
	);
}

/*!
 * Kernel32のAPI呼出テスト
 */
struct Kernel32 : public ::testing::Test {
	using Target = ::Kernel32;

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		Target::setInstance<MockKernel32>();

		pKernel32 = (MockKernel32*)Target::getInstance();
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override {
		Target::resetInstance();
	}

	MockKernel32* pKernel32 = nullptr;
};

TEST_F(Kernel32, FileHandleCreateFileW001)
{
	EXPECT_CALL(*pKernel32, CreateFileW(_, _, _, nullptr, CREATE_NEW, _, nullptr))
		.WillOnce(Return(HANDLE(403)));

	auto hFile = FileHandle::CreateFileW(
		L"test.txt",
		GENERIC_READ,
		0,
		nullptr,
		CREATE_NEW,
		FILE_ATTRIBUTE_NORMAL,
		nullptr
	);

	EXPECT_TRUE(hFile);
	EXPECT_THAT(hFile, Eq(HANDLE(403)));

	hFile.release();
}

TEST_F(Kernel32, CControlTrayOpenNewEditor101)
{
	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LoadResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, SizeofResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LockResource(_))
		.WillRepeatedly(testing::DoDefault());

	// プロセス起動は失敗させる
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	SLoadInfo sLoadInfo;
	sLoadInfo.cFilePath = L"text.txt";
	sLoadInfo.eCharCode = CODE_UTF8;
	sLoadInfo.bViewMode = true;

	auto additionalOpts = std::wstring(1024, L'a');

	EXPECT_FALSE(CControlTray::OpenNewEditor(nullptr, HWND(nullptr), sLoadInfo, additionalOpts.c_str()));
}

/*!
 * 入りきらない長さの追加オプションは、引数に分けずにレスポンスファイルで渡す(#2889)
 *
 * 引用符で囲んだ長い引数を分けようとすると、SplitLegacyCommandLine() の正規表現の再帰でスタックが足りなくなる。
 */
TEST_F(Kernel32, CControlTrayOpenNewEditor103)
{
	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LoadResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, SizeofResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LockResource(_))
		.WillRepeatedly(testing::DoDefault());

	// プロセス起動は失敗させ、渡されたコマンドラインを取っておく
	std::wstring commandLine;
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce([&commandLine](LPCWSTR, LPWSTR lpCommandLine, auto...) {
			commandLine = lpCommandLine;
			return FALSE;
		});

	SLoadInfo sLoadInfo;

	// Grep の除外を足した -GFILE のような、引用符で囲んだ長い引数
	const auto additionalOpts = std::format(LR"(-GREPMODE -GKEY="a" -GFILE="{}")", std::wstring(20000, L'a'));

	EXPECT_FALSE(CControlTray::OpenNewEditor(nullptr, HWND(nullptr), sLoadInfo, additionalOpts.c_str()));
	EXPECT_THAT(commandLine, ::testing::HasSubstr(L"-@="));
	EXPECT_THAT(commandLine, ::testing::Not(::testing::HasSubstr(L"-GFILE=")));
}

TEST_F(Kernel32, CControlTrayOpenNewEditor102)
{
	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LoadResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, SizeofResource(_, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, LockResource(_))
		.WillRepeatedly(testing::DoDefault());

	// プロセス起動は失敗させる
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	EditInfo fi{};
	EXPECT_FALSE(CControlTray::OpenNewEditor2(nullptr, HWND(nullptr), &fi, false));
}

TEST_F(Kernel32, FileHandleCreateFileW101)
{
	EXPECT_CALL(*pKernel32, CreateFileW(_, _, _, nullptr, OPEN_EXISTING, _, nullptr))
		.Times(0);	// 呼ばれない

	EXPECT_THAT(([] {
			// ファイル名が空だと例外。
			FileHandle::CreateFileW(
				L"",
				GENERIC_READ,
				0,
				nullptr,
				OPEN_EXISTING,
				FILE_ATTRIBUTE_NORMAL,
				nullptr
			);
		}),
		ThrowsMessage<std::invalid_argument>(Eq("fileName is required."))
	);
}

TEST_F(Kernel32, FileHandleCreateFileW102)
{
	EXPECT_CALL(*pKernel32, CreateFileW(_, _, _, nullptr, OPEN_EXISTING, _, nullptr))
		.Times(0);	// 呼ばれない

	EXPECT_THAT(([] {
			// ファイル名が長過ぎると例外。
			FileHandle::CreateFileW(
				std::wstring(_MAX_PATH, L'a'),
				GENERIC_READ,
				0,
				nullptr,
				OPEN_EXISTING,
				FILE_ATTRIBUTE_NORMAL,
				nullptr
			);
		}),
		ThrowsMessage<std::system_error>(StartsWith("fileName is too long."))
	);
}

TEST_F(Kernel32, FileHandleCreateFileW103)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_READ;
	const DWORD dwShareMode = 0;
	const DWORD dwFlagsAndAttributes = 0;
	EXPECT_CALL(*pKernel32, CreateFileW(fileName, dwDesiredAccess, dwShareMode, nullptr, OPEN_EXISTING, dwFlagsAndAttributes, nullptr))
		.WillOnce(Return(INVALID_HANDLE_VALUE));

	EXPECT_THROW(
		// CreateFileWがINVALID_HANDLE_VALUEを返したら例外。
		FileHandle::CreateFileW(
			fileName,
			dwDesiredAccess,
			dwShareMode,
			nullptr,
			OPEN_EXISTING,
			dwFlagsAndAttributes,
			nullptr
		),
		std::system_error
	);
}

TEST_F(Kernel32, FileHandleCreateFileW104)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE | GENERIC_READ | DELETE;
	const DWORD dwShareMode = FILE_SHARE_WRITE | FILE_SHARE_READ | FILE_SHARE_DELETE;
	const DWORD dwFlagsAndAttributes = FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE;
	EXPECT_CALL(*pKernel32, CreateFileW(fileName, dwDesiredAccess, dwShareMode, nullptr, CREATE_NEW, dwFlagsAndAttributes, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_SUCCESS, std::system_category())));

	EXPECT_THROW(
		// 存在するフォルダパスを指定して新規作成すると例外。
		FileHandle::CreateFileW(
			fileName,
			dwDesiredAccess,
			dwShareMode,
			nullptr,
			CREATE_NEW,
			dwFlagsAndAttributes,
			nullptr
		),
		std::system_error
	);
}

TEST_F(Kernel32, FileHandleGetFileTime101)
{
	FileHandle hFile{ HANDLE(1) };

	FILETIME creationTime{};
	FILETIME lastAccessTime{};
	FILETIME lastWriteTime{};

	EXPECT_CALL(*pKernel32, GetFileTime(hFile.get(), &creationTime, &lastAccessTime, &lastWriteTime))
		.WillOnce(Return(FALSE))
		.WillOnce(Return(TRUE));

	EXPECT_THROW(
		hFile.GetFileTime(&creationTime, &lastAccessTime, &lastWriteTime),
		std::system_error
	);

	hFile.GetFileTime(&creationTime, &lastAccessTime, &lastWriteTime);

	hFile.release();
}

TEST_F(Kernel32, FileHandleSetFileTime101)
{
	FileHandle hFile{ HANDLE(1) };

	FILETIME creationTime{};
	FILETIME lastAccessTime{};
	FILETIME lastWriteTime{};

	EXPECT_CALL(*pKernel32, SetFileTime(hFile.get(), &creationTime, &lastAccessTime, &lastWriteTime))
		.WillOnce(Return(FALSE))
		.WillOnce(Return(TRUE));

	EXPECT_THROW(
		hFile.SetFileTime(&creationTime, &lastAccessTime, &lastWriteTime),
		std::system_error
	);

	hFile.SetFileTime(&creationTime, &lastAccessTime, &lastWriteTime);

	hFile.release();
}

TEST_F(Kernel32, FileMappingCreateFileMappingW101)
{
	EXPECT_CALL(*pKernel32, CreateFileMappingW(_, _, _, _, _, _))
		.WillOnce(Return(HANDLE(nullptr)));

	EXPECT_THROW(
		FileMapping::CreateFileMappingW(
			INVALID_HANDLE_VALUE,
			nullptr,
			PAGE_READWRITE | SEC_COMMIT,
			ULARGE_INTEGER{ sizeof(DLLSHAREDATA) },
			L"mapping name"
		),
		std::system_error
	);

	Target::resetInstance();

	auto hFileMapping = FileMapping::CreateFileMappingW(
		INVALID_HANDLE_VALUE,
		nullptr,
		PAGE_READWRITE | SEC_COMMIT,
		ULARGE_INTEGER{ sizeof( DLLSHAREDATA ) },
		L"mapping name - 0123456789ABCDEF" // かぶらないよう長い名前にする
	);
	EXPECT_TRUE(hFileMapping);
}

TEST_F(Kernel32, FileMappingMapViewOfFile101)
{
	EXPECT_CALL(*pKernel32, MapViewOfFile(_, _, _, _, _))
		.WillOnce(Return(HANDLE(nullptr)))
		.WillOnce(Return(HANDLE(1)));

	FileMapping hFileMapping{};

	EXPECT_THROW(
		hFileMapping.MapViewOfFile<DLLSHAREDATA*>(
			FILE_MAP_ALL_ACCESS
		),
		std::system_error
	);

	auto view = hFileMapping.MapViewOfFile<DLLSHAREDATA*>(
		FILE_MAP_ALL_ACCESS
	);

	view.release();

	Target::resetInstance();

	EXPECT_THROW(
		hFileMapping.MapViewOfFile<DLLSHAREDATA*>(
			FILE_MAP_ALL_ACCESS
		),
		std::system_error
	);
}

TEST_F(Kernel32, FileMappingOpenFileMappingW101)
{
	EXPECT_CALL(*pKernel32, OpenFileMappingW(_, _, _))
		.WillOnce(Return(HANDLE(nullptr)))
		.WillOnce(Return(HANDLE(1)));

	EXPECT_THROW(
		FileMapping::OpenFileMappingW(
			GENERIC_READ | GENERIC_WRITE,
			FALSE,
			L"mapping name"
		),
		std::system_error
	);

	auto hFileMapping = FileMapping::OpenFileMappingW(
		GENERIC_READ | GENERIC_WRITE,
		FALSE,
		L"mapping name"
	);

	hFileMapping.release();

	Target::resetInstance();

	EXPECT_THROW(
		FileMapping::OpenFileMappingW(
			GENERIC_READ | GENERIC_WRITE,
			FALSE,
			L"mapping name"
		),
		std::system_error
	);
}

TEST_F(Kernel32, FilePointerCreateFilePath101)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE;
	const DWORD dwShareMode = FILE_SHARE_WRITE;
	const DWORD dwFlagsAndAttributes = 0;
	EXPECT_CALL(*pKernel32, CreateFileW(fileName, dwDesiredAccess, dwShareMode, nullptr, CREATE_NEW, dwFlagsAndAttributes, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_SUCCESS, std::system_category())));

	auto fp = FilePointer::CreateFilePath(fileName);
	EXPECT_FALSE(fp);
}

TEST_F(Kernel32, FilePointerCreateTempFile101)
{
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	EXPECT_CALL(*pKernel32, GetProcAddress(_, _))
		.WillRepeatedly(testing::DoDefault());

	constexpr auto& fileName = L"tests1.ini";
	EXPECT_CALL(*pKernel32, CreateFileW(_, _, _, _, CREATE_NEW, _, _))
		.WillOnce(testing::Throw(std::system_error(ERROR_SUCCESS, std::system_category())));

	auto fp = FilePointer::CreateTempFile();
	EXPECT_FALSE(fp);
}

TEST_F(Kernel32, FilePointerCreateTempFile102)
{
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	EXPECT_CALL(*pKernel32, GetProcAddress(_, _))
		.WillRepeatedly(testing::DoDefault());

	constexpr auto& fileName = L"tests1.ini";
	EXPECT_CALL(*pKernel32, CreateFileW(_, _, _, _, CREATE_NEW, _, _))
		.WillOnce(testing::Throw(std::system_error(ERROR_FILE_EXISTS, std::system_category())))
		.WillOnce(testing::Throw(std::system_error(ERROR_FILE_EXISTS, std::system_category())))
		.WillOnce(testing::Throw(std::system_error(ERROR_FILE_EXISTS, std::system_category())));

	auto fp = FilePointer::CreateTempFile();
	EXPECT_FALSE(fp);
}

TEST_F(Kernel32, FilePointerOpenFilePath101)
{
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	EXPECT_CALL(*pKernel32, CreateFileW(_, _, _, _, OPEN_EXISTING, _, _))
		.WillOnce(testing::Throw(std::system_error(ERROR_SUCCESS, std::system_category())));

	const auto testDataPath = GetIniFileName().replace_filename(L"tests1.ini");

	std::ofstream fos{ testDataPath };
	fos << "This is test data." << std::endl;
	fos.close();

	// ファイルの属性を取得
	DWORD dwAttributeOld = ::GetFileAttributesW(testDataPath.c_str());

	// ファイルに隠し属性を付与する
	::SetFileAttributesW(testDataPath.c_str(), dwAttributeOld | FILE_ATTRIBUTE_HIDDEN);

	const auto fileName = testDataPath.c_str();

	auto fp = FilePointer::OpenFilePath(fileName, L"wb");
	EXPECT_FALSE(fp);

	std::error_code ec;
	std::filesystem::remove(testDataPath, ec);
}

TEST_F(Kernel32, HandleHolder101)
{
	cxx::HandleHolder target{};

	// エラーステータスを返して失敗させる
	EXPECT_CALL(*pKernel32, WaitForSingleObject(_, 0)) //try_lockは0秒待機
		.WillOnce(Return(WAIT_TIMEOUT));

	EXPECT_FALSE(target.try_lock());
}

TEST_F(Kernel32, HandleHolder102)
{
	cxx::HandleHolder target{};

	// エラーステータスを返して失敗させる
	EXPECT_CALL(*pKernel32, WaitForSingleObject(_, 1000)) //1秒＝1000㍉秒
		.WillOnce(Return(WAIT_TIMEOUT));

	EXPECT_FALSE(target.try_lock_for(std::chrono::seconds(1)));
}

TEST_F(Kernel32, HandleHolder103)
{
	cxx::HandleHolder target{};
	EXPECT_TRUE(target.unlock());	//未実装なので常に成功
}

TEST_F(Kernel32, LoadLibraryExW101)
{
	EXPECT_CALL(*pKernel32, LoadLibraryExW(_, _, _))
		.Times(0);	// 呼ばれない

	EXPECT_THAT(([] {
			// ファイル名が空だと例外。
			cxx::LoadLibraryExW(
				L"",
				nullptr,
				0
			);
		}),
		ThrowsMessage<std::invalid_argument>(Eq("fileName is required."))
	);
}

TEST_F(Kernel32, LoadLibraryExW102)
{
	EXPECT_CALL(*pKernel32, LoadLibraryExW(_, _, _))
		.WillOnce(Return(nullptr));

	EXPECT_THAT(([] {
			// ファイル名が長過ぎると例外。
			cxx::LoadLibraryExW(
				L"KERNEL32.DLL",
				nullptr,
				0
			);
		}),
		ThrowsMessage<std::system_error>(StartsWith("LoadLibraryExW() failed"))
	);
}

TEST_F(Kernel32, LoadStringResource101)
{
	// APIがnullptrを返したら例外。
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillOnce(Return(nullptr));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::load_string(STR_SELLANG_LANGID);
		}),
		ThrowsMessage<std::system_error>(StartsWith("FindResourceW() failed"))
	);
}

TEST_F(Kernel32, LoadStringResource102)
{
	const auto hRscInfo = HRSRC(1);
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillOnce(Return(hRscInfo));
	EXPECT_CALL(*pKernel32, LoadResource(_, hRscInfo))
		.WillOnce(Return(nullptr));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::load_string(STR_SELLANG_LANGID);
		}),
		ThrowsMessage<std::system_error>(StartsWith("LoadResource() failed"))
	);
}

TEST_F(Kernel32, LoadStringResource103)
{
	const auto hRscInfo = HRSRC(1);
	const auto hRscData = HGLOBAL(1);
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillOnce(Return(hRscInfo));
	EXPECT_CALL(*pKernel32, LoadResource(_, hRscInfo))
		.WillOnce(Return(hRscData));
	EXPECT_CALL(*pKernel32, SizeofResource(_, hRscInfo))
		.WillOnce(Return(0));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::load_string(STR_SELLANG_LANGID);
		}),
		ThrowsMessage<std::system_error>(StartsWith("SizeofResource() failed"))
	);
}

TEST_F(Kernel32, LoadStringResource104)
{
	const auto hRscInfo = HRSRC(1);
	const auto hRscData = HGLOBAL(1);
	EXPECT_CALL(*pKernel32, FindResourceG(_, _, _))
		.WillOnce(Return(hRscInfo));
	EXPECT_CALL(*pKernel32, LoadResource(_, hRscInfo))
		.WillOnce(Return(hRscData));
	EXPECT_CALL(*pKernel32, SizeofResource(_, hRscInfo))
		.WillOnce(Return(10));
	EXPECT_CALL(*pKernel32, LockResource(hRscData))
		.WillOnce(Return(nullptr));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::load_string(STR_SELLANG_LANGID);
		}),
		ThrowsMessage<std::system_error>(StartsWith("LockResource() failed"))
	);
}

/*!
 * @brief MutexHandleの失敗テスト
 */
TEST_F(Kernel32, MutexHandleCreateMutexW101)
{
	// モックは使わない
	Target::resetInstance();

	// ミューテックス作成
	auto m1 = MutexHandle::CreateMutexW(nullptr, TRUE, L"test_mutex");
	EXPECT_TRUE(m1);

	// 同名を指定して失敗させる（戻り値は正常が返り、GetLastErrorにエラーコードが設定される）
	auto m2 = MutexHandle::CreateMutexW(nullptr, TRUE, L"test_mutex");
	EXPECT_TRUE(m2);

	// 想定されたエラーコードが設定されていること
	EXPECT_THAT(::GetLastError(), ERROR_ALREADY_EXISTS);
}

TEST_F(Kernel32, ProcessHolderCreateProcessW101)
{
	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	// デフォルト処理を呼んで成功させる
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillRepeatedly(testing::DoDefault());

	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, CreateProcessW(_, _, _, _, _, _, _, _, _, _))
		.WillOnce(Return(FALSE));

	const auto exePath = GetExeFileName();
	std::wstring emptyStr{};
	const auto currentDir = cxx::GetCurrentDirectoryW();
	STARTUPINFO si{};

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([&] {
			ProcessHolder::CreateProcessW(
				exePath,
				emptyStr,
				CREATE_DEFAULT_ERROR_MODE,
				currentDir.c_str(),
				si
			);
		}),
		ThrowsMessage<std::system_error>(StartsWith("CreateProcessW() failed"))
	);
}

TEST_F(Kernel32, GetCurrentDirectoryW101)
{
	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillOnce(Return(0));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::GetCurrentDirectoryW();
		}),
		ThrowsMessage<std::system_error>(StartsWith("GetCurrentDirectoryW() failed"))
	);
}

TEST_F(Kernel32, GetCurrentDirectoryW102)
{
	// バッファを溢れさせる
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillOnce(Invoke([](DWORD nBufferLength, LPWSTR lpBuffer) -> DWORD {
			return nBufferLength + 1;
		}));

	// メッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::GetCurrentDirectoryW();
		}),
		ThrowsMessage<std::system_error>(StartsWith("current path is too long."))
	);
}

TEST_F(Kernel32, GetLastWriteTime101)
{
	EXPECT_CALL(*pKernel32, CreateFileW(_, _, _, nullptr, OPEN_EXISTING, _, nullptr))
		.WillOnce(Return(INVALID_HANDLE_VALUE));

	FILETIME ft{};
	CFileTime ftLastWrite{ ft };
	EXPECT_FALSE(GetLastWriteTimestamp(L"tests1.ini", &ftLastWrite));

	// 呼ぶだけ
	ftLastWrite.GetFILETIME();

	// 呼ぶだけ
	EXPECT_FALSE(ftLastWrite);
}

TEST_F(Kernel32, GetModuleFileNameW101)
{
	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(nullptr, _, _))
		.WillOnce(Return(0));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::GetModuleFileNameW(nullptr);
		}),
		ThrowsMessage<std::system_error>(StartsWith("GetModuleFileNameW() failed"))
	);
}

TEST_F(Kernel32, GetModuleFileNameW102)
{
	// バッファを溢れさせる
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(nullptr, _, _))
		.WillOnce(Invoke([](HMODULE hModule, LPWSTR lpFilename, DWORD nSize) -> DWORD {
			return nSize;
		}));

	// メッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::GetModuleFileNameW(nullptr);
		}),
		ThrowsMessage<std::system_error>(StartsWith("module file path is too long."))
	);
}

TEST_F(Kernel32, GetModuleFileNameW103)
{
	const auto hModule = std::bit_cast<HMODULE>(uintptr_t{ 1 });
	constexpr std::wstring_view expected = L"C:\\sakura\\sakura.exe";

	EXPECT_CALL(*pKernel32, GetModuleFileNameW(hModule, _, _))
		.WillOnce(Invoke([expected](HMODULE hModule, LPWSTR lpFilename, DWORD nSize) -> DWORD {
			std::ranges::copy(expected, lpFilename);
			lpFilename[expected.size()] = L'\0';
			return DWORD(expected.size());
		}));

	EXPECT_THAT(cxx::GetModuleFileNameW(hModule), StrEq(expected.data()));
}

TEST_F(Kernel32, GetExeFileName001)
{
	// SFilePathに収まる最大長のパスを返す
	const std::wstring expected(SFilePath::size() - 1, L'a');
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(nullptr, _, _))
		.WillOnce(Invoke([expected](HMODULE hModule, LPWSTR lpFilename, DWORD nSize) -> DWORD {
			std::ranges::copy(expected, lpFilename);
			lpFilename[expected.size()] = L'\0';
			return DWORD(expected.size());
		}));

	EXPECT_THAT(GetExeFileName().native(), StrEq(expected.c_str()));
}

TEST_F(Kernel32, GetExeFileName101)
{
	// 終端NULを含めるとSFilePathに収まらない長さのパスを返す
	const std::wstring path(SFilePath::size(), L'a');
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(nullptr, _, _))
		.WillOnce(Invoke([path](HMODULE hModule, LPWSTR lpFilename, DWORD nSize) -> DWORD {
			std::ranges::copy(path, lpFilename);
			lpFilename[path.size()] = L'\0';
			return DWORD(path.size());
		}));

	EXPECT_THAT(([] {
			GetExeFileName();
		}),
		ThrowsMessage<std::system_error>(StartsWith("exe path is too long."))
	);
}

TEST_F(Kernel32, GetSystemDirectoryW101)
{
	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, GetSystemDirectoryW(_, _))
		.WillOnce(Return(0));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::GetSystemDirectoryW();
		}),
		ThrowsMessage<std::system_error>(StartsWith("GetSystemDirectoryW() failed"))
	);
}

TEST_F(Kernel32, GetSystemDirectoryW102)
{
	// バッファを溢れさせる
	EXPECT_CALL(*pKernel32, GetSystemDirectoryW(_, _))
		.WillOnce(Invoke([](LPWSTR lpBuffer, UINT uSize) -> UINT {
			return uSize + 1;
		}));

	// メッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::GetSystemDirectoryW();
		}),
		ThrowsMessage<std::system_error>(StartsWith("system directory path is too long."))
	);
}

TEST_F(Kernel32, ReplaceFileW101)
{
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(_, _, _))
		.WillRepeatedly(testing::DoDefault());

	const auto path1 = GetIniFileName().replace_filename(L"tests1.ini");
	const auto path2 = GetIniFileName().replace_filename(L"tests1.tmp");

	std::error_code ec;
	std::filesystem::remove(path1, ec);
	std::filesystem::remove(path2, ec);

	{
		std::ofstream fos{ path1 };
		fos << "This is test data." << std::endl;
		fos.close();
	}

	{
		std::ofstream fos{ path2 };
		fos << "This is temp data." << std::endl;
		fos.close();
	}

	const auto notImplemented = nullptr;
	const auto reserved = nullptr;

	// APIがFALSEを返したら例外。
	EXPECT_CALL(*pKernel32, ReplaceFileW(_, _, _, _, notImplemented, reserved))
		.WillOnce(Return(FALSE))
		.WillOnce(Return(TRUE));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([path1, path2] {
			cxx::ReplaceFileW(path1, path2, L"test.txt.bak");
		}),
		ThrowsMessage<std::system_error>(StartsWith("ReplaceFileW() failed"))
	);

	// 正常を返す呼出もしておく
	cxx::ReplaceFileW(path1, path2, L"test.txt.bak");

	// モックをOFFにする
	Target::resetInstance();

	try {
		cxx::ReplaceFileW(path1, path2, L"test.txt.bak");
	} catch (const std::system_error&) {
		// 例外が発生しても無視する
	}

	std::filesystem::remove(path1, ec);
	std::filesystem::remove(path2, ec);
}

TEST_F(Kernel32, ReplaceFileW_c101)
{
	Target::resetInstance();

	// カスタム関数は、第1引数にフルパスを要求する
	EXPECT_THAT(([] {
			cxx::ReplaceFileW(L"to", L"from");
		}),
		ThrowsMessage<std::invalid_argument>(Eq("replacedFileName must be absolute path."))
	);
}

TEST_F(Kernel32, ReplaceFileW_c102)
{
	Target::resetInstance();

	const auto path1 = GetIniFileName().replace_filename(L"tests1.ini");
	const auto path2 = GetIniFileName().replace_filename(L"tests1.tmp");

	std::error_code ec;
	std::filesystem::remove(path1, ec);
	std::filesystem::remove(path2, ec);

	// カスタム関数は、第1引数のパスが存在していることを要求する
	EXPECT_THAT(([path1, path2] {
			cxx::ReplaceFileW(path1, path2);
		}),
		ThrowsMessage<std::invalid_argument>(Eq("replacedFileName must exist."))
	);
}

TEST_F(Kernel32, ReplaceFileW_c103)
{
	Target::resetInstance();

	const auto path1 = GetIniFileName().replace_filename(L"tests1.ini");
	const auto path2 = GetIniFileName().replace_filename(L"tests1.tmp");

	std::error_code ec;
	std::filesystem::remove(path1, ec);
	std::filesystem::remove(path2, ec);

	{
		std::ofstream fos{ path1 };
		fos << "This is test data." << std::endl;
		fos.close();
	}

	// カスタム関数は、第2引数のパスが存在していることを要求する
	EXPECT_THAT(([path1, path2] {
			cxx::ReplaceFileW(path1, path2);
		}),
		ThrowsMessage<std::invalid_argument>(Eq("replacementFileName must exist."))
	);

	std::filesystem::remove(path1, ec);
}

TEST_F(Kernel32, ReplaceFileW_c104)
{
	Target::resetInstance();

	const auto path1 = GetIniFileName().replace_filename(L"tests1.ini");
	const auto path2 = GetIniFileName().replace_filename(L"tests1.tmp");

	std::error_code ec;
	std::filesystem::remove(path1, ec);
	std::filesystem::remove(path2, ec);

	{
		std::ofstream fos{ path1 };
		fos << "This is test data." << std::endl;
		fos.close();
	}

	{
		std::ofstream fos{ path2 };
		fos << "This is temp data." << std::endl;
		fos.close();
	}

	// カスタム関数は、第3引数にファイル名を要求する
	EXPECT_THAT(([path1, path2] {
			cxx::ReplaceFileW(path2, path1, LR"(C:\work\test.txt.bak)");
		}),
		ThrowsMessage<std::invalid_argument>(Eq("backupFileName must not contain path separators."))
	);

	std::filesystem::remove(path1, ec);
	std::filesystem::remove(path2, ec);
}

TEST_F(Kernel32, SetCurrentDirectoryW101)
{
	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(_))
		.WillOnce(Return(FALSE));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			cxx::SetCurrentDirectoryW(L"path/to/file");
		}),
		ThrowsMessage<std::system_error>(StartsWith("SetCurrentDirectoryW() failed"))
	);
}

TEST_F(Kernel32, WaitForMultipleObjects101)
{
	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, WaitForMultipleObjects(_, _, _, _))
		.WillOnce(Return(WAIT_TIMEOUT));

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			std::array handles{ (HANDLE)nullptr };
			cxx::WaitForMultipleObjects(handles, false, std::chrono::seconds(15));
		}),
		ThrowsMessage<std::system_error>(StartsWith("WaitForMultipleObjects() failed"))
	);
}

TEST_F(Kernel32, CreateNew101)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE | GENERIC_READ | DELETE;
	const DWORD dwShareMode = FILE_SHARE_WRITE | FILE_SHARE_READ | FILE_SHARE_DELETE;
	const DWORD dwFlagsAndAttributes = FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE;
	EXPECT_CALL(*pKernel32, CreateFileW(_, dwDesiredAccess, dwShareMode, nullptr, CREATE_NEW, dwFlagsAndAttributes, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_FILE_EXISTS, std::system_category())));		// 指定ファイル作成失敗
	auto hFile = FileHandle::CreateNew(fileName, dwFlagsAndAttributes);
	EXPECT_THAT(hFile, IsFalse());
}

TEST_F(Kernel32, CreateNew102)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE | GENERIC_READ;
	const DWORD dwShareMode = FILE_SHARE_WRITE | FILE_SHARE_READ;
	const DWORD dwFlagsAndAttributes = FILE_ATTRIBUTE_TEMPORARY;
	EXPECT_CALL(*pKernel32, CreateFileW(_, dwDesiredAccess, dwShareMode, nullptr, CREATE_NEW, dwFlagsAndAttributes, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_ALREADY_EXISTS, std::system_category())));		// 指定ファイル作成失敗
	auto hFile = FileHandle::CreateNew(fileName, dwFlagsAndAttributes);
	EXPECT_THAT(hFile, IsFalse());
}

TEST_F(Kernel32, CreateNew103)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE;
	const DWORD dwShareMode = FILE_SHARE_WRITE;
	const DWORD dwFlagsAndAttributes = 0;
	EXPECT_CALL(*pKernel32, CreateFileW(_, dwDesiredAccess, dwShareMode, nullptr, CREATE_NEW, dwFlagsAndAttributes, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_NOT_FOUND, std::system_category())));		// 指定ファイル作成失敗
	EXPECT_THROW(FileHandle::CreateNew(fileName, dwFlagsAndAttributes), std::system_error);
}

TEST_F(Kernel32, OpenExisting101)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE | GENERIC_READ | DELETE;
	const DWORD dwShareMode = FILE_SHARE_WRITE | FILE_SHARE_READ | FILE_SHARE_DELETE;
	EXPECT_CALL(*pKernel32, CreateFileW(_, dwDesiredAccess, dwShareMode, nullptr, OPEN_EXISTING, 0, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_SHARING_VIOLATION, std::system_category())));		// 指定ファイル作成失敗
	auto hFile = FileHandle::OpenExisting(fileName, dwDesiredAccess, dwShareMode);
	EXPECT_THAT(hFile, IsFalse());
}

TEST_F(Kernel32, OpenExisting102)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE | GENERIC_READ;
	const DWORD dwShareMode = FILE_SHARE_WRITE | FILE_SHARE_READ;
	EXPECT_CALL(*pKernel32, CreateFileW(_, dwDesiredAccess, dwShareMode, nullptr, OPEN_EXISTING, 0, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_ACCESS_DENIED, std::system_category())));		// 指定ファイル作成失敗
	auto hFile = FileHandle::OpenExisting(fileName, dwDesiredAccess, dwShareMode);
	EXPECT_THAT(hFile, IsFalse());
}

TEST_F(Kernel32, OpenExisting103)
{
	constexpr auto& fileName = L"tests1.ini";
	const DWORD dwDesiredAccess = GENERIC_WRITE;
	const DWORD dwShareMode = FILE_SHARE_WRITE;
	EXPECT_CALL(*pKernel32, CreateFileW(_, dwDesiredAccess, dwShareMode, nullptr, OPEN_EXISTING, 0, nullptr))
		.WillOnce(testing::Throw(std::system_error(ERROR_NOT_FOUND, std::system_category())));		// 指定ファイル作成失敗
	EXPECT_THROW(FileHandle::OpenExisting(fileName, dwDesiredAccess, dwShareMode), std::system_error);
}

/*!
 * Ole32のAPI呼出テスト
 */
struct Ole32 : public ::testing::Test {
	using Target = ::Ole32;

	void SetUp() override
	{
		Target::setInstance<MockOle32>();
		pOle32 = static_cast<MockOle32*>(Target::getInstance());
	}

	void TearDown() override
	{
		Target::resetInstance();
	}

	MockOle32* pOle32 = nullptr;
};

/*!
 * クリップボード取得
 */
TEST_F(Ole32, OleGetClipboard001)
{
	const auto data = CDataObject::make_instance(L"テスト\r\nテスト", false);	// 通常のテキスｔ

	EXPECT_CALL(*pOle32, OleGetClipboard(_))
		.WillOnce(Return(CLIPBRD_E_CANT_OPEN))
		.WillOnce(Invoke([&data] (
			LPDATAOBJECT* ppDataObject
		)
		{
			*ppDataObject = data;

			data->AddRef();

			return S_OK;
		}));

	const auto copiedText = CClipboard::GetOleDataObject();
	EXPECT_THAT(copiedText, NotNull());
}

/*!
 * クリップボード取得(リトライオーバー)
 */
TEST_F(Ole32, OleGetClipboard101)
{
	EXPECT_CALL(*pOle32, OleGetClipboard(_))
		.Times(CClipboard::CLIPBOARD_RETRY_COUNT)
		.WillRepeatedly(Return(CLIPBRD_E_CANT_OPEN));

	EXPECT_THAT(([] {
			CClipboard::GetOleDataObject();
		}),
		ThrowsMessage<std::system_error>(StartsWith("OleGetClipboard() failed"))
	);
}

/*!
 * クリップボード取得
 */
TEST_F(Ole32, OleGetClipboard102)
{
	Target::resetInstance();

	auto oleInit = cxx::OleInit();
	EXPECT_TRUE(oleInit);

	EXPECT_NO_THROW(CClipboard::GetOleDataObject());
}

/*!
 * クリップボード設定
 */
TEST_F(Ole32, OleSetClipboard001)
{
	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.WillOnce(Return(CLIPBRD_E_CANT_OPEN))
		.WillOnce(Invoke([] (
			LPDATAOBJECT
		)
		{
			return S_OK;
		}));

	const auto data = CDataObject::make_instance(L"テスト\r\nテスト", false);	// 通常のテキスｔ
	CClipboard::SetOleDataObject(data);
}

/*!
 * クリップボード設定(リトライオーバー)
 */
TEST_F(Ole32, OleSetClipboard101)
{
	const auto data = CDataObject::make_instance(L"テスト\r\nテスト", false);	// 通常のテキスｔ

	EXPECT_CALL(*pOle32, OleSetClipboard(_))
		.Times(CClipboard::CLIPBOARD_RETRY_COUNT)
		.WillRepeatedly(Return(CLIPBRD_E_CANT_OPEN));

	EXPECT_THAT(([&data] {
			CClipboard::SetOleDataObject(data);
		}),
		ThrowsMessage<std::system_error>(StartsWith("OleSetClipboard() failed"))
	);
}

/*!
 * クリップボード設定
 */
TEST_F(Ole32, OleSetClipboard102)
{
	Target::resetInstance();

	auto oleInit = cxx::OleInit();
	EXPECT_TRUE(oleInit);

	// 呼ぶだけ
	Target::getInstance()->OleSetClipboard(nullptr);
}

/*!
 * User32のAPI呼出テスト
 */
struct User32 : public ::testing::Test {
	using Target = ::User32;

	void SetUp() override
	{
		Target::setInstance<MockUser32>();
		pUser32 = static_cast<MockUser32*>(Target::getInstance());
	}

	void TearDown() override
	{
		Target::resetInstance();
	}

	MockUser32* pUser32 = nullptr;
};

TEST_F(User32, MsgWaitForMultipleObjects001)
{
	std::array handles{ HANDLE(nullptr) };

	EXPECT_CALL(*pUser32, MsgWaitForMultipleObjects(1, std::data(handles), FALSE, 100, QS_SENDMESSAGE))
		.WillOnce(Return(WAIT_OBJECT_0 + DWORD(std::size(handles))))
		.WillOnce(Return(WAIT_TIMEOUT));

	EXPECT_THAT(
		cxx::MsgWaitForMultipleObjects(handles, false, 100, QS_SENDMESSAGE),
		Eq(WAIT_OBJECT_0 + DWORD(std::size(handles)))
	);

	EXPECT_THAT(
		cxx::MsgWaitForMultipleObjects(handles, false, 100, QS_SENDMESSAGE),
		Eq(WAIT_TIMEOUT)
	);
}

TEST_F(User32, MsgWaitForMultipleObjects101)
{
	EXPECT_CALL(*pUser32, MsgWaitForMultipleObjects(_, _, _, _, _))
		.WillOnce(Return(WAIT_FAILED));

	EXPECT_THAT(([] {
			std::array handles{ HANDLE(nullptr) };
			cxx::MsgWaitForMultipleObjects(handles, false, 15000, QS_SENDMESSAGE);
		}),
		ThrowsMessage<std::system_error>(StartsWith("MsgWaitForMultipleObjects() failed"))
	);
}

TEST_F(User32, TrackPopupMenu001)
{
	EXPECT_CALL(*pUser32, TrackPopupMenu(_, _, _, _, _, _, _))
		.WillOnce(testing::DoDefault());

	EXPECT_FALSE(Target::getInstance()->TrackPopupMenu(
		HMENU(nullptr),
		0,
		0,
		0,
		0,
		nullptr,
		nullptr
	));
}

/*!
 * ChangeCurrentDirectoryToExeDirのテスト
 */
struct ChangeCurrentDirectoryToExeDir : public ::testing::Test {
	using Kernel32 = ::Kernel32;

	void SetUp() override
	{
		Kernel32::setInstance<MockKernel32>();

		pKernel32 = (MockKernel32*)Kernel32::getInstance();
	}

	void TearDown() override
	{
		Kernel32::resetInstance();
	}

	MockKernel32* pKernel32 = nullptr;
};

/*!
 * @brief 実行ファイルのディレクトリへの移動に成功するパターン
 */
TEST_F(ChangeCurrentDirectoryToExeDir, test001)
{
	constexpr std::wstring_view exePath = LR"(C:\sakura\sakura.exe)";
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(nullptr, _, _))
		.WillOnce(Invoke([exePath](HMODULE hModule, LPWSTR lpFilename, DWORD nSize) -> DWORD {
			std::ranges::copy(exePath, lpFilename);
			lpFilename[exePath.size()] = L'\0';
			return DWORD(exePath.size());
		}));

	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(StrEq(LR"(C:\sakura)")))
		.WillOnce(Return(TRUE));

	::ChangeCurrentDirectoryToExeDir();
}

/*!
 * @brief 実行ファイルのパスが長過ぎるとき
 */
TEST_F(ChangeCurrentDirectoryToExeDir, test101)
{
	const std::wstring exePath(_MAX_PATH, L'a');
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(nullptr, _, _))
		.WillOnce(Invoke([exePath](HMODULE hModule, LPWSTR lpFilename, DWORD nSize) -> DWORD {
			std::ranges::copy(exePath, lpFilename);
			lpFilename[exePath.size()] = L'\0';
			return DWORD(exePath.size());
		}));
	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(_)).Times(0);

	EXPECT_THAT(([] {
			::ChangeCurrentDirectoryToExeDir();
		}),
		ThrowsMessage<std::system_error>(StartsWith("exe path is too long."))
	);
}

/*!
 * @brief カレントディレクトリの変更に失敗したとき
 */
TEST_F(ChangeCurrentDirectoryToExeDir, test102)
{
	constexpr std::wstring_view exePath = LR"(C:\sakura\sakura.exe)";
	EXPECT_CALL(*pKernel32, GetModuleFileNameW(nullptr, _, _))
		.WillOnce(Invoke([exePath](HMODULE hModule, LPWSTR lpFilename, DWORD nSize) -> DWORD {
			std::ranges::copy(exePath, lpFilename);
			lpFilename[exePath.size()] = L'\0';
			return DWORD(exePath.size());
		}));

	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(StrEq(LR"(C:\sakura)")))
		.WillOnce(Return(FALSE));

	EXPECT_THAT(([] {
			::ChangeCurrentDirectoryToExeDir();
		}),
		ThrowsMessage<std::system_error>(StartsWith("SetCurrentDirectoryW() failed"))
	);
}

/*!
 * CCurrentDirectoryBackupPointのテスト
 */
struct CCurrentDirectoryBackupPoint : public ::testing::Test {
	using Target = ::CCurrentDirectoryBackupPoint;
	using Kernel32 = ::Kernel32;

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		Kernel32::setInstance<MockKernel32>();

		pKernel32 = (MockKernel32*)Kernel32::getInstance();
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override {
		Kernel32::resetInstance();
	}

	MockKernel32* pKernel32 = nullptr;
};

/*!
 * @brief カレントディレクトリの取得＆復元に成功するパターン
 */
TEST_F(CCurrentDirectoryBackupPoint, test001)
{
	// それっぽいカレントディレクトリを返す
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillOnce(Invoke([](DWORD nBufferLength, LPWSTR lpBuffer) -> DWORD {
			std::wstring buffer = LR"(C:\Windows\System32)";
			::wcsncpy_s(lpBuffer, nBufferLength, buffer.c_str(), _TRUNCATE);
			return DWORD(buffer.length() + 1);
		}));

	// APIが1を返したら正常。
	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(_))
		.WillOnce(Return(TRUE));

	// テスト実行（上記APIが呼ばれる）
	{
		Target t;
	}
}

/*!
 * @brief カレントディレクトリの取得に失敗したとき
 */
TEST_F(CCurrentDirectoryBackupPoint, test101)
{
	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillOnce(Return(0));

	// 呼ばれない
	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(_))
		.Times(0);

	// システム例外のメッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			Target t;
		}),
		ThrowsMessage<std::system_error>(StartsWith("GetCurrentDirectoryW() failed"))
	);
}

/*!
 * @brief 長過ぎるディレクトリが返った時
 */
TEST_F(CCurrentDirectoryBackupPoint, test102)
{
	// 長さ_MAX_PATHのパスを返す
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillRepeatedly(Invoke([](DWORD nBufferLength, LPWSTR lpBuffer) -> DWORD {
			std::wstring buffer(_MAX_PATH, L'a');
			::wcsncpy_s(lpBuffer, nBufferLength, buffer.c_str(), _TRUNCATE);
			return DWORD(buffer.length());
		}));

	// 呼ばれない
	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(_))
		.Times(0);

	// メッセージは先頭一致で評価する
	EXPECT_THAT(([] {
			Target t;
		}),
		ThrowsMessage<std::system_error>(StartsWith("current path is too long."))
	);
}

/*!
 * @brief ディレクトリの復元に失敗したとき
 */
TEST_F(CCurrentDirectoryBackupPoint, test103)
{
	// それっぽいカレントディレクトリを返す
	EXPECT_CALL(*pKernel32, GetCurrentDirectoryW(_, _))
		.WillOnce(Invoke([](DWORD nBufferLength, LPWSTR lpBuffer) -> DWORD {
			std::wstring buffer = LR"(C:\Windows\System32)";
			::wcsncpy_s(lpBuffer, nBufferLength, buffer.c_str(), _TRUNCATE);
			return DWORD(buffer.length());
		}));

	// APIが0を返したら例外。
	EXPECT_CALL(*pKernel32, SetCurrentDirectoryW(_))
		.WillOnce(Return(FALSE));

	// テスト実行（失敗はログで確認する）
	{
		Target t;
	}
}

/*!
 * GenerateRandom16のテスト
 */
struct GenerateRandom16 : public ::testing::Test {
	using Bcrypt = ::Bcrypt;

	/*!
	 * テストが実行される直前に毎回呼ばれる関数
	 */
	void SetUp() override
	{
		Bcrypt::setInstance<MockBcrypt>();

		pBcrypt = (MockBcrypt*)Bcrypt::getInstance();
	}

	/*!
	 * テストが実行された直後に毎回呼ばれる関数
	 */
	void TearDown() override {
		Bcrypt::resetInstance();
	}

	MockBcrypt* pBcrypt = nullptr;
};

/*!
 * @brief 16bit乱数の生成に成功するパターン
 */
TEST_F(GenerateRandom16, test001)
{
	EXPECT_CALL(*pBcrypt, BCryptGenRandom(_, _, _, _))
		.WillOnce(Return(STATUS_SUCCESS));

	EXPECT_NO_THROW(cxx::GenerateRandom16());
}

/*!
 * @brief 16bit乱数の生成に失敗するパターン
 */
TEST_F(GenerateRandom16, test101)
{
	EXPECT_CALL(*pBcrypt, BCryptGenRandom(_, _, _, _))
		.WillOnce(Return(STATUS_INVALID_HANDLE));

	try {
		cxx::GenerateRandom16();

		FAIL() << "std::system_error should be thrown.";
	}
	catch (const std::system_error& e) {
		EXPECT_THAT(e.code().category().name(), StrEq("ntstatus"));
	}
}

} // namespace env
