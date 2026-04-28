// mfc_demo.cpp : 定义应用程序的入口点。
//

#include "framework.h"
#include "mfc_demo.h"
#include "NovelReader.h"
#include <commdlg.h>
#include <strsafe.h>
#include <commctrl.h>

#pragma comment(lib, "comctl32.lib")

#define MAX_LOADSTRING 100

HINSTANCE hInst;
WCHAR szTitle[MAX_LOADSTRING];
WCHAR szWindowClass[MAX_LOADSTRING];

HWND g_hMainWnd = nullptr;
HWND g_hTocWnd = nullptr;

ATOM                MyRegisterClass(HINSTANCE hInstance);
BOOL                InitInstance(HINSTANCE, int);
LRESULT CALLBACK    WndProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK    About(HWND, UINT, WPARAM, LPARAM);
void                DrawPageContent(HDC hdc, const RECT& rcClient);
void                UpdateWindowTitle();
void                OpenNovelFile();
void                ShowSettingsDialog();
void                ShowHistoryDialog();
void                ToggleTocWindow();
void                LayoutWindows();

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
                     _In_opt_ HINSTANCE hPrevInstance,
                     _In_ LPWSTR    lpCmdLine,
                     _In_ int       nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    INITCOMMONCONTROLSEX icex;
    icex.dwSize = sizeof(INITCOMMONCONTROLSEX);
    icex.dwICC = ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icex);

    g_novelReader.LoadSettings(L"NovelReader");
    g_novelReader.LoadHistory();

    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_MFCDEMO, szWindowClass, MAX_LOADSTRING);
    MyRegisterClass(hInstance);
    RegisterTocWindowClass(hInstance);

    if (!InitInstance(hInstance, nCmdShow))
    {
        return FALSE;
    }

    HACCEL hAccelTable = LoadAccelerators(hInstance, MAKEINTRESOURCE(IDC_MFCDEMO));

    MSG msg;

    while (GetMessage(&msg, nullptr, 0, 0))
    {
        if (!TranslateAccelerator(msg.hwnd, hAccelTable, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    g_novelReader.SaveSettings(L"NovelReader");

    return (int)msg.wParam;
}

ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEXW);

    wcex.style          = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc    = WndProc;
    wcex.cbClsExtra     = 0;
    wcex.cbWndExtra     = 0;
    wcex.hInstance      = hInstance;
    wcex.hIcon          = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MFCDEMO));
    wcex.hCursor        = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground  = (HBRUSH)(COLOR_WINDOW+1);
    wcex.lpszMenuName   = MAKEINTRESOURCEW(IDC_MFCDEMO);
    wcex.lpszClassName  = szWindowClass;
    wcex.hIconSm        = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_SMALL));

    return RegisterClassExW(&wcex);
}

BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
    hInst = hInstance;

    const auto& settings = g_novelReader.GetSettings();
    int windowWidth = settings.pageWidth + TOC_WIDTH + 40;
    int windowHeight = settings.pageHeight + 120;

    g_hMainWnd = CreateWindowW(szWindowClass, szTitle, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, 0, windowWidth, windowHeight, nullptr, nullptr, hInstance, nullptr);

    if (!g_hMainWnd)
    {
        return FALSE;
    }

    g_hTocWnd = CreateWindowExW(WS_EX_CLIENTEDGE, TOC_WINDOW_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
        0, 0, 0, 0, g_hMainWnd, nullptr, hInstance, nullptr);

    LayoutWindows();

    ShowWindow(g_hMainWnd, nCmdShow);
    UpdateWindow(g_hMainWnd);

    UpdateWindowTitle();

    return TRUE;
}

