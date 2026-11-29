// Quiet for Windows: Win32 window with WebView2 pages.
// Fork by szco of "Search" by Office Commun (MIT). See NOTICE.md and LICENSE.
//
// Like the Linux version: tabs down the left, one address field, the page.
// Pages render with WebView2 (Chromium), the engine Windows ships on Edge.
// No telemetry, no extension binaries: blocking uses WebResourceRequested and
// cosmetic/user scripts use AddScriptToExecuteOnDocumentCreated.

#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <dwmapi.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <ctime>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdi32.lib")

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kWindowClass[] = L"QuietMainWindow";
constexpr wchar_t kListClass[] = L"QuietListDialog";
constexpr wchar_t kSettingsClass[] = L"QuietSettingsDialog";
constexpr int kFindHeight = 28;

const wchar_t* kIntroText =
    L"Pick a few defaults; change them later with Ctrl+,.\n"
    L"Ctrl+T new tab, Ctrl+W close, Ctrl+Shift+T reopen, Ctrl+L or Alt+D address\n"
    L"Ctrl+R or F5 reload, Alt+Left/Right back and forward, Ctrl+F find\n"
    L"Ctrl+D bookmark, Ctrl+H history, Ctrl+Shift+B bookmarks, Ctrl+J downloads\n"
    L"Ctrl+Shift+R reading mode, Ctrl+Shift+H hide element, Ctrl+Shift+S split view\n"
    L"Ctrl+Tab recent tab, Ctrl+Shift+C copy URL, Ctrl+Shift+V paste and go\n"
    L"Search shortcuts: !w Wikipedia, !yt YouTube, !gh GitHub. Add your own in bangs.tsv.\n";

enum : int {
  IDC_ADDRESS = 101,
  IDC_TABLIST = 102,
  IDC_FIND = 103,
  IDM_NEWTAB = 201,
  IDM_CLOSETAB,
  IDM_FOCUS,
  IDM_RELOAD,
  IDM_BACK,
  IDM_FORWARD,
  IDM_REOPEN,
  IDM_FIND,
  IDM_BOOKMARK,
  IDM_HISTORY,
  IDM_BOOKMARKS,
  IDM_DOWNLOADS,
  IDM_READING,
  IDM_HIDE,
  IDM_SPLIT,
  IDM_SETTINGS,
  IDM_NEXTTAB,
  IDM_COPYURL,
  IDM_PASTEGO,
  IDC_LIST = 501,
  IDC_COMBO = 601,
  IDC_CUSTOM = 602,
  IDC_HOME = 603,
  IDC_BLOCK = 604,
  IDC_HTTPSFIRST = 605,
  IDC_CROSSSITE = 606,
  IDC_RESTORE = 607,
  IDC_UPDATEFILTERS = 608,
  IDC_CHECKNOW = 609,
  IDC_THEME = 610,
  IDC_ACCENT = 611,
  IDC_COMPACT = 612,
  IDC_SIDEBAR = 613,
  IDC_SIDEBARWIDTH = 614,
  IDC_CORNERS = 615,
};

struct Config {
  std::wstring search = L"ddg";
  std::wstring home = L"about:blank";
  std::wstring theme = L"dark";
  std::wstring accent = L"blue";
  std::wstring sidebar = L"left";
  int sidebarWidth = 180;
  int corners = 10;
  bool compact = true;
  bool block = true;
  bool httpsfirst = true;
  bool crosssite = true;
  bool restore = true;
  bool updatefilters = true;
  bool introDone = false;
};

struct Allow {
  std::wstring host;
  std::wstring prefix;
};

struct Tab {
  int id = 0;
  std::wstring title = L"New tab";
  std::wstring pendingUri;
  std::wstring url;
  std::wstring scriptId;
  std::wstring findTerm;
  ComPtr<ICoreWebView2Controller> controller;
  ComPtr<ICoreWebView2> web;
  ComPtr<ICoreWebView2Find> find;
  EventRegistrationToken titleToken{};
  EventRegistrationToken sourceToken{};
  EventRegistrationToken navToken{};
  EventRegistrationToken resToken{};
  EventRegistrationToken downToken{};
};

struct App {
  HWND window = nullptr;
  HWND address = nullptr;
  HWND tabList = nullptr;
  HWND find = nullptr;
  HACCEL accel = nullptr;
  ComPtr<ICoreWebView2Environment> env;
  std::vector<std::unique_ptr<Tab>> tabs;
  std::vector<Tab*> mru;
  std::unordered_map<std::wstring, std::wstring> bangs;
  Tab* current = nullptr;
  std::vector<std::wstring> closed;
  int nextId = 1;
  int secondId = 0;
  bool split = false;
  bool findVisible = false;
  HWND dialog = nullptr;
  bool intro = false;
  std::vector<std::wstring> listLines;
  std::wstring picked;
  bool pickUrl = false;
  Config dlgCfg;
};

App g_app;
Config g_cfg;
std::unordered_set<std::wstring> g_hosts;
std::vector<Allow> g_allow;
std::wstring g_injected;
std::wstring g_findTerm;

COLORREF AccentColor() {
  if (g_cfg.accent == L"purple") return RGB(139, 92, 246);
  if (g_cfg.accent == L"green") return RGB(22, 163, 74);
  if (g_cfg.accent == L"orange") return RGB(249, 115, 22);
  if (g_cfg.accent == L"pink") return RGB(236, 72, 153);
  return RGB(52, 104, 255);
}

void ApplyWindowTheme(HWND hwnd) {
  if (!hwnd) return;
  BOOL dark = g_cfg.theme == L"dark";
  COLORREF accent = AccentColor();
  DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
  DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &accent, sizeof accent);
  int cornerPref = g_cfg.corners > 0 ? 2 : 1;  // DWMWCP_ROUND : DWMWCP_DONOTROUND
  DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof cornerPref);
  RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void ApplyTheme() {
  ApplyWindowTheme(g_app.window);
  ApplyWindowTheme(g_app.dialog);
}

int BarHeight() { return g_cfg.compact ? 30 : 36; }
int TabWidth() {
  int width = g_cfg.sidebarWidth;
  if (width < 120) width = 120;
  if (width > 360) width = 360;
  return width;
}

int ClampInt(const std::wstring& value, int fallback, int lo, int hi) {
  try {
    long n = std::stol(value);
    if (n < lo) return lo;
    if (n > hi) return hi;
    return (int)n;
  } catch (...) {
    return fallback;
  }
}

// ---------------------------------------------------------------- utilities

std::wstring ConfigDir() {
  static std::wstring dir;
  if (!dir.empty()) return dir;
  wchar_t path[MAX_PATH];
  SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path);
  dir = std::wstring(path) + L"\\Quiet";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

std::wstring ConfigPath(const wchar_t* name) { return ConfigDir() + L"\\" + name; }

std::string WToU8(const std::wstring& text) {
  int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), out.data(), n, nullptr, nullptr);
  return out;
}

std::wstring U8ToW(const std::string& text) {
  int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0);
  std::wstring out(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), out.data(), n);
  return out;
}

std::string ReadFileU8(const wchar_t* name) {
  FILE* f = _wfopen(ConfigPath(name).c_str(), L"rb");
  if (!f) return {};
  std::string data;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) data.append(buf, n);
  fclose(f);
  return data;
}

void WriteFileU8(const wchar_t* name, const std::string& data, bool append = false) {
  FILE* f = _wfopen(ConfigPath(name).c_str(), append ? L"ab" : L"wb");
  if (!f) return;
  if (!data.empty()) fwrite(data.data(), 1, data.size(), f);
  fclose(f);
}

std::vector<std::wstring> ReadLines(const wchar_t* name) {
  std::wstring text = U8ToW(ReadFileU8(name));
  std::vector<std::wstring> lines;
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find(L'\n', start);
    if (end == std::wstring::npos) end = text.size();
    std::wstring line = text.substr(start, end - start);
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    if (!line.empty()) lines.push_back(line);
    if (end == text.size()) break;
    start = end + 1;
  }
  return lines;
}

void WriteLines(const wchar_t* name, const std::vector<std::wstring>& lines) {
  std::string data;
  for (const auto& line : lines) data += WToU8(line) + "\n";
  WriteFileU8(name, data);
}

std::wstring Lower(std::wstring s) {
  for (wchar_t& c : s) c = (wchar_t)std::towlower(c);
  return s;
}

std::wstring Trim(const std::wstring& s) {
  size_t a = s.find_first_not_of(L" \t");
  if (a == std::wstring::npos) return L"";
  size_t b = s.find_last_not_of(L" \t");
  return s.substr(a, b - a + 1);
}

