// GameCube adapters in Wii U mode (Nintendo WUP-028, Mayflash and other copies;
// USB 057e:0337), read by the port itself (from sms-pc-port's platform/pad/gc_adapter.cpp,
// here with all four ports: each feeds the game's controller of the same number, pad.cpp).
// SDL can't be counted on for them: its HIDAPI layer only takes HID devices on the Generic
// Desktop usage page and this adapter says Game Controls, so SDL reads it only through libusb,
// which the Windows and macOS builds of SDL lack; on Linux SDL needs the adapter's hidraw node,
// which udev keeps root-only unless a rule opens it. So SDL is asked to leave the adapter alone
// (port_gc_adapter_sdl_ignore, used by the GX layer before SDL_Init) and a thread here reads
// it, opened through the first way that works:
//   Windows  WinUSB (the driver Zadig or Dolphin installs, or that adapters such as the
//            Lossless Adapter ask Windows for themselves), else the stock HID driver
//            ("USB Input Device"), through winusb.dll / hid.dll
//   Linux    libusb (Steam's udev rule opens the adapter's USB device to the logged-in
//            user), else /dev/hidraw*
//   macOS    libusb, when it is installed (Homebrew)
// Libraries are loaded at run time, so nothing extra is linked or required.
// Starting it is as Dolphin does: SET_PROTOCOL, which Nyko's and other copies wait for, then
// 0x13; and the same again while no reports come, as Dolphin resets an adapter that goes quiet.
// COLO_GC_ADAPTER=VVVV:PPPP (hex) adds another USB id; COLO_NO_GC_ADAPTER=1 turns all of this
// off and leaves the adapter to SDL. (sms-pc-port's SMS_ names work too.)
#include "colo.h"
#include "gc_adapter.h"
#include <stdlib.h>
#define port_log colo_log
static const char* gc_env(const char* colo, const char* sms) { const char* e = getenv(colo); return e ? e : getenv(sms); }
#include <atomic>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define GCAD_WINDOWS 1
#include <windows.h>
#elif (defined(__linux__) && !defined(__ANDROID__)) || (defined(__APPLE__) && !defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__))
#define GCAD_POSIX 1
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#endif

