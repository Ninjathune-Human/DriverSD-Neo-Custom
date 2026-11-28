/* neo.c - recherche du Neo, fil de lecture des appuis, envoi des images. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
/* hidpi.h declenche C4201/C4214 (union anonyme, champs de bits non int) sous MSVC /W4. */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4201 4214)
#endif
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <stdlib.h>
#include <string.h>
#include "neo.h"
#include "neoproto.h"

static HWND g_notify;
static HANDLE g_rd = INVALID_HANDLE_VALUE, g_wr = INVALID_HANDLE_VALUE;
static HANDLE g_thread, g_stop;
static DWORD g_in_len, g_out_len, g_feat_len;
static unsigned char *g_out;
static volatile LONG g_gen;      /* numero de la session ouverte, joint aux messages d'etat */

static DWORD WINAPI reader(LPVOID param)
{
    unsigned char *buf = (unsigned char *)calloc(1, g_in_len);
    unsigned char prev[NEO_KEYS + NEO_TOUCH], st[NEO_KEYS + NEO_TOUCH];
    OVERLAPPED ov;
    HANDLE ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    int lost = 0, i;
    LPARAM gen = (LPARAM)(ULONG_PTR)param;
    memset(prev, 0, sizeof prev);
    if (!buf || !ev) lost = 1;
    while (!lost) {
        HANDLE waits[2];
        DWORD got = 0, w;
        memset(&ov, 0, sizeof ov);
        ov.hEvent = ev;
        ResetEvent(ev);
        if (!ReadFile(g_rd, buf, g_in_len, NULL, &ov) && GetLastError() != ERROR_IO_PENDING) { lost = 1; break; }
        waits[0] = g_stop;
        waits[1] = ev;
        w = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        if (w != WAIT_OBJECT_0 + 1) {               /* arret demande */
            CancelIoEx(g_rd, &ov);
            GetOverlappedResult(g_rd, &ov, &got, TRUE);
            break;
        }
        if (!GetOverlappedResult(g_rd, &ov, &got, FALSE)) { lost = 1; break; }
        if (neo_parse_input(buf, got, st) != 0) continue;
        for (i = 0; i < NEO_KEYS + NEO_TOUCH; i++)
            if (st[i] != prev[i]) PostMessageW(g_notify, WM_APP_NEO_INPUT, (WPARAM)i, st[i]);
        memcpy(prev, st, sizeof prev);
    }
    if (ev) CloseHandle(ev);
    free(buf);
    /* Neo debranche : la fenetre appellera neo_close. */
    if (lost) PostMessageW(g_notify, WM_APP_NEO_STATE, 0, gen);
    return 0;
}

void neo_init(HWND notify)
{
    g_notify = notify;
}

unsigned neo_session(void)
{
    return (unsigned)g_gen;
}

int neo_is_open(void)
{
    return g_wr != INVALID_HANDLE_VALUE;
}

