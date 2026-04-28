#include "framework.h"
#include "NovelReader.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <commctrl.h>

NovelReader g_novelReader;
HWND g_hMainWnd = nullptr;
HWND g_hTocWnd = nullptr;

NovelReader::NovelReader()
    : m_currentPage(0)
    , m_hFont(nullptr)
{
}

NovelReader::~NovelReader()
{
    ReleaseFont();
}

bool NovelReader::OpenFile(const std::wstring& filePath)
{
    if (!ReadTextFile(filePath))
    {
        return false;
    }

    m_filePath = filePath;

    size_t pos = filePath.find_last_of(L"\\/");
    if (pos != std::wstring::npos)
    {
        m_fileName = filePath.substr(pos + 1);
    }
    else
    {
        m_fileName = filePath;
    }

    ExtractChapters();
    CalculatePages();
    m_currentPage = 0;

    for (auto& record : m_history)
    {
        if (record.filePath == filePath)
        {
            if (record.pageNumber >= 0 && record.pageNumber < (int)m_pages.size())
            {
                m_currentPage = record.pageNumber;
            }
            break;
        }
    }

    SaveHistory();

    return true;
}

bool NovelReader::IsFileOpen() const
{
    return !m_fullText.empty();
}

const std::wstring& NovelReader::GetFileName() const
{
    return m_fileName;
}

const std::wstring& NovelReader::GetFilePath() const
{
    return m_filePath;
}

int NovelReader::GetCurrentPage() const
{
    return m_currentPage + 1;
}

int NovelReader::GetTotalPages() const
{
    return (int)m_pages.size();
}

bool NovelReader::GoToPage(int page)
{
    if (page < 1 || page > (int)m_pages.size())
    {
        return false;
    }

    m_currentPage = page - 1;
    SaveHistory();
    return true;
}

bool NovelReader::NextPage()
{
    if (m_currentPage + 1 < (int)m_pages.size())
    {
        m_currentPage++;
        SaveHistory();
        return true;
    }
    return false;
}

bool NovelReader::PrevPage()
{
    if (m_currentPage > 0)
    {
        m_currentPage--;
        SaveHistory();
        return true;
    }
    return false;
}

const std::wstring& NovelReader::GetCurrentPageContent() const
{
    static std::wstring empty;
    if (m_currentPage >= 0 && m_currentPage < (int)m_pages.size())
    {
        return m_pages[m_currentPage].content;
    }
    return empty;
}

const std::vector<ChapterInfo>& NovelReader::GetChapters() const
{
    return m_chapters;
}

int NovelReader::GetChapterPage(const std::wstring& chapterTitle) const
{
    for (const auto& chapter : m_chapters)
    {
        if (chapter.title == chapterTitle)
        {
            for (size_t i = 0; i < m_pages.size(); i++)
            {
                if (m_pages[i].startPos <= chapter.startPos && chapter.startPos <= m_pages[i].endPos)
                {
                    return (int)i + 1;
                }
            }
        }
    }
    return -1;
}

const ReaderSettings& NovelReader::GetSettings() const
{
    return m_settings;
}

void NovelReader::SetSettings(const ReaderSettings& settings)
{
    m_settings = settings;
    if (IsFileOpen())
    {
        Repaginate();
    }
}

void NovelReader::Repaginate()
{
    int currentPage = m_currentPage;
    CalculatePages();
    if (currentPage >= (int)m_pages.size())
    {
        currentPage = (int)m_pages.size() - 1;
    }
    if (currentPage < 0)
    {
        currentPage = 0;
    }
    m_currentPage = currentPage;
}

