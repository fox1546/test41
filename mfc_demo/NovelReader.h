#pragma once

#include "framework.h"
#include "resource.h"
#include <commdlg.h>
#include <strsafe.h>
#include <string>
#include <vector>
#include <regex>

#define TOC_WIDTH 200
extern const wchar_t TOC_WINDOW_CLASS[];

struct ReaderSettings
{
    int pageWidth;
    int pageHeight;
    std::wstring fontName;
    int fontSize;
    COLORREF textColor;
    COLORREF bgColor;

    ReaderSettings()
        : pageWidth(600)
        , pageHeight(800)
        , fontName(L"微软雅黑")
        , fontSize(16)
        , textColor(RGB(0, 0, 0))
        , bgColor(RGB(255, 255, 255))
    {
    }
};

struct ChapterInfo
{
    std::wstring title;
    size_t startPos;
    int pageNumber;

    ChapterInfo() : startPos(0), pageNumber(0) {}
};

struct HistoryRecord
{
    std::wstring filePath;
    std::wstring fileName;
    int pageNumber;
    SYSTEMTIME lastReadTime;

    HistoryRecord() : pageNumber(0)
    {
        ZeroMemory(&lastReadTime, sizeof(SYSTEMTIME));
    }
};

struct PageInfo
{
    size_t startPos;
    size_t endPos;
    std::wstring content;

    PageInfo() : startPos(0), endPos(0) {}
};

class NovelReader
{
public:
    NovelReader();
    ~NovelReader();

    bool OpenFile(const std::wstring& filePath);
    bool IsFileOpen() const;

    const std::wstring& GetFileName() const;
    const std::wstring& GetFilePath() const;

    int GetCurrentPage() const;
    int GetTotalPages() const;
    bool GoToPage(int page);
    bool NextPage();
    bool PrevPage();

    const std::wstring& GetCurrentPageContent() const;
    const std::vector<ChapterInfo>& GetChapters() const;
    int GetChapterPage(const std::wstring& chapterTitle) const;

    const ReaderSettings& GetSettings() const;
    void SetSettings(const ReaderSettings& settings);
    void Repaginate();

    void SaveHistory();
    void LoadHistory();
    const std::vector<HistoryRecord>& GetHistory() const;
    void ClearHistory();
    bool OpenFromHistory(int index);

    void SaveSettings(const std::wstring& appName);
    void LoadSettings(const std::wstring& appName);

private:
    bool ReadTextFile(const std::wstring& filePath);
    void ExtractChapters();
    void CalculatePages();
    bool IsChapterLine(const std::wstring& line);

    std::wstring m_filePath;
    std::wstring m_fileName;
    std::wstring m_fullText;

    std::vector<ChapterInfo> m_chapters;
    std::vector<PageInfo> m_pages;

    int m_currentPage;
    ReaderSettings m_settings;
    std::vector<HistoryRecord> m_history;

    HFONT m_hFont;
    void CreateFont();
    void ReleaseFont();
};

extern NovelReader g_novelReader;
extern HWND g_hMainWnd;
extern HWND g_hTocWnd;

INT_PTR CALLBACK SettingsDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);
INT_PTR CALLBACK HistoryDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);

void RegisterTocWindowClass(HINSTANCE hInstance);
LRESULT CALLBACK TocWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
