/* GrimoireVNA: USB drive mode, the USB side (T098), on DipStick's overlay-poc dt_usbdrive.c. GPL v3 or later. See CREDITS.md. */
// See usbdrive.h. ST's mass storage ID 0483:5720, one bulk pair. Everything here runs in the sweep
// thread, which also does every card access; the USB interrupt only wakes it. The protocol is msc.c.
//
// The host may cut a command at any moment, by a Bulk-Only Mass Storage Reset, a bus reset or by
// going away. cancelI() then stops the endpoint both ways and sets `cut`, which stays set until
// usbdrive_poll() waits for the next CBW: a cut that comes while the card is being read is seen
// by the transfer after it, and nothing of the old command is sent as the answer to a new one.
//
// The buffers are in the module RAM: no module runs while the drive's screen is open.
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "ff.h"
#include "diskio.h"
#include "usbcfg.h"
#include "calstore.h"
#include "modrun.h"
#include "msc.h"
#include "usbdrive.h"

#define EP        1
#define SERVE_MS  100                            // a poll, before input and the screen get their turn
#define IDLE_MS   20                             // the wait for a command
#define STUCK_MS  1000                           // a transfer the host leaves: after this, a key or a touch ends it
#define SERIAL_N  24                             // hex digits (Bulk-Only Transport 4.1.1 asks for 12 or more)

typedef struct {
  uint8_t sector[MSC_SECTOR];                    // main RAM: the card's DMA reaches it
  uint16_t serial[1 + SERIAL_N];                 // the string descriptor
  msc_t m;
} work_t;
_Static_assert(sizeof(work_t) <= GV_MOD_SIZE, "the drive's buffers fit in the module RAM");
static work_t *w;

volatile bool usbdrive_on;
static usbdrive_t st;

// Shared with the USB interrupt
static thread_reference_t tr;
static volatile bool done, cut, configured, fresh;   // fresh: configured since the last poll (a new PC, or plugged in again)
static bool armed;                               // a receive waits for a CBW

//------------------------------------------------------------------------------
// Descriptors
//------------------------------------------------------------------------------
static const uint8_t device_data[18] = {
  USB_DESC_DEVICE       (0x0110,                 // bcdUSB 1.1
                         0x00, 0x00, 0x00,       // the class is the interface's
                         0x40,                   // EP0 packet size
                         0x0483, 0x5720,         // ST, mass storage
                         0x0200,
                         1, 2, 3, 1)             // manufacturer, product, serial number; one configuration
};
static const USBDescriptor device_desc = { sizeof device_data, device_data };

static const uint8_t config_data[32] = {
  USB_DESC_CONFIGURATION(32, 0x01, 0x01, 0, 0xC0, 500 / 2),
  USB_DESC_INTERFACE    (0x00, 0x00, 0x02,
                         0x08, 0x06, 0x50,       // mass storage, SCSI transparent, Bulk-Only Transport
                         0),
  USB_DESC_ENDPOINT     (EP | 0x80, 0x02, MSC_PACKET, 0x00),
  USB_DESC_ENDPOINT     (EP,        0x02, MSC_PACKET, 0x00),
};
static const USBDescriptor config_desc = { sizeof config_data, config_data };

static USBDescriptor serial_desc;
static void make_serial(void) {                  // the chip's 96-bit unique ID in hex
  const uint8_t *id = (const uint8_t *)0x1FFFF7AC;
  w->serial[0] = (uint16_t)(sizeof w->serial | USB_DESCRIPTOR_STRING << 8);
  for (int i = 0; i < SERIAL_N; i++) w->serial[1 + i] = (uint8_t)"0123456789ABCDEF"[id[i / 2] >> (i & 1 ? 0 : 4) & 15];
  serial_desc.ud_size = sizeof w->serial;
  serial_desc.ud_string = (const uint8_t *)w->serial;
}

static const USBDescriptor *get_descriptor(USBDriver *usbp, uint8_t type, uint8_t index, uint16_t lang) {
  if (type == USB_DESCRIPTOR_DEVICE) return &device_desc;
  if (type == USB_DESCRIPTOR_CONFIGURATION) return &config_desc;
  if (type == USB_DESCRIPTOR_STRING && index == 3) return &serial_desc;
  return usbcfg.get_descriptor_cb(usbp, type, index, lang);   // the serial port's other strings
}