std::wstring Sanitize(const std::wstring& s) {
  std::wstring out;
  for (wchar_t c : s) out += (c == L'\t' || c == L'\r' || c == L'\n') ? L' ' : c;
  return out;
}

void SplitUri(const std::wstring& uri, std::wstring& host, std::wstring& path) {
  size_t scheme = uri.find(L"://");
  size_t begin = scheme == std::wstring::npos ? 0 : scheme + 3;
  size_t end = uri.find_first_of(L"/?#", begin);
  host = uri.substr(begin, end == std::wstring::npos ? std::wstring::npos : end - begin);
  size_t slash = uri.find(L'/', begin);
  size_t query = uri.find_first_of(L"?#", begin);
  if (slash == std::wstring::npos || (query != std::wstring::npos && query < slash)) {
    path = L"/";
  } else {
    path = uri.substr(slash, query == std::wstring::npos ? std::wstring::npos : query - slash);
  }
}

std::wstring UrlOf(const std::wstring& line) {
  size_t tab = line.rfind(L'\t');
  return tab == std::wstring::npos ? line : line.substr(tab + 1);
}

void AppendTsv(const wchar_t* name, const std::wstring& title, const std::wstring& url) {
  if (url.empty()) return;
  WriteFileU8(name, WToU8(Sanitize(title) + L"\t" + Sanitize(url)) + "\n", true);
}

std::wstring JsEscape(const std::wstring& s) {
  std::wstring out;
  for (wchar_t c : s) {
    if (c == L'\\') out += L"\\\\";
    else if (c == L'\'') out += L"\\'";
    else if (c == L'\n') out += L"\\n";
    else if (c == L'\r') out += L"\\r";
    else out += c;
  }
  return out;
}

std::wstring JsStr(const std::wstring& s) { return L"'" + JsEscape(s) + L"'"; }

Tab* FindTab(int id) {
  for (auto& t : g_app.tabs) if (t->id == id) return t.get();
  return nullptr;
}

int IndexOf(const Tab* tab) {
  for (size_t i = 0; i < g_app.tabs.size(); ++i) {
    if (g_app.tabs[i].get() == tab) return (int)i;
  }
  return -1;
}

Tab* SecondTab() {
  Tab* second = FindTab(g_app.secondId);
  return (second && second != g_app.current) ? second : nullptr;
}

// -------------------------------------------------------- config and search

std::wstring SearchTemplate(const std::wstring& value) {
  if (value == L"google") return L"https://www.google.com/search?q={q}";
  if (value == L"ddg") return L"https://duckduckgo.com/?q={q}";
  if (value == L"bing") return L"https://www.bing.com/search?q={q}";
  if (value == L"brave") return L"https://search.brave.com/search?q={q}";
  return value;
}

void LoadBangs() {
  static const wchar_t* kBuiltin[][2] = {
      {L"w", L"https://en.wikipedia.org/w/index.php?search={q}"},
      {L"yt", L"https://www.youtube.com/results?search_query={q}"},
      {L"g", L"https://www.google.com/search?q={q}"},
      {L"ddg", L"https://duckduckgo.com/?q={q}"},
      {L"gh", L"https://github.com/search?q={q}"},
      {L"r", L"https://www.reddit.com/search?q={q}"},
      {L"a", L"https://www.amazon.com/s?k={q}"},
      {L"imdb", L"https://www.imdb.com/find?q={q}"},
      {L"maps", L"https://www.google.com/maps/search/{q}"},
      {L"tr", L"https://translate.google.com/?text={q}"},
  };
  for (const auto& b : kBuiltin) g_app.bangs[b[0]] = b[1];
  for (const auto& line : ReadLines(L"bangs.tsv")) {
    size_t tab = line.find(L'\t');
    if (tab == std::wstring::npos) continue;
    std::wstring key = line.substr(0, tab), tmpl = line.substr(tab + 1);
    if (!key.empty() && tmpl.find(L"{q}") != std::wstring::npos) g_app.bangs[key] = tmpl;
  }
}

void LoadConfig() {
  g_cfg = Config{};
  for (const auto& line : ReadLines(L"quiet.cfg")) {
    size_t eq = line.find(L'=');
    if (eq == std::wstring::npos) continue;
    std::wstring key = Trim(line.substr(0, eq));
    std::wstring value = Trim(line.substr(eq + 1));
    if (key == L"search") g_cfg.search = value.empty() ? L"ddg" : value;
    else if (key == L"home") g_cfg.home = value;
    else if (key == L"theme" && (value == L"dark" || value == L"light")) g_cfg.theme = value;
    else if (key == L"accent" && (value == L"blue" || value == L"purple" ||
             value == L"green" || value == L"orange" || value == L"pink")) g_cfg.accent = value;
    else if (key == L"sidebar" && (value == L"left" || value == L"right")) g_cfg.sidebar = value;
    else if (key == L"sidebarwidth") g_cfg.sidebarWidth = ClampInt(value, g_cfg.sidebarWidth, 120, 360);
    else if (key == L"corners") g_cfg.corners = ClampInt(value, g_cfg.corners, 0, 24);
    else if (key == L"compact") g_cfg.compact = value == L"1" || Lower(value) == L"true";
    else if (key == L"block") g_cfg.block = value == L"1" || Lower(value) == L"true";
    else if (key == L"httpsfirst") g_cfg.httpsfirst = value == L"1" || Lower(value) == L"true";
    else if (key == L"crosssite") g_cfg.crosssite = value == L"1" || Lower(value) == L"true";
    else if (key == L"restore") g_cfg.restore = value == L"1" || Lower(value) == L"true";
    else if (key == L"updatefilters") g_cfg.updatefilters = value == L"1" || Lower(value) == L"true";
    else if (key == L"intro") g_cfg.introDone = value == L"1" || Lower(value) == L"true";
  }
  if (g_cfg.home.empty()) g_cfg.home = L"about:blank";
}

void SaveConfig() {
  std::vector<std::wstring> lines = {
      L"search=" + g_cfg.search,
      L"home=" + g_cfg.home,
      L"theme=" + g_cfg.theme,
      L"accent=" + g_cfg.accent,
      L"sidebar=" + g_cfg.sidebar,
      L"sidebarwidth=" + std::to_wstring(g_cfg.sidebarWidth),
      L"corners=" + std::to_wstring(g_cfg.corners),
      std::wstring(L"compact=") + (g_cfg.compact ? L"1" : L"0"),
      std::wstring(L"block=") + (g_cfg.block ? L"1" : L"0"),
      std::wstring(L"httpsfirst=") + (g_cfg.httpsfirst ? L"1" : L"0"),
      std::wstring(L"crosssite=") + (g_cfg.crosssite ? L"1" : L"0"),
      std::wstring(L"restore=") + (g_cfg.restore ? L"1" : L"0"),
      std::wstring(L"updatefilters=") + (g_cfg.updatefilters ? L"1" : L"0"),
      std::wstring(L"intro=") + (g_cfg.introDone ? L"1" : L"0"),
  };
  WriteLines(L"quiet.cfg", lines);
}

std::wstring PercentEncode(const std::wstring& text) {
  std::string utf8 = WToU8(text);
  std::string out;
  for (unsigned char c : utf8) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      char buf[4];
      std::snprintf(buf, sizeof buf, "%%%02X", c);
      out += buf;
    }
  }
  return U8ToW(out);
}

std::wstring SearchUrl(const std::wstring& typed) {
  std::wstring t = SearchTemplate(g_cfg.search);
  std::wstring q = PercentEncode(typed);
  size_t pos = t.find(L"{q}");
  if (pos != std::wstring::npos) {
    t.replace(pos, 3, q);
    return t;
  }
  return t + (t.find(L'?') == std::wstring::npos ? L"?q=" : L"&q=") + q;
}

std::wstring ToUri(const std::wstring& typed) {
  size_t start = typed.find_first_not_of(L' ');
  if (start == std::wstring::npos) return L"";
  std::wstring text = typed.substr(start);
  if (text.find(L"://") != std::wstring::npos || text.rfind(L"about:", 0) == 0 ||
      text.rfind(L"data:", 0) == 0) return text;
  if (text[0] == L'!') {
    size_t sp = text.find(L' ');
    if (sp != std::wstring::npos) {
      auto it = g_app.bangs.find(text.substr(1, sp - 1));
      if (it != g_app.bangs.end()) {
        std::wstring t = it->second, q = PercentEncode(text.substr(sp + 1));
        size_t pos = t.find(L"{q}");
        if (pos != std::wstring::npos) { t.replace(pos, 3, q); return t; }
      }
    }
  }
  bool local = text.rfind(L"localhost", 0) == 0 &&
               (text.size() == 9 || text[9] == L':' || text[9] == L'/');
  if (text.find(L' ') == std::wstring::npos && (text.find(L'.') != std::wstring::npos || local)) {
    return (g_cfg.httpsfirst ? L"https://" : L"http://") + text;
  }
  return SearchUrl(text);
}