namespace {

// the latest report of each port (written by the thread, read by PADRead)
struct State {
	std::atomic<int> present{ 0 };
	std::atomic<int> b1{ 0 }, b2{ 0 }, lx{ 0 }, ly{ 0 }, cx{ 0 }, cy{ 0 }, lt{ 0 }, rt{ 0 };
	std::atomic<int> rumble{ 0 }; // written by PADControlMotor
};
State g_port[4];   // the adapter's ports (the game's controllers 1-4)

// USB ids of adapters that speak the Nintendo protocol: the official adapter
// and the copies of it, plus SMS_GC_ADAPTER's.
struct UsbId {
	unsigned vid, pid;
};
UsbId g_ids[2] = { { 0x057E, 0x0337 }, { 0, 0 } };

int id_count()
{
	static const int n = [] {
		unsigned v, p;
		const char* e = gc_env("COLO_GC_ADAPTER", "SMS_GC_ADAPTER");
		if (!e || sscanf(e, "%x:%x", &v, &p) != 2)
			return 1;
		g_ids[1].vid = v & 0xFFFF;
		g_ids[1].pid = p & 0xFFFF;
		return 2;
	}();
	return n;
}

bool is_adapter(unsigned vid, unsigned pid)
{
	for (int i = 0; i < id_count(); i++)
		if (g_ids[i].vid == vid && g_ids[i].pid == pid)
			return true;
	return false;
}

// "vid_057e&pid_0337" anywhere in a Windows instance id or device path, any case.
bool names_adapter(const char* s)
{
	char low[512];
	size_t n = 0;
	for (; s[n] && n < sizeof low - 1; n++)
		low[n] = (char)tolower((unsigned char)s[n]);
	low[n] = 0;
	for (int i = 0; i < id_count(); i++) {
		char want[32];
		snprintf(want, sizeof want, "vid_%04x&pid_%04x", g_ids[i].vid, g_ids[i].pid);
		if (strstr(low, want))
			return true;
	}
	return false;
}

// Milliseconds on a clock that only goes forward.
unsigned long long now_ms()
{
#if GCAD_WINDOWS
	return GetTickCount64();
#elif GCAD_POSIX
	timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#else
	return 0;
#endif
}

void sleep_ms(int ms)
{
#if GCAD_WINDOWS
	Sleep(ms);
#elif GCAD_POSIX
	usleep(ms * 1000);
#endif
}

// An open adapter. read() returns one report's length, 0 when none came
// within about 100 ms, or -1 once the adapter is gone, saying why in `error`.
struct Link {
	char how[48] = "";
	char error[96] = "";
	// interrupt endpoints, over USB: the official adapter's, unless its
	// descriptors name others (as Dolphin reads them)
	unsigned char epIn = 0x81, epOut = 0x02;
	virtual ~Link() {}
	virtual int read(unsigned char* buf, int cap) = 0;
	virtual bool write(const unsigned char* buf, int len) = 0;
	// The HID class request SET_PROTOCOL (report protocol) to interface 0,
	// over USB only. Nyko's and other copies of the adapter report nothing
	// until they have it; Dolphin sends it, and Mayflash adapters refuse it.
	virtual bool set_protocol() { return false; }
};

// Sends what starts the reports: SET_PROTOCOL, then 0x13.
bool start(Link& link)
{
	link.set_protocol(); // refused by some adapters that report anyway
	const unsigned char init = 0x13;
	return link.write(&init, 1);
}

// The last session ended with no reports, and so the adapter was opened again:
// quiet about that until it reports.
bool g_retrying;

// Reads the adapter until it goes away. Report 0x21 is 9 bytes per port after
// the id: status (0x10 wired, 0x20 WaveBird), two button bytes, the sticks and
// the triggers. An adapter that sends nothing for half a second is started
// again, and one that hasn't reported after 2 seconds of that is opened again,
// as Dolphin resets it.
void session(Link& link)
{
	if (!g_retrying)
		port_log("[pad] GameCube adapter opened (%s)\n", link.how);
	if (!start(link) && !g_retrying)
		port_log("[pad] GameCube adapter: the start command failed, reading anyway\n");
	int origin[4][4];
	bool haveOrigin[4] = {};
	int motors = 0; // the motors running, a bit per port
	const unsigned long long opened = now_ms();
	unsigned long long lastTransfer = opened; // the last read that brought anything
	int restarts       = 0;     // starts sent again since the last transfer
	bool reported      = false; // a report came (0x21, 37 bytes)
	bool controller    = false; // a report had a controller in it
	bool toldBad       = false; // logged a report that isn't one
	bool toldEmpty     = false; // logged that reports say no controller is plugged in
	unsigned char lastStatus[4] = {};
	for (;;) {
		// Rumble: one byte per port after 0x11. The motors only run with
		// the adapter's second (power) cable plugged in.
		int want = 0;
		for (int p = 0; p < 4; p++)
			if (g_port[p].rumble && g_port[p].present)
				want |= 1 << p;
		if (want != motors) {
			unsigned char cmd[5] = { 0x11, 0, 0, 0, 0 };
			for (int p = 0; p < 4; p++)
				cmd[1 + p] = (want >> p) & 1;
			link.write(cmd, sizeof cmd);
			motors = want;
		}
		// Exactly one report: 37 bytes is also the adapter's USB packet size, so
		// a longer read through libusb or WinUSB runs on into the next reports
		// and fails with an overflow once one no longer fits.
		unsigned char rep[37];
		const int n = link.read(rep, sizeof rep);
		if (n < 0)
			break; // unplugged
		const unsigned long long now = now_ms();
		if (n > 0) {
			lastTransfer = now;
			restarts     = 0;
		} else if (now - lastTransfer >= 500) {
			if (++restarts > 4 && !reported) {
				if (!g_retrying)
					port_log("[pad] GameCube adapter sends no reports: opening it again until it does\n");
				g_retrying = true;
				return;
			}
			start(link);
			lastTransfer = now;
		}
		if (n < 37 || rep[0] != 0x21) {
			if (n > 0 && !toldBad) {
				port_log("[pad] GameCube adapter: a report that isn't one (%d bytes, type %02x)\n", n, rep[0]);
				toldBad = true;
			}
			continue;
		}
		if (!reported && (g_retrying || now - opened >= 500))
			port_log("[pad] GameCube adapter: reports started %.1f s after opening it%s\n", (now - opened) / 1000.0,
			         g_retrying ? " again" : "");
		reported   = true;
		g_retrying = false;
		for (int p = 0; p < 4; p++)
			lastStatus[p] = rep[1 + p * 9];
		if (!controller && !toldEmpty && now - opened >= 3000) {
			port_log("[pad] GameCube adapter reports, but has no controller in any port (status %02x %02x %02x %02x)\n",
			         lastStatus[0], lastStatus[1], lastStatus[2], lastStatus[3]);
			toldEmpty = true;
		}
		for (int p = 0; p < 4; p++) {
			const unsigned char* c = rep + 1 + p * 9;
			State& st = g_port[p];
			if (!(c[0] & 0x30)) { // nothing plugged in (0x10 wired, 0x20 WaveBird)
				if (st.present)
					port_log("[pad] GameCube adapter port %d: controller unplugged\n", p + 1);
				st.present = 0;
				haveOrigin[p] = false;
				continue;
			}
			controller = true;
			if (!haveOrigin[p]) { // sticks as found on connect are centre, as on hardware
				for (int k = 0; k < 4; k++)
					origin[p][k] = c[3 + k];
				haveOrigin[p] = true;
				port_log("[pad] GameCube adapter port %d: %s controller\n", p + 1, c[0] & 0x20 ? "WaveBird" : "wired");
			}
			st.b1      = c[1];
			st.b2      = c[2];
			st.lx      = c[3] - origin[p][0];
			st.ly      = c[4] - origin[p][1];
			st.cx      = c[5] - origin[p][2];
			st.cy      = c[6] - origin[p][3];
			st.lt      = c[7];
			st.rt      = c[8];
			st.present = 1;
		}
	}
	for (int p = 0; p < 4; p++)
		g_port[p].present = 0;
	g_retrying = false;
	port_log("[pad] GameCube adapter disconnected%s%s\n", link.error[0] ? ": " : "", link.error);
}

#if GCAD_WINDOWS
// --- Windows: WinUSB, else the stock HID driver ------------------------------
typedef void* HDEVINFO_;
struct SpDevinfoData { DWORD cbSize; GUID ClassGuid; DWORD DevInst; ULONG_PTR Reserved; };
struct SpDeviceInterfaceData { DWORD cbSize; GUID InterfaceClassGuid; DWORD Flags; ULONG_PTR Reserved; };
struct SpDeviceInterfaceDetailW { DWORD cbSize; WCHAR DevicePath[1]; };
// HIDP_CAPS
struct HidCaps {
	USHORT Usage, UsagePage, InputReportByteLength, OutputReportByteLength, FeatureReportByteLength;
	USHORT Reserved[17], Counts[10];
};

typedef HDEVINFO_ (WINAPI *PGetClassDevs)(const GUID*, PCWSTR, HWND, DWORD);
typedef BOOL (WINAPI *PEnumDeviceInfo)(HDEVINFO_, DWORD, SpDevinfoData*);
typedef BOOL (WINAPI *PGetInstanceId)(HDEVINFO_, SpDevinfoData*, PWSTR, DWORD, PDWORD);
typedef HKEY (WINAPI *POpenDevRegKey)(HDEVINFO_, SpDevinfoData*, DWORD, DWORD, DWORD, REGSAM);
typedef BOOL (WINAPI *PEnumInterfaces)(HDEVINFO_, SpDevinfoData*, const GUID*, DWORD, SpDeviceInterfaceData*);
typedef BOOL (WINAPI *PGetDetail)(HDEVINFO_, SpDeviceInterfaceData*, SpDeviceInterfaceDetailW*, DWORD, PDWORD, SpDevinfoData*);
typedef BOOL (WINAPI *PDestroyList)(HDEVINFO_);
typedef BOOL (WINAPI *PGetRegProperty)(HDEVINFO_, SpDevinfoData*, DWORD, PDWORD, PBYTE, DWORD, PDWORD);
typedef DWORD (WINAPI *PDevNodeStatus)(PULONG, PULONG, DWORD, ULONG); // CM_Get_DevNode_Status
typedef BOOL (WINAPI *PWuInit)(HANDLE, void**);
typedef BOOL (WINAPI *PWuFree)(void*);
typedef BOOL (WINAPI *PWuWrite)(void*, UCHAR, PUCHAR, ULONG, PULONG, void*);
typedef BOOL (WINAPI *PWuRead)(void*, UCHAR, PUCHAR, ULONG, PULONG, void*);
typedef BOOL (WINAPI *PWuPolicy)(void*, UCHAR, ULONG, ULONG, PVOID);
// WINUSB_SETUP_PACKET
struct WuSetup { UCHAR RequestType, Request; USHORT Value, Index, Length; };
typedef BOOL (WINAPI *PWuControl)(void*, WuSetup, PUCHAR, ULONG, PULONG, void*);
// USB_INTERFACE_DESCRIPTOR, WINUSB_PIPE_INFORMATION
struct UsbIfDesc {
	UCHAR bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints, bInterfaceClass,
	    bInterfaceSubClass, bInterfaceProtocol, iInterface;
};
struct WuPipeInfo { int PipeType; UCHAR PipeId; USHORT MaximumPacketSize; UCHAR Interval; };
typedef BOOL (WINAPI *PWuQuerySettings)(void*, UCHAR, UsbIfDesc*);
typedef BOOL (WINAPI *PWuQueryPipe)(void*, UCHAR, UCHAR, WuPipeInfo*);
typedef void (WINAPI *PHidGuid)(GUID*);
typedef BOOLEAN (WINAPI *PHidPreparsed)(HANDLE, void**);
typedef BOOLEAN (WINAPI *PHidFreePreparsed)(void*);
typedef LONG (WINAPI *PHidCaps)(void*, HidCaps*);
typedef BOOLEAN (WINAPI *PHidSetOutput)(HANDLE, void*, ULONG);

PGetClassDevs pGetClassDevs; PEnumDeviceInfo pEnumDeviceInfo; PGetInstanceId pGetInstanceId;
POpenDevRegKey pOpenDevRegKey; PEnumInterfaces pEnumInterfaces; PGetDetail pGetDetail; PDestroyList pDestroyList;
PWuInit pWuInit; PWuFree pWuFree; PWuWrite pWuWrite; PWuRead pWuRead; PWuPolicy pWuPolicy;
PWuQuerySettings pWuQuerySettings; PWuQueryPipe pWuQueryPipe; PWuControl pWuControl;
PHidGuid pHidGuid; PHidPreparsed pHidPreparsed; PHidFreePreparsed pHidFreePreparsed; PHidCaps pHidCaps;
PHidSetOutput pHidSetOutput;
PGetRegProperty pGetRegProperty; PDevNodeStatus pDevNodeStatus;
bool g_winusb, g_hid;
// What Windows says of the adapter's USB device (its driver, whether it
// started), for the log when nothing opens it: find_winusb_path fills it.
char g_usbNote[160];
bool g_usbProblem; // Device Manager shows a problem code for it

bool load()
{
	HMODULE sa = LoadLibraryA("setupapi.dll");
	if (!sa)
		return false;
	pGetClassDevs   = (PGetClassDevs)GetProcAddress(sa, "SetupDiGetClassDevsW");
	pEnumDeviceInfo = (PEnumDeviceInfo)GetProcAddress(sa, "SetupDiEnumDeviceInfo");
	pGetInstanceId  = (PGetInstanceId)GetProcAddress(sa, "SetupDiGetDeviceInstanceIdW");
	pOpenDevRegKey  = (POpenDevRegKey)GetProcAddress(sa, "SetupDiOpenDevRegKey");
	pEnumInterfaces = (PEnumInterfaces)GetProcAddress(sa, "SetupDiEnumDeviceInterfaces");
	pGetDetail      = (PGetDetail)GetProcAddress(sa, "SetupDiGetDeviceInterfaceDetailW");
	pDestroyList    = (PDestroyList)GetProcAddress(sa, "SetupDiDestroyDeviceInfoList");
	pGetRegProperty = (PGetRegProperty)GetProcAddress(sa, "SetupDiGetDeviceRegistryPropertyW"); // for the log only
	if (HMODULE cm = LoadLibraryA("cfgmgr32.dll"))
		pDevNodeStatus = (PDevNodeStatus)GetProcAddress(cm, "CM_Get_DevNode_Status");
	if (!(pGetClassDevs && pEnumDeviceInfo && pGetInstanceId && pOpenDevRegKey && pEnumInterfaces && pGetDetail &&
	      pDestroyList))
		return false;
	if (HMODULE wu = LoadLibraryA("winusb.dll")) {
		pWuInit   = (PWuInit)GetProcAddress(wu, "WinUsb_Initialize");
		pWuFree   = (PWuFree)GetProcAddress(wu, "WinUsb_Free");
		pWuWrite  = (PWuWrite)GetProcAddress(wu, "WinUsb_WritePipe");
		pWuRead   = (PWuRead)GetProcAddress(wu, "WinUsb_ReadPipe");
		pWuPolicy = (PWuPolicy)GetProcAddress(wu, "WinUsb_SetPipePolicy");
		g_winusb  = pWuInit && pWuFree && pWuWrite && pWuRead && pWuPolicy;
		pWuQuerySettings = (PWuQuerySettings)GetProcAddress(wu, "WinUsb_QueryInterfaceSettings");
		pWuQueryPipe     = (PWuQueryPipe)GetProcAddress(wu, "WinUsb_QueryPipe");
		pWuControl       = (PWuControl)GetProcAddress(wu, "WinUsb_ControlTransfer");
	}
	if (HMODULE hid = LoadLibraryA("hid.dll")) {
		pHidGuid          = (PHidGuid)GetProcAddress(hid, "HidD_GetHidGuid");
		pHidPreparsed     = (PHidPreparsed)GetProcAddress(hid, "HidD_GetPreparsedData");
		pHidFreePreparsed = (PHidFreePreparsed)GetProcAddress(hid, "HidD_FreePreparsedData");
		pHidCaps          = (PHidCaps)GetProcAddress(hid, "HidP_GetCaps");
		pHidSetOutput     = (PHidSetOutput)GetProcAddress(hid, "HidD_SetOutputReport");
		g_hid             = pHidGuid && pHidPreparsed && pHidFreePreparsed && pHidCaps && pHidSetOutput;
	}
	return g_winusb || g_hid;
}

void narrow(const WCHAR* w, char* out, size_t cap)
{
	size_t i = 0;
	for (; w[i] && i < cap - 1; i++)
		out[i] = w[i] < 128 ? (char)w[i] : '?';
	out[i] = 0;
}

// g_usbNote for the adapter's USB device `dev`: its driver (service) and, when
// Windows did not start it, the problem code Device Manager shows. A device
// that failed to start has neither a HID nor a USB device interface to open.
void describe_usb(HDEVINFO_ set, SpDevinfoData* dev)
{
	char service[64] = "";
	WCHAR w[64]      = {};
	if (pGetRegProperty && pGetRegProperty(set, dev, 4 /* SPDRP_SERVICE */, NULL, (PBYTE)w, sizeof w - 2, NULL))
		narrow(w, service, sizeof service);
	ULONG status = 0, problem = 0;
	const bool known = pDevNodeStatus && pDevNodeStatus(&status, &problem, dev->DevInst, 0) == 0 /* CR_SUCCESS */;
	const char* driver = service[0] ? service : "none";
	g_usbProblem = known && (status & 0x400 /* DN_HAS_PROBLEM */);
	if (g_usbProblem) {
		const char* what = problem == 10 ? "it could not start"
		                 : problem == 28 ? "its driver is not installed"
		                 : problem == 22 ? "it is disabled"
		                 : problem == 43 ? "Windows stopped it after it reported a problem"
		                 : "it has a problem";
		snprintf(g_usbNote, sizeof g_usbNote, "Device Manager says %s (code %lu, driver %s)", what, problem, driver);
	} else if (!service[0])
		snprintf(g_usbNote, sizeof g_usbNote, "Windows has no driver for it");
	else if (known && !(status & 0x8 /* DN_STARTED */))
		snprintf(g_usbNote, sizeof g_usbNote, "its driver (%s) has not started it", driver);
	else
		snprintf(g_usbNote, sizeof g_usbNote, "its driver (%s) has started it, but Windows lists no %s to read", driver,
		         strcasecmp(service, "HidUsb") == 0 ? "HID device for it" : "device for it the game knows");
}

// Device path of the adapter's WinUSB interface. *seen: the adapter is plugged in.
bool find_winusb_path(WCHAR* out, size_t cap, bool* seen)
{
	HDEVINFO_ set = pGetClassDevs(NULL, L"USB", NULL, 0x2 | 0x4 /* DIGCF_PRESENT | DIGCF_ALLCLASSES */);
	if (set == (HDEVINFO_)INVALID_HANDLE_VALUE)
		return false;
	bool found = false;
	SpDevinfoData dev;
	for (DWORD i = 0; !found; i++) {
		dev.cbSize = sizeof dev;
		if (!pEnumDeviceInfo(set, i, &dev))
			break;
		WCHAR id[200];
		char narrowId[200];
		if (!pGetInstanceId(set, &dev, id, 200, NULL))
			continue;
		narrow(id, narrowId, sizeof narrowId);
		if (strncasecmp(narrowId, "USB\\", 4) != 0 || !names_adapter(narrowId))
			continue;
		*seen    = true;
		describe_usb(set, &dev);
		HKEY key = pOpenDevRegKey(set, &dev, 1 /* DICS_FLAG_GLOBAL */, 0, 1 /* DIREG_DEV */, KEY_READ);
		if (key == (HKEY)INVALID_HANDLE_VALUE)
			continue;
		// Zadig's driver writes DeviceInterfaceGUIDs; an adapter that asks for
		// WinUSB itself (WCID) names the value in its descriptors, often in the
		// singular. libusb, and so Dolphin, looks for both.
		WCHAR guids[200] = {};
		DWORD sz         = sizeof guids - 4;
		LSTATUS st       = RegQueryValueExW(key, L"DeviceInterfaceGUIDs", NULL, NULL, (LPBYTE)guids, &sz);
		if (st == ERROR_FILE_NOT_FOUND) {
			sz = sizeof guids - 4;
			st = RegQueryValueExW(key, L"DeviceInterfaceGUID", NULL, NULL, (LPBYTE)guids, &sz);
		}
		RegCloseKey(key);
		if (st != ERROR_SUCCESS || guids[0] != L'{')
			continue; // not WinUSB (the stock HID driver, say), or no GUID of its own
		if (WCHAR* end = wcschr(guids, L'}'))
			end[1] = 0;
		// Device path = \\?\ + instance id with separators turned into '#' + '#' + interface GUID
		// (the first "{...}" of the value).
		for (WCHAR* c = id; *c; c++)
			if (*c == L'\\' || *c == L'/')
				*c = L'#';
		swprintf(out, cap, L"\\\\?\\%ls#%ls", id, guids);
		found = true;
	}
	pDestroyList(set);
	return found;
}

// Device path of the adapter's interface of class `cls`: HID (the stock
// driver), or the USB device itself (GUID_DEVINTERFACE_USB_DEVICE).
bool find_interface_path(GUID cls, WCHAR* out, size_t cap, bool* seen)
{
	HDEVINFO_ set = pGetClassDevs(&cls, NULL, NULL, 0x2 | 0x10 /* DIGCF_PRESENT | DIGCF_DEVICEINTERFACE */);
	if (set == (HDEVINFO_)INVALID_HANDLE_VALUE)
		return false;
	bool found = false;
	for (DWORD i = 0; !found; i++) {
		SpDeviceInterfaceData ifd;
		ifd.cbSize = sizeof ifd;
		if (!pEnumInterfaces(set, NULL, &cls, i, &ifd))
			break;
		union {
			SpDeviceInterfaceDetailW d;
			BYTE raw[sizeof(DWORD) + 512 * sizeof(WCHAR)];
		} detail;
		detail.d.cbSize = sizeof(void*) == 8 ? 8 : 6; // sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)
		if (!pGetDetail(set, &ifd, &detail.d, sizeof detail, NULL, NULL))
			continue;
		char path[512];
		narrow(detail.d.DevicePath, path, sizeof path);
		if (!names_adapter(path))
			continue;
		*seen = true;
		wcsncpy(out, detail.d.DevicePath, cap - 1);
		out[cap - 1] = 0;
		found        = true;
	}
	pDestroyList(set);
	return found;
}

struct WinUsbLink : Link {
	HANDLE h;
	void* wu;
	WinUsbLink(HANDLE h_, void* wu_) : h(h_), wu(wu_)
	{
		UsbIfDesc d;
		if (pWuQuerySettings && pWuQueryPipe && pWuQuerySettings(wu, 0, &d)) {
			bool in = false, out = false;
			for (UCHAR i = 0; i < d.bNumEndpoints; i++) {
				WuPipeInfo p;
				if (!pWuQueryPipe(wu, 0, i, &p) || p.PipeType < 2) // bulk or interrupt
					continue;
				if ((p.PipeId & 0x80) && !in)
					epIn = p.PipeId, in = true;
				else if (!(p.PipeId & 0x80) && !out)
					epOut = p.PipeId, out = true;
			}
		}
		snprintf(how, sizeof how, "WinUSB, endpoints %02x/%02x", epIn, epOut);
		// as Dolphin's: 100 ms a read or write, a second for SET_PROTOCOL (the
		// control pipe's own default is 5), so a write the adapter never takes
		// can't hold the thread
		ULONG timeout = 100;
		pWuPolicy(wu, epIn, 0x03 /* PIPE_TRANSFER_TIMEOUT */, sizeof timeout, &timeout);
		pWuPolicy(wu, epOut, 0x03, sizeof timeout, &timeout);
		ULONG controlTimeout = 1000;
		pWuPolicy(wu, 0, 0x03, sizeof controlTimeout, &controlTimeout);
	}
	~WinUsbLink()
	{
		pWuFree(wu);
		CloseHandle(h);
	}
	int read(unsigned char* buf, int cap) override
	{
		ULONG n = 0;
		if (!pWuRead(wu, epIn, buf, cap, &n, NULL)) {
			const DWORD e = GetLastError();
			if (e == ERROR_SEM_TIMEOUT)
				return 0;
			snprintf(error, sizeof error, "WinUSB read error %lu", e);
			return -1;
		}
		return (int)n;
	}
	bool write(const unsigned char* buf, int len) override
	{
		ULONG n = 0;
		return pWuWrite(wu, epOut, (PUCHAR)buf, len, &n, NULL) && n == (ULONG)len;
	}
	bool set_protocol() override
	{
		ULONG n           = 0;
		const WuSetup set = { 0x21 /* class, interface, out */, 11 /* SET_PROTOCOL */, 1 /* report */, 0, 0 };
		return pWuControl && pWuControl(wu, set, NULL, 0, &n, NULL);
	}
};

// The stock HID driver: reports carry their id in front, as from the adapter,
// and are padded to the lengths in the adapter's report descriptor.
struct WinHidLink : Link {
	HANDLE h;
	int inLen, outLen;
	OVERLAPPED rov = {}, wov = {};
	bool pending = false;
	unsigned char in[256];
	WinHidLink(HANDLE h_, int inLen_, int outLen_) : h(h_), inLen(inLen_), outLen(outLen_)
	{
		strcpy(how, "HID driver");
		rov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
		wov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
	}
	~WinHidLink()
	{
		DWORD n;
		if (pending) {
			CancelIoEx(h, &rov);
			GetOverlappedResult(h, &rov, &n, TRUE);
		}
		CloseHandle(h);
		CloseHandle(rov.hEvent);
		CloseHandle(wov.hEvent);
	}
	int read(unsigned char* buf, int cap) override
	{
		if (!pending) {
			ResetEvent(rov.hEvent);
			if (!ReadFile(h, in, inLen, NULL, &rov) && GetLastError() != ERROR_IO_PENDING) {
				snprintf(error, sizeof error, "HID read error %lu", GetLastError());
				return -1;
			}
			pending = true;
		}
		if (WaitForSingleObject(rov.hEvent, 100) == WAIT_TIMEOUT)
			return 0;
		pending = false;
		DWORD n = 0;
		if (!GetOverlappedResult(h, &rov, &n, FALSE)) {
			snprintf(error, sizeof error, "HID read error %lu", GetLastError());
			return -1;
		}
		const int m = (int)n < cap ? (int)n : cap;
		memcpy(buf, in, m);
		return m;
	}
	bool write(const unsigned char* buf, int len) override
	{
		unsigned char out[64] = {};
		int n                 = outLen > len ? outLen : len;
		if (n > (int)sizeof out)
			n = sizeof out;
		memcpy(out, buf, len);
		ResetEvent(wov.hEvent);
		if (!WriteFile(h, out, n, NULL, &wov)) {
			if (GetLastError() != ERROR_IO_PENDING)
				return pHidSetOutput(h, out, n); // as a SET_REPORT request instead
			if (WaitForSingleObject(wov.hEvent, 200) == WAIT_TIMEOUT) {
				CancelIoEx(h, &wov);
				DWORD done;
				GetOverlappedResult(h, &wov, &done, TRUE);
				return false;
			}
		}
		DWORD done = 0;
		return GetOverlappedResult(h, &wov, &done, FALSE) && done > 0;
	}
};

// The adapter through WinUSB at `path`, or NULL with GetLastError's reason.
Link* open_winusb(const WCHAR* path)
{
	HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, NULL);
	if (h == INVALID_HANDLE_VALUE)
		return NULL;
	void* wu = NULL;
	if (pWuInit(h, &wu))
		return new WinUsbLink(h, wu);
	const DWORD e = GetLastError();
	CloseHandle(h);
	SetLastError(e);
	return NULL;
}

