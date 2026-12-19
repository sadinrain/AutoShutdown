#define _WIN32_WINNT 0x0601
#define NOMINMAX
#include <windows.h>

#include <gdiplus.h>
#include <powrprof.h>
#include <shellapi.h>
#include <stdio.h>
#include <time.h>

#include <windowsx.h>
using namespace Gdiplus;
using I = long long;
const wchar_t *actions[] = {L"关机", L"重启", L"睡眠",
                            L"休眠", L"注销", L"锁屏"};
const wchar_t *alerts[] = {L"关闭", L"10 秒", L"30 秒", L"60 秒", L"5 分钟"};
int lead[] = {0, 10, 30, 60, 300}, presets[] = {15, 30, 60, 120};
HWND win;
NOTIFYICONDATAW tray{};
UINT restartMsg;
float scale = 1;
wchar_t ini[MAX_PATH], exe[MAX_PATH], tip[128];
int mode, action, alert = 3, field = -1, hover, theme;
int values[2][3] = {{0, 30, 0}, {23, 0, 0}};
bool testing = false, trayReady = false;
bool active, warning, settings, forceClose, stay,
    sound = true, top, remember = true, boot, hiddenStart, dry, confirming;
I deadline, total, dueTick, last = -1;
int *parts() { return values[mode != 0]; }
int seconds() {
  auto p = parts();
  return p[0] * 3600 + p[1] * 60 + p[2];
}
I now() { return _time64(nullptr); }
tm local(I t) {
  tm x{};
  _localtime64_s(&x, &t);
  return x;
}
I nextTime(I t) {
  auto x = local(t);
  auto p = parts();
  x.tm_hour = p[0];
  x.tm_min = p[1];
  x.tm_sec = p[2];
  x.tm_isdst = -1;
  I r = _mktime64(&x);
  if (r <= t) {
    x.tm_mday++;
    x.tm_isdst = -1;
    r = _mktime64(&x);
  }
  return r;
}
I remaining() {
  return mode ? deadline - now() : (dueTick - (I)GetTickCount64() + 999) / 1000;
}
void format(wchar_t *b, I s) {
  if (s < 0)
    s = 0;
  swprintf(b, 32, L"%02lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
}
void target(wchar_t *b) {
  I t = now(), d = active ? (mode ? deadline : t + remaining())
                          : (mode ? nextTime(t) : t + seconds());
  auto x = local(d), y = local(t);
  swprintf(b, 128, L"预计 %02d月%02d日  %02d:%02d:%02d  %ls", x.tm_mon + 1,
           x.tm_mday, x.tm_hour, x.tm_min, x.tm_sec, actions[action]);
  if (x.tm_yday == y.tm_yday && x.tm_year == y.tm_year)
    swprintf(b, 128, L"预计今天  %02d:%02d:%02d  %ls", x.tm_hour, x.tm_min,
             x.tm_sec, actions[action]);
}
void config(bool save) {
  if (dry)
    return;
  auto option = [&](const wchar_t *k, int v, int max) {
    wchar_t b[16];
    if (save) {
      swprintf(b, 16, L"%d", v);
      WritePrivateProfileStringW(L"Timer", k, b, ini);
      return v;
    }
    unsigned n = GetPrivateProfileIntW(L"Timer", k, v, ini);
    return n <= (unsigned)max ? (int)n : v;
  };
  theme = option(L"Theme", theme, 2);
  stay = option(L"Stay", stay, 1);
  sound = option(L"Sound", sound, 1);
  top = option(L"Top", top, 1);
  hiddenStart = option(L"Hidden", hiddenStart, 1);
  remember = option(L"Remember", remember, 1);
  if (remember) {
    mode = option(L"Mode", mode, 2);
    action = option(L"Action", action, 5);
    alert = option(L"Alert", alert, 4);
    for (int i = 0; i < 2; i++)
      for (int j = 0; j < 3; j++) {
        wchar_t k[] = {L'T', wchar_t('0' + i * 3 + j), 0};
        values[i][j] = option(k, values[i][j], j ? 59 : i ? 23 : 99);
      }
  }
}
void startup(bool change) {
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0,
                      nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr,
                      &key, nullptr))
    return;
  wchar_t cmd[MAX_PATH + 20], old[MAX_PATH + 20] = {};
  DWORD size = sizeof(old);
  swprintf(cmd, MAX_PATH + 20, L"\"%ls\" /startup", exe);
  if (change) {
    LONG err = boot ? RegDeleteValueW(key, L"XYTimerShutdown")
                    : RegSetValueExW(key, L"XYTimerShutdown", 0, REG_SZ,
                                     (BYTE *)cmd, (wcslen(cmd) + 1) * 2);
    if (err)
      MessageBoxW(win, L"无法修改启动项", L"定时关机", MB_OK);
  }
  boot = !RegQueryValueExW(key, L"XYTimerShutdown", nullptr, nullptr,
                           (BYTE *)old, &size) &&
         !wcscmp(old, cmd);
  RegCloseKey(key);
}
bool perform() {
  if (dry)
    return true;
  if (action == 5)
    return LockWorkStation();
  if (action == 4)
    return ExitWindowsEx(EWX_LOGOFF | (forceClose ? EWX_FORCE : 0), 0);
  HANDLE token;
  if (!OpenProcessToken(GetCurrentProcess(),
                        TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
    return false;
  TOKEN_PRIVILEGES p{};
  p.PrivilegeCount = 1;
  p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
  bool ok = LookupPrivilegeValueW(nullptr, L"SeShutdownPrivilege",
                                  &p.Privileges[0].Luid) &&
            AdjustTokenPrivileges(token, FALSE, &p, 0, nullptr, nullptr) &&
            GetLastError() == 0;
  CloseHandle(token);
  if (!ok)
    return false;
  if (action >= 2)
    return SetSuspendState(action == 3, FALSE, FALSE);
  return ExitWindowsEx((action ? EWX_REBOOT : EWX_POWEROFF) |
                           (forceClose ? EWX_FORCE : 0),
                       SHTDN_REASON_FLAG_PLANNED | SHTDN_REASON_MAJOR_OTHER);
}
void power() {
  SetThreadExecutionState(
      (EXECUTION_STATE)(ES_CONTINUOUS |
                        ((stay && active && !dry) ? ES_SYSTEM_REQUIRED : 0)));
}
void show() {
  if (testing)
    return;
  ShowWindow(win, SW_RESTORE);
  SetForegroundWindow(win);
}
void refresh() {
  if (win)
    InvalidateRect(win, nullptr, FALSE);
}
void pin() {
  if (win)
    SetWindowPos(win, top || warning ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0,
                 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
void resetView() {
  warning = settings = false;
  field = -1;
  last = -1;
  pin();
  power();
  refresh();
}
void begin() {
  I t = now();
  deadline = mode ? nextTime(t) : t + seconds();
  total = deadline - t;
  if (total <= 0)
    return;
  dueTick = GetTickCount64() + 1000 * total;
  active = true;
  config(true);
  resetView();
}
void extend(int s) {
  I r = remaining();
  if (r < 0)
    r = 0;
  deadline = now() + r + s;
  dueTick = GetTickCount64() + 1000 * (r + s);
  total += s;
  resetView();
}
void tick(bool resume = false) {
  if (confirming)
    return;
  I r = active ? remaining() : 0;
  if (active && (resume || r < -5) && r < 60) {
    extend(60 - (int)(r > 0 ? r : 0));
    r = remaining();
    warning = true;
    show();
    pin();
  }
  if (active && r <= 0) {
    active = false;
    resetView();
    confirming = true;
    bool ok = perform();
    if (!testing && (!ok || dry)) {
      show();
      MessageBoxW(win,
                  dry ? L"模拟执行完成，未调用系统操作。"
                      : L"系统拒绝了操作，请检查账户权限及电源设置。",
                  L"定时关机", MB_OK);
    }
    confirming = false;
    if (ok && mode == 2)
      begin();
    else if (!testing)
      show();
    return;
  }
  if (active && !warning && alert && r <= lead[alert]) {
    warning = true;
    settings = false;
    show();
    pin();
    if (sound && !testing)
      MessageBeep(MB_ICONEXCLAMATION);
  }
  I stamp = active ? r : now();
  if (last != stamp) {
    last = stamp;
    refresh();
    if (active) {
      wchar_t b[32];
      format(b, r);
      target(tip);
      swprintf(tray.szTip, 128, L"剩余 %ls · %ls", b, tip);
    } else
      wcscpy(tray.szTip, L"定时关机 · 未开始");
    if (!testing && !Shell_NotifyIconW(NIM_MODIFY, &tray))
      trayReady = Shell_NotifyIconW(NIM_ADD, &tray);
  }
}
struct Hit {
  int id, x, y, w, h;
} hits[64];
int count;
int hit(int x, int y) {
  for (int i = count - 1; i >= 0; i--) {
    auto a = hits[i];
    if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h)
      return a.id;
  }
  return 0;
}
Graphics *g;
using C = ARGB;
C bg, card, ink, muted, blue, pale, line, over;
void box(int x, int y, int w, int h, int r, C color) {
  GraphicsPath p;
  int d = r * 2;
  p.AddArc(x, y, d, d, 180, 90);
  p.AddArc(x + w - d, y, d, d, 270, 90);
  p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
  p.AddArc(x, y + h - d, d, d, 90, 90);
  p.CloseFigure();
  SolidBrush b(color);
  g->FillPath(&b, &p);
}
void label(const wchar_t *s, int x, int y, int w, int h, int size, C c,
           bool bold = false, bool left = false, bool num = false) {
  Font f(num ? L"Segoe UI" : L"Microsoft YaHei UI", (REAL)size,
         bold ? FontStyleBold : FontStyleRegular, UnitPixel);
  StringFormat fmt;
  fmt.SetAlignment(left ? StringAlignmentNear : StringAlignmentCenter);
  fmt.SetLineAlignment(StringAlignmentCenter);
  fmt.SetFormatFlags(StringFormatFlagsNoWrap);
  SolidBrush b(c);
  g->DrawString(s, -1, &f, RectF(x, y, w, h), &fmt, &b);
}
void button(int id, const wchar_t *s, int x, int y, int w, int h,
            int style = 0) {
  hits[count++] = {id, x, y, w, h};
  C fill = style == 1    ? (hover == id ? 0xff0059ad : 0xff0067c0)
           : hover == id ? over
           : style == 2  ? pale
                         : card;
  if (style != 3 || hover == id)
    box(x, y, w, h, 7, fill);
  label(s, x, y, w, h, style == 1 ? 16 : 14,
        style == 1   ? 0xffffffff
        : style == 2 ? blue
                     : ink,
        style == 1);
}
void panel(int y, int h) {
  box(21, y, 398, h + 2, 14, line);
  box(22, y, 396, h, 13, card);
}
void row(int i, int id, const wchar_t *s, const wchar_t *v, bool toggle = false,
         bool on = false) {
  int y = (settings ? 88 : 340) + i * (settings ? 58 : 54);
  hits[count++] = {id, 30, y, 380, 50};
  if (hover == id)
    box(30, y, 380, 50, 7, over);
  label(s, 43, y, 233, 50, 15, ink, false, true);
  if (toggle) {
    box(350, y + 14, 42, 22, 11, on ? 0xff0067c0 : muted);
    box(on ? 369 : 353, y + 17, 16, 16, 8, 0xffffffff);
  } else
    label(v, 277, y, 120, 50, 14, blue);
  if (i < (settings ? 6 : 2)) {
    Pen p(line);
    g->DrawLine(&p, 44, y + 52, 396, y + 52);
  }
}
void draw() {
  DWORD light = 1, n = 4;
  RegGetValueW(
      HKEY_CURRENT_USER,
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &n);
  bool dark = theme == 2 || (!theme && !light);
  bg = dark ? 0xff202329 : 0xfff3f6fa;
  card = dark ? 0xff2c3038 : 0xffffffff;
  ink = dark ? 0xfff5f7fa : 0xff18243a;
  muted = dark ? 0xffb1bbca : 0xff5b687b;
  blue = dark ? 0xff81caff : 0xff0067c0;
  pale = dark ? 0xff203f5e : 0xffe6f2ff;
  line = dark ? 0xff393f47 : 0xffe0e6ef;
  over = dark ? 0xff404951 : 0xffd8eaff;
  g->Clear(Color(bg));
  count = 0;
  label(dry ? L"定时关机 · 模拟模式" : L"定时关机", 45, 0, 240, 44, 14, ink,
        true, true);
  Pen logo(blue, 2.2f);
  g->DrawArc(&logo, 20, 14, 16, 16, -55, 290);
  g->DrawLine(&logo, 28, 12, 28, 21);
  button(1, L"─", 351, 5, 38, 33, 3);
  button(2, L"×", 392, 5, 38, 33, 3);
  wchar_t b[128];
  if (settings) {
    label(L"设置", 26, 41, 300, 42, 22, ink, true, true);
    panel(84, 411);
    row(0, 60, L"外观主题",
        theme == 0   ? L"跟随系统  ∨"
        : theme == 1 ? L"浅色  ∨"
                     : L"深色  ∨");
    row(1, 61, L"登录时启动", nullptr, true, boot);
    row(2, 62, L"登录启动时最小化到托盘", nullptr, true, hiddenStart);
    row(3, 63, L"记住上次任务设置", nullptr, true, remember);
    row(4, 64, L"提醒音效", nullptr, true, sound);
    row(5, 65, L"定时期间阻止自动睡眠", nullptr, true, stay);
    row(6, 66, L"窗口置顶", nullptr, true, top);
    label(L"关闭窗口时，正在运行的任务会保留在托盘", 0, 508, 440, 40, 13,
          muted);
    button(50, L"完成", 22, 565, 396, 48, 1);
    return;
  }
  if (active) {
    label(warning     ? L"即将执行，请保存工作"
          : mode == 2 ? L"每日定时进行中"
                      : L"定时进行中",
          0, 58, 440, 42, 21, ink, true);
    I r = remaining();
    format(b, r);
    Pen track(line, 10), arc(blue, 10);
    arc.SetLineCap(LineCapRound, LineCapRound, DashCapFlat);
    g->DrawEllipse(&track, 103, 125, 234, 234);
    g->DrawArc(&arc, 103, 125, 234, 234, -90.f,
               (REAL)(360.0 *
                      (r < 0       ? 0
                       : r > total ? total
                                   : r) /
                      total));
    label(b, 90, 191, 260, 64, 38, ink, true, false, true);
    label(actions[action], 100, 258, 240, 38, 17, blue, true);
    target(b);
    label(b, 0, 375, 440, 36, 16, ink);
    for (int i = 0; i < 3; i++)
      button(40 + i,
             i == 0   ? L"+ 5 分钟"
             : i == 1 ? L"+ 10 分钟"
                      : L"+ 30 分钟",
             22 + i * 135, 433, 126, 42);
    button(43, L"取消定时", 22, 502, 396, 48, 1);
    button(44, warning ? L"立即执行" : L"最小化到托盘", 120, 562, 200, 40, 3);
    return;
  }
  auto t = local(now());
  format(b, t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec);
  label(b, 0, 36, 440, 61, 40, ink, true, false, true);
  swprintf(b, 128, L"%d 年 %d 月 %d 日   星期%lc", t.tm_year + 1900,
           t.tm_mon + 1, t.tm_mday, L"日一二三四五六"[t.tm_wday]);
  label(b, 0, 94, 440, 27, 14, muted);
  panel(135, 189);
  for (int i = 0; i < 3; i++)
    button(10 + i,
           i == 0   ? L"倒计时"
           : i == 1 ? L"指定时间"
                    : L"每日定时",
           34 + i * 124, 147, 122, 34, i == mode ? 2 : 0);
  for (int i = 0; i < 3; i++) {
    int x = 54 + i * 118;
    swprintf(b, 128, L"%02d", parts()[i]);
    box(x, 192, 96, 70, 10, field == i ? pale : bg);
    label(b, x, 192, 96, 46, 30, field == i ? blue : ink, true, false, true);
    label(i == 0 ? L"时" : i == 1 ? L"分" : L"秒", x, 234, 96, 23, 12, muted);
    hits[count++] = {20 + i, x, 192, 96, 70};
    if (i < 2)
      label(L":", x + 96, 195, 22, 50, 21, muted, true);
  }
  if (!mode)
    for (int i = 0; i < 4; i++)
      button(25 + i,
             i == 0   ? L"15 分钟"
             : i == 1 ? L"30 分钟"
             : i == 2 ? L"1 小时"
                      : L"2 小时",
             35 + i * 94, 276, 88, 34, seconds() == presets[i] * 60 ? 2 : 3);
  else
    label(mode == 2 ? L"每天重复，需保持程序运行" : L"已过的时间将安排到明天",
          22, 274, 396, 38, 14, muted);
  panel(336, 166);
  swprintf(b, 128, L"%ls  ∨", actions[action]);
  row(0, 30, L"执行操作", b);
  swprintf(b, 128, L"%ls  ∨", alerts[alert]);
  row(1, 31, L"执行前提醒", b);
  row(2, 32, L"强制关闭应用程序", nullptr, true, forceClose);
  target(b);
  label(seconds() || mode ? b : L"请设置倒计时时长", 0, 506, 440, 38, 14,
        muted);
  button(33, L"开始定时", 22, 547, 396, 46, 1);
  button(50, L"设置", 19, 601, 61, 34, 3);
  label(L"点击数字输入，也可滚轮调整", 88, 601, 330, 34, 12, muted);
}
int digit = -1;
void adjust(int delta) {
  if (field < 0 || active || settings)
    return;
  int n = field ? 60 : mode ? 24 : 100;
  int &v = parts()[field];
  v = (v + n + delta) % n;
  digit = -1;
  refresh();
}
int menu(const wchar_t **items, int n, int selected) {
  HMENU m = CreatePopupMenu();
  POINT p;
  GetCursorPos(&p);
  for (int i = 0; i < n; i++)
    AppendMenuW(m, i == selected ? MF_CHECKED : 0, i + 1, items[i]);
  SetForegroundWindow(win);
  int r = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, win,
                         nullptr);
  DestroyMenu(m);
  PostMessageW(win, WM_NULL, 0, 0);
  return r - 1;
}
bool ask(const wchar_t *s) {
  confirming = true;
  bool yes = MessageBoxW(win, s, L"定时关机",
                         MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
  confirming = false;
  return yes;
}
void click(int id) {
  field = -1;
  digit = -1;
  if (id == 1)
    ShowWindow(win, SW_MINIMIZE);
  if (id == 2)
    SendMessageW(win, WM_CLOSE, 0, 0);
  if (id == 50) {
    settings = !settings;
    config(true);
  }
  if (id >= 10 && id <= 12)
    mode = id - 10;
  if (id >= 20 && id <= 22)
    field = id - 20;
  if (id >= 25 && id <= 28) {
    int m = presets[id - 25];
    parts()[0] = m / 60;
    parts()[1] = m % 60;
    parts()[2] = 0;
  }
  if (id == 30) {
    int v = menu(actions, 6, action);
    if (v >= 0) {
      action = v;
      forceClose = false;
    }
  }
  if (id == 31) {
    int v = menu(alerts, 5, alert);
    if (v >= 0)
      alert = v;
  }
  if (id == 32) {
    if (action == 0 || action == 1 || action == 4)
      forceClose =
          !forceClose && ask(L"强制关闭可能丢失未保存的数据。确定启用？");
    else
      MessageBoxW(win, L"仅关机、重启和注销支持强制关闭。", L"定时关机", MB_OK);
  }
  if (id == 33)
    begin();
  if (id >= 40 && id <= 42 && active)
    extend(id == 40 ? 300 : id == 41 ? 600 : 1800);
  if (id == 43) {
    active = false;
    resetView();
  }
  if (id == 44 && active) {
    if (!warning)
      ShowWindow(win, trayReady ? SW_HIDE : SW_MINIMIZE);
    else if (ask(L"确定立即执行当前操作？")) {
      deadline = now();
      dueTick = GetTickCount64();
      tick();
    }
  }
  if (id == 60) {
    const wchar_t *names[] = {L"跟随系统", L"浅色", L"深色"};
    int v = menu(names, 3, theme);
    if (v >= 0)
      theme = v;
  }
  if (id == 61 && !dry)
    startup(true);
  if (id == 62)
    hiddenStart = !hiddenStart;
  if (id == 63)
    remember = !remember;
  if (id == 64)
    sound = !sound;
  if (id == 65)
    stay = !stay;
  if (id == 66) {
    top = !top;
    pin();
  }
  if (id >= 60)
    config(true);
  refresh();
}
void trayMenu() {
  const wchar_t *running[] = {L"打开定时关机", L"延长 10 分钟", L"延长 30 分钟",
                              L"取消定时", L"退出程序"};
  const wchar_t *idle[] = {L"打开定时关机", L"设置", L"退出程序"};
  bool was = active;
  int v = was ? menu(running, 5, -1) : menu(idle, 3, -1);
  if (v < 0)
    return;
  if (!v)
    show();
  if (!was && v == 1) {
    settings = true;
    show();
    refresh();
  }
  if (was && active && v > 0 && v < 4)
    click(40 + v);
  if (v == (was ? 4 : 2) && (!active || ask(L"退出程序将取消定时，确定退出？")))
    DestroyWindow(win);
}
LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  if (msg == restartMsg && restartMsg) {
    Shell_NotifyIconW(NIM_ADD, &tray);
    return 0;
  }
  switch (msg) {
  case WM_APP + 1:
    show();
    return 0;
  case WM_APP + 2:
    if (l == WM_LBUTTONUP)
      show();
    if (l == WM_RBUTTONUP)
      trayMenu();
    return 0;
  case WM_TIMECHANGE:
  case WM_SETTINGCHANGE:
    refresh();
    return 0;
  case WM_POWERBROADCAST:
    if (w == PBT_APMRESUMEAUTOMATIC)
      tick(true);
    return TRUE;
  case WM_TIMER:
    tick();
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    if (rc.right && rc.bottom) {
      HDC mem = CreateCompatibleDC(dc);
      HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
      auto old = SelectObject(mem, bmp);
      {
        Graphics ctx(mem);
        g = &ctx;
        g->ScaleTransform(scale, scale);
        g->SetSmoothingMode(SmoothingModeAntiAlias);
        g->SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        draw();
      }
      BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
      SelectObject(mem, old);
      DeleteObject(bmp);
      DeleteDC(mem);
    }
    EndPaint(h, &ps);
    return 0;
  }
  case WM_MOUSEMOVE:
  case WM_LBUTTONDOWN: {
    int x = GET_X_LPARAM(l) / scale, y = GET_Y_LPARAM(l) / scale,
        id = hit(x, y);
    if (msg == WM_LBUTTONDOWN) {
      if (confirming)
        return 0;
      if (!id && y < 43)
        return SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, l);
      click(id);
    } else {
      if (hover != id) {
        hover = id;
        refresh();
      }
      SetCursor(LoadCursor(nullptr, id ? IDC_HAND : IDC_ARROW));
    }
    return 0;
  }
  case WM_MOUSEWHEEL: {
    POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    ScreenToClient(h, &p);
    int id = hit(p.x / scale, p.y / scale);
    if (id >= 20 && id <= 22) {
      field = id - 20;
      adjust(GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1);
    }
    return 0;
  }
  case WM_KEYDOWN:
    if (active || settings)
      return 0;
    if (w == VK_TAB) {
      field = (field + 1) % 3;
      digit = -1;
    }
    if (w == VK_UP || w == VK_DOWN)
      adjust(w == VK_UP ? 1 : -1);
    if (w == VK_RETURN)
      click(33);
    if (w >= VK_NUMPAD0 && w <= VK_NUMPAD9)
      w = w - VK_NUMPAD0 + '0';
    if (w >= '0' && w <= '9' && field >= 0) {
      int d = w - '0', v = digit < 0 ? d : digit * 10 + d;
      if (v < (field ? 60 : mode ? 24 : 100))
        parts()[field] = v;
      if (digit >= 0) {
        field = field == 2 ? -1 : field + 1;
        digit = -1;
      } else
        digit = d;
    }
    refresh();
    return 0;
  case WM_CLOSE:
    if (active)
      ShowWindow(h, trayReady ? SW_HIDE : SW_MINIMIZE);
    else
      DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    config(true);
    Shell_NotifyIconW(NIM_DELETE, &tray);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}
#include "test.h"
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR args, int) {
  dry = !wcscmp(args, L"/demo");
  const wchar_t *cls = !wcscmp(args, L"/selftest") ? L"XYTimerTest"
                       : dry                       ? L"XYTimerDemo"
                                                   : L"XYTimerV1";
  HANDLE mutex = CreateMutexW(nullptr, FALSE, cls);
  if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND prev = FindWindowW(cls, nullptr);
    if (prev)
      PostMessageW(prev, WM_APP + 1, 0, 0);
    return 0;
  }
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  GetEnvironmentVariableW(L"LOCALAPPDATA", ini, MAX_PATH - 32);
  wcscat(ini, dry ? L"\\XYTimerDemo.ini" : L"\\XYTimerShutdown.ini");

  GdiplusStartupInput input;
  ULONG_PTR token;
  if (GdiplusStartup(&token, &input, nullptr) != Ok)
    return 2;
  if (!wcscmp(args, L"/selftest")) {
    testing = true;
    int result = testApp();
    GdiplusShutdown(token);
    return result;
  }
  config(false);
  startup(false);
  WNDCLASSW wc{};
  wc.hInstance = inst;
  wc.lpfnWndProc = proc;
  wc.lpszClassName = cls;
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);
  RECT area;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
  HDC dc = GetDC(nullptr);
  scale = GetDeviceCaps(dc, LOGPIXELSX) / 96.f;
  ReleaseDC(nullptr, dc);
  if (644 * scale > area.bottom - area.top)
    scale = (area.bottom - area.top) / 644.f;
  int width = 440 * scale, height = 644 * scale;
  win = CreateWindowExW(WS_EX_APPWINDOW, cls, L"定时关机",
                        WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                        (area.left + area.right - width) / 2,
                        (area.bottom + area.top - height) / 2, width, height,
                        nullptr, nullptr, inst, nullptr);
  if (!win)
    return 3;
  SetWindowRgn(win, CreateRoundRectRgn(0, 0, width + 1, height + 1, 20, 20),
               TRUE);
  tray.cbSize = sizeof(tray);
  tray.hWnd = win;
  tray.uID = 1;
  tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
  tray.hIcon = wc.hIcon;
  tray.uCallbackMessage = WM_APP + 2;
  restartMsg = RegisterWindowMessageW(L"TaskbarCreated");
  bool added = trayReady = Shell_NotifyIconW(NIM_ADD, &tray);
  pin();
  tick();
  SetTimer(win, 1, 200, nullptr);
  if (!hiddenStart || !added || dry || wcscmp(args, L"/startup"))
    show();
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  GdiplusShutdown(token);
  CloseHandle(mutex);
  return 0;
}