// -------------------------------------------------------------- blocker data

// Shipped snapshot of the generated host list (uAssets, EasyPrivacy,
// Privacy Badger). A verified daily download replaces it with the full list.
const wchar_t* kEmbeddedFilters = LR"FILTERS(
click.transactional.agoda.com
wattpad.com
email-analytics.meetup.com
myanimelist.net
rd.remove.bg
mg.mail.notion.so
link.nzz.ch
voz.vn
delighted.com
snl.patch.com
link.patch.com
pianoencyclopedia.com
tlr.stripocdn.email
avforums.com
sahibinden.com
r.mail.wowvegas.com
hubspotlinks.com
hubspotlinksstarter.com
hubspotemail.net
cineplex.de
cloudns.net
washingtonpost.com
ondemandmsg.sbs.com.au
buyandship.com.sg
convertkit-mail.com
topuniversities.com
mail.adobe.com
dropbox.com
google.com
twoo.com
communications.yahoo.com
comms.yahoo.net
tes.com
mail.odysee.com
digital-eliteboard.com
franzis.de
youtube.com
helpscout.net
sparkpostmail2.com
inoreader.com
softorbits.com
hippovideo.co
static.adsugar.ch
ecmweb.com
newsletter.adnz.co
maillist-manage.net
k-trk.com
netline.com
tracker.bannerflow.com
rs6.net
t.en25.com
mail.beehiiv.com
emltrk.com
bloomreach.co
cmail19.com
mail.lbry.com
co.in
amazonaws.com
beacon.min.js
eloqua.js
file-downloads.outbound-links.js
gatracking.js
hash.outbound-links.js
outbound-links.file-downloads.js
outbound-links.tagged-events.js
pageview-props.js
pageview-props.tagged-events.js
revenue.tagged-events.js
skimlinks.js
tagged-events.outbound-links.js
tagged-events.revenue.js
v4.analytics
acemlna.com
acemlnb.com
alcmpn.com
animatebookstore.com
aozorabank.co.jp
app.returnpath.net
aveda.com
awstrack.me
backblaze.com
backcountry.com
bahn.de
benchurl.com
bhphotovideo.com
birdsend.net
bluekai.com
bmetrack.com
bosch-homecomfort.com
cmail20.com
crsend.com
ct.sendgrid.net
cuenote.jp
delivery-status.com
demdex.net
doctolib.de
doubleclick.net
duolingo.com
efeedbacktrk.com
elaine-asp.de
emlfiles4.com
epicgames.com
eurowings.com
eventim.de
everestengagement.com
eviq.org.au
exponea.com
facebook.com
fiverr.com
flipboard.com
getblueshift.com
getsendmail.com
goodwell18.com
google-analytics.com
gruene.de
hilton.com
hootsuite.com
imgur.com
info.kansaimiraibank.co.jp
informz.net
innologica.com
intercom-mail.com
inxmail-commerce.com
inxserver.com
keap-link003.com
keap-link004.com
keap-link005.com
keap-link006.com
keap-link007.com
keap-link008.com
keap-link009.com
keap-link010.com
keap-link011.com
keap-link012.com
keap-link013.com
keap-link014.com
keap-link015.com
keap-link016.com
kijiji.ca
klclick.com
klclick1.com
lassuranceretraite.fr
list-manage.com
mailbutler.io
mailgun.patreon.com
maillist-manage.com
members.babbel.com
mgmailer.binance.com
microsoft.com
mightyape.co.nz
mjt.lu
mkt2684.com
mkt51.net
mozilla.org
na1.hs-sales-engage.com
na1.hubspotlinks.com
ne16.com
netcologne.de
nordvpn.com
oculus.com
online.costco.com
personaclick.com
pledgebox.com
pstmrk.it
publish0x.com
qualtrics.com
quora.com
recolution.de
redsift.com
revolut.com
s-pt.jp
samsung.net
secureserver.net
sendcloud.net
sendemail.gate.io
sendibm1.com
sendibt2.com
sendibt3.com
simplicitycrm.com
smartrmail.co
smtp.net
southwest.com
sp1-brevo.net
sparkpostmail.com
sparkpostmail1.com
spmailtechnol.com
spmailtechnolo.com
spreadshirt.net
starbucks.com
substack.com
substackcdn.com
telekom-dienste.de
theatlantic.com
titus.de
tourlane.com
tradewhy.cn
travelperk.com
travis-ci.com
tripadvisor.com
useinsider.com
vzbv.de
warehousefashion.com
webex.com
wix.com
zalando.com
zippingcare.com
img.promio-connect.com
omni.soundestlink.com
1.1.1.l80.js
n.2.1.js
n.2.1.l50.js
n.2.1.l60.js
00px.net
03d1265eb7.com
094kk.com
0c5351790d.com
0cf.io
123apps.com
143flix.com
163.com
)FILTERS";

const wchar_t* kManifestUrl = L"https://raw.githubusercontent.com/1szco1/quiet-browser/main/filters/manifest.json";
const wchar_t* kFiltersUrl = L"https://raw.githubusercontent.com/1szco1/quiet-browser/main/filters/filters.txt";
const size_t kMaxFilterBytes = 1024 * 1024;

bool HostMatch(const std::wstring& host, const std::wstring& domain) {
  if (domain.empty()) return false;
  if (host == domain) return true;
  return host.size() > domain.size() &&
         host.compare(host.size() - domain.size(), domain.size(), domain) == 0 &&
         host[host.size() - domain.size() - 1] == L'.';
}

void ParseHostRule(const std::wstring& line) {
  std::wstring host = Lower(Trim(line));
  while (!host.empty() && host.front() == L'.') host.erase(host.begin());
  if (!host.empty() && host[0] != L'!' && host.find_first_of(L"/:#*?@") == std::wstring::npos) {
    g_hosts.insert(host);
  }
}

void ParseHostList(const std::wstring& text) {
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find(L'\n', start);
    if (end == std::wstring::npos) end = text.size();
    ParseHostRule(text.substr(start, end - start));
    if (end == text.size()) break;
    start = end + 1;
  }
}

bool IsAllowed(const std::wstring& host, const std::wstring& path) {
  for (const auto& a : g_allow) {
    if (HostMatch(host, a.host) && (a.prefix.empty() || path.rfind(a.prefix, 0) == 0)) return true;
  }
  return false;
}

bool ShouldBlock(const std::wstring& uri, const std::wstring& pageUrl) {
  if (!g_cfg.block) return false;
  std::wstring host, path, pageHost, pagePath;
  SplitUri(uri, host, path);
  SplitUri(pageUrl, pageHost, pagePath);
  host = Lower(host);
  path = Lower(path);
  pageHost = Lower(pageHost);
  pagePath = Lower(pagePath);
  if (IsAllowed(host, path) || IsAllowed(pageHost, pagePath)) return false;
  size_t dot = 0;
  while (dot < host.size()) {
    if (g_hosts.count(host.substr(dot))) return true;
    size_t next = host.find(L'.', dot);
    if (next == std::wstring::npos) break;
    dot = next + 1;
  }
  return false;
}

void BuildInjected() { g_injected = Trim(U8ToW(ReadFileU8(L"scripts.js"))); }

void LoadRules() {
  g_hosts.clear();
  g_allow.clear();
  std::string cached = ReadFileU8(L"filters.txt");
  if (cached.empty()) ParseHostList(kEmbeddedFilters);
  else ParseHostList(U8ToW(cached));
  for (const auto& line : ReadLines(L"rules.txt")) ParseHostRule(line);
  for (const auto& line : ReadLines(L"allow.tsv")) {
    size_t tab = line.find(L'\t');
    Allow a;
    a.host = Lower(tab == std::wstring::npos ? line : line.substr(0, tab));
    a.prefix = (tab == std::wstring::npos || tab + 1 >= line.size()) ? L"" : Lower(line.substr(tab + 1));
    if (!a.host.empty()) g_allow.push_back(a);
  }
  BuildInjected();
}