void LayoutWindows()
{
    if (!g_hMainWnd) return;

    RECT rcClient;
    GetClientRect(g_hMainWnd, &rcClient);

    int statusHeight = 40;
    int tocWidth = g_hTocWnd ? TOC_WIDTH : 0;

    if (g_hTocWnd && IsWindowVisible(g_hTocWnd))
    {
        SetWindowPos(g_hTocWnd, nullptr,
            0, 0, tocWidth, rcClient.bottom - statusHeight,
            SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void UpdateWindowTitle()
{
    if (!g_hMainWnd) return;

    wchar_t title[512];
    if (g_novelReader.IsFileOpen())
    {
        swprintf_s(title, _countof(title),
            L"%s - Novel Reader (Page %d/%d)",
            g_novelReader.GetFileName().c_str(),
            g_novelReader.GetCurrentPage(),
            g_novelReader.GetTotalPages());
    }
    else
    {
        wcscpy_s(title, _countof(title), L"Novel Reader");
    }

    SetWindowTextW(g_hMainWnd, title);
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_COMMAND:
        {
            int wmId = LOWORD(wParam);
            switch (wmId)
            {
            case IDM_OPEN:
                OpenNovelFile();
                break;

            case IDM_SETTINGS:
                ShowSettingsDialog();
                break;

            case IDM_HISTORY:
                ShowHistoryDialog();
                break;

            case IDM_ABOUT:
                DialogBox(hInst, MAKEINTRESOURCE(IDD_ABOUTBOX), hWnd, About);
                break;

            case IDM_EXIT:
                DestroyWindow(hWnd);
                break;

            default:
                return DefWindowProc(hWnd, message, wParam, lParam);
            }
        }
        break;

    case WM_KEYDOWN:
        {
            switch (wParam)
            {
            case VK_RIGHT:
            case VK_DOWN:
            case VK_NEXT:
                if (g_novelReader.NextPage())
                {
                    InvalidateRect(hWnd, nullptr, TRUE);
                    UpdateWindowTitle();
                }
                break;

            case VK_LEFT:
            case VK_UP:
            case VK_PRIOR:
                if (g_novelReader.PrevPage())
                {
                    InvalidateRect(hWnd, nullptr, TRUE);
                    UpdateWindowTitle();
                }
                break;

            case VK_HOME:
                if (g_novelReader.GoToPage(1))
                {
                    InvalidateRect(hWnd, nullptr, TRUE);
                    UpdateWindowTitle();
                }
                break;

            case VK_END:
                if (g_novelReader.GoToPage(g_novelReader.GetTotalPages()))
                {
                    InvalidateRect(hWnd, nullptr, TRUE);
                    UpdateWindowTitle();
                }
                break;
            }
        }
        break;

    case WM_MOUSEWHEEL:
        {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            if (delta < 0)
            {
                if (g_novelReader.NextPage())
                {
                    InvalidateRect(hWnd, nullptr, TRUE);
                    UpdateWindowTitle();
                }
            }
            else
            {
                if (g_novelReader.PrevPage())
                {
                    InvalidateRect(hWnd, nullptr, TRUE);
                    UpdateWindowTitle();
                }
            }
        }
        break;

    case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);

            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            DrawPageContent(hdc, rcClient);

            EndPaint(hWnd, &ps);
        }
        break;

    case WM_SIZE:
        LayoutWindows();
        InvalidateRect(hWnd, nullptr, TRUE);
        break;

    case WM_DESTROY:
        g_novelReader.SaveSettings(L"NovelReader");
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

void DrawPageContent(HDC hdc, const RECT& rcClient)
{
    const auto& settings = g_novelReader.GetSettings();

    int tocWidth = g_hTocWnd && IsWindowVisible(g_hTocWnd) ? TOC_WIDTH : 0;
    int statusHeight = 40;

    RECT rcPage;
    rcPage.left = tocWidth + (rcClient.right - tocWidth - settings.pageWidth) / 2;
    rcPage.top = (rcClient.bottom - statusHeight - settings.pageHeight) / 2;
    rcPage.right = rcPage.left + settings.pageWidth;
    rcPage.bottom = rcPage.top + settings.pageHeight;

    HBRUSH hBgBrush = CreateSolidBrush(settings.bgColor);
    FillRect(hdc, &rcPage, hBgBrush);
    DeleteObject(hBgBrush);

    if (!g_novelReader.IsFileOpen())
    {
        SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
        SetBkMode(hdc, TRANSPARENT);

        HFONT hFont = CreateFontW(24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

        const wchar_t* text = L"Please open a txt file via Menu -> Open";
        SIZE textSize;
        GetTextExtentPoint32W(hdc, text, (int)wcslen(text), &textSize);

        int textX = rcPage.left + (rcPage.right - rcPage.left - textSize.cx) / 2;
        int textY = rcPage.top + (rcPage.bottom - rcPage.top - textSize.cy) / 2;

        TextOutW(hdc, textX, textY, text, (int)wcslen(text));

        SelectObject(hdc, hOldFont);
        DeleteObject(hFont);
        return;
    }

    LOGFONT lf = {0};
    lf.lfHeight = -MulDiv(settings.fontSize, GetDeviceCaps(hdc, LOGPIXELSY), 72);
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    wcscpy_s(lf.lfFaceName, _countof(lf.lfFaceName), settings.fontName.c_str());

    HFONT hFont = CreateFontIndirectW(&lf);
    HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

    SetTextColor(hdc, settings.textColor);
    SetBkMode(hdc, TRANSPARENT);

    RECT rcText = rcPage;
    rcText.left += 20;
    rcText.top += 20;
    rcText.right -= 20;
    rcText.bottom -= 20;

    const std::wstring& content = g_novelReader.GetCurrentPageContent();
    if (!content.empty())
    {
        DrawTextW(hdc, content.c_str(), -1, &rcText, DT_WORDBREAK | DT_EDITCONTROL);
    }

    SelectObject(hdc, hOldFont);
    DeleteObject(hFont);

    RECT rcStatus;
    rcStatus.left = 0;
    rcStatus.top = rcClient.bottom - statusHeight;
    rcStatus.right = rcClient.right;
    rcStatus.bottom = rcClient.bottom;

    HBRUSH hStatusBrush = GetSysColorBrush(COLOR_BTNFACE);
    FillRect(hdc, &rcStatus, hStatusBrush);

    MoveToEx(hdc, 0, rcStatus.top, nullptr);
    LineTo(hdc, rcClient.right, rcStatus.top);

    wchar_t statusText[256];
    swprintf_s(statusText, _countof(statusText),
        L"Page %d / %d    File: %s",
        g_novelReader.GetCurrentPage(),
        g_novelReader.GetTotalPages(),
        g_novelReader.GetFileName().c_str());

    SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
    SetBkMode(hdc, TRANSPARENT);

    HFONT hStatusFont = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    hOldFont = (HFONT)SelectObject(hdc, hStatusFont);

    TextOutW(hdc, 10 + tocWidth, rcStatus.top + 10, statusText, (int)wcslen(statusText));

    SelectObject(hdc, hOldFont);
    DeleteObject(hStatusFont);
}

void OpenNovelFile()
{
    OPENFILENAMEW ofn = {0};
    wchar_t szFile[MAX_PATH] = {0};

    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMainWnd;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;

    if (GetOpenFileNameW(&ofn))
    {
        if (g_novelReader.OpenFile(szFile))
        {
            if (g_hTocWnd)
            {
                HWND hList = GetDlgItem(g_hTocWnd, IDC_TOC_LIST);
                if (hList)
                {
                    SendMessageW(hList, LB_RESETCONTENT, 0, 0);
                    const auto& chapters = g_novelReader.GetChapters();
                    for (size_t i = 0; i < chapters.size(); i++)
                    {
                        SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)chapters[i].title.c_str());
                        SendMessageW(hList, LB_SETITEMDATA, (WPARAM)i, (LPARAM)i);
                    }
                }
            }

            InvalidateRect(g_hMainWnd, nullptr, TRUE);
            UpdateWindowTitle();
        }
        else
        {
            MessageBoxW(g_hMainWnd, L"Cannot open file. Please ensure it is a valid text file.", L"Error", MB_OK | MB_ICONERROR);
        }
    }
}

void ShowSettingsDialog()
{
    ReaderSettings settings = g_novelReader.GetSettings();

    if (DialogBoxParamW(hInst, MAKEINTRESOURCE(IDD_SETTINGS), g_hMainWnd,
        SettingsDlgProc, (LPARAM)&settings) == IDOK)
    {
        g_novelReader.SetSettings(settings);
        g_novelReader.SaveSettings(L"NovelReader");

        RECT rcWindow;
        GetWindowRect(g_hMainWnd, &rcWindow);
        int windowWidth = settings.pageWidth + TOC_WIDTH + 40;
        int windowHeight = settings.pageHeight + 120;
        SetWindowPos(g_hMainWnd, nullptr, rcWindow.left, rcWindow.top,
            windowWidth, windowHeight, SWP_NOZORDER);

        InvalidateRect(g_hMainWnd, nullptr, TRUE);
        UpdateWindowTitle();
    }
}

void ShowHistoryDialog()
{
    const auto& history = g_novelReader.GetHistory();

    if (history.empty())
    {
        MessageBoxW(g_hMainWnd, L"No reading history.", L"Information", MB_OK | MB_ICONINFORMATION);
        return;
    }

    int selectedIndex = -1;

    INT_PTR result = DialogBoxParamW(hInst, MAKEINTRESOURCE(IDD_HISTORY), g_hMainWnd,
        HistoryDlgProc, (LPARAM)&selectedIndex);

    if (result == IDOK && selectedIndex >= 0)
    {
        if (g_novelReader.OpenFromHistory(selectedIndex))
        {
            if (g_hTocWnd)
            {
                HWND hList = GetDlgItem(g_hTocWnd, IDC_TOC_LIST);
                if (hList)
                {
                    SendMessageW(hList, LB_RESETCONTENT, 0, 0);
                    const auto& chapters = g_novelReader.GetChapters();
                    for (size_t i = 0; i < chapters.size(); i++)
                    {
                        SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)chapters[i].title.c_str());
                        SendMessageW(hList, LB_SETITEMDATA, (WPARAM)i, (LPARAM)i);
                    }
                }
            }

            InvalidateRect(g_hMainWnd, nullptr, TRUE);
            UpdateWindowTitle();
        }
        else
        {
            MessageBoxW(g_hMainWnd, L"Cannot open file. The file may have been moved or deleted.", L"Error", MB_OK | MB_ICONERROR);
        }
    }
}

INT_PTR CALLBACK About(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(lParam);
    switch (message)
    {
    case WM_INITDIALOG:
        return (INT_PTR)TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, LOWORD(wParam));
            return (INT_PTR)TRUE;
        }
        break;
    }
    return (INT_PTR)FALSE;
}