void NovelReader::SaveHistory()
{
    if (m_filePath.empty())
    {
        return;
    }

    bool found = false;
    for (auto it = m_history.begin(); it != m_history.end(); ++it)
    {
        if (it->filePath == m_filePath)
        {
            it->pageNumber = m_currentPage;
            GetLocalTime(&it->lastReadTime);
            HistoryRecord record = *it;
            m_history.erase(it);
            m_history.insert(m_history.begin(), record);
            found = true;
            break;
        }
    }

    if (!found)
    {
        HistoryRecord record;
        record.filePath = m_filePath;
        record.fileName = m_fileName;
        record.pageNumber = m_currentPage;
        GetLocalTime(&record.lastReadTime);
        m_history.insert(m_history.begin(), record);

        if (m_history.size() > 10)
        {
            m_history.pop_back();
        }
    }

    HKEY hKey;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\NovelReader\\History", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        DWORD count = (DWORD)m_history.size();
        RegSetValueExW(hKey, L"Count", 0, REG_DWORD, (const BYTE*)&count, sizeof(count));

        for (size_t i = 0; i < m_history.size(); i++)
        {
            wchar_t valueName[64];
            StringCchPrintfW(valueName, _countof(valueName), L"Path%zu", i);
            RegSetValueExW(hKey, valueName, 0, REG_SZ, (const BYTE*)m_history[i].filePath.c_str(), (DWORD)((m_history[i].filePath.size() + 1) * sizeof(wchar_t)));

            StringCchPrintfW(valueName, _countof(valueName), L"Name%zu", i);
            RegSetValueExW(hKey, valueName, 0, REG_SZ, (const BYTE*)m_history[i].fileName.c_str(), (DWORD)((m_history[i].fileName.size() + 1) * sizeof(wchar_t)));

            StringCchPrintfW(valueName, _countof(valueName), L"Page%zu", i);
            DWORD page = (DWORD)m_history[i].pageNumber;
            RegSetValueExW(hKey, valueName, 0, REG_DWORD, (const BYTE*)&page, sizeof(page));
        }

        RegCloseKey(hKey);
    }
}

void NovelReader::LoadHistory()
{
    m_history.clear();

    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\NovelReader\\History", 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        DWORD count = 0;
        DWORD size = sizeof(count);
        if (RegQueryValueExW(hKey, L"Count", nullptr, nullptr, (BYTE*)&count, &size) == ERROR_SUCCESS)
        {
            for (DWORD i = 0; i < count; i++)
            {
                HistoryRecord record;
                wchar_t valueName[64];

                StringCchPrintfW(valueName, _countof(valueName), L"Path%u", i);
                size = 0;
                if (RegQueryValueExW(hKey, valueName, nullptr, nullptr, nullptr, &size) == ERROR_SUCCESS && size > 0)
                {
                    std::wstring path(size / sizeof(wchar_t), 0);
                    if (RegQueryValueExW(hKey, valueName, nullptr, nullptr, (BYTE*)&path[0], &size) == ERROR_SUCCESS)
                    {
                        record.filePath = path.c_str();
                    }
                }

                StringCchPrintfW(valueName, _countof(valueName), L"Name%u", i);
                size = 0;
                if (RegQueryValueExW(hKey, valueName, nullptr, nullptr, nullptr, &size) == ERROR_SUCCESS && size > 0)
                {
                    std::wstring name(size / sizeof(wchar_t), 0);
                    if (RegQueryValueExW(hKey, valueName, nullptr, nullptr, (BYTE*)&name[0], &size) == ERROR_SUCCESS)
                    {
                        record.fileName = name.c_str();
                    }
                }

                StringCchPrintfW(valueName, _countof(valueName), L"Page%u", i);
                DWORD page = 0;
                size = sizeof(page);
                if (RegQueryValueExW(hKey, valueName, nullptr, nullptr, (BYTE*)&page, &size) == ERROR_SUCCESS)
                {
                    record.pageNumber = (int)page;
                }

                if (!record.filePath.empty())
                {
                    m_history.push_back(record);
                }
            }
        }

        RegCloseKey(hKey);
    }
}

const std::vector<HistoryRecord>& NovelReader::GetHistory() const
{
    return m_history;
}

void NovelReader::ClearHistory()
{
    m_history.clear();
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\NovelReader\\History");
}

bool NovelReader::OpenFromHistory(int index)
{
    if (index < 0 || index >= (int)m_history.size())
    {
        return false;
    }

    return OpenFile(m_history[index].filePath);
}