void neo_close(void)
{
    if (g_thread) {
        SetEvent(g_stop);
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    if (g_stop) { CloseHandle(g_stop); g_stop = NULL; }
    if (g_rd != INVALID_HANDLE_VALUE) CloseHandle(g_rd);
    if (g_wr != INVALID_HANDLE_VALUE) CloseHandle(g_wr);
    g_rd = g_wr = INVALID_HANDLE_VALUE;
    free(g_out);
    g_out = NULL;
}

static HANDLE open_path(const wchar_t *path, DWORD access, DWORD flags)
{
    return CreateFileW(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, flags, NULL);
}

/* Ouvre l'interface si c'est un Neo. 0 ou -1. */
static int try_open(const wchar_t *path)
{
    HANDLE h = open_path(path, GENERIC_READ | GENERIC_WRITE, 0);
    HIDD_ATTRIBUTES at;
    PHIDP_PREPARSED_DATA pp = NULL;
    HIDP_CAPS caps;
    unsigned char feat[64];
    if (h == INVALID_HANDLE_VALUE) return -1;
    memset(&at, 0, sizeof at);
    at.Size = sizeof at;
    memset(&caps, 0, sizeof caps);
    if (!HidD_GetAttributes(h, &at) || at.VendorID != NEO_VID || at.ProductID != NEO_PID
        || !HidD_GetPreparsedData(h, &pp)) {
        CloseHandle(h);
        return -1;
    }
    HidP_GetCaps(pp, &caps);
    HidD_FreePreparsedData(pp);
    if (caps.OutputReportByteLength < NEO_REPORT_LEN || caps.InputReportByteLength < NEO_INPUT_LEN) {
        CloseHandle(h);
        return -1;
    }
    g_wr = h;
    g_in_len = caps.InputReportByteLength;
    g_out_len = caps.OutputReportByteLength;
    g_feat_len = caps.FeatureReportByteLength;
    g_rd = open_path(path, GENERIC_READ, FILE_FLAG_OVERLAPPED);
    g_out = (unsigned char *)calloc(1, g_out_len);
    g_stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (g_rd == INVALID_HANDLE_VALUE || !g_out || !g_stop) { neo_close(); return -1; }
    if (g_feat_len >= NEO_FEATURE_LEN && g_feat_len <= sizeof feat) {
        memset(feat, 0, sizeof feat);
        neo_build_reset(feat, sizeof feat);
        HidD_SetFeature(g_wr, feat, g_feat_len);
    }
    InterlockedIncrement(&g_gen);
    g_thread = CreateThread(NULL, 0, reader, (LPVOID)(ULONG_PTR)g_gen, 0, NULL);
    if (!g_thread) { neo_close(); return -1; }
    PostMessageW(g_notify, WM_APP_NEO_STATE, 1, (LPARAM)g_gen);
    return 0;
}

void neo_rescan(void)
{
    GUID guid;
    HDEVINFO set;
    SP_DEVICE_INTERFACE_DATA ifd;
    DWORD index;
    if (neo_is_open()) return;
    HidD_GetHidGuid(&guid);
    set = SetupDiGetClassDevsW(&guid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    memset(&ifd, 0, sizeof ifd);
    ifd.cbSize = sizeof ifd;
    for (index = 0; !neo_is_open() && SetupDiEnumDeviceInterfaces(set, NULL, &guid, index, &ifd); index++) {
        DWORD need = 0;
        SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, NULL, 0, &need, NULL);
        if (need < sizeof *detail) continue;
        detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)calloc(1, need);
        if (!detail) continue;
        detail->cbSize = sizeof *detail;
        if (SetupDiGetDeviceInterfaceDetailW(set, &ifd, detail, need, NULL, NULL)) try_open(detail->DevicePath);
        free(detail);
    }
    SetupDiDestroyDeviceInfoList(set);
}

static int send_image(int target, const unsigned char *jpeg, size_t len)
{
    size_t page, count = neo_report_count(len);
    if (!neo_is_open() || !count) return -1;
    for (page = 0; page < count; page++) {
        DWORD done = 0;
        memset(g_out, 0, g_out_len);
        if (neo_build_image_report(g_out, g_out_len, target, jpeg, len, page) != 0) return -1;
        if (!WriteFile(g_wr, g_out, g_out_len, &done, NULL) || done != g_out_len) {
            neo_close();
            PostMessageW(g_notify, WM_APP_NEO_STATE, 0, (LPARAM)g_gen);
            return -1;
        }
    }
    return 0;
}

int neo_set_key(int key, const unsigned char *jpeg, size_t len)
{
    if (key < 0 || key >= NEO_KEYS) return -1;
    return send_image(key, jpeg, len);
}

int neo_set_bar(const unsigned char *jpeg, size_t len)
{
    return send_image(NEO_TARGET_BAR, jpeg, len);
}

int neo_set_touch_light(int on)
{
    unsigned char feat[64];
    int t, v = on ? 255 : 0, rc = 0;
    if (!neo_is_open() || g_feat_len < NEO_FEATURE_LEN || g_feat_len > sizeof feat) return -1;
    for (t = 0; t < NEO_TOUCH; t++) {
        memset(feat, 0, sizeof feat);
        neo_build_touch_color(feat, sizeof feat, t, v, v, v);
        if (!HidD_SetFeature(g_wr, feat, g_feat_len)) rc = -1;
    }
    return rc;
}
