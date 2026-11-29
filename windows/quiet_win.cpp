// Quiet for Windows: Win32 window with WebView2 pages.
// Fork by szco of "Search" by Office Commun (MIT). See NOTICE.md and LICENSE.
//
// Like the Linux version: tabs down the left, one address field, the page.
// Pages render with WebView2 (Chromium), the engine Windows ships on Edge.

#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <cctype>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kWindowClass[] = L"QuietMainWindow";
constexpr int kBarHeight = 36;
constexpr int kTabColumnWidth = 200;

enum : int {
  IDC_ADDRESS = 101,
  IDC_TABLIST = 102,
  IDM_NEWTAB = 201,
  IDM_CLOSETAB = 202,
  IDM_FOCUS = 203,
  IDM_RELOAD = 204,
  IDM_BACK = 205,
  IDM_FORWARD = 206,
};

struct Tab {
  int id = 0;
  std::wstring title = L"New tab";
  std::wstring pendingUri;
  ComPtr<ICoreWebView2Controller> controller;
  ComPtr<ICoreWebView2> web;
  EventRegistrationToken titleToken{};
  EventRegistrationToken sourceToken{};
};

struct App {
  HWND window = nullptr;
  HWND address = nullptr;
  HWND tabList = nullptr;
  HACCEL accel = nullptr;
  ComPtr<ICoreWebView2Environment> env;
  std::vector<std::unique_ptr<Tab>> tabs;
  Tab* current = nullptr;
  int nextId = 1;
};

App g_app;

// Find a tab by id. Callbacks use ids, not pointers, so a late callback
// for a closed tab finds nothing and does nothing.
Tab* FindTab(int id) {
  for (auto& t : g_app.tabs) {
    if (t->id == id) return t.get();
  }
  return nullptr;
}

int IndexOf(const Tab* tab) {
  for (size_t i = 0; i < g_app.tabs.size(); ++i) {
    if (g_app.tabs[i].get() == tab) return static_cast<int>(i);
  }
  return -1;
}

std::wstring PercentEncode(const std::wstring& text) {
  int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
  std::string utf8(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), utf8.data(), n, nullptr, nullptr);
  std::string out;
  for (unsigned char c : utf8) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      char buf[4];
      std::snprintf(buf, sizeof buf, "%%%02X", c);
      out += buf;
    }
  }
  return std::wstring(out.begin(), out.end());
}

// Turn what was typed into a URL, or a DuckDuckGo search if it isn't one.
std::wstring ToUri(const std::wstring& typed) {
  size_t start = typed.find_first_not_of(L' ');
  if (start == std::wstring::npos) return L"";
  std::wstring text = typed.substr(start);
  if (text.find(L"://") != std::wstring::npos || text.rfind(L"about:", 0) == 0) return text;
  if (text.find(L' ') == std::wstring::npos && text.find(L'.') != std::wstring::npos) {
    return L"https://" + text;
  }
  return L"https://duckduckgo.com/?q=" + PercentEncode(text);
}

void SetAddressText(const std::wstring& text) {
  SetWindowTextW(g_app.address, text.c_str());
}

void RefreshListItem(const Tab* tab) {
  int index = IndexOf(tab);
  if (index < 0) return;
  SendMessageW(g_app.tabList, LB_DELETESTRING, index, 0);
  SendMessageW(g_app.tabList, LB_INSERTSTRING, index, (LPARAM)tab->title.c_str());
  if (g_app.current == tab) SendMessageW(g_app.tabList, LB_SETCURSEL, index, 0);
}

void Layout() {
  if (!g_app.window) return;
  RECT rc;
  GetClientRect(g_app.window, &rc);
  int width = rc.right - rc.left;
  int height = rc.bottom - rc.top;

  MoveWindow(g_app.address, 8, 4, width - 16, kBarHeight - 8, TRUE);
  MoveWindow(g_app.tabList, 0, kBarHeight, kTabColumnWidth, height - kBarHeight, TRUE);

  RECT content{kTabColumnWidth, kBarHeight, width, height};
  for (auto& t : g_app.tabs) {
    if (t->controller) t->controller->put_Bounds(content);
  }
}