void NovelReader::SaveSettings(const std::wstring& appName)
{
    HKEY hKey;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\NovelReader\\Settings", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        RegSetValueExW(hKey, L"PageWidth", 0, REG_DWORD, (const BYTE*)&m_settings.pageWidth, sizeof(m_settings.pageWidth));
        RegSetValueExW(hKey, L"PageHeight", 0, REG_DWORD, (const BYTE*)&m_settings.pageHeight, sizeof(m_settings.pageHeight));
        RegSetValueExW(hKey, L"FontSize", 0, REG_DWORD, (const BYTE*)&m_settings.fontSize, sizeof(m_settings.fontSize));
        RegSetValueExW(hKey, L"TextColor", 0, REG_DWORD, (const BYTE*)&m_settings.textColor, sizeof(m_settings.textColor));
        RegSetValueExW(hKey, L"BgColor", 0, REG_DWORD, (const BYTE*)&m_settings.bgColor, sizeof(m_settings.bgColor));
        RegSetValueExW(hKey, L"FontName", 0, REG_SZ, (const BYTE*)m_settings.fontName.c_str(), (DWORD)((m_settings.fontName.size() + 1) * sizeof(wchar_t)));

        RegCloseKey(hKey);
    }
}

void NovelReader::LoadSettings(const std::wstring& appName)
{
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\NovelReader\\Settings", 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        DWORD value;
        DWORD size = sizeof(value);

        if (RegQueryValueExW(hKey, L"PageWidth", nullptr, nullptr, (BYTE*)&value, &size) == ERROR_SUCCESS)
        {
            m_settings.pageWidth = (int)value;
        }

        if (RegQueryValueExW(hKey, L"PageHeight", nullptr, nullptr, (BYTE*)&value, &size) == ERROR_SUCCESS)
        {
            m_settings.pageHeight = (int)value;
        }

        if (RegQueryValueExW(hKey, L"FontSize", nullptr, nullptr, (BYTE*)&value, &size) == ERROR_SUCCESS)
        {
            m_settings.fontSize = (int)value;
        }

        if (RegQueryValueExW(hKey, L"TextColor", nullptr, nullptr, (BYTE*)&value, &size) == ERROR_SUCCESS)
        {
            m_settings.textColor = value;
        }

        if (RegQueryValueExW(hKey, L"BgColor", nullptr, nullptr, (BYTE*)&value, &size) == ERROR_SUCCESS)
        {
            m_settings.bgColor = value;
        }

        wchar_t fontName[256] = {0};
        size = sizeof(fontName);
        if (RegQueryValueExW(hKey, L"FontName", nullptr, nullptr, (BYTE*)fontName, &size) == ERROR_SUCCESS)
        {
            m_settings.fontName = fontName;
        }

        RegCloseKey(hKey);
    }
}

bool NovelReader::ReadTextFile(const std::wstring& filePath)
{
    m_fullText.clear();

    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open())
    {
        return false;
    }

    file.seekg(0, std::ios::end);
    std::streamoff fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    if (fileSize <= 0)
    {
        return false;
    }

    std::vector<char> buffer((size_t)fileSize);
    file.read(buffer.data(), fileSize);
    file.close();

    if (fileSize >= 3 && (unsigned char)buffer[0] == 0xEF && (unsigned char)buffer[1] == 0xBB && (unsigned char)buffer[2] == 0xBF)
    {
        int utf8Size = MultiByteToWideChar(CP_UTF8, 0, buffer.data() + 3, (int)(fileSize - 3), nullptr, 0);
        if (utf8Size > 0)
        {
            m_fullText.resize(utf8Size);
            MultiByteToWideChar(CP_UTF8, 0, buffer.data() + 3, (int)(fileSize - 3), &m_fullText[0], utf8Size);
        }
    }
    else if (fileSize >= 2 && (unsigned char)buffer[0] == 0xFF && (unsigned char)buffer[1] == 0xFE)
    {
        int wideSize = (int)((fileSize - 2) / 2);
        if (wideSize > 0)
        {
            m_fullText.resize(wideSize);
            memcpy(&m_fullText[0], buffer.data() + 2, (size_t)(fileSize - 2));
        }
    }
    else
    {
        int wideSize = MultiByteToWideChar(CP_ACP, 0, buffer.data(), (int)fileSize, nullptr, 0);
        if (wideSize > 0)
        {
            m_fullText.resize(wideSize);
            MultiByteToWideChar(CP_ACP, 0, buffer.data(), (int)fileSize, &m_fullText[0], wideSize);
        }
    }

    for (size_t i = 0; i < m_fullText.size(); i++)
    {
        if (m_fullText[i] == L'\r')
        {
            if (i + 1 < m_fullText.size() && m_fullText[i + 1] == L'\n')
            {
                m_fullText.erase(i, 1);
                i--;
            }
        }
    }

    return !m_fullText.empty();
}