//------------------------------------------------------------------------------
// In the USB interrupt
//------------------------------------------------------------------------------
static USBInEndpointState in_state;
static USBOutEndpointState out_state;
static void ep_cb(USBDriver *usbp, usbep_t ep) {
  (void)usbp; (void)ep;
  osalSysLockFromISR();
  done = true;
  osalThreadResumeI(&tr, MSG_OK);
  osalSysUnlockFromISR();
}
static const USBEndpointConfig ep_config = {
  USB_EP_MODE_TYPE_BULK, NULL, ep_cb, ep_cb, MSC_PACKET, MSC_PACKET, &in_state, &out_state
};

// The command under way is over: no packet of it goes out, or comes in, after this. A packet
// already done but not served yet (CTR) is dropped too.
static void cancelI(USBDriver *usbp) {
  if (usbp->epc[EP]) {
    EPR_SET_STAT_TX(EP, EPR_STAT_TX_NAK);
    EPR_SET_STAT_RX(EP, EPR_STAT_RX_NAK);
    EPR_CLEAR_CTR_TX(EP);
    EPR_CLEAR_CTR_RX(EP);
    usbp->transmitting &= (uint16_t)~(1u << EP);
    usbp->receiving &= (uint16_t)~(1u << EP);
  }
  done = false;
  cut = true;
  osalThreadResumeI(&tr, MSG_RESET);
}

// The host starts again at DATA0 (Clear Halt): so does the endpoint. ChibiOS leaves the toggle as
// it was, and the host would then drop our next packet as one it already has.
static void toggle_zeroI(uint16_t bit) {
  uint16_t r = (uint16_t)STM32_USB->EPR[EP];
  if (r & bit) STM32_USB->EPR[EP] = (r & ~EPR_TOGGLE_MASK) | bit | EPR_CTR_MASK;
}

static void usb_event(USBDriver *usbp, usbevent_t event) {
  osalSysLockFromISR();
  switch (event) {
  case USB_EVENT_CONFIGURED:
    usbInitEndpointI(usbp, EP, &ep_config);
    cancelI(usbp);
    configured = fresh = true;
    break;
  case USB_EVENT_RESET:   configured = false; cancelI(usbp); break;
  case USB_EVENT_SUSPEND: cancelI(usbp); break;  // unplugged looks the same: D+ stays quiet
  default: break;
  }
  osalSysUnlockFromISR();
}

// Get Max LUN, Bulk-Only Mass Storage Reset, and Clear Halt, which the host sends for both
// directions after a reset
static bool requests_hook(USBDriver *usbp) {
  static uint8_t max_lun = 0;
  const uint8_t type = usbp->setup.bmRequestType, req = usbp->setup.bRequest;
  if ((type & (USB_RTYPE_TYPE_MASK | USB_RTYPE_RECIPIENT_MASK)) == (USB_RTYPE_TYPE_CLASS | USB_RTYPE_RECIPIENT_INTERFACE)) {
    if (req == 0xFE) { usbSetupTransfer(usbp, &max_lun, 1, NULL); return true; }
    if (req != 0xFF) return false;
    osalSysLockFromISR(); cancelI(usbp); osalSysUnlockFromISR();
    usbSetupTransfer(usbp, NULL, 0, NULL);
    return true;
  }
  if (type == (USB_RTYPE_TYPE_STD | USB_RTYPE_RECIPIENT_ENDPOINT) && req == USB_REQ_CLEAR_FEATURE &&
      usbp->setup.wValue == USB_FEATURE_ENDPOINT_HALT && (usbp->setup.wIndex & 0x0F) == EP && configured) {
    osalSysLockFromISR();
    toggle_zeroI(usbp->setup.wIndex & 0x80 ? EPR_DTOG_TX : EPR_DTOG_RX);
    osalSysUnlockFromISR();
    usbSetupTransfer(usbp, NULL, 0, NULL);
    return true;
  }
  return false;
}

static const USBConfig drive_usbcfg = { usb_event, get_descriptor, requests_hook, NULL };

//------------------------------------------------------------------------------
// Transfers, in the sweep thread
//------------------------------------------------------------------------------
static bool upI(void) { return configured && !cut && usbGetDriverStateI(&USBD1) == USB_ACTIVE; }

// Under the lock: until the transfer is done (true), cut, or ms have passed
static bool waitS(uint32_t ms) {
  if (!done && !cut) osalThreadSuspendTimeoutS(&tr, MS2ST(ms));
  return done && !cut;
}