Link* open_link(char* why, size_t cap, bool* seen)
{
	WCHAR path[512];
	g_usbNote[0]    = 0;
	g_usbProblem    = false;
	bool haveWinUsb = false; // Windows gave it WinUSB (Zadig's, or its own)
	if (g_winusb && find_winusb_path(path, 512, seen)) {
		haveWinUsb = true;
		if (Link* link = open_winusb(path))
			return link;
		snprintf(why, cap, "WinUSB would not open it (error %lu)", GetLastError());
	}
	// WinUSB with no interface GUID of its own to find it by (an adapter that
	// asked for WinUSB itself and named none): the USB device's own interface
	// reaches it too, as libusb opens it. Under the stock HID driver
	// WinUsb_Initialize fails here and the HID driver is used below.
	static const GUID kUsbDevice = { 0xA5DCBF10, 0x6530, 0x11D2, { 0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED } };
	DWORD usbError = 0;
	if (g_winusb && !why[0] && find_interface_path(kUsbDevice, path, 512, seen)) {
		if (Link* link = open_winusb(path))
			return link;
		usbError = GetLastError();
	}
	GUID hid = {};
	if (g_hid)
		pHidGuid(&hid);
	if (g_hid && find_interface_path(hid, path, 512, seen)) {
		HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		                       OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
		if (h == INVALID_HANDLE_VALUE) {
			snprintf(why, cap, "its HID device would not open (error %lu)", GetLastError());
			return NULL;
		}
		int inLen = 38, outLen = 6; // the adapter's, if Windows can't say
		void* pp  = NULL;
		HidCaps caps;
		if (pHidPreparsed(h, &pp)) {
			if (pHidCaps(pp, &caps) == 0x00110000 /* HIDP_STATUS_SUCCESS */ && caps.InputReportByteLength >= 37) {
				inLen  = caps.InputReportByteLength;
				outLen = caps.OutputReportByteLength;
			}
			pHidFreePreparsed(pp);
		}
		if (inLen > 256)
			inLen = 256;
		return new WinHidLink(h, inLen, outLen);
	}
	if (usbError && !why[0])
		snprintf(why, cap, "neither WinUSB (error %lu) nor the HID driver has it", usbError);
	// Nothing to open at all: say what Windows makes of the adapter, and the fix
	// that has been seen to work (WinUSB, as Dolphin needs).
	if (*seen && g_usbNote[0] && (!haveWinUsb || g_usbProblem))
		snprintf(why + strlen(why), cap - strlen(why), "%s%s", why[0] ? "; " : "", g_usbNote);
	if (*seen && !haveWinUsb)
		snprintf(why + strlen(why), cap - strlen(why), "%s%s", why[0] ? "; " : "",
		         "install WinUSB for WUP-028 with Zadig (zadig.akeo.ie), as for Dolphin, then plug it in again");
	return NULL;
}