void NovelReader::ExtractChapters()
{
    m_chapters.clear();

    if (m_fullText.empty())
    {
        return;
    }

    size_t pos = 0;
    while (pos < m_fullText.size())
    {
        size_t lineEnd = m_fullText.find(L'\n', pos);
        if (lineEnd == std::wstring::npos)
        {
            lineEnd = m_fullText.size();
        }

        std::wstring line = m_fullText.substr(pos, lineEnd - pos);

        while (!line.empty() && (line.back() == L'\r' || line.back() == L'\n'))
        {
            line.pop_back();
        }

        if (IsChapterLine(line))
        {
            ChapterInfo chapter;
            chapter.title = line;
            chapter.startPos = pos;
            m_chapters.push_back(chapter);
        }

        pos = lineEnd;
        if (pos < m_fullText.size() && m_fullText[pos] == L'\n')
        {
            pos++;
        }
    }
}

bool NovelReader::IsChapterLine(const std::wstring& line)
{
    if (line.empty())
    {
        return false;
    }

    std::wstring trimmedLine;
    size_t start = 0;
    while (start < line.size() && (line[start] == L' ' || line[start] == L'\t'))
    {
        start++;
    }

    if (start >= line.size())
    {
        return false;
    }

    trimmedLine = line.substr(start);

    static const std::wregex chapterPatterns[] = {
        std::wregex(L"^第[\\d零一二三四五六七八九十百千万]+[章节回集]"),
        std::wregex(L"^Chapter\\s+\\d+", std::regex::icase),
        std::wregex(L"^[\\d零一二三四五六七八九十百千万]+[、\\.\\s]"),
    };

    for (const auto& pattern : chapterPatterns)
    {
        if (std::regex_search(trimmedLine, pattern))
        {
            return true;
        }
    }

    return false;
}

void NovelReader::CalculatePages()
{
    m_pages.clear();

    if (m_fullText.empty())
    {
        return;
    }

    CreateFont();

    HDC hdc = GetDC(nullptr);
    HFONT hOldFont = (HFONT)SelectObject(hdc, m_hFont);

    RECT pageRect = {0, 0, m_settings.pageWidth, m_settings.pageHeight};

    size_t currentPos = 0;
    while (currentPos < m_fullText.size())
    {
        PageInfo pageInfo;
        pageInfo.startPos = currentPos;

        std::wstring pageContent;
        int textHeight = 0;
        size_t lineStart = currentPos;

        while (lineStart < m_fullText.size())
        {
            size_t lineEnd = m_fullText.find(L'\n', lineStart);
            if (lineEnd == std::wstring::npos)
            {
                lineEnd = m_fullText.size();
            }

            std::wstring line = m_fullText.substr(lineStart, lineEnd - lineStart);

            RECT textRect = {0, 0, m_settings.pageWidth - 40, 0};
            DrawTextW(hdc, line.c_str(), -1, &textRect, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL);

            int lineHeight = textRect.bottom - textRect.top;

            if (textHeight + lineHeight > m_settings.pageHeight - 40 && !pageContent.empty())
            {
                break;
            }

            pageContent += line;
            textHeight += lineHeight;

            lineStart = lineEnd;
            if (lineStart < m_fullText.size() && m_fullText[lineStart] == L'\n')
            {
                lineStart++;
            }
        }

        while (!pageContent.empty() && (pageContent.back() == L'\n' || pageContent.back() == L'\r'))
        {
            pageContent.pop_back();
        }

        pageInfo.content = pageContent;
        pageInfo.endPos = lineStart;

        m_pages.push_back(pageInfo);
        currentPos = lineStart;
    }

    SelectObject(hdc, hOldFont);
    ReleaseDC(nullptr, hdc);

    ReleaseFont();
}