// A transfer inside a command: until it is done or cut. A host that stopped taking part (but still
// runs the bus) does not lock the user out.
static bool finish(void) {
  systime_t t0 = chVTGetSystemTimeX();
  bool ok;
  osalSysLock();
  while (!(ok = waitS(50)) && !cut)
    if (operation_requested && chVTGetSystemTimeX() - t0 > MS2ST(STUCK_MS)) cancelI(&USBD1);
  osalSysUnlock();
  return ok;
}
static int bulk_rx(void *ctx, uint8_t *buf, uint32_t n) {
  (void)ctx;
  osalSysLock();
  bool ok = upI();
  if (ok) { done = false; usbStartReceiveI(&USBD1, EP, buf, n); }
  osalSysUnlock();
  return ok && finish() ? (int)usbGetReceiveTransactionSizeX(&USBD1, EP) : -1;
}
static int bulk_tx(void *ctx, const uint8_t *buf, uint32_t n) {
  (void)ctx;
  osalSysLock();
  bool ok = upI();
  if (ok) { done = false; usbStartTransmitI(&USBD1, EP, buf, n); }
  osalSysUnlock();
  return ok && finish() ? (int)n : -1;
}

static int card_read(void *ctx, uint32_t lba, uint8_t *buf) { (void)ctx; return disk_read(0, buf, lba, 1) != RES_OK; }
static int card_write(void *ctx, uint32_t lba, const uint8_t *buf) { (void)ctx; return disk_write(0, buf, lba, 1) != RES_OK; }
static void card_sync(void *ctx) { (void)ctx; disk_ioctl(0, CTRL_SYNC, NULL); }

// The next CBW, received into the sector buffer: its bytes, or -1 for none yet
static int next_cbw(void) {
  int n = -1;
  osalSysLock();
  if (cut) { cut = false; armed = false; }       // whatever was cut is behind us
  if (upI()) {
    if (!armed) { done = false; usbStartReceiveI(&USBD1, EP, w->sector, MSC_SECTOR); armed = true; }
    if (waitS(IDLE_MS)) { n = (int)usbGetReceiveTransactionSizeX(&USBD1, EP); armed = false; }
  } else osalThreadSuspendTimeoutS(&tr, MS2ST(IDLE_MS));
  osalSysUnlock();
  return n;
}

//------------------------------------------------------------------------------
// The mode
//------------------------------------------------------------------------------
static void switch_to(const USBConfig *cfg) {
  usbDisconnectBus(&USBD1);
  usbStop(&USBD1);
  chThdSleepMilliseconds(250);                   // long enough for the PC to see it go
  usbStart(&USBD1, cfg);
  usbConnectBus(&USBD1);
}

const usbdrive_t *usbdrive_status(void) { return &st; }

void usbdrive_start(void) {
  memset(&st, 0, sizeof st);
  st.state = USBDRIVE_NO_CARD;
  if (disk_initialize(0) != 0 || (st.sectors = sd_card_sectors(&st.wp)) == 0) return;
  w = (work_t *)(void *)modrun_take_ram();
  memset(w, 0, sizeof *w);
  w->m = (msc_t){ .rx = bulk_rx, .tx = bulk_tx, .read = card_read, .write = card_write, .sync = card_sync,
                  .buf = w->sector, .sectors = st.sectors, .wp = st.wp };
  make_serial();
  st.state = USBDRIVE_WAITING;
  done = cut = configured = fresh = armed = false;
  usbdrive_on = true;
  osalSysLock(); sduDisconnectI(&SDU1); osalSysUnlock();   // a PC program on the serial port sees it close
  switch_to(&drive_usbcfg);
}

void usbdrive_poll(void) {
  if (!usbdrive_on) return;
  systime_t t0 = chVTGetSystemTimeX();
  do {
    int n = next_cbw();
    if (fresh) { fresh = false; w->m.ejected = w->m.key = w->m.asc = 0; }   // plugged in again: the drive is there again
    if (n < 0) break;
    msc_command(&w->m, n);                       // cut: the next pass waits for the host again
  } while (!operation_requested && chVTGetSystemTimeX() - t0 < MS2ST(SERVE_MS));
  st.state = !configured || usbGetDriverStateI(&USBD1) != USB_ACTIVE ? USBDRIVE_WAITING :
             w->m.ejected ? USBDRIVE_EJECTED : USBDRIVE_CONNECTED;
  st.kb_read = w->m.rd_sectors / 2;
  st.kb_written = w->m.wr_sectors / 2;
}

void usbdrive_stop(void) {
  st.state = USBDRIVE_OFF;
  if (!usbdrive_on) return;
  card_sync(NULL);
  switch_to(&usbcfg);                            // usbcfg.c's usb_event() starts SDU1 again
  usbdrive_on = false;
  calstore_scan(true);                           // the PC may have changed the calibrations
}
