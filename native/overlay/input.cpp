/* The game window's input while a modal screen has it: the window procedure is replaced by one that toggles screens on
 * their keys and, while a modal one is open, keeps keyboard, mouse and raw input from the game, all but releases. The
 * game's cursor clipping and recentring are ignored meanwhile, so the cursor moves freely, shown as the game's own
 * pointer.
 * With no modal screen open, a mouse button pressed inside a click box of an open non-modal screen (HfDraw.take_clicks)
 * is that screen's until it is released: its window messages, its raw input and its GetKeyState/GetAsyncKeyState state
 * are kept from the game. Everything else, the mouse's moves included, still reaches the game. */
#include <string.h>
#include "host_internal.h"
#include "imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM w, LPARAM l);

namespace overlay
{
namespace
{
typedef BOOL(WINAPI* ClipCursorFn)(const RECT*);
typedef BOOL(WINAPI* SetCursorPosFn)(int, int);
typedef UINT(WINAPI* RawInputBufferFn)(PRAWINPUT, PUINT, UINT);
typedef UINT(WINAPI* RawInputDataFn)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
typedef SHORT(WINAPI* KeyStateFn)(int);
ClipCursorFn g_clipCursor;
SetCursorPosFn g_setCursorPos;
RawInputBufferFn g_rawInputBuffer;
RawInputDataFn g_rawInputData;
KeyStateFn g_getKeyState, g_getAsyncKeyState;
WNDPROC g_gameProc;
int g_shownBy; /* ShowCursor(TRUE) calls made for the game's pointer; the window's thread only */
volatile LONG g_pointerHidden; /* the screen with the input draws its own cursor under the mouse (hide_pointer) */

/* What the window's messages said since the last frame (mouse in client pixels). */
struct Pending
{
    float x, y;
    bool moved;
    uint32_t down, pressed, released;
    float wheel;
    float boxWheel; /* turns over a click box, for the screen that owns it */
    uint32_t keys[16];
    uint32_t keyCount;
    char text[sizeof(HfInput::text)]; /* UTF-8, whole characters */
};
Pending g_pending;
SRWLOCK g_pendingLock = SRWLOCK_INIT;

/* ---- click boxes: the non-modal screens' (take_clicks), in client pixels ---- */
const int MAX_BOXES = 32;
struct Box
{
    float x0, y0, x1, y1;
    int id;
};
Box g_boxes[MAX_BOXES], g_nextBoxes[MAX_BOXES];
int g_boxCount, g_nextCount;
SRWLOCK g_boxLock = SRWLOCK_INIT;
float g_boxScaleX = 1, g_boxScaleY = 1; /* this frame's back-buffer pixels per client pixel; the render thread only */
volatile LONG g_clickOwner;     /* the screen whose box took the last press */
volatile LONG g_heldByMessage;  /* HF_MOUSE_... pressed in a box, as window messages, until released */
volatile LONG g_heldByRaw;      /* the same, as raw input */
volatile LONG g_sawButtonMessage; /* the game's window gets WM_LBUTTONDOWN and the like (not raw input only) */
volatile LONG g_sawWheelMessage;  /* the same for WM_MOUSEWHEEL */

/* The screen with a click box under this point (client pixels), 0 none. Any thread. */
int BoxAt(float x, float y)
{
    int id = 0;
    AcquireSRWLockShared(&g_boxLock);
    for (int i = g_boxCount - 1; i >= 0 && id == 0; i--)
        if (x >= g_boxes[i].x0 && x < g_boxes[i].x1 && y >= g_boxes[i].y0 && y < g_boxes[i].y1) id = g_boxes[i].id;
    ReleaseSRWLockShared(&g_boxLock);
    return id != 0 && ScreenTakesClicks(id) ? id : 0;
}

bool CursorInClient(POINT* at)
{
    return g_window != NULL && GetCursorPos(at) && ScreenToClient(g_window, at);
}

bool InputMessage(UINT message)
{
    return (message >= WM_KEYFIRST && message <= WM_KEYLAST) || (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) ||
        message == WM_INPUT || message == WM_MOUSEHOVER || message == WM_MOUSELEAVE || message == WM_NCMOUSEMOVE;
}

uint32_t ButtonOf(UINT message, WPARAM w, bool* down)
{
    const uint32_t side = HIWORD(w) == XBUTTON1 ? HF_MOUSE_X1 : HIWORD(w) == XBUTTON2 ? HF_MOUSE_X2 : 0;
    switch (message)
    {
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: *down = true; return HF_MOUSE_LEFT;
    case WM_LBUTTONUP: *down = false; return HF_MOUSE_LEFT;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: *down = true; return HF_MOUSE_RIGHT;
    case WM_RBUTTONUP: *down = false; return HF_MOUSE_RIGHT;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: *down = true; return HF_MOUSE_MIDDLE;
    case WM_MBUTTONUP: *down = false; return HF_MOUSE_MIDDLE;
    case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: *down = true; return side;
    case WM_XBUTTONUP: *down = false; return side;
    default: return 0;
    }
}

/* A button into this frame's input, with the mouse's place: ImGui-style hosts that learn it only from moves put the
 * first click after opening nowhere. g_pendingLock held. */
void NoteButtonLocked(uint32_t button, bool down, float x, float y)
{
    g_pending.x = x, g_pending.y = y, g_pending.moved = true;
    if (down) g_pending.down |= button, g_pending.pressed |= button;
    else g_pending.down &= ~button, g_pending.released |= button;
}

void NoteButton(uint32_t button, bool down, POINT at)
{
    AcquireSRWLockExclusive(&g_pendingLock);
    NoteButtonLocked(button, down, (float)at.x, (float)at.y);
    ReleaseSRWLockExclusive(&g_pendingLock);
}

/* A WM_CHAR (one UTF-16 unit) into this frame's text. A key that opened or closed a screen types nothing, nor do its
 * repeats: its WM_CHAR comes after the screen has the input. g_pendingLock held; the window's thread only. */
bool g_keyTaken;
wchar_t g_highSurrogate;
void NoteCharLocked(wchar_t unit)
{
    wchar_t units[2] = {g_highSurrogate, unit};
    const bool low = unit >= 0xDC00 && unit < 0xE000, high = unit >= 0xD800 && unit < 0xDC00;
    const bool pair = low && g_highSurrogate != 0;
    g_highSurrogate = high ? unit : 0;
    if (g_keyTaken || high || low != pair || unit < 0x20 || unit == 0x7F) return;
    char utf8[4];
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, pair ? units : units + 1, pair ? 2 : 1, utf8, sizeof utf8, NULL, NULL);
    const size_t used = strlen(g_pending.text);
    if (bytes > 0 && used + (size_t)bytes < sizeof g_pending.text) memcpy(g_pending.text + used, utf8, (size_t)bytes);
}

/* One message into this frame's input. */
void Note(UINT message, WPARAM w, LPARAM l)
{
    bool down = false;
    uint32_t button = ButtonOf(message, w, &down);
    const float x = (float)(short)LOWORD(l), y = (float)(short)HIWORD(l);
    AcquireSRWLockExclusive(&g_pendingLock);
    if (message == WM_MOUSEMOVE) g_pending.x = x, g_pending.y = y, g_pending.moved = true;
    if (button != 0) NoteButtonLocked(button, down, x, y);
    if (message == WM_MOUSEWHEEL) g_pending.wheel += (float)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA;
    if (message == WM_CHAR) NoteCharLocked((wchar_t)w);
    bool fresh = !(l & 0x40000000);
    if ((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && fresh && g_pending.keyCount < 16) g_pending.keys[g_pending.keyCount++] = (uint32_t)w;
    ReleaseSRWLockExclusive(&g_pendingLock);
}

/* The screen whose box took a press; another screen's buttons are not this one's. */
void TakeOwner(int id)
{
    if (InterlockedExchange(&g_clickOwner, id) == id) return;
    AcquireSRWLockExclusive(&g_pendingLock);
    g_pending.down = g_pending.pressed = g_pending.released = 0;
    ReleaseSRWLockExclusive(&g_pendingLock);
}

/* A button's press or release outside a modal screen: true when it is a click box's (pressed inside one, or the release
 * of such a press), so the game must not get it. held is the press's record for the way it came (messages or raw
 * input); note puts it into the owning screen's input. */
bool Claim(uint32_t button, bool down, POINT at, volatile LONG* held, bool note)
{
    int id = down ? BoxAt((float)at.x, (float)at.y) : 0;
    bool ours = down ? id != 0 : (*held & (LONG)button) != 0;
    if (down && ours) InterlockedOr(held, (LONG)button);
    else InterlockedAnd(held, ~(LONG)button);
    if (!ours || !note) return ours;
    if (down) TakeOwner(id);
    NoteButton(button, down, at);
    return true;
}

/* The wheel over a click box: its screen gets it, as it gets a press there, and the game does not. */
bool TakeWheel(POINT at, float turns, bool note)
{
    int id = BoxAt((float)at.x, (float)at.y);
    if (id == 0) return false;
    if (!note) return true;
    TakeOwner(id);
    AcquireSRWLockExclusive(&g_pendingLock);
    g_pending.boxWheel += turns;
    ReleaseSRWLockExclusive(&g_pendingLock);
    return true;
}

/* A button's window message with no modal screen open: true when a click box takes it. */
bool TakeClick(UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_MOUSEWHEEL)
    {
        InterlockedExchange(&g_sawWheelMessage, 1);
        POINT at = {(short)LOWORD(l), (short)HIWORD(l)}; /* screen coordinates, unlike the buttons' */
        return g_window != NULL && ScreenToClient(g_window, &at) && TakeWheel(at, (float)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA, true);
    }
    bool down = false;
    uint32_t button = ButtonOf(message, w, &down);
    if (button == 0) return false;
    InterlockedExchange(&g_sawButtonMessage, 1);
    POINT at = {(short)LOWORD(l), (short)HIWORD(l)};
    return Claim(button, down, at, &g_heldByMessage, true);
}

/* One raw mouse record with no modal screen open: the buttons a click box takes are cleared from it. When the game's
 * window gets no button messages (raw input only), these presses are what the screen sees. */
void FilterRaw(RAWINPUT* input)
{
    if (input->header.dwType != RIM_TYPEMOUSE) return;
    USHORT& flags = input->data.mouse.usButtonFlags;
    static const struct { uint32_t button; USHORT down, up; } kinds[] = {
        {HF_MOUSE_LEFT, RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP},
        {HF_MOUSE_RIGHT, RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP},
        {HF_MOUSE_MIDDLE, RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP},
        {HF_MOUSE_X1, RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP},
        {HF_MOUSE_X2, RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP},
    };
    if (!(flags & (0x3FF | RI_MOUSE_WHEEL))) return;
    POINT at;
    if (!CursorInClient(&at)) return;
    if ((flags & RI_MOUSE_WHEEL) &&
        TakeWheel(at, (float)(SHORT)input->data.mouse.usButtonData / WHEEL_DELTA, !g_sawWheelMessage))
        flags &= (USHORT)~RI_MOUSE_WHEEL, input->data.mouse.usButtonData = 0;
    bool note = !g_sawButtonMessage;
    for (const auto& k : kinds)
    {
        if ((flags & k.down) && Claim(k.button, true, at, &g_heldByRaw, note)) flags &= (USHORT)~k.down;
        if ((flags & k.up) && Claim(k.button, false, at, &g_heldByRaw, note)) flags &= (USHORT)~k.up;
    }
}

/* A screen's key, or Esc on the modal screen that has the input: true when it was taken. */
bool TakeKey(UINT message, WPARAM w, LPARAM l)
{
    if ((message != WM_KEYDOWN && message != WM_SYSKEYDOWN) || (l & 0x40000000)) return false;
    g_keyTaken = ScreenKey((UINT)w);
    if (g_keyTaken) return true;
    if (w != VK_ESCAPE || !g_captured) return false;
    int id = CapturingScreen();
    if (id != 0) hf_overlay_show(id, 0);
    return id != 0;
}

/* The game hides the cursor in play and sets it again on every WM_SETCURSOR, so while a screen has the mouse those go
 * to the host, which shows the game's own pointer, or none where the screen draws its own cursor; true when the message
 * was taken. The game gets them back after. */
bool PointWithGameCursor(UINT message, LPARAM l)
{
    HCURSOR cursor = g_gameCursor;
    bool ours = message == WM_SETCURSOR ? LOWORD(l) == HTCLIENT : message == WM_MOUSEMOVE;
    if (g_captured && cursor != NULL && ours)
    {
        SetCursor(g_pointerHidden ? NULL : cursor);
        if (g_shownBy == 0)
            for (int count = -1; count < 0 && g_shownBy < 64; g_shownBy++) count = ShowCursor(TRUE);
        return message == WM_SETCURSOR;
    }
    for (; !g_captured && g_shownBy > 0; g_shownBy--) ShowCursor(FALSE);
    return false;
}

/* A key the game keeps while a HF_SCREEN_WALK screen has the input: W A S D and left Shift, by their place on the keyboard
 * (scan codes), as the game's own default bindings are. */
bool WalkKey(UINT scan, bool extended)
{
    return g_walk && !extended && (scan == 0x11 || scan == 0x1E || scan == 0x1F || scan == 0x20 || scan == 0x2A);
}

} // namespace
/* While a screen has the input, the game still gets releases, with the presses and moves taken out. A key or button
 * it saw go down before the screen opened (the X that opens the search box) would otherwise stay held to the game, and
 * a held key keeps the keyboard its newest device: its mouse mode stays off and clicks do nothing until alt-tab. */
