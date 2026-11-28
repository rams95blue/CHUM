/* hidio_win.c - Win32 HID transport. Links only hid.dll / setupapi.dll / kernel32 (OS components). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#include "hidio.h"

struct hid_dev {
    HANDLE     h;
    OVERLAPPED ov;
    int        reading;
    uint8_t    rbuf[1024];
    int        in_len;
};

static char g_err[256];
const char *hid_last_error(void) { return g_err; }
static void set_err(const char *what) {
    DWORD e = GetLastError();
    snprintf(g_err, sizeof g_err, "%s failed (Win32 error %lu)", what, (unsigned long)e);
}

void hid_sleep_ms(int ms) { if (ms > 0) Sleep((DWORD)ms); }
uint32_t hid_ticks_ms(void) { return (uint32_t)GetTickCount(); }

static int parse_iface(const wchar_t *p) {
    const wchar_t *s = p;
    for (; *s; s++) {
        if ((s[0] == L'm' || s[0] == L'M') && (s[1] == L'i' || s[1] == L'I') && s[2] == L'_' &&
            iswxdigit(s[3]) && iswxdigit(s[4])) {
            wchar_t tmp[3] = { s[3], s[4], 0 };
            return (int)wcstol(tmp, NULL, 16);
        }
    }
    return -1;
}

int hid_enum(uint16_t vid, hid_info *out, int max) {
    GUID g; HidD_GetHidGuid(&g);
    HDEVINFO set = SetupDiGetClassDevsW(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) { set_err("SetupDiGetClassDevs"); return 0; }
    int n = 0;
    SP_DEVICE_INTERFACE_DATA ifd; ifd.cbSize = sizeof ifd;
    for (DWORD i = 0; n < max && SetupDiEnumDeviceInterfaces(set, NULL, &g, i, &ifd); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, NULL, 0, &need, NULL);
        if (!need) continue;
        SP_DEVICE_INTERFACE_DETAIL_DATA_W *det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)calloc(1, need);
        if (!det) break;
        det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, det, need, NULL, NULL)) { free(det); continue; }
        /* zero-access open: allowed even for keyboards/mice owned by the OS */
        HANDLE h = CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) { free(det); continue; }
        HIDD_ATTRIBUTES a; a.Size = sizeof a;
        if (HidD_GetAttributes(h, &a) && (vid == 0 || a.VendorID == vid)) {
            hid_info *hi = &out[n];
            memset(hi, 0, sizeof *hi);
            wcsncpy(hi->path, det->DevicePath, HID_MAX_PATH - 1);
            hi->vid = a.VendorID; hi->pid = a.ProductID; hi->rev = a.VersionNumber;
            hi->iface = parse_iface(det->DevicePath);
            HidD_GetProductString(h, hi->product, sizeof hi->product);
            PHIDP_PREPARSED_DATA pp;
            if (HidD_GetPreparsedData(h, &pp)) {
                HIDP_CAPS c;
                if (HidP_GetCaps(pp, &c) == HIDP_STATUS_SUCCESS) {
                    hi->usage_page = c.UsagePage; hi->usage = c.Usage;
                    hi->in_len = c.InputReportByteLength; hi->out_len = c.OutputReportByteLength;
                    hi->feat_len = c.FeatureReportByteLength;
                }
                HidD_FreePreparsedData(pp);
            }
            n++;
        }
        CloseHandle(h);
        free(det);
    }
    SetupDiDestroyDeviceInfoList(set);
    return n;
}

hid_dev *hid_open_path(const wchar_t *path) {
    HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (h == INVALID_HANDLE_VALUE) { set_err("CreateFile"); return NULL; }
    hid_dev *d = (hid_dev *)calloc(1, sizeof *d);
    d->h = h;
    d->ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    PHIDP_PREPARSED_DATA pp;
    if (HidD_GetPreparsedData(h, &pp)) {
        HIDP_CAPS c;
        if (HidP_GetCaps(pp, &c) == HIDP_STATUS_SUCCESS) d->in_len = c.InputReportByteLength;
        HidD_FreePreparsedData(pp);
    }
    return d;
}

void hid_close(hid_dev *d) {
    if (!d) return;
    if (d->reading) { CancelIo(d->h); }
    if (d->ov.hEvent) CloseHandle(d->ov.hEvent);
    CloseHandle(d->h);
    free(d);
}

int hid_set_feature(hid_dev *d, uint8_t rid, const uint8_t *data, int len) {
    uint8_t buf[1 + 1024];
    if (len > 1024) return 0;
    buf[0] = rid; memcpy(buf + 1, data, (size_t)len);
    if (!HidD_SetFeature(d->h, buf, (ULONG)(len + 1))) { set_err("HidD_SetFeature"); return 0; }
    return 1;
}

int hid_get_feature(hid_dev *d, uint8_t rid, uint8_t *data, int len) {
    uint8_t buf[1 + 1024];
    if (len > 1024) return 0;
    memset(buf, 0, sizeof buf); buf[0] = rid;
    if (!HidD_GetFeature(d->h, buf, (ULONG)(len + 1))) { set_err("HidD_GetFeature"); return 0; }
    memcpy(data, buf + 1, (size_t)len);
    return 1;
}

int hid_read_timeout(hid_dev *d, uint8_t *buf, int len, int timeout_ms) {
    if (d->in_len <= 0) { snprintf(g_err, sizeof g_err, "collection has no input reports"); return -1; }
    DWORD got = 0;
    if (!d->reading) {
        ResetEvent(d->ov.hEvent);
        memset(d->rbuf, 0, sizeof d->rbuf);
        if (!ReadFile(d->h, d->rbuf, (DWORD)d->in_len, &got, &d->ov)) {
            if (GetLastError() != ERROR_IO_PENDING) { set_err("ReadFile"); return -1; }
        }
        d->reading = 1;
    }
    DWORD w = WaitForSingleObject(d->ov.hEvent, (DWORD)timeout_ms);
    if (w == WAIT_TIMEOUT) return 0;
    if (!GetOverlappedResult(d->h, &d->ov, &got, FALSE)) { d->reading = 0; set_err("GetOverlappedResult"); return -1; }
    d->reading = 0;
    int n = (int)got < len ? (int)got : len;
    memcpy(buf, d->rbuf, (size_t)n);
    return n;
}