// ---------------------------------------------------------- filter updates

bool FetchHttps(const wchar_t* url, std::string& out) {
  HINTERNET session = nullptr, connect = nullptr, request = nullptr;
  bool ok = false, tooLarge = false;
  do {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof parts;
    parts.dwHostNameLength = 1;
    parts.dwUrlPathLength = 1;
    if (!WinHttpCrackUrl(url, 0, 0, &parts)) break;
    std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    session = WinHttpOpen(L"Quiet", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) break;
    WinHttpSetTimeouts(session, 5000, 5000, 10000, 10000);
    connect = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    if (!connect) break;
    request = WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr,
                                 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                 parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!request || !WinHttpSendRequest(request, WINHTTP_NO_REQUEST_DATA, 0, 0, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, nullptr)) break;
    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != 200) break;
    char buf[8192];
    DWORD read = 0;
    out.clear();
    while (WinHttpReadData(request, buf, sizeof buf, &read) && read) {
      if (out.size() + read > kMaxFilterBytes) { tooLarge = true; break; }
      out.append(buf, read);
    }
    if (tooLarge) { out.clear(); break; }
    ok = true;
  } while (false);
  if (request) WinHttpCloseHandle(request);
  if (connect) WinHttpCloseHandle(connect);
  if (session) WinHttpCloseHandle(session);
  return ok;
}

std::string Sha256Hex(const std::string& data) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  std::string out;
  if (FAILED(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) return out;
  DWORD hashSize = 0, objectSize = 0, written = 0;
  if (FAILED(BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashSize, sizeof hashSize, &written, 0)) ||
      FAILED(BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objectSize, sizeof objectSize, &written, 0))) {
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
  }
  std::vector<BYTE> object(objectSize), digest(hashSize);
  if (SUCCEEDED(BCryptCreateHash(alg, &hash, object.data(), objectSize, nullptr, 0, 0))) {
    BCryptHashData(hash, (PUCHAR)data.data(), (ULONG)data.size(), 0);
    if (SUCCEEDED(BCryptFinishHash(hash, digest.data(), hashSize, 0))) {
      const char* hex = "0123456789abcdef";
      for (BYTE b : digest) { out += hex[b >> 4]; out += hex[b & 15]; }
    }
    BCryptDestroyHash(hash);
  }
  BCryptCloseAlgorithmProvider(alg, 0);
  return out;
}

std::string ManifestSha(const std::string& json) {
  size_t p = json.find("\"sha256\"");
  if (p == std::string::npos) return {};
  p = json.find(':', p);
  if (p == std::string::npos) return {};
  p = json.find('"', p);
  if (p == std::string::npos) return {};
  ++p;
  if (json.size() - p < 64) return {};
  for (size_t i = 0; i < 64; ++i) {
    if (!std::isxdigit((unsigned char)json[p + i])) return {};
  }
  return json.substr(p, 64);
}

bool FiltersFresh() {
  WIN32_FILE_ATTRIBUTE_DATA data{};
  if (!GetFileAttributesExW(ConfigPath(L"filters.txt").c_str(), GetFileExInfoStandard, &data)) return false;
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  ULARGE_INTEGER last{}, current{};
  last.LowPart = data.ftLastWriteTime.dwLowDateTime;
  last.HighPart = data.ftLastWriteTime.dwHighDateTime;
  current.LowPart = now.dwLowDateTime;
  current.HighPart = now.dwHighDateTime;
  return current.QuadPart > last.QuadPart &&
         current.QuadPart - last.QuadPart < 24ULL * 60 * 60 * 10000000ULL;
}

enum class FilterUpdate { Updated, Unchanged, Failed };

FilterUpdate UpdateFilters(bool force) {
  if (!force && (!g_cfg.updatefilters || FiltersFresh())) return FilterUpdate::Unchanged;
  std::string manifest;
  if (!FetchHttps(kManifestUrl, manifest)) return FilterUpdate::Failed;
  std::string expected = ManifestSha(manifest);
  if (expected.empty()) return FilterUpdate::Failed;
  std::string filters;
  if (!FetchHttps(kFiltersUrl, filters) || Sha256Hex(filters) != expected) return FilterUpdate::Failed;
  bool same = ReadFileU8(L"filters.txt") == filters;
  WriteFileU8(L"filters.txt", filters); // refresh timestamp even when unchanged
  return same ? FilterUpdate::Unchanged : FilterUpdate::Updated;
}

void MaybeUpdateFilters() { (void)UpdateFilters(false); }

// -------------------------------------------------------------- tab plumbing

void Layout() {
  if (!g_app.window) return;
  RECT rc;
  GetClientRect(g_app.window, &rc);
  int width = rc.right - rc.left;
  int height = rc.bottom - rc.top - (g_app.findVisible ? kFindHeight : 0);

  int bar = BarHeight(), tabs = TabWidth();
  bool right = g_cfg.sidebar == L"right";
  MoveWindow(g_app.address, 8, 4, width - 16, bar - 8, TRUE);
  MoveWindow(g_app.tabList, right ? width - tabs : 0, bar, tabs, height - bar, TRUE);
  if (g_app.find) {
    MoveWindow(g_app.find, right ? 4 : tabs + 4, height + 2, width - tabs - 8, 24, TRUE);
  }

  RECT full{right ? 0 : tabs, bar, right ? width - tabs : width, height};
  Tab* second = SecondTab();
  bool split = g_app.split && second;
  for (auto& t : g_app.tabs) {
    if (!t->controller) continue;
    bool visible = (t.get() == g_app.current) || (split && t.get() == second);
    if (!visible) { t->controller->put_IsVisible(FALSE); continue; }
    RECT bounds = full;
    if (split) {
      int mid = (full.left + full.right) / 2;
      if (t.get() == g_app.current) bounds.right = mid;
      else bounds.left = mid;
    }
    t->controller->put_Bounds(bounds);
    t->controller->put_IsVisible(TRUE);
  }
}

void SetAddressText(const std::wstring& text) { SetWindowTextW(g_app.address, text.c_str()); }

void RefreshListItem(const Tab* tab) {
  int index = IndexOf(tab);
  if (index < 0) return;
  SendMessageW(g_app.tabList, LB_DELETESTRING, index, 0);
  SendMessageW(g_app.tabList, LB_INSERTSTRING, index, (LPARAM)tab->title.c_str());
  if (g_app.current == tab) SendMessageW(g_app.tabList, LB_SETCURSEL, index, 0);
}

void MruTouch(Tab* tab) {
  g_app.mru.erase(std::remove(g_app.mru.begin(), g_app.mru.end(), tab), g_app.mru.end());
  g_app.mru.insert(g_app.mru.begin(), tab);
}

void SelectTab(Tab* tab) {
  if (g_app.split && tab && tab->id == g_app.secondId) {
    g_app.secondId = g_app.current ? g_app.current->id : 0;
  }
  MruTouch(tab);
  g_app.current = tab;
  int index = IndexOf(tab);
  if (index >= 0) SendMessageW(g_app.tabList, LB_SETCURSEL, index, 0);
  SetAddressText(tab ? (tab->url.empty() ? tab->pendingUri : tab->url) : L"");
  Layout();
}

void RunScript(Tab* tab, const std::wstring& script) {
  if (!tab || !tab->web || script.empty()) return;
  tab->web->ExecuteScript(script.c_str(),
      Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
          [](HRESULT, LPCWSTR) -> HRESULT { return S_OK; }).Get());
}

void ApplyPrivacyTo(Tab* tab) {
  if (!tab || !tab->web) return;
  ComPtr<ICoreWebView2_13> web13;
  if (FAILED(tab->web.As(&web13)) || !web13) return; // older runtime: keep WebView2 default
  ComPtr<ICoreWebView2Profile> profile;
  if (FAILED(web13->get_Profile(&profile)) || !profile) return;
  ComPtr<ICoreWebView2Profile3> profile3;
  if (FAILED(profile.As(&profile3)) || !profile3) return;
  profile3->put_PreferredTrackingPreventionLevel(
      g_cfg.crosssite ? COREWEBVIEW2_TRACKING_PREVENTION_LEVEL_STRICT
                      : COREWEBVIEW2_TRACKING_PREVENTION_LEVEL_NONE);
}

void ApplyPrivacy() {
  for (auto& tab : g_app.tabs) ApplyPrivacyTo(tab.get());
}