DWORD WINAPI thread_main(void*);
void start_thread() { CreateThread(NULL, 0, thread_main, NULL, 0, NULL); }

#elif GCAD_POSIX
// --- Linux: hidraw, else libusb; macOS: libusb --------------------------------
bool read_text(const char* path, char* buf, size_t cap)
{
	FILE* f = fopen(path, "r");
	if (!f)
		return false;
	const size_t n = fread(buf, 1, cap - 1, f);
	fclose(f);
	buf[n] = 0;
	return true;
}

// The adapter's USB device is in sysfs (Linux), so it is plugged in.
bool usb_present()
{
#ifdef __linux__
	DIR* d = opendir("/sys/bus/usb/devices");
	if (!d)
		return false;
	bool found = false;
	while (dirent* e = readdir(d)) {
		char path[300], v[16], p[16];
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idVendor", e->d_name);
		if (!read_text(path, v, sizeof v))
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idProduct", e->d_name);
		if (read_text(path, p, sizeof p) && is_adapter(strtoul(v, NULL, 16), strtoul(p, NULL, 16))) {
			found = true;
			break;
		}
	}
	closedir(d);
	return found;
#else
	return false;
#endif
}

struct FdLink : Link {
	int fd;
	explicit FdLink(int fd_) : fd(fd_) { strcpy(how, "hidraw"); }
	~FdLink() { close(fd); }
	int read(unsigned char* buf, int cap) override
	{
		pollfd p = { fd, POLLIN, 0 };
		const int r = poll(&p, 1, 100);
		if (r == 0)
			return 0;
		if (r < 0 && errno == EINTR)
			return 0;
		if (r < 0 || (p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
			snprintf(error, sizeof error, "hidraw: %s", r < 0 ? strerror(errno) : "device gone");
			return -1;
		}
		const ssize_t n = ::read(fd, buf, cap);
		if (n < 0 && (errno == EAGAIN || errno == EINTR))
			return 0;
		if (n < 0) {
			snprintf(error, sizeof error, "hidraw: %s", strerror(errno));
			return -1;
		}
		return (int)n;
	}
	// hidraw takes nothing shorter than 2 bytes (a report id and its data), so
	// the 1-byte start command goes with a zero after it
	bool write(const unsigned char* buf, int len) override
	{
		unsigned char pad[2] = { len > 0 ? buf[0] : (unsigned char)0, 0 };
		if (len < 2)
			return ::write(fd, pad, 2) == 2;
		return ::write(fd, buf, len) == len;
	}
};

#ifdef __linux__
Link* open_hidraw(char* why, size_t cap, bool* seen)
{
	DIR* d = opendir("/sys/class/hidraw");
	if (!d)
		return NULL;
	Link* link = NULL;
	while (dirent* e = readdir(d)) {
		if (strncmp(e->d_name, "hidraw", 6) != 0)
			continue;
		char path[300], uevent[1024];
		snprintf(path, sizeof path, "/sys/class/hidraw/%s/device/uevent", e->d_name);
		if (!read_text(path, uevent, sizeof uevent))
			continue;
		const char* id = strstr(uevent, "HID_ID=");
		unsigned bus, vid, pid;
		if (!id || sscanf(id + 7, "%x:%x:%x", &bus, &vid, &pid) != 3 || !is_adapter(vid, pid))
			continue;
		*seen = true;
		snprintf(path, sizeof path, "/dev/%s", e->d_name);
		const int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) {
			snprintf(why, cap, "%s: %s", path, strerror(errno));
			continue;
		}
		link = new FdLink(fd);
		break;
	}
	closedir(d);
	return link;
}
#endif