bool KeepRelease(RAWINPUT* input)
{
    if (input->header.dwType == RIM_TYPEKEYBOARD)
    {
        const RAWKEYBOARD& key = input->data.keyboard;
        return (key.Flags & RI_KEY_BREAK) != 0 || WalkKey(key.MakeCode, (key.Flags & (RI_KEY_E0 | RI_KEY_E1)) != 0);
    }
    if (input->header.dwType != RIM_TYPEMOUSE) return false;
    const USHORT ups = input->data.mouse.usButtonFlags & (RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP |
        RI_MOUSE_MIDDLE_BUTTON_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP);
    input->data.mouse.usButtonFlags = ups, input->data.mouse.usButtonData = 0;
    if (!(input->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) input->data.mouse.lLastX = input->data.mouse.lLastY = 0;
    return ups != 0;
}
namespace
{

bool ReleaseMessage(UINT message, LPARAM l)
{
    if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) return WalkKey((UINT)(l >> 16) & 0xFF, (l & 0x01000000) != 0);
    return message == WM_KEYUP || message == WM_SYSKEYUP || message == WM_LBUTTONUP || message == WM_RBUTTONUP ||
        message == WM_MBUTTONUP || message == WM_XBUTTONUP;
}

/* A WM_INPUT the game gets while a screen has the input: a release or a walking key only. */
bool ReleaseInput(LPARAM l)
{
    alignas(8) BYTE buffer[sizeof(RAWINPUT)];
    UINT size = sizeof buffer;
    const UINT read = (g_rawInputData != NULL ? g_rawInputData : GetRawInputData)((HRAWINPUT)l, RID_INPUT, buffer, &size, sizeof(RAWINPUTHEADER)); /* its hook may have failed */
    return read != (UINT)-1 && read >= sizeof(RAWINPUTHEADER) && KeepRelease((RAWINPUT*)buffer);
}

/* ImGui takes the mouse (SetCapture) on a press and lets it go on the release. A modal screen that closes on a press (a
 * click outside it) leaves that release to the game, so ImGui kept the capture and the game's clicks went wrong until
 * the window lost focus: a release ImGui is still waiting for is its too, as well as the game's. */
void EndImGuiPress(HWND window, UINT message, WPARAM w, LPARAM l)
{
    bool down = false;
    const uint32_t button = ButtonOf(message, w, &down);
    if (g_captured || button == 0 || down) return;
    int index = 0; /* ImGui's buttons come in HF_MOUSE_...'s order */
    while ((button >> index) > 1) index++;
    EnterCriticalSection(&g_lock);
    if (ImGui::GetCurrentContext() != NULL && ImGui::IsMouseDown(index)) ImGui_ImplWin32_WndProcHandler(window, message, w, l);
    LeaveCriticalSection(&g_lock);
}

/* A message while a modal screen has the input: the screen's, and the game's too when it is a release or not input. */
LRESULT CapturedMessage(HWND window, UINT message, WPARAM w, LPARAM l)
{
    bool down = false;
    uint32_t button = ButtonOf(message, w, &down);
    if (button != 0 && !down) InterlockedAnd(&g_heldByMessage, ~(LONG)button); /* a box's press the modal screen ends */
    Note(message, w, l);
    EnterCriticalSection(&g_lock);
    if (ImGui::GetCurrentContext() != NULL) ImGui_ImplWin32_WndProcHandler(window, message, w, l);
    LeaveCriticalSection(&g_lock);
    if (ReleaseMessage(message, l) || (message == WM_INPUT && ReleaseInput(l)))
        return CallWindowProcW(g_gameProc, window, message, w, l);
    if (InputMessage(message)) return message == WM_INPUT ? DefWindowProcW(window, message, w, l) : 0;
    return CallWindowProcW(g_gameProc, window, message, w, l);
}

LRESULT CALLBACK HostProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (TakeKey(message, w, l)) return 0;
    if (PointWithGameCursor(message, l)) return TRUE;
    EndImGuiPress(window, message, w, l);
    if (!g_captured && TakeClick(message, w, l)) return 0;
    if (g_captured) return CapturedMessage(window, message, w, l);
    return CallWindowProcW(g_gameProc, window, message, w, l);
}