void NovelReader::CreateFont()
{
    ReleaseFont();

    LOGFONT lf = {0};
    lf.lfHeight = -MulDiv(m_settings.fontSize, GetDeviceCaps(GetDC(nullptr), LOGPIXELSY), 72);
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    StringCchCopyW(lf.lfFaceName, _countof(lf.lfFaceName), m_settings.fontName.c_str());

    m_hFont = CreateFontIndirectW(&lf);
}

void NovelReader::ReleaseFont()
{
    if (m_hFont != nullptr)
    {
        DeleteObject(m_hFont);
        m_hFont = nullptr;
    }
}

INT_PTR CALLBACK SettingsDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    static ReaderSettings* pSettings = nullptr;
    static COLORREF customTextColors[16] = {0};
    static COLORREF customBgColors[16] = {0};

    switch (message)
    {
    case WM_INITDIALOG:
        {
            pSettings = (ReaderSettings*)lParam;
            if (pSettings == nullptr)
            {
                EndDialog(hDlg, IDCANCEL);
                return (INT_PTR)TRUE;
            }

            wchar_t buffer[64];
            StringCchPrintfW(buffer, _countof(buffer), L"%d", pSettings->pageWidth);
            SetDlgItemTextW(hDlg, IDC_PAGE_WIDTH, buffer);

            StringCchPrintfW(buffer, _countof(buffer), L"%d", pSettings->pageHeight);
            SetDlgItemTextW(hDlg, IDC_PAGE_HEIGHT, buffer);

            StringCchPrintfW(buffer, _countof(buffer), L"%d", pSettings->fontSize);
            SetDlgItemTextW(hDlg, IDC_FONT_SIZE, buffer);

            HWND hFontCombo = GetDlgItem(hDlg, IDC_FONT_NAME);

            LOGFONT lf = {0};
            lf.lfCharSet = DEFAULT_CHARSET;
            EnumFontFamiliesEx(GetDC(hDlg), &lf, [](const LOGFONT* lf, const TEXTMETRIC* tm, DWORD type, LPARAM lParam) -> int
            {
                if (type & TRUETYPE_FONTTYPE)
                {
                    HWND hCombo = (HWND)lParam;
                    SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)lf->lfFaceName);
                }
                return 1;
            }, (LPARAM)hFontCombo, 0);

            SendMessageW(hFontCombo, CB_SELECTSTRING, -1, (LPARAM)pSettings->fontName.c_str());

            StringCchPrintfW(buffer, _countof(buffer), L"RGB(%d,%d,%d)",
                GetRValue(pSettings->textColor),
                GetGValue(pSettings->textColor),
                GetBValue(pSettings->textColor));
            SetDlgItemTextW(hDlg, IDC_TEXT_COLOR, buffer);

            StringCchPrintfW(buffer, _countof(buffer), L"RGB(%d,%d,%d)",
                GetRValue(pSettings->bgColor),
                GetGValue(pSettings->bgColor),
                GetBValue(pSettings->bgColor));
            SetDlgItemTextW(hDlg, IDC_BG_COLOR, buffer);
        }
        return (INT_PTR)TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_BTN_TEXT_COLOR:
            {
                CHOOSECOLOR cc = {0};
                cc.lStructSize = sizeof(cc);
                cc.hwndOwner = hDlg;
                cc.lpCustColors = customTextColors;
                cc.Flags = CC_FULLOPEN | CC_RGBINIT;
                cc.rgbResult = pSettings->textColor;

                if (ChooseColorW(&cc))
                {
                    pSettings->textColor = cc.rgbResult;
                    wchar_t buffer[64];
                    StringCchPrintfW(buffer, _countof(buffer), L"RGB(%d,%d,%d)",
                        GetRValue(cc.rgbResult),
                        GetGValue(cc.rgbResult),
                        GetBValue(cc.rgbResult));
                    SetDlgItemTextW(hDlg, IDC_TEXT_COLOR, buffer);
                }
            }
            break;

        case IDC_BTN_BG_COLOR:
            {
                CHOOSECOLOR cc = {0};
                cc.lStructSize = sizeof(cc);
                cc.hwndOwner = hDlg;
                cc.lpCustColors = customBgColors;
                cc.Flags = CC_FULLOPEN | CC_RGBINIT;
                cc.rgbResult = pSettings->bgColor;

                if (ChooseColorW(&cc))
                {
                    pSettings->bgColor = cc.rgbResult;
                    wchar_t buffer[64];
                    StringCchPrintfW(buffer, _countof(buffer), L"RGB(%d,%d,%d)",
                        GetRValue(cc.rgbResult),
                        GetGValue(cc.rgbResult),
                        GetBValue(cc.rgbResult));
                    SetDlgItemTextW(hDlg, IDC_BG_COLOR, buffer);
                }
            }
            break;

        case IDOK:
            {
                wchar_t buffer[64];

                GetDlgItemTextW(hDlg, IDC_PAGE_WIDTH, buffer, _countof(buffer));
                pSettings->pageWidth = _wtoi(buffer);
                if (pSettings->pageWidth < 100) pSettings->pageWidth = 100;

                GetDlgItemTextW(hDlg, IDC_PAGE_HEIGHT, buffer, _countof(buffer));
                pSettings->pageHeight = _wtoi(buffer);
                if (pSettings->pageHeight < 100) pSettings->pageHeight = 100;

                GetDlgItemTextW(hDlg, IDC_FONT_SIZE, buffer, _countof(buffer));
                pSettings->fontSize = _wtoi(buffer);
                if (pSettings->fontSize < 8) pSettings->fontSize = 8;
                if (pSettings->fontSize > 72) pSettings->fontSize = 72;

                HWND hFontCombo = GetDlgItem(hDlg, IDC_FONT_NAME);
                int sel = (int)SendMessageW(hFontCombo, CB_GETCURSEL, 0, 0);
                if (sel != CB_ERR)
                {
                    SendMessageW(hFontCombo, CB_GETLBTEXT, sel, (LPARAM)buffer);
                    pSettings->fontName = buffer;
                }

                EndDialog(hDlg, IDOK);
            }
            return (INT_PTR)TRUE;

        case IDCANCEL:
            EndDialog(hDlg, IDCANCEL);
            return (INT_PTR)TRUE;
        }
        break;
    }

    return (INT_PTR)FALSE;
}