void ReinjectScripts() {
  for (auto& tab : g_app.tabs) {
    if (!tab->web) continue;
    if (!tab->scriptId.empty()) tab->web->RemoveScriptToExecuteOnDocumentCreated(tab->scriptId.c_str());
    tab->scriptId.clear();
    if (g_injected.empty()) continue;
    const int id = tab->id;
    tab->web->AddScriptToExecuteOnDocumentCreated(g_injected.c_str(),
        Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
            [id](HRESULT hr, LPCWSTR result) -> HRESULT {
              if (SUCCEEDED(hr) && result) {
                if (Tab* t = FindTab(id)) t->scriptId = result;
              }
              return S_OK;
            }).Get());
    tab->web->Reload();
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
              LPWSTR source = nullptr;
              if (SUCCEEDED(sender->get_Source(&source)) && source) {
                t->url = source;
                if (t == g_app.current) SetAddressText(source);
                CoTaskMemFree(source);
              }
            }
            return S_OK;
          }).Get(),
      &tab->sourceToken);

  tab->web->add_NavigationStarting(
      Callback<ICoreWebView2NavigationStartingEventHandler>(
          [id](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            LPWSTR uri = nullptr;
            if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
              static std::wstring lastHistory;
              if (Tab* t = FindTab(id)) {
                t->url = uri;
                if (t == g_app.current) SetAddressText(uri);
                std::wstring u = Lower(uri);
                if ((u.rfind(L"http://", 0) == 0 || u.rfind(L"https://", 0) == 0) && u != lastHistory) {
                  lastHistory = u;
                  AppendTsv(L"history.tsv", t->title, uri);
                }
              }
              CoTaskMemFree(uri);
            }
            return S_OK;
          }).Get(),
      &tab->navToken);

  tab->web->add_WebResourceRequested(
      Callback<ICoreWebView2WebResourceRequestedEventHandler>(
          [id](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
            Tab* t = FindTab(id);
            if (!t || !g_cfg.block || !g_app.env) return S_OK;
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT context;
            if (SUCCEEDED(args->get_ResourceContext(&context)) && context == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT) {
              return S_OK;
            }
            ComPtr<ICoreWebView2WebResourceRequest> request;
            if (FAILED(args->get_Request(&request)) || !request) return S_OK;
            LPWSTR uri = nullptr;
            if (FAILED(request->get_Uri(&uri)) || !uri) return S_OK;
            std::wstring target = uri;
            CoTaskMemFree(uri);
            if (!ShouldBlock(target, t->url)) return S_OK;
            ComPtr<ICoreWebView2WebResourceResponse> response;
            if (SUCCEEDED(g_app.env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"Content-Type: text/plain", &response))) {
              args->put_Response(response.Get());
            }
            return S_OK;
          }).Get(),
      &tab->resToken);
  tab->web->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);

  ComPtr<ICoreWebView2_4> web4;
  if (SUCCEEDED(tab->web->QueryInterface(IID_PPV_ARGS(&web4)))) {
    web4->add_DownloadStarting(
        Callback<ICoreWebView2DownloadStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT {
              ComPtr<ICoreWebView2DownloadOperation> op;
              LPWSTR uri = nullptr, path = nullptr;
              if (SUCCEEDED(args->get_DownloadOperation(&op)) && op) op->get_Uri(&uri);
              args->get_ResultFilePath(&path);
              std::wstring file = path ? path : L"download";
              size_t slash = file.find_last_of(L"\\/");
              if (slash != std::wstring::npos) file = file.substr(slash + 1);
              AppendTsv(L"downloads.tsv", file, uri ? uri : L"");
              CoTaskMemFree(uri);
              CoTaskMemFree(path);
              return S_OK;
            }).Get(),
        &tab->downToken);
  }
}

void PrepareTab(int id, ICoreWebView2Controller* controller) {
  Tab* t = FindTab(id);
  if (!t || !controller) return;
  t->controller = controller;
  controller->get_CoreWebView2(&t->web);
  if (!t->web) return;
  RegisterTabEvents(t);
  ApplyPrivacyTo(t);

  auto navigate = [id]() {
    if (Tab* tab = FindTab(id)) {
      if (tab->web) tab->web->Navigate(tab->pendingUri.c_str());
      Layout();
    }
  };

  if (g_injected.empty()) { navigate(); return; }
  t->web->AddScriptToExecuteOnDocumentCreated(g_injected.c_str(),
      Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
          [id, navigate](HRESULT hr, LPCWSTR result) -> HRESULT {
            if (SUCCEEDED(hr) && result) {
              if (Tab* tab = FindTab(id)) tab->scriptId = result;
            }
            navigate();
            return S_OK;
          }).Get());
}

void NewTab(const std::wstring& uri) {
  if (!g_app.env) return;
  auto owned = std::make_unique<Tab>();
  owned->id = g_app.nextId++;
  owned->pendingUri = uri.empty() ? g_cfg.home : uri;
  owned->url = owned->pendingUri;
  const int id = owned->id;
  g_app.tabs.push_back(std::move(owned));

  Tab* tab = g_app.tabs.back().get();
  SendMessageW(g_app.tabList, LB_ADDSTRING, 0, (LPARAM)tab->title.c_str());
  SelectTab(tab);

  g_app.env->CreateCoreWebView2Controller(
      g_app.window,
      Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
          [id](HRESULT hr, ICoreWebView2Controller* controller) -> HRESULT {
            if (FAILED(hr) || !controller) return S_OK;
            PrepareTab(id, controller);
            return S_OK;
          }).Get());
}

void CloseCurrentTab() {
  if (g_app.tabs.size() <= 1 || !g_app.current) return;
  int index = IndexOf(g_app.current);
  if (index < 0) return;
  Tab* doomed = g_app.current;
  if (doomed->controller) doomed->controller->Close();
  std::wstring closedUrl = doomed->url;
  if (g_app.secondId == doomed->id) g_app.secondId = 0;
  g_app.mru.erase(std::remove(g_app.mru.begin(), g_app.mru.end(), doomed), g_app.mru.end());
  SendMessageW(g_app.tabList, LB_DELETESTRING, index, 0);
  g_app.tabs.erase(g_app.tabs.begin() + index);
  if (!closedUrl.empty()) g_app.closed.push_back(closedUrl);
  int next = index < (int)g_app.tabs.size() ? index : index - 1;
  SelectTab(g_app.tabs[next].get());
}

void ReopenClosedTab() {
  if (g_app.closed.empty()) return;
  std::wstring uri = g_app.closed.back();
  g_app.closed.pop_back();
  NewTab(uri);
}

void NextTab() {
  if (g_app.mru.size() < 2) return;
  SelectTab(g_app.mru[1]);
}

void CopyUrl() {
  if (!g_app.current || g_app.current->url.empty() || !OpenClipboard(g_app.window)) return;
  std::wstring url = g_app.current->url;
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (url.size() + 1) * sizeof(wchar_t));
  if (mem) {
    wchar_t* p = (wchar_t*)GlobalLock(mem);
    if (p) { std::memcpy(p, url.c_str(), (url.size() + 1) * sizeof(wchar_t)); GlobalUnlock(mem); }
    SetClipboardData(CF_UNICODETEXT, mem);
  }
  CloseClipboard();
}

void NavigateCurrent(const std::wstring& uri) {
  if (g_app.current && g_app.current->web && !uri.empty()) {
    g_app.current->web->Navigate(uri.c_str());
  }
}

void PasteGo() {
  if (!OpenClipboard(g_app.window)) return;
  std::wstring text;
  HANDLE h = GetClipboardData(CF_UNICODETEXT);
  if (h) {
    wchar_t* p = (wchar_t*)GlobalLock(h);
    if (p) { text = p; GlobalUnlock(h); }
  }
  CloseClipboard();
  if (!text.empty()) NavigateCurrent(ToUri(text));
}

// -------------------------------------------------------- address/find bars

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