void ShowOnly(Tab* visible) {
  for (auto& t : g_app.tabs) {
    if (t->controller) t->controller->put_IsVisible(t.get() == visible ? TRUE : FALSE);
  }
}

void SelectTab(Tab* tab) {
  g_app.current = tab;
  int index = IndexOf(tab);
  if (index >= 0) SendMessageW(g_app.tabList, LB_SETCURSEL, index, 0);
  ShowOnly(tab);
  if (tab && tab->web) {
    LPWSTR source = nullptr;
    if (SUCCEEDED(tab->web->get_Source(&source)) && source) {
      SetAddressText(source);
      CoTaskMemFree(source);
    }
  } else {
    SetAddressText(L"");
  }
}

void RegisterTabEvents(Tab* tab) {
  const int id = tab->id;

  tab->web->add_DocumentTitleChanged(
      Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
          [id](ICoreWebView2* sender, IUnknown*) -> HRESULT {
            LPWSTR title = nullptr;
            sender->get_DocumentTitle(&title);
            if (Tab* t = FindTab(id)) {
              t->title = (title && *title) ? title : L"New tab";
              RefreshListItem(t);
            }
            CoTaskMemFree(title);
            return S_OK;
          }).Get(),
      &tab->titleToken);

  tab->web->add_SourceChanged(
      Callback<ICoreWebView2SourceChangedEventHandler>(
          [id](ICoreWebView2* sender, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
            if (Tab* t = FindTab(id)) {
              if (t == g_app.current) {
                LPWSTR source = nullptr;
                if (SUCCEEDED(sender->get_Source(&source)) && source) {
                  SetAddressText(source);
                  CoTaskMemFree(source);
                }
              }
            }
            return S_OK;
          }).Get(),
      &tab->sourceToken);
}

void NewTab(const std::wstring& uri) {
  if (!g_app.env) return;

  auto owned = std::make_unique<Tab>();
  owned->id = g_app.nextId++;
  owned->pendingUri = uri.empty() ? L"about:blank" : uri;
  const int id = owned->id;
  g_app.tabs.push_back(std::move(owned));

  Tab* tab = g_app.tabs.back().get();
  SendMessageW(g_app.tabList, LB_ADDSTRING, 0, (LPARAM)tab->title.c_str());
  SelectTab(tab);

  g_app.env->CreateCoreWebView2Controller(
      g_app.window,
      Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
          [id](HRESULT hr, ICoreWebView2Controller* controller) -> HRESULT {
            Tab* t = FindTab(id);
            if (!t || FAILED(hr) || !controller) return S_OK;
            t->controller = controller;
            controller->get_CoreWebView2(&t->web);
            RECT rc;
            GetClientRect(g_app.window, &rc);
            RECT content{kTabColumnWidth, kBarHeight, rc.right, rc.bottom};
            controller->put_Bounds(content);
            RegisterTabEvents(t);
            t->web->Navigate(t->pendingUri.c_str());
            ShowOnly(g_app.current);
            return S_OK;
          }).Get());
}

void CloseCurrentTab() {
  if (g_app.tabs.size() <= 1 || !g_app.current) return;
  int index = IndexOf(g_app.current);
  if (index < 0) return;

  Tab* doomed = g_app.current;
  if (doomed->controller) doomed->controller->Close();
  SendMessageW(g_app.tabList, LB_DELETESTRING, index, 0);
  g_app.tabs.erase(g_app.tabs.begin() + index);

  int next = index < (int)g_app.tabs.size() ? index : index - 1;
  SelectTab(g_app.tabs[next].get());
}

void NavigateCurrent(const std::wstring& uri) {
  if (g_app.current && g_app.current->web && !uri.empty()) {
    g_app.current->web->Navigate(uri.c_str());
  }
}