// libusb-1.0, loaded at run time, and its descriptor structs (libusb.h).
struct LuEndpoint {
	uint8_t bLength, bDescriptorType, bEndpointAddress, bmAttributes;
	uint16_t wMaxPacketSize;
	uint8_t bInterval, bRefresh, bSynchAddress;
	const unsigned char* extra;
	int extra_length;
};
struct LuAltsetting {
	uint8_t bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints, bInterfaceClass,
	    bInterfaceSubClass, bInterfaceProtocol, iInterface;
	const LuEndpoint* endpoint;
	const unsigned char* extra;
	int extra_length;
};
struct LuInterface {
	const LuAltsetting* altsetting;
	int num_altsetting;
};
struct LuConfig {
	uint8_t bLength, bDescriptorType;
	uint16_t wTotalLength;
	uint8_t bNumInterfaces, bConfigurationValue, iConfiguration, bmAttributes, MaxPower;
	const LuInterface* interfaces;
	const unsigned char* extra;
	int extra_length;
};
struct Libusb {
	void* ctx;
	int (*init)(void**);
	void* (*open_vid_pid)(void*, unsigned short, unsigned short);
	void (*close)(void*);
	int (*auto_detach)(void*, int);
	int (*claim)(void*, int);
	int (*release)(void*, int);
	int (*interrupt)(void*, unsigned char, unsigned char*, int, int*, unsigned int);
	int (*control)(void*, uint8_t, uint8_t, uint16_t, uint16_t, unsigned char*, uint16_t, unsigned int); // optional
	const char* (*error_name)(int);
	// optional: for the endpoints
	void* (*get_device)(void*);
	int (*get_config)(void*, LuConfig**);
	void (*free_config)(LuConfig*);
} lu;
enum { LU_ERROR_BUSY = -6, LU_ERROR_TIMEOUT = -7 };