void StartFind(bool next) {
  wchar_t buf[1024];
  GetWindowTextW(g_app.find, buf, 1024);
  g_findTerm = buf;
  Tab* tab = g_app.current;
  if (!tab || !tab->web || g_findTerm.empty()) return;

  if (tab->find && tab->findTerm == g_findTerm) {
    if (next) tab->find->FindNext();
    else tab->find->FindPrevious();
    return;
  }

  ComPtr<ICoreWebView2_28> web28;
  if (SUCCEEDED(tab->web.As(&web28)) && web28) {
    ComPtr<ICoreWebView2Find> found;
    if (SUCCEEDED(web28->get_Find(&found)) && found) {
      ComPtr<ICoreWebView2Environment15> env15;
      if (SUCCEEDED(g_app.env.As(&env15)) && env15) {
        ComPtr<ICoreWebView2FindOptions> options;
        if (SUCCEEDED(env15->CreateFindOptions(&options)) && options) {
          options->put_FindTerm(g_findTerm.c_str());
          options->put_ShouldHighlightAllMatches(TRUE);
          options->put_SuppressDefaultFindDialog(TRUE);
          found->Start(options.Get(),
              Callback<ICoreWebView2FindStartCompletedHandler>(
                  [](HRESULT) -> HRESULT { return S_OK; }).Get());
          if (!next) found->FindPrevious();
          tab->find = found;
          tab->findTerm = g_findTerm;
          return;
        }
      }
    }
  }
  // Older runtimes without the Find API: use the engine's own find.
  RunScript(tab, L"window.find(" + JsStr(g_findTerm) + L",false,false," +
                     (next ? L"true" : L"false") + L");");
}

void ShowFind(bool show) {
  g_app.findVisible = show;
  ShowWindow(g_app.find, show ? SW_SHOW : SW_HIDE);
  if (show) {
    SetFocus(g_app.find);
    SendMessageW(g_app.find, EM_SETSEL, 0, -1);
  } else if (g_app.current && g_app.current->find) {
    g_app.current->find->Stop();
    g_app.current->find.Reset();
    g_app.current->findTerm.clear();
  }
  Layout();
}

LRESULT CALLBACK FindProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                          UINT_PTR, DWORD_PTR) {
  if (msg == WM_KEYDOWN) {
    if (wParam == VK_RETURN) {
      StartFind((GetKeyState(VK_SHIFT) & 0x8000) == 0);
      return 0;
    }
    if (wParam == VK_ESCAPE) {
      ShowFind(false);
      SetFocus(g_app.window);
      return 0;
    }
  }
  return DefSubclassProc(hwnd, msg, wParam, lParam);
}

// ----------------------------------------------------------- native dialogs