LRESULT CALLBACK AddressProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                             UINT_PTR, DWORD_PTR) {
  if (msg == WM_KEYDOWN && wParam == VK_RETURN) {
    wchar_t buf[4096];
    GetWindowTextW(hwnd, buf, 4096);
    NavigateCurrent(ToUri(buf));
    return 0;
  }
  return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_SIZE:
      Layout();
      return 0;

    case WM_COMMAND:
      if (LOWORD(wParam) == IDC_TABLIST && HIWORD(wParam) == LBN_SELCHANGE) {
        int index = (int)SendMessageW(g_app.tabList, LB_GETCURSEL, 0, 0);
        if (index >= 0 && index < (int)g_app.tabs.size()) {
          SelectTab(g_app.tabs[index].get());
        }
        return 0;
      }
      switch (LOWORD(wParam)) {
        case IDM_NEWTAB:
          NewTab(L"");
          SetFocus(g_app.address);
          return 0;
        case IDM_CLOSETAB:
          CloseCurrentTab();
          return 0;
        case IDM_FOCUS:
          SetFocus(g_app.address);
          SendMessageW(g_app.address, EM_SETSEL, 0, -1);
          return 0;
        case IDM_RELOAD:
          if (g_app.current && g_app.current->web) g_app.current->web->Reload();
          return 0;
        case IDM_BACK:
          if (g_app.current && g_app.current->web) g_app.current->web->GoBack();
          return 0;
        case IDM_FORWARD:
          if (g_app.current && g_app.current->web) g_app.current->web->GoForward();
          return 0;
      }
      break;

    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void CreateAccelerators() {
  ACCEL table[] = {
      {FCONTROL | FVIRTKEY, 'T', IDM_NEWTAB},
      {FCONTROL | FVIRTKEY, 'W', IDM_CLOSETAB},
      {FCONTROL | FVIRTKEY, 'L', IDM_FOCUS},
      {FVIRTKEY, VK_F5, IDM_RELOAD},
      {FALT | FVIRTKEY, VK_LEFT, IDM_BACK},
      {FALT | FVIRTKEY, VK_RIGHT, IDM_FORWARD},
  };
  g_app.accel = CreateAcceleratorTableW(table, (int)(sizeof table / sizeof table[0]));
}

bool CreateMainWindow(HINSTANCE instance, int show) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof wc;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
  wc.lpszClassName = kWindowClass;
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
  wc.hIconSm = wc.hIcon;
  RegisterClassExW(&wc);

  g_app.window = CreateWindowExW(0, kWindowClass, L"Quiet", WS_OVERLAPPEDWINDOW,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 1100, 720,
                                 nullptr, nullptr, instance, nullptr);
  if (!g_app.window) return false;

  g_app.address = CreateWindowExW(0, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                  0, 0, 0, 0, g_app.window, (HMENU)IDC_ADDRESS, instance, nullptr);
  SetWindowSubclass(g_app.address, AddressProc, 1, 0);

  g_app.tabList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                                  0, 0, 0, 0, g_app.window, (HMENU)IDC_TABLIST, instance, nullptr);

  CreateAccelerators();
  ShowWindow(g_app.window, show);
  return true;
}

// The user-data folder keeps WebView2's cache and cookies under the user's profile.
std::wstring UserDataFolder() {
  wchar_t path[MAX_PATH];
  SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path);
  std::wstring dir = std::wstring(path) + L"\\Quiet";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

void StartWebView() {
  std::wstring dir = UserDataFolder();
  CreateCoreWebView2EnvironmentWithOptions(
      nullptr, dir.c_str(), nullptr,
      Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
          [](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(hr) || !env) {
              MessageBoxW(g_app.window,
                          L"Quiet needs the Microsoft Edge WebView2 Runtime. "
                          L"It ships with Windows 11 and most Windows 10 installs; "
                          L"otherwise install it from Microsoft.",
                          L"Quiet", MB_ICONERROR);
              return hr;
            }
            g_app.env = env;
            NewTab(L"");
            return S_OK;
          }).Get());
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
  INITCOMMONCONTROLSEX icc{sizeof icc, ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);
  HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(co)) return 1;

  if (!CreateMainWindow(instance, show)) return 1;
  StartWebView();

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    if (g_app.accel && TranslateAcceleratorW(g_app.window, g_app.accel, &msg)) continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  CoUninitialize();
  return (int)msg.wParam;
}