bool libusb_ready()
{
	static const bool ok = [] {
		static const char* const kNames[] = {
#ifdef __APPLE__
			"libusb-1.0.0.dylib", "/opt/homebrew/lib/libusb-1.0.0.dylib", "/usr/local/lib/libusb-1.0.0.dylib",
#else
			"libusb-1.0.so.0", "libusb-1.0.so",
#endif
		};
		void* lib = NULL;
		for (size_t i = 0; i < sizeof kNames / sizeof kNames[0] && !lib; i++)
			lib = dlopen(kNames[i], RTLD_NOW | RTLD_LOCAL);
		if (!lib)
			return false;
		*(void**)&lu.init         = dlsym(lib, "libusb_init");
		*(void**)&lu.open_vid_pid = dlsym(lib, "libusb_open_device_with_vid_pid");
		*(void**)&lu.close        = dlsym(lib, "libusb_close");
		*(void**)&lu.auto_detach  = dlsym(lib, "libusb_set_auto_detach_kernel_driver");
		*(void**)&lu.claim        = dlsym(lib, "libusb_claim_interface");
		*(void**)&lu.release      = dlsym(lib, "libusb_release_interface");
		*(void**)&lu.interrupt    = dlsym(lib, "libusb_interrupt_transfer");
		*(void**)&lu.control      = dlsym(lib, "libusb_control_transfer");
		*(void**)&lu.error_name   = dlsym(lib, "libusb_error_name");
		*(void**)&lu.get_device   = dlsym(lib, "libusb_get_device");
		*(void**)&lu.get_config   = dlsym(lib, "libusb_get_active_config_descriptor");
		*(void**)&lu.free_config  = dlsym(lib, "libusb_free_config_descriptor");
		return lu.init && lu.open_vid_pid && lu.close && lu.auto_detach && lu.claim && lu.release && lu.interrupt &&
		       lu.error_name && lu.init(&lu.ctx) == 0;
	}();
	return ok;
}

