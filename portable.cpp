// Centered Taskbar for Windows 10 1.0 - portable edition
#define PORTABLE_BUILD
#include <oleacc.h>
#include <stdio.h>
#include <windows.h>
static thread_local int monitorIndex;
static thread_local HWND secondary;
struct Tile {
    int x, w;
};
static thread_local Tile tiles[128];
static thread_local int count;
static thread_local HWND masked;
static thread_local HRGN saved;
static thread_local unsigned long long fingerprint;
static void restoreTiles() {
    if (masked && IsWindow(masked) && GetParent(masked))
        InvalidateRect(GetParent(masked), nullptr, TRUE);
    if (masked && IsWindow(masked) && !SetWindowRgn(masked, saved, TRUE) &&
        saved)
        DeleteObject(saved);
    else if (!IsWindow(masked) && saved)
        DeleteObject(saved);
    masked = nullptr;
    saved = nullptr;
    fingerprint = 0;
}
#include <math.h>
// The shell paints premultiplied BGRA. Scale all four channels together.
static void smoothEdges(HWND list, int w, int h) {
    if (!count || h != 40 || w < 40 || w > 16384)
        return;
    HDC dc = GetDC(list);
    if (!dc)
        return;
    HWND parent = GetParent(list);
    if (!parent) {
        ReleaseDC(list, dc);
        return;
    }
    POINT origin{};
    MapWindowPoints(list, parent, &origin, 1);
    HDC surface = GetDC(parent);
    if (!surface) {
        ReleaseDC(list, dc);
        return;
    }
    HDC mem = CreateCompatibleDC(dc);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    DWORD* pixels = nullptr;
    HBITMAP bmp =
        CreateDIBSection(mem, &bi, DIB_RGB_COLORS, (void**)&pixels, nullptr, 0);
    if (bmp) {
        auto old = SelectObject(mem, bmp);
        if (BitBlt(mem, 0, 0, w, h, dc, 0, 0, SRCCOPY)) {
            GdiFlush();
            for (int i = 0; i < count; i++) {
                if (tiles[i].w != 49)
                    continue;
                int left = tiles[i].x + 6;
                if (left < 0 || left + 36 > w)
                    continue;
                for (int corner = 0; corner < 4; corner++) {
                    bool right = corner & 1, bottom = corner & 2;
                    int x0 = right ? left + 35 : left, y0 = bottom ? h - 5 : 4;
                    int sx = right ? -1 : 1, sy = bottom ? -1 : 1;

                    for (int row = 0; row < 9; row++) {
                        int y = y0 + sy * row;
                        for (int col = 0; col < 9; col++) {
                            double dx = 8.5 - col, dy = 8.5 - row;
                            double a =
                                0.5 + (9. - sqrt(dx * dx + dy * dy)) / 1.55;
                            if (a >= 1 || a <= 0)
                                continue;
                            int x = x0 + sx * col;
                            DWORD color = row < col
                                              ? pixels[y * w + x0 + sx * 11]
                                              : pixels[(y0 + sy * 11) * w + x];
                            DWORD result = 0;
                            for (int shift = 0; shift < 32; shift += 8)
                                result |=
                                    DWORD(((color >> shift) & 255) * a + .5)
                                    << shift;
                            pixels[y * w + x] = result;
                        }
                    }
                    // Draw only the fractional ring in the parent. Native hover
                    // paint is clipped to the inner disk and never overwrites
                    // these pixels.
                    for (int row = 0; row < 9; row++) {
                        int first = 9, last = -1;
                        for (int col = 0; col < 9; col++) {
                            int dx = 17 - 2 * col, dy = 17 - 2 * row,
                                d = dx * dx + dy * dy;
                            if (d > 270 && d <= 382) {
                                if (first == 9)
                                    first = col;
                                last = col;
                            }
                        }
                        if (last < 0)
                            continue;
                        int x = x0 + sx * (right ? last : first),
                            y = y0 + sy * row;
                        BitBlt(surface, origin.x + x, origin.y + y,
                               last - first + 1, 1, mem, x, y, SRCCOPY);
                    }
                }
            }
        }
        SelectObject(mem, old);
        DeleteObject(bmp);
    }
    DeleteDC(mem);
    ReleaseDC(parent, surface);
    ReleaseDC(list, dc);
}
static void shapeTiles(HWND list, bool reset) {
    if (masked && (reset || masked != list || !count))
        restoreTiles();
    if (reset || !list || !count)
        return;
    RECT rc{};
    if (!GetWindowRect(list, &rc))
        return;
    int h = rc.bottom - rc.top, w = rc.right - rc.left;
    if (h < 30 || h > 70 || w <= 0) {
        restoreTiles();
        return;
    }
    unsigned long long key = h * 65536 + w;
    for (int i = 0; i < count; i++)
        key = key * 1000003 + tiles[i].x * 512 + tiles[i].w;
    if (masked == list && key == fingerprint) {
        smoothEdges(list, w, h);
        return;
    }
    if (!masked) {
        saved = CreateRectRgn(0, 0, 0, 0);
        if (!GetWindowRgn(list, saved)) {
            DeleteObject(saved);
            saved = nullptr;
        }
    }
    HRGN area = CreateRectRgn(tiles[0].x <= 4 ? tiles[0].x : 0, 0, w, h);
    for (int i = 0; i < count; i++) {
        int a = tiles[i].x, b = a + tiles[i].w;
        if (b - a < 32 || b - a > h * 2)
            continue;
        int mid = (a + b) / 2, half = (b - a - 1) / 2 - 6;
        HRGN box = CreateRectRgn(a, 0, b, h);
        CombineRgn(area, area, box, RGN_DIFF);
        DeleteObject(box);
        // Match the Start tile's pixel-centred corner profile on both axes.
        for (int y = 4; y < h - 4; y++) {
            int row = y - 4;
            if (h - 5 - y < row)
                row = h - 5 - y;
            constexpr int radius = 9;
            int inset = 0;
            if (row < radius) {
                int dy = 2 * (radius - row) - 1;
                while (inset < radius) {
                    int dx = 2 * (radius - inset) - 1;
                    if (dx * dx + dy * dy <=
                        (h == 40 && b - a == 49 ? 270 : 324))
                        break;
                    ++inset;
                }
            }
            HRGN stripe =
                CreateRectRgn(mid - half + inset, y, mid + half - inset, y + 1);
            CombineRgn(area, area, stripe, RGN_OR);
            DeleteObject(stripe);
        }
        HRGN line = CreateRectRgn(mid - half + 2, h - 2, mid + half - 2, h);
        CombineRgn(area, area, line, RGN_OR);
        DeleteObject(line);
    }
    if (saved)
        CombineRgn(area, area, saved, RGN_AND);
    if (SetWindowRgn(list, area, TRUE)) {
        masked = list;
        fingerprint = key;
    } else {
        DeleteObject(area);
        if (!masked && saved) {
            DeleteObject(saved);
            saved = nullptr;
        }
    }
}
int max(int x, int y) {
    return x > y ? x : y;
}
#include <uiautomationclient.h>
static thread_local IUIAutomation* automation;
static void releaseAutomation() {
    if (automation)
        automation->Release();
    automation = nullptr;
}
static int readButtons(HWND list, RECT r) {
    if (!automation && FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr,
                                               CLSCTX_INPROC_SERVER,
                                               IID_PPV_ARGS(&automation))))
        return 0;
    IUIAutomationElement* root = nullptr;
    if (FAILED(automation->ElementFromHandle(list, &root)) || !root)
        return 0;
    IUIAutomationTreeWalker* walker = nullptr;
    int end = 0;
    if (SUCCEEDED(automation->get_RawViewWalker(&walker)) && walker) {
        IUIAutomationElement* item = nullptr;
        walker->GetFirstChildElement(root, &item);
        for (int i = 0; item && i < 128; i++) {
            RECT b{};
            if (SUCCEEDED(item->get_CurrentBoundingRectangle(&b)) &&
                b.right > b.left && b.left >= r.left &&
                b.right <= r.right + 2 && b.bottom > r.top &&
                b.top < r.bottom && b.right - b.left < 400) {
                tiles[count++] = {int(b.left - r.left), int(b.right - b.left)};
                end = max(end, int(b.right - r.left));
            }
            IUIAutomationElement* next = nullptr;
            walker->GetNextSiblingElement(item, &next);
            item->Release();
            item = next;
        }
        if (item)
            item->Release();
        walker->Release();
    }
    root->Release();
    return end;
}
int extent(IAccessible* a, int left, int depth) {
    long n = 0;
    a->get_accChildCount(&n);
    int end = 0;
    for (long i = 0; i < n && i < 256; i++) {
        VARIANT v{};
        long got = 0;
        if (AccessibleChildren(a, i, 1, &v, &got) != S_OK) {
            VariantClear(&v);
            v.vt = VT_I4;
            v.lVal = i + 1;
        }
        IAccessible* b = nullptr;
        if (v.vt == VT_DISPATCH && v.pdispVal)
            v.pdispVal->QueryInterface(IID_PPV_ARGS(&b));
        VARIANT self{};
        self.vt = VT_I4;
        auto obj = b ? b : a;
        long x = 0, y = 0, w = 0, h = 0;
        obj->accLocation(&x, &y, &w, &h, b ? self : v);
        if (w <= 0 && !b) {
            VARIANT id{};
            id.vt = VT_I4;
            id.lVal = i + 1;
            a->accLocation(&x, &y, &w, &h, id);
        }

        if (b && depth < 3)
            end = max(end, extent(b, left, depth + 1));
        if (!depth && w > 0 && x >= left && count < 128)
            tiles[count++] = {int(x - left), int(w)};
        if (w > 0 && x >= left)
            end = max(end, int(x + w - left));
        if (b)
            b->Release();
        VariantClear(&v);
    }
    return end;
}