/* The game clips the cursor once, when a menu or the window wants it, so the clip it asks for while a screen has the
 * mouse is kept and given back when the screen closes, or the cursor would stay free until the game asks again. */
RECT g_gameClip;
volatile LONG g_gameClipped;
BOOL WINAPI ClipCursorDetour(const RECT* rect)
{
    if (rect != NULL) g_gameClip = *rect;
    InterlockedExchange(&g_gameClipped, rect != NULL);
    return g_captured ? TRUE : g_clipCursor(rect);
}
BOOL WINAPI SetCursorPosDetour(int x, int y) { return g_captured ? TRUE : g_setCursorPos(x, y); }
/* The game reads its mouse and keys in batches; while a screen has them only the batch's releases are left. */
UINT WINAPI RawInputBufferDetour(PRAWINPUT data, PUINT size, UINT header)
{
    UINT read = g_rawInputBuffer(data, size, header);
    if (g_captured && data != NULL)
    {
        if (read == (UINT)-1 || header != sizeof(RAWINPUTHEADER)) return 0;
        RAWINPUT *at = data, *to = data;
        UINT kept = 0;
        for (UINT i = 0; i < read; i++)
        {
            RAWINPUT* next = (RAWINPUT*)(((ULONG_PTR)at + at->header.dwSize + 7) & ~(ULONG_PTR)7);
            const DWORD bytes = at->header.dwSize;
            if (KeepRelease(at))
            {
                memmove(to, at, bytes);
                to = (RAWINPUT*)(((ULONG_PTR)to + bytes + 7) & ~(ULONG_PTR)7), kept++;
            }
            at = next;
        }
        return kept;
    }
    if (data != NULL && read != (UINT)-1 && header == sizeof(RAWINPUTHEADER))
    {
        /* NEXTRAWINPUTBLOCK, which MinGW's headers cannot expand (no QWORD): records are 8-byte aligned */
        RAWINPUT* at = data;
        for (UINT i = 0; i < read; i++)
        {
            FilterRaw(at);
            at = (RAWINPUT*)(((ULONG_PTR)at + at->header.dwSize + 7) & ~(ULONG_PTR)7);
        }
    }
    return read;
}
/* The same for raw input read one WM_INPUT at a time. */
UINT WINAPI RawInputDataDetour(HRAWINPUT input, UINT command, LPVOID data, PUINT size, UINT header)
{
    UINT read = g_rawInputData(input, command, data, size, header);
    if (g_captured && command == RID_INPUT && data != NULL && read != (UINT)-1 && read >= sizeof(RAWINPUTHEADER))
        KeepRelease((RAWINPUT*)data);
    if (!g_captured && command == RID_INPUT && data != NULL && read != (UINT)-1 && read >= sizeof(RAWINPUTHEADER) &&
        header == sizeof(RAWINPUTHEADER))
        FilterRaw((RAWINPUT*)data);
    return read;
}
/* A mouse button a click box holds reads as up to the game. */
uint32_t HeldButtonOf(int key)
{
    LONG held = g_heldByMessage | g_heldByRaw;
    uint32_t button = 0;
    switch (key)
    {
    case VK_LBUTTON: button = HF_MOUSE_LEFT; break;
    case VK_RBUTTON: button = HF_MOUSE_RIGHT; break;
    case VK_MBUTTON: button = HF_MOUSE_MIDDLE; break;
    case VK_XBUTTON1: button = HF_MOUSE_X1; break;
    case VK_XBUTTON2: button = HF_MOUSE_X2; break;
    default: break;
    }
    return !g_captured ? button & (uint32_t)held : 0;
}
SHORT WINAPI GetKeyStateDetour(int key)
{
    SHORT state = g_getKeyState(key);
    return HeldButtonOf(key) ? (SHORT)(state & 1) : state;
}
SHORT WINAPI GetAsyncKeyStateDetour(int key)
{
    SHORT state = g_getAsyncKeyState(key);
    return HeldButtonOf(key) ? 0 : state;
}
} // namespace