struct UsbLink : Link {
	void* dev;
	explicit UsbLink(void* dev_) : dev(dev_)
	{
		LuConfig* cfg = NULL;
		if (lu.get_device && lu.get_config && lu.free_config && lu.get_config(lu.get_device(dev), &cfg) == 0) {
			if (cfg->bNumInterfaces > 0 && cfg->interfaces[0].num_altsetting > 0) {
				const LuAltsetting& a = cfg->interfaces[0].altsetting[0];
				bool in = false, out = false;
				for (int e = 0; e < a.bNumEndpoints; e++) {
					const unsigned char addr = a.endpoint[e].bEndpointAddress;
					if ((a.endpoint[e].bmAttributes & 3) < 2) // bulk or interrupt
						continue;
					if ((addr & 0x80) && !in)
						epIn = addr, in = true;
					else if (!(addr & 0x80) && !out)
						epOut = addr, out = true;
				}
			}
			lu.free_config(cfg);
		}
		snprintf(how, sizeof how, "libusb, endpoints %02x/%02x", epIn, epOut);
	}
	~UsbLink()
	{
		lu.release(dev, 0);
		lu.close(dev); // gives the adapter back to the system's HID driver
	}
	int read(unsigned char* buf, int cap) override
	{
		int n       = 0;
		const int r = lu.interrupt(dev, epIn, buf, cap, &n, 100);
		if (r == LU_ERROR_TIMEOUT)
			return 0;
		if (r == 0)
			return n;
		snprintf(error, sizeof error, "libusb: %s", lu.error_name(r));
		return -1;
	}
	bool write(const unsigned char* buf, int len) override
	{
		int n = 0;
		return lu.interrupt(dev, epOut, (unsigned char*)buf, len, &n, 100) == 0 && n == len;
	}
	bool set_protocol() override { return lu.control && lu.control(dev, 0x21, 11, 1, 0, NULL, 0, 1000) >= 0; }
};