INT_PTR CALLBACK HistoryDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    static std::vector<HistoryRecord>* pHistory = nullptr;
    static int* pSelectedIndex = nullptr;

    switch (message)
    {
    case WM_INITDIALOG:
        {
            pHistory = (std::vector<HistoryRecord>*)((LPPROPSHEETHEADER)lParam)->lParam;
            pSelectedIndex = (int*)((LPPROPSHEETHEADER)lParam)->hInstance;

            if (pHistory == nullptr || pSelectedIndex == nullptr)
            {
                EndDialog(hDlg, IDCANCEL);
                return (INT_PTR)TRUE;
            }

            HWND hList = GetDlgItem(hDlg, IDC_HISTORY_LIST);
            for (size_t i = 0; i < pHistory->size(); i++)
            {
                const auto& record = (*pHistory)[i];
                wchar_t itemText[512];
                StringCchPrintfW(itemText, _countof(itemText), L"%s (第%d页)",
                    record.fileName.c_str(), record.pageNumber + 1);
                SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)itemText);
                SendMessageW(hList, LB_SETITEMDATA, (WPARAM)i, (LPARAM)i);
            }

            if (pHistory->size() > 0)
            {
                SendMessageW(hList, LB_SETCURSEL, 0, 0);
            }
        }
        return (INT_PTR)TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_HISTORY_LIST:
            if (HIWORD(wParam) == LBN_DBLCLK)
            {
                HWND hList = GetDlgItem(hDlg, IDC_HISTORY_LIST);
                int sel = (int)SendMessageW(hList, LB_GETCURSEL, 0, 0);
                if (sel != LB_ERR)
                {
                    *pSelectedIndex = sel;
                    EndDialog(hDlg, IDOK);
                }
            }
            break;

        case IDOK:
            {
                HWND hList = GetDlgItem(hDlg, IDC_HISTORY_LIST);
                int sel = (int)SendMessageW(hList, LB_GETCURSEL, 0, 0);
                if (sel != LB_ERR)
                {
                    *pSelectedIndex = sel;
                    EndDialog(hDlg, IDOK);
                }
                else
                {
                    MessageBoxW(hDlg, L"请选择一个历史记录", L"提示", MB_OK | MB_ICONINFORMATION);
                }
            }
            return (INT_PTR)TRUE;

        case IDYES:
            if (MessageBoxW(hDlg, L"确定要清除所有阅读历史吗？", L"确认", MB_YESNO | MB_ICONQUESTION) == IDYES)
            {
                g_novelReader.ClearHistory();
                EndDialog(hDlg, IDCANCEL);
            }
            return (INT_PTR)TRUE;

        case IDCANCEL:
            EndDialog(hDlg, IDCANCEL);
            return (INT_PTR)TRUE;
        }
        break;
    }

    return (INT_PTR)FALSE;
}