#include <dwmapi.h>
#include <math.h>
static thread_local HWND icon, menu;
static thread_local bool animating;
static thread_local double hover, press;
static thread_local ULONGLONG prevFrame, hold;
static thread_local bool wasDown;
void feedback(bool over, bool down, ULONGLONG now) {
    if (over && down && !wasDown)
        hold = now + 95;
    wasDown = down;
    double dt = fmin(32., double(now - prevFrame));
    prevFrame = now;
    double h = over ? 1. : 0., p = (over && down) || now < hold ? 1. : 0.;
    hover += (h - hover) * (1 - exp(-dt / 45.));
    press += (p - press) * (1 - exp(-dt / (p ? 28. : 55.)));
    if (fabs(h - hover) < .005)
        hover = h;
    if (fabs(p - press) < .005)
        press = p;
    animating = over || hold > now || hover > 0 || press > 0;
}
static thread_local int origX, lastX = -1;
static thread_local DWORD scan;
// Windows mode controls the taskbar even if apps use a different mode.
static bool systemLight() {
    static thread_local ULONGLONG nextCheck;
    static thread_local bool light;
    ULONGLONG now = GetTickCount64();
    if (now >= nextCheck) {
        DWORD value = 0, size = sizeof(value);
        LSTATUS status = RegGetValueW(HKEY_CURRENT_USER,
                                      L"Software\\Microsoft\\Windows\\CurrentVe"
                                      L"rsion\\Themes\\Personalize",
                                      L"SystemUsesLightTheme", RRF_RT_REG_DWORD,
                                      nullptr, &value, &size);
        if (status == ERROR_SUCCESS)
            light = value != 0;
        nextCheck = now + 350;
    }
    return light;
}
static DWORD startPixel(DWORD shade, bool light) {
    if (!shade)
        return 0x01000000u;
    return light ? (shade << 24) : shade * 0x01010101u;
}
void positionMenu(HWND start, bool reset) {
    RECT r{};
    GetWindowRect(start, &r);
    int x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
    if (!reset && !IsWindow(menu) && (!scan || GetTickCount() - scan >= 20)) {
        scan = GetTickCount();
        for (HWND h = nullptr;
             (h = FindWindowExW(nullptr, h, L"Windows.UI.Core.CoreWindow",
                                nullptr));) {
            DWORD pid;
            GetWindowThreadProcessId(h, &pid);
            HANDLE p =
                OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!p)
                continue;
            wchar_t path[1024];
            DWORD len = 1024;
            bool ok = QueryFullProcessImageNameW(p, 0, path, &len);
            CloseHandle(p);
            if (ok && wcsrchr(path, L'\\') &&
                !_wcsicmp(wcsrchr(path, L'\\') + 1,
                          L"StartMenuExperienceHost.exe")) {
                menu = h;
                break;
            }
        }
    }
    RECT m{};
    if (menu && GetWindowRect(menu, &m)) {
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(start, MONITOR_DEFAULTTONEAREST),
                        &info);
        int left = info.rcMonitor.left, sw = info.rcMonitor.right - left;
        int w = m.right - m.left;

        // A cloaked Start window spans the monitor and has no visible region
        // yet. Position it while hidden, using the last measured width in
        // logical pixels.
        RECT region{};
        int dpi = GetDpiForWindow(start);
        if (!dpi)
            dpi = 96;
        static thread_local int logicalWidth = 0;
        if (!logicalWidth) {
#ifndef PORTABLE_BUILD
            logicalWidth = Wh_GetIntValue(L"StartWidth96", 404);
#endif
            if (logicalWidth < 150 || logicalWidth > 1600)
                logicalWidth = 404;
        }
        if (GetWindowRgnBox(menu, &region) > 1 && region.right > 150 &&
            region.right < sw - 40) {
            w = region.right;
            int measured = MulDiv(w, 96, dpi);
            static thread_local int candidate = 0;
            static thread_local ULONGLONG since = 0;
            if (candidate != measured) {
                candidate = measured;
                since = GetTickCount64();
            }
            if (!reset && measured != logicalWidth &&
                GetTickCount64() - since >= 250) {
                logicalWidth = measured;
#ifndef PORTABLE_BUILD
                Wh_SetIntValue(L"StartWidth96", measured);
#endif
            }
        } else if (w >= sw - 40) {
            DWORD cloaked = 0;
            DwmGetWindowAttribute(menu, DWMWA_CLOAKED, &cloaked,
                                  sizeof(cloaked));
            if (cloaked || !IsWindowVisible(menu) || m.left == left ||
                m.left == lastX)
                w = MulDiv(logicalWidth, dpi, 96);
        }
        if (m.left >= left && m.left < left + sw && w > 150 && w < sw - 40 &&
            abs(m.bottom - r.top) < 60) {
            int dest = max(left, x - w / 2);
            if (dest + w > left + sw)
                dest = left + sw - w;
            if (reset)
                dest = m.left == lastX ? left : m.left;
            if (m.left != dest) {
                if (m.left != lastX)
                    origX = left;
                lastX = dest;
                SetWindowPos(menu, 0, dest, m.top, 0, 0,
                             SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER |
                                 SWP_ASYNCWINDOWPOS);
            }
        }
    }
}
// React to the first appearance of the Start host without waiting for a poll.
static void CALLBACK
menuEvent(HWINEVENTHOOK, DWORD, HWND h, LONG object, LONG child, DWORD, DWORD) {
    if (!h || object != OBJID_WINDOW || child)
        return;
    wchar_t cls[64]{};
    if (!GetClassNameW(h, cls, 64) ||
        wcscmp(cls, L"Windows.UI.Core.CoreWindow"))
        return;
    HWND bar =
        monitorIndex ? secondary : FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!bar)
        return;
    HWND start = FindWindowExW(bar, nullptr, L"Start", nullptr);
    if (!start)
        return;
    scan = 0;
    positionMenu(start, false);
}
struct MenuWatch {
    HWINEVENTHOOK create =
        SetWinEventHook(EVENT_OBJECT_CREATE,
                        EVENT_OBJECT_SHOW,
                        nullptr,
                        menuEvent,
                        0,
                        0,
                        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    HWINEVENTHOOK show =
        SetWinEventHook(EVENT_OBJECT_UNCLOAKED,
                        EVENT_OBJECT_UNCLOAKED,
                        nullptr,
                        menuEvent,
                        0,
                        0,
                        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    ~MenuWatch() {
        if (create)
            UnhookWinEvent(create);
        if (show)
            UnhookWinEvent(show);
    }
};
void decorate(HWND start, bool reset) {
    positionMenu(start, reset);
    RECT r{};
    GetWindowRect(start, &r);
    int x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
    static thread_local int oldW, oldH;
    static thread_local bool oldLight;
    int w = r.right - r.left, h = r.bottom - r.top;
    LONG style = GetWindowLongW(start, GWL_EXSTYLE);
    if (reset) {
        if (icon == start) {
            SetWindowLongW(start, GWL_EXSTYLE, style & ~WS_EX_LAYERED);
            RedrawWindow(GetParent(start), nullptr, nullptr,
                         RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
            icon = nullptr;
        }
        return;
    }
    if (w < 22 || h < 22 || w > 256 || h > 256)
        return;
    bool light = systemLight();
    POINT pointer{};
    bool over = GetCursorPos(&pointer) && PtInRect(&r, pointer) &&
                WindowFromPoint(pointer) == start;
    double lastHover = hover, lastPress = press;
    feedback(over, over && (GetAsyncKeyState(VK_LBUTTON) & 0x8000),
             GetTickCount64());
    if (style & WS_EX_LAYERED) {
        if (icon == start && (oldW == w && oldH == h && oldLight == light &&
                              lastHover == hover && lastPress == press))
            return;
    } else
        SetWindowLongW(start, GWL_EXSTYLE, style | WS_EX_LAYERED);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    DWORD* pixels = nullptr;
    HDC mem = CreateCompatibleDC(nullptr);
    HBITMAP bmp =
        CreateDIBSection(mem, &bi, DIB_RGB_COLORS, (void**)&pixels, nullptr, 0);
    bool ok = false;
    if (bmp) {
        auto prev = SelectObject(mem, bmp);
        // A nonzero alpha keeps the entire native button clickable.
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                double dx = fabs(i + .5 - w * .5), dy = fabs(j + .5 - h * .5);
                double scale = 1. - .16 * press;
                double u = fmax(0., dx - 9. * scale),
                       v = fmax(0., dy - 9. * scale);
                double edge = 2. * scale + .5 - sqrt(u * u + v * v);
                double coverage =
                    fmin(1., fmax(0., fmin(edge, fmin(dx, dy) - scale + .5)));
                double ax = fmax(0., dx - (w * .5 - 15)),
                       ay = fmax(0., dy - (h * .5 - 13));
                double glow = hover * (24. - 10. * press) *
                              fmin(1., fmax(0., 9.5 - sqrt(ax * ax + ay * ay)));
                DWORD shade =
                    DWORD(round(255 * coverage + glow * (1 - coverage)));
                pixels[j * w + i] = startPixel(shade, light);
            }
        POINT src{};
        SIZE sz{w, h};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ok = UpdateLayeredWindow(start, nullptr, nullptr, &sz, mem, &src, 0,
                                 &blend, ULW_ALPHA);
        SelectObject(mem, prev);
        DeleteObject(bmp);
    }
    DeleteDC(mem);
    if (ok) {
        oldLight = light;
        icon = start;
        oldW = w;
        oldH = h;
    } else {
        SetWindowLongW(start, GWL_EXSTYLE, style & ~WS_EX_LAYERED);
        icon = nullptr;
    }
}
#ifdef PORTABLE_BUILD
static void pin(int, HWND, int) {}
static void unpin(int) {}
#else
#include <windhawk_utils.h>
static constexpr auto anchorKey = L"Center10.Anchor";
static thread_local HWND guarded[2]{};
static void constrain(WINDOWPOS& p, int anchor, bool band) {
    if (anchor <= 0 || (p.flags & SWP_NOMOVE) || p.x == anchor)
        return;
    if (band && !(p.flags & SWP_NOSIZE)) {
        int right = p.x + p.cx;
        if (right <= anchor + 32)
            return;
        p.cx = right - anchor;
    }
    p.x = anchor;
}
static LRESULT CALLBACK
anchorProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, DWORD_PTR band) {
    if (msg == WM_NCDESTROY)
        RemovePropW(w, anchorKey);
    if (msg == WM_WINDOWPOSCHANGING && lp) {
        auto& p = *reinterpret_cast<WINDOWPOS*>(lp);
        int x = int(INT_PTR(GetPropW(w, anchorKey))) - 1;
        constrain(p, x, band != 0);
        LRESULT ret = DefSubclassProc(w, msg, wp, lp);
        constrain(p, x, band != 0);
        return ret;
    }
    return DefSubclassProc(w, msg, wp, lp);
}
static void unpin(int slot) {
    HWND w = guarded[slot];
    guarded[slot] = nullptr;
    if (w && IsWindow(w) && RemovePropW(w, anchorKey))
        WindhawkUtils::RemoveWindowSubclassFromAnyThread(w, anchorProc);
}
static void pin(int slot, HWND w, int x) {
    if (guarded[slot] != w || !GetPropW(w, anchorKey)) {
        unpin(slot);
        if (!WindhawkUtils::SetWindowSubclassFromAnyThread(w, anchorProc, slot))
            return;
        guarded[slot] = w;
    }
    HANDLE v = HANDLE(INT_PTR(x + 1));
    if (GetPropW(w, anchorKey) != v && !SetPropW(w, anchorKey, v)) {
        WindhawkUtils::RemoveWindowSubclassFromAnyThread(w, anchorProc);
        guarded[slot] = nullptr;
    }
}

#endif
void layout(bool reset);
void loop(HANDLE stop) {
    MenuWatch watch;
    MSG msg{};
    while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        layout(false);
        if (animating && SUCCEEDED(DwmFlush()))
            continue;
        MsgWaitForMultipleObjects(1, &stop, FALSE, 20, QS_ALLINPUT);
    }
    restoreTiles();
    layout(true);
    releaseAutomation();
}
void layout(bool reset) {
    if (reset) {
        unpin(1);
        unpin(0);
    }
    HWND bar =
        monitorIndex ? secondary : FindWindowW(L"Shell_TrayWnd", nullptr);
    if (monitorIndex && !IsWindow(bar))
        return;
    if (!bar)
        return;
    DWORD pid = 0;
    GetWindowThreadProcessId(bar, &pid);
#ifndef PORTABLE_BUILD
    if (pid != GetCurrentProcessId())
        return;
#endif
    HWND start = FindWindowExW(bar, nullptr, L"Start", nullptr);
    RECT screen{}, st{}, band{};
    if (!start || !GetWindowRect(bar, &screen) || !GetWindowRect(start, &st))
        return;
    HWND re = FindWindowExW(
        bar, nullptr, monitorIndex ? L"WorkerW" : L"ReBarWindow32", nullptr);
    if (!re) {
        if (reset)
            decorate(start, true);
        return;
    }
    HWND sw = monitorIndex
                  ? re
                  : FindWindowExW(re, nullptr, L"MSTaskSwWClass", nullptr);
    if (!sw) {
        if (reset)
            decorate(start, true);
        return;
    }
    HWND list = FindWindowExW(sw, nullptr, L"MSTaskListWClass", nullptr);
    RECT r{};
    GetWindowRect(list, &r);
    IAccessible* a = nullptr;
    int width = 0;
    count = 0;
    if (!reset && list &&
        SUCCEEDED(AccessibleObjectFromWindow(
            list, OBJID_CLIENT, __uuidof(IAccessible), (void**)&a))) {
        width = extent(a, r.left, 0);
        a->Release();
    }
    if (!width && !reset && list && r.right > r.left) {
        count = 0;
        width = readButtons(list, r);
    }
    static thread_local ULONGLONG emptyAt = 0;
    if (!reset && !width) {
        if (!emptyAt)
            emptyAt = GetTickCount64();
        if (GetTickCount64() - emptyAt < 180) {
            decorate(start, false);
            return;
        }
    } else
        emptyAt = 0;
    shapeTiles(list, reset);
    if (!GetWindowRect(re, &band) ||
        screen.right - screen.left < screen.bottom - screen.top)
        return;
    int origin = screen.left;
    int offset = st.left - origin;
    int base = band.left - st.left;
    int button = st.right - st.left;
    int inset = list ? r.left - band.left : 2;
    if (inset < 0 || inset > 8)
        inset = 2;
    // Explorer can independently reset the rebar after the last task
    // disappears.
    base = button - inset;
    bool detached = band.left != st.left + base;
    // Explorer reports intermediate button widths during its collapse
    // animation. Snap short-lived intermediate readings to the destination
    // slot.
    static thread_local int stable = 0;
    static thread_local ULONGLONG until = 0;
    ULONGLONG tick = GetTickCount64();
    if (width && !reset) {
        int pitch = st.right - st.left + 1;
        if (!stable || abs(width - stable) > pitch + 3)
            stable = width;
        if (tick >= until && width != stable) {
            int delta = width - stable;
            if (abs(delta) >= 1 && abs(delta) < pitch - 2 &&
                abs((stable - 3 + pitch / 2) % pitch - pitch / 2) <= 1 &&
                stable > pitch) {
                stable += delta < 0 ? -pitch : pitch;
                until = tick + 380;
            } else
                stable = width;
        }
        if (tick < until)
            width = stable;
    }
    if (!width) {
        stable = 0;
        until = 0;
    }
    int group = button + width;
    int target = reset ? 0 : (screen.right - origin - group) / 2;
    if (target + group + 12 > band.right - origin || target < 0)
        target = 0;

    decorate(start, reset);
    if (offset == target && !detached) {
        if (!reset) {
            pin(0, start, target);
            pin(1, re, target + base);
        }
        return;
    }
    int goal = target;
    LARGE_INTEGER freq, begin, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&begin);
    // Explorer collapses a slot in about 200 ms. Starting another long
    // easing curve here makes the trailing icons reverse after it finishes.
    bool closing = goal > offset;
    int duration =
        reset || offset == goal || abs(offset - goal) > 160 ? 0 : closing ? 205 : 310;
    int lastPosition = offset;
    if (duration)
        DwmFlush();
    do {
        // Follow moving task buttons instead of keeping a stale clipping mask.
        if (duration && list && IsWindow(list)) {
            RECT live{};
            if (GetWindowRect(list, &live)) {
                count = 0;
                IAccessible* obj = nullptr;
                if (SUCCEEDED(AccessibleObjectFromWindow(list, OBJID_CLIENT,
                                                         __uuidof(IAccessible),
                                                         (void**)&obj)) &&
                    obj) {
                    extent(obj, live.left, 0);
                    obj->Release();
                }
                if (!count)
                    readButtons(list, live);
                if (count)
                    shapeTiles(list, false);
            }
        }
        double t = duration ? (QueryPerformanceCounter(&now),
                               1000. * (now.QuadPart - begin.QuadPart) /
                                   freq.QuadPart / duration)
                            : 1;
        if (t > 1)
            t = 1;
        double progress = t * t * (3 - 2 * t);
        if (closing && duration)
            progress = .5 * (progress + t * (2 - t));
        target = offset + int(round((goal - offset) * progress));
        if (duration) {
            int step = (closing ? 3 : 2) + abs(goal - offset) / 48;
            if (target > lastPosition + step)
                target = lastPosition + step;
            if (target < lastPosition - step)
                target = lastPosition - step;
            if (target == lastPosition && t < 1) {
                if (FAILED(DwmFlush()))
                    Sleep(8);
                continue;
            }
            lastPosition = target;
        }
        if (!reset) {
            pin(0, start, target);
            pin(1, re, target + base);
        }
        UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        HDWP batch = BeginDeferWindowPos(2);
        if (batch)
            batch = DeferWindowPos(
                batch, re, nullptr, target + base, band.top - screen.top,
                band.right - origin - target - base, band.bottom - band.top,
                flags | (t < 1 && !detached ? SWP_NOSIZE : 0));
        if (batch)
            batch =
                DeferWindowPos(batch, start, nullptr, target,
                               st.top - screen.top, 0, 0, flags | SWP_NOSIZE);
        if (batch)
            EndDeferWindowPos(batch);
        if (!reset)
            decorate(start, false);
        if (t >= 1 && target == goal)
            break;
        if (FAILED(DwmFlush()))
            Sleep(8);
    } while (true);
}
struct Context {
    HANDLE stop, thread;
    HWND bar;
    Context* next;
};
DWORD WINAPI extraPanel(void* arg) {
    auto* data = static_cast<Context*>(arg);
    Context c{data->stop, nullptr, data->bar, nullptr};
    secondary = c.bar;
    monitorIndex = 1;
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 1;
    loop(c.stop);
    CoUninitialize();
    return 0;
}
static void syncPanels(Context*& head, bool shutdown) {
    for (Context** link = &head; *link;) {
        Context* p = *link;
        if (!shutdown && IsWindow(p->bar) &&
            WaitForSingleObject(p->thread, 0) == WAIT_TIMEOUT) {
            link = &p->next;
            continue;
        }
        SetEvent(p->stop);
        WaitForSingleObject(p->thread, INFINITE);
        CloseHandle(p->thread);
        CloseHandle(p->stop);
        *link = p->next;
        delete p;
    }
    if (shutdown)
        return;
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd",
                                nullptr))) {
        Context* p = head;
        while (p && p->bar != bar)
            p = p->next;
        if (p)
            continue;
        HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!stop)
            continue;
        p = new Context{stop, nullptr, bar, head};
        p->thread = CreateThread(nullptr, 0, extraPanel, p, 0, nullptr);
        if (!p->thread) {
            CloseHandle(stop);
            delete p;
            continue;
        }
        head = p;
    }
}
void allPanels(HANDLE stop) {
    Context* head = nullptr;
    ULONGLONG next = 0;
    MenuWatch watch;
    MSG msg{};
    while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (GetTickCount64() >= next) {
            syncPanels(head, false);
            next = GetTickCount64() + 400;
        }
        layout(false);
        if (animating && SUCCEEDED(DwmFlush()))
            continue;
        MsgWaitForMultipleObjects(1, &stop, FALSE, 20, QS_ALLINPUT);
    }
    syncPanels(head, true);
    restoreTiles();
    layout(true);
    releaseAutomation();
}
#ifdef PORTABLE_BUILD
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    SetProcessDPIAware();
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE,
                               L"Local\\Center10TaskbarToggle_20B1");
    if (!stop)
        return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        SetEvent(stop);
        CloseHandle(stop);
        return 0;
    }
    if (FAILED(CoInitialize(nullptr))) {
        CloseHandle(stop);
        return 2;
    }
    allPanels(stop);
    CoUninitialize();
    CloseHandle(stop);
    return 0;
}
#else
static HANDLE quitEvent, worker;
DWORD WINAPI runCenter(void*) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 1;
    allPanels(quitEvent);
    CoUninitialize();
    return 0;
}
BOOL Wh_ModInit() {
    quitEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!quitEvent)
        return FALSE;
    worker = CreateThread(nullptr, 0, runCenter, nullptr, 0, nullptr);
    if (!worker)
        CloseHandle(quitEvent);
    return worker != nullptr;
}
void Wh_ModBeforeUninit() {
    SetEvent(quitEvent);
}
void Wh_ModUninit() {
    SetEvent(quitEvent);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    CloseHandle(quitEvent);
}

#endif