Link* open_libusb(char* why, size_t cap)
{
	if (!libusb_ready())
		return NULL;
	for (int i = 0; i < id_count(); i++) {
		void* dev = lu.open_vid_pid(lu.ctx, (unsigned short)g_ids[i].vid, (unsigned short)g_ids[i].pid);
		if (!dev)
			continue;
		lu.auto_detach(dev, 1); // from the kernel's HID driver, while we have it (Linux)
		const int r = lu.claim(dev, 0);
		if (r == 0)
			return new UsbLink(dev);
		snprintf(why, cap, "libusb: %s%s", lu.error_name(r),
		         r == LU_ERROR_BUSY ? " (another program has it; Steam's GameCube support passes it on as a controller)" : "");
		lu.close(dev);
	}
	return NULL;
}

Link* open_link(char* why, size_t cap, bool* seen)
{
#ifdef __linux__
	// sysfs says whether it is plugged in; hidraw may not show it once libusb
	// has detached the kernel's driver (Steam reading it, say). libusb first,
	// as Dolphin reads it: it sends the start command as the adapter expects
	// (1 byte), where hidraw needs it padded.
	*seen = usb_present();
	if (!*seen)
		return NULL;
	if (Link* link = open_libusb(why, cap))
		return link;
	if (!why[0] && libusb_ready())
		snprintf(why, cap, "libusb could not open its USB device");
	char rawWhy[200] = "";
	Link* link       = open_hidraw(rawWhy, sizeof rawWhy, seen);
	if (!link && rawWhy[0])
		snprintf(why + strlen(why), cap - strlen(why), "%s%s", why[0] ? "; " : "", rawWhy);
	return link;
#else
	Link* link = open_libusb(why, cap);
	*seen      = link || why[0];
	return link;
#endif
}

void* thread_main(void*);
void start_thread()
{
	pthread_t t;
	if (pthread_create(&t, NULL, thread_main, NULL) == 0)
		pthread_detach(t);
}
#endif

#if GCAD_WINDOWS || GCAD_POSIX
#if GCAD_WINDOWS
DWORD WINAPI thread_main(void*)
#else
void* thread_main(void*)
#endif
{
	bool told = false; // said why a plugged-in adapter can't be read
	for (;;) {
		char why[400] = "";
		bool seen     = false;
		if (Link* link = open_link(why, sizeof why, &seen)) {
			told = false;
			session(*link);
			delete link;
		} else if (seen && !told) {
			port_log("[pad] GameCube adapter plugged in but not readable: %s\n", why[0] ? why : "no way to open it");
#ifdef __linux__
			port_log("[pad] Let your user read it: see the README (GameCube adapters) for the udev rule\n");
#endif
			told = true;
		} else if (!seen) {
			told = false;
		}
		sleep_ms(1000);
	}
	return 0;
}
#endif

} // namespace

void gc_adapter_start()
{
#if GCAD_WINDOWS || GCAD_POSIX
	static bool started;
	if (started || gc_env("COLO_NO_GC_ADAPTER", "SMS_NO_GC_ADAPTER"))
		return;
	started = true;
#if GCAD_WINDOWS
	if (!load())
		return;
#endif
	start_thread();
#endif
}

bool gc_adapter_read(int port, GcAdapterInput* in)
{
	if (port < 0 || port > 3 || !g_port[port].present)
		return false;
	const State& st = g_port[port];
	in->b1 = st.b1;
	in->b2 = st.b2;
	in->lx = st.lx;
	in->ly = st.ly;
	in->cx = st.cx;
	in->cy = st.cy;
	in->lt = st.lt;
	in->rt = st.rt;
	return true;
}

void gc_adapter_rumble(int port, bool on)
{
	if (port >= 0 && port < 4)
		g_port[port].rumble = on;
}

void gc_adapter_flush_rumble()
{
	for (int p = 0; p < 4; p++)
		if (g_port[p].present) {
			sleep_ms(30); // for the adapter's thread to send it
			return;
		}
}

// USB ids SDL should leave alone (its SDL_HIDAPI_IGNORE_DEVICES form), or NULL
// when SDL keeps the adapter (no reader here, or COLO_NO_GC_ADAPTER=1).
extern "C" const char* port_gc_adapter_sdl_ignore(void)
{
#if GCAD_WINDOWS || GCAD_POSIX
	if (gc_env("COLO_NO_GC_ADAPTER", "SMS_NO_GC_ADAPTER"))
		return NULL;
	static char list[64];
	list[0] = 0;
	for (int i = 0; i < id_count(); i++)
		snprintf(list + strlen(list), sizeof list - strlen(list), "%s0x%04x/0x%04x", i ? "," : "", g_ids[i].vid,
		         g_ids[i].pid);
	return list;
#else
	return NULL;
#endif
}