LRESULT CALLBACK ListProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_CREATE: {
      HINSTANCE instance = ((CREATESTRUCT*)lParam)->hInstance;
      CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
          WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
          8, 8, 504, 300, hwnd, (HMENU)IDC_LIST, instance, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
          424, 316, 88, 26, hwnd, (HMENU)IDOK, instance, nullptr);
      HWND list = GetDlgItem(hwnd, IDC_LIST);
      for (const auto& line : g_app.listLines) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)line.c_str());
      return 0;
    }
    case WM_COMMAND: {
      int control = LOWORD(wParam), notice = HIWORD(wParam);
      if (control == IDOK || control == IDCANCEL) { DestroyWindow(hwnd); return 0; }
      if (control == IDC_LIST && notice == LBN_DBLCLK && g_app.pickUrl) {
        int index = (int)SendMessageW(GetDlgItem(hwnd, IDC_LIST), LB_GETCURSEL, 0, 0);
        if (index >= 0 && index < (int)g_app.listLines.size()) {
          g_app.picked = UrlOf(g_app.listLines[index]);
          DestroyWindow(hwnd);
        }
        return 0;
      }
      break;
    }
    case WM_SIZE: {
      HWND list = GetDlgItem(hwnd, IDC_LIST);
      if (list) MoveWindow(list, 8, 8, LOWORD(lParam) - 16, HIWORD(lParam) - 72, TRUE);
      return 0;
    }
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK SettingsProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_CREATE: {
      HINSTANCE instance = ((CREATESTRUCT*)lParam)->hInstance;
      ApplyWindowTheme(hwnd);
      int dy = g_app.intro ? 136 : 0;
      if (g_app.intro) {
        HFONT font = CreateFontW(-18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
            0, 0, DEFAULT_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        HWND title = CreateWindowExW(0, L"STATIC", L"Welcome to Quiet",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 16, 12, 468, 26, hwnd, nullptr, instance, nullptr);
        SendMessageW(title, WM_SETFONT, (WPARAM)font, TRUE);
        CreateWindowExW(0, L"STATIC", kIntroText, WS_CHILD | WS_VISIBLE | SS_LEFT,
            16, 44, 468, 88, hwnd, nullptr, instance, nullptr);
      }
      const wchar_t* providers[] = {L"Google", L"DuckDuckGo", L"Bing", L"Brave"};
      HWND combo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
          150, 16 + dy, 330, 200, hwnd, (HMENU)IDC_COMBO, instance, nullptr);
      for (const wchar_t* p : providers) SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)p);
      const wchar_t* custom = g_cfg.search != L"google" && g_cfg.search != L"ddg" &&
                              g_cfg.search != L"bing" && g_cfg.search != L"brave" ? g_cfg.search.c_str() : L"";
      if (g_cfg.search == L"google") SendMessageW(combo, CB_SETCURSEL, 0, 0);
      else if (g_cfg.search == L"bing") SendMessageW(combo, CB_SETCURSEL, 2, 0);
      else if (g_cfg.search == L"brave") SendMessageW(combo, CB_SETCURSEL, 3, 0);
      else SendMessageW(combo, CB_SETCURSEL, 1, 0);

      auto label = [&](int x, int y, int w, const wchar_t* text) {
        CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y + dy, w, 20, hwnd, nullptr, instance, nullptr);
      };
      auto edit = [&](int id, int y, const wchar_t* text) {
        return CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            150, y + dy, 330, 22, hwnd, (HMENU)(INT_PTR)id, instance, nullptr);
      };
      auto check = [&](int id, int y, const wchar_t* text, bool on) {
        HWND c = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            150, y + dy, 330, 20, hwnd, (HMENU)(INT_PTR)id, instance, nullptr);
        SendMessageW(c, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
      };
      label(16, 19, 130, L"Search provider:");
      edit(IDC_CUSTOM, 44, custom);
      label(16, 47, 130, L"Custom template:");
      edit(IDC_HOME, 74, g_cfg.home.c_str());
      label(16, 77, 130, L"New tab page:");

      HWND theme = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
          150, 104 + dy, 140, 160, hwnd, (HMENU)IDC_THEME, instance, nullptr);
      SendMessageW(theme, CB_ADDSTRING, 0, (LPARAM)L"Dark");
      SendMessageW(theme, CB_ADDSTRING, 0, (LPARAM)L"Light");
      SendMessageW(theme, CB_SETCURSEL, g_cfg.theme == L"light" ? 1 : 0, 0);
      label(16, 107, 130, L"Theme:");
      HWND accent = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
          310, 104 + dy, 170, 160, hwnd, (HMENU)IDC_ACCENT, instance, nullptr);
      const wchar_t* accents[] = {L"Blue", L"Purple", L"Green", L"Orange", L"Pink"};
      int accentIndex = 0;
      for (const wchar_t* a : accents) SendMessageW(accent, CB_ADDSTRING, 0, (LPARAM)a);
      if (g_cfg.accent == L"purple") accentIndex = 1;
      else if (g_cfg.accent == L"green") accentIndex = 2;
      else if (g_cfg.accent == L"orange") accentIndex = 3;
      else if (g_cfg.accent == L"pink") accentIndex = 4;
      SendMessageW(accent, CB_SETCURSEL, accentIndex, 0);
      label(276, 107, 130, L"Accent:");
      check(IDC_COMPACT, 130, L"Compact layout", g_cfg.compact);

      HWND sidebar = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
          150, 154 + dy, 140, 160, hwnd, (HMENU)IDC_SIDEBAR, instance, nullptr);
      SendMessageW(sidebar, CB_ADDSTRING, 0, (LPARAM)L"Left");
      SendMessageW(sidebar, CB_ADDSTRING, 0, (LPARAM)L"Right");
      SendMessageW(sidebar, CB_SETCURSEL, g_cfg.sidebar == L"right" ? 1 : 0, 0);
      label(16, 157, 130, L"Tab sidebar:");
      std::wstring widthText = std::to_wstring(g_cfg.sidebarWidth);
      edit(IDC_SIDEBARWIDTH, 178, widthText.c_str());
      label(16, 181, 130, L"Sidebar width:");
      std::wstring cornersText = std::to_wstring(g_cfg.corners);
      edit(IDC_CORNERS, 202, cornersText.c_str());
      label(16, 205, 130, L"Corner radius:");

      check(IDC_BLOCK, 230, L"Block ads and trackers", g_cfg.block);
      check(IDC_HTTPSFIRST, 254, L"Try HTTPS first", g_cfg.httpsfirst);
      check(IDC_CROSSSITE, 278, L"Block third-party cookies", g_cfg.crosssite);
      check(IDC_RESTORE, 302, L"Restore previous session", g_cfg.restore);
      check(IDC_UPDATEFILTERS, 326, L"Check daily for filter updates", g_cfg.updatefilters);
      CreateWindowExW(0, L"BUTTON", L"Check now", WS_CHILD | WS_VISIBLE,
          150, 354 + dy, 120, 26, hwnd, (HMENU)IDC_CHECKNOW, instance, nullptr);
      CreateWindowExW(0, L"BUTTON", g_app.intro ? L"Finish" : L"OK",
          WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
          250, 392 + dy, 90, 26, hwnd, (HMENU)IDOK, instance, nullptr);
      HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE,
          350, 392 + dy, 90, 26, hwnd, (HMENU)IDCANCEL, instance, nullptr);
      if (g_app.intro) ShowWindow(cancel, SW_HIDE);
      return 0;
    }
    case WM_COMMAND: {
      int control = LOWORD(wParam);
      if (control == IDC_CHECKNOW) {
        FilterUpdate result = UpdateFilters(true);
        if (result == FilterUpdate::Failed) {
          MessageBoxW(hwnd, L"Could not verify the filter list. The cached list is still in use.",
                      L"Quiet", MB_OK);
        } else {
          LoadRules();
          MessageBoxW(hwnd,
              result == FilterUpdate::Updated ? L"Filter list updated." : L"Filter list is up to date.",
              L"Quiet", MB_OK);
        }
        return 0;
      }
      if (control == IDOK) {
        const wchar_t* providers[] = {L"google", L"ddg", L"bing", L"brave"};
        wchar_t buf[2048];
        g_app.dlgCfg = g_cfg;
        int index = (int)SendMessageW(GetDlgItem(hwnd, IDC_COMBO), CB_GETCURSEL, 0, 0);
        if (index < 0 || index > 3) index = 1;
        g_app.dlgCfg.search = providers[index];
        GetWindowTextW(GetDlgItem(hwnd, IDC_CUSTOM), buf, 2048);
        if (*buf) g_app.dlgCfg.search = buf;
        GetWindowTextW(GetDlgItem(hwnd, IDC_HOME), buf, 2048);
        g_app.dlgCfg.home = *buf ? buf : L"about:blank";
        int themeIndex = (int)SendMessageW(GetDlgItem(hwnd, IDC_THEME), CB_GETCURSEL, 0, 0);
        g_app.dlgCfg.theme = themeIndex == 1 ? L"light" : L"dark";
        const wchar_t* accentValues[] = {L"blue", L"purple", L"green", L"orange", L"pink"};
        int accentIndex = (int)SendMessageW(GetDlgItem(hwnd, IDC_ACCENT), CB_GETCURSEL, 0, 0);
        if (accentIndex < 0 || accentIndex > 4) accentIndex = 0;
        g_app.dlgCfg.accent = accentValues[accentIndex];
        int sideIndex = (int)SendMessageW(GetDlgItem(hwnd, IDC_SIDEBAR), CB_GETCURSEL, 0, 0);
        g_app.dlgCfg.sidebar = sideIndex == 1 ? L"right" : L"left";
        GetWindowTextW(GetDlgItem(hwnd, IDC_SIDEBARWIDTH), buf, 2048);
        g_app.dlgCfg.sidebarWidth = ClampInt(buf, g_cfg.sidebarWidth, 120, 360);
        GetWindowTextW(GetDlgItem(hwnd, IDC_CORNERS), buf, 2048);
        g_app.dlgCfg.corners = ClampInt(buf, g_cfg.corners, 0, 24);
        g_app.dlgCfg.compact = SendMessageW(GetDlgItem(hwnd, IDC_COMPACT), BM_GETCHECK, 0, 0) == BST_CHECKED;
        g_app.dlgCfg.block = SendMessageW(GetDlgItem(hwnd, IDC_BLOCK), BM_GETCHECK, 0, 0) == BST_CHECKED;
        g_app.dlgCfg.httpsfirst = SendMessageW(GetDlgItem(hwnd, IDC_HTTPSFIRST), BM_GETCHECK, 0, 0) == BST_CHECKED;
        g_app.dlgCfg.crosssite = SendMessageW(GetDlgItem(hwnd, IDC_CROSSSITE), BM_GETCHECK, 0, 0) == BST_CHECKED;
        g_app.dlgCfg.restore = SendMessageW(GetDlgItem(hwnd, IDC_RESTORE), BM_GETCHECK, 0, 0) == BST_CHECKED;
        g_app.dlgCfg.updatefilters = SendMessageW(GetDlgItem(hwnd, IDC_UPDATEFILTERS), BM_GETCHECK, 0, 0) == BST_CHECKED;
        g_app.dialog = hwnd;
        DestroyWindow(hwnd);
        return 0;
      }
      if (control == IDCANCEL) { g_app.dialog = nullptr; DestroyWindow(hwnd); return 0; }
      break;
    }
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ModalLoop(HWND dialog) {
  EnableWindow(g_app.window, FALSE);
  SetFocus(dialog);
  MSG msg;
  while (IsWindow(dialog) && GetMessageW(&msg, nullptr, 0, 0)) {
    if (!IsDialogMessageW(dialog, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  EnableWindow(g_app.window, TRUE);
  SetForegroundWindow(g_app.window);
}

HWND CreateDialogWindow(HINSTANCE instance, const wchar_t* className, const wchar_t* title, int width, int height) {
  RECT rc;
  GetWindowRect(g_app.window, &rc);
  int x = rc.left + (rc.right - rc.left - width) / 2;
  int y = rc.top + (rc.bottom - rc.top - height) / 2;
  return CreateWindowExW(WS_EX_DLGMODALFRAME, className, title,
      WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, x, y, width, height,
      g_app.window, nullptr, instance, nullptr);
}

void ShowList(const wchar_t* title, const std::vector<std::wstring>& lines, bool pickUrl) {
  g_app.listLines = lines;
  g_app.pickUrl = pickUrl;
  g_app.picked.clear();
  HWND dialog = CreateDialogWindow(GetModuleHandleW(nullptr), kListClass, title, 520, 380);
  if (dialog) ModalLoop(dialog);
  if (pickUrl && !g_app.picked.empty()) NavigateCurrent(g_app.picked);
}

void ShowHistory() {
  auto lines = ReadLines(L"history.tsv");
  std::reverse(lines.begin(), lines.end());
  ShowList(L"History", lines, true);
}

void ShowBookmarks() { ShowList(L"Bookmarks", ReadLines(L"bookmarks.tsv"), true); }

void ShowDownloads() {
  auto lines = ReadLines(L"downloads.tsv");
  std::reverse(lines.begin(), lines.end());
  ShowList(L"Downloads", lines, false);
}

void ToggleBookmark() {
  Tab* tab = g_app.current;
  if (!tab || tab->url.empty()) return;
  auto lines = ReadLines(L"bookmarks.tsv");
  bool removed = false;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (UrlOf(lines[i]) == tab->url) {
      lines.erase(lines.begin() + i);
      removed = true;
      break;
    }
  }
  if (!removed) lines.push_back(Sanitize(tab->title) + L"\t" + Sanitize(tab->url));
  WriteLines(L"bookmarks.tsv", lines);
}

void OpenSettings(bool intro) {
  g_app.dlgCfg = g_cfg;
  g_app.intro = intro;
  HWND dialog = CreateDialogWindow(GetModuleHandleW(nullptr), kSettingsClass,
      intro ? L"Welcome to Quiet" : L"Quiet settings", 500, intro ? 590 : 460);
  if (!dialog) return;
  g_app.dialog = nullptr;
  ModalLoop(dialog);
  if (g_app.dialog != dialog) return; // cancelled
  g_app.dialog = nullptr;
  g_cfg = g_app.dlgCfg;
  if (intro) g_cfg.introDone = true;
  SaveConfig();
  ApplyTheme();
  Layout();
  LoadRules();
  ApplyPrivacy();
  ReinjectScripts();
}

// ------------------------------------------------------------ page actions

void ToggleReadingMode() {
  static const char script[] = R"JS((function(){var s=document.getElementById('quiet-read');if(s){s.remove();document.body.classList.remove('quiet-read');return;}var c=document.createElement('style');c.id='quiet-read';c.textContent='body.quiet-read nav,body.quiet-read header,body.quiet-read footer,body.quiet-read aside,body.quiet-read #comments,body.quiet-read .ads{display:none!important}body.quiet-read main,body.quiet-read article,body.quiet-read #content{max-width:52em;margin:2em auto;font:18px/1.7 Georgia,serif;color:#222;background:#fff}';document.head.appendChild(c);document.body.classList.add('quiet-read');})();)JS";
  RunScript(g_app.current, U8ToW(script));
}

void ToggleHideElement() {
  static const char script[] = R"JS((function(){if(window.__quietHide){window.__quietHide=false;document.removeEventListener('click',window.__quietHideClick,true);document.body.style.cursor='';return;}window.__quietHide=true;window.__quietHideClick=function(e){if(!window.__quietHide)return;e.preventDefault();e.stopPropagation();if(e.target&&e.target.style)e.target.style.setProperty('display','none','important');window.__quietHide=false;document.removeEventListener('click',window.__quietHideClick,true);document.body.style.cursor='';};document.addEventListener('click',window.__quietHideClick,true);document.body.style.cursor='crosshair';})();)JS";
  RunScript(g_app.current, U8ToW(script));
}

void ToggleSplit() {
  if (g_app.split) {
    g_app.split = false;
    g_app.secondId = 0;
  } else {
    if (g_app.tabs.size() < 2) NewTab(g_cfg.home);
    int index = g_app.current ? IndexOf(g_app.current) : 0;
    if (index < 0) index = 0;
    Tab* second = g_app.tabs[((size_t)index + 1) % g_app.tabs.size()].get();
    if (second == g_app.current && g_app.tabs.size() > 1) second = g_app.tabs[0].get();
    g_app.secondId = second ? second->id : 0;
    g_app.split = second != nullptr;
  }
  Layout();
}

// --------------------------------------------------------- main window proc

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_SIZE:
      Layout();
      return 0;

    case WM_COMMAND:
      if (LOWORD(wParam) == IDC_TABLIST && HIWORD(wParam) == LBN_SELCHANGE) {
        int index = (int)SendMessageW(g_app.tabList, LB_GETCURSEL, 0, 0);
        if (index >= 0 && index < (int)g_app.tabs.size()) SelectTab(g_app.tabs[index].get());
        return 0;
      }
      switch (LOWORD(wParam)) {
        case IDM_NEWTAB:
          NewTab(L"");
          SetFocus(g_app.address);
          return 0;
        case IDM_CLOSETAB: CloseCurrentTab(); return 0;
        case IDM_REOPEN: ReopenClosedTab(); return 0;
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
        case IDM_FIND: ShowFind(true); return 0;
        case IDM_BOOKMARK: ToggleBookmark(); return 0;
        case IDM_HISTORY: ShowHistory(); return 0;
        case IDM_BOOKMARKS: ShowBookmarks(); return 0;
        case IDM_DOWNLOADS: ShowDownloads(); return 0;
        case IDM_READING: ToggleReadingMode(); return 0;
        case IDM_HIDE: ToggleHideElement(); return 0;
        case IDM_SPLIT: ToggleSplit(); return 0;
        case IDM_SETTINGS: OpenSettings(false); return 0;
        case IDM_NEXTTAB: NextTab(); return 0;
        case IDM_COPYURL: CopyUrl(); return 0;
        case IDM_PASTEGO: PasteGo(); return 0;
      }
      break;

    case WM_CLOSE: {
      std::vector<std::wstring> lines;
      for (const auto& t : g_app.tabs) {
        if (!t->url.empty()) lines.push_back(Sanitize(t->title) + L"\t" + Sanitize(t->url));
      }
      WriteLines(L"session.tsv", lines);
      DestroyWindow(hwnd);
      return 0;
    }
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// Keyboard: new tab, close tab, reopen, focus address, reload, back, forward,
// find, bookmark, history, downloads, reading mode, hide element, split view,
// recent tab, copy URL, paste and go, settings.
void CreateAccelerators() {
  ACCEL table[] = {
      {FCONTROL | FVIRTKEY, 'T', IDM_NEWTAB},
      {FCONTROL | FSHIFT | FVIRTKEY, 'T', IDM_REOPEN},
      {FCONTROL | FVIRTKEY, 'W', IDM_CLOSETAB},
      {FCONTROL | FVIRTKEY, 'L', IDM_FOCUS},
      {FALT | FVIRTKEY, 'D', IDM_FOCUS},
      {FCONTROL | FVIRTKEY, 'R', IDM_RELOAD},
      {FVIRTKEY, VK_F5, IDM_RELOAD},
      {FALT | FVIRTKEY, VK_LEFT, IDM_BACK},
      {FALT | FVIRTKEY, VK_RIGHT, IDM_FORWARD},
      {FCONTROL | FVIRTKEY, 'F', IDM_FIND},
      {FCONTROL | FVIRTKEY, 'D', IDM_BOOKMARK},
      {FCONTROL | FVIRTKEY, 'H', IDM_HISTORY},
      {FCONTROL | FSHIFT | FVIRTKEY, 'B', IDM_BOOKMARKS},
      {FCONTROL | FVIRTKEY, 'J', IDM_DOWNLOADS},
      {FCONTROL | FSHIFT | FVIRTKEY, 'R', IDM_READING},
      {FCONTROL | FSHIFT | FVIRTKEY, 'H', IDM_HIDE},
      {FCONTROL | FSHIFT | FVIRTKEY, 'S', IDM_SPLIT},
      {FCONTROL | FVIRTKEY, VK_TAB, IDM_NEXTTAB},
      {FCONTROL | FSHIFT | FVIRTKEY, 'C', IDM_COPYURL},
      {FCONTROL | FSHIFT | FVIRTKEY, 'V', IDM_PASTEGO},
      {FCONTROL | FVIRTKEY, VK_OEM_COMMA, IDM_SETTINGS},
  };
  g_app.accel = CreateAcceleratorTableW(table, (int)(sizeof table / sizeof table[0]));
}

void RegisterDialogClasses(HINSTANCE instance) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof wc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
  wc.lpfnWndProc = ListProc;
  wc.lpszClassName = kListClass;
  RegisterClassExW(&wc);
  wc.lpfnWndProc = SettingsProc;
  wc.lpszClassName = kSettingsClass;
  RegisterClassExW(&wc);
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
  RegisterDialogClasses(instance);

  g_app.window = CreateWindowExW(0, kWindowClass, L"Quiet", WS_OVERLAPPEDWINDOW,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 1100, 720,
                                 nullptr, nullptr, instance, nullptr);
  if (!g_app.window) return false;

  g_app.address = CreateWindowExW(0, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                  0, 0, 0, 0, g_app.window, (HMENU)IDC_ADDRESS, instance, nullptr);
  SetWindowSubclass(g_app.address, AddressProc, 1, 0);

  g_app.find = CreateWindowExW(0, L"EDIT", L"",
                               WS_CHILD | WS_BORDER | ES_AUTOHSCROLL,
                               0, 0, 0, 0, g_app.window, (HMENU)IDC_FIND, instance, nullptr);
  SetWindowSubclass(g_app.find, FindProc, 1, 0);

  g_app.tabList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                                  0, 0, 0, 0, g_app.window, (HMENU)IDC_TABLIST, instance, nullptr);

  CreateAccelerators();
  ShowWindow(g_app.window, show);
  return true;
}