const wchar_t TOC_WINDOW_CLASS[] = L"NovelReaderTocClass";

void RegisterTocWindowClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex = {0};
    wcex.cbSize = sizeof(WNDCLASSEXW);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = TocWndProc;
    wcex.hInstance = hInstance;
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wcex.lpszClassName = TOC_WINDOW_CLASS;

    RegisterClassExW(&wcex);
}

LRESULT CALLBACK TocWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        {
            CREATESTRUCT* pCreate = (CREATESTRUCT*)lParam;
            HWND hList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
                WS_CHILD | WS_VISIBLE | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP,
                0, 0, 0, 0, hWnd, (HMENU)IDC_TOC_LIST, pCreate->hInstance, nullptr);

            if (hList)
            {
                const auto& chapters = g_novelReader.GetChapters();
                for (size_t i = 0; i < chapters.size(); i++)
                {
                    SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)chapters[i].title.c_str());
                    SendMessageW(hList, LB_SETITEMDATA, (WPARAM)i, (LPARAM)i);
                }
            }
        }
        break;

    case WM_SIZE:
        {
            HWND hList = GetDlgItem(hWnd, IDC_TOC_LIST);
            if (hList)
            {
                RECT rc;
                GetClientRect(hWnd, &rc);
                SetWindowPos(hList, nullptr, 0, 0, rc.right, rc.bottom, SWP_NOZORDER);
            }
        }
        break;

    case WM_COMMAND:
        {
            int wmId = LOWORD(wParam);
            int wmEvent = HIWORD(wParam);

            if (wmId == IDC_TOC_LIST && wmEvent == LBN_DBLCLK)
            {
                HWND hList = (HWND)lParam;
                int sel = (int)SendMessageW(hList, LB_GETCURSEL, 0, 0);
                if (sel != LB_ERR)
                {
                    const auto& chapters = g_novelReader.GetChapters();
                    if (sel >= 0 && sel < (int)chapters.size())
                    {
                        int page = g_novelReader.GetChapterPage(chapters[sel].title);
                        if (page > 0 && g_novelReader.GoToPage(page))
                        {
                            InvalidateRect(g_hMainWnd, nullptr, TRUE);
                        }
                    }
                }
            }
        }
        break;

    default:
        return DefWindowProcW(hWnd, message, wParam, lParam);
    }

    return 0;
}