HCURSOR volatile g_gameCursor;

void FollowCursor(bool captured)
{
    static int said = -1;
    HCURSOR cursor = captured ? GameCursor() : NULL;
    g_gameCursor = cursor;
    if (captured && said != (cursor != NULL))
    {
        said = cursor != NULL;
        Log(cursor != NULL ? "overlay: screens show the game's own mouse pointer" : "overlay: the game's mouse pointer is unknown; screens draw ImGui's arrow");
    }
    /* the pointer changes now, not at the next mouse move; the game's window procedure gets this one back */
    if (g_window != NULL) PostMessageW(g_window, WM_SETCURSOR, (WPARAM)g_window, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}

bool ImGuiDrawsCursor(bool captured) { return captured && g_gameCursor == NULL && !g_pointerHidden; }

void FollowPointer(bool hidden)
{
    LONG now = hidden && g_captured;
    /* a mouse at rest gets no WM_SETCURSOR of its own when the screen changes its mind */
    if (InterlockedExchange(&g_pointerHidden, now) != now && g_window != NULL)
        PostMessageW(g_window, WM_SETCURSOR, (WPARAM)g_window, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}

void HookCursor()
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 == NULL) return;
    int failed = Hook((void*)GetProcAddress(user32, "ClipCursor"), (void*)ClipCursorDetour, (void**)&g_clipCursor);
    failed |= Hook((void*)GetProcAddress(user32, "SetCursorPos"), (void*)SetCursorPosDetour, (void**)&g_setCursorPos);
    failed |= Hook((void*)GetProcAddress(user32, "GetRawInputBuffer"), (void*)RawInputBufferDetour, (void**)&g_rawInputBuffer);
    if (failed) Log("overlay: the cursor calls could not all be hooked; the game may still hold the cursor while a screen is open");
    int clicks = Hook((void*)GetProcAddress(user32, "GetRawInputData"), (void*)RawInputDataDetour, (void**)&g_rawInputData);
    clicks |= Hook((void*)GetProcAddress(user32, "GetKeyState"), (void*)GetKeyStateDetour, (void**)&g_getKeyState);
    clicks |= Hook((void*)GetProcAddress(user32, "GetAsyncKeyState"), (void*)GetAsyncKeyStateDetour, (void**)&g_getAsyncKeyState);
    if (clicks) Log("overlay: the mouse button calls could not all be hooked; a click in a screen's click box may also reach the game");
}