// The user-data folder keeps WebView2's cache and cookies under the user's profile.
void StartWebView() {
  CreateCoreWebView2EnvironmentWithOptions(
      nullptr, ConfigDir().c_str(), nullptr,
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
            std::vector<std::wstring> restored;
            if (g_cfg.restore) {
              for (const auto& line : ReadLines(L"session.tsv")) {
                std::wstring url = UrlOf(line);
                if (!url.empty()) restored.push_back(url);
              }
            }
            if (restored.empty()) restored.push_back(g_cfg.home);
            for (const auto& url : restored) NewTab(url);
            if (restored.size() > 1 && !g_app.tabs.empty()) {
              SelectTab(g_app.tabs.front().get());
            }
            return S_OK;
          }).Get());
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
  INITCOMMONCONTROLSEX icc{sizeof icc, ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);
  HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(co)) return 1;

  LoadConfig();
  LoadBangs();
  bool first_run = !g_cfg.introDone;
  MaybeUpdateFilters();
  LoadRules();
  if (!CreateMainWindow(instance, show)) return 1;
  ApplyTheme();
  StartWebView();
  if (first_run) OpenSettings(true);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    if (g_app.accel && TranslateAcceleratorW(g_app.window, g_app.accel, &msg)) continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  CoUninitialize();
  return (int)msg.wParam;
}
