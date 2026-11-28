/* hidio.h - minimal HID transport (Win32 HID API, no network, no extra DLLs)
 * CHUM - offline configurator for RY5088-based magnetic keyboards (Attack Shark X98HE etc.)
 */
#ifndef HIDIO_H
#define HIDIO_H
#include <stdint.h>
#include <wchar.h>

#define HID_MAX_PATH 512

typedef struct {
    wchar_t  path[HID_MAX_PATH];
    wchar_t  product[128];
    uint16_t vid, pid, rev;
    uint16_t usage_page, usage;
    uint16_t in_len, out_len, feat_len;   /* report byte lengths incl. report id byte */
    int      iface;                       /* USB interface number (MI_xx), -1 if unknown */
} hid_info;

typedef struct hid_dev hid_dev;

/* Enumerate every HID collection with the given VID (0 = all). Returns count. */
int      hid_enum(uint16_t vid, hid_info *out, int max);
/* Open for read/write (needed for feature + input reports). NULL on failure. */
hid_dev *hid_open_path(const wchar_t *path);
void     hid_close(hid_dev *d);
/* Feature reports. 'data' excludes the report-id byte; report id is passed separately.
 * len = number of payload bytes (normally 64). Return 1 ok / 0 fail. */
int      hid_set_feature(hid_dev *d, uint8_t report_id, const uint8_t *data, int len);
int      hid_get_feature(hid_dev *d, uint8_t report_id, uint8_t *data, int len);
/* Read one input report (incl. report id byte at [0]). Returns bytes read, 0 timeout, -1 error. */
int      hid_read_timeout(hid_dev *d, uint8_t *buf, int len, int timeout_ms);
void     hid_sleep_ms(int ms);
uint32_t hid_ticks_ms(void);
const char *hid_last_error(void);

#endif