bool SubclassWindow(HWND window)
{
    g_gameProc = (WNDPROC)SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)HostProc);
    return g_gameProc != NULL;
}

void ResetInput()
{
    InterlockedExchange(&g_heldByMessage, 0);
    InterlockedExchange(&g_heldByRaw, 0);
    AcquireSRWLockExclusive(&g_pendingLock);
    float x = g_pending.x, y = g_pending.y;
    g_pending = Pending{};
    g_pending.x = x;
    g_pending.y = y;
    ReleaseSRWLockExclusive(&g_pendingLock);
}

void ReleaseCursorClip()
{
    if (g_clipCursor != NULL) g_clipCursor(NULL);
}

void RestoreCursorClip()
{
    RECT now = {};
    GetClipCursor(&now);
    Log("overlay: mouse back to the game: game clip %s %ld,%ld-%ld,%ld, clip now %ld,%ld-%ld,%ld, in front %d, capture %s",
        g_gameClipped ? "set" : "none", g_gameClip.left, g_gameClip.top, g_gameClip.right, g_gameClip.bottom, now.left, now.top, now.right,
        now.bottom, g_window != NULL && GetForegroundWindow() == g_window, GetCapture() != NULL ? "held" : "free");
    /* not while another window is in front: the clip would hold the cursor there */
    if (g_clipCursor != NULL && g_gameClipped && g_window != NULL && GetForegroundWindow() == g_window) g_clipCursor(&g_gameClip);
}

/* The client area in back-buffer pixels: the swap chain can be another size than the window. */
static void ClientScale(float width, float height, float* sx, float* sy)
{
    RECT client = {};
    *sx = *sy = 1;
    if (g_window == NULL || !GetClientRect(g_window, &client) || client.right <= 0 || client.bottom <= 0) return;
    *sx = width / (float)client.right;
    *sy = height / (float)client.bottom;
}

void TakeInput(HfInput* out, bool captured, bool clicksOnly, float width, float height, float unitsPerPixel)
{
    *out = HfInput{};
    out->size = sizeof *out;
    float sx, sy;
    ClientScale(width, height, &sx, &sy);
    AcquireSRWLockExclusive(&g_pendingLock);
    Pending p = g_pending;
    if (captured)
    {
        g_pending.pressed = g_pending.released = 0;
        g_pending.wheel = 0;
        if (clicksOnly) g_pending.boxWheel = 0;
        g_pending.keyCount = 0;
        memset(g_pending.text, 0, sizeof g_pending.text);
    }
    ReleaseSRWLockExclusive(&g_pendingLock);
    if (!captured || !p.moved || clicksOnly)
    {
        POINT at;
        if (CursorInClient(&at)) { p.x = (float)at.x; p.y = (float)at.y; }
    }
    out->x = p.x * sx * unitsPerPixel;
    out->y = p.y * sy * unitsPerPixel;
    if (!captured) return;
    if (clicksOnly) { p.wheel = p.boxWheel; p.keyCount = 0; p.text[0] = 0; }
    out->wheel = p.wheel;
    out->down = p.down;
    out->pressed = p.pressed;
    out->released = p.released;
    out->key_count = p.keyCount;
    memcpy(out->keys, p.keys, sizeof out->keys);
    memcpy(out->text, p.text, sizeof out->text);
}

void BeginClickBoxes(float width, float height)
{
    g_nextCount = 0;
    ClientScale(width, height, &g_boxScaleX, &g_boxScaleY);
}

void AddClickBox(int id, float x0, float y0, float x1, float y1)
{
    if (g_nextCount >= MAX_BOXES || !(x1 > x0) || !(y1 > y0)) return;
    g_nextBoxes[g_nextCount++] = Box{x0 / g_boxScaleX, y0 / g_boxScaleY, x1 / g_boxScaleX, y1 / g_boxScaleY, id};
}

void EndClickBoxes()
{
    AcquireSRWLockExclusive(&g_boxLock);
    memcpy(g_boxes, g_nextBoxes, sizeof(Box) * (size_t)g_nextCount);
    g_boxCount = g_nextCount;
    ReleaseSRWLockExclusive(&g_boxLock);
}

int ClickOwner() { return g_clickOwner; }
} // namespace overlay
